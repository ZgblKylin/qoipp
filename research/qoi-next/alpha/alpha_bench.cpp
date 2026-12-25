// QOI Next round-5 alpha benchmark: 15 alpha corpus items x 14 streams
// (RGBA32 / YUVA420P / NV12A alpha=1 and RGB24 / I420 / NV12 / stripped-RGB
// alpha=0 controls), CPU-pinned, 25 samples x 3 rounds, SIMD decode with a
// per-sample byte comparison, P95/median/MP/s, tag histograms.
//
// The YUVA420P / NV12A frames are constructed in memory from the round-3
// flattened i420/nv12 raw plus the alpha plane of rgba32.raw (straight alpha).
// The "rgba_rgbonly" control is the RGB channels of rgba32.raw encoded as
// alpha=0 RGB24 (same RGB samples, alpha dropped): a matched alpha-cost
// control.  rgb24/i420/nv12 are the corpus-provided flattened alpha=0 files.
//
// Usage:
//   alpha_bench --items research/qoi-next/alpha/items_alpha.tsv --root .
//               --out results/round1.json --round 1 --samples 25 --warmup 3
//               --cpu 3 [--dump-dir build-alpha/ref_corpus]
#include "qn_alpha_encode.hpp"
#include "qn_alpha_decode.hpp"
#include "alpha_scan.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <sched.h>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <time.h>
#include <vector>

using namespace qnalpha;

struct Item {
    std::string name, group, category;
    uint32_t W = 0, H = 0;
    uint64_t pixels = 0;
    std::string rgba32, rgb24, i420, nv12;
};

static bool read_file(const std::string& path, std::vector<uint8_t>& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    const long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (n < 0) { std::fclose(f); return false; }
    out.resize((size_t)n);
    const bool ok = (n == 0) || (std::fread(out.data(), 1, (size_t)n, f) == (size_t)n);
    std::fclose(f);
    return ok;
}
static bool write_file(const std::string& path, const uint8_t* data, size_t n) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = (n == 0) || (std::fwrite(data, 1, n, f) == n);
    std::fclose(f);
    return ok;
}
static std::vector<Item> read_items(const std::string& path, const std::string& root) {
    std::vector<Item> items;
    std::ifstream f(path.c_str());
    std::string line;
    if (!std::getline(f, line)) return items;
    std::vector<std::string> cols;
    {
        std::stringstream ss(line);
        std::string c;
        while (std::getline(ss, c, '\t')) { if (!c.empty() && c.back() == '\r') c.pop_back(); cols.push_back(c); }
    }
    std::map<std::string, size_t> idx;
    for (size_t i = 0; i < cols.size(); ++i) idx[cols[i]] = i;
    for (const char* n : {"name", "group", "category", "width", "height", "rgba32", "rgb24", "i420", "nv12"})
        if (!idx.count(n)) return items;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::vector<std::string> flds;
        std::stringstream ss(line);
        std::string c;
        while (std::getline(ss, c, '\t')) { if (!c.empty() && c.back() == '\r') c.pop_back(); flds.push_back(c); }
        if (flds.size() < cols.size()) continue;
        Item it;
        it.name = flds[idx["name"]]; it.group = flds[idx["group"]]; it.category = flds[idx["category"]];
        it.W = (uint32_t)std::strtoul(flds[idx["width"]].c_str(), nullptr, 10);
        it.H = (uint32_t)std::strtoul(flds[idx["height"]].c_str(), nullptr, 10);
        it.pixels = (uint64_t)it.W * it.H;
        auto full = [&](const std::string& p) { return root + "/" + p; };
        it.rgba32 = full(flds[idx["rgba32"]]); it.rgb24 = full(flds[idx["rgb24"]]);
        it.i420 = full(flds[idx["i420"]]); it.nv12 = full(flds[idx["nv12"]]);
        items.push_back(it);
    }
    return items;
}

