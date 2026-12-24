#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "bench_image.hpp"
#include "bench_stats.hpp"
#include "qoypp_bench_image.hpp"
#include "qoi_ref.hpp"
#include "qoy_ref.h"

#include "qoipp.hpp"
#include "qoypp.hpp"

#include <lz4.h>
#include <lz4frame.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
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
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#if defined(__linux__)
#include <sched.h>
#include <sys/utsname.h>
#include <unistd.h>
#elif defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

namespace {

struct options {
    int samples = 25;
    int warmup = 3;
    int prewarm_ms = 200;
    int cpu = 0;
    std::uint32_t size = 1024;
    std::vector<std::string> cases;
    std::vector<std::string> layouts;
    std::vector<std::string> qoy_pairs;
    std::string directions = "both";
    std::string codec = "both";
    std::string report_path;
    bool list = false;
};

[[noreturn]] void fail(const std::string& message) {
    std::cerr << "codec_compare: error: " << message << "\n";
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

std::string join_list(const std::vector<std::string>& values) {
    std::string out;
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i != 0) out += ',';
        out += values[i];
    }
    return out;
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

void print_usage(std::ostream& os) {
    os << "Usage: codec_compare [options]\n"
       << "\n"
       << "Compares qoipp/qoypp whole-image encode and decode against the upstream\n"
       << "qoi/qoy reference implementations and the LZ4 frame API.\n"
       << "\n"
       << "Options:\n"
       << "  --size N          image width and height (default 1024)\n"
       << "  --samples N       independent timing samples per item (default 25)\n"
       << "  --warmup N        warmup runs per implementation before sampling (default 3)\n"
       << "  --prewarm-ms N    global CPU/cache prewarm before measuring (default 200)\n"
       << "  --cpu N           CPU to pin to; -1 picks the first allowed CPU (default 0)\n"
       << "  --directions D    encode, decode or both (default both)\n"
       << "  --codec C         qoi, qoy or both (default both)\n"
       << "  --cases LIST      comma-separated case ids (exact match)\n"
       << "  --layouts LIST    comma-separated QOY layouts (default yuv420p,nv12,yuva420p)\n"
       << "  --qoy-pairs LIST  comma-separated QOY case:layout pairs, e.g. photo:nv12,alpha:yuva420p\n"
       << "  --report FILE     write the Markdown report to FILE (default stdout)\n"
       << "  --list            list cases, layouts and implementations, then exit\n"
       << "  --help            show this help\n";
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
        } else if (key == "--samples") {
            opts.samples = static_cast<int>(parse_i64(key, need_value()));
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
        } else if (key == "--directions") {
            const std::string v = lower_copy(trim_copy(need_value()));
            if (v != "encode" && v != "decode" && v != "both") fail("--directions must be encode, decode or both");
            opts.directions = v;
        } else if (key == "--codec") {
            const std::string v = lower_copy(trim_copy(need_value()));
            if (v != "qoi" && v != "qoy" && v != "both") fail("--codec must be qoi, qoy or both");
            opts.codec = v;
        } else if (key == "--cases") {
            const std::vector<std::string> parts = split_csv(need_value());
            for (const std::string& p : parts) opts.cases.push_back(p);
        } else if (key == "--layouts") {
            const std::vector<std::string> parts = split_csv(need_value());
            for (const std::string& p : parts) opts.layouts.push_back(p);
        } else if (key == "--qoy-pairs") {
            const std::vector<std::string> parts = split_csv(need_value());
            for (const std::string& p : parts) opts.qoy_pairs.push_back(p);
        } else if (key == "--report") {
            opts.report_path = need_value();
        } else {
            fail("unknown option: " + arg + " (use --help)");
        }
    }
    if (opts.samples < 1) fail("--samples must be positive");
    if (opts.warmup < 0) fail("--warmup must be non-negative");
    if (opts.prewarm_ms < 0) fail("--prewarm-ms must be non-negative");
}

