#include "qoypp_bench_image.hpp"
#include "bench_stats.hpp"
#include "bench_alloc_counter.hpp"
#include "qoy_ref.h"
#include "qoy_ref_default.h"

#ifndef QOY_NO_STDIO
#define QOY_NO_STDIO
#endif
#include "qoy.h"

#include "qoypp.hpp"

#include <algorithm>
#include <chrono>
#include <cerrno>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#if defined(__linux__)
#include <sched.h>
#include <sys/utsname.h>
#include <unistd.h>
#endif

#ifndef QOYPP_BENCH_BUILD_FLAGS
#define QOYPP_BENCH_BUILD_FLAGS unknown
#endif

#define QOYPP_BENCH_STRINGIFY_IMPL(x) #x
#define QOYPP_BENCH_STRINGIFY(x) QOYPP_BENCH_STRINGIFY_IMPL(x)

static const char* const kCompileDate = __DATE__ " " __TIME__;

namespace {

using qoypp_bench::layout_kind;

enum class direction { encode, decode };

const char* dir_str(direction d) noexcept {
    return (d == direction::encode) ? "encode" : "decode";
}

enum class path_id { whole, range, range_vec, single, chunk1m, chunk64k, chunk4k, chunk1to16, whole_e2e, chunk4k_ptr };
enum class ref_kind { qoy_core_arena, qoypp_whole, none, qoy_default_e2e };

struct path_spec {
    path_id id;
    const char* id_str;
    const char* label;
    ref_kind ref;
    bool has_threshold;
    double threshold;
    std::size_t fixed_chunk;
    bool varying_chunk;
    bool encode_supported;
    bool decode_supported;
};

const std::vector<path_spec>& path_list() {
    static const std::vector<path_spec> specs = {
        {path_id::whole, "whole", "whole-image pointer", ref_kind::qoy_core_arena, true, 0.98, 0, false, true, true},
        {path_id::range, "range", "contiguous range (pointer pair)", ref_kind::qoypp_whole, true, 0.98, 0, false, true, true},
        {path_id::range_vec, "range_vec", "range vector iterator (diagnostic)", ref_kind::qoypp_whole, false, 0.0, 0, false, true, true},
        {path_id::single, "single", "single streaming append (pointer)", ref_kind::qoy_core_arena, true, 0.98, 0, false, true, true},
        {path_id::chunk1m, "chunk1m", "streaming append 1 MiB (iterators)", ref_kind::qoy_core_arena, true, 0.98, 1024U * 1024U, false, true, true},
        {path_id::chunk64k, "chunk64k", "streaming append 64 KiB (iterators)", ref_kind::qoy_core_arena, true, 0.97, 64U * 1024U, false, true, true},
        {path_id::chunk4k, "chunk4k", "streaming append 4 KiB (iterators)", ref_kind::qoy_core_arena, true, 0.95, 4096U, false, true, true},
        {path_id::chunk1to16, "chunk1to16", "streaming decode 1-16 B (iterators)", ref_kind::none, false, 0.0, 0, true, false, true},
        {path_id::whole_e2e, "whole_e2e", "whole-image end-to-end", ref_kind::qoy_default_e2e, false, 0.0, 0, false, true, true},
        {path_id::chunk4k_ptr, "chunk4k_ptr", "streaming 4 KiB pointer (diagnostic)", ref_kind::qoy_core_arena, false, 0.0, 4096U, false, true, true},
    };
    return specs;
}

struct options {
    int samples = 25;
    int repeats = 1;
    int warmup = 3;
    int prewarm_ms = 200;
    int cpu = 0;
    std::uint32_t size = 1024;
    int bootstrap = 10000;
    std::uint64_t seed = 0x514f595050ULL;
    bool retest = true;
    int retest_rounds = 2;
    double retest_scale = 1.5;
    int retest_sample_mult = 2;
    int retest_repeat_mult = 2;
    std::uint32_t max_retest_dim = 4096;
    std::vector<std::string> filters;
    std::vector<std::string> cases;
    std::vector<std::string> paths;
    std::vector<std::string> layouts;
    std::string directions = "both";
    std::string report_path;
    std::string json_path;
    std::string frame_file;
    std::uint32_t frame_width = 0;
    std::uint32_t frame_height = 0;
    bool list = false;
    bool allow_few_samples = false;
};

void print_usage(std::ostream& os) {
    os << "Usage: qoypp_bench [options]\n"
       << "\n"
       << "Benchmark paths (docs/qoypp-design.md 5.3): whole, range (raw pointer pair),\n"
       << "range_vec (vector iterator diagnostic, no threshold), single, chunk1m,\n"
       << "chunk64k, chunk4k, chunk1to16 (decode 1-16 B, no threshold), whole_e2e\n"
       << "(end-to-end, no threshold), chunk4k_ptr (pointer-chunk diagnostic);\n"
       << "each runs encode and decode unless restricted.\n"
       << "\n"
       << "Options:\n"
       << "  --samples N       paired samples per item (default 25, minimum 15)\n"
       << "  --repeats N       inner timed repetitions per sample (default 1)\n"
       << "  --warmup N        warmup runs per side per item (default 3)\n"
       << "  --prewarm-ms N    global CPU/cache prewarm before measuring (default 200)\n"
       << "  --cpu N           CPU to pin to; -1 picks the first allowed CPU (default 0)\n"
       << "  --size N          image width and height (default 1024; odd cases use the\n"
       << "                    largest odd dimension not exceeding N)\n"
       << "  --bootstrap N     bootstrap resamples for 95% CI (default 10000)\n"
       << "  --seed N          PRNG seed for bootstrap (default 0x514f595050)\n"
       << "  --filter LIST     comma-separated case-insensitive substrings matched\n"
       << "                    against case/layout/path/label/direction (OR semantics)\n"
       << "  --cases LIST      comma-separated content case ids to run\n"
       << "  --layouts LIST    comma-separated layouts: yuv420p, yuva420p, nv12\n"
       << "  --paths LIST      comma-separated path ids/aliases to run\n"
       << "  --directions D    encode, decode or both (default both)\n"
       << "  --frame-file F    external raw NV12 frame for the frame_file case\n"
       << "  --frame-width W   external frame width\n"
       << "  --frame-height H  external frame height\n"
       << "  --report FILE     write the human-readable report to FILE (default stdout)\n"
       << "  --json FILE       write machine-readable JSON to FILE\n"
       << "                    (default qoypp_bench_results.json)\n"
       << "  --no-retest       disable automatic retest of fail/retest items\n"
       << "  --retest-rounds N max retest rounds for inconclusive items (default 2)\n"
       << "  --retest-scale F  image dimension multiplier per retest round (default 1.5)\n"
       << "  --retest-samples-mult N  sample multiplier per retest round (default 2)\n"
       << "  --retest-repeats-mult N  inner repeat multiplier per retest round (default 2)\n"
       << "  --max-retest-dim N       cap for retest image dimension (default 4096)\n"
       << "  --allow-few-samples      allow fewer than 15 samples (debug only)\n"
       << "  --list            list cases, layouts and paths, then exit\n"
       << "  --help            show this help\n";
}

[[noreturn]] void fail(const std::string& message) {
    std::cerr << "qoypp_bench: error: " << message << "\n";
    std::exit(2);
}

std::string trim_copy(const std::string& s) {
    std::size_t a = 0;
    std::size_t b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

std::string lower_copy(std::string s) {
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] >= 'A' && s[i] <= 'Z') s[i] = static_cast<char>(s[i] - 'A' + 'a');
    }
    return s;
}

std::vector<std::string> split_csv(const std::string& text) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t comma = text.find(',', start);
        const std::string part = trim_copy(text.substr(start, (comma == std::string::npos) ? std::string::npos : comma - start));
        if (!part.empty()) out.push_back(part);
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return out;
}

std::string normalize_path_token(const std::string& raw) {
    const std::string t = lower_copy(trim_copy(raw));
    if (t == "whole" || t == "whole-image" || t == "pointer" || t == "raw") return "whole";
    if (t == "range" || t == "contiguous-range") return "range";
    if (t == "range_vec" || t == "range-vec" || t == "range-vector" || t == "vector-range" || t == "range-iterator") return "range_vec";
    if (t == "single" || t == "stream" || t == "stream1" || t == "stream-single") return "single";
    if (t == "chunk1m" || t == "1m" || t == "1mib" || t == "stream1m") return "chunk1m";
    if (t == "chunk64k" || t == "64k" || t == "64kib" || t == "stream64k") return "chunk64k";
    if (t == "chunk4k" || t == "4k" || t == "4kib" || t == "stream4k") return "chunk4k";
    if (t == "chunk1to16" || t == "1to16" || t == "1-16" || t == "stream1to16") return "chunk1to16";
    if (t == "whole_e2e" || t == "e2e" || t == "end-to-end" || t == "whole-e2e") return "whole_e2e";
    if (t == "chunk4k_ptr" || t == "chunk4kptr" || t == "ptr4k" || t == "4k_ptr" || t == "pointer-chunk") return "chunk4k_ptr";
    return "";
}

std::string normalize_layout_token(const std::string& raw) {
    const std::string t = lower_copy(trim_copy(raw));
    if (t == "yuv420p" || t == "yuv" || t == "420p" || t == "i420") return "yuv420p";
    if (t == "yuva420p" || t == "yuva" || t == "420p4" || t == "yuva-420p") return "yuva420p";
    if (t == "nv12" || t == "nv-12") return "nv12";
    return "";
}

long long parse_i64(const std::string& key, const std::string& value) {
    char* end = nullptr;
    errno = 0;
    const long long v = std::strtoll(value.c_str(), &end, 0);
    if (errno != 0 || end == value.c_str() || *end != '\0') {
        fail("invalid integer for " + key + ": " + value);
    }
    return v;
}

double parse_double(const std::string& key, const std::string& value) {
    char* end = nullptr;
    errno = 0;
    const double v = std::strtod(value.c_str(), &end);
    if (errno != 0 || end == value.c_str() || *end != '\0' || !std::isfinite(v)) {
        fail("invalid number for " + key + ": " + value);
    }
    return v;
}

void parse_options(int argc, char** argv, options& opts) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        std::string key = arg;
        std::string value;
        bool has_value = false;
        const std::size_t eq = arg.find('=');
        if (eq != std::string::npos) {
            key = arg.substr(0, eq);
            value = arg.substr(eq + 1);
            has_value = true;
        }
        const auto need_value = [&]() -> std::string {
            if (has_value) return value;
            if (i + 1 >= argc) fail("missing value for " + key);
            return argv[++i];
        };
        if (key == "--help" || key == "-h") {
            print_usage(std::cout);
            std::exit(0);
        } else if (key == "--list") {
            opts.list = true;
        } else if (key == "--allow-few-samples") {
            opts.allow_few_samples = true;
        } else if (key == "--no-retest") {
            opts.retest = false;
        } else if (key == "--retest") {
            opts.retest = true;
        } else if (key == "--samples") {
            opts.samples = static_cast<int>(parse_i64(key, need_value()));
        } else if (key == "--repeats") {
            opts.repeats = static_cast<int>(parse_i64(key, need_value()));
        } else if (key == "--warmup") {
            opts.warmup = static_cast<int>(parse_i64(key, need_value()));
        } else if (key == "--prewarm-ms") {
            opts.prewarm_ms = static_cast<int>(parse_i64(key, need_value()));
        } else if (key == "--cpu") {
            opts.cpu = static_cast<int>(parse_i64(key, need_value()));
        } else if (key == "--size") {
            const long long v = parse_i64(key, need_value());
            if (v < 16 || v > 4096) fail("--size must be in [16, 4096]");
            opts.size = static_cast<std::uint32_t>(v);
        } else if (key == "--bootstrap") {
            opts.bootstrap = static_cast<int>(parse_i64(key, need_value()));
        } else if (key == "--seed") {
            const std::string text = need_value();
            char* end = nullptr;
            errno = 0;
            const unsigned long long v = std::strtoull(text.c_str(), &end, 0);
            if (errno != 0 || end == text.c_str() || *end != '\0') fail("invalid integer for --seed: " + text);
            opts.seed = static_cast<std::uint64_t>(v);
        } else if (key == "--filter") {
            const std::vector<std::string> parts = split_csv(need_value());
            for (const std::string& p : parts) opts.filters.push_back(lower_copy(p));
        } else if (key == "--cases") {
            const std::vector<std::string> parts = split_csv(need_value());
            for (const std::string& p : parts) opts.cases.push_back(p);
        } else if (key == "--layouts") {
            const std::vector<std::string> parts = split_csv(need_value());
            for (const std::string& p : parts) {
                const std::string norm = normalize_layout_token(p);
                if (norm.empty()) fail("unknown layout in --layouts: " + p);
                opts.layouts.push_back(norm);
            }
        } else if (key == "--paths") {
            const std::vector<std::string> parts = split_csv(need_value());
            for (const std::string& p : parts) {
                const std::string norm = normalize_path_token(p);
                if (norm.empty()) fail("unknown path in --paths: " + p);
                opts.paths.push_back(norm);
            }
        } else if (key == "--directions") {
            const std::string v = lower_copy(trim_copy(need_value()));
            if (v != "encode" && v != "decode" && v != "both") fail("--directions must be encode, decode or both");
            opts.directions = v;
        } else if (key == "--frame-file") {
            opts.frame_file = need_value();
        } else if (key == "--frame-width") {
            const long long v = parse_i64(key, need_value());
            if (v < 1 || v > 16384) fail("--frame-width must be in [1, 16384]");
            opts.frame_width = static_cast<std::uint32_t>(v);
        } else if (key == "--frame-height") {
            const long long v = parse_i64(key, need_value());
            if (v < 1 || v > 16384) fail("--frame-height must be in [1, 16384]");
            opts.frame_height = static_cast<std::uint32_t>(v);
        } else if (key == "--report") {
            opts.report_path = need_value();
        } else if (key == "--json") {
            opts.json_path = need_value();
        } else if (key == "--retest-rounds") {
            opts.retest_rounds = static_cast<int>(parse_i64(key, need_value()));
        } else if (key == "--retest-scale") {
            opts.retest_scale = parse_double(key, need_value());
        } else if (key == "--retest-samples-mult") {
            opts.retest_sample_mult = static_cast<int>(parse_i64(key, need_value()));
        } else if (key == "--retest-repeats-mult") {
            opts.retest_repeat_mult = static_cast<int>(parse_i64(key, need_value()));
        } else if (key == "--max-retest-dim") {
            const long long v = parse_i64(key, need_value());
            if (v < 16 || v > 8192) fail("--max-retest-dim must be in [16, 8192]");
            opts.max_retest_dim = static_cast<std::uint32_t>(v);
        } else {
            fail("unknown option: " + arg + " (use --help)");
        }
    }
    if (opts.samples < 15 && !opts.allow_few_samples) {
        fail("--samples must be at least 15 for non-inferiority testing (use --allow-few-samples only for debugging)");
    }
    if (opts.samples < 1) fail("--samples must be positive");
    if (opts.repeats < 1) fail("--repeats must be positive");
    if (opts.warmup < 0) fail("--warmup must be non-negative");
    if (opts.prewarm_ms < 0) fail("--prewarm-ms must be non-negative");
    if (opts.bootstrap < 100) fail("--bootstrap must be at least 100");
    if (opts.retest_rounds < 0) fail("--retest-rounds must be non-negative");
    if (opts.retest_scale < 1.0) fail("--retest-scale must be >= 1.0");
    if (opts.retest_sample_mult < 1) fail("--retest-samples-mult must be >= 1");
    if (opts.retest_repeat_mult < 1) fail("--retest-repeats-mult must be >= 1");
    if (opts.max_retest_dim < opts.size) opts.max_retest_dim = opts.size;
    if ((opts.frame_width == 0) != (opts.frame_height == 0)) fail("--frame-width and --frame-height must be given together");
    if (!opts.frame_file.empty() && (opts.frame_width == 0 || opts.frame_height == 0)) {
        fail("--frame-file requires --frame-width and --frame-height");
    }
    if (opts.json_path.empty() && !opts.list) opts.json_path = "qoypp_bench_results.json";
}