enum RawKind { RK_RGBA32 = 0, RK_RGB24, RK_RGB_STRIPPED, RK_I420, RK_YUVA420P, RK_NV12, RK_NV12A, RK_COUNT };
static const char* raw_name(int k) {
    switch (k) {
    case RK_RGBA32: return "rgba32";
    case RK_RGB24: return "rgb24";
    case RK_RGB_STRIPPED: return "rgba_rgbonly";
    case RK_I420: return "i420";
    case RK_YUVA420P: return "yuva420p";
    case RK_NV12: return "nv12";
    case RK_NV12A: return "nv12a";
    default: return "unknown";
    }
}
struct Spec { const char* id; int layout; int policy; int raw_kind; };
static const Spec kSpecs[] = {
    {"rgba32/2_4", LAYOUT_RGBA32, POLICY_2_4, RK_RGBA32},
    {"rgba32/2_4_5", LAYOUT_RGBA32, POLICY_2_4_5, RK_RGBA32},
    {"yuva420p/2_4", LAYOUT_YUVA420P, POLICY_2_4, RK_YUVA420P},
    {"yuva420p/2_4_5", LAYOUT_YUVA420P, POLICY_2_4_5, RK_YUVA420P},
    {"nv12a/2_4", LAYOUT_NV12A, POLICY_2_4, RK_NV12A},
    {"nv12a/2_4_5", LAYOUT_NV12A, POLICY_2_4_5, RK_NV12A},
    {"rgb24/2_4", LAYOUT_RGB24, POLICY_2_4, RK_RGB24},
    {"rgb24/2_4_5", LAYOUT_RGB24, POLICY_2_4_5, RK_RGB24},
    {"rgba_rgbonly/2_4", LAYOUT_RGB24, POLICY_2_4, RK_RGB_STRIPPED},
    {"rgba_rgbonly/2_4_5", LAYOUT_RGB24, POLICY_2_4_5, RK_RGB_STRIPPED},
    {"i420/2_4", LAYOUT_I420, POLICY_2_4, RK_I420},
    {"i420/2_4_5", LAYOUT_I420, POLICY_2_4_5, RK_I420},
    {"nv12/2_4", LAYOUT_NV12, POLICY_2_4, RK_NV12},
    {"nv12/2_4_5", LAYOUT_NV12, POLICY_2_4_5, RK_NV12},
};
static const size_t kSpecCount = sizeof(kSpecs) / sizeof(kSpecs[0]);

struct Frames {
    std::vector<uint8_t> raw[RK_COUNT];
};
static void build_frames(const Item& it, Frames& fr) {
    std::vector<uint8_t> rgba, rgb, i420, nv12;
    if (!read_file(it.rgba32, rgba) || !read_file(it.rgb24, rgb) || !read_file(it.i420, i420) || !read_file(it.nv12, nv12))
        return;
    fr.raw[RK_RGBA32] = rgba;
    fr.raw[RK_RGB24] = rgb;
    fr.raw[RK_I420] = i420;
    fr.raw[RK_NV12] = nv12;
    const size_t ys = (size_t)it.W * it.H;
    std::vector<uint8_t> stripped((size_t)it.W * it.H * 3u);
    for (size_t i = 0; i < ys; ++i) {
        stripped[3u * i + 0u] = rgba[4u * i + 0u];
        stripped[3u * i + 1u] = rgba[4u * i + 1u];
        stripped[3u * i + 2u] = rgba[4u * i + 2u];
    }
    fr.raw[RK_RGB_STRIPPED] = stripped;
    std::vector<uint8_t> yuva(i420.size() + ys), nv12a(nv12.size() + ys);
    std::memcpy(yuva.data(), i420.data(), i420.size());
    std::memcpy(nv12a.data(), nv12.data(), nv12.size());
    for (size_t i = 0; i < ys; ++i) { yuva[i420.size() + i] = rgba[4u * i + 3u]; nv12a[nv12.size() + i] = rgba[4u * i + 3u]; }
    fr.raw[RK_YUVA420P] = yuva;
    fr.raw[RK_NV12A] = nv12a;
}

