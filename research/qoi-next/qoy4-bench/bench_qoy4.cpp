// QOI Next round-6 qoy4-bench: QOY channels=4 vs qoypp::yuva420p vs
// qnalpha YUVA420P {2,4}/{2,4,5}, plus RGBA32 candidate vs original QOI RGBA.
//
// All 15 alpha corpus items are reconstructed from read-only data/round3:
//   YUVA420P = i420.raw (Y|U|V) + alpha plane of rgba32.raw
//   RGBA32   = rgba32.raw
// QOY (channels=4, YCbCr420A) consumes the block-interleaved layout built with
// qoypp_bench::make_reference_blocks(planar, true). Planar<->block conversion is
// measured separately (conv_*), and qoy4_e2e includes the conversion.
// Every timed sample is verified byte-for-byte after its timing interval.
// Instructions/cycles/branches/misses come from in-process perf_event_open
// (per-thread, user-only), in a separate pass from the timing pass.
#include "qn_alpha_encode.hpp"
#include "qn_alpha_decode.hpp"
#include "qoypp.hpp"
#include "qoy_ref.h"
#include "qoi_ref.hpp"
#include "qoypp_bench_image.hpp"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <linux/perf_event.h>
#include <sched.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#ifndef QOY4_BENCH_BUILD_FLAGS
#define QOY4_BENCH_BUILD_FLAGS "unspecified"
#endif

using namespace qnalpha;
namespace qb = qoypp_bench;

static void die(const std::string& msg) {
    std::fprintf(stderr, "bench_qoy4: FATAL: %s\n", msg.c_str());
    std::fflush(stderr);
    std::exit(1);
}

static double now_ns() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}

static double median_sorted(const std::vector<double>& v) {
    if (v.empty()) return 0.0;
    const size_t n = v.size();
    return (n & 1u) ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) * 0.5;
}

static double median_of(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    return median_sorted(v);
}

static double percentile(std::vector<double> v, double p) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    const double rank = (double)(v.size() - 1) * p;
    const size_t lo = (size_t)rank;
    const size_t hi = std::min(v.size() - 1, lo + 1);
    const double frac = rank - (double)lo;
    return v[lo] * (1.0 - frac) + v[hi] * frac;
}

static std::string trim_copy(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

static std::string read_text(const std::string& path) {
    std::ifstream f(path.c_str());
    std::stringstream ss;
    ss << f.rdbuf();
    return trim_copy(ss.str());
}
static std::string loadavg() { return read_text("/proc/loadavg"); }

static std::string cpu_model() {
    std::ifstream f("/proc/cpuinfo");
    std::string line;
    while (std::getline(f, line)) {
        if (line.find("model name") == 0) {
            const size_t p = line.find(':');
            if (p != std::string::npos) return trim_copy(line.substr(p + 1));
        }
    }
    return "unknown";
}

static std::string utc_now() {
    char b[64];
    std::time_t t = std::time(nullptr);
    std::tm tm;
    gmtime_r(&t, &tm);
    std::strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &tm);
    return b;
}

static std::string json_escape(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') { o += "\\n"; continue; }
        if (c == '\r') { o += "\\r"; continue; }
        if (c == '\t') { o += "\\t"; continue; }
        o += c;
    }
    return o;
}

static int pin_cpu(int cpu) {
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    if (sched_getaffinity(0, sizeof allowed, &allowed) != 0) return -2;
    if (cpu < 0 || cpu >= CPU_SETSIZE || !CPU_ISSET(cpu, &allowed)) return -3;
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu, &set);
    if (sched_setaffinity(0, sizeof set, &set) != 0) return -1;
    return sched_getcpu();
}

static bool read_file(const std::string& path, std::vector<uint8_t>& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    if (std::fseek(f, 0, SEEK_END) != 0) { std::fclose(f); return false; }
    const long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (n < 0) { std::fclose(f); return false; }
    out.resize((size_t)n);
    const bool ok = (n == 0) || (std::fread(out.data(), 1, (size_t)n, f) == (size_t)n);
    std::fclose(f);
    return ok;
}

struct Item {
    std::string name, group, category;
    uint32_t width = 0, height = 0;
    uint64_t pixels = 0;
    std::string rgba32_path, i420_path;
    long long tsv_qoi_rgba_bytes = -1;
};

static std::vector<Item> read_items(const std::string& path) {
    std::vector<Item> items;
    std::ifstream f(path.c_str());
    std::string line;
    if (!std::getline(f, line)) return items;
    std::vector<std::string> cols;
    {
        std::stringstream ss(line);
        std::string c;
        while (std::getline(ss, c, '\t')) cols.push_back(trim_copy(c));
    }
    std::map<std::string, size_t> idx;
    for (size_t i = 0; i < cols.size(); ++i) idx[cols[i]] = i;
    for (const char* n : {"name", "group", "category", "width", "height", "rgba32", "i420"}) {
        if (!idx.count(n)) return items;
    }
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::vector<std::string> flds;
        std::stringstream ss(line);
        std::string c;
        while (std::getline(ss, c, '\t')) flds.push_back(trim_copy(c));
        if (flds.size() < cols.size()) continue;
        Item it;
        it.name = flds[idx["name"]];
        it.group = flds[idx["group"]];
        it.category = flds[idx["category"]];
        it.width = (uint32_t)std::strtoul(flds[idx["width"]].c_str(), nullptr, 10);
        it.height = (uint32_t)std::strtoul(flds[idx["height"]].c_str(), nullptr, 10);
        it.pixels = (uint64_t)it.width * (uint64_t)it.height;
        it.rgba32_path = flds[idx["rgba32"]];
        it.i420_path = flds[idx["i420"]];
        if (idx.count("qoi_rgba_bytes")) it.tsv_qoi_rgba_bytes = std::strtoll(flds[idx["qoi_rgba_bytes"]].c_str(), nullptr, 10);
        items.push_back(it);
    }
    return items;
}

// ---------------------------------------------------------------------------
// Hardware counters: same per-thread perf_event_open approach as round-5 isa_bench.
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

