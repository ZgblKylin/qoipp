// QOI Next round-6 headerless shared-tag microbenchmark (C++14, WSL x86-64).
// One binary, same buffers/pin/compiler: new headerless codec modes base245,
// hl245, hl245raw; old round-4 group-header modes shared245 and shared245raw
// (included from ../shared-hybrid for the same-round comparison); memcpy,
// LZ4 Frame level 0 and qoypp controls.  Every timed sample is byte-verified
// (decode: output equals raw frame; encode: output equals the pre-encoded
// stream).  Optional scalar decodes via --with-scalar.
#include <algorithm>
#include <cerrno>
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

#include "qn_hless_decode.hpp"
#include "qn_hless_encode.hpp"
#include "../shared-hybrid/qn_hybrid_encode.hpp"
#include "bench_image.hpp"
#include "qoypp_bench_image.hpp"
#include "qoypp.hpp"
#include "lz4frame.h"

namespace {
namespace qn = qnhless;
namespace qo = qnhybrid;

// Mode table: 0 new base245, 1 new hl245, 2 new hl245raw,
//             3 old round-4 shared245 (group header), 4 old shared245raw.
const int NM = 5;
const char* mode_key(int m) {
    switch (m) {
    case 0: return "base245";
    case 1: return "hl245";
    case 2: return "hl245raw";
    case 3: return "old-shared245";
    case 4: return "old-shared245raw";
    default: return "unknown";
    }
}
bool mode_is_old(int m) { return m >= 3; }
bool mode_is_hl(int m) { return m == 1 || m == 2; }
bool mode_is_sharedraw(int m) { return m == 2 || m == 4; }
int old_mode_of(int m) { return m == 3 ? qo::MODE_SHARED245 : qo::MODE_SHARED245RAW; }
uint32_t mode_flags(int m) {
    if (m < 3) return qn::stream_flags(m);
    return qo::stream_flags(old_mode_of(m));
}
size_t mode_bound(uint32_t w, uint32_t h, int m) {
    if (m < 3) return qn::encode_bound(w, h, m);
    return qo::encode_bound(w, h, old_mode_of(m));
}
size_t mode_lut_bytes(int m) {
    if (m < 3) return qn::mode_static_lut_bytes(m);
    return qo::mode_static_lut_bytes(old_mode_of(m));
}
int mode_encode(int m, int layout, const uint8_t* raw, uint32_t w, uint32_t h, uint8_t* dst, size_t cap, size_t* n) {
    if (m < 3) return qn::encode_frame(layout, raw, w, h, dst, cap, n, m);
    return qo::encode_frame(layout, raw, w, h, dst, cap, n, old_mode_of(m));
}
int mode_decode(int m, int layout, const uint8_t* s, size_t sn, uint8_t* dst, size_t dn,
                uint32_t w, uint32_t h, int unpack) {
    if (m < 3) return qn::decode_frame(layout, s, sn, dst, dn, w, h, unpack, m);
    return qo::decode_frame(layout, s, sn, dst, dn, w, h, unpack, old_mode_of(m));
}

void fail(const std::string& msg) {
    std::fprintf(stderr, "headerless_bench: %s\n", msg.c_str());
    std::exit(1);
}

double now_raw_ns() {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) fail("clock_gettime failed");
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}
uint64_t rdtscp_now() {
    unsigned aux = 0;
    _mm_lfence();
    return (uint64_t)__rdtscp(&aux);
}
void sleep_ms(int ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    while (nanosleep(&ts, &ts) != 0 && errno == EINTR) {}
}
double median_sorted(const std::vector<double>& v) {
    if (v.empty()) return 0.0;
    const size_t n = v.size();
    if (n % 2 == 1) return v[n / 2];
    return 0.5 * (v[n / 2 - 1] + v[n / 2]);
}
double percentile_sorted(const std::vector<double>& v, double p) {
    if (v.empty()) return 0.0;
    const double idx = p * (double)(v.size() - 1);
    const size_t lo = (size_t)idx;
    const size_t hi = lo + 1 < v.size() ? lo + 1 : lo;
    const double frac = idx - (double)lo;
    return v[lo] * (1.0 - frac) + v[hi] * frac;
}
std::string utc_now() {
    const std::time_t t = std::time(nullptr);
    std::tm tm;
    gmtime_r(&t, &tm);
    char buf[40];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
    return std::string(buf);
}
std::string read_small_file(const std::string& path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
std::string trim_copy(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\n' || s[a] == '\r' || s[a] == '\t')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\n' || s[b - 1] == '\r' || s[b - 1] == '\t')) --b;
    return s.substr(a, b - a);
}
std::string loadavg_string() { return trim_copy(read_small_file("/proc/loadavg")); }
long proc_status_kb(const std::string& key) {
    std::ifstream in("/proc/self/status");
    std::string line;
    while (std::getline(in, line)) {
        if (line.compare(0, key.size(), key) == 0) {
            long v = 0;
            std::sscanf(line.c_str() + key.size(), ": %ld", &v);
            return v;
        }
    }
    return -1;
}
std::string cpu_model() {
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
std::string compiler_string() {
#if defined(__clang__)
    return std::string("clang ") + __clang_version__;
#elif defined(__GNUC__)
    return std::string("g++ ") + __VERSION__;
#else
    return "unknown";
#endif
}
std::string json_escape(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (c == '"' || c == '\\') out += '\\';
        if (c == '\n') { out += "\\n"; continue; }
        out += c;
    }
    return out;
}

cpu_set_t g_allowed;
bool g_allowed_ready = false;
void init_allowed() {
    CPU_ZERO(&g_allowed);
    if (sched_getaffinity(0, sizeof g_allowed, &g_allowed) != 0) fail("sched_getaffinity failed");
    g_allowed_ready = true;
}
void pin_cpu(int cpu) {
    if (!g_allowed_ready) init_allowed();
    if (cpu < 0 || cpu >= CPU_SETSIZE || !CPU_ISSET(cpu, &g_allowed)) fail("CPU not allowed: " + std::to_string(cpu));
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu, &set);
    if (sched_setaffinity(0, sizeof set, &set) != 0) fail("sched_setaffinity failed");
}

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

double calibrate_tsc_ghz() {
    const double t0 = now_raw_ns();
    const uint64_t c0 = rdtscp_now();
    sleep_ms(200);
    const uint64_t c1 = rdtscp_now();
    const double t1 = now_raw_ns();
    return (double)(c1 - c0) / (t1 - t0);
}

enum Layout { L_I420 = qn::LAYOUT_I420, L_NV12 = qn::LAYOUT_NV12 };
const char* layout_name(int l) { return l == L_I420 ? "i420" : "nv12"; }

struct PlaneInfo { size_t offset; size_t bytes; size_t stride; };
struct TagStats {
    uint64_t full = 0, run = 0, t2 = 0, t4 = 0, t5 = 0, raw = 0;
    uint64_t tail_blocks = 0, tail_samples = 0;
    uint64_t groups = 0, g_mixed = 0, g_diff4 = 0, g_raw = 0;
    uint64_t ordinary_tags = 0, shared_tags = 0, total_tags = 0;
};

