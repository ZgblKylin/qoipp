// QOI Next round-6 integrate-alpha microbenchmark (C++14, WSL x86-64).
//
// Same-process comparison of
//   ours      = merged canonical decoder (qnint, qn_int_decode.hpp)
//   alpha_old = untouched round-5 alpha decoder (qnalpha_ref)
//   geom_old  = untouched round-5 geometry decoder (qngeom_ref, alpha=0 only)
//   memcpy    = control copy of the raw frame (logical bandwidth reference)
// for generated photo/ui/gradient/noise, real win_img28/win_img0 NV12, the
// 1200x800 syn_chart_vector, the 15 alpha corpus items (RGBA32/YUVA420P/
// NV12A with I420/NV12 alpha=0 controls), and six odd-size corpus items
// with constructed full-resolution A (A=Y for YUVA/NV12A).
//
// Every warmup and timed decode is byte-verified against raw.  Metrics:
// CLOCK_MONOTONIC_RAW ns median/P5/P95, pixels/s, perf_event_open cycles/
// instructions/branches/branch-misses per raw byte, and logical memory
// bandwidth (decode: stream read + raw write; memcpy: raw read + raw write).
//
// Usage: integrate_alpha_bench --out results/round1.json --suite all|main|alpha|odd
//        --cpu 6 --round 1 --samples 25 --warmup 3 --root . --data-dir bin/qoi-next-research/data
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <sched.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <linux/perf_event.h>
#include <x86intrin.h>

#include "qn_int_encode.hpp"
#include "qn_int_decode.hpp"
#include "qnalpha_ref_encode.hpp"
#include "qnalpha_ref_decode.hpp"
#include "qngeom_ref_encode.hpp"
#include "qngeom_ref_decode.hpp"
#include "qoypp_bench_image.hpp"

namespace qni = qnint;