static const char* kEncodeOps[] = {
    "qoy4_core", "qoy4_e2e", "conv_planar_to_blocks", "qoypp_yuva420p",
    "qnalpha_yuva420p_2_4", "qnalpha_yuva420p_2_4_5",
    "qoi_rgba32", "qnalpha_rgba32_2_4", "qnalpha_rgba32_2_4_5"
};
static const char* kDecodeOps[] = {
    "qoy4_core", "qoy4_e2e", "conv_blocks_to_planar", "qoypp_yuva420p",
    "qnalpha_yuva420p_2_4", "qnalpha_yuva420p_2_4_5",
    "qoi_rgba32", "qnalpha_rgba32_2_4", "qnalpha_rgba32_2_4_5"
};
static const char* kOpGroups[] = {
    "qoy4", "qoy4_e2e", "conv", "qoypp", "qnalpha_yuva", "qnalpha_yuva",
    "qoi_rgba", "qnalpha_rgba", "qnalpha_rgba"
};
static const int kOpCount = 9;

static uint64_t qoy_encode_max_size(uint32_t width, uint32_t height, bool alpha) {
    const uint64_t iw = ((uint64_t)width + 1u) & ~1ULL;
    const uint64_t ih = ((uint64_t)height + 1u) & ~1ULL;
    const uint64_t blocks = (iw * ih + 3ULL) >> 2;
    return 14ULL + blocks * (alpha ? 12ULL : 7ULL) + 8ULL;
}

struct ItemCtx {
    Item it;
    uint32_t W = 0, H = 0, cw = 0, ch = 0;
    size_t n = 0, cn = 0, yuva_bytes = 0, rgba_bytes = 0, blocks_bytes = 0;
    std::vector<uint8_t> rgba, i420, yuva;
    qb::planar_image planar;
    qb::layout_image image, pp_dec, e2e_dec, conv_dec;
    std::vector<uint8_t> ref_blocks, e2e_blocks, conv_blocks;
    std::vector<uint8_t> qoy_stream, arena_qoy;
    size_t qoy_len = 0;
    qoypp::desc pp_desc{};
    std::vector<uint8_t> pp_out;
    std::vector<uint8_t> qn_yuva_stream[2];
    std::vector<uint8_t> qn_yuva_out;
    std::vector<uint8_t> qn_yuva_dec;
    size_t qn_yuva_len[2] = {0, 0};
    qoi_desc qoi_enc_desc{};
    std::vector<uint8_t> qoi_stream, arena_qoi;
    size_t qoi_len = 0;
    bool qoi_tsv_match = false;
    std::vector<uint8_t> qn_rgba_stream[2];
    std::vector<uint8_t> qn_rgba_out;
    std::vector<uint8_t> qn_rgba_dec;
    size_t qn_rgba_len[2] = {0, 0};
};

