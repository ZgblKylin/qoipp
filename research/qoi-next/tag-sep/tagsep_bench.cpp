// QOI Next E10 tag-separation benchmark: one pinned CPU, 25 samples x rounds,
// interleaved ops, TSC + perf_event_open counters, byte-for-byte verification.
#include "qn_tagsep.hpp"
#include "qn_fast_encode.hpp"
#include "qn_hot_decode.hpp"
#include "qoypp_bench_image.hpp"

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
#include <sched.h>
#include <string>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <linux/perf_event.h>
#include <vector>
#include <x86intrin.h>

namespace {

void fail(const std::string& msg) { std::fprintf(stderr, "tagsep_bench: %s\n", msg.c_str()); std::exit(1); }

double now_raw_ns() { struct timespec ts; if (clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) fail("clock_gettime"); return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec; }
uint64_t rdtscp_now() { unsigned aux = 0; _mm_lfence(); return (uint64_t)__rdtscp(&aux); }
void sleep_ms(int ms) { struct timespec ts; ts.tv_sec = ms / 1000; ts.tv_nsec = (long)(ms % 1000) * 1000000L; while (nanosleep(&ts, &ts) != 0 && errno == EINTR) {} }

double median_sorted(const std::vector<double>& v) { if (v.empty()) return 0.0; const size_t n = v.size(); return (n % 2) ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]); }
double percentile_sorted(const std::vector<double>& v, double p) { if (v.empty()) return 0.0; const double idx = p * (double)(v.size() - 1); const size_t lo = (size_t)idx; const size_t hi = lo + 1 < v.size() ? lo + 1 : lo; const double fr = idx - (double)lo; return v[lo] * (1.0 - fr) + v[hi] * fr; }
std::string utc_now() { const std::time_t t = std::time(nullptr); std::tm tm; gmtime_r(&t, &tm); char buf[40]; std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm); return std::string(buf); }
std::string read_file(const std::string& path) { std::ifstream in(path.c_str(), std::ios::binary); return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()); }
std::string trim_copy(const std::string& s) { size_t a = 0, b = s.size(); while (a < b && (s[a] == ' ' || s[a] == '\n' || s[a] == '\r' || s[a] == '\t')) ++a; while (b > a && (s[b-1] == ' ' || s[b-1] == '\n' || s[b-1] == '\r' || s[b-1] == '\t')) --b; return s.substr(a, b-a); }
std::string loadavg_string() { return trim_copy(read_file("/proc/loadavg")); }
std::string cpu_model() { std::ifstream in("/proc/cpuinfo"); std::string line; while (std::getline(in, line)) if (line.compare(0, 10, "model name") == 0) { size_t c = line.find(':'); if (c != std::string::npos) return trim_copy(line.substr(c + 1)); } return "unknown"; }
std::string compiler_string() {
#if defined(__clang__)
    return std::string("clang ") + __clang_version__;
#elif defined(__GNUC__)
    return std::string("g++ ") + __VERSION__;
#else
    return "unknown";
#endif
}
std::string json_escape(const std::string& s) { std::string o; for (size_t i = 0; i < s.size(); ++i) { char c = s[i]; if (c == '"' || c == '\\') o += '\\'; if (c == '\n') { o += "\\n"; continue; } o += c; } return o; }

struct PerfCounters {
    enum { NC = 4 };
    int fd[NC] = {-1,-1,-1,-1};
    bool multiplexed = false;
    static int open_one(uint64_t config) { struct perf_event_attr pe; std::memset(&pe, 0, sizeof pe); pe.type = PERF_TYPE_HARDWARE; pe.size = sizeof pe; pe.config = config; pe.disabled = 1; pe.exclude_kernel = 1; pe.exclude_hv = 1; pe.read_format = PERF_FORMAT_TOTAL_TIME_ENABLED | PERF_FORMAT_TOTAL_TIME_RUNNING; int r = (int)syscall(__NR_perf_event_open, &pe, 0, -1, -1, 0); return r < 0 ? -1 : r; }
    void open() { fd[0] = open_one(PERF_COUNT_HW_CPU_CYCLES); fd[1] = open_one(PERF_COUNT_HW_INSTRUCTIONS); fd[2] = open_one(PERF_COUNT_HW_BRANCH_INSTRUCTIONS); fd[3] = open_one(PERF_COUNT_HW_BRANCH_MISSES); }
    void close_all() { for (int i = 0; i < NC; ++i) { if (fd[i] >= 0) ::close(fd[i]); fd[i] = -1; } }
    void start() { for (int i = 0; i < NC; ++i) if (fd[i] >= 0) { ioctl(fd[i], PERF_EVENT_IOC_RESET, 0); ioctl(fd[i], PERF_EVENT_IOC_ENABLE, 0); } }
    void stop(long long out[NC]) { struct ReadFmt { uint64_t value, time_enabled, time_running; }; for (int i = 0; i < NC; ++i) { out[i] = -1; if (fd[i] < 0) continue; ioctl(fd[i], PERF_EVENT_IOC_DISABLE, 0); ReadFmt r; std::memset(&r, 0, sizeof r); if (read(fd[i], &r, sizeof r) == (ssize_t)sizeof r) { double v = (double)r.value; if (r.time_running > 0 && r.time_running < r.time_enabled) { multiplexed = true; v = v * (double)r.time_enabled / (double)r.time_running; } out[i] = (long long)(v + 0.5); } } }
};