struct Scenario {
    std::string id, content;
    int layout = L_NV12;
    uint32_t w = 0, h = 0, cw = 0, ch = 0;
    std::vector<uint8_t> raw;
    PlaneInfo planes[3];
    int nplanes = 0;
    std::vector<uint8_t> stream[NM];
    TagStats tags[NM];
    uint64_t pixels() const { return (uint64_t)w * h; }
    size_t input_bytes() const { return raw.size(); }
};

void set_planes(Scenario& s) {
    s.cw = (s.w + 1u) / 2u;
    s.ch = (s.h + 1u) / 2u;
    const size_t ys = (size_t)s.w * s.h, cs = (size_t)s.cw * s.ch;
    if (s.layout == L_I420) {
        s.nplanes = 3;
        s.planes[0] = PlaneInfo{0, ys, s.w};
        s.planes[1] = PlaneInfo{ys, cs, s.cw};
        s.planes[2] = PlaneInfo{ys + cs, cs, s.cw};
    } else {
        s.nplanes = 2;
        s.planes[0] = PlaneInfo{0, ys, s.w};
        s.planes[1] = PlaneInfo{ys, cs * 2u, (size_t)s.cw * 2u};
    }
}

// Independent scanner for the headerless syntax (modes 0..2).
TagStats scan_stream_new(const std::vector<uint8_t>& s, const Scenario& sc, int m) {
    TagStats st;
    if (s.size() < 32u) fail("tag scan: short stream");
    const bool hl = mode_is_hl(m);
    const bool sharedraw = mode_is_sharedraw(m);
    if (s[21] != (hl ? 6u : 0u)) fail("tag scan: group_n mismatch");
    if (((uint32_t)s[16] | ((uint32_t)s[17] << 8) | ((uint32_t)s[18] << 16) | ((uint32_t)s[19] << 24)) != mode_flags(m))
        fail("tag scan: flags mismatch");
    const uint8_t* p = s.data() + 32u;
    const uint8_t* const end = s.data() + s.size();
    auto tagged = [&]() {
        if (p >= end) fail("tag scan: truncated tag");
        const uint8_t tag = *p++;
        st.full++; st.ordinary_tags++; st.total_tags++;
        if (tag == qn::TAG_RUN) { st.run++; return; }
        if (tag == qn::TAG_DIFF2) { if (end - p < 4) fail("tag scan: t2"); st.t2++; p += 4; return; }
        if (tag == qn::TAG_DIFF4) { if (end - p < 8) fail("tag scan: t4"); st.t4++; p += 8; return; }
        if (tag == qn::TAG_RAW) { if (end - p < 16) fail("tag scan: raw"); st.raw++; p += 16; return; }
        if (tag == qn::TAG_DIFF5) { if (end - p < 10) fail("tag scan: t5"); st.t5++; p += 10; return; }
        fail("tag scan: invalid tag " + std::to_string((int)tag));
    };
    auto tail = [&](uint32_t len) {
        if (len == 0u) return;
        if ((size_t)(end - p) < len) fail("tag scan: truncated tail");
        p += len; st.tail_blocks++; st.tail_samples += len;
    };
    const uint32_t gh = (sc.h + 1u) / 2u;
    for (uint32_t gy = 0; gy < gh; ++gy) {
        const uint32_t y0 = gy * 2u;
        const bool lower = y0 + 1u < sc.h;
        for (uint32_t x = 0; x < sc.w; x += 32u) {
            const uint32_t l0 = std::min(16u, sc.w - x);
            const uint32_t x1 = x + 16u;
            const uint32_t l1 = x1 < sc.w ? std::min(16u, sc.w - x1) : 0u;
            const uint32_t cx = x / 2u;
            const uint32_t lc = cx < sc.cw ? std::min(16u, sc.cw - cx) : 0u;
            const bool complete = (l0 == 16u && l1 == 16u && lower && lc == 16u);
            auto block = [&](uint32_t len) { if (len == 16u) tagged(); else tail(len); };
            if (complete) {
                if (hl) {
                    if (p >= end) fail("tag scan: missing group tag");
                    const uint8_t t = *p;
                    if (t == qn::TAG_GROUP_DIFF4) {
                        if ((size_t)(end - p) < 49u) fail("tag scan: shared diff4 payload");
                        p += 49u; st.full += 6; st.t4 += 6; st.g_diff4++; st.groups++; st.shared_tags++; st.total_tags++;
                        continue;
                    }
                    if (t == qn::TAG_GROUP_RAW) {
                        if (!sharedraw) fail("tag scan: shared raw without flag");
                        if ((size_t)(end - p) < 97u) fail("tag scan: shared raw payload");
                        p += 97u; st.full += 6; st.raw += 6; st.g_raw++; st.groups++; st.shared_tags++; st.total_tags++;
                        continue;
                    }
                    st.g_mixed++; st.groups++;
                }
                for (int k = 0; k < 6; ++k) tagged();
                continue;
            }
            block(l0);
            block(l1);
            if (lower) { block(l0); block(l1); }
            if (lc != 0u) { block(lc); block(lc); }
        }
    }
    if (p != end) fail("tag scan: trailing bytes");
    const uint64_t total = (uint64_t)s[24] | ((uint64_t)s[25] << 8) | ((uint64_t)s[26] << 16) | ((uint64_t)s[27] << 24);
    if (total != qn::expected_full_blocks(sc.w, sc.h)) fail("tag scan: full_blocks mismatch");
    if (st.full != total) fail("tag scan: full block count mismatch");
    return st;
}

