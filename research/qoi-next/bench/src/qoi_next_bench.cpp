// QOI Next B-stage candidate benchmark (WSL x86-64, C++14).
// Measures, per input scenario, the baselines (memcpy, LZ4 Frame, qoipp / qoypp)
// and the prototype configurations (dictionary / bit-width / RGB transform /
// 4:2:0 predictors / RAW skip / long match / tag grouping / slices / SWAR).
// Each timed sample is verified: an encode sample is decoded back and compared
// with the input, a decode sample is compared with the input. Timing is wall
// clock (CLOCK_MONOTONIC_RAW) + TSC, with per-thread perf_event_open counters
// for hardware cycles/instructions/branch data. All buffers are preallocated.
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <sched.h>
#include <sys/syscall.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <linux/perf_event.h>
#include <x86intrin.h>

#include "qoi_next_proto.h"
#include "qoipp.hpp"
#include "qoypp.hpp"
#include "bench_image.hpp"
#include "qoypp_bench_image.hpp"
#include "lz4.h"
#include "lz4frame.h"

namespace {

void fail(const std::string& msg) {
    std::fprintf(stderr, "qoi_next_bench: %s\n", msg.c_str());
    std::exit(1);
}

double now_raw_ns() {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) fail("clock_gettime failed");
    return static_cast<double>(ts.tv_sec) * 1e9 + static_cast<double>(ts.tv_nsec);
}

uint64_t rdtscp_now() {
    unsigned aux = 0;
    _mm_lfence();
    return static_cast<uint64_t>(__rdtscp(&aux));
}

double median_sorted(const std::vector<double>& v) {
    if (v.empty()) return 0.0;
    const std::size_t n = v.size();
    if (n % 2 == 1) return v[n / 2];
    return 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

double percentile_sorted(const std::vector<double>& v, double p) {
    if (v.empty()) return 0.0;
    const double idx = p * static_cast<double>(v.size() - 1);
    const std::size_t lo = static_cast<std::size_t>(idx);
    const std::size_t hi = lo + 1 < v.size() ? lo + 1 : lo;
    const double frac = idx - static_cast<double>(lo);
    return v[lo] * (1.0 - frac) + v[hi] * frac;
}

double median_of(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    return median_sorted(v);
}

std::string utc_now() {
    const std::time_t t = std::time(nullptr);
    std::tm tm;
    gmtime_r(&t, &tm);
    char buf[40];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
    return std::string(buf);
}

std::string json_escape(const std::string& s) {
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (c == '"' || c == '\\') out += '\\';
        if (c == '\n') { out += "\\n"; continue; }
        out += c;
    }
    return out;
}

std::string read_small_file(const std::string& path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    std::string s((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return s;
}

std::string trim_copy(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\n' || s[a] == '\r' || s[a] == '\t')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\n' || s[b - 1] == '\r' || s[b - 1] == '\t')) --b;
    return s.substr(a, b - a);
}

std::string cpu_model() {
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

std::string compiler_string() {
#if defined(__clang__)
    return std::string("clang ") + __clang_version__;
#elif defined(__GNUC__)
    return std::string("g++ ") + __VERSION__;
#else
    return "unknown";
#endif
}

std::string loadavg_string() {
    std::string s = read_small_file("/proc/loadavg");
    return trim_copy(s);
}

cpu_set_t g_allowed_mask;
bool g_allowed_ready = false;

void init_allowed_mask() {
    CPU_ZERO(&g_allowed_mask);
    if (sched_getaffinity(0, sizeof g_allowed_mask, &g_allowed_mask) != 0) fail("sched_getaffinity failed");
    g_allowed_ready = true;
}

bool cpu_allowed(int cpu) {
    if (!g_allowed_ready) init_allowed_mask();
    return cpu >= 0 && cpu < CPU_SETSIZE && CPU_ISSET(cpu, &g_allowed_mask);
}

void pin_cpu(int cpu) {
    if (!cpu_allowed(cpu)) fail("CPU " + std::to_string(cpu) + " is not allowed by the affinity mask");
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu, &set);
    if (sched_setaffinity(0, sizeof set, &set) != 0) fail("sched_setaffinity(" + std::to_string(cpu) + ") failed");
}

// ---------------------------------------------------------------------------
// perf_event_open counters (per-thread, exclude kernel/hv)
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
        const int r = static_cast<int>(syscall(__NR_perf_event_open, &pe, 0, -1, -1, 0));
        return r < 0 ? -1 : r;
    }

    void open() {
        fd[0] = open_one(PERF_COUNT_HW_CPU_CYCLES);
        fd[1] = open_one(PERF_COUNT_HW_INSTRUCTIONS);
        fd[2] = open_one(PERF_COUNT_HW_BRANCH_INSTRUCTIONS);
        fd[3] = open_one(PERF_COUNT_HW_BRANCH_MISSES);
    }

    void close_all() {
        for (int i = 0; i < NC; ++i) {
            if (fd[i] >= 0) ::close(fd[i]);
            fd[i] = -1;
        }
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
            if (read(fd[i], &r, sizeof r) == static_cast<ssize_t>(sizeof r)) {
                double v = static_cast<double>(r.value);
                if (r.time_running > 0 && r.time_running < r.time_enabled) {
                    multiplexed = true;
                    v = v * static_cast<double>(r.time_enabled) / static_cast<double>(r.time_running);
                }
                out[i] = static_cast<long long>(v + 0.5);
            }
        }
    }
};

// ---------------------------------------------------------------------------
// Scenarios
// ---------------------------------------------------------------------------
enum class Layout { RGB24, RGBA32, I420, NV12, YUVA420P };

const char* layout_name(Layout l) {
    switch (l) {
        case Layout::RGB24: return "rgb24";
        case Layout::RGBA32: return "rgba32";
        case Layout::I420: return "i420";
        case Layout::NV12: return "nv12";
        case Layout::YUVA420P: return "yuva420p";
    }
    return "?";
}

bool layout_is_rgb(Layout l) { return l == Layout::RGB24 || l == Layout::RGBA32; }

uint8_t qn_format_of(Layout l) {
    switch (l) {
        case Layout::RGB24: return 0x03u;
        case Layout::RGBA32: return 0x04u;
        case Layout::I420: return 0xD0u;
        case Layout::NV12: return 0xB0u;
        case Layout::YUVA420P: return 0xD4u;
    }
    return 0;
}

struct PlaneInfo {
    std::size_t offset = 0;
    std::size_t bytes = 0;
    std::size_t stride = 0;
    uint32_t rows = 0;
};

struct Scenario {
    std::string id;
    std::string family;   // "gen" | "real"
    std::string content;  // photo / ui / gradient / noise / alpha / win_imgN
    Layout layout = Layout::RGB24;
    uint32_t width = 0, height = 0, cw = 0, ch = 0;
    std::vector<uint8_t> raw;
    PlaneInfo planes[4];
    int nplanes = 0;
    uint8_t qoi_channels = 0;
    uint8_t qoi_colorspace = 0;
};