double calibrate_tsc_ghz() { const double t0 = now_raw_ns(); const uint64_t c0 = rdtscp_now(); sleep_ms(200); const uint64_t c1 = rdtscp_now(); const double t1 = now_raw_ns(); return (double)(c1 - c0) / (t1 - t0); }

struct Scenario {
    std::string id;
    int layout = qnts::LAYOUT_NV12;
    uint32_t W = 0, H = 0;
    std::vector<uint8_t> raw;
    uint64_t pixels() const { return (uint64_t)W * H; }
};

Scenario make_generated(const std::string& id, const std::string& content, int layout, uint32_t dim) {
    Scenario s; s.id = id; s.layout = layout; s.W = dim; s.H = dim;
    const std::vector<qoypp_bench::image_spec> specs = qoypp_bench::image_specs();
    const qoypp_bench::image_spec* sp = nullptr;
    for (size_t i = 0; i < specs.size(); ++i) if (specs[i].id == content) sp = &specs[i];
    if (!sp) fail("image spec not found: " + content);
    const qoypp_bench::planar_image p = qoypp_bench::generate_planar(*sp, dim, dim);
    const qoypp_bench::layout_kind lk = layout == qnts::LAYOUT_I420 ? qoypp_bench::layout_kind::yuv420p : qoypp_bench::layout_kind::nv12;
    const qoypp_bench::layout_image li = qoypp_bench::make_layout_image(p, lk);
    s.raw.insert(s.raw.end(), li.y.begin(), li.y.end());
    if (layout == qnts::LAYOUT_I420) { s.raw.insert(s.raw.end(), li.u.begin(), li.u.end()); s.raw.insert(s.raw.end(), li.v.begin(), li.v.end()); }
    else s.raw.insert(s.raw.end(), li.uv.begin(), li.uv.end());
    return s;
}

Scenario make_real(const std::string& name, int layout, const std::string& real_dir) {
    Scenario s; s.layout = layout;
    const struct R { const char* name; uint32_t w, h; } reals[] = {{"win_img0",3840,2400},{"win_img28",3840,2400},{"win_img50",280,175}};
    uint32_t w = 0, h = 0;
    for (size_t i = 0; i < sizeof reals / sizeof reals[0]; ++i) if (name == reals[i].name) { w = reals[i].w; h = reals[i].h; }
    if (!w) fail("unknown real image: " + name);
    const std::string lay = layout == qnts::LAYOUT_I420 ? "i420" : "nv12";
    const std::string path = real_dir + "/" + name + "_" + lay + ".raw";
    s.id = "real/" + name + "/" + lay; s.W = w; s.H = h;
    const std::string bytes = read_file(path);
    s.raw.assign(bytes.begin(), bytes.end());
    return s;
}

Scenario load_scenario(const std::string& id, const std::string& real_dir) {
    auto ends = [&](const char* suf) { const size_t n = std::strlen(suf); return id.size() >= n && id.compare(id.size() - n, n, suf) == 0; };
    int layout = ends("/i420") ? qnts::LAYOUT_I420 : qnts::LAYOUT_NV12;
    if (id == "photo/nv12" || id == "photo/i420") return make_generated(id, "photo", layout, 1024);
    if (id == "ui/nv12" || id == "ui/i420") return make_generated(id, "ui", layout, 1024);
    if (id == "noise/nv12" || id == "noise/i420") return make_generated(id, "noise", layout, 1024);
    if (id.compare(0, 5, "real/") == 0) {
        const std::string rest = id.substr(5);
        const size_t slash = rest.find('/');
        const std::string name = rest.substr(0, slash);
        return make_real(name, layout, real_dir);
    }
    fail("unknown scenario: " + id); return Scenario();
}