// Old group-header scanner (modes 3..4), for same-round comparison.
TagStats scan_stream_old(const std::vector<uint8_t>& s, const Scenario& sc, int m) {
    TagStats st;
    if (s.size() < 32u) fail("tag scan: short old stream");
    if (((uint32_t)s[16] | ((uint32_t)s[17] << 8) | ((uint32_t)s[18] << 16) | ((uint32_t)s[19] << 24)) != mode_flags(m))
        fail("tag scan: old flags mismatch");
    const bool sharedraw = mode_is_sharedraw(m);
    const uint8_t* p = s.data() + 32u;
    const uint8_t* const end = s.data() + s.size();
    auto tagged = [&]() {
        if (p >= end) fail("tag scan: truncated old tag");
        const uint8_t tag = *p++;
        st.full++; st.ordinary_tags++; st.total_tags++;
        if (tag == qo::TAG_RUN) { st.run++; return; }
        if (tag == qo::TAG_DIFF2) { if (end - p < 4) fail("tag scan: t2"); st.t2++; p += 4; return; }
        if (tag == qo::TAG_DIFF4) { if (end - p < 8) fail("tag scan: t4"); st.t4++; p += 8; return; }
        if (tag == qo::TAG_RAW) { if (end - p < 16) fail("tag scan: raw"); st.raw++; p += 16; return; }
        if (tag == qo::TAG_DIFF5) { if (end - p < 10) fail("tag scan: t5"); st.t5++; p += 10; return; }
        fail("tag scan: invalid old tag " + std::to_string((int)tag));
    };
    auto tail = [&](uint32_t len) {
        if (len == 0u) return;
        if ((size_t)(end - p) < len) fail("tag scan: truncated old tail");
        p += len; st.tail_blocks++; st.tail_samples += len;
    };
    const uint32_t gh = (sc.h + 1u) / 2u;
    for (uint32_t gy = 0; gy < gh; ++gy) {
        const uint32_t y0 = gy * 2u;
        const bool lower = y0 + 1u < sc.h;
        for (uint32_t x = 0; x < sc.w; x += 32u) {
            const uint32_t l0 = std::min(16u, sc.w - x);
            const uint32_t x1 = x + 16u;
            const uint32_t l1 = x1 < sc.w ? std::min(16u, sc.w - x1) : 0u;
            const uint32_t cx = x / 2u;
            const uint32_t lc = cx < sc.cw ? std::min(16u, sc.cw - cx) : 0u;
            const bool complete = (l0 == 16u && l1 == 16u && lower && lc == 16u);
            if (complete) {
                if (p >= end) fail("tag scan: truncated group header");
                const uint8_t g = *p++;
                st.groups++;
                if (g == qo::GROUP_DIFF4) {
                    if (end - p < 48) fail("tag scan: old group diff4 payload");
                    p += 48; st.full += 6; st.t4 += 6; st.g_diff4++;
                    continue;
                }
                if (g == qo::GROUP_RAW) {
                    if (!sharedraw) fail("tag scan: old group raw without flag");
                    if (end - p < 96) fail("tag scan: old group raw payload");
                    p += 96; st.full += 6; st.raw += 6; st.g_raw++;
                    continue;
                }
                if (g == qo::GROUP_MIXED) {
                    st.g_mixed++;
                    for (int k = 0; k < 6; ++k) tagged();
                    continue;
                }
                fail("tag scan: bad group header " + std::to_string((int)g));
            }
            auto block = [&](uint32_t len) { if (len == 16u) tagged(); else tail(len); };
            block(l0);
            block(l1);
            if (lower) { block(l0); block(l1); }
            if (lc != 0u) { block(lc); block(lc); }
        }
    }
    if (p != end) fail("tag scan: trailing old bytes");
    const uint64_t total = (uint64_t)s[24] | ((uint64_t)s[25] << 8) | ((uint64_t)s[26] << 16) | ((uint64_t)s[27] << 24);
    if (total != qn::expected_full_blocks(sc.w, sc.h)) fail("tag scan: full_blocks mismatch");
    if (st.full != total) fail("tag scan: full block count mismatch");
    return st;
}

TagStats scan_stream(const std::vector<uint8_t>& s, const Scenario& sc, int m) {
    return m < 3 ? scan_stream_new(s, sc, m) : scan_stream_old(s, sc, m);
}

void preencode(Scenario& s) {
    std::vector<uint8_t> dec(s.raw.size(), 0xCCu);
    const uint64_t groups_all = qn::complete_group_count(s.w, s.h);
    for (int p = 0; p < NM; ++p) {
        const size_t cap = mode_bound(s.w, s.h, p);
        std::vector<uint8_t> out(cap, 0xA5u);
        size_t n = 0;
        const int e = mode_encode(p, s.layout, s.raw.data(), s.w, s.h, out.data(), out.size(), &n);
        if (e != 0) fail("encode failed for " + s.id + "/" + mode_key(p));
        out.resize(n);
        s.stream[p] = out;
        s.tags[p] = scan_stream(out, s, p);
        const TagStats& st = s.tags[p];
        if (st.full != qn::expected_full_blocks(s.w, s.h)) fail("block count mismatch " + s.id);
        if (st.full + (st.tail_samples == 0 ? 0u : 0u) != st.full) fail("unreachable");
        if (mode_is_hl(p)) {
            if (!mode_is_old(p)) {
                if (st.groups != groups_all) fail("group count mismatch " + s.id + "/" + mode_key(p));
                if (st.g_mixed + st.g_diff4 + st.g_raw != st.groups) fail("group category mismatch " + s.id);
                if (st.total_tags != st.full - 5u * (st.g_diff4 + st.g_raw)) fail("total_tags identity " + s.id);
                if (st.ordinary_tags != st.full - 6u * (st.g_diff4 + st.g_raw)) fail("ordinary tags identity " + s.id);
            }
        } else if (!mode_is_old(p)) {
            if (st.groups != 0 || st.total_tags != st.full) fail("base tags mismatch " + s.id);
        }
        if (mode_is_old(p)) {
            if (st.groups != groups_all) fail("old group count mismatch " + s.id);
            if (st.g_mixed + st.g_diff4 + st.g_raw != st.groups) fail("old group category mismatch " + s.id);
            if (!mode_is_sharedraw(p) && st.g_raw != 0) fail("old group raw in non-raw mode " + s.id);
            if (out.size() != s.stream[0].size() + groups_all - 6u * (st.g_diff4 + st.g_raw))
                fail("old shared size identity " + s.id + "/" + mode_key(p));
            if (st.total_tags != st.full - 6u * (st.g_diff4 + st.g_raw)) fail("old explicit tag identity " + s.id);
        } else if (mode_is_hl(p)) {
            if (out.size() + 5u * (st.g_diff4 + st.g_raw) != s.stream[0].size())
                fail("headerless size identity " + s.id + "/" + mode_key(p));
            if (!mode_is_sharedraw(p) && st.g_raw != 0) fail("shared raw in non-raw mode " + s.id);
        }
        for (int u = 0; u < 2; ++u) {
            std::fill(dec.begin(), dec.end(), 0xCCu);
            const int de = mode_decode(p, s.layout, out.data(), out.size(), dec.data(), dec.size(), s.w, s.h, u == 0 ? 0 : 1);
            if (de != 0 || dec != s.raw) fail("roundtrip failed " + s.id + "/" + mode_key(p));
        }
        std::printf("[encode] %-22s %-18s bytes=%8zu bpp=%.4f tags=%llu groups=%llu/%llu/%llu/%llu shared=%llu\n",
            s.id.c_str(), mode_key(p), out.size(), 8.0 * (double)out.size() / (double)s.pixels(),
            (unsigned long long)st.total_tags, (unsigned long long)st.groups,
            (unsigned long long)st.g_diff4, (unsigned long long)st.g_mixed, (unsigned long long)st.g_raw,
            (unsigned long long)st.shared_tags);
    }
    std::fflush(stdout);
}