// ---------------------------------------------------------------------------
// Environment metadata and CPU pinning
// ---------------------------------------------------------------------------

struct meta_info {
    std::string generated_utc;
    std::string hostname;
    std::string os_sysname;
    std::string os_release;
    std::string os_machine;
    std::string cpu_model;
    std::string allowed_cpus;
    std::string pinned_cpu;
    std::string governor;
    std::string freq_before_khz;
    std::string freq_after_khz;
    std::string freq_source;
    double freq_basis_khz = 0.0;
    std::string loadavg_before;
    std::string loadavg_after;
    std::string online_cpus;
    std::string compiler;
    std::string build_flags;
    std::string compile_date;
    bool optimize_enabled = false;
    bool qoypp_header_present = true;
};

std::string read_first_line(const std::string& path) {
    std::ifstream in(path.c_str());
    std::string line;
    if (in) std::getline(in, line);
    return trim_copy(line);
}

std::string read_proc_status_field(const std::string& field) {
    std::ifstream in("/proc/self/status");
    std::string line;
    while (std::getline(in, line)) {
        if (line.compare(0, field.size(), field) == 0) {
            const std::size_t colon = line.find(':');
            return (colon == std::string::npos) ? std::string() : trim_copy(line.substr(colon + 1));
        }
    }
    return std::string();
}

std::string read_cpu_model() {
    std::ifstream in("/proc/cpuinfo");
    std::string line;
    while (std::getline(in, line)) {
        if (line.compare(0, 10, "model name") == 0) {
            const std::size_t colon = line.find(':');
            if (colon != std::string::npos) return trim_copy(line.substr(colon + 1));
        }
    }
    return "unknown";
}

double parse_positive_khz(const std::string& text) {
    if (text.empty()) return 0.0;
    char* end = nullptr;
    errno = 0;
    const double v = std::strtod(text.c_str(), &end);
    if (errno != 0 || end == text.c_str() || v <= 0.0 || !std::isfinite(v)) return 0.0;
    return v;
}

double read_cpuinfo_freq_khz() {
    std::ifstream in("/proc/cpuinfo");
    std::string line;
    while (std::getline(in, line)) {
        if (line.compare(0, 7, "cpu MHz") == 0) {
            const std::size_t colon = line.find(':');
            if (colon == std::string::npos) continue;
            const double mhz = parse_positive_khz(trim_copy(line.substr(colon + 1)));
            if (mhz > 0.0) return mhz * 1000.0;
        }
    }
    return 0.0;
}

std::string utc_now() {
    const std::time_t now = std::time(nullptr);
    std::tm tmv;
#if defined(_WIN32)
    gmtime_s(&tmv, &now);
#else
    gmtime_r(&now, &tmv);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tmv);
    return std::string(buf);
}

int pin_to_cpu(int requested, std::string& chosen_text, std::string& error) {
#if defined(__linux__)
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    if (sched_getaffinity(0, sizeof(allowed), &allowed) != 0) {
        error = "sched_getaffinity failed";
        return -1;
    }
    int chosen = requested;
    if (chosen < 0) {
        chosen = -1;
        for (int c = 0; c < CPU_SETSIZE; ++c) {
            if (CPU_ISSET(c, &allowed)) { chosen = c; break; }
        }
    }
    if (chosen < 0 || chosen >= CPU_SETSIZE || !CPU_ISSET(chosen, &allowed)) {
        std::ostringstream ss;
        ss << "CPU " << requested << " is not in the allowed affinity mask";
        error = ss.str();
        return -1;
    }
    cpu_set_t one;
    CPU_ZERO(&one);
    CPU_SET(chosen, &one);
    if (sched_setaffinity(0, sizeof(one), &one) != 0) {
        error = "sched_setaffinity failed";
        return -1;
    }
    std::ostringstream text;
    text << chosen;
    chosen_text = text.str();
    return chosen;
#else
    (void)requested;
    (void)chosen_text;
    error = "CPU pinning is only implemented on Linux";
    return -1;
#endif
}

meta_info collect_meta(int pinned_cpu) {
    meta_info m;
    m.generated_utc = utc_now();
    char host[256];
    host[0] = '\0';
#if defined(__linux__) || defined(__APPLE__) || defined(__unix__)
    if (gethostname(host, sizeof(host)) == 0) host[sizeof(host) - 1] = '\0';
#endif
    m.hostname = host;
#if defined(__linux__)
    struct utsname u;
    if (uname(&u) == 0) {
        m.os_sysname = u.sysname;
        m.os_release = u.release;
        m.os_machine = u.machine;
    }
#endif
    m.cpu_model = read_cpu_model();
    m.allowed_cpus = read_proc_status_field("Cpus_allowed_list:");
    {
        std::ostringstream ss;
        ss << pinned_cpu;
        m.pinned_cpu = ss.str();
    }
    const std::string cpu_base = "/sys/devices/system/cpu/cpu" + std::to_string(pinned_cpu >= 0 ? pinned_cpu : 0) + "/cpufreq/";
    m.governor = read_first_line(cpu_base + "scaling_governor");
    m.freq_before_khz = read_first_line(cpu_base + "scaling_cur_freq");
    m.loadavg_before = read_first_line("/proc/loadavg");
    m.online_cpus = read_first_line("/sys/devices/system/cpu/online");
    m.compile_date = kCompileDate;
#if defined(__clang__)
    m.compiler = std::string("clang ") + __clang_version__;
#elif defined(__GNUC__)
    m.compiler = std::string("gcc ") + __VERSION__;
#else
    m.compiler = "unknown";
#endif
    m.build_flags = QOYPP_BENCH_STRINGIFY(QOYPP_BENCH_BUILD_FLAGS);
#if defined(__OPTIMIZE__)
    m.optimize_enabled = true;
#else
    m.optimize_enabled = false;
#endif
    m.qoypp_header_present = true;
    m.freq_basis_khz = parse_positive_khz(m.freq_before_khz);
    m.freq_source = "sysfs scaling_cur_freq";
    if (m.freq_basis_khz <= 0.0) {
        m.freq_basis_khz = read_cpuinfo_freq_khz();
        m.freq_source = (m.freq_basis_khz > 0.0) ? "/proc/cpuinfo cpu MHz" : "unavailable";
    }
    return m;
}

// ---------------------------------------------------------------------------
// Input cases and reference encoding
// ---------------------------------------------------------------------------

struct built_case {
    std::string id;
    std::string description;
    qoypp_bench::content_kind content = qoypp_bench::content_kind::noise;
    layout_kind layout = layout_kind::yuv420p;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t cw = 0;
    std::uint32_t ch = 0;
    bool alpha = false;
    int channels = 3;
    qoypp_bench::planar_image planar;
    qoypp_bench::layout_image image;
    std::vector<std::uint8_t> ref_blocks;
    std::uint64_t ref_blocks_bytes = 0;
    std::vector<std::uint8_t> encoded;
    std::vector<std::uint8_t> arena;
    qoypp::desc pp_desc{};
    qoy_desc ref_desc{};
    std::uint64_t pixel_count = 0;
    std::uint64_t raw_bytes = 0;
    std::uint64_t encoded_bytes = 0;
    std::uint64_t encode_bound = 0;
    std::uint8_t header_format = 0;
};

struct case_meta {
    std::string id;
    std::string description;
    layout_kind layout = layout_kind::yuv420p;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    int channels = 3;
    std::uint64_t pixel_count = 0;
    std::uint64_t raw_bytes = 0;
    std::uint64_t encoded_bytes = 0;
    std::uint64_t encode_bound = 0;
    double bits_per_pixel = 0.0;
};

