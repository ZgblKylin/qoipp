// QOI Next integrate-core benchmark: same-process paired decode comparison
//   integrated = canonical qncore decoder (-O2 -mavx2: isa-opt opt_avx2 + geometry)
//   opt_avx2   = isa-opt opt_avx2 without the geometry path (legacy QNXT header)
//   geometry   = geometry decoder without AVX2 (-O2 SSE2; legacy QNXT header)
// All three decode the same {2,4,5} payload (only the 32-byte header differs);
// every warmup and timed sample is byte-verified.  Pinned CPU (default 1).
#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include <sched.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <linux/perf_event.h>
#include <x86intrin.h>

#include "qn_core_encode.hpp"
#include "qoypp_bench_image.hpp"

extern "C" int qnref_geom_decode(int layout, const uint8_t* src, size_t src_size, uint8_t* dst,
                                  size_t dst_size, uint32_t W, uint32_t H, int unpack, int policy);
extern "C" int qnref_isa_decode(int layout, const uint8_t* src, size_t src_size, uint8_t* dst,
                                 size_t dst_size, uint32_t W, uint32_t H, int unpack, int policy);

#ifndef QN_CORE_BUILD_FLAGS
#define QN_CORE_BUILD_FLAGS "unspecified"
#endif

namespace {

static void fail(const std::string& msg) { std::fprintf(stderr, "core_bench: %s\n", msg.c_str()); std::exit(1); }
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
static std::vector<std::string> split_csv(const std::string& s) { std::vector<std::string> out; size_t p = 0; while (p <= s.size()) { size_t c = s.find(',', p); if (c == std::string::npos) c = s.size(); std::string t = trim_copy(s.substr(p, c - p)); if (!t.empty()) out.push_back(t); p = c + 1; } return out; }

static cpu_set_t g_allowed; static bool g_allowed_ready = false;
static void init_allowed() { CPU_ZERO(&g_allowed); if (sched_getaffinity(0, sizeof g_allowed, &g_allowed) != 0) fail("sched_getaffinity"); g_allowed_ready = true; }
static void pin_cpu(int cpu) { if (!g_allowed_ready) init_allowed(); if (cpu < 0 || cpu >= CPU_SETSIZE || !CPU_ISSET(cpu, &g_allowed)) fail("CPU not allowed: " + std::to_string(cpu)); cpu_set_t set; CPU_ZERO(&set); CPU_SET(cpu, &set); if (sched_setaffinity(0, sizeof set, &set) != 0) fail("sched_setaffinity"); }

struct PerfCounters {
    enum { NC = 4 };
    int fd[NC] = { -1, -1, -1, -1 };
    bool multiplexed = false;
    static int open_one(uint64_t config) {
        struct perf_event_attr pe; std::memset(&pe, 0, sizeof pe);
        pe.type = PERF_TYPE_HARDWARE; pe.size = sizeof pe; pe.config = config; pe.disabled = 1;
        pe.exclude_kernel = 1; pe.exclude_hv = 1; pe.read_format = PERF_FORMAT_TOTAL_TIME_ENABLED | PERF_FORMAT_TOTAL_TIME_RUNNING;
        int r = (int)syscall(__NR_perf_event_open, &pe, 0, -1, -1, 0); return r < 0 ? -1 : r;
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

enum Layout { L_I420 = qncanon::LAYOUT_I420, L_NV12 = qncanon::LAYOUT_NV12 };
static const char* layout_name(int l) { return l == L_I420 ? "i420" : "nv12"; }

static std::vector<uint8_t> read_file(const std::string& path) { std::ifstream in(path.c_str(), std::ios::binary); if (!in) fail("cannot open " + path); return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()); }

struct Scenario {
    std::string id, group;
    int layout = L_NV12;
    uint32_t w = 0, h = 0;
    std::vector<uint8_t> raw, stream, legacy;
    size_t n = 0;
    uint64_t tag_cnt[256] = { 0 };
    uint64_t full = 0, tails = 0, tail_samples = 0;
    uint64_t pixels() const { return (uint64_t)w * h; }
};

static void add_generated(std::vector<std::unique_ptr<Scenario> >& out, uint32_t dim) {
    const char* names[4] = { "photo", "ui", "gradient", "noise" };
    const std::vector<qoypp_bench::image_spec> specs = qoypp_bench::image_specs();
    for (int ci = 0; ci < 4; ++ci) {
        const qoypp_bench::image_spec* spec = nullptr;
        for (size_t i = 0; i < specs.size(); ++i) if (specs[i].id == names[ci]) spec = &specs[i];
        if (!spec) fail(std::string("YUV generator spec not found: ") + names[ci]);
        const qoypp_bench::planar_image p = qoypp_bench::generate_planar(*spec, dim, dim);
        for (int li = 0; li < 2; ++li) {
            const int layout = li == 0 ? L_NV12 : L_I420;
            const qoypp_bench::layout_image img = qoypp_bench::make_layout_image(p, layout == L_I420 ? qoypp_bench::layout_kind::yuv420p : qoypp_bench::layout_kind::nv12);
            std::unique_ptr<Scenario> s(new Scenario());
            s->group = "gen1024"; s->layout = layout; s->w = dim; s->h = dim;
            s->id = std::string("gen/") + names[ci] + "/" + layout_name(layout);
            s->raw.insert(s->raw.end(), img.y.begin(), img.y.end());
            if (layout == L_I420) {
                s->raw.insert(s->raw.end(), img.u.begin(), img.u.end());
                s->raw.insert(s->raw.end(), img.v.begin(), img.v.end());
            } else {
                s->raw.insert(s->raw.end(), img.uv.begin(), img.uv.end());
            }
            out.push_back(std::move(s));
        }
    }
}

static void add_real(std::vector<std::unique_ptr<Scenario> >& out, const std::string& dir) {
    const struct Real { const char* name; uint32_t w, h; int layouts[2]; } reals[2] = {
        { "win_img28", 3840, 2400, { L_NV12, L_I420 } },
        { "win_img0", 3840, 2400, { L_NV12, -1 } }
    };
    for (int ri = 0; ri < 2; ++ri) {
        for (int k = 0; k < 2; ++k) {
            const int layout = reals[ri].layouts[k];
            if (layout < 0) continue;
            const std::string path = dir + "/" + reals[ri].name + "_" + layout_name(layout) + ".raw";
            std::ifstream in(path.c_str(), std::ios::binary);
            if (!in) fail("missing real raw: " + path);
            std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            std::unique_ptr<Scenario> s(new Scenario());
            s->group = "real4k"; s->layout = layout; s->w = reals[ri].w; s->h = reals[ri].h;
            s->id = std::string("real/") + reals[ri].name + "/" + layout_name(layout);
            s->raw.assign(bytes.begin(), bytes.end());
            const uint32_t cw = (s->w + 1u) / 2u, ch = (s->h + 1u) / 2u;
            const size_t expect = (size_t)s->w * s->h + 2u * (size_t)cw * ch;
            if (s->raw.size() != expect) fail("real raw size mismatch: " + path);
            out.push_back(std::move(s));
        }
    }
}

static void add_corpus(std::vector<std::unique_ptr<Scenario> >& out, const std::string& dir) {
    const struct Odd { const char* source; uint32_t w, h; const char* group; } items[] = {
        { "real_shot_game_character", 891, 800, "odd" },
        { "real_ribbon_oddh", 3840, 2401, "odd" },
        { "real_ribbon_oddw", 3839, 2400, "odd" },
        { "real_paper_grey_oddw", 3841, 2400, "odd" },
        { "real_silk_dark", 2736, 1539, "odd" },
        { "real_silk_light", 2736, 1539, "odd" },
        { "syn_chart_vector", 1200, 800, "syn_chart" }
    };
    for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); ++i) {
        for (int li = 0; li < 2; ++li) {
            const int layout = li == 0 ? L_I420 : L_NV12;
            const std::string path = dir + "/" + items[i].source + "/" + layout_name(layout) + ".raw";
            std::unique_ptr<Scenario> s(new Scenario());
            s->group = items[i].group; s->layout = layout; s->w = items[i].w; s->h = items[i].h;
            s->id = std::string("corpus/") + items[i].source + "/" + layout_name(layout);
            s->raw = read_file(path);
            const uint32_t cw = (s->w + 1u) / 2u, ch = (s->h + 1u) / 2u;
            const size_t expect = (size_t)s->w * s->h + 2u * (size_t)cw * ch;
            if (s->raw.size() != expect) fail("corpus raw size mismatch: " + path + " got=" + std::to_string(s->raw.size()) + " expect=" + std::to_string(expect));
            out.push_back(std::move(s));
        }
    }
}