struct Sample { double ns = 0; uint64_t tsc = 0; long long cycles = -1, instr = -1, branches = -1, misses = -1; };

struct Op {
    std::string name, group = "", kind = "decode";
    uint64_t pixels = 0;
    size_t input_bytes = 0, encoded_bytes = 0;
    bool timing_decode = true, timing_encode = false;
    std::vector<Sample> dec_samples, enc_samples;
    int mode = -1, batch_n = 0, slice_rows = 0, unpack = -1, algo = -1;
    uint32_t positions = 0, full_blocks = 0, tail_blocks = 0, batches = 0, count_bytes = 0, trailer_bytes = 0, dec_tags = 0;
    size_t staging_dec_bytes = 0, staging_enc_bytes = 0, batch_dir_bytes = 0;
    virtual ~Op() {}
    virtual bool decode_once() = 0;
    virtual bool verify_decode() = 0;
    virtual bool encode_once() { return false; }
    virtual bool verify_encode() { return true; }
};

struct MemcpyOp : Op {
    const Scenario* sc; uint8_t* dst;
    MemcpyOp(const Scenario& s, uint8_t* d) : sc(&s), dst(d) { name = "memcpy"; group = "ref"; kind = "memcpy"; pixels = s.pixels(); input_bytes = s.raw.size(); encoded_bytes = s.raw.size(); }
    bool decode_once() override { std::memcpy(dst, sc->raw.data(), sc->raw.size()); return true; }
    bool verify_decode() override { return std::memcmp(dst, sc->raw.data(), sc->raw.size()) == 0; }
};

struct HotRefOp : Op {
    const Scenario* sc; std::vector<uint8_t> stream; uint8_t* dst; size_t cap = 0;
    HotRefOp(const Scenario& s, uint8_t* d) : sc(&s), dst(d) {
        name = "ref-qnhot-none"; group = "ref"; kind = "decode"; pixels = s.pixels(); input_bytes = s.raw.size();
        cap = s.raw.size() * 2u + 4096u; stream.assign(cap, 0); size_t sz = 0;
        const int e = s.layout == qnts::LAYOUT_NV12
            ? qnfast::encode_nv12(s.raw.data(), s.W, s.H, stream.data(), stream.size(), &sz, qnfast::DICT_NONE)
            : qnfast::encode_i420(s.raw.data(), s.W, s.H, stream.data(), stream.size(), &sz, qnfast::DICT_NONE);
        if (e != qnts::DEC_OK) fail("qnhot ref encode: " + s.id);
        stream.resize(sz); encoded_bytes = sz;
        if (!decode_once() || !verify_decode()) fail("qnhot ref decode: " + s.id);
    }
    bool decode_once() override {
        const int e = sc->layout == qnts::LAYOUT_NV12
            ? qnhot::decode_nv12(stream.data(), stream.size(), dst, sc->raw.size(), sc->W, sc->H, qnhot::UNPACK_SIMD, qnhot::DICT_NONE)
            : qnhot::decode_i420(stream.data(), stream.size(), dst, sc->raw.size(), sc->W, sc->H, qnhot::UNPACK_SIMD, qnhot::DICT_NONE);
        return e == qnhot::DEC_OK;
    }
    bool verify_decode() override { return std::memcmp(dst, sc->raw.data(), sc->raw.size()) == 0; }
};

struct Variant {
    const char* name; const char* group; const char* kind;
    int mode, batch_n, slice_rows, algo;
    bool time_encode;
};