static void fail(const std::string& msg) { std::fprintf(stderr, "integrate_alpha_bench: %s\n", msg.c_str()); std::exit(1); }
static double now_raw_ns() { struct timespec ts; if (clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) fail("clock_gettime"); return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec; }
static uint64_t rdtscp_now() { unsigned aux = 0; _mm_lfence(); return (uint64_t)__rdtscp(&aux); }
static void sleep_ms(int ms) { struct timespec ts; ts.tv_sec = ms / 1000; ts.tv_nsec = (long)(ms % 1000) * 1000000L; while (nanosleep(&ts, &ts) != 0 && errno == EINTR) {} }
static double median_sorted(const std::vector<double>& v) { if (v.empty()) return 0.0; const size_t n = v.size(); return (n % 2 == 1) ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]); }
static double percentile_sorted(const std::vector<double>& v, double p) { if (v.empty()) return 0.0; const double idx = p * (double)(v.size() - 1); const size_t lo = (size_t)idx; const size_t hi = lo + 1 < v.size() ? lo + 1 : lo; const double frac = idx - (double)lo; return v[lo] * (1.0 - frac) + v[hi] * frac; }
static double median_of(std::vector<double> v) { std::sort(v.begin(), v.end()); return median_sorted(v); }
static std::string utc_now() { std::time_t t = std::time(0); std::tm tm; gmtime_r(&t, &tm); char b[40]; std::strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &tm); return std::string(b); }
static std::string read_small_file(const std::string& path) { std::ifstream in(path.c_str(), std::ios::binary); return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()); }
static std::string trim_copy(const std::string& s) { size_t a = 0, b = s.size(); while (a < b && (s[a] == ' ' || s[a] == '\n' || s[a] == '\r' || s[a] == '\t')) ++a; while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\n' || s[b - 1] == '\r' || s[b - 1] == '\t')) --b; return s.substr(a, b - a); }
static std::string loadavg_string() { return trim_copy(read_small_file("/proc/loadavg")); }
static long proc_status_kb(const std::string& key) { std::ifstream in("/proc/self/status"); std::string line; while (std::getline(in, line)) if (line.compare(0, key.size(), key) == 0) { long v = 0; std::sscanf(line.c_str() + key.size(), ": %ld", &v); return v; } return -1; }
static std::string cpu_model() { std::ifstream in("/proc/cpuinfo"); std::string line; while (std::getline(in, line)) if (line.compare(0, 10, "model name") == 0) { const size_t c = line.find(':'); if (c != std::string::npos) return trim_copy(line.substr(c + 1)); } return "unknown"; }
static std::string compiler_string() {
#if defined(__clang__)
    return std::string("clang ") + __clang_version__;
#elif defined(__GNUC__)
    return std::string("g++ ") + __VERSION__;
#else
    return "unknown";
#endif
}
static std::string json_escape(const std::string& s) { std::string out; for (size_t i = 0; i < s.size(); ++i) { const char c = s[i]; if (c == '\\' || c == '\"') out += '\\'; if (c == '\n') { out += "\\n"; continue; } out += c; } return out; }
static bool read_file(const std::string& path, std::vector<uint8_t>& out) { FILE* f = std::fopen(path.c_str(), "rb"); if (!f) return false; std::fseek(f, 0, SEEK_END); const long n = std::ftell(f); std::fseek(f, 0, SEEK_SET); if (n < 0) { std::fclose(f); return false; } out.resize((size_t)n); const bool ok = n == 0 || std::fread(out.data(), 1, (size_t)n, f) == (size_t)n; std::fclose(f); return ok; }

static cpu_set_t g_allowed; static bool g_allowed_ready = false;
static void init_allowed() { CPU_ZERO(&g_allowed); if (sched_getaffinity(0, sizeof g_allowed, &g_allowed) != 0) fail("sched_getaffinity"); g_allowed_ready = true; }
static void pin_cpu(int cpu) { if (!g_allowed_ready) init_allowed(); if (cpu < 0 || cpu >= CPU_SETSIZE || !CPU_ISSET(cpu, &g_allowed)) fail("CPU not allowed: " + std::to_string(cpu)); cpu_set_t set; CPU_ZERO(&set); CPU_SET(cpu, &set); if (sched_setaffinity(0, sizeof set, &set) != 0) fail("sched_setaffinity"); }

struct PerfCounters {
    enum { NC = 4 };
    int fd[NC] = {-1, -1, -1, -1};
    bool multiplexed = false;
    static int open_one(uint64_t config) {
        struct perf_event_attr pe; std::memset(&pe, 0, sizeof pe);
        pe.type = PERF_TYPE_HARDWARE; pe.size = sizeof pe; pe.config = config; pe.disabled = 1;
        pe.exclude_kernel = 1; pe.exclude_hv = 1; pe.read_format = PERF_FORMAT_TOTAL_TIME_ENABLED | PERF_FORMAT_TOTAL_TIME_RUNNING;
        const int r = (int)syscall(__NR_perf_event_open, &pe, 0, -1, -1, 0); return r < 0 ? -1 : r;
    }
    void open() { fd[0] = open_one(PERF_COUNT_HW_CPU_CYCLES); fd[1] = open_one(PERF_COUNT_HW_INSTRUCTIONS); fd[2] = open_one(PERF_COUNT_HW_BRANCH_INSTRUCTIONS); fd[3] = open_one(PERF_COUNT_HW_BRANCH_MISSES); }
    void start() { for (int i = 0; i < NC; ++i) if (fd[i] >= 0) { ioctl(fd[i], PERF_EVENT_IOC_RESET, 0); ioctl(fd[i], PERF_EVENT_IOC_ENABLE, 0); } }
    void stop(long long out[NC]) {
        struct ReadFmt { uint64_t value, time_enabled, time_running; };
        for (int i = 0; i < NC; ++i) {
            out[i] = -1; if (fd[i] < 0) continue;
            ioctl(fd[i], PERF_EVENT_IOC_DISABLE, 0);
            ReadFmt r; std::memset(&r, 0, sizeof r);
            if (read(fd[i], &r, sizeof r) == (ssize_t)sizeof r) {
                double v = (double)r.value;
                if (r.time_running > 0 && r.time_running < r.time_enabled) { multiplexed = true; v = v * (double)r.time_enabled / (double)r.time_running; }
                out[i] = (long long)(v + 0.5);
            }
        }
    }
};
static double calibrate_tsc_ghz() { const double t0 = now_raw_ns(); const uint64_t c0 = rdtscp_now(); sleep_ms(200); const uint64_t c1 = rdtscp_now(); const double t1 = now_raw_ns(); return (double)(c1 - c0) / (t1 - t0); }

struct Sample { double ns = 0; uint64_t tsc = 0; long long cycles = -1, instr = -1, branches = -1, misses = -1; };
struct DirSummary {
    bool valid = false; size_t samples = 0;
    double median_ns = 0, min_ns = 0, p5_ns = 0, p95_ns = 0, max_ns = 0, mpps = 0;
    double median_tsc = 0, median_cycles = -1, median_instr = -1, median_branches = -1, median_misses = -1;
    double tsc_per_raw_byte = 0, hw_cycles_per_raw_byte = -1, instr_per_raw_byte = -1, branches_per_raw_byte = -1, misses_per_raw_byte = -1;
    double logical_gbps = 0;
};
static DirSummary summarize(const std::vector<Sample>& v, uint64_t pixels, size_t raw_bytes, size_t stream_bytes, bool is_memcpy) {
    DirSummary r; if (v.empty()) return r; r.valid = true; r.samples = v.size();
    std::vector<double> ns, tsc, cyc, ins, br, bm;
    for (size_t i = 0; i < v.size(); ++i) { ns.push_back(v[i].ns); tsc.push_back((double)v[i].tsc); if (v[i].cycles > 0) cyc.push_back((double)v[i].cycles); if (v[i].instr > 0) ins.push_back((double)v[i].instr); if (v[i].branches >= 0) br.push_back((double)v[i].branches); if (v[i].misses >= 0) bm.push_back((double)v[i].misses); }
    std::sort(ns.begin(), ns.end()); r.min_ns = ns.front(); r.max_ns = ns.back(); r.median_ns = median_sorted(ns); r.p5_ns = percentile_sorted(ns, 0.05); r.p95_ns = percentile_sorted(ns, 0.95);
    r.mpps = r.median_ns > 0 ? ((double)pixels / (r.median_ns * 1e-9)) / 1e6 : 0.0;
    r.median_tsc = median_of(tsc);
    const double rb = raw_bytes ? (double)raw_bytes : 1.0;
    r.tsc_per_raw_byte = r.median_tsc / rb;
    if (cyc.size() == v.size()) { r.median_cycles = median_of(cyc); r.hw_cycles_per_raw_byte = r.median_cycles / rb; }
    if (ins.size() == v.size()) { r.median_instr = median_of(ins); r.instr_per_raw_byte = r.median_instr / rb; }
    if (br.size() == v.size()) { r.median_branches = median_of(br); r.branches_per_raw_byte = r.median_branches / rb; }
    if (bm.size() == v.size()) { r.median_misses = median_of(bm); r.misses_per_raw_byte = r.median_misses / rb; }
    // Logical memory traffic: decode reads stream_bytes and writes raw_bytes;
    // memcpy control reads raw_bytes and writes raw_bytes.  This is an upper-
    // bound accounting of bytes touched, not a hardware DRAM bandwidth measure.
    const double logical_bytes = (double)raw_bytes + (double)(is_memcpy ? raw_bytes : stream_bytes);
    r.logical_gbps = r.median_ns > 0 ? logical_bytes / r.median_ns : 0.0;
    return r;
}
static void emit_summary(FILE* f, const DirSummary& s, const std::vector<Sample>& v) {
    std::fprintf(f, "{\"valid\": true, \"samples\": %zu, \"median_ns\": %.1f, \"min_ns\": %.1f, \"p5_ns\": %.1f, \"p95_ns\": %.1f, \"max_ns\": %.1f, \"mpps\": %.4f", s.samples, s.median_ns, s.min_ns, s.p5_ns, s.p95_ns, s.max_ns, s.mpps);
    std::fprintf(f, ", \"median_tsc\": %.1f, \"median_hw_cycles\": %.1f, \"median_hw_instr\": %.1f, \"median_branches\": %.1f, \"median_branch_misses\": %.1f", s.median_tsc, s.median_cycles, s.median_instr, s.median_branches, s.median_misses);
    std::fprintf(f, ", \"tsc_cycles_per_raw_byte\": %.6f, \"hw_cycles_per_raw_byte\": %.6f, \"instr_per_raw_byte\": %.6f, \"branches_per_raw_byte\": %.6f, \"branch_misses_per_raw_byte\": %.6f, \"logical_gbps\": %.4f",
                 s.tsc_per_raw_byte, s.hw_cycles_per_raw_byte, s.instr_per_raw_byte, s.branches_per_raw_byte, s.misses_per_raw_byte, s.logical_gbps);
    std::fprintf(f, ", \"samples_ns\": ["); for (size_t i = 0; i < v.size(); ++i) std::fprintf(f, "%s%.1f", i ? ", " : "", v[i].ns);
    std::fprintf(f, "], \"samples_hw_instr\": ["); for (size_t i = 0; i < v.size(); ++i) std::fprintf(f, "%s%lld", i ? ", " : "", v[i].instr);
    std::fprintf(f, "], \"samples_branches\": ["); for (size_t i = 0; i < v.size(); ++i) std::fprintf(f, "%s%lld", i ? ", " : "", v[i].branches);
    std::fprintf(f, "], \"samples_branch_misses\": ["); for (size_t i = 0; i < v.size(); ++i) std::fprintf(f, "%s%lld", i ? ", " : "", v[i].misses);
    std::fprintf(f, "]}");
}

struct Case {
    std::string id, group, source;
    int layout = 0, mask = 0;
    uint32_t W = 0, H = 0;
    uint64_t pixels = 0;
    std::vector<uint8_t> raw, s_ours, s_alpha, s_geom;
    bool has_alpha = true, has_geom = false;
};
static const char* mask_label(int mask) { const int p = qncanon::mask_policy(mask); return p < 0 ? "bad" : qncanon::policy_name(p); }
static void preencode_case(Case& c) {
    const int pol = qncanon::mask_policy(c.mask);
    const size_t bound = qni::encode_bound(c.layout, c.W, c.H);
    c.s_ours.assign(bound, 0xA5u);
    size_t n = 0;
    int e = qni::encode_frame(c.layout, c.raw.data(), c.W, c.H, c.s_ours.data(), c.s_ours.size(), &n, c.mask);
    if (e != qni::DEC_OK) fail("ours encode failed for " + c.id + " err=" + std::to_string(e));
    c.s_ours.resize(n);
    std::vector<uint8_t> dst(c.raw.size(), 0x5Au);
    if (qni::decode_frame(c.layout, c.s_ours.data(), c.s_ours.size(), dst.data(), dst.size(), c.W, c.H, qni::UNPACK_SIMD) != qni::DEC_OK || dst != c.raw)
        fail("ours pre-encode decode verify failed for " + c.id);
    // Untouched old alpha encoder/decoder stream (legacy QNXT header).
    c.s_alpha.assign(qnalpha_ref::encode_bound(c.layout, c.W, c.H), 0xA5u);
    n = 0;
    e = qnalpha_ref::encode_frame(c.layout, c.raw.data(), c.W, c.H, c.s_alpha.data(), c.s_alpha.size(), &n, pol);
    if (e != qnalpha_ref::DEC_OK) fail("old alpha encode failed for " + c.id + " err=" + std::to_string(e));
    c.s_alpha.resize(n);
    if (c.s_alpha.size() != c.s_ours.size() || std::memcmp(c.s_alpha.data() + 32u, c.s_ours.data() + 32u, c.s_ours.size() - 32u) != 0)
        fail("old alpha payload parity failed for " + c.id);
    std::fill(dst.begin(), dst.end(), 0x5Au);
    if (qnalpha_ref::decode_frame(c.layout, c.s_alpha.data(), c.s_alpha.size(), dst.data(), dst.size(), c.W, c.H, qnalpha_ref::UNPACK_SIMD, pol) != qnalpha_ref::DEC_OK || dst != c.raw)
        fail("old alpha pre-verify failed for " + c.id);
    c.has_alpha = true;
    c.has_geom = false;
    if (!qni::layout_alpha(c.layout)) {
        c.s_geom.assign(qngeom_ref::encode_bound(c.layout, c.W, c.H), 0xA5u);
        n = 0;
        e = qngeom_ref::encode_frame(c.layout, c.raw.data(), c.W, c.H, c.s_geom.data(), c.s_geom.size(), &n, pol);
        if (e != qngeom_ref::DEC_OK) fail("old geom encode failed for " + c.id);
        c.s_geom.resize(n);
        if (c.s_geom.size() != c.s_ours.size() || std::memcmp(c.s_geom.data() + 32u, c.s_ours.data() + 32u, c.s_ours.size() - 32u) != 0)
            fail("old geom payload parity failed for " + c.id);
        std::fill(dst.begin(), dst.end(), 0x5Au);
        if (qngeom_ref::decode_frame(c.layout, c.s_geom.data(), c.s_geom.size(), dst.data(), dst.size(), c.W, c.H, qngeom_ref::UNPACK_SIMD, pol) != qngeom_ref::DEC_OK || dst != c.raw)
            fail("old geom pre-verify failed for " + c.id);
        c.has_geom = true;
    }
}
static void add_case(std::vector<Case>& cases, const std::string& id, const std::string& group, const std::string& source,
                     int layout, int mask, uint32_t W, uint32_t H, std::vector<uint8_t>&& raw) {
    Case c;
    c.id = id; c.group = group; c.source = source; c.layout = layout; c.mask = mask; c.W = W; c.H = H;
    c.pixels = (uint64_t)W * H;
    if (raw.size() != (size_t)qni::raw_bytes_for(layout, W, H)) fail("raw size mismatch for " + id);
    c.raw = std::move(raw);
    preencode_case(c);
    cases.push_back(std::move(c));
}

struct Item { std::string name, group, category; uint32_t W = 0, H = 0; std::string rgba32, rgb24, i420, nv12; };
static std::vector<Item> read_items(const std::string& path, const std::string& root) {
    std::vector<Item> items;
    std::ifstream f(path.c_str());
    std::string line;
    if (!std::getline(f, line)) return items;
    std::vector<std::string> cols;
    { std::stringstream ss(line); std::string c; while (std::getline(ss, c, '\t')) { if (!c.empty() && c.back() == '\r') c.pop_back(); cols.push_back(c); } }
    std::map<std::string, size_t> idx;
    for (size_t i = 0; i < cols.size(); ++i) idx[cols[i]] = i;
    for (const char* n : {"name", "group", "category", "width", "height", "rgba32", "rgb24", "i420", "nv12"}) if (!idx.count(n)) return items;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::vector<std::string> flds;
        { std::stringstream ss(line); std::string c; while (std::getline(ss, c, '\t')) { if (!c.empty() && c.back() == '\r') c.pop_back(); flds.push_back(c); } }
        if (flds.size() < cols.size()) continue;
        Item it;
        it.name = flds[idx["name"]]; it.group = flds[idx["group"]]; it.category = flds[idx["category"]];
        it.W = (uint32_t)std::strtoul(flds[idx["width"]].c_str(), nullptr, 10);
        it.H = (uint32_t)std::strtoul(flds[idx["height"]].c_str(), nullptr, 10);
        auto full = [&](const std::string& p) { return root + "/" + p; };
        it.rgba32 = full(flds[idx["rgba32"]]); it.rgb24 = full(flds[idx["rgb24"]]);
        it.i420 = full(flds[idx["i420"]]); it.nv12 = full(flds[idx["nv12"]]);
        items.push_back(it);
    }
    return items;
}