struct dims {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

std::uint8_t qoypp_format(layout_kind layout) noexcept {
    switch (layout) {
    case layout_kind::yuv420p: return static_cast<std::uint8_t>(qoypp::yuv420p);
    case layout_kind::yuva420p: return static_cast<std::uint8_t>(qoypp::yuva420p);
    case layout_kind::nv12: return static_cast<std::uint8_t>(qoypp::nv12);
    }
    return static_cast<std::uint8_t>(qoypp::yuv420p);
}

std::uint64_t qoy_encode_max_size(std::uint32_t width, std::uint32_t height, bool alpha) noexcept {
    const std::uint64_t iw = (static_cast<std::uint64_t>(width) + 1u) & ~1ULL;
    const std::uint64_t ih = (static_cast<std::uint64_t>(height) + 1u) & ~1ULL;
    const std::uint64_t blocks = (iw * ih + 3ULL) >> 2;
    return 14ULL + blocks * (alpha ? 12ULL : 7ULL) + 8ULL;
}

built_case build_case(const qoypp_bench::image_spec& spec, layout_kind layout,
                      std::uint32_t width, std::uint32_t height, const options& opts) {
    built_case c;
    c.id = spec.id;
    c.description = spec.description;
    c.content = spec.content;
    c.layout = layout;
    c.width = width;
    c.height = height;
    c.cw = (width + 1u) / 2u;
    c.ch = (height + 1u) / 2u;
    c.alpha = (layout == layout_kind::yuva420p);
    c.channels = c.alpha ? 4 : 3;
    if (spec.content == qoypp_bench::content_kind::external_nv12) {
        std::string error;
        if (!qoypp_bench::load_nv12_frame(opts.frame_file, width, height, c.planar, error)) {
            fail(error);
        }
    } else {
        c.planar = qoypp_bench::generate_planar(spec, width, height);
    }
    c.image = qoypp_bench::make_layout_image(c.planar, layout);
    c.ref_blocks = qoypp_bench::make_reference_blocks(c.planar, c.alpha);
    c.ref_blocks_bytes = static_cast<std::uint64_t>(c.cw) * c.ch * (c.alpha ? 10ULL : 6ULL);
    if (c.ref_blocks.size() < c.ref_blocks_bytes + (c.alpha ? 0u : 4u)) {
        fail("internal error: reference block buffer too small for " + c.id);
    }
    c.pp_desc.width = width;
    c.pp_desc.height = height;
    c.pp_desc.format = qoypp_format(layout);
    c.pp_desc.colorspace = static_cast<std::uint8_t>(qoypp::srgb);
    c.ref_desc.width = width;
    c.ref_desc.height = height;
    c.ref_desc.channels = static_cast<unsigned char>(c.channels);
    c.ref_desc.colorspace = static_cast<unsigned char>(qoypp::srgb);
    c.pixel_count = static_cast<std::uint64_t>(width) * height;
    c.raw_bytes = c.image.y.size();
    if (layout == layout_kind::nv12) c.raw_bytes += c.image.uv.size();
    else {
        c.raw_bytes += c.image.u.size() + c.image.v.size();
        if (layout == layout_kind::yuva420p) c.raw_bytes += c.image.a.size();
    }
    const qoypp::result bound = qoypp::encode_bound(c.pp_desc);
    if (bound.ec != qoypp::error::ok || bound.size == 0) {
        fail("qoypp::encode_bound failed for case " + c.id + "/" + qoypp_bench::layout_id(layout));
    }
    c.encode_bound = bound.size;
    const std::uint64_t ycbcra_bytes = static_cast<std::uint64_t>(c.cw) * c.ch * (c.alpha ? 10ULL : 6ULL);
    const std::uint64_t arena_max = std::max(qoy_encode_max_size(width, height, c.alpha), ycbcra_bytes);
    c.arena.assign(static_cast<std::size_t>(arena_max + 64ULL), 0u);
    qoy_ref_set_arena(c.arena.data());
    const int encoded_len = qoy_ref_encode_blocks(c.ref_blocks.data(), width, height,
        static_cast<unsigned>(c.channels), static_cast<unsigned>(c.ref_desc.colorspace));
    if (encoded_len <= 0 || static_cast<std::uint64_t>(encoded_len) > c.arena.size()) {
        fail("reference qoy_encode failed for case " + c.id + "/" + qoypp_bench::layout_id(layout));
    }
    c.encoded.assign(c.arena.data(), c.arena.data() + encoded_len);
    c.encoded_bytes = static_cast<std::uint64_t>(c.encoded.size());
    if (qoy_ref_decode_blocks(c.encoded.data(), static_cast<int>(c.encoded.size()),
                              static_cast<unsigned>(c.channels)) != 0) {
        fail("reference qoy_decode failed for case " + c.id + "/" + qoypp_bench::layout_id(layout));
    }
    if (std::memcmp(c.arena.data(), c.ref_blocks.data(), static_cast<std::size_t>(c.ref_blocks_bytes)) != 0) {
        fail("reference qoy round-trip block mismatch for case " + c.id + "/" + qoypp_bench::layout_id(layout));
    }
    c.header_format = static_cast<std::uint8_t>(c.alpha ? qoypp::yuva420p : qoypp::yuv420p);
    return c;
}

case_meta make_case_meta(const built_case& c) {
    case_meta m;
    m.id = c.id;
    m.description = c.description;
    m.layout = c.layout;
    m.width = c.width;
    m.height = c.height;
    m.channels = c.channels;
    m.pixel_count = c.pixel_count;
    m.raw_bytes = c.raw_bytes;
    m.encoded_bytes = c.encoded_bytes;
    m.encode_bound = c.encode_bound;
    m.bits_per_pixel = (c.pixel_count != 0)
        ? (static_cast<double>(c.encoded_bytes) * 8.0 / static_cast<double>(c.pixel_count)) : 0.0;
    return m;
}

// ---------------------------------------------------------------------------
// Workload construction and timed execution
// ---------------------------------------------------------------------------

struct chunk_plan {
    std::uint64_t fixed = 0;
    bool varying = false;
};

struct slice_shape {
    std::uint64_t k = 0;
    std::uint64_t y_off = 0;
    std::uint64_t y_len = 0;
    std::uint64_t c_off = 0;
    std::uint64_t c_len = 0;
};

std::uint64_t row_bytes_for(layout_kind layout, std::uint32_t width) noexcept {
    const std::uint64_t cw = (static_cast<std::uint64_t>(width) + 1u) / 2u;
    const std::uint64_t y = 2ULL * width;
    const std::uint64_t a = (layout == layout_kind::yuva420p) ? (2ULL * width) : 0ULL;
    return y + a + 2ULL * cw;
}

slice_shape slice_at(const built_case& c, std::uint64_t rows_done, std::uint64_t target) {
    slice_shape s;
    const std::uint64_t remaining = static_cast<std::uint64_t>(c.ch) - rows_done;
    const std::uint64_t row_bytes = row_bytes_for(c.layout, c.width);
    std::uint64_t k = (target + row_bytes / 2u) / row_bytes;
    if (k < 1u) k = 1u;
    if (k > remaining) k = remaining;
    s.k = k;
    const std::uint64_t row_start = std::min<std::uint64_t>(rows_done * 2u, c.height);
    const std::uint64_t row_end = std::min<std::uint64_t>((rows_done + k) * 2u, c.height);
    s.y_off = row_start * c.width;
    s.y_len = (row_end - row_start) * c.width;
    s.c_off = rows_done * c.cw;
    s.c_len = k * c.cw;
    return s;
}

std::uint64_t encode_slice_calls(const built_case& c, std::uint64_t target) {
    if (target == 0) return 1;
    std::uint64_t rows = 0;
    std::uint64_t calls = 0;
    while (rows < c.ch) {
        const slice_shape s = slice_at(c, rows, target);
        rows += s.k;
        ++calls;
    }
    return calls;
}

std::uint64_t decode_slice_calls(std::uint64_t n, std::uint64_t fixed, bool varying) {
    if (fixed > 0) return (n + fixed - 1ULL) / fixed;
    if (varying) {
        std::uint64_t pos = 0;
        std::uint64_t call = 0;
        while (pos < n) {
            std::uint64_t len = (call % 16ULL) + 1ULL;
            if (len > n - pos) len = n - pos;
            pos += len;
            ++call;
        }
        return call;
    }
    return 1;
}

enum class action {
    ref_arena_encode,
    ref_arena_decode,
    ref_e2e_encode,
    ref_e2e_decode,
    pp_whole_encode,
    pp_whole_decode,
    pp_range_encode,
    pp_range_decode,
    pp_range_vec_encode,
    pp_range_vec_decode,
    pp_stream_ptr_encode,
    pp_stream_ptr_decode,
    pp_stream_iter_encode,
    pp_stream_iter_decode,
};

struct workload {
    built_case* c = nullptr;
    direction dir = direction::encode;
    const path_spec* path = nullptr;
    action act = action::ref_arena_encode;
    chunk_plan plan;
    std::vector<std::uint8_t> out;
    qoypp_bench::layout_image planes;
    qoypp_bench::layout_image* planes_shared = nullptr;
    std::vector<std::uint8_t> conv_blocks;
    bool ok = false;
    std::uint64_t out_size = 0;
    qoypp::desc dec_desc{};
    bool has_dec_desc = false;
};

using run_fn = void (*)(workload*);

void run_ref_arena_encode(workload* w) {
    const int len = qoy_ref_encode_blocks(w->c->ref_blocks.data(), w->c->width, w->c->height,
        static_cast<unsigned>(w->c->channels), static_cast<unsigned>(w->c->ref_desc.colorspace));
    w->ok = (len > 0);
    w->out_size = (len > 0) ? static_cast<std::uint64_t>(len) : 0ULL;
}

void run_ref_arena_decode(workload* w) {
    const int rc = qoy_ref_decode_blocks(w->c->encoded.data(), static_cast<int>(w->c->encoded.size()),
                                         static_cast<unsigned>(w->c->channels));
    w->ok = (rc == 0);
    w->out_size = w->ok ? w->c->ref_blocks_bytes : 0ULL;
}

void run_ref_e2e_encode(workload* w) {
    qoypp_bench::layout_to_blocks(w->c->image, w->conv_blocks.data());
    const int len = qoy_default_encode_run(w->conv_blocks.data(), w->c->width, w->c->height,
        static_cast<unsigned>(w->c->channels), static_cast<unsigned>(w->c->ref_desc.colorspace));
    w->ok = (len > 0);
    w->out_size = (len > 0) ? static_cast<std::uint64_t>(len) : 0ULL;
}

void run_ref_e2e_decode(workload* w) {
    unsigned char* blocks = qoy_default_decode_alloc(w->c->encoded.data(),
        static_cast<int>(w->c->encoded.size()), static_cast<unsigned>(w->c->channels));
    if (blocks == nullptr) {
        w->ok = false;
        w->out_size = 0;
        return;
    }
    qoypp_bench::blocks_to_layout(blocks, w->c->width, w->c->height, w->c->layout,
        w->planes_shared != nullptr ? *w->planes_shared : w->planes);
    qoy_default_free(blocks);
    w->ok = true;
    w->out_size = w->c->raw_bytes;
}

qoypp::bytes_view bv(const std::vector<std::uint8_t>& v) {
    return qoypp::bytes_view{v.data(), v.size()};
}

qoypp::byte_buffer bb(std::vector<std::uint8_t>& v) {
    return qoypp::byte_buffer{v.data(), v.size()};
}

void run_pp_whole_encode(workload* w) {
    const qoypp_bench::layout_image& img = w->c->image;
    const qoypp::byte_buffer out = bb(w->out);
    qoypp::result r;
    switch (w->c->layout) {
    case layout_kind::yuv420p:
        r = qoypp::encode(w->c->pp_desc, bv(img.y), bv(img.u), bv(img.v), out);
        break;
    case layout_kind::yuva420p:
        r = qoypp::encode(w->c->pp_desc, bv(img.y), bv(img.u), bv(img.v), bv(img.a), out);
        break;
    case layout_kind::nv12:
        r = qoypp::encode(w->c->pp_desc, bv(img.y), bv(img.uv), out);
        break;
    }
    w->ok = (r.ec == qoypp::error::ok);
    w->out_size = r.size;
}

void run_pp_whole_decode(workload* w) {
    qoypp_bench::layout_image& p = w->planes_shared != nullptr ? *w->planes_shared : w->planes;
    qoypp::desc desc{};
    qoypp::result r;
    switch (w->c->layout) {
    case layout_kind::yuv420p:
        r = qoypp::decode(bv(w->c->encoded), desc, bb(p.y), bb(p.u), bb(p.v));
        break;
    case layout_kind::yuva420p:
        r = qoypp::decode(bv(w->c->encoded), desc, bb(p.y), bb(p.u), bb(p.v), bb(p.a));
        break;
    case layout_kind::nv12:
        r = qoypp::decode(bv(w->c->encoded), desc, bb(p.y), bb(p.uv));
        break;
    }
    w->ok = (r.ec == qoypp::error::ok);
    w->out_size = r.size;
    if (w->ok) {
        w->dec_desc = desc;
        w->has_dec_desc = true;
    }
}

void run_pp_range_encode(workload* w) {
    const qoypp_bench::layout_image& img = w->c->image;
    const std::uint8_t* yf = img.y.data();
    const std::uint8_t* uf = img.u.data();
    const std::uint8_t* vf = img.v.data();
    const std::uint8_t* af = img.a.data();
    const std::uint8_t* uvf = img.uv.data();
    const std::uint8_t* yl = yf + img.y.size();
    const std::uint8_t* ul = uf + img.u.size();
    const std::uint8_t* vl = vf + img.v.size();
    const std::uint8_t* al = af + img.a.size();
    const std::uint8_t* uvl = uvf + img.uv.size();
    switch (w->c->layout) {
    case layout_kind::yuv420p: {
        const auto r = qoypp::encode_range(w->c->pp_desc, yf, yl, uf, ul, vf, vl, w->out.data());
        w->ok = (r.ec == qoypp::error::ok);
        w->out_size = r.size;
        break;
    }
    case layout_kind::yuva420p: {
        const auto r = qoypp::encode_range(w->c->pp_desc, yf, yl, uf, ul, vf, vl, af, al, w->out.data());
        w->ok = (r.ec == qoypp::error::ok);
        w->out_size = r.size;
        break;
    }
    case layout_kind::nv12: {
        const auto r = qoypp::encode_range(w->c->pp_desc, yf, yl, uvf, uvl, w->out.data());
        w->ok = (r.ec == qoypp::error::ok);
        w->out_size = r.size;
        break;
    }
    }
}

void run_pp_range_decode(workload* w) {
    qoypp_bench::layout_image& p = w->planes_shared != nullptr ? *w->planes_shared : w->planes;
    const std::uint8_t* ef = w->c->encoded.data();
    const std::uint8_t* el = ef + w->c->encoded.size();
    qoypp::desc desc{};
    switch (w->c->layout) {
    case layout_kind::yuv420p: {
        const auto r = qoypp::decode_range(ef, el, p.y.data(), p.u.data(), p.v.data(), &desc);
        w->ok = (r.ec == qoypp::error::ok);
        w->out_size = r.size;
        break;
    }
    case layout_kind::yuva420p: {
        const auto r = qoypp::decode_range(ef, el, p.y.data(), p.u.data(), p.v.data(), p.a.data(), &desc);
        w->ok = (r.ec == qoypp::error::ok);
        w->out_size = r.size;
        break;
    }
    case layout_kind::nv12: {
        const auto r = qoypp::decode_range(ef, el, p.y.data(), p.uv.data(), &desc);
        w->ok = (r.ec == qoypp::error::ok);
        w->out_size = r.size;
        break;
    }
    }
    if (w->ok) {
        w->dec_desc = desc;
        w->has_dec_desc = true;
    }
}

void run_pp_range_vec_encode(workload* w) {
    qoypp_bench::layout_image& img = w->c->image;
    switch (w->c->layout) {
    case layout_kind::yuv420p: {
        const auto r = qoypp::encode_range(w->c->pp_desc, img.y.begin(), img.y.end(),
            img.u.begin(), img.u.end(), img.v.begin(), img.v.end(), w->out.begin());
        w->ok = (r.ec == qoypp::error::ok);
        w->out_size = r.size;
        break;
    }
    case layout_kind::yuva420p: {
        const auto r = qoypp::encode_range(w->c->pp_desc, img.y.begin(), img.y.end(),
            img.u.begin(), img.u.end(), img.v.begin(), img.v.end(),
            img.a.begin(), img.a.end(), w->out.begin());
        w->ok = (r.ec == qoypp::error::ok);
        w->out_size = r.size;
        break;
    }
    case layout_kind::nv12: {
        const auto r = qoypp::encode_range(w->c->pp_desc, img.y.begin(), img.y.end(),
            img.uv.begin(), img.uv.end(), w->out.begin());
        w->ok = (r.ec == qoypp::error::ok);
        w->out_size = r.size;
        break;
    }
    }
}

void run_pp_range_vec_decode(workload* w) {
    qoypp_bench::layout_image& p = w->planes_shared != nullptr ? *w->planes_shared : w->planes;
    std::vector<std::uint8_t>& enc = w->c->encoded;
    qoypp::desc desc{};
    switch (w->c->layout) {
    case layout_kind::yuv420p: {
        const auto r = qoypp::decode_range(enc.begin(), enc.end(), p.y.begin(), p.u.begin(), p.v.begin(), &desc);
        w->ok = (r.ec == qoypp::error::ok);
        w->out_size = r.size;
        break;
    }
    case layout_kind::yuva420p: {
        const auto r = qoypp::decode_range(enc.begin(), enc.end(), p.y.begin(), p.u.begin(), p.v.begin(), p.a.begin(), &desc);
        w->ok = (r.ec == qoypp::error::ok);
        w->out_size = r.size;
        break;
    }
    case layout_kind::nv12: {
        const auto r = qoypp::decode_range(enc.begin(), enc.end(), p.y.begin(), p.uv.begin(), &desc);
        w->ok = (r.ec == qoypp::error::ok);
        w->out_size = r.size;
        break;
    }
    }
    if (w->ok) {
        w->dec_desc = desc;
        w->has_dec_desc = true;
    }
}

void run_pp_stream_ptr_encode(workload* w) {
    const qoypp_bench::layout_image& img = w->c->image;
    auto enc = qoypp::encode_begin(w->c->pp_desc,
        qoypp::buffer_sink{qoypp::byte_buffer{w->out.data(), w->out.size()}});
    qoypp::error ec = qoypp::error::ok;
    if (w->plan.fixed == 0) {
        switch (w->c->layout) {
        case layout_kind::yuv420p:
            ec = enc.append(img.y.data(), img.y.size(), img.u.data(), img.u.size(), img.v.data(), img.v.size());
            break;
        case layout_kind::yuva420p:
            ec = enc.append(img.y.data(), img.y.size(), img.u.data(), img.u.size(), img.v.data(), img.v.size(),
                            img.a.data(), img.a.size());
            break;
        case layout_kind::nv12:
            ec = enc.append(img.y.data(), img.y.size(), img.uv.data(), img.uv.size());
            break;
        }
    } else {
        std::uint64_t rows = 0;
        while (rows < w->c->ch && ec == qoypp::error::ok) {
            const slice_shape s = slice_at(*w->c, rows, w->plan.fixed);
            switch (w->c->layout) {
            case layout_kind::yuv420p:
                ec = enc.append(img.y.data() + s.y_off, static_cast<std::size_t>(s.y_len),
                                img.u.data() + s.c_off, static_cast<std::size_t>(s.c_len),
                                img.v.data() + s.c_off, static_cast<std::size_t>(s.c_len));
                break;
            case layout_kind::yuva420p:
                ec = enc.append(img.y.data() + s.y_off, static_cast<std::size_t>(s.y_len),
                                img.u.data() + s.c_off, static_cast<std::size_t>(s.c_len),
                                img.v.data() + s.c_off, static_cast<std::size_t>(s.c_len),
                                img.a.data() + s.y_off, static_cast<std::size_t>(s.y_len));
                break;
            case layout_kind::nv12:
                ec = enc.append(img.y.data() + s.y_off, static_cast<std::size_t>(s.y_len),
                                img.uv.data() + s.c_off * 2u, static_cast<std::size_t>(s.c_len * 2u));
                break;
            }
            rows += s.k;
        }
    }
    const qoypp::result r = enc.end();
    w->ok = (ec == qoypp::error::ok && r.ec == qoypp::error::ok);
    w->out_size = r.size;
}

void run_pp_stream_ptr_decode(workload* w) {
    qoypp_bench::layout_image& p = w->planes_shared != nullptr ? *w->planes_shared : w->planes;
    const std::vector<std::uint8_t>& enc_data = w->c->encoded;
    auto drive = [&](qoypp::decoder dec) {
        qoypp::error ec = qoypp::error::ok;
        const std::uint64_t total = enc_data.size();
        if (w->plan.fixed == 0) {
            ec = dec.append(enc_data.data(), enc_data.size());
        } else {
            std::uint64_t pos = 0;
            while (pos < total && ec == qoypp::error::ok) {
                std::uint64_t len = std::min<std::uint64_t>(w->plan.fixed, total - pos);
                ec = dec.append(enc_data.data() + pos, static_cast<std::size_t>(len));
                pos += len;
            }
        }
        const qoypp::result r = dec.end();
        w->ok = (ec == qoypp::error::ok && r.ec == qoypp::error::ok);
        w->out_size = r.size;
        if (const qoypp::desc* d = dec.image_desc()) {
            w->dec_desc = *d;
            w->has_dec_desc = true;
        }
    };
    switch (w->c->layout) {
    case layout_kind::yuv420p:
        drive(qoypp::decode_begin(bb(p.y), bb(p.u), bb(p.v)));
        break;
    case layout_kind::yuva420p:
        drive(qoypp::decode_begin(bb(p.y), bb(p.u), bb(p.v), bb(p.a)));
        break;
    case layout_kind::nv12:
        drive(qoypp::decode_begin(bb(p.y), bb(p.uv)));
        break;
    }
}

void run_pp_stream_iter_encode(workload* w) {
    qoypp_bench::layout_image& img = w->c->image;
    auto enc = qoypp::encode_begin(w->c->pp_desc,
        qoypp::buffer_sink{qoypp::byte_buffer{w->out.data(), w->out.size()}});
    const std::vector<std::uint8_t>::iterator yb = img.y.begin();
    const std::vector<std::uint8_t>::iterator ub = img.u.begin();
    const std::vector<std::uint8_t>::iterator vb = img.v.begin();
    const std::vector<std::uint8_t>::iterator ab = img.a.begin();
    const std::vector<std::uint8_t>::iterator uvb = img.uv.begin();
    qoypp::error ec = qoypp::error::ok;
    std::uint64_t rows = 0;
    while (rows < w->c->ch && ec == qoypp::error::ok) {
        const slice_shape s = slice_at(*w->c, rows, w->plan.fixed);
        const std::ptrdiff_t yo = static_cast<std::ptrdiff_t>(s.y_off);
        const std::ptrdiff_t yl = static_cast<std::ptrdiff_t>(s.y_off + s.y_len);
        const std::ptrdiff_t co = static_cast<std::ptrdiff_t>(s.c_off);
        const std::ptrdiff_t cl = static_cast<std::ptrdiff_t>(s.c_off + s.c_len);
        switch (w->c->layout) {
        case layout_kind::yuv420p:
            ec = enc.append(yb + yo, yb + yl, ub + co, ub + cl, vb + co, vb + cl);
            break;
        case layout_kind::yuva420p:
            ec = enc.append(yb + yo, yb + yl, ub + co, ub + cl, vb + co, vb + cl, ab + yo, ab + yl);
            break;
        case layout_kind::nv12: {
            const std::ptrdiff_t uvo = static_cast<std::ptrdiff_t>(s.c_off * 2u);
            const std::ptrdiff_t uvl = static_cast<std::ptrdiff_t>((s.c_off + s.c_len) * 2u);
            ec = enc.append(yb + yo, yb + yl, uvb + uvo, uvb + uvl);
            break;
        }
        }
        rows += s.k;
    }
    const qoypp::result r = enc.end();
    w->ok = (ec == qoypp::error::ok && r.ec == qoypp::error::ok);
    w->out_size = r.size;
}

void run_pp_stream_iter_decode(workload* w) {
    qoypp_bench::layout_image& p = w->planes_shared != nullptr ? *w->planes_shared : w->planes;
    std::vector<std::uint8_t>& enc_data = w->c->encoded;
    auto drive = [&](qoypp::decoder dec) {
        qoypp::error ec = qoypp::error::ok;
        const std::vector<std::uint8_t>::iterator first = enc_data.begin();
        const std::uint64_t total = enc_data.size();
        std::uint64_t pos = 0;
        std::uint64_t call = 0;
        while (pos < total && ec == qoypp::error::ok) {
            std::uint64_t len;
            if (w->plan.varying) len = (call % 16ULL) + 1ULL;
            else if (w->plan.fixed > 0) len = w->plan.fixed;
            else len = total - pos;
            if (len > total - pos) len = total - pos;
            const std::ptrdiff_t a = static_cast<std::ptrdiff_t>(pos);
            const std::ptrdiff_t b = static_cast<std::ptrdiff_t>(pos + len);
            ec = dec.append(first + a, first + b);
            pos += len;
            ++call;
        }
        const qoypp::result r = dec.end();
        w->ok = (ec == qoypp::error::ok && r.ec == qoypp::error::ok);
        w->out_size = r.size;
        if (const qoypp::desc* d = dec.image_desc()) {
            w->dec_desc = *d;
            w->has_dec_desc = true;
        }
    };
    switch (w->c->layout) {
    case layout_kind::yuv420p:
        drive(qoypp::decode_begin(bb(p.y), bb(p.u), bb(p.v)));
        break;
    case layout_kind::yuva420p:
        drive(qoypp::decode_begin(bb(p.y), bb(p.u), bb(p.v), bb(p.a)));
        break;
    case layout_kind::nv12:
        drive(qoypp::decode_begin(bb(p.y), bb(p.uv)));
        break;
    }
}

run_fn action_fn(action a) {
    switch (a) {
    case action::ref_arena_encode: return &run_ref_arena_encode;
    case action::ref_arena_decode: return &run_ref_arena_decode;
    case action::ref_e2e_encode: return &run_ref_e2e_encode;
    case action::ref_e2e_decode: return &run_ref_e2e_decode;
    case action::pp_whole_encode: return &run_pp_whole_encode;
    case action::pp_whole_decode: return &run_pp_whole_decode;
    case action::pp_range_encode: return &run_pp_range_encode;
    case action::pp_range_decode: return &run_pp_range_decode;
    case action::pp_range_vec_encode: return &run_pp_range_vec_encode;
    case action::pp_range_vec_decode: return &run_pp_range_vec_decode;
    case action::pp_stream_ptr_encode: return &run_pp_stream_ptr_encode;
    case action::pp_stream_ptr_decode: return &run_pp_stream_ptr_decode;
    case action::pp_stream_iter_encode: return &run_pp_stream_iter_encode;
    case action::pp_stream_iter_decode: return &run_pp_stream_iter_decode;
    }
    return &run_ref_arena_encode;
}

workload make_workload(built_case& c, direction dir, const path_spec& path, bool reference) {
    workload w;
    w.c = &c;
    w.dir = dir;
    w.path = &path;
    w.plan.fixed = path.fixed_chunk;
    w.plan.varying = path.varying_chunk;
    if (!reference) {
        switch (path.id) {
        case path_id::whole:
        case path_id::whole_e2e:
            w.act = (dir == direction::encode) ? action::pp_whole_encode : action::pp_whole_decode;
            break;
        case path_id::range:
            w.act = (dir == direction::encode) ? action::pp_range_encode : action::pp_range_decode;
            break;
        case path_id::range_vec:
            w.act = (dir == direction::encode) ? action::pp_range_vec_encode : action::pp_range_vec_decode;
            break;
        case path_id::single:
        case path_id::chunk4k_ptr:
            w.act = (dir == direction::encode) ? action::pp_stream_ptr_encode : action::pp_stream_ptr_decode;
            break;
        case path_id::chunk1m:
        case path_id::chunk64k:
        case path_id::chunk4k:
        case path_id::chunk1to16:
            w.act = (dir == direction::encode) ? action::pp_stream_iter_encode : action::pp_stream_iter_decode;
            break;
        }
        if (dir == direction::encode) w.out.assign(static_cast<std::size_t>(c.encode_bound), 0u);
        else w.planes = qoypp_bench::make_layout_target(c.width, c.height, c.layout);
        return w;
    }
    switch (path.ref) {
    case ref_kind::qoy_core_arena:
        w.act = (dir == direction::encode) ? action::ref_arena_encode : action::ref_arena_decode;
        return w;
    case ref_kind::qoypp_whole:
        w.act = (dir == direction::encode) ? action::pp_whole_encode : action::pp_whole_decode;
        break;
    case ref_kind::qoy_default_e2e:
        w.act = (dir == direction::encode) ? action::ref_e2e_encode : action::ref_e2e_decode;
        if (dir == direction::encode) {
            // Upstream qoy.h reads the last 6-byte block as 10 bytes; keep four extra readable bytes.
            w.conv_blocks.assign(static_cast<std::size_t>(c.ref_blocks_bytes) + (c.alpha ? 0u : 4u), 0u);
        } else {
            w.planes = qoypp_bench::make_layout_target(c.width, c.height, c.layout);
        }
        return w;
    case ref_kind::none:
        fail("internal error: no reference workload for path " + std::string(path.id_str));
    }
    if (dir == direction::encode) w.out.assign(static_cast<std::size_t>(c.encode_bound), 0u);
    else w.planes = qoypp_bench::make_layout_target(c.width, c.height, c.layout);
    return w;
}

void verify_workload(workload& w) {
    w.has_dec_desc = false;
    const std::string label = w.c->id + "/" + qoypp_bench::layout_id(w.c->layout) + "/" + w.path->id_str + "/" + dir_str(w.dir);
    if (w.act == action::ref_e2e_encode) {
        qoypp_bench::layout_to_blocks(w.c->image, w.conv_blocks.data());
        std::vector<std::uint8_t> tmp(static_cast<std::size_t>(w.c->encode_bound), 0u);
        const int n = qoy_default_encode_copy(w.conv_blocks.data(), w.c->width, w.c->height,
            static_cast<unsigned>(w.c->channels), static_cast<unsigned>(w.c->ref_desc.colorspace),
            tmp.data(), static_cast<int>(tmp.size()));
        if (n < 0 || static_cast<std::uint64_t>(n) != w.c->encoded_bytes ||
            std::memcmp(tmp.data(), w.c->encoded.data(), w.c->encoded.size()) != 0) {
            fail("verification failed (reference end-to-end encode mismatch): " + label);
        }
        return;
    }
    const run_fn fn = action_fn(w.act);
    fn(&w);
    if (!w.ok) fail("verification failed (operation error): " + label);
    if (w.dir == direction::encode) {
        if (w.out_size != w.c->encoded_bytes) fail("verification failed (size mismatch): " + label);
        const std::uint8_t* actual = (w.act == action::ref_arena_encode) ? w.c->arena.data() : w.out.data();
        if (std::memcmp(actual, w.c->encoded.data(), w.c->encoded.size()) != 0) {
            fail("verification failed (encoded bytes mismatch): " + label);
        }
    } else if (w.act == action::ref_arena_decode) {
        if (w.out_size != w.c->ref_blocks_bytes) fail("verification failed (size mismatch): " + label);
        if (std::memcmp(w.c->arena.data(), w.c->ref_blocks.data(),
                        static_cast<std::size_t>(w.c->ref_blocks_bytes)) != 0) {
            fail("verification failed (decoded block bytes mismatch): " + label);
        }
    } else {
        if (w.out_size != w.c->raw_bytes) fail("verification failed (size mismatch): " + label);
        if (!qoypp_bench::layout_image_equal(
                w.planes_shared != nullptr ? *w.planes_shared : w.planes, w.c->image)) {
            fail("verification failed (decoded pixel mismatch): " + label);
        }
    }
    if (w.has_dec_desc) {
        if (w.dec_desc.width != w.c->width || w.dec_desc.height != w.c->height ||
            w.dec_desc.format != w.c->header_format || w.dec_desc.colorspace != w.c->pp_desc.colorspace) {
            fail("verification failed (decoded descriptor mismatch): " + label);
        }
    }
}

struct round_row {
    int round = 0;
    int samples = 0;
    int repeats = 1;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint64_t calls = 0;
    std::uint64_t pixel_count = 0;
    std::uint64_t raw_bytes = 0;
    std::uint64_t encoded_bytes = 0;
    std::uint64_t input_bytes = 0;
    double bits_per_pixel = 0.0;
    bool has_ref = false;
    double ref_p50_ms = 0.0;
    double ref_p95_ms = 0.0;
    double ref_iqr_ms = 0.0;
    double ref_mad_rel = 0.0;
    double ref_min_ms = 0.0;
    double ref_max_ms = 0.0;
    double ref_mpix_s = 0.0;
    double ref_raw_mib_s = 0.0;
    double ref_stream_mb_s = 0.0;
    double ref_cycles_per_pixel = 0.0;
    double test_p50_ms = 0.0;
    double test_p95_ms = 0.0;
    double test_iqr_ms = 0.0;
    double test_mad_rel = 0.0;
    double test_min_ms = 0.0;
    double test_max_ms = 0.0;
    double test_mpix_s = 0.0;
    double test_raw_mib_s = 0.0;
    double test_stream_mb_s = 0.0;
    double test_cycles_per_pixel = 0.0;
    double ratio_median = 0.0;
    double ratio_mad_rel = 0.0;
    double ratio_iqr = 0.0;
    double ci_low = 0.0;
    double ci_high = 0.0;
    bool alloc_measured = false;
    double ref_allocs_per_call = 0.0;
    double ref_frees_per_call = 0.0;
    double test_allocs_per_call = 0.0;
    double test_frees_per_call = 0.0;
    std::string status;
};

struct result_record {
    std::string case_id;
    layout_kind layout = layout_kind::yuv420p;
    direction dir = direction::encode;
    const path_spec* path = nullptr;
    bool has_threshold = false;
    double threshold = 0.0;
    std::uint64_t calls = 0;
    std::vector<round_row> rounds;
    std::string initial_status;
    std::string final_status;
    std::string final_note;
};

double now_ns() {
    typedef std::chrono::steady_clock clock_type;
    return std::chrono::duration<double, std::nano>(clock_type::now().time_since_epoch()).count();
}

double time_once(run_fn fn, workload* w, int repeats) {
    const double t0 = now_ns();
    for (int i = 0; i < repeats; ++i) fn(w);
    const double t1 = now_ns();
    return (t1 - t0) / static_cast<double>(repeats);
}

double percentile_of(std::vector<double> v, double p) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    return qoipp_bench::quantile_sorted(v, p);
}