Scenario finish_scenario(Scenario s) {
    const std::size_t w = s.width, h = s.height;
    s.cw = static_cast<uint32_t>((w + 1) / 2);
    s.ch = static_cast<uint32_t>((h + 1) / 2);
    const std::size_t cw = s.cw, ch = s.ch;
    if (layout_is_rgb(s.layout)) {
        const std::size_t bytes_per_pixel = s.layout == Layout::RGB24 ? 3u : 4u;
        if (s.raw.size() != w * h * bytes_per_pixel) fail("RGB raw size mismatch for " + s.id);
        s.nplanes = 1;
        s.planes[0] = PlaneInfo{0, s.raw.size(), w * bytes_per_pixel, s.height};
        if (s.qoi_channels == 0) s.qoi_channels = static_cast<uint8_t>(bytes_per_pixel);
    } else if (s.layout == Layout::NV12) {
        if (s.raw.size() != w * h + 2u * cw * ch) fail("NV12 raw size mismatch for " + s.id);
        s.nplanes = 2;
        s.planes[0] = PlaneInfo{0, w * h, w, s.height};
        s.planes[1] = PlaneInfo{w * h, 2u * cw * ch, 2u * cw, s.ch};
    } else {
        const bool alpha = s.layout == Layout::YUVA420P;
        const std::size_t expect = w * h + 2u * cw * ch + (alpha ? w * h : 0u);
        if (s.raw.size() != expect) fail("planar YUV raw size mismatch for " + s.id);
        s.nplanes = alpha ? 4 : 3;
        s.planes[0] = PlaneInfo{0, w * h, w, s.height};
        s.planes[1] = PlaneInfo{w * h, cw * ch, cw, s.ch};
        s.planes[2] = PlaneInfo{w * h + cw * ch, cw * ch, cw, s.ch};
        if (alpha) s.planes[3] = PlaneInfo{w * h + 2u * cw * ch, w * h, w, s.height};
    }
    return s;
}

std::vector<uint8_t> read_binary_file(const std::string& path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) fail("cannot open " + path);
    in.seekg(0, std::ios::end);
    const std::streamoff n = in.tellg();
    if (n < 0) fail("cannot size " + path);
    in.seekg(0, std::ios::beg);
    std::vector<uint8_t> v(static_cast<std::size_t>(n));
    if (n > 0) in.read(reinterpret_cast<char*>(v.data()), n);
    if (!in) fail("short read on " + path);
    return v;
}

std::vector<Scenario> build_scenarios(int dim) {
    std::vector<Scenario> out;

    // Generated RGB / RGBA (same generator as codec_compare's QOI cases).
    {
        const std::vector<qoipp_bench::image_spec> specs = qoipp_bench::image_specs();
        for (std::size_t i = 0; i < specs.size(); ++i) {
            const std::string& sid = specs[i].id;
            if (sid != "photo_3ch" && sid != "ui_3ch" && sid != "gradient_3ch" &&
                sid != "noise_3ch" && sid != "alpha_4ch") continue;
            qoipp_bench::image_case img = qoipp_bench::generate_image(specs[i], static_cast<uint32_t>(dim));
            Scenario s;
            const std::size_t us = sid.find('_');
            s.content = sid.substr(0, us);
            s.family = "gen";
            s.layout = img.channels == 3 ? Layout::RGB24 : Layout::RGBA32;
            s.id = "gen/" + s.content + "/" + layout_name(s.layout);
            s.width = img.width;
            s.height = img.height;
            s.qoi_channels = img.channels;
            s.qoi_colorspace = img.colorspace;
            s.raw.swap(img.pixels);
            out.push_back(finish_scenario(s));
        }
    }

    // Generated YUV 4:2:0: same generator as codec_compare's QOY cases.
    {
        const std::vector<qoypp_bench::image_spec> specs = qoypp_bench::image_specs();
        for (std::size_t i = 0; i < specs.size(); ++i) {
            const qoypp_bench::image_spec& sp = specs[i];
            if (sp.content == qoypp_bench::content_kind::external_nv12 || sp.odd) continue;
            const qoypp_bench::planar_image planar =
                qoypp_bench::generate_planar(sp, static_cast<uint32_t>(dim), static_cast<uint32_t>(dim));
            std::vector<qoypp_bench::layout_kind> kinds;
            kinds.push_back(qoypp_bench::layout_kind::yuv420p);
            kinds.push_back(qoypp_bench::layout_kind::nv12);
            if (sp.content == qoypp_bench::content_kind::alpha) kinds.push_back(qoypp_bench::layout_kind::yuva420p);
            for (std::size_t k = 0; k < kinds.size(); ++k) {
                const qoypp_bench::layout_kind lk = kinds[k];
                const qoypp_bench::layout_image li = qoypp_bench::make_layout_image(planar, lk);
                Scenario s;
                s.family = "gen";
                s.content = sp.id;
                if (lk == qoypp_bench::layout_kind::yuv420p) s.layout = Layout::I420;
                else if (lk == qoypp_bench::layout_kind::nv12) s.layout = Layout::NV12;
                else s.layout = Layout::YUVA420P;
                s.id = "gen/" + s.content + "/" + layout_name(s.layout);
                s.width = li.width;
                s.height = li.height;
                s.raw.insert(s.raw.end(), li.y.begin(), li.y.end());
                if (lk == qoypp_bench::layout_kind::nv12) {
                    s.raw.insert(s.raw.end(), li.uv.begin(), li.uv.end());
                } else {
                    s.raw.insert(s.raw.end(), li.u.begin(), li.u.end());
                    s.raw.insert(s.raw.end(), li.v.begin(), li.v.end());
                    if (lk == qoypp_bench::layout_kind::yuva420p) s.raw.insert(s.raw.end(), li.a.begin(), li.a.end());
                }
                out.push_back(finish_scenario(s));
            }
        }
    }

    // Auxiliary real images (RGB24 / I420 / NV12 raw dumps next to manifest.json).
    {
        struct RealSpec { const char* name; uint32_t w; uint32_t h; };
        static const RealSpec reals[] = {
            {"win_img0", 3840u, 2400u}, {"win_img28", 3840u, 2400u}, {"win_img50", 280u, 175u}};
        const std::string base = "bin/qoi-next-research/data/real/";
        for (std::size_t i = 0; i < sizeof reals / sizeof reals[0]; ++i) {
            const RealSpec& r = reals[i];
            const char* suffixes[3] = {"rgb24", "i420", "nv12"};
            const Layout layouts[3] = {Layout::RGB24, Layout::I420, Layout::NV12};
            for (int k = 0; k < 3; ++k) {
                Scenario s;
                s.family = "real";
                s.content = r.name;
                s.layout = layouts[k];
                s.id = "real/" + s.content + "/" + layout_name(s.layout);
                s.width = r.w;
                s.height = r.h;
                s.qoi_channels = 3;
                s.qoi_colorspace = 0;
                s.raw = read_binary_file(base + r.name + "_" + suffixes[k] + ".raw");
                out.push_back(finish_scenario(s));
            }
        }
    }
    return out;
}

qn_desc make_qn_desc(const Scenario& sc, uint8_t* base, const qn_options& opt) {
    qn_desc d;
    std::memset(&d, 0, sizeof d);
    d.width = sc.width;
    d.height = sc.height;
    d.format = qn_format_of(sc.layout);
    d.options = opt;
    for (int i = 0; i < sc.nplanes; ++i) {
        d.planes[i].data = base + sc.planes[i].offset;
        d.planes[i].stride = sc.planes[i].stride;
        d.planes[i].capacity = sc.planes[i].bytes;
    }
    return d;
}

qn_options base_options() {
    qn_options o;
    std::memset(&o, 0, sizeof o);
    qn_options_default(&o);
    return o;
}

