// memcpy reference throughput for the QOI Next benchmark harness.
// C++14, -O2 -DNDEBUG. Pins the thread to one CPU, preallocates matched input/output
// buffers, warms up, and records 25 timed memcpy samples (wall clock + TSC + optional
// perf_event_open cycles/instructions). Every timed copy is verified after timing.
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include <sched.h>
#include <sys/syscall.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <linux/perf_event.h>
#include <x86intrin.h>

struct options {
    int cpu = 0;
    int samples = 25;
    int warmup = 3;
    std::string json_path;
};

static void fail(const std::string& msg) {
    std::fprintf(stderr, "bw_memcpy: %s\n", msg.c_str());
    std::exit(1);
}

static double now_mono_raw_ns() {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) fail("clock_gettime failed");
    return static_cast<double>(ts.tv_sec) * 1e9 + static_cast<double>(ts.tv_nsec);
}

static inline uint64_t rdtscp_now() {
    unsigned aux = 0;
    _mm_lfence();
    const uint64_t t = __rdtscp(&aux);
    return t;
}

static double median_sorted(const std::vector<double>& v) {
    const std::size_t n = v.size();
    if (n % 2 == 1) return v[n / 2];
    return 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

static double percentile_sorted(const std::vector<double>& v, double p) {
    if (v.empty()) return 0.0;
    double idx = p * static_cast<double>(v.size() - 1);
    std::size_t lo = static_cast<std::size_t>(idx);
    std::size_t hi = lo + 1 < v.size() ? lo + 1 : lo;
    const double frac = idx - static_cast<double>(lo);
    return v[lo] * (1.0 - frac) + v[hi] * frac;
}

static std::string json_escape(const std::string& s) {
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (c == '"' || c == '\\') out += '\\';
        if (c == '\n') { out += "\\n"; continue; }
        out += c;
    }
    return out;
}

static std::string utc_now() {
    const std::time_t t = std::time(nullptr);
    std::tm tm;
    gmtime_r(&t, &tm);
    char buf[40];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
    return std::string(buf);
}

struct perf_pair {
    int fd_cycles = -1;
    int fd_instructions = -1;

    void open_one(int& fd, uint64_t config) {
        struct perf_event_attr pe;
        std::memset(&pe, 0, sizeof pe);
        pe.type = PERF_TYPE_HARDWARE;
        pe.size = sizeof pe;
        pe.config = config;
        pe.disabled = 1;
        pe.exclude_kernel = 1;
        pe.exclude_hv = 1;
        const int r = static_cast<int>(syscall(__NR_perf_event_open, &pe, 0, -1, -1, 0));
        if (r < 0) fd = -1; else fd = r;
    }
    void open() { open_one(fd_cycles, PERF_COUNT_HW_CPU_CYCLES); open_one(fd_instructions, PERF_COUNT_HW_INSTRUCTIONS); }
    void close_all() { if (fd_cycles >= 0) ::close(fd_cycles); if (fd_instructions >= 0) ::close(fd_instructions); fd_cycles = fd_instructions = -1; }
    void start() {
        if (fd_cycles >= 0) { ioctl(fd_cycles, PERF_EVENT_IOC_RESET, 0); ioctl(fd_cycles, PERF_EVENT_IOC_ENABLE, 0); }
        if (fd_instructions >= 0) { ioctl(fd_instructions, PERF_EVENT_IOC_RESET, 0); ioctl(fd_instructions, PERF_EVENT_IOC_ENABLE, 0); }
    }
    void stop(long long& cycles, long long& instructions) {
        cycles = -1; instructions = -1;
        if (fd_cycles >= 0) { ioctl(fd_cycles, PERF_EVENT_IOC_DISABLE, 0); long long v = -1; if (read(fd_cycles, &v, sizeof v) == sizeof v) cycles = v; }
        if (fd_instructions >= 0) { ioctl(fd_instructions, PERF_EVENT_IOC_DISABLE, 0); long long v = -1; if (read(fd_instructions, &v, sizeof v) == sizeof v) instructions = v; }
    }
};

