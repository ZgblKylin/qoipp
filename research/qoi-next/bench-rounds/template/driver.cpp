// qoi-next bench-rounds template driver.
// Loads benchmark plugins, verifies whole-image round trips, then runs a
// randomized, round-paired timing sweep over all plugins x layouts x ops.
// Build: g++ -O2 -std=c++14 -o qnb_driver driver.cpp -ldl
//
// Timed region (do_pass): only plugin encode/decode calls plus qnb_free on the
// returned buffer. No file I/O, allocation, logging or verification occurs
// inside the timed loop; all verification and CSV writing happen before/after.
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <fstream>
#include <random>
#include <sched.h>
#include <string>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>
#include <vector>
#ifdef __linux__
#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#endif
#include "bench_plugin.h"

namespace {

const char *kFmtNames[QNB_FMT_COUNT] = {"rgb24", "rgba32", "i420", "yuva420p"};
const char *kManifestNames[QNB_FMT_COUNT] = {
    "rgb_main.tsv", "rgba_main.tsv", "i420_main.tsv", "yuva_main.tsv"};

struct Item {
    int fmt = 0;
    std::string id, layout, raw_path, raw_sha;
    uint32_t w = 0, h = 0;
    size_t raw_bytes = 0;
    std::vector<uint8_t> raw;
};

using EncodeFn = int (*)(const uint8_t *, size_t, uint32_t, uint32_t, int, void **, size_t *);
using DecodeFn = int (*)(const uint8_t *, size_t, uint32_t, uint32_t, int, void **, size_t *);
using FreeFn = void (*)(void *);
using MaskFn = int (*)(void);
using StrFn = const char *(*)(void);

struct Plugin {
    std::string label, path, pname, info;
    void *handle = nullptr;
    EncodeFn encode = nullptr;
    DecodeFn decode = nullptr;
    FreeFn freefn = nullptr;
    MaskFn maskfn = nullptr;
    StrFn namefn = nullptr;
    StrFn infofn = nullptr;
    int mask = 0;
    std::vector<std::vector<uint8_t>> streams;  // indexed like items
};

struct Job {
    int plugin = 0;
    int fmt = 0;
    int op = 0;  // 0=encode, 1=decode
    std::vector<int> item_idx;
    size_t raw_bytes = 0;  // per pass (sum over the layout's items)
};

struct Sample {
    int round = 0, order = 0, plugin = 0, fmt = 0, op = 0;
    uint64_t items = 0, raw_bytes = 0, passes = 0, elapsed_ns = 0;
    double mbps = 0.0;
    uint64_t instructions = 0, cycles = 0, hw_ok = 0;
    int cpu = -1;
};

struct VerifyRow {
    std::string label, pname, item, layout, status;
    uint32_t w = 0, h = 0;
    size_t raw_bytes = 0, stream_bytes = 0;
    int encode_ok = 0, decode_ok = 0, roundtrip_ok = 0;
};

static uint64_t now_ns() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static uint64_t raw_bytes_for(int fmt, uint32_t w, uint32_t h) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u;
    uint64_t ch = ((uint64_t)h + 1u) / 2u;
    switch (fmt) {
        case QNB_FMT_RGB24: return (uint64_t)w * h * 3u;
        case QNB_FMT_RGBA32: return (uint64_t)w * h * 4u;
        case QNB_FMT_I420: return (uint64_t)w * h + 2u * cw * ch;
        case QNB_FMT_YUVA420P: return 2u * (uint64_t)w * h + 2u * cw * ch;
        default: return 0;
    }
}

static std::vector<std::string> split_tab(const std::string &s) {
    std::vector<std::string> out;
    size_t p = 0;
    for (;;) {
        size_t q = s.find('\t', p);
        if (q == std::string::npos) { out.push_back(s.substr(p)); break; }
        out.push_back(s.substr(p, q - p));
        p = q + 1;
    }
    return out;
}

static std::string lower_ascii(std::string s) {
    for (size_t i = 0; i < s.size(); ++i)
        if (s[i] >= 'A' && s[i] <= 'Z') s[i] = (char)(s[i] - 'A' + 'a');
    return s;
}

static bool mkdir_p(const std::string &path) {
    if (path.empty()) return false;
    std::string cur;
    for (size_t i = 0; i < path.size(); ++i) {
        cur.push_back(path[i]);
        if (path[i] == '/' || i + 1 == path.size()) {
            if (cur == "/" || cur.empty()) continue;
            if (mkdir(cur.c_str(), 0777) != 0 && errno != EEXIST) return false;
        }
    }
    return true;
}

// ---- SHA-256 (FIPS 180-4) used once per raw item before timing ----
static uint32_t rotr32(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
static const uint32_t kSha256K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};