std::string read_cpu_model() {
    std::ifstream in("/proc/cpuinfo");
    std::string line;
    std::string fallback;
    while (std::getline(in, line)) {
        if (line.compare(0, 10, "model name") == 0) {
            const std::size_t colon = line.find(':');
            if (colon != std::string::npos) return trim_copy(line.substr(colon + 1));
        }
        if (line.compare(0, 8, "Hardware") == 0 || line.compare(0, 9, "Processor") == 0) {
            const std::size_t colon = line.find(':');
            if (colon != std::string::npos) fallback = trim_copy(line.substr(colon + 1));
        }
    }
    return fallback.empty() ? std::string("unknown") : fallback;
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

int pin_to_cpu(int requested, std::string& error) {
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
    return chosen;
#else
    (void)requested;
    error = "CPU pinning is only implemented on Linux";
    return -1;
#endif
}

struct meta_info {
    std::string generated_utc = "unknown";
    std::string hostname = "unknown";
    std::string os_sysname = "unknown";
    std::string os_release = "unknown";
    std::string os_machine = "unknown";
    std::string cpu_model = "unknown";
    std::string compiler = "unknown";
    std::string lz4_version = "unknown";
};

meta_info collect_meta() {
    meta_info m;
    char host[256];
    host[0] = '\0';
#if defined(__linux__) || defined(__APPLE__) || defined(__unix__)
    if (gethostname(host, sizeof(host)) == 0) host[sizeof(host) - 1] = '\0';
#endif
    if (host[0] != '\0') m.hostname = host;
#if defined(__linux__)
    struct utsname u;
    if (uname(&u) == 0) {
        m.os_sysname = u.sysname;
        m.os_release = u.release;
        m.os_machine = u.machine;
    }
#endif
    m.cpu_model = read_cpu_model();
#if defined(__clang__)
    m.compiler = std::string("clang ") + __clang_version__;
#elif defined(__GNUC__)
    m.compiler = std::string("gcc ") + __VERSION__;
#endif
    m.lz4_version = LZ4_versionString();
    return m;
}

double now_ns() {
    typedef std::chrono::steady_clock clock_type;
    return std::chrono::duration<double, std::nano>(clock_type::now().time_since_epoch()).count();
}

std::string format_fixed(double value, int precision) {
    std::ostringstream ss;
    ss.setf(std::ios::fixed);
    ss << std::setprecision(precision) << value;
    return ss.str();
}

struct lz4_state {
    LZ4F_preferences_t prefs;
    LZ4F_cctx* cctx = nullptr;
    LZ4F_dctx* dctx = nullptr;
    std::vector<std::uint8_t> input;
    std::vector<std::uint8_t> comp;
    std::vector<std::uint8_t> canonical_comp;
    std::vector<std::uint8_t> decomp;
    std::size_t comp_len = 0;
    std::size_t decomp_len = 0;

    lz4_state() { std::memset(&prefs, 0, sizeof(prefs)); }
    lz4_state(const lz4_state&) = delete;
    lz4_state& operator=(const lz4_state&) = delete;
    ~lz4_state() {
        if (dctx != nullptr) LZ4F_freeDecompressionContext(dctx);
        if (cctx != nullptr) LZ4F_freeCompressionContext(cctx);
    }
};

void lz4_setup(lz4_state& s) {
    std::memset(&s.prefs, 0, sizeof(s.prefs));
    s.prefs.frameInfo.blockSizeID = LZ4F_max64KB;
    s.prefs.frameInfo.blockMode = LZ4F_blockLinked;
    s.prefs.frameInfo.contentChecksumFlag = LZ4F_noContentChecksum;
    s.prefs.compressionLevel = 0;
    s.prefs.autoFlush = 0;
    s.comp.resize(LZ4F_compressFrameBound(s.input.size(), &s.prefs));
    s.decomp.resize(s.input.size() + 16u);
    if (LZ4F_isError(LZ4F_createCompressionContext(&s.cctx, LZ4F_VERSION))) {
        fail("LZ4F_createCompressionContext failed");
    }
    if (LZ4F_isError(LZ4F_createDecompressionContext(&s.dctx, LZ4F_VERSION))) {
        fail("LZ4F_createDecompressionContext failed");
    }
}

std::size_t lz4_encode_once(lz4_state& s) {
    const std::size_t cap = s.comp.size();
    const std::size_t header = LZ4F_compressBegin(s.cctx, s.comp.data(), cap, &s.prefs);
    if (LZ4F_isError(header)) return 0;
    const std::size_t body = LZ4F_compressUpdate(s.cctx, s.comp.data() + header, cap - header,
        s.input.data(), s.input.size(), nullptr);
    if (LZ4F_isError(body)) return 0;
    const std::size_t end = LZ4F_compressEnd(s.cctx, s.comp.data() + header + body,
        cap - header - body, nullptr);
    if (LZ4F_isError(end)) return 0;
    return header + body + end;
}

std::size_t lz4_decode_once(lz4_state& s) {
    const std::uint8_t* const src = s.canonical_comp.data();
    const std::size_t src_size = s.canonical_comp.size();
    std::size_t src_pos = 0;
    std::size_t dst_pos = 0;
    std::size_t ret = 1;
    while (ret != 0) {
        std::size_t consumed = src_size - src_pos;
        std::size_t produced = s.decomp.size() - dst_pos;
        ret = LZ4F_decompress(s.dctx, s.decomp.data() + dst_pos, &produced,
            src + src_pos, &consumed, nullptr);
        if (LZ4F_isError(ret)) return 0;
        src_pos += consumed;
        dst_pos += produced;
        if (ret != 0 && consumed == 0 && produced == 0) return 0;
        if (ret != 0 && src_pos >= src_size) return 0;
    }
    return dst_pos;
}

void lz4_validate(lz4_state& s, const std::string& label) {
    // LZ4F 1.9.3 keeps internal stream state across frames on one context, so
    // the first frame after context creation can differ from later frames.
    // Validate against a repeated encode, which is the steady-state output.
    if (lz4_encode_once(s) == 0) fail("LZ4 frame encode failed for " + label);
    const std::size_t encoded = lz4_encode_once(s);
    if (encoded == 0) fail("LZ4 frame encode failed for " + label);
    s.comp_len = encoded;
    s.canonical_comp.assign(s.comp.data(), s.comp.data() + encoded);
    const std::size_t decoded = lz4_decode_once(s);
    if (decoded != s.input.size()) fail("LZ4 decoded size mismatch for " + label);
    if (decoded != 0 && std::memcmp(s.decomp.data(), s.input.data(), decoded) != 0) {
        fail("LZ4 round-trip bytes mismatch for " + label);
    }
    s.decomp_len = decoded;
}

bool lz4_encode_op(void* p) {
    lz4_state& s = *static_cast<lz4_state*>(p);
    return s.comp_len != 0 && lz4_encode_once(s) != 0;
}

bool lz4_decode_op(void* p) {
    lz4_state& s = *static_cast<lz4_state*>(p);
    return s.decomp_len != 0 && lz4_decode_once(s) == s.decomp_len;
}

struct built_qoi_case {
    std::string id;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint8_t channels = 0;
    std::uint8_t colorspace = 0;
    std::vector<std::uint8_t> pixels;
    std::vector<std::uint8_t> pp_out;
    std::vector<std::uint8_t> pp_decoded;
    std::vector<std::uint8_t> ref_arena;
    std::vector<std::uint8_t> encoded;
    qoipp::desc pp_desc;
    qoi_desc ref_desc;
    lz4_state lz4;
    std::uint64_t encoded_bytes = 0;
};

struct built_qoy_case {
    std::string id;
    qoypp_bench::layout_kind layout = qoypp_bench::layout_kind::yuv420p;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t cw = 0;
    std::uint32_t ch = 0;
    std::uint8_t channels = 0;
    bool alpha = false;
    unsigned ref_colorspace = 0;
    std::vector<std::uint8_t> ref_arena;
    std::vector<std::uint8_t> ref_blocks;
    std::uint64_t ref_blocks_bytes = 0;
    std::vector<std::uint8_t> pp_out;
    qoypp_bench::layout_image image;
    qoypp_bench::layout_image pp_decoded;
    std::vector<std::uint8_t> encoded;
    qoypp::desc pp_desc;
    lz4_state lz4;
    std::uint64_t encoded_bytes = 0;
};

qoipp::bytes_view qoipp_bv(const std::vector<std::uint8_t>& v) {
    return qoipp::bytes_view{v.data(), v.size()};
}

qoipp::byte_buffer qoipp_bb(std::vector<std::uint8_t>& v) {
    return qoipp::byte_buffer{v.data(), v.size()};
}

qoypp::bytes_view qoypp_bv(const std::vector<std::uint8_t>& v) {
    return qoypp::bytes_view{v.data(), v.size()};
}

qoypp::byte_buffer qoypp_bb(std::vector<std::uint8_t>& v) {
    return qoypp::byte_buffer{v.data(), v.size()};
}

std::uint8_t qoypp_format(qoypp_bench::layout_kind layout) noexcept {
    switch (layout) {
    case qoypp_bench::layout_kind::yuv420p: return static_cast<std::uint8_t>(qoypp::yuv420p);
    case qoypp_bench::layout_kind::yuva420p: return static_cast<std::uint8_t>(qoypp::yuva420p);
    case qoypp_bench::layout_kind::nv12: return static_cast<std::uint8_t>(qoypp::nv12);
    }
    return static_cast<std::uint8_t>(qoypp::yuv420p);
}

std::uint64_t qoy_encode_max_size(std::uint32_t width, std::uint32_t height, bool alpha) noexcept {
    const std::uint64_t iw = (static_cast<std::uint64_t>(width) + 1u) & ~1ULL;
    const std::uint64_t ih = (static_cast<std::uint64_t>(height) + 1u) & ~1ULL;
    const std::uint64_t blocks = (iw * ih + 3ULL) >> 2;
    return 14ULL + blocks * (alpha ? 12ULL : 7ULL) + 8ULL;
}

std::uint64_t layout_raw_bytes(const qoypp_bench::layout_image& img) {
    std::uint64_t total = img.y.size();
    if (img.layout == qoypp_bench::layout_kind::nv12) {
        total += img.uv.size();
    } else {
        total += img.u.size();
        total += img.v.size();
        if (img.layout == qoypp_bench::layout_kind::yuva420p) total += img.a.size();
    }
    return total;
}

void flatten_layout(const qoypp_bench::layout_image& img, std::vector<std::uint8_t>& out) {
    out.clear();
    out.insert(out.end(), img.y.begin(), img.y.end());
    if (img.layout == qoypp_bench::layout_kind::nv12) {
        out.insert(out.end(), img.uv.begin(), img.uv.end());
    } else {
        out.insert(out.end(), img.u.begin(), img.u.end());
        out.insert(out.end(), img.v.begin(), img.v.end());
        if (img.layout == qoypp_bench::layout_kind::yuva420p) {
            out.insert(out.end(), img.a.begin(), img.a.end());
        }
    }
}

qoypp::result qoypp_encode_planes(built_qoy_case& c) {
    const qoypp::byte_buffer out{c.pp_out.data(), c.pp_out.size()};
    switch (c.layout) {
    case qoypp_bench::layout_kind::yuv420p:
        return qoypp::encode(c.pp_desc, qoypp_bv(c.image.y), qoypp_bv(c.image.u), qoypp_bv(c.image.v), out);
    case qoypp_bench::layout_kind::yuva420p:
        return qoypp::encode(c.pp_desc, qoypp_bv(c.image.y), qoypp_bv(c.image.u), qoypp_bv(c.image.v),
            qoypp_bv(c.image.a), out);
    case qoypp_bench::layout_kind::nv12:
        return qoypp::encode(c.pp_desc, qoypp_bv(c.image.y), qoypp_bv(c.image.uv), out);
    }
    return qoypp::result{qoypp::error::invalid_argument, 0};
}

qoypp::result qoypp_decode_planes(built_qoy_case& c, qoypp::desc& desc) {
    switch (c.layout) {
    case qoypp_bench::layout_kind::yuv420p:
        return qoypp::decode(qoypp_bv(c.encoded), desc, qoypp_bb(c.pp_decoded.y),
            qoypp_bb(c.pp_decoded.u), qoypp_bb(c.pp_decoded.v));
    case qoypp_bench::layout_kind::yuva420p:
        return qoypp::decode(qoypp_bv(c.encoded), desc, qoypp_bb(c.pp_decoded.y),
            qoypp_bb(c.pp_decoded.u), qoypp_bb(c.pp_decoded.v), qoypp_bb(c.pp_decoded.a));
    case qoypp_bench::layout_kind::nv12:
        return qoypp::decode(qoypp_bv(c.encoded), desc, qoypp_bb(c.pp_decoded.y),
            qoypp_bb(c.pp_decoded.uv));
    }
    return qoypp::result{qoypp::error::invalid_argument, 0};
}

void build_qoi_case(const qoipp_bench::image_spec& spec, std::uint32_t size, built_qoi_case& c) {
    qoipp_bench::image_case img = qoipp_bench::generate_image(spec, size);
    c.id = img.id;
    c.width = img.width;
    c.height = img.height;
    c.channels = img.channels;
    c.colorspace = img.colorspace;
    c.pixels.swap(img.pixels);

    c.pp_desc.width = c.width;
    c.pp_desc.height = c.height;
    c.pp_desc.channels = c.channels;
    c.pp_desc.colorspace = c.colorspace;
    c.ref_desc.width = c.width;
    c.ref_desc.height = c.height;
    c.ref_desc.channels = c.channels;
    c.ref_desc.colorspace = c.colorspace;

    const qoipp::result bound = qoipp::encode_bound(c.pp_desc);
    if (bound.ec != qoipp::error::ok || bound.size == 0) fail("qoipp::encode_bound failed for " + c.id);
    const std::uint64_t pixel_bytes = static_cast<std::uint64_t>(c.pixels.size());
    const std::uint64_t ref_bound = 22ULL + static_cast<std::uint64_t>(c.width) * c.height *
        (static_cast<std::uint64_t>(c.channels) + 1ULL);
    const std::uint64_t encode_bound = std::max(bound.size, ref_bound);
    const std::uint64_t arena_size = std::max(encode_bound, pixel_bytes) + 64ULL;
    if (arena_size > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max())) {
        fail("QOI case too large for buffers: " + c.id);
    }
    c.pp_out.assign(static_cast<std::size_t>(encode_bound), 0u);
    c.pp_decoded.assign(c.pixels.size(), 0u);
    c.ref_arena.assign(static_cast<std::size_t>(arena_size), 0u);

    qoipp_bench::qoi_ref_set_arena(c.ref_arena.data());
    int ref_len = 0;
    void* const ref_ptr = qoi_encode(c.pixels.data(), &c.ref_desc, &ref_len);
    if (ref_ptr == nullptr || ref_len <= 0 || static_cast<std::uint64_t>(ref_len) > ref_bound) {
        fail("qoi_ref encode failed for " + c.id);
    }
    c.encoded.assign(c.ref_arena.data(), c.ref_arena.data() + ref_len);
    c.encoded_bytes = static_cast<std::uint64_t>(c.encoded.size());

    qoi_desc dec_desc;
    std::memset(&dec_desc, 0, sizeof(dec_desc));
    void* const dec_ptr = qoi_decode(c.encoded.data(), static_cast<int>(c.encoded.size()), &dec_desc, 0);
    if (dec_ptr == nullptr) fail("qoi_ref decode failed for " + c.id);
    if (std::memcmp(dec_ptr, c.pixels.data(), c.pixels.size()) != 0) {
        fail("qoi_ref decode bytes mismatch for " + c.id);
    }
    if (dec_desc.width != c.width || dec_desc.height != c.height ||
        dec_desc.channels != c.channels || dec_desc.colorspace != c.colorspace) {
        fail("qoi_ref decoded descriptor mismatch for " + c.id);
    }

    const qoipp::result enc = qoipp::encode(c.pp_desc, qoipp_bv(c.pixels), qoipp_bb(c.pp_out));
    if (enc.ec != qoipp::error::ok) fail("qoipp encode failed for " + c.id);
    if (enc.size != c.encoded_bytes) fail("qoipp encoded size mismatch for " + c.id);
    if (std::memcmp(c.pp_out.data(), c.encoded.data(), c.encoded.size()) != 0) {
        fail("qoipp encoded bytes mismatch for " + c.id);
    }

    qoipp::desc pp_dec{};
    const qoipp::result dec = qoipp::decode(qoipp_bv(c.encoded), pp_dec, qoipp_bb(c.pp_decoded), 0);
    if (dec.ec != qoipp::error::ok) fail("qoipp decode failed for " + c.id);
    if (dec.size != pixel_bytes) fail("qoipp decoded size mismatch for " + c.id);
    if (std::memcmp(c.pp_decoded.data(), c.pixels.data(), c.pixels.size()) != 0) {
        fail("qoipp decode bytes mismatch for " + c.id);
    }
    if (pp_dec.width != c.width || pp_dec.height != c.height ||
        pp_dec.channels != c.channels || pp_dec.colorspace != c.colorspace) {
        fail("qoipp decoded descriptor mismatch for " + c.id);
    }

    c.lz4.input = c.pixels;
    lz4_setup(c.lz4);
    lz4_validate(c.lz4, "qoi/" + c.id);
}

