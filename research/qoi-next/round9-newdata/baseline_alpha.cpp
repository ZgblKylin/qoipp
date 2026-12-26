// Round-9 new-alpha mini holdout: upstream QOI RGBA32 (channels=4) and QOY4 (channels=4, YCbCr420A) complete byte sizes + roundtrip.
// Same reference wrappers as qoy4-bench / round8 baseline: third_party/qoi.h via benchmark/qoi_ref.cpp,
// third_party/qoy.h via benchmark/qoy_ref.c, layout blocks via benchmark/qoypp_bench_image.
#include <algorithm>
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

static void fail(const std::string& m) { std::fprintf(stderr, "alpha_baseline: %s\n", m.c_str()); std::exit(1); }

static std::vector<uint8_t> read_file(const std::string& path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) fail("cannot open " + path);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
static void write_file(const std::string& path, const uint8_t* data, size_t n) {
    std::ofstream o(path.c_str(), std::ios::binary); if (!o) fail("cannot write " + path);
    o.write((const char*)data, (std::streamsize)n); if (!o) fail("write failed " + path);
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
    return 14ULL + blocks * 12ULL + 8ULL;
}
struct Item { std::string id, category, group, rgba_path, i420_path; uint32_t w = 0, h = 0; uint64_t pixels = 0; };