struct size_case {
    const char* name;
    std::size_t bytes;
};

static const size_case kSizes[] = {
    {"y_planar_1bpp", static_cast<std::size_t>(1024) * 1024},
    {"nv12_i420_1p5bpp", static_cast<std::size_t>(1024) * 1024 * 3 / 2},
    {"yuva420_2bpp", static_cast<std::size_t>(1024) * 1024 * 2},
    {"rgb24_3bpp", static_cast<std::size_t>(1024) * 1024 * 3},
    {"rgba32_4bpp", static_cast<std::size_t>(1024) * 1024 * 4},
};

struct result_row {
    std::string name;
    std::size_t bytes = 0;
    double median_ns = 0, p5_ns = 0, p95_ns = 0, min_ns = 0, max_ns = 0;
    double median_tsc = 0;
    double median_cycles = 0, median_instr = 0;
    bool verified = false;
    std::vector<double> samples_ns;
    std::vector<double> samples_tsc;
    std::vector<double> samples_cycles;
    std::vector<double> samples_instr;
};

static std::string cpu_model() {
    std::FILE* f = std::fopen("/proc/cpuinfo", "r");
    if (!f) return "unknown";
    char line[512];
    std::string out = "unknown";
    while (std::fgets(line, sizeof line, f)) {
        if (std::strncmp(line, "model name", 10) == 0) {
            const char* colon = std::strchr(line, ':');
            if (colon) { out = colon + 2; while (!out.empty() && (out.back() == '\n' || out.back() == ' ')) out.pop_back(); }
            break;
        }
    }
    std::fclose(f);
    return out;
}

static std::string compiler_string() {
#if defined(__clang__)
    return std::string("clang ") + __clang_version__;
#elif defined(__GNUC__)
    return std::string("g++ ") + __VERSION__;
#else
    return "unknown";
#endif
}

