// QOI Next round-5 corpus-hot bench: lean-hot batch correctness + decode throughput.
//
// Primary codec: the lean-hot templated codec (vendored read-only copies of
// research/qoi-next/lean-hot/qn_lean_{decode,encode}.hpp): {2,4} and {2,4,5},
// alpha=0, LEFT, no dictionary, single slice, 16-sample blocks, 32 B header, RUN+RAW.
// Same-round cold reference: untouched lean-tiers codec generated into the build
// directory under namespace qnlean_cold (same encoder bytes; cold decoder).
// Per timed sample we also read perf_event_open hardware counters (cycles,
// instructions, branch-instructions, branch-misses), outside the timed region.
// The 37-item corpus has 22 opaque items (RGB24/I420/NV12 are lossless for those) and
// 15 alpha items.  The lean codec cannot carry alpha, so alpha items are NOT codec
// coverage: they are skipped unless --include-alpha-diagnostic is given, in which case
// only the already-flattened RGB24/I420/NV12 raw files are measured and every result is
// tagged diagnostic_flattened_alpha=true (never an alpha/lossless result).
//
// Modes:
//   --mode check : capacity / header / tag / tail / truncation / corruption / wrong-policy
//                  / scalar+SIMD roundtrip checks for all opaque items x 3 layouts x 2 policies.
//   --mode bench : one timed round (default 25 samples, 3 warmups, SIMD decode, one call per
//                  sample, every sample byte-verified after timing, rotated op order) for all
//                  opaque items x 3 layouts x 2 policies; writes JSON incl. all sample times.
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <sched.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <linux/perf_event.h>

#include "qn_lean_decode.hpp"
#include "qn_lean_encode.hpp"
#include "qn_lean_cold_decode.hpp"
#include "qn_lean_cold_encode.hpp"

namespace qn = qnlean;
namespace qnc = qnlean_cold;

#ifndef QNL_BUILD_FLAGS
#define QNL_BUILD_FLAGS "unspecified"
#endif

static void fail(const std::string& msg) {
    std::fprintf(stderr, "corpus_hot_bench: %s\n", msg.c_str());
    std::exit(1);
}

static double now_raw_ns() {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) fail("clock_gettime failed");
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}

static std::string utc_now() {
    const std::time_t t = std::time(nullptr);
    std::tm tm;
    gmtime_r(&t, &tm);
    char buf[40];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
    return std::string(buf);
}

static std::string read_text_file(const std::string& path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) return "";
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

static std::string trim_copy(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\n' || s[a] == '\r' || s[a] == '\t')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\n' || s[b - 1] == '\r' || s[b - 1] == '\t')) --b;
    return s.substr(a, b - a);
}
static std::string loadavg_string() { return trim_copy(read_text_file("/proc/loadavg")); }

static std::string cpu_model() {
    std::ifstream in("/proc/cpuinfo");
    std::string line;
    while (std::getline(in, line)) {
        if (line.compare(0, 10, "model name") == 0) {
            const size_t c = line.find(':');
            if (c != std::string::npos) return trim_copy(line.substr(c + 1));
        }
    }
    return "unknown";
}

static std::string compiler_string() {
#if defined(__clang__)
    return std::string("clang ") + __clang_version__;
#elif defined(__GNUC__)
    return std::string("g++ ") + __VERSION__;
#else
    return "unknown";
#endif
}

static std::string json_escape(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (c == '"' || c == '\\') out += '\\';
        if (c == '\n') { out += "\\n"; continue; }
        if (c == '\r') { out += "\\r"; continue; }
        if (c == '\t') { out += "\\t"; continue; }
        if ((unsigned char)c < 0x20u) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", (unsigned)(unsigned char)c); out += b; continue; }
        out += c;
    }
    return out;
}

static std::vector<uint8_t> read_bin_file(const std::string& path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) fail("cannot open " + path);
    std::string s((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return std::vector<uint8_t>(s.begin(), s.end());
}

static void pin_cpu(int cpu) {
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu, &set);
    if (sched_setaffinity(0, sizeof set, &set) != 0) fail("sched_setaffinity failed");
}

// ---------------------------------------------------------------------------
// perf_event_open hardware counters (per-thread, exclude_kernel/exclude_hv).
// start()/stop() bracket the timed decode; the ioctl/read overhead is outside
// the CLOCK_MONOTONIC_RAW window.  -1 means the counter was unavailable.
// ---------------------------------------------------------------------------
struct PerfCounters {
    enum { NC = 4 };
    int fd[NC] = {-1, -1, -1, -1};
    bool multiplexed = false;
    static int open_one(uint64_t config) {
        struct perf_event_attr pe;
        std::memset(&pe, 0, sizeof pe);
        pe.type = PERF_TYPE_HARDWARE;
        pe.size = sizeof pe;
        pe.config = config;
        pe.disabled = 1;
        pe.exclude_kernel = 1;
        pe.exclude_hv = 1;
        pe.read_format = PERF_FORMAT_TOTAL_TIME_ENABLED | PERF_FORMAT_TOTAL_TIME_RUNNING;
        int r = (int)syscall(__NR_perf_event_open, &pe, 0, -1, -1, 0);
        return r < 0 ? -1 : r;
    }
    void open() {
        fd[0] = open_one(PERF_COUNT_HW_CPU_CYCLES);
        fd[1] = open_one(PERF_COUNT_HW_INSTRUCTIONS);
        fd[2] = open_one(PERF_COUNT_HW_BRANCH_INSTRUCTIONS);
        fd[3] = open_one(PERF_COUNT_HW_BRANCH_MISSES);
    }
    void close_all() {
        for (int i = 0; i < NC; ++i) if (fd[i] >= 0) { ::close(fd[i]); fd[i] = -1; }
    }
    bool available() const { return fd[1] >= 0; }
    void start() {
        for (int i = 0; i < NC; ++i) if (fd[i] >= 0) {
            ioctl(fd[i], PERF_EVENT_IOC_RESET, 0);
            ioctl(fd[i], PERF_EVENT_IOC_ENABLE, 0);
        }
    }
    void stop(long long out[NC]) {
        struct ReadFmt { uint64_t value, time_enabled, time_running; };
        for (int i = 0; i < NC; ++i) {
            out[i] = -1;
            if (fd[i] < 0) continue;
            ioctl(fd[i], PERF_EVENT_IOC_DISABLE, 0);
            ReadFmt r;
            std::memset(&r, 0, sizeof r);
            if (read(fd[i], &r, sizeof r) == (ssize_t)sizeof r) {
                double v = (double)r.value;
                if (r.time_running > 0 && r.time_running < r.time_enabled) {
                    multiplexed = true;
                    v = v * (double)r.time_enabled / (double)r.time_running;
                }
                out[i] = (long long)(v + 0.5);
            }
        }
    }
};