// ---------------------------------------------------------------------------
// Measured operations
// ---------------------------------------------------------------------------
struct Sample {
    double ns = 0.0;
    uint64_t tsc = 0;
    long long cycles = -1;
    long long instr = -1;
    long long branches = -1;
    long long branch_misses = -1;
};

struct Op {
    std::string name;
    std::string group;  // "baseline" | "proto"
    std::size_t input_bytes = 0;
    uint64_t pixels = 0;
    uint64_t encoded_bytes = 0;
    std::vector<Sample> enc_samples;
    std::vector<Sample> dec_samples;
    virtual ~Op() {}
    virtual bool encode_once() = 0;
    virtual bool decode_once() = 0;
    virtual bool verify_encode() = 0;
    virtual bool verify_decode() = 0;
};

struct ProtoOp : Op {
    const Scenario* sc = nullptr;
    std::vector<uint8_t> encoded;
    std::vector<uint8_t> decoded;
    qn_desc src_desc;
    qn_desc dst_desc;
    bool seq = false;
    uint32_t n_slices = 1;
    std::size_t enc_size = 0;

    bool encode_once() override {
        std::size_t n = 0;
        const int rc = qn_encode(&src_desc, encoded.data(), encoded.size(), &n);
        if (rc != QN_OK) return false;
        if (n > encoded.size()) return false;
        enc_size = n;
        encoded_bytes = n;
        return true;
    }
    bool decode_once() override {
        if (seq) {
            for (uint32_t i = 0; i < n_slices; ++i) {
                qn_desc d = dst_desc;
                if (qn_decode_slice(encoded.data(), enc_size, i, &d) != QN_OK) return false;
            }
            return true;
        }
        qn_desc d = dst_desc;
        d.width = 0;
        d.height = 0;
        std::size_t consumed = 0;
        const int rc = qn_decode(encoded.data(), enc_size, &d, &consumed);
        if (rc != QN_OK || consumed != enc_size) return false;
        return d.width == sc->width && d.height == sc->height;
    }
    bool verify_encode() override { return decode_once() && verify_decode(); }
    bool verify_decode() override {
        return decoded.size() == sc->raw.size() &&
               std::memcmp(decoded.data(), sc->raw.data(), sc->raw.size()) == 0;
    }
};

ProtoOp* make_proto_op(const Scenario& sc, const std::string& name, const std::string& group,
                       const qn_options& enc_opt, const qn_options& dec_opt,
                       bool seq = false, uint32_t slice_rows_for_seq = 0) {
    ProtoOp* p = new ProtoOp();
    p->name = name;
    p->group = group;
    p->sc = &sc;
    p->input_bytes = sc.raw.size();
    p->pixels = static_cast<uint64_t>(sc.width) * sc.height;
    p->src_desc = make_qn_desc(sc, const_cast<uint8_t*>(sc.raw.data()), enc_opt);
    p->decoded.assign(sc.raw.size(), 0);
    p->dst_desc = make_qn_desc(sc, p->decoded.data(), dec_opt);
    const std::size_t bound = qn_encode_bound(&p->src_desc);
    if (bound == 0) fail("qn_encode_bound failed for " + name + " on " + sc.id);
    p->encoded.assign(bound, 0);
    p->seq = seq;
    if (seq) {
        if (slice_rows_for_seq == 0) fail("slice_rows_for_seq must be nonzero");
        p->n_slices = (sc.height + slice_rows_for_seq - 1u) / slice_rows_for_seq;
    } else {
        p->n_slices = 1;
    }
    return p;
}

struct Lz4Op : Op {
    const std::vector<uint8_t>* input;
    LZ4F_preferences_t prefs;
    LZ4F_cctx* cctx = nullptr;
    LZ4F_dctx* dctx = nullptr;
    std::vector<uint8_t> comp;
    std::vector<uint8_t> decomp;
    std::size_t comp_size = 0;

    Lz4Op(const Scenario& sc) : input(&sc.raw) {
        name = "LZ4";
        group = "baseline";
        input_bytes = sc.raw.size();
        pixels = static_cast<uint64_t>(sc.width) * sc.height;
        encoded_bytes = 0;
        std::memset(&prefs, 0, sizeof prefs);
        prefs.frameInfo.blockSizeID = LZ4F_max64KB;
        prefs.frameInfo.blockMode = LZ4F_blockLinked;
        prefs.frameInfo.contentChecksumFlag = LZ4F_noContentChecksum;
        prefs.compressionLevel = 0;
        prefs.autoFlush = 0;
        comp.resize(LZ4F_compressFrameBound(input->size(), &prefs));
        decomp.resize(input->size() + 16u);
        if (LZ4F_isError(LZ4F_createCompressionContext(&cctx, LZ4F_VERSION))) fail("LZ4F_createCompressionContext");
        if (LZ4F_isError(LZ4F_createDecompressionContext(&dctx, LZ4F_VERSION))) fail("LZ4F_createDecompressionContext");
    }
    ~Lz4Op() override {
        if (dctx) LZ4F_freeDecompressionContext(dctx);
        if (cctx) LZ4F_freeCompressionContext(cctx);
    }
    bool encode_once() override {
        const std::size_t cap = comp.size();
        const std::size_t header = LZ4F_compressBegin(cctx, comp.data(), cap, &prefs);
        if (LZ4F_isError(header)) return false;
        const std::size_t body = LZ4F_compressUpdate(cctx, comp.data() + header, cap - header,
            input->data(), input->size(), nullptr);
        if (LZ4F_isError(body)) return false;
        const std::size_t end = LZ4F_compressEnd(cctx, comp.data() + header + body,
            cap - header - body, nullptr);
        if (LZ4F_isError(end)) return false;
        comp_size = header + body + end;
        encoded_bytes = comp_size;
        return true;
    }
    bool decode_once() override {
        const std::size_t src_size = comp_size;
        std::size_t src_pos = 0, dst_pos = 0;
        std::size_t ret = 1;
        while (ret != 0) {
            std::size_t consumed = src_size - src_pos;
            std::size_t produced = decomp.size() - dst_pos;
            ret = LZ4F_decompress(dctx, decomp.data() + dst_pos, &produced,
                comp.data() + src_pos, &consumed, nullptr);
            if (LZ4F_isError(ret)) return false;
            src_pos += consumed;
            dst_pos += produced;
            if (ret != 0 && consumed == 0 && produced == 0) return false;
            if (ret != 0 && src_pos >= src_size) return false;
        }
        return dst_pos == input->size();
    }
    bool verify_encode() override { return decode_once() && verify_decode(); }
    bool verify_decode() override {
        return decomp.size() >= input->size() &&
               std::memcmp(decomp.data(), input->data(), input->size()) == 0;
    }
};