static void sha256_compress(uint32_t h[8], const uint8_t blk[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i)
        w[i] = ((uint32_t)blk[i * 4] << 24) | ((uint32_t)blk[i * 4 + 1] << 16) |
               ((uint32_t)blk[i * 4 + 2] << 8) | (uint32_t)blk[i * 4 + 3];
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; ++i) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = hh + S1 + ch + kSha256K[i] + w[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + maj;
        hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
}

static std::string sha256_hex(const uint8_t *data, size_t len) {
    uint32_t h[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                     0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    uint8_t block[64];
    size_t pos = 0;
    while (len - pos >= 64) { sha256_compress(h, data + pos); pos += 64; }
    size_t rem = len - pos;
    memcpy(block, data + pos, rem);
    block[rem] = 0x80;
    size_t pad = rem + 1;
    if (pad > 56) {
        memset(block + pad, 0, 64 - pad);
        sha256_compress(h, block);
        memset(block, 0, 56);
    } else {
        memset(block + pad, 0, 56 - pad);
    }
    uint64_t bits = (uint64_t)len * 8u;
    for (int i = 0; i < 8; ++i) block[56 + i] = (uint8_t)(bits >> (56 - 8 * i));
    sha256_compress(h, block);
    char buf[65];
    for (int i = 0; i < 8; ++i) std::snprintf(buf + i * 8, 9, "%08x", h[i]);
    buf[64] = '\0';
    return std::string(buf);
}

static bool load_manifest(const std::string &dir, int fmt, std::vector<Item> &items,
                          size_t &raw_total, std::string &err) {
    std::string path = dir + "/" + kManifestNames[fmt];
    std::ifstream in(path.c_str());
    if (!in) { err = "cannot open manifest " + path; return false; }
    std::string line;
    if (!std::getline(in, line)) { err = "empty manifest " + path; return false; }
    if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
    std::vector<std::string> hdr = split_tab(line);
    int c_id = -1, c_layout = -1, c_w = -1, c_h = -1, c_path = -1, c_bytes = -1, c_sha = -1;
    for (size_t i = 0; i < hdr.size(); ++i) {
        if (hdr[i] == "id") c_id = (int)i;
        else if (hdr[i] == "layout") c_layout = (int)i;
        else if (hdr[i] == "width") c_w = (int)i;
        else if (hdr[i] == "height") c_h = (int)i;
        else if (hdr[i] == "raw_path") c_path = (int)i;
        else if (hdr[i] == "raw_bytes") c_bytes = (int)i;
        else if (hdr[i] == "raw_sha256") c_sha = (int)i;
    }
    if (c_id < 0 || c_layout < 0 || c_w < 0 || c_h < 0 || c_path < 0 || c_bytes < 0 || c_sha < 0) {
        err = "manifest header missing required columns: " + path;
        return false;
    }
    raw_total = 0;
    std::vector<std::string> seen_ids;
    while (std::getline(in, line)) {
        if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
        if (line.empty()) continue;
        std::vector<std::string> f = split_tab(line);
        int need = std::max(std::max(c_id, c_layout), std::max(std::max(c_w, c_h),
                            std::max(std::max(c_path, c_bytes), c_sha)));
        if ((int)f.size() <= need) { err = "bad manifest row in " + path; return false; }
        Item it;
        it.fmt = fmt;
        it.id = f[c_id];
        it.layout = f[c_layout];
        it.w = (uint32_t)std::strtoul(f[c_w].c_str(), nullptr, 10);
        it.h = (uint32_t)std::strtoul(f[c_h].c_str(), nullptr, 10);
        it.raw_path = f[c_path];
        it.raw_bytes = (size_t)std::strtoull(f[c_bytes].c_str(), nullptr, 10);
        it.raw_sha = lower_ascii(f[c_sha]);
        if (it.id.empty()) { err = "empty item id in " + path; return false; }
        for (size_t k = 0; k < seen_ids.size(); ++k)
            if (seen_ids[k] == it.id) { err = "duplicate item id " + it.id + " in " + path; return false; }
        seen_ids.push_back(it.id);
        if (it.layout != kFmtNames[fmt]) {
            err = "manifest " + path + " layout " + it.layout + " != expected " + kFmtNames[fmt];
            return false;
        }
        if (it.w == 0 || it.h == 0) { err = "bad dimensions for " + it.id; return false; }
        uint64_t expect = raw_bytes_for(fmt, it.w, it.h);
        if ((uint64_t)it.raw_bytes != expect) {
            err = "raw_bytes mismatch for " + it.id + ": manifest " + std::to_string(it.raw_bytes) +
                  " vs layout " + std::to_string((unsigned long long)expect);
            return false;
        }
        struct stat st;
        if (stat(it.raw_path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
            err = "raw file missing for " + it.id + ": " + it.raw_path;
            return false;
        }
        if ((size_t)st.st_size != it.raw_bytes) {
            err = "raw size mismatch for " + it.id + ": file " + std::to_string((long long)st.st_size) +
                  " vs manifest " + std::to_string(it.raw_bytes);
            return false;
        }
        it.raw.resize(it.raw_bytes);
        std::ifstream rf(it.raw_path.c_str(), std::ios::binary);
        if (!rf || !rf.read((char *)it.raw.data(), (std::streamsize)it.raw_bytes)) {
            err = "cannot read raw file for " + it.id + ": " + it.raw_path;
            return false;
        }
        std::string got = sha256_hex(it.raw.data(), it.raw.size());
        if (got != it.raw_sha) {
            err = "SHA-256 mismatch for " + it.id + " (" + it.raw_path + "): computed " + got +
                  ", manifest " + it.raw_sha;
            return false;
        }
        raw_total += it.raw_bytes;
        items.push_back(std::move(it));
    }
    if (items.empty()) { err = "manifest has no rows: " + path; return false; }
    return true;
}

static bool parse_plugin_spec(const std::string &spec, std::string &label, std::string &path,
                              std::string &err) {
    size_t pos = spec.find('=');
    if (pos == std::string::npos || pos == 0 || pos + 1 >= spec.size()) {
        err = "plugin spec must be label=path: " + spec;
        return false;
    }
    label = spec.substr(0, pos);
    path = spec.substr(pos + 1);
    for (size_t i = 0; i < label.size(); ++i) {
        unsigned char c = (unsigned char)label[i];
        if (c <= ' ' || c == ',' || c == '\n' || c == '\r') {
            err = "invalid plugin label: " + label;
            return false;
        }
    }
    return true;
}

static bool load_plugin(const std::string &spec, Plugin &p, std::string &err) {
    if (!parse_plugin_spec(spec, p.label, p.path, err)) return false;
    if (p.path.find('/') == std::string::npos) p.path = "./" + p.path;
    p.handle = dlopen(p.path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!p.handle) { err = "dlopen " + p.path + " failed: " + std::string(dlerror()); return false; }
    p.maskfn = (MaskFn)dlsym(p.handle, "qnb_mask");
    p.encode = (EncodeFn)dlsym(p.handle, "qnb_encode");
    p.decode = (DecodeFn)dlsym(p.handle, "qnb_decode");
    p.freefn = (FreeFn)dlsym(p.handle, "qnb_free");
    p.namefn = (StrFn)dlsym(p.handle, "qnb_name");
    p.infofn = (StrFn)dlsym(p.handle, "qnb_info");
    if (!p.maskfn || !p.encode || !p.decode || !p.freefn || !p.namefn || !p.infofn) {
        err = "plugin " + p.path + " missing required qnb_* symbols";
        return false;
    }
    p.mask = p.maskfn();
    const char *name = p.namefn();
    const char *info = p.infofn();
    p.pname = name ? name : p.label;
    p.info = info ? info : "";
    if (p.mask & ~0xFF) { err = "plugin " + p.label + " mask has bits above bit7"; return false; }
    for (int f = 0; f < QNB_FMT_COUNT; ++f) {
        bool enc = (p.mask & (1 << f)) != 0;
        bool dec = (p.mask & (1 << (f + 4))) != 0;
        if (enc != dec) {
            err = "plugin " + p.label + " has asymmetric encode/decode mask for " + kFmtNames[f];
            return false;
        }
    }
    if ((p.mask & 0x0F) == 0) { err = "plugin " + p.label + " supports no layout"; return false; }
    return true;
}

struct HwCounters {
    int fd_ins = -1, fd_cyc = -1;
    bool requested = false;
    bool available = false;
#ifdef __linux__
    int open_one(uint32_t config) {
        struct perf_event_attr a;
        memset(&a, 0, sizeof a);
        a.type = PERF_TYPE_HARDWARE;
        a.size = sizeof a;
        a.config = config;
        a.exclude_kernel = 1;
        a.exclude_hv = 1;
        return (int)syscall(__NR_perf_event_open, &a, 0, -1, -1, 0);
    }
#endif
    void init(bool want) {
        requested = want;
#ifdef __linux__
        if (!want) return;
        fd_ins = open_one(PERF_COUNT_HW_INSTRUCTIONS);
        fd_cyc = open_one(PERF_COUNT_HW_CPU_CYCLES);
        available = (fd_ins >= 0 && fd_cyc >= 0);
        if (!available) {
            if (fd_ins >= 0) close(fd_ins);
            if (fd_cyc >= 0) close(fd_cyc);
            fd_ins = fd_cyc = -1;
        }
#endif
    }
    void arm() {
#ifdef __linux__
        if (!available) return;
        ioctl(fd_ins, PERF_EVENT_IOC_RESET, 0);
        ioctl(fd_cyc, PERF_EVENT_IOC_RESET, 0);
        ioctl(fd_ins, PERF_EVENT_IOC_ENABLE, 0);
        ioctl(fd_cyc, PERF_EVENT_IOC_ENABLE, 0);
#endif
    }
    void read(uint64_t &ins, uint64_t &cyc, uint64_t &ok) {
        ins = 0; cyc = 0; ok = 0;
#ifdef __linux__
        if (!available) return;
        ioctl(fd_ins, PERF_EVENT_IOC_DISABLE, 0);
        ioctl(fd_cyc, PERF_EVENT_IOC_DISABLE, 0);
        uint64_t a = 0, b = 0;
        ssize_t ra = ::read(fd_ins, &a, sizeof a);
        ssize_t rb = ::read(fd_cyc, &b, sizeof b);
        if (ra == (ssize_t)sizeof a && rb == (ssize_t)sizeof b) { ins = a; cyc = b; ok = 1; }
#endif
    }
};

static bool write_verify_csv(const std::string &path, const std::vector<VerifyRow> &rows) {
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fprintf(f, "label,plugin_name,item,layout,width,height,raw_bytes,stream_bytes,encode_ok,decode_ok,roundtrip_ok,status\n");
    for (size_t i = 0; i < rows.size(); ++i) {
        const VerifyRow &v = rows[i];
        std::fprintf(f, "%s,%s,%s,%s,%u,%u,%zu,%zu,%d,%d,%d,%s\n",
                     v.label.c_str(), v.pname.c_str(), v.item.c_str(), v.layout.c_str(), v.w, v.h,
                     v.raw_bytes, v.stream_bytes, v.encode_ok, v.decode_ok, v.roundtrip_ok, v.status.c_str());
    }
    std::fclose(f);
    return true;
}

static bool write_sizes_csv(const std::string &path, const std::vector<VerifyRow> &rows) {
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fprintf(f, "label,plugin_name,item,layout,width,height,raw_bytes,stream_bytes,bits_per_pixel\n");
    for (size_t i = 0; i < rows.size(); ++i) {
        const VerifyRow &v = rows[i];
        double bpp = (v.w && v.h) ? (double)v.stream_bytes * 8.0 / ((double)v.w * (double)v.h) : 0.0;
        std::fprintf(f, "%s,%s,%s,%s,%u,%u,%zu,%zu,%.6f\n",
                     v.label.c_str(), v.pname.c_str(), v.item.c_str(), v.layout.c_str(), v.w, v.h,
                     v.raw_bytes, v.stream_bytes, bpp);
    }
    std::fclose(f);
    return true;
}

static std::string iso_utc_now() {
    time_t t = time(nullptr);
    struct tm tmv;
    gmtime_r(&t, &tmv);
    char buf[32];
    strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tmv);
    return std::string(buf);
}

static std::string cpu_model() {
    std::ifstream in("/proc/cpuinfo");
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("model name", 0) == 0) {
            size_t p = line.find(':');
            if (p != std::string::npos) {
                std::string v = line.substr(p + 1);
                size_t b = v.find_first_not_of(" \t");
                return b == std::string::npos ? std::string() : v.substr(b);
            }
        }
    }
    return "";
}