static double now_ns() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}
static int pin_cpu(int cpu) {
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu, &set);
    if (sched_setaffinity(0, sizeof set, &set) != 0) return -1;
    return sched_getcpu();
}
static std::string trim(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
    return s;
}
static std::string read_text(const std::string& path) {
    std::ifstream f(path.c_str());
    std::stringstream ss;
    ss << f.rdbuf();
    return trim(ss.str());
}
static std::string loadavg() { return read_text("/proc/loadavg"); }
static std::string cpu_model() {
    std::ifstream f("/proc/cpuinfo");
    std::string line;
    while (std::getline(f, line)) {
        if (line.find("model name") == 0) {
            const size_t p = line.find(':');
            if (p != std::string::npos) return trim(line.substr(p + 1));
        }
    }
    return "unknown";
}
static std::string utc_now() {
    char b[64];
    std::time_t t = std::time(nullptr);
    std::tm tm;
    gmtime_r(&t, &tm);
    std::strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &tm);
    return b;
}
static std::string json_escape(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') { o += "\\n"; continue; }
        o += c;
    }
    return o;
}
static double percentile(std::vector<double> v, double p) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    const double rank = (double)(v.size() - 1) * p;
    const size_t lo = (size_t)rank;
    const size_t hi = std::min(v.size() - 1, lo + 1);
    const double frac = rank - (double)lo;
    return v[lo] * (1.0 - frac) + v[hi] * frac;
}

struct ItemResult {
    size_t item = 0;
    uint64_t bytes = 0;
    qnscan::ScanStats st;
    std::vector<double> samples_ns;
    double median_ns = 0, p95_ns = 0, min_ns = 0, max_ns = 0, mpps = 0;
    bool ok = false;
    bool scalar_ok = false;
    long long verify_failures = 0;
    std::string load_before, load_after;
};
struct StreamResult {
    std::vector<ItemResult> items;
};

static void dump_ref_corpus(const std::string& dir, const std::vector<Item>& items, const std::vector<Frames>& frames) {
    if (::mkdir(dir.c_str(), 0755) != 0 && errno != EEXIST) {
        std::fprintf(stderr, "cannot mkdir %s: %s\n", dir.c_str(), std::strerror(errno));
        return;
    }
    FILE* mf = std::fopen((dir + "/ref_manifest.tsv").c_str(), "wb");
    if (!mf) { std::fprintf(stderr, "cannot write corpus ref manifest\n"); return; }
    std::fprintf(mf, "name\tlayout\tpolicy\twidth\theight\traw\tstream\n");
    long long nstreams = 0;
    for (size_t ii = 0; ii < items.size(); ++ii) {
        const Item& it = items[ii];
        for (int k : {RK_RGBA32, RK_YUVA420P, RK_NV12A}) {
            const std::string rp = dir + "/" + it.name + "__" + raw_name(k) + ".raw";
            if (!write_file(rp, frames[ii].raw[k].data(), frames[ii].raw[k].size())) { std::fprintf(stderr, "raw write failed %s\n", rp.c_str()); }
        }
        for (size_t si = 0; si < kSpecCount; ++si) {
            const Spec& sp = kSpecs[si];
            if (sp.raw_kind != RK_RGBA32 && sp.raw_kind != RK_YUVA420P && sp.raw_kind != RK_NV12A) continue;
            const std::vector<uint8_t>& raw = frames[ii].raw[sp.raw_kind];
            const size_t bound = encode_bound(sp.layout, it.W, it.H);
            std::vector<uint8_t> out(bound, 0xA5u);
            size_t n = 0;
            const int e = encode_frame(sp.layout, raw.data(), it.W, it.H, out.data(), out.size(), &n, sp.policy);
            if (e != DEC_OK) { std::fprintf(stderr, "dump encode failed %s %s\n", it.name.c_str(), sp.id); continue; }
            out.resize(n);
            const std::string spath = dir + "/" + it.name + "__" + raw_name(sp.raw_kind) + "__" + policy_name(sp.policy) + ".qn";
            if (!write_file(spath, out.data(), out.size())) { std::fprintf(stderr, "stream write failed %s\n", spath.c_str()); continue; }
            std::fprintf(mf, "%s\t%d\t%d\t%u\t%u\t%s__%s.raw\t%s__%s__%s.qn\n",
                         it.name.c_str(), sp.layout, sp.policy, it.W, it.H,
                         it.name.c_str(), raw_name(sp.raw_kind), it.name.c_str(), raw_name(sp.raw_kind), policy_name(sp.policy));
            nstreams++;
        }
    }
    std::fclose(mf);
    std::printf("[dump] dir=%s streams=%lld\n", dir.c_str(), nstreams);
    std::fflush(stdout);
}