struct QoippOp : Op {
    const Scenario* sc;
    qoipp::desc desc;
    std::vector<uint8_t> out;
    std::vector<uint8_t> dec;
    std::size_t enc_size = 0;
    QoippOp(const Scenario& s) : sc(&s) {
        name = "qoipp";
        group = "baseline";
        input_bytes = s.raw.size();
        pixels = static_cast<uint64_t>(s.width) * s.height;
        desc.width = s.width;
        desc.height = s.height;
        desc.channels = s.qoi_channels;
        desc.colorspace = s.qoi_colorspace;
        const qoipp::result bound = qoipp::encode_bound(desc);
        if (bound.ec != qoipp::error::ok || bound.size == 0) fail("qoipp::encode_bound failed");
        out.assign(static_cast<std::size_t>(bound.size), 0);
        dec.assign(s.raw.size(), 0);
    }
    bool encode_once() override {
        const qoipp::result r = qoipp::encode(desc,
            qoipp::bytes_view{sc->raw.data(), sc->raw.size()},
            qoipp::byte_buffer{out.data(), out.size()});
        if (r.ec != qoipp::error::ok || r.size > out.size()) return false;
        enc_size = static_cast<std::size_t>(r.size);
        encoded_bytes = r.size;
        return true;
    }
    bool decode_once() override {
        qoipp::desc d;
        std::memset(&d, 0, sizeof d);
        const qoipp::result r = qoipp::decode(
            qoipp::bytes_view{out.data(), enc_size}, d,
            qoipp::byte_buffer{dec.data(), dec.size()}, 0);
        return r.ec == qoipp::error::ok && r.size == sc->raw.size();
    }
    bool verify_encode() override { return decode_once() && verify_decode(); }
    bool verify_decode() override {
        return std::memcmp(dec.data(), sc->raw.data(), sc->raw.size()) == 0;
    }
};

struct QoyppOp : Op {
    const Scenario* sc;
    qoypp::desc desc;
    std::vector<uint8_t> out;
    std::vector<uint8_t> dec;
    std::size_t enc_size = 0;

    QoyppOp(const Scenario& s) : sc(&s) {
        name = "qoypp";
        group = "baseline";
        input_bytes = s.raw.size();
        pixels = static_cast<uint64_t>(s.width) * s.height;
        desc.width = s.width;
        desc.height = s.height;
        desc.colorspace = qoypp::srgb;
        if (s.layout == Layout::I420) desc.format = qoypp::yuv420p;
        else if (s.layout == Layout::NV12) desc.format = qoypp::nv12;
        else desc.format = qoypp::yuva420p;
        const qoypp::result bound = qoypp::encode_bound(desc);
        if (bound.ec != qoypp::error::ok || bound.size == 0) fail("qoypp::encode_bound failed");
        out.assign(static_cast<std::size_t>(bound.size), 0);
        dec.assign(s.raw.size(), 0);
    }
    qoypp::bytes_view bv(const std::vector<uint8_t>& v, int plane) const {
        const PlaneInfo& p = sc->planes[plane];
        return qoypp::bytes_view{v.data() + p.offset, p.bytes};
    }
    qoypp::byte_buffer bb(std::vector<uint8_t>& v, int plane) const {
        const PlaneInfo& p = sc->planes[plane];
        return qoypp::byte_buffer{v.data() + p.offset, p.bytes};
    }
    bool encode_once() override {
        qoypp::byte_buffer ob{out.data(), out.size()};
        qoypp::result r;
        if (sc->layout == Layout::I420) {
            r = qoypp::encode(desc, bv(sc->raw, 0), bv(sc->raw, 1), bv(sc->raw, 2), ob);
        } else if (sc->layout == Layout::YUVA420P) {
            r = qoypp::encode(desc, bv(sc->raw, 0), bv(sc->raw, 1), bv(sc->raw, 2), bv(sc->raw, 3), ob);
        } else {
            r = qoypp::encode(desc, bv(sc->raw, 0), bv(sc->raw, 1), ob);
        }
        if (r.ec != qoypp::error::ok || r.size > out.size()) return false;
        enc_size = static_cast<std::size_t>(r.size);
        encoded_bytes = r.size;
        return true;
    }
    bool decode_once() override {
        qoypp::desc d;
        std::memset(&d, 0, sizeof d);
        qoypp::result r;
        if (sc->layout == Layout::I420) {
            r = qoypp::decode(qoypp::bytes_view{out.data(), enc_size}, d, bb(dec, 0), bb(dec, 1), bb(dec, 2));
        } else if (sc->layout == Layout::YUVA420P) {
            r = qoypp::decode(qoypp::bytes_view{out.data(), enc_size}, d, bb(dec, 0), bb(dec, 1), bb(dec, 2), bb(dec, 3));
        } else {
            r = qoypp::decode(qoypp::bytes_view{out.data(), enc_size}, d, bb(dec, 0), bb(dec, 1));
        }
        return r.ec == qoypp::error::ok && r.size == sc->raw.size();
    }
    bool verify_encode() override { return decode_once() && verify_decode(); }
    bool verify_decode() override {
        return std::memcmp(dec.data(), sc->raw.data(), sc->raw.size()) == 0;
    }
};

struct MemcpyOp : Op {
    const Scenario* sc;
    std::vector<uint8_t> dst;
    MemcpyOp(const Scenario& s) : sc(&s) {
        name = "memcpy";
        group = "baseline";
        input_bytes = s.raw.size();
        pixels = static_cast<uint64_t>(s.width) * s.height;
        encoded_bytes = s.raw.size();
        dst.assign(s.raw.size(), 0);
    }
    bool encode_once() override { std::memcpy(dst.data(), sc->raw.data(), sc->raw.size()); return true; }
    bool decode_once() override { std::memcpy(dst.data(), sc->raw.data(), sc->raw.size()); return true; }
    bool verify_encode() override { return verify_decode(); }
    bool verify_decode() override { return std::memcmp(dst.data(), sc->raw.data(), sc->raw.size()) == 0; }
};

// ---------------------------------------------------------------------------
// Op list construction
// ---------------------------------------------------------------------------
void add_core_ops(std::vector<Op*>& ops, const Scenario& sc) {
    const qn_options def = base_options();

    ops.push_back(new MemcpyOp(sc));
    ops.push_back(new Lz4Op(sc));
    if (layout_is_rgb(sc.layout)) ops.push_back(new QoippOp(sc));
    else ops.push_back(new QoyppOp(sc));

    auto add = [&](const std::string& name, const qn_options& e, const qn_options& d) {
        ops.push_back(make_proto_op(sc, name, "proto", e, d));
    };

    // Dictionary (none/direct/FIFO) x bit-width (DIFF2+DIFF4 vs DIFF4 only).
    add("proto-default", def, def);
    {
        qn_options o = def; o.diff2 = 0; add("proto-diff4", o, o);
    }
    {
        qn_options o = def; o.dict = QN_DICT_NONE; add("proto-dict-none", o, o);
    }
    {
        qn_options o = def; o.dict = QN_DICT_NONE; o.diff2 = 0; add("proto-dict-none-diff4", o, o);
    }
    {
        qn_options o = def; o.dict = QN_DICT_FIFO; add("proto-dict-fifo", o, o);
    }
    {
        qn_options o = def; o.dict = QN_DICT_FIFO; o.diff2 = 0; add("proto-dict-fifo-diff4", o, o);
    }
    // E7 RAW skip thresholds.
    {
        const uint8_t vals[4] = {1, 2, 4, 8};
        for (int i = 0; i < 4; ++i) {
            qn_options o = def; o.raw_skip = vals[i];
            add("proto-rawskip-" + std::to_string((int)vals[i]), o, o);
        }
    }
    // E8 long match.
    {
        qn_options o = def; o.long_match = 1; add("proto-longmatch", o, o);
    }
    // E10 local tag grouping.
    {
        qn_options o = def; o.tag_group = 16; add("proto-tag16", o, o);
        o = def; o.tag_group = 32; add("proto-tag32", o, o);
    }
    // E9 slices, single-thread full-image decode + sequential slice decode.
    {
        const uint8_t rows[3] = {8, 16, 32};
        for (int i = 0; i < 3; ++i) {
            qn_options o = def; o.slice_rows = rows[i];
            add("proto-slice" + std::to_string((int)rows[i]), o, o);
        }
        for (int i = 0; i < 3; ++i) {
            qn_options o = def; o.slice_rows = rows[i];
            ops.push_back(make_proto_op(sc, "proto-slice" + std::to_string((int)rows[i]) + "-seq",
                "proto", o, o, true, rows[i]));
        }
    }
    // E11 SWAR decode path (same bitstream; encode is the default path).
    {
        qn_options e = def;
        qn_options d = def; d.swar = 1;
        add("proto-swar", e, d);
    }
    // E4 RGB cross-channel transform (RGB models only).
    if (layout_is_rgb(sc.layout)) {
        qn_options o = def; o.rgb_transform = 1; add("proto-rgb-transform", o, o);
    }
    // E6 predictors (4:2:0 models only).
    if (!layout_is_rgb(sc.layout)) {
        const uint8_t preds[5] = {QN_PRED_UP, QN_PRED_UP_LEFT, QN_PRED_GRADIENT, QN_PRED_AVERAGE, QN_PRED_PAETH};
        const char* nm[5] = {"proto-pred-up", "proto-pred-up-left", "proto-pred-gradient",
                             "proto-pred-average", "proto-pred-paeth"};
        for (int i = 0; i < 5; ++i) {
            qn_options o = def; o.pred420 = preds[i]; add(nm[i], o, o);
        }
    }
}