static int tag_payload_bytes(uint8_t tag) {
    switch (tag) {
    case 0x00u: return 0; case 0x01u: return 4; case 0x02u: return 8; case 0x03u: return 16;
    case 0x06u: return 6; case 0x07u: return 10; case 0x08u: return 12; default: return -1;
    }
}
static void scan_block(const uint8_t*& p, const uint8_t* end, uint32_t len, Scenario& s) {
    if (len < 16u) { if ((size_t)(end - p) < len) fail("scan: tail"); p += len; ++s.tails; s.tail_samples += len; return; }
    if (p >= end) fail("scan: tag missing");
    const uint8_t tag = *p; const int pb = tag_payload_bytes(tag);
    if (pb < 0) fail("scan: invalid tag in stream");
    ++s.tag_cnt[tag]; ++s.full;
    if ((size_t)(end - p) < (size_t)(1 + pb)) fail("scan: payload");
    p += 1 + pb;
}
static void scan_stream(Scenario& s) {
    const uint8_t* p = s.stream.data() + 32u; const uint8_t* end = s.stream.data() + s.stream.size();
    const uint32_t W = s.w, H = s.h;
    if (s.layout == L_I420 || s.layout == L_NV12) {
        const uint32_t cw = (W + 1u) / 2u, group_rows = (H + 1u) / 2u, groups_x = (W + 31u) / 32u;
        for (uint32_t gy = 0; gy < group_rows; ++gy) {
            const bool lower = gy * 2u + 1u < H;
            for (uint32_t gx = 0; gx < groups_x; ++gx) {
                const uint32_t x0 = gx * 32u, x1 = x0 + 16u;
                const uint32_t l0 = std::min<uint32_t>(16u, W - x0);
                const uint32_t l1 = x1 < W ? std::min<uint32_t>(16u, W - x1) : 0u;
                const uint32_t cx = gx * 16u;
                const uint32_t lc = cx < cw ? std::min<uint32_t>(16u, cw - cx) : 0u;
                scan_block(p, end, l0, s); if (l1) scan_block(p, end, l1, s);
                if (lower) { scan_block(p, end, l0, s); if (l1) scan_block(p, end, l1, s); }
                if (lc) { scan_block(p, end, lc, s); scan_block(p, end, lc, s); }
            }
        }
    } else {
        for (uint32_t y = 0; y < H; ++y) for (uint32_t x = 0; x < W; x += 16u) scan_block(p, end, std::min<uint32_t>(16u, W - x), s);
    }
    if (p != end) fail("scan: trailing bytes for " + s.id);
    if (s.full != qncanon::expected_full_tags(s.layout, 0, W, H)) fail("scan: full tags mismatch for " + s.id);
}

