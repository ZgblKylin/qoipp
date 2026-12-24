// QOI Next fast-path microbenchmark (C++14, WSL x86-64).
// Fixed-layout dedicated decoders are compared with the generic C99 prototype,
// qoipp/qoypp, LZ4 Frame, and memcpy on one pinned CPU.  Every timed sample is
// verified byte-for-byte against the raw frame; the harness also emits TSC and
// perf_event_open cycles/instructions for each sample.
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
#include "qn_hot_decode.hpp"
#include "qn_fast_encode.hpp"
#include "qoipp.hpp"
#include "qoypp.hpp"
#include "bench_image.hpp"
#include "qoypp_bench_image.hpp"
#include "lz4frame.h"

namespace {

void fail(const std::string& msg) {
    std::fprintf(stderr, "fastpath_bench: %s\n", msg.c_str());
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

std::string loadavg_string() {
    return trim_copy(read_small_file("/proc/loadavg"));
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

// ---------------------------------------------------------------------------
// perf_event_open per-thread counters (mirrors the bench workflow)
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
        for (int i = 0; i < NC; ++i) { if (fd[i] >= 0) ::close(fd[i]); fd[i] = -1; }
    }
    void start() {
        for (int i = 0; i < NC; ++i) {
            if (fd[i] >= 0) {
                ioctl(fd[i], PERF_EVENT_IOC_RESET, 0);
                ioctl(fd[i], PERF_EVENT_IOC_ENABLE, 0);
            }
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

// ---------------------------------------------------------------------------
// Scenarios and tag histogram
// ---------------------------------------------------------------------------
enum Layout { L_RGB24 = 0, L_I420 = 1, L_NV12 = 2 };
const char* layout_name(int l) { return l == L_RGB24 ? "rgb24" : (l == L_I420 ? "i420" : "nv12"); }

struct PlaneInfo { size_t offset; size_t bytes; size_t stride; };
struct TagStats {
    uint64_t full_blocks = 0, run = 0, index = 0, diff2 = 0, diff4 = 0, raw = 0;
    uint64_t tail_blocks = 0, tail_samples = 0;
};

struct Scenario {
    std::string id;
    std::string content;
    int layout = L_RGB24;
    uint32_t w = 0, h = 0, cw = 0, ch = 0;
    std::vector<uint8_t> raw;
    PlaneInfo planes[3];
    int nplanes = 0;
    std::vector<uint8_t> direct, fifo, none;
    size_t direct_size = 0, fifo_size = 0, none_size = 0;
    TagStats tags_direct, tags_fifo, tags_none;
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
        p += len;
        st.tail_blocks++; st.tail_samples += len;
        return;
    }
    if (p >= end) fail("tag scan: truncated tag");
    const uint8_t tag = *p++;
    st.full_blocks++;
    if (tag == 0x00u) { st.run++; return; }
    if (tag == 0x01u) { st.diff2++; p += 4; }
    else if (tag == 0x02u) { st.diff4++; p += 8; }
    else if (tag == 0x03u) { st.raw++; p += 16; }
    else if (tag >= 0x40u && tag < 0x80u) { st.index++; return; }
    else fail("tag scan: invalid tag " + std::to_string((int)tag));
    if (p > end) fail("tag scan: payload beyond end");
}

TagStats scan_stream(const uint8_t* src, size_t n, const Scenario& s) {
    TagStats st;
    if (n < 32u) fail("tag scan: short stream");
    const uint8_t* p = src + 32u;
    const uint8_t* end = src + n;
    if (s.layout == L_RGB24) {
        for (uint32_t y = 0; y < s.h; ++y) {
            for (uint32_t x = 0; x < s.w; x += 16u) {
                const uint32_t len = std::min(16u, s.w - x);
                for (int c = 0; c < 3; ++c) scan_block(p, end, len, st);
            }
        }
    } else {
        const uint32_t gh = (s.h + 1u) / 2u;
        for (uint32_t gy = 0; gy < gh; ++gy) {
            const uint32_t y0 = gy * 2u;
            const bool lower = y0 + 1u < s.h;
            for (uint32_t x = 0; x < s.w; x += 32u) {
                const uint32_t l0 = std::min(16u, s.w - x);
                const uint32_t x1 = x + 16u;
                const uint32_t l1 = x1 < s.w ? std::min(16u, s.w - x1) : 0u;
                scan_block(p, end, l0, st);
                if (l1) scan_block(p, end, l1, st);
                if (lower) {
                    scan_block(p, end, l0, st);
                    if (l1) scan_block(p, end, l1, st);
                }
            }
            for (uint32_t cx = 0; cx < s.cw; cx += 16u) {
                const uint32_t lc = std::min(16u, s.cw - cx);
                scan_block(p, end, lc, st);
                scan_block(p, end, lc, st);
            }
        }
    }
    if (p != end) fail("tag scan: trailing bytes");
    uint32_t total = (uint32_t)src[24] | ((uint32_t)src[25] << 8) | ((uint32_t)src[26] << 16) | ((uint32_t)src[27] << 24);
    if ((uint64_t)total != st.full_blocks) fail("tag scan: total_tags mismatch");
    return st;
}

void preencode(Scenario& s) {
    qn_options opt; qn_options_default(&opt);
    qn_desc d = make_qn_desc(s, s.raw.data(), opt);
    size_t bound = qn_encode_bound(&d);
    if (bound == 0) fail("qn_encode_bound failed for " + s.id);
    s.direct.assign(bound, 0xA5u);
    size_t n = 0;
    int e = qn_encode(&d, s.direct.data(), s.direct.size(), &n);
    if (e != QN_OK) fail("qn_encode direct failed for " + s.id + ": " + qn_error_str(e));
    s.direct.resize(n); s.direct_size = n;
    qn_options fo = opt; fo.dict = QN_DICT_FIFO;
    qn_desc df = make_qn_desc(s, s.raw.data(), fo);
    s.fifo.assign(bound + 64u, 0xA5u);
    size_t nf = 0;
    e = qn_encode(&df, s.fifo.data(), s.fifo.size(), &nf);
    if (e != QN_OK) fail("qn_encode fifo failed for " + s.id + ": " + qn_error_str(e));
    s.fifo.resize(nf); s.fifo_size = nf;
    qn_options no = opt; no.dict = QN_DICT_NONE;
    qn_desc dn = make_qn_desc(s, s.raw.data(), no);
    s.none.assign(bound + 64u, 0xA5u);
    size_t nn = 0;
    e = qn_encode(&dn, s.none.data(), s.none.size(), &nn);
    if (e != QN_OK) fail("qn_encode none failed for " + s.id + ": " + qn_error_str(e));
    s.none.resize(nn); s.none_size = nn;
    std::vector<uint8_t> dec(s.raw.size(), 0xCCu);
    const std::vector<uint8_t>* streams[3] = {&s.direct, &s.fifo, &s.none};
    const char* snames[3] = {"direct", "fifo", "none"};
    for (int k = 0; k < 3; ++k) {
        const std::vector<uint8_t>& bytes = *streams[k];
        qn_desc dd = make_qn_desc(s, dec.data(), opt);
        size_t consumed = 0;
        e = qn_decode(bytes.data(), bytes.size(), &dd, &consumed);
        if (e != QN_OK || consumed != bytes.size() || dec != s.raw)
            fail("prototype self-check failed for " + s.id + " " + snames[k]);
    }
    s.tags_direct = scan_stream(s.direct.data(), s.direct.size(), s);
    s.tags_fifo = scan_stream(s.fifo.data(), s.fifo.size(), s);
    s.tags_none = scan_stream(s.none.data(), s.none.size(), s);
    std::printf("[encode] %-24s raw=%zu bpp: direct=%.3f fifo=%.3f none=%.3f idx=%llu/%llu\n",
        s.id.c_str(), s.raw.size(), 8.0 * (double)s.direct_size / (double)s.pixels(),
        s.fifo_size ? 8.0 * (double)s.fifo_size / (double)s.pixels() : 0.0,
        8.0 * (double)s.none_size / (double)s.pixels(),
        (unsigned long long)s.tags_direct.index, (unsigned long long)s.tags_direct.full_blocks);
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
                        s->raw.swap(img.pixels);
                        found = true;
                        break;
                    }
                }
                if (!found) fail("RGB generator spec not found");
            } else {
                bool found = false;
                for (size_t i = 0; i < yspecs.size(); ++i) {
                    if (yspecs[i].id == yuvs[ci]) {
                        const qoypp_bench::planar_image p = qoypp_bench::generate_planar(yspecs[i], dim, dim);
                        const qoypp_bench::layout_kind lk = fi == L_I420 ? qoypp_bench::layout_kind::yuv420p : qoypp_bench::layout_kind::nv12;
                        const qoypp_bench::layout_image li = qoypp_bench::make_layout_image(p, lk);
                        s->raw.clear();
                        s->raw.insert(s->raw.end(), li.y.begin(), li.y.end());
                        if (fi == L_I420) {
                            s->raw.insert(s->raw.end(), li.u.begin(), li.u.end());
                            s->raw.insert(s->raw.end(), li.v.begin(), li.v.end());
                        } else {
                            s->raw.insert(s->raw.end(), li.uv.begin(), li.uv.end());
                        }
                        found = true;
                        break;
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
            size_t expect = fi == L_RGB24 ? (size_t)s->w * s->h * 3u : (size_t)s->w * s->h + 2u * (size_t)s->cw * s->ch;
            if (s->raw.size() != expect) fail("real raw size mismatch: " + path);
            out.push_back(std::move(s));
            any = true;
        }
    }
    return any;
}

// ---------------------------------------------------------------------------
// Operations
// ---------------------------------------------------------------------------
struct Sample {
    double ns = 0;
    uint64_t tsc = 0;
    long long cycles = -1, instr = -1, branches = -1, misses = -1;
};

struct Op {
    std::string name;
    std::string group;
    uint64_t pixels = 0;
    size_t input_bytes = 0;
    uint64_t encoded_bytes = 0;
    bool supports_encode = false;
    bool supports_decode = true;
    std::vector<Sample> dec_samples, enc_samples;
    virtual ~Op() {}
    virtual bool decode_once() = 0;
    virtual bool verify_decode() = 0;
    virtual bool encode_once() { return false; }
    virtual bool verify_encode() { return false; }
};

struct MemcpyOp : Op {
    const uint8_t* raw;
    size_t raw_size;
    uint8_t* dst;
    std::vector<uint8_t> enc;
    MemcpyOp(const Scenario& s, uint8_t* d) : raw(s.raw.data()), raw_size(s.raw.size()), dst(d), enc(s.raw.size(), 0) {
        name = "memcpy"; group = "baseline";
        pixels = s.pixels(); input_bytes = raw_size; encoded_bytes = raw_size; supports_encode = true;
    }
    bool decode_once() override { std::memcpy(dst, raw, raw_size); return true; }
    bool verify_decode() override { return std::memcmp(dst, raw, raw_size) == 0; }
    bool encode_once() override { std::memcpy(enc.data(), raw, raw_size); return true; }
    bool verify_encode() override { return std::memcmp(enc.data(), raw, raw_size) == 0; }
};

struct Lz4Op : Op {
    const Scenario* sc;
    uint8_t* dst;
    size_t dst_size;
    LZ4F_preferences_t prefs;
    LZ4F_cctx* cctx = nullptr;
    LZ4F_dctx* dctx = nullptr;
    std::vector<uint8_t> comp;
    size_t comp_size = 0;
    Lz4Op(const Scenario& s, uint8_t* d) : sc(&s), dst(d), dst_size(s.raw.size()) {
        name = "LZ4"; group = "baseline"; pixels = s.pixels(); input_bytes = s.raw.size(); supports_encode = true;
        std::memset(&prefs, 0, sizeof prefs);
        prefs.frameInfo.blockSizeID = LZ4F_max64KB;
        prefs.frameInfo.blockMode = LZ4F_blockLinked;
        prefs.frameInfo.contentChecksumFlag = LZ4F_noContentChecksum;
        prefs.compressionLevel = 0;
        prefs.autoFlush = 0;
        comp.assign(LZ4F_compressFrameBound(s.raw.size(), &prefs), 0);
        if (LZ4F_isError(LZ4F_createCompressionContext(&cctx, LZ4F_VERSION))) fail("LZ4F create cctx");
        if (LZ4F_isError(LZ4F_createDecompressionContext(&dctx, LZ4F_VERSION))) fail("LZ4F create dctx");
        if (!encode_once() || !decode_once() || !verify_decode()) fail("LZ4 self-check failed for " + s.id);
    }
    ~Lz4Op() override {
        if (dctx) LZ4F_freeDecompressionContext(dctx);
        if (cctx) LZ4F_freeCompressionContext(cctx);
    }
    bool encode_once() override {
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
    bool decode_once() override {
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
    bool verify_decode() override { return std::memcmp(dst, sc->raw.data(), sc->raw.size()) == 0; }
    bool verify_encode() override { return decode_once() && verify_decode(); }
};

struct QoippOp : Op {
    const Scenario* sc;
    qoipp::desc desc;
    uint8_t* dst;
    std::vector<uint8_t> out;
    size_t enc_size = 0;
    QoippOp(const Scenario& s, uint8_t* d) : sc(&s), dst(d) {
        name = "qoipp"; group = "baseline"; pixels = s.pixels(); input_bytes = s.raw.size(); supports_encode = true;
        std::memset(&desc, 0, sizeof desc);
        desc.width = s.w; desc.height = s.h; desc.channels = 3; desc.colorspace = qoipp::srgb;
        const qoipp::result bound = qoipp::encode_bound(desc);
        if (bound.ec != qoipp::error::ok || bound.size == 0) fail("qoipp encode_bound failed");
        out.assign((size_t)bound.size, 0);
        if (!encode_once() || !decode_once() || !verify_decode()) fail("qoipp self-check failed for " + s.id);
    }
    bool encode_once() override {
        const qoipp::result r = qoipp::encode(desc,
            qoipp::bytes_view{sc->raw.data(), sc->raw.size()},
            qoipp::byte_buffer{out.data(), out.size()});
        if (r.ec != qoipp::error::ok || r.size > out.size()) return false;
        enc_size = (size_t)r.size; encoded_bytes = r.size;
        return true;
    }
    bool decode_once() override {
        qoipp::desc d;
        std::memset(&d, 0, sizeof d);
        const qoipp::result r = qoipp::decode(qoipp::bytes_view{out.data(), enc_size}, d,
            qoipp::byte_buffer{dst, sc->raw.size()}, 0);
        return r.ec == qoipp::error::ok && r.size == sc->raw.size();
    }
    bool verify_decode() override { return std::memcmp(dst, sc->raw.data(), sc->raw.size()) == 0; }
    bool verify_encode() override { return decode_once() && verify_decode(); }
};

struct QoyppOp : Op {
    const Scenario* sc;
    qoypp::desc desc;
    uint8_t* dst;
    std::vector<uint8_t> out;
    size_t enc_size = 0;
    QoyppOp(const Scenario& s, uint8_t* d) : sc(&s), dst(d) {
        const bool i420 = s.layout == L_I420;
        name = "qoypp"; group = "baseline"; pixels = s.pixels(); input_bytes = s.raw.size(); supports_encode = true;
        std::memset(&desc, 0, sizeof desc);
        desc.width = s.w; desc.height = s.h; desc.colorspace = qoypp::srgb;
        desc.format = i420 ? qoypp::yuv420p : qoypp::nv12;
        const qoypp::result bound = qoypp::encode_bound(desc);
        if (bound.ec != qoypp::error::ok || bound.size == 0) fail("qoypp encode_bound failed");
        out.assign((size_t)bound.size, 0);
        if (!encode_once() || !decode_once() || !verify_decode()) fail("qoypp self-check failed for " + s.id);
    }
    qoypp::bytes_view bv(int plane) const {
        return qoypp::bytes_view{sc->raw.data() + sc->planes[plane].offset, sc->planes[plane].bytes};
    }
    qoypp::byte_buffer bb(int plane) const {
        return qoypp::byte_buffer{dst + sc->planes[plane].offset, sc->planes[plane].bytes};
    }
    bool encode_once() override {
        qoypp::byte_buffer ob{out.data(), out.size()};
        qoypp::result r;
        if (sc->layout == L_I420) r = qoypp::encode(desc, bv(0), bv(1), bv(2), ob);
        else r = qoypp::encode(desc, bv(0), bv(1), ob);
        if (r.ec != qoypp::error::ok || r.size > out.size()) return false;
        enc_size = (size_t)r.size; encoded_bytes = r.size;
        return true;
    }
    bool decode_once() override {
        qoypp::desc d;
        std::memset(&d, 0, sizeof d);
        qoypp::result r;
        if (sc->layout == L_I420) r = qoypp::decode(qoypp::bytes_view{out.data(), enc_size}, d, bb(0), bb(1), bb(2));
        else r = qoypp::decode(qoypp::bytes_view{out.data(), enc_size}, d, bb(0), bb(1));
        return r.ec == qoypp::error::ok && r.size == sc->raw.size();
    }
    bool verify_decode() override { return std::memcmp(dst, sc->raw.data(), sc->raw.size()) == 0; }
    bool verify_encode() override { return decode_once() && verify_decode(); }
};

struct ProtoOp : Op {
    const Scenario* sc;
    uint8_t* dst;
    qn_options opt;
    qn_desc enc_desc, dec_desc;
    std::vector<uint8_t> out;
    size_t enc_size = 0;
    ProtoOp(const Scenario& s, uint8_t* d) : sc(&s), dst(d) {
        name = "proto-default"; group = "proto"; pixels = s.pixels(); input_bytes = s.raw.size(); supports_encode = true;
        qn_options_default(&opt);
        enc_desc = make_qn_desc(s, const_cast<uint8_t*>(s.raw.data()), opt);
        dec_desc = make_qn_desc(s, d, opt);
        const size_t bound = qn_encode_bound(&enc_desc);
        if (bound == 0) fail("proto encode_bound failed");
        out.assign(bound, 0);
        if (!encode_once() || !decode_once() || !verify_decode()) fail("proto self-check failed for " + s.id);
    }
    bool encode_once() override {
        size_t n = 0;
        int e = qn_encode(&enc_desc, out.data(), out.size(), &n);
        if (e != QN_OK) return false;
        enc_size = n; encoded_bytes = n;
        return true;
    }
    bool decode_once() override {
        qn_desc dd = dec_desc;
        size_t consumed = 0;
        int e = qn_decode(out.data(), enc_size, &dd, &consumed);
        return e == QN_OK && consumed == enc_size;
    }
    bool verify_decode() override { return std::memcmp(dst, sc->raw.data(), sc->raw.size()) == 0; }
    bool verify_encode() override { return decode_once() && verify_decode(); }
};

struct ProtoSwarOp : Op {
    const Scenario* sc;
    uint8_t* dst;
    qn_desc dec_desc;
    bool decode_once() override {
        qn_desc dd = dec_desc;
        dd.options.swar = 1;
        size_t consumed = 0;
        int e = qn_decode(sc->direct.data(), sc->direct.size(), &dd, &consumed);
        return e == QN_OK && consumed == sc->direct.size();
    }
    bool verify_decode() override { return std::memcmp(dst, sc->raw.data(), sc->raw.size()) == 0; }
    ProtoSwarOp(const Scenario& s, uint8_t* d) : sc(&s), dst(d) {
        name = "proto-swar"; group = "proto"; pixels = s.pixels(); input_bytes = s.raw.size();
        encoded_bytes = s.direct.size(); supports_encode = false;
        qn_options opt; qn_options_default(&opt);
        dec_desc = make_qn_desc(s, d, opt);
    }
};

struct FastDecodeOp : Op {
    const Scenario* sc;
    uint8_t* dst;
    size_t dst_size;
    const uint8_t* src;
    size_t src_size;
    int unpack, dict;
    int last_err = 0;
    FastDecodeOp(const std::string& nm, const std::string& grp, const Scenario& s, uint8_t* d, size_t ds,
                 const uint8_t* srcp, size_t sn, int u, int dk)
        : sc(&s), dst(d), dst_size(ds), src(srcp), src_size(sn), unpack(u), dict(dk) {
        name = nm; group = grp; pixels = s.pixels(); input_bytes = s.raw.size(); encoded_bytes = sn; supports_encode = false;
    }
    bool decode_once() override {
        if (sc->layout == L_RGB24) last_err = qnfast::decode_rgb24(src, src_size, dst, dst_size, sc->w, sc->h, unpack, dict);
        else if (sc->layout == L_I420) last_err = qnfast::decode_i420(src, src_size, dst, dst_size, sc->w, sc->h, unpack, dict);
        else last_err = qnfast::decode_nv12(src, src_size, dst, dst_size, sc->w, sc->h, unpack, dict);
        return last_err == qnfast::DEC_OK;
    }
    bool verify_decode() override { return std::memcmp(dst, sc->raw.data(), sc->raw.size()) == 0; }
};

struct HotDecodeOp : Op {
    const Scenario* sc;
    uint8_t* dst;
    size_t dst_size;
    const uint8_t* src;
    size_t src_size;
    int unpack, dict;
    int last_err = 0;
    HotDecodeOp(const std::string& nm, const std::string& grp, const Scenario& s, uint8_t* d, size_t ds,
                const uint8_t* srcp, size_t sn, int u, int dk)
        : sc(&s), dst(d), dst_size(ds), src(srcp), src_size(sn), unpack(u), dict(dk) {
        name = nm; group = grp; pixels = s.pixels(); input_bytes = s.raw.size(); encoded_bytes = sn; supports_encode = false;
    }
    bool decode_once() override {
        if (sc->layout == L_RGB24) last_err = qnhot::decode_rgb24(src, src_size, dst, dst_size, sc->w, sc->h, unpack, dict);
        else if (sc->layout == L_I420) last_err = qnhot::decode_i420(src, src_size, dst, dst_size, sc->w, sc->h, unpack, dict);
        else last_err = qnhot::decode_nv12(src, src_size, dst, dst_size, sc->w, sc->h, unpack, dict);
        return last_err == qnhot::DEC_OK;
    }
    bool verify_decode() override { return std::memcmp(dst, sc->raw.data(), sc->raw.size()) == 0; }
};

struct FastEncodeOp : Op {
    const Scenario* sc;
    uint8_t* dst;
    size_t dst_size;
    int dict;
    std::vector<uint8_t> out;
    size_t out_size = 0;
    FastEncodeOp(const std::string& nm, const Scenario& s, uint8_t* d, size_t ds, int dk)
        : sc(&s), dst(d), dst_size(ds), dict(dk) {
        name = nm; group = "fast-encode"; pixels = s.pixels(); input_bytes = s.raw.size();
        supports_encode = true; supports_decode = false;
        out.assign(s.raw.size() + s.raw.size() / 16u + 128u, 0);
        if (!encode_once()) fail("fast encode failed for " + s.id + " " + nm);
        const std::vector<uint8_t>& ref = (dk == qnfast::DICT_DIRECT) ? s.direct : s.none;
        if (out_size != ref.size() || std::memcmp(out.data(), ref.data(), out_size) != 0)
            fail("fast encoder is not bit-exact with prototype for " + s.id + " " + nm);
        if (!verify_encode()) fail("fast encode self-check decode failed for " + s.id + " " + nm);
    }
    bool decode_once() override { return false; }
    bool verify_decode() override { return false; }
    bool encode_once() override {
        size_t n = 0;
        int e;
        if (sc->layout == L_RGB24) e = qnfast::encode_rgb24(sc->raw.data(), sc->w, sc->h, out.data(), out.size(), &n, dict);
        else if (sc->layout == L_I420) e = qnfast::encode_i420(sc->raw.data(), sc->w, sc->h, out.data(), out.size(), &n, dict);
        else e = qnfast::encode_nv12(sc->raw.data(), sc->w, sc->h, out.data(), out.size(), &n, dict);
        if (e != qnfast::DEC_OK) return false;
        out_size = n; encoded_bytes = n;
        return true;
    }
    bool verify_encode() override {
        int e;
        if (sc->layout == L_RGB24) e = qnfast::decode_rgb24(out.data(), out_size, dst, dst_size, sc->w, sc->h, qnfast::UNPACK_SIMD, dict);
        else if (sc->layout == L_I420) e = qnfast::decode_i420(out.data(), out_size, dst, dst_size, sc->w, sc->h, qnfast::UNPACK_SIMD, dict);
        else e = qnfast::decode_nv12(out.data(), out_size, dst, dst_size, sc->w, sc->h, qnfast::UNPACK_SIMD, dict);
        return e == qnfast::DEC_OK && std::memcmp(dst, sc->raw.data(), sc->raw.size()) == 0;
    }
};

std::vector<std::unique_ptr<Op>> build_ops(Scenario& s, uint8_t* dst, size_t dst_size) {
    std::vector<std::unique_ptr<Op>> ops;
    ops.emplace_back(new MemcpyOp(s, dst));
    ops.emplace_back(new Lz4Op(s, dst));
    if (s.layout == L_RGB24) ops.emplace_back(new QoippOp(s, dst));
    else ops.emplace_back(new QoyppOp(s, dst));
    if (s.id.compare(0, 5, "real/") != 0) {
        ops.emplace_back(new ProtoOp(s, dst));
        ops.emplace_back(new ProtoSwarOp(s, dst));
    }
    // Same-run old fastpath baseline (SIMD only) and the new hot decoder (SIMD),
    // both over the same three dictionary streams.
    const char* dict_suffix[3] = {"direct", "fifo", "none"};
    const int dict_kind[3] = {qnfast::DICT_DIRECT, qnfast::DICT_FIFO, qnfast::DICT_NONE};
    for (int di = 0; di < 3; ++di) {
        const std::vector<uint8_t>* stream = di == 0 ? &s.direct : (di == 1 ? &s.fifo : &s.none);
        std::string nm = std::string("fast-simd-") + dict_suffix[di];
        ops.emplace_back(new FastDecodeOp(nm, std::string("fast-") + dict_suffix[di], s, dst, dst_size,
                                          stream->data(), stream->size(), qnfast::UNPACK_SIMD, dict_kind[di]));
    }
    for (int di = 0; di < 3; ++di) {
        const std::vector<uint8_t>* stream = di == 0 ? &s.direct : (di == 1 ? &s.fifo : &s.none);
        std::string nm = std::string("hot-simd-") + dict_suffix[di];
        ops.emplace_back(new HotDecodeOp(nm, std::string("hot-") + dict_suffix[di], s, dst, dst_size,
                                         stream->data(), stream->size(), qnhot::UNPACK_SIMD, dict_kind[di]));
    }
    ops.emplace_back(new FastEncodeOp("fast-enc-direct", s, dst, dst_size, qnfast::DICT_DIRECT));
    ops.emplace_back(new FastEncodeOp("fast-enc-none", s, dst, dst_size, qnfast::DICT_NONE));
    return ops;
}

// ---------------------------------------------------------------------------
// Measurement and JSON summary
// ---------------------------------------------------------------------------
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
    for (size_t i = 0; i < ops.size(); ++i) {
        const bool ok = encode_dir ? ops[i]->supports_encode : ops[i]->supports_decode;
        if (ok) list.push_back(ops[i].get());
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
            if (encode_dir) list[i]->enc_samples.push_back(sm);
            else list[i]->dec_samples.push_back(sm);
        }
    }
}

struct DirSummary {
    bool valid = false;
    size_t samples = 0;
    double median_ns = 0, min_ns = 0, p5_ns = 0, p95_ns = 0, max_ns = 0, mpps = 0;
    double median_tsc = 0, median_cycles = -1, median_instr = -1, median_branches = -1, median_misses = -1;
    double tsc_per_input_byte = 0, hw_cycles_per_input_byte = -1, instr_per_input_byte = -1;
    double branches_per_input_byte = -1, misses_per_input_byte = -1;
    double tsc_per_stream_byte = 0, hw_cycles_per_stream_byte = -1, instr_per_stream_byte = -1;
};

double median_of(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    return median_sorted(v);
}

DirSummary summarize(const Op& op, bool encode_dir) {
    DirSummary r;
    const std::vector<Sample>& v = encode_dir ? op.enc_samples : op.dec_samples;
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
    r.mpps = r.median_ns > 0 ? ((double)op.pixels / (r.median_ns * 1e-9)) / 1e6 : 0.0;
    r.median_tsc = median_of(tsc);
    const double inb = op.input_bytes ? (double)op.input_bytes : 1.0;
    const double stb = op.encoded_bytes ? (double)op.encoded_bytes : inb;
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
    std::fprintf(f, "], \"samples_branches\": [");
    for (size_t i = 0; i < v.size(); ++i) std::fprintf(f, "%s%lld", i ? ", " : "", v[i].branches);
    std::fprintf(f, "], \"samples_branch_misses\": [");
    for (size_t i = 0; i < v.size(); ++i) std::fprintf(f, "%s%lld", i ? ", " : "", v[i].misses);
    std::fprintf(f, "]}");
}

void emit_tag_stats(FILE* f, const TagStats& t) {
    std::fprintf(f, "{\"full_blocks\": %llu, \"run\": %llu, \"index\": %llu, \"diff2\": %llu, \"diff4\": %llu, \"raw\": %llu, \"tail_blocks\": %llu, \"tail_samples\": %llu}",
        (unsigned long long)t.full_blocks, (unsigned long long)t.run, (unsigned long long)t.index,
        (unsigned long long)t.diff2, (unsigned long long)t.diff4, (unsigned long long)t.raw,
        (unsigned long long)t.tail_blocks, (unsigned long long)t.tail_samples);
}

void emit_scenario(FILE* f, Scenario& s, std::vector<std::unique_ptr<Op>>& ops,
                   const std::string& la_dec_b, const std::string& la_dec_a,
                   const std::string& la_enc_b, const std::string& la_enc_a) {
    std::fprintf(f, "  {\n    \"id\": \"%s\", \"content\": \"%s\", \"layout\": \"%s\", \"width\": %u, \"height\": %u, \"cw\": %u, \"ch\": %u,\n",
        json_escape(s.id).c_str(), json_escape(s.content).c_str(), layout_name(s.layout), s.w, s.h, s.cw, s.ch);
    std::fprintf(f, "    \"input_bytes\": %zu, \"pixels\": %llu, \"encoded_bytes\": %zu, \"bps\": %.4f,\n",
        s.raw.size(), (unsigned long long)s.pixels(), s.direct_size, 8.0 * (double)s.direct_size / (double)s.pixels());
    std::fprintf(f, "    \"fifo_encoded_bytes\": %zu, \"fifo_bps\": %.4f,\n", s.fifo_size, 8.0 * (double)s.fifo_size / (double)s.pixels());
    std::fprintf(f, "    \"none_encoded_bytes\": %zu, \"none_bps\": %.4f,\n", s.none_size, 8.0 * (double)s.none_size / (double)s.pixels());
    std::fprintf(f, "    \"tags_direct\": "); emit_tag_stats(f, s.tags_direct);
    std::fprintf(f, ",\n    \"tags_fifo\": "); emit_tag_stats(f, s.tags_fifo);
    std::fprintf(f, ",\n    \"tags_none\": "); emit_tag_stats(f, s.tags_none);
    std::fprintf(f, ",\n    \"loadavg_before_decode\": \"%s\", \"loadavg_after_decode\": \"%s\", \"loadavg_before_encode\": \"%s\", \"loadavg_after_encode\": \"%s\",\n",
        json_escape(la_dec_b).c_str(), json_escape(la_dec_a).c_str(), json_escape(la_enc_b).c_str(), json_escape(la_enc_a).c_str());
    std::fprintf(f, "    \"ops\": [\n");
    for (size_t i = 0; i < ops.size(); ++i) {
        Op& op = *ops[i];
        const DirSummary ds = summarize(op, false);
        const DirSummary es = summarize(op, true);
        const double bpp = op.pixels ? 8.0 * (double)op.encoded_bytes / (double)op.pixels : 0.0;
        std::fprintf(f, "      {\"name\": \"%s\", \"group\": \"%s\", \"encoded_bytes\": %llu, \"bps\": %.4f, \"input_bytes\": %zu, \"pixels\": %llu, \"decode\": ",
            json_escape(op.name).c_str(), json_escape(op.group).c_str(), (unsigned long long)op.encoded_bytes, bpp, op.input_bytes, (unsigned long long)op.pixels);
        if (ds.valid) emit_dir_json(f, ds, op.dec_samples); else std::fprintf(f, "null");
        std::fprintf(f, ", \"encode\": ");
        if (es.valid) emit_dir_json(f, es, op.enc_samples); else std::fprintf(f, "null");
        std::fprintf(f, "}%s\n", i + 1 < ops.size() ? "," : "");
    }
    std::fprintf(f, "    ]\n  }");
}

void print_progress(const std::vector<std::unique_ptr<Op>>& ops) {
    const char* names[] = {"memcpy", "LZ4", "qoipp", "qoypp", "proto-default", "fast-simd-direct", "fast-simd-fifo", "fast-simd-none", "hot-simd-direct", "hot-simd-fifo", "hot-simd-none", "fast-enc-direct", "fast-enc-none"};
    for (size_t k = 0; k < sizeof(names) / sizeof(names[0]); ++k) {
        for (size_t i = 0; i < ops.size(); ++i) {
            if (ops[i]->name != names[k]) continue;
            const DirSummary ds = summarize(*ops[i], false);
            const DirSummary es = summarize(*ops[i], true);
            std::printf("    %-20s dec=%9.1f MP/s (%7.3f cyc/B %6.2f instr/B)  enc=%9s\n",
                ops[i]->name.c_str(), ds.mpps, ds.tsc_per_input_byte, ds.instr_per_input_byte,
                es.valid ? (std::to_string((long long)(es.mpps * 10.0 + 0.5) / 10.0) + " MP/s").c_str() : "-");
            break;
        }
    }
    std::fflush(stdout);
}

} // namespace

