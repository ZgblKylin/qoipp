// QOI Next dict-tiers benchmark (C++14, WSL x86-64, pinned CPU).
// One program measures encode and decode for the same seven streams under BOTH
// tier policies {2,4} and {2,4,5} per scenario: none, direct-fnv, direct-fast,
// fifo-linear, fifo-h128, fifo-h256, fifo-h256x2 (14 streams, 28 ops).
// Every timed sample is verified (decode == raw frame; encode == pre-encoded
// byte stream).  perf_event_open records hardware cycles, instructions,
// branches and branch misses per sample.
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
#include "qn_dt_encode.hpp"
#include "qn_dt_decode.hpp"
#include "qn_sp_decode.hpp"
#include "qoypp_bench_image.hpp"

namespace {

void fail(const std::string& msg) {
    std::fprintf(stderr, "dict_tiers_bench: %s\n", msg.c_str());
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
void pin_cpu(int cpu) {
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    if (sched_getaffinity(0, sizeof allowed, &allowed) != 0) fail("sched_getaffinity failed");
    if (cpu < 0 || cpu >= CPU_SETSIZE || !CPU_ISSET(cpu, &allowed)) fail("CPU not allowed: " + std::to_string(cpu));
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
    void close_all() { for (int i = 0; i < NC; ++i) { if (fd[i] >= 0) ::close(fd[i]); fd[i] = -1; } }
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

// ---------------------------------------------------------------------------
// Scenarios and streams
// ---------------------------------------------------------------------------
struct StreamDef { const char* key; int dict; int fidx; int policy; };
#define QNDT_STREAMS_FOR(POL) \
    {"none", qndt::DICT_NONE, qndt::FIFO_LINEAR, POL}, \
    {"direct-fnv", qndt::DICT_DIRECT_FNV, qndt::FIFO_LINEAR, POL}, \
    {"direct-fast", qndt::DICT_DIRECT_FAST, qndt::FIFO_LINEAR, POL}, \
    {"fifo-linear", qndt::DICT_FIFO, qndt::FIFO_LINEAR, POL}, \
    {"fifo-h128", qndt::DICT_FIFO, qndt::FIFO_HASH128, POL}, \
    {"fifo-h256", qndt::DICT_FIFO, qndt::FIFO_HASH256, POL}, \
    {"fifo-h256x2", qndt::DICT_FIFO, qndt::FIFO_HASH256_2WAY, POL}
static const StreamDef kStreams[] = {
    QNDT_STREAMS_FOR(qndt::POLICY_2_4_5),
    QNDT_STREAMS_FOR(qndt::POLICY_2_4),
};
#undef QNDT_STREAMS_FOR
const int kNumStreams = (int)(sizeof(kStreams) / sizeof(kStreams[0]));
std::string stream_label(const StreamDef& sd) {
    return std::string(qndt::policy_name(sd.policy)) + "/" + sd.key;
}

struct Scenario {
    std::string id, kind, layout;
    uint32_t w = 0, h = 0;
    bool nv12 = true;
    std::vector<uint8_t> raw;
    std::vector<uint8_t> streams[kNumStreams];
    qndt::EncStats stats[kNumStreams];
    uint64_t pixels() const { return (uint64_t)w * h; }
};

std::vector<uint8_t> generate_420_raw(const char* content, bool nv12, uint32_t dim) {
    const std::vector<qoypp_bench::image_spec> specs = qoypp_bench::image_specs();
    for (size_t i = 0; i < specs.size(); ++i) {
        if (specs[i].id != content) continue;
        const qoypp_bench::planar_image p = qoypp_bench::generate_planar(specs[i], dim, dim);
        const qoypp_bench::layout_image li = qoypp_bench::make_layout_image(
            p, nv12 ? qoypp_bench::layout_kind::nv12 : qoypp_bench::layout_kind::yuv420p);
        std::vector<uint8_t> raw;
        raw.reserve(li.y.size() + 2u * li.u.size());
        raw.insert(raw.end(), li.y.begin(), li.y.end());
        if (nv12) raw.insert(raw.end(), li.uv.begin(), li.uv.end());
        else { raw.insert(raw.end(), li.u.begin(), li.u.end()); raw.insert(raw.end(), li.v.begin(), li.v.end()); }
        return raw;
    }
    fail(std::string("missing generator spec: ") + content);
    return std::vector<uint8_t>();
}

void preencode(Scenario& s) {
    const size_t bound = qndt::detail::enc_bound_420(s.w, s.h);
    std::vector<uint8_t> dec(s.raw.size(), 0xCCu);
    for (int k = 0; k < kNumStreams; ++k) {
        std::vector<uint8_t> buf(bound, 0xA5u);
        size_t n = 0;
        const int e = s.nv12 ? qndt::encode_nv12(s.raw.data(), s.w, s.h, buf.data(), buf.size(), &n,
                                                  kStreams[k].dict, kStreams[k].fidx, &s.stats[k], true, kStreams[k].policy)
                             : qndt::encode_i420(s.raw.data(), s.w, s.h, buf.data(), buf.size(), &n,
                                                  kStreams[k].dict, kStreams[k].fidx, &s.stats[k], true, kStreams[k].policy);
        if (e != qndt::DEC_OK) fail("preencode failed " + s.id + " " + stream_label(kStreams[k]) + " err=" + std::to_string(e));
        buf.resize(n);
        s.streams[k].swap(buf);
        // decode verification with the new strict decoder
        std::fill(dec.begin(), dec.end(), 0xCCu);
        const int de = s.nv12 ? qndt::decode_nv12(s.streams[k].data(), s.streams[k].size(), dec.data(), dec.size(), s.w, s.h, qndt::UNPACK_SIMD, kStreams[k].dict, kStreams[k].policy)
                              : qndt::decode_i420(s.streams[k].data(), s.streams[k].size(), dec.data(), dec.size(), s.w, s.h, qndt::UNPACK_SIMD, kStreams[k].dict, kStreams[k].policy);
        if (de != qndt::DEC_OK || dec != s.raw) fail("preencode decode verification failed " + s.id + " " + stream_label(kStreams[k]));
        // {2,4} baseline streams must also decode with the existing single-pass strict decoder.
        if (kStreams[k].policy == qndt::POLICY_2_4 && kStreams[k].dict != qndt::DICT_DIRECT_FAST) {
            std::fill(dec.begin(), dec.end(), 0xCCu);
            const int qe = s.nv12 ? qnsp::decode_nv12(s.streams[k].data(), s.streams[k].size(), dec.data(), dec.size(), s.w, s.h, qnsp::UNPACK_SIMD, kStreams[k].dict)
                                  : qnsp::decode_i420(s.streams[k].data(), s.streams[k].size(), dec.data(), dec.size(), s.w, s.h, qnsp::UNPACK_SIMD, kStreams[k].dict);
            if (qe != qnsp::DEC_OK || dec != s.raw) fail("preencode qnsp verification failed " + s.id + " " + stream_label(kStreams[k]));
        }
    }
}

std::vector<Scenario> build_scenarios(const std::string& real_dir, uint32_t dim) {
    std::vector<Scenario> out;
    struct G { const char* content; bool nv12; const char* id; };
    const G gs[] = {
        {"photo", true, "gen/photo/nv12"}, {"photo", false, "gen/photo/i420"},
        {"ui", true, "gen/ui/nv12"}, {"noise", true, "gen/noise/nv12"},
    };
    for (size_t i = 0; i < sizeof(gs) / sizeof(gs[0]); ++i) {
        Scenario s;
        s.id = gs[i].id; s.kind = "generated"; s.nv12 = gs[i].nv12; s.layout = gs[i].nv12 ? "nv12" : "i420";
        s.w = dim; s.h = dim;
        s.raw = generate_420_raw(gs[i].content, gs[i].nv12, dim);
        out.push_back(s);
    }
    struct R { const char* file; bool nv12; const char* id; };
    const R rs[] = {
        {"win_img28_nv12.raw", true, "real/win_img28/nv12"},
        {"win_img28_i420.raw", false, "real/win_img28/i420"},
        {"win_img0_nv12.raw", true, "real/win_img0/nv12"},
    };
    for (size_t i = 0; i < sizeof(rs) / sizeof(rs[0]); ++i) {
        Scenario s;
        s.id = rs[i].id; s.kind = "real"; s.nv12 = rs[i].nv12; s.layout = rs[i].nv12 ? "nv12" : "i420";
        s.w = 3840; s.h = 2400;
        const std::string path = real_dir + "/" + rs[i].file;
        std::ifstream in(path.c_str(), std::ios::binary);
        if (!in) fail("cannot open " + path);
        s.raw.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        const size_t expect = (size_t)s.w * s.h + 2u * (size_t)(s.w / 2u) * (s.h / 2u);
        if (s.raw.size() != expect) fail("real frame size mismatch " + path);
        out.push_back(s);
    }
    return out;
}

// ---------------------------------------------------------------------------
// Ops and measurement
// ---------------------------------------------------------------------------
struct Sample {
    double ns = 0;
    uint64_t tsc = 0;
    long long cycles = -1, instr = -1, branches = -1, misses = -1;
};

struct Op {
    std::string name;      // e.g. dec-none / enc-direct-fast
    std::string kind;      // decode | encode
    int stream_idx = 0;    // stream associated with the op (stream decoded / expected encoded)
    Scenario* sc = nullptr;
    uint8_t* dst = nullptr;
    std::vector<uint8_t> enc_buf;
    size_t enc_n = 0;
    int last_err = 0;
    std::vector<Sample> samples;
    uint64_t pixels = 0;
    size_t input_bytes = 0;
    uint64_t encoded_bytes = 0;
    double bps = 0;

    bool run_once() {
        const StreamDef& sd = kStreams[stream_idx];
        if (kind == "decode") {
            last_err = sc->nv12
                ? qndt::decode_nv12(sc->streams[stream_idx].data(), sc->streams[stream_idx].size(), dst, sc->raw.size(), sc->w, sc->h, qndt::UNPACK_SIMD, sd.dict, sd.policy)
                : qndt::decode_i420(sc->streams[stream_idx].data(), sc->streams[stream_idx].size(), dst, sc->raw.size(), sc->w, sc->h, qndt::UNPACK_SIMD, sd.dict, sd.policy);
            return last_err == qndt::DEC_OK;
        }
        last_err = sc->nv12
            ? qndt::encode_nv12(sc->raw.data(), sc->w, sc->h, enc_buf.data(), enc_buf.size(), &enc_n, sd.dict, sd.fidx, nullptr, true, sd.policy)
            : qndt::encode_i420(sc->raw.data(), sc->w, sc->h, enc_buf.data(), enc_buf.size(), &enc_n, sd.dict, sd.fidx, nullptr, true, sd.policy);
        return last_err == qndt::DEC_OK;
    }
    bool verify() {
        if (kind == "decode") return std::memcmp(dst, sc->raw.data(), sc->raw.size()) == 0;
        return enc_n == sc->streams[stream_idx].size() &&
               std::memcmp(enc_buf.data(), sc->streams[stream_idx].data(), enc_n) == 0;
    }
};

std::vector<std::unique_ptr<Op> > build_ops(Scenario& s, uint8_t* dst) {
    std::vector<std::unique_ptr<Op> > ops;
    for (int si = 0; si < kNumStreams; ++si) {
        std::unique_ptr<Op> op(new Op());
        op->name = std::string("dec-") + qndt::policy_name(kStreams[si].policy) + "-" + kStreams[si].key;
        op->kind = "decode"; op->stream_idx = si; op->sc = &s; op->dst = dst;
        op->pixels = s.pixels(); op->input_bytes = s.raw.size();
        op->encoded_bytes = s.streams[si].size();
        op->bps = 8.0 * (double)op->encoded_bytes / (double)op->pixels;
        ops.push_back(std::move(op));
    }
    for (int si = 0; si < kNumStreams; ++si) {
        std::unique_ptr<Op> op(new Op());
        op->name = std::string("enc-") + qndt::policy_name(kStreams[si].policy) + "-" + kStreams[si].key;
        op->kind = "encode"; op->stream_idx = si; op->sc = &s;
        op->enc_buf.assign(qndt::detail::enc_bound_420(s.w, s.h), 0xA5u);
        op->pixels = s.pixels(); op->input_bytes = s.raw.size();
        op->encoded_bytes = s.streams[si].size();
        op->bps = 8.0 * (double)op->encoded_bytes / (double)op->pixels;
        ops.push_back(std::move(op));
    }
    return ops;
}

struct Summary {
    bool valid = false;
    size_t samples = 0;
    double median_ns = 0, min_ns = 0, p5_ns = 0, p95_ns = 0, max_ns = 0, mpps = 0;
    double median_tsc = 0, median_cycles = -1, median_instr = -1, median_branches = -1, median_misses = -1;
    double tsc_per_input_byte = 0, hw_cycles_per_input_byte = -1, instr_per_input_byte = -1;
    double branches_per_input_byte = -1, misses_per_input_byte = -1;
    double tsc_per_stream_byte = 0, hw_cycles_per_stream_byte = -1, instr_per_stream_byte = -1;
};
double median_of(std::vector<double> v) { std::sort(v.begin(), v.end()); return median_sorted(v); }

Summary summarize(const Op& op) {
    Summary r;
    const std::vector<Sample>& v = op.samples;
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

void emit_summary(FILE* f, const Summary& s, const std::vector<Sample>& v) {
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

void emit_stats(FILE* f, const qndt::EncStats& s) {
    std::fprintf(f, "{\"full_blocks\": %llu, \"run\": %llu, \"index\": %llu, \"diff2\": %llu, \"diff4\": %llu, \"diff5\": %llu, \"raw\": %llu, "
                    "\"tail_blocks\": %llu, \"tail_samples\": %llu, \"lookups\": %llu, \"content_checks\": %llu, "
                    "\"slot_conflict\": %llu, \"stale_entries\": %llu, \"empty_misses\": %llu, \"overwrites\": %llu}",
        (unsigned long long)s.full_blocks, (unsigned long long)s.run, (unsigned long long)s.index,
        (unsigned long long)s.diff2, (unsigned long long)s.diff4, (unsigned long long)s.diff5, (unsigned long long)s.raw,
        (unsigned long long)s.tail_blocks, (unsigned long long)s.tail_samples, (unsigned long long)s.lookups,
        (unsigned long long)s.content_checks, (unsigned long long)s.slot_conflict, (unsigned long long)s.stale_entries,
        (unsigned long long)s.empty_misses, (unsigned long long)s.overwrites);
}

void run_sample(Op& op, PerfCounters& perf, Sample& sm) {
    long long c[PerfCounters::NC];
    perf.start();
    const double t0 = now_raw_ns();
    const uint64_t c0 = rdtscp_now();
    const bool ok = op.run_once();
    const uint64_t c1 = rdtscp_now();
    const double t1 = now_raw_ns();
    perf.stop(c);
    if (!ok) fail("op failed: " + op.name + " err=" + std::to_string(op.last_err));
    if (!op.verify()) fail("verification failed after " + op.name);
    sm.ns = t1 - t0;
    sm.tsc = c1 - c0;
    sm.cycles = c[0]; sm.instr = c[1]; sm.branches = c[2]; sm.misses = c[3];
}

void measure_ops(std::vector<std::unique_ptr<Op> >& ops, int samples, int warmup, PerfCounters& perf) {
    for (int w = 0; w < warmup; ++w) {
        for (size_t i = 0; i < ops.size(); ++i) {
            if (!ops[i]->run_once() || !ops[i]->verify()) fail("warmup failed for " + ops[i]->name);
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

void emit_scenario(FILE* f, Scenario& s, std::vector<std::unique_ptr<Op> >& ops,
                   const std::string& la_before, const std::string& la_after) {
    std::fprintf(f, "  {\n    \"id\": \"%s\", \"kind\": \"%s\", \"layout\": \"%s\", \"width\": %u, \"height\": %u, \"nv12\": %s,\n",
        json_escape(s.id).c_str(), json_escape(s.kind).c_str(), json_escape(s.layout).c_str(), s.w, s.h, s.nv12 ? "true" : "false");
    std::fprintf(f, "    \"input_bytes\": %zu, \"pixels\": %llu,\n", s.raw.size(), (unsigned long long)s.pixels());
    std::fprintf(f, "    \"loadavg_before\": \"%s\", \"loadavg_after\": \"%s\",\n", json_escape(la_before).c_str(), json_escape(la_after).c_str());
    std::fprintf(f, "    \"streams\": [\n");
    for (int k = 0; k < kNumStreams; ++k) {
        std::fprintf(f, "      {\"key\": \"%s\", \"policy\": \"%s\", \"dict\": \"%s\", \"fifo_lookup\": \"%s\", \"flags\": %u, \"encoded_bytes\": %zu, \"bps\": %.6f, \"stats\": ",
            kStreams[k].key, qndt::policy_name(kStreams[k].policy), qndt::dict_kind_name(kStreams[k].dict), qndt::fifo_lookup_name(kStreams[k].fidx),
            qndt::dict_stream_flags(kStreams[k].dict, kStreams[k].policy), s.streams[k].size(),
            8.0 * (double)s.streams[k].size() / (double)s.pixels());
        emit_stats(f, s.stats[k]);
        std::fprintf(f, "}%s\n", k + 1 < kNumStreams ? "," : "");
    }
    std::fprintf(f, "    ],\n    \"ops\": [\n");
    for (size_t i = 0; i < ops.size(); ++i) {
        Op& op = *ops[i];
        const StreamDef& sd = kStreams[op.stream_idx];
        const Summary sm = summarize(op);
        std::fprintf(f, "      {\"name\": \"%s\", \"op_kind\": \"%s\", \"stream\": \"%s\", \"policy\": \"%s\", \"dict\": \"%s\", \"fifo_lookup\": \"%s\", "
                        "\"encoded_bytes\": %llu, \"bps\": %.6f, \"input_bytes\": %zu, \"pixels\": %llu, \"timing\": ",
            op.name.c_str(), op.kind.c_str(), sd.key, qndt::policy_name(sd.policy), qndt::dict_kind_name(sd.dict), qndt::fifo_lookup_name(sd.fidx),
            (unsigned long long)op.encoded_bytes, op.bps, op.input_bytes, (unsigned long long)op.pixels);
        if (sm.valid) emit_summary(f, sm, op.samples); else std::fprintf(f, "null");
        std::fprintf(f, "}%s\n", i + 1 < ops.size() ? "," : "");
    }
    std::fprintf(f, "    ]\n  }");
}

void print_progress(const std::vector<std::unique_ptr<Op> >& ops) {
    for (size_t i = 0; i < ops.size(); ++i) {
        const Summary ds = summarize(*ops[i]);
        std::printf("    %-28s %-6s %9.1f MP/s  p95=%9.1f ns  tsc/B=%7.3f instr/B=%6.2f miss/B=%7.4f  bpp=%.4f\n",
            ops[i]->name.c_str(), ops[i]->kind.c_str(), ds.mpps, ds.p95_ns, ds.tsc_per_input_byte,
            ds.instr_per_input_byte, ds.misses_per_input_byte, ops[i]->bps);
        std::fflush(stdout);
    }
}

} // namespace

#ifndef QNDT_BUILD_FLAGS
#define QNDT_BUILD_FLAGS "unspecified"
#endif

int main(int argc, char** argv) {
    int samples = 25, warmup = 3, cpu = 4;
    uint32_t dim = 1024;
    std::string out_path = "research/qoi-next/dict-tiers/results/dict_tiers_bench.json";
    std::string filters = "all";
    std::string real_dir = "bin/qoi-next-research/data/real";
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
        else fail("unknown argument: " + a);
    }
    if (samples < 1 || warmup < 0 || dim < 32 || dim % 32u != 0u) fail("bad sample/warmup/dim");
    pin_cpu(cpu);
    const int pinned_cpu = sched_getcpu();
    const double tsc_ghz = calibrate_tsc_ghz();
    const std::string start_utc = utc_now();
    const std::string load_start = loadavg_string();
    std::printf("[env] cpu=%d tsc=%.4f GHz compiler=%s loadavg=%s\n", pinned_cpu, tsc_ghz, compiler_string().c_str(), load_start.c_str());
    std::fflush(stdout);

    std::vector<Scenario> all = build_scenarios(real_dir, dim);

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
    std::fprintf(f, "{\n  \"schema\": \"qoi-next-dict-tiers-v1\",\n");
    std::fprintf(f, "  \"generated_utc\": \"%s\",\n", start_utc.c_str());
    std::fprintf(f, "  \"host\": {\"cpu_model\": \"%s\", \"nproc\": %ld, \"kernel\": \"%s\"},\n",
        json_escape(cpu_model()).c_str(), sysconf(_SC_NPROCESSORS_ONLN), json_escape(trim_copy(read_small_file("/proc/sys/kernel/osrelease"))).c_str());
    std::fprintf(f, "  \"compiler\": \"%s\", \"build_flags\": \"%s\",\n", json_escape(compiler_string()).c_str(), json_escape(QNDT_BUILD_FLAGS).c_str());
    std::fprintf(f, "  \"tsc_ghz\": %.5f, \"cpu_pinned\": %d, \"sched_getcpu_start\": %d,\n", tsc_ghz, cpu, pinned_cpu);
    std::fprintf(f, "  \"samples\": %d, \"warmup\": %d,\n", samples, warmup);
    std::fprintf(f, "  \"perf_counters\": \"perf_event_open per-thread: cycles, instructions, branch-instructions, branch-misses; exclude_kernel=1 exclude_hv=1; -1 means unavailable\",\n");
    std::fprintf(f, "  \"perf_available\": %s,\n", perf_ok ? "true" : "false");
    std::fprintf(f, "  \"loadavg_at_start\": \"%s\",\n", json_escape(load_start).c_str());
    std::fprintf(f, "  \"stream_defs\": [\n");
    for (int k = 0; k < kNumStreams; ++k) {
        std::fprintf(f, "    {\"key\": \"%s\", \"policy\": \"%s\", \"dict\": \"%s\", \"fifo_lookup\": \"%s\", \"flags\": %u}%s\n",
            kStreams[k].key, qndt::policy_name(kStreams[k].policy), qndt::dict_kind_name(kStreams[k].dict), qndt::fifo_lookup_name(kStreams[k].fidx),
            qndt::dict_stream_flags(kStreams[k].dict, kStreams[k].policy), k + 1 < kNumStreams ? "," : "");
    }
    std::fprintf(f, "  ],\n  \"scenarios\": [\n");

    bool first = true;
    int ran = 0;
    for (size_t si = 0; si < all.size(); ++si) {
        Scenario& s = all[si];
        if (!selected(s)) continue;
        const std::string la0 = loadavg_string();
        preencode(s);
        std::vector<uint8_t> dst(s.raw.size(), 0);
        std::vector<std::unique_ptr<Op> > ops = build_ops(s, dst.data());
        std::printf("[scenario] %-22s raw=%zu  ", s.id.c_str(), s.raw.size());
        for (int k = 0; k < kNumStreams; ++k) std::printf("%s=%zu(%.4fbpp) ", stream_label(kStreams[k]).c_str(), s.streams[k].size(), 8.0 * s.streams[k].size() / (double)s.pixels());
        std::printf("\n");
        std::fflush(stdout);
        measure_ops(ops, samples, warmup, perf);
        const std::string la1 = loadavg_string();
        std::printf("[done] %-22s load=%s\n", s.id.c_str(), la1.c_str());
        print_progress(ops);
        if (!first) std::fprintf(f, ",\n");
        first = false;
        emit_scenario(f, s, ops, la0, la1);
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