void build_qoy_case(const qoypp_bench::image_spec& spec, qoypp_bench::layout_kind layout,
                    std::uint32_t size, built_qoy_case& c) {
    c.id = spec.id;
    c.layout = layout;
    const std::uint32_t dim = spec.odd ? qoypp_bench::odd_dimension(size) : size;
    c.width = dim;
    c.height = dim;
    c.cw = (dim + 1u) / 2u;
    c.ch = (dim + 1u) / 2u;
    c.alpha = (layout == qoypp_bench::layout_kind::yuva420p);
    c.channels = c.alpha ? 4u : 3u;
    c.ref_colorspace = static_cast<unsigned>(qoypp::srgb);

    const qoypp_bench::planar_image planar = qoypp_bench::generate_planar(spec, c.width, c.height);
    c.image = qoypp_bench::make_layout_image(planar, layout);
    c.ref_blocks = qoypp_bench::make_reference_blocks(planar, c.alpha);
    c.ref_blocks_bytes = static_cast<std::uint64_t>(c.cw) * c.ch * (c.alpha ? 10ULL : 6ULL);

    c.pp_desc.width = c.width;
    c.pp_desc.height = c.height;
    c.pp_desc.format = qoypp_format(layout);
    c.pp_desc.colorspace = static_cast<std::uint8_t>(qoypp::srgb);

    const std::string label = c.id + "/" + qoypp_bench::layout_id(layout);
    const qoypp::result bound = qoypp::encode_bound(c.pp_desc);
    if (bound.ec != qoypp::error::ok || bound.size == 0) {
        fail("qoypp::encode_bound failed for " + label);
    }
    c.pp_out.assign(static_cast<std::size_t>(bound.size), 0u);
    c.pp_decoded = qoypp_bench::make_layout_target(c.width, c.height, layout);

    const std::uint64_t ycbcra_bytes = c.ref_blocks_bytes;
    const std::uint64_t arena_max = std::max(qoy_encode_max_size(c.width, c.height, c.alpha), ycbcra_bytes) + 64ULL;
    if (arena_max > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max())) {
        fail("QOY case too large for buffers: " + label);
    }
    c.ref_arena.assign(static_cast<std::size_t>(arena_max), 0u);
    qoy_ref_set_arena(c.ref_arena.data());

    const int ref_len = qoy_ref_encode_blocks(c.ref_blocks.data(), c.width, c.height,
        static_cast<unsigned>(c.channels), c.ref_colorspace);
    if (ref_len <= 0 || static_cast<std::uint64_t>(ref_len) > static_cast<std::uint64_t>(c.ref_arena.size())) {
        fail("qoy_ref encode failed for " + label);
    }
    c.encoded.assign(c.ref_arena.data(), c.ref_arena.data() + ref_len);
    c.encoded_bytes = static_cast<std::uint64_t>(c.encoded.size());

    if (qoy_ref_decode_blocks(c.encoded.data(), static_cast<int>(c.encoded.size()),
            static_cast<unsigned>(c.channels)) != 0) {
        fail("qoy_ref decode failed for " + label);
    }
    if (std::memcmp(c.ref_arena.data(), c.ref_blocks.data(),
            static_cast<std::size_t>(c.ref_blocks_bytes)) != 0) {
        fail("qoy_ref decode blocks mismatch for " + label);
    }

    const qoypp::result enc = qoypp_encode_planes(c);
    if (enc.ec != qoypp::error::ok) fail("qoypp encode failed for " + label);
    if (enc.size != c.encoded_bytes) fail("qoypp encoded size mismatch for " + label);
    if (std::memcmp(c.pp_out.data(), c.encoded.data(), c.encoded.size()) != 0) {
        fail("qoypp encoded bytes mismatch for " + label);
    }

    qoypp::desc dec_desc{};
    const qoypp::result dec = qoypp_decode_planes(c, dec_desc);
    if (dec.ec != qoypp::error::ok) fail("qoypp decode failed for " + label);
    if (dec.size != layout_raw_bytes(c.image)) fail("qoypp decoded size mismatch for " + label);
    if (!qoypp_bench::layout_image_equal(c.pp_decoded, c.image)) {
        fail("qoypp decoded planes mismatch for " + label);
    }
    const std::uint8_t header_format = static_cast<std::uint8_t>(
        c.alpha ? qoypp::yuva420p : qoypp::yuv420p);
    if (dec_desc.width != c.width || dec_desc.height != c.height ||
        dec_desc.format != header_format || dec_desc.colorspace != c.pp_desc.colorspace) {
        fail("qoypp decoded descriptor mismatch for " + label);
    }

    flatten_layout(c.image, c.lz4.input);
    lz4_setup(c.lz4);
    lz4_validate(c.lz4, "qoy/" + label);
}