void add_generated(std::vector<std::unique_ptr<Scenario>>& out, uint32_t dim) {
    const char* names[4] = {"photo", "ui", "gradient", "noise"};
    const std::vector<qoypp_bench::image_spec> specs = qoypp_bench::image_specs();
    for (int ci = 0; ci < 4; ++ci) {
        const qoypp_bench::image_spec* spec = nullptr;
        for (size_t i = 0; i < specs.size(); ++i) if (specs[i].id == names[ci]) spec = &specs[i];
        if (!spec) fail("YUV generator spec not found");
        const qoypp_bench::planar_image p = qoypp_bench::generate_planar(*spec, dim, dim);
        for (int li = 0; li < 2; ++li) {
            const int layout = li == 0 ? L_NV12 : L_I420;
            const qoypp_bench::layout_image img = qoypp_bench::make_layout_image(
                p, layout == L_I420 ? qoypp_bench::layout_kind::yuv420p : qoypp_bench::layout_kind::nv12);
            std::unique_ptr<Scenario> s(new Scenario());
            s->content = names[ci];
            s->layout = layout;
            s->w = dim; s->h = dim;
            s->id = std::string(names[ci]) + "/" + layout_name(layout);
            s->raw.insert(s->raw.end(), img.y.begin(), img.y.end());
            if (layout == L_I420) {
                s->raw.insert(s->raw.end(), img.u.begin(), img.u.end());
                s->raw.insert(s->raw.end(), img.v.begin(), img.v.end());
            } else {
                s->raw.insert(s->raw.end(), img.uv.begin(), img.uv.end());
            }
            set_planes(*s);
            out.push_back(std::move(s));
        }
    }
}

bool load_real(std::vector<std::unique_ptr<Scenario>>& out, const std::string& dir) {
    const struct Real { const char* name; uint32_t w, h; } reals[3] = {
        {"win_img0", 3840, 2400}, {"win_img28", 3840, 2400}, {"win_img50", 280, 175}
    };
    bool any = false;
    for (int ri = 0; ri < 3; ++ri) {
        for (int li = 0; li < 2; ++li) {
            const int layout = li == 0 ? L_NV12 : L_I420;
            const std::string path = dir + "/" + reals[ri].name + "_" + layout_name(layout) + ".raw";
            std::ifstream in(path.c_str(), std::ios::binary);
            if (!in) continue;
            std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            std::unique_ptr<Scenario> s(new Scenario());
            s->content = std::string("real-") + reals[ri].name;
            s->layout = layout; s->w = reals[ri].w; s->h = reals[ri].h;
            s->id = std::string("real/") + reals[ri].name + "/" + layout_name(layout);
            s->raw.assign(bytes.begin(), bytes.end());
            set_planes(*s);
            const size_t expect = (size_t)s->w * s->h + 2u * (size_t)s->cw * s->ch;
            if (s->raw.size() != expect) fail("real raw size mismatch: " + path);
            out.push_back(std::move(s));
            any = true;
        }
    }
    return any;
}

struct Sample {
    double ns = 0;
    uint64_t tsc = 0;
    long long cycles = -1, instr = -1, branches = -1, misses = -1;
};
struct DirSummary {
    bool valid = false;
    size_t samples = 0;
    double median_ns = 0, min_ns = 0, p5_ns = 0, p95_ns = 0, max_ns = 0, mpps = 0;
    double median_tsc = 0, median_cycles = -1, median_instr = -1, median_branches = -1, median_misses = -1;
    double tsc_per_input_byte = 0, hw_cycles_per_input_byte = -1, instr_per_input_byte = -1;
    double branches_per_input_byte = -1, misses_per_input_byte = -1;
    double tsc_per_stream_byte = 0, hw_cycles_per_stream_byte = -1, instr_per_stream_byte = -1;
};
double median_of(std::vector<double> v) { std::sort(v.begin(), v.end()); return median_sorted(v); }
DirSummary summarize(const std::vector<Sample>& v, uint64_t pixels, size_t input_bytes, uint64_t encoded_bytes) {
    DirSummary r;
    if (v.empty()) return r;
    r.valid = true; r.samples = v.size();
    std::vector<double> ns, tsc, cyc, ins, br, bm;
    for (size_t i = 0; i < v.size(); ++i) {
        ns.push_back(v[i].ns); tsc.push_back((double)v[i].tsc);
        if (v[i].cycles > 0) cyc.push_back((double)v[i].cycles);
        if (v[i].instr > 0) ins.push_back((double)v[i].instr);
        if (v[i].branches >= 0) br.push_back((double)v[i].branches);
        if (v[i].misses >= 0) bm.push_back((double)v[i].misses);
    }
    std::sort(ns.begin(), ns.end());
    r.min_ns = ns.front(); r.max_ns = ns.back(); r.median_ns = median_sorted(ns);
    r.p5_ns = percentile_sorted(ns, 0.05); r.p95_ns = percentile_sorted(ns, 0.95);
    r.mpps = r.median_ns > 0 ? ((double)pixels / (r.median_ns * 1e-9)) / 1e6 : 0.0;
    r.median_tsc = median_of(tsc);
    const double inb = input_bytes ? (double)input_bytes : 1.0;
    const double stb = encoded_bytes ? (double)encoded_bytes : inb;
    r.tsc_per_input_byte = r.median_tsc / inb;
    r.tsc_per_stream_byte = r.median_tsc / stb;
    if (cyc.size() == v.size()) { r.median_cycles = median_of(cyc); r.hw_cycles_per_input_byte = r.median_cycles / inb; r.hw_cycles_per_stream_byte = r.median_cycles / stb; }
    if (ins.size() == v.size()) { r.median_instr = median_of(ins); r.instr_per_input_byte = r.median_instr / inb; r.instr_per_stream_byte = r.median_instr / stb; }
    if (br.size() == v.size()) { r.median_branches = median_of(br); r.branches_per_input_byte = r.median_branches / inb; }
    if (bm.size() == v.size()) { r.median_misses = median_of(bm); r.misses_per_input_byte = r.median_misses / inb; }
    return r;
}
void emit_dir_json(FILE* f, const DirSummary& s, const std::vector<Sample>& v) {
    std::fprintf(f, "{\"valid\": true, \"samples\": %zu, \"median_ns\": %.1f, \"min_ns\": %.1f, \"p5_ns\": %.1f, \"p95_ns\": %.1f, \"max_ns\": %.1f, \"mpps\": %.4f",
        s.samples, s.median_ns, s.min_ns, s.p5_ns, s.p95_ns, s.max_ns, s.mpps);
    std::fprintf(f, ", \"median_tsc\": %.1f, \"median_hw_cycles\": %.1f, \"median_hw_instr\": %.1f, \"median_branches\": %.1f, \"median_branch_misses\": %.1f",
        s.median_tsc, s.median_cycles, s.median_instr, s.median_branches, s.median_misses);
    std::fprintf(f, ", \"tsc_cycles_per_input_byte\": %.6f, \"hw_cycles_per_input_byte\": %.6f, \"instr_per_input_byte\": %.6f, \"branches_per_input_byte\": %.6f, \"branch_misses_per_input_byte\": %.6f",
        s.tsc_per_input_byte, s.hw_cycles_per_input_byte, s.instr_per_input_byte, s.branches_per_input_byte, s.misses_per_input_byte);
    std::fprintf(f, ", \"tsc_cycles_per_stream_byte\": %.6f, \"hw_cycles_per_stream_byte\": %.6f, \"instr_per_stream_byte\": %.6f",
        s.tsc_per_stream_byte, s.hw_cycles_per_stream_byte, s.instr_per_stream_byte);
    std::fprintf(f, ", \"samples_ns\": [");
    for (size_t i = 0; i < v.size(); ++i) std::fprintf(f, "%s%.1f", i ? ", " : "", v[i].ns);
    std::fprintf(f, "], \"samples_tsc\": [");
    for (size_t i = 0; i < v.size(); ++i) std::fprintf(f, "%s%llu", i ? ", " : "", (unsigned long long)v[i].tsc);
    std::fprintf(f, "], \"samples_hw_cycles\": [");
    for (size_t i = 0; i < v.size(); ++i) std::fprintf(f, "%s%lld", i ? ", " : "", v[i].cycles);
    std::fprintf(f, "], \"samples_hw_instr\": [");
    for (size_t i = 0; i < v.size(); ++i) std::fprintf(f, "%s%lld", i ? ", " : "", v[i].instr);
    std::fprintf(f, "], \"samples_branch_misses\": [");
    for (size_t i = 0; i < v.size(); ++i) std::fprintf(f, "%s%lld", i ? ", " : "", v[i].misses);
    std::fprintf(f, "]}");
}