struct metric_block {
    double p50_ms = 0.0;
    double p95_ms = 0.0;
    double iqr_ms = 0.0;
    double mad_rel = 0.0;
    double min_ms = 0.0;
    double max_ms = 0.0;
    double mpix_s = 0.0;
    double raw_mib_s = 0.0;
    double stream_mb_s = 0.0;
    double cycles_per_pixel = 0.0;
};

metric_block summarize_times(const std::vector<double>& times, std::uint64_t pixels,
                             std::uint64_t raw_bytes, std::uint64_t encoded_bytes,
                             double freq_khz) {
    metric_block m;
    if (times.empty()) return m;
    const qoipp_bench::spread_stats s = qoipp_bench::summarize(times);
    m.p50_ms = s.median * 1e-6;
    m.p95_ms = percentile_of(times, 0.95) * 1e-6;
    m.iqr_ms = s.iqr * 1e-6;
    m.mad_rel = s.mad_rel;
    m.min_ms = *std::min_element(times.begin(), times.end()) * 1e-6;
    m.max_ms = *std::max_element(times.begin(), times.end()) * 1e-6;
    std::vector<double> mpix;
    std::vector<double> rawmib;
    std::vector<double> stream;
    std::vector<double> cyc;
    mpix.reserve(times.size());
    rawmib.reserve(times.size());
    stream.reserve(times.size());
    cyc.reserve(times.size());
    for (std::size_t i = 0; i < times.size(); ++i) {
        const double sec = times[i] * 1e-9;
        if (sec <= 0.0) continue;
        mpix.push_back(static_cast<double>(pixels) / sec / 1e6);
        rawmib.push_back(static_cast<double>(raw_bytes) / sec / 1048576.0);
        stream.push_back(static_cast<double>(encoded_bytes) / sec / 1e6);
        const double c = (freq_khz > 0.0 && pixels > 0)
            ? (times[i] * freq_khz * 1e-6) / static_cast<double>(pixels) : 0.0;
        cyc.push_back(c);
    }
    if (!mpix.empty()) {
        m.mpix_s = qoipp_bench::summarize(mpix).median;
        m.raw_mib_s = qoipp_bench::summarize(rawmib).median;
        m.stream_mb_s = qoipp_bench::summarize(stream).median;
        m.cycles_per_pixel = qoipp_bench::summarize(cyc).median;
    }
    return m;
}