int main(int argc, char** argv) {
    std::string tsv, out, sdir;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--tsv" && i + 1 < argc) tsv = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--stream-dir" && i + 1 < argc) sdir = argv[++i];
        else { std::fprintf(stderr, "usage: %s --tsv alpha_items.tsv --out raw.csv --stream-dir dir\n", argv[0]); return 2; }
    }
    if (tsv.empty() || out.empty() || sdir.empty()) { std::fprintf(stderr, "missing args\n"); return 2; }
    std::ifstream in(tsv.c_str()); if (!in) fail("cannot open tsv " + tsv);
    FILE* fo = std::fopen(out.c_str(), "w"); if (!fo) fail("cannot open out");
    std::fprintf(fo, "id,category,group,width,height,pixels,layout,upstream,bytes,bpp,qoi_roundtrip,qoy_roundtrip,layout_roundtrip\n");
    std::string line; bool header = true; int items = 0;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        auto f = split_tab(line);
        if (header) { header = false; if (!f.empty() && f[0] == "id") continue; }
        if (f.size() < 9) fail("bad tsv fields");
        Item it; it.id = f[0]; it.category = f[1]; it.group = f[2];
        it.w = (uint32_t)std::strtoul(f[3].c_str(), nullptr, 10); it.h = (uint32_t)std::strtoul(f[4].c_str(), nullptr, 10);
        it.pixels = std::strtoull(f[5].c_str(), nullptr, 10);
        it.rgba_path = f[6]; it.i420_path = f[7];
        const uint32_t w = it.w, h = it.h; const uint64_t px = (uint64_t)w * h, cn = (uint64_t)((w + 1) / 2) * ((h + 1) / 2);
        if (px != it.pixels) fail("pixels mismatch " + it.id);
        std::vector<uint8_t> rgba = read_file(it.rgba_path);
        std::vector<uint8_t> i420 = read_file(it.i420_path);
        if (rgba.size() != (size_t)px * 4u) fail("rgba size mismatch " + it.id);
        if (i420.size() != (size_t)px + 2u * (size_t)cn) fail("i420 size mismatch " + it.id);

        // ---------- QOI RGBA32 (channels=4) ----------
        const size_t qbound = 22u + (size_t)px * 5u;
        std::vector<uint8_t> qarena(std::max(qbound, rgba.size()) + 64u, 0);
        qoipp_bench::qoi_ref_set_arena(qarena.data());
        qoi_desc qd; std::memset(&qd, 0, sizeof qd); qd.width = w; qd.height = h; qd.channels = 4; qd.colorspace = 0;
        int qn = 0; void* qp = qoi_encode(rgba.data(), &qd, &qn);
        if (qp == nullptr || qn <= 0 || (size_t)qn > qbound || qp != qarena.data()) fail("QOI RGBA encode failed " + it.id);
        std::vector<uint8_t> qenc(qarena.begin(), qarena.begin() + qn);
        write_file(sdir + "/" + it.id + "_rgba32.qoi", qenc.data(), qenc.size());
        std::fill(qarena.begin(), qarena.end(), 0); qoipp_bench::qoi_ref_set_arena(qarena.data());
        qoi_desc qdd; std::memset(&qdd, 0, sizeof qdd);
        void* qdp = qoi_decode(qenc.data(), qn, &qdd, 4);
        bool qrt = qdp != nullptr && qdp == qarena.data() && qdd.width == w && qdd.height == h && qdd.channels == 4u &&
                   std::memcmp(qarena.data(), rgba.data(), rgba.size()) == 0;
        const double qbpp = 8.0 * (double)qn / (double)px;
        std::fprintf(fo, "%s,%s,%s,%u,%u,%llu,rgba32,qoi,%d,%.6f,%d,,\n", it.id.c_str(), it.category.c_str(), it.group.c_str(), w, h,
                     (unsigned long long)px, qn, qbpp, qrt ? 1 : 0);
        if (!qrt) fail("QOI RGBA roundtrip failed " + it.id);

        // ---------- QOY4 (channels=4, YCbCr420A) ----------
        qoypp_bench::planar_image planar; planar.width = w; planar.height = h;
        planar.cw = (w + 1u) / 2u; planar.ch = (h + 1u) / 2u;
        planar.y.assign(i420.begin(), i420.begin() + (std::ptrdiff_t)px);
        planar.u.assign(i420.begin() + (std::ptrdiff_t)px, i420.begin() + (std::ptrdiff_t)(px + cn));
        planar.v.assign(i420.begin() + (std::ptrdiff_t)(px + cn), i420.end());
        planar.a.assign((size_t)px, 0u);
        for (size_t i = 0; i < (size_t)px; ++i) planar.a[i] = rgba[4u * i + 3u];
        planar.alpha_varying = true;
        std::vector<uint8_t> blocks = qoypp_bench::make_reference_blocks(planar, true);
        if (blocks.size() != (size_t)cn * 10u) fail("blocks size mismatch " + it.id);
        const size_t yarea = (size_t)(std::max<uint64_t>(qoy_encode_max_size(w, h), (uint64_t)blocks.size()) + 64ULL);
        std::vector<uint8_t> arena(yarea, 0);
        qoy_ref_set_arena(arena.data());
        const int yn = qoy_ref_encode_blocks(blocks.data(), w, h, 4u, 0u);
        if (yn <= 0 || (size_t)yn > arena.size()) fail("QOY4 encode failed " + it.id);
        std::vector<uint8_t> yenc(arena.begin(), arena.begin() + yn);
        write_file(sdir + "/" + it.id + "_yuva420p.qoy", yenc.data(), yenc.size());
        std::fill(arena.begin(), arena.end(), 0); qoy_ref_set_arena(arena.data());
        const int rc = qoy_ref_decode_blocks(yenc.data(), yn, 4u);
        bool yrt = rc == 0 && std::memcmp(arena.data(), blocks.data(), blocks.size()) == 0;
        bool lrt = false;
        if (yrt) {
            qoypp_bench::layout_image chk;
            qoypp_bench::blocks_to_layout(arena.data(), w, h, qoypp_bench::layout_kind::yuva420p, chk);
            lrt = chk.y.size() == (size_t)px && chk.u.size() == (size_t)cn && chk.v.size() == (size_t)cn && chk.a.size() == (size_t)px &&
                  std::memcmp(chk.y.data(), i420.data(), (size_t)px) == 0 &&
                  std::memcmp(chk.u.data(), i420.data() + px, (size_t)cn) == 0 &&
                  std::memcmp(chk.v.data(), i420.data() + px + cn, (size_t)cn) == 0 &&
                  std::memcmp(chk.a.data(), planar.a.data(), (size_t)px) == 0;
        }
        const double ybpp = 8.0 * (double)yn / (double)px;
        std::fprintf(fo, "%s,%s,%s,%u,%u,%llu,yuva420p,qoy,%d,%.6f,,%d,%d\n", it.id.c_str(), it.category.c_str(), it.group.c_str(), w, h,
                     (unsigned long long)px, yn, ybpp, yrt ? 1 : 0, lrt ? 1 : 0);
        if (!yrt || !lrt) fail("QOY4 roundtrip failed " + it.id);
        ++items;
        std::printf("[alpha-baseline] %s %s %ux%u qoi_rgba=%d qoy4=%d\n", it.id.c_str(), it.group.c_str(), w, h, qn, yn);
    }
    std::fclose(fo);
    std::printf("[done] %d items, %d streams verified and written to %s\n", items, items * 2, out.c_str());
    return 0;
}