static std::vector<uint8_t> join_layout_image(const qoypp_bench::layout_image& img, int layout) {
    std::vector<uint8_t> raw;
    raw.insert(raw.end(), img.y.begin(), img.y.end());
    if (layout == qni::LAYOUT_I420) {
        raw.insert(raw.end(), img.u.begin(), img.u.end());
        raw.insert(raw.end(), img.v.begin(), img.v.end());
    } else {
        raw.insert(raw.end(), img.uv.begin(), img.uv.end());
    }
    return raw;
}
static void build_main_suite(std::vector<Case>& cases, const std::string& data_dir) {
    const int masks[2] = {0x05, 0x0D};
    const std::vector<qoypp_bench::image_spec> specs = qoypp_bench::image_specs();
    const char* names[4] = {"photo", "ui", "gradient", "noise"};
    for (int ci = 0; ci < 4; ++ci) {
        const qoypp_bench::image_spec* spec = nullptr;
        for (size_t i = 0; i < specs.size(); ++i) if (specs[i].id == names[ci]) spec = &specs[i];
        if (!spec) fail(std::string("missing generator spec ") + names[ci]);
        const qoypp_bench::planar_image p = qoypp_bench::generate_planar(*spec, 1024, 1024);
        const bool is_photo = std::string(names[ci]) == "photo";
        const bool two_masks = is_photo || std::string(names[ci]) == "ui";
        for (int li = 0; li < (is_photo ? 2 : 1); ++li) {
            const int layout = li == 0 ? qni::LAYOUT_NV12 : qni::LAYOUT_I420;
            const qoypp_bench::layout_image img = qoypp_bench::make_layout_image(p, layout == qni::LAYOUT_I420 ? qoypp_bench::layout_kind::yuv420p : qoypp_bench::layout_kind::nv12);
            std::vector<uint8_t> raw = join_layout_image(img, layout);
            for (int mi = 0; mi < (two_masks ? 2 : 1); ++mi) {
                const int mask = masks[mi];
                const std::string id = std::string("gen/") + names[ci] + "/" + qni::layout_name(layout) + "/" + mask_label(mask);
                std::vector<uint8_t> cp = raw;
                add_case(cases, id, "generated", names[ci], layout, mask, 1024, 1024, std::move(cp));
            }
        }
    }
    // Real 3840x2400 NV12 frames.
    struct Real { const char* name; } reals[2] = {{"win_img28"}, {"win_img0"}};
    for (int ri = 0; ri < 2; ++ri) {
        std::vector<uint8_t> raw;
        const std::string path = data_dir + "/real/" + reals[ri].name + "_nv12.raw";
        if (!read_file(path, raw)) fail("cannot read " + path);
        for (int mi = 0; mi < 2; ++mi) {
            const int mask = masks[mi];
            std::vector<uint8_t> cp = raw;
            add_case(cases, std::string("real/") + reals[ri].name + "/nv12/" + mask_label(mask), "real", reals[ri].name,
                     qni::LAYOUT_NV12, mask, 3840, 2400, std::move(cp));
        }
    }
    // 1200x800 synthetic chart (non-multiple-of-32 width, even height).
    {
        std::vector<uint8_t> raw;
        const std::string path = data_dir + "/round3/syn_chart_vector/nv12.raw";
        if (read_file(path, raw)) {
            for (int mi = 0; mi < 2; ++mi) {
                const int mask = masks[mi];
                std::vector<uint8_t> cp = raw;
                add_case(cases, std::string("chart/syn_chart_vector/nv12/") + mask_label(mask), "chart", "syn_chart_vector",
                         qni::LAYOUT_NV12, mask, 1200, 800, std::move(cp));
            }
        } else {
            std::fprintf(stderr, "warning: chart frame missing: %s\n", path.c_str());
        }
    }
}

