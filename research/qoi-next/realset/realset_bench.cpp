// QOI Next round-6 realset benchmark (experiment only).
// One program, one pinned CPU, one interleaved measurement: for each real item
// and layout it pre-encodes geometry streams for the selected policies, checks
// geometry vs untouched lean-hot encoder bytes and SIMD roundtrips, then times
//   decode: hot-{p}, geom-{p}, LZ4 frame, QOI (RGB24 only) / QOY (I420,NV12)
//   encode: geom-{p}, LZ4 frame, QOI / QOY (e2e includes planar<->QOY block conversion)
// Every warmup and timed output is byte-verified against the raw frame.
// Metrics: CLOCK_MONOTONIC_RAW ns median/p5/p95, MP/s from median, P95 MP/s,
// perf_event_open cycles/instructions/branches/misses per raw input byte.
// QOI/QOY are the untouched reference implementations from third_party/ via
// benchmark/qoi_ref.cpp and benchmark/qoy_ref.c (arena malloc), not qoipp/qoypp.
#include <algorithm>
#include <cerrno>
#include <cmath>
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

#include "geometry_dispatch.hpp"
#include "qoi_ref.hpp"
#include "qoy_ref.h"
#include "qoypp_bench_image.hpp"
#include <lz4frame.h>

namespace qng = qngeom;

static void fail(const std::string& msg) { std::fprintf(stderr, "realset_bench: %s\n", msg.c_str()); std::exit(1); }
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
static std::vector<std::string> split_tokens(const std::string& s, char sep, bool keep_empty) {
    std::vector<std::string> out; size_t p = 0;
    while (p <= s.size()) {
        size_t c = s.find(sep, p); if (c == std::string::npos) c = s.size();
        std::string t = s.substr(p, c - p);
        if (keep_empty || !t.empty()) out.push_back(t);
        if (c == s.size()) break;
        p = c + 1;
    }
    return out;
}
static std::vector<std::string> split_csv(const std::string& s) { std::vector<std::string> out; size_t p = 0; while (p <= s.size()) { size_t c = s.find(',', p); if (c == std::string::npos) c = s.size(); std::string t = trim_copy(s.substr(p, c - p)); if (!t.empty()) out.push_back(t); if (c == s.size()) break; p = c + 1; } return out; }

static cpu_set_t g_allowed; static bool g_allowed_ready = false;
static void init_allowed() { CPU_ZERO(&g_allowed); if (sched_getaffinity(0, sizeof g_allowed, &g_allowed) != 0) fail("sched_getaffinity"); g_allowed_ready = true; }
static void pin_cpu(int cpu) { if (!g_allowed_ready) init_allowed(); if (cpu < 0 || cpu >= CPU_SETSIZE || !CPU_ISSET(cpu, &g_allowed)) fail("CPU not allowed: " + std::to_string(cpu)); cpu_set_t set; CPU_ZERO(&set); CPU_SET(cpu, &set); if (sched_setaffinity(0, sizeof set, &set) != 0) fail("sched_setaffinity"); }

