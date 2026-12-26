// Round-7 holdout upstream baseline: QOI (RGB24) / QOY (I420/NV12) reference byte sizes.
// Uses the same untouched reference wrappers as research/qoi-next/realset/realset_bench.cpp:
// third_party/qoi.h via benchmark/qoi_ref.cpp and third_party/qoy.h via benchmark/qoy_ref.c,
// plus qoypp_bench layout<->block conversion. Every stream is encode/decode verified.
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "qoi_ref.hpp"
#include "qoy_ref.h"
#include "qoypp_bench_image.hpp"

static void fail(const std::string& m) { std::fprintf(stderr, "holdout_baseline: %s\n", m.c_str()); std::exit(1); }

static std::vector<uint8_t> read_file(const std::string& path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) fail("cannot open " + path);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

static std::vector<std::string> split_tab(const std::string& s) {
    std::vector<std::string> out; std::string t; std::istringstream is(s);
    while (std::getline(is, t, '\t')) out.push_back(t);
    if (!s.empty() && s.back() == '\t') out.push_back("");
    return out;
}

static uint64_t qoy_encode_max_size(uint32_t w, uint32_t h) {
    const uint64_t iw = ((uint64_t)w + 1u) & ~1ULL, ih = ((uint64_t)h + 1u) & ~1ULL;
    const uint64_t blocks = (iw * ih + 3ULL) >> 2;
    return 14ULL + blocks * 7ULL + 8ULL;
}

static qoypp_bench::layout_image layout_image_from_raw(const std::vector<uint8_t>& raw, const std::string& layout, uint32_t w, uint32_t h) {
    qoypp_bench::layout_image img;
    img.layout = layout == "i420" ? qoypp_bench::layout_kind::yuv420p : qoypp_bench::layout_kind::nv12;
    img.width = w; img.height = h; img.cw = (w + 1u) / 2u; img.ch = (h + 1u) / 2u;
    const size_t n = (size_t)w * h, cn = (size_t)img.cw * img.ch;
    if (raw.size() != n + 2u * cn) fail("bad raw size for layout image");
    img.y.assign(raw.begin(), raw.begin() + n);
    if (layout == "i420") {
        img.u.assign(raw.begin() + n, raw.begin() + n + cn);
        img.v.assign(raw.begin() + n + cn, raw.begin() + n + 2u * cn);
    } else {
        img.uv.assign(raw.begin() + n, raw.begin() + n + 2u * cn);
    }
    return img;
}

static bool layout_image_matches_raw(const qoypp_bench::layout_image& img, const std::vector<uint8_t>& raw, uint32_t w, uint32_t h) {
    const size_t n = (size_t)w * h, cn = (size_t)img.cw * img.ch;
    if (img.y.size() != n || std::memcmp(img.y.data(), raw.data(), n) != 0) return false;
    if (img.layout == qoypp_bench::layout_kind::nv12)
        return img.uv.size() == 2u * cn && std::memcmp(img.uv.data(), raw.data() + n, 2u * cn) == 0;
    return img.u.size() == cn && img.v.size() == cn &&
           std::memcmp(img.u.data(), raw.data() + n, cn) == 0 &&
           std::memcmp(img.v.data(), raw.data() + n + cn, cn) == 0;
}

struct Stream { std::string id, category, group, layout, raw_path; uint32_t w = 0, h = 0; uint64_t pixels = 0; };