std::string decide_status(const path_spec& path, const qoipp_bench::ratio_stats& rs) {
    if (!path.has_threshold) return "info";
    if (rs.ci_low >= path.threshold) return "pass";
    if (rs.ci_high < path.threshold) return "fail";
    return "retest";
}

round_row measure_variant(built_case& c, direction dir, const path_spec& path, const options& opts,
                          const meta_info& meta, int round_index, int samples, int repeats) {
    round_row row;
    row.round = round_index;
    row.samples = samples;
    row.repeats = repeats;
    row.width = c.width;
    row.height = c.height;
    row.pixel_count = c.pixel_count;
    row.raw_bytes = c.raw_bytes;
    row.encoded_bytes = c.encoded_bytes;
    row.input_bytes = (dir == direction::encode) ? c.raw_bytes : c.encoded_bytes;
    row.bits_per_pixel = (c.pixel_count != 0)
        ? (static_cast<double>(c.encoded_bytes) * 8.0 / static_cast<double>(c.pixel_count)) : 0.0;
    if (path.id == path_id::single) row.calls = 1;
    else if (path.id == path_id::chunk1m || path.id == path_id::chunk64k ||
             path.id == path_id::chunk4k || path.id == path_id::chunk1to16 ||
             path.id == path_id::chunk4k_ptr) {
        if (dir == direction::encode) row.calls = encode_slice_calls(c, path.fixed_chunk);
        else row.calls = decode_slice_calls(c.encoded_bytes, path.fixed_chunk, path.varying_chunk);
    }
    const bool has_ref = (path.ref != ref_kind::none);
    row.has_ref = has_ref;
    workload test_w = make_workload(c, dir, path, false);
    workload ref_w;
    if (has_ref) ref_w = make_workload(c, dir, path, true);
    qoypp_bench::layout_image shared_planes;
    if (has_ref && dir == direction::decode &&
        (path.ref == ref_kind::qoypp_whole || path.ref == ref_kind::qoy_default_e2e)) {
        shared_planes = qoypp_bench::make_layout_target(c.width, c.height, c.layout);
        test_w.planes_shared = &shared_planes;
        ref_w.planes_shared = &shared_planes;
    }
    qoy_ref_set_arena(c.arena.data());
    const run_fn test_fn = action_fn(test_w.act);
    const run_fn ref_fn = has_ref ? action_fn(ref_w.act) : nullptr;
    verify_workload(test_w);
    if (has_ref) verify_workload(ref_w);
    for (int i = 0; i < opts.warmup; ++i) {
        if (has_ref) ref_fn(&ref_w);
        test_fn(&test_w);
        if (!test_w.ok || (has_ref && !ref_w.ok)) {
            fail("operation failed during warmup: " + c.id + "/" + qoypp_bench::layout_id(c.layout) + "/" + path.id_str + "/" + dir_str(dir));
        }
    }
    if (path.id == path_id::whole_e2e) {
        qoipp_bench::alloc_counter_reset();
        test_fn(&test_w);
        row.alloc_measured = true;
        row.test_allocs_per_call = static_cast<double>(qoipp_bench::alloc_total_count());
        row.test_frees_per_call = static_cast<double>(qoipp_bench::alloc_free_count());
        if (!test_w.ok) fail("operation failed during allocation check: " + c.id + "/" + std::string(path.id_str));
        qoy_default_reset_counts();
        ref_fn(&ref_w);
        row.ref_allocs_per_call = static_cast<double>(qoy_default_alloc_count());
        row.ref_frees_per_call = static_cast<double>(qoy_default_free_count());
        if (!ref_w.ok) fail("operation failed during allocation check: " + c.id + "/" + std::string(path.id_str));
    }
    std::vector<double> ref_times;
    std::vector<double> test_times;
    std::vector<double> ratios;
    ref_times.reserve(static_cast<std::size_t>(samples));
    test_times.reserve(static_cast<std::size_t>(samples));
    ratios.reserve(static_cast<std::size_t>(samples));
    for (int s = 0; s < samples; ++s) {
        double ref_t = 0.0;
        double test_t = 0.0;
        if (has_ref && (s & 1) == 0) {
            ref_t = time_once(ref_fn, &ref_w, repeats);
            test_t = time_once(test_fn, &test_w, repeats);
        } else {
            test_t = time_once(test_fn, &test_w, repeats);
            if (has_ref) ref_t = time_once(ref_fn, &ref_w, repeats);
        }
        if (!test_w.ok || (has_ref && !ref_w.ok)) {
            fail("operation failed during sampling: " + c.id + "/" + qoypp_bench::layout_id(c.layout) + "/" + path.id_str + "/" + dir_str(dir));
        }
        if (test_t <= 0.0 || (has_ref && ref_t <= 0.0)) {
            fail("non-positive timing: " + c.id + "/" + qoypp_bench::layout_id(c.layout) + "/" + path.id_str + "/" + dir_str(dir));
        }
        test_times.push_back(test_t);
        if (has_ref) {
            ref_times.push_back(ref_t);
            ratios.push_back(ref_t / test_t);
        }
    }
    const metric_block tm = summarize_times(test_times, c.pixel_count, c.raw_bytes, c.encoded_bytes, meta.freq_basis_khz);
    row.test_p50_ms = tm.p50_ms;
    row.test_p95_ms = tm.p95_ms;
    row.test_iqr_ms = tm.iqr_ms;
    row.test_mad_rel = tm.mad_rel;
    row.test_min_ms = tm.min_ms;
    row.test_max_ms = tm.max_ms;
    row.test_mpix_s = tm.mpix_s;
    row.test_raw_mib_s = tm.raw_mib_s;
    row.test_stream_mb_s = tm.stream_mb_s;
    row.test_cycles_per_pixel = tm.cycles_per_pixel;
    if (has_ref) {
        const metric_block rm = summarize_times(ref_times, c.pixel_count, c.raw_bytes, c.encoded_bytes, meta.freq_basis_khz);
        row.ref_p50_ms = rm.p50_ms;
        row.ref_p95_ms = rm.p95_ms;
        row.ref_iqr_ms = rm.iqr_ms;
        row.ref_mad_rel = rm.mad_rel;
        row.ref_min_ms = rm.min_ms;
        row.ref_max_ms = rm.max_ms;
        row.ref_mpix_s = rm.mpix_s;
        row.ref_raw_mib_s = rm.raw_mib_s;
        row.ref_stream_mb_s = rm.stream_mb_s;
        row.ref_cycles_per_pixel = rm.cycles_per_pixel;
        const std::string seed_label = c.id + "/" + qoypp_bench::layout_id(c.layout) + "/" + path.id_str + "/" + dir_str(dir) + "/r" + std::to_string(round_index);
        const std::uint64_t row_seed = opts.seed ^ qoipp_bench::fnv1a64(seed_label);
        const qoipp_bench::ratio_stats rs = qoipp_bench::summarize_ratio(ratios, opts.bootstrap, row_seed);
        row.ratio_median = rs.median;
        row.ratio_mad_rel = rs.mad_rel;
        row.ratio_iqr = rs.iqr;
        row.ci_low = rs.ci_low;
        row.ci_high = rs.ci_high;
        row.status = decide_status(path, rs);
    } else {
        row.status = "info";
    }
    return row;
}

// ---------------------------------------------------------------------------
// Report and JSON formatting
// ---------------------------------------------------------------------------

std::string fmt_fixed(double v, int prec) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(prec) << v;
    return ss.str();
}

std::string fmt_json_number(double v) {
    if (!std::isfinite(v)) return "0";
    std::ostringstream ss;
    ss << std::setprecision(12) << v;
    return ss.str();
}

std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (std::size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c == 34u || c == 92u) {
            out += static_cast<char>(92);
            out += static_cast<char>(c);
        } else if (c == 8u) {
            out += static_cast<char>(92); out += 'b';
        } else if (c == 12u) {
            out += static_cast<char>(92); out += 'f';
        } else if (c == 10u) {
            out += static_cast<char>(92); out += 'n';
        } else if (c == 13u) {
            out += static_cast<char>(92); out += 'r';
        } else if (c == 9u) {
            out += static_cast<char>(92); out += 't';
        } else if (c < 0x20u) {
            out += '?';
        } else {
            out += static_cast<char>(c);
        }
    }
    return out;
}

const char* ref_kind_name(ref_kind kind) {
    switch (kind) {
    case ref_kind::qoy_core_arena: return "qoy_core_preallocated_arena";
    case ref_kind::qoypp_whole: return "qoypp_whole_pointer";
    case ref_kind::none: return "none";
    case ref_kind::qoy_default_e2e: return "qoy_core_default_malloc_e2e";
    }
    return "unknown";
}

std::string status_upper(const std::string& s) {
    std::string out = s;
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (out[i] >= 'a' && out[i] <= 'z') out[i] = static_cast<char>(out[i] - 'a' + 'A');
    }
    return out;
}

std::string dims_text(std::uint32_t w, std::uint32_t h) {
    std::ostringstream ss;
    ss << w << "x" << h;
    return ss.str();
}

std::vector<const result_record*> sorted_records(const std::vector<result_record>& records) {
    std::vector<const result_record*> out;
    out.reserve(records.size());
    const std::vector<path_spec>& paths = path_list();
    std::map<std::string, int> path_order;
    for (std::size_t i = 0; i < paths.size(); ++i) path_order[paths[i].id_str] = static_cast<int>(i);
    std::map<std::string, int> layout_order;
    const std::vector<layout_kind> layouts = qoypp_bench::layout_list();
    for (std::size_t i = 0; i < layouts.size(); ++i) layout_order[qoypp_bench::layout_id(layouts[i])] = static_cast<int>(i);
    std::map<std::string, int> case_order;
    int case_idx = 0;
    for (const result_record& r : records) {
        if (case_order.find(r.case_id) == case_order.end()) case_order[r.case_id] = case_idx++;
        out.push_back(&r);
    }
    std::sort(out.begin(), out.end(), [&](const result_record* a, const result_record* b) {
        if (a->dir != b->dir) return a->dir == direction::encode;
        const int pa = path_order[a->path->id_str];
        const int pb = path_order[b->path->id_str];
        if (pa != pb) return pa < pb;
        const int ca = case_order[a->case_id];
        const int cb = case_order[b->case_id];
        if (ca != cb) return ca < cb;
        return layout_order[qoypp_bench::layout_id(a->layout)] < layout_order[qoypp_bench::layout_id(b->layout)];
    });
    return out;
}