bool qoipp_encode_op(void* p) {
    built_qoi_case& c = *static_cast<built_qoi_case*>(p);
    const qoipp::result r = qoipp::encode(c.pp_desc, qoipp_bv(c.pixels), qoipp_bb(c.pp_out));
    return r.ec == qoipp::error::ok;
}

bool qoipp_decode_op(void* p) {
    built_qoi_case& c = *static_cast<built_qoi_case*>(p);
    qoipp::desc dec{};
    const qoipp::result r = qoipp::decode(qoipp_bv(c.encoded), dec, qoipp_bb(c.pp_decoded), 0);
    return r.ec == qoipp::error::ok;
}

bool qoi_ref_encode_op(void* p) {
    built_qoi_case& c = *static_cast<built_qoi_case*>(p);
    int len = 0;
    void* const out = qoi_encode(c.pixels.data(), &c.ref_desc, &len);
    return out != nullptr && len > 0;
}

bool qoi_ref_decode_op(void* p) {
    built_qoi_case& c = *static_cast<built_qoi_case*>(p);
    qoi_desc desc;
    std::memset(&desc, 0, sizeof(desc));
    void* const out = qoi_decode(c.encoded.data(), static_cast<int>(c.encoded.size()), &desc, 0);
    return out != nullptr;
}

