// QOI Next round-6 encoder-bench (C++14, WSL x86-64, encode-only).
// Same-process, same-round, interleaved comparison of:
//   * dict-tiers "none" encoder ({2,4} and {2,4,5}; NV12/I420 only)
//   * lean-hot encoder ({2,4} and {2,4,5}; RGB24/I420/NV12)
//   * LZ4 Frame level 0 reference (same code path/prefs as lean-tiers /
//     lean-hot lean_bench.cpp)
//   * optional memcpy context control
//
// Every timed sample is byte-verified: candidate output must equal the stream
// produced by the untimed pre-encode (and the decoded roundtrip must equal the
// raw frame); LZ4 Frame output is decompressed and compared with the raw
// input.  Pre-encode additionally checks that the dict-tiers none payload is
// identical to the lean-hot payload for both policies and that headers differ
// only in the flags field (documented in the emitted JSON).
//
// Encoder flags (experimental, recorded):
//   dict-tiers none  {2,4} = 4 (0x4), {2,4,5} = 1028 (0x404)
//   lean-hot         {2,4} = 23556 (0x5C04), {2,4,5} = 56324 (0xDC04)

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

#include "qn_lean_decode.hpp"
#include "qn_lean_encode.hpp"
#include "qn_dt_decode.hpp"
#include "qn_dt_encode.hpp"
#include "qoypp_bench_image.hpp"
#include "lz4.h"
#include "lz4frame.h"

namespace qn = qnlean;
namespace qnd = qndt;

#ifndef QNE_BUILD_FLAGS
#define QNE_BUILD_FLAGS "unspecified"
#endif