// ---------------------------------------------------------------------------
// Measurement + summary
// ---------------------------------------------------------------------------
void run_sample(Op* op, bool encode_dir, PerfCounters& perf, Sample& s) {
    long long c[PerfCounters::NC];
    perf.start();
    const double t0 = now_raw_ns();
    const uint64_t c0 = rdtscp_now();
    const bool ok = encode_dir ? op->encode_once() : op->decode_once();
    const uint64_t c1 = rdtscp_now();
    const double t1 = now_raw_ns();
    perf.stop(c);
    if (!ok) fail(std::string(encode_dir ? "encode" : "decode") + " failed for " + op->name);
    const bool vok = encode_dir ? op->verify_encode() : op->verify_decode();
    if (!vok) fail(std::string("verification failed after ") + (encode_dir ? "encode " : "decode ") + op->name);
    s.ns = t1 - t0;
    s.tsc = c1 - c0;
    s.cycles = c[0];
    s.instr = c[1];
    s.branches = c[2];
    s.branch_misses = c[3];
}

void measure_core_ops(std::vector<Op*>& ops, int samples, int warmup, PerfCounters& perf) {
    for (int w = 0; w < warmup; ++w) {
        for (std::size_t i = 0; i < ops.size(); ++i) {
            if (!ops[i]->encode_once()) fail("warmup encode failed for " + ops[i]->name);
            if (!ops[i]->verify_encode()) fail("warmup encode verification failed for " + ops[i]->name);
        }
    }
    const std::size_t n = ops.size();
    for (int s = 0; s < samples; ++s) {
        for (std::size_t k = 0; k < n; ++k) {
            const std::size_t i = (static_cast<std::size_t>(s) + k) % n;
            Sample sm;
            run_sample(ops[i], true, perf, sm);
            ops[i]->enc_samples.push_back(sm);
        }
    }
    for (int w = 0; w < warmup; ++w) {
        for (std::size_t i = 0; i < n; ++i) {
            if (!ops[i]->decode_once()) fail("warmup decode failed for " + ops[i]->name);
            if (!ops[i]->verify_decode()) fail("warmup decode verification failed for " + ops[i]->name);
        }
    }
    for (int s = 0; s < samples; ++s) {
        for (std::size_t k = 0; k < n; ++k) {
            const std::size_t i = (static_cast<std::size_t>(s) + k) % n;
            Sample sm;
            run_sample(ops[i], false, perf, sm);
            ops[i]->dec_samples.push_back(sm);
        }
    }
}

struct DirSummary {
    bool valid = false;
    double median_ns = 0, p5_ns = 0, p95_ns = 0;
    double mpps = 0;
    double median_tsc = 0, median_cycles = -1, median_instr = -1, median_branches = -1, median_br_misses = -1;
    double tsc_per_byte = 0, cycles_per_byte = -1, instr_per_byte = -1, branches_per_byte = -1, br_misses_per_byte = -1;
    std::size_t samples = 0;
};

DirSummary summarize(const Op& op, bool encode_dir) {
    DirSummary r;
    const std::vector<Sample>& v = encode_dir ? op.enc_samples : op.dec_samples;
    if (v.empty()) return r;
    r.valid = true;
    r.samples = v.size();
    std::vector<double> ns, tsc, cyc, ins, br, bm;
    ns.reserve(v.size()); tsc.reserve(v.size());
    for (std::size_t i = 0; i < v.size(); ++i) {
        ns.push_back(v[i].ns);
        tsc.push_back(static_cast<double>(v[i].tsc));
        if (v[i].cycles > 0) cyc.push_back(static_cast<double>(v[i].cycles));
        if (v[i].instr > 0) ins.push_back(static_cast<double>(v[i].instr));
        if (v[i].branches > 0) br.push_back(static_cast<double>(v[i].branches));
        if (v[i].branch_misses >= 0) bm.push_back(static_cast<double>(v[i].branch_misses));
    }
    std::sort(ns.begin(), ns.end());
    r.median_ns = median_sorted(ns);
    r.p5_ns = percentile_sorted(ns, 0.05);
    r.p95_ns = percentile_sorted(ns, 0.95);
    r.mpps = r.median_ns > 0 ? (static_cast<double>(op.pixels) / (r.median_ns * 1e-9)) / 1e6 : 0;
    r.median_tsc = median_of(tsc);
    r.tsc_per_byte = op.input_bytes ? r.median_tsc / static_cast<double>(op.input_bytes) : 0;
    if (cyc.size() == v.size()) {
        r.median_cycles = median_of(cyc);
        r.cycles_per_byte = r.median_cycles / static_cast<double>(op.input_bytes);
    }
    if (ins.size() == v.size()) {
        r.median_instr = median_of(ins);
        r.instr_per_byte = r.median_instr / static_cast<double>(op.input_bytes);
    }
    if (br.size() == v.size()) {
        r.median_branches = median_of(br);
        r.branches_per_byte = r.median_branches / static_cast<double>(op.input_bytes);
    }
    if (bm.size() == v.size()) {
        r.median_br_misses = median_of(bm);
        r.br_misses_per_byte = r.median_br_misses / static_cast<double>(op.input_bytes);
    }
    return r;
}

void emit_dir_json(FILE* f, const DirSummary& s, const std::vector<Sample>& samples) {
    std::fprintf(f, "{\"median_ns\": %.1f, \"p5_ns\": %.1f, \"p95_ns\": %.1f, \"mpps\": %.4f",
                 s.median_ns, s.p5_ns, s.p95_ns, s.mpps);
    std::fprintf(f, ", \"median_tsc\": %.1f, \"median_hw_cycles\": %.1f, \"median_hw_instr\": %.1f",
                 s.median_tsc, s.median_cycles, s.median_instr);
    std::fprintf(f, ", \"tsc_cycles_per_byte\": %.6f, \"hw_cycles_per_byte\": %.6f, \"instr_per_byte\": %.6f, \"branch_misses_per_byte\": %.6f",
                 s.tsc_per_byte, s.cycles_per_byte, s.instr_per_byte, s.br_misses_per_byte);
    std::fprintf(f, ", \"verified_samples\": %zu", s.samples);
    std::fprintf(f, ", \"samples_ns\": [");
    for (std::size_t i = 0; i < samples.size(); ++i) std::fprintf(f, "%s%.1f", i ? ", " : "", samples[i].ns);
    std::fprintf(f, "], \"samples_tsc\": [");
    for (std::size_t i = 0; i < samples.size(); ++i) std::fprintf(f, "%s%llu", i ? ", " : "", (unsigned long long)samples[i].tsc);
    std::fprintf(f, "], \"samples_hw_cycles\": [");
    for (std::size_t i = 0; i < samples.size(); ++i) std::fprintf(f, "%s%lld", i ? ", " : "", samples[i].cycles);
    std::fprintf(f, "]}");
}