int main(int argc, char** argv) {
    std::string tsv, out;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--tsv" && i + 1 < argc) tsv = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else { std::fprintf(stderr, "usage: %s --tsv streams.tsv --out baseline.csv\n", argv[0]); return 2; }
    }
    if (tsv.empty() || out.empty()) { std::fprintf(stderr, "missing --tsv/--out\n"); return 2; }
    std::ifstream in(tsv.c_str()); if (!in) fail("cannot open " + tsv);
    std::string line; bool header = true; std::vector<Stream> streams;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        auto f = split_tab(line);
        if (header) { header = false; if (!f.empty() && f[0] == "id") continue; }
        if (f.size() < 9) fail("bad tsv line fields=" + std::to_string(f.size()));
        Stream s; s.id = f[0]; s.category = f[1]; s.group = f[2]; s.layout = f[3];
        s.w = (uint32_t)std::strtoul(f[4].c_str(), nullptr, 10); s.h = (uint32_t)std::strtoul(f[5].c_str(), nullptr, 10);
        s.pixels = std::strtoull(f[6].c_str(), nullptr, 10); s.raw_path = f[7];
        if (s.layout != "rgb24" && s.layout != "i420" && s.layout != "nv12") fail("bad layout " + s.layout);
        streams.push_back(s);
    }
    FILE* fo = std::fopen(out.c_str(), "w"); if (!fo) fail("cannot open output " + out);
    std::fprintf(fo, "id,category,group,layout,width,height,pixels,upstream,bytes,bpp\n");
    uint64_t checked = 0;
    for (const auto& s : streams) {
        std::vector<uint8_t> raw = read_file(s.raw_path);
        const uint32_t w = s.w, h = s.h;
        const uint64_t px = (uint64_t)w * h;
        if (px != s.pixels) fail("pixel mismatch for " + s.id + "_" + s.layout);
        size_t len = 0; const char* upstream = nullptr;
        if (s.layout == "rgb24") {
            upstream = "qoi";
            if (raw.size() != px * 3u) fail("rgb24 size mismatch " + s.id);
            const size_t bound = 22u + (size_t)px * 4u;
            const size_t asz = std::max(bound, raw.size()) + 64u;
            std::vector<uint8_t> arena(asz, 0);
            qoipp_bench::qoi_ref_set_arena(arena.data());
            qoi_desc d; std::memset(&d, 0, sizeof d); d.width = w; d.height = h; d.channels = 3; d.colorspace = 0;
            int n = 0; void* p = qoi_encode(raw.data(), &d, &n);
            if (p == nullptr || n <= 0 || (size_t)n > bound || p != arena.data()) fail("QOI encode failed " + s.id);
            std::vector<uint8_t> enc(arena.begin(), arena.begin() + n); len = (size_t)n;
            std::fill(arena.begin(), arena.end(), 0);
            qoipp_bench::qoi_ref_set_arena(arena.data());
            qoi_desc dd; std::memset(&dd, 0, sizeof dd);
            void* q = qoi_decode(enc.data(), n, &dd, 3);
            if (q == nullptr || dd.width != w || dd.height != h || dd.channels != 3 || q != arena.data() ||
                std::memcmp(arena.data(), raw.data(), raw.size()) != 0) fail("QOI roundtrip failed " + s.id);
        } else {
            upstream = "qoy";
            const size_t n = (size_t)px, cn = (size_t)((w + 1u) / 2u) * ((h + 1u) / 2u);
            if (raw.size() != n + 2u * cn) fail("yuv size mismatch " + s.id);
            qoypp_bench::layout_image img = layout_image_from_raw(raw, s.layout, w, h);
            const size_t blocks_bytes = cn * 6u;
            std::vector<uint8_t> blocks(blocks_bytes + 4u, 0);
            qoypp_bench::layout_to_blocks(img, blocks.data());
            const size_t asz = (size_t)std::max<uint64_t>(qoy_encode_max_size(w, h), (uint64_t)blocks_bytes) + 64u;
            std::vector<uint8_t> arena(asz, 0);
            qoy_ref_set_arena(arena.data());
            const int nlen = qoy_ref_encode_blocks(blocks.data(), w, h, 3u, 0u);
            if (nlen <= 0 || (size_t)nlen > asz) fail("QOY encode failed " + s.id);
            std::vector<uint8_t> enc(arena.begin(), arena.begin() + nlen); len = (size_t)nlen;
            std::fill(arena.begin(), arena.end(), 0);
            qoy_ref_set_arena(arena.data());
            const int rc = qoy_ref_decode_blocks(enc.data(), nlen, 3u);
            if (rc != 0 || std::memcmp(arena.data(), blocks.data(), blocks_bytes) != 0) fail("QOY roundtrip failed " + s.id);
            qoypp_bench::layout_image chk;
            qoypp_bench::blocks_to_layout(arena.data(), w, h, img.layout, chk);
            if (!layout_image_matches_raw(chk, raw, w, h)) fail("QOY layout roundtrip failed " + s.id);
        }
        const double bpp = (double)len * 8.0 / (double)px;
        std::fprintf(fo, "%s,%s,%s,%s,%u,%u,%llu,%s,%zu,%.6f\n", s.id.c_str(), s.category.c_str(), s.group.c_str(), s.layout.c_str(),
                     w, h, (unsigned long long)px, upstream, len, bpp);
        ++checked;
        std::printf("[baseline] %s %s %s %zu bytes %.4f bpp\n", s.id.c_str(), s.layout.c_str(), upstream, len, bpp);
    }
    std::fclose(fo);
    std::printf("[done] %llu streams verified and written to %s\n", (unsigned long long)checked, out.c_str());
    return 0;
}