static void build_alpha_suite(std::vector<Case>& cases, const std::string& items_path, const std::string& root) {
    std::vector<Item> items = read_items(items_path, root);
    if (items.size() != 15) fail("expected 15 alpha items in " + items_path + ", got " + std::to_string(items.size()));
    const int masks2[2] = {0x05, 0x0D};
    for (size_t ii = 0; ii < items.size(); ++ii) {
        const Item& it = items[ii];
        std::vector<uint8_t> rgba, i420, nv12;
        if (!read_file(it.rgba32, rgba) || !read_file(it.i420, i420) || !read_file(it.nv12, nv12)) fail("cannot read raw for " + it.name);
        const size_t ys = (size_t)it.W * it.H;
        std::vector<uint8_t> yuva(i420.size() + ys), nv12a(nv12.size() + ys);
        std::memcpy(yuva.data(), i420.data(), i420.size());
        std::memcpy(nv12a.data(), nv12.data(), nv12.size());
        for (size_t k = 0; k < ys; ++k) { yuva[i420.size() + k] = rgba[4u * k + 3u]; nv12a[nv12.size() + k] = rgba[4u * k + 3u]; }
        const int alayouts[3] = {qni::LAYOUT_RGBA32, qni::LAYOUT_YUVA420P, qni::LAYOUT_NV12A};
        const std::vector<uint8_t>* araws[3] = {&rgba, &yuva, &nv12a};
        for (int li = 0; li < 3; ++li) {
            for (int mi = 0; mi < 2; ++mi) {
                const int mask = masks2[mi];
                std::vector<uint8_t> cp = *araws[li];
                add_case(cases, std::string("alpha/") + it.name + "/" + qni::layout_name(alayouts[li]) + "/" + mask_label(mask),
                         "alpha", it.name, alayouts[li], mask, it.W, it.H, std::move(cp));
            }
        }
        // alpha=0 controls on the same flattened YUV samples: I420/NV12, {2,4,5}.
        const int zlayouts[2] = {qni::LAYOUT_I420, qni::LAYOUT_NV12};
        const std::vector<uint8_t>* zraws[2] = {&i420, &nv12};
        for (int li = 0; li < 2; ++li) {
            std::vector<uint8_t> cp = *zraws[li];
            add_case(cases, std::string("alpha0/") + it.name + "/" + qni::layout_name(zlayouts[li]) + "/2_4_5",
                     "alpha_zero_ctl", it.name, zlayouts[li], 0x0D, it.W, it.H, std::move(cp));
        }
    }
}