std::vector<Variant> make_variants() {
    std::vector<Variant> v;
    v.push_back({"A-continuous-simd", "A-baseline", "decode", 0, 16, 0, 0, true});
    v.push_back({"B-explicit16-simd", "B-explicit16", "decode", 1, 16, 0, 0, true});
    v.push_back({"C-implicit16-simd", "C-implicit16", "decode", 2, 16, 0, 0, true});
    v.push_back({"D-prefix16-simd", "D-prefix16", "decode", 2, 16, 0, 1, false});
    v.push_back({"D-locate16-simd", "D-locate16", "locate", 2, 16, 0, 0, false});
    v.push_back({"B-explicit32-simd", "B-explicit32", "decode", 1, 32, 0, 0, true});
    v.push_back({"C-implicit32-simd", "C-implicit32", "decode", 2, 32, 0, 0, true});
    v.push_back({"D-prefix32-simd", "D-prefix32", "decode", 2, 32, 0, 1, false});
    v.push_back({"D-locate32-simd", "D-locate32", "locate", 2, 32, 0, 0, false});
    v.push_back({"A-slice8-simd", "A-slice8", "decode", 0, 16, 8, 0, true});
    v.push_back({"A-slice16-simd", "A-slice16", "decode", 0, 16, 16, 0, true});
    v.push_back({"A-slice32-simd", "A-slice32", "decode", 0, 16, 32, 0, true});
    v.push_back({"C-implicit16-slice8-simd", "C16-slice8", "decode", 2, 16, 8, 0, true});
    v.push_back({"C-implicit16-slice16-simd", "C16-slice16", "decode", 2, 16, 16, 0, true});
    v.push_back({"C-implicit16-slice32-simd", "C16-slice32", "decode", 2, 16, 32, 0, true});
    v.push_back({"B-explicit16-slice16-simd", "B16-slice16", "decode", 1, 16, 16, 0, true});
    return v;
}

struct TsOp : Op {
    const Scenario* sc;
    qnts::Options opt;
    std::vector<uint8_t> stream, enc_buf;
    uint8_t* dst = nullptr;
    std::vector<uint32_t> offsets;
    qnts::EncStats estats;
    size_t stream_cap = 0;
    bool locate = false;
    bool do_encode_timing = false;

    TsOp(const Variant& v, const Scenario& s, bool with_encode_timing, uint8_t* shared_dst) : sc(&s), dst(shared_dst) {
        name = v.name; group = v.group; kind = v.kind; pixels = s.pixels(); input_bytes = s.raw.size();
        mode = v.mode; batch_n = v.batch_n; slice_rows = v.slice_rows; unpack = qnts::UNPACK_SIMD; algo = v.algo;
        opt.layout = s.layout; opt.mode = v.mode; opt.batch_n = v.batch_n; opt.slice_rows = v.slice_rows;
        stream_cap = qnts::encode_bound(s.W, s.H, opt);
        if (stream_cap == 0) fail("encode_bound zero: " + name);
        stream.assign(stream_cap, 0xA5u);
        size_t sz = 0;
        const int e = qnts::encode(s.raw.data(), s.W, s.H, opt, stream.data(), stream.size(), &sz, &estats);
        if (e != qnts::DEC_OK) fail("preencode failed " + std::string(name) + ": " + qnts::error_name(e));
        stream.resize(sz); encoded_bytes = sz;
        positions = estats.positions; full_blocks = estats.full_blocks; tail_blocks = estats.tail_blocks;
        batches = estats.batches; count_bytes = estats.count_bytes; trailer_bytes = estats.trailer_bytes;
        locate = std::strcmp(v.kind, "locate") == 0;
        timing_decode = true;
        do_encode_timing = with_encode_timing && v.time_encode && !locate;
        timing_encode = do_encode_timing;
        staging_dec_bytes = (v.mode == qnts::MODE_CONTINUOUS) ? 0u : sizeof(qnts::FastCursor<1>);
        staging_enc_bytes = (do_encode_timing && v.mode != qnts::MODE_CONTINUOUS) ? sizeof(qnts::enc_detail::EncBatch) : 0u;
        if (do_encode_timing) enc_buf.assign(stream_cap, 0);
        if (locate) {
            offsets.assign((size_t)batches + 1u, 0u);
            batch_dir_bytes = offsets.size() * sizeof(uint32_t);
            if (!decode_once() || !verify_decode()) fail("precheck locate failed " + std::string(name));
        } else {
            if (!decode_once() || !verify_decode()) fail("precheck decode failed " + std::string(name) + " for " + s.id);
            if (do_encode_timing && (!encode_once() || !verify_encode())) fail("precheck encode failed " + std::string(name) + " for " + s.id);
        }
    }