static bool setup_item(const Item& it, const std::string& root, ItemCtx& c, std::string& err) {
    c.it = it;
    const uint32_t W = it.width, H = it.height;
    const size_t n = (size_t)W * (size_t)H;
    const size_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u, cn = cw * ch;
    c.W = W; c.H = H; c.cw = (uint32_t)cw; c.ch = (uint32_t)ch;
    c.n = n; c.cn = cn;
    c.rgba_bytes = n * 4u;
    c.blocks_bytes = cn * 10u;
    c.yuva_bytes = n + 2u * cn + n;

    if (!read_file(root + "/" + it.rgba32_path, c.rgba)) {
        err = "cannot read rgba32: " + it.rgba32_path; return false;
    }
    if (!read_file(root + "/" + it.i420_path, c.i420)) {
        err = "cannot read i420: " + it.i420_path; return false;
    }
    if (c.rgba.size() != c.rgba_bytes) { err = "rgba32 size mismatch"; return false; }
    if (c.i420.size() != n + 2u * cn) { err = "i420 size mismatch"; return false; }
    if (it.pixels != (uint64_t)n) { err = "pixel count mismatch"; return false; }

    c.yuva = c.i420;
    c.yuva.resize(c.yuva_bytes);
    for (size_t i = 0; i < n; ++i) c.yuva[c.i420.size() + i] = c.rgba[4u * i + 3u];

    c.planar = qb::planar_image{};
    c.planar.width = W; c.planar.height = H; c.planar.cw = (uint32_t)cw; c.planar.ch = (uint32_t)ch;
    c.planar.y.assign(c.i420.begin(), c.i420.begin() + (std::ptrdiff_t)n);
    c.planar.u.assign(c.i420.begin() + (std::ptrdiff_t)n, c.i420.begin() + (std::ptrdiff_t)(n + cn));
    c.planar.v.assign(c.i420.begin() + (std::ptrdiff_t)(n + cn), c.i420.end());
    c.planar.a.assign(n, 0u);
    for (size_t i = 0; i < n; ++i) c.planar.a[i] = c.rgba[4u * i + 3u];
    c.planar.alpha_varying = true;

    c.image = qb::make_layout_image(c.planar, qb::layout_kind::yuva420p);
    c.ref_blocks = qb::make_reference_blocks(c.planar, true);
    if (c.ref_blocks.size() != c.blocks_bytes) { err = "reference blocks size mismatch"; return false; }
    if (c.image.y.size() != n || c.image.u.size() != cn || c.image.v.size() != cn || c.image.a.size() != n) {
        err = "layout image size mismatch"; return false;
    }

    // QOY reference, channels=4, YCbCr420A block-interleaved input/output.
    c.arena_qoy.assign((size_t)(std::max<uint64_t>(qoy_encode_max_size(W, H, true), c.blocks_bytes) + 64ULL), 0u);
    qoy_ref_set_arena(c.arena_qoy.data());
    const int qoy_len = qoy_ref_encode_blocks(c.ref_blocks.data(), W, H, 4u, 0u);
    if (qoy_len <= 0 || (size_t)qoy_len > c.arena_qoy.size()) { err = "qoy4 encode failed"; return false; }
    c.qoy_len = (size_t)qoy_len;
    c.qoy_stream.assign(c.arena_qoy.begin(), c.arena_qoy.begin() + (std::ptrdiff_t)c.qoy_len);
    if (qoy_ref_decode_blocks(c.qoy_stream.data(), (int)c.qoy_len, 4u) != 0) { err = "qoy4 decode failed"; return false; }
    if (std::memcmp(c.arena_qoy.data(), c.ref_blocks.data(), c.blocks_bytes) != 0) {
        err = "qoy4 roundtrip mismatch"; return false;
    }

    // qoypp::yuva420p planar whole-image API (repository whole path).
    c.pp_desc.width = W; c.pp_desc.height = H;
    c.pp_desc.format = (uint8_t)qoypp::yuva420p;
    c.pp_desc.colorspace = (uint8_t)qoypp::srgb;
    const qoypp::result bound = qoypp::encode_bound(c.pp_desc);
    if (bound.ec != qoypp::error::ok || bound.size == 0) { err = "qoypp encode_bound failed"; return false; }
    c.pp_out.assign((size_t)bound.size, 0u);
    {
        const qoypp::result r = qoypp::encode(c.pp_desc,
            qoypp::bytes_view{c.image.y.data(), c.image.y.size()},
            qoypp::bytes_view{c.image.u.data(), c.image.u.size()},
            qoypp::bytes_view{c.image.v.data(), c.image.v.size()},
            qoypp::bytes_view{c.image.a.data(), c.image.a.size()},
            qoypp::byte_buffer{c.pp_out.data(), c.pp_out.size()});
        if (r.ec != qoypp::error::ok) { err = "qoypp encode failed"; return false; }
        if (r.size != c.qoy_len) { err = "qoypp stream size differs from QOY4"; return false; }
        if (std::memcmp(c.pp_out.data(), c.qoy_stream.data(), c.qoy_len) != 0) {
            err = "qoypp stream bytes differ from QOY4"; return false;
        }
    }
    c.pp_dec = qb::make_layout_target(W, H, qb::layout_kind::yuva420p);
    {
        qoypp::desc dec{};
        const qoypp::result r = qoypp::decode(
            qoypp::bytes_view{c.qoy_stream.data(), c.qoy_stream.size()}, dec,
            qoypp::byte_buffer{c.pp_dec.y.data(), c.pp_dec.y.size()},
            qoypp::byte_buffer{c.pp_dec.u.data(), c.pp_dec.u.size()},
            qoypp::byte_buffer{c.pp_dec.v.data(), c.pp_dec.v.size()},
            qoypp::byte_buffer{c.pp_dec.a.data(), c.pp_dec.a.size()});
        if (r.ec != qoypp::error::ok) { err = "qoypp decode failed"; return false; }
        if (r.size != c.yuva_bytes) { err = "qoypp decoded size mismatch"; return false; }
        if (!qb::layout_image_equal(c.pp_dec, c.image)) { err = "qoypp roundtrip mismatch"; return false; }
        if (dec.width != W || dec.height != H || dec.format != (uint8_t)qoypp::yuva420p) {
            err = "qoypp decoded descriptor mismatch"; return false;
        }
    }

    // qnalpha YUVA420P {2,4} and {2,4,5}: SIMD roundtrip + scalar decode cross-check.
    c.qn_yuva_out.assign(encode_bound(LAYOUT_YUVA420P, W, H), 0xA5u);
    c.qn_yuva_dec.assign(c.yuva_bytes, 0u);
    for (int pi = 0; pi < 2; ++pi) {
        const int policy = (pi == 0) ? POLICY_2_4 : POLICY_2_4_5;
        size_t sz = 0;
        int rc = encode_yuva420p(c.yuva.data(), W, H, c.qn_yuva_out.data(), c.qn_yuva_out.size(), &sz, policy);
        if (rc != DEC_OK || sz == 0 || sz > c.qn_yuva_out.size()) { err = "qnalpha yuva encode failed"; return false; }
        c.qn_yuva_len[pi] = sz;
        c.qn_yuva_stream[pi].assign(c.qn_yuva_out.begin(), c.qn_yuva_out.begin() + (std::ptrdiff_t)sz);
        rc = decode_yuva420p(c.qn_yuva_stream[pi].data(), sz, c.qn_yuva_dec.data(), c.qn_yuva_dec.size(), W, H, UNPACK_SIMD, policy);
        if (rc != DEC_OK || std::memcmp(c.qn_yuva_dec.data(), c.yuva.data(), c.yuva_bytes) != 0) {
            err = "qnalpha yuva SIMD roundtrip mismatch"; return false;
        }
        std::vector<uint8_t> scalar(c.yuva_bytes, 0u);
        rc = decode_yuva420p(c.qn_yuva_stream[pi].data(), sz, scalar.data(), scalar.size(), W, H, UNPACK_SCALAR, policy);
        if (rc != DEC_OK || scalar != c.yuva) { err = "qnalpha yuva scalar decode mismatch"; return false; }
    }

    // qnalpha RGBA32 {2,4} and {2,4,5}.
    c.qn_rgba_out.assign(encode_bound(LAYOUT_RGBA32, W, H), 0xA5u);
    c.qn_rgba_dec.assign(c.rgba_bytes, 0u);
    for (int pi = 0; pi < 2; ++pi) {
        const int policy = (pi == 0) ? POLICY_2_4 : POLICY_2_4_5;
        size_t sz = 0;
        int rc = encode_rgba32(c.rgba.data(), W, H, c.qn_rgba_out.data(), c.qn_rgba_out.size(), &sz, policy);
        if (rc != DEC_OK || sz == 0 || sz > c.qn_rgba_out.size()) { err = "qnalpha rgba encode failed"; return false; }
        c.qn_rgba_len[pi] = sz;
        c.qn_rgba_stream[pi].assign(c.qn_rgba_out.begin(), c.qn_rgba_out.begin() + (std::ptrdiff_t)sz);
        rc = decode_rgba32(c.qn_rgba_stream[pi].data(), sz, c.qn_rgba_dec.data(), c.qn_rgba_dec.size(), W, H, UNPACK_SIMD, policy);
        if (rc != DEC_OK || std::memcmp(c.qn_rgba_dec.data(), c.rgba.data(), c.rgba_bytes) != 0) {
            err = "qnalpha rgba SIMD roundtrip mismatch"; return false;
        }
        std::vector<uint8_t> scalar(c.rgba_bytes, 0u);
        rc = decode_rgba32(c.qn_rgba_stream[pi].data(), sz, scalar.data(), scalar.size(), W, H, UNPACK_SCALAR, policy);
        if (rc != DEC_OK || scalar != c.rgba) { err = "qnalpha rgba scalar decode mismatch"; return false; }
    }

    // Original QOI RGBA (channels=4) with arena-backed malloc.
    {
        const uint64_t ref_bound = 22ULL + (uint64_t)n * 5ULL;
        const uint64_t arena_size = std::max<uint64_t>(ref_bound, c.rgba_bytes) + 64ULL;
        c.arena_qoi.assign((size_t)arena_size, 0u);
        qoipp_bench::qoi_ref_set_arena(c.arena_qoi.data());
        std::memset(&c.qoi_enc_desc, 0, sizeof c.qoi_enc_desc);
        c.qoi_enc_desc.width = W;
        c.qoi_enc_desc.height = H;
        c.qoi_enc_desc.channels = 4u;
        c.qoi_enc_desc.colorspace = 0u;
        int qlen = 0;
        void* const p = qoi_encode(c.rgba.data(), &c.qoi_enc_desc, &qlen);
        if (p == nullptr || p != (void*)c.arena_qoi.data() || qlen <= 0 || (size_t)qlen > c.arena_qoi.size()) {
            err = "qoi encode failed"; return false;
        }
        c.qoi_len = (size_t)qlen;
        c.qoi_stream.assign(c.arena_qoi.begin(), c.arena_qoi.begin() + (std::ptrdiff_t)c.qoi_len);
        c.qoi_tsv_match = (it.tsv_qoi_rgba_bytes < 0) || ((long long)c.qoi_len == it.tsv_qoi_rgba_bytes);
        qoi_desc dd;
        std::memset(&dd, 0, sizeof dd);
        void* const dp = qoi_decode(c.qoi_stream.data(), (int)c.qoi_len, &dd, 0);
        if (dp == nullptr) { err = "qoi decode failed"; return false; }
        if (std::memcmp(c.arena_qoi.data(), c.rgba.data(), c.rgba_bytes) != 0) { err = "qoi roundtrip mismatch"; return false; }
        if (dd.width != W || dd.height != H || dd.channels != 4u || dd.colorspace != 0u) {
            err = "qoi decoded descriptor mismatch"; return false;
        }
    }

    // Separate layout conversion buffers for QOY e2e and conversion-only timing.
    c.e2e_blocks.assign(c.blocks_bytes, 0u);
    c.conv_blocks.assign(c.blocks_bytes, 0u);
    c.e2e_dec = qb::make_layout_target(W, H, qb::layout_kind::yuva420p);
    c.conv_dec = qb::make_layout_target(W, H, qb::layout_kind::yuva420p);
    qb::layout_to_blocks(c.image, c.conv_blocks.data());
    if (c.conv_blocks != c.ref_blocks) { err = "layout_to_blocks differs from make_reference_blocks"; return false; }
    qb::blocks_to_layout(c.ref_blocks.data(), W, H, qb::layout_kind::yuva420p, c.conv_dec);
    if (!qb::layout_image_equal(c.conv_dec, c.image)) { err = "blocks_to_layout roundtrip mismatch"; return false; }
    return true;
}