static void build_odd_suite(std::vector<Case>& cases, const std::string& data_dir) {
    struct Odd { const char* name; uint32_t W, H; };
    const Odd odd[] = {
        {"real_shot_game_character", 891, 800}, {"real_ribbon_oddh", 3840, 2401}, {"real_ribbon_oddw", 3839, 2400},
        {"real_paper_grey_oddw", 3841, 2400}, {"real_silk_dark", 2736, 1539}, {"real_silk_light", 2736, 1539},
    };
    const int masks2[2] = {0x05, 0x0D};
    for (size_t oi = 0; oi < sizeof(odd) / sizeof(odd[0]); ++oi) {
        const Odd& od = odd[oi];
        const std::string base = data_dir + "/round3/" + od.name;
        std::vector<uint8_t> i420, nv12;
        if (!read_file(base + "/i420.raw", i420) || !read_file(base + "/nv12.raw", nv12)) fail(std::string("cannot read ") + od.name);
        const size_t ys = (size_t)od.W * od.H;
        if (i420.size() != ys + 2u * ((size_t)((od.W + 1u) / 2u) * ((od.H + 1u) / 2u))) fail(std::string("i420 size mismatch ") + od.name);
        std::vector<uint8_t> yuva(i420.size() + ys), nv12a(nv12.size() + ys);
        std::memcpy(yuva.data(), i420.data(), i420.size());
        std::memcpy(nv12a.data(), nv12.data(), nv12.size());
        // Constructed full-resolution A for odd-size alpha timing only: A = Y.
        std::memcpy(yuva.data() + i420.size(), i420.data(), ys);
        std::memcpy(nv12a.data() + nv12.size(), nv12.data(), ys);
        const int layouts[4] = {qni::LAYOUT_I420, qni::LAYOUT_NV12, qni::LAYOUT_YUVA420P, qni::LAYOUT_NV12A};
        const std::vector<uint8_t>* raws[4] = {&i420, &nv12, &yuva, &nv12a};
        for (int li = 0; li < 4; ++li) {
            for (int mi = 0; mi < 2; ++mi) {
                const int mask = masks2[mi];
                std::vector<uint8_t> cp = *raws[li];
                add_case(cases, std::string("odd/") + od.name + "/" + qni::layout_name(layouts[li]) + "/" + mask_label(mask),
                         "odd_geometry", od.name, layouts[li], mask, od.W, od.H, std::move(cp));
            }
        }
    }
}