static uint32_t rd32le(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void put32le(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu); p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

// ---------------------------------------------------------------------------
// items.tsv
// ---------------------------------------------------------------------------
struct Item {
    std::string name, group, category;
    uint32_t w = 0, h = 0;
    bool has_alpha = false;
};

static std::vector<Item> read_items(const std::string& path) {
    std::ifstream in(path.c_str());
    if (!in) fail("cannot open items tsv: " + path);
    std::string line;
    std::vector<Item> items;
    bool first = true;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (first) { first = false; continue; }
        std::vector<std::string> f;
        size_t pos = 0;
        for (;;) {
            size_t tab = line.find('\t', pos);
            if (tab == std::string::npos) { f.push_back(line.substr(pos)); break; }
            f.push_back(line.substr(pos, tab - pos));
            pos = tab + 1;
        }
        if (f.size() < 6) fail("bad items.tsv line: " + line);
        Item it;
        it.name = f[0]; it.group = f[1]; it.category = f[2];
        it.w = (uint32_t)std::strtoul(f[3].c_str(), nullptr, 10);
        it.h = (uint32_t)std::strtoul(f[4].c_str(), nullptr, 10);
        it.has_alpha = (f[5] == "1" || f[5] == "true");
        items.push_back(it);
    }
    return items;
}

// ---------------------------------------------------------------------------
// tag scanner (independent of the decoder) + geometry-derived tail counts
// ---------------------------------------------------------------------------
struct TagStats {
    uint64_t full = 0, run = 0, t2 = 0, t3 = 0, t4 = 0, t5 = 0, t6 = 0, raw = 0;
    uint64_t tail_blocks = 0, tail_samples = 0;
};
struct ScanResult { bool ok = false; std::string error; TagStats st; };
struct TailCounts { uint64_t blocks = 0, samples = 0; };

static bool tag_enabled(int mask, uint8_t tag) {
    switch (tag) {
    case qn::TAG_RUN: case qn::TAG_RAW: return true;
    case qn::TAG_DIFF2: return (mask & 0x01) != 0;
    case qn::TAG_DIFF3: return (mask & 0x02) != 0;
    case qn::TAG_DIFF4: return (mask & 0x04) != 0;
    case qn::TAG_DIFF5: return (mask & 0x08) != 0;
    case qn::TAG_DIFF6: return (mask & 0x10) != 0;
    default: return false;
    }
}

static bool scan_block(const uint8_t*& p, const uint8_t* end, uint32_t len, int mask,
                       TagStats& st, std::string& err) {
    if (len < 16u) {
        if ((size_t)(end - p) < len) { err = "truncated short tail"; return false; }
        p += len; st.tail_blocks++; st.tail_samples += len;
        return true;
    }
    if (p >= end) { err = "missing full-block tag"; return false; }
    const uint8_t tag = *p++;
    if (!tag_enabled(mask, tag)) {
        char b[48]; std::snprintf(b, sizeof b, "tag 0x%02X not enabled for mask 0x%02X", (unsigned)tag, (unsigned)mask);
        err = b; return false;
    }
    st.full++;
    size_t payload = 0;
    switch (tag) {
    case qn::TAG_RUN: st.run++; break;
    case qn::TAG_DIFF2: st.t2++; payload = 4; break;
    case qn::TAG_DIFF3: st.t3++; payload = 6; break;
    case qn::TAG_DIFF4: st.t4++; payload = 8; break;
    case qn::TAG_DIFF5: st.t5++; payload = 10; break;
    case qn::TAG_DIFF6: st.t6++; payload = 12; break;
    case qn::TAG_RAW: st.raw++; payload = 16; break;
    default: err = "unhandled tag"; return false;
    }
    if ((size_t)(end - p) < payload) { err = "truncated full-block payload"; return false; }
    p += payload;
    return true;
}

static ScanResult scan_stream(const std::vector<uint8_t>& s, int layout, uint32_t W, uint32_t H, int policy) {
    ScanResult r;
    const int mask = qn::policy_mask(policy);
    if (s.size() < 32u) { r.error = "shorter than 32-byte header"; return r; }
    const uint8_t* p = s.data() + 32u;
    const uint8_t* const end = s.data() + s.size();
    TagStats& st = r.st;
    if (layout == qn::LAYOUT_RGB24) {
        const uint32_t full = W / 16u, rem = W % 16u;
        for (uint32_t y = 0; y < H; ++y) {
            for (uint32_t gx = 0; gx < full; ++gx) {
                for (int c = 0; c < 3; ++c) if (!scan_block(p, end, 16u, mask, st, r.error)) { r.error = "rgb24 y=" + std::to_string(y) + ": " + r.error; return r; }
            }
            if (rem) for (int c = 0; c < 3; ++c) if (!scan_block(p, end, rem, mask, st, r.error)) { r.error = "rgb24 tail y=" + std::to_string(y) + ": " + r.error; return r; }
        }
    } else {
        const uint32_t cw = (W + 1u) / 2u;
        const uint32_t group_rows = (H + 1u) / 2u;
        const uint32_t groups_x = (W + 31u) / 32u;
        for (uint32_t gy = 0; gy < group_rows; ++gy) {
            const uint32_t y0 = gy * 2u;
            const bool lower = (y0 + 1u < H);
            for (uint32_t gx = 0; gx < groups_x; ++gx) {
                const uint32_t x0 = gx * 32u;
                const uint32_t l0 = (W - x0 > 16u) ? 16u : (W - x0);
                const uint32_t x1 = x0 + 16u;
                const uint32_t l1 = (x1 < W) ? ((W - x1 > 16u) ? 16u : (W - x1)) : 0u;
                const uint32_t cx = gx * 16u;
                const uint32_t lc = (cx < cw) ? ((cw - cx > 16u) ? 16u : (cw - cx)) : 0u;
                if (!scan_block(p, end, l0, mask, st, r.error)) return r;
                if (l1 && !scan_block(p, end, l1, mask, st, r.error)) return r;
                if (lower) {
                    if (!scan_block(p, end, l0, mask, st, r.error)) return r;
                    if (l1 && !scan_block(p, end, l1, mask, st, r.error)) return r;
                }
                if (lc) {
                    if (!scan_block(p, end, lc, mask, st, r.error)) return r;
                    if (!scan_block(p, end, lc, mask, st, r.error)) return r;
                }
            }
        }
    }
    if (p != end) { r.error = "trailing bytes after geometry tokens"; return r; }
    r.ok = true;
    return r;
}

static TailCounts expected_tails(int layout, uint32_t W, uint32_t H) {
    TailCounts t;
    if (layout == qn::LAYOUT_RGB24) {
        const uint32_t rem = W % 16u;
        if (rem) { t.blocks = 3ull * H; t.samples = 3ull * rem * H; }
        return t;
    }
    const uint32_t cw = (W + 1u) / 2u;
    const uint32_t group_rows = (H + 1u) / 2u;
    const uint32_t groups_x = (W + 31u) / 32u;
    for (uint32_t gy = 0; gy < group_rows; ++gy) {
        const uint32_t y0 = gy * 2u;
        const bool lower = (y0 + 1u < H);
        for (uint32_t gx = 0; gx < groups_x; ++gx) {
            const uint32_t x0 = gx * 32u;
            const uint32_t l0 = (W - x0 > 16u) ? 16u : (W - x0);
            const uint32_t x1 = x0 + 16u;
            const uint32_t l1 = (x1 < W) ? ((W - x1 > 16u) ? 16u : (W - x1)) : 0u;
            const uint32_t cx = gx * 16u;
            const uint32_t lc = (cx < cw) ? ((cw - cx > 16u) ? 16u : (cw - cx)) : 0u;
            if (l0 < 16u) { t.blocks++; t.samples += l0; }
            if (l1 && l1 < 16u) { t.blocks++; t.samples += l1; }
            if (lower) {
                if (l0 < 16u) { t.blocks++; t.samples += l0; }
                if (l1 && l1 < 16u) { t.blocks++; t.samples += l1; }
            }
            if (lc && lc < 16u) { t.blocks += 2; t.samples += 2ull * lc; }
        }
    }
    return t;
}