bool qoypp_encode_op(void* p) {
    built_qoy_case& c = *static_cast<built_qoy_case*>(p);
    const qoypp::result r = qoypp_encode_planes(c);
    return r.ec == qoypp::error::ok;
}

bool qoypp_decode_op(void* p) {
    built_qoy_case& c = *static_cast<built_qoy_case*>(p);
    qoypp::desc desc{};
    const qoypp::result r = qoypp_decode_planes(c, desc);
    return r.ec == qoypp::error::ok;
}

bool qoy_ref_encode_op(void* p) {
    built_qoy_case& c = *static_cast<built_qoy_case*>(p);
    const int len = qoy_ref_encode_blocks(c.ref_blocks.data(), c.width, c.height,
        static_cast<unsigned>(c.channels), c.ref_colorspace);
    return len > 0;
}

bool qoy_ref_decode_op(void* p) {
    built_qoy_case& c = *static_cast<built_qoy_case*>(p);
    return qoy_ref_decode_blocks(c.encoded.data(), static_cast<int>(c.encoded.size()),
        static_cast<unsigned>(c.channels)) == 0;
}

struct timed_op {
    const char* name;
    bool (*encode)(void*);
    bool (*decode)(void*);
    void* ctx;
};

struct impl_measurement {
    std::string name;
    std::uint64_t encoded_bytes = 0;
    bool has_encode = false;
    bool has_decode = false;
    double encode_mpix = 0.0;
    double decode_mpix = 0.0;
};

