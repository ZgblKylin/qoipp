// QOI Next tiers-fast microbenchmark (C++14, WSL x86-64).
// Measures the experimental adaptive-tier codec ({2,3,4,5,6}+RAW, all
// dictionaries) against the fastpath baseline codec included read-only from
// ../fastpath/, on one pinned CPU.  Every timed sample is byte-verified.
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

#include "qoi_next_proto.h"
#include "qn_fast_decode.hpp"
#include "qn_tier_decode.hpp"
#include "qn_tier_encode.hpp"
#include "bench_image.hpp"
#include "qoypp_bench_image.hpp"

namespace {

void fail(const std::string& msg) {
    std::fprintf(stderr, "tier_bench: %s\n", msg.c_str());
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

enum Layout { L_RGB24 = 0, L_I420 = 1, L_NV12 = 2 };
const char* layout_name(int l) { return l == L_RGB24 ? "rgb24" : (l == L_I420 ? "i420" : "nv12"); }

struct PlaneInfo { size_t offset; size_t bytes; size_t stride; };
struct TagStats {
    uint64_t full = 0, run = 0, index = 0, t2 = 0, t3 = 0, t4 = 0, t5 = 0, t6 = 0, raw = 0;
    uint64_t tail_blocks = 0, tail_samples = 0;
};

struct Scenario {
    std::string id, content;
    int layout = L_RGB24;
    uint32_t w = 0, h = 0, cw = 0, ch = 0;
    std::vector<uint8_t> raw;
    PlaneInfo planes[3];
    int nplanes = 0;
    // dict index: 0 none, 1 direct, 2 FIFO (matches qntier::DictKind and QN_DICT_*)
    std::vector<uint8_t> tier[3], base[3], proto[3];
    TagStats tag_tier[3], tag_base[3], tag_proto[3];
    uint64_t pixels() const { return (uint64_t)w * h; }
    size_t input_bytes() const { return raw.size(); }
};

void set_planes(Scenario& s) {
    s.cw = (s.w + 1u) / 2u;
    s.ch = (s.h + 1u) / 2u;
    if (s.layout == L_RGB24) {
        s.nplanes = 1;
        s.planes[0] = PlaneInfo{0, s.raw.size(), (size_t)s.w * 3u};
    } else if (s.layout == L_I420) {
        const size_t ys = (size_t)s.w * s.h, cs = (size_t)s.cw * s.ch;
        s.nplanes = 3;
        s.planes[0] = PlaneInfo{0, ys, s.w};
        s.planes[1] = PlaneInfo{ys, cs, s.cw};
        s.planes[2] = PlaneInfo{ys + cs, cs, s.cw};
    } else {
        const size_t ys = (size_t)s.w * s.h, cs = (size_t)s.cw * s.ch * 2u;
        s.nplanes = 2;
        s.planes[0] = PlaneInfo{0, ys, s.w};
        s.planes[1] = PlaneInfo{ys, cs, (size_t)s.cw * 2u};
    }
}

qn_desc make_qn_desc(const Scenario& s, uint8_t* data, const qn_options& opt) {
    qn_desc d;
    std::memset(&d, 0, sizeof d);
    d.width = s.w; d.height = s.h; d.options = opt;
    d.format = s.layout == L_RGB24 ? QN_FMT_RGB24 : (s.layout == L_I420 ? QN_FMT_I420 : QN_FMT_NV12);
    for (int i = 0; i < s.nplanes; ++i) {
        d.planes[i].data = data + s.planes[i].offset;
        d.planes[i].stride = s.planes[i].stride;
        d.planes[i].capacity = s.planes[i].bytes;
    }
    return d;
}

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
    if (tag >= 0x40u && tag < 0x80u) { st.index++; return; }
    fail("tag scan: invalid tag " + std::to_string((int)tag));
}

TagStats scan_stream(const std::vector<uint8_t>& s, const Scenario& sc) {
    TagStats st;
    if (s.size() < 32u) fail("tag scan: short stream");
    const uint8_t* p = s.data() + 32u;
    const uint8_t* end = s.data() + s.size();
    if (sc.layout == L_RGB24) {
        for (uint32_t y = 0; y < sc.h; ++y)
            for (uint32_t x = 0; x < sc.w; x += 16u)
                for (int c = 0; c < 3; ++c) scan_block(p, end, std::min(16u, sc.w - x), st);
    } else {
        const uint32_t gh = (sc.h + 1u) / 2u;
        for (uint32_t gy = 0; gy < gh; ++gy) {
            const uint32_t y0 = gy * 2u;
            const bool lower = y0 + 1u < sc.h;
            for (uint32_t x = 0; x < sc.w; x += 32u) {
                const uint32_t l0 = std::min(16u, sc.w - x);
                const uint32_t x1 = x + 16u;
                const uint32_t l1 = x1 < sc.w ? std::min(16u, sc.w - x1) : 0u;
                scan_block(p, end, l0, st);
                if (l1) scan_block(p, end, l1, st);
                if (lower) { scan_block(p, end, l0, st); if (l1) scan_block(p, end, l1, st); }
                const uint32_t cx = x / 2u;
                if (cx < sc.cw) {
                    const uint32_t lc = std::min(16u, sc.cw - cx);
                    scan_block(p, end, lc, st);
                    scan_block(p, end, lc, st);
                }
            }
        }
    }
    if (p != end) fail("tag scan: trailing bytes for " + sc.id);
    const uint32_t total = (uint32_t)s[24] | ((uint32_t)s[25] << 8) | ((uint32_t)s[26] << 16) | ((uint32_t)s[27] << 24);
    if ((uint64_t)total != st.full) fail("tag scan: total_tags mismatch for " + sc.id);
    return st;
}

std::vector<uint8_t> encode_tier_stream(const Scenario& s, int dict, int policy) {
    const size_t cap = 32u + s.raw.size() + s.raw.size() / 16u + 512u;
    std::vector<uint8_t> out(cap, 0xA5u);
    size_t n = 0;
    int e;
    if (s.layout == L_RGB24) e = qntier::encode_rgb24(s.raw.data(), s.w, s.h, out.data(), out.size(), &n, dict, policy);
    else if (s.layout == L_I420) e = qntier::encode_i420(s.raw.data(), s.w, s.h, out.data(), out.size(), &n, dict, policy);
    else e = qntier::encode_nv12(s.raw.data(), s.w, s.h, out.data(), out.size(), &n, dict, policy);
    if (e != qntier::DEC_OK) fail("tier encode failed for " + s.id + " " + qntier::dict_kind_name(dict));
    out.resize(n);
    return out;
}

std::vector<uint8_t> encode_proto_stream(const Scenario& s, int dict) {
    qn_options opt; qn_options_default(&opt); opt.dict = (uint8_t)dict;
    qn_desc d = make_qn_desc(s, const_cast<uint8_t*>(s.raw.data()), opt);
    const size_t bound = qn_encode_bound(&d);
    if (bound == 0) fail("qn_encode_bound failed for " + s.id);
    std::vector<uint8_t> out(bound, 0xA5u);
    size_t n = 0;
    const int e = qn_encode(&d, out.data(), out.size(), &n);
    if (e != QN_OK) fail("proto encode failed for " + s.id + ": " + qn_error_str(e));
    out.resize(n);
    return out;
}

int decode_tier_stream(const Scenario& s, int fmt, const std::vector<uint8_t>& st, uint8_t* dst,
                       size_t dst_size, int unpack, int dict) {
    if (fmt == L_RGB24) return qntier::decode_rgb24(st.data(), st.size(), dst, dst_size, s.w, s.h, unpack, dict);
    if (fmt == L_I420) return qntier::decode_i420(st.data(), st.size(), dst, dst_size, s.w, s.h, unpack, dict);
    return qntier::decode_nv12(st.data(), st.size(), dst, dst_size, s.w, s.h, unpack, dict);
}
int decode_fast_stream(const Scenario& s, const std::vector<uint8_t>& st, uint8_t* dst,
                       size_t dst_size, int unpack, int dict) {
    if (s.layout == L_RGB24) return qnfast::decode_rgb24(st.data(), st.size(), dst, dst_size, s.w, s.h, unpack, dict);
    if (s.layout == L_I420) return qnfast::decode_i420(st.data(), st.size(), dst, dst_size, s.w, s.h, unpack, dict);
    return qnfast::decode_nv12(st.data(), st.size(), dst, dst_size, s.w, s.h, unpack, dict);
}

void preencode(Scenario& s) {
    const char* dnames[3] = {"none", "direct", "fifo"};
    std::vector<uint8_t> dec(s.raw.size(), 0xCCu);
    for (int di = 0; di < 3; ++di) {
        s.tier[di] = encode_tier_stream(s, di, qntier::TIERS_FULL);
        s.base[di] = encode_tier_stream(s, di, qntier::TIERS_2_4);
        s.proto[di] = encode_proto_stream(s, di);
        s.tag_tier[di] = scan_stream(s.tier[di], s);
        s.tag_base[di] = scan_stream(s.base[di], s);
        s.tag_proto[di] = scan_stream(s.proto[di], s);
        // All three streams must roundtrip in the dedicated decoders.
        if (decode_tier_stream(s, s.layout, s.tier[di], dec.data(), dec.size(), qntier::UNPACK_SIMD, di) != qntier::DEC_OK ||
            dec != s.raw) fail("tier roundtrip failed " + s.id + "/" + dnames[di]);
        if (decode_tier_stream(s, s.layout, s.base[di], dec.data(), dec.size(), qntier::UNPACK_SIMD, di) != qntier::DEC_OK ||
            dec != s.raw) fail("tier-base roundtrip failed " + s.id + "/" + dnames[di]);
        if (decode_fast_stream(s, s.proto[di], dec.data(), dec.size(), qnfast::UNPACK_SIMD, di) != qnfast::DEC_OK ||
            dec != s.raw) fail("fastpath roundtrip failed " + s.id + "/" + dnames[di]);
        // Baseline-policy payload must equal the prototype stream for the same dict.
        const std::vector<uint8_t>& b = s.base[di];
        const std::vector<uint8_t>& pr = s.proto[di];
        bool same = b.size() == pr.size() && b.size() >= 32u &&
                    std::memcmp(b.data() + 32, pr.data() + 32, b.size() - 32) == 0;
        if (same) {
            for (size_t k = 0; k < 32; ++k) if (k != 16 && k != 17 && b[k] != pr[k]) same = false;
            const uint32_t pf = (uint32_t)pr[16] | ((uint32_t)pr[17] << 8);
            const uint32_t sf = (uint32_t)b[16] | ((uint32_t)b[17] << 8);
            if (sf != (pf | qntier::kFlagTiers)) same = false;
        }
        if (!same) std::printf("[warn] base payload differs from prototype %s/%s (%zu vs %zu)\n",
                                s.id.c_str(), dnames[di], b.size(), pr.size());
    }
    std::printf("[encode] %-24s raw=%zu tier bpp none=%.4f direct=%.4f fifo=%.4f | base none=%.4f | proto none=%.4f\n",
        s.id.c_str(), s.raw.size(),
        8.0 * (double)s.tier[0].size() / (double)s.pixels(),
        8.0 * (double)s.tier[1].size() / (double)s.pixels(),
        8.0 * (double)s.tier[2].size() / (double)s.pixels(),
        8.0 * (double)s.base[0].size() / (double)s.pixels(),
        8.0 * (double)s.proto[0].size() / (double)s.pixels());
    std::fflush(stdout);
}

void add_generated(std::vector<std::unique_ptr<Scenario>>& out, uint32_t dim) {
    const char* rgbs[3] = {"photo_3ch", "ui_3ch", "noise_3ch"};
    const char* yuvs[3] = {"photo", "ui", "noise"};
    const char* names[3] = {"photo", "ui", "noise"};
    const std::vector<qoipp_bench::image_spec> rspecs = qoipp_bench::image_specs();
    const std::vector<qoypp_bench::image_spec> yspecs = qoypp_bench::image_specs();
    for (int ci = 0; ci < 3; ++ci) {
        for (int fi = 0; fi < 3; ++fi) {
            std::unique_ptr<Scenario> s(new Scenario());
            s->content = names[ci];
            s->layout = fi;
            s->w = dim; s->h = dim;
            s->id = std::string(names[ci]) + "/" + layout_name(fi);
            if (fi == L_RGB24) {
                bool found = false;
                for (size_t i = 0; i < rspecs.size(); ++i) {
                    if (rspecs[i].id == rgbs[ci]) {
                        qoipp_bench::image_case img = qoipp_bench::generate_image(rspecs[i], dim);
                        s->raw.swap(img.pixels); found = true; break;
                    }
                }
                if (!found) fail("RGB generator spec not found");
            } else {
                bool found = false;
                for (size_t i = 0; i < yspecs.size(); ++i) {
                    if (yspecs[i].id == yuvs[ci]) {
                        const qoypp_bench::planar_image p = qoypp_bench::generate_planar(yspecs[i], dim, dim);
                        const qoypp_bench::layout_image li = qoypp_bench::make_layout_image(
                            p, fi == L_I420 ? qoypp_bench::layout_kind::yuv420p : qoypp_bench::layout_kind::nv12);
                        s->raw.clear();
                        s->raw.insert(s->raw.end(), li.y.begin(), li.y.end());
                        if (fi == L_I420) { s->raw.insert(s->raw.end(), li.u.begin(), li.u.end()); s->raw.insert(s->raw.end(), li.v.begin(), li.v.end()); }
                        else s->raw.insert(s->raw.end(), li.uv.begin(), li.uv.end());
                        found = true; break;
                    }
                }
                if (!found) fail("YUV generator spec not found");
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
        for (int fi = 0; fi < 3; ++fi) {
            const std::string path = dir + "/" + reals[ri].name + "_" + layout_name(fi) + ".raw";
            std::ifstream in(path.c_str(), std::ios::binary);
            if (!in) { if (fi == 0) break; continue; }
            std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            std::unique_ptr<Scenario> s(new Scenario());
            s->content = std::string("real-") + reals[ri].name;
            s->layout = fi; s->w = reals[ri].w; s->h = reals[ri].h;
            s->id = std::string("real/") + reals[ri].name + "/" + layout_name(fi);
            s->raw.assign(bytes.begin(), bytes.end());
            set_planes(*s);
            const size_t expect = fi == L_RGB24 ? (size_t)s->w * s->h * 3u
                                                : (size_t)s->w * s->h + 2u * (size_t)s->cw * s->ch;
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
enum OpKind { OP_MEMCPY = 0, OP_FAST_DECODE = 1, OP_TIER_DECODE = 2, OP_TIER_ENCODE = 3 };

struct Op {
    std::string name, group;
    int kind = OP_MEMCPY;
    int layout = L_RGB24;
    int unpack = qntier::UNPACK_SIMD;
    int dict = qntier::DICT_NONE;
    int policy = qntier::TIERS_FULL;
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
    std::vector<Sample> dec_samples, enc_samples;
    bool decode_capable = false, encode_capable = false;

    bool decode_once() {
        if (!decode_capable) return false;
        if (kind == OP_MEMCPY) { std::memcpy(dst, sc->raw.data(), sc->raw.size()); return true; }
        if (kind == OP_FAST_DECODE) {
            last_err = decode_fast_stream(*sc, *src, dst, dst_size, unpack, dict);
            return last_err == qnfast::DEC_OK;
        }
        last_err = decode_tier_stream(*sc, layout, *src, dst, dst_size, unpack, dict);
        return last_err == qntier::DEC_OK;
    }
    bool verify_decode() { return std::memcmp(dst, sc->raw.data(), sc->raw.size()) == 0; }
    bool encode_once() {
        if (!encode_capable) return false;
        size_t n = 0;
        int e;
        if (layout == L_RGB24) e = qntier::encode_rgb24(sc->raw.data(), sc->w, sc->h, out_buf.data(), out_buf.size(), &n, dict, policy);
        else if (layout == L_I420) e = qntier::encode_i420(sc->raw.data(), sc->w, sc->h, out_buf.data(), out_buf.size(), &n, dict, policy);
        else e = qntier::encode_nv12(sc->raw.data(), sc->w, sc->h, out_buf.data(), out_buf.size(), &n, dict, policy);
        out_size = n;
        last_err = e;
        return e == qntier::DEC_OK;
    }
    bool verify_encode() {
        const std::vector<uint8_t>& expect = policy == qntier::TIERS_FULL ? sc->tier[dict] : sc->base[dict];
        return out_size == expect.size() && std::memcmp(out_buf.data(), expect.data(), out_size) == 0;
    }
};

std::vector<std::unique_ptr<Op>> build_ops(Scenario& s, uint8_t* dst, size_t dst_size) {
    std::vector<std::unique_ptr<Op>> ops;
    const char* dnames[3] = {"none", "direct", "fifo"};
    {
        std::unique_ptr<Op> op(new Op());
        op->name = "memcpy"; op->group = "baseline"; op->kind = OP_MEMCPY; op->sc = &s;
        op->dst = dst; op->dst_size = dst_size; op->pixels = s.pixels(); op->input_bytes = s.raw.size();
        op->encoded_bytes = s.raw.size(); op->decode_capable = true;
        ops.push_back(std::move(op));
    }
    // fastpath baseline decoder on prototype baseline streams
    for (int di = 0; di < 3; ++di) {
        std::unique_ptr<Op> op(new Op());
        op->name = std::string("fast-simd-") + dnames[di];
        op->group = "fastpath-baseline"; op->kind = OP_FAST_DECODE; op->sc = &s; op->layout = s.layout;
        op->src = &s.proto[di]; op->dict = di; op->unpack = qnfast::UNPACK_SIMD;
        op->dst = dst; op->dst_size = dst_size; op->pixels = s.pixels(); op->input_bytes = s.raw.size();
        op->encoded_bytes = s.proto[di].size(); op->decode_capable = true;
        ops.push_back(std::move(op));
    }
    // tiers-fast decoders, full policy
    for (int ui = 0; ui < 3; ++ui) {
        for (int di = 0; di < 3; ++di) {
            std::unique_ptr<Op> op(new Op());
            op->name = std::string("tier-") + qntier::unpack_kind_name(ui) + "-" + dnames[di];
            op->group = "tiers-full"; op->kind = OP_TIER_DECODE; op->sc = &s; op->layout = s.layout;
            op->src = &s.tier[di]; op->dict = di; op->unpack = ui;
            op->dst = dst; op->dst_size = dst_size; op->pixels = s.pixels(); op->input_bytes = s.raw.size();
            op->encoded_bytes = s.tier[di].size(); op->decode_capable = true;
            ops.push_back(std::move(op));
        }
    }
    // tiers-fast baseline-policy (2/4 only) ablation, SIMD only, all dicts
    for (int di = 0; di < 3; ++di) {
        std::unique_ptr<Op> op(new Op());
        op->name = std::string("tier-base-simd-") + dnames[di];
        op->group = "tiers-2_4"; op->kind = OP_TIER_DECODE; op->sc = &s; op->layout = s.layout;
        op->src = &s.base[di]; op->dict = di; op->unpack = qntier::UNPACK_SIMD;
        op->dst = dst; op->dst_size = dst_size; op->pixels = s.pixels(); op->input_bytes = s.raw.size();
        op->encoded_bytes = s.base[di].size(); op->decode_capable = true;
        ops.push_back(std::move(op));
    }
    // tiers-fast encoders: full and 2/4 policies, all dicts
    for (int pi = 0; pi < 2; ++pi) {
        const int policy = pi == 0 ? qntier::TIERS_FULL : qntier::TIERS_2_4;
        for (int di = 0; di < 3; ++di) {
            std::unique_ptr<Op> op(new Op());
            op->name = std::string("tier-enc-") + (pi == 0 ? "" : "base-") + dnames[di];
            op->group = pi == 0 ? "tiers-encode-full" : "tiers-encode-2_4";
            op->kind = OP_TIER_ENCODE; op->sc = &s; op->layout = s.layout; op->dict = di; op->policy = policy;
            op->pixels = s.pixels(); op->input_bytes = s.raw.size();
            op->encoded_bytes = policy == qntier::TIERS_FULL ? s.tier[di].size() : s.base[di].size();
            op->out_buf.assign(s.raw.size() + s.raw.size() / 16u + 512u, 0);
            op->dst = dst; op->dst_size = dst_size;   // for potential verification decode
            op->encode_capable = true;
            ops.push_back(std::move(op));
        }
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
    std::fprintf(f, "{\"full_blocks\": %llu, \"run\": %llu, \"index\": %llu, \"t2\": %llu, \"t3\": %llu, \"t4\": %llu, \"t5\": %llu, \"t6\": %llu, \"raw\": %llu, \"tail_blocks\": %llu, \"tail_samples\": %llu}",
        (unsigned long long)t.full, (unsigned long long)t.run, (unsigned long long)t.index,
        (unsigned long long)t.t2, (unsigned long long)t.t3, (unsigned long long)t.t4, (unsigned long long)t.t5, (unsigned long long)t.t6,
        (unsigned long long)t.raw, (unsigned long long)t.tail_blocks, (unsigned long long)t.tail_samples);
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
    const char* dnames[3] = {"none", "direct", "fifo"};
    bool firsts = true;
    for (int kind = 0; kind < 3; ++kind) {
        for (int di = 0; di < 3; ++di) {
            const std::vector<uint8_t>& v = kind == 0 ? s.tier[di] : (kind == 1 ? s.base[di] : s.proto[di]);
            const TagStats& ts = kind == 0 ? s.tag_tier[di] : (kind == 1 ? s.tag_base[di] : s.tag_proto[di]);
            const char* kn = kind == 0 ? "tiers-full" : (kind == 1 ? "tiers-2_4" : "proto-baseline");
            std::fprintf(f, "%s      {\"label\": \"%s/%s\", \"stream\": \"%s\", \"dict\": \"%s\", \"bytes\": %zu, \"bpp\": %.6f, \"tags\": ",
                firsts ? "" : ",\n", kn, dnames[di], kn, dnames[di], v.size(), 8.0 * (double)v.size() / (double)s.pixels());
            emit_tag_stats(f, ts);
            std::fprintf(f, "}");
            firsts = false;
        }
    }
    std::fprintf(f, "\n    ],\n    \"ops\": [\n");
    for (size_t i = 0; i < ops.size(); ++i) {
        Op& op = *ops[i];
        const DirSummary ds = summarize(op.dec_samples, op.pixels, op.input_bytes, op.encoded_bytes);
        const DirSummary es = summarize(op.enc_samples, op.pixels, op.input_bytes, op.encoded_bytes);
        std::fprintf(f, "      {\"name\": \"%s\", \"group\": \"%s\", \"encoded_bytes\": %llu, \"bpp\": %.6f, \"input_bytes\": %zu, \"pixels\": %llu, \"dict\": \"%s\", \"unpack\": \"%s\", \"decode\": ",
            json_escape(op.name).c_str(), json_escape(op.group).c_str(), (unsigned long long)op.encoded_bytes,
            8.0 * (double)op.encoded_bytes / (double)op.pixels, op.input_bytes, (unsigned long long)op.pixels,
            op.kind == OP_FAST_DECODE || op.kind == OP_TIER_DECODE || op.kind == OP_TIER_ENCODE ? dnames[op.dict] : "-",
            op.kind == OP_FAST_DECODE ? "simd" : (op.kind == OP_TIER_DECODE ? qntier::unpack_kind_name(op.unpack) : "-"));
        if (ds.valid) emit_dir_json(f, ds, op.dec_samples); else std::fprintf(f, "null");
        std::fprintf(f, ", \"encode\": ");
        if (es.valid) emit_dir_json(f, es, op.enc_samples); else std::fprintf(f, "null");
        std::fprintf(f, "}%s\n", i + 1 < ops.size() ? "," : "");
    }
    std::fprintf(f, "    ]\n  }");
}

} // namespace

#ifndef QNT_BUILD_FLAGS
#define QNT_BUILD_FLAGS "unspecified"
#endif

int main(int argc, char** argv) {
    int samples = 25, warmup = 3, cpu = 1;
    uint32_t dim = 1024;
    std::string out_path = "research/qoi-next/tiers-fast/results/bench_tiers.json";
    std::string filters = "photo/nv12,photo/i420,ui/nv12,noise/nv12,real/win_img28/nv12,real/win_img28/i420,photo/rgb24,ui/rgb24,real/win_img28/rgb24";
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
    std::fprintf(f, "{\n  \"schema\": \"qoi-next-tiers-fast-v1\",\n");
    std::fprintf(f, "  \"generated_utc\": \"%s\",\n", start_utc.c_str());
    std::fprintf(f, "  \"host\": {\"cpu_model\": \"%s\", \"nproc\": %ld, \"kernel\": \"%s\"},\n",
        json_escape(cpu_model()).c_str(), sysconf(_SC_NPROCESSORS_ONLN),
        json_escape(trim_copy(read_small_file("/proc/sys/kernel/osrelease"))).c_str());
    std::fprintf(f, "  \"compiler\": \"%s\", \"build_flags\": \"%s\",\n", json_escape(compiler_string()).c_str(), json_escape(QNT_BUILD_FLAGS).c_str());
    std::fprintf(f, "  \"tsc_ghz\": %.5f, \"cpu_pinned\": %d, \"sched_getcpu_start\": %d,\n", tsc_ghz, cpu, pinned_cpu);
    std::fprintf(f, "  \"samples\": %d, \"warmup\": %d,\n", samples, warmup);
    std::fprintf(f, "  \"perf_counters\": \"perf_event_open per-thread: cycles, instructions, branch-instructions, branch-misses; exclude_kernel=1 exclude_hv=1; -1 means unavailable\",\n");
    std::fprintf(f, "  \"perf_available\": %s, \"perf_multiplexed\": %s,\n", perf_ok ? "true" : "false", perf.multiplexed ? "true" : "false");
    std::fprintf(f, "  \"loadavg_at_start\": \"%s\",\n", json_escape(load_start).c_str());
    std::fprintf(f, "  \"model_notes\": \"EXPERIMENT: flags bit10=0x400 tiers extension: DIFF2=0x01(4B) DIFF3=0x06(6B) DIFF4=0x02(8B) DIFF5=0x07(10B) DIFF6=0x08(12B) RAW=0x03(16B) RUN=0x00 INDEX=0x40..0x7F; 16-sample blocks; bpp and cycles/B use input (raw frame) bytes; bpp includes the 32-byte header\",\n");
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
        std::printf("[done] %-24s dec-load=%s enc-load=%s\n", s.id.c_str(), la0.c_str(), la1.c_str());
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