void emit_scenario_json(FILE* f, const Scenario& sc, const std::vector<Op*>& ops) {
    std::fprintf(f, "  {\"id\": \"%s\", \"family\": \"%s\", \"content\": \"%s\", \"layout\": \"%s\", "
                    "\"width\": %u, \"height\": %u, \"cw\": %u, \"ch\": %u, \"input_bytes\": %zu, \"pixels\": %llu, \"ops\": [\n",
        json_escape(sc.id).c_str(), sc.family.c_str(), json_escape(sc.content).c_str(), layout_name(sc.layout),
        sc.width, sc.height, sc.cw, sc.ch, sc.raw.size(), (unsigned long long)static_cast<uint64_t>(sc.width) * sc.height);
    for (std::size_t i = 0; i < ops.size(); ++i) {
        const Op& o = *ops[i];
        const DirSummary es = summarize(o, true);
        const DirSummary ds = summarize(o, false);
        const double bps = static_cast<double>(o.encoded_bytes) * 8.0 / (static_cast<double>(o.pixels));
        std::fprintf(f, "    {\"name\": \"%s\", \"group\": \"%s\", \"encoded_bytes\": %llu, \"bps\": %.4f, \"encode\": ",
                     json_escape(o.name).c_str(), o.group.c_str(), (unsigned long long)o.encoded_bytes, bps);
        emit_dir_json(f, es, o.enc_samples);
        std::fprintf(f, ", \"decode\": ");
        emit_dir_json(f, ds, o.dec_samples);
        std::fprintf(f, "}%s\n", i + 1 < ops.size() ? "," : "");
    }
    std::fprintf(f, "  ]}");
}

// ---------------------------------------------------------------------------
// Multi-thread slice decode
// ---------------------------------------------------------------------------
struct SlicePool {
    int T = 0;
    std::thread workers[8];
    std::atomic<uint32_t> epoch{0};
    std::atomic<int> remaining{0};
    std::atomic<int> error_count{0};
    std::atomic<uint64_t> end_tsc{0};
    std::atomic<double> end_ns{0.0};
    std::atomic<bool> stop{false};
    std::mutex m;
    std::condition_variable cv;
    bool finished = false;

    const uint8_t* job_src = nullptr;
    std::size_t job_src_size = 0;
    uint32_t job_slices = 0;
    qn_desc job_dst;

    void worker_loop(int tid) {
        pin_cpu(tid);
        uint32_t seen = 0;
        for (;;) {
            const uint32_t e = epoch.load(std::memory_order_acquire);
            if (e == seen) {
                if (stop.load(std::memory_order_relaxed)) return;
                _mm_pause();
                continue;
            }
            seen = e;
            if (stop.load(std::memory_order_relaxed)) return;
            const uint8_t* src = job_src;
            const std::size_t src_size = job_src_size;
            const uint32_t n = job_slices;
            qn_desc d = job_dst;
            const uint32_t lo = static_cast<uint32_t>((static_cast<uint64_t>(n) * tid) / T);
            const uint32_t hi = static_cast<uint32_t>((static_cast<uint64_t>(n) * (tid + 1)) / T);
            int errs = 0;
            for (uint32_t i = lo; i < hi; ++i) {
                if (qn_decode_slice(src, src_size, i, &d) != QN_OK) ++errs;
            }
            if (errs) error_count.fetch_add(errs, std::memory_order_relaxed);
            if (remaining.fetch_sub(1, std::memory_order_acq_rel) == 1) {
                end_tsc.store(rdtscp_now(), std::memory_order_release);
                end_ns.store(now_raw_ns(), std::memory_order_release);
                {
                    std::lock_guard<std::mutex> g(m);
                    finished = true;
                }
                cv.notify_one();
            }
        }
    }

    void start(int threads) {
        T = threads;
        for (int i = 0; i < T; ++i) workers[i] = std::thread([this, i] { worker_loop(i); });
    }

    void shutdown() {
        stop.store(true, std::memory_order_release);
        epoch.fetch_add(1, std::memory_order_release);
        for (int i = 0; i < T; ++i) if (workers[i].joinable()) workers[i].join();
        T = 0;
    }

    struct Timing { double ns; uint64_t tsc; };

    Timing run(const uint8_t* src, std::size_t src_size, uint32_t n_slices, const qn_desc& dst) {
        job_src = src;
        job_src_size = src_size;
        job_slices = n_slices;
        job_dst = dst;
        error_count.store(0, std::memory_order_relaxed);
        remaining.store(T, std::memory_order_relaxed);
        {
            std::lock_guard<std::mutex> g(m);
            finished = false;
        }
        const double t0 = now_raw_ns();
        const uint64_t c0 = rdtscp_now();
        epoch.fetch_add(1, std::memory_order_release);
        {
            std::unique_lock<std::mutex> lk(m);
            cv.wait(lk, [this] { return finished; });
        }
        Timing t;
        t.ns = end_ns.load(std::memory_order_acquire) - t0;
        t.tsc = end_tsc.load(std::memory_order_acquire) - c0;
        return t;
    }
};

struct MtEntry {
    std::string scenario;
    uint32_t slice_rows = 0;
    uint32_t slice_count = 0;
    int threads = 1;
    uint64_t encoded_bytes = 0;
    double bps = 0;
    double median_ns = 0, mpps = 0;
    double tsc_cycles_per_byte = 0;
    std::size_t samples = 0;
    std::vector<double> samples_ns;
};

void emit_mt_entry(FILE* f, const MtEntry& e) {
    std::fprintf(f, "  {\"scenario\": \"%s\", \"slice_rows\": %u, \"slice_count\": %u, \"threads\": %d, "
                    "\"encoded_bytes\": %llu, \"bps\": %.4f, \"median_ns\": %.1f, \"mpps\": %.4f, "
                    "\"tsc_cycles_per_byte\": %.6f, \"verified_samples\": %zu, \"samples_ns\": [",
        json_escape(e.scenario).c_str(), e.slice_rows, e.slice_count, e.threads,
        (unsigned long long)e.encoded_bytes, e.bps, e.median_ns, e.mpps, e.tsc_cycles_per_byte, e.samples);
    for (std::size_t i = 0; i < e.samples_ns.size(); ++i) std::fprintf(f, "%s%.1f", i ? ", " : "", e.samples_ns[i]);
    std::fprintf(f, "]}");
}