std::string build_report(const options& opts, const meta_info& meta, const std::vector<case_meta>& cases,
                         const std::vector<result_record>& records) {
    std::ostringstream out;
    out << "qoypp performance benchmark report\n";
    out << "====================================\n\n";
    out << "Generated (UTC): " << meta.generated_utc << "\n";
    out << "Host: " << meta.hostname << "\n";
    out << "OS: " << meta.os_sysname << " " << meta.os_release << " (" << meta.os_machine << ")\n";
    out << "CPU: " << meta.cpu_model << "\n";
    out << "Allowed CPUs: " << meta.allowed_cpus << "; pinned CPU: " << meta.pinned_cpu << "\n";
    out << "CPU governor: " << meta.governor << "; frequency before: " << meta.freq_before_khz
        << " kHz; after: " << meta.freq_after_khz << " kHz\n";
    out << "Frequency basis for cycles/pixel: " << fmt_fixed(meta.freq_basis_khz, 0) << " kHz (" << meta.freq_source << ")\n";
    out << "Online CPUs: " << meta.online_cpus << "; loadavg before: " << meta.loadavg_before
        << "; after: " << meta.loadavg_after << "\n";
    out << "Compiler: " << meta.compiler << "\n";
    out << "Compile date: " << meta.compile_date << "\n";
    out << "Build flags: " << meta.build_flags << "\n";
    out << "Optimization enabled: " << (meta.optimize_enabled ? "yes" : "no") << "\n";
    out << "qoypp header available: " << (meta.qoypp_header_present ? "yes" : "no") << "\n";
    out << "Reference baseline: third_party/qoy.h pure YCbCr420A (QOY_FORMAT_YCBCR420A)\n";
    out << "  core comparison: QOY_MALLOC/QOY_FREE routed to a preallocated caller arena;\n";
    out << "  block-interleaved input/output; no heap allocation and no colour or layout conversion.\n";
    out << "  end-to-end reference (whole_e2e): default malloc/free; timed planar<->block layout\n";
    out << "  conversion; allocation counts recorded.\n";
    out << "  Reference 3-channel block input provides four extra readable bytes before timing (review P1).\n";
    out << "Tested qoypp: caller-owned planar plane buffers; streaming output via qoypp::buffer_sink;\n";
    out << "  streaming decode writes caller plane buffers.\n\n";
    out << "Configuration:\n";
    out << "  samples=" << opts.samples << " repeats=" << opts.repeats << " warmup=" << opts.warmup
        << " prewarm_ms=" << opts.prewarm_ms << " bootstrap=" << opts.bootstrap << " seed=" << opts.seed
        << " (0x" << std::hex << opts.seed << std::dec << ")\n";
    out << "  image_size=" << opts.size << " (odd cases use the largest odd dimension <= image_size)\n";
    out << "  retest=" << (opts.retest ? "on" : "off") << " rounds=" << opts.retest_rounds
        << " scale=" << opts.retest_scale << " samples_mult=" << opts.retest_sample_mult
        << " repeats_mult=" << opts.retest_repeat_mult << " max_dim=" << opts.max_retest_dim << "\n";
    out << "  directions=" << opts.directions;
    if (!opts.layouts.empty()) {
        out << " layouts=";
        for (std::size_t i = 0; i < opts.layouts.size(); ++i) out << (i ? "," : "") << opts.layouts[i];
    }
    if (!opts.filters.empty()) {
        out << " filter=";
        for (std::size_t i = 0; i < opts.filters.size(); ++i) out << (i ? "," : "") << opts.filters[i];
    }
    if (!opts.cases.empty()) {
        out << " cases=";
        for (std::size_t i = 0; i < opts.cases.size(); ++i) out << (i ? "," : "") << opts.cases[i];
    }
    if (!opts.paths.empty()) {
        out << " paths=";
        for (std::size_t i = 0; i < opts.paths.size(); ++i) out << (i ? "," : "") << opts.paths[i];
    }
    if (!opts.frame_file.empty()) out << " frame_file=" << opts.frame_file << " (" << opts.frame_width << "x" << opts.frame_height << ")";
    out << "\n\n";
    out << "Statistics and verdicts:\n";
    out << "  Paired samples: each sample measures reference and tested back-to-back; order alternates.\n";
    out << "  R = tested throughput / reference throughput = t_ref / t_test.\n";
    out << "  R uses the median of paired ratios; 95% CI is percentile bootstrap (deterministic seed per item).\n";
    out << "  P50 = median time, P95 = 95th percentile time per operation; IQR and MAD/median describe spread.\n";
    out << "  MPix/s = pixels / time; raw MiB/s = layout plane bytes / time;\n";
    out << "  stream MB/s = encoded bytes / time; cycles/pixel = time * frequency basis / pixels;\n";
    out << "  bits/pixel = encoded bytes * 8 / pixels.\n";
    out << "  pass: CI lower bound >= threshold; fail: CI upper bound < threshold;\n";
    out << "  retest: CI crosses threshold (never reported as pass); info: no threshold set.\n\n";
    out << "Input cases:\n";
    out << std::left << std::setw(16) << "id" << " " << std::setw(10) << "layout" << " " << std::setw(11) << "size"
        << " " << std::setw(3) << "ch" << " " << std::right << std::setw(12) << "raw bytes" << " "
        << std::setw(14) << "encoded bytes" << " " << std::setw(10) << "bits/px" << "  description\n";
    for (const case_meta& c : cases) {
        out << std::left << std::setw(16) << c.id << " " << std::setw(10) << qoypp_bench::layout_id(c.layout) << " "
            << std::setw(11) << dims_text(c.width, c.height) << " " << std::setw(3) << c.channels << " "
            << std::right << std::setw(12) << c.raw_bytes << " " << std::setw(14) << c.encoded_bytes << " "
            << std::setw(10) << fmt_fixed(c.bits_per_pixel, 3) << "  " << c.description << "\n";
    }
    out << "\n";
    const std::vector<const result_record*> ordered = sorted_records(records);
    for (int pass = 0; pass < 2; ++pass) {
        const direction d = (pass == 0) ? direction::encode : direction::decode;
        out << "Results: " << dir_str(d) << "\n";
        out << std::left << std::setw(14) << "case" << " " << std::setw(10) << "layout" << " " << std::setw(36) << "path"
            << " " << std::right << std::setw(6) << "calls" << " " << std::setw(11) << "ref P50 ms" << " "
            << std::setw(11) << "test P50 ms" << " " << std::setw(11) << "ref P95 ms" << " " << std::setw(11) << "test P95 ms"
            << " " << std::setw(8) << "R med" << " " << std::setw(21) << "R 95% CI" << " " << std::setw(6) << "thr" << " verdict\n";
        for (const result_record* rp : ordered) {
            const result_record& r = *rp;
            if (r.dir != d) continue;
            const round_row& row = r.rounds.back();
            const std::string calls_s = (row.calls > 0) ? std::to_string(row.calls) : "-";
            const std::string ref50 = row.has_ref ? fmt_fixed(row.ref_p50_ms, 3) : "-";
            const std::string ref95 = row.has_ref ? fmt_fixed(row.ref_p95_ms, 3) : "-";
            const std::string rmed = row.has_ref ? fmt_fixed(row.ratio_median, 4) : "-";
            const std::string ci = row.has_ref ? ("[" + fmt_fixed(row.ci_low, 4) + ", " + fmt_fixed(row.ci_high, 4) + "]") : "-";
            const std::string thr = r.has_threshold ? fmt_fixed(r.threshold, 2) : "none";
            out << std::left << std::setw(14) << r.case_id << " " << std::setw(10) << qoypp_bench::layout_id(r.layout) << " "
                << std::setw(36) << r.path->label << " " << std::right << std::setw(6) << calls_s << " "
                << std::setw(11) << ref50 << " " << std::setw(11) << fmt_fixed(row.test_p50_ms, 3) << " "
                << std::setw(11) << ref95 << " " << std::setw(11) << fmt_fixed(row.test_p95_ms, 3) << " "
                << std::setw(8) << rmed << " " << std::setw(21) << ci << " " << std::setw(6) << thr << " "
                << status_upper(r.final_status);
            if (!r.final_note.empty()) out << " (" << r.final_note << ")";
            out << "\n";
        }
        out << "\n";
        out << "Dispersion: " << dir_str(d) << "\n";
        out << std::left << std::setw(14) << "case" << " " << std::setw(10) << "layout" << " " << std::setw(36) << "path"
            << " " << std::right << std::setw(11) << "ref IQR ms" << " " << std::setw(10) << "ref MAD%" << " "
            << std::setw(11) << "test IQR ms" << " " << std::setw(10) << "test MAD%" << " "
            << std::setw(10) << "R IQR" << " " << std::setw(10) << "R MAD%" << "\n";
        for (const result_record* rp : ordered) {
            const result_record& r = *rp;
            if (r.dir != d) continue;
            const round_row& row = r.rounds.back();
            out << std::left << std::setw(14) << r.case_id << " " << std::setw(10) << qoypp_bench::layout_id(r.layout) << " "
                << std::setw(36) << r.path->label << " " << std::right << std::setw(11)
                << (row.has_ref ? fmt_fixed(row.ref_iqr_ms, 3) : std::string("-")) << " " << std::setw(10)
                << (row.has_ref ? fmt_fixed(row.ref_mad_rel * 100.0, 2) : std::string("-")) << " "
                << std::setw(11) << fmt_fixed(row.test_iqr_ms, 3) << " " << std::setw(10)
                << fmt_fixed(row.test_mad_rel * 100.0, 2) << " " << std::setw(10)
                << (row.has_ref ? fmt_fixed(row.ratio_iqr, 4) : std::string("-")) << " " << std::setw(10)
                << (row.has_ref ? fmt_fixed(row.ratio_mad_rel * 100.0, 2) : std::string("-")) << "\n";
        }
        out << "\n";
        out << "Throughput and efficiency: " << dir_str(d) << "\n";
        out << std::left << std::setw(14) << "case" << " " << std::setw(10) << "layout" << " " << std::setw(36) << "path"
            << " " << std::right << std::setw(11) << "ref MPix/s" << " " << std::setw(11) << "test MPix/s" << " "
            << std::setw(12) << "ref MiB/s" << " " << std::setw(12) << "test MiB/s" << " "
            << std::setw(12) << "ref MB/s" << " " << std::setw(12) << "test MB/s" << " "
            << std::setw(10) << "ref cyc/px" << " " << std::setw(10) << "test cyc/px" << " "
            << std::setw(8) << "bits/px" << "\n";
        for (const result_record* rp : ordered) {
            const result_record& r = *rp;
            if (r.dir != d) continue;
            const round_row& row = r.rounds.back();
            out << std::left << std::setw(14) << r.case_id << " " << std::setw(10) << qoypp_bench::layout_id(r.layout) << " "
                << std::setw(36) << r.path->label << " " << std::right << std::setw(11)
                << (row.has_ref ? fmt_fixed(row.ref_mpix_s, 2) : std::string("-")) << " "
                << std::setw(11) << fmt_fixed(row.test_mpix_s, 2) << " " << std::setw(12)
                << (row.has_ref ? fmt_fixed(row.ref_raw_mib_s, 1) : std::string("-")) << " "
                << std::setw(12) << fmt_fixed(row.test_raw_mib_s, 1) << " " << std::setw(12)
                << (row.has_ref ? fmt_fixed(row.ref_stream_mb_s, 1) : std::string("-")) << " "
                << std::setw(12) << fmt_fixed(row.test_stream_mb_s, 1) << " " << std::setw(10)
                << (row.has_ref ? fmt_fixed(row.ref_cycles_per_pixel, 2) : std::string("-")) << " "
                << std::setw(10) << fmt_fixed(row.test_cycles_per_pixel, 2) << " "
                << std::setw(8) << fmt_fixed(row.bits_per_pixel, 3) << "\n";
        }
        out << "\n";
    }
    bool any_e2e = false;
    for (const result_record& r : records) if (r.path->id == path_id::whole_e2e) any_e2e = true;
    if (any_e2e) {
        out << "End-to-end allocation counts (per operation, measured after warmup):\n";
        out << std::left << std::setw(14) << "case" << " " << std::setw(10) << "layout" << " " << std::setw(9) << "direction"
            << " " << std::right << std::setw(12) << "ref allocs" << " " << std::setw(11) << "ref frees" << " "
            << std::setw(13) << "test allocs" << " " << std::setw(12) << "test frees" << "\n";
        for (const result_record& r : records) {
            if (r.path->id != path_id::whole_e2e) continue;
            const round_row& row = r.rounds.back();
            out << std::left << std::setw(14) << r.case_id << " " << std::setw(10) << qoypp_bench::layout_id(r.layout) << " "
                << std::setw(9) << dir_str(r.dir) << " " << std::right << std::setw(12) << fmt_fixed(row.ref_allocs_per_call, 2) << " "
                << std::setw(11) << fmt_fixed(row.ref_frees_per_call, 2) << " " << std::setw(13)
                << fmt_fixed(row.test_allocs_per_call, 2) << " " << std::setw(12) << fmt_fixed(row.test_frees_per_call, 2) << "\n";
        }
        out << "\n";
    }
    bool any_retested = false;
    for (const result_record& r : records) if (r.rounds.size() > 1) any_retested = true;
    if (any_retested) {
        out << "Retest history (increased samples, repeats and image size):\n";
        out << std::left << std::setw(14) << "case" << " " << std::setw(10) << "layout" << " " << std::setw(9) << "dir" << " "
            << std::setw(12) << "path" << " " << std::right << std::setw(5) << "round" << " " << std::setw(7) << "samples" << " "
            << std::setw(7) << "repeat" << " " << std::setw(11) << "size" << " " << std::setw(11) << "ref ms" << " "
            << std::setw(11) << "test ms" << " " << std::setw(9) << "R med" << " " << std::setw(21) << "R 95% CI" << " status\n";
        for (const result_record& r : records) {
            if (r.rounds.size() <= 1) continue;
            for (const round_row& row : r.rounds) {
                out << std::left << std::setw(14) << r.case_id << " " << std::setw(10) << qoypp_bench::layout_id(r.layout) << " "
                    << std::setw(9) << dir_str(r.dir) << " " << std::setw(12) << r.path->id_str << " " << std::right
                    << std::setw(5) << row.round << " " << std::setw(7) << row.samples << " " << std::setw(7) << row.repeats << " "
                    << std::setw(11) << dims_text(row.width, row.height) << " " << std::setw(11)
                    << (row.has_ref ? fmt_fixed(row.ref_p50_ms, 3) : std::string("-")) << " " << std::setw(11)
                    << fmt_fixed(row.test_p50_ms, 3) << " " << std::setw(9)
                    << (row.has_ref ? fmt_fixed(row.ratio_median, 4) : std::string("-")) << " " << std::setw(21)
                    << (row.has_ref ? ("[" + fmt_fixed(row.ci_low, 4) + ", " + fmt_fixed(row.ci_high, 4) + "]") : std::string("-")) << " "
                    << status_upper(row.status) << "\n";
            }
        }
        out << "\n";
    }
    out << "Notes:\n";
    out << "  - whole compares qoypp whole-image pointers against the qoy.h YCbCr420A core with a preallocated arena.\n";
    out << "  - range acceptance uses raw byte pointer iterator pairs; its reference is qoypp whole-image pointer.\n";
    out << "  - range_vec uses std::vector<uint8_t>::iterator as a no-threshold diagnostic against qoypp whole.\n";
    out << "  - single, chunk1m, chunk64k, chunk4k and chunk4k_ptr compare against the qoy.h core; thresholds as listed.\n";
    out << "  - streaming encode slices use complete block rows; the nearest block-row count to the target byte size\n";
    out << "    is used, with one block row when a single row exceeds the target. Decode splits compressed bytes.\n";
    out << "  - chunk1to16 is decode-only and submits 1..16 compressed bytes in a cycle; it has no threshold.\n";
    out << "  - chunk4k_ptr repeats chunk4k with pointer append overloads as a no-threshold diagnostic.\n";
    out << "  - whole_e2e reference includes planar<->block layout conversion and qoy default malloc/free; tested\n";
    out << "    qoypp uses caller-owned preallocated buffers. Allocation counts cover the timed operation.\n";
    out << "  - 3-channel reference block buffers reserve four extra readable bytes outside the timed region (P1).\n";
    out << "  - all paths are verified byte-for-byte before timing: encoded output against the reference stream and\n";
    out << "    decoded planes against the input layout planes; reference round-trips are checked while building cases.\n";
    out << "  - odd cases use the largest odd width and height not exceeding --size (--size - 1 when even).\n";
    out << "  - cycles/pixel uses the frequency basis printed above; the process is pinned to one CPU with sched_setaffinity.\n";
    return out.str();
}