static void preencode(Scenario& s) {
    const int policy = qncanon::POLICY_2_4_5;
    const uint32_t mask = (uint32_t)qncanon::policy_mask(policy);
    const size_t cap = (size_t)qncanon::encode_bound(s.layout, 0, s.w, s.h);
    std::vector<uint8_t> out(cap, 0xA5u);
    size_t n = 0;
    const int e = qncore::encode_frame(s.layout, s.raw.data(), s.w, s.h, out.data(), out.size(), &n, policy);
    if (e != 0) fail("encode failed for " + s.id + ": " + qncanon::status_name(e));
    out.resize(n);
    s.stream.swap(out); s.n = n;
    s.legacy = s.stream;
    s.legacy[0] = 'Q'; s.legacy[1] = 'N'; s.legacy[2] = 'X'; s.legacy[3] = 'T';
    s.legacy[4] = 1u;
    s.legacy[5] = (uint8_t)(s.layout == qncanon::LAYOUT_RGB24 ? 0u : 1u);
    s.legacy[6] = (uint8_t)(s.layout == qncanon::LAYOUT_RGB24 ? 0u : 2u);
    s.legacy[7] = 0u;
    qncanon::wr32le(s.legacy.data() + 16, 4u | 0x400u | 0x800u | (mask << 12));
    std::vector<uint8_t> dec(s.raw.size(), 0xCCu);
    if (qncore::decode_frame(s.stream.data(), s.n, dec.data(), dec.size(), qncore::UNPACK_SIMD) != 0 || dec != s.raw)
        fail("integrated roundtrip failed " + s.id);
    std::fill(dec.begin(), dec.end(), 0xCCu);
    if (qnref_isa_decode(s.layout, s.legacy.data(), s.n, dec.data(), dec.size(), s.w, s.h, qncore::UNPACK_SIMD, policy) != 0 || dec != s.raw)
        fail("opt_avx2 reference roundtrip failed " + s.id);
    std::fill(dec.begin(), dec.end(), 0xCCu);
    if (qnref_geom_decode(s.layout, s.legacy.data(), s.n, dec.data(), dec.size(), s.w, s.h, qncore::UNPACK_SIMD, policy) != 0 || dec != s.raw)
        fail("geometry reference roundtrip failed " + s.id);
    scan_stream(s);
    std::printf("[encode] %-42s bytes=%zu bpp=%.4f tags(run/t2/t3/t4/t5/t6/raw)=%llu/%llu/%llu/%llu/%llu/%llu/%llu tail=%llu\n",
        s.id.c_str(), s.n, 8.0 * (double)s.n / (double)s.pixels(),
        (unsigned long long)s.tag_cnt[0x00], (unsigned long long)s.tag_cnt[0x01], (unsigned long long)s.tag_cnt[0x06],
        (unsigned long long)s.tag_cnt[0x02], (unsigned long long)s.tag_cnt[0x07], (unsigned long long)s.tag_cnt[0x08],
        (unsigned long long)s.tag_cnt[0x03], (unsigned long long)s.tails);
    std::fflush(stdout);
}

