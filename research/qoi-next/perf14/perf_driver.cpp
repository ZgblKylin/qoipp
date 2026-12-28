// perf14 scalar measurement driver: plugin loading, dual allocation modes, validation, randomized interleaving, raw samples.
// Compiled with g++ -O2 -std=c++14; single-threaded; timed codec calls are in-memory.
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <fstream>
#include <memory>
#include <random>
#include <sched.h>
#include <string>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#include <vector>
#ifdef __linux__
#include <linux/perf_event.h>
#endif
#include "plugins/perf_plugin.h"

namespace {
const char* kFmtNames[4] = {"rgb24", "rgba32", "i420", "yuva420p"};
struct Item {
    std::string id, layout, stratum, category, raw_path, raw_sha;
    uint32_t w = 0, h = 0;
    size_t raw_bytes = 0;
    std::vector<uint8_t> raw;
};
using EncodeFn = int (*)(const uint8_t*, size_t, uint32_t, uint32_t, int, void**, size_t*);
using DecodeFn = int (*)(const uint8_t*, size_t, uint32_t, uint32_t, int, size_t, void**, size_t*);
using FreeFn = void (*)(void*);
using MaskFn = int (*)(void);
using StrFn = const char* (*)(void);
using PrepareFn = int (*)(const uint8_t*, size_t, uint32_t, uint32_t, int, uint8_t**, size_t*);
using EncodeIntoFn = int (*)(const uint8_t*, size_t, uint32_t, uint32_t, int, uint8_t*, size_t, uint8_t*, size_t, size_t*);
using DecodeIntoFn = int (*)(const uint8_t*, size_t, uint32_t, uint32_t, int, size_t, uint8_t*, size_t, uint8_t*, size_t, size_t*);
using CountersFn = size_t (*)(uint64_t*, size_t);
using ResetFn = void (*)(void);
struct Plugin {
    std::string label, path, pname, info;
    void* handle = nullptr;
    EncodeFn encode = nullptr;
    DecodeFn decode = nullptr;
    FreeFn freefn = nullptr;
    MaskFn maskfn = nullptr;
    PrepareFn prepare = nullptr;
    EncodeIntoFn encode_into = nullptr;
    DecodeIntoFn decode_into = nullptr;
    CountersFn counters = nullptr;
    ResetFn reset_counters = nullptr;
    int mask = 0;
    std::vector<std::vector<uint8_t>> prepared;
    std::vector<size_t> prepared_sizes;
    std::vector<std::vector<uint8_t>> streams;
};
struct Job { int plugin; int mode; int op; }; // mode 0=public, 1=prealloc; op 0=encode, 1=decode
struct Sample {
    int round, order, plugin, mode, op;
    uint64_t passes, total_bytes, elapsed_ns, instructions, cycles, hw_ok;
    int cpu;
};
struct VerifyRow {
    std::string label, pname, item, dump_path;
    uint32_t w = 0, h = 0; int fmt = 0;
    size_t raw_bytes = 0, prepared_bytes = 0, stream_bytes = 0;
    int own_public_ok = 0, own_prealloc_ok = -1, cross_ok = 0;
};
struct HwCounters {
    int fd_ins = -1, fd_cyc = -1;
    bool requested = false;
    bool available = false;
#ifdef __linux__
    int open_one(uint32_t config) {
        struct perf_event_attr a;
        memset(&a, 0, sizeof a);
        a.type = PERF_TYPE_HARDWARE; a.size = sizeof a; a.config = config;
        a.exclude_kernel = 1; a.exclude_hv = 1;
        return (int)syscall(__NR_perf_event_open, &a, 0, -1, -1, 0);
    }
#endif
    void init(bool want) {
        requested = want;
#ifdef __linux__
        if (!want) return;
        fd_ins = open_one(PERF_COUNT_HW_INSTRUCTIONS);
        fd_cyc = open_one(PERF_COUNT_HW_CPU_CYCLES);
        available = (fd_ins >= 0 && fd_cyc >= 0);
        std::fprintf(stderr, "hw counters requested: instr_fd=%d cycles_fd=%d available=%d\n", fd_ins, fd_cyc, available ? 1 : 0);
#else
        available = false;
#endif
    }
    void arm() {
#ifdef __linux__
        if (!available) return;
        ioctl(fd_ins, PERF_EVENT_IOC_RESET, 0); ioctl(fd_cyc, PERF_EVENT_IOC_RESET, 0);
        ioctl(fd_ins, PERF_EVENT_IOC_ENABLE, 0); ioctl(fd_cyc, PERF_EVENT_IOC_ENABLE, 0);
#endif
    }
    void read(uint64_t& ins, uint64_t& cyc, uint64_t& ok) {
        ins = 0; cyc = 0; ok = 0;
#ifdef __linux__
        if (!available) return;
        ioctl(fd_ins, PERF_EVENT_IOC_DISABLE, 0); ioctl(fd_cyc, PERF_EVENT_IOC_DISABLE, 0);
        uint64_t a = 0, b = 0;
        ssize_t ra = ::read(fd_ins, &a, sizeof a), rb = ::read(fd_cyc, &b, sizeof b);
        if (ra == (ssize_t)sizeof a && rb == (ssize_t)sizeof b) { ins = a; cyc = b; ok = 1; }
#endif
    }
};
static uint64_t now_ns() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}
static std::vector<std::string> split_tab(const std::string& s) {
    std::vector<std::string> out; size_t p = 0;
    for (;;) { size_t q = s.find('\t', p); if (q == std::string::npos) { out.push_back(s.substr(p)); break; } out.push_back(s.substr(p, q - p)); p = q + 1; }
    return out;
}
static std::vector<std::string> split_chars(const std::string& s, char c) {
    std::vector<std::string> out; size_t p = 0;
    for (;;) { size_t q = s.find(c, p); if (q == std::string::npos) { out.push_back(s.substr(p)); break; } out.push_back(s.substr(p, q - p)); p = q + 1; }
    return out;
}
static bool mkdir_p(const std::string& path) {
    if (path.empty()) return false;
    std::string cur;
    for (size_t i = 0; i < path.size(); ++i) {
        cur.push_back(path[i]);
        if (path[i] == '/' || i + 1 == path.size()) {
            if (cur == "/" || cur.empty()) continue;
            if (mkdir(cur.c_str(), 0777) != 0 && errno != EEXIST) return false;
        }
    }
    return true;
}
static bool load_manifest(const std::string& path, int fmt, std::vector<Item>& items, size_t& raw_total) {
    std::ifstream in(path);
    if (!in) { std::fprintf(stderr, "cannot open manifest %s\n", path.c_str()); return false; }
    std::string line;
    if (!std::getline(in, line)) return false;
    std::vector<std::string> hdr = split_tab(line);
    int c_id=-1,c_layout=-1,c_stratum=-1,c_category=-1,c_w=-1,c_h=-1,c_path=-1,c_bytes=-1,c_sha=-1;
    for (size_t i = 0; i < hdr.size(); ++i) {
        if (hdr[i]=="id") c_id=(int)i; else if (hdr[i]=="layout") c_layout=(int)i; else if (hdr[i]=="stratum") c_stratum=(int)i;
        else if (hdr[i]=="category") c_category=(int)i; else if (hdr[i]=="width") c_w=(int)i; else if (hdr[i]=="height") c_h=(int)i;
        else if (hdr[i]=="raw_path") c_path=(int)i; else if (hdr[i]=="raw_bytes") c_bytes=(int)i; else if (hdr[i]=="raw_sha256") c_sha=(int)i;
    }
    if (c_id<0||c_layout<0||c_w<0||c_h<0||c_path<0||c_bytes<0) { std::fprintf(stderr, "manifest header missing columns\n"); return false; }
    raw_total = 0;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::vector<std::string> f = split_tab(line);
        if ((int)f.size() <= std::max(std::max(c_path, c_bytes), std::max(c_w, c_h))) { std::fprintf(stderr, "bad manifest row\n"); return false; }
        Item it;
        it.id=f[c_id]; it.layout=f[c_layout]; it.stratum=c_stratum>=0?f[c_stratum]:""; it.category=c_category>=0?f[c_category]:"";
        it.w=(uint32_t)std::strtoul(f[c_w].c_str(),nullptr,10); it.h=(uint32_t)std::strtoul(f[c_h].c_str(),nullptr,10);
        it.raw_bytes=(size_t)std::strtoull(f[c_bytes].c_str(),nullptr,10); it.raw_path=f[c_path]; it.raw_sha=c_sha>=0?f[c_sha]:"";
        if (it.layout != kFmtNames[fmt]) { std::fprintf(stderr, "manifest layout %s != --format %s at %s\n", it.layout.c_str(), kFmtNames[fmt], it.id.c_str()); return false; }
        std::ifstream rf(it.raw_path, std::ios::binary);
        if (!rf) { std::fprintf(stderr, "cannot open raw %s\n", it.raw_path.c_str()); return false; }
        rf.seekg(0, std::ios::end); std::streamoff sz = rf.tellg(); rf.seekg(0, std::ios::beg);
        if (sz < 0 || (size_t)sz != it.raw_bytes) { std::fprintf(stderr, "raw size mismatch %s: %lld vs %zu\n", it.id.c_str(), (long long)sz, it.raw_bytes); return false; }
        it.raw.resize(it.raw_bytes);
        if (it.raw_bytes && !rf.read((char*)it.raw.data(), (std::streamsize)it.raw_bytes)) { std::fprintf(stderr, "raw read failed %s\n", it.id.c_str()); return false; }
        raw_total += it.raw_bytes; items.push_back(std::move(it));
    }
    return !items.empty();
}
static bool load_plugin(const std::string& spec, Plugin& p, bool need_prealloc) {
    size_t pos = spec.find(':');
    if (pos == std::string::npos) { std::fprintf(stderr, "--plugin expects PATH:LABEL\n"); return false; }
    p.path = spec.substr(0, pos); p.label = spec.substr(pos + 1);
    p.handle = dlopen(p.path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!p.handle) { std::fprintf(stderr, "dlopen %s failed: %s\n", p.path.c_str(), dlerror()); return false; }
    auto sym = [&](const char* n) -> void* { return dlsym(p.handle, n); };
    p.maskfn = (MaskFn)sym("p14_mask");
    p.encode = (EncodeFn)sym("p14_encode");
    p.decode = (DecodeFn)sym("p14_decode");
    p.freefn = (FreeFn)sym("p14_free");
    p.prepare = (PrepareFn)sym("p14_prepare");
    p.encode_into = (EncodeIntoFn)sym("p14_encode_into");
    p.decode_into = (DecodeIntoFn)sym("p14_decode_into");
    p.counters = (CountersFn)sym("p14_counters");
    p.reset_counters = (ResetFn)sym("p14_counters_reset");
    StrFn namefn = (StrFn)sym("p14_name");
    StrFn infofn = (StrFn)sym("p14_info");
    if (!p.maskfn || !p.encode || !p.decode || !p.freefn) { std::fprintf(stderr, "plugin %s missing required symbols\n", p.path.c_str()); return false; }
    if (need_prealloc && (!p.encode_into || !p.decode_into)) { std::fprintf(stderr, "plugin %s lacks prealloc symbols\n", p.path.c_str()); return false; }
    p.mask = p.maskfn(); p.pname = namefn ? namefn() : p.label; p.info = infofn ? infofn() : "";
    return true;
}
} // namespace