// ---------------------------------------------------------------------------
// check state
// ---------------------------------------------------------------------------
struct CheckState { long long checks = 0, failures = 0; std::vector<std::string> messages; };
static CheckState g_chk;
static bool ck(bool cond, const std::string& where, const std::string& what) {
    g_chk.checks++;
    if (!cond) {
        g_chk.failures++;
        const std::string m = where + ": " + what;
        g_chk.messages.push_back(m);
        std::fprintf(stderr, "[check-fail] %s\n", m.c_str());
    }
    return cond;
}

static const int kPolicies[2] = { qn::POLICY_2_4, qn::POLICY_2_4_5 };
static const int kLayouts[3] = { qn::LAYOUT_RGB24, qn::LAYOUT_I420, qn::LAYOUT_NV12 };
static const char* kLayoutSuffix[3] = { "rgb24", "i420", "nv12" };

struct StreamInfo {
    size_t bound = 0, stream_bytes = 0, payload_bytes = 0;
    uint32_t flags = 0, total_tags = 0;
    double bpp = 0;
    TagStats tags;
};

// ---------------------------------------------------------------------------
// verification
// ---------------------------------------------------------------------------
struct StreamVerify {
    std::string name, group, category, layout, policy;
    uint32_t width = 0, height = 0, cw = 0, ch = 0;
    int policy_index = 0, layout_index = 0;
    size_t input_bytes = 0, bound = 0, stream_bytes = 0, payload_bytes = 0;
    double bpp = 0, bpp_32h = 0;
    uint32_t flags = 0, total_tags = 0;
    TagStats tags;
    long long checks = 0, failures = 0;
};

