// QOI Next geometry experiment: before/after microbenchmark on real corpus
// odd-size items, matched even crops and unmodified even corpus controls.
// before = untouched lean-hot decoder (same stream, same pin, same round);
// after = geometry decoder.  Every warmup and timed sample is byte-verified.
// Metrics: CLOCK_MONOTONIC_RAW ns median/P5/P95/max, pixels/s, perf_event_open
// cycles/instructions/branches/branch-misses per raw input byte.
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
#include <x86intrin.h>

#include "geometry_dispatch.hpp"

namespace qng = qngeom;
namespace qnh = qnhot;

static void fail(const std::string& msg) { std::fprintf(stderr, "geometry_bench: %s\n", msg.c_str()); std::exit(1); }
double now_raw_ns() { struct timespec ts; if (clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) fail("clock_gettime"); return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec; }
uint64_t rdtscp_now() { unsigned aux = 0; _mm_lfence(); return (uint64_t)__rdtscp(&aux); }
void sleep_ms(int ms) { struct timespec ts; ts.tv_sec = ms / 1000; ts.tv_nsec = (long)(ms % 1000) * 1000000L; while (nanosleep(&ts, &ts) != 0 && errno == EINTR) {} }
double median_sorted(const std::vector<double>& v) { if (v.empty()) return 0.0; const size_t n = v.size(); return (n % 2 == 1) ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]); }
double percentile_sorted(const std::vector<double>& v, double p) { if (v.empty()) return 0.0; const double idx = p * (double)(v.size() - 1); const size_t lo = (size_t)idx; const size_t hi = lo + 1 < v.size() ? lo + 1 : lo; const double frac = idx - (double)lo; return v[lo] * (1.0 - frac) + v[hi] * frac; }
double median_of(std::vector<double> v) { std::sort(v.begin(), v.end()); return median_sorted(v); }
std::string utc_now() { std::time_t t = std::time(0); std::tm tm; gmtime_r(&t, &tm); char b[40]; std::strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &tm); return std::string(b); }
std::string read_small_file(const std::string& path) { std::ifstream in(path.c_str(), std::ios::binary); return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()); }
std::string trim_copy(const std::string& s) { size_t a = 0, b = s.size(); while (a < b && (s[a] == ' ' || s[a] == '\n' || s[a] == '\r' || s[a] == '\t')) ++a; while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\n' || s[b - 1] == '\r' || s[b - 1] == '\t')) --b; return s.substr(a, b - a); }
std::string loadavg_string() { return trim_copy(read_small_file("/proc/loadavg")); }
long proc_status_kb(const std::string& key) { std::ifstream in("/proc/self/status"); std::string line; while (std::getline(in, line)) if (line.compare(0, key.size(), key) == 0) { long v = 0; std::sscanf(line.c_str() + key.size(), ": %ld", &v); return v; } return -1; }
std::string cpu_model() { std::ifstream in("/proc/cpuinfo"); std::string line; while (std::getline(in, line)) if (line.compare(0, 10, "model name") == 0) { const size_t c = line.find(':'); if (c != std::string::npos) return trim_copy(line.substr(c + 1)); } return "unknown"; }
std::string compiler_string() {
#if defined(__clang__)
    return std::string("clang ") + __clang_version__;
#elif defined(__GNUC__)
    return std::string("g++ ") + __VERSION__;
#else
    return "unknown";
#endif
}
std::string json_escape(const std::string& s) { std::string out; for (size_t i = 0; i < s.size(); ++i) { const char c = s[i]; if (c == '\\' || c == '\"') out += '\\'; if (c == '\n') { out += "\\n"; continue; } out += c; } return out; }
std::vector<std::string> split_csv(const std::string& s) { std::vector<std::string> out; size_t p = 0; while (p <= s.size()) { size_t c = s.find(',', p); if (c == std::string::npos) c = s.size(); std::string t = trim_copy(s.substr(p, c - p)); if (!t.empty()) out.push_back(t); p = c + 1; } return out; }

cpu_set_t g_allowed; bool g_allowed_ready = false;
void init_allowed() { CPU_ZERO(&g_allowed); if (sched_getaffinity(0, sizeof g_allowed, &g_allowed) != 0) fail("sched_getaffinity"); g_allowed_ready = true; }
void pin_cpu(int cpu) { if (!g_allowed_ready) init_allowed(); if (cpu < 0 || cpu >= CPU_SETSIZE || !CPU_ISSET(cpu, &g_allowed)) fail("CPU not allowed: " + std::to_string(cpu)); cpu_set_t set; CPU_ZERO(&set); CPU_SET(cpu, &set); if (sched_setaffinity(0, sizeof set, &set) != 0) fail("sched_setaffinity"); }

struct PerfCounters {
    enum { NC = 4 };
    int fd[NC] = { -1, -1, -1, -1 };
    bool multiplexed = false;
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
double calibrate_tsc_ghz() { const double t0 = now_raw_ns(); const uint64_t c0 = rdtscp_now(); sleep_ms(200); const uint64_t c1 = rdtscp_now(); const double t1 = now_raw_ns(); return (double)(c1 - c0) / (t1 - t0); }

struct BenchSpec { const char* id; const char* group; const char* source; uint32_t sw, sh, w, h; };
static const BenchSpec kSpecs[] = {
    // real odd-size corpus items (the regression set)
    { "real_shot_game_character", "odd", "real_shot_game_character", 891, 800, 891, 800 },
    { "real_ribbon_oddh", "odd", "real_ribbon_oddh", 3840, 2401, 3840, 2401 },
    { "real_ribbon_oddw", "odd", "real_ribbon_oddw", 3839, 2400, 3839, 2400 },
    { "real_paper_grey_oddw", "odd", "real_paper_grey_oddw", 3841, 2400, 3841, 2400 },
    { "real_silk_dark", "odd", "real_silk_dark", 2736, 1539, 2736, 1539 },
    { "real_silk_light", "odd", "real_silk_light", 2736, 1539, 2736, 1539 },
    // matched even controls: same content cropped by one row/column (or a full 32-col strip)
    { "ctrl_shot_890x800", "even_matched", "real_shot_game_character", 891, 800, 890, 800 },
    { "ctrl_ribbon_oddh_3840x2400", "even_matched", "real_ribbon_oddh", 3840, 2401, 3840, 2400 },
    { "ctrl_ribbon_oddw_3838x2400", "even_matched", "real_ribbon_oddw", 3839, 2400, 3838, 2400 },
    { "ctrl_ribbon_oddw_3808x2400", "even_matched", "real_ribbon_oddw", 3839, 2400, 3808, 2400 },
    { "ctrl_paper_oddw_3840x2400", "even_matched", "real_paper_grey_oddw", 3841, 2400, 3840, 2400 },
    { "ctrl_silk_dark_2736x1538", "even_matched", "real_silk_dark", 2736, 1539, 2736, 1538 },
    { "ctrl_silk_light_2736x1538", "even_matched", "real_silk_light", 2736, 1539, 2736, 1538 },
    // unmodified even-size corpus controls
    { "real_ribbon_orange", "even_corpus", "real_ribbon_orange", 3840, 2400, 3840, 2400 },
    { "real_paper_pink", "even_corpus", "real_paper_pink", 3840, 2400, 3840, 2400 },
    { "real_paper_pale_blue", "even_corpus", "real_paper_pale_blue", 3840, 2400, 3840, 2400 },
    { "real_land_lake_forest", "even_corpus", "real_land_lake_forest", 3840, 2400, 3840, 2400 },
    { "real_land_sunset_hires", "even_corpus", "real_land_sunset_hires", 6400, 4000, 6400, 4000 }
};
static const size_t kSpecCount = sizeof(kSpecs) / sizeof(kSpecs[0]);

static std::vector<uint8_t> read_file(const std::string& path) { std::ifstream in(path.c_str(), std::ios::binary); if (!in) fail("cannot open " + path); return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()); }
static std::vector<uint8_t> crop_raw(const std::vector<uint8_t>& src, int layout, uint32_t sw, uint32_t sh, uint32_t dw, uint32_t dh) {
    if (dw == sw && dh == sh) return src;
    if (dw > sw || dh > sh || dw == 0 || dh == 0) fail("bad crop");
    if (layout == qng::LAYOUT_RGB24) {
        std::vector<uint8_t> out((size_t)dw * dh * 3u);
        for (uint32_t y = 0; y < dh; ++y) std::memcpy(out.data() + (size_t)y * dw * 3u, src.data() + (size_t)y * sw * 3u, (size_t)dw * 3u);
        return out;
    }
    const uint32_t scw = (sw + 1u) / 2u, sch = (sh + 1u) / 2u, dcw = (dw + 1u) / 2u, dch = (dh + 1u) / 2u;
    const size_t s_y = (size_t)sw * sh, d_y = (size_t)dw * dh;
    const size_t s_c = (size_t)scw * sch, d_c = (size_t)dcw * dch;
    std::vector<uint8_t> out(d_y + 2u * d_c);
    for (uint32_t y = 0; y < dh; ++y) std::memcpy(out.data() + (size_t)y * dw, src.data() + (size_t)y * sw, dw);
    if (layout == qng::LAYOUT_I420) {
        const uint8_t* su = src.data() + s_y; const uint8_t* sv = su + s_c;
        uint8_t* du = out.data() + d_y; uint8_t* dv = du + d_c;
        for (uint32_t y = 0; y < dch; ++y) {
            std::memcpy(du + (size_t)y * dcw, su + (size_t)y * scw, dcw);
            std::memcpy(dv + (size_t)y * dcw, sv + (size_t)y * scw, dcw);
        }
    } else {
        const uint8_t* suv = src.data() + s_y; uint8_t* duv = out.data() + d_y;
        for (uint32_t y = 0; y < dch; ++y) std::memcpy(duv + (size_t)y * dcw * 2u, suv + (size_t)y * scw * 2u, (size_t)dcw * 2u);
    }
    return out;
}

struct Sample { double ns = 0; uint64_t tsc = 0; long long cycles = -1, instr = -1, branches = -1, misses = -1; };
struct DirSummary {
    bool valid = false; size_t samples = 0;
    double median_ns = 0, min_ns = 0, p5_ns = 0, p95_ns = 0, max_ns = 0, mpps = 0;
    double median_tsc = 0, median_cycles = -1, median_instr = -1, median_branches = -1, median_misses = -1;
    double tsc_per_input_byte = 0, hw_cycles_per_input_byte = -1, instr_per_input_byte = -1, branches_per_input_byte = -1, misses_per_input_byte = -1;
};
static DirSummary summarize(const std::vector<Sample>& v, uint64_t pixels, size_t input_bytes) {
    DirSummary r; if (v.empty()) return r; r.valid = true; r.samples = v.size();
    std::vector<double> ns, tsc, cyc, ins, br, bm;
    for (size_t i = 0; i < v.size(); ++i) { ns.push_back(v[i].ns); tsc.push_back((double)v[i].tsc); if (v[i].cycles > 0) cyc.push_back((double)v[i].cycles); if (v[i].instr > 0) ins.push_back((double)v[i].instr); if (v[i].branches >= 0) br.push_back((double)v[i].branches); if (v[i].misses >= 0) bm.push_back((double)v[i].misses); }
    std::sort(ns.begin(), ns.end()); r.min_ns = ns.front(); r.max_ns = ns.back(); r.median_ns = median_sorted(ns); r.p5_ns = percentile_sorted(ns, 0.05); r.p95_ns = percentile_sorted(ns, 0.95);
    r.mpps = r.median_ns > 0 ? ((double)pixels / (r.median_ns * 1e-9)) / 1e6 : 0.0;
    r.median_tsc = median_of(tsc);
    const double inb = input_bytes ? (double)input_bytes : 1.0;
    r.tsc_per_input_byte = r.median_tsc / inb;
    if (cyc.size() == v.size()) { r.median_cycles = median_of(cyc); r.hw_cycles_per_input_byte = r.median_cycles / inb; }
    if (ins.size() == v.size()) { r.median_instr = median_of(ins); r.instr_per_input_byte = r.median_instr / inb; }
    if (br.size() == v.size()) { r.median_branches = median_of(br); r.branches_per_input_byte = r.median_branches / inb; }
    if (bm.size() == v.size()) { r.median_misses = median_of(bm); r.misses_per_input_byte = r.median_misses / inb; }
    return r;
}
static void emit_summary(FILE* f, const DirSummary& s, const std::vector<Sample>& v) {
    std::fprintf(f, "{\"valid\": true, \"samples\": %zu, \"median_ns\": %.1f, \"min_ns\": %.1f, \"p5_ns\": %.1f, \"p95_ns\": %.1f, \"max_ns\": %.1f, \"mpps\": %.4f", s.samples, s.median_ns, s.min_ns, s.p5_ns, s.p95_ns, s.max_ns, s.mpps);
    std::fprintf(f, ", \"median_tsc\": %.1f, \"median_hw_cycles\": %.1f, \"median_hw_instr\": %.1f, \"median_branches\": %.1f, \"median_branch_misses\": %.1f", s.median_tsc, s.median_cycles, s.median_instr, s.median_branches, s.median_misses);
    std::fprintf(f, ", \"tsc_cycles_per_input_byte\": %.6f, \"hw_cycles_per_input_byte\": %.6f, \"instr_per_input_byte\": %.6f, \"branches_per_input_byte\": %.6f, \"branch_misses_per_input_byte\": %.6f", s.tsc_per_input_byte, s.hw_cycles_per_input_byte, s.instr_per_input_byte, s.branches_per_input_byte, s.misses_per_input_byte);
    std::fprintf(f, ", \"samples_ns\": ["); for (size_t i = 0; i < v.size(); ++i) std::fprintf(f, "%s%.1f", i ? ", " : "", v[i].ns);
    std::fprintf(f, "], \"samples_hw_instr\": ["); for (size_t i = 0; i < v.size(); ++i) std::fprintf(f, "%s%lld", i ? ", " : "", v[i].instr);
    std::fprintf(f, "], \"samples_branches\": ["); for (size_t i = 0; i < v.size(); ++i) std::fprintf(f, "%s%lld", i ? ", " : "", v[i].branches);
    std::fprintf(f, "], \"samples_branch_misses\": ["); for (size_t i = 0; i < v.size(); ++i) std::fprintf(f, "%s%lld", i ? ", " : "", v[i].misses);
    std::fprintf(f, "]}");
}

struct Op { const char* name; const char* group; int ref; std::vector<Sample> samples; };

int main(int argc, char** argv) {
    int samples = 25, warmup = 3, cpu = 2, round = 1;
    std::string data_dir = "bin/qoi-next-research/data/round3";
    std::string out_path;
    std::string items_arg = "all", layouts_arg = "rgb24,i420,nv12", policies_arg = "2_4,2_4_5";
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto need = [&]() -> std::string { if (i + 1 >= argc) fail("missing value for " + a); return std::string(argv[++i]); };
        if (a == "--samples") samples = std::atoi(need().c_str());
        else if (a == "--warmup") warmup = std::atoi(need().c_str());
        else if (a == "--cpu") cpu = std::atoi(need().c_str());
        else if (a == "--round") round = std::atoi(need().c_str());
        else if (a == "--data") data_dir = need();
        else if (a == "--out") out_path = need();
        else if (a == "--items") items_arg = need();
        else if (a == "--layouts") layouts_arg = need();
        else if (a == "--policies") policies_arg = need();
        else fail("unknown argument: " + a);
    }
    if (out_path.empty()) fail("--out is required");
    if (samples < 1 || warmup < 0 || round < 1) fail("bad samples/warmup/round");
    pin_cpu(cpu);
    const int pinned_cpu = sched_getcpu();
    const double tsc_ghz = calibrate_tsc_ghz();
    const std::string start_utc = utc_now();
    const std::string load_start = loadavg_string();
    const long hwm_start = proc_status_kb("VmHWM");

    std::vector<int> layouts;
    { std::vector<std::string> t = split_csv(layouts_arg); for (size_t i = 0; i < t.size(); ++i) { if (t[i] == "rgb24") layouts.push_back(qng::LAYOUT_RGB24); else if (t[i] == "i420") layouts.push_back(qng::LAYOUT_I420); else if (t[i] == "nv12") layouts.push_back(qng::LAYOUT_NV12); else fail("bad layout " + t[i]); } }
    std::vector<int> policies;
    { std::vector<std::string> t = split_csv(policies_arg); for (size_t i = 0; i < t.size(); ++i) { if (t[i] == "2_4") policies.push_back(qng::POLICY_2_4); else if (t[i] == "2_4_5") policies.push_back(qng::POLICY_2_4_5); else fail("bad policy " + t[i]); } }
    std::vector<std::string> item_tokens = (items_arg == "all") ? std::vector<std::string>() : split_csv(items_arg);
    auto selected = [&](const BenchSpec& s) {
        if (item_tokens.empty()) return true;
        for (size_t i = 0; i < item_tokens.size(); ++i) if (item_tokens[i] == s.id || item_tokens[i] == s.group) return true;
        return false;
    };
    if (layouts.empty() || policies.empty()) fail("no layouts/policies selected");
    PerfCounters perf; perf.open();
    const bool perf_ok = perf.fd[0] >= 0;
    std::printf("[env] cpu=%d tsc=%.4f gcc=%s loadavg=%s general=%d samples=%d warmup=%d round=%d\n", pinned_cpu, tsc_ghz, compiler_string().c_str(), load_start.c_str(), (int)QN_GEOM_FORCE_GENERAL, samples, warmup, round);
    std::fflush(stdout);
    const std::string tmp_path = out_path + ".tmp";
    FILE* f = std::fopen(tmp_path.c_str(), "wb");
    if (!f) fail("cannot write " + tmp_path);
    std::fprintf(f, "{\n  \"schema\": \"qoi-next-geometry-bench-v1\",\n");
    std::fprintf(f, "  \"round\": %d, \"generated_utc\": \"%s\",\n", round, start_utc.c_str());
    std::fprintf(f, "  \"variant\": \"%s\", \"force_general\": %d, \"simd_available\": %d,\n", (QN_GEOM_FORCE_GENERAL ? "force_general" : "default"), (int)QN_GEOM_FORCE_GENERAL, (int)QNL_HAVE_SSE2);
    std::fprintf(f, "  \"host\": {\"cpu_model\": \"%s\", \"nproc\": %ld, \"kernel\": \"%s\"},\n", json_escape(cpu_model()).c_str(), sysconf(_SC_NPROCESSORS_ONLN), json_escape(trim_copy(read_small_file("/proc/sys/kernel/osrelease"))).c_str());
    std::fprintf(f, "  \"compiler\": \"%s\", \"build_flags\": \"%s\", \"tsc_ghz\": %.5f, \"cpu_pinned\": %d, \"sched_getcpu_start\": %d,\n", json_escape(compiler_string()).c_str(), json_escape(QN_GEOM_BUILD_FLAGS).c_str(), tsc_ghz, cpu, pinned_cpu);
    std::fprintf(f, "  \"samples\": %d, \"warmup\": %d, \"perf_available\": %s, \"perf_multiplexed_at_start\": %s,\n", samples, warmup, perf_ok ? "true" : "false", perf.multiplexed ? "true" : "false");
    std::fprintf(f, "  \"loadavg_at_start\": \"%s\", \"vmhwm_kb_start\": %ld,\n", json_escape(load_start).c_str(), hwm_start);
    std::fprintf(f, "  \"measurement\": \"CLOCK_MONOTONIC_RAW; one decode call per sample; warmup rotations; sample order rotated (s+k)%%ops; every warmup + timed output byte-verified against raw; no cache flush; before=qnhot original lean-hot decoder, after=qngeom geometry decoder; both SIMD unpack\",\n");
    std::fprintf(f, "  \"items\": [\n");
    bool first_item = true;
    int emitted = 0;
    for (size_t si = 0; si < kSpecCount; ++si) {
        const BenchSpec& spec = kSpecs[si];
        if (!selected(spec)) continue;
        for (size_t li = 0; li < layouts.size(); ++li) {
            const int layout = layouts[li];
            const std::string raw_path = data_dir + "/" + spec.source + "/" + qng::layout_name(layout) + ".raw";
            std::vector<uint8_t> src = read_file(raw_path);
            const size_t s_need = qng::raw_bytes_for(layout, spec.sw, spec.sh);
            if (src.size() != s_need) fail("source raw size mismatch " + raw_path);
            std::vector<uint8_t> raw = crop_raw(src, layout, spec.sw, spec.sh, spec.w, spec.h);
            src.clear(); src.shrink_to_fit();
            const size_t need = qng::raw_bytes_for(layout, spec.w, spec.h);
            if (raw.size() != need) fail("target raw size mismatch " + raw_path);
            const uint64_t pixels = (uint64_t)spec.w * (uint64_t)spec.h;
            std::vector<uint8_t> dst(need, 0);
            for (size_t pi = 0; pi < policies.size(); ++pi) {
                const int policy = policies[pi];
                const size_t bound = qng::encode_bound(layout, spec.w, spec.h);
                std::vector<uint8_t> stream(bound, 0xA5);
                size_t n = 0;
                const int e = gdisp::encode(gdisp::REF_GEOM, layout, raw.data(), spec.w, spec.h, stream.data(), bound, &n, policy);
                if (e != qng::DEC_OK || n < 32u || n > bound) fail("encode failed for " + std::string(spec.id) + "/" + qng::layout_name(layout));
                { std::vector<uint8_t> hb(bound, 0x5C); size_t hn = 0; const int he = gdisp::encode(gdisp::REF_HOT, layout, raw.data(), spec.w, spec.h, hb.data(), bound, &hn, policy); if (he != qng::DEC_OK || hn != n || std::memcmp(hb.data(), stream.data(), n) != 0) fail("geometry encoder != original encoder for " + std::string(spec.id)); }
                const std::string load_before = loadavg_string();
                Op ops[2];
                ops[0].name = "before"; ops[0].group = "before"; ops[0].ref = gdisp::REF_HOT;
                ops[1].name = "after"; ops[1].group = "after"; ops[1].ref = gdisp::REF_GEOM;
                const size_t nops = 2;
                auto decode_once = [&](Op& op) {
                    const int st = gdisp::decode(op.ref, layout, stream.data(), n, dst.data(), dst.size(), spec.w, spec.h, qng::UNPACK_SIMD, policy);
                    if (st != qng::DEC_OK) fail(std::string(op.name) + " decode failed: " + qng::status_name(st));
                    if (std::memcmp(dst.data(), raw.data(), need) != 0) fail(std::string(op.name) + " decode output mismatch");
                };
                for (int w = 0; w < warmup; ++w) for (size_t k = 0; k < nops; ++k) decode_once(ops[(w + k) % nops]);
                for (int s = 0; s < samples; ++s) {
                    for (size_t k = 0; k < nops; ++k) {
                        Op& op = ops[((size_t)s + k) % nops];
                        long long c[PerfCounters::NC];
                        perf.start();
                        const double t0 = now_raw_ns(); const uint64_t c0 = rdtscp_now();
                        const int st = gdisp::decode(op.ref, layout, stream.data(), n, dst.data(), dst.size(), spec.w, spec.h, qng::UNPACK_SIMD, policy);
                        const uint64_t c1 = rdtscp_now(); const double t1 = now_raw_ns();
                        perf.stop(c);
                        if (st != qng::DEC_OK || std::memcmp(dst.data(), raw.data(), need) != 0) fail("timed sample verification failed for " + std::string(op.name) + "/" + spec.id);
                        Sample sm; sm.ns = t1 - t0; sm.tsc = c1 - c0; sm.cycles = c[0]; sm.instr = c[1]; sm.branches = c[2]; sm.misses = c[3];
                        op.samples.push_back(sm);
                    }
                }
                const std::string load_after = loadavg_string();
                if (!first_item) std::fprintf(f, ",\n"); first_item = false;
                std::fprintf(f, "    {\"id\": \"%s\", \"group\": \"%s\", \"source\": \"%s\", \"layout\": \"%s\", \"width\": %u, \"height\": %u, \"pixels\": %llu, \"input_bytes\": %zu, \"policy\": \"%s\", \"stream_bytes\": %zu, \"bpp\": %.6f, \"loadavg_before\": \"%s\", \"loadavg_after\": \"%s\", \"ops\": [\n",
                            json_escape(spec.id).c_str(), json_escape(spec.group).c_str(), json_escape(spec.source).c_str(), qng::layout_name(layout), spec.w, spec.h, (unsigned long long)pixels, need, qng::policy_name(policy), n, 8.0 * (double)n / (double)pixels, json_escape(load_before).c_str(), json_escape(load_after).c_str());
                for (size_t oi = 0; oi < nops; ++oi) {
                    const DirSummary ds = summarize(ops[oi].samples, pixels, need);
                    std::fprintf(f, "      {\"name\": \"%s\", \"group\": \"%s\", \"decode\": ", ops[oi].name, ops[oi].group);
                    emit_summary(f, ds, ops[oi].samples);
                    std::fprintf(f, "}%s\n", oi + 1 < nops ? "," : "");
                }
                std::fprintf(f, "    ]}");
                ++emitted;
                std::printf("[done] %-32s %-5s %-5s before=%.4f G after=%.4f G load=%s\n", spec.id, qng::layout_name(layout), qng::policy_name(policy),
                            ops[0].samples.empty() ? 0.0 : summarize(ops[0].samples, pixels, need).mpps / 1000.0,
                            ops[1].samples.empty() ? 0.0 : summarize(ops[1].samples, pixels, need).mpps / 1000.0, load_after.c_str());
                std::fflush(stdout);
            }
        }
    }
    if (emitted == 0) fail("no items selected");
    const std::string load_end = loadavg_string();
    std::fprintf(f, "\n  ],\n  \"loadavg_at_end\": \"%s\", \"vmhwm_kb_end\": %ld, \"perf_multiplexed_any\": %s,\n  \"items_emitted\": %d\n}\n", json_escape(load_end).c_str(), proc_status_kb("VmHWM"), perf.multiplexed ? "true" : "false", emitted);
    std::fclose(f);
    if (std::rename(tmp_path.c_str(), out_path.c_str()) != 0) fail("rename failed");
    std::printf("[written] %s (%d item-policy rows, loadavg %s -> %s)\n", out_path.c_str(), emitted, load_start.c_str(), load_end.c_str());
    return 0;
}