struct scenario_result {
    std::string scenario;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<impl_measurement> impls;
};

void prewarm_ops(const std::vector<timed_op>& ops, int prewarm_ms, const std::string& label) {
    if (prewarm_ms <= 0) return;
    const double target = static_cast<double>(prewarm_ms) * 1e6;
    const double start = now_ns();
    const timed_op& ref = ops[1];
    do {
        if (!ref.encode(ref.ctx)) fail("prewarm encode failed for " + label);
        if (!ref.decode(ref.ctx)) fail("prewarm decode failed for " + label);
    } while (now_ns() - start < target);
}

void measure_direction(const std::vector<timed_op>& ops, int samples, int warmup,
                       const std::string& scenario, const char* dir,
                       bool encode_direction, double pixels, scenario_result& out) {
    const std::size_t n = ops.size();
    for (int w = 0; w < warmup; ++w) {
        for (std::size_t i = 0; i < n; ++i) {
            const bool ok = encode_direction ? ops[i].encode(ops[i].ctx) : ops[i].decode(ops[i].ctx);
            if (!ok) fail(std::string("warmup ") + dir + " failed for " + scenario + "/" + ops[i].name);
        }
    }
    std::vector<std::vector<double>> times(n);
    for (std::size_t i = 0; i < n; ++i) times[i].reserve(static_cast<std::size_t>(samples));
    for (int s = 0; s < samples; ++s) {
        for (std::size_t k = 0; k < n; ++k) {
            const std::size_t i = (static_cast<std::size_t>(s) + k) % n;
            const double t0 = now_ns();
            const bool ok = encode_direction ? ops[i].encode(ops[i].ctx) : ops[i].decode(ops[i].ctx);
            const double t1 = now_ns();
            if (!ok) fail(std::string("timed ") + dir + " failed for " + scenario + "/" + ops[i].name);
            times[i].push_back(t1 - t0);
        }
    }
    for (std::size_t i = 0; i < n; ++i) {
        std::vector<double>& v = times[i];
        std::sort(v.begin(), v.end());
        const double median_ns = qoipp_bench::median_sorted(v);
        const double sec = median_ns * 1e-9;
        const double mpix = (sec > 0.0) ? (pixels / sec / 1e6) : 0.0;
        if (encode_direction) {
            out.impls[i].has_encode = true;
            out.impls[i].encode_mpix = mpix;
        } else {
            out.impls[i].has_decode = true;
            out.impls[i].decode_mpix = mpix;
        }
    }
}

void measure_impls(const std::vector<timed_op>& ops, const std::vector<std::uint64_t>& encoded_sizes,
                   std::uint32_t width, std::uint32_t height, const options& opts,
                   bool measure_encode, bool measure_decode, scenario_result& out) {
    const std::size_t n = ops.size();
    out.impls.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        out.impls[i].name = ops[i].name;
        out.impls[i].encoded_bytes = encoded_sizes[i];
    }
    const double pixels = static_cast<double>(width) * static_cast<double>(height);
    if (measure_encode) {
        measure_direction(ops, opts.samples, opts.warmup, out.scenario, "encode", true, pixels, out);
    }
    if (measure_decode) {
        measure_direction(ops, opts.samples, opts.warmup, out.scenario, "decode", false, pixels, out);
    }
}

void append_section(std::ostringstream& out, const char* title, const char* baseline,
                    const std::vector<scenario_result>& scenarios) {
    out << "## " << title << "\n\n";
    out << "| 场景 | 实现 | bps | 编码 MP/s | 解码 MP/s | bps 相对 " << baseline
        << " | 编码相对 " << baseline << " | 解码相对 " << baseline << " |\n";
    out << "| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |\n";
    for (std::size_t s = 0; s < scenarios.size(); ++s) {
        const scenario_result& sr = scenarios[s];
        const double pixels = static_cast<double>(sr.width) * static_cast<double>(sr.height);
        const double base_bps = (pixels > 0.0)
            ? static_cast<double>(sr.impls[0].encoded_bytes) * 8.0 / pixels : 0.0;
        for (std::size_t i = 0; i < sr.impls.size(); ++i) {
            const impl_measurement& m = sr.impls[i];
            const impl_measurement& base = sr.impls[0];
            const double bps = (pixels > 0.0)
                ? static_cast<double>(m.encoded_bytes) * 8.0 / pixels : 0.0;
            const double bps_rel = (base_bps > 0.0) ? (bps / base_bps * 100.0) : 0.0;
            std::string bps_rel_text = (i == 0) ? std::string("100.0%") : (format_fixed(bps_rel, 1) + "%");
            std::string enc_text = "-";
            std::string enc_rel_text = "-";
            if (m.has_encode) {
                enc_text = format_fixed(m.encode_mpix, 2);
                if (i == 0) enc_rel_text = "100.0%";
                else if (base.has_encode && base.encode_mpix > 0.0) {
                    enc_rel_text = format_fixed(m.encode_mpix / base.encode_mpix * 100.0, 1) + "%";
                }
            }
            std::string dec_text = "-";
            std::string dec_rel_text = "-";
            if (m.has_decode) {
                dec_text = format_fixed(m.decode_mpix, 2);
                if (i == 0) dec_rel_text = "100.0%";
                else if (base.has_decode && base.decode_mpix > 0.0) {
                    dec_rel_text = format_fixed(m.decode_mpix / base.decode_mpix * 100.0, 1) + "%";
                }
            }
            out << "| " << sr.scenario << " | " << m.name << " | "
                << format_fixed(bps, 3) << " | " << enc_text << " | " << dec_text << " | "
                << bps_rel_text << " | " << enc_rel_text << " | " << dec_rel_text << " |\n";
        }
    }
    out << "\n";
}