static StreamVerify verify_one(const Item& it, int li, int pi, const std::vector<uint8_t>& raw,
                               std::vector<uint8_t>* keep_stream) {
    const int layout = kLayouts[li];
    const int policy = kPolicies[pi];
    const int mask = qn::policy_mask(policy);
    const uint32_t W = it.w, H = it.h;
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    StreamVerify v;
    v.name = it.name; v.group = it.group; v.category = it.category;
    v.layout = qn::layout_name(layout); v.policy = qn::policy_name(policy);
    v.width = W; v.height = H; v.cw = cw; v.ch = ch;
    v.policy_index = pi; v.layout_index = li;
    const long long c0 = g_chk.checks, f0 = g_chk.failures;
    const std::string where = it.name + "/" + v.layout + "/" + v.policy;
    const size_t bound = qn::encode_bound(layout, W, H);
    v.bound = bound;
    const size_t expect_raw = (size_t)qn::raw_bytes_for(layout, W, H);
    ck(raw.size() == expect_raw, where, "raw size matches geometry (" + std::to_string(raw.size()) + " vs " + std::to_string(expect_raw) + ")");
    v.input_bytes = raw.size();

    std::vector<uint8_t> out(bound, 0xA5u);
    size_t n = 0;
    const int e = qn::encode_frame(layout, raw.data(), W, H, out.data(), out.size(), &n, policy);
    ck(e == qn::DEC_OK, where, std::string("encode status OK (got ") + qn::status_name(e) + ")");
    const bool basic = (e == qn::DEC_OK && n >= 32u && n <= bound);
    ck(basic, where, "encoded size within [32, encode_bound] (n=" + std::to_string(n) + ", bound=" + std::to_string(bound) + ")");
    if (!basic) { v.checks = g_chk.checks - c0; v.failures = g_chk.failures - f0; return v; }

    bool sentinel_ok = true;
    for (size_t i = n; i < bound; ++i) if (out[i] != 0xA5u) { sentinel_ok = false; break; }
    ck(sentinel_ok, where, "bytes beyond out_size untouched (0xA5 sentinel through cap=bound)");

    std::vector<uint8_t> stream(out.begin(), out.begin() + (std::ptrdiff_t)n);
    if (keep_stream) *keep_stream = stream;
    v.stream_bytes = n; v.payload_bytes = n - 32u;
    v.bpp = 8.0 * (double)n / ((double)W * (double)H);
    v.bpp_32h = v.bpp;
    const size_t expect_payload = (size_t)(qn::raw_bytes_for(layout, W, H));
    (void)expect_payload;

    ck(std::memcmp(stream.data(), "QNXT", 4) == 0, where, "magic QNXT");
    ck(stream[4] == 1u, where, "version 1");
    const int exp_model = (layout == qn::LAYOUT_RGB24) ? 0 : 1;
    const int exp_sampling = (layout == qn::LAYOUT_RGB24) ? 0 : 2;
    ck(stream[5] == exp_model && stream[6] == exp_sampling, where, "model/sampling match layout");
    ck(stream[7] == 0u, where, "alpha byte 0");
    ck(rd32le(stream.data() + 8) == W && rd32le(stream.data() + 12) == H, where, "header width/height match");
    const uint32_t flags = rd32le(stream.data() + 16);
    v.flags = flags;
    ck(flags == qn::stream_flags(mask), where, "flags == stream_flags(mask) (got " + std::to_string(flags) + ", expect " + std::to_string(qn::stream_flags(mask)) + ")");
    bool reserved_zero = true;
    for (size_t i = 20; i < 24; ++i) if (stream[i] != 0u) reserved_zero = false;
    for (size_t i = 28; i < 32; ++i) if (stream[i] != 0u) reserved_zero = false;
    ck(reserved_zero, where, "reserved header bytes 20-23 and 28-31 are zero");
    const uint32_t total_tags = rd32le(stream.data() + 24);
    v.total_tags = total_tags;
    const uint64_t exp_full = qn::expected_full_tags(layout, W, H);
    ck((uint64_t)total_tags == exp_full, where, "header total_tags == geometry full tags (" + std::to_string(total_tags) + " vs " + std::to_string(exp_full) + ")");

    // deterministic re-encode + encode capacity contract
    {
        std::vector<uint8_t> out2(bound, 0x5Au);
        size_t n2 = 0;
        const int e2 = qn::encode_frame(layout, raw.data(), W, H, out2.data(), out2.size(), &n2, policy);
        ck(e2 == qn::DEC_OK && n2 == n && std::memcmp(out2.data(), stream.data(), n) == 0, where, "re-encode deterministic and byte-identical");
    }
    // cross-check: the lean-hot encoder must emit exactly the cold lean-tiers bytes
    {
        std::vector<uint8_t> cold_out(bound, 0x6Bu);
        size_t cn = 0;
        const int ce = qnc::encode_frame(layout, raw.data(), W, H, cold_out.data(), cold_out.size(), &cn, policy);
        ck(ce == qnc::DEC_OK && cn == n && std::memcmp(cold_out.data(), stream.data(), n) == 0, where, "lean-hot encoder stream == cold lean-tiers encoder stream");
    }
    {
        std::vector<uint8_t> out3(bound, 0x3Cu);
        size_t n3 = 0;
        const int e3 = qn::encode_frame(layout, raw.data(), W, H, out3.data(), bound - 1u, &n3, policy);
        ck(e3 == qn::DEC_ERR_CAPACITY, where, "encode cap=bound-1 rejected with DEC_ERR_CAPACITY (got " + std::string(qn::status_name(e3)) + ")");
        size_t n4 = 0;
        const int e4 = qn::encode_frame(layout, raw.data(), W, H, out3.data(), n - 1u, &n4, policy);
        ck(e4 == qn::DEC_ERR_CAPACITY, where, "encode cap=out_size-1 rejected with DEC_ERR_CAPACITY (got " + std::string(qn::status_name(e4)) + ")");
    }

    // independent tag scan and geometry tail counts
    const ScanResult sr = scan_stream(stream, layout, W, H, policy);
    ck(sr.ok, where, "tag scan walks payload exactly to end (" + sr.error + ")");
    if (sr.ok) {
        v.tags = sr.st;
        ck(sr.st.full == exp_full, where, "scanned full tags == geometry full tags (" + std::to_string(sr.st.full) + " vs " + std::to_string(exp_full) + ")");
        const TailCounts tc = expected_tails(layout, W, H);
        ck(sr.st.tail_blocks == tc.blocks && sr.st.tail_samples == tc.samples, where,
           "tail blocks/samples match geometry (" + std::to_string(sr.st.tail_blocks) + "/" + std::to_string(sr.st.tail_samples) + " vs " + std::to_string(tc.blocks) + "/" + std::to_string(tc.samples) + ")");
        const uint64_t sum = sr.st.run + sr.st.t2 + sr.st.t3 + sr.st.t4 + sr.st.t5 + sr.st.t6 + sr.st.raw;
        ck(sum == sr.st.full, where, "tag class counts sum to full blocks");
        if (policy == qn::POLICY_2_4) ck(sr.st.t3 == 0 && sr.st.t5 == 0 && sr.st.t6 == 0, where, "no T3/T5/T6 tags in {2,4} stream");
        if (policy == qn::POLICY_2_4_5) ck(sr.st.t3 == 0 && sr.st.t6 == 0, where, "no T3/T6 tags in {2,4,5} stream");
    }

    // roundtrip scalar + SIMD
    std::vector<uint8_t> dec(raw.size(), 0xCCu);
    for (int u = 0; u < 2; ++u) {
        std::fill(dec.begin(), dec.end(), 0xCCu);
        const int de = qn::decode_frame(layout, stream.data(), stream.size(), dec.data(), dec.size(), W, H, u == 0 ? qn::UNPACK_SCALAR : qn::UNPACK_SIMD, policy);
        const std::string uname = (u == 0) ? "scalar" : "simd";
        ck(de == qn::DEC_OK, where, uname + " decode status OK (got " + qn::status_name(de) + ")");
        ck(de == qn::DEC_OK && std::memcmp(dec.data(), raw.data(), raw.size()) == 0, where, uname + " decoded bytes == raw");
    }
    // cross-check: the untouched cold lean-tiers decoder must decode the hot stream to raw too
    for (int u = 0; u < 2; ++u) {
        std::fill(dec.begin(), dec.end(), 0xCCu);
        const int de = qnc::decode_frame(layout, stream.data(), stream.size(), dec.data(), dec.size(), W, H, u == 0 ? qnc::UNPACK_SCALAR : qnc::UNPACK_SIMD, policy);
        const std::string uname = (u == 0) ? "scalar" : "simd";
        ck(de == qnc::DEC_OK, where, "cold lean-tiers " + uname + " decode status OK (got " + qnc::status_name(de) + ")");
        ck(de == qnc::DEC_OK && std::memcmp(dec.data(), raw.data(), raw.size()) == 0, where, "cold lean-tiers " + uname + " decoded bytes == raw");
    }

    // decode capacity / truncation / trailing / tampered header / wrong policy / wrong dims
    {
        std::fill(dec.begin(), dec.end(), 0xCCu);
        const int de = qn::decode_frame(layout, stream.data(), stream.size(), dec.data(), dec.size() - 1u, W, H, qn::UNPACK_SIMD, policy);
        ck(de == qn::DEC_ERR_CAPACITY, where, "decode dst_size=raw_size-1 rejected with DEC_ERR_CAPACITY (got " + std::string(qn::status_name(de)) + ")");
    }
    {
        const int de = qn::decode_frame(layout, stream.data(), 31u, dec.data(), dec.size(), W, H, qn::UNPACK_SIMD, policy);
        ck(de == qn::DEC_ERR_TRUNCATED, where, "31-byte header prefix rejected with DEC_ERR_TRUNCATED (got " + std::string(qn::status_name(de)) + ")");
    }
    {
        const int de = qn::decode_frame(layout, stream.data(), stream.size() - 1u, dec.data(), dec.size(), W, H, qn::UNPACK_SIMD, policy);
        ck(de != qn::DEC_OK && de != qn::DEC_ERR_CAPACITY, where, "stream truncated by 1 byte rejected (got " + std::string(qn::status_name(de)) + ")");
    }
    {
        std::vector<uint8_t> t(stream);
        t.push_back(0x00u);
        std::fill(dec.begin(), dec.end(), 0xCCu);
        const int de = qn::decode_frame(layout, t.data(), t.size(), dec.data(), dec.size(), W, H, qn::UNPACK_SIMD, policy);
        ck(de != qn::DEC_OK, where, "stream with one trailing byte rejected (got " + std::string(qn::status_name(de)) + ")");
    }
    {
        std::vector<uint8_t> t(stream.begin(), stream.end());
        put32le(t.data() + 24, total_tags + 1u);
        std::fill(dec.begin(), dec.end(), 0xCCu);
        const int de = qn::decode_frame(layout, t.data(), t.size(), dec.data(), dec.size(), W, H, qn::UNPACK_SIMD, policy);
        ck(de != qn::DEC_OK, where, "tampered total_tags rejected (got " + std::string(qn::status_name(de)) + ")");
    }
    {
        const int other = (policy == qn::POLICY_2_4) ? qn::POLICY_2_4_5 : qn::POLICY_2_4;
        std::fill(dec.begin(), dec.end(), 0xCCu);
        const int de = qn::decode_frame(layout, stream.data(), stream.size(), dec.data(), dec.size(), W, H, qn::UNPACK_SIMD, other);
        ck(de == qn::DEC_ERR_FORMAT, where, "stream rejected by other policy with DEC_ERR_FORMAT (got " + std::string(qn::status_name(de)) + ")");
    }
    {
        std::fill(dec.begin(), dec.end(), 0xCCu);
        const int de = qn::decode_frame(layout, stream.data(), stream.size(), dec.data(), dec.size(), W + 1u, H, qn::UNPACK_SIMD, policy);
        ck(de != qn::DEC_OK, where, "width+1 mismatch rejected (got " + std::string(qn::status_name(de)) + ")");
    }

    v.checks = g_chk.checks - c0;
    v.failures = g_chk.failures - f0;
    return v;
}

static void emit_tags(FILE* f, const TagStats& t) {
    std::fprintf(f, "{\"full_blocks\": %llu, \"run\": %llu, \"t2\": %llu, \"t3\": %llu, \"t4\": %llu, \"t5\": %llu, \"t6\": %llu, \"raw\": %llu, \"tail_blocks\": %llu, \"tail_samples\": %llu}",
        (unsigned long long)t.full, (unsigned long long)t.run, (unsigned long long)t.t2, (unsigned long long)t.t3,
        (unsigned long long)t.t4, (unsigned long long)t.t5, (unsigned long long)t.t6, (unsigned long long)t.raw,
        (unsigned long long)t.tail_blocks, (unsigned long long)t.tail_samples);
}

