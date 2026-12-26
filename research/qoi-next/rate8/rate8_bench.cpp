// QOI Next round 7: simple scalar W8/GW8 throughput baseline (not a gate).
#include "qn_rate8.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

using namespace qnrate8;

static std::vector<std::string> split_char(const std::string& s, char sep) {
    std::vector<std::string> out; std::string cur;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == sep) { out.push_back(cur); cur.clear(); } else cur.push_back(s[i]);
    }
    out.push_back(cur);
    return out;
}

static std::vector<std::string> split_csv_line(const std::string& line) {
    std::vector<std::string> out; std::string cur; bool inq = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (c == '"') { inq = !inq; continue; }
        if (c == ',' && !inq) { out.push_back(cur); cur.clear(); } else cur.push_back(c);
    }
    out.push_back(cur);
    return out;
}

static bool read_file(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path.c_str(), std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end); std::streamoff n = f.tellg();
    if (n < 0) return false;
    f.seekg(0, std::ios::beg); out.resize((size_t)n);
    if (n > 0 && !f.read((char*)out.data(), (std::streamsize)n)) return false;
    return true;
}

struct Meta { uint32_t w; uint32_t h; uint64_t pixels; };
struct Case { std::string item; std::string layout; bool gw8; };

static double median(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    size_t n = v.size();
    if (n & 1u) return v[n / 2];
    return 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

int main(int argc, char** argv) {
    std::string streams_csv, raw_dir, out_json, cases_arg;
    int warmup = 2, samples = 7;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--streams" && i + 1 < argc) streams_csv = argv[++i];
        else if (a == "--raw-dir" && i + 1 < argc) raw_dir = argv[++i];
        else if (a == "--out" && i + 1 < argc) out_json = argv[++i];
        else if (a == "--cases" && i + 1 < argc) cases_arg = argv[++i];
        else if (a == "--warmup" && i + 1 < argc) warmup = std::atoi(argv[++i]);
        else if (a == "--samples" && i + 1 < argc) samples = std::atoi(argv[++i]);
        else { std::fprintf(stderr, "unknown argument %s\n", a.c_str()); return 2; }
    }
    if (streams_csv.empty() || raw_dir.empty()) {
        std::fprintf(stderr, "usage: rate8_bench --streams results/streams.csv --raw-dir raw [--out bench.json] [--cases item:layout:w8|gw8,...] [--warmup 2] [--samples 7]\n");
        return 2;
    }
    std::map<std::string, Meta> meta;
    {
        std::ifstream f(streams_csv.c_str(), std::ios::binary);
        if (!f) { std::fprintf(stderr, "cannot read %s\n", streams_csv.c_str()); return 2; }
        std::string line; std::getline(f, line);
        std::vector<std::string> hdr = split_csv_line(line);
        int c_item = -1, c_layout = -1, c_w = -1, c_h = -1, c_px = -1;
        for (size_t i = 0; i < hdr.size(); ++i) {
            if (hdr[i] == "item") c_item = (int)i;
            else if (hdr[i] == "layout") c_layout = (int)i;
            else if (hdr[i] == "width") c_w = (int)i;
            else if (hdr[i] == "height") c_h = (int)i;
            else if (hdr[i] == "pixels") c_px = (int)i;
        }
        if (c_item < 0 || c_layout < 0 || c_w < 0 || c_h < 0 || c_px < 0) { std::fprintf(stderr, "bad streams csv\n"); return 2; }
        while (std::getline(f, line)) {
            if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
            if (line.empty()) continue;
            std::vector<std::string> r = split_csv_line(line);
            if ((int)r.size() <= c_px) continue;
            Meta m; m.w = (uint32_t)std::strtoul(r[c_w].c_str(), nullptr, 10);
            m.h = (uint32_t)std::strtoul(r[c_h].c_str(), nullptr, 10);
            m.pixels = std::strtoull(r[c_px].c_str(), nullptr, 10);
            meta[r[c_item] + "|" + r[c_layout]] = m;
        }
    }
    std::vector<Case> cases;
    if (!cases_arg.empty()) {
        std::vector<std::string> toks = split_char(cases_arg, ',');
        for (size_t i = 0; i < toks.size(); ++i) {
            std::vector<std::string> p = split_char(toks[i], ':');
            if (p.size() != 3) { std::fprintf(stderr, "bad case token %s\n", toks[i].c_str()); return 2; }
            Case c; c.item = p[0]; c.layout = p[1]; c.gw8 = (p[2] == "gw8"); cases.push_back(c);
        }
    } else {
        static const char* kDefault[][3] = {
            {"auto_cam00_f00", "i420", "w8"},
            {"auto_cam00_f00", "nv12", "w8"},
            {"photo00", "rgb24", "w8"},
            {"photo00", "rgb24", "gw8"},
            {"game00", "rgb24", "gw8"},
            {"win00", "i420", "w8"},
            {"win00", "rgb24", "gw8"}
        };
        for (size_t i = 0; i < sizeof(kDefault) / sizeof(kDefault[0]); ++i) {
            Case c; c.item = kDefault[i][0]; c.layout = kDefault[i][1]; c.gw8 = (std::string(kDefault[i][2]) == "gw8");
            cases.push_back(c);
        }
    }

    std::string json = "{\n  \"schema\": \"qoi-next-rate8-bench-v1\",\n  \"note\": \"scalar reference, single thread, warmup then median of samples; not a gate\",\n  \"warmup\": " + std::to_string(warmup) + ",\n  \"samples\": " + std::to_string(samples) + ",\n  \"cases\": [\n";
    std::printf("case,layout,mode,width,height,pixels,bytes,enc_median_ns,dec_median_ns,enc_mpps,dec_mpps,enc_raw_MBps,dec_raw_MBps\n");
    bool first = true;
    for (size_t ci = 0; ci < cases.size(); ++ci) {
        const Case& c = cases[ci];
        std::string key = c.item + "|" + c.layout;
        if (meta.find(key) == meta.end()) { std::fprintf(stderr, "missing meta for %s\n", key.c_str()); return 2; }
        Meta m = meta[key];
        int layout = c.layout == "rgb24" ? LAYOUT_RGB24 : (c.layout == "i420" ? LAYOUT_I420 : LAYOUT_NV12);
        bool tr = c.gw8 && layout == LAYOUT_RGB24;
        std::string base = c.item; std::string subdir;
        if (c.item.compare(0, 5, "auto_") == 0) { base = c.item.substr(5); subdir = "auto"; }
        else if (c.item.compare(0, 5, "photo") == 0) subdir = "photos";
        else if (c.item.compare(0, 4, "game") == 0) subdir = "games";
        else subdir = "windows";
        std::string raw_path = raw_dir + "/" + subdir + "/" + base + "_" + c.layout + ".raw";
        std::vector<uint8_t> raw;
        if (!read_file(raw_path, raw)) { std::fprintf(stderr, "cannot read %s\n", raw_path.c_str()); return 2; }
        size_t need = 0;
        Status st = encode((uint8_t)layout, m.w, m.h, tr, raw.data(), raw.size(), nullptr, 0, &need, nullptr);
        if (st != ERR_CAPACITY) { std::fprintf(stderr, "encode size failed: %s\n", status_name(st)); return 1; }
        std::vector<uint8_t> out(need);
        std::vector<uint8_t> back(raw.size());
        Stats stats;
        st = encode((uint8_t)layout, m.w, m.h, tr, raw.data(), raw.size(), out.data(), out.size(), &need, &stats);
        if (st != OK) { std::fprintf(stderr, "encode failed: %s\n", status_name(st)); return 1; }
        size_t backn = 0;
        st = decode(out.data(), out.size(), back.data(), back.size(), &backn, nullptr, nullptr);
        if (st != OK || back != raw) { std::fprintf(stderr, "roundtrip precheck failed\n"); return 1; }
        for (int i = 0; i < warmup; ++i) {
            encode((uint8_t)layout, m.w, m.h, tr, raw.data(), raw.size(), out.data(), out.size(), &need, nullptr);
            decode(out.data(), out.size(), back.data(), back.size(), &backn, nullptr, nullptr);
        }
        std::vector<double> enc_ns, dec_ns;
        for (int i = 0; i < samples; ++i) {
            auto t0 = std::chrono::steady_clock::now();
            st = encode((uint8_t)layout, m.w, m.h, tr, raw.data(), raw.size(), out.data(), out.size(), &need, nullptr);
            auto t1 = std::chrono::steady_clock::now();
            if (st != OK) { std::fprintf(stderr, "encode failed in loop\n"); return 1; }
            size_t got = 0;
            Status st2 = decode(out.data(), out.size(), back.data(), back.size(), &got, nullptr, nullptr);
            auto t2 = std::chrono::steady_clock::now();
            if (st2 != OK || got != raw.size() || std::memcmp(back.data(), raw.data(), raw.size()) != 0) {
                std::fprintf(stderr, "decode verify failed in loop\n"); return 1;
            }
            enc_ns.push_back(std::chrono::duration<double, std::nano>(t1 - t0).count());
            dec_ns.push_back(std::chrono::duration<double, std::nano>(t2 - t1).count());
        }
        double em = median(enc_ns), dm = median(dec_ns);
        double enc_mpps = (double)m.pixels * 1e3 / em;
        double dec_mpps = (double)m.pixels * 1e3 / dm;
        double enc_mb = (double)raw.size() * 1e3 / em;
        double dec_mb = (double)raw.size() * 1e3 / dm;
        std::printf("%s,%s,%s,%u,%u,%llu,%llu,%.0f,%.0f,%.2f,%.2f,%.2f,%.2f\n",
                    c.item.c_str(), c.layout.c_str(), c.gw8 ? "gw8" : "w8", m.w, m.h, (unsigned long long)m.pixels,
                    (unsigned long long)out.size(), em, dm, enc_mpps, dec_mpps, enc_mb, dec_mb);
        if (!first) json += ",\n";
        first = false;
        char buf[1024];
        std::snprintf(buf, sizeof(buf),
            "    {\"item\": \"%s\", \"layout\": \"%s\", \"mode\": \"%s\", \"width\": %u, \"height\": %u, \"pixels\": %llu, \"bytes\": %llu, \"enc_median_ns\": %.1f, \"dec_median_ns\": %.1f, \"enc_mpps\": %.3f, \"dec_mpps\": %.3f, \"enc_raw_MBps\": %.3f, \"dec_raw_MBps\": %.3f}",
            c.item.c_str(), c.layout.c_str(), c.gw8 ? "gw8" : "w8", m.w, m.h, (unsigned long long)m.pixels,
            (unsigned long long)out.size(), em, dm, enc_mpps, dec_mpps, enc_mb, dec_mb);
        json += buf;
    }
    json += "\n  ]\n}\n";
    if (!out_json.empty()) {
        std::ofstream f(out_json.c_str(), std::ios::binary);
        if (!f) { std::fprintf(stderr, "cannot write %s\n", out_json.c_str()); return 2; }
        f << json;
    }
    return 0;
}