std::string build_json(const options& opts, const meta_info& meta, const std::vector<case_meta>& cases,
                       const std::vector<result_record>& records) {
    std::ostringstream j;
    j << "{\n";
    j << "  \"schema\": \"qoypp-bench-result-v1\",\n";
    j << "  \"generated_utc\": \"" << json_escape(meta.generated_utc) << "\",\n";
    j << "  \"environment\": {\n";
    j << "    \"hostname\": \"" << json_escape(meta.hostname) << "\",\n";
    j << "    \"os\": \"" << json_escape(meta.os_sysname + " " + meta.os_release) << "\",\n";
    j << "    \"machine\": \"" << json_escape(meta.os_machine) << "\",\n";
    j << "    \"cpu_model\": \"" << json_escape(meta.cpu_model) << "\",\n";
    j << "    \"allowed_cpus\": \"" << json_escape(meta.allowed_cpus) << "\",\n";
    j << "    \"pinned_cpu\": " << meta.pinned_cpu << ",\n";
    j << "    \"cpu_governor\": \"" << json_escape(meta.governor) << "\",\n";
    j << "    \"freq_before_khz\": \"" << json_escape(meta.freq_before_khz) << "\",\n";
    j << "    \"freq_after_khz\": \"" << json_escape(meta.freq_after_khz) << "\",\n";
    j << "    \"freq_basis_khz\": " << fmt_json_number(meta.freq_basis_khz) << ",\n";
    j << "    \"freq_source\": \"" << json_escape(meta.freq_source) << "\",\n";
    j << "    \"loadavg_before\": \"" << json_escape(meta.loadavg_before) << "\",\n";
    j << "    \"loadavg_after\": \"" << json_escape(meta.loadavg_after) << "\",\n";
    j << "    \"online_cpus\": \"" << json_escape(meta.online_cpus) << "\",\n";
    j << "    \"compiler\": \"" << json_escape(meta.compiler) << "\",\n";
    j << "    \"compile_date\": \"" << json_escape(meta.compile_date) << "\",\n";
    j << "    \"build_flags\": \"" << json_escape(meta.build_flags) << "\",\n";
    j << "    \"optimization_enabled\": " << (meta.optimize_enabled ? "true" : "false") << ",\n";
    j << "    \"qoypp_header_available\": " << (meta.qoypp_header_present ? "true" : "false") << ",\n";
    j << "    \"reference_baseline\": \"third_party/qoy.h pure YCbCr420A (QOY_FORMAT_YCBCR420A); core QOY_MALLOC/QOY_FREE routed to a preallocated arena; whole_e2e default malloc/free with layout conversion\",\n";
    j << "    \"tested_qoypp\": \"caller-owned planar buffers; qoypp::buffer_sink for streaming output; caller plane buffers for decode\"\n";
    j << "  },\n";
    j << "  \"config\": {\n";
    j << "    \"samples\": " << opts.samples << ",\n";
    j << "    \"repeats\": " << opts.repeats << ",\n";
    j << "    \"warmup\": " << opts.warmup << ",\n";
    j << "    \"prewarm_ms\": " << opts.prewarm_ms << ",\n";
    j << "    \"bootstrap_resamples\": " << opts.bootstrap << ",\n";
    j << "    \"bootstrap_seed\": \"0x" << std::hex << opts.seed << std::dec << "\",\n";
    j << "    \"image_size\": " << opts.size << ",\n";
    j << "    \"odd_case_rule\": \"largest odd dimension <= image_size\",\n";
    j << "    \"retest\": " << (opts.retest ? "true" : "false") << ",\n";
    j << "    \"retest_rounds\": " << opts.retest_rounds << ",\n";
    j << "    \"retest_scale\": " << fmt_json_number(opts.retest_scale) << ",\n";
    j << "    \"retest_samples_mult\": " << opts.retest_sample_mult << ",\n";
    j << "    \"retest_repeats_mult\": " << opts.retest_repeat_mult << ",\n";
    j << "    \"max_retest_dim\": " << opts.max_retest_dim << ",\n";
    j << "    \"directions\": \"" << json_escape(opts.directions) << "\"";
    if (!opts.layouts.empty()) {
        j << ",\n    \"layouts\": [";
        for (std::size_t i = 0; i < opts.layouts.size(); ++i) j << (i ? ", " : "") << "\"" << json_escape(opts.layouts[i]) << "\"";
        j << "]";
    }
    if (!opts.cases.empty()) {
        j << ",\n    \"cases\": [";
        for (std::size_t i = 0; i < opts.cases.size(); ++i) j << (i ? ", " : "") << "\"" << json_escape(opts.cases[i]) << "\"";
        j << "]";
    }
    if (!opts.paths.empty()) {
        j << ",\n    \"paths\": [";
        for (std::size_t i = 0; i < opts.paths.size(); ++i) j << (i ? ", " : "") << "\"" << json_escape(opts.paths[i]) << "\"";
        j << "]";
    }
    if (!opts.frame_file.empty()) {
        j << ",\n    \"frame_file\": \"" << json_escape(opts.frame_file) << "\",\n    \"frame_width\": " << opts.frame_width
          << ",\n    \"frame_height\": " << opts.frame_height;
    }
    j << "\n  },\n";
    j << "  \"statistics\": {\n";
    j << "    \"design\": \"paired samples; alternating reference/test order\",\n";
    j << "    \"ratio\": \"R = tested_throughput / reference_throughput = t_ref / t_test\",\n";
    j << "    \"estimator\": \"median of paired ratios\",\n";
    j << "    \"confidence_interval\": \"percentile bootstrap of the median (95%, 2.5%/97.5% quantiles)\",\n";
    j << "    \"throughput\": \"pixels / time in MPix/s; raw plane bytes / time in MiB/s; encoded bytes / time in MB/s\",\n";
    j << "    \"latency_percentiles\": \"P50 is median per-operation time; P95 is 95th percentile\",\n";
    j << "    \"efficiency\": \"cycles/pixel from time * frequency basis / pixels; bits/pixel from encoded_bytes * 8 / pixels\",\n";
    j << "    \"verdict_rule\": \"pass if ci_low >= threshold; fail if ci_high < threshold; retest otherwise; info if no threshold\",\n";
    j << "    \"range_acceptance\": \"raw byte pointer iterator pair (const uint8_t*, uint8_t*) via encode_range/decode_range\",\n";
    j << "    \"range_vec\": \"diagnostic no-threshold path using std::vector<uint8_t>::iterator; reference qoypp whole-image pointer\",\n";
    j << "    \"chunk1to16\": \"decode-only 1..16 byte compressed chunks; no reference and no threshold\",\n";
    j << "    \"whole_e2e\": \"reference qoy default malloc/free plus planar<->block layout conversion; tested qoypp caller buffers\",\n";
    j << "    \"reference_p1_pad\": \"three-channel reference block buffer has four extra readable trailing bytes before timing\"\n";
    j << "  },\n";
    j << "  \"cases\": [\n";
    for (std::size_t i = 0; i < cases.size(); ++i) {
        const case_meta& c = cases[i];
        j << "    {\"id\": \"" << json_escape(c.id) << "\", \"description\": \"" << json_escape(c.description) << "\", ";
        j << "\"layout\": \"" << qoypp_bench::layout_id(c.layout) << "\", \"width\": " << c.width << ", \"height\": " << c.height;
        j << ", \"channels\": " << c.channels << ", \"pixel_count\": " << c.pixel_count;
        j << ", \"raw_bytes\": " << c.raw_bytes << ", \"encoded_bytes\": " << c.encoded_bytes;
        j << ", \"encode_bound\": " << c.encode_bound << ", \"bits_per_pixel\": " << fmt_json_number(c.bits_per_pixel) << "}"
          << (i + 1 < cases.size() ? "," : "") << "\n";
    }
    j << "  ],\n";
    const std::vector<const result_record*> ordered = sorted_records(records);
    j << "  \"results\": [\n";
    for (std::size_t i = 0; i < ordered.size(); ++i) {
        const result_record& r = *ordered[i];
        j << "    {\n";
        j << "      \"case\": \"" << json_escape(r.case_id) << "\",\n";
        j << "      \"layout\": \"" << qoypp_bench::layout_id(r.layout) << "\",\n";
        j << "      \"direction\": \"" << dir_str(r.dir) << "\",\n";
        j << "      \"path\": \"" << r.path->id_str << "\",\n";
        j << "      \"path_label\": \"" << json_escape(r.path->label) << "\",\n";
        j << "      \"reference\": \"" << ref_kind_name(r.path->ref) << "\",\n";
        j << "      \"has_threshold\": " << (r.has_threshold ? "true" : "false") << ",\n";
        j << "      \"threshold\": " << (r.has_threshold ? fmt_json_number(r.threshold) : std::string("null")) << ",\n";
        j << "      \"calls\": " << r.calls << ",\n";
        j << "      \"chunk_bytes\": " << (r.path->fixed_chunk > 0 ? static_cast<unsigned long long>(r.path->fixed_chunk) : 0ULL) << ",\n";
        j << "      \"chunk_varying\": " << (r.path->varying_chunk ? "true" : "false") << ",\n";
        j << "      \"initial_status\": \"" << r.initial_status << "\",\n";
        j << "      \"final_status\": \"" << r.final_status << "\",\n";
        j << "      \"final_note\": \"" << json_escape(r.final_note) << "\",\n";
        j << "      \"rounds\": [\n";
        for (std::size_t k = 0; k < r.rounds.size(); ++k) {
            const round_row& row = r.rounds[k];
            j << "        {\n";
            j << "          \"round\": " << row.round << ",\n";
            j << "          \"samples\": " << row.samples << ",\n";
            j << "          \"repeats\": " << row.repeats << ",\n";
            j << "          \"width\": " << row.width << ",\n";
            j << "          \"height\": " << row.height << ",\n";
            j << "          \"threshold\": " << (r.has_threshold ? fmt_json_number(r.threshold) : std::string("null")) << ",\n";
            j << "          \"chunk_bytes\": " << (r.path->fixed_chunk > 0 ? static_cast<unsigned long long>(r.path->fixed_chunk) : 0ULL) << ",\n";
            j << "          \"calls\": " << row.calls << ",\n";
            j << "          \"pixel_count\": " << row.pixel_count << ",\n";
            j << "          \"raw_bytes\": " << row.raw_bytes << ",\n";
            j << "          \"encoded_bytes\": " << row.encoded_bytes << ",\n";
            j << "          \"input_bytes\": " << row.input_bytes << ",\n";
            j << "          \"bits_per_pixel\": " << fmt_json_number(row.bits_per_pixel) << ",\n";
            j << "          \"alloc_measured\": " << (row.alloc_measured ? "true" : "false") << ",\n";
            j << "          \"ref_allocs_per_call\": " << fmt_json_number(row.ref_allocs_per_call) << ",\n";
            j << "          \"ref_frees_per_call\": " << fmt_json_number(row.ref_frees_per_call) << ",\n";
            j << "          \"test_allocs_per_call\": " << fmt_json_number(row.test_allocs_per_call) << ",\n";
            j << "          \"test_frees_per_call\": " << fmt_json_number(row.test_frees_per_call) << ",\n";
            j << "          \"has_ref\": " << (row.has_ref ? "true" : "false") << ",\n";
            j << "          \"ref_p50_ms\": " << fmt_json_number(row.ref_p50_ms) << ",\n";
            j << "          \"ref_p95_ms\": " << fmt_json_number(row.ref_p95_ms) << ",\n";
            j << "          \"ref_iqr_ms\": " << fmt_json_number(row.ref_iqr_ms) << ",\n";
            j << "          \"ref_mad_rel\": " << fmt_json_number(row.ref_mad_rel) << ",\n";
            j << "          \"ref_min_ms\": " << fmt_json_number(row.ref_min_ms) << ",\n";
            j << "          \"ref_max_ms\": " << fmt_json_number(row.ref_max_ms) << ",\n";
            j << "          \"ref_mpix_s\": " << fmt_json_number(row.ref_mpix_s) << ",\n";
            j << "          \"ref_raw_mib_s\": " << fmt_json_number(row.ref_raw_mib_s) << ",\n";
            j << "          \"ref_stream_mb_s\": " << fmt_json_number(row.ref_stream_mb_s) << ",\n";
            j << "          \"ref_cycles_per_pixel\": " << fmt_json_number(row.ref_cycles_per_pixel) << ",\n";
            j << "          \"test_p50_ms\": " << fmt_json_number(row.test_p50_ms) << ",\n";
            j << "          \"test_p95_ms\": " << fmt_json_number(row.test_p95_ms) << ",\n";
            j << "          \"test_iqr_ms\": " << fmt_json_number(row.test_iqr_ms) << ",\n";
            j << "          \"test_mad_rel\": " << fmt_json_number(row.test_mad_rel) << ",\n";
            j << "          \"test_min_ms\": " << fmt_json_number(row.test_min_ms) << ",\n";
            j << "          \"test_max_ms\": " << fmt_json_number(row.test_max_ms) << ",\n";
            j << "          \"test_mpix_s\": " << fmt_json_number(row.test_mpix_s) << ",\n";
            j << "          \"test_raw_mib_s\": " << fmt_json_number(row.test_raw_mib_s) << ",\n";
            j << "          \"test_stream_mb_s\": " << fmt_json_number(row.test_stream_mb_s) << ",\n";
            j << "          \"test_cycles_per_pixel\": " << fmt_json_number(row.test_cycles_per_pixel) << ",\n";
            j << "          \"ratio_median\": " << fmt_json_number(row.ratio_median) << ",\n";
            j << "          \"ratio_iqr\": " << fmt_json_number(row.ratio_iqr) << ",\n";
            j << "          \"ratio_mad_rel\": " << fmt_json_number(row.ratio_mad_rel) << ",\n";
            j << "          \"ci95_low\": " << fmt_json_number(row.ci_low) << ",\n";
            j << "          \"ci95_high\": " << fmt_json_number(row.ci_high) << ",\n";
            j << "          \"status\": \"" << row.status << "\"\n";
            j << "        }" << (k + 1 < r.rounds.size() ? "," : "") << "\n";
        }
        j << "      ]\n";
        j << "    }" << (i + 1 < ordered.size() ? "," : "") << "\n";
    }
    j << "  ]\n";
    j << "}\n";
    return j.str();
}