namespace {

const char* const kPolicyName[2] = {"2_4", "2_4_5"};
const int kLeanPolicy[2] = {qn::POLICY_2_4, qn::POLICY_2_4_5};
const int kDtPolicy[2] = {qnd::POLICY_2_4, qnd::POLICY_2_4_5};

void fail(const std::string& msg) {
    std::fprintf(stderr, "encoder_bench: %s\n", msg.c_str());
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
uint32_t rd32le(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
void wr32le(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu); p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

bool g_allowed_ready = false;
cpu_set_t g_allowed;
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

std::vector<uint8_t> read_bin_file(const std::string& path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) fail("cannot open " + path);
    in.seekg(0, std::ios::end);
    const std::streamoff n = in.tellg();
    in.seekg(0, std::ios::beg);
    if (n < 0) fail("cannot size " + path);
    std::vector<uint8_t> v((size_t)n);
    if (n > 0) in.read(reinterpret_cast<char*>(v.data()), (std::streamsize)n);
    if (!in) fail("read failed " + path);
    return v;
}

// ---------------------------------------------------------------------------
// Tag statistics (lean stream scanner mirrors lean_bench; dict-tiers comes
// from qndt::EncStats of the untimed pre-encode).
// ---------------------------------------------------------------------------
struct TagStats {
    uint64_t full = 0, run = 0, t2 = 0, t3 = 0, t4 = 0, t5 = 0, t6 = 0, raw = 0;
    uint64_t tail_blocks = 0, tail_samples = 0;
};

void scan_block(const uint8_t*& p, const uint8_t* end, uint32_t len, TagStats& st) {
    if (len < 16u) {
        if ((size_t)(end - p) < len) fail("tag scan: truncated tail");
        p += len; st.tail_blocks++; st.tail_samples += len; return;
    }
    if (p >= end) fail("tag scan: truncated tag");
    const uint8_t tag = *p++;
    st.full++;
    if (tag == 0x00u) { st.run++; return; }
    if (tag == 0x01u) { st.t2++; if (end - p < 4) fail("tag scan: t2"); p += 4; return; }
    if (tag == 0x02u) { st.t4++; if (end - p < 8) fail("tag scan: t4"); p += 8; return; }
    if (tag == 0x03u) { st.raw++; if (end - p < 16) fail("tag scan: raw"); p += 16; return; }
    if (tag == 0x06u) { st.t3++; if (end - p < 6) fail("tag scan: t3"); p += 6; return; }
    if (tag == 0x07u) { st.t5++; if (end - p < 10) fail("tag scan: t5"); p += 10; return; }
    if (tag == 0x08u) { st.t6++; if (end - p < 12) fail("tag scan: t6"); p += 12; return; }
    fail("tag scan: invalid tag " + std::to_string((int)tag));
}

TagStats scan_lean_stream(const std::vector<uint8_t>& s, int layout, uint32_t W, uint32_t H, const std::string& where) {
    TagStats st;
    if (s.size() < 32u) fail("tag scan: short stream " + where);
    const uint8_t* p = s.data() + 32u;
    const uint8_t* end = s.data() + s.size();
    if (layout == qn::LAYOUT_RGB24) {
        const uint32_t full = W / 16u, rem = W % 16u;
        for (uint32_t y = 0; y < H; ++y) {
            for (uint32_t gx = 0; gx < full; ++gx) {
                scan_block(p, end, 16u, st); scan_block(p, end, 16u, st); scan_block(p, end, 16u, st);
            }
            if (rem != 0u) {
                scan_block(p, end, rem, st); scan_block(p, end, rem, st); scan_block(p, end, rem, st);
            }
        }
    } else {
        const uint32_t cw = (W + 1u) / 2u;
        const uint32_t gh = (H + 1u) / 2u;
        for (uint32_t gy = 0; gy < gh; ++gy) {
            const uint32_t y0 = gy * 2u;
            const bool lower = y0 + 1u < H;
            for (uint32_t x = 0; x < W; x += 32u) {
                const uint32_t l0 = std::min(16u, W - x);
                const uint32_t x1 = x + 16u;
                const uint32_t l1 = x1 < W ? std::min(16u, W - x1) : 0u;
                scan_block(p, end, l0, st);
                if (l1) scan_block(p, end, l1, st);
                if (lower) { scan_block(p, end, l0, st); if (l1) scan_block(p, end, l1, st); }
                const uint32_t cx = x / 2u;
                if (cx < cw) {
                    const uint32_t lc = std::min(16u, cw - cx);
                    scan_block(p, end, lc, st);
                    scan_block(p, end, lc, st);
                }
            }
        }
    }
    if (p != end) fail("tag scan: trailing bytes for " + where);
    const uint64_t total = rd32le(s.data() + 24);
    const uint64_t expect = qn::expected_full_tags(layout, W, H);
    if (total != st.full) fail("tag scan: total_tags mismatch for " + where);
    if (expect != st.full) fail("tag scan: geometry full-tag mismatch for " + where);
    return st;
}

TagStats tags_from_dt(const qnd::EncStats& s) {
    TagStats t;
    t.full = s.full_blocks; t.run = s.run; t.t2 = s.diff2; t.t4 = s.diff4; t.t5 = s.diff5;
    t.raw = s.raw; t.tail_blocks = s.tail_blocks; t.tail_samples = s.tail_samples;
    return t;
}

// ---------------------------------------------------------------------------
// Scenarios
// ---------------------------------------------------------------------------
struct Scenario {
    std::string id, set, name, group, category;
    int layout = qn::LAYOUT_NV12;
    uint32_t w = 0, h = 0;
    std::vector<uint8_t> raw;
    uint64_t pixels() const { return (uint64_t)w * (uint64_t)h; }
    size_t input_bytes() const { return raw.size(); }
};

void add_generated(std::vector<std::unique_ptr<Scenario>>& out, uint32_t dim) {
    const char* names[4] = {"photo", "ui", "gradient", "noise"};
    const std::vector<qoypp_bench::image_spec> specs = qoypp_bench::image_specs();
    for (int ci = 0; ci < 4; ++ci) {
        const qoypp_bench::image_spec* spec = nullptr;
        for (size_t i = 0; i < specs.size(); ++i) if (specs[i].id == names[ci]) spec = &specs[i];
        if (!spec) fail("YUV generator spec not found");
        const qoypp_bench::planar_image p = qoypp_bench::generate_planar(*spec, dim, dim);
        for (int li = 0; li < 2; ++li) {
            const int layout = li == 0 ? qn::LAYOUT_NV12 : qn::LAYOUT_I420;
            const qoypp_bench::layout_image img = qoypp_bench::make_layout_image(
                p, layout == qn::LAYOUT_I420 ? qoypp_bench::layout_kind::yuv420p : qoypp_bench::layout_kind::nv12);
            std::unique_ptr<Scenario> s(new Scenario());
            s->set = "gen"; s->name = names[ci]; s->group = "generated"; s->category = names[ci];
            s->layout = layout; s->w = dim; s->h = dim;
            s->id = std::string("gen/") + names[ci] + "/" + qn::layout_name(layout);
            s->raw.insert(s->raw.end(), img.y.begin(), img.y.end());
            if (layout == qn::LAYOUT_I420) {
                s->raw.insert(s->raw.end(), img.u.begin(), img.u.end());
                s->raw.insert(s->raw.end(), img.v.begin(), img.v.end());
            } else {
                s->raw.insert(s->raw.end(), img.uv.begin(), img.uv.end());
            }
            out.push_back(std::move(s));
        }
    }
}

void load_real(std::vector<std::unique_ptr<Scenario>>& out, const std::string& dir) {
    const struct Real { const char* name; uint32_t w, h; } reals[3] = {
        {"win_img0", 3840, 2400}, {"win_img28", 3840, 2400}, {"win_img50", 280, 175}
    };
    for (int ri = 0; ri < 3; ++ri) {
        for (int li = 0; li < 2; ++li) {
            const int layout = li == 0 ? qn::LAYOUT_NV12 : qn::LAYOUT_I420;
            const std::string path = dir + "/" + reals[ri].name + "_" + qn::layout_name(layout) + ".raw";
            std::ifstream probe(path.c_str(), std::ios::binary);
            if (!probe) continue;
            probe.close();
            std::vector<uint8_t> raw = read_bin_file(path);
            std::unique_ptr<Scenario> s(new Scenario());
            const size_t expect = (size_t)reals[ri].w * reals[ri].h + 2u * (size_t)((reals[ri].w + 1u) / 2u) * ((reals[ri].h + 1u) / 2u);
            if (raw.size() != expect) fail("real raw size mismatch: " + path);
            s->set = "real"; s->name = reals[ri].name; s->group = "real"; s->category = "real_window";
            s->layout = layout; s->w = reals[ri].w; s->h = reals[ri].h;
            s->id = std::string("real/") + reals[ri].name + "/" + qn::layout_name(layout);
            s->raw.swap(raw);
            out.push_back(std::move(s));
        }
    }
}

std::vector<std::string> split_tabs(const std::string& line) {
    std::vector<std::string> f;
    size_t pos = 0;
    while (pos <= line.size()) {
        size_t t = line.find('\t', pos);
        if (t == std::string::npos) t = line.size();
        f.push_back(line.substr(pos, t - pos));
        pos = t + 1;
    }
    return f;
}

void load_corpus(std::vector<std::unique_ptr<Scenario>>& out, const std::string& data_dir, const std::string& items_path) {
    std::ifstream in(items_path.c_str());
    if (!in) fail("cannot open items tsv: " + items_path);
    std::string line;
    bool header = true;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (header) { header = false; continue; }
        std::vector<std::string> f = split_tabs(line);
        if (f.size() < 5) fail("bad items.tsv line");
        const std::string name = f[0], group = f[1], category = f[2];
        const uint32_t w = (uint32_t)std::strtoul(f[3].c_str(), nullptr, 10);
        const uint32_t h = (uint32_t)std::strtoul(f[4].c_str(), nullptr, 10);
        for (int li = 0; li < 3; ++li) {
            const int layout = li == 0 ? qn::LAYOUT_RGB24 : (li == 1 ? qn::LAYOUT_I420 : qn::LAYOUT_NV12);
            const std::string path = data_dir + "/" + name + "/" + qn::layout_name(layout) + ".raw";
            std::vector<uint8_t> raw = read_bin_file(path);
            if (raw.size() != (size_t)qn::raw_bytes_for(layout, w, h)) fail("corpus raw size mismatch: " + path);
            std::unique_ptr<Scenario> s(new Scenario());
            s->set = "corpus"; s->name = name; s->group = group; s->category = category;
            s->layout = layout; s->w = w; s->h = h;
            s->id = std::string("corpus/") + name + "/" + qn::layout_name(layout);
            s->raw.swap(raw);
            out.push_back(std::move(s));
        }
    }
}

// ---------------------------------------------------------------------------
// Prepared streams, parity and checks
// ---------------------------------------------------------------------------
struct ParityInfo {
    std::string policy;
    uint32_t dt_flags = 0, lean_flags = 0;
    uint64_t dt_bytes = 0, lean_bytes = 0;
    uint32_t dt_total_tags = 0, lean_total_tags = 0;
    bool total_bytes_equal = false, payload_equal = false, header_except_flags_equal = false;
    uint64_t payload_diff_bytes = 0;
    long first_payload_diff = -1;
    uint64_t header_diff_count = 0;
    int header_diff_offsets[16] = {0};
    int header_diff_offsets_n = 0;
};

struct Check { std::string name; bool ok; };

struct Prepared {
    bool has_dt = false;
    std::vector<uint8_t> lean[2];
    std::vector<uint8_t> dtn[2];
    size_t lean_bytes[2] = {0, 0};
    size_t dt_bytes[2] = {0, 0};
    uint32_t lean_flags[2] = {0, 0};
    uint32_t dt_flags[2] = {0, 0};
    TagStats lean_tags[2];
    TagStats dt_tags[2];
    ParityInfo parity[2];
    bool parity_valid[2] = {false, false};
    std::vector<Check> checks;
    uint64_t checks_total = 0, checks_failed = 0;
};

void add_check(Prepared& pr, const std::string& name, bool ok) {
    pr.checks.push_back(Check{name, ok});
    pr.checks_total++;
    if (!ok) pr.checks_failed++;
}

bool check_dt_rt(const Scenario& sc, const std::vector<uint8_t>& s, int pi, int unpack) {
    std::vector<uint8_t> dec(sc.raw.size(), 0xCCu);
    int e = qnd::DEC_ERR_UNSUPPORTED;
    if (sc.layout == qn::LAYOUT_NV12)
        e = qnd::decode_nv12(s.data(), s.size(), dec.data(), dec.size(), sc.w, sc.h, unpack, qnd::DICT_NONE, kDtPolicy[pi]);
    else if (sc.layout == qn::LAYOUT_I420)
        e = qnd::decode_i420(s.data(), s.size(), dec.data(), dec.size(), sc.w, sc.h, unpack, qnd::DICT_NONE, kDtPolicy[pi]);
    return e == qnd::DEC_OK && dec == sc.raw;
}
bool check_lean_rt(const Scenario& sc, const std::vector<uint8_t>& s, int pi, int unpack) {
    std::vector<uint8_t> dec(sc.raw.size(), 0xCCu);
    const int e = qn::decode_frame(sc.layout, s.data(), s.size(), dec.data(), dec.size(), sc.w, sc.h, unpack, kLeanPolicy[pi]);
    return e == qn::DEC_OK && dec == sc.raw;
}
bool cross_lean_to_dt(const Scenario& sc, const std::vector<uint8_t>& lean, int pi) {
    if (lean.size() < 32 || sc.layout == qn::LAYOUT_RGB24) return false;
    std::vector<uint8_t> s = lean;
    wr32le(&s[16], qnd::dict_stream_flags(qnd::DICT_NONE, kDtPolicy[pi]));
    std::vector<uint8_t> dec(sc.raw.size(), 0xCCu);
    int e = qnd::DEC_ERR_UNSUPPORTED;
    if (sc.layout == qn::LAYOUT_NV12)
        e = qnd::decode_nv12(s.data(), s.size(), dec.data(), dec.size(), sc.w, sc.h, qnd::UNPACK_SIMD, qnd::DICT_NONE, kDtPolicy[pi]);
    else
        e = qnd::decode_i420(s.data(), s.size(), dec.data(), dec.size(), sc.w, sc.h, qnd::UNPACK_SIMD, qnd::DICT_NONE, kDtPolicy[pi]);
    return e == qnd::DEC_OK && dec == sc.raw;
}
bool cross_dt_to_lean(const Scenario& sc, const std::vector<uint8_t>& dt, int pi) {
    if (dt.size() < 32 || sc.layout == qn::LAYOUT_RGB24) return false;
    std::vector<uint8_t> s = dt;
    wr32le(&s[16], qn::stream_flags(qn::policy_mask(kLeanPolicy[pi])));
    std::vector<uint8_t> dec(sc.raw.size(), 0xCCu);
    const int e = qn::decode_frame(sc.layout, s.data(), s.size(), dec.data(), dec.size(), sc.w, sc.h, qn::UNPACK_SIMD, kLeanPolicy[pi]);
    return e == qn::DEC_OK && dec == sc.raw;
}

ParityInfo compare_streams(const std::vector<uint8_t>& dt, const std::vector<uint8_t>& lean, const std::string& policy) {
    ParityInfo p;
    p.policy = policy;
    p.dt_bytes = dt.size(); p.lean_bytes = lean.size();
    p.total_bytes_equal = dt.size() == lean.size();
    if (dt.size() >= 32) { p.dt_flags = rd32le(dt.data() + 16); p.dt_total_tags = rd32le(dt.data() + 24); }
    if (lean.size() >= 32) { p.lean_flags = rd32le(lean.data() + 16); p.lean_total_tags = rd32le(lean.data() + 24); }
    bool header_ok = dt.size() >= 32 && lean.size() >= 32;
    if (header_ok) {
        for (int i = 0; i < 32; ++i) {
            const bool flag_byte = (i >= 16 && i < 20);
            if (dt[i] == lean[i]) continue;
            if (p.header_diff_offsets_n < 16) p.header_diff_offsets[p.header_diff_offsets_n++] = i;
            p.header_diff_count++;
            if (!flag_byte) header_ok = false;
        }
    }
    p.header_except_flags_equal = header_ok;
    if (dt.size() >= 32 && lean.size() >= 32) {
        const size_t dn = dt.size() - 32, ln = lean.size() - 32;
        const size_t mn = std::min(dn, ln);
        uint64_t diffs = 0;
        long first = -1;
        for (size_t i = 0; i < mn; ++i) {
            if (dt[32 + i] != lean[32 + i]) { ++diffs; if (first < 0) first = (long)(32 + i); }
        }
        if (dn != ln) diffs += (dn > ln ? dn - ln : ln - dn);
        p.payload_diff_bytes = diffs;
        p.first_payload_diff = first;
        p.payload_equal = (dn == ln) && (diffs == 0);
    }
    return p;
}

void preencode_and_verify(Scenario& sc, Prepared& pr) {
    pr.has_dt = (sc.layout != qn::LAYOUT_RGB24);
    add_check(pr, "raw-size", sc.raw.size() == (size_t)qn::raw_bytes_for(sc.layout, sc.w, sc.h));
    for (int pi = 0; pi < 2; ++pi) {
        const size_t cap = qn::encode_bound(sc.layout, sc.w, sc.h);
        std::vector<uint8_t> out(cap, 0xA5u);
        size_t n = 0;
        const int e = qn::encode_frame(sc.layout, sc.raw.data(), sc.w, sc.h, out.data(), cap, &n, kLeanPolicy[pi]);
        if (e != qn::DEC_OK) fail("lean encode failed: " + sc.id + "/" + kPolicyName[pi]);
        out.resize(n);
        pr.lean_bytes[pi] = n;
        pr.lean_flags[pi] = n >= 32 ? rd32le(out.data() + 16) : 0;
        pr.lean[pi].swap(out);
        pr.lean_tags[pi] = scan_lean_stream(pr.lean[pi], sc.layout, sc.w, sc.h, sc.id + "/lean-" + kPolicyName[pi]);
        add_check(pr, std::string("lean-") + kPolicyName[pi] + "-roundtrip-simd", check_lean_rt(sc, pr.lean[pi], pi, qn::UNPACK_SIMD));
        add_check(pr, std::string("lean-") + kPolicyName[pi] + "-roundtrip-scalar", check_lean_rt(sc, pr.lean[pi], pi, qn::UNPACK_SCALAR));
    }
    if (pr.has_dt) {
        for (int pi = 0; pi < 2; ++pi) {
            const size_t cap = qnd::detail::enc_bound_420(sc.w, sc.h);
            std::vector<uint8_t> out(cap, 0x5Au);
            size_t n = 0;
            qnd::EncStats st;
            int e = qnd::DEC_ERR_UNSUPPORTED;
            if (sc.layout == qn::LAYOUT_NV12)
                e = qnd::encode_nv12(sc.raw.data(), sc.w, sc.h, out.data(), cap, &n, qnd::DICT_NONE, qnd::FIFO_LINEAR, &st, true, kDtPolicy[pi]);
            else
                e = qnd::encode_i420(sc.raw.data(), sc.w, sc.h, out.data(), cap, &n, qnd::DICT_NONE, qnd::FIFO_LINEAR, &st, true, kDtPolicy[pi]);
            if (e != qnd::DEC_OK) fail("dict-tiers encode failed: " + sc.id + "/" + kPolicyName[pi]);
            out.resize(n);
            pr.dt_bytes[pi] = n;
            pr.dt_flags[pi] = n >= 32 ? rd32le(out.data() + 16) : 0;
            pr.dtn[pi].swap(out);
            pr.dt_tags[pi] = tags_from_dt(st);
            add_check(pr, std::string("dt-none-") + kPolicyName[pi] + "-roundtrip-simd", check_dt_rt(sc, pr.dtn[pi], pi, qnd::UNPACK_SIMD));
            add_check(pr, std::string("dt-none-") + kPolicyName[pi] + "-roundtrip-scalar", check_dt_rt(sc, pr.dtn[pi], pi, qnd::UNPACK_SCALAR));
            pr.parity[pi] = compare_streams(pr.dtn[pi], pr.lean[pi], kPolicyName[pi]);
            pr.parity_valid[pi] = true;
            add_check(pr, std::string("payload-equal-") + kPolicyName[pi], pr.parity[pi].payload_equal);
            add_check(pr, std::string("header-equal-except-flags-") + kPolicyName[pi], pr.parity[pi].header_except_flags_equal);
            add_check(pr, std::string("total-bytes-equal-") + kPolicyName[pi], pr.parity[pi].total_bytes_equal);
            add_check(pr, std::string("cross-lean-to-dt-flags-") + kPolicyName[pi], cross_lean_to_dt(sc, pr.lean[pi], pi));
            add_check(pr, std::string("cross-dt-to-lean-flags-") + kPolicyName[pi], cross_dt_to_lean(sc, pr.dtn[pi], pi));
        }
    }
}

// ---------------------------------------------------------------------------
// Ops and measurement
// ---------------------------------------------------------------------------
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

enum OpKind { OP_DT_NONE = 0, OP_LEAN = 1, OP_LZ4 = 2, OP_MEMCPY = 3 };

struct Op {
    std::string name, encoder, policy, group;
    int kind = OP_DT_NONE;
    int qpolicy = 0;
    const Scenario* sc = nullptr;
    std::vector<uint8_t> out_buf;
    std::vector<uint8_t> expect;
    std::vector<uint8_t> dec_buf;   // LZ4 verify only
    size_t out_size = 0;
    LZ4F_preferences_t prefs;
    LZ4F_cctx* cctx = nullptr;
    LZ4F_dctx* dctx = nullptr;
    std::vector<uint8_t> comp;
    size_t comp_size = 0;
    uint64_t encoded_bytes = 0;
    uint64_t ref_bytes = 0;
    long aux_bytes = 0;
    long state_bytes = 0;
    std::vector<Sample> samples;
    ~Op() {
        if (dctx) LZ4F_freeDecompressionContext(dctx);
        if (cctx) LZ4F_freeCompressionContext(cctx);
    }
    bool lz4_decode_once() {
        size_t src_pos = 0, dst_pos = 0;
        size_t ret = 1;
        while (ret != 0) {
            size_t consumed = comp_size - src_pos;
            size_t produced = dec_buf.size() - dst_pos;
            ret = LZ4F_decompress(dctx, dec_buf.data() + dst_pos, &produced, comp.data() + src_pos, &consumed, nullptr);
            if (LZ4F_isError(ret)) return false;
            src_pos += consumed;
            dst_pos += produced;
            if (ret != 0 && consumed == 0 && produced == 0) return false;
            if (ret != 0 && src_pos >= comp_size) return false;
        }
        return dst_pos == sc->raw.size() && std::memcmp(dec_buf.data(), sc->raw.data(), sc->raw.size()) == 0;
    }
    bool encode_once() {
        switch (kind) {
        case OP_DT_NONE: {
            int e = qnd::DEC_ERR_UNSUPPORTED;
            if (sc->layout == qn::LAYOUT_NV12)
                e = qnd::encode_nv12(sc->raw.data(), sc->w, sc->h, out_buf.data(), out_buf.size(), &out_size, qnd::DICT_NONE, qnd::FIFO_LINEAR, nullptr, true, qpolicy);
            else if (sc->layout == qn::LAYOUT_I420)
                e = qnd::encode_i420(sc->raw.data(), sc->w, sc->h, out_buf.data(), out_buf.size(), &out_size, qnd::DICT_NONE, qnd::FIFO_LINEAR, nullptr, true, qpolicy);
            if (e != qnd::DEC_OK) return false;
            encoded_bytes = out_size;
            return true;
        }
        case OP_LEAN: {
            size_t n = 0;
            const int e = qn::encode_frame(sc->layout, sc->raw.data(), sc->w, sc->h, out_buf.data(), out_buf.size(), &n, qpolicy);
            if (e != qn::DEC_OK) return false;
            out_size = n; encoded_bytes = n;
            return true;
        }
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
        case OP_MEMCPY:
        default:
            std::memcpy(out_buf.data(), sc->raw.data(), sc->raw.size());
            out_size = sc->raw.size();
            return true;
        }
    }
    bool verify_encode() {
        if (kind == OP_LZ4) return comp_size == ref_bytes && lz4_decode_once();
        if (kind == OP_MEMCPY) return out_size == sc->raw.size() && std::memcmp(out_buf.data(), sc->raw.data(), out_size) == 0;
        return out_size == expect.size() && std::memcmp(out_buf.data(), expect.data(), out_size) == 0;
    }
};

std::vector<std::unique_ptr<Op>> build_ops(Scenario& sc, Prepared& pr, bool with_memcpy) {
    std::vector<std::unique_ptr<Op>> ops;
    for (int pass = 0; pass < 2; ++pass) {
        const int pi = pass == 0 ? 1 : 0; // {2,4,5} first, then {2,4}
        if (pr.has_dt) {
            std::unique_ptr<Op> op(new Op());
            op->kind = OP_DT_NONE; op->name = std::string("dt-none-") + kPolicyName[pi];
            op->encoder = "dict-tiers-none"; op->policy = kPolicyName[pi]; op->group = "candidate";
            op->qpolicy = kDtPolicy[pi]; op->sc = &sc;
            op->expect = std::move(pr.dtn[pi]);
            op->out_buf.assign(qnd::detail::enc_bound_420(sc.w, sc.h), 0);
            op->encoded_bytes = pr.dt_bytes[pi];
            ops.push_back(std::move(op));
        }
        {
            std::unique_ptr<Op> op(new Op());
            op->kind = OP_LEAN; op->name = std::string("leanthot-") + kPolicyName[pi];
            op->encoder = "lean-hot"; op->policy = kPolicyName[pi]; op->group = "candidate";
            op->qpolicy = kLeanPolicy[pi]; op->sc = &sc;
            op->expect = std::move(pr.lean[pi]);
            op->out_buf.assign(qn::encode_bound(sc.layout, sc.w, sc.h), 0);
            op->encoded_bytes = pr.lean_bytes[pi];
            ops.push_back(std::move(op));
        }
    }
    {
        std::unique_ptr<Op> op(new Op());
        op->kind = OP_LZ4; op->name = "lz4-frame-l0"; op->encoder = "lz4-frame"; op->policy = "-"; op->group = "control";
        op->sc = &sc;
        std::memset(&op->prefs, 0, sizeof op->prefs);
        op->prefs.frameInfo.blockSizeID = LZ4F_max64KB;
        op->prefs.frameInfo.blockMode = LZ4F_blockLinked;
        op->prefs.frameInfo.contentChecksumFlag = LZ4F_noContentChecksum;
        op->prefs.compressionLevel = 0;
        op->prefs.autoFlush = 0;
        const size_t bound = LZ4F_compressFrameBound(sc.raw.size(), &op->prefs);
        if (LZ4F_isError(bound)) fail("LZ4F_compressFrameBound failed for " + sc.id);
        op->comp.assign(bound, 0);
        if (LZ4F_isError(LZ4F_createCompressionContext(&op->cctx, LZ4F_VERSION))) fail("LZ4F create cctx");
        if (LZ4F_isError(LZ4F_createDecompressionContext(&op->dctx, LZ4F_VERSION))) fail("LZ4F create dctx");
        op->dec_buf.assign(sc.raw.size(), 0);
        op->aux_bytes = (long)op->comp.size();
        const bool enc_ok = op->encode_once();
        if (enc_ok) op->ref_bytes = op->encoded_bytes;
        const bool ok = enc_ok && op->verify_encode();
        add_check(pr, "lz4-frame-roundtrip", ok);
        if (!ok) fail("LZ4 self-check failed for " + sc.id);
        ops.push_back(std::move(op));
    }
    if (with_memcpy) {
        std::unique_ptr<Op> op(new Op());
        op->kind = OP_MEMCPY; op->name = "memcpy"; op->encoder = "memcpy"; op->policy = "-"; op->group = "control";
        op->sc = &sc;
        op->out_buf.assign(sc.raw.size(), 0);
        op->encoded_bytes = sc.raw.size();
        ops.push_back(std::move(op));
    }
    return ops;
}

void run_sample(Op& op, PerfCounters& perf, Sample& sm) {
    long long c[PerfCounters::NC];
    perf.start();
    const double t0 = now_raw_ns();
    const uint64_t c0 = rdtscp_now();
    const bool ok = op.encode_once();
    const uint64_t c1 = rdtscp_now();
    const double t1 = now_raw_ns();
    perf.stop(c);
    if (!ok) fail("encode failed for " + op.name + " sc=" + op.sc->id);
    if (!op.verify_encode()) fail("verification failed after encode for " + op.name + " sc=" + op.sc->id);
    sm.ns = t1 - t0;
    sm.tsc = c1 - c0;
    sm.cycles = c[0]; sm.instr = c[1]; sm.branches = c[2]; sm.misses = c[3];
}

void measure_ops(std::vector<std::unique_ptr<Op>>& ops, int samples, int warmup, PerfCounters& perf) {
    if (ops.empty()) return;
    for (int w = 0; w < warmup; ++w) {
        for (size_t i = 0; i < ops.size(); ++i) {
            Op& op = *ops[i];
            if (!(op.encode_once() && op.verify_encode())) fail("warmup failed for " + op.name);
        }
    }
    const size_t n = ops.size();
    for (int s = 0; s < samples; ++s) {
        for (size_t k = 0; k < n; ++k) {
            const size_t i = ((size_t)s + k) % n;
            Sample sm;
            run_sample(*ops[i], perf, sm);
            ops[i]->samples.push_back(sm);
        }
    }
}

// ---------------------------------------------------------------------------
// JSON emission
// ---------------------------------------------------------------------------
void emit_summary(FILE* f, const DirSummary& s, const std::vector<Sample>& v) {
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
    std::fprintf(f, "], \"samples_branches\": [");
    for (size_t i = 0; i < v.size(); ++i) std::fprintf(f, "%s%lld", i ? ", " : "", v[i].branches);
    std::fprintf(f, "], \"samples_branch_misses\": [");
    for (size_t i = 0; i < v.size(); ++i) std::fprintf(f, "%s%lld", i ? ", " : "", v[i].misses);
    std::fprintf(f, "]}");
}

void emit_tags(FILE* f, const TagStats& t) {
    std::fprintf(f, "{\"full_blocks\": %llu, \"run\": %llu, \"t2\": %llu, \"t4\": %llu, \"t5\": %llu, \"raw\": %llu, \"tail_blocks\": %llu, \"tail_samples\": %llu}",
        (unsigned long long)t.full, (unsigned long long)t.run, (unsigned long long)t.t2,
        (unsigned long long)t.t4, (unsigned long long)t.t5, (unsigned long long)t.raw,
        (unsigned long long)t.tail_blocks, (unsigned long long)t.tail_samples);
}

void emit_parity(FILE* f, const Prepared& pr, const Scenario& sc) {
    std::fprintf(f, "    \"parity\": [");
    bool first = true;
    for (int pi = 1; pi >= 0; --pi) {
        if (!pr.parity_valid[pi]) continue;
        const ParityInfo& p = pr.parity[pi];
        if (!first) std::fprintf(f, ", ");
        first = false;
        std::fprintf(f, "{\"policy\": \"%s\", \"dt_flags\": %u, \"lean_flags\": %u, \"dt_bytes\": %llu, \"lean_bytes\": %llu, \"dt_total_tags\": %u, \"lean_total_tags\": %u, \"total_bytes_equal\": %s, \"payload_equal\": %s, \"payload_diff_bytes\": %llu, \"first_payload_diff\": %ld, \"header_except_flags_equal\": %s, \"header_diff_count\": %llu, \"header_diff_offsets\": [",
            p.policy.c_str(), p.dt_flags, p.lean_flags, (unsigned long long)p.dt_bytes, (unsigned long long)p.lean_bytes,
            p.dt_total_tags, p.lean_total_tags, p.total_bytes_equal ? "true" : "false", p.payload_equal ? "true" : "false",
            (unsigned long long)p.payload_diff_bytes, p.first_payload_diff,
            p.header_except_flags_equal ? "true" : "false", (unsigned long long)p.header_diff_count);
        for (int j = 0; j < p.header_diff_offsets_n; ++j) std::fprintf(f, "%s%d", j ? ", " : "", p.header_diff_offsets[j]);
        std::fprintf(f, "]}");
    }
    std::fprintf(f, "],\n");
    (void)sc;
}

void emit_streams(FILE* f, const Prepared& pr) {
    std::fprintf(f, "    \"streams\": [");
    bool first = true;
    for (int pi = 1; pi >= 0; --pi) {
        if (pr.has_dt) {
            if (!first) std::fprintf(f, ", ");
            first = false;
            std::fprintf(f, "{\"encoder\": \"dict-tiers-none\", \"policy\": \"%s\", \"flags\": %u, \"stream_bytes\": %zu, \"payload_bytes\": %zu, \"tags\": ",
                kPolicyName[pi], pr.dt_flags[pi], pr.dt_bytes[pi], pr.dt_bytes[pi] - 32u);
            emit_tags(f, pr.dt_tags[pi]);
            std::fprintf(f, "}");
        }
        if (!first) std::fprintf(f, ", ");
        first = false;
        std::fprintf(f, "{\"encoder\": \"lean-hot\", \"policy\": \"%s\", \"flags\": %u, \"stream_bytes\": %zu, \"payload_bytes\": %zu, \"tags\": ",
            kPolicyName[pi], pr.lean_flags[pi], pr.lean_bytes[pi], pr.lean_bytes[pi] - 32u);
        emit_tags(f, pr.lean_tags[pi]);
        std::fprintf(f, "}");
    }
    std::fprintf(f, "],\n");
}

void emit_scenario(FILE* f, Scenario& sc, const Prepared& pr, std::vector<std::unique_ptr<Op>>& ops,
                   const std::string& la_before, const std::string& la_after) {
    std::fprintf(f, "  {\n    \"id\": \"%s\", \"set\": \"%s\", \"name\": \"%s\", \"group\": \"%s\", \"category\": \"%s\", \"layout\": \"%s\", \"width\": %u, \"height\": %u, \"pixels\": %llu, \"input_bytes\": %zu,\n",
        json_escape(sc.id).c_str(), json_escape(sc.set).c_str(), json_escape(sc.name).c_str(), json_escape(sc.group).c_str(),
        json_escape(sc.category).c_str(), qn::layout_name(sc.layout), sc.w, sc.h,
        (unsigned long long)sc.pixels(), sc.input_bytes());
    std::fprintf(f, "    \"loadavg_before\": \"%s\", \"loadavg_after\": \"%s\",\n",
        json_escape(la_before).c_str(), json_escape(la_after).c_str());
    emit_parity(f, pr, sc);
    emit_streams(f, pr);
    std::fprintf(f, "    \"ops\": [\n");
    for (size_t i = 0; i < ops.size(); ++i) {
        Op& op = *ops[i];
        const DirSummary es = summarize(op.samples, sc.pixels(), sc.input_bytes(), op.encoded_bytes);
        std::fprintf(f, "      {\"name\": \"%s\", \"encoder\": \"%s\", \"policy\": \"%s\", \"group\": \"%s\", \"encoded_bytes\": %llu, \"bpp\": %.6f, \"input_bytes\": %zu, \"pixels\": %llu, \"aux_bytes\": %ld, \"state_bytes\": %ld, \"encode\": ",
            json_escape(op.name).c_str(), json_escape(op.encoder).c_str(), json_escape(op.policy).c_str(), json_escape(op.group).c_str(),
            (unsigned long long)op.encoded_bytes, 8.0 * (double)op.encoded_bytes / (double)sc.pixels(),
            sc.input_bytes(), (unsigned long long)sc.pixels(), op.aux_bytes, op.state_bytes);
        if (es.valid) emit_summary(f, es, op.samples); else std::fprintf(f, "null");
        std::fprintf(f, "}%s\n", i + 1 < ops.size() ? "," : "");
    }
    std::fprintf(f, "    ]\n  }");
}

void emit_checks(FILE* f, const Prepared& pr, const char* indent) {
    std::fprintf(f, "%s\"checks_total\": %llu, \"checks_failed\": %llu, \"checks\": [", indent,
        (unsigned long long)pr.checks_total, (unsigned long long)pr.checks_failed);
    for (size_t i = 0; i < pr.checks.size(); ++i) {
        std::fprintf(f, "%s{\"name\": \"%s\", \"ok\": %s}", i ? ", " : "",
            json_escape(pr.checks[i].name).c_str(), pr.checks[i].ok ? "true" : "false");
    }
    std::fprintf(f, "]");
}

bool selected(const Scenario& s, const std::string& set_filter, const std::string& filters) {
    if (set_filter == "gen" || set_filter == "real" || set_filter == "corpus") {
        if (s.set != set_filter) return false;
    } else if (set_filter == "fixed") {
        if (!(s.set == "gen" || s.set == "real")) return false;
    } else if (set_filter != "all") {
        fail("unknown --set value: " + set_filter);
    }
    if (filters.empty() || filters == "all") return true;
    size_t pos = 0;
    while (pos <= filters.size()) {
        size_t comma = filters.find(',', pos);
        if (comma == std::string::npos) comma = filters.size();
        const std::string t = trim_copy(filters.substr(pos, comma - pos));
        if (!t.empty() && s.id.find(t) != std::string::npos) return true;
        pos = comma + 1;
    }
    return false;
}

} // namespace