// ---------------------------------------------------------------------------
// One timed operation (timing is only around run_op; verify_op runs afterwards).
static bool run_op(ItemCtx& c, bool enc, int op) {
    if (enc) {
        switch (op) {
        case 0:
            return qoy_ref_encode_blocks(c.ref_blocks.data(), c.W, c.H, 4u, 0u) == (int)c.qoy_len;
        case 1:
            qb::layout_to_blocks(c.image, c.e2e_blocks.data());
            return qoy_ref_encode_blocks(c.e2e_blocks.data(), c.W, c.H, 4u, 0u) == (int)c.qoy_len;
        case 2:
            qb::layout_to_blocks(c.image, c.conv_blocks.data());
            return true;
        case 3: {
            const qoypp::result r = qoypp::encode(c.pp_desc,
                qoypp::bytes_view{c.image.y.data(), c.image.y.size()},
                qoypp::bytes_view{c.image.u.data(), c.image.u.size()},
                qoypp::bytes_view{c.image.v.data(), c.image.v.size()},
                qoypp::bytes_view{c.image.a.data(), c.image.a.size()},
                qoypp::byte_buffer{c.pp_out.data(), c.pp_out.size()});
            return r.ec == qoypp::error::ok && r.size == c.qoy_len;
        }
        case 4:
        case 5: {
            const int pi = op - 4;
            size_t sz = 0;
            const int rc = encode_yuva420p(c.yuva.data(), c.W, c.H, c.qn_yuva_out.data(),
                c.qn_yuva_out.size(), &sz, pi == 0 ? POLICY_2_4 : POLICY_2_4_5);
            return rc == DEC_OK && sz == c.qn_yuva_len[pi];
        }
        case 6: {
            int len = 0;
            void* const p = qoi_encode(c.rgba.data(), &c.qoi_enc_desc, &len);
            return p != nullptr && p == (void*)c.arena_qoi.data() && len == (int)c.qoi_len;
        }
        case 7:
        case 8: {
            const int pi = op - 7;
            size_t sz = 0;
            const int rc = encode_rgba32(c.rgba.data(), c.W, c.H, c.qn_rgba_out.data(),
                c.qn_rgba_out.size(), &sz, pi == 0 ? POLICY_2_4 : POLICY_2_4_5);
            return rc == DEC_OK && sz == c.qn_rgba_len[pi];
        }
        default:
            return false;
        }
    }
    switch (op) {
    case 0:
        return qoy_ref_decode_blocks(c.qoy_stream.data(), (int)c.qoy_len, 4u) == 0;
    case 1:
        if (qoy_ref_decode_blocks(c.qoy_stream.data(), (int)c.qoy_len, 4u) != 0) return false;
        qb::blocks_to_layout(c.arena_qoy.data(), c.W, c.H, qb::layout_kind::yuva420p, c.e2e_dec);
        return true;
    case 2:
        qb::blocks_to_layout(c.ref_blocks.data(), c.W, c.H, qb::layout_kind::yuva420p, c.conv_dec);
        return true;
    case 3: {
        qoypp::desc dec{};
        const qoypp::result r = qoypp::decode(
            qoypp::bytes_view{c.qoy_stream.data(), c.qoy_stream.size()}, dec,
            qoypp::byte_buffer{c.pp_dec.y.data(), c.pp_dec.y.size()},
            qoypp::byte_buffer{c.pp_dec.u.data(), c.pp_dec.u.size()},
            qoypp::byte_buffer{c.pp_dec.v.data(), c.pp_dec.v.size()},
            qoypp::byte_buffer{c.pp_dec.a.data(), c.pp_dec.a.size()});
        return r.ec == qoypp::error::ok;
    }
    case 4:
    case 5: {
        const int pi = op - 4;
        return decode_yuva420p(c.qn_yuva_stream[pi].data(), c.qn_yuva_stream[pi].size(),
            c.qn_yuva_dec.data(), c.qn_yuva_dec.size(), c.W, c.H, UNPACK_SIMD,
            pi == 0 ? POLICY_2_4 : POLICY_2_4_5) == DEC_OK;
    }
    case 6: {
        qoi_desc dd;
        std::memset(&dd, 0, sizeof dd);
        return qoi_decode(c.qoi_stream.data(), (int)c.qoi_stream.size(), &dd, 0) != nullptr;
    }
    case 7:
    case 8: {
        const int pi = op - 7;
        return decode_rgba32(c.qn_rgba_stream[pi].data(), c.qn_rgba_stream[pi].size(),
            c.qn_rgba_dec.data(), c.qn_rgba_dec.size(), c.W, c.H, UNPACK_SIMD,
            pi == 0 ? POLICY_2_4 : POLICY_2_4_5) == DEC_OK;
    }
    default:
        return false;
    }
}