std::string build_report(const options& opts, const meta_info& meta, int pinned_cpu,
                         const std::string& layouts_config,
                         const std::vector<scenario_result>& qoi_results,
                         const std::vector<scenario_result>& qoy_results) {
    std::ostringstream out;
    out << "# qoipp / qoypp codec comparison\n\n";
    out << "- Generated: " << meta.generated_utc << "\n";
    out << "- Host: " << meta.hostname << "\n";
    out << "- Platform: " << meta.os_sysname << " " << meta.os_release << " " << meta.os_machine << "\n";
    out << "- CPU: " << meta.cpu_model << "\n";
    out << "- Compiler: " << meta.compiler << "\n";
    out << "- LZ4: " << meta.lz4_version << "\n";
    out << "- Configuration: size=" << opts.size
        << ", samples=" << opts.samples
        << ", warmup=" << opts.warmup
        << ", prewarm_ms=" << opts.prewarm_ms
        << ", cpu=" << opts.cpu
        << ", pinned_cpu=" << (pinned_cpu >= 0 ? std::to_string(pinned_cpu) : std::string("none"))
        << ", directions=" << opts.directions
        << ", codec=" << opts.codec
        << ", cases=" << (opts.cases.empty() ? std::string("all") : join_list(opts.cases))
        << ", layouts=" << layouts_config << "\n\n";
    if (!qoi_results.empty()) append_section(out, "QOI", "qoipp", qoi_results);
    if (!qoy_results.empty()) append_section(out, "QOY", "qoypp", qoy_results);
    return out.str();
}

bool id_matches(const std::string& id, const std::vector<std::string>& filters) {
    if (filters.empty()) return true;
    for (std::size_t i = 0; i < filters.size(); ++i) {
        if (id == filters[i]) return true;
    }
    return false;
}

bool layout_from_id(const std::string& id, qoypp_bench::layout_kind& out) {
    const std::vector<qoypp_bench::layout_kind> layouts = qoypp_bench::layout_list();
    for (std::size_t i = 0; i < layouts.size(); ++i) {
        if (id == qoypp_bench::layout_id(layouts[i])) {
            out = layouts[i];
            return true;
        }
    }
    return false;
}

void print_list(const std::vector<qoipp_bench::image_spec>& qoi_specs,
                const std::vector<const qoypp_bench::image_spec*>& qoy_specs) {
    std::cout << "QOI cases:\n";
    for (std::size_t i = 0; i < qoi_specs.size(); ++i) {
        std::cout << "  " << qoi_specs[i].id << " - " << qoi_specs[i].description << "\n";
    }
    std::cout << "QOY cases:\n";
    for (std::size_t i = 0; i < qoy_specs.size(); ++i) {
        std::cout << "  " << qoy_specs[i]->id << " - " << qoy_specs[i]->description << "\n";
    }
    std::cout << "QOY layouts:\n";
    const std::vector<qoypp_bench::layout_kind> layouts = qoypp_bench::layout_list();
    for (std::size_t i = 0; i < layouts.size(); ++i) {
        std::cout << "  " << qoypp_bench::layout_id(layouts[i]) << " - "
                  << qoypp_bench::layout_label(layouts[i]) << "\n";
    }
    std::cout << "Implementations:\n";
    std::cout << "  QOI: qoipp, qoi (third_party/qoi.h), LZ4 (frame API)\n";
    std::cout << "  QOY: qoypp, qoy (third_party/qoy.h), LZ4 (frame API)\n";
}

} // namespace