int main(int argc, char** argv) {
    std::string manifest, out_path, verify_path, meta_path, dump_dir, ops_s = "encode,decode", time_labels_s, cross_label, cross_labels_s, dump_labels_s, count_out, sizes_out, modes_s = "public,prealloc";
    int fmt = -1, samples = 9, cpu = -1, seed = 1400;
    long target_ms = 400, warmup_ms = 400;
    bool want_counters = false, no_verify = false;
    std::vector<std::string> plugin_specs;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto need = [&]() -> std::string { if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", a.c_str()); std::exit(2); } return argv[++i]; };
        if (a == "--manifest") manifest = need();
        else if (a == "--format") { std::string s = need(); fmt = -1; for (int k = 0; k < 4; ++k) if (s == kFmtNames[k] || (k==0 && s=="rgb") || (k==1 && s=="rgba") || (k==3 && s=="yuva")) fmt = k; }
        else if (a == "--plugin") plugin_specs.push_back(need());
        else if (a == "--ops") ops_s = need();
        else if (a == "--modes") modes_s = need();
        else if (a == "--time-labels") time_labels_s = need();
        else if (a == "--dump-labels") dump_labels_s = need();
        else if (a == "--cross-decoder") cross_label = need();
        else if (a == "--cross-labels") cross_labels_s = need();
        else if (a == "--samples") samples = std::atoi(need().c_str());
        else if (a == "--target-ms") target_ms = std::atol(need().c_str());
        else if (a == "--warmup-ms") warmup_ms = std::atol(need().c_str());
        else if (a == "--seed") seed = std::atoi(need().c_str());
        else if (a == "--out") out_path = need();
        else if (a == "--verify-out") verify_path = need();
        else if (a == "--meta-out") meta_path = need();
        else if (a == "--dump-dir") dump_dir = need();
        else if (a == "--count-out") count_out = need();
        else if (a == "--sizes-out") sizes_out = need();
        else if (a == "--no-verify") no_verify = true;
        else if (a == "--hw-counters") want_counters = true;
        else if (a == "--cpu") cpu = std::atoi(need().c_str());
        else if (a == "--help") { std::printf("perf_driver --manifest TSV --format rgb|rgba|i420|yuva --plugin PATH:LABEL ... [--ops encode,decode] [--modes public,prealloc] [--samples N --target-ms MS --warmup-ms MS --seed N --out CSV --verify-out CSV --meta-out TSV --dump-dir DIR --dump-labels a,b --count-out CSV --hw-counters --time-labels a,b --cross-decoder LABEL --cpu N]\n"); return 0; }
        else { std::fprintf(stderr, "unknown arg %s\n", a.c_str()); return 2; }
    }
    if (manifest.empty() || fmt < 0 || plugin_specs.empty()) { std::fprintf(stderr, "need --manifest --format --plugin\n"); return 2; }
    std::vector<int> modes;
    for (const std::string& m : split_chars(modes_s, ',')) {
        if (m == "public") modes.push_back(0); else if (m == "prealloc") modes.push_back(1);
        else { std::fprintf(stderr, "unknown mode %s\n", m.c_str()); return 2; }
    }
    if (modes.empty()) { std::fprintf(stderr, "no modes\n"); return 2; }
    bool need_prealloc = std::find(modes.begin(), modes.end(), 1) != modes.end();
    if (cpu >= 0) {
        cpu_set_t set; CPU_ZERO(&set); CPU_SET(cpu, &set);
        if (sched_setaffinity(0, sizeof(set), &set) != 0) { std::fprintf(stderr, "sched_setaffinity cpu %d failed: %s\n", cpu, std::strerror(errno)); return 3; }
    }
    std::vector<Item> items; size_t raw_total = 0;
    if (!load_manifest(manifest, fmt, items, raw_total)) return 4;
    std::vector<Plugin> plugins(plugin_specs.size());
    for (size_t i = 0; i < plugin_specs.size(); ++i) {
        if (!load_plugin(plugin_specs[i], plugins[i], need_prealloc)) return 5;
        for (size_t j = 0; j < i; ++j) if (plugins[j].label == plugins[i].label) { std::fprintf(stderr, "duplicate plugin label %s\n", plugins[i].label.c_str()); return 5; }
    }
    int cross_idx = -1;
    if (!cross_label.empty()) { for (size_t i = 0; i < plugins.size(); ++i) if (plugins[i].label == cross_label) cross_idx = (int)i; if (cross_idx < 0) { std::fprintf(stderr, "cross decoder label not loaded\n"); return 5; } }
    std::fprintf(stderr, "manifest=%s fmt=%s items=%zu raw_bytes=%zu cpu=%d modes=%s\n", manifest.c_str(), kFmtNames[fmt], items.size(), raw_total, sched_getcpu(), modes_s.c_str());
    if (!dump_dir.empty() && !mkdir_p(dump_dir)) { std::fprintf(stderr, "cannot create dump dir\n"); return 6; }
    size_t max_raw = 0; for (const Item& it : items) if (it.raw_bytes > max_raw) max_raw = it.raw_bytes;
    if (max_raw > (SIZE_MAX - (1u << 20)) / 4u) { std::fprintf(stderr, "shared buffer bound overflow\n"); return 6; }
    size_t shared_cap = max_raw * 4u + (1u << 20);
    std::unique_ptr<uint8_t[]> shared_out;
    std::unique_ptr<uint8_t[]> shared_ws;
    if (need_prealloc) { shared_out.reset(new uint8_t[shared_cap]); shared_ws.reset(new uint8_t[shared_cap]); }
    std::vector<std::string> time_labels = time_labels_s.empty() ? std::vector<std::string>() : split_chars(time_labels_s, ',');
    std::vector<std::string> dump_labels = dump_labels_s.empty() ? std::vector<std::string>() : split_chars(dump_labels_s, ',');
    auto want_time = [&](const std::string& label) { if (time_labels.empty()) return true; return std::find(time_labels.begin(), time_labels.end(), label) != time_labels.end(); };
    auto want_dump = [&](const std::string& label) { if (dump_dir.empty()) return false; if (dump_labels.empty()) return true; return std::find(dump_labels.begin(), dump_labels.end(), label) != dump_labels.end(); };
    std::vector<std::string> cross_labels = cross_labels_s.empty() ? std::vector<std::string>() : split_chars(cross_labels_s, ',');
    auto want_cross = [&](const std::string& label) { if (cross_labels.empty()) return true; return std::find(cross_labels.begin(), cross_labels.end(), label) != cross_labels.end(); };
    std::vector<VerifyRow> vrows;
    for (Plugin& p : plugins) {
        if (!(p.mask & (1 << fmt)) || !(p.mask & (1 << (fmt + 4)))) { std::fprintf(stderr, "plugin %s lacks encode/decode support for %s\n", p.label.c_str(), kFmtNames[fmt]); return 7; }
        if (p.prepare) {
            p.prepared.resize(items.size()); p.prepared_sizes.assign(items.size(), 0);
            for (size_t i = 0; i < items.size(); ++i) {
                uint8_t* buf = nullptr; size_t n = 0;
                int r = p.prepare(items[i].raw.data(), items[i].raw_bytes, items[i].w, items[i].h, fmt, &buf, &n);
                if (r != 0 || !buf || n == 0) { std::fprintf(stderr, "prepare failed %s %s r=%d size=%zu\n", p.label.c_str(), items[i].id.c_str(), r, n); return 8; }
                p.prepared[i].assign(buf, buf + n); p.prepared_sizes[i] = n; p.freefn(buf);
            }
        }
        p.streams.resize(items.size());
        std::string sub; if (want_dump(p.label)) { sub = dump_dir + "/" + p.label; if (!mkdir_p(sub)) return 9; }
        for (size_t i = 0; i < items.size(); ++i) {
            const Item& it = items[i];
            const std::vector<uint8_t>& expected = p.prepare ? p.prepared[i] : it.raw;
            const uint8_t* input = p.prepare ? p.prepared[i].data() : it.raw.data();
            size_t input_size = p.prepare ? p.prepared_sizes[i] : it.raw_bytes;
            void* out = nullptr; size_t pub_n = 0;
            int r = p.encode(input, input_size, it.w, it.h, fmt, &out, &pub_n);
            if (r != 0 || !out || pub_n == 0) { std::fprintf(stderr, "public encode failed %s %s r=%d n=%zu\n", p.label.c_str(), it.id.c_str(), r, pub_n); return 10; }
            std::vector<uint8_t> pub_stream((const uint8_t*)out, (const uint8_t*)out + pub_n); p.freefn(out);
            int own_public_ok = 1, own_prealloc_ok = -1;
            for (int mode : modes) {
                if (no_verify) break;
                if (mode == 0) {
                    void* dout = nullptr; size_t dn = 0;
                    r = p.decode(pub_stream.data(), pub_stream.size(), it.w, it.h, fmt, expected.size(), &dout, &dn);
                    bool ok = (r == 0 && dout && dn == expected.size() && std::memcmp(dout, expected.data(), expected.size()) == 0);
                    if (dout) p.freefn(dout);
                    own_public_ok = ok ? 1 : 0;
                    if (!ok) { std::fprintf(stderr, "public decode failed %s %s r=%d dn=%zu exp=%zu\n", p.label.c_str(), it.id.c_str(), r, dn, expected.size()); return 11; }
                } else {
                    size_t n = 0;
                    r = p.encode_into(input, input_size, it.w, it.h, fmt, shared_out.get(), shared_cap, shared_ws.get(), shared_cap, &n);
                    if (r != 0 || n != pub_n || std::memcmp(shared_out.get(), pub_stream.data(), pub_n) != 0) { std::fprintf(stderr, "prealloc encode mismatch %s %s r=%d n=%zu pub=%zu\n", p.label.c_str(), it.id.c_str(), r, n, pub_n); return 11; }
                    size_t dn = 0;
                    r = p.decode_into(pub_stream.data(), pub_stream.size(), it.w, it.h, fmt, expected.size(), shared_out.get(), shared_cap, shared_ws.get(), shared_cap, &dn);
                    bool ok = (r == 0 && dn == expected.size() && std::memcmp(shared_out.get(), expected.data(), expected.size()) == 0);
                    own_prealloc_ok = ok ? 1 : 0;
                    if (!ok) { std::fprintf(stderr, "prealloc decode failed %s %s r=%d dn=%zu exp=%zu\n", p.label.c_str(), it.id.c_str(), r, dn, expected.size()); return 11; }
                }
            }
            bool cross_ok = false;
            if (!no_verify && cross_idx >= 0 && want_cross(p.label)) {
                Plugin& cp = plugins[(size_t)cross_idx];
                void* cout = nullptr; size_t cn = 0;
                int cr = cp.decode(pub_stream.data(), pub_stream.size(), it.w, it.h, fmt, it.raw_bytes, &cout, &cn);
                cross_ok = (cr == 0 && cout && cn == it.raw_bytes && std::memcmp(cout, it.raw.data(), it.raw_bytes) == 0);
                if (cout) cp.freefn(cout);
                if (!cross_ok) { std::fprintf(stderr, "cross decode failed %s -> %s %s cr=%d cn=%zu\n", p.label.c_str(), cp.label.c_str(), it.id.c_str(), cr, cn); return 12; }
            }
            std::string dump_path;
            if (want_dump(p.label)) {
                dump_path = sub + "/" + it.id + ".stream";
                std::ofstream df(dump_path, std::ios::binary);
                if (!df || !df.write((const char*)pub_stream.data(), (std::streamsize)pub_stream.size())) { std::fprintf(stderr, "dump failed %s\n", dump_path.c_str()); return 13; }
            }
            p.streams[i] = std::move(pub_stream);
            VerifyRow vr; vr.label=p.label; vr.pname=p.pname; vr.item=it.id; vr.w=it.w; vr.h=it.h; vr.fmt=fmt;
            vr.raw_bytes=it.raw_bytes; vr.prepared_bytes=expected.size(); vr.stream_bytes=p.streams[i].size();
            vr.own_public_ok=own_public_ok; vr.own_prealloc_ok=own_prealloc_ok; vr.cross_ok=cross_ok?1:0; vr.dump_path=dump_path;
            vrows.push_back(std::move(vr));
        }
        uint64_t stab=0; for (auto& v : p.streams) stab += v.size();
        std::fprintf(stderr, "validated label=%s plugin=%s items=%zu stream_bytes=%llu%s\n", p.label.c_str(), p.pname.c_str(), items.size(), (unsigned long long)stab, (cross_idx>=0 && want_cross(p.label)) ? " cross_decode=OK" : "");
    }
    if (!sizes_out.empty()) {
        FILE* f = std::fopen(sizes_out.c_str(), "wb"); if (!f) return 14;
        std::fprintf(f, "label,item,stream_bytes\n");
        for (const Plugin& p : plugins) for (size_t i = 0; i < items.size(); ++i)
            std::fprintf(f, "%s,%s,%zu\n", p.label.c_str(), items[i].id.c_str(), p.streams[i].size());
        std::fclose(f);
    }
    if (!verify_path.empty()) {
        FILE* f = std::fopen(verify_path.c_str(), "wb"); if (!f) { std::fprintf(stderr, "cannot open verify csv\n"); return 14; }
        std::fprintf(f, "label,plugin_name,item,width,height,fmt,raw_bytes,prepared_bytes,stream_bytes,own_public_ok,own_prealloc_ok,cross_decode_ok,dump_path\n");
        for (const VerifyRow& v : vrows) std::fprintf(f, "%s,%s,%s,%u,%u,%s,%zu,%zu,%zu,%d,%d,%d,%s\n", v.label.c_str(), v.pname.c_str(), v.item.c_str(), v.w, v.h, kFmtNames[v.fmt], v.raw_bytes, v.prepared_bytes, v.stream_bytes, v.own_public_ok, v.own_prealloc_ok, v.cross_ok, v.dump_path.c_str());
        std::fclose(f);
    }
    if (!meta_path.empty()) {
        FILE* f = std::fopen(meta_path.c_str(), "wb"); if (!f) return 14;
        std::fprintf(f, "label\tplugin_path\tplugin_name\tmask\tprepare\tprealloc\tinfo\n");
        for (const Plugin& p : plugins) std::fprintf(f, "%s\t%s\t%s\t0x%02X\t%d\t%d\t%s\n", p.label.c_str(), p.path.c_str(), p.pname.c_str(), p.mask, p.prepare ? 1 : 0, p.encode_into ? 1 : 0, p.info.c_str());
        std::fclose(f);
    }
    if (!count_out.empty()) {
        FILE* f = std::fopen(count_out.c_str(), "wb"); if (!f) return 14;
        std::fprintf(f, "label,item,blocks,left_checks,left_skips,left_evals,up_checks,up_skips,up_evals,gap8_emits\n");
        for (Plugin& p : plugins) {
            if (!p.counters || !p.reset_counters) continue;
            for (size_t i = 0; i < items.size(); ++i) {
                const Item& it = items[i];
                const uint8_t* input = p.prepare ? p.prepared[i].data() : it.raw.data();
                size_t input_size = p.prepare ? p.prepared_sizes[i] : it.raw_bytes;
                uint64_t vals[8] = {0,0,0,0,0,0,0,0};
                void* out = nullptr; size_t n = 0;
                p.reset_counters();
                int r = p.encode(input, input_size, it.w, it.h, fmt, &out, &n);
                if (r != 0 || !out) { std::fprintf(stderr, "counter encode failed %s %s\n", p.label.c_str(), it.id.c_str()); return 15; }
                p.freefn(out);
                p.counters(vals, 8);
                std::fprintf(f, "%s,%s,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu\n", p.label.c_str(), it.id.c_str(), (unsigned long long)vals[0], (unsigned long long)vals[1], (unsigned long long)vals[2], (unsigned long long)vals[3], (unsigned long long)vals[4], (unsigned long long)vals[5], (unsigned long long)vals[6], (unsigned long long)vals[7]);
            }
        }
        std::fclose(f);
    }
    if (samples <= 0) { std::fprintf(stderr, "verification-only run (samples=%d)\n", samples); return 0; }
    std::vector<std::string> ops = split_chars(ops_s, ',');
    std::vector<Job> jobs;
    for (size_t pi = 0; pi < plugins.size(); ++pi) {
        if (!want_time(plugins[pi].label)) continue;
        for (const std::string& op : ops) {
            if (op != "encode" && op != "decode") { std::fprintf(stderr, "unknown op %s\n", op.c_str()); return 2; }
            for (int mode : modes) jobs.push_back({(int)pi, mode, op == "encode" ? 0 : 1});
        }
    }
    if (jobs.empty()) { std::fprintf(stderr, "no timed jobs selected\n"); return 2; }
    uint64_t target_ns = (uint64_t)(target_ms > 0 ? target_ms : 1) * 1000000ull;
    uint64_t warm_ns = (uint64_t)(warmup_ms > 0 ? warmup_ms : 0) * 1000000ull;
    HwCounters hw; hw.init(want_counters);
    auto do_pass = [&](const Job& job) -> bool {
        Plugin& p = plugins[(size_t)job.plugin];
        if (job.op == 0) {
            for (size_t i = 0; i < items.size(); ++i) {
                const Item& it = items[i];
                const uint8_t* input = p.prepare ? p.prepared[i].data() : it.raw.data();
                size_t input_size = p.prepare ? p.prepared_sizes[i] : it.raw_bytes;
                int r; size_t n = 0;
                if (job.mode == 0) {
                    void* out = nullptr;
                    r = p.encode(input, input_size, it.w, it.h, fmt, &out, &n);
                    if (r != 0 || !out) { std::fprintf(stderr, "timed public encode failed %s %s r=%d\n", p.label.c_str(), it.id.c_str(), r); return false; }
                    p.freefn(out);
                } else {
                    r = p.encode_into(input, input_size, it.w, it.h, fmt, shared_out.get(), shared_cap, shared_ws.get(), shared_cap, &n);
                    if (r != 0 || n == 0) { std::fprintf(stderr, "timed prealloc encode failed %s %s r=%d\n", p.label.c_str(), it.id.c_str(), r); return false; }
                }
            }
        } else {
            for (size_t i = 0; i < items.size(); ++i) {
                const Item& it = items[i];
                const std::vector<uint8_t>& s = p.streams[i];
                size_t expected = p.prepare ? p.prepared_sizes[i] : it.raw_bytes;
                int r; size_t n = 0;
                if (job.mode == 0) {
                    void* out = nullptr;
                    r = p.decode(s.data(), s.size(), it.w, it.h, fmt, expected, &out, &n);
                    if (r != 0 || !out) { std::fprintf(stderr, "timed public decode failed %s %s r=%d\n", p.label.c_str(), it.id.c_str(), r); return false; }
                    p.freefn(out);
                } else {
                    r = p.decode_into(s.data(), s.size(), it.w, it.h, fmt, expected, shared_out.get(), shared_cap, shared_ws.get(), shared_cap, &n);
                    if (r != 0 || n != expected) { std::fprintf(stderr, "timed prealloc decode failed %s %s r=%d n=%zu exp=%zu\n", p.label.c_str(), it.id.c_str(), r, n, expected); return false; }
                }
            }
        }
        return true;
    };
    for (const Job& job : jobs) {
        if (warm_ns > 0) {
            uint64_t t0 = now_ns();
            do { if (!do_pass(job)) return 20; } while (now_ns() - t0 < warm_ns);
        } else { if (!do_pass(job)) return 20; }
    }
    std::vector<Sample> rows; rows.reserve((size_t)samples * jobs.size());
    std::mt19937_64 rng((uint64_t)(uint32_t)seed);
    std::vector<int> order(jobs.size()); for (size_t i = 0; i < order.size(); ++i) order[i] = (int)i;
    for (int round = 0; round < samples; ++round) {
        std::shuffle(order.begin(), order.end(), rng);
        for (size_t oi = 0; oi < order.size(); ++oi) {
            const Job& job = jobs[(size_t)order[oi]];
            Plugin& p = plugins[(size_t)job.plugin];
            uint64_t passes = 0, ins = 0, cyc = 0, hok = 0;
            hw.arm();
            uint64_t t0 = now_ns(), t1 = t0;
            do {
                if (!do_pass(job)) return 21;
                ++passes;
                t1 = now_ns();
            } while (t1 - t0 < target_ns);
            hw.read(ins, cyc, hok);
            Sample s; s.round = round; s.order = (int)oi; s.plugin = (int)(&p - plugins.data()); s.mode = job.mode; s.op = job.op;
            s.passes = passes; s.total_bytes = passes * (uint64_t)raw_total; s.elapsed_ns = t1 - t0;
            s.instructions = ins; s.cycles = cyc; s.hw_ok = hok; s.cpu = sched_getcpu();
            rows.push_back(s);
            (void)p;
        }
    }
    if (!out_path.empty()) {
        FILE* f = std::fopen(out_path.c_str(), "wb"); if (!f) { std::fprintf(stderr, "cannot open sample csv\n"); return 22; }
        std::fprintf(f, "round,order,label,mode,op,format,passes,items,raw_bytes_per_pass,total_bytes,elapsed_ns,mbps,instructions,cycles,hw_ok,cpu,seed,target_ms,warmup_ms\n");
        for (const Sample& s : rows) {
            const Plugin& p = plugins[(size_t)s.plugin];
            double mbps = (double)s.total_bytes * 1000.0 / (double)s.elapsed_ns;
            std::fprintf(f, "%d,%d,%s,%s,%s,%s,%llu,%zu,%zu,%llu,%llu,%.6f,%llu,%llu,%llu,%d,%d,%ld,%ld\n",
                s.round, s.order, p.label.c_str(), s.mode == 0 ? "public" : "prealloc", s.op == 0 ? "encode" : "decode", kFmtNames[fmt],
                (unsigned long long)s.passes, items.size(), raw_total, (unsigned long long)s.total_bytes,
                (unsigned long long)s.elapsed_ns, mbps, (unsigned long long)s.instructions, (unsigned long long)s.cycles,
                (unsigned long long)s.hw_ok, s.cpu, seed, target_ms, warmup_ms);
        }
        std::fclose(f);
    }
    std::fprintf(stderr, "measurement done rows=%zu jobs=%zu samples=%d target_ms=%ld warmup_ms=%ld seed=%d\n", rows.size(), jobs.size(), samples, target_ms, warmup_ms, seed);
    return 0;
}