static bool verify_op(ItemCtx& c, bool enc, int op, std::string& err) {
    if (enc) {
        switch (op) {
        case 0:
            if (std::memcmp(c.arena_qoy.data(), c.qoy_stream.data(), c.qoy_len) != 0) { err = "qoy4_core encode bytes"; return false; }
            return true;
        case 1:
            if (std::memcmp(c.arena_qoy.data(), c.qoy_stream.data(), c.qoy_len) != 0) { err = "qoy4_e2e encode bytes"; return false; }
            return true;
        case 2:
            if (std::memcmp(c.conv_blocks.data(), c.ref_blocks.data(), c.blocks_bytes) != 0) { err = "conv_planar_to_blocks bytes"; return false; }
            return true;
        case 3:
            if (std::memcmp(c.pp_out.data(), c.qoy_stream.data(), c.qoy_len) != 0) { err = "qoypp encode bytes"; return false; }
            return true;
        case 4:
        case 5: {
            const int pi = op - 4;
            if (std::memcmp(c.qn_yuva_out.data(), c.qn_yuva_stream[pi].data(), c.qn_yuva_len[pi]) != 0) { err = "qnalpha yuva encode bytes"; return false; }
            return true;
        }
        case 6:
            if (std::memcmp(c.arena_qoi.data(), c.qoi_stream.data(), c.qoi_len) != 0) { err = "qoi encode bytes"; return false; }
            return true;
        case 7:
        case 8: {
            const int pi = op - 7;
            if (std::memcmp(c.qn_rgba_out.data(), c.qn_rgba_stream[pi].data(), c.qn_rgba_len[pi]) != 0) { err = "qnalpha rgba encode bytes"; return false; }
            return true;
        }
        default:
            err = "unknown encode op"; return false;
        }
    }
    switch (op) {
    case 0:
        if (std::memcmp(c.arena_qoy.data(), c.ref_blocks.data(), c.blocks_bytes) != 0) { err = "qoy4_core decode blocks"; return false; }
        return true;
    case 1:
        if (!qb::layout_image_equal(c.e2e_dec, c.image)) { err = "qoy4_e2e decode planes"; return false; }
        return true;
    case 2:
        if (!qb::layout_image_equal(c.conv_dec, c.image)) { err = "conv_blocks_to_planar planes"; return false; }
        return true;
    case 3:
        if (!qb::layout_image_equal(c.pp_dec, c.image)) { err = "qoypp decode planes"; return false; }
        return true;
    case 4:
    case 5:
        if (std::memcmp(c.qn_yuva_dec.data(), c.yuva.data(), c.yuva_bytes) != 0) { err = "qnalpha yuva decode bytes"; return false; }
        return true;
    case 6:
        if (std::memcmp(c.arena_qoi.data(), c.rgba.data(), c.rgba_bytes) != 0) { err = "qoi decode bytes"; return false; }
        return true;
    case 7:
    case 8:
        if (std::memcmp(c.qn_rgba_dec.data(), c.rgba.data(), c.rgba_bytes) != 0) { err = "qnalpha rgba decode bytes"; return false; }
        return true;
    default:
        err = "unknown decode op"; return false;
    }
}

// ---------------------------------------------------------------------------
// Measurement passes and JSON output.
struct OpResult {
    std::string op, group;
    uint64_t input_bytes = 0;
    std::vector<double> samples_ns;
    double median_ns = 0, p95_ns = 0, min_ns = 0, max_ns = 0, mean_ns = 0, mpps = 0;
    long long verified_samples = 0;
    long long verify_failures = 0;
    long long perf_verified_samples = 0;
    bool perf_available = false;
    bool perf_multiplexed = false;
    std::vector<long long> perf_instr, perf_cycles, perf_branches, perf_misses;
    double median_instr = -1, median_cycles = -1, median_branches = -1, median_misses = -1;
    double instr_per_byte = -1, cycles_per_byte = -1, branches_per_byte = -1, misses_per_byte = -1;
};

struct ItemResult {
    std::string name, group, category;
    uint32_t W = 0, H = 0;
    uint64_t pixels = 0;
    size_t rgba_bytes = 0, yuva_bytes = 0, blocks_bytes = 0;
    size_t stream_qoy4 = 0, stream_qn_yuva[2] = {0, 0}, stream_qoi = 0, stream_qn_rgba[2] = {0, 0};
    bool qoi_tsv_match = false;
    long long tsv_qoi_rgba_bytes = -1;
    std::string load_before, load_after;
    std::vector<OpResult> enc, dec;
};

static double median_positive(const std::vector<long long>& v) {
    std::vector<double> t;
    for (size_t i = 0; i < v.size(); ++i) if (v[i] >= 0) t.push_back((double)v[i]);
    return median_of(t);
}

