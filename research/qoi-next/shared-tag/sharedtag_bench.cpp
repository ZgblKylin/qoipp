// QOI Next round-3 shared-tag microbenchmark (C++14, WSL x86-64).
// One binary, one -O2 SSE2 build, per-op buffers allocated once and reused.
// Decode and encode ops are interleaved per sample; every timed call is
// byte-verified afterwards.  Controls: memcpy, LZ4 Frame level 0, qoypp.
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

#include "qn_shared_decode.hpp"
#include "qn_shared_encode.hpp"
#include "qoypp_bench_image.hpp"
#include "qoypp.hpp"
#include "lz4.h"
#include "lz4frame.h"

namespace {

[[noreturn]] void fail(const std::string& msg) {
    std::fprintf(stderr, "sharedtag_bench: %s\n", msg.c_str());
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
// Scenarios and stream statistics
// ---------------------------------------------------------------------------
enum Layout { L_NV12 = 0, L_I420 = 1 };
const char* layout_name(int l) { return l == L_NV12 ? "nv12" : "i420"; }

struct ScanStats {
    uint64_t blocks = 0, run = 0, d2 = 0, d4 = 0, raw = 0;
    uint64_t groups = 0, g_mixed = 0, g_diff4 = 0, g_raw = 0, explicit_tags = 0;
};

bool scan_block(const uint8_t*& p, const uint8_t* end, uint32_t len, ScanStats& st) {
    if (len < 16u) { if ((size_t)(end - p) < len) return false; p += len; return true; }
    if (p >= end) return false;
    const uint8_t t = *p++;
    st.blocks++; st.explicit_tags++;
    if (t == qnshared::TAG_RUN) { st.run++; return true; }
    if (t == qnshared::TAG_DIFF2) { if ((size_t)(end - p) < 4u) return false; p += 4u; st.d2++; return true; }
    if (t == qnshared::TAG_DIFF4) { if ((size_t)(end - p) < 8u) return false; p += 8u; st.d4++; return true; }
    if (t == qnshared::TAG_RAW) { if ((size_t)(end - p) < 16u) return false; p += 16u; st.raw++; return true; }
    return false;
}

bool scan_stream(const std::vector<uint8_t>& s, uint32_t W, uint32_t H, ScanStats& st) {
    if (s.size() < 32u) return false;
    qnshared::HeaderInfo hi;
    if (qnshared::parse_header(s.data(), s.size(), &hi) != qnshared::DEC_OK) return false;
    const uint8_t* p = s.data() + 32u;
    const uint8_t* const end = s.data() + s.size();
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const uint32_t groups_x = (W + 31u) / 32u;
    for (uint32_t gy = 0; gy < ch; ++gy) {
        const bool lower = (gy * 2u + 1u < H);
        for (uint32_t gx = 0; gx < groups_x; ++gx) {
            const uint32_t x0 = gx * 32u, x1 = x0 + 16u, cx = gx * 16u;
            const uint32_t l0 = std::min(16u, W - x0);
            const uint32_t l1 = (x1 < W) ? std::min(16u, W - x1) : 0u;
            const uint32_t lc = (cx < cw) ? std::min(16u, cw - cx) : 0u;
            const bool complete = (l0 == 16u && l1 == 16u && lower && lc == 16u);
            if (hi.mode != qnshared::MODE_BASE && complete) {
                if (p >= end) return false;
                const uint8_t gh = *p++;
                st.groups++;
                if (gh == qnshared::GROUP_MIXED) {
                    st.g_mixed++;
                    for (int k = 0; k < 6; ++k) if (!scan_block(p, end, 16u, st)) return false;
                } else if (gh == qnshared::GROUP_DIFF4) {
                    st.g_diff4++;
                    if ((size_t)(end - p) < 48u) return false;
                    p += 48u; st.blocks += 6; st.d4 += 6;
                } else if (gh == qnshared::GROUP_RAW) {
                    st.g_raw++;
                    if ((size_t)(end - p) < 96u) return false;
                    p += 96u; st.blocks += 6; st.raw += 6;
                } else return false;
                continue;
            }
            if (!scan_block(p, end, l0, st)) return false;
            if (l1 != 0u && !scan_block(p, end, l1, st)) return false;
            if (lower) {
                if (!scan_block(p, end, l0, st)) return false;
                if (l1 != 0u && !scan_block(p, end, l1, st)) return false;
            }
            if (lc != 0u) {
                if (!scan_block(p, end, lc, st)) return false;
                if (!scan_block(p, end, lc, st)) return false;
            }
        }
    }
    return p == end;
}

struct Scenario {
    std::string id, content;
    int layout = L_NV12;
    uint32_t w = 0, h = 0, cw = 0, ch = 0;
    std::vector<uint8_t> raw;
    std::vector<uint8_t> base, shared, sharedraw;
    ScanStats sb, ss, sr;
    uint64_t pixels() const { return (uint64_t)w * h; }
    size_t input_bytes() const { return raw.size(); }
};

std::vector<uint8_t> layout_bytes(const qoypp_bench::planar_image& im, int layout) {
    const qoypp_bench::layout_kind lk = layout == L_NV12 ? qoypp_bench::layout_kind::nv12 : qoypp_bench::layout_kind::yuv420p;
    const qoypp_bench::layout_image li = qoypp_bench::make_layout_image(im, lk);
    std::vector<uint8_t> out;
    out.insert(out.end(), li.y.begin(), li.y.end());
    if (layout == L_NV12) out.insert(out.end(), li.uv.begin(), li.uv.end());
    else { out.insert(out.end(), li.u.begin(), li.u.end()); out.insert(out.end(), li.v.begin(), li.v.end()); }
    return out;
}

void add_generated(std::vector<std::unique_ptr<Scenario>>& out, uint32_t dim) {
    const char* contents[4] = {"photo", "ui", "noise", "gradient"};
    const std::vector<qoypp_bench::image_spec> specs = qoypp_bench::image_specs();
    for (int ci = 0; ci < 4; ++ci) {
        const qoypp_bench::image_spec* found = nullptr;
        for (size_t i = 0; i < specs.size(); ++i) if (specs[i].id == contents[ci]) found = &specs[i];
        if (!found) fail("generator spec missing");
        const qoypp_bench::planar_image im = qoypp_bench::generate_planar(*found, dim, dim);
        for (int li = 0; li < 2; ++li) {
            std::unique_ptr<Scenario> s(new Scenario());
            s->content = contents[ci];
            s->layout = li;
            s->w = dim; s->h = dim; s->cw = (dim + 1u) / 2u; s->ch = (dim + 1u) / 2u;
            s->id = std::string(contents[ci]) + "/" + layout_name(li);
            s->raw = layout_bytes(im, li);
            out.push_back(std::move(s));
        }
    }
}

void load_real(std::vector<std::unique_ptr<Scenario>>& out, const std::string& dir) {
    const struct Real { const char* name; uint32_t w, h; } reals[2] = {
        {"win_img28", 3840, 2400}, {"win_img0", 3840, 2400}
    };
    for (int ri = 0; ri < 2; ++ri) {
        for (int li = 0; li < 2; ++li) {
            const std::string path = dir + "/" + reals[ri].name + "_" + layout_name(li) + ".raw";
            std::ifstream in(path.c_str(), std::ios::binary);
            if (!in) continue;
            std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            std::unique_ptr<Scenario> s(new Scenario());
            s->content = std::string("real-") + reals[ri].name;
            s->layout = li; s->w = reals[ri].w; s->h = reals[ri].h;
            s->cw = (s->w + 1u) / 2u; s->ch = (s->h + 1u) / 2u;
            s->id = std::string("real/") + reals[ri].name + "/" + layout_name(li);
            s->raw.assign(bytes.begin(), bytes.end());
            if (s->raw.size() != qnshared::frame_bytes_420(s->w, s->h)) {
                std::fprintf(stderr, "[warn] real raw size mismatch for %s\n", path.c_str());
                continue;
            }
            out.push_back(std::move(s));
        }
    }
}

std::vector<uint8_t> encode_ours(const std::vector<uint8_t>& raw, uint32_t W, uint32_t H, int layout,
                                 int mode, const std::string& ctx) {
    const size_t bound = qnshared::encode_bound_420(W, H, mode);
    if (bound == 0) fail("encode_bound failed " + ctx);
    std::vector<uint8_t> out(bound + 32u, 0xA5u);
    size_t n = 0;
    const int e = layout == L_NV12 ? qnshared::encode_nv12(raw.data(), W, H, out.data(), bound, &n, mode, 0)
                                   : qnshared::encode_i420(raw.data(), W, H, out.data(), bound, &n, mode, 0);
    if (e != qnshared::DEC_OK) fail("our encode failed " + ctx + " " + qnshared::status_name(e));
    if (n > bound) fail("encode n > bound " + ctx);
    out.resize(n);
    // Roundtrip check with SIMD decoder before timing.
    std::vector<uint8_t> dec(qnshared::frame_bytes_420(W, H), 0xCCu);
    const int d = layout == L_NV12 ? qnshared::decode_nv12(out.data(), out.size(), dec.data(), dec.size(), W, H, qnshared::UNPACK_SIMD)
                                   : qnshared::decode_i420(out.data(), out.size(), dec.data(), dec.size(), W, H, qnshared::UNPACK_SIMD);
    if (d != qnshared::DEC_OK || dec != raw) fail("preencode roundtrip failed " + ctx);
    return out;
}

void preencode(Scenario& s) {
    const std::string base = s.id;
    s.base = encode_ours(s.raw, s.w, s.h, s.layout, qnshared::MODE_BASE, base + "/base");
    s.shared = encode_ours(s.raw, s.w, s.h, s.layout, qnshared::MODE_SHARED, base + "/shared");
    s.sharedraw = encode_ours(s.raw, s.w, s.h, s.layout, qnshared::MODE_SHARED_RAW, base + "/sharedraw");
    if (!scan_stream(s.base, s.w, s.h, s.sb) || !scan_stream(s.shared, s.w, s.h, s.ss) ||
        !scan_stream(s.sharedraw, s.w, s.h, s.sr)) fail("stream scan failed " + s.id);
    std::printf("[encode] %-24s raw=%zu | base=%zu (%.4f bpp, runs %llu d2 %llu d4 %llu raw %llu) | shared=%zu (%.4f bpp, g %llu d4 %llu mix %llu raw %llu) | sharedraw=%zu (%.4f bpp, graw %llu)\n",
        s.id.c_str(), s.raw.size(), s.base.size(), 8.0 * (double)s.base.size() / (double)s.pixels(),
        (unsigned long long)s.sb.run, (unsigned long long)s.sb.d2, (unsigned long long)s.sb.d4, (unsigned long long)s.sb.raw,
        s.shared.size(), 8.0 * (double)s.shared.size() / (double)s.pixels(),
        (unsigned long long)s.ss.groups, (unsigned long long)s.ss.g_diff4, (unsigned long long)s.ss.g_mixed, (unsigned long long)s.ss.g_raw,
        s.sharedraw.size(), 8.0 * (double)s.sharedraw.size() / (double)s.pixels(), (unsigned long long)s.sr.g_raw);
    std::fflush(stdout);
}

// ---------------------------------------------------------------------------
// Ops
// ---------------------------------------------------------------------------
struct Op {
    std::string name, group;
    uint64_t encoded_bytes = 0;
    size_t input_bytes = 0;
    uint64_t pixels = 0;
    std::vector<Sample> dec_samples, enc_samples;
    bool decode_capable = false, encode_capable = false;
    virtual ~Op() {}
    virtual bool decode_once() { return false; }
    virtual bool verify_decode() { return false; }
    virtual bool encode_once() { return false; }
    virtual bool verify_encode() { return false; }
    virtual std::string mode_note() const { return "-"; }
};

struct MemcpyOp : Op {
    const Scenario* sc;
    explicit MemcpyOp(const Scenario& s) : sc(&s) {
        name = "memcpy"; group = "baseline";
        input_bytes = s.raw.size(); pixels = s.pixels(); encoded_bytes = s.raw.size();
        decode_capable = true;
    }
    bool decode_once() override { std::memcpy(dst_, sc->raw.data(), sc->raw.size()); return true; }
    bool verify_decode() override { return std::memcmp(dst_, sc->raw.data(), sc->raw.size()) == 0; }
    uint8_t* dst_ = nullptr;
};

struct Lz4EncOp : Op {
    const Scenario* sc;
    LZ4F_preferences_t prefs;
    LZ4F_cctx* cctx = nullptr;
    std::vector<uint8_t> work, expected;
    explicit Lz4EncOp(const Scenario& s) : sc(&s) {
        name = "lz4-enc"; group = "baseline";
        input_bytes = s.raw.size(); pixels = s.pixels();
        std::memset(&prefs, 0, sizeof prefs);
        prefs.frameInfo.blockSizeID = LZ4F_max64KB;
        prefs.frameInfo.blockMode = LZ4F_blockLinked;
        prefs.frameInfo.contentChecksumFlag = LZ4F_noContentChecksum;
        prefs.compressionLevel = 0;
        prefs.autoFlush = 0;
        work.resize(LZ4F_compressFrameBound(input_bytes, &prefs) + 64u);
        if (LZ4F_isError(LZ4F_createCompressionContext(&cctx, LZ4F_VERSION))) fail("LZ4F_createCompressionContext");
        // precompute expected stream with a separate context
        LZ4F_cctx* tmp = nullptr;
        if (LZ4F_isError(LZ4F_createCompressionContext(&tmp, LZ4F_VERSION))) fail("LZ4F_createCompressionContext tmp");
        expected.resize(work.size());
        const size_t h = LZ4F_compressBegin(tmp, expected.data(), expected.size(), &prefs);
        if (LZ4F_isError(h)) fail("lz4 pre encode begin");
        const size_t b = LZ4F_compressUpdate(tmp, expected.data() + h, expected.size() - h, s.raw.data(), s.raw.size(), nullptr);
        if (LZ4F_isError(b)) fail("lz4 pre encode update");
        const size_t e = LZ4F_compressEnd(tmp, expected.data() + h + b, expected.size() - h - b, nullptr);
        if (LZ4F_isError(e)) fail("lz4 pre encode end");
        expected.resize(h + b + e);
        LZ4F_freeCompressionContext(tmp);
        encoded_bytes = expected.size();
        encode_capable = true;
    }
    ~Lz4EncOp() override { if (cctx) LZ4F_freeCompressionContext(cctx); }
    bool encode_once() override {
        const size_t cap = work.size();
        const size_t h = LZ4F_compressBegin(cctx, work.data(), cap, &prefs);
        if (LZ4F_isError(h)) return false;
        const size_t b = LZ4F_compressUpdate(cctx, work.data() + h, cap - h, sc->raw.data(), sc->raw.size(), nullptr);
        if (LZ4F_isError(b)) return false;
        const size_t e = LZ4F_compressEnd(cctx, work.data() + h + b, cap - h - b, nullptr);
        if (LZ4F_isError(e)) return false;
        out_size_ = h + b + e;
        return true;
    }
    bool verify_encode() override {
        return out_size_ == expected.size() && std::memcmp(work.data(), expected.data(), expected.size()) == 0;
    }
    size_t out_size_ = 0;
};

struct Lz4DecOp : Op {
    const Scenario* sc;
    std::vector<uint8_t> src;
    LZ4F_dctx* dctx = nullptr;
    std::vector<uint8_t> dec;
    explicit Lz4DecOp(const Scenario& s, const std::vector<uint8_t>& stream) : sc(&s), src(stream) {
        name = "lz4-dec"; group = "baseline";
        input_bytes = s.raw.size(); pixels = s.pixels(); encoded_bytes = src.size();
        dec.assign(input_bytes + 16u, 0);
        if (LZ4F_isError(LZ4F_createDecompressionContext(&dctx, LZ4F_VERSION))) fail("LZ4F_createDecompressionContext");
        decode_capable = true;
    }
    ~Lz4DecOp() override { if (dctx) LZ4F_freeDecompressionContext(dctx); }
    bool decode_once() override {
        std::size_t src_pos = 0, dst_pos = 0, ret = 1;
        while (ret != 0) {
            std::size_t consumed = src.size() - src_pos;
            std::size_t produced = dec.size() - dst_pos;
            ret = LZ4F_decompress(dctx, dec.data() + dst_pos, &produced, src.data() + src_pos, &consumed, nullptr);
            if (LZ4F_isError(ret)) return false;
            src_pos += consumed; dst_pos += produced;
            if (ret != 0 && consumed == 0 && produced == 0) return false;
            if (ret != 0 && src_pos >= src.size()) return false;
        }
        out_size_ = dst_pos;
        return dst_pos == sc->raw.size();
    }
    bool verify_decode() override { return out_size_ == sc->raw.size() && std::memcmp(dec.data(), sc->raw.data(), sc->raw.size()) == 0; }
    size_t out_size_ = 0;
};

struct QoyppOp : Op {
    const Scenario* sc;
    qoypp::desc desc;
    std::vector<uint8_t> out, dec;
    size_t enc_size = 0, dec_size = 0;
    explicit QoyppOp(const Scenario& s) : sc(&s) {
        name = "qoypp"; group = "baseline";
        input_bytes = s.raw.size(); pixels = s.pixels();
        std::memset(&desc, 0, sizeof desc);
        desc.width = s.w; desc.height = s.h; desc.colorspace = qoypp::srgb;
        desc.format = s.layout == L_NV12 ? qoypp::nv12 : qoypp::yuv420p;
        const qoypp::result b = qoypp::encode_bound(desc);
        if (b.ec != qoypp::error::ok || b.size == 0) fail("qoypp encode_bound");
        out.assign((size_t)b.size, 0);
        dec.assign(s.raw.size(), 0);
        decode_capable = true; encode_capable = true;
    }
    qoypp::bytes_view bv(int plane) const {
        const size_t ys = (size_t)sc->w * sc->h, cs = (size_t)sc->cw * sc->ch;
        if (plane == 0) return qoypp::bytes_view{sc->raw.data(), ys};
        if (sc->layout == L_NV12) return qoypp::bytes_view{sc->raw.data() + ys, 2u * cs};
        return qoypp::bytes_view{sc->raw.data() + ys + (size_t)(plane - 1) * cs, cs};
    }
    qoypp::byte_buffer bb(std::vector<uint8_t>& v, int plane) const {
        const size_t ys = (size_t)sc->w * sc->h, cs = (size_t)sc->cw * sc->ch;
        if (plane == 0) return qoypp::byte_buffer{v.data(), ys};
        if (sc->layout == L_NV12) return qoypp::byte_buffer{v.data() + ys, 2u * cs};
        return qoypp::byte_buffer{v.data() + ys + (size_t)(plane - 1) * cs, cs};
    }
    bool encode_once() override {
        qoypp::byte_buffer ob{out.data(), out.size()};
        qoypp::result r;
        if (sc->layout == L_NV12) r = qoypp::encode(desc, bv(0), bv(1), ob);
        else r = qoypp::encode(desc, bv(0), bv(1), bv(2), ob);
        if (r.ec != qoypp::error::ok || r.size > out.size()) return false;
        enc_size = (size_t)r.size; encoded_bytes = r.size;
        return true;
    }
    bool decode_once() override {
        qoypp::desc d;
        std::memset(&d, 0, sizeof d);
        qoypp::result r;
        if (sc->layout == L_NV12) r = qoypp::decode(qoypp::bytes_view{out.data(), enc_size}, d, bb(dec, 0), bb(dec, 1));
        else r = qoypp::decode(qoypp::bytes_view{out.data(), enc_size}, d, bb(dec, 0), bb(dec, 1), bb(dec, 2));
        if (r.ec != qoypp::error::ok || r.size != sc->raw.size()) return false;
        dec_size = (size_t)r.size;
        return true;
    }
    bool verify_decode() override { return dec_size == sc->raw.size() && std::memcmp(dec.data(), sc->raw.data(), sc->raw.size()) == 0; }
    bool verify_encode() override { return decode_once() && verify_decode(); }
};

struct OursDecOp : Op {
    const Scenario* sc;
    const std::vector<uint8_t>* src;
    int unpack;
    explicit OursDecOp(const Scenario& s, const std::vector<uint8_t>& stream, const char* nm, const char* grp, int up)
        : sc(&s), src(&stream), unpack(up) {
        name = nm; group = grp;
        input_bytes = s.raw.size(); pixels = s.pixels(); encoded_bytes = stream.size();
        decode_capable = true;
    }
    bool decode_once() override {
        last_err = sc->layout == L_NV12
            ? qnshared::decode_nv12(src->data(), src->size(), dst_, dst_size_, sc->w, sc->h, unpack)
            : qnshared::decode_i420(src->data(), src->size(), dst_, dst_size_, sc->w, sc->h, unpack);
        return last_err == qnshared::DEC_OK;
    }
    bool verify_decode() override { return std::memcmp(dst_, sc->raw.data(), sc->raw.size()) == 0; }
    uint8_t* dst_ = nullptr; size_t dst_size_ = 0; int last_err = 0;
};

struct OursEncOp : Op {
    const Scenario* sc;
    const std::vector<uint8_t>* expected;
    int mode;
    std::vector<uint8_t> out;
    size_t out_size = 0;
    explicit OursEncOp(const Scenario& s, const std::vector<uint8_t>& exp, int m, const char* nm, const char* grp)
        : sc(&s), expected(&exp), mode(m) {
        name = nm; group = grp;
        input_bytes = s.raw.size(); pixels = s.pixels(); encoded_bytes = exp.size();
        out.assign(qnshared::encode_bound_420(s.w, s.h, m), 0);
        encode_capable = true;
    }
    bool encode_once() override {
        last_err = sc->layout == L_NV12
            ? qnshared::encode_nv12(sc->raw.data(), sc->w, sc->h, out.data(), out.size(), &out_size, mode, 0)
            : qnshared::encode_i420(sc->raw.data(), sc->w, sc->h, out.data(), out.size(), &out_size, mode, 0);
        return last_err == qnshared::DEC_OK;
    }
    bool verify_encode() override {
        return out_size == expected->size() && std::memcmp(out.data(), expected->data(), out_size) == 0;
    }
    int last_err = 0;
};

std::vector<std::unique_ptr<Op>> build_ops(Scenario& s, uint8_t* dst, size_t dst_size) {
    std::vector<std::unique_ptr<Op>> ops;
    {
        std::unique_ptr<MemcpyOp> op(new MemcpyOp(s));
        op->dst_ = dst;
        ops.push_back(std::move(op));
    }
    // LZ4 encode expected stream: encode once with a throwaway op.
    {
        std::unique_ptr<Lz4EncOp> enc(new Lz4EncOp(s));
        // Precompute the stream that LZ4DecOp should decode.
        std::vector<uint8_t> expected = enc->expected;
        {
            std::unique_ptr<Lz4DecOp> dec(new Lz4DecOp(s, expected));
            ops.push_back(std::move(dec));
        }
        ops.push_back(std::move(enc));
    }
    {
        std::unique_ptr<QoyppOp> q(new QoyppOp(s));
        if (!q->encode_once() || !q->verify_encode()) fail("qoypp preencode failed " + s.id);
        if (!q->decode_once() || !q->verify_decode()) fail("qoypp predecode failed " + s.id);
        ops.push_back(std::move(q));
    }
    {
        std::unique_ptr<OursDecOp> op(new OursDecOp(s, s.base, "base-dec", "shared-tag", qnshared::UNPACK_SIMD));
        op->dst_ = dst; op->dst_size_ = dst_size; ops.push_back(std::move(op));
    }
    {
        std::unique_ptr<OursDecOp> op(new OursDecOp(s, s.shared, "shared-dec", "shared-tag", qnshared::UNPACK_SIMD));
        op->dst_ = dst; op->dst_size_ = dst_size; ops.push_back(std::move(op));
    }
    {
        std::unique_ptr<OursDecOp> op(new OursDecOp(s, s.sharedraw, "sharedraw-dec", "shared-tag", qnshared::UNPACK_SIMD));
        op->dst_ = dst; op->dst_size_ = dst_size; ops.push_back(std::move(op));
    }
    {
        std::unique_ptr<OursDecOp> op(new OursDecOp(s, s.base, "base-scalar-dec", "shared-tag-scalar", qnshared::UNPACK_SCALAR));
        op->dst_ = dst; op->dst_size_ = dst_size; ops.push_back(std::move(op));
    }
    {
        std::unique_ptr<OursDecOp> op(new OursDecOp(s, s.shared, "shared-scalar-dec", "shared-tag-scalar", qnshared::UNPACK_SCALAR));
        op->dst_ = dst; op->dst_size_ = dst_size; ops.push_back(std::move(op));
    }
    {
        std::unique_ptr<OursEncOp> op(new OursEncOp(s, s.base, qnshared::MODE_BASE, "base-enc", "shared-tag"));
        ops.push_back(std::move(op));
    }
    {
        std::unique_ptr<OursEncOp> op(new OursEncOp(s, s.shared, qnshared::MODE_SHARED, "shared-enc", "shared-tag"));
        ops.push_back(std::move(op));
    }
    {
        std::unique_ptr<OursEncOp> op(new OursEncOp(s, s.sharedraw, qnshared::MODE_SHARED_RAW, "sharedraw-enc", "shared-tag"));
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
    if (!ok) fail(std::string(encode_dir ? "encode" : "decode") + " failed for " + op.name);
    const bool vok = encode_dir ? op.verify_encode() : op.verify_decode();
    if (!vok) fail(std::string("verification failed after ") + (encode_dir ? "encode " : "decode ") + op.name);
    sm.ns = t1 - t0;
    sm.tsc = c1 - c0;
    sm.cycles = c[0]; sm.instr = c[1]; sm.branches = c[2]; sm.misses = c[3];
}

void measure_ops(std::vector<std::unique_ptr<Op>>& ops, int samples, int warmup, PerfCounters& perf, bool encode_dir) {
    std::vector<Op*> list;
    for (size_t i = 0; i < ops.size(); ++i)
        if (encode_dir ? ops[i]->encode_capable : ops[i]->decode_capable) list.push_back(ops[i].get());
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

void emit_scan(FILE* f, const ScanStats& t) {
    std::fprintf(f, "{\"blocks\": %llu, \"run\": %llu, \"diff2\": %llu, \"diff4\": %llu, \"raw\": %llu, \"groups\": %llu, \"group_diff4\": %llu, \"group_mixed\": %llu, \"group_raw\": %llu, \"explicit_tags\": %llu}",
        (unsigned long long)t.blocks, (unsigned long long)t.run, (unsigned long long)t.d2, (unsigned long long)t.d4, (unsigned long long)t.raw,
        (unsigned long long)t.groups, (unsigned long long)t.g_diff4, (unsigned long long)t.g_mixed, (unsigned long long)t.g_raw, (unsigned long long)t.explicit_tags);
}

void emit_scenario(FILE* f, Scenario& s, std::vector<std::unique_ptr<Op>>& ops,
                   const std::string& la_dec_b, const std::string& la_dec_a,
                   const std::string& la_enc_b, const std::string& la_enc_a) {
    std::fprintf(f, "  {\n    \"id\": \"%s\", \"content\": \"%s\", \"layout\": \"%s\", \"width\": %u, \"height\": %u, \"cw\": %u, \"ch\": %u,\n",
        json_escape(s.id).c_str(), json_escape(s.content).c_str(), layout_name(s.layout), s.w, s.h, s.cw, s.ch);
    std::fprintf(f, "    \"input_bytes\": %zu, \"pixels\": %llu,\n", s.raw.size(), (unsigned long long)s.pixels());
    std::fprintf(f, "    \"loadavg_before_decode\": \"%s\", \"loadavg_after_decode\": \"%s\", \"loadavg_before_encode\": \"%s\", \"loadavg_after_encode\": \"%s\",\n",
        json_escape(la_dec_b).c_str(), json_escape(la_dec_a).c_str(), json_escape(la_enc_b).c_str(), json_escape(la_enc_a).c_str());
    std::fprintf(f, "    \"streams\": [\n");
    const char* labels[3] = {"base24", "shared6", "shared6_groupraw"};
    const std::vector<uint8_t>* streams[3] = {&s.base, &s.shared, &s.sharedraw};
    const ScanStats* stats[3] = {&s.sb, &s.ss, &s.sr};
    for (int i = 0; i < 3; ++i) {
        std::fprintf(f, "%s      {\"label\": \"%s\", \"bytes\": %zu, \"bpp\": %.6f, \"stats\": ", i ? ",\n" : "",
            labels[i], streams[i]->size(), 8.0 * (double)streams[i]->size() / (double)s.pixels());
        emit_scan(f, *stats[i]);
        std::fprintf(f, "}");
    }
    std::fprintf(f, "\n    ],\n    \"ops\": [\n");
    for (size_t i = 0; i < ops.size(); ++i) {
        Op& op = *ops[i];
        const DirSummary ds = summarize(op.dec_samples, op.pixels, op.input_bytes, op.encoded_bytes);
        const DirSummary es = summarize(op.enc_samples, op.pixels, op.input_bytes, op.encoded_bytes);
        std::fprintf(f, "      {\"name\": \"%s\", \"group\": \"%s\", \"encoded_bytes\": %llu, \"bpp\": %.6f, \"input_bytes\": %zu, \"pixels\": %llu, \"decode\": ",
            json_escape(op.name).c_str(), json_escape(op.group).c_str(), (unsigned long long)op.encoded_bytes,
            8.0 * (double)op.encoded_bytes / (double)op.pixels, op.input_bytes, (unsigned long long)op.pixels);
        if (ds.valid) emit_dir_json(f, ds, op.dec_samples); else std::fprintf(f, "null");
        std::fprintf(f, ", \"encode\": ");
        if (es.valid) emit_dir_json(f, es, op.enc_samples); else std::fprintf(f, "null");
        std::fprintf(f, "}%s\n", i + 1 < ops.size() ? "," : "");
    }
    std::fprintf(f, "    ]\n  }");
}

}  // namespace

#ifndef QNS_BUILD_FLAGS
#define QNS_BUILD_FLAGS "unspecified"
#endif

int main(int argc, char** argv) {
    int samples = 25, warmup = 3, cpu = 1;
    uint32_t dim = 1024;
    std::string out_path = "research/qoi-next/shared-tag/results/bench_round1.json";
    std::string filters = "photo/nv12,photo/i420,noise/nv12,ui/nv12,gradient/nv12,real/win_img28/nv12,real/win_img28/i420";
    std::string real_dir = "bin/qoi-next-research/data/real";
    bool with_real = true;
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
        else if (a == "--no-real") with_real = false;
        else fail("unknown argument: " + a);
    }
    if (samples < 1 || warmup < 0 || dim < 1) fail("bad sample/warmup/dim");
    pin_cpu(cpu);
    const int pinned_cpu = sched_getcpu();
    const double tsc_ghz = calibrate_tsc_ghz();
    const std::string start_utc = utc_now();
    const std::string load_start = loadavg_string();
    std::printf("[env] cpu=%d tsc=%.4f GHz gcc=%s loadavg=%s\n", pinned_cpu, tsc_ghz, compiler_string().c_str(), load_start.c_str());
    std::fflush(stdout);

    std::vector<std::unique_ptr<Scenario>> all;
    add_generated(all, dim);
    if (with_real) load_real(all, real_dir);

    std::vector<std::string> toks;
    {
        const bool all_flag = (filters == "all");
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
    std::fprintf(f, "{\n  \"schema\": \"qoi-next-shared-tag-bench-v1\",\n");
    std::fprintf(f, "  \"generated_utc\": \"%s\",\n", start_utc.c_str());
    std::fprintf(f, "  \"host\": {\"cpu_model\": \"%s\", \"nproc\": %ld, \"kernel\": \"%s\"},\n",
        json_escape(cpu_model()).c_str(), sysconf(_SC_NPROCESSORS_ONLN),
        json_escape(trim_copy(read_small_file("/proc/sys/kernel/osrelease"))).c_str());
    std::fprintf(f, "  \"compiler\": \"%s\", \"build_flags\": \"%s\",\n", json_escape(compiler_string()).c_str(), json_escape(QNS_BUILD_FLAGS).c_str());
    std::fprintf(f, "  \"tsc_ghz\": %.5f, \"cpu_pinned\": %d, \"sched_getcpu_start\": %d,\n", tsc_ghz, cpu, pinned_cpu);
    std::fprintf(f, "  \"samples\": %d, \"warmup\": %d,\n", samples, warmup);
    std::fprintf(f, "  \"perf_counters\": \"perf_event_open per-thread: cycles, instructions, branch-instructions, branch-misses; exclude_kernel=1 exclude_hv=1; -1 means unavailable\",\n");
    std::fprintf(f, "  \"perf_available\": %s, \"perf_multiplexed\": %s,\n", perf_ok ? "true" : "false", perf.multiplexed ? "true" : "false");
    std::fprintf(f, "  \"loadavg_at_start\": \"%s\",\n", json_escape(load_start).c_str());
    std::fprintf(f, "  \"model_notes\": \"EXPERIMENT: flags 0x804=base24, 0x1804=shared6, 0x3804=shared6+groupraw; 16-sample blocks, 4:2:0, LEFT, dict=none, alpha=0, single slice; bpp/cycles/B include 32-byte header; instr/B and branch-miss/B are per raw input byte\",\n");
    std::fprintf(f, "  \"scenarios\": [\n");

    bool first = true;
    int ran = 0;
    for (size_t si = 0; si < all.size(); ++si) {
        Scenario& s = *all[si];
        if (!selected(s)) continue;
        preencode(s);
        std::vector<uint8_t> dst(s.raw.size(), 0);
        std::vector<std::unique_ptr<Op>> ops = build_ops(s, dst.data(), dst.size());
        const std::string la0 = loadavg_string();
        measure_ops(ops, samples, warmup, perf, false);
        const std::string la1 = loadavg_string();
        measure_ops(ops, samples, warmup, perf, true);
        const std::string la2 = loadavg_string();
        if (!first) std::fprintf(f, ",\n");
        first = false;
        emit_scenario(f, s, ops, la0, la1, la1, la2);
        ran++;
        std::printf("[done] %-28s dec-load=%s enc-load=%s\n", s.id.c_str(), la0.c_str(), la1.c_str());
        std::fflush(stdout);
    }
    if (ran == 0) fail("no scenarios selected");
    const std::string load_end = loadavg_string();
    std::fprintf(f, "\n  ],\n  \"loadavg_at_end\": \"%s\",\n  \"perf_multiplexed_any\": %s\n}\n",
        json_escape(load_end).c_str(), perf.multiplexed ? "true" : "false");
    std::fclose(f);
    if (std::rename(tmp_path.c_str(), out_path.c_str()) != 0) fail("rename failed");
    std::printf("[written] %s (%d scenarios, loadavg %s -> %s)\n", out_path.c_str(), ran, load_start.c_str(), load_end.c_str());
    return 0;
}