// ---------------------------------------------------------------------------
// measurement
// ---------------------------------------------------------------------------
enum OpKind { OP_OURS = 0, OP_ALPHA_OLD = 1, OP_GEOM_OLD = 2, OP_MEMCPY = 3 };
struct Op { const char* name; const char* kind; int op; std::vector<Sample> samples; };
static bool run_op(const Case& c, int opkind, std::vector<uint8_t>& dst, int& status_out) {
    status_out = 0;
    if (opkind == OP_OURS) {
        status_out = qni::decode_frame(c.layout, c.s_ours.data(), c.s_ours.size(), dst.data(), dst.size(), c.W, c.H, qni::UNPACK_SIMD);
        return status_out == qni::DEC_OK && std::memcmp(dst.data(), c.raw.data(), c.raw.size()) == 0;
    }
    if (opkind == OP_ALPHA_OLD) {
        status_out = qnalpha_ref::decode_frame(c.layout, c.s_alpha.data(), c.s_alpha.size(), dst.data(), dst.size(), c.W, c.H, qnalpha_ref::UNPACK_SIMD, qncanon::mask_policy(c.mask));
        return status_out == qnalpha_ref::DEC_OK && std::memcmp(dst.data(), c.raw.data(), c.raw.size()) == 0;
    }
    if (opkind == OP_GEOM_OLD) {
        status_out = qngeom_ref::decode_frame(c.layout, c.s_geom.data(), c.s_geom.size(), dst.data(), dst.size(), c.W, c.H, qngeom_ref::UNPACK_SIMD, qncanon::mask_policy(c.mask));
        return status_out == qngeom_ref::DEC_OK && std::memcmp(dst.data(), c.raw.data(), c.raw.size()) == 0;
    }
    // memcpy control: copies the raw frame into dst (logical read + write).
    std::memcpy(dst.data(), c.raw.data(), c.raw.size());
    return true;
}