// ---------------------------------------------------------------------------
// Operations
// ---------------------------------------------------------------------------
enum OpKind { OP_MEMCPY = 0, OP_LZ4 = 1, OP_QOYPP = 2, OP_DECODE = 3, OP_ENCODE = 4 };

struct Op {
    std::string name, group;
    int kind = OP_MEMCPY;
    int mode_idx = -1;
    int unpack = 1;
    const Scenario* sc = nullptr;
    const std::vector<uint8_t>* src = nullptr;
    uint8_t* dst = nullptr;
    size_t dst_size = 0;
    std::vector<uint8_t> out_buf;
    size_t out_size = 0;
    int last_err = 0;
    uint64_t pixels = 0;
    size_t input_bytes = 0;
    uint64_t encoded_bytes = 0;
    long aux_bytes = 0;
    long state_bytes = 0;
    std::vector<Sample> dec_samples, enc_samples;
    bool decode_capable = false, encode_capable = false;
    // LZ4 state
    LZ4F_preferences_t prefs;
    LZ4F_cctx* cctx = nullptr;
    LZ4F_dctx* dctx = nullptr;
    std::vector<uint8_t> comp;
    size_t comp_size = 0;
    // qoypp state
    qoypp::desc qdesc;
    std::vector<uint8_t> qout;
    size_t qsize = 0;

    ~Op() {
        if (dctx) LZ4F_freeDecompressionContext(dctx);
        if (cctx) LZ4F_freeCompressionContext(cctx);
    }

    bool decode_once() {
        if (!decode_capable) return false;
        switch (kind) {
        case OP_MEMCPY:
            std::memcpy(dst, sc->raw.data(), sc->raw.size());
            return true;
        case OP_LZ4: {
            size_t src_pos = 0, dst_pos = 0;
            size_t ret = 1;
            while (ret != 0) {
                size_t consumed = comp_size - src_pos;
                size_t produced = dst_size - dst_pos;
                ret = LZ4F_decompress(dctx, dst + dst_pos, &produced, comp.data() + src_pos, &consumed, nullptr);
                if (LZ4F_isError(ret)) return false;
                src_pos += consumed;
                dst_pos += produced;
                if (ret != 0 && consumed == 0 && produced == 0) return false;
                if (ret != 0 && src_pos >= comp_size) return false;
            }
            return dst_pos == sc->raw.size();
        }
        case OP_QOYPP: {
            qoypp::desc d;
            std::memset(&d, 0, sizeof d);
            qoypp::result r;
            if (sc->layout == L_I420) {
                r = qoypp::decode(qoypp::bytes_view{qout.data(), qsize}, d,
                    qoypp::byte_buffer{dst + sc->planes[0].offset, sc->planes[0].bytes},
                    qoypp::byte_buffer{dst + sc->planes[1].offset, sc->planes[1].bytes},
                    qoypp::byte_buffer{dst + sc->planes[2].offset, sc->planes[2].bytes});
            } else {
                r = qoypp::decode(qoypp::bytes_view{qout.data(), qsize}, d,
                    qoypp::byte_buffer{dst + sc->planes[0].offset, sc->planes[0].bytes},
                    qoypp::byte_buffer{dst + sc->planes[1].offset, sc->planes[1].bytes});
            }
            return r.ec == qoypp::error::ok && r.size == sc->raw.size();
        }
        case OP_DECODE:
            last_err = mode_decode(mode_idx, sc->layout, src->data(), src->size(), dst, dst_size,
                                   sc->w, sc->h, unpack);
            return last_err == 0;
        default:
            return false;
        }
    }
    bool verify_decode() { return std::memcmp(dst, sc->raw.data(), sc->raw.size()) == 0; }
    bool encode_once() {
        if (!encode_capable) return false;
        switch (kind) {
        case OP_MEMCPY:
            std::memcpy(out_buf.data(), sc->raw.data(), sc->raw.size());
            out_size = sc->raw.size();
            return true;
        case OP_LZ4: {
            const size_t cap = comp.size();
            const size_t header = LZ4F_compressBegin(cctx, comp.data(), cap, &prefs);
            if (LZ4F_isError(header)) return false;
            const size_t body = LZ4F_compressUpdate(cctx, comp.data() + header, cap - header,
                sc->raw.data(), sc->raw.size(), nullptr);
            if (LZ4F_isError(body)) return false;
            const size_t end = LZ4F_compressEnd(cctx, comp.data() + header + body, cap - header - body, nullptr);
            if (LZ4F_isError(end)) return false;
            comp_size = header + body + end;
            encoded_bytes = comp_size;
            return true;
        }
        case OP_QOYPP: {
            qoypp::byte_buffer ob{qout.data(), qout.size()};
            qoypp::result r;
            if (sc->layout == L_I420) {
                r = qoypp::encode(qdesc,
                    qoypp::bytes_view{sc->raw.data() + sc->planes[0].offset, sc->planes[0].bytes},
                    qoypp::bytes_view{sc->raw.data() + sc->planes[1].offset, sc->planes[1].bytes},
                    qoypp::bytes_view{sc->raw.data() + sc->planes[2].offset, sc->planes[2].bytes}, ob);
            } else {
                r = qoypp::encode(qdesc,
                    qoypp::bytes_view{sc->raw.data() + sc->planes[0].offset, sc->planes[0].bytes},
                    qoypp::bytes_view{sc->raw.data() + sc->planes[1].offset, sc->planes[1].bytes}, ob);
            }
            if (r.ec != qoypp::error::ok || r.size > qout.size()) return false;
            qsize = (size_t)r.size;
            encoded_bytes = qsize;
            return true;
        }
        case OP_ENCODE: {
            size_t n = 0;
            last_err = mode_encode(mode_idx, sc->layout, sc->raw.data(), sc->w, sc->h,
                                   out_buf.data(), out_buf.size(), &n);
            out_size = n;
            return last_err == 0;
        }
        default:
            return false;
        }
    }
    bool verify_encode() {
        if (kind == OP_ENCODE) {
            const std::vector<uint8_t>& expect = sc->stream[mode_idx];
            return out_size == expect.size() && std::memcmp(out_buf.data(), expect.data(), out_size) == 0;
        }
        if (kind == OP_MEMCPY) return out_size == sc->raw.size() && std::memcmp(out_buf.data(), sc->raw.data(), out_size) == 0;
        if (kind == OP_LZ4) return decode_once() && verify_decode();
        return decode_once() && verify_decode();
    }
};