struct Sample { double ns = 0; uint64_t tsc = 0; long long cycles = -1, instr = -1, branches = -1, misses = -1; };
struct DirSummary {
    bool valid = false; size_t samples = 0;
    double median_ns = 0, min_ns = 0, p5_ns = 0, p95_ns = 0, max_ns = 0, mpps = 0;
    double median_tsc = 0, median_cycles = -1, median_instr = -1, median_branches = -1, median_misses = -1;
    double tsc_per_input_byte = 0, hw_cycles_per_input_byte = -1, instr_per_input_byte = -1, branches_per_input_byte = -1, misses_per_input_byte = -1;
};
static DirSummary summarize(const std::vector<Sample>& v, uint64_t pixels, size_t input_bytes) {
    DirSummary r; if (v.empty()) return r; r.valid = true; r.samples = v.size();
    std::vector<double> ns, tsc, cyc, ins, br, bm;
    for (size_t i = 0; i < v.size(); ++i) {
        ns.push_back(v[i].ns); tsc.push_back((double)v[i].tsc);
        if (v[i].cycles > 0) cyc.push_back((double)v[i].cycles);
        if (v[i].instr > 0) ins.push_back((double)v[i].instr);
        if (v[i].branches >= 0) br.push_back((double)v[i].branches);
        if (v[i].misses >= 0) bm.push_back((double)v[i].misses);
    }
    std::sort(ns.begin(), ns.end()); r.min_ns = ns.front(); r.max_ns = ns.back();
    r.median_ns = median_sorted(ns); r.p5_ns = percentile_sorted(ns, 0.05); r.p95_ns = percentile_sorted(ns, 0.95);
    r.mpps = r.median_ns > 0 ? ((double)pixels / (r.median_ns * 1e-9)) / 1e6 : 0.0;
    r.median_tsc = median_of(tsc);
    const double inb = input_bytes ? (double)input_bytes : 1.0;
    r.tsc_per_input_byte = r.median_tsc / inb;
    if (cyc.size() == v.size()) { r.median_cycles = median_of(cyc); r.hw_cycles_per_input_byte = r.median_cycles / inb; }
    if (ins.size() == v.size()) { r.median_instr = median_of(ins); r.instr_per_input_byte = r.median_instr / inb; }
    if (br.size() == v.size()) { r.median_branches = median_of(br); r.branches_per_input_byte = r.median_branches / inb; }
    if (bm.size() == v.size()) { r.median_misses = median_of(bm); r.misses_per_input_byte = r.median_misses / inb; }
    return r;
}
static std::string dir_json(const DirSummary& s, const std::vector<Sample>& v) {
    char b[2048];
    std::snprintf(b, sizeof b, "{\"valid\": true, \"samples\": %zu, \"median_ns\": %.1f, \"min_ns\": %.1f, \"p5_ns\": %.1f, \"p95_ns\": %.1f, \"max_ns\": %.1f, \"mpps\": %.4f",
        s.samples, s.median_ns, s.min_ns, s.p5_ns, s.p95_ns, s.max_ns, s.mpps);
    std::string out = b;
    std::snprintf(b, sizeof b, ", \"median_tsc\": %.1f, \"median_hw_cycles\": %.1f, \"median_hw_instr\": %.1f, \"median_branches\": %.1f, \"median_branch_misses\": %.1f",
        s.median_tsc, s.median_cycles, s.median_instr, s.median_branches, s.median_misses);
    out += b;
    std::snprintf(b, sizeof b, ", \"tsc_cycles_per_input_byte\": %.6f, \"hw_cycles_per_input_byte\": %.6f, \"instr_per_input_byte\": %.6f, \"branches_per_input_byte\": %.6f, \"branch_misses_per_input_byte\": %.6f",
        s.tsc_per_input_byte, s.hw_cycles_per_input_byte, s.instr_per_input_byte, s.branches_per_input_byte, s.misses_per_input_byte);
    out += b;
    out += ", \"samples_ns\": [";
    for (size_t i = 0; i < v.size(); ++i) { std::snprintf(b, sizeof b, "%s%.1f", i ? ", " : "", v[i].ns); out += b; }
    out += "], \"samples_hw_cycles\": [";
    for (size_t i = 0; i < v.size(); ++i) { std::snprintf(b, sizeof b, "%s%lld", i ? ", " : "", v[i].cycles); out += b; }
    out += "], \"samples_hw_instr\": [";
    for (size_t i = 0; i < v.size(); ++i) { std::snprintf(b, sizeof b, "%s%lld", i ? ", " : "", v[i].instr); out += b; }
    out += "], \"samples_branch_misses\": [";
    for (size_t i = 0; i < v.size(); ++i) { std::snprintf(b, sizeof b, "%s%lld", i ? ", " : "", v[i].misses); out += b; }
    out += "]}";
    return out;
}