int main(int argc, char** argv) {
    int samples = 25, warmup = 3, cpu = 3, round = 1;
    uint32_t dim = 1024;
    std::string out_path, mode = "bench";
    std::string set_filter = "all", filters = "";
    std::string real_dir = "bin/qoi-next-research/data/real";
    std::string corpus_dir = "bin/qoi-next-research/data/round3";
    std::string items_path = "bin/qoi-next-research/build-encoder-bench/items.tsv";
    bool with_memcpy = true;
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
        else if (a == "--round") round = std::atoi(need().c_str());
        else if (a == "--mode") mode = need();
        else if (a == "--set") set_filter = need();
        else if (a == "--filter") filters = need();
        else if (a == "--real-dir") real_dir = need();
        else if (a == "--corpus-dir") corpus_dir = need();
        else if (a == "--items") items_path = need();
        else if (a == "--no-memcpy") with_memcpy = false;
        else fail("unknown argument: " + a);
    }
    if (out_path.empty()) fail("--out is required");
    if (samples < 1 || warmup < 0 || dim < 1) fail("bad sample/warmup/dim");
    if (mode != "bench" && mode != "check") fail("--mode must be bench or check");

    pin_cpu(cpu);
    const int pinned_cpu = sched_getcpu();
    const std::string start_utc = utc_now();
    const std::string load_start = loadavg_string();
    const long hwm_start = proc_status_kb("VmHWM");

    std::vector<std::unique_ptr<Scenario>> all;
    if (set_filter == "all" || set_filter == "fixed" || set_filter == "gen") add_generated(all, dim);
    if (set_filter == "all" || set_filter == "fixed" || set_filter == "real") load_real(all, real_dir);
    if (set_filter == "all" || set_filter == "corpus") load_corpus(all, corpus_dir, items_path);

    std::vector<Scenario*> todo;
    for (size_t i = 0; i < all.size(); ++i) if (selected(*all[i], set_filter, filters)) todo.push_back(all[i].get());
    if (todo.empty()) fail("no scenarios selected");

    PerfCounters perf;
    if (mode == "bench") perf.open();
    const bool perf_ok = perf.fd[0] >= 0;

    const std::string tmp_path = out_path + ".tmp";
    FILE* f = std::fopen(tmp_path.c_str(), "wb");
    if (!f) fail("cannot write " + tmp_path);

    uint64_t checks_total = 0, checks_failed = 0;
    uint64_t pairs = 0, pairs_equal = 0, pairs_bytes_equal = 0, pairs_header_ok = 0;
    uint64_t fixed_pairs = 0, fixed_equal = 0, corpus_pairs = 0, corpus_equal = 0;
    int ran = 0;

    if (mode == "check") {
        std::fprintf(f, "{\n  \"schema\": \"qoi-next-encoder-bench-check-v1\",\n  \"generated_utc\": \"%s\",\n", start_utc.c_str());
        std::fprintf(f, "  \"cpu_pinned\": %d, \"sched_getcpu_start\": %d, \"loadavg_at_start\": \"%s\",\n",
            cpu, pinned_cpu, json_escape(load_start).c_str());
        std::fprintf(f, "  \"compiler\": \"%s\", \"build_flags\": \"%s\", \"lz4_runtime\": \"%s\", \"lz4_header\": \"%s\",\n",
            json_escape(compiler_string()).c_str(), json_escape(QNE_BUILD_FLAGS).c_str(),
            json_escape(LZ4_versionString()).c_str(), LZ4_VERSION_STRING);
        std::fprintf(f, "  \"notes\": \"check mode verifies encode outputs (roundtrip with decoded frames, payload parity dict-tiers none vs lean-hot, header flags-only difference, cross-decode after flags rewrite, LZ4 Frame roundtrip)\",\n");
        std::fprintf(f, "  \"scenarios\": [\n");
        bool first = true;
        for (size_t si = 0; si < todo.size(); ++si) {
            Scenario& sc = *todo[si];
            Prepared pr;
            preencode_and_verify(sc, pr);
            std::vector<std::unique_ptr<Op>> ops = build_ops(sc, pr, false);
            if (!first) std::fprintf(f, ",\n");
            first = false;
            std::fprintf(f, "  {\"id\": \"%s\", \"set\": \"%s\", \"name\": \"%s\", \"group\": \"%s\", \"category\": \"%s\", \"layout\": \"%s\", \"width\": %u, \"height\": %u, \"pixels\": %llu, \"input_bytes\": %zu,\n",
                json_escape(sc.id).c_str(), json_escape(sc.set).c_str(), json_escape(sc.name).c_str(),
                json_escape(sc.group).c_str(), json_escape(sc.category).c_str(), qn::layout_name(sc.layout),
                sc.w, sc.h, (unsigned long long)sc.pixels(), sc.input_bytes());
            emit_parity(f, pr, sc);
            emit_streams(f, pr);
            std::fprintf(f, "    ");
            emit_checks(f, pr, "");
            std::fprintf(f, "\n  }");
            checks_total += pr.checks_total; checks_failed += pr.checks_failed;
            for (int pi = 0; pi < 2; ++pi) {
                if (!pr.parity_valid[pi]) continue;
                pairs++;
                if (pr.parity[pi].payload_equal) pairs_equal++;
                if (pr.parity[pi].total_bytes_equal) pairs_bytes_equal++;
                if (pr.parity[pi].header_except_flags_equal) pairs_header_ok++;
                if (sc.set == "corpus") { corpus_pairs++; if (pr.parity[pi].payload_equal) corpus_equal++; }
                else { fixed_pairs++; if (pr.parity[pi].payload_equal) fixed_equal++; }
            }
            ran++;
            std::printf("[check] %-52s ok=%llu fail=%llu\n", sc.id.c_str(),
                (unsigned long long)pr.checks_total, (unsigned long long)pr.checks_failed);
            std::fflush(stdout);
        }
        std::fprintf(f, "\n  ],\n  \"totals\": {\"scenarios\": %d, \"checks_total\": %llu, \"checks_failed\": %llu, \"parity_pairs\": %llu, \"payload_equal_pairs\": %llu, \"total_bytes_equal_pairs\": %llu, \"header_except_flags_equal_pairs\": %llu, \"fixed_parity_pairs\": %llu, \"fixed_payload_equal_pairs\": %llu, \"corpus_parity_pairs\": %llu, \"corpus_payload_equal_pairs\": %llu},\n",
            ran, (unsigned long long)checks_total, (unsigned long long)checks_failed,
            (unsigned long long)pairs, (unsigned long long)pairs_equal, (unsigned long long)pairs_bytes_equal, (unsigned long long)pairs_header_ok,
            (unsigned long long)fixed_pairs, (unsigned long long)fixed_equal, (unsigned long long)corpus_pairs, (unsigned long long)corpus_equal);
        std::fprintf(f, "  \"loadavg_at_end\": \"%s\"\n}\n", json_escape(loadavg_string()).c_str());
    } else {
        const double tsc_ghz = calibrate_tsc_ghz();
        std::printf("[env] cpu=%d tsc=%.4f GHz gcc=%s loadavg=%s\n", pinned_cpu, tsc_ghz, compiler_string().c_str(), load_start.c_str());
        std::fflush(stdout);
        std::fprintf(f, "{\n  \"schema\": \"qoi-next-encoder-bench-v1\",\n  \"round\": %d,\n  \"generated_utc\": \"%s\",\n", round, start_utc.c_str());
        std::fprintf(f, "  \"host\": {\"cpu_model\": \"%s\", \"nproc\": %ld, \"kernel\": \"%s\"},\n",
            json_escape(cpu_model()).c_str(), sysconf(_SC_NPROCESSORS_ONLN),
            json_escape(trim_copy(read_small_file("/proc/sys/kernel/osrelease"))).c_str());
        std::fprintf(f, "  \"compiler\": \"%s\", \"build_flags\": \"%s\",\n", json_escape(compiler_string()).c_str(), json_escape(QNE_BUILD_FLAGS).c_str());
        std::fprintf(f, "  \"tsc_ghz\": %.5f, \"cpu_pinned\": %d, \"sched_getcpu_start\": %d,\n", tsc_ghz, cpu, pinned_cpu);
        std::fprintf(f, "  \"samples\": %d, \"warmup\": %d, \"with_memcpy\": %s, \"set_filter\": \"%s\", \"filters\": \"%s\",\n",
            samples, warmup, with_memcpy ? "true" : "false", json_escape(set_filter).c_str(), json_escape(filters).c_str());
        std::fprintf(f, "  \"perf_counters\": \"perf_event_open per-thread: cycles, instructions, branch-instructions, branch-misses; exclude_kernel=1 exclude_hv=1; -1 means unavailable\",\n");
        std::fprintf(f, "  \"perf_available\": %s, \"perf_multiplexed\": %s,\n", perf_ok ? "true" : "false", perf.multiplexed ? "true" : "false");
        std::fprintf(f, "  \"lz4_runtime\": \"%s\", \"lz4_header\": \"%s\",\n", json_escape(LZ4_versionString()).c_str(), LZ4_VERSION_STRING);
        std::fprintf(f, "  \"lz4_prefs\": {\"frameInfo.blockSizeID\": \"max64KB\", \"frameInfo.blockMode\": \"blockLinked\", \"frameInfo.contentChecksumFlag\": \"noContentChecksum\", \"compressionLevel\": 0, \"autoFlush\": 0},\n");
        std::fprintf(f, "  \"loadavg_at_start\": \"%s\",\n", json_escape(load_start).c_str());
        std::fprintf(f, "  \"metric_notes\": \"encode-only; per-op median/p95 over samples; instr_per_input_byte = median(hw instructions)/raw input bytes; bpp = 8*stream bytes/pixels incl. 32-byte header; every timed sample is byte-verified (candidate == pre-encoded stream; LZ4 decode == raw); candidate ops rotate order per sample ((sample+index)%%ops); pass criterion (per input, per round, computed in summarize.py): median_ns < LZ4 median_ns AND instr_per_input_byte < LZ4 instr_per_input_byte AND encoded_bytes < LZ4 encoded_bytes\",\n");
        std::fprintf(f, "  \"vmhwm_kb_start\": %ld,\n", hwm_start);
        std::fprintf(f, "  \"scenarios\": [\n");
        bool first = true;
        for (size_t si = 0; si < todo.size(); ++si) {
            Scenario& sc = *todo[si];
            Prepared pr;
            preencode_and_verify(sc, pr);
            if (pr.checks_failed != 0) fail("pre-encode checks failed for " + sc.id);
            std::vector<std::unique_ptr<Op>> ops = build_ops(sc, pr, with_memcpy);
            if (pr.checks_failed != 0) fail("pre-encode checks failed for " + sc.id);
            const std::string la0 = loadavg_string();
            measure_ops(ops, samples, warmup, perf);
            const std::string la1 = loadavg_string();
            if (!first) std::fprintf(f, ",\n");
            first = false;
            emit_scenario(f, sc, pr, ops, la0, la1);
            checks_total += pr.checks_total; checks_failed += pr.checks_failed;
            for (int pi = 0; pi < 2; ++pi) {
                if (!pr.parity_valid[pi]) continue;
                pairs++;
                if (pr.parity[pi].payload_equal) pairs_equal++;
                if (pr.parity[pi].total_bytes_equal) pairs_bytes_equal++;
                if (pr.parity[pi].header_except_flags_equal) pairs_header_ok++;
                if (sc.set == "corpus") { corpus_pairs++; if (pr.parity[pi].payload_equal) corpus_equal++; }
                else { fixed_pairs++; if (pr.parity[pi].payload_equal) fixed_equal++; }
            }
            ran++;
            std::printf("[done] %-52s load=%s\n", sc.id.c_str(), la1.c_str());
            std::fflush(stdout);
        }
        std::fprintf(f, "\n  ],\n  \"loadavg_at_end\": \"%s\",\n  \"vmhwm_kb_end\": %ld,\n  \"perf_multiplexed_any\": %s,\n",
            json_escape(loadavg_string()).c_str(), proc_status_kb("VmHWM"), perf.multiplexed ? "true" : "false");
        std::fprintf(f, "  \"preencode_checks\": {\"scenarios\": %d, \"checks_total\": %llu, \"checks_failed\": %llu, \"parity_pairs\": %llu, \"payload_equal_pairs\": %llu, \"total_bytes_equal_pairs\": %llu, \"header_except_flags_equal_pairs\": %llu, \"fixed_parity_pairs\": %llu, \"fixed_payload_equal_pairs\": %llu, \"corpus_parity_pairs\": %llu, \"corpus_payload_equal_pairs\": %llu}\n",
            ran, (unsigned long long)checks_total, (unsigned long long)checks_failed,
            (unsigned long long)pairs, (unsigned long long)pairs_equal, (unsigned long long)pairs_bytes_equal, (unsigned long long)pairs_header_ok,
            (unsigned long long)fixed_pairs, (unsigned long long)fixed_equal, (unsigned long long)corpus_pairs, (unsigned long long)corpus_equal);
        std::fprintf(f, "}\n");
    }
    std::fclose(f);
    if (std::rename(tmp_path.c_str(), out_path.c_str()) != 0) fail("rename failed");
    std::printf("[written] %s (%d scenarios, mode=%s, checks=%llu failed=%llu, loadavg %s -> %s)\n",
        out_path.c_str(), ran, mode.c_str(), (unsigned long long)checks_total, (unsigned long long)checks_failed,
        load_start.c_str(), loadavg_string().c_str());
    return checks_failed == 0 ? 0 : 1;
}