std::vector<std::unique_ptr<Op>> build_ops(Scenario& s, uint8_t* dst, size_t dst_size, bool with_scalar) {
    std::vector<std::unique_ptr<Op>> ops;
    {
        std::unique_ptr<Op> op(new Op());
        op->name = "memcpy"; op->group = "control"; op->kind = OP_MEMCPY; op->sc = &s;
        op->dst = dst; op->dst_size = dst_size; op->pixels = s.pixels(); op->input_bytes = s.raw.size();
        op->encoded_bytes = s.raw.size(); op->decode_capable = true; op->encode_capable = true;
        op->out_buf.assign(s.raw.size(), 0);
        ops.push_back(std::move(op));
    }
    {
        std::unique_ptr<Op> op(new Op());
        op->name = "LZ4"; op->group = "control"; op->kind = OP_LZ4; op->sc = &s;
        op->dst = dst; op->dst_size = dst_size; op->pixels = s.pixels(); op->input_bytes = s.raw.size();
        std::memset(&op->prefs, 0, sizeof op->prefs);
        op->prefs.frameInfo.blockSizeID = LZ4F_max64KB;
        op->prefs.frameInfo.blockMode = LZ4F_blockLinked;
        op->prefs.frameInfo.contentChecksumFlag = LZ4F_noContentChecksum;
        op->prefs.compressionLevel = 0;
        op->prefs.autoFlush = 0;
        op->comp.assign(LZ4F_compressFrameBound(s.raw.size(), &op->prefs), 0);
        if (LZ4F_isError(LZ4F_createCompressionContext(&op->cctx, LZ4F_VERSION))) fail("LZ4F create cctx");
        if (LZ4F_isError(LZ4F_createDecompressionContext(&op->dctx, LZ4F_VERSION))) fail("LZ4F create dctx");
        op->decode_capable = true; op->encode_capable = true;
        op->aux_bytes = (long)op->comp.size();
        op->encoded_bytes = op->comp.size();
        if (!op->encode_once() || !op->decode_once() || !op->verify_decode()) fail("LZ4 self-check failed for " + s.id);
        ops.push_back(std::move(op));
    }
    {
        std::unique_ptr<Op> op(new Op());
        op->name = "qoypp"; op->group = "control"; op->kind = OP_QOYPP; op->sc = &s;
        op->dst = dst; op->dst_size = dst_size; op->pixels = s.pixels(); op->input_bytes = s.raw.size();
        std::memset(&op->qdesc, 0, sizeof op->qdesc);
        op->qdesc.width = s.w; op->qdesc.height = s.h; op->qdesc.colorspace = qoypp::srgb;
        op->qdesc.format = s.layout == L_I420 ? qoypp::yuv420p : qoypp::nv12;
        const qoypp::result bound = qoypp::encode_bound(op->qdesc);
        if (bound.ec != qoypp::error::ok || bound.size == 0) fail("qoypp encode_bound failed");
        op->qout.assign((size_t)bound.size, 0);
        op->decode_capable = true; op->encode_capable = true;
        op->aux_bytes = (long)op->qout.size();
        op->encoded_bytes = 0;
        if (!op->encode_once() || !op->decode_once() || !op->verify_decode()) fail("qoypp self-check failed for " + s.id);
        ops.push_back(std::move(op));
    }
    for (int pass = 0; pass < (with_scalar ? 2 : 1); ++pass) {
        for (int m = 0; m < NM; ++m) {
            std::unique_ptr<Op> op(new Op());
            op->name = std::string(pass == 0 ? "dec-simd-" : "dec-scalar-") + mode_key(m);
            op->group = pass == 0 ? "decode" : "decode-scalar";
            op->kind = OP_DECODE; op->mode_idx = m; op->unpack = pass == 0 ? 1 : 0;
            op->sc = &s; op->src = &s.stream[m];
            op->dst = dst; op->dst_size = dst_size; op->pixels = s.pixels(); op->input_bytes = s.raw.size();
            op->encoded_bytes = s.stream[m].size(); op->decode_capable = true;
            op->aux_bytes = 0;
            op->state_bytes = pass == 0 ? (long)mode_lut_bytes(m) : 0;
            ops.push_back(std::move(op));
        }
    }
    for (int m = 0; m < NM; ++m) {
        std::unique_ptr<Op> op(new Op());
        op->name = std::string("enc-") + mode_key(m);
        op->group = "encode";
        op->kind = OP_ENCODE; op->mode_idx = m;
        op->sc = &s;
        op->pixels = s.pixels(); op->input_bytes = s.raw.size();
        op->encoded_bytes = s.stream[m].size(); op->encode_capable = true;
        op->out_buf.assign(mode_bound(s.w, s.h, m), 0);
        op->aux_bytes = 0; op->state_bytes = 0;
        ops.push_back(std::move(op));
    }
    return ops;
}

void run_sample(Op& op, bool encode_dir, PerfCounters& perf, Sample& sm) {
    long long c[PerfCounters::NC];
    perf.start();
    const double t0 = now_raw_ns();
    const uint64_t c0 = rdtscp_now();
    const bool ok = encode_dir ? op.encode_once() : op.decode_once();
    const uint64_t c1 = rdtscp_now();
    const double t1 = now_raw_ns();
    perf.stop(c);
    if (!ok) fail(std::string(encode_dir ? "encode" : "decode") + " failed for " + op.name + " sc=" + op.sc->id);
    const bool vok = encode_dir ? op.verify_encode() : op.verify_decode();
    if (!vok) fail(std::string("verification failed after ") + (encode_dir ? "encode " : "decode ") + op.name + " sc=" + op.sc->id);
    sm.ns = t1 - t0;
    sm.tsc = c1 - c0;
    sm.cycles = c[0]; sm.instr = c[1]; sm.branches = c[2]; sm.misses = c[3];
}

void measure_ops(std::vector<std::unique_ptr<Op>>& ops, int samples, int warmup, PerfCounters& perf, bool encode_dir) {
    std::vector<Op*> list;
    for (size_t i = 0; i < ops.size(); ++i) {
        if (encode_dir ? ops[i]->encode_capable : ops[i]->decode_capable) list.push_back(ops[i].get());
    }
    if (list.empty()) return;
    for (int w = 0; w < warmup; ++w) {
        for (size_t i = 0; i < list.size(); ++i) {
            Op& op = *list[i];
            const bool ok = encode_dir ? (op.encode_once() && op.verify_encode()) : (op.decode_once() && op.verify_decode());
            if (!ok) fail(std::string("warmup failed for ") + op.name);
        }
    }
    const size_t n = list.size();
    for (int s = 0; s < samples; ++s) {
        for (size_t k = 0; k < n; ++k) {
            const size_t i = ((size_t)s + k) % n;
            Sample sm;
            run_sample(*list[i], encode_dir, perf, sm);
            if (encode_dir) list[i]->enc_samples.push_back(sm); else list[i]->dec_samples.push_back(sm);
        }
    }
}