enum Variant { V_INTEGRATED = 0, V_OPT_AVX2 = 1, V_GEOMETRY = 2, V_COUNT = 3 };
static const char* kVarNames[V_COUNT] = { "integrated", "opt_avx2", "geometry" };

struct Op {
    int variant = 0;
    const Scenario* sc = nullptr;
    std::vector<uint8_t> dst;
    std::vector<Sample> samples;
    bool decode_once() {
        if (variant == V_INTEGRATED)
            return qncore::decode_frame(sc->stream.data(), sc->n, dst.data(), dst.size(), qncore::UNPACK_SIMD) == qncanon::DEC_OK;
        if (variant == V_OPT_AVX2)
            return qnref_isa_decode(sc->layout, sc->legacy.data(), sc->n, dst.data(), dst.size(), sc->w, sc->h, qncore::UNPACK_SIMD, qncanon::POLICY_2_4_5) == qncanon::DEC_OK;
        return qnref_geom_decode(sc->layout, sc->legacy.data(), sc->n, dst.data(), dst.size(), sc->w, sc->h, qncore::UNPACK_SIMD, qncanon::POLICY_2_4_5) == qncanon::DEC_OK;
    }
    bool verify() const { return dst.size() == sc->raw.size() && std::memcmp(dst.data(), sc->raw.data(), dst.size()) == 0; }
};
static void run_sample(Op& op, PerfCounters& perf, Sample& sm) {
    long long c[PerfCounters::NC];
    perf.start();
    const double t0 = now_raw_ns();
    const uint64_t c0 = rdtscp_now();
    const bool ok = op.decode_once();
    const uint64_t c1 = rdtscp_now();
    const double t1 = now_raw_ns();
    perf.stop(c);
    if (!ok) fail("decode failed for " + std::string(kVarNames[op.variant]) + " on " + op.sc->id);
    if (!op.verify()) fail("verification failed for " + std::string(kVarNames[op.variant]) + " on " + op.sc->id);
    sm.ns = t1 - t0; sm.tsc = c1 - c0;
    sm.cycles = c[0]; sm.instr = c[1]; sm.branches = c[2]; sm.misses = c[3];
}

} // namespace