    bool decode_once() override {
        if (locate) {
            size_t cnt = 0; uint32_t tags = 0;
            const int e = qnts::locate_batches(stream.data(), stream.size(), sc->W, sc->H, offsets.data(), offsets.size(), &cnt, &tags);
            if (e != qnts::DEC_OK) return false;
            dec_tags = tags;
            return cnt == (size_t)batches;
        }
        qnts::DecStats ds;
        const int e = qnts::decode(stream.data(), stream.size(), dst, sc->raw.size(), sc->W, sc->H, sc->layout,
                                   unpack, locate ? qnts::ALGO_NORMAL : algo, &ds);
        if (e != qnts::DEC_OK) return false;
        dec_tags = ds.tags;
        return true;
    }
    bool verify_decode() override {
        if (locate) {
            if (dec_tags != estats.total_tags) return false;
            if (batches > 0 && offsets[0] != 32u) return false;
            for (size_t i = 1; i < (size_t)batches; ++i) if (offsets[i] <= offsets[i - 1]) return false;
            return true;
        }
        return std::memcmp(dst, sc->raw.data(), sc->raw.size()) == 0;
    }
    bool encode_once() override {
        if (!do_encode_timing) return false;
        size_t sz = 0; qnts::EncStats tmp;
        const int e = qnts::encode(sc->raw.data(), sc->W, sc->H, opt, enc_buf.data(), enc_buf.size(), &sz, &tmp);
        return e == qnts::DEC_OK && sz == stream.size();
    }
    bool verify_encode() override { return enc_buf.size() >= stream.size() && std::memcmp(enc_buf.data(), stream.data(), stream.size()) == 0; }
};

} // namespace

namespace {

cpu_set_t g_allowed;
bool g_allowed_ready = false;
void init_allowed() { CPU_ZERO(&g_allowed); if (sched_getaffinity(0, sizeof g_allowed, &g_allowed) != 0) fail("sched_getaffinity"); g_allowed_ready = true; }
void pin_cpu(int cpu) { if (!g_allowed_ready) init_allowed(); if (cpu < 0 || cpu >= CPU_SETSIZE || !CPU_ISSET(cpu, &g_allowed)) fail("CPU not allowed: " + std::to_string(cpu)); cpu_set_t set; CPU_ZERO(&set); CPU_SET(cpu, &set); if (sched_setaffinity(0, sizeof set, &set) != 0) fail("sched_setaffinity"); }

struct DirSummary {
    bool valid = false; size_t samples = 0;
    double median_ns = 0, min_ns = 0, p5_ns = 0, p95_ns = 0, max_ns = 0, mpps = 0;
    double median_tsc = 0, median_cycles = -1, median_instr = -1, median_branches = -1, median_misses = -1;
    double tsc_per_input_byte = 0, hw_cycles_per_input_byte = -1, instr_per_input_byte = -1;
    double branches_per_input_byte = -1, misses_per_input_byte = -1;
    double tsc_per_stream_byte = 0, hw_cycles_per_stream_byte = -1, instr_per_stream_byte = -1;
};

double median_of(std::vector<double> v) { std::sort(v.begin(), v.end()); return median_sorted(v); }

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
    sm.ns = t1 - t0; sm.tsc = c1 - c0;
    sm.cycles = c[0]; sm.instr = c[1]; sm.branches = c[2]; sm.misses = c[3];
}

void measure_ops(std::vector<std::unique_ptr<Op>>& ops, int samples, int warmup, PerfCounters& perf, bool encode_dir) {
    std::vector<Op*> list;
    for (size_t i = 0; i < ops.size(); ++i) {
        const bool ok = encode_dir ? ops[i]->timing_encode : ops[i]->timing_decode;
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
            if (encode_dir) list[i]->enc_samples.push_back(sm); else list[i]->dec_samples.push_back(sm);
        }
    }
}

struct RelationChecks { bool baseline_payload = false; bool c16_eq_a = false; bool c32_eq_a = false; bool b16_relation = false; bool b32_relation = false; bool slice_trailer_relation = false; };