static void run_timing_pass(ItemCtx& c, bool enc, int samples, int warmup, std::vector<OpResult>& out,
                            long long& total_samples, long long& total_verified, long long& total_failures) {
    const char* const* names = enc ? kEncodeOps : kDecodeOps;
    out.assign(kOpCount, OpResult{});
    for (int i = 0; i < kOpCount; ++i) {
        out[i].op = names[i];
        out[i].group = kOpGroups[i];
        out[i].input_bytes = (i <= 5) ? (uint64_t)c.yuva_bytes : (uint64_t)c.rgba_bytes;
    }
    for (int w = 0; w < warmup; ++w) {
        for (int i = 0; i < kOpCount; ++i) {
            if (!run_op(c, enc, i)) die(std::string("warmup op failed: ") + names[i] + " " + (enc ? "encode" : "decode") + " " + c.it.name);
            std::string err;
            if (!verify_op(c, enc, i, err)) die(std::string("warmup verify failed: ") + names[i] + " " + err + " " + c.it.name);
        }
    }
    for (int s = 0; s < samples; ++s) {
        for (int k = 0; k < kOpCount; ++k) {
            const int i = (s + k) % kOpCount;
            const double t0 = now_ns();
            const bool ok = run_op(c, enc, i);
            const double t1 = now_ns();
            if (!ok) die(std::string("timed op failed: ") + names[i] + " " + (enc ? "encode" : "decode") + " " + c.it.name);
            out[i].samples_ns.push_back(t1 - t0);
            ++total_samples;
            std::string err;
            if (!verify_op(c, enc, i, err)) {
                ++out[i].verify_failures;
                ++total_failures;
                std::fprintf(stderr, "VERIFY_FAIL timing round op=%s dir=%s item=%s: %s\n", names[i], enc ? "encode" : "decode", c.it.name.c_str(), err.c_str());
            } else {
                ++out[i].verified_samples;
                ++total_verified;
            }
        }
    }
    for (int i = 0; i < kOpCount; ++i) {
        std::vector<double> v = out[i].samples_ns;
        std::sort(v.begin(), v.end());
        out[i].median_ns = median_sorted(v);
        out[i].p95_ns = percentile(out[i].samples_ns, 0.95);
        out[i].min_ns = v.empty() ? 0.0 : v.front();
        out[i].max_ns = v.empty() ? 0.0 : v.back();
        double sum = 0.0;
        for (size_t j = 0; j < out[i].samples_ns.size(); ++j) sum += out[i].samples_ns[j];
        out[i].mean_ns = out[i].samples_ns.empty() ? 0.0 : sum / (double)out[i].samples_ns.size();
        out[i].mpps = (out[i].median_ns > 0.0) ? (double)c.n * 1e3 / out[i].median_ns : 0.0;
    }
}

static void run_instr_pass(ItemCtx& c, bool enc, int samples, std::vector<OpResult>& out,
                           PerfCounters& perf, bool perf_ok,
                           long long& total_instr_samples, long long& total_verified, long long& total_failures) {
    if (samples <= 0) return;
    if (!perf_ok) {
        for (int i = 0; i < kOpCount; ++i) out[i].perf_available = false;
        return;
    }
    for (int k = 0; k < kOpCount; ++k) {
        const int order = k;
        perf.multiplexed = false;
        OpResult& o = out[order];
        o.perf_available = true;
        {
            if (!run_op(c, enc, order)) die("perf warmup op failed: " + o.op);
            std::string err;
            if (!verify_op(c, enc, order, err)) die("perf warmup verify failed: " + o.op + " " + err);
        }
        for (int s = 0; s < samples; ++s) {
            long long cnt[PerfCounters::NC];
            perf.start();
            const double t0 = now_ns();
            const bool ok = run_op(c, enc, order);
            const double t1 = now_ns();
            perf.stop(cnt);
            (void)t0; (void)t1;
            if (!ok) die("perf timed op failed: " + o.op);
            if (cnt[1] < 0) o.perf_available = false;
            o.perf_instr.push_back(cnt[1]);
            o.perf_cycles.push_back(cnt[0]);
            o.perf_branches.push_back(cnt[2]);
            o.perf_misses.push_back(cnt[3]);
            ++total_instr_samples;
            std::string err;
            if (!verify_op(c, enc, order, err)) {
                ++o.verify_failures;
                ++total_failures;
                std::fprintf(stderr, "VERIFY_FAIL perf op=%s dir=%s item=%s: %s\n", o.op.c_str(), enc ? "encode" : "decode", c.it.name.c_str(), err.c_str());
            } else {
                ++o.perf_verified_samples;
                ++total_verified;
            }
        }
        o.perf_multiplexed = perf.multiplexed;
        o.median_instr = median_positive(o.perf_instr);
        o.median_cycles = median_positive(o.perf_cycles);
        o.median_branches = median_positive(o.perf_branches);
        o.median_misses = median_positive(o.perf_misses);
        const double ib = (double)o.input_bytes;
        if (ib > 0.0) {
            if (o.median_instr >= 0.0) o.instr_per_byte = o.median_instr / ib;
            if (o.median_cycles >= 0.0) o.cycles_per_byte = o.median_cycles / ib;
            if (o.median_branches >= 0.0) o.branches_per_byte = o.median_branches / ib;
            if (o.median_misses >= 0.0) o.misses_per_byte = o.median_misses / ib;
        }
    }
}

static void emit_double_array(FILE* f, const std::vector<double>& v) {
    std::fputc('[', f);
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) std::fputc(',', f);
        std::fprintf(f, "%.1f", v[i]);
    }
    std::fputc(']', f);
}
static void emit_ll_array(FILE* f, const std::vector<long long>& v) {
    std::fputc('[', f);
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) std::fputc(',', f);
        std::fprintf(f, "%lld", v[i]);
    }
    std::fputc(']', f);
}

static void emit_op(FILE* f, const OpResult& o) {
    std::fprintf(f, "{\"op\":\"%s\",\"group\":\"%s\",\"input_bytes\":%llu,\"samples\":%zu,"
        "\"median_ns\":%.2f,\"p95_ns\":%.2f,\"min_ns\":%.2f,\"max_ns\":%.2f,\"mean_ns\":%.2f,\"mpps\":%.6f,"
        "\"verified_samples\":%lld,\"verify_failures\":%lld,\"perf_verified_samples\":%lld,\"samples_ns\":",
        o.op.c_str(), o.group.c_str(), (unsigned long long)o.input_bytes, o.samples_ns.size(),
        o.median_ns, o.p95_ns, o.min_ns, o.max_ns, o.mean_ns, o.mpps,
        o.verified_samples, o.verify_failures, o.perf_verified_samples);
    emit_double_array(f, o.samples_ns);
    std::fprintf(f, ",\"perf\":{\"available\":%s,\"multiplexed\":%s,\"median_instr\":%.1f,\"median_cycles\":%.1f,"
        "\"median_branches\":%.1f,\"median_misses\":%.1f,\"instr_per_byte\":%.8f,\"cycles_per_byte\":%.8f,"
        "\"branches_per_byte\":%.8f,\"misses_per_byte\":%.8f,\"instr\":",
        o.perf_available ? "true" : "false", o.perf_multiplexed ? "true" : "false",
        o.median_instr, o.median_cycles, o.median_branches, o.median_misses,
        o.instr_per_byte, o.cycles_per_byte, o.branches_per_byte, o.misses_per_byte);
    emit_ll_array(f, o.perf_instr);
    std::fputs(",\"cycles\":", f); emit_ll_array(f, o.perf_cycles);
    std::fputs(",\"branches\":", f); emit_ll_array(f, o.perf_branches);
    std::fputs(",\"misses\":", f); emit_ll_array(f, o.perf_misses);
    std::fputs("}}", f);
}