// mode=check: run all verification checks and write verification.json
static int mode_check(const std::string& data_dir, const std::string& items_path, const std::string& out_path, int cpu) {
    pin_cpu(cpu);
    const std::vector<Item> items = read_items(items_path);
    FILE* f = std::fopen(out_path.c_str(), "wb");
    if (!f) fail("cannot write " + out_path);
    std::fprintf(f, "{\n  \"tool\": \"corpus-hot-verify\", \"schema\": 2, \"codec\": \"lean-hot\", \"cold_reference\": \"lean-tiers\",\n");
    std::fprintf(f, "  \"generated_utc\": \"%s\",\n", utc_now().c_str());
    std::fprintf(f, "  \"compiler\": \"%s\", \"build_flags\": \"%s\", \"qnl_simd_layout\": %d,\n", json_escape(compiler_string()).c_str(), json_escape(QNL_BUILD_FLAGS).c_str(), (int)QNL_SIMD_LAYOUT);
    std::fprintf(f, "  \"cpu_model\": \"%s\", \"pinned_cpu\": %d, \"loadavg\": \"%s\",\n", json_escape(cpu_model()).c_str(), cpu, json_escape(loadavg_string()).c_str());
    std::fprintf(f, "  \"samples\": 0, \"warmup\": 0,\n");
    std::fprintf(f, "  \"verification_scope\": \"22 opaque items x rgb24/i420/nv12 x {2,4}/{2,4,5} = 132 streams; lean-hot encoder/decoder checks + cold lean-tiers encoder byte-parity and decoder cross-checks; 15 alpha items unsupported (skipped)\",\n");

    // first pass with streaming output: count items/streams known from items.tsv
    int n_opaque = 0, n_alpha = 0;
    for (size_t i = 0; i < items.size(); ++i) { if (items[i].has_alpha) n_alpha++; else n_opaque++; }
    std::fprintf(f, "  \"items_total\": %d, \"items_opaque\": %d, \"alpha_items_excluded\": %d, \"streams\": %d,\n",
                 (int)items.size(), n_opaque, n_alpha, n_opaque * 3 * 2);
    std::fprintf(f, "  \"alpha_items\": [");
    bool first_a = true;
    for (size_t i = 0; i < items.size(); ++i) if (items[i].has_alpha) {
        std::fprintf(f, "%s{\"name\": \"%s\", \"group\": \"%s\", \"category\": \"%s\", \"width\": %u, \"height\": %u, \"reason\": \"lean-hot codec supports alpha=0 only; RGBA not encoded\"}",
                     first_a ? "" : ", ", json_escape(items[i].name).c_str(), json_escape(items[i].group).c_str(), json_escape(items[i].category).c_str(), items[i].w, items[i].h);
        first_a = false;
    }
    std::fprintf(f, "],\n  \"stream_results\": [\n");

    long long nv12_checks = 0, nv12_failures = 0;
    int stream_index = 0;
    for (size_t ii = 0; ii < items.size(); ++ii) {
        const Item& it = items[ii];
        if (it.has_alpha) continue;
        std::printf("[verify] %s (%s/%s %ux%u)\n", it.name.c_str(), it.group.c_str(), it.category.c_str(), it.w, it.h);
        std::fflush(stdout);
        std::vector<uint8_t> i420_keep[2];
        for (int li = 0; li < 3; ++li) {
            const std::string raw_path = data_dir + "/" + it.name + "/" + kLayoutSuffix[li] + ".raw";
            const std::vector<uint8_t> raw = read_bin_file(raw_path);
            const size_t expect = (size_t)qn::raw_bytes_for(kLayouts[li], it.w, it.h);
            if (raw.size() != expect) fail("raw size mismatch: " + raw_path);
            for (int pi = 0; pi < 2; ++pi) {
                std::vector<uint8_t>* keep = nullptr;
                if (li == 1) keep = &i420_keep[pi];
                const StreamVerify v = verify_one(it, li, pi, raw, keep);
                if (li == 2) {
                    nv12_checks++;
                    const std::string where = it.name + "/nv12-vs-i420/" + qn::policy_name(kPolicies[pi]);
                    bool same = (i420_keep[pi].size() == v.stream_bytes);
                    if (same) {
                        // The lean header does not record NV12 vs I420; both must emit the same bytes.
                        // Re-encode the nv12 raw and compare with the kept i420 stream.
                        std::vector<uint8_t> tmp((size_t)qn::encode_bound(kLayouts[li], it.w, it.h), 0xA5u);
                        size_t tn = 0;
                        const int te = qn::encode_nv12(raw.data(), it.w, it.h, tmp.data(), tmp.size(), &tn, kPolicies[pi]);
                        same = (te == qn::DEC_OK && tn == i420_keep[pi].size() && std::memcmp(tmp.data(), i420_keep[pi].data(), tn) == 0);
                    }
                    if (!ck(same, where, "nv12 stream bytes == i420 stream bytes")) nv12_failures++;
                }
                std::fprintf(f, "%s    {\"name\": \"%s\", \"group\": \"%s\", \"category\": \"%s\", \"width\": %u, \"height\": %u, \"cw\": %u, \"ch\": %u, \"layout\": \"%s\", \"layout_index\": %d, \"policy\": \"%s\", \"policy_index\": %d, \"mask\": %d, \"flags\": %u, \"total_tags\": %u, \"bound\": %zu, \"input_bytes\": %zu, \"stream_bytes\": %zu, \"payload_bytes\": %zu, \"bpp\": %.6f, \"tags\": ",
                             stream_index ? ",\n" : "",
                             json_escape(v.name).c_str(), json_escape(v.group).c_str(), json_escape(v.category).c_str(), v.width, v.height, v.cw, v.ch,
                             json_escape(v.layout).c_str(), v.layout_index, json_escape(v.policy).c_str(), v.policy_index,
                             qn::policy_mask(kPolicies[pi]), v.flags, v.total_tags, v.bound, v.input_bytes, v.stream_bytes, v.payload_bytes, v.bpp);
                emit_tags(f, v.tags);
                std::fprintf(f, ", \"checks\": %lld, \"failures\": %lld}", v.checks, v.failures);
                stream_index++;
            }
        }
    }
    std::fprintf(f, "\n  ],\n");
    std::fprintf(f, "  \"nv12_i420_stream_equality_checks\": %lld, \"nv12_i420_stream_equality_failures\": %lld,\n", nv12_checks, nv12_failures);
    std::fprintf(f, "  \"checks_total\": %lld, \"failures\": %lld, \"all_ok\": %s,\n", g_chk.checks, g_chk.failures, g_chk.failures == 0 ? "true" : "false");
    std::fprintf(f, "  \"failure_messages\": [");
    for (size_t i = 0; i < g_chk.messages.size(); ++i) std::fprintf(f, "%s\"%s\"", i ? ", " : "", json_escape(g_chk.messages[i]).c_str());
    std::fprintf(f, "]\n}\n");
    std::fclose(f);
    std::printf("[verify] streams=%d checks_total=%lld failures=%lld nv12_equality=%lld/%lld\n", stream_index, g_chk.checks, g_chk.failures, nv12_checks - nv12_failures, nv12_checks);
    return g_chk.failures == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------
// benchmark
// ---------------------------------------------------------------------------
static double median_sorted(const std::vector<double>& v) {
    if (v.empty()) return 0.0;
    const size_t n = v.size();
    if (n % 2 == 1) return v[n / 2];
    return 0.5 * (v[n / 2 - 1] + v[n / 2]);
}
static double percentile_sorted(const std::vector<double>& v, double p) {
    if (v.empty()) return 0.0;
    const double idx = p * (double)(v.size() - 1);
    const size_t lo = (size_t)idx;
    const size_t hi = lo + 1 < v.size() ? lo + 1 : lo;
    const double frac = idx - (double)lo;
    return v[lo] * (1.0 - frac) + v[hi] * frac;
}

struct BenchOp {
    int li = 0, pi = 0, codec = 0;  // codec 0 = lean-hot (primary), 1 = cold lean-tiers reference
    std::vector<double> ns;
    std::vector<long long> hw_cycles, hw_instr, hw_branches, hw_misses;
    double median_ns = 0, p5_ns = 0, p95_ns = 0, min_ns = 0, max_ns = 0, mpps = 0;
    double median_cycles = -1, median_instr = -1, median_branches = -1, median_misses = -1;
};

static double median_ll_or_neg1(const std::vector<long long>& v) {
    if (v.empty()) return -1.0;
    std::vector<double> d;
    d.reserve(v.size());
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i] < 0) return -1.0;
        d.push_back((double)v[i]);
    }
    std::sort(d.begin(), d.end());
    return median_sorted(d);
}

