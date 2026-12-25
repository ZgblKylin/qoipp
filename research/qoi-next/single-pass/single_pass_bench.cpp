// QOI Next strict single-pass decoder benchmark (C++14, WSL x86-64).
// Same full-geometry 4:2:0 corpus for fastpath, optimistic hotpath and strict
// single-pass decoders.  Every timed sample is verified against the raw frame;
// perf_event_open records cycles/instructions/branches/misses per sample.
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
#include "qn_sp_decode.hpp"
#include "qnsp_index.hpp"

namespace {

void fail(const std::string& msg) {
    std::fprintf(stderr, "single_pass_bench: %s\n", msg.c_str());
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
// Scenarios
// ---------------------------------------------------------------------------
struct Scenario {
    std::string id;
    std::string kind;          // synthetic-first-index | generated | real
    std::string layout;        // nv12 | i420
    std::string construction;
    uint32_t w = 0, h = 0;
    bool nv12 = true;
    double target_fraction = -1.0;  // <0: not a synthetic target
    uint64_t injected_block = 0;    // 0: no injected INDEX
    std::vector<uint8_t> raw;
    std::vector<uint8_t> streams[3];  // direct, fifo, none
    qnspx::StreamScan scans[3];
    uint64_t pixels() const { return (uint64_t)w * h; }
};

const int kDictProto[3] = {QN_DICT_DIRECT, QN_DICT_FIFO, QN_DICT_NONE};
const char* kDictSuffix[3] = {"direct", "fifo", "none"};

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
    throw std::runtime_error(std::string("generated content spec missing: ") + content);
}

Scenario encoded_scenario(const std::string& id, const std::string& kind, bool nv12, uint32_t W, uint32_t H,
                          const std::vector<uint8_t>& raw, const std::string& construction) {
    Scenario s;
    s.id = id; s.kind = kind; s.layout = nv12 ? "nv12" : "i420";
    s.construction = construction;
    s.w = W; s.h = H; s.nv12 = nv12; s.raw = raw;
    const size_t need = (size_t)W * H + 2u * (size_t)(W / 2u) * (H / 2u);
    if (raw.size() != need) throw std::runtime_error("raw size mismatch for " + id);
    for (int d = 0; d < 3; ++d) {
        s.streams[d] = qnspx::encode_420_full(raw, W, H, nv12, kDictProto[d]);
        s.scans[d] = qnspx::scan_420_full(s.streams[d], W, H);
    }
    return s;
}

void add_synthetic(std::vector<Scenario>& out, uint32_t dim) {
    const std::vector<qnspx::IndexVariant> variants = qnspx::make_photo_index_variants(dim);
    for (size_t i = 0; i < variants.size(); ++i) {
        const qnspx::IndexVariant& v = variants[i];
        Scenario s;
        s.id = v.name; s.kind = "synthetic-first-index"; s.layout = "nv12";
        s.w = v.W; s.h = v.H; s.nv12 = true; s.raw = v.raw;
        for (int d = 0; d < 3; ++d) { s.streams[d] = v.streams[d]; s.scans[d] = v.scans[d]; }
        s.target_fraction = v.injected_block ? v.target_fraction : -1.0;
        s.injected_block = v.injected_block;
        char buf[512];
        if (v.injected_block) {
            std::snprintf(buf, sizeof buf,
                "generated photo/nv12 %ux%u; decoded block %llu (0-based, 4:2:0 scan order) set equal to block %llu so prototype qn_encode emits INDEX at block %llu; streams re-encoded wholly by qn_encode direct/fifo/none",
                v.W, v.H, (unsigned long long)v.injected_block, (unsigned long long)(v.injected_block - 1u),
                (unsigned long long)v.injected_block);
        } else {
            std::snprintf(buf, sizeof buf,
                "generated photo/nv12 %ux%u, unmodified; prototype qn_encode direct/fifo/none, all three streams contain zero INDEX", v.W, v.H);
        }
        s.construction = buf;
        out.push_back(s);
    }
}

void add_generated(std::vector<Scenario>& out, uint32_t dim) {
    struct G { const char* content; bool nv12; const char* id; };
    const G gs[] = {
        {"photo", true, "gen/photo/nv12"}, {"photo", false, "gen/photo/i420"},
        {"ui", true, "gen/ui/nv12"}, {"noise", true, "gen/noise/nv12"}
    };
    for (size_t i = 0; i < sizeof(gs) / sizeof(gs[0]); ++i) {
        const std::vector<uint8_t> raw = generate_420_raw(gs[i].content, gs[i].nv12, dim);
        out.push_back(encoded_scenario(gs[i].id, "generated", gs[i].nv12, dim, dim, raw,
            "generated by benchmark/qoypp_bench_image generator; prototype qn_encode direct/fifo/none"));
    }
}

void add_real(std::vector<Scenario>& out, const std::string& dir) {
    struct R { const char* file; bool nv12; uint32_t w, h; const char* id; };
    const R rs[] = {
        {"win_img28_nv12.raw", true, 3840, 2400, "real/win_img28/nv12"},
        {"win_img28_i420.raw", false, 3840, 2400, "real/win_img28/i420"},
        {"win_img0_nv12.raw", true, 3840, 2400, "real/win_img0/nv12"},
        {"win_img0_i420.raw", false, 3840, 2400, "real/win_img0/i420"}
    };
    for (size_t i = 0; i < sizeof(rs) / sizeof(rs[0]); ++i) {
        const std::string path = dir + "/" + rs[i].file;
        std::ifstream in(path.c_str(), std::ios::binary);
        if (!in) fail("cannot open real frame " + path);
        std::vector<uint8_t> raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        out.push_back(encoded_scenario(rs[i].id, "real", rs[i].nv12, rs[i].w, rs[i].h, raw,
            "existing real frame from bin/qoi-next-research/data/real; prototype qn_encode direct/fifo/none"));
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

struct Op {
    std::string name;
    std::string group;
    uint64_t pixels = 0;
    size_t input_bytes = 0;
    uint64_t encoded_bytes = 0;
    std::vector<Sample> dec_samples;
    virtual ~Op() {}
    virtual bool decode_once() = 0;
    virtual bool verify_decode() = 0;
};

struct DecodeOp : Op {
    enum Dec { FAST = 0, HOT = 1, STRICT = 2 };
    const Scenario* sc;
    uint8_t* dst;
    const uint8_t* src;
    size_t src_size;
    int unpack, dict, dec;
    int last_err = 0;
    DecodeOp(const std::string& nm, const std::string& grp, const Scenario& s, uint8_t* d,
             const uint8_t* srcp, size_t sn, int u, int dk, int dc)
        : sc(&s), dst(d), src(srcp), src_size(sn), unpack(u), dict(dk), dec(dc) {
        name = nm; group = grp; pixels = s.pixels(); input_bytes = s.raw.size(); encoded_bytes = sn;
    }
    bool decode_once() override {
        if (dec == FAST) {
            last_err = sc->nv12 ? qnfast::decode_nv12(src, src_size, dst, sc->raw.size(), sc->w, sc->h, unpack, dict)
                                : qnfast::decode_i420(src, src_size, dst, sc->raw.size(), sc->w, sc->h, unpack, dict);
        } else if (dec == HOT) {
            last_err = sc->nv12 ? qnhot::decode_nv12(src, src_size, dst, sc->raw.size(), sc->w, sc->h, unpack, dict)
                                : qnhot::decode_i420(src, src_size, dst, sc->raw.size(), sc->w, sc->h, unpack, dict);
        } else {
            last_err = sc->nv12 ? qnsp::decode_nv12(src, src_size, dst, sc->raw.size(), sc->w, sc->h, unpack, dict)
                                : qnsp::decode_i420(src, src_size, dst, sc->raw.size(), sc->w, sc->h, unpack, dict);
        }
        return last_err == 0;
    }
    bool verify_decode() override { return std::memcmp(dst, sc->raw.data(), sc->raw.size()) == 0; }
};

std::vector<std::unique_ptr<Op>> build_ops(Scenario& s, uint8_t* dst) {
    std::vector<std::unique_ptr<Op>> ops;
    const int dk_fast[3] = {qnfast::DICT_DIRECT, qnfast::DICT_FIFO, qnfast::DICT_NONE};
    const int dk_hot[3] = {qnhot::DICT_DIRECT, qnhot::DICT_FIFO, qnhot::DICT_NONE};
    const int dk_sp[3] = {qnsp::DICT_DIRECT, qnsp::DICT_FIFO, qnsp::DICT_NONE};
    for (int di = 0; di < 3; ++di) {
        ops.emplace_back(new DecodeOp(std::string("fast-simd-") + kDictSuffix[di], std::string("fast-") + kDictSuffix[di],
            s, dst, s.streams[di].data(), s.streams[di].size(), qnfast::UNPACK_SIMD, dk_fast[di], DecodeOp::FAST));
    }
    for (int di = 0; di < 3; ++di) {
        ops.emplace_back(new DecodeOp(std::string("hot-simd-") + kDictSuffix[di], std::string("hot-") + kDictSuffix[di],
            s, dst, s.streams[di].data(), s.streams[di].size(), qnhot::UNPACK_SIMD, dk_hot[di], DecodeOp::HOT));
    }
    for (int di = 0; di < 3; ++di) {
        ops.emplace_back(new DecodeOp(std::string("strict-simd-") + kDictSuffix[di], std::string("strict-") + kDictSuffix[di],
            s, dst, s.streams[di].data(), s.streams[di].size(), qnsp::UNPACK_SIMD, dk_sp[di], DecodeOp::STRICT));
    }
    return ops;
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

DirSummary summarize(const Op& op) {
    DirSummary r;
    const std::vector<Sample>& v = op.dec_samples;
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

void emit_tag_stats(FILE* f, const qnspx::StreamScan& t) {
    std::fprintf(f, "{\"full_blocks\": %llu, \"run\": %llu, \"index\": %llu, \"diff2\": %llu, \"diff4\": %llu, \"raw\": %llu}",
        (unsigned long long)t.full_blocks, (unsigned long long)t.run, (unsigned long long)t.index,
        (unsigned long long)t.diff2, (unsigned long long)t.diff4, (unsigned long long)t.raw);
}

void emit_first_index(FILE* f, const Scenario& s, int di) {
    const qnspx::StreamScan& t = s.scans[di];
    if (t.index == 0) {
        std::fprintf(f, "{\"index_count\": 0, \"first_block\": null, \"block_fraction\": null, \"payload_offset\": null, \"payload_fraction\": null}");
        return;
    }
    const double bf = (double)t.first_index_block / (double)t.full_blocks;
    const double pf = (double)t.first_index_payload_offset / (double)(s.streams[di].size() - 32u);
    std::fprintf(f, "{\"index_count\": %llu, \"first_block\": %llu, \"block_fraction\": %.9f, \"payload_offset\": %llu, \"payload_fraction\": %.9f}",
        (unsigned long long)t.index, (unsigned long long)t.first_index_block, bf,
        (unsigned long long)t.first_index_payload_offset, pf);
}

void run_sample(Op& op, PerfCounters& perf, Sample& sm) {
    long long c[PerfCounters::NC];
    perf.start();
    const double t0 = now_raw_ns();
    const uint64_t c0 = rdtscp_now();
    const bool ok = op.decode_once();
    const uint64_t c1 = rdtscp_now();
    const double t1 = now_raw_ns();
    perf.stop(c);
    if (!ok) fail("decode failed for " + op.name);
    if (!op.verify_decode()) fail("verification failed after decode " + op.name);
    sm.ns = t1 - t0;
    sm.tsc = c1 - c0;
    sm.cycles = c[0]; sm.instr = c[1]; sm.branches = c[2]; sm.misses = c[3];
}

void measure_ops(std::vector<std::unique_ptr<Op>>& ops, int samples, int warmup, PerfCounters& perf) {
    for (int w = 0; w < warmup; ++w) {
        for (size_t i = 0; i < ops.size(); ++i) {
            if (!ops[i]->decode_once() || !ops[i]->verify_decode()) fail("warmup failed for " + ops[i]->name);
        }
    }
    const size_t n = ops.size();
    for (int s = 0; s < samples; ++s) {
        for (size_t k = 0; k < n; ++k) {
            const size_t i = ((size_t)s + k) % n;
            Sample sm;
            run_sample(*ops[i], perf, sm);
            ops[i]->dec_samples.push_back(sm);
        }
    }
}

void emit_scenario(FILE* f, Scenario& s, std::vector<std::unique_ptr<Op>>& ops,
                   const std::string& la_before, const std::string& la_after) {
    std::fprintf(f, "  {\n    \"id\": \"%s\", \"kind\": \"%s\", \"layout\": \"%s\", \"width\": %u, \"height\": %u, \"nv12\": %s,\n",
        json_escape(s.id).c_str(), json_escape(s.kind).c_str(), json_escape(s.layout).c_str(), s.w, s.h, s.nv12 ? "true" : "false");
    std::fprintf(f, "    \"construction\": \"%s\",\n", json_escape(s.construction).c_str());
    std::fprintf(f, "    \"target_fraction\": ");
    if (s.target_fraction >= 0.0) std::fprintf(f, "%.4f", s.target_fraction); else std::fprintf(f, "null");
    std::fprintf(f, ", \"injected_block\": ");
    if (s.injected_block) std::fprintf(f, "%llu", (unsigned long long)s.injected_block); else std::fprintf(f, "null");
    std::fprintf(f, ",\n    \"input_bytes\": %zu, \"pixels\": %llu,\n", s.raw.size(), (unsigned long long)s.pixels());
    for (int d = 0; d < 3; ++d) {
        std::fprintf(f, "    \"%s_encoded_bytes\": %zu, \"%s_bps\": %.4f,\n", kDictSuffix[d], s.streams[d].size(),
            kDictSuffix[d], 8.0 * (double)s.streams[d].size() / (double)s.pixels());
    }
    std::fprintf(f, "    \"tags_direct\": "); emit_tag_stats(f, s.scans[0]);
    std::fprintf(f, ",\n    \"tags_fifo\": "); emit_tag_stats(f, s.scans[1]);
    std::fprintf(f, ",\n    \"tags_none\": "); emit_tag_stats(f, s.scans[2]);
    std::fprintf(f, ",\n    \"first_index_direct\": "); emit_first_index(f, s, 0);
    std::fprintf(f, ",\n    \"first_index_fifo\": "); emit_first_index(f, s, 1);
    std::fprintf(f, ",\n    \"first_index_none\": "); emit_first_index(f, s, 2);
    std::fprintf(f, ",\n    \"loadavg_before_decode\": \"%s\", \"loadavg_after_decode\": \"%s\",\n",
        json_escape(la_before).c_str(), json_escape(la_after).c_str());
    std::fprintf(f, "    \"ops\": [\n");
    for (size_t i = 0; i < ops.size(); ++i) {
        Op& op = *ops[i];
        const DirSummary ds = summarize(op);
        std::fprintf(f, "      {\"name\": \"%s\", \"group\": \"%s\", \"encoded_bytes\": %llu, \"bps\": %.4f, \"input_bytes\": %zu, \"pixels\": %llu, \"decode\": ",
            json_escape(op.name).c_str(), json_escape(op.group).c_str(), (unsigned long long)op.encoded_bytes,
            8.0 * (double)op.encoded_bytes / (double)op.pixels, op.input_bytes, (unsigned long long)op.pixels);
        if (ds.valid) emit_dir_json(f, ds, op.dec_samples); else std::fprintf(f, "null");
        std::fprintf(f, "}%s\n", i + 1 < ops.size() ? "," : "");
    }
    std::fprintf(f, "    ]\n  }");
}

void print_progress(const std::vector<std::unique_ptr<Op>>& ops) {
    for (size_t i = 0; i < ops.size(); ++i) {
        const DirSummary ds = summarize(*ops[i]);
        std::printf("    %-22s dec=%9.1f MP/s (%7.3f tsc/B %6.2f instr/B %7.4f miss/B)  p95=%9.1f ns\n",
            ops[i]->name.c_str(), ds.mpps, ds.tsc_per_input_byte, ds.instr_per_input_byte,
            ds.misses_per_input_byte, ds.p95_ns);
        std::fflush(stdout);
    }
}

} // namespace

#ifndef QNSP_BUILD_FLAGS
#define QNSP_BUILD_FLAGS "unspecified"
#endif

int main(int argc, char** argv) {
    int samples = 25, warmup = 3, cpu = 3;
    uint32_t dim = 1024;
    std::string out_path = "research/qoi-next/single-pass/results/single_pass_bench.json";
    std::string filters = "all";
    std::string real_dir = "bin/qoi-next-research/data/real";
    bool with_real = true, with_synthetic = true, with_generated = true;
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
        else if (a == "--no-synthetic") with_synthetic = false;
        else if (a == "--no-generated") with_generated = false;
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

    std::vector<Scenario> all;
    try {
        if (with_synthetic) add_synthetic(all, dim);
        if (with_generated) add_generated(all, dim);
        if (with_real) add_real(all, real_dir);
    } catch (const std::exception& e) {
        fail(std::string("scenario construction: ") + e.what());
    }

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
    std::fprintf(f, "{\n  \"schema\": \"qoi-next-single-pass-v1\",\n");
    std::fprintf(f, "  \"generated_utc\": \"%s\",\n", start_utc.c_str());
    std::fprintf(f, "  \"host\": {\"cpu_model\": \"%s\", \"nproc\": %ld, \"kernel\": \"%s\"},\n",
        json_escape(cpu_model()).c_str(), sysconf(_SC_NPROCESSORS_ONLN), json_escape(trim_copy(read_small_file("/proc/sys/kernel/osrelease"))).c_str());
    std::fprintf(f, "  \"compiler\": \"%s\", \"build_flags\": \"%s\",\n", json_escape(compiler_string()).c_str(), json_escape(QNSP_BUILD_FLAGS).c_str());
    std::fprintf(f, "  \"tsc_ghz\": %.5f, \"cpu_pinned\": %d, \"sched_getcpu_start\": %d,\n", tsc_ghz, cpu, pinned_cpu);
    std::fprintf(f, "  \"samples\": %d, \"warmup\": %d,\n", samples, warmup);
    std::fprintf(f, "  \"perf_counters\": \"perf_event_open per-thread: cycles, instructions, branch-instructions, branch-misses; exclude_kernel=1 exclude_hv=1; -1 means unavailable\",\n");
    std::fprintf(f, "  \"perf_available\": %s,\n", perf_ok ? "true" : "false");
    std::fprintf(f, "  \"loadavg_at_start\": \"%s\",\n", json_escape(load_start).c_str());
    std::fprintf(f, "  \"scenarios\": [\n");

    bool first = true;
    int ran = 0;
    for (size_t si = 0; si < all.size(); ++si) {
        Scenario& s = all[si];
        if (!selected(s)) continue;
        std::vector<uint8_t> dst(s.raw.size(), 0);
        std::vector<std::unique_ptr<Op>> ops = build_ops(s, dst.data());
        std::printf("[scenario] %-22s kind=%s raw=%zu direct=%zu(%.3fbpp) fifo=%zu(%.3fbpp) none=%zu(%.3fbpp) idx=%llu/%llu/%llu firstD=%s firstF=%s\n",
            s.id.c_str(), s.kind.c_str(), s.raw.size(),
            s.streams[0].size(), 8.0 * s.streams[0].size() / (double)s.pixels(),
            s.streams[1].size(), 8.0 * s.streams[1].size() / (double)s.pixels(),
            s.streams[2].size(), 8.0 * s.streams[2].size() / (double)s.pixels(),
            (unsigned long long)s.scans[0].index, (unsigned long long)s.scans[1].index, (unsigned long long)s.scans[2].index,
            s.scans[0].index ? (std::to_string((unsigned long long)s.scans[0].first_index_block) + "/" + std::to_string((unsigned long long)s.scans[0].full_blocks)).c_str() : "-",
            s.scans[1].index ? (std::to_string((unsigned long long)s.scans[1].first_index_block) + "/" + std::to_string((unsigned long long)s.scans[1].full_blocks)).c_str() : "-");
        std::fflush(stdout);
        const std::string la0 = loadavg_string();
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