void emit_op_json(FILE* f, Op& op) {
    const DirSummary ds = summarize(op, false);
    const DirSummary es = summarize(op, true);
    const double bpp = op.pixels ? 8.0 * (double)op.encoded_bytes / (double)op.pixels : 0.0;
    std::fprintf(f, "      {\"name\": \"%s\", \"group\": \"%s\", \"kind\": \"%s\", \"mode\": %d, \"batch_n\": %d, \"slice_rows\": %d, \"algo\": %d, \"unpack\": %d,",
        json_escape(op.name).c_str(), json_escape(op.group).c_str(), json_escape(op.kind).c_str(), op.mode, op.batch_n, op.slice_rows, op.algo, op.unpack);
    std::fprintf(f, " \"encoded_bytes\": %zu, \"bpp\": %.6f, \"input_bytes\": %zu, \"pixels\": %llu,",
        op.encoded_bytes, bpp, op.input_bytes, (unsigned long long)op.pixels);
    std::fprintf(f, " \"positions\": %u, \"full_blocks\": %u, \"tail_blocks\": %u, \"batches\": %u, \"count_bytes\": %u, \"trailer_bytes\": %u, \"dec_tags\": %u,",
        op.positions, op.full_blocks, op.tail_blocks, op.batches, op.count_bytes, op.trailer_bytes, op.dec_tags);
    std::fprintf(f, " \"staging_dec_bytes\": %zu, \"staging_enc_bytes\": %zu, \"batch_dir_bytes\": %zu,",
        op.staging_dec_bytes, op.staging_enc_bytes, op.batch_dir_bytes);
    std::fprintf(f, " \"decode\": ");
    if (ds.valid) emit_dir_json(f, ds, op.dec_samples); else std::fprintf(f, "null");
    std::fprintf(f, ", \"encode\": ");
    if (es.valid) emit_dir_json(f, es, op.enc_samples); else std::fprintf(f, "null");
    std::fprintf(f, "}");
}

void emit_scenario(FILE* f, Scenario& s, std::vector<std::unique_ptr<Op>>& ops, const RelationChecks& rc,
                   const std::string& la0, const std::string& la1, const std::string& la2) {
    std::fprintf(f, "  {\n    \"id\": \"%s\", \"layout\": \"%s\", \"width\": %u, \"height\": %u, \"pixels\": %llu, \"input_bytes\": %zu,\n",
        json_escape(s.id).c_str(), s.layout == qnts::LAYOUT_I420 ? "i420" : "nv12", s.W, s.H, (unsigned long long)s.pixels(), s.raw.size());
    std::fprintf(f, "    \"baseline_payload_equals_qnfast\": %s, \"relations\": {\"C16_eq_A\": %s, \"C32_eq_A\": %s, \"B16_eq_A_tail_batches\": %s, \"B32_eq_A_tail_batches\": %s, \"A_slice_eq_payload_trailer\": %s},\n",
        rc.baseline_payload ? "true" : "false", rc.c16_eq_a ? "true" : "false", rc.c32_eq_a ? "true" : "false",
        rc.b16_relation ? "true" : "false", rc.b32_relation ? "true" : "false", rc.slice_trailer_relation ? "true" : "false");
    std::fprintf(f, "    \"loadavg_before_decode\": \"%s\", \"loadavg_after_decode\": \"%s\", \"loadavg_before_encode\": \"%s\", \"loadavg_after_encode\": \"%s\",\n",
        json_escape(la0).c_str(), json_escape(la1).c_str(), json_escape(la1).c_str(), json_escape(la2).c_str());
    std::fprintf(f, "    \"ops\": [\n");
    for (size_t i = 0; i < ops.size(); ++i) {
        emit_op_json(f, *ops[i]);
        std::fprintf(f, "%s\n", i + 1 < ops.size() ? "," : "");
    }
    std::fprintf(f, "    ]\n  }");
}

} // namespace

#ifndef QNT_BUILD_FLAGS
#define QNT_BUILD_FLAGS "unspecified"
#endif