static int mode_bench(const std::string& data_dir, const std::string& items_path, const std::string& out_path,
                      int cpu, int round, int samples, int warmup, bool include_alpha_diag, bool alpha_only) {
    pin_cpu(cpu);
    const int pinned = sched_getcpu();
    PerfCounters perf;
    perf.open();
    const bool perf_ok = perf.available();
    const std::vector<Item> items = read_items(items_path);
    FILE* f = std::fopen(out_path.c_str(), "wb");
    if (!f) fail("cannot write " + out_path);
    const std::string load_start = loadavg_string();
    const std::string start_utc = utc_now();
    std::printf("[bench] codec=lean-hot+cold-ref round=%d samples=%d warmup=%d cpu=%d pinned=%d perf=%d loadavg=%s\n",
                round, samples, warmup, cpu, pinned, perf_ok ? 1 : 0, load_start.c_str());
    std::fflush(stdout);

    long long samples_verified = 0, warmup_verified = 0, preencode_roundtrips = 0, encoder_parity_checks = 0, bench_failures = 0;
    long long samples_verified_hot = 0, samples_verified_cold = 0, warmup_verified_hot = 0, warmup_verified_cold = 0;
    int n_bench = 0;
    std::fprintf(f, "{\n  \"tool\": \"corpus-hot-bench\", \"schema\": 2, \"mode\": \"bench\",\n");
    std::fprintf(f, "  \"codec\": \"lean-hot\", \"cold_reference\": \"lean-tiers\",\n");
    std::fprintf(f, "  \"diagnostic_flattened_alpha\": %s,\n", include_alpha_diag ? "true" : "false");
    std::fprintf(f, "  \"round\": %d, \"generated_utc\": \"%s\",\n", round, start_utc.c_str());
    std::fprintf(f, "  \"samples\": %d, \"warmup\": %d, \"cpu_requested\": %d, \"pinned_cpu\": %d,\n", samples, warmup, cpu, pinned);
    std::fprintf(f, "  \"compiler\": \"%s\", \"build_flags\": \"%s\", \"qnl_simd_layout\": %d,\n", json_escape(compiler_string()).c_str(), json_escape(QNL_BUILD_FLAGS).c_str(), (int)QNL_SIMD_LAYOUT);
    std::fprintf(f, "  \"cpu_model\": \"%s\", \"loadavg_start\": \"%s\",\n", json_escape(cpu_model()).c_str(), json_escape(load_start).c_str());
    std::fprintf(f, "  \"perf_counters\": {\"available\": %s, \"multiplexed\": %s, \"events\": \"perf_event_open per-thread: CPU cycles, instructions, branch-instructions, branch-misses; exclude_kernel=1 exclude_hv=1; -1 means unavailable; median counts normalized by raw input bytes\"},\n",
                 perf_ok ? "true" : "false", perf.multiplexed ? "true" : "false");
    std::fprintf(f, "  \"measurement\": \"CLOCK_MONOTONIC_RAW; SIMD decode; one call per sample; ops=3 layouts x 2 policies x {lean-hot, cold lean-tiers} = 12; warmup=%d rotations; sample order rotated (s+k)%%12; every warmup and timed sample output byte-verified against raw after timing; perf reset/enable/disable/read outside the timed window; no cache flush\",\n", warmup);
    std::fprintf(f, "  \"items\": [\n");

    bool first_item = true;
    for (size_t ii = 0; ii < items.size(); ++ii) {
        const Item& it = items[ii];
        if (it.has_alpha && !include_alpha_diag) continue;
        if (alpha_only && !it.has_alpha) continue;
        const std::string la_before = loadavg_string();
        std::vector<uint8_t> raw[3];
        size_t max_raw = 0;
        std::vector<uint8_t> stream[3][2];
        StreamInfo infos[3][2];
        for (int li = 0; li < 3; ++li) {
            const std::string raw_path = data_dir + "/" + it.name + "/" + kLayoutSuffix[li] + ".raw";
            raw[li] = read_bin_file(raw_path);
            const size_t expect = (size_t)qn::raw_bytes_for(kLayouts[li], it.w, it.h);
            if (raw[li].size() != expect) fail("raw size mismatch: " + raw_path);
            if (raw[li].size() > max_raw) max_raw = raw[li].size();
            for (int pi = 0; pi < 2; ++pi) {
                const int policy = kPolicies[pi];
                const size_t bound = qn::encode_bound(kLayouts[li], it.w, it.h);
                std::vector<uint8_t> out(bound, 0xA5u);
                size_t n = 0;
                const int e = qn::encode_frame(kLayouts[li], raw[li].data(), it.w, it.h, out.data(), out.size(), &n, policy);
                if (e != qn::DEC_OK || n < 32u || n > bound) fail("encode failed for " + it.name + "/" + kLayoutSuffix[li] + "/" + qn::policy_name(policy));
                stream[li][pi].assign(out.begin(), out.begin() + (std::ptrdiff_t)n);
                const ScanResult sr = scan_stream(stream[li][pi], kLayouts[li], it.w, it.h, policy);
                if (!sr.ok) fail("tag scan failed for " + it.name + "/" + kLayoutSuffix[li] + "/" + qn::policy_name(policy) + ": " + sr.error);
                if (sr.st.full != qn::expected_full_tags(kLayouts[li], it.w, it.h)) fail("tag count mismatch for " + it.name);
                StreamInfo& si = infos[li][pi];
                si.bound = bound; si.stream_bytes = n; si.payload_bytes = n - 32u;
                si.flags = rd32le(stream[li][pi].data() + 16);
                si.total_tags = rd32le(stream[li][pi].data() + 24);
                si.bpp = 8.0 * (double)n / ((double)it.w * (double)it.h);
                si.tags = sr.st;
                // encoder parity: lean-hot encoder bytes must equal untouched lean-tiers encoder bytes
                {
                    std::vector<uint8_t> cold_out(bound, 0x6Bu);
                    size_t cn = 0;
                    const int ce = qnc::encode_frame(kLayouts[li], raw[li].data(), it.w, it.h, cold_out.data(), cold_out.size(), &cn, policy);
                    if (ce != qnc::DEC_OK || cn != n || std::memcmp(cold_out.data(), stream[li][pi].data(), n) != 0) fail("encoder parity failed for " + it.name + "/" + kLayoutSuffix[li] + "/" + qn::policy_name(policy));
                    encoder_parity_checks++;
                }
                // preencode roundtrip (both scalar and SIMD, lean-hot and cold reference) before timing
                std::vector<uint8_t> dec(raw[li].size(), 0xCCu);
                for (int u = 0; u < 2; ++u) {
                    std::fill(dec.begin(), dec.end(), 0xCCu);
                    const int de = qn::decode_frame(kLayouts[li], stream[li][pi].data(), stream[li][pi].size(), dec.data(), dec.size(), it.w, it.h, u == 0 ? qn::UNPACK_SCALAR : qn::UNPACK_SIMD, policy);
                    if (de != qn::DEC_OK || std::memcmp(dec.data(), raw[li].data(), raw[li].size()) != 0) fail("preencode hot roundtrip failed for " + it.name + "/" + kLayoutSuffix[li] + "/" + qn::policy_name(policy));
                    preencode_roundtrips++;
                    std::fill(dec.begin(), dec.end(), 0xCCu);
                    const int cde = qnc::decode_frame(kLayouts[li], stream[li][pi].data(), stream[li][pi].size(), dec.data(), dec.size(), it.w, it.h, u == 0 ? qnc::UNPACK_SCALAR : qnc::UNPACK_SIMD, policy);
                    if (cde != qnc::DEC_OK || std::memcmp(dec.data(), raw[li].data(), raw[li].size()) != 0) fail("preencode cold roundtrip failed for " + it.name + "/" + kLayoutSuffix[li] + "/" + qn::policy_name(policy));
                    preencode_roundtrips++;
                }
            }
        }

        // operations: 3 layouts x 2 policies x 2 codecs (0=lean-hot, 1=cold lean-tiers reference)
        std::vector<BenchOp> ops;
        ops.reserve(12);
        for (int li = 0; li < 3; ++li) for (int pi = 0; pi < 2; ++pi) for (int cm = 0; cm < 2; ++cm) {
            BenchOp op; op.li = li; op.pi = pi; op.codec = cm; ops.push_back(op);
        }
        auto run_decode = [&](const BenchOp& op, uint8_t* dst, size_t dst_size) -> int {
            if (op.codec == 0) {
                return qn::decode_frame(kLayouts[op.li], stream[op.li][op.pi].data(), stream[op.li][op.pi].size(), dst, dst_size, it.w, it.h, qn::UNPACK_SIMD, kPolicies[op.pi]);
            }
            return qnc::decode_frame(kLayouts[op.li], stream[op.li][op.pi].data(), stream[op.li][op.pi].size(), dst, dst_size, it.w, it.h, qn::UNPACK_SIMD, kPolicies[op.pi]);
        };
        std::vector<uint8_t> dec(max_raw, 0xCCu);
        for (int w = 0; w < warmup; ++w) {
            for (size_t k = 0; k < ops.size(); ++k) {
                BenchOp& op = ops[k];
                const int de = run_decode(op, dec.data(), raw[op.li].size());
                if (de != qn::DEC_OK || std::memcmp(dec.data(), raw[op.li].data(), raw[op.li].size()) != 0) fail("warmup decode verify failed for " + it.name);
                warmup_verified++;
                if (op.codec == 0) warmup_verified_hot++; else warmup_verified_cold++;
            }
        }
        for (int s = 0; s < samples; ++s) {
            for (size_t k = 0; k < ops.size(); ++k) {
                BenchOp& op = ops[((size_t)s + k) % ops.size()];
                long long pc[4] = {-1, -1, -1, -1};
                perf.start();
                const double t0 = now_raw_ns();
                const int de = run_decode(op, dec.data(), raw[op.li].size());
                const double t1 = now_raw_ns();
                perf.stop(pc);
                if (de != qn::DEC_OK || std::memcmp(dec.data(), raw[op.li].data(), raw[op.li].size()) != 0) { bench_failures++; fail("timed decode verify failed for " + it.name); }
                op.ns.push_back(t1 - t0);
                op.hw_cycles.push_back(pc[0]);
                op.hw_instr.push_back(pc[1]);
                op.hw_branches.push_back(pc[2]);
                op.hw_misses.push_back(pc[3]);
                samples_verified++;
                if (op.codec == 0) samples_verified_hot++; else samples_verified_cold++;
            }
        }
        for (size_t k = 0; k < ops.size(); ++k) {
            BenchOp& op = ops[k];
            std::vector<double> sorted = op.ns;
            std::sort(sorted.begin(), sorted.end());
            op.median_ns = median_sorted(sorted);
            op.p5_ns = percentile_sorted(sorted, 0.05);
            op.p95_ns = percentile_sorted(sorted, 0.95);
            op.min_ns = sorted.front();
            op.max_ns = sorted.back();
            const uint64_t pixels = (uint64_t)it.w * (uint64_t)it.h;
            op.mpps = op.median_ns > 0 ? ((double)pixels / (op.median_ns * 1e-9)) / 1e6 : 0.0;
            op.median_cycles = median_ll_or_neg1(op.hw_cycles);
            op.median_instr = median_ll_or_neg1(op.hw_instr);
            op.median_branches = median_ll_or_neg1(op.hw_branches);
            op.median_misses = median_ll_or_neg1(op.hw_misses);
        }
        const std::string la_after = loadavg_string();
        std::printf("[bench] %-30s %-12s %ux%u  ", it.name.c_str(), it.category.c_str(), it.w, it.h);
        for (size_t k = 0; k < ops.size(); ++k) std::printf("%s/%s/%s=%.0f ", kLayoutSuffix[ops[k].li], qn::policy_name(kPolicies[ops[k].pi]), ops[k].codec == 0 ? "hot" : "cold", ops[k].mpps);
        std::printf("MP/s load=%s\n", la_after.c_str());
        std::fflush(stdout);

        std::fprintf(f, "%s    {\"name\": \"%s\", \"group\": \"%s\", \"category\": \"%s\", \"width\": %u, \"height\": %u, \"cw\": %u, \"ch\": %u, \"pixels\": %llu, \"has_alpha\": %s, \"diagnostic_flattened\": %s, \"loadavg_before\": \"%s\", \"loadavg_after\": \"%s\", \"streams\": [\n",
            first_item ? "" : ",\n", json_escape(it.name).c_str(), json_escape(it.group).c_str(), json_escape(it.category).c_str(),
            it.w, it.h, (it.w + 1u) / 2u, (it.h + 1u) / 2u, (unsigned long long)((uint64_t)it.w * it.h),
            it.has_alpha ? "true" : "false", (it.has_alpha && include_alpha_diag) ? "true" : "false",
            json_escape(la_before).c_str(), json_escape(la_after).c_str());
        first_item = false;
        auto emit_decode = [&](FILE* out, const BenchOp& op, const StreamInfo& si, const std::vector<uint8_t>& raw_bytes) {
            const double inb = (double)raw_bytes.size();
            const double stb = (double)si.stream_bytes;
            const double cpb = (op.median_cycles >= 0 && inb > 0) ? op.median_cycles / inb : -1.0;
            const double ipb = (op.median_instr >= 0 && inb > 0) ? op.median_instr / inb : -1.0;
            const double bpb = (op.median_branches >= 0 && inb > 0) ? op.median_branches / inb : -1.0;
            const double mpb = (op.median_misses >= 0 && inb > 0) ? op.median_misses / inb : -1.0;
            const double ips = (op.median_instr >= 0 && stb > 0) ? op.median_instr / stb : -1.0;
            std::fprintf(out, "{\"samples\": %d, \"median_ns\": %.1f, \"p5_ns\": %.1f, \"p95_ns\": %.1f, \"min_ns\": %.1f, \"max_ns\": %.1f, \"mpps\": %.4f, \"perf_available\": %s, \"median_hw_cycles\": %.1f, \"median_hw_instr\": %.1f, \"median_branches\": %.1f, \"median_branch_misses\": %.1f, \"hw_cycles_per_input_byte\": %.6f, \"instr_per_input_byte\": %.6f, \"branches_per_input_byte\": %.6f, \"branch_misses_per_input_byte\": %.6f, \"instr_per_stream_byte\": %.6f, \"samples_ns\": [",
                samples, op.median_ns, op.p5_ns, op.p95_ns, op.min_ns, op.max_ns, op.mpps,
                (op.median_instr >= 0) ? "true" : "false",
                op.median_cycles, op.median_instr, op.median_branches, op.median_misses,
                cpb, ipb, bpb, mpb, ips);
            for (size_t i = 0; i < op.ns.size(); ++i) std::fprintf(out, "%s%.1f", i ? ", " : "", op.ns[i]);
            std::fprintf(out, "], \"samples_hw_cycles\": [");
            for (size_t i = 0; i < op.hw_cycles.size(); ++i) std::fprintf(out, "%s%lld", i ? ", " : "", op.hw_cycles[i]);
            std::fprintf(out, "], \"samples_hw_instr\": [");
            for (size_t i = 0; i < op.hw_instr.size(); ++i) std::fprintf(out, "%s%lld", i ? ", " : "", op.hw_instr[i]);
            std::fprintf(out, "], \"samples_branches\": [");
            for (size_t i = 0; i < op.hw_branches.size(); ++i) std::fprintf(out, "%s%lld", i ? ", " : "", op.hw_branches[i]);
            std::fprintf(out, "], \"samples_branch_misses\": [");
            for (size_t i = 0; i < op.hw_misses.size(); ++i) std::fprintf(out, "%s%lld", i ? ", " : "", op.hw_misses[i]);
            std::fprintf(out, "]}");
        };
        for (int li = 0; li < 3; ++li) for (int pi = 0; pi < 2; ++pi) {
            const bool first_stream = (li == 0 && pi == 0);
            const BenchOp& hot = ops[(size_t)((li * 2 + pi) * 2 + 0)];
            const BenchOp& cold = ops[(size_t)((li * 2 + pi) * 2 + 1)];
            const StreamInfo& si = infos[li][pi];
            std::fprintf(f, "%s      {\"layout\": \"%s\", \"policy\": \"%s\", \"mask\": %d, \"flags\": %u, \"total_tags\": %u, \"input_bytes\": %zu, \"bound\": %zu, \"stream_bytes\": %zu, \"payload_bytes\": %zu, \"bpp\": %.6f, \"bpp_32h\": %.6f, \"tags\": ",
                first_stream ? "" : ",\n", kLayoutSuffix[li], qn::policy_name(kPolicies[pi]), qn::policy_mask(kPolicies[pi]), si.flags, si.total_tags,
                (size_t)raw[li].size(), si.bound, si.stream_bytes, si.payload_bytes, si.bpp, si.bpp);
            emit_tags(f, si.tags);
            std::fprintf(f, ", \"decode\": ");
            emit_decode(f, hot, si, raw[li]);
            std::fprintf(f, ", \"decode_cold\": ");
            emit_decode(f, cold, si, raw[li]);
            std::fprintf(f, "}");
        }
        std::fprintf(f, "\n    ]}");
        n_bench++;
        // free per-item buffers before the next item
    }
    std::fprintf(f, "\n  ],\n");
    const int n_alpha = (int)items.size() - 22;
    std::fprintf(f, "  \"counts\": {\"items_total\": %d, \"items_benchmarked\": %d, \"alpha_items_excluded\": %d, \"diagnostic_flattened_items\": %d, \"ops_per_item\": 12, \"streams_per_item\": 6},\n",
                 (int)items.size(), n_bench, include_alpha_diag ? 0 : n_alpha, include_alpha_diag ? n_alpha : 0);
    std::fprintf(f, "  \"loadavg_end\": \"%s\",\n", json_escape(loadavg_string()).c_str());
    std::fprintf(f, "  \"perf_multiplexed_any\": %s,\n", perf.multiplexed ? "true" : "false");
    std::fprintf(f, "  \"verification\": {\"samples_verified_total\": %lld, \"samples_verified_hot\": %lld, \"samples_verified_cold\": %lld, \"warmup_verified_total\": %lld, \"warmup_verified_hot\": %lld, \"warmup_verified_cold\": %lld, \"preencode_roundtrips\": %lld, \"encoder_parity_checks\": %lld, \"failures\": %lld}\n",
                 samples_verified, samples_verified_hot, samples_verified_cold, warmup_verified, warmup_verified_hot, warmup_verified_cold, preencode_roundtrips, encoder_parity_checks, bench_failures);
    std::fprintf(f, "}\n");
    std::fclose(f);
    perf.close_all();
    std::printf("[bench] done items=%d samples_verified=%lld (hot=%lld cold=%lld) warmup_verified=%lld preencode_roundtrips=%lld encoder_parity=%lld failures=%lld\n",
                n_bench, samples_verified, samples_verified_hot, samples_verified_cold, warmup_verified, preencode_roundtrips, encoder_parity_checks, bench_failures);
    return bench_failures == 0 ? 0 : 1;
}