void run_mt_suite(FILE* f, const std::vector<Scenario>& scenarios, int samples, int warmup,
                  double tsc_ghz, int main_cpu, bool& wrote_any) {
    // Main waits on a condition variable while workers run on CPUs 0..T-1.
    int wait_cpu = 15;
    if (!cpu_allowed(wait_cpu)) {
        wait_cpu = -1;
        for (int c = 1023; c >= 0; --c) if (cpu_allowed(c)) { wait_cpu = c; break; }
    }
    pin_cpu(wait_cpu);

    const uint8_t rows[3] = {8, 16, 32};
    for (std::size_t si = 0; si < scenarios.size(); ++si) {
        const Scenario& sc = scenarios[si];
        for (int ri = 0; ri < 3; ++ri) {
            qn_options opt = base_options();
            opt.slice_rows = rows[ri];
            ProtoOp* ref = make_proto_op(sc, "mt-ref", "proto", opt, opt);
            if (!ref->encode_once() || !ref->verify_encode()) fail("slice encode failed for " + sc.id);
            const uint32_t n_slices = (sc.height + rows[ri] - 1u) / rows[ri];
            const uint64_t pixels = static_cast<uint64_t>(sc.width) * sc.height;
            double mppsvals[4] = {0.0, 0.0, 0.0, 0.0};

            // Single-thread reference for the same slice stream.
            {
                std::vector<double> ns;
                for (int w = 0; w < warmup; ++w) {
                    if (!ref->decode_once() || !ref->verify_decode()) fail("mt st warmup failed");
                }
                for (int s = 0; s < samples; ++s) {
                    const double t0 = now_raw_ns();
                    const uint64_t c0 = rdtscp_now();
                    const bool ok = ref->decode_once();
                    const uint64_t c1 = rdtscp_now();
                    const double t1 = now_raw_ns();
                    (void)c0; (void)c1;
                    if (!ok || !ref->verify_decode()) fail("mt st decode failed for " + sc.id);
                    ns.push_back(t1 - t0);
                }
                std::sort(ns.begin(), ns.end());
                MtEntry e;
                e.scenario = sc.id;
                e.slice_rows = rows[ri];
                e.slice_count = n_slices;
                e.threads = 1;
                e.encoded_bytes = ref->encoded_bytes;
                e.bps = static_cast<double>(ref->encoded_bytes) * 8.0 / static_cast<double>(pixels);
                e.median_ns = median_sorted(ns);
                e.mpps = pixels / (e.median_ns * 1e-9) / 1e6;
                e.tsc_cycles_per_byte = (e.median_ns * 1e-9 * tsc_ghz * 1e9) / static_cast<double>(sc.raw.size());
                e.samples = ns.size();
                e.samples_ns = ns;
                mppsvals[0] = e.mpps;
                if (wrote_any) std::fprintf(f, ",\n");
                emit_mt_entry(f, e);
                wrote_any = true;
            }

            // Multi-thread qn_decode_slice via a persistent worker pool.
            std::vector<uint8_t> mt_out(sc.raw.size(), 0);
            qn_desc dst = make_qn_desc(sc, mt_out.data(), base_options());
            dst.width = sc.width;
            dst.height = sc.height;
            const int thread_counts[3] = {2, 4, 8};
            for (int ti = 0; ti < 3; ++ti) {
                const int T = thread_counts[ti];
                SlicePool pool;
                pool.start(T);
                std::vector<double> ns;
                for (int w = 0; w < warmup; ++w) {
                    const SlicePool::Timing t = pool.run(ref->encoded.data(), ref->encoded_bytes, n_slices, dst);
                    (void)t;
                    if (pool.error_count.load() != 0 || std::memcmp(mt_out.data(), sc.raw.data(), sc.raw.size()) != 0)
                        fail("mt warmup decode verification failed for " + sc.id);
                }
                for (int s = 0; s < samples; ++s) {
                    const SlicePool::Timing t = pool.run(ref->encoded.data(), ref->encoded_bytes, n_slices, dst);
                    if (pool.error_count.load() != 0 || std::memcmp(mt_out.data(), sc.raw.data(), sc.raw.size()) != 0)
                        fail("mt decode verification failed for " + sc.id);
                    ns.push_back(t.ns);
                }
                pool.shutdown();
                std::sort(ns.begin(), ns.end());
                MtEntry e;
                e.scenario = sc.id;
                e.slice_rows = rows[ri];
                e.slice_count = n_slices;
                e.threads = T;
                e.encoded_bytes = ref->encoded_bytes;
                e.bps = static_cast<double>(ref->encoded_bytes) * 8.0 / static_cast<double>(pixels);
                e.median_ns = median_sorted(ns);
                e.mpps = pixels / (e.median_ns * 1e-9) / 1e6;
                e.tsc_cycles_per_byte = (e.median_ns * 1e-9 * tsc_ghz * 1e9) / static_cast<double>(sc.raw.size());
                e.samples = ns.size();
                e.samples_ns = ns;
                mppsvals[ti + 1] = e.mpps;
                if (wrote_any) std::fprintf(f, ",\n");
                emit_mt_entry(f, e);
                wrote_any = true;
            }
            std::printf("[mt] %-28s rows=%2u slices=%3u st=%.1f MP/s  mt2=%.1f mt4=%.1f mt8=%.1f\n",
                        sc.id.c_str(), rows[ri], n_slices, mppsvals[0], mppsvals[1], mppsvals[2], mppsvals[3]);
            std::fflush(stdout);
            delete ref;
        }
    }
    pin_cpu(main_cpu);
}

} // namespace