static void emit_case(FILE* f, Case& c, PerfCounters& perf, int samples, int warmup, bool first, int& emitted, long long& verify_failures) {
    Op ops[4]; int nops = 0;
    ops[nops++] = Op{"ours", "ours", OP_OURS, {}};
    ops[nops++] = Op{"alpha_old", "legacy_alpha", OP_ALPHA_OLD, {}};
    if (c.has_geom) ops[nops++] = Op{"geom_old", "legacy_geom", OP_GEOM_OLD, {}};
    ops[nops++] = Op{"memcpy_ctl", "control", OP_MEMCPY, {}};
    std::vector<uint8_t> dst(c.raw.size(), 0x5Au);
    const std::string load_before = loadavg_string();
    // Warmups with rotation, every decode byte-verified.
    for (int w = 0; w < warmup; ++w) {
        for (int k = 0; k < nops; ++k) {
            Op& op = ops[(w + k) % nops];
            int st = 0;
            if (!run_op(c, op.op, dst, st)) { verify_failures++; fail("warmup verification failed for " + c.id + "/" + op.name + " status=" + std::to_string(st)); }
        }
    }
    // Timed samples; op order rotated by sample index.
    for (int s = 0; s < samples; ++s) {
        for (int k = 0; k < nops; ++k) {
            Op& op = ops[(s + k) % nops];
            long long cnt[PerfCounters::NC];
            perf.start();
            const double t0 = now_raw_ns(); const uint64_t c0 = rdtscp_now();
            int st = 0;
            const bool ok = run_op(c, op.op, dst, st);
            const uint64_t c1 = rdtscp_now(); const double t1 = now_raw_ns();
            perf.stop(cnt);
            if (!ok) { verify_failures++; fail("timed verification failed for " + c.id + "/" + op.name + " status=" + std::to_string(st)); }
            Sample sm; sm.ns = t1 - t0; sm.tsc = c1 - c0; sm.cycles = cnt[0]; sm.instr = cnt[1]; sm.branches = cnt[2]; sm.misses = cnt[3];
            op.samples.push_back(sm);
        }
    }
    const std::string load_after = loadavg_string();
    if (!first) std::fprintf(f, ",\n");
    const size_t raw_bytes = c.raw.size();
    const size_t stream_bytes = c.s_ours.size();
    std::fprintf(f, "    {\"id\": \"%s\", \"group\": \"%s\", \"source\": \"%s\", \"layout\": \"%s\", \"has_alpha\": %d, \"tier_mask\": \"0x%02X\", \"policy\": \"%s\", \"width\": %u, \"height\": %u, \"pixels\": %llu, \"raw_bytes\": %zu, \"stream_bytes\": %zu, \"bpp\": %.6f, \"loadavg_before\": \"%s\", \"loadavg_after\": \"%s\", \"ops\": [\n",
                 json_escape(c.id).c_str(), json_escape(c.group).c_str(), json_escape(c.source).c_str(), qni::layout_name(c.layout), (int)qni::layout_alpha(c.layout), c.mask, mask_label(c.mask), c.W, c.H, (unsigned long long)c.pixels, raw_bytes, stream_bytes, 8.0 * (double)stream_bytes / (double)c.pixels, json_escape(load_before).c_str(), json_escape(load_after).c_str());
    double mpps[4] = {0, 0, 0, 0};
    DirSummary sums[4];
    for (int k = 0; k < nops; ++k) {
        const bool is_memcpy = ops[k].op == OP_MEMCPY;
        sums[k] = summarize(ops[k].samples, c.pixels, raw_bytes, stream_bytes, is_memcpy);
        mpps[k] = sums[k].mpps;
        std::fprintf(f, "      {\"name\": \"%s\", \"kind\": \"%s\", \"stream_bytes\": %zu, \"logical_traffic_bytes\": %zu, \"decode\": ",
                     ops[k].name, ops[k].kind, is_memcpy ? (size_t)0 : stream_bytes, (size_t)(raw_bytes + (is_memcpy ? raw_bytes : stream_bytes)));
        emit_summary(f, sums[k], ops[k].samples);
        std::fprintf(f, "}%s\n", k + 1 < nops ? "," : "");
    }
    std::fprintf(f, "    ]}");
    ++emitted;
    std::printf("[done] %-52s ours=%8.3f G alpha_old=%8.3f G geom_old=%8.3f G memcpy=%7.1f GB/s load=%s\n",
                c.id.c_str(), mpps[0] / 1000.0, mpps[1] / 1000.0, c.has_geom ? mpps[2] / 1000.0 : 0.0,
                sums[nops - 1].logical_gbps, load_after.c_str());
    std::fflush(stdout);
}