int main(int argc, char** argv) {
    std::string mode = "bench";
    std::string data_dir = "bin/qoi-next-research/data/round3";
    std::string items_path = "bin/qoi-next-research/build-corpus-hot/items.tsv";
    std::string out_path;
    int cpu = 1, round = 1, samples = 25, warmup = 3;
    bool include_alpha_diag = false, alpha_only = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto need = [&]() -> std::string {
            if (i + 1 >= argc) fail("missing value for " + a);
            return std::string(argv[++i]);
        };
        if (a == "--mode") mode = need();
        else if (a == "--data") data_dir = need();
        else if (a == "--items") items_path = need();
        else if (a == "--out") out_path = need();
        else if (a == "--cpu") cpu = std::atoi(need().c_str());
        else if (a == "--round") round = std::atoi(need().c_str());
        else if (a == "--samples") samples = std::atoi(need().c_str());
        else if (a == "--warmup") warmup = std::atoi(need().c_str());
        else if (a == "--include-alpha-diagnostic") include_alpha_diag = true;
        else if (a == "--alpha-only") { include_alpha_diag = true; alpha_only = true; }
        else fail("unknown argument: " + a);
    }
    if (out_path.empty()) fail("--out is required");
    if (samples < 1 || warmup < 0 || round < 1) fail("bad samples/warmup/round");
    if (mode == "check") return mode_check(data_dir, items_path, out_path, cpu);
    if (mode == "bench") return mode_bench(data_dir, items_path, out_path, cpu, round, samples, warmup, include_alpha_diag, alpha_only);
    fail("unknown mode: " + mode);
    return 2;
}