bool row_selected(const built_case& c, direction dir, const path_spec& path, const options& opts) {
    if (dir == direction::encode && !path.encode_supported) return false;
    if (dir == direction::decode && !path.decode_supported) return false;
    if (!opts.paths.empty()) {
        if (std::find(opts.paths.begin(), opts.paths.end(), std::string(path.id_str)) == opts.paths.end()) return false;
    }
    if (opts.directions != "both" && opts.directions != dir_str(dir)) return false;
    if (!opts.filters.empty()) {
        const std::string label = lower_copy(c.id + "/" + qoypp_bench::layout_id(c.layout) + "/" + path.id_str + "/" + path.label + "/" + dir_str(dir));
        bool match = false;
        for (const std::string& f : opts.filters) {
            if (label.find(f) != std::string::npos) { match = true; break; }
        }
        if (!match) return false;
    }
    return true;
}

std::uint32_t retest_dimension(const options& opts, int round) {
    const double scaled = static_cast<double>(opts.size) * std::pow(opts.retest_scale, static_cast<double>(round));
    long v = std::lround(scaled);
    if (v < 16) v = 16;
    if (v > static_cast<long>(opts.max_retest_dim)) v = static_cast<long>(opts.max_retest_dim);
    return static_cast<std::uint32_t>(v);
}

int scaled_count(int base, int mult, int round) {
    long long v = base;
    for (int i = 0; i < round; ++i) {
        v *= mult;
        if (v > 1000000LL) v = 1000000LL;
    }
    return static_cast<int>(v);
}

dims dims_for(const qoypp_bench::image_spec& spec, const options& opts, int round) {
    if (spec.content == qoypp_bench::content_kind::external_nv12) {
        dims d;
        d.width = opts.frame_width;
        d.height = opts.frame_height;
        return d;
    }
    std::uint32_t dim = retest_dimension(opts, round);
    if (spec.odd) dim = qoypp_bench::odd_dimension(dim);
    dims d;
    d.width = dim;
    d.height = dim;
    return d;
}

void print_progress(const result_record& rec, const round_row& row) {
    std::cerr << "[" << dir_str(rec.dir) << "] " << rec.case_id << "/" << qoypp_bench::layout_id(rec.layout)
              << " " << rec.path->id_str << " round=" << row.round << " samples=" << row.samples
              << " repeats=" << row.repeats << " size=" << row.width << "x" << row.height << " ";
    if (row.has_ref) {
        std::cerr << "R=" << fmt_fixed(row.ratio_median, 4) << " CI=[" << fmt_fixed(row.ci_low, 4)
                  << ", " << fmt_fixed(row.ci_high, 4) << "] status=" << row.status;
    } else {
        std::cerr << "test=" << fmt_fixed(row.test_p50_ms, 3) << " ms status=" << row.status;
    }
    std::cerr << "\n";
}

} // namespace

int main(int argc, char** argv) {
    options opts;
    parse_options(argc, argv, opts);
    const std::vector<qoypp_bench::image_spec> all_specs = qoypp_bench::image_specs();
    std::map<std::string, qoypp_bench::image_spec> spec_by_id;
    for (const qoypp_bench::image_spec& s : all_specs) spec_by_id[s.id] = s;
    if (opts.list) {
        std::cout << "Cases:\n";
        for (const qoypp_bench::image_spec& s : all_specs) {
            std::cout << "  " << s.id << " - " << s.description;
            if (s.content == qoypp_bench::content_kind::external_nv12) {
                std::cout << " [requires --frame-file/--frame-width/--frame-height]";
            }
            std::cout << "\n";
        }
        std::cout << "Layouts:\n";
        for (layout_kind l : qoypp_bench::layout_list()) {
            std::cout << "  " << qoypp_bench::layout_id(l) << " - " << qoypp_bench::layout_label(l) << "\n";
        }
        std::cout << "Paths:\n";
        for (const path_spec& p : path_list()) {
            std::cout << "  " << p.id_str << " - " << p.label << "; ref=" << ref_kind_name(p.ref)
                      << "; threshold=" << (p.has_threshold ? fmt_fixed(p.threshold, 2) : std::string("none"))
                      << "; directions=";
            if (p.encode_supported && p.decode_supported) std::cout << "encode+decode";
            else if (p.encode_supported) std::cout << "encode";
            else std::cout << "decode";
            std::cout << "\n";
        }
        return 0;
    }
    for (const std::string& id : opts.cases) {
        if (spec_by_id.find(id) == spec_by_id.end()) fail("unknown case id: " + id);
    }
    for (const std::string& id : opts.paths) {
        bool found = false;
        for (const path_spec& p : path_list()) if (id == p.id_str) found = true;
        if (!found) fail("unknown path id: " + id);
    }
    for (const std::string& id : opts.layouts) {
        bool found = false;
        for (layout_kind l : qoypp_bench::layout_list()) if (id == qoypp_bench::layout_id(l)) found = true;
        if (!found) fail("unknown layout id: " + id);
    }
    bool frame_selected = false;
    for (const std::string& id : opts.cases) if (id == "frame_file") frame_selected = true;
    if (opts.cases.empty() && !opts.frame_file.empty()) frame_selected = true;
    if (frame_selected && opts.frame_file.empty()) {
        fail("case frame_file requires --frame-file, --frame-width and --frame-height");
    }
    std::vector<const qoypp_bench::image_spec*> selected_specs;
    if (!opts.cases.empty()) {
        for (const qoypp_bench::image_spec& s : all_specs) {
            if (std::find(opts.cases.begin(), opts.cases.end(), s.id) != opts.cases.end()) selected_specs.push_back(&s);
        }
    } else {
        for (const qoypp_bench::image_spec& s : all_specs) {
            if (s.content == qoypp_bench::content_kind::external_nv12) {
                if (!opts.frame_file.empty()) selected_specs.push_back(&s);
            } else {
                selected_specs.push_back(&s);
            }
        }
    }
    if (selected_specs.empty()) fail("no cases selected");
    std::vector<layout_kind> selected_layouts;
    for (layout_kind l : qoypp_bench::layout_list()) {
        if (opts.layouts.empty() ||
            std::find(opts.layouts.begin(), opts.layouts.end(), std::string(qoypp_bench::layout_id(l))) != opts.layouts.end()) {
            selected_layouts.push_back(l);
        }
    }
    if (selected_layouts.empty()) fail("no layouts selected");
    std::string pin_error;
    std::string chosen_text;
    const std::string allowed_cpus_before = read_proc_status_field("Cpus_allowed_list:");
    const int pinned_cpu = pin_to_cpu(opts.cpu, chosen_text, pin_error);
    if (pinned_cpu < 0) {
        if (pin_error == "CPU pinning is only implemented on Linux") {
            std::cerr << "qoypp_bench: warning: " << pin_error << "\n";
        } else {
            fail(pin_error);
        }
    }
    meta_info meta = collect_meta(pinned_cpu);
    if (!allowed_cpus_before.empty()) meta.allowed_cpus = allowed_cpus_before;
    if (!meta.optimize_enabled) {
        std::cerr << "qoypp_bench: warning: compiler optimization is disabled (__OPTIMIZE__ not defined); results are not meaningful\n";
    }
    (void)chosen_text;
    std::vector<case_meta> case_metas;
    std::vector<result_record> records;
    bool prewarmed = false;
    for (const qoypp_bench::image_spec* sp : selected_specs) {
        for (layout_kind layout : selected_layouts) {
            const dims d = dims_for(*sp, opts, 0);
            built_case c = build_case(*sp, layout, d.width, d.height, opts);
            case_metas.push_back(make_case_meta(c));
            if (!prewarmed && opts.prewarm_ms > 0) {
                qoy_ref_set_arena(c.arena.data());
                const double warm_start = now_ns();
                const double warm_target = static_cast<double>(opts.prewarm_ms) * 1e6;
                do {
                    const int len = qoy_ref_encode_blocks(c.ref_blocks.data(), c.width, c.height,
                        static_cast<unsigned>(c.channels), static_cast<unsigned>(c.ref_desc.colorspace));
                    const int rc = qoy_ref_decode_blocks(c.encoded.data(), static_cast<int>(c.encoded.size()),
                        static_cast<unsigned>(c.channels));
                    if (len <= 0 || rc != 0) fail("prewarm encode/decode failed");
                } while (now_ns() - warm_start < warm_target);
                prewarmed = true;
            }
            std::cerr << "[case] " << c.id << " " << qoypp_bench::layout_id(c.layout) << " " << c.width << "x" << c.height
                      << " ch=" << c.channels << " pixels=" << c.pixel_count << " raw=" << c.raw_bytes
                      << " encoded=" << c.encoded_bytes << "\n";
            for (int dpass = 0; dpass < 2; ++dpass) {
                const direction dir = (dpass == 0) ? direction::encode : direction::decode;
                for (const path_spec& path : path_list()) {
                    if (!row_selected(c, dir, path, opts)) continue;
                    round_row row = measure_variant(c, dir, path, opts, meta, 0, opts.samples, opts.repeats);
                    result_record rec;
                    rec.case_id = c.id;
                    rec.layout = c.layout;
                    rec.dir = dir;
                    rec.path = &path;
                    rec.has_threshold = path.has_threshold;
                    rec.threshold = path.threshold;
                    rec.calls = row.calls;
                    rec.initial_status = row.status;
                    rec.final_status = row.status;
                    rec.rounds.push_back(row);
                    print_progress(rec, row);
                    records.push_back(rec);
                }
            }
        }
    }
    if (records.empty()) fail("no benchmark rows selected (check --cases/--paths/--layouts/--directions/--filter)");
    if (opts.retest) {
        for (int r = 1; r <= opts.retest_rounds; ++r) {
            std::vector<result_record*> targets;
            for (result_record& rec : records) {
                if (!rec.has_threshold) continue;
                const std::string& initial = rec.rounds[0].status;
                const std::string& last = rec.rounds.back().status;
                if (initial == "retest" && last == "retest") targets.push_back(&rec);
                else if (initial == "fail" && r == 1) targets.push_back(&rec);
            }
            if (targets.empty()) break;
            const int samples_r = scaled_count(opts.samples, opts.retest_sample_mult, r);
            const int repeats_r = scaled_count(opts.repeats, opts.retest_repeat_mult, r);
            std::map<std::string, built_case> scaled_cases;
            for (result_record* rec : targets) {
                const std::string key = rec->case_id + "/" + std::string(qoypp_bench::layout_id(rec->layout));
                if (scaled_cases.find(key) == scaled_cases.end()) {
                    const qoypp_bench::image_spec& spec = spec_by_id.at(rec->case_id);
                    const dims d = dims_for(spec, opts, r);
                    scaled_cases.insert(std::make_pair(key, build_case(spec, rec->layout, d.width, d.height, opts)));
                }
            }
            for (result_record* rec : targets) {
                const std::string key = rec->case_id + "/" + std::string(qoypp_bench::layout_id(rec->layout));
                built_case& c = scaled_cases.find(key)->second;
                round_row row = measure_variant(c, rec->dir, *rec->path, opts, meta, r, samples_r, repeats_r);
                rec->calls = row.calls;
                rec->rounds.push_back(row);
                print_progress(*rec, row);
            }
        }
    }
    for (result_record& rec : records) {
        const std::string initial = rec.rounds[0].status;
        if (initial == "info") {
            rec.final_status = "info";
        } else if (!opts.retest || rec.rounds.size() == 1) {
            rec.final_status = initial;
            if (initial == "retest") rec.final_note = "inconclusive; not pass";
        } else {
            const std::string last = rec.rounds.back().status;
            if (initial == "pass") {
                rec.final_status = "pass";
            } else if (initial == "retest") {
                if (last == "retest") {
                    rec.final_status = "retest";
                    rec.final_note = "still inconclusive after " + std::to_string(rec.rounds.size() - 1) + " retest round(s); not pass";
                } else {
                    rec.final_status = last;
                    rec.final_note = "resolved by retest";
                }
            } else if (initial == "fail") {
                if (last == "pass") {
                    rec.final_status = "pass";
                    rec.final_note = "initial fail at base scale; pass on retest";
                } else if (last == "fail") {
                    rec.final_status = "fail";
                    rec.final_note = "retest confirmed fail";
                } else {
                    rec.final_status = "fail";
                    rec.final_note = "initial fail; retest inconclusive (not pass)";
                }
            } else {
                rec.final_status = initial;
            }
        }
    }
    meta.freq_after_khz = read_first_line("/sys/devices/system/cpu/cpu" + std::to_string(pinned_cpu >= 0 ? pinned_cpu : 0) + "/cpufreq/scaling_cur_freq");
    meta.loadavg_after = read_first_line("/proc/loadavg");
    const std::string report = build_report(opts, meta, case_metas, records);
    if (opts.report_path.empty()) {
        std::cout << report;
    } else {
        std::ofstream out(opts.report_path.c_str());
        if (!out) fail("cannot open report file: " + opts.report_path);
        out << report;
        if (!out) fail("failed writing report file: " + opts.report_path);
        std::cerr << "report written to " << opts.report_path << "\n";
    }
    if (!opts.json_path.empty()) {
        std::ofstream out(opts.json_path.c_str());
        if (!out) fail("cannot open JSON file: " + opts.json_path);
        out << build_json(opts, meta, case_metas, records);
        if (!out) fail("failed writing JSON file: " + opts.json_path);
        std::cerr << "JSON written to " << opts.json_path << "\n";
    }
    return 0;
}