void emit_tag_stats(FILE* f, const TagStats& t) {
    std::fprintf(f, "{\"full_blocks\": %llu, \"run\": %llu, \"t2\": %llu, \"t4\": %llu, \"t5\": %llu, \"raw\": %llu, \"tail_blocks\": %llu, \"tail_samples\": %llu, \"groups\": %llu, \"group_mixed\": %llu, \"group_diff4\": %llu, \"group_raw\": %llu, \"ordinary_tags\": %llu, \"shared_tags\": %llu, \"total_tags\": %llu}",
        (unsigned long long)t.full, (unsigned long long)t.run, (unsigned long long)t.t2,
        (unsigned long long)t.t4, (unsigned long long)t.t5, (unsigned long long)t.raw,
        (unsigned long long)t.tail_blocks, (unsigned long long)t.tail_samples,
        (unsigned long long)t.groups, (unsigned long long)t.g_mixed, (unsigned long long)t.g_diff4,
        (unsigned long long)t.g_raw, (unsigned long long)t.ordinary_tags, (unsigned long long)t.shared_tags,
        (unsigned long long)t.total_tags);
}

void emit_scenario(FILE* f, Scenario& s, std::vector<std::unique_ptr<Op>>& ops,
                   const std::string& la_dec_b, const std::string& la_dec_a, const std::string& la_enc_b, const std::string& la_enc_a) {
    std::fprintf(f, "  {\n    \"id\": \"%s\", \"content\": \"%s\", \"layout\": \"%s\", \"width\": %u, \"height\": %u, \"cw\": %u, \"ch\": %u,\n",
        json_escape(s.id).c_str(), json_escape(s.content).c_str(), layout_name(s.layout), s.w, s.h, s.cw, s.ch);
    std::fprintf(f, "    \"input_bytes\": %zu, \"pixels\": %llu,\n", s.raw.size(), (unsigned long long)s.pixels());
    std::fprintf(f, "    \"loadavg_before_decode\": \"%s\", \"loadavg_after_decode\": \"%s\", \"loadavg_before_encode\": \"%s\", \"loadavg_after_encode\": \"%s\",\n",
        json_escape(la_dec_b).c_str(), json_escape(la_dec_a).c_str(), json_escape(la_enc_b).c_str(), json_escape(la_enc_a).c_str());
    std::fprintf(f, "    \"expected_full_blocks\": %llu, \"complete_groups\": %llu,\n",
        (unsigned long long)qn::expected_full_blocks(s.w, s.h), (unsigned long long)qn::complete_group_count(s.w, s.h));
    std::fprintf(f, "    \"streams\": [\n");
    for (int m = 0; m < NM; ++m) {
        std::fprintf(f, "%s      {\"policy\": \"%s\", \"mask\": 13, \"flags\": %u, \"headerless\": %s, \"sharedraw\": %s, \"old_group_header\": %s, \"stream_bytes\": %zu, \"payload_bytes\": %zu, \"bpp\": %.6f, \"tags\": ",
            m ? ",\n" : "", mode_key(m), mode_flags(m),
            mode_is_hl(m) ? "true" : "false", mode_is_sharedraw(m) ? "true" : "false", mode_is_old(m) ? "true" : "false",
            s.stream[m].size(), s.stream[m].size() - 32u, 8.0 * (double)s.stream[m].size() / (double)s.pixels());
        emit_tag_stats(f, s.tags[m]);
        std::fprintf(f, "}");
    }
    std::fprintf(f, "\n    ],\n    \"ops\": [\n");
    for (size_t i = 0; i < ops.size(); ++i) {
        Op& op = *ops[i];
        const DirSummary ds = summarize(op.dec_samples, op.pixels, op.input_bytes, op.encoded_bytes);
        const DirSummary es = summarize(op.enc_samples, op.pixels, op.input_bytes, op.encoded_bytes);
        std::fprintf(f, "      {\"name\": \"%s\", \"group\": \"%s\", \"policy\": \"%s\", \"encoded_bytes\": %llu, \"bpp\": %.6f, \"input_bytes\": %zu, \"pixels\": %llu, \"aux_bytes\": %ld, \"state_bytes\": %ld, \"decode\": ",
            json_escape(op.name).c_str(), json_escape(op.group).c_str(),
            op.mode_idx >= 0 ? mode_key(op.mode_idx) : "-",
            (unsigned long long)op.encoded_bytes,
            8.0 * (double)op.encoded_bytes / (double)op.pixels, op.input_bytes, (unsigned long long)op.pixels,
            op.aux_bytes, op.state_bytes);
        if (ds.valid) emit_dir_json(f, ds, op.dec_samples); else std::fprintf(f, "null");
        std::fprintf(f, ", \"encode\": ");
        if (es.valid) emit_dir_json(f, es, op.enc_samples); else std::fprintf(f, "null");
        std::fprintf(f, "}%s\n", i + 1 < ops.size() ? "," : "");
    }
    std::fprintf(f, "    ]\n  }");
}

} // namespace

#ifndef QNH_BUILD_FLAGS
#define QNH_BUILD_FLAGS "unspecified"
#endif

