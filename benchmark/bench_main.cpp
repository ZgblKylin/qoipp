#include "bench_image.hpp"
#include "bench_stats.hpp"
#include "bench_alloc_counter.hpp"
#include "qoi_ref.hpp"
#include "qoi_ref_default.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cerrno>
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

#ifdef __has_include
#  if __has_include("qoipp.hpp")
#    define QOIPP_BENCH_HAVE_QOIPP 1
#    include "qoipp.hpp"
#  endif
#endif

#ifndef QOIPP_BENCH_HAVE_QOIPP
#define QOIPP_BENCH_HAVE_QOIPP 0
#endif

#ifndef QOIPP_BENCH_BUILD_FLAGS
#define QOIPP_BENCH_BUILD_FLAGS unknown
#endif

#define QOIPP_BENCH_STRINGIFY_IMPL(x) #x
#define QOIPP_BENCH_STRINGIFY(x) QOIPP_BENCH_STRINGIFY_IMPL(x)

namespace {

enum class direction { encode, decode };

const char* dir_str(direction d) noexcept {
    return (d == direction::encode) ? "encode" : "decode";
}

enum class path_id { whole, range, range_vec, single, chunk1m, chunk64k, chunk4k, chunk1to16, whole_e2e };
enum class ref_kind { qoi_core, qoipp_whole, none, qoi_default };

struct path_spec {
    path_id id;
    const char* id_str;
    const char* label;
    ref_kind ref;
    bool has_threshold;
    double threshold;
    std::size_t fixed_chunk;
    bool varying_chunk;
};

const std::vector<path_spec>& path_list() {
    static const std::vector<path_spec> specs = {
        {path_id::whole, "whole", "whole-image pointer", ref_kind::qoi_core, true, 0.98, 0, false},
        {path_id::range, "range", "contiguous range (pointer pair)", ref_kind::qoipp_whole, true, 0.98, 0, false},
        {path_id::range_vec, "range_vec", "range vector iterator (diagnostic)", ref_kind::qoipp_whole, false, 0.0, 0, false},
        {path_id::single, "single", "single streaming append", ref_kind::qoi_core, true, 0.98, 0, false},
        {path_id::chunk1m, "chunk1m", "streaming append 1 MiB", ref_kind::qoi_core, true, 0.98, 1024U * 1024U, false},
        {path_id::chunk64k, "chunk64k", "streaming append 64 KiB", ref_kind::qoi_core, true, 0.97, 64U * 1024U, false},
        {path_id::chunk4k, "chunk4k", "streaming append 4 KiB", ref_kind::qoi_core, true, 0.95, 4096U, false},
        {path_id::chunk1to16, "chunk1to16", "streaming append 1-16 B", ref_kind::none, false, 0.0, 0, true},
        {path_id::whole_e2e, "whole_e2e", "whole-image end-to-end", ref_kind::qoi_default, false, 0.0, 0, false},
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
    std::uint64_t seed = 0x514f495050ULL;
    bool retest = true;
    int retest_rounds = 2;
    double retest_scale = 1.5;
    int retest_sample_mult = 2;
    int retest_repeat_mult = 2;
    std::uint32_t max_retest_dim = 4096;
    std::vector<std::string> filters;
    std::vector<std::string> cases;
    std::vector<std::string> paths;
    std::string directions = "both";
    std::string report_path;
    std::string json_path;
    bool list = false;
    bool allow_few_samples = false;
};

void print_usage(std::ostream& os) {
    os << "Usage: qoipp_bench [options]\n"
       << "\n"
       << "Benchmark paths (design 5.3): whole, range (raw pointer pair),\n"
       << "range_vec (vector iterator diagnostic, no threshold), single, chunk1m,\n"
       << "chunk64k, chunk4k, chunk1to16, whole_e2e (end-to-end, no threshold);\n"
       << "each runs encode and decode unless restricted.\n"
       << "\n"
       << "Options:\n"
       << "  --samples N       paired samples per item (default 25, minimum 15)\n"
       << "  --repeats N       inner timed repetitions per sample (default 1)\n"
       << "  --warmup N        warmup runs per side per item (default 3)\n"
       << "  --prewarm-ms N    global CPU/cache prewarm before measuring (default 200)\n"
       << "  --cpu N           CPU to pin to; -1 picks the first allowed CPU (default 0)\n"
       << "  --size N          image width and height (default 1024)\n"
       << "  --bootstrap N     bootstrap resamples for 95% CI (default 10000)\n"
       << "  --seed N          PRNG seed for bootstrap (default 0x514f495050)\n"
       << "  --filter LIST     comma-separated case-insensitive substrings matched\n"
       << "                    against case/path/label/direction (OR semantics)\n"
       << "  --cases LIST      comma-separated case ids to run\n"
       << "  --paths LIST      comma-separated path ids/aliases to run\n"
       << "  --directions D    encode, decode or both (default both)\n"
       << "  --report FILE     write the human-readable report to FILE (default stdout)\n"
       << "  --json FILE       write machine-readable JSON to FILE\n"
       << "                    (default qoipp_bench_results.json)\n"
       << "  --no-retest       disable automatic retest of fail/retest items\n"
       << "  --retest-rounds N max retest rounds for inconclusive items (default 2)\n"
       << "  --retest-scale F  image dimension multiplier per retest round (default 1.5)\n"
       << "  --retest-samples-mult N  sample multiplier per retest round (default 2)\n"
       << "  --retest-repeats-mult N  inner repeat multiplier per retest round (default 2)\n"
       << "  --max-retest-dim N       cap for retest image dimension (default 4096)\n"
       << "  --allow-few-samples      allow fewer than 15 samples (debug only)\n"
       << "  --list            list cases and paths, then exit\n"
       << "  --help            show this help\n";
}

[[noreturn]] void fail(const std::string& message) {
    std::cerr << "qoipp_bench: error: " << message << "\n";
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
    if (opts.json_path.empty() && !opts.list) opts.json_path = "qoipp_bench_results.json";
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
    std::string loadavg_before;
    std::string loadavg_after;
    std::string online_cpus;
    std::string compiler;
    std::string build_flags;
    bool optimize_enabled;
    bool qoipp_header_present;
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
    std::ostringstream cpu_base;
    cpu_base << "/sys/devices/system/cpu/cpu" << (pinned_cpu >= 0 ? pinned_cpu : 0) << "/cpufreq/";
    m.governor = read_first_line(cpu_base.str() + "scaling_governor");
    m.freq_before_khz = read_first_line(cpu_base.str() + "scaling_cur_freq");
    m.loadavg_before = read_first_line("/proc/loadavg");
    m.online_cpus = read_first_line("/sys/devices/system/cpu/online");
#if defined(__clang__)
    m.compiler = std::string("clang ") + __clang_version__;
#elif defined(__GNUC__)
    m.compiler = std::string("gcc ") + __VERSION__;
#else
    m.compiler = "unknown";
#endif
    m.build_flags = QOIPP_BENCH_STRINGIFY(QOIPP_BENCH_BUILD_FLAGS);
#if defined(__OPTIMIZE__)
    m.optimize_enabled = true;
#else
    m.optimize_enabled = false;
#endif
    m.qoipp_header_present = (QOIPP_BENCH_HAVE_QOIPP != 0);
    return m;
}

// ---------------------------------------------------------------------------
// Input cases and reference encoding
// ---------------------------------------------------------------------------

struct case_meta {
    std::string id;
    std::string description;
    std::uint32_t width;
    std::uint32_t height;
    std::uint8_t channels;
    std::uint64_t pixel_bytes;
    std::uint64_t encoded_bytes;
    std::uint64_t encode_bound;
};

struct built_case {
    std::string id;
    std::string description;
    std::uint32_t width;
    std::uint32_t height;
    std::uint8_t channels;
    std::uint8_t colorspace;
    std::vector<std::uint8_t> pixels;
    std::vector<std::uint8_t> encoded;
    std::vector<std::uint8_t> arena;
    qoi_desc ref_desc;
    std::uint64_t pixel_bytes;
    std::uint64_t encoded_bytes;
    std::uint64_t encode_bound;
#if QOIPP_BENCH_HAVE_QOIPP
    qoipp::desc pp_desc;
#endif
};

built_case build_case(const qoipp_bench::image_spec& spec, std::uint32_t dimension) {
    qoipp_bench::image_case img = qoipp_bench::generate_image(spec, dimension);
    built_case c;
    c.id = img.id;
    c.description = img.description;
    c.width = img.width;
    c.height = img.height;
    c.channels = img.channels;
    c.colorspace = img.colorspace;
    c.pixels.swap(img.pixels);
    c.pixel_bytes = static_cast<std::uint64_t>(c.pixels.size());
    c.encode_bound = 22ULL + static_cast<std::uint64_t>(c.width) * c.height * (static_cast<std::uint64_t>(c.channels) + 1ULL);
    if (c.encode_bound > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max()) - 64ULL) {
        fail("case too large for encode output buffer: " + c.id);
    }
    const std::uint64_t arena_size = (c.encode_bound > c.pixel_bytes ? c.encode_bound : c.pixel_bytes) + 64ULL;
    c.arena.assign(static_cast<std::size_t>(arena_size), 0);
    c.ref_desc.width = c.width;
    c.ref_desc.height = c.height;
    c.ref_desc.channels = c.channels;
    c.ref_desc.colorspace = c.colorspace;
    qoipp_bench::qoi_ref_set_arena(c.arena.data());
    int out_len = 0;
    void* encoded_ptr = qoi_encode(c.pixels.data(), &c.ref_desc, &out_len);
    if (encoded_ptr == nullptr || out_len <= 0 || static_cast<std::uint64_t>(out_len) > c.encode_bound) {
        fail("reference qoi_encode failed for case " + c.id);
    }
    c.encoded.assign(c.arena.data(), c.arena.data() + out_len);
    c.encoded_bytes = static_cast<std::uint64_t>(c.encoded.size());
    qoi_desc decoded_desc;
    std::memset(&decoded_desc, 0, sizeof(decoded_desc));
    void* decoded_ptr = qoi_decode(c.encoded.data(), out_len, &decoded_desc, 0);
    if (decoded_ptr == nullptr || std::memcmp(decoded_ptr, c.pixels.data(), c.pixels.size()) != 0) {
        fail("reference qoi_decode round-trip mismatch for case " + c.id);
    }
    if (decoded_desc.width != c.width || decoded_desc.height != c.height || decoded_desc.channels != c.channels || decoded_desc.colorspace != c.colorspace) {
        fail("reference qoi_decode descriptor mismatch for case " + c.id);
    }
#if QOIPP_BENCH_HAVE_QOIPP
    c.pp_desc.width = c.width;
    c.pp_desc.height = c.height;
    c.pp_desc.channels = c.channels;
    c.pp_desc.colorspace = c.colorspace;
#endif
    return c;
}

case_meta make_case_meta(const built_case& c) {
    case_meta m;
    m.id = c.id;
    m.description = c.description;
    m.width = c.width;
    m.height = c.height;
    m.channels = c.channels;
    m.pixel_bytes = c.pixel_bytes;
    m.encoded_bytes = c.encoded_bytes;
    m.encode_bound = c.encode_bound;
    return m;
}

// ---------------------------------------------------------------------------
// Result records
// ---------------------------------------------------------------------------

struct round_row {
    int round = 0;
    int samples = 0;
    int repeats = 1;
    std::uint32_t image_size = 0;
    bool has_ref = false;
    double ref_median_ms = 0.0;
    double ref_iqr_ms = 0.0;
    double ref_mad_rel = 0.0;
    double ref_min_ms = 0.0;
    double ref_max_ms = 0.0;
    double ref_tput_mib_s = 0.0;
    double test_median_ms = 0.0;
    double test_iqr_ms = 0.0;
    double test_mad_rel = 0.0;
    double test_min_ms = 0.0;
    double test_max_ms = 0.0;
    double test_tput_mib_s = 0.0;
    double ratio_median = 0.0;
    double ratio_mad_rel = 0.0;
    double ratio_iqr = 0.0;
    double ci_low = 0.0;
    double ci_high = 0.0;
    std::uint64_t calls = 0;
    std::uint64_t input_bytes = 0;
    std::uint64_t work_bytes = 0;
    bool alloc_measured = false;
    double ref_allocs_per_call = 0.0;
    double ref_frees_per_call = 0.0;
    double test_allocs_per_call = 0.0;
    double test_frees_per_call = 0.0;
    std::string status;
};

struct result_record {
    std::string case_id;
    direction dir;
    const path_spec* path;
    bool has_threshold;
    double threshold;
    std::uint64_t calls;
    std::vector<round_row> rounds;
    std::string initial_status;
    std::string final_status;
    std::string final_note;
};

// ---------------------------------------------------------------------------
// Workload construction and timed execution (qoipp paths)
// ---------------------------------------------------------------------------

#if QOIPP_BENCH_HAVE_QOIPP

struct chunk_plan {
    std::size_t fixed;
    bool varying;
};

std::uint64_t chunk_calls(std::uint64_t n, const chunk_plan& plan) {
    if (plan.fixed > 0) {
        return (n + plan.fixed - 1ULL) / plan.fixed;
    }
    if (plan.varying) {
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
    ref_qoi_encode,
    ref_qoi_decode,
    ref_default_encode,
    ref_default_decode,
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
    action act = action::ref_qoi_encode;
    chunk_plan plan = {0, false};
    std::vector<std::uint8_t> out;
    bool ok = false;
    std::uint64_t out_size = 0;
    qoipp::desc dec_desc;
    bool has_dec_desc = false;
};

using run_fn = void (*)(workload*);

void run_ref_qoi_encode(workload* w) {
    int len = 0;
    void* p = qoi_encode(w->c->pixels.data(), &w->c->ref_desc, &len);
    w->ok = (p != nullptr);
    w->out_size = (p != nullptr) ? static_cast<std::uint64_t>(len) : 0ULL;
}

void run_ref_qoi_decode(workload* w) {
    qoi_desc desc;
    void* p = qoi_decode(w->c->encoded.data(), static_cast<int>(w->c->encoded.size()), &desc, 0);
    w->ok = (p != nullptr);
    w->out_size = (p != nullptr) ? w->c->pixel_bytes : 0ULL;
}

void run_ref_default_encode(workload* w) {
    int len = 0;
    qoipp_bench::qoi_default_encode_run(w->c->pixels.data(), &w->c->ref_desc, &len);
    w->ok = (len > 0);
    w->out_size = (len > 0) ? static_cast<std::uint64_t>(len) : 0ULL;
}

void run_ref_default_decode(workload* w) {
    qoi_desc desc;
    std::memset(&desc, 0, sizeof(desc));
    qoipp_bench::qoi_default_decode_run(w->c->encoded.data(), static_cast<int>(w->c->encoded.size()), &desc, 0);
    w->ok = (desc.width == w->c->width && desc.height == w->c->height && desc.channels == w->c->channels);
    w->out_size = w->ok ? w->c->pixel_bytes : 0ULL;
}

void run_pp_whole_encode(workload* w) {
    const qoipp::result r = qoipp::encode(
        w->c->pp_desc,
        qoipp::bytes_view{w->c->pixels.data(), w->c->pixels.size()},
        qoipp::byte_buffer{w->out.data(), w->out.size()});
    w->ok = (r.ec == qoipp::error::ok);
    w->out_size = r.size;
}

void run_pp_whole_decode(workload* w) {
    qoipp::desc desc;
    const qoipp::result r = qoipp::decode(
        qoipp::bytes_view{w->c->encoded.data(), w->c->encoded.size()},
        desc,
        qoipp::byte_buffer{w->out.data(), w->out.size()},
        0);
    w->ok = (r.ec == qoipp::error::ok);
    w->out_size = r.size;
    w->dec_desc = desc;
    w->has_dec_desc = true;
}

void run_pp_range_encode(workload* w) {
    const std::uint8_t* first = w->c->pixels.data();
    const std::uint8_t* last = first + w->c->pixels.size();
    const auto r = qoipp::encode_range(w->c->pp_desc, first, last, w->out.data());
    w->ok = (r.ec == qoipp::error::ok);
    w->out_size = r.size;
}

void run_pp_range_decode(workload* w) {
    qoipp::desc desc;
    const std::uint8_t* first = w->c->encoded.data();
    const std::uint8_t* last = first + w->c->encoded.size();
    const auto r = qoipp::decode_range(first, last, w->out.data(), 0, &desc);
    w->ok = (r.ec == qoipp::error::ok);
    w->out_size = r.size;
    w->dec_desc = desc;
    w->has_dec_desc = true;
}

void run_pp_range_vec_encode(workload* w) {
    const auto r = qoipp::encode_range(w->c->pp_desc, w->c->pixels.begin(), w->c->pixels.end(), w->out.begin());
    w->ok = (r.ec == qoipp::error::ok);
    w->out_size = r.size;
}

void run_pp_range_vec_decode(workload* w) {
    qoipp::desc desc;
    const auto r = qoipp::decode_range(w->c->encoded.begin(), w->c->encoded.end(), w->out.begin(), 0, &desc);
    w->ok = (r.ec == qoipp::error::ok);
    w->out_size = r.size;
    w->dec_desc = desc;
    w->has_dec_desc = true;
}

void run_pp_stream_ptr_encode(workload* w) {
    auto enc = qoipp::encode_begin(w->c->pp_desc, qoipp::buffer_sink{qoipp::byte_buffer{w->out.data(), w->out.size()}});
    const qoipp::error ec = enc.append(w->c->pixels.data(), w->c->pixels.size());
    const qoipp::result r = enc.end();
    w->ok = (ec == qoipp::error::ok && r.ec == qoipp::error::ok);
    w->out_size = r.size;
}

void run_pp_stream_ptr_decode(workload* w) {
    auto dec = qoipp::decode_begin(qoipp::buffer_sink{qoipp::byte_buffer{w->out.data(), w->out.size()}}, 0);
    const qoipp::error ec = dec.append(w->c->encoded.data(), w->c->encoded.size());
    const qoipp::result r = dec.end();
    w->ok = (ec == qoipp::error::ok && r.ec == qoipp::error::ok);
    w->out_size = r.size;
}

void run_pp_stream_iter_encode(workload* w) {
    auto enc = qoipp::encode_begin(w->c->pp_desc, qoipp::buffer_sink{qoipp::byte_buffer{w->out.data(), w->out.size()}});
    const std::vector<std::uint8_t>::iterator first = w->c->pixels.begin();
    const std::size_t n = w->c->pixels.size();
    std::size_t pos = 0;
    std::size_t call = 0;
    qoipp::error ec = qoipp::error::ok;
    while (pos < n && ec == qoipp::error::ok) {
        std::size_t len = w->plan.varying ? ((call % 16U) + 1U) : w->plan.fixed;
        if (len > n - pos) len = n - pos;
        const std::ptrdiff_t a = static_cast<std::ptrdiff_t>(pos);
        const std::ptrdiff_t b = static_cast<std::ptrdiff_t>(pos + len);
        ec = enc.append(first + a, first + b);
        pos += len;
        ++call;
    }
    const qoipp::result r = enc.end();
    w->ok = (ec == qoipp::error::ok && r.ec == qoipp::error::ok);
    w->out_size = r.size;
}

void run_pp_stream_iter_decode(workload* w) {
    auto dec = qoipp::decode_begin(qoipp::buffer_sink{qoipp::byte_buffer{w->out.data(), w->out.size()}}, 0);
    const std::vector<std::uint8_t>::iterator first = w->c->encoded.begin();
    const std::size_t n = w->c->encoded.size();
    std::size_t pos = 0;
    std::size_t call = 0;
    qoipp::error ec = qoipp::error::ok;
    while (pos < n && ec == qoipp::error::ok) {
        std::size_t len = w->plan.varying ? ((call % 16U) + 1U) : w->plan.fixed;
        if (len > n - pos) len = n - pos;
        const std::ptrdiff_t a = static_cast<std::ptrdiff_t>(pos);
        const std::ptrdiff_t b = static_cast<std::ptrdiff_t>(pos + len);
        ec = dec.append(first + a, first + b);
        pos += len;
        ++call;
    }
    const qoipp::result r = dec.end();
    w->ok = (ec == qoipp::error::ok && r.ec == qoipp::error::ok);
    w->out_size = r.size;
}

run_fn action_fn(action a) {
    switch (a) {
    case action::ref_qoi_encode: return &run_ref_qoi_encode;
    case action::ref_qoi_decode: return &run_ref_qoi_decode;
    case action::ref_default_encode: return &run_ref_default_encode;
    case action::ref_default_decode: return &run_ref_default_decode;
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
    return &run_ref_qoi_encode;
}

bool is_arena_action(action a) {
    return a == action::ref_qoi_encode || a == action::ref_qoi_decode;
}

std::vector<std::uint8_t> make_out(const built_case& c, direction dir) {
    const std::size_t cap = (dir == direction::encode)
        ? static_cast<std::size_t>(c.encode_bound)
        : static_cast<std::size_t>(c.pixel_bytes);
    return std::vector<std::uint8_t>(cap);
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
            w.act = (dir == direction::encode) ? action::pp_whole_encode : action::pp_whole_decode;
            break;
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
            w.act = (dir == direction::encode) ? action::pp_stream_ptr_encode : action::pp_stream_ptr_decode;
            break;
        case path_id::chunk1m:
        case path_id::chunk64k:
        case path_id::chunk4k:
        case path_id::chunk1to16:
            w.act = (dir == direction::encode) ? action::pp_stream_iter_encode : action::pp_stream_iter_decode;
            break;
        }
        w.out = make_out(c, dir);
        return w;
    }
    if (path.ref == ref_kind::qoi_core) {
        w.act = (dir == direction::encode) ? action::ref_qoi_encode : action::ref_qoi_decode;
    } else if (path.ref == ref_kind::qoipp_whole) {
        w.act = (dir == direction::encode) ? action::pp_whole_encode : action::pp_whole_decode;
        w.out = make_out(c, dir);
    } else if (path.ref == ref_kind::qoi_default) {
        w.act = (dir == direction::encode) ? action::ref_default_encode : action::ref_default_decode;
        w.out = make_out(c, dir);
    } else {
        fail("internal error: no reference workload for path " + std::string(path.id_str));
    }
    return w;
}

void verify_workload(workload& w) {
    w.has_dec_desc = false;
    if (w.act == action::ref_default_encode) {
        const int n = qoipp_bench::qoi_default_encode_copy(w.c->pixels.data(), &w.c->ref_desc, w.out.data(), w.out.size());
        w.ok = (n >= 0);
        w.out_size = (n >= 0) ? static_cast<std::uint64_t>(n) : 0ULL;
    } else if (w.act == action::ref_default_decode) {
        qoi_desc tmp;
        std::memset(&tmp, 0, sizeof(tmp));
        const int n = qoipp_bench::qoi_default_decode_copy(w.c->encoded.data(), static_cast<int>(w.c->encoded.size()), 0, &tmp, w.out.data(), w.out.size());
        w.ok = (n >= 0);
        w.out_size = (n >= 0) ? static_cast<std::uint64_t>(n) : 0ULL;
    } else {
        const run_fn fn = action_fn(w.act);
        fn(&w);
    }
    const std::string label = w.c->id + "/" + w.path->id_str + "/" + dir_str(w.dir);
    if (!w.ok) fail("verification failed (operation error): " + label);
    const std::size_t expected_size = (w.dir == direction::encode) ? w.c->encoded.size() : w.c->pixels.size();
    if (w.out_size != expected_size) fail("verification failed (size mismatch): " + label);
    const std::uint8_t* actual = is_arena_action(w.act) ? w.c->arena.data() : w.out.data();
    const std::vector<std::uint8_t>& expected = (w.dir == direction::encode) ? w.c->encoded : w.c->pixels;
    if (std::memcmp(actual, expected.data(), expected.size()) != 0) {
        fail("verification failed (output bytes mismatch): " + label);
    }
    if (w.has_dec_desc) {
        if (w.dec_desc.width != w.c->width || w.dec_desc.height != w.c->height ||
            w.dec_desc.channels != w.c->channels || w.dec_desc.colorspace != w.c->colorspace) {
            fail("verification failed (decoded descriptor mismatch): " + label);
        }
    }
}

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

std::string decide_status(const path_spec& path, const qoipp_bench::ratio_stats& rs) {
    if (!path.has_threshold) return "info";
    if (rs.ci_low >= path.threshold) return "pass";
    if (rs.ci_high < path.threshold) return "fail";
    return "retest";
}

round_row measure_variant(built_case& c, direction dir, const path_spec& path, const options& opts,
                          int round_index, int samples, int repeats, std::uint32_t dimension) {
    round_row row;
    row.round = round_index;
    row.samples = samples;
    row.repeats = repeats;
    row.image_size = dimension;
    const bool has_ref = (path.ref != ref_kind::none);
    row.has_ref = has_ref;
    workload test_w = make_workload(c, dir, path, false);
    workload ref_w;
    if (has_ref) ref_w = make_workload(c, dir, path, true);
    qoipp_bench::qoi_ref_set_arena(c.arena.data());
    const run_fn test_fn = action_fn(test_w.act);
    const run_fn ref_fn = has_ref ? action_fn(ref_w.act) : nullptr;
    verify_workload(test_w);
    if (has_ref) verify_workload(ref_w);
    for (int i = 0; i < opts.warmup; ++i) {
        if (has_ref) ref_fn(&ref_w);
        test_fn(&test_w);
    }
    if (!test_w.ok || (has_ref && !ref_w.ok)) {
        fail("operation failed during warmup: " + c.id + "/" + path.id_str + "/" + dir_str(dir));
    }
    if (path.id == path_id::whole_e2e) {
        qoipp_bench::alloc_counter_reset();
        test_fn(&test_w);
        row.alloc_measured = true;
        row.test_allocs_per_call = static_cast<double>(qoipp_bench::alloc_total_count());
        row.test_frees_per_call = static_cast<double>(qoipp_bench::alloc_free_count());
        qoipp_bench::qoi_default_reset_counts();
        ref_fn(&ref_w);
        row.ref_allocs_per_call = static_cast<double>(qoipp_bench::qoi_default_alloc_count());
        row.ref_frees_per_call = static_cast<double>(qoipp_bench::qoi_default_free_count());
        if (!test_w.ok || !ref_w.ok) {
            fail("operation failed during allocation check: " + c.id + "/" + path.id_str + "/" + dir_str(dir));
        }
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
        if ((s & 1) == 0) {
            if (has_ref) ref_t = time_once(ref_fn, &ref_w, repeats);
            test_t = time_once(test_fn, &test_w, repeats);
        } else {
            test_t = time_once(test_fn, &test_w, repeats);
            if (has_ref) ref_t = time_once(ref_fn, &ref_w, repeats);
        }
        if (!test_w.ok || (has_ref && !ref_w.ok)) {
            fail("operation failed during sampling: " + c.id + "/" + path.id_str + "/" + dir_str(dir));
        }
        test_times.push_back(test_t);
        if (has_ref) {
            ref_times.push_back(ref_t);
            ratios.push_back(ref_t / test_t);
        }
    }
    const double mib = 1024.0 * 1024.0;
    const std::uint64_t work_bytes = c.pixel_bytes;
    row.work_bytes = work_bytes;
    row.input_bytes = (dir == direction::encode) ? c.pixel_bytes : c.encoded_bytes;
    if (path.id == path_id::single) {
        row.calls = 1;
    } else if (path.id == path_id::chunk1m || path.id == path_id::chunk64k ||
               path.id == path_id::chunk4k || path.id == path_id::chunk1to16) {
        row.calls = chunk_calls(row.input_bytes, chunk_plan{path.fixed_chunk, path.varying_chunk});
    }
    const qoipp_bench::spread_stats test_spread = qoipp_bench::summarize(test_times);
    row.test_median_ms = test_spread.median * 1e-6;
    row.test_iqr_ms = test_spread.iqr * 1e-6;
    row.test_mad_rel = test_spread.mad_rel;
    row.test_min_ms = *std::min_element(test_times.begin(), test_times.end()) * 1e-6;
    row.test_max_ms = *std::max_element(test_times.begin(), test_times.end()) * 1e-6;
    {
        std::vector<double> tput;
        tput.reserve(test_times.size());
        for (std::size_t i = 0; i < test_times.size(); ++i) {
            tput.push_back((static_cast<double>(work_bytes) / (test_times[i] * 1e-9)) / mib);
        }
        row.test_tput_mib_s = qoipp_bench::summarize(tput).median;
    }
    if (has_ref) {
        const qoipp_bench::spread_stats ref_spread = qoipp_bench::summarize(ref_times);
        row.ref_median_ms = ref_spread.median * 1e-6;
        row.ref_iqr_ms = ref_spread.iqr * 1e-6;
        row.ref_mad_rel = ref_spread.mad_rel;
        row.ref_min_ms = *std::min_element(ref_times.begin(), ref_times.end()) * 1e-6;
        row.ref_max_ms = *std::max_element(ref_times.begin(), ref_times.end()) * 1e-6;
        std::vector<double> tput;
        tput.reserve(ref_times.size());
        for (std::size_t i = 0; i < ref_times.size(); ++i) {
            tput.push_back((static_cast<double>(work_bytes) / (ref_times[i] * 1e-9)) / mib);
        }
        row.ref_tput_mib_s = qoipp_bench::summarize(tput).median;
        const std::string seed_label = c.id + "/" + path.id_str + "/" + dir_str(dir) + "/r" + std::to_string(round_index);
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

#endif // QOIPP_BENCH_HAVE_QOIPP

// ---------------------------------------------------------------------------
// Report and JSON formatting
// ---------------------------------------------------------------------------

std::string fmt_fixed(double v, int prec) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(prec) << v;
    return ss.str();
}

std::string fmt_json_number(double v) {
    std::ostringstream ss;
    ss << std::setprecision(12) << v;
    return ss.str();
}

std::string json_escape(const std::string& s) {
    std::ostringstream out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        switch (c) {
        case '\"': out << "\\\""; break;
        case '\\': out << "\\\\"; break;
        case '\b': out << "\\b"; break;
        case '\f': out << "\\f"; break;
        case '\n': out << "\\n"; break;
        case '\r': out << "\\r"; break;
        case '\t': out << "\\t"; break;
        default:
            if (c < 0x20) {
                out << "\\u" << std::hex << std::setw(4) << std::setfill('0') << static_cast<int>(c) << std::dec << std::setfill(' ');
            } else {
                out << static_cast<char>(c);
            }
            break;
        }
    }
    return out.str();
}

const char* ref_kind_name(ref_kind kind) {
    switch (kind) {
    case ref_kind::qoi_core: return "qoi_core_preallocated";
    case ref_kind::qoipp_whole: return "qoipp_whole_pointer";
    case ref_kind::none: return "none";
    case ref_kind::qoi_default: return "qoi_core_default_alloc";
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

std::vector<const result_record*> sorted_records(const std::vector<result_record>& records) {
    std::vector<const result_record*> out;
    out.reserve(records.size());
    const std::vector<path_spec>& paths = path_list();
    std::map<std::string, int> path_order;
    for (std::size_t i = 0; i < paths.size(); ++i) path_order[paths[i].id_str] = static_cast<int>(i);
    std::map<std::string, int> case_order;
    int case_idx = 0;
    for (const result_record& r : records) {
        if (case_order.find(r.case_id) == case_order.end()) case_order[r.case_id] = case_idx++;
    }
    for (const result_record& r : records) out.push_back(&r);
    std::sort(out.begin(), out.end(), [&](const result_record* a, const result_record* b) {
        if (a->dir != b->dir) return a->dir == direction::encode;
        const int pa = path_order[a->path->id_str];
        const int pb = path_order[b->path->id_str];
        if (pa != pb) return pa < pb;
        return case_order[a->case_id] < case_order[b->case_id];
    });
    return out;
}

std::string build_report(const options& opts, const meta_info& meta, const std::vector<case_meta>& cases,
                         const std::vector<result_record>& records) {
    std::ostringstream out;
    out << "qoipp performance benchmark report\n";
    out << "====================================\n\n";
    out << "Generated (UTC): " << meta.generated_utc << "\n";
    out << "Host: " << meta.hostname << "\n";
    out << "OS: " << meta.os_sysname << " " << meta.os_release << " (" << meta.os_machine << ")\n";
    out << "CPU: " << meta.cpu_model << "\n";
    out << "Allowed CPUs: " << meta.allowed_cpus << "; pinned CPU: " << meta.pinned_cpu << "\n";
    out << "CPU governor: " << meta.governor << "; frequency before: " << meta.freq_before_khz
        << " kHz; after: " << meta.freq_after_khz << " kHz\n";
    out << "Online CPUs: " << meta.online_cpus << "; loadavg before: " << meta.loadavg_before
        << "; after: " << meta.loadavg_after << "\n";
    out << "Compiler: " << meta.compiler << "\n";
    out << "Build flags: " << meta.build_flags << "\n";
    out << "Optimization enabled: " << (meta.optimize_enabled ? "yes" : "no") << "\n";
    out << "qoipp header available: " << (meta.qoipp_header_present ? "yes" : "no") << "\n";
    out << "Reference baseline: third_party/qoi.h with QOI_NO_STDIO and QOI_MALLOC/QOI_FREE\n";
    out << "  routed to a preallocated caller arena (core comparison; no heap allocation).\n";
    out << "Tested qoipp: caller-owned output buffers; streaming output via qoipp::buffer_sink.\n\n";
    out << "Configuration:\n";
    out << "  samples=" << opts.samples << " repeats=" << opts.repeats << " warmup=" << opts.warmup
        << " prewarm_ms=" << opts.prewarm_ms << " bootstrap=" << opts.bootstrap << " seed=" << opts.seed
        << " (0x" << std::hex << opts.seed << std::dec << ")\n";
    out << "  image_size=" << opts.size << "x" << opts.size << " per case\n";
    out << "  retest=" << (opts.retest ? "on" : "off") << " rounds=" << opts.retest_rounds
        << " scale=" << opts.retest_scale << " samples_mult=" << opts.retest_sample_mult
        << " repeats_mult=" << opts.retest_repeat_mult << " max_dim=" << opts.max_retest_dim << "\n";
    out << "  directions=" << opts.directions;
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
    out << "\n\n";
    out << "Statistics and verdicts:\n";
    out << "  Paired samples: each sample measures the reference and tested variant back-to-back;\n";
    out << "  the execution order alternates (ref/test on even samples, test/ref on odd samples).\n";
    out << "  R = tested throughput / reference throughput = t_ref / t_test (same work per variant).\n";
    out << "  Per-item R uses the median of paired ratios; its 95% CI is the percentile bootstrap\n";
    out << "  (" << opts.bootstrap << " resamples of the paired ratios, deterministic seed per item).\n";
    out << "  Throughput = pixel bytes / time in MiB/s. Spread: IQR (ms or ratio) and MAD/median.\n";
    out << "  pass: CI lower bound >= threshold; fail: CI upper bound < threshold;\n";
    out << "  retest: CI crosses threshold (never reported as pass); info: no threshold set.\n\n";
    out << "Input cases:\n";
    out << std::left << std::setw(16) << "id" << " " << std::setw(12) << "size" << " "
        << std::setw(4) << "ch" << " " << std::right << std::setw(12) << "pixel bytes" << " "
        << std::setw(14) << "encoded bytes" << " " << std::setw(11) << "ratio" << "  description\n";
    for (const case_meta& c : cases) {
        std::ostringstream sz;
        sz << c.width << "x" << c.height;
        std::ostringstream ratio;
        ratio << std::fixed << std::setprecision(2) << (static_cast<double>(c.pixel_bytes) / static_cast<double>(c.encoded_bytes));
        out << std::left << std::setw(16) << c.id << " " << std::setw(12) << sz.str() << " "
            << std::setw(4) << static_cast<int>(c.channels) << " " << std::right << std::setw(12) << c.pixel_bytes
            << " " << std::setw(14) << c.encoded_bytes << " " << std::setw(11) << ratio.str()
            << "  " << c.description << "\n";
    }
    out << "\n";
    const std::vector<const result_record*> ordered = sorted_records(records);
    for (int pass = 0; pass < 2; ++pass) {
        const direction d = (pass == 0) ? direction::encode : direction::decode;
        out << "Results: " << dir_str(d) << "\n";
        out << std::left << std::setw(16) << "case" << " " << std::setw(34) << "path" << " "
            << std::right << std::setw(9) << "calls" << " " << std::setw(11) << "ref med ms" << " "
            << std::setw(11) << "test med ms" << " " << std::setw(11) << "ref MiB/s" << " "
            << std::setw(11) << "test MiB/s" << " " << std::setw(9) << "R med" << " "
            << std::setw(21) << "R 95% CI" << " " << std::setw(6) << "thr" << " " << "verdict\n";
        for (const result_record* rp : ordered) {
            const result_record& r = *rp;
            if (r.dir != d) continue;
            const round_row& row = r.rounds.back();
            std::string calls_s = (r.path->id == path_id::single || r.path->id == path_id::chunk1m ||
                                   r.path->id == path_id::chunk64k || r.path->id == path_id::chunk4k ||
                                   r.path->id == path_id::chunk1to16) ? std::to_string(r.calls) : "-";
            std::string ref_ms_s = row.has_ref ? fmt_fixed(row.ref_median_ms, 3) : "-";
            std::string ref_tput_s = row.has_ref ? fmt_fixed(row.ref_tput_mib_s, 1) : "-";
            std::string rmed_s = row.has_ref ? fmt_fixed(row.ratio_median, 4) : "-";
            std::string ci_s = row.has_ref ? ("[" + fmt_fixed(row.ci_low, 4) + ", " + fmt_fixed(row.ci_high, 4) + "]") : "-";
            std::string thr_s = r.has_threshold ? fmt_fixed(r.threshold, 2) : "none";
            out << std::left << std::setw(16) << r.case_id << " " << std::setw(34) << r.path->label << " "
                << std::right << std::setw(9) << calls_s << " " << std::setw(11) << ref_ms_s << " "
                << std::setw(11) << fmt_fixed(row.test_median_ms, 3) << " " << std::setw(11) << ref_tput_s << " "
                << std::setw(11) << fmt_fixed(row.test_tput_mib_s, 1) << " " << std::setw(9) << rmed_s << " "
                << std::setw(21) << ci_s << " " << std::setw(6) << thr_s << " " << status_upper(r.final_status);
            if (!r.final_note.empty()) out << " (" << r.final_note << ")";
            out << "\n";
        }
        out << "\n";
        out << "Dispersion: " << dir_str(d) << "\n";
        out << std::left << std::setw(16) << "case" << " " << std::setw(34) << "path" << " "
            << std::right << std::setw(11) << "ref IQR ms" << " " << std::setw(10) << "ref MAD%" << " "
            << std::setw(11) << "test IQR ms" << " " << std::setw(10) << "test MAD%" << " "
            << std::setw(10) << "R IQR" << " " << std::setw(10) << "R MAD%" << "\n";
        for (const result_record* rp : ordered) {
            const result_record& r = *rp;
            if (r.dir != d) continue;
            const round_row& row = r.rounds.back();
            const std::string ref_iqr_s = row.has_ref ? fmt_fixed(row.ref_iqr_ms, 3) : "-";
            const std::string ref_mad_s = row.has_ref ? fmt_fixed(row.ref_mad_rel * 100.0, 2) : "-";
            const std::string r_iqr_s = row.has_ref ? fmt_fixed(row.ratio_iqr, 4) : "-";
            const std::string r_mad_s = row.has_ref ? fmt_fixed(row.ratio_mad_rel * 100.0, 2) : "-";
            out << std::left << std::setw(16) << r.case_id << " " << std::setw(34) << r.path->label << " "
                << std::right << std::setw(11) << ref_iqr_s << " " << std::setw(10) << ref_mad_s << " "
                << std::setw(11) << fmt_fixed(row.test_iqr_ms, 3) << " "
                << std::setw(10) << fmt_fixed(row.test_mad_rel * 100.0, 2) << " "
                << std::setw(10) << r_iqr_s << " " << std::setw(10) << r_mad_s << "\n";
        }
        out << "\n";
    }
    bool any_e2e = false;
    for (const result_record& r : records) if (r.path->id == path_id::whole_e2e) any_e2e = true;
    if (any_e2e) {
        out << "End-to-end allocation counts (per operation, measured after warmup):\n";
        out << std::left << std::setw(16) << "case" << " " << std::setw(9) << "direction" << " "
            << std::right << std::setw(12) << "ref allocs" << " " << std::setw(11) << "ref frees" << " "
            << std::setw(13) << "test allocs" << " " << std::setw(12) << "test frees" << "\n";
        for (const result_record& r : records) {
            if (r.path->id != path_id::whole_e2e) continue;
            const round_row& row = r.rounds.back();
            out << std::left << std::setw(16) << r.case_id << " " << std::setw(9) << dir_str(r.dir) << " "
                << std::right << std::setw(12) << fmt_fixed(row.ref_allocs_per_call, 2) << " "
                << std::setw(11) << fmt_fixed(row.ref_frees_per_call, 2) << " "
                << std::setw(13) << fmt_fixed(row.test_allocs_per_call, 2) << " "
                << std::setw(12) << fmt_fixed(row.test_frees_per_call, 2) << "\n";
        }
        out << "\n";
    }
    bool any_retested = false;
    for (const result_record& r : records) if (r.rounds.size() > 1) any_retested = true;
    if (any_retested) {
        out << "Retest history (increased samples, repeats and image size):\n";
        out << std::left << std::setw(16) << "case" << " " << std::setw(9) << "direction" << " "
            << std::setw(12) << "path" << " " << std::right << std::setw(5) << "round" << " "
            << std::setw(7) << "samples" << " " << std::setw(7) << "repeat" << " "
            << std::setw(6) << "size" << " " << std::setw(11) << "ref ms" << " "
            << std::setw(11) << "test ms" << " " << std::setw(9) << "R med" << " "
            << std::setw(21) << "R 95% CI" << " " << "status\n";
        for (const result_record& r : records) {
            if (r.rounds.size() <= 1) continue;
            for (const round_row& row : r.rounds) {
                const std::string ref_s = row.has_ref ? fmt_fixed(row.ref_median_ms, 3) : "-";
                const std::string r_s = row.has_ref ? fmt_fixed(row.ratio_median, 4) : "-";
                const std::string ci_s = row.has_ref ? ("[" + fmt_fixed(row.ci_low, 4) + ", " + fmt_fixed(row.ci_high, 4) + "]") : "-";
                out << std::left << std::setw(16) << r.case_id << " " << std::setw(9) << dir_str(r.dir) << " "
                    << std::setw(12) << r.path->id_str << " " << std::right << std::setw(5) << row.round << " "
                    << std::setw(7) << row.samples << " " << std::setw(7) << row.repeats << " "
                    << std::setw(6) << row.image_size << " " << std::setw(11) << ref_s << " "
                    << std::setw(11) << fmt_fixed(row.test_median_ms, 3) << " " << std::setw(9) << r_s << " "
                    << std::setw(21) << ci_s << " " << status_upper(row.status) << "\n";
            }
        }
        out << "\n";
    }
    out << "Notes:\n";
    out << "  - range acceptance path uses a raw byte pointer iterator pair (const uint8_t* input,\n";
    out << "    uint8_t* output) with qoipp::encode_range/decode_range, as permitted by design 5.3;\n";
    out << "    its reference is qoipp whole-image pointer (R = range / whole).\n";
    out << "  - range_vec keeps the std::vector<uint8_t>::iterator form as a no-threshold diagnostic;\n";
    out << "    its reference is also qoipp whole-image pointer and it records generic iterator overhead.\n";
    out << "  - other threshold paths compare qoipp against the original qoi.h core.\n";
    out << "  - single streaming append uses the pointer+length append overload.\n";
    out << "  - chunked streaming paths use append(first, last) with std::vector<uint8_t>::iterator;\n";
    out << "    the 1-16 B path cycles chunk sizes 1..16 bytes and records append call counts.\n";
    out << "  - 1-16 B streaming has no threshold (analysis only).\n";
    out << "  - whole_e2e is supplementary (design 5.3 end-to-end): reference uses the original\n";
    out << "    default malloc/free per call; tested uses a reused caller buffer; no threshold.\n";
    out << "    Allocation counts inspect operator new/delete and (on GNU/Linux) wrapped\n";
    out << "    malloc/calloc/realloc/free.\n";
    out << "  - encode output and decode pixels are verified byte-for-byte against the reference\n";
    out << "    before timing every path/case.\n";
    out << "  - a global prewarm loop runs on the first case before the first timed item.\n";
    return out.str();
}

std::string build_json(const options& opts, const meta_info& meta, const std::vector<case_meta>& cases,
                       const std::vector<result_record>& records) {
    std::ostringstream j;
    j << "{\n";
    j << "  \"schema\": \"qoipp-bench-result-v1\",\n";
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
    j << "    \"loadavg_before\": \"" << json_escape(meta.loadavg_before) << "\",\n";
    j << "    \"loadavg_after\": \"" << json_escape(meta.loadavg_after) << "\",\n";
    j << "    \"online_cpus\": \"" << json_escape(meta.online_cpus) << "\",\n";
    j << "    \"compiler\": \"" << json_escape(meta.compiler) << "\",\n";
    j << "    \"build_flags\": \"" << json_escape(meta.build_flags) << "\",\n";
    j << "    \"optimization_enabled\": " << (meta.optimize_enabled ? "true" : "false") << ",\n";
    j << "    \"qoipp_header_available\": " << (meta.qoipp_header_present ? "true" : "false") << ",\n";
    j << "    \"reference_baseline\": \"third_party/qoi.h with QOI_NO_STDIO and QOI_MALLOC/QOI_FREE routed to preallocated arena\",\n";
    j << "    \"tested_qoipp\": \"caller-owned buffers, qoipp::buffer_sink for streaming\"\n";
    j << "  },\n";
    j << "  \"config\": {\n";
    j << "    \"samples\": " << opts.samples << ",\n";
    j << "    \"repeats\": " << opts.repeats << ",\n";
    j << "    \"warmup\": " << opts.warmup << ",\n";
    j << "    \"prewarm_ms\": " << opts.prewarm_ms << ",\n";
    j << "    \"bootstrap_resamples\": " << opts.bootstrap << ",\n";
    j << "    \"bootstrap_seed\": \"0x" << std::hex << opts.seed << std::dec << "\",\n";
    j << "    \"image_size\": " << opts.size << ",\n";
    j << "    \"retest\": " << (opts.retest ? "true" : "false") << ",\n";
    j << "    \"retest_rounds\": " << opts.retest_rounds << ",\n";
    j << "    \"retest_scale\": " << fmt_json_number(opts.retest_scale) << ",\n";
    j << "    \"retest_samples_mult\": " << opts.retest_sample_mult << ",\n";
    j << "    \"retest_repeats_mult\": " << opts.retest_repeat_mult << ",\n";
    j << "    \"max_retest_dim\": " << opts.max_retest_dim << ",\n";
    j << "    \"directions\": \"" << json_escape(opts.directions) << "\"\n";
    j << "  },\n";
    j << "  \"statistics\": {\n";
    j << "    \"design\": \"paired samples; alternating reference/test order\",\n";
    j << "    \"ratio\": \"R = tested_throughput / reference_throughput = t_ref / t_test\",\n";
    j << "    \"estimator\": \"median of paired ratios\",\n";
    j << "    \"confidence_interval\": \"percentile bootstrap of the median (95%, 2.5%/97.5% quantiles)\",\n";
    j << "    \"throughput\": \"pixel bytes / time, MiB/s\",\n";
    j << "    \"verdict_rule\": \"pass if ci_low >= threshold; fail if ci_high < threshold; retest otherwise; info if no threshold\",\n";
    j << "    \"range_acceptance\": \"raw byte pointer iterator pair (const uint8_t*, uint8_t*) via encode_range/decode_range; design 5.3 permits this form\",\n";
    j << "    \"range_vec\": \"diagnostic no-threshold path using std::vector<uint8_t>::iterator; reference qoipp whole-image pointer\"\n";
    j << "  },\n";
    j << "  \"cases\": [\n";
    for (std::size_t i = 0; i < cases.size(); ++i) {
        const case_meta& c = cases[i];
        j << "    {\"id\": \"" << json_escape(c.id) << "\", \"description\": \"" << json_escape(c.description) << "\", ";
        j << "\"width\": " << c.width << ", \"height\": " << c.height << ", \"channels\": " << static_cast<int>(c.channels);
        j << ", \"pixel_bytes\": " << c.pixel_bytes << ", \"encoded_bytes\": " << c.encoded_bytes;
        j << ", \"encode_bound\": " << c.encode_bound << "}" << (i + 1 < cases.size() ? "," : "") << "\n";
    }
    j << "  ],\n";
    const std::vector<const result_record*> ordered = sorted_records(records);
    j << "  \"results\": [\n";
    for (std::size_t i = 0; i < ordered.size(); ++i) {
        const result_record& r = *ordered[i];
        j << "    {\n";
        j << "      \"case\": \"" << json_escape(r.case_id) << "\",\n";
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
            j << "          \"image_size\": " << row.image_size << ",\n";
            j << "          \"chunk_bytes\": " << (r.path->fixed_chunk > 0 ? static_cast<unsigned long long>(r.path->fixed_chunk) : 0ULL) << ",\n";
            j << "          \"calls\": " << row.calls << ",\n";
            j << "          \"input_bytes\": " << row.input_bytes << ",\n";
            j << "          \"work_bytes\": " << row.work_bytes << ",\n";
            j << "          \"alloc_measured\": " << (row.alloc_measured ? "true" : "false") << ",\n";
            j << "          \"ref_allocs_per_call\": " << fmt_json_number(row.ref_allocs_per_call) << ",\n";
            j << "          \"ref_frees_per_call\": " << fmt_json_number(row.ref_frees_per_call) << ",\n";
            j << "          \"test_allocs_per_call\": " << fmt_json_number(row.test_allocs_per_call) << ",\n";
            j << "          \"test_frees_per_call\": " << fmt_json_number(row.test_frees_per_call) << ",\n";
            j << "          \"has_ref\": " << (row.has_ref ? "true" : "false") << ",\n";
            j << "          \"ref_median_ms\": " << fmt_json_number(row.ref_median_ms) << ",\n";
            j << "          \"ref_iqr_ms\": " << fmt_json_number(row.ref_iqr_ms) << ",\n";
            j << "          \"ref_mad_rel\": " << fmt_json_number(row.ref_mad_rel) << ",\n";
            j << "          \"ref_min_ms\": " << fmt_json_number(row.ref_min_ms) << ",\n";
            j << "          \"ref_max_ms\": " << fmt_json_number(row.ref_max_ms) << ",\n";
            j << "          \"ref_throughput_mib_s\": " << fmt_json_number(row.ref_tput_mib_s) << ",\n";
            j << "          \"test_median_ms\": " << fmt_json_number(row.test_median_ms) << ",\n";
            j << "          \"test_iqr_ms\": " << fmt_json_number(row.test_iqr_ms) << ",\n";
            j << "          \"test_mad_rel\": " << fmt_json_number(row.test_mad_rel) << ",\n";
            j << "          \"test_min_ms\": " << fmt_json_number(row.test_min_ms) << ",\n";
            j << "          \"test_max_ms\": " << fmt_json_number(row.test_max_ms) << ",\n";
            j << "          \"test_throughput_mib_s\": " << fmt_json_number(row.test_tput_mib_s) << ",\n";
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

bool row_selected(const std::string& case_id, direction dir, const path_spec& path, const options& opts) {
    if (!opts.cases.empty()) {
        if (std::find(opts.cases.begin(), opts.cases.end(), case_id) == opts.cases.end()) return false;
    }
    if (!opts.paths.empty()) {
        if (std::find(opts.paths.begin(), opts.paths.end(), std::string(path.id_str)) == opts.paths.end()) return false;
    }
    if (opts.directions != "both" && opts.directions != dir_str(dir)) return false;
    if (!opts.filters.empty()) {
        const std::string label = lower_copy(case_id + "/" + path.id_str + "/" + path.label + "/" + dir_str(dir));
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

void print_progress(const result_record& rec, const round_row& row) {
    std::cerr << "[" << dir_str(rec.dir) << "] " << rec.case_id << " " << rec.path->id_str
              << " round=" << row.round << " samples=" << row.samples << " repeats=" << row.repeats
              << " size=" << row.image_size << " ";
    if (row.has_ref) {
        std::cerr << "R=" << fmt_fixed(row.ratio_median, 4) << " CI=[" << fmt_fixed(row.ci_low, 4)
                  << ", " << fmt_fixed(row.ci_high, 4) << "] status=" << row.status;
    } else {
        std::cerr << "test=" << fmt_fixed(row.test_median_ms, 3) << " ms status=" << row.status;
    }
    std::cerr << "\n";
}

} // namespace

int main(int argc, char** argv) {
    options opts;
    parse_options(argc, argv, opts);
    const std::vector<qoipp_bench::image_spec> all_specs = qoipp_bench::image_specs();
    if (opts.list) {
        std::cout << "Cases:\n";
        for (const qoipp_bench::image_spec& s : all_specs) {
            std::cout << "  " << s.id << " (" << static_cast<int>(s.channels) << "ch) - " << s.description << "\n";
        }
        std::cout << "Paths:\n";
        for (const path_spec& p : path_list()) {
            std::cout << "  " << p.id_str << " - " << p.label << "; ref=" << ref_kind_name(p.ref)
                      << "; threshold=" << (p.has_threshold ? fmt_fixed(p.threshold, 2) : std::string("none")) << "\n";
        }
        return 0;
    }
    std::map<std::string, qoipp_bench::image_spec> spec_by_id;
    for (const qoipp_bench::image_spec& s : all_specs) spec_by_id[s.id] = s;
    for (const std::string& id : opts.cases) {
        if (spec_by_id.find(id) == spec_by_id.end()) fail("unknown case id: " + id);
    }
    for (const std::string& id : opts.paths) {
        bool found = false;
        for (const path_spec& p : path_list()) if (id == p.id_str) found = true;
        if (!found) fail("unknown path id: " + id);
    }
    std::string pin_error;
    std::string chosen_text;
    const std::string allowed_cpus_before = read_proc_status_field("Cpus_allowed_list:");
    const int pinned_cpu = pin_to_cpu(opts.cpu, chosen_text, pin_error);
    if (pinned_cpu < 0) {
        if (pin_error == "CPU pinning is only implemented on Linux") {
            std::cerr << "qoipp_bench: warning: " << pin_error << "\n";
        } else {
            fail(pin_error);
        }
    }
    meta_info meta = collect_meta(pinned_cpu);
    if (!allowed_cpus_before.empty()) meta.allowed_cpus = allowed_cpus_before;
    if (!meta.optimize_enabled) {
        std::cerr << "qoipp_bench: warning: compiler optimization is disabled (__OPTIMIZE__ not defined); results are not meaningful\n";
    }
#if !QOIPP_BENCH_HAVE_QOIPP
    (void)chosen_text;
    std::cerr << "qoipp_bench: include/qoipp.hpp is not available; cannot run qoipp paths.\n";
    return 1;
#else
    (void)chosen_text;
    std::vector<case_meta> case_metas;
    std::vector<result_record> records;
    bool prewarmed = false;
    // Base run.
    for (const qoipp_bench::image_spec& spec : all_specs) {
        if (!opts.cases.empty() && std::find(opts.cases.begin(), opts.cases.end(), spec.id) == opts.cases.end()) continue;
        built_case c = build_case(spec, opts.size);
        case_metas.push_back(make_case_meta(c));
        if (!prewarmed && opts.prewarm_ms > 0) {
            qoipp_bench::qoi_ref_set_arena(c.arena.data());
            const double warm_start = now_ns();
            const double warm_target = static_cast<double>(opts.prewarm_ms) * 1e6;
            int warm_len = 0;
            qoi_desc warm_desc;
            do {
                void* ep = qoi_encode(c.pixels.data(), &c.ref_desc, &warm_len);
                void* dp = qoi_decode(c.encoded.data(), static_cast<int>(c.encoded.size()), &warm_desc, 0);
                if (ep == nullptr || dp == nullptr) fail("prewarm encode/decode failed");
            } while (now_ns() - warm_start < warm_target);
            prewarmed = true;
        }
        std::cerr << "[case] " << c.id << " " << c.width << "x" << c.height << " ch=" << static_cast<int>(c.channels)
                  << " pixels=" << c.pixel_bytes << " encoded=" << c.encoded_bytes << "\n";
        for (int dpass = 0; dpass < 2; ++dpass) {
            const direction dir = (dpass == 0) ? direction::encode : direction::decode;
            for (const path_spec& path : path_list()) {
                if (!row_selected(c.id, dir, path, opts)) continue;
                round_row row = measure_variant(c, dir, path, opts, 0, opts.samples, opts.repeats, opts.size);
                result_record rec;
                rec.case_id = c.id;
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
    if (records.empty()) fail("no benchmark rows selected (check --cases/--paths/--directions/--filter)");
    // Retest items whose CI crosses the threshold, and confirm initial failures once.
    if (opts.retest) {
        for (int r = 1; r <= opts.retest_rounds; ++r) {
            std::vector<result_record*> targets;
            for (result_record& rec : records) {
                if (!rec.has_threshold) continue;
                const std::string& initial = rec.rounds[0].status;
                const std::string& last = rec.rounds.back().status;
                if (initial == "retest" && last == "retest") {
                    targets.push_back(&rec);
                } else if (initial == "fail" && r == 1) {
                    targets.push_back(&rec);
                }
            }
            if (targets.empty()) break;
            const std::uint32_t dim = retest_dimension(opts, r);
            const int samples_r = scaled_count(opts.samples, opts.retest_sample_mult, r);
            const int repeats_r = scaled_count(opts.repeats, opts.retest_repeat_mult, r);
            std::map<std::string, built_case> scaled_cases;
            for (result_record* rec : targets) {
                if (scaled_cases.find(rec->case_id) == scaled_cases.end()) {
                    built_case c = build_case(spec_by_id[rec->case_id], dim);
                    scaled_cases.insert(std::make_pair(rec->case_id, std::move(c)));
                }
            }
            for (result_record* rec : targets) {
                built_case& c = scaled_cases.find(rec->case_id)->second;
                round_row row = measure_variant(c, rec->dir, *rec->path, opts, r, samples_r, repeats_r, dim);
                rec->calls = row.calls;
                rec->rounds.push_back(row);
                print_progress(*rec, row);
            }
        }
    }
    // Resolve final verdicts.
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
#endif
}