int main(int argc, char** argv) {
    std::string suite = "all", root = ".", data_dir = "bin/qoi-next-research/data", out_path, items_path = "research/qoi-next/alpha/items_alpha.tsv";
    int samples = 25, warmup = 3, cpu = 6, round = 1;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto need = [&]() -> std::string { if (i + 1 >= argc) fail("missing value for " + a); return std::string(argv[++i]); };
        if (a == "--samples") samples = std::atoi(need().c_str());
        else if (a == "--warmup") warmup = std::atoi(need().c_str());
        else if (a == "--cpu") cpu = std::atoi(need().c_str());
        else if (a == "--round") round = std::atoi(need().c_str());
        else if (a == "--root") root = need();
        else if (a == "--data-dir") data_dir = need();
        else if (a == "--out") out_path = need();
        else if (a == "--suite") suite = need();
        else if (a == "--items") items_path = need();
        else fail("unknown argument: " + a);
    }
    if (out_path.empty()) fail("--out is required");
    if (samples < 1 || warmup < 0 || round < 1) fail("bad samples/warmup/round");
    if (suite != "all" && suite != "main" && suite != "alpha" && suite != "odd") fail("bad suite: " + suite);
    pin_cpu(cpu);
    const int pinned_cpu = sched_getcpu();
    const double tsc_ghz = calibrate_tsc_ghz();
    const std::string start_utc = utc_now();
    const std::string load_start = loadavg_string();
    const long hwm_start = proc_status_kb("VmHWM");

    std::vector<Case> cases;
    if (suite == "all" || suite == "main") build_main_suite(cases, data_dir);
    if (suite == "all" || suite == "alpha") build_alpha_suite(cases, items_path, root);
    if (suite == "all" || suite == "odd") build_odd_suite(cases, data_dir);
    if (cases.empty()) fail("no cases constructed");
    std::printf("[env] suite=%s cpu=%d tsc=%.4f gcc=%s loadavg=%s cases=%zu samples=%d warmup=%d round=%d\n",
                suite.c_str(), pinned_cpu, tsc_ghz, compiler_string().c_str(), load_start.c_str(), cases.size(), samples, warmup, round);
    std::fflush(stdout);

    PerfCounters perf; perf.open();
    const bool perf_ok = perf.fd[0] >= 0;
    const std::string tmp_path = out_path + ".tmp";
    FILE* f = std::fopen(tmp_path.c_str(), "wb");
    if (!f) fail("cannot write " + tmp_path);
    std::fprintf(f, "{\n  \"schema\": \"qoi-next-integrate-alpha-bench-v1\",\n");
    std::fprintf(f, "  \"suite\": \"%s\", \"round\": %d, \"generated_utc\": \"%s\",\n", suite.c_str(), round, start_utc.c_str());
    std::fprintf(f, "  \"variant\": \"%s\", \"simd_available\": %d,\n", (QN_INT_FORCE_GENERAL ? "force_general" : "default"), (int)QNL_HAVE_SSE2);
    std::fprintf(f, "  \"host\": {\"cpu_model\": \"%s\", \"nproc\": %ld, \"kernel\": \"%s\"},\n", json_escape(cpu_model()).c_str(), sysconf(_SC_NPROCESSORS_ONLN), json_escape(trim_copy(read_small_file("/proc/sys/kernel/osrelease"))).c_str());
    std::fprintf(f, "  \"compiler\": \"%s\", \"build_flags\": \"%s\", \"tsc_ghz\": %.5f, \"cpu_pinned\": %d, \"sched_getcpu_start\": %d,\n",
                 json_escape(compiler_string()).c_str(), json_escape(QNIA_BUILD_FLAGS).c_str(), tsc_ghz, cpu, pinned_cpu);
    std::fprintf(f, "  \"samples\": %d, \"warmup\": %d, \"perf_available\": %s, \"perf_multiplexed_at_start\": %s,\n", samples, warmup, perf_ok ? "true" : "false", perf.multiplexed ? "true" : "false");
    std::fprintf(f, "  \"loadavg_at_start\": \"%s\", \"vmhwm_kb_start\": %ld,\n", json_escape(load_start).c_str(), hwm_start);
    std::fprintf(f, "  \"measurement\": \"CLOCK_MONOTONIC_RAW; one decode (or memcpy control) per sample; warmup rotations; timed op order rotated (s+k)%%ops; every warmup and timed decode byte-verified against raw; no cache flush; instr/B and cycles/B are per raw frame byte; logical_gbps counts stream read + raw write for decode and raw read + raw write for memcpy\",\n");
    std::fprintf(f, "  \"items\": [\n");
    bool first = true;
    int emitted = 0;
    long long verify_failures = 0;
    for (size_t ci = 0; ci < cases.size(); ++ci) {
        Case& c = cases[ci];
        emit_case(f, c, perf, samples, warmup, first, emitted, verify_failures);
        first = false;
        // Free frame buffers after measuring to keep peak memory bounded.
        c.raw.clear(); c.raw.shrink_to_fit();
        c.s_ours.clear(); c.s_ours.shrink_to_fit(); c.s_alpha.clear(); c.s_alpha.shrink_to_fit(); c.s_geom.clear(); c.s_geom.shrink_to_fit();
    }
    const std::string load_end = loadavg_string();
    std::fprintf(f, "\n  ],\n  \"loadavg_at_end\": \"%s\", \"vmhwm_kb_end\": %ld, \"perf_multiplexed_any\": %s, \"items_emitted\": %d, \"verify_failures\": %lld\n}\n",
                 json_escape(load_end).c_str(), proc_status_kb("VmHWM"), perf.multiplexed ? "true" : "false", emitted, verify_failures);
    std::fclose(f);
    if (std::rename(tmp_path.c_str(), out_path.c_str()) != 0) fail("rename failed");
    std::printf("[written] %s (%d cases, suite=%s, loadavg %s -> %s)\n", out_path.c_str(), emitted, suite.c_str(), load_start.c_str(), load_end.c_str());
    return verify_failures == 0 ? 0 : 1;
}