#ifndef QNF_BUILD_FLAGS
#define QNF_BUILD_FLAGS "unspecified"
#endif

int main(int argc, char** argv) {
    int samples = 25, warmup = 3, cpu = 1;
    uint32_t dim = 1024;
    std::string out_path = "research/qoi-next/hotpath/results/hotpath_bench.json";
    std::string filters = "photo/nv12,photo/i420,ui/nv12,noise/nv12,real/win_img28/nv12,real/win_img28/i420,real/win_img0/nv12";
    std::string real_dir = "bin/qoi-next-research/data/real";
    bool with_real = true;
    bool do_encode = true;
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
        else if (a == "--no-encode") do_encode = false;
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
        for (size_t i = 0; i < toks.size(); ++i) {
            if (s.id.compare(0, toks[i].size(), toks[i]) == 0) return true;
        }
        return false;
    };

    PerfCounters perf;
    perf.open();
    const bool perf_ok = perf.fd[0] >= 0;
    const std::string tmp_path = out_path + ".tmp";
    FILE* f = std::fopen(tmp_path.c_str(), "wb");
    if (!f) fail("cannot write " + tmp_path);
    std::fprintf(f, "{\n  \"schema\": \"qoi-next-hotpath-v1\",\n");
    std::fprintf(f, "  \"generated_utc\": \"%s\",\n", start_utc.c_str());
    std::fprintf(f, "  \"host\": {\"cpu_model\": \"%s\", \"nproc\": %ld, \"kernel\": \"%s\"},\n",
        json_escape(cpu_model()).c_str(), sysconf(_SC_NPROCESSORS_ONLN), json_escape(trim_copy(read_small_file("/proc/sys/kernel/osrelease"))).c_str());
    std::fprintf(f, "  \"compiler\": \"%s\", \"build_flags\": \"%s\",\n", json_escape(compiler_string()).c_str(), json_escape(QNF_BUILD_FLAGS).c_str());
    std::fprintf(f, "  \"tsc_ghz\": %.5f, \"cpu_pinned\": %d, \"sched_getcpu_start\": %d,\n", tsc_ghz, cpu, pinned_cpu);
    std::fprintf(f, "  \"samples\": %d, \"warmup\": %d,\n", samples, warmup);
    std::fprintf(f, "  \"perf_counters\": \"perf_event_open per-thread: cycles, instructions, branch-instructions, branch-misses; exclude_kernel=1 exclude_hv=1; -1 means unavailable\",\n");
    std::fprintf(f, "  \"perf_available\": %s,\n", perf_ok ? "true" : "false");
    std::fprintf(f, "  \"loadavg_at_start\": \"%s\",\n", json_escape(load_start).c_str());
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
        if (do_encode) measure_ops(ops, samples, warmup, perf, true);
        const std::string la2 = loadavg_string();
        std::printf("[done] %-24s dec-load=%s enc-load=%s\n", s.id.c_str(), la0.c_str(), la1.c_str());
        print_progress(ops);
        if (!first) std::fprintf(f, ",\n");
        first = false;
        emit_scenario(f, s, ops, la0, la1, la1, la2);
        ran++;
        std::fflush(f);
    }
    if (ran == 0) fail("no scenarios selected");
    const std::string load_end = loadavg_string();
    std::fprintf(f, "\n  ],\n  \"perf_multiplexed\": %s,\n", perf.multiplexed ? "true" : "false");
    std::fprintf(f, "  \"loadavg_at_end\": \"%s\",\n", json_escape(load_end).c_str());
    std::fprintf(f, "  \"sched_getcpu_end\": %d,\n", sched_getcpu());
    std::fprintf(f, "  \"finished_utc\": \"%s\"\n}\n", utc_now().c_str());
    std::fclose(f);
    perf.close_all();
    if (std::rename(tmp_path.c_str(), out_path.c_str()) != 0) fail("rename failed");
    std::printf("[written] %s (%d scenarios, loadavg %s -> %s)\n", out_path.c_str(), ran, load_start.c_str(), load_end.c_str());
    return 0;
}