int main(int argc, char** argv) {
    int samples = 25, warmup = 3, cpu = 4;
    std::string out_path = "research/qoi-next/tag-sep/results/bench.json";
    std::string scenarios_arg = "photo/nv12";
    std::string real_dir = "bin/qoi-next-research/data/real";
    bool do_encode = true;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto need = [&]() -> std::string { if (i + 1 >= argc) fail("missing value for " + a); return std::string(argv[++i]); };
        if (a == "--samples") samples = std::atoi(need().c_str());
        else if (a == "--warmup") warmup = std::atoi(need().c_str());
        else if (a == "--cpu") cpu = std::atoi(need().c_str());
        else if (a == "--out") out_path = need();
        else if (a == "--scenarios") scenarios_arg = need();
        else if (a == "--real-dir") real_dir = need();
        else if (a == "--no-encode") do_encode = false;
        else fail("unknown argument: " + a);
    }
    if (samples < 1 || warmup < 0) fail("bad samples/warmup");
    pin_cpu(cpu);
    const int pinned_cpu = sched_getcpu();
    const double tsc_ghz = calibrate_tsc_ghz();
    const std::string start_utc = utc_now();
    const std::string load_start = loadavg_string();
    std::printf("[env] cpu=%d tsc=%.4f GHz %s loadavg=%s\n", pinned_cpu, tsc_ghz, compiler_string().c_str(), load_start.c_str());
    std::fflush(stdout);
    std::vector<std::string> ids;
    { size_t pos = 0; while (pos <= scenarios_arg.size()) { size_t comma = scenarios_arg.find(',', pos); if (comma == std::string::npos) comma = scenarios_arg.size(); std::string t = trim_copy(scenarios_arg.substr(pos, comma - pos)); if (!t.empty()) ids.push_back(t); pos = comma + 1; } }
    if (ids.empty()) fail("no scenarios");
    PerfCounters perf; perf.open();
    const bool perf_ok = perf.fd[0] >= 0;
    const std::string tmp_path = out_path + ".tmp";
    FILE* f = std::fopen(tmp_path.c_str(), "wb");
    if (!f) fail("cannot write " + tmp_path);
    std::fprintf(f, "{\n  \"schema\": \"qoi-next-tagsep-v1\",\n");
    std::fprintf(f, "  \"generated_utc\": \"%s\",\n", start_utc.c_str());
    std::fprintf(f, "  \"host\": {\"cpu_model\": \"%s\", \"nproc\": %ld, \"kernel\": \"%s\"},\n", json_escape(cpu_model()).c_str(), sysconf(_SC_NPROCESSORS_ONLN), json_escape(trim_copy(read_file("/proc/sys/kernel/osrelease"))).c_str());
    std::fprintf(f, "  \"compiler\": \"%s\", \"build_flags\": \"%s\",\n", json_escape(compiler_string()).c_str(), json_escape(QNT_BUILD_FLAGS).c_str());
    std::fprintf(f, "  \"tsc_ghz\": %.5f, \"cpu_pinned\": %d, \"sched_getcpu_start\": %d,\n", tsc_ghz, cpu, pinned_cpu);
    std::fprintf(f, "  \"samples\": %d, \"warmup\": %d,\n", samples, warmup);
    std::fprintf(f, "  \"perf_counters\": \"perf_event_open per-thread: cycles, instructions, branch-instructions, branch-misses; exclude_kernel=1 exclude_hv=1; -1 means unavailable\",\n");
    std::fprintf(f, "  \"perf_available\": %s,\n", perf_ok ? "true" : "false");
    std::fprintf(f, "  \"workmem\": {\"enc_batch_bytes\": %zu, \"decode_cursor_bytes\": %zu, \"scalar_state_bytes\": %zu, \"simd_state_bytes\": %zu},\n",
        sizeof(qnts::enc_detail::EncBatch), sizeof(qnts::FastCursor<1>), sizeof(qnts::BlockState<qnts::UNPACK_SCALAR>), sizeof(qnts::BlockState<qnts::UNPACK_SIMD>));
    std::fprintf(f, "  \"loadavg_at_start\": \"%s\",\n", json_escape(load_start).c_str());
    std::fprintf(f, "  \"scenarios\": [\n");
    bool first = true;
    for (size_t si = 0; si < ids.size(); ++si) {
        Scenario s = load_scenario(ids[si], real_dir);
        std::vector<uint8_t> shared_dst(s.raw.size(), 0);
        std::vector<std::unique_ptr<Op>> ops;
        ops.emplace_back(new MemcpyOp(s, shared_dst.data()));
        HotRefOp* href = new HotRefOp(s, shared_dst.data()); ops.emplace_back(href);
        const std::vector<Variant> variants = make_variants();
        std::vector<TsOp*> tsops;
        for (size_t vi = 0; vi < variants.size(); ++vi) { TsOp* p = new TsOp(variants[vi], s, do_encode, shared_dst.data()); tsops.push_back(p); ops.emplace_back(p); }
        RelationChecks rc;
        TsOp* a = nullptr; TsOp* b16 = nullptr; TsOp* b32 = nullptr; TsOp* c16 = nullptr; TsOp* c32 = nullptr; TsOp* asl = nullptr;
        for (size_t i = 0; i < tsops.size(); ++i) {
            const std::string& n = tsops[i]->name;
            if (n == "A-continuous-simd") a = tsops[i];
            else if (n == "B-explicit16-simd") b16 = tsops[i];
            else if (n == "B-explicit32-simd") b32 = tsops[i];
            else if (n == "C-implicit16-simd") c16 = tsops[i];
            else if (n == "C-implicit32-simd") c32 = tsops[i];
            else if (n == "A-slice8-simd") asl = tsops[i];
        }
        if (a && href) {
            rc.baseline_payload = a->stream.size() >= 32 && href->stream.size() >= 32 && a->stream.size() - 32 == href->stream.size() - 32 &&
                std::memcmp(a->stream.data() + 32, href->stream.data() + 32, a->stream.size() - 32) == 0 &&
                qnts::rd32(a->stream.data() + 24) == qnts::rd32(href->stream.data() + 24);
            if (!rc.baseline_payload) fail("A payload differs from qnfast none for " + s.id);
        }
        rc.c16_eq_a = a && c16 && c16->encoded_bytes == a->encoded_bytes;
        rc.c32_eq_a = a && c32 && c32->encoded_bytes == a->encoded_bytes;
        rc.b16_relation = a && b16 && b16->encoded_bytes == a->encoded_bytes + b16->tail_blocks + b16->batches;
        rc.b32_relation = a && b32 && b32->encoded_bytes == a->encoded_bytes + b32->tail_blocks + b32->batches;
        if (asl && a) {
            const size_t slices = (s.H + 7u) / 8u;
            rc.slice_trailer_relation = asl->encoded_bytes == a->encoded_bytes + 4u + 8u * slices &&
                std::memcmp(asl->stream.data() + 32, a->stream.data() + 32, a->stream.size() - 32) == 0;
        }
        if (!rc.c16_eq_a || !rc.c32_eq_a || !rc.b16_relation || !rc.b32_relation || !rc.slice_trailer_relation) fail("byte relation failed for " + s.id);
        std::printf("[scenario] %s: baseline_payload=%d C16=C32=A=%zu B16=%zu B32=%zu A-slice8=%zu\n", s.id.c_str(), (int)rc.baseline_payload, a ? a->encoded_bytes : 0, b16 ? b16->encoded_bytes : 0, b32 ? b32->encoded_bytes : 0, asl ? asl->encoded_bytes : 0);
        const std::string la0 = loadavg_string();
        measure_ops(ops, samples, warmup, perf, false);
        const std::string la1 = loadavg_string();
        if (do_encode) measure_ops(ops, samples, warmup, perf, true);
        const std::string la2 = loadavg_string();
        std::printf("[done] %s dec-load=%s enc-load=%s\n", s.id.c_str(), la0.c_str(), la2.c_str());
        for (size_t i = 0; i < ops.size(); ++i) {
            const DirSummary ds = summarize(*ops[i], false);
            const DirSummary es = summarize(*ops[i], true);
            std::printf("    %-30s %-7s dec=%9.1f MP/s p95=%8.1f us cyc/B=%6.3f instr/B=%5.2f", ops[i]->name.c_str(), ops[i]->kind.c_str(), ds.mpps, ds.p95_ns / 1000.0, ds.tsc_per_input_byte, ds.instr_per_input_byte);
            if (es.valid) std::printf(" enc=%9.1f MP/s", es.mpps);
            std::printf("\n");
        }
        std::fflush(stdout);
        if (!first) std::fprintf(f, ",\n");
        first = false;
        emit_scenario(f, s, ops, rc, la0, la1, la2);
        std::fflush(f);
    }
    std::fprintf(f, "\n  ],\n  \"perf_multiplexed\": %s,\n", perf.multiplexed ? "true" : "false");
    std::fprintf(f, "  \"loadavg_at_end\": \"%s\",\n", json_escape(loadavg_string()).c_str());
    std::fprintf(f, "  \"sched_getcpu_end\": %d,\n", sched_getcpu());
    std::fprintf(f, "  \"finished_utc\": \"%s\"\n}\n", utc_now().c_str());
    std::fclose(f);
    perf.close_all();
    if (std::rename(tmp_path.c_str(), out_path.c_str()) != 0) fail("rename failed");
    std::printf("[written] %s\n", out_path.c_str());
    return 0;
}