int main(int argc, char** argv) {
    int samples = 25, warmup = 3, cpu = 2, round = 1;
    uint32_t dim = 1024;
    std::string out_path = "research/qoi-next/headerless/results/bench_round1.json";
    std::string filters = "photo/nv12,photo/i420,ui/nv12,gradient/nv12,noise/nv12,real/win_img28/nv12,real/win_img28/i420";
    std::string real_dir = "bin/qoi-next-research/data/real";
    bool with_real = true, with_scalar = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto need = [&]() -> std::string {
            if (i + 1 >= argc) fail("missing value for " + a);
            return std::string(argv[++i]);
        };
        if (a == "--samples") samples = std::atoi(need().c_str());
        else if (a == "--warmup") warmup = std::atoi(need().c_str());
        else if (a == "--cpu") cpu = std::atoi(need().c_str());
        else if (a == "--dim") dim = (uint32_t)std::atoi(need().c_str());
        else if (a == "--out") out_path = need();
        else if (a == "--scenarios") filters = need();
        else if (a == "--real-dir") real_dir = need();
        else if (a == "--round") round = std::atoi(need().c_str());
        else if (a == "--no-real") with_real = false;
        else if (a == "--with-scalar") with_scalar = true;
        else fail("unknown argument: " + a);
    }
    if (samples < 1 || warmup < 0 || dim < 1) fail("bad sample/warmup/dim");
    pin_cpu(cpu);
    const int pinned_cpu = sched_getcpu();
    const double tsc_ghz = calibrate_tsc_ghz();
    const std::string start_utc = utc_now();
    const std::string load_start = loadavg_string();
    const long hwm_start = proc_status_kb("VmHWM");
    std::printf("[env] cpu=%d tsc=%.4f GHz gcc=%s loadavg=%s simd=%d\n", pinned_cpu, tsc_ghz, compiler_string().c_str(), load_start.c_str(), (int)QNH_HAVE_SSE2);
    std::fflush(stdout);

    std::vector<std::unique_ptr<Scenario>> all;
    add_generated(all, dim);
    if (with_real) load_real(all, real_dir);

    std::vector<std::string> toks;
    {
        bool all_flag = (filters == "all");
        size_t pos = 0;
        while (pos <= filters.size()) {
            size_t comma = filters.find(',', pos);
            if (comma == std::string::npos) comma = filters.size();
            std::string t = trim_copy(filters.substr(pos, comma - pos));
            if (!t.empty()) toks.push_back(t);
            pos = comma + 1;
        }
        if (all_flag) toks.clear();
    }
    auto selected = [&](const Scenario& s) {
        if (toks.empty()) return true;
        for (size_t i = 0; i < toks.size(); ++i)
            if (s.id.compare(0, toks[i].size(), toks[i]) == 0) return true;
        return false;
    };

    PerfCounters perf;
    perf.open();
    const bool perf_ok = perf.fd[0] >= 0;
    const std::string tmp_path = out_path + ".tmp";
    FILE* f = std::fopen(tmp_path.c_str(), "wb");
    if (!f) fail("cannot write " + tmp_path);
    std::fprintf(f, "{\n  \"schema\": \"qoi-next-headerless-v1\",\n");
    std::fprintf(f, "  \"round\": %d,\n  \"generated_utc\": \"%s\",\n", round, start_utc.c_str());
    std::fprintf(f, "  \"host\": {\"cpu_model\": \"%s\", \"nproc\": %ld, \"kernel\": \"%s\"},\n",
        json_escape(cpu_model()).c_str(), sysconf(_SC_NPROCESSORS_ONLN),
        json_escape(trim_copy(read_small_file("/proc/sys/kernel/osrelease"))).c_str());
    std::fprintf(f, "  \"compiler\": \"%s\", \"build_flags\": \"%s\",\n", json_escape(compiler_string()).c_str(), json_escape(QNH_BUILD_FLAGS).c_str());
    std::fprintf(f, "  \"simd_available\": %s, \"simd_layout\": \"all-enabled-inline\", \"with_scalar\": %s,\n", QNH_HAVE_SSE2 ? "true" : "false", with_scalar ? "true" : "false");
    std::fprintf(f, "  \"tsc_ghz\": %.5f, \"cpu_pinned\": %d, \"sched_getcpu_start\": %d,\n", tsc_ghz, cpu, pinned_cpu);
    std::fprintf(f, "  \"samples\": %d, \"warmup\": %d,\n", samples, warmup);
    std::fprintf(f, "  \"perf_counters\": \"perf_event_open per-thread: cycles, instructions, branch-instructions, branch-misses; exclude_kernel=1 exclude_hv=1; -1 means unavailable\",\n");
    std::fprintf(f, "  \"perf_available\": %s, \"perf_multiplexed\": %s,\n", perf_ok ? "true" : "false", perf.multiplexed ? "true" : "false");
    std::fprintf(f, "  \"loadavg_at_start\": \"%s\",\n", json_escape(load_start).c_str());
    std::fprintf(f, "  \"model_notes\": \"EXPERIMENT ONLY. New headerless syntax (qnhless): flags=(1<<2)|(1<<17)|(mask<<12)|(headerless?1<<20:0)|(sharedraw?1<<21:0), mask=0x0D={2,4,5}, group_n byte=6 when headerless else 0. Ordinary tags RUN=0x00 DIFF2=0x01 DIFF4=0x02 RAW=0x03 DIFF5=0x07. Reserved tags only at the first block position of a complete 32x2 six-block scan group: 0x10 TAG_GROUP_DIFF4 = six DIFF4 + 48 B payload (49 B group); 0x11 TAG_GROUP_RAW = six RAW + 96 B payload (97 B group, sharedraw flag bit21 only). Ordinary first tag -> mixed group, six ordinary records, no extra byte; incomplete groups/tails never use shared tags. total_tags = payload tag bytes consumed = ordinary block tags + one per shared group tag; full_blocks - total_tags = 5*(group_diff4+group_raw). Old round-4 group-header modes (qnhybrid, bits 18/19, header bytes 0x00/0x01/0x02) are kept only for comparison. LEFT, no dictionary, alpha=0, single slice, 16-sample blocks, 32-byte header; bpp includes the header; cycles/B and instr/B use raw-frame input bytes.\",\n");
    std::fprintf(f, "  \"working_memory_definition\": \"aux_bytes: extra buffers allocated in the harness besides the raw input and the shared decoded frame (memcpy 0; LZ4 Frame output buffer; qoypp encode_bound buffer; hybrid 0). state_bytes: decoder static lookup tables (lut2 1024 B; +lut10 2048 B when DIFF5 enabled => 3072 B for the 245 masks); encoder 0 heap, staged stack BlockRec recs[6] = 6 * 18 = 108 B plus UB/VB temporaries; decoder state: four left values (4 B scalar / four 16-byte vectors SIMD) plus 32 B NV12 UB/VB scratch. Both codecs use stack/registers only and make no heap allocation.\",\n");
    std::fprintf(f, "  \"policy_tables_bytes\": {");
    for (int m = 0; m < NM; ++m) std::fprintf(f, "%s\"%s\": %zu", m ? ", " : "", mode_key(m), mode_lut_bytes(m));
    std::fprintf(f, "},\n");
    std::fprintf(f, "  \"vmhwm_kb_start\": %ld,\n", hwm_start);
    std::fprintf(f, "  \"scenarios\": [\n");

    bool first = true;
    int ran = 0;
    for (size_t si = 0; si < all.size(); ++si) {
        Scenario& s = *all[si];
        if (!selected(s)) continue;
        preencode(s);
        std::vector<uint8_t> dst(s.raw.size(), 0);
        std::vector<std::unique_ptr<Op>> ops = build_ops(s, dst.data(), dst.size(), with_scalar);
        const std::string la0 = loadavg_string();
        measure_ops(ops, samples, warmup, perf, false);
        const std::string la1 = loadavg_string();
        measure_ops(ops, samples, warmup, perf, true);
        const std::string la2 = loadavg_string();
        if (!first) std::fprintf(f, ",\n");
        first = false;
        emit_scenario(f, s, ops, la0, la1, la1, la2);
        ran++;
        std::printf("[done] %-24s dec-load=%s enc-load=%s\n", s.id.c_str(), la0.c_str(), la1.c_str());
        std::fflush(stdout);
    }
    if (ran == 0) fail("no scenarios selected");
    const std::string load_end = loadavg_string();
    std::fprintf(f, "\n  ],\n  \"loadavg_at_end\": \"%s\",\n  \"vmhwm_kb_end\": %ld,\n  \"perf_multiplexed_any\": %s\n}\n",
        json_escape(load_end).c_str(), proc_status_kb("VmHWM"), perf.multiplexed ? "true" : "false");
    std::fclose(f);
    if (std::rename(tmp_path.c_str(), out_path.c_str()) != 0) fail("rename failed");
    std::printf("[written] %s (%d scenarios, loadavg %s -> %s)\n", out_path.c_str(), ran, load_start.c_str(), load_end.c_str());
    return 0;
}