struct PerfCounters {
    enum { NC = 4 };
    int fd[NC];
    bool multiplexed;
    PerfCounters() : multiplexed(false) { for (int i = 0; i < NC; ++i) fd[i] = -1; }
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

static std::vector<uint8_t> read_file(const std::string& path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) fail("cannot open " + path);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

struct Item { std::string id, category, group; uint32_t w = 0, h = 0; int has_alpha = 0, alpha_varying = 0; std::string path[3]; };

static std::vector<Item> load_items(const std::string& path) {
    std::ifstream in(path.c_str()); if (!in) fail("cannot open items tsv " + path);
    std::vector<Item> items; std::string line; int lineno = 0;
    while (std::getline(in, line)) {
        ++lineno; if (!line.empty() && line.back() == '\r') line.pop_back();
        if (trim_copy(line).empty()) continue;
        std::vector<std::string> f = split_tokens(line, '\t', true);
        if (lineno == 1 && f.size() > 0 && f[0] == "id") continue;
        if (f.size() != 10) fail("bad items tsv line " + std::to_string(lineno) + " fields=" + std::to_string(f.size()));
        Item it; it.id = f[0]; it.category = f[1]; it.group = f[2]; it.w = (uint32_t)std::strtoul(f[3].c_str(), nullptr, 10); it.h = (uint32_t)std::strtoul(f[4].c_str(), nullptr, 10);
        it.has_alpha = std::atoi(f[5].c_str()); it.alpha_varying = std::atoi(f[6].c_str());
        it.path[0] = f[7]; it.path[1] = f[8]; it.path[2] = f[9];
        items.push_back(it);
    }
    if (items.empty()) fail("no items in " + path);
    return items;
}

struct Sample { double ns = 0; uint64_t tsc = 0; long long cycles = -1, instr = -1, branches = -1, misses = -1; };

enum OpKind { K_HOT_DEC = 0, K_GEOM_DEC, K_GEOM_ENC, K_LZ4_DEC, K_LZ4_ENC, K_QOI_DEC, K_QOI_ENC, K_QOY_DEC, K_QOY_ENC };

struct Case {
    Item it; int layout = 0;
    std::vector<uint8_t> raw;
    std::vector<uint8_t> stream[2];      // pre-encoded geometry/hot stream per selected policy index
    std::vector<uint8_t> dec_dst;        // shared output for hot/geom/lz4 decodes and lz4-enc verification
    std::vector<uint8_t> lz4_comp; size_t lz4_size = 0;
    std::vector<uint8_t> qoi_enc;
    std::vector<uint8_t> qoy_orig_blocks; size_t qoy_blocks_bytes = 0;
    std::vector<uint8_t> qoy_enc;
    qoypp_bench::layout_image qoy_img;
};

struct Op {
    std::string name, codec, policy, direction;
    int kind = 0, policy_id = -1, policy_value = -1;
    Case* c = nullptr;
    size_t input_bytes = 0, stream_bytes = 0;
    std::vector<Sample> samples;
    // lz4
    LZ4F_preferences_t prefs; LZ4F_cctx* cctx = nullptr; LZ4F_dctx* dctx = nullptr;
    std::vector<uint8_t> comp;
    // qoi
    std::vector<uint8_t> arena; qoi_desc qdesc; int last_len = 0;
    // geometry encode output
    std::vector<uint8_t> enc_buf;
    // qoy
    std::vector<uint8_t> scratch_blocks; qoypp_bench::layout_image out_img; int last_rc = 0;
    ~Op() { if (cctx) LZ4F_freeCompressionContext(cctx); if (dctx) LZ4F_freeDecompressionContext(dctx); }
};

static LZ4F_preferences_t lz4_prefs() {
    LZ4F_preferences_t p; std::memset(&p, 0, sizeof p);
    p.frameInfo.blockSizeID = LZ4F_max64KB;
    p.frameInfo.blockMode = LZ4F_blockLinked;
    p.frameInfo.contentChecksumFlag = LZ4F_noContentChecksum;
    p.compressionLevel = 0; p.autoFlush = 0;
    return p;
}
static size_t lz4_encode_frame(LZ4F_cctx* cctx, const LZ4F_preferences_t& prefs, const uint8_t* src, size_t n, uint8_t* dst, size_t cap) {
    const size_t h = LZ4F_compressBegin(cctx, dst, cap, &prefs); if (LZ4F_isError(h)) return 0;
    const size_t b = LZ4F_compressUpdate(cctx, dst + h, cap - h, src, n, nullptr); if (LZ4F_isError(b)) return 0;
    const size_t e = LZ4F_compressEnd(cctx, dst + h + b, cap - h - b, nullptr); if (LZ4F_isError(e)) return 0;
    return h + b + e;
}
static bool lz4_decode_frame(LZ4F_dctx* dctx, const uint8_t* src, size_t sn, uint8_t* dst, size_t dn, size_t* out_n) {
    size_t sp = 0, dp = 0;
    for (int guard = 0; guard < 10000000; ++guard) {
        size_t consumed = sn - sp, produced = dn - dp;
        size_t ret = LZ4F_decompress(dctx, dst + dp, &produced, src + sp, &consumed, nullptr);
        if (LZ4F_isError(ret)) return false;
        sp += consumed; dp += produced;
        if (ret == 0) { *out_n = dp; return true; }
        if (consumed == 0 && produced == 0) return false;
    }
    return false;
}
static uint64_t qoy_encode_max_size(uint32_t w, uint32_t h) {
    const uint64_t iw = ((uint64_t)w + 1u) & ~1ULL, ih = ((uint64_t)h + 1u) & ~1ULL;
    const uint64_t blocks = (iw * ih + 3ULL) >> 2;
    return 14ULL + blocks * 7ULL + 8ULL;
}
static qoypp_bench::layout_image layout_image_from_raw(const std::vector<uint8_t>& raw, int layout, uint32_t w, uint32_t h) {
    qoypp_bench::layout_image img;
    img.layout = layout == qng::LAYOUT_I420 ? qoypp_bench::layout_kind::yuv420p : qoypp_bench::layout_kind::nv12;
    img.width = w; img.height = h; img.cw = (w + 1u) / 2u; img.ch = (h + 1u) / 2u;
    const size_t n = (size_t)w * h, cn = (size_t)img.cw * img.ch;
    if (raw.size() != n + 2u * cn) fail("bad raw size for layout image");
    img.y.assign(raw.begin(), raw.begin() + n);
    if (layout == qng::LAYOUT_I420) {
        img.u.assign(raw.begin() + n, raw.begin() + n + cn);
        img.v.assign(raw.begin() + n + cn, raw.begin() + n + 2u * cn);
    } else {
        img.uv.assign(raw.begin() + n, raw.begin() + n + 2u * cn);
    }
    return img;
}
static bool layout_image_matches_raw(const qoypp_bench::layout_image& img, const std::vector<uint8_t>& raw, uint32_t w, uint32_t h) {
    const size_t n = (size_t)w * h, cn = (size_t)img.cw * img.ch;
    if (img.y.size() != n || std::memcmp(img.y.data(), raw.data(), n) != 0) return false;
    if (img.layout == qoypp_bench::layout_kind::nv12)
        return img.uv.size() == 2u * cn && std::memcmp(img.uv.data(), raw.data() + n, 2u * cn) == 0;
    return img.u.size() == cn && img.v.size() == cn &&
           std::memcmp(img.u.data(), raw.data() + n, cn) == 0 &&
           std::memcmp(img.v.data(), raw.data() + n + cn, cn) == 0;
}

static void build_baselines(Case& c) {
    const uint32_t w = c.it.w, h = c.it.h;
    // LZ4 frame level 0, 64 KB linked blocks, no checksum: same settings as the lean-hot benchmark.
    {
        const LZ4F_preferences_t prefs = lz4_prefs();
        LZ4F_cctx* cctx = nullptr; if (LZ4F_isError(LZ4F_createCompressionContext(&cctx, LZ4F_VERSION))) fail("LZ4 create cctx");
        const size_t cap = LZ4F_compressFrameBound(c.raw.size(), &prefs);
        std::vector<uint8_t> comp(cap, 0);
        const size_t n = lz4_encode_frame(cctx, prefs, c.raw.data(), c.raw.size(), comp.data(), cap);
        LZ4F_freeCompressionContext(cctx);
        if (n == 0) fail("LZ4 golden encode failed for " + c.it.id);
        c.lz4_comp.assign(comp.begin(), comp.begin() + n); c.lz4_size = n;
        LZ4F_dctx* dctx = nullptr; if (LZ4F_isError(LZ4F_createDecompressionContext(&dctx, LZ4F_VERSION))) fail("LZ4 create dctx");
        std::vector<uint8_t> dec(c.raw.size(), 0); size_t out = 0;
        const bool ok = lz4_decode_frame(dctx, c.lz4_comp.data(), c.lz4_size, dec.data(), dec.size(), &out);
        LZ4F_freeDecompressionContext(dctx);
        if (!ok || out != c.raw.size() || std::memcmp(dec.data(), c.raw.data(), out) != 0) fail("LZ4 golden roundtrip failed for " + c.it.id);
    }
    if (c.layout == qng::LAYOUT_RGB24) {
        const size_t bound = 22u + (size_t)w * h * 4u;
        const size_t asz = std::max(bound, (size_t)w * h * 3u) + 64u;
        std::vector<uint8_t> arena(asz, 0);
        qoipp_bench::qoi_ref_set_arena(arena.data());
        qoi_desc d; std::memset(&d, 0, sizeof d); d.width = w; d.height = h; d.channels = 3; d.colorspace = 0;
        int len = 0; void* p = qoi_encode(c.raw.data(), &d, &len);
        if (p == nullptr || len <= 0 || (size_t)len > bound) fail("QOI golden encode failed for " + c.it.id);
        c.qoi_enc.assign(arena.begin(), arena.begin() + len);
        qoipp_bench::qoi_ref_set_arena(arena.data());
        qoi_desc dd; std::memset(&dd, 0, sizeof dd);
        void* q = qoi_decode(c.qoi_enc.data(), len, &dd, 3);
        if (q == nullptr || dd.width != w || dd.height != h || dd.channels != 3 || std::memcmp(q, c.raw.data(), c.raw.size()) != 0)
            fail("QOI golden roundtrip failed for " + c.it.id);
    } else {
        c.qoy_img = layout_image_from_raw(c.raw, c.layout, w, h);
        const size_t cn = (size_t)c.qoy_img.cw * c.qoy_img.ch;
        c.qoy_blocks_bytes = cn * 6u;
        c.qoy_orig_blocks.assign(c.qoy_blocks_bytes + 4u, 0);
        qoypp_bench::layout_to_blocks(c.qoy_img, c.qoy_orig_blocks.data());
        const size_t asz = (size_t)std::max<uint64_t>(qoy_encode_max_size(w, h), (uint64_t)c.qoy_blocks_bytes) + 64u;
        std::vector<uint8_t> arena(asz, 0);
        qoy_ref_set_arena(arena.data());
        const int len = qoy_ref_encode_blocks(c.qoy_orig_blocks.data(), w, h, 3u, 0u);
        if (len <= 0 || (size_t)len > asz) fail("QOY golden encode failed for " + c.it.id);
        c.qoy_enc.assign(arena.begin(), arena.begin() + len);
        qoy_ref_set_arena(arena.data());
        const int rc = qoy_ref_decode_blocks(c.qoy_enc.data(), len, 3u);
        if (rc != 0 || std::memcmp(arena.data(), c.qoy_orig_blocks.data(), c.qoy_blocks_bytes) != 0) fail("QOY golden roundtrip failed for " + c.it.id);
        qoypp_bench::layout_image chk;
        qoypp_bench::blocks_to_layout(arena.data(), w, h, c.qoy_img.layout, chk);
        if (!layout_image_matches_raw(chk, c.raw, w, h)) fail("QOY golden layout roundtrip failed for " + c.it.id);
    }
}

static bool timed_call(Op& op) {
    Case& c = *op.c;
    const uint32_t w = c.it.w, h = c.it.h;
    switch (op.kind) {
    case K_HOT_DEC:
        return gdisp::decode(gdisp::REF_HOT, c.layout, c.stream[op.policy_id].data(), c.stream[op.policy_id].size(), c.dec_dst.data(), c.dec_dst.size(), w, h, qng::UNPACK_SIMD, op.policy_value) == qng::DEC_OK;
    case K_GEOM_DEC:
        return gdisp::decode(gdisp::REF_GEOM, c.layout, c.stream[op.policy_id].data(), c.stream[op.policy_id].size(), c.dec_dst.data(), c.dec_dst.size(), w, h, qng::UNPACK_SIMD, op.policy_value) == qng::DEC_OK;
    case K_GEOM_ENC: {
        size_t n = 0;
        const int st = gdisp::encode(gdisp::REF_GEOM, c.layout, c.raw.data(), w, h, op.enc_buf.data(), op.enc_buf.size(), &n, op.policy_value);
        op.last_len = (int)n; return st == qng::DEC_OK && n >= 32u && n <= op.enc_buf.size();
    }
    case K_LZ4_DEC: { size_t n = 0; return lz4_decode_frame(op.dctx, c.lz4_comp.data(), c.lz4_size, c.dec_dst.data(), c.raw.size(), &n) && n == c.raw.size(); }
    case K_LZ4_ENC: { const size_t n = lz4_encode_frame(op.cctx, op.prefs, c.raw.data(), c.raw.size(), op.comp.data(), op.comp.size()); op.last_len = (int)n; return n > 0; }
    case K_QOI_ENC: { qoipp_bench::qoi_ref_set_arena(op.arena.data()); int len = 0; void* p = qoi_encode(c.raw.data(), &op.qdesc, &len); op.last_len = len; return p == op.arena.data() && len > 0; }
    case K_QOI_DEC: { qoipp_bench::qoi_ref_set_arena(op.arena.data()); qoi_desc d; std::memset(&d, 0, sizeof d); void* p = qoi_decode(c.qoi_enc.data(), (int)c.qoi_enc.size(), &d, 3); return p == op.arena.data(); }
    case K_QOY_ENC: {
        qoypp_bench::layout_to_blocks(c.qoy_img, op.scratch_blocks.data());
        qoy_ref_set_arena(op.arena.data());
        const int len = qoy_ref_encode_blocks(op.scratch_blocks.data(), w, h, 3u, 0u);
        op.last_len = len; return len > 0;
    }
    case K_QOY_DEC: {
        qoy_ref_set_arena(op.arena.data());
        const int rc = qoy_ref_decode_blocks(c.qoy_enc.data(), (int)c.qoy_enc.size(), 3u);
        op.last_rc = rc; if (rc != 0) return false;
        qoypp_bench::blocks_to_layout(op.arena.data(), w, h, c.qoy_img.layout, op.out_img);
        return true;
    }
    }
    return false;
}

static bool verify_once(Op& op) {
    Case& c = *op.c;
    switch (op.kind) {
    case K_HOT_DEC: case K_GEOM_DEC: case K_LZ4_DEC:
        return std::memcmp(c.dec_dst.data(), c.raw.data(), c.raw.size()) == 0;
    case K_GEOM_ENC:
        return op.last_len > 0 && (size_t)op.last_len == c.stream[op.policy_id].size() &&
               std::memcmp(op.enc_buf.data(), c.stream[op.policy_id].data(), (size_t)op.last_len) == 0;
    case K_LZ4_ENC: {
        if (op.last_len <= 0) return false;
        size_t n = 0;
        if (!lz4_decode_frame(op.dctx, op.comp.data(), (size_t)op.last_len, c.dec_dst.data(), c.raw.size(), &n)) return false;
        return n == c.raw.size() && std::memcmp(c.dec_dst.data(), c.raw.data(), n) == 0;
    }
    case K_QOI_ENC:
        return op.last_len > 0 && (size_t)op.last_len == c.qoi_enc.size() && std::memcmp(op.arena.data(), c.qoi_enc.data(), (size_t)op.last_len) == 0;
    case K_QOI_DEC:
        return std::memcmp(op.arena.data(), c.raw.data(), c.raw.size()) == 0;
    case K_QOY_ENC:
        return op.last_len > 0 && (size_t)op.last_len == c.qoy_enc.size() &&
               std::memcmp(op.scratch_blocks.data(), c.qoy_orig_blocks.data(), c.qoy_blocks_bytes) == 0 &&
               std::memcmp(op.arena.data(), c.qoy_enc.data(), (size_t)op.last_len) == 0;
    case K_QOY_DEC:
        return op.last_rc == 0 && layout_image_matches_raw(op.out_img, c.raw, c.it.w, c.it.h);
    }
    return false;
}

static std::unique_ptr<Op> make_op(Case& c, int kind, int policy_id, const std::vector<int>& pols) {
    std::unique_ptr<Op> op(new Op());
    op->c = &c; op->kind = kind; op->policy_id = policy_id; op->policy_value = policy_id >= 0 ? pols[policy_id] : -1;
    op->input_bytes = c.raw.size();
    const uint32_t w = c.it.w, h = c.it.h;
    const std::string pname = policy_id >= 0 ? std::string(qng::policy_name(pols[policy_id])) : std::string();
    switch (kind) {
    case K_HOT_DEC: op->name = "hot-dec-" + pname; op->codec = "hot"; op->policy = pname; op->direction = "decode"; op->stream_bytes = c.stream[policy_id].size(); break;
    case K_GEOM_DEC: op->name = "geom-dec-" + pname; op->codec = "geom"; op->policy = pname; op->direction = "decode"; op->stream_bytes = c.stream[policy_id].size(); break;
    case K_GEOM_ENC:
        op->name = "geom-enc-" + pname; op->codec = "geom"; op->policy = pname; op->direction = "encode";
        op->stream_bytes = c.stream[policy_id].size();
        op->enc_buf.assign(qng::encode_bound(c.layout, w, h), 0xA5u);
        break;
    case K_LZ4_DEC:
        op->name = "lz4-dec"; op->codec = "lz4"; op->direction = "decode"; op->stream_bytes = c.lz4_size;
        if (LZ4F_isError(LZ4F_createDecompressionContext(&op->dctx, LZ4F_VERSION))) fail("LZ4 create dctx");
        break;
    case K_LZ4_ENC:
        op->name = "lz4-enc"; op->codec = "lz4"; op->direction = "encode"; op->stream_bytes = c.lz4_size;
        op->prefs = lz4_prefs();
        if (LZ4F_isError(LZ4F_createCompressionContext(&op->cctx, LZ4F_VERSION))) fail("LZ4 create cctx");
        if (LZ4F_isError(LZ4F_createDecompressionContext(&op->dctx, LZ4F_VERSION))) fail("LZ4 create dctx");
        op->comp.assign(LZ4F_compressFrameBound(c.raw.size(), &op->prefs), 0);
        break;
    case K_QOI_DEC: {
        op->name = "qoi-dec"; op->codec = "qoi"; op->direction = "decode"; op->stream_bytes = c.qoi_enc.size();
        const size_t bound = 22u + (size_t)w * h * 4u, asz = std::max(bound, (size_t)w * h * 3u) + 64u;
        op->arena.assign(asz, 0);
        break;
    }
    case K_QOI_ENC: {
        op->name = "qoi-enc"; op->codec = "qoi"; op->direction = "encode"; op->stream_bytes = c.qoi_enc.size();
        const size_t bound = 22u + (size_t)w * h * 4u, asz = std::max(bound, (size_t)w * h * 3u) + 64u;
        op->arena.assign(asz, 0);
        std::memset(&op->qdesc, 0, sizeof op->qdesc); op->qdesc.width = w; op->qdesc.height = h; op->qdesc.channels = 3; op->qdesc.colorspace = 0;
        break;
    }
    case K_QOY_DEC: case K_QOY_ENC: {
        op->name = kind == K_QOY_DEC ? "qoy-dec" : "qoy-enc"; op->codec = "qoy"; op->direction = kind == K_QOY_DEC ? "decode" : "encode";
        op->stream_bytes = c.qoy_enc.size();
        const size_t asz = (size_t)std::max<uint64_t>(qoy_encode_max_size(w, h), (uint64_t)c.qoy_blocks_bytes) + 64u;
        op->arena.assign(asz, 0);
        if (kind == K_QOY_ENC) op->scratch_blocks = c.qoy_orig_blocks;
        break;
    }
    }
    return op;
}

static void measure_ops(std::vector<std::unique_ptr<Op>>& ops, int samples, int warmup, PerfCounters& perf) {
    if (ops.empty()) return;
    const size_t n = ops.size();
    for (int w = 0; w < warmup; ++w) for (size_t k = 0; k < n; ++k) {
        Op& op = *ops[(w + k) % n];
        if (!timed_call(op) || !verify_once(op)) {
            std::fprintf(stderr, "[debug] op=%s kind=%d last_len=%d stream_size=%zu encbuf=%zu\n", op.name.c_str(), op.kind, op.last_len, op.c->stream[op.policy_id >= 0 ? op.policy_id : 0].size(), op.enc_buf.size());
            if (op.kind == K_GEOM_ENC) { size_t d = 0; size_t nn = std::min((size_t)op.last_len, op.c->stream[op.policy_id].size()); while (d < nn && op.enc_buf[d] == op.c->stream[op.policy_id][d]) ++d; std::fprintf(stderr, "[debug] first_diff=%zu got=%d want=%d encbuf=%d stream=%d\n", d, d < op.enc_buf.size() ? (int)op.enc_buf[d] : -1, d < op.c->stream[op.policy_id].size() ? (int)op.c->stream[op.policy_id][d] : -1, (int)op.enc_buf[0], (int)op.c->stream[op.policy_id][0]); }
            fail("warmup verification failed for " + op.name + " item=" + op.c->it.id);
        }
    }
    for (int s = 0; s < samples; ++s) for (size_t k = 0; k < n; ++k) {
        Op& op = *ops[((size_t)s + k) % n];
        long long c[PerfCounters::NC];
        perf.start();
        const double t0 = now_raw_ns(); const uint64_t c0 = rdtscp_now();
        const bool ok = timed_call(op);
        const uint64_t c1 = rdtscp_now(); const double t1 = now_raw_ns();
        perf.stop(c);
        if (!ok) fail("timed call failed for " + op.name + " item=" + op.c->it.id);
        if (!verify_once(op)) fail("timed verification failed for " + op.name + " item=" + op.c->it.id);
        Sample sm; sm.ns = t1 - t0; sm.tsc = c1 - c0; sm.cycles = c[0]; sm.instr = c[1]; sm.branches = c[2]; sm.misses = c[3];
        op.samples.push_back(sm);
    }
}

struct RowSummary {
    bool valid = false; size_t samples = 0;
    double median_ns = 0, p5_ns = 0, p95_ns = 0, min_ns = 0, max_ns = 0, mpps = 0, p95_mpps = 0;
    double median_instr = -1, instr_per_input_byte = -1, median_cycles = -1, hw_cycles_per_input_byte = -1, median_branches = -1, branches_per_input_byte = -1, median_misses = -1, branch_misses_per_input_byte = -1;
};
static RowSummary summarize(const std::vector<Sample>& v, uint64_t pixels, size_t input_bytes) {
    RowSummary r; if (v.empty()) return r; r.valid = true; r.samples = v.size();
    std::vector<double> ns, ins, cyc, br, bm;
    for (size_t i = 0; i < v.size(); ++i) {
        ns.push_back(v[i].ns);
        if (v[i].instr > 0) ins.push_back((double)v[i].instr);
        if (v[i].cycles > 0) cyc.push_back((double)v[i].cycles);
        if (v[i].branches >= 0) br.push_back((double)v[i].branches);
        if (v[i].misses >= 0) bm.push_back((double)v[i].misses);
    }
    std::sort(ns.begin(), ns.end());
    r.min_ns = ns.front(); r.max_ns = ns.back(); r.median_ns = median_sorted(ns); r.p5_ns = percentile_sorted(ns, 0.05); r.p95_ns = percentile_sorted(ns, 0.95);
    r.mpps = r.median_ns > 0 ? ((double)pixels / (r.median_ns * 1e-9)) / 1e6 : 0.0;
    r.p95_mpps = r.p95_ns > 0 ? ((double)pixels / (r.p95_ns * 1e-9)) / 1e6 : 0.0;
    const double inb = input_bytes ? (double)input_bytes : 1.0;
    if (ins.size() == v.size()) { r.median_instr = median_of(ins); r.instr_per_input_byte = r.median_instr / inb; }
    if (cyc.size() == v.size()) { r.median_cycles = median_of(cyc); r.hw_cycles_per_input_byte = r.median_cycles / inb; }
    if (br.size() == v.size()) { r.median_branches = median_of(br); r.branches_per_input_byte = r.median_branches / inb; }
    if (bm.size() == v.size()) { r.median_misses = median_of(bm); r.branch_misses_per_input_byte = r.median_misses / inb; }
    return r;
}

static void emit_rows(FILE* f, const Op& op, const Case& c, int samples_expected, const std::string& la_before, const std::string& la_after, int& emitted) {
    const RowSummary r = summarize(op.samples, c.it.w ? (uint64_t)c.it.w * c.it.h : 0, op.input_bytes);
    const double pixels = (double)c.it.w * (double)c.it.h;
    const double bpp = pixels > 0 ? 8.0 * (double)op.stream_bytes / pixels : 0.0;
    std::fprintf(f,
        "%s    {\"item\": \"%s\", \"category\": \"%s\", \"group\": \"%s\", \"width\": %u, \"height\": %u, \"pixels\": %llu, \"has_alpha\": %s, \"alpha_varying\": %s, "
        "\"layout\": \"%s\", \"codec\": \"%s\", \"policy\": \"%s\", \"direction\": \"%s\", \"op\": \"%s\", \"input_bytes\": %zu, \"stream_bytes\": %zu, \"bpp\": %.6f, \"samples\": %zu, "
        "\"median_ns\": %.1f, \"p5_ns\": %.1f, \"p95_ns\": %.1f, \"min_ns\": %.1f, \"max_ns\": %.1f, \"mpps\": %.4f, \"p95_mpps\": %.4f, "
        "\"median_hw_cycles\": %.1f, \"median_hw_instr\": %.1f, \"median_branches\": %.1f, \"median_branch_misses\": %.1f, \"hw_cycles_per_input_byte\": %.6f, \"instr_per_input_byte\": %.6f, \"branches_per_input_byte\": %.6f, \"branch_misses_per_input_byte\": %.6f, "
        "\"loadavg_before\": \"%s\", \"loadavg_after\": \"%s\"}",
        emitted ? ",\n" : "", json_escape(c.it.id).c_str(), json_escape(c.it.category).c_str(), json_escape(c.it.group).c_str(), c.it.w, c.it.h, (unsigned long long)((uint64_t)c.it.w * c.it.h),
        c.it.has_alpha ? "true" : "false", c.it.alpha_varying ? "true" : "false", qng::layout_name(c.layout), op.codec.c_str(), op.policy.c_str(), op.direction.c_str(), op.name.c_str(),
        op.input_bytes, op.stream_bytes, bpp, r.samples, r.median_ns, r.p5_ns, r.p95_ns, r.min_ns, r.max_ns, r.mpps, r.p95_mpps,
        r.median_cycles, r.median_instr, r.median_branches, r.median_misses, r.hw_cycles_per_input_byte, r.instr_per_input_byte, r.branches_per_input_byte, r.branch_misses_per_input_byte,
        json_escape(la_before).c_str(), json_escape(la_after).c_str());
    if ((int)r.samples != samples_expected) fail("row sample count mismatch for " + op.name);
    ++emitted;
}

int main(int argc, char** argv) {
    int samples = 25, warmup = 3, cpu = 5, round = 1;
    std::string items_path = "bin/qoi-next-research/build-realset/items.tsv";
    std::string out_path;
    std::string categories_arg = "auto,window,game,photo";
    std::string ids_arg, groups_arg, layouts_arg = "rgb24,i420,nv12", policies_arg = "2_4,2_4_5";
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto need = [&]() -> std::string { if (i + 1 >= argc) fail("missing value for " + a); return std::string(argv[++i]); };
        if (a == "--samples") samples = std::atoi(need().c_str());
        else if (a == "--warmup") warmup = std::atoi(need().c_str());
        else if (a == "--cpu") cpu = std::atoi(need().c_str());
        else if (a == "--round") round = std::atoi(need().c_str());
        else if (a == "--items") items_path = need();
        else if (a == "--out") out_path = need();
        else if (a == "--categories") categories_arg = need();
        else if (a == "--ids") ids_arg = need();
        else if (a == "--groups") groups_arg = need();
        else if (a == "--layouts") layouts_arg = need();
        else if (a == "--policies") policies_arg = need();
        else fail("unknown argument: " + a);
    }
    if (out_path.empty()) fail("--out is required");
    if (samples < 1 || warmup < 0 || round < 1) fail("bad samples/warmup/round");
    std::vector<std::string> cats = split_csv(categories_arg), ids = split_csv(ids_arg), groups = split_csv(groups_arg);
    std::vector<int> layouts, pols;
    for (size_t i = 0; i < split_csv(layouts_arg).size(); ++i) {
        const std::string t = split_csv(layouts_arg)[i];
        if (t == "rgb24") layouts.push_back(qng::LAYOUT_RGB24); else if (t == "i420") layouts.push_back(qng::LAYOUT_I420);
        else if (t == "nv12") layouts.push_back(qng::LAYOUT_NV12); else fail("bad layout " + t);
    }
    for (size_t i = 0; i < split_csv(policies_arg).size(); ++i) {
        const std::string t = split_csv(policies_arg)[i];
        if (t == "2_4") pols.push_back(qng::POLICY_2_4); else if (t == "2_4_5") pols.push_back(qng::POLICY_2_4_5); else fail("bad policy " + t);
    }
    if (layouts.empty() || pols.empty()) fail("no layouts/policies selected");
    auto has = [](const std::vector<std::string>& v, const std::string& s) { for (size_t i = 0; i < v.size(); ++i) if (v[i] == s) return true; return false; };
    auto match_token = [](const std::vector<std::string>& toks, const std::string& s) {
        if (toks.empty()) return true;
        for (size_t i = 0; i < toks.size(); ++i) if (s == toks[i] || s.compare(0, toks[i].size(), toks[i]) == 0) return true;
        return false;
    };
    std::vector<Item> all = load_items(items_path);
    std::vector<Item> items;
    for (size_t i = 0; i < all.size(); ++i) {
        if (!has(cats, all[i].category)) continue;
        if (!match_token(ids, all[i].id)) continue;
        if (!match_token(groups, all[i].group)) continue;
        items.push_back(all[i]);
    }
    if (items.empty()) fail("no items selected");
    pin_cpu(cpu);
    const int pinned_cpu = sched_getcpu();
    const double tsc_ghz = calibrate_tsc_ghz();
    const std::string start_utc = utc_now();
    const std::string load_start = loadavg_string();
    const long hwm_start = proc_status_kb("VmHWM");
    PerfCounters perf; perf.open();
    const bool perf_ok = perf.fd[0] >= 0;
    const std::string tmp_path = out_path + ".tmp";
    FILE* f = std::fopen(tmp_path.c_str(), "wb"); if (!f) fail("cannot write " + tmp_path);
    std::fprintf(f, "{\n  \"schema\": \"qoi-next-realset-bench-v1\",\n  \"round\": %d, \"generated_utc\": \"%s\",\n", round, start_utc.c_str());
    std::fprintf(f, "  \"host\": {\"cpu_model\": \"%s\", \"nproc\": %ld, \"kernel\": \"%s\"},\n", json_escape(cpu_model()).c_str(), sysconf(_SC_NPROCESSORS_ONLN), json_escape(trim_copy(read_small_file("/proc/sys/kernel/osrelease"))).c_str());
    std::fprintf(f, "  \"compiler\": \"%s\", \"build_flags\": \"%s\", \"tsc_ghz\": %.5f, \"cpu_pinned\": %d, \"sched_getcpu_start\": %d,\n", json_escape(compiler_string()).c_str(), json_escape(REALSET_BUILD_FLAGS).c_str(), tsc_ghz, cpu, pinned_cpu);
    std::fprintf(f, "  \"samples\": %d, \"warmup\": %d, \"perf_available\": %s, \"perf_multiplexed_at_start\": %s,\n", samples, warmup, perf_ok ? "true" : "false", perf.multiplexed ? "true" : "false");
    std::fprintf(f, "  \"loadavg_at_start\": \"%s\", \"vmhwm_kb_start\": %ld,\n", json_escape(load_start).c_str(), hwm_start);
    std::fprintf(f, "  \"measurement\": \"CLOCK_MONOTONIC_RAW; one codec call per sample; warmup rotations; sample order rotated (s+k)%%ops; every warmup+timed output byte-verified against raw; no cache flush; SIMD unpack; candidate stream = geometry encoder (byte-equal to lean-hot encoder), hot = untouched lean-hot decoder, geom = geometry decoder; LZ4 Frame level 0 64KB linked; QOI/QOY = third_party reference via arena; QOY I420/NV12 encode/decode includes planar<->YCbCr420A block conversion; instr/B denominator = raw layout input bytes\",\n");
    std::fprintf(f, "  \"policy_names\": [");
    for (size_t i = 0; i < pols.size(); ++i) std::fprintf(f, "%s\"%s\"", i ? ", " : "", qng::policy_name(pols[i]));
    std::fprintf(f, "],\n  \"layout_names\": [");
    for (size_t i = 0; i < layouts.size(); ++i) std::fprintf(f, "%s\"%s\"", i ? ", " : "", qng::layout_name(layouts[i]));
    std::fprintf(f, "],\n  \"items_selected\": %zu,\n  \"rows\": [\n", items.size());
    int emitted = 0, pairs = 0;
    for (size_t ii = 0; ii < items.size(); ++ii) {
        const Item& it = items[ii];
        for (size_t li = 0; li < layouts.size(); ++li) {
            const int layout = layouts[li];
            if (it.path[layout].empty()) continue;
            Case c; c.it = it; c.layout = layout;
            c.raw = read_file(it.path[layout]);
            const uint64_t need = qng::raw_bytes_for(layout, it.w, it.h);
            if (c.raw.size() != need) fail("raw size mismatch for " + it.id + "/" + qng::layout_name(layout) + " got " + std::to_string(c.raw.size()) + " expect " + std::to_string(need));
            c.dec_dst.assign(c.raw.size(), 0);
            const size_t bound = qng::encode_bound(layout, it.w, it.h);
            for (size_t pi = 0; pi < pols.size(); ++pi) {
                const int pol = pols[pi];
                std::vector<uint8_t> out(bound, 0xA5u); size_t n = 0;
                const int e = gdisp::encode(gdisp::REF_GEOM, layout, c.raw.data(), it.w, it.h, out.data(), bound, &n, pol);
                if (e != qng::DEC_OK || n < 32u || n > bound) fail("geometry encode failed for " + it.id + "/" + qng::layout_name(layout) + "/" + qng::policy_name(pol));
                { std::vector<uint8_t> hb(bound, 0x5C); size_t hn = 0; const int he = gdisp::encode(gdisp::REF_HOT, layout, c.raw.data(), it.w, it.h, hb.data(), bound, &hn, pol);
                  if (he != qng::DEC_OK || hn != n || std::memcmp(hb.data(), out.data(), n) != 0) fail("geometry encoder != original lean-hot encoder for " + it.id); }
                out.resize(n); c.stream[pi] = out;
                for (int ri = 0; ri < 2; ++ri) {
                    std::vector<uint8_t> dec(c.raw.size(), 0xCCu);
                    const int de = gdisp::decode(ri == 0 ? gdisp::REF_HOT : gdisp::REF_GEOM, layout, c.stream[pi].data(), c.stream[pi].size(), dec.data(), dec.size(), it.w, it.h, qng::UNPACK_SIMD, pol);
                    if (de != qng::DEC_OK || dec != c.raw) fail(std::string("precheck roundtrip failed for ") + (ri == 0 ? "hot" : "geom") + " " + it.id + "/" + qng::layout_name(layout) + "/" + qng::policy_name(pol));
                }
            }
            build_baselines(c);
            std::vector<std::unique_ptr<Op>> decs, encs;
            for (size_t pi = 0; pi < pols.size(); ++pi) {
                decs.push_back(make_op(c, K_HOT_DEC, (int)pi, pols));
                decs.push_back(make_op(c, K_GEOM_DEC, (int)pi, pols));
                encs.push_back(make_op(c, K_GEOM_ENC, (int)pi, pols));
            }
            decs.push_back(make_op(c, K_LZ4_DEC, -1, pols));
            encs.push_back(make_op(c, K_LZ4_ENC, -1, pols));
            if (layout == qng::LAYOUT_RGB24) {
                decs.push_back(make_op(c, K_QOI_DEC, -1, pols));
                encs.push_back(make_op(c, K_QOI_ENC, -1, pols));
            } else {
                decs.push_back(make_op(c, K_QOY_DEC, -1, pols));
                encs.push_back(make_op(c, K_QOY_ENC, -1, pols));
            }
            const std::string la_before = loadavg_string();
            measure_ops(decs, samples, warmup, perf);
            measure_ops(encs, samples, warmup, perf);
            const std::string la_after = loadavg_string();
            for (size_t oi = 0; oi < decs.size(); ++oi) emit_rows(f, *decs[oi], c, samples, la_before, la_after, emitted);
            for (size_t oi = 0; oi < encs.size(); ++oi) emit_rows(f, *encs[oi], c, samples, la_before, la_after, emitted);
            ++pairs;
            std::printf("[done] %-22s %-5s %zu dec+%zu enc ops row=%d load=%s\n", it.id.c_str(), qng::layout_name(layout), decs.size(), encs.size(), emitted, la_after.c_str());
            std::fflush(stdout);
        }
    }
    if (emitted == 0) fail("no rows emitted");
    const std::string load_end = loadavg_string();
    std::fprintf(f, "\n  ],\n  \"loadavg_at_end\": \"%s\", \"vmhwm_kb_end\": %ld, \"perf_multiplexed_any\": %s, \"rows_emitted\": %d, \"item_layout_pairs\": %d\n}\n",
        json_escape(load_end).c_str(), proc_status_kb("VmHWM"), perf.multiplexed ? "true" : "false", emitted, pairs);
    std::fclose(f);
    if (std::rename(tmp_path.c_str(), out_path.c_str()) != 0) fail("rename failed");
    std::printf("[written] %s (%d rows, %d item-layout pairs, loadavg %s -> %s)\n", out_path.c_str(), emitted, pairs, load_start.c_str(), load_end.c_str());
    return 0;
}