int main(int argc, char** argv) {
    int samples = 25, warmup = 3, cpu = 1, round = 1;
    std::string out_path = "research/qoi-next/integrate-core/results/smoke.json";
    std::string items = "all";
    std::string real_dir = "bin/qoi-next-research/data/real";
    std::string round3_dir = "bin/qoi-next-research/data/round3";
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto need = [&]() -> std::string { if (i + 1 >= argc) fail("missing value for " + a); return std::string(argv[++i]); };
        if (a == "--samples") samples = std::atoi(need().c_str());
        else if (a == "--warmup") warmup = std::atoi(need().c_str());
        else if (a == "--cpu") cpu = std::atoi(need().c_str());
        else if (a == "--round") round = std::atoi(need().c_str());
        else if (a == "--out") out_path = need();
        else if (a == "--items") items = need();
        else if (a == "--real-dir") real_dir = need();
        else if (a == "--round3-dir") round3_dir = need();
        else fail("unknown argument: " + a);
    }
    if (samples < 1 || warmup < 0 || round < 0) fail("bad sample/warmup/round");
    pin_cpu(cpu);
    const int pinned_cpu = sched_getcpu();
    const double tsc_ghz = calibrate_tsc_ghz();
    const std::string start_utc = utc_now();
    const std::string load_start = loadavg_string();
    const long hwm_start = proc_status_kb("VmHWM");
    std::printf("[env] integrated=qncore/canonical opt_avx2=qnref_isa geometry=qnref_geom cpu=%d tsc=%.4f GHz gcc=%s loadavg=%s\n",
                pinned_cpu, tsc_ghz, compiler_string().c_str(), load_start.c_str());
    std::fflush(stdout);

    std::vector<std::unique_ptr<Scenario> > all;
    add_generated(all, 1024u);
    add_real(all, real_dir);
    add_corpus(all, round3_dir);
    const std::vector<std::string> toks = split_csv(items);
    const bool all_flag = (toks.size() == 1u && toks[0] == "all");
    auto selected = [&](const Scenario& s) {
        if (all_flag || toks.empty()) return true;
        for (size_t i = 0; i < toks.size(); ++i) if (s.id.compare(0, toks[i].size(), toks[i]) == 0) return true;
        return false;
    };
    PerfCounters perf; perf.open();
    const bool perf_ok = perf.fd[0] >= 0;
    std::vector<std::string> scen_json;
    int ran = 0;
    for (size_t si = 0; si < all.size(); ++si) {
        Scenario& s = *all[si];
        if (!selected(s)) continue;
        preencode(s);
        const std::string load_before = loadavg_string();
        Op ops[V_COUNT];
        for (int v = 0; v < V_COUNT; ++v) { ops[v].variant = v; ops[v].sc = &s; ops[v].dst.assign(s.raw.size(), 0u); }
        for (int v = 0; v < V_COUNT; ++v) {
            if (!(ops[v].decode_once() && ops[v].verify())) fail(std::string("preverify failed for ") + kVarNames[v] + " on " + s.id);
        }
        for (int w = 0; w < warmup; ++w)
            for (int v = 0; v < V_COUNT; ++v)
                if (!(ops[v].decode_once() && ops[v].verify())) fail(std::string("warmup failed for ") + kVarNames[v] + " on " + s.id);
        for (int smp = 0; smp < samples; ++smp) {
            for (int k = 0; k < V_COUNT; ++k) {
                Op& op = ops[(smp + k) % V_COUNT];
                Sample sm;
                run_sample(op, perf, sm);
                op.samples.push_back(sm);
            }
        }
        const std::string load_after = loadavg_string();
        DirSummary sum[V_COUNT];
        // Counters are normalized per raw input frame byte (same convention as isa-opt/geometry REPORTs).
        for (int v = 0; v < V_COUNT; ++v) sum[v] = summarize(ops[v].samples, s.pixels(), s.raw.size());
        char b[2048];
        std::snprintf(b, sizeof b, "    {\"id\": \"%s\", \"group\": \"%s\", \"layout\": \"%s\", \"width\": %u, \"height\": %u, \"pixels\": %llu, \"raw_bytes\": %zu, \"stream_bytes\": %zu, \"bpp\": %.6f, \"loadavg_before\": \"%s\", \"loadavg_after\": \"%s\",\n",
            json_escape(s.id).c_str(), json_escape(s.group).c_str(), layout_name(s.layout), s.w, s.h,
            (unsigned long long)s.pixels(), s.raw.size(), s.n, 8.0 * (double)s.n / (double)s.pixels(),
            json_escape(load_before).c_str(), json_escape(load_after).c_str());
        std::string sj = b;
        std::snprintf(b, sizeof b, "      \"tags\": {\"full\": %llu, \"run\": %llu, \"diff2\": %llu, \"diff3\": %llu, \"diff4\": %llu, \"diff5\": %llu, \"diff6\": %llu, \"raw\": %llu, \"tails\": %llu, \"tail_samples\": %llu},\n",
            (unsigned long long)s.full, (unsigned long long)s.tag_cnt[0x00], (unsigned long long)s.tag_cnt[0x01],
            (unsigned long long)s.tag_cnt[0x06], (unsigned long long)s.tag_cnt[0x02], (unsigned long long)s.tag_cnt[0x07],
            (unsigned long long)s.tag_cnt[0x08], (unsigned long long)s.tag_cnt[0x03], (unsigned long long)s.tails, (unsigned long long)s.tail_samples);
        sj += b;
        sj += "      \"variants\": {\n";
        for (int v = 0; v < V_COUNT; ++v) {
            sj += std::string("        \"") + kVarNames[v] + "\": " + dir_json(sum[v], ops[v].samples) + (v + 1 < V_COUNT ? ",\n" : "\n");
        }
        sj += "      }\n    }";
        scen_json.push_back(sj);
        ++ran;
        std::printf("[scenario] %-42s integrated %.0f | opt_avx2 %.0f | geometry %.0f MP/s  instr/B %.3f/%.3f/%.3f\n",
            s.id.c_str(), sum[0].mpps, sum[1].mpps, sum[2].mpps,
            sum[0].instr_per_input_byte, sum[1].instr_per_input_byte, sum[2].instr_per_input_byte);
        std::fflush(stdout);
    }
    if (ran == 0) fail("no scenario selected");
    const std::string load_end = loadavg_string();
    const long hwm_end = proc_status_kb("VmHWM");
    const std::string end_utc = utc_now();
    FILE* f = std::fopen(out_path.c_str(), "wb");
    if (!f) fail("cannot write " + out_path);
    std::fprintf(f, "{\n  \"schema\": \"qoi-next-integrate-core-bench-v1\", \"round\": %d,\n", round);
    std::fprintf(f, "  \"generated_utc\": \"%s\", \"finished_utc\": \"%s\",\n", start_utc.c_str(), end_utc.c_str());
    std::fprintf(f, "  \"host\": {\"cpu_model\": \"%s\", \"nproc\": %ld, \"kernel\": \"%s\"},\n",
        json_escape(cpu_model()).c_str(), sysconf(_SC_NPROCESSORS_ONLN), json_escape(trim_copy(read_small_file("/proc/sys/kernel/osrelease"))).c_str());
    std::fprintf(f, "  \"compiler\": \"%s\", \"build_flags\": \"%s\",\n", json_escape(compiler_string()).c_str(), json_escape(QN_CORE_BUILD_FLAGS).c_str());
    std::fprintf(f, "  \"variants\": {\"integrated\": \"qn_core_decode.hpp canonical QNXC v1, -O2 -mavx2 (isa-opt opt_avx2 + geometry arbitrary W/H)\", \"opt_avx2\": \"isa-opt qn_isa_decode.hpp -O2 -mavx2, legacy QNXT header, no geometry path\", \"geometry\": \"geometry qn_geom_decode.hpp -O2 SSE2, legacy QNXT header, no AVX2/constexpr LUT/pshufb\"},\n");
    std::fprintf(f, "  \"policy\": \"2_4_5\", \"unpack\": \"simd\", \"tsc_ghz\": %.5f, \"cpu_pinned\": %d, \"sched_getcpu_start\": %d,\n", tsc_ghz, cpu, pinned_cpu);
    std::fprintf(f, "  \"samples\": %d, \"warmup\": %d, \"perf_available\": %s, \"perf_multiplexed\": %s,\n", samples, warmup, perf_ok ? "true" : "false", perf.multiplexed ? "true" : "false");
    std::fprintf(f, "  \"loadavg_at_start\": \"%s\", \"loadavg_at_end\": \"%s\", \"vmhwm_kb_start\": %ld, \"vmhwm_kb_end\": %ld,\n", json_escape(load_start).c_str(), json_escape(load_end).c_str(), hwm_start, hwm_end);
    std::fprintf(f, "  \"model_notes\": \"same-process paired decode of the same {2,4,5} payload; integrated uses the canonical QNXC header; opt_avx2 and geometry use the legacy QNXT header written from the same canonical stream (payload untouched); every timed sample byte-verified; instr/B, branches/B, misses/B normalized per raw frame input byte; bpp includes the 32-byte header\",\n");
    std::fprintf(f, "  \"scenarios\": [\n");
    for (size_t i = 0; i < scen_json.size(); ++i) std::fprintf(f, "%s%s\n", scen_json[i].c_str(), i + 1 < scen_json.size() ? "," : "");
    std::fprintf(f, "  ]\n}\n");
    std::fclose(f);
    std::printf("[core_bench] round=%d scenarios=%d samples=%d warmup=%d out=%s loadavg=%s\n", round, ran, samples, warmup, out_path.c_str(), load_end.c_str());
    return 0;
}