int main(int argc, char** argv) {
    int samples = 25;
    int warmup = 3;
    int cpu = 0;
    int dim = 1024;
    std::string suite = "all";
    std::string out_path = "qoi_next_bench.json";
    std::vector<std::string> filters;
    std::vector<std::string> excludes;

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto need = [&]() -> std::string {
            if (i + 1 >= argc) fail("missing value for " + a);
            return std::string(argv[++i]);
        };
        if (a == "--samples") samples = std::atoi(need().c_str());
        else if (a == "--warmup") warmup = std::atoi(need().c_str());
        else if (a == "--cpu") cpu = std::atoi(need().c_str());
        else if (a == "--dim") dim = std::atoi(need().c_str());
        else if (a == "--suite") suite = need();
        else if (a == "--out") out_path = need();
        else if (a == "--filter") {
            std::string f = need();
            std::size_t p = 0;
            while (p <= f.size()) {
                const std::size_t c = f.find(',', p);
                const std::string part = trim_copy(f.substr(p, c == std::string::npos ? std::string::npos : c - p));
                if (!part.empty()) filters.push_back(part);
                if (c == std::string::npos) break;
                p = c + 1;
            }
        } else if (a == "--exclude") {
            std::string f = need();
            std::size_t p = 0;
            while (p <= f.size()) {
                const std::size_t c = f.find(',', p);
                const std::string part = trim_copy(f.substr(p, c == std::string::npos ? std::string::npos : c - p));
                if (!part.empty()) excludes.push_back(part);
                if (c == std::string::npos) break;
                p = c + 1;
            }
        } else if (a == "--help") {
            std::printf("Usage: qoi_next_bench [--suite core|mt|all] [--filter a,b] [--samples 25] [--warmup 3] [--cpu 0] [--dim 1024] [--out FILE]\n");
            return 0;
        } else {
            fail("unknown argument " + a);
        }
    }
    if (samples < 1 || warmup < 0) fail("bad samples/warmup");
    if (suite != "core" && suite != "mt" && suite != "all") fail("--suite must be core, mt or all");
    if (!cpu_allowed(cpu)) fail("cpu " + std::to_string(cpu) + " not allowed");
    pin_cpu(cpu);

    // Calibrate TSC (for MT effective cycles and metadata).
    double tsc_ghz = 0.0;
    {
        const double w0 = now_raw_ns();
        const uint64_t c0 = rdtscp_now();
        double w1 = w0;
        uint64_t c1 = c0;
        do { w1 = now_raw_ns(); c1 = rdtscp_now(); } while (w1 - w0 < 2.0e8);
        tsc_ghz = static_cast<double>(c1 - c0) / (w1 - w0);
    }

    const std::string loadavg_start = loadavg_string();
    const std::string start_utc = utc_now();

    std::vector<Scenario> all_scenarios = build_scenarios(dim);
    std::vector<Scenario> scenarios;
    for (std::size_t i = 0; i < all_scenarios.size(); ++i) {
        bool keep = filters.empty();
        for (std::size_t k = 0; k < filters.size() && !keep; ++k) {
            if (all_scenarios[i].id.find(filters[k]) != std::string::npos) keep = true;
        }
        if (keep) scenarios.push_back(all_scenarios[i]);
    }
    if (scenarios.empty()) fail("no scenarios selected by filters");

    FILE* f = std::fopen(out_path.c_str(), "w");
    if (!f) fail("cannot open output " + out_path);
    static char iobuf[1 << 20];
    std::setvbuf(f, iobuf, _IOFBF, sizeof iobuf);
    std::fprintf(f, "{\n\"scenarios\": [\n");

    PerfCounters perf;
    perf.open();
    std::printf("qoi_next_bench: scenarios=%zu samples=%d warmup=%d cpu=%d suite=%s\n",
                scenarios.size(), samples, warmup, cpu, suite.c_str());
    std::printf("perf: cycles=%d instructions=%d branches=%d branch_misses=%d\n",
                perf.fd[0], perf.fd[1], perf.fd[2], perf.fd[3]);
    std::fflush(stdout);

    bool did_core = false;
    if (suite == "core" || suite == "all") {
        for (std::size_t si = 0; si < scenarios.size(); ++si) {
            const Scenario& sc = scenarios[si];
            std::vector<Op*> ops;
            add_core_ops(ops, sc);
            for (std::size_t i = 0; i < ops.size();) {
                bool drop = false;
                for (std::size_t k = 0; k < excludes.size(); ++k)
                    if (ops[i]->name.find(excludes[k]) != std::string::npos) drop = true;
                if (drop) { delete ops[i]; ops.erase(ops.begin() + static_cast<std::ptrdiff_t>(i)); }
                else ++i;
            }
            measure_core_ops(ops, samples, warmup, perf);
            if (si) std::fprintf(f, ",\n");
            emit_scenario_json(f, sc, ops);
            std::printf("[core] %-30s ops=%zu\n", sc.id.c_str(), ops.size());
            // one-line summary of the default prototype row for progress logs
            for (std::size_t i = 0; i < ops.size(); ++i) {
                if (ops[i]->name == "proto-default") {
                    const DirSummary e = summarize(*ops[i], true);
                    const DirSummary d = summarize(*ops[i], false);
                    std::printf("       proto-default bps=%.3f enc=%.1f MP/s dec=%.1f MP/s cycles/B(enc,dec)=%.3f,%.3f\n",
                                static_cast<double>(ops[i]->encoded_bytes) * 8.0 / static_cast<double>(ops[i]->pixels),
                                e.mpps, d.mpps, e.cycles_per_byte, d.cycles_per_byte);
                }
            }
            std::fflush(stdout);
            std::fflush(f);
            for (std::size_t i = 0; i < ops.size(); ++i) delete ops[i];
        }
        did_core = true;
    }
    std::fprintf(f, "\n],\n\"mt\": [\n");
    bool wrote_mt = false;
    if (suite == "mt" || suite == "all") {
        run_mt_suite(f, scenarios, samples, warmup, tsc_ghz, cpu, wrote_mt);
    }
    std::fprintf(f, "\n],\n\"meta\": {\n");
    const double load_avg_after_core_end = 0.0;
    (void)load_avg_after_core_end;
    std::fprintf(f, "  \"program\": \"qoi_next_bench\",\n");
    std::fprintf(f, "  \"start_utc\": \"%s\",\n", start_utc.c_str());
    std::fprintf(f, "  \"end_utc\": \"%s\",\n", utc_now().c_str());
    std::fprintf(f, "  \"hostname\": \"%s\",\n", json_escape(trim_copy(read_small_file("/proc/sys/kernel/hostname"))).c_str());
    std::fprintf(f, "  \"cpu_model\": \"%s\",\n", json_escape(cpu_model()).c_str());
    std::fprintf(f, "  \"compiler\": \"%s\",\n", json_escape(compiler_string()).c_str());
    std::fprintf(f, "  \"suite\": \"%s\",\n", suite.c_str());
    std::fprintf(f, "  \"dim\": %d,\n", dim);
    std::fprintf(f, "  \"pinned_cpu\": %d,\n", cpu);
    std::fprintf(f, "  \"samples\": %d,\n", samples);
    std::fprintf(f, "  \"warmup\": %d,\n", warmup);
    std::fprintf(f, "  \"tsc_ghz_calibrated\": %.6f,\n", tsc_ghz);
    std::fprintf(f, "  \"loadavg_start\": \"%s\",\n", json_escape(loadavg_start).c_str());
    std::fprintf(f, "  \"loadavg_end\": \"%s\",\n", json_escape(loadavg_string()).c_str());
    std::fprintf(f, "  \"perf_event_open\": {\"cycles\": %s, \"instructions\": %s, \"branches\": %s, \"branch_misses\": %s, \"multiplexed\": %s},\n",
                 perf.fd[0] >= 0 ? "true" : "false", perf.fd[1] >= 0 ? "true" : "false",
                 perf.fd[2] >= 0 ? "true" : "false", perf.fd[3] >= 0 ? "true" : "false",
                 perf.multiplexed ? "true" : "false");
    std::fprintf(f, "  \"proto_api_version\": %u,\n", static_cast<unsigned>(QN_PROTO_API_VERSION));
    std::fprintf(f, "  \"proto_header_size\": %u,\n", static_cast<unsigned>(QN_HEADER_SIZE));
    std::fprintf(f, "  \"proto_block_samples\": %u,\n", static_cast<unsigned>(QN_BLOCK_SAMPLES));
    std::fprintf(f, "  \"proto_dict_slots\": %u,\n", static_cast<unsigned>(QN_DICT_SLOTS));
    std::fprintf(f, "  \"filters\": \"%s\",\n", json_escape(filters.empty() ? std::string("(none)") : filters[0]).c_str());
    std::fprintf(f, "  \"mt_main_cpu\": 15,\n");
    std::fprintf(f, "  \"notes\": \"Timing: CLOCK_MONOTONIC_RAW + __rdtscp around one operation; hardware counters via perf_event_open (thread, exclude_kernel=1, exclude_hv=1). After every timed sample the result is verified: encode->decode+memcmp, decode->memcmp. Order per sample is round-robin (sample+k)%%n across ops. MT decode: workers pinned to CPUs 0..T-1, main waits on a condition variable; median_ns is from main release to last worker completion.\"\n");
    std::fprintf(f, "}\n}\n");
    std::fclose(f);
    perf.close_all();

    std::printf("wrote %s\n", out_path.c_str());
    std::printf("loadavg start=%s end=%s\n", loadavg_start.c_str(), loadavg_string().c_str());
    return did_core || wrote_mt ? 0 : 1;
}