int main(int argc, char** argv) {
    options opts;
    parse_options(argc, argv, opts);

    const std::vector<qoipp_bench::image_spec> qoi_specs = qoipp_bench::image_specs();
    const std::vector<qoypp_bench::image_spec> qoy_all = qoypp_bench::image_specs();
    std::vector<const qoypp_bench::image_spec*> qoy_specs;
    for (std::size_t i = 0; i < qoy_all.size(); ++i) {
        if (qoy_all[i].content != qoypp_bench::content_kind::external_nv12) qoy_specs.push_back(&qoy_all[i]);
    }

    if (opts.list) {
        print_list(qoi_specs, qoy_specs);
        return 0;
    }

    for (std::size_t i = 0; i < opts.cases.size(); ++i) {
        bool found = false;
        for (std::size_t j = 0; j < qoi_specs.size(); ++j) {
            if (qoi_specs[j].id == opts.cases[i]) found = true;
        }
        for (std::size_t j = 0; j < qoy_specs.size(); ++j) {
            if (qoy_specs[j]->id == opts.cases[i]) found = true;
        }
        if (!found) fail("unknown case filter: " + opts.cases[i]);
    }

    std::vector<std::pair<const qoypp_bench::image_spec*, qoypp_bench::layout_kind>> qoy_scenarios;
    std::string layouts_config;
    if (!opts.qoy_pairs.empty()) {
        if (!opts.layouts.empty()) fail("use either --layouts or --qoy-pairs, not both");
        for (std::size_t i = 0; i < opts.qoy_pairs.size(); ++i) {
            const std::string& token = opts.qoy_pairs[i];
            const std::size_t colon = token.find(':');
            if (colon == std::string::npos) fail("invalid --qoy-pairs entry: " + token);
            const std::string id = trim_copy(token.substr(0, colon));
            const std::string layout_name = trim_copy(token.substr(colon + 1));
            qoypp_bench::layout_kind layout;
            if (!layout_from_id(layout_name, layout)) fail("unknown layout in --qoy-pairs: " + layout_name);
            bool found = false;
            for (std::size_t j = 0; j < qoy_specs.size(); ++j) {
                if (qoy_specs[j]->id == id) {
                    qoy_scenarios.emplace_back(qoy_specs[j], layout);
                    found = true;
                    break;
                }
            }
            if (!found) fail("unknown case in --qoy-pairs: " + id);
        }
        layouts_config = join_list(opts.qoy_pairs);
    } else {
        std::vector<qoypp_bench::layout_kind> selected_layouts;
        if (opts.layouts.empty()) {
            selected_layouts.push_back(qoypp_bench::layout_kind::yuv420p);
            selected_layouts.push_back(qoypp_bench::layout_kind::nv12);
            selected_layouts.push_back(qoypp_bench::layout_kind::yuva420p);
        } else {
            for (std::size_t i = 0; i < opts.layouts.size(); ++i) {
                qoypp_bench::layout_kind layout;
                if (!layout_from_id(opts.layouts[i], layout)) fail("unknown layout: " + opts.layouts[i]);
                selected_layouts.push_back(layout);
            }
        }
        std::vector<std::string> layout_names;
        for (std::size_t i = 0; i < selected_layouts.size(); ++i) {
            layout_names.push_back(qoypp_bench::layout_id(selected_layouts[i]));
        }
        layouts_config = join_list(layout_names);
        for (std::size_t i = 0; i < qoy_specs.size(); ++i) {
            if (!id_matches(qoy_specs[i]->id, opts.cases)) continue;
            for (std::size_t j = 0; j < selected_layouts.size(); ++j) {
                qoy_scenarios.emplace_back(qoy_specs[i], selected_layouts[j]);
            }
        }
    }

    std::string pin_error;
    const int pinned_cpu = pin_to_cpu(opts.cpu, pin_error);
    if (pinned_cpu < 0) {
        if (pin_error == "CPU pinning is only implemented on Linux") {
            std::cerr << "codec_compare: warning: " << pin_error << "\n";
        } else {
            fail(pin_error);
        }
    }
    meta_info meta = collect_meta();
    meta.generated_utc = utc_now();

    const bool measure_encode = (opts.directions != "decode");
    const bool measure_decode = (opts.directions != "encode");
    const bool do_qoi = (opts.codec != "qoy");
    const bool do_qoy = (opts.codec != "qoi");

    std::vector<scenario_result> qoi_results;
    std::vector<scenario_result> qoy_results;
    bool prewarmed = false;

    if (do_qoi) {
        for (std::size_t i = 0; i < qoi_specs.size(); ++i) {
            const qoipp_bench::image_spec& spec = qoi_specs[i];
            if (!id_matches(spec.id, opts.cases)) continue;
            std::cerr << "[qoi] " << spec.id << " " << opts.size << "x" << opts.size << "\n";
            built_qoi_case c;
            build_qoi_case(spec, opts.size, c);
            std::vector<timed_op> ops;
            ops.push_back(timed_op{"qoipp", qoipp_encode_op, qoipp_decode_op, &c});
            ops.push_back(timed_op{"qoi", qoi_ref_encode_op, qoi_ref_decode_op, &c});
            ops.push_back(timed_op{"LZ4", lz4_encode_op, lz4_decode_op, &c.lz4});
            if (!prewarmed) {
                prewarm_ops(ops, opts.prewarm_ms, "qoi/" + c.id);
                prewarmed = true;
            }
            std::vector<std::uint64_t> sizes;
            sizes.push_back(c.encoded_bytes);
            sizes.push_back(c.encoded_bytes);
            sizes.push_back(static_cast<std::uint64_t>(c.lz4.comp_len));
            scenario_result sr;
            sr.scenario = c.id;
            sr.width = c.width;
            sr.height = c.height;
            measure_impls(ops, sizes, c.width, c.height, opts, measure_encode, measure_decode, sr);
            qoi_results.push_back(sr);
        }
    }

    if (do_qoy) {
        for (std::size_t i = 0; i < qoy_scenarios.size(); ++i) {
            const qoypp_bench::image_spec& spec = *qoy_scenarios[i].first;
            const qoypp_bench::layout_kind layout = qoy_scenarios[i].second;
            const std::string scenario = spec.id + "/" + qoypp_bench::layout_id(layout);
                std::cerr << "[qoy] " << scenario << " " << opts.size << "x" << opts.size << "\n";
                built_qoy_case c;
                build_qoy_case(spec, layout, opts.size, c);
                std::vector<timed_op> ops;
                ops.push_back(timed_op{"qoypp", qoypp_encode_op, qoypp_decode_op, &c});
                ops.push_back(timed_op{"qoy", qoy_ref_encode_op, qoy_ref_decode_op, &c});
                ops.push_back(timed_op{"LZ4", lz4_encode_op, lz4_decode_op, &c.lz4});
                if (!prewarmed) {
                    prewarm_ops(ops, opts.prewarm_ms, "qoy/" + scenario);
                    prewarmed = true;
                }
                std::vector<std::uint64_t> sizes;
                sizes.push_back(c.encoded_bytes);
                sizes.push_back(c.encoded_bytes);
                sizes.push_back(static_cast<std::uint64_t>(c.lz4.comp_len));
                scenario_result sr;
                sr.scenario = scenario;
                sr.width = c.width;
                sr.height = c.height;
                measure_impls(ops, sizes, c.width, c.height, opts, measure_encode, measure_decode, sr);
                qoy_results.push_back(sr);
        }
    }

    if (qoi_results.empty() && qoy_results.empty()) {
        fail("no benchmark rows selected (check --codec/--cases/--layouts/--qoy-pairs)");
    }

    meta.generated_utc = utc_now();
    const std::string report = build_report(opts, meta, pinned_cpu, layouts_config, qoi_results, qoy_results);
    if (opts.report_path.empty()) {
        std::cout << report;
    } else {
        std::ofstream out(opts.report_path.c_str());
        if (!out) fail("cannot open report file: " + opts.report_path);
        out << report;
        if (!out) fail("failed writing report file: " + opts.report_path);
        std::cerr << "report written to " << opts.report_path << "\n";
    }
    return 0;
}