int main(int argc, char** argv) {
    std::string items_path, root = ".", out_path, dump_dir;
    int cpu = 3, round = 1, samples = 25, warmup = 3;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", a.c_str()); std::exit(2); } return argv[++i]; };
        if (a == "--items") items_path = next();
        else if (a == "--root") root = next();
        else if (a == "--out") out_path = next();
        else if (a == "--dump-dir") dump_dir = next();
        else if (a == "--cpu") cpu = std::atoi(next().c_str());
        else if (a == "--round") round = std::atoi(next().c_str());
        else if (a == "--samples") samples = std::atoi(next().c_str());
        else if (a == "--warmup") warmup = std::atoi(next().c_str());
        else { std::fprintf(stderr, "unknown arg %s\n", a.c_str()); return 2; }
    }
    if (items_path.empty() || out_path.empty()) { std::fprintf(stderr, "--items and --out are required\n"); return 2; }
    std::vector<Item> items = read_items(items_path, root);
    if (items.empty()) { std::fprintf(stderr, "no items read from %s\n", items_path.c_str()); return 2; }
    std::vector<Frames> frames(items.size());
    for (size_t i = 0; i < items.size(); ++i) {
        build_frames(items[i], frames[i]);
        if (frames[i].raw[RK_RGBA32].empty()) { std::fprintf(stderr, "failed to read frames for %s\n", items[i].name.c_str()); return 2; }
    }
    if (!dump_dir.empty()) dump_ref_corpus(dump_dir, items, frames);

    const std::string t_start = utc_now();
    const std::string load_start = loadavg();
    const int pinned = pin_cpu(cpu);
    std::printf("[alpha_bench] round=%d samples=%d warmup=%d cpu=%d pinned=%d items=%zu streams=%zu loadavg=%s\n",
                round, samples, warmup, cpu, pinned, items.size(), kSpecCount, load_start.c_str());
    std::fflush(stdout);

    std::vector<StreamResult> results(kSpecCount);
    const size_t dst_cap_max = (size_t)raw_bytes_for(LAYOUT_RGBA32, 4096, 4096);
    (void)dst_cap_max;
    for (size_t si = 0; si < kSpecCount; ++si) {
        const Spec& sp = kSpecs[si];
        results[si].items.resize(items.size());
        for (size_t ii = 0; ii < items.size(); ++ii) {
            const Item& it = items[ii];
            const std::vector<uint8_t>& raw = frames[ii].raw[sp.raw_kind];
            ItemResult& r = results[si].items[ii];
            r.item = ii;
            r.load_before = loadavg();
            const size_t bound = encode_bound(sp.layout, it.W, it.H);
            std::vector<uint8_t> stream(bound, 0xA5u);
            size_t n = 0;
            const int ee = encode_frame(sp.layout, raw.data(), it.W, it.H, stream.data(), stream.size(), &n, sp.policy);
            if (ee != DEC_OK) { std::fprintf(stderr, "encode failed %s %s\n", it.name.c_str(), sp.id); r.load_after = loadavg(); continue; }
            stream.resize(n);
            r.bytes = n;
            std::vector<qnscan::BlockView> blocks;
            std::string serr;
            const bool sok = qnscan::scan_stream(stream, sp.layout, it.W, it.H, sp.policy, blocks, r.st, serr);
            if (!sok) { std::fprintf(stderr, "scan failed %s %s: %s\n", it.name.c_str(), sp.id, serr.c_str()); r.load_after = loadavg(); continue; }
            const size_t raw_bytes = (size_t)raw_bytes_for(sp.layout, it.W, it.H);
            std::vector<uint8_t> dst(raw_bytes, 0x5Au);
            std::vector<uint8_t> dst_scalar(raw_bytes, 0x5Au);
            const int se = decode_frame(sp.layout, stream.data(), stream.size(), dst_scalar.data(), dst_scalar.size(), it.W, it.H, UNPACK_SCALAR, sp.policy);
            r.scalar_ok = (se == DEC_OK && std::memcmp(dst_scalar.data(), raw.data(), raw_bytes) == 0);
            if (!r.scalar_ok) { std::fprintf(stderr, "scalar verify failed %s %s\n", it.name.c_str(), sp.id); r.verify_failures++; }
            bool good = r.scalar_ok;
            for (int w = 0; w < warmup && good; ++w) {
                const int de = decode_frame(sp.layout, stream.data(), stream.size(), dst.data(), dst.size(), it.W, it.H, UNPACK_SIMD, sp.policy);
                if (de != DEC_OK || std::memcmp(dst.data(), raw.data(), raw_bytes) != 0) good = false;
            }
            if (!good) { r.verify_failures++; r.load_after = loadavg(); continue; }
            r.samples_ns.reserve((size_t)samples);
            for (int s = 0; s < samples; ++s) {
                const double t0 = now_ns();
                const int de = decode_frame(sp.layout, stream.data(), stream.size(), dst.data(), dst.size(), it.W, it.H, UNPACK_SIMD, sp.policy);
                const double t1 = now_ns();
                if (de != DEC_OK || std::memcmp(dst.data(), raw.data(), raw_bytes) != 0) { r.verify_failures++; break; }
                r.samples_ns.push_back(t1 - t0);
            }
            if (r.samples_ns.size() == (size_t)samples) {
                r.median_ns = percentile(r.samples_ns, 0.5);
                r.p95_ns = percentile(r.samples_ns, 0.95);
                r.min_ns = *std::min_element(r.samples_ns.begin(), r.samples_ns.end());
                r.max_ns = *std::max_element(r.samples_ns.begin(), r.samples_ns.end());
                r.mpps = (double)it.pixels / r.median_ns * 1000.0;
                r.ok = true;
            }
            r.load_after = loadavg();
        }
        std::printf("[stream %zu/%zu] %-20s ", si + 1, kSpecCount, sp.id);
        std::fflush(stdout);
        for (size_t ii = 0; ii < items.size(); ++ii) {
            if (ii == 0) std::printf("mpps: ");
            const ItemResult& r = results[si].items[ii];
            std::printf("%s=%.1f ", items[ii].name.c_str(), r.mpps);
        }
        std::printf("\n");
        std::fflush(stdout);
    }
    if (pinned != cpu) std::fprintf(stderr, "warning: pinned cpu %d != requested %d\n", pinned, cpu);
    const std::string load_end = loadavg();
    long long timed_samples = 0, verify_failures = 0;
    for (size_t si = 0; si < kSpecCount; ++si)
        for (size_t ii = 0; ii < items.size(); ++ii) {
            const ItemResult& r = results[si].items[ii];
            timed_samples += (long long)r.samples_ns.size();
            verify_failures += r.verify_failures;
        }

    FILE* f = std::fopen(out_path.c_str(), "wb");
    if (!f) { std::fprintf(stderr, "cannot write %s\n", out_path.c_str()); return 2; }
    std::fprintf(f, "{\n");
    std::fprintf(f, "  \"schema\": \"qoi-next-alpha-bench-v1\",\n");
    std::fprintf(f, "  \"generated_utc\": \"%s\",\n", t_start.c_str());
    std::fprintf(f, "  \"compiler\": \"%s\",\n", json_escape(__VERSION__).c_str());
    std::fprintf(f, "  \"cpu_model\": \"%s\",\n", json_escape(cpu_model()).c_str());
    std::fprintf(f, "  \"cpu_requested\": %d, \"cpu_pinned\": %d,\n", cpu, pinned);
    std::fprintf(f, "  \"round\": %d, \"samples\": %d, \"warmup\": %d,\n", round, samples, warmup);
    std::fprintf(f, "  \"loadavg_start\": \"%s\", \"loadavg_end\": \"%s\",\n", json_escape(load_start).c_str(), json_escape(load_end).c_str());
    std::fprintf(f, "  \"items_count\": %zu, \"streams_count\": %zu, \"timed_samples\": %lld, \"verify_failures\": %lld,\n",
                 items.size(), kSpecCount, timed_samples, verify_failures);
    std::fprintf(f, "  \"streams\": [\n");
    for (size_t si = 0; si < kSpecCount; ++si) {
        const Spec& sp = kSpecs[si];
        std::fprintf(f, "    {\"id\": \"%s\", \"layout\": \"%s\", \"layout_id\": %d, \"policy\": \"%s\", \"policy_id\": %d, \"raw_kind\": \"%s\", \"alpha\": %s, \"items\": [\n",
                     sp.id, layout_name(sp.layout), sp.layout, policy_name(sp.policy), sp.policy, raw_name(sp.raw_kind),
                     layout_alpha(sp.layout) ? "true" : "false");
        for (size_t ii = 0; ii < items.size(); ++ii) {
            const Item& it = items[ii];
            const ItemResult& r = results[si].items[ii];
            std::fprintf(f, "      {\"name\": \"%s\", \"group\": \"%s\", \"category\": \"%s\", \"width\": %u, \"height\": %u, \"pixels\": %llu, \"bytes\": %llu, \"bpp\": %.6f, ",
                         it.name.c_str(), it.group.c_str(), it.category.c_str(), it.W, it.H, (unsigned long long)it.pixels,
                         (unsigned long long)r.bytes, it.pixels ? 8.0 * (double)r.bytes / (double)it.pixels : 0.0);
            std::fprintf(f, "\"tags\": {\"full\": %llu, \"tails\": %llu, \"tail_samples\": %llu, \"run\": %llu, \"diff2\": %llu, \"diff4\": %llu, \"diff5\": %llu, \"raw\": %llu}, ",
                         (unsigned long long)r.st.tags, (unsigned long long)r.st.tails, (unsigned long long)r.st.tail_samples,
                         (unsigned long long)r.st.run, (unsigned long long)r.st.diff2, (unsigned long long)r.st.diff4,
                         (unsigned long long)r.st.diff5, (unsigned long long)r.st.raw);
            std::fprintf(f, "\"scalar_ok\": %s, \"verify_failures\": %lld, \"loadavg_before\": \"%s\", \"loadavg_after\": \"%s\", ",
                         r.scalar_ok ? "true" : "false", r.verify_failures, json_escape(r.load_before).c_str(), json_escape(r.load_after).c_str());
            std::fprintf(f, "\"dec\": {\"ok\": %s, \"median_ns\": %.1f, \"p95_ns\": %.1f, \"min_ns\": %.1f, \"max_ns\": %.1f, \"mpps\": %.4f, \"samples_ns\": [",
                         r.ok ? "true" : "false", r.median_ns, r.p95_ns, r.min_ns, r.max_ns, r.mpps);
            for (size_t k = 0; k < r.samples_ns.size(); ++k) std::fprintf(f, "%s%.1f", k ? ", " : "", r.samples_ns[k]);
            std::fprintf(f, "]}}%s\n", ii + 1 < items.size() ? "," : "");
        }
        std::fprintf(f, "    ]}%s\n", si + 1 < kSpecCount ? "," : "");
    }
    std::fprintf(f, "  ]\n}\n");
    std::fclose(f);
    std::printf("[alpha_bench] out=%s round=%d timed_samples=%lld verify_failures=%lld loadavg_end=%s\n",
                out_path.c_str(), round, timed_samples, verify_failures, load_end.c_str());
    return verify_failures == 0 ? 0 : 1;
}