static void emit_item(FILE* f, const ItemResult& it) {
    const double px = (double)it.pixels;
    const double bpp_qoy4 = px > 0 ? (double)it.stream_qoy4 * 8.0 / px : 0.0;
    const double bpp_yuva24 = px > 0 ? (double)it.stream_qn_yuva[0] * 8.0 / px : 0.0;
    const double bpp_yuva245 = px > 0 ? (double)it.stream_qn_yuva[1] * 8.0 / px : 0.0;
    const double bpp_qoi = px > 0 ? (double)it.stream_qoi * 8.0 / px : 0.0;
    const double bpp_rgba24 = px > 0 ? (double)it.stream_qn_rgba[0] * 8.0 / px : 0.0;
    const double bpp_rgba245 = px > 0 ? (double)it.stream_qn_rgba[1] * 8.0 / px : 0.0;
    std::fprintf(f, "{\"name\":\"%s\",\"group\":\"%s\",\"category\":\"%s\",\"width\":%u,\"height\":%u,\"pixels\":%llu,"
        "\"rgba_bytes\":%zu,\"yuva_bytes\":%zu,\"blocks_bytes\":%zu,\"loadavg_before\":\"%s\",\"loadavg_after\":\"%s\","
        "\"tsv_qoi_rgba_bytes\":%lld,\"qoi_tsv_match\":%s,"
        "\"stream_bytes\":{\"qoy4\":%zu,\"qoypp_yuva420p\":%zu,\"qnalpha_yuva420p_2_4\":%zu,\"qnalpha_yuva420p_2_4_5\":%zu,"
        "\"qoi_rgba32\":%zu,\"qnalpha_rgba32_2_4\":%zu,\"qnalpha_rgba32_2_4_5\":%zu},"
        "\"bpp\":{\"qoy4\":%.6f,\"qoypp_yuva420p\":%.6f,\"qnalpha_yuva420p_2_4\":%.6f,\"qnalpha_yuva420p_2_4_5\":%.6f,"
        "\"qoi_rgba32\":%.6f,\"qnalpha_rgba32_2_4\":%.6f,\"qnalpha_rgba32_2_4_5\":%.6f},\"ops\":{\"encode\":[",
        it.name.c_str(), it.group.c_str(), it.category.c_str(), it.W, it.H, (unsigned long long)it.pixels,
        it.rgba_bytes, it.yuva_bytes, it.blocks_bytes, json_escape(it.load_before).c_str(), json_escape(it.load_after).c_str(),
        it.tsv_qoi_rgba_bytes, it.qoi_tsv_match ? "true" : "false",
        it.stream_qoy4, it.stream_qoy4, it.stream_qn_yuva[0], it.stream_qn_yuva[1],
        it.stream_qoi, it.stream_qn_rgba[0], it.stream_qn_rgba[1],
        bpp_qoy4, bpp_qoy4, bpp_yuva24, bpp_yuva245, bpp_qoi, bpp_rgba24, bpp_rgba245);
    for (size_t i = 0; i < it.enc.size(); ++i) { if (i) std::fputc(',', f); emit_op(f, it.enc[i]); }
    std::fputs("],\"decode\":[", f);
    for (size_t i = 0; i < it.dec.size(); ++i) { if (i) std::fputc(',', f); emit_op(f, it.dec[i]); }
    std::fputs("]}}", f);
}

static void print_usage() {
    std::fprintf(stderr,
        "Usage: bench_qoy4 --out FILE [options]\n"
        "  --root DIR              repository root (default .)\n"
        "  --items FILE            items_alpha.tsv (default research/qoi-next/alpha/items_alpha.tsv)\n"
        "  --round N               round number recorded in JSON (default 1)\n"
        "  --samples N             timed samples per op/item/direction (default 25)\n"
        "  --warmup N              warmup iterations per op/item/direction (default 3)\n"
        "  --instr-samples N       perf-counter samples per op/item/direction (default 5; 0 disables)\n"
        "  --cpu N                 CPU to pin to (default 4)\n"
        "  --only a,b,c            restrict to item names\n"
        "  --no-perf               skip perf_event_open instruction counting\n");
}