int main(int argc, char** argv) {
    options opts;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto need = [&]() -> std::string { if (i + 1 >= argc) fail("missing value for " + a); return argv[++i]; };
        if (a == "--cpu") opts.cpu = std::atoi(need().c_str());
        else if (a == "--samples") opts.samples = std::atoi(need().c_str());
        else if (a == "--warmup") opts.warmup = std::atoi(need().c_str());
        else if (a == "--json") opts.json_path = need();
        else if (a == "--help") { std::printf("Usage: bw_memcpy [--cpu N] [--samples N] [--warmup N] [--json FILE]\n"); return 0; }
        else fail("unknown argument " + a);
    }

    cpu_set_t allowed; CPU_ZERO(&allowed);
    if (sched_getaffinity(0, sizeof allowed, &allowed) != 0) fail("sched_getaffinity failed");
    int chosen = opts.cpu;
    if (chosen < 0) { chosen = -1; for (int c = 0; c < CPU_SETSIZE; ++c) if (CPU_ISSET(c, &allowed)) { chosen = c; break; } }
    if (chosen < 0 || !CPU_ISSET(chosen, &allowed)) fail("requested CPU not in affinity mask");
    cpu_set_t one; CPU_ZERO(&one); CPU_SET(chosen, &one);
    if (sched_setaffinity(0, sizeof one, &one) != 0) fail("sched_setaffinity failed");

    // Calibrate TSC against CLOCK_MONOTONIC_RAW over ~200 ms.
    double tsc_ghz = 0.0;
    {
        const double w0 = now_mono_raw_ns(); const uint64_t c0 = rdtscp_now();
        double w1 = w0; uint64_t c1 = c0;
        do { w1 = now_mono_raw_ns(); c1 = rdtscp_now(); } while (w1 - w0 < 2.0e8);
        tsc_ghz = static_cast<double>(c1 - c0) / (w1 - w0);
    }

    perf_pair perf; perf.open();
    const bool have_perf = perf.fd_cycles >= 0;
    const bool have_instr = perf.fd_instructions >= 0;

    std::vector<result_row> rows;
    for (std::size_t si = 0; si < sizeof kSizes / sizeof kSizes[0]; ++si) {
        const size_case& sc = kSizes[si];
        void* src_raw = nullptr; void* dst_raw = nullptr;
        if (posix_memalign(&src_raw, 64, sc.bytes) != 0 || posix_memalign(&dst_raw, 64, sc.bytes) != 0) fail("posix_memalign failed");
        unsigned char* src = static_cast<unsigned char*>(src_raw);
        unsigned char* dst = static_cast<unsigned char*>(dst_raw);
        for (std::size_t i = 0; i < sc.bytes; ++i) src[i] = static_cast<unsigned char>((i * 131u + 7u) & 0xffu);
        std::memset(dst, 0, sc.bytes);
        for (int w = 0; w < opts.warmup; ++w) { std::memcpy(dst, src, sc.bytes); if (std::memcmp(dst, src, sc.bytes) != 0) fail("warmup memcpy verification failed"); }

        result_row row; row.name = sc.name; row.bytes = sc.bytes;
        std::vector<double> ns, tsc_cycles, cycles, instr;
        bool all_ok = true;
        for (int s = 0; s < opts.samples; ++s) {
            perf.start();
            _mm_lfence();
            const double w0 = now_mono_raw_ns();
            const uint64_t c0 = rdtscp_now();
            std::memcpy(dst, src, sc.bytes);
            const uint64_t c1 = rdtscp_now();
            const double w1 = now_mono_raw_ns();
            long long pc = -1, pi = -1;
            perf.stop(pc, pi);
            all_ok = all_ok && (std::memcmp(dst, src, sc.bytes) == 0);
            ns.push_back(w1 - w0);
            tsc_cycles.push_back(static_cast<double>(c1 - c0));
            cycles.push_back(static_cast<double>(pc));
            instr.push_back(static_cast<double>(pi));
        }
        row.verified = all_ok;
        std::vector<double> sorted_ns = ns; std::sort(sorted_ns.begin(), sorted_ns.end());
        std::vector<double> sorted_tsc = tsc_cycles; std::sort(sorted_tsc.begin(), sorted_tsc.end());
        row.median_ns = median_sorted(sorted_ns);
        row.p5_ns = percentile_sorted(sorted_ns, 0.05);
        row.p95_ns = percentile_sorted(sorted_ns, 0.95);
        row.min_ns = sorted_ns.front(); row.max_ns = sorted_ns.back();
        row.median_tsc = median_sorted(sorted_tsc);
        std::vector<double> sorted_c = cycles; std::sort(sorted_c.begin(), sorted_c.end());
        std::vector<double> sorted_i = instr; std::sort(sorted_i.begin(), sorted_i.end());
        row.median_cycles = median_sorted(sorted_c);
        row.median_instr = median_sorted(sorted_i);
        row.samples_ns = ns; row.samples_tsc = tsc_cycles; row.samples_cycles = cycles; row.samples_instr = instr;
        rows.push_back(row);
        std::free(src_raw); std::free(dst_raw);
    }
    perf.close_all();

    std::printf("%-18s %10s %12s %10s %10s %10s %10s %10s %s\n",
        "case", "bytes", "median_us", "MB/s", "MP/s", "TSC_cyc/B", "perf_cyc/B", "instr/B", "verified");
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const result_row& r = rows[i];
        const double sec = r.median_ns * 1e-9;
        const double mbs = static_cast<double>(r.bytes) / sec / 1e6;
        const double mpps = (1048576.0 / sec) / 1e6;
        std::printf("%-18s %10zu %12.3f %10.1f %10.1f %10.4f %10.4f %10.4f %14s\n",
            r.name.c_str(), r.bytes, r.median_ns / 1e3, mbs, mpps,
            r.median_tsc / static_cast<double>(r.bytes),
            have_perf ? r.median_cycles / static_cast<double>(r.bytes) : -1.0,
            have_perf ? r.median_instr / static_cast<double>(r.bytes) : -1.0,
            r.verified ? "yes" : "NO");
    }

    if (!opts.json_path.empty()) {
        std::FILE* f = std::fopen(opts.json_path.c_str(), "w");
        if (!f) fail("cannot open json output: " + opts.json_path);
        std::fprintf(f, "{\n  \"meta\": {\n");
        std::fprintf(f, "    \"generated_utc\": \"%s\",\n", utc_now().c_str());
        std::fprintf(f, "    \"program\": \"bw_memcpy\",\n");
        std::fprintf(f, "    \"cpu_model\": \"%s\",\n", json_escape(cpu_model()).c_str());
        std::fprintf(f, "    \"compiler\": \"%s\",\n", json_escape(compiler_string()).c_str());
        std::fprintf(f, "    \"pinned_cpu\": %d,\n    \"samples\": %d,\n    \"warmup\": %d,\n", chosen, opts.samples, opts.warmup);
        std::fprintf(f, "    \"tsc_ghz_calibrated\": %.6f,\n", tsc_ghz);
        std::fprintf(f, "    \"tsc_cycles_per_ns\": %.6f,\n", tsc_ghz);
        std::fprintf(f, "    \"perf_event_open_cycles_available\": %s,\n", have_perf ? "true" : "false");
        std::fprintf(f, "    \"perf_event_open_instructions_available\": %s,\n", have_instr ? "true" : "false");
        std::fprintf(f, "    \"timer\": \"clock_gettime(CLOCK_MONOTONIC_RAW) + __rdtscp; perf_event_open per-thread exclude_kernel/exclude_hv\",\n");
        std::fprintf(f, "    \"method\": \"posix_memalign 64B src/dst of identical byte length; src filled, dst memset; memcmp verified after every timed copy; warmup then 25 single-copy samples; median; MP/s uses 1024*1024 pixels/frame\"\n  },\n  \"cases\": [\n");
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const result_row& r = rows[i];
            const double sec = r.median_ns * 1e-9;
            const double mbs = static_cast<double>(r.bytes) / sec / 1e6;
            const double mpps = (1048576.0 / sec) / 1e6;
            std::fprintf(f, "    {\"name\": \"%s\", \"bytes\": %zu, \"median_ns\": %.3f, \"p5_ns\": %.3f, \"p95_ns\": %.3f, \"min_ns\": %.3f, \"max_ns\": %.3f, \"mb_per_s\": %.4f, \"mpps_1024x1024\": %.4f, \"tsc_cycles_per_byte\": %.6f, \"perf_cycles_per_byte\": %.6f, \"perf_instr_per_byte\": %.6f, \"verified\": %s, \"samples_ns\": [",
                r.name.c_str(), r.bytes, r.median_ns, r.p5_ns, r.p95_ns, r.min_ns, r.max_ns, mbs, mpps,
                r.median_tsc / static_cast<double>(r.bytes),
                have_perf ? r.median_cycles / static_cast<double>(r.bytes) : -1.0,
                have_perf ? r.median_instr / static_cast<double>(r.bytes) : -1.0,
                r.verified ? "true" : "false");
            for (std::size_t k = 0; k < r.samples_ns.size(); ++k) std::fprintf(f, "%s%.1f", k ? ", " : "", r.samples_ns[k]);
            std::fprintf(f, "], \"samples_tsc\": [");
            for (std::size_t k = 0; k < r.samples_tsc.size(); ++k) std::fprintf(f, "%s%.0f", k ? ", " : "", r.samples_tsc[k]);
            std::fprintf(f, "], \"samples_perf_cycles\": [");
            for (std::size_t k = 0; k < r.samples_cycles.size(); ++k) std::fprintf(f, "%s%.0f", k ? ", " : "", r.samples_cycles[k]);
            std::fprintf(f, "], \"samples_perf_instr\": [");
            for (std::size_t k = 0; k < r.samples_instr.size(); ++k) std::fprintf(f, "%s%.0f", k ? ", " : "", r.samples_instr[k]);
            std::fprintf(f, "]}%s\n", i + 1 < rows.size() ? "," : "");
        }
        std::fprintf(f, "  ]\n}\n");
        std::fclose(f);
    }
    return 0;
}