static void print_usage() {
    std::fprintf(stderr,
                 "usage: qnb_driver --manifests DIR --out-dir DIR [--rounds N] [--target-ms N] "
                 "[--warmup-ms N] [--seed N] [--cpu N] [--no-hw] "
                 "(--plugin label=PATH | label=PATH) ...\n");
}

}  // namespace

int main(int argc, char **argv) {
    std::string manifest_dir, out_dir;
    std::vector<std::string> plugin_specs;
    long rounds = 5, target_ms = 100, warmup_ms = 100;
    long long seed = 20261229;
    int cpu = 6;
    bool no_hw = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto need = [&]() -> std::string {
            if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", a.c_str()); std::exit(2); }
            return std::string(argv[++i]);
        };
        auto parse_ll = [&](const std::string &s, long long &out) -> bool {
            char *end = nullptr;
            errno = 0;
            long long v = std::strtoll(s.c_str(), &end, 10);
            if (errno != 0 || !end || *end != '\0' || end == s.c_str()) return false;
            out = v;
            return true;
        };
        if (a == "--manifests") manifest_dir = need();
        else if (a == "--out-dir") out_dir = need();
        else if (a == "--rounds") { long long v = 0; if (!parse_ll(need(), v)) { std::fprintf(stderr, "invalid --rounds\n"); return 2; } rounds = (long)v; }
        else if (a == "--target-ms") { long long v = 0; if (!parse_ll(need(), v)) { std::fprintf(stderr, "invalid --target-ms\n"); return 2; } target_ms = (long)v; }
        else if (a == "--warmup-ms") { long long v = 0; if (!parse_ll(need(), v)) { std::fprintf(stderr, "invalid --warmup-ms\n"); return 2; } warmup_ms = (long)v; }
        else if (a == "--seed") { long long v = 0; if (!parse_ll(need(), v)) { std::fprintf(stderr, "invalid --seed\n"); return 2; } seed = v; }
        else if (a == "--cpu") { long long v = 0; if (!parse_ll(need(), v)) { std::fprintf(stderr, "invalid --cpu\n"); return 2; } cpu = (int)v; }
        else if (a == "--no-hw") no_hw = true;
        else if (a == "--plugin" || a == "-p") plugin_specs.push_back(need());
        else if (a == "--help" || a == "-h") { print_usage(); return 0; }
        else if (!a.empty() && a[0] != '-' && a.find('=') != std::string::npos) plugin_specs.push_back(a);
        else { std::fprintf(stderr, "unknown arg %s\n", a.c_str()); print_usage(); return 2; }
    }
    if (manifest_dir.empty() || out_dir.empty() || plugin_specs.empty()) {
        std::fprintf(stderr, "need --manifests, --out-dir and at least one plugin\n");
        print_usage();
        return 2;
    }
    if (rounds <= 0 || target_ms <= 0 || warmup_ms < 0 || cpu < 0 || cpu >= CPU_SETSIZE) {
        std::fprintf(stderr, "invalid timing arguments (rounds>0, target_ms>0, warmup_ms>=0, cpu in range)\n");
        return 2;
    }
    if (!mkdir_p(out_dir)) { std::fprintf(stderr, "cannot create out dir %s\n", out_dir.c_str()); return 3; }

    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu, &set);
    if (sched_setaffinity(0, sizeof(set), &set) != 0) {
        std::fprintf(stderr, "sched_setaffinity cpu %d failed: %s\n", cpu, std::strerror(errno));
        return 3;
    }

    // Load and validate the four fixed manifests (raw size + SHA-256 once per item).
    std::vector<Item> items;
    size_t total_raw = 0;
    std::string err;
    for (int fmt = 0; fmt < QNB_FMT_COUNT; ++fmt) {
        size_t layout_raw = 0;
        size_t before = items.size();
        std::vector<Item> got;
        if (!load_manifest(manifest_dir, fmt, got, layout_raw, err)) {
            std::fprintf(stderr, "manifest error: %s\n", err.c_str());
            return 4;
        }
        std::fprintf(stderr, "manifest fmt=%s file=%s items=%zu raw_bytes=%zu\n",
                     kFmtNames[fmt], kManifestNames[fmt], got.size(), layout_raw);
        for (size_t i = 0; i < got.size(); ++i) {
            Item it = std::move(got[i]);
            it.fmt = fmt;
            items.push_back(std::move(it));
        }
        (void)before;
        total_raw += layout_raw;
    }

    // Load plugins and validate masks.
    std::vector<Plugin> plugins(plugin_specs.size());
    for (size_t i = 0; i < plugin_specs.size(); ++i) {
        if (!load_plugin(plugin_specs[i], plugins[i], err)) {
            std::fprintf(stderr, "plugin error: %s\n", err.c_str());
            return 5;
        }
        for (size_t j = 0; j < i; ++j) {
            if (plugins[j].label == plugins[i].label) {
                std::fprintf(stderr, "duplicate plugin label %s\n", plugins[i].label.c_str());
                return 5;
            }
        }
        plugins[i].streams.resize(items.size());
        std::fprintf(stderr, "plugin label=%s name=%s mask=0x%02X path=%s\n",
                     plugins[i].label.c_str(), plugins[i].pname.c_str(), plugins[i].mask,
                     plugins[i].path.c_str());
    }

    HwCounters hw;
    hw.init(!no_hw);
    std::fprintf(stderr, "hw counters requested=%d available=%d\n", hw.requested ? 1 : 0, hw.available ? 1 : 0);

    // Verification: encode + decode + memcmp for every supported plugin/layout/item.
    std::vector<VerifyRow> vrows;
    bool verify_ok = true;
    for (size_t pi = 0; pi < plugins.size() && verify_ok; ++pi) {
        Plugin &p = plugins[pi];
        for (int fmt = 0; fmt < QNB_FMT_COUNT && verify_ok; ++fmt) {
            if (!(p.mask & (1 << fmt))) continue;
            for (size_t idx = 0; idx < items.size(); ++idx) {
                const Item &it = items[idx];
                if (it.fmt != fmt) continue;
                VerifyRow vr;
                vr.label = p.label; vr.pname = p.pname; vr.item = it.id; vr.layout = kFmtNames[fmt];
                vr.w = it.w; vr.h = it.h; vr.raw_bytes = it.raw_bytes;
                int er = -1, dr = -1;
                size_t en = 0, dn = 0;
                void *out = nullptr;
                size_t n = 0;
                int r = p.encode(it.raw.data(), it.raw_bytes, it.w, it.h, fmt, &out, &n);
                er = r; en = n;
                if (r == 0 && out && n > 0) {
                    vr.encode_ok = 1;
                    vr.stream_bytes = n;
                    p.streams[idx].assign((const uint8_t *)out, (const uint8_t *)out + n);
                }
                if (out) p.freefn(out);
                if (vr.encode_ok) {
                    void *dout = nullptr;
                    size_t dnsize = 0;
                    int d = p.decode(p.streams[idx].data(), p.streams[idx].size(), it.w, it.h, fmt, &dout, &dnsize);
                    dr = d; dn = dnsize;
                    if (d == 0 && dout) {
                        vr.decode_ok = 1;
                        if (dnsize == it.raw_bytes && std::memcmp(dout, it.raw.data(), it.raw_bytes) == 0)
                            vr.roundtrip_ok = 1;
                    }
                    if (dout) p.freefn(dout);
                }
                if (vr.roundtrip_ok) vr.status = "ok";
                else if (!vr.encode_ok) vr.status = "encode_failed";
                else if (!vr.decode_ok) vr.status = "decode_failed";
                else vr.status = "roundtrip_mismatch";
                vrows.push_back(vr);
                if (!vr.roundtrip_ok) {
                    verify_ok = false;
                    std::fprintf(stderr,
                                 "verify failed label=%s name=%s item=%s fmt=%s status=%s encode_rc=%d stream=%zu decode_rc=%d decoded=%zu expected=%zu\n",
                                 p.label.c_str(), p.pname.c_str(), it.id.c_str(), kFmtNames[fmt],
                                 vr.status.c_str(), er, en, dr, dn, it.raw_bytes);
                    break;
                }
            }
        }
    }

    std::string verify_path = out_dir + "/verify.csv";
    std::string sizes_path = out_dir + "/stream_sizes.csv";
    if (!write_verify_csv(verify_path, vrows)) { std::fprintf(stderr, "cannot write %s\n", verify_path.c_str()); return 6; }
    if (!write_sizes_csv(sizes_path, vrows)) { std::fprintf(stderr, "cannot write %s\n", sizes_path.c_str()); return 6; }
    if (!verify_ok) return 10;

    // Record environment/configuration (outside the timed region).
    std::string env_path = out_dir + "/env.txt";
    {
        FILE *f = std::fopen(env_path.c_str(), "wb");
        if (!f) { std::fprintf(stderr, "cannot write %s\n", env_path.c_str()); return 6; }
        std::string uname_s, kernel_s, hostname_s;
        struct utsname u;
        if (uname(&u) == 0) {
            uname_s = std::string(u.sysname) + " " + u.release + " " + u.machine;
            kernel_s = u.release;
            hostname_s = u.nodename;
        }
        char cwdbuf[4096];
        std::string cwd_s = getcwd(cwdbuf, sizeof cwdbuf) ? std::string(cwdbuf) : std::string();
        long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
        std::fprintf(f, "driver=qnb_driver\n");
        std::fprintf(f, "driver_build_compiler=%s\n", __VERSION__);
        std::fprintf(f, "driver_build_date=%s %s\n", __DATE__, __TIME__);
        std::fprintf(f, "timestamp_utc=%s\n", iso_utc_now().c_str());
        std::fprintf(f, "cwd=%s\n", cwd_s.c_str());
        std::fprintf(f, "hostname=%s\n", hostname_s.c_str());
        std::fprintf(f, "uname=%s\n", uname_s.c_str());
        std::fprintf(f, "kernel=%s\n", kernel_s.c_str());
        std::fprintf(f, "cpu_model=%s\n", cpu_model().c_str());
        std::fprintf(f, "nproc=%ld\n", ncpu);
        std::fprintf(f, "cpu_pinned=%d\n", cpu);
        std::fprintf(f, "manifest_dir=%s\n", manifest_dir.c_str());
        for (int fmt = 0; fmt < QNB_FMT_COUNT; ++fmt)
            std::fprintf(f, "manifest.%s=%s\n", kFmtNames[fmt], kManifestNames[fmt]);
        std::fprintf(f, "dataset.items=%zu\n", items.size());
        std::fprintf(f, "dataset.raw_bytes=%zu\n", total_raw);
        std::fprintf(f, "rounds=%ld\n", rounds);
        std::fprintf(f, "target_ms=%ld\n", target_ms);
        std::fprintf(f, "warmup_ms=%ld\n", warmup_ms);
        std::fprintf(f, "seed=%lld\n", seed);
        std::fprintf(f, "hw_requested=%d\n", hw.requested ? 1 : 0);
        std::fprintf(f, "hw_available=%d\n", hw.available ? 1 : 0);
        std::fprintf(f, "hw_event=PERF_TYPE_HARDWARE instructions+cycles exclude_kernel=1 exclude_hv=1\n");
        std::fprintf(f, "timer=CLOCK_MONOTONIC_RAW\n");
        std::fprintf(f, "mbps=raw_bytes_per_pass*passes*1000/elapsed_ns (10^6 bytes/s)\n");
        std::fprintf(f, "shuffle=Fisher-Yates per round, mt19937_64(seed)\n");
        std::fprintf(f, "plugin_count=%zu\n", plugins.size());
        for (size_t i = 0; i < plugins.size(); ++i) {
            const Plugin &p = plugins[i];
            std::fprintf(f, "plugin.%zu.label=%s\n", i, p.label.c_str());
            std::fprintf(f, "plugin.%zu.path=%s\n", i, p.path.c_str());
            std::fprintf(f, "plugin.%zu.name=%s\n", i, p.pname.c_str());
            std::fprintf(f, "plugin.%zu.mask=0x%02X\n", i, p.mask);
            std::fprintf(f, "plugin.%zu.info=%s\n", i, p.info.c_str());
        }
        std::fclose(f);
    }

    // Build (plugin, layout, op) jobs; every supported layout uses all its items.
    std::vector<Job> jobs;
    for (size_t pi = 0; pi < plugins.size(); ++pi) {
        for (int fmt = 0; fmt < QNB_FMT_COUNT; ++fmt) {
            if (!(plugins[pi].mask & (1 << fmt))) continue;
            for (int op = 0; op < 2; ++op) {
                Job j;
                j.plugin = (int)pi; j.fmt = fmt; j.op = op;
                for (size_t idx = 0; idx < items.size(); ++idx) {
                    if (items[idx].fmt != fmt) continue;
                    j.item_idx.push_back((int)idx);
                    j.raw_bytes += items[idx].raw_bytes;
                }
                if (j.item_idx.empty()) { std::fprintf(stderr, "no items for layout %s\n", kFmtNames[fmt]); return 7; }
                jobs.push_back(j);
            }
        }
    }
    if (jobs.empty()) { std::fprintf(stderr, "no timing jobs\n"); return 7; }

    // Timed pass: only codec calls + qnb_free on returned buffers. No I/O.
    auto do_pass = [&](const Job &job) -> bool {
        Plugin &p = plugins[(size_t)job.plugin];
        if (job.op == 0) {
            for (size_t k = 0; k < job.item_idx.size(); ++k) {
                const Item &it = items[(size_t)job.item_idx[k]];
                void *out = nullptr;
                size_t out_size = 0;
                int r = p.encode(it.raw.data(), it.raw_bytes, it.w, it.h, job.fmt, &out, &out_size);
                if (r != 0 || !out) { if (out) p.freefn(out); return false; }
                p.freefn(out);
            }
        } else {
            for (size_t k = 0; k < job.item_idx.size(); ++k) {
                const Item &it = items[(size_t)job.item_idx[k]];
                const std::vector<uint8_t> &s = p.streams[(size_t)job.item_idx[k]];
                void *out = nullptr;
                size_t out_size = 0;
                int r = p.decode(s.data(), s.size(), it.w, it.h, job.fmt, &out, &out_size);
                if (r != 0 || !out) { if (out) p.freefn(out); return false; }
                p.freefn(out);
            }
        }
        return true;
    };

    const uint64_t target_ns = (uint64_t)(target_ms > 0 ? target_ms : 1) * 1000000ull;
    const uint64_t warm_ns = (uint64_t)(warmup_ms > 0 ? warmup_ms : 0) * 1000000ull;

    // Warm every job before any timed round.
    for (size_t ji = 0; ji < jobs.size(); ++ji) {
        const Job &job = jobs[ji];
        if (warm_ns > 0) {
            uint64_t t0 = now_ns();
            do {
                if (!do_pass(job)) {
                    std::fprintf(stderr, "warmup failed plugin=%s layout=%s op=%s\n",
                                 plugins[(size_t)job.plugin].label.c_str(), kFmtNames[job.fmt],
                                 job.op == 0 ? "encode" : "decode");
                    return 20;
                }
            } while (now_ns() - t0 < warm_ns);
        } else if (!do_pass(job)) {
            std::fprintf(stderr, "warmup failed plugin=%s layout=%s op=%s\n",
                         plugins[(size_t)job.plugin].label.c_str(), kFmtNames[job.fmt],
                         job.op == 0 ? "encode" : "decode");
            return 20;
        }
    }

    std::vector<Sample> rows;
    rows.reserve((size_t)rounds * jobs.size());
    std::vector<int> order(jobs.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = (int)i;
    std::mt19937_64 rng((uint64_t)seed);
    uint64_t cpu_mismatch = 0;
    for (long round = 0; round < rounds; ++round) {
        // Fisher-Yates shuffle over all (plugin, layout, op) jobs.
        for (size_t i = order.size(); i > 1; --i) {
            size_t j = (size_t)(rng() % (uint64_t)i);
            std::swap(order[i - 1], order[j]);
        }
        for (size_t oi = 0; oi < order.size(); ++oi) {
            const Job &job = jobs[(size_t)order[oi]];
            uint64_t passes = 0, ins = 0, cyc = 0, hok = 0;
            hw.arm();
            uint64_t t0 = now_ns();
            uint64_t t1 = t0;
            do {
                if (!do_pass(job)) {
                    std::fprintf(stderr, "timed pass failed plugin=%s layout=%s op=%s round=%ld\n",
                                 plugins[(size_t)job.plugin].label.c_str(), kFmtNames[job.fmt],
                                 job.op == 0 ? "encode" : "decode", round);
                    return 21;
                }
                ++passes;
                t1 = now_ns();
            } while (t1 - t0 < target_ns);
            hw.read(ins, cyc, hok);
            Sample s;
            s.round = (int)round;
            s.order = (int)oi;
            s.plugin = job.plugin;
            s.fmt = job.fmt;
            s.op = job.op;
            s.items = (uint64_t)job.item_idx.size();
            s.raw_bytes = (uint64_t)job.raw_bytes;
            s.passes = passes;
            s.elapsed_ns = t1 - t0;
            s.mbps = (double)job.raw_bytes * (double)passes * 1000.0 / (double)(t1 - t0);
            s.instructions = ins;
            s.cycles = cyc;
            s.hw_ok = hok;
            s.cpu = sched_getcpu();
            if (s.cpu != cpu) ++cpu_mismatch;
            rows.push_back(s);
        }
    }

    std::string raw_path = out_dir + "/raw_samples.csv";
    FILE *f = std::fopen(raw_path.c_str(), "wb");
    if (!f) { std::fprintf(stderr, "cannot write %s\n", raw_path.c_str()); return 22; }
    std::fprintf(f, "round,order,plugin,layout,op,items,raw_bytes,passes,elapsed_ns,mbps,instructions,cycles,hw_ok,cpu,seed,target_ms\n");
    for (size_t i = 0; i < rows.size(); ++i) {
        const Sample &s = rows[i];
        const Plugin &p = plugins[(size_t)s.plugin];
        std::fprintf(f, "%d,%d,%s,%s,%s,%llu,%llu,%llu,%llu,%.6f,%llu,%llu,%llu,%d,%lld,%ld\n",
                     s.round, s.order, p.label.c_str(), kFmtNames[s.fmt], s.op == 0 ? "encode" : "decode",
                     (unsigned long long)s.items, (unsigned long long)s.raw_bytes,
                     (unsigned long long)s.passes, (unsigned long long)s.elapsed_ns, s.mbps,
                     (unsigned long long)s.instructions, (unsigned long long)s.cycles,
                     (unsigned long long)s.hw_ok, s.cpu, seed, target_ms);
    }
    std::fclose(f);
    if (cpu_mismatch) std::fprintf(stderr, "warning: %llu samples observed off pinned CPU %d\n",
                                   (unsigned long long)cpu_mismatch, cpu);
    std::fprintf(stderr,
                 "measurement done: rows=%zu jobs=%zu rounds=%ld target_ms=%ld warmup_ms=%ld seed=%lld cpu=%d hw_ok_samples=%zu\n",
                 rows.size(), jobs.size(), rounds, target_ms, warmup_ms, seed, cpu,
                 (size_t)std::count_if(rows.begin(), rows.end(), [](const Sample &s) { return s.hw_ok == 1; }));
    return 0;
}