int main(int argc, char** argv) {
    int samples = 25, warmup = 3, instr_samples = 5, round = 1, cpu = 4;
    std::string root = ".", items_path = "research/qoi-next/alpha/items_alpha.tsv", out_path, only;
    bool use_perf = true;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto need = [&]() -> std::string {
            if (i + 1 >= argc) die("missing value for " + a);
            return std::string(argv[++i]);
        };
        if (a == "--root") root = need();
        else if (a == "--items") items_path = need();
        else if (a == "--out") out_path = need();
        else if (a == "--round") round = std::atoi(need().c_str());
        else if (a == "--samples") samples = std::atoi(need().c_str());
        else if (a == "--warmup") warmup = std::atoi(need().c_str());
        else if (a == "--instr-samples") instr_samples = std::atoi(need().c_str());
        else if (a == "--cpu") cpu = std::atoi(need().c_str());
        else if (a == "--only") only = need();
        else if (a == "--no-perf") use_perf = false;
        else if (a == "--help") { print_usage(); return 0; }
        else die("unknown argument: " + a);
    }
    if (samples < 1 || warmup < 0 || instr_samples < 0) die("bad samples/warmup/instr-samples");
    if (out_path.empty()) die("--out is required");

    const int pinned = pin_cpu(cpu);
    if (pinned < 0) die("cannot pin to CPU " + std::to_string(cpu) + " (result " + std::to_string(pinned) + ")");

    PerfCounters perf;
    bool perf_ok = false;
    if (use_perf && instr_samples > 0) {
        errno = 0;
        perf.open();
        perf_ok = perf.fd[1] >= 0;
        if (!perf_ok) {
            std::fprintf(stderr, "WARNING: perf_event_open(INSTRUCTIONS) unavailable (errno=%d); instr/B marked unavailable\n", errno);
        } else {
            std::fprintf(stderr, "[perf] counters cycles=%d instructions=%d branches=%d misses=%d\n",
                perf.fd[0], perf.fd[1], perf.fd[2], perf.fd[3]);
        }
    }

    std::vector<Item> items = read_items(items_path);
    if (items.empty()) die("no items in " + items_path);
    if (!only.empty()) {
        std::vector<Item> kept;
        std::map<std::string, bool> want;
        std::stringstream ss(only);
        std::string tok;
        while (std::getline(ss, tok, ',')) want[trim_copy(tok)] = true;
        for (size_t i = 0; i < items.size(); ++i) if (want.count(items[i].name)) kept.push_back(items[i]);
        items.swap(kept);
        if (items.empty()) die("--only matched no items");
    }

    const std::string generated = utc_now();
    const std::string load_start = loadavg();
    const std::string model = cpu_model();
    const std::string compiler = __VERSION__;

    std::vector<ItemResult> results;
    long long total_samples = 0, total_verified = 0, total_failures = 0;
    long long total_instr_samples = 0, total_perf_verified = 0, total_perf_failures = 0;

    for (size_t ii = 0; ii < items.size(); ++ii) {
        ItemCtx c;
        std::string err;
        if (!setup_item(items[ii], root, c, err)) die("setup failed for " + items[ii].name + ": " + err);
        ItemResult ir;
        ir.name = items[ii].name; ir.group = items[ii].group; ir.category = items[ii].category;
        ir.W = c.W; ir.H = c.H; ir.pixels = items[ii].pixels;
        ir.rgba_bytes = c.rgba_bytes; ir.yuva_bytes = c.yuva_bytes; ir.blocks_bytes = c.blocks_bytes;
        ir.stream_qoy4 = c.qoy_len;
        ir.stream_qn_yuva[0] = c.qn_yuva_len[0]; ir.stream_qn_yuva[1] = c.qn_yuva_len[1];
        ir.stream_qoi = c.qoi_len;
        ir.stream_qn_rgba[0] = c.qn_rgba_len[0]; ir.stream_qn_rgba[1] = c.qn_rgba_len[1];
        ir.qoi_tsv_match = c.qoi_tsv_match;
        ir.tsv_qoi_rgba_bytes = items[ii].tsv_qoi_rgba_bytes;
        ir.load_before = loadavg();
        run_timing_pass(c, true, samples, warmup, ir.enc, total_samples, total_verified, total_failures);
        run_timing_pass(c, false, samples, warmup, ir.dec, total_samples, total_verified, total_failures);
        if (instr_samples > 0) {
            run_instr_pass(c, true, instr_samples, ir.enc, perf, perf_ok, total_instr_samples, total_perf_verified, total_perf_failures);
            run_instr_pass(c, false, instr_samples, ir.dec, perf, perf_ok, total_instr_samples, total_perf_verified, total_perf_failures);
        }
        ir.load_after = loadavg();
        std::fprintf(stderr, "[round %d item %zu/%zu] %s %ux%u qoy4=%zu qn_yuva=%zu/%zu qoi=%zu qn_rgba=%zu/%zu\n",
            round, ii + 1, items.size(), ir.name.c_str(), ir.W, ir.H, ir.stream_qoy4,
            ir.stream_qn_yuva[0], ir.stream_qn_yuva[1], ir.stream_qoi, ir.stream_qn_rgba[0], ir.stream_qn_rgba[1]);
        results.push_back(ir);
    }
    const std::string load_end = loadavg();

    FILE* f = std::fopen(out_path.c_str(), "wb");
    if (!f) die("cannot open output: " + out_path);
    std::fprintf(f, "{\n\"schema\":\"qoi-next-qoy4-bench-v1\",\n\"generated_utc\":\"%s\",\n\"compiler\":\"%s\",\n"
        "\"cpu_model\":\"%s\",\n\"cpu_requested\":%d,\n\"cpu_pinned\":%d,\n\"round\":%d,\n\"samples\":%d,\n"
        "\"warmup\":%d,\n\"instr_samples\":%d,\n\"loadavg_start\":\"%s\",\n\"loadavg_end\":\"%s\",\n"
        "\"items_count\":%zu,\n\"timed_samples\":%lld,\n\"verified_timed_samples\":%lld,\n\"verify_failures\":%lld,\n"
        "\"instr_samples_total\":%lld,\n\"verified_instr_samples\":%lld,\n\"instr_verify_failures\":%lld,\n"
        "\"perf_available\":%s,\n\"build_flags\":\"%s\",\n\"items\":[\n",
        json_escape(generated).c_str(), json_escape(compiler).c_str(), json_escape(model).c_str(),
        cpu, pinned, round, samples, warmup, instr_samples,
        json_escape(load_start).c_str(), json_escape(load_end).c_str(),
        results.size(), total_samples, total_verified, total_failures,
        total_instr_samples, total_perf_verified, total_perf_failures,
        perf_ok ? "true" : "false", json_escape(QOY4_BENCH_BUILD_FLAGS).c_str());
    for (size_t i = 0; i < results.size(); ++i) {
        if (i) std::fputs(",\n", f);
        emit_item(f, results[i]);
    }
    std::fputs("\n]\n}\n", f);
    if (std::fclose(f) != 0) die("failed writing output: " + out_path);

    std::fprintf(stderr, "[done] round=%d items=%zu timed_samples=%lld verified=%lld verify_failures=%lld "
        "instr_samples=%lld verified=%lld failures=%lld perf_available=%s loadavg_end=%s\n",
        round, results.size(), total_samples, total_verified, total_failures,
        total_instr_samples, total_perf_verified, total_perf_failures, perf_ok ? "true" : "false", load_end.c_str());
    if (total_failures > 0 || total_perf_failures > 0) return 2;
    return 0;
}

