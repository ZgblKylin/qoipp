// QOI Next RGB 路线评估：QOI 的 RUN / INDEX 消融 + 透明/少色合成夹具 + 原型块对照。
//
// 变体：full（与 third_party/qoi.h 参考编码器逐字节相同） / no_run / no_index / bare。
// no_run：不发射 RUN；相邻相同像素照常走 INDEX/DIFF/LUMA/RGB(A)。
// no_index：不发射 INDEX；哈希槽仍按参考编码器规则更新。
// bare：两者都关。
// 输出只写到调用方指定的目录。
//
// 用法：qoi_ablation <repo-root> <out_dir>

#define QOI_IMPLEMENTATION
#define QOI_NO_STDIO
#include "qoi.h"
#include "qoi_next_proto.h"
#include "bench_image.hpp"
#include "synthetic_rgba.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

namespace {

struct Image {
    std::string id;
    std::string source;
    std::string content;
    u32 w = 0;
    u32 h = 0;
    int channels = 3;
    std::vector<u8> pixels; // interleaved RGB/RGBA
};

std::vector<u8> read_file(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { std::cerr << "cannot read " << path << "\n"; std::exit(3); }
    f.seekg(0, std::ios::end);
    const std::streamoff n = f.tellg();
    f.seekg(0, std::ios::beg);
    std::vector<u8> d(static_cast<std::size_t>(n));
    if (n > 0) f.read(reinterpret_cast<char*>(d.data()), n);
    if (!f) { std::cerr << "read failed " << path << "\n"; std::exit(3); }
    return d;
}

Image make_generated(const qoipp_bench::image_spec& spec) {
    auto c = qoipp_bench::generate_image(spec, 1024);
    Image im; im.id = "gen/rgb/" + spec.id; im.source = "generated"; im.content = spec.id;
    im.w = c.width; im.h = c.height; im.channels = static_cast<int>(c.channels);
    im.pixels = std::move(c.pixels);
    return im;
}

Image make_real_rgb(const std::string& name, u32 w, u32 h, const std::string& path) {
    std::vector<u8> raw = read_file(path);
    if (raw.size() != static_cast<std::size_t>(w) * h * 3u) { std::cerr << "unexpected raw size " << path << "\n"; std::exit(3); }
    Image im; im.id = "real/" + name + "/rgb24"; im.source = "real"; im.content = "real";
    im.w = w; im.h = h; im.channels = 3; im.pixels = std::move(raw);
    return im;
}

Image make_synthetic(const rgb_route::SyntheticImage& s) {
    Image im; im.id = s.id; im.source = "synthetic"; im.content = "synthetic";
    im.w = s.w; im.h = s.h; im.channels = 4; im.pixels = s.rgba;
    return im;
}

struct QoiCounts {
    u64 run = 0, index = 0, diff = 0, luma = 0, rgb = 0, rgba = 0;
};

struct QoiVariant {
    const char* name;
    bool use_run;
    bool use_index;
};

// 逐像素循环沿用 third_party/qoi.h 的 qoi_encode，只是由开关决定是否发射 RUN/INDEX。
void encode_variant(const std::vector<u8>& pixels, u32 width, u32 height, int channels,
                    bool use_run, bool use_index, std::vector<u8>& out, QoiCounts& st) {
    out.clear();
    out.reserve(static_cast<std::size_t>(width) * height * (static_cast<std::size_t>(channels) + 1u) + 22u);
    out.push_back('q'); out.push_back('o'); out.push_back('i'); out.push_back('f');
    auto put_be32 = [&](u32 v) {
        out.push_back(static_cast<u8>(v >> 24)); out.push_back(static_cast<u8>(v >> 16));
        out.push_back(static_cast<u8>(v >> 8)); out.push_back(static_cast<u8>(v));
    };
    put_be32(width); put_be32(height);
    out.push_back(static_cast<u8>(channels)); out.push_back(0);

    union Px { struct { u8 r, g, b, a; } rgba; u32 v; };
    Px index[64];
    std::memset(index, 0, sizeof(index));
    Px px{}; Px px_prev{};
    px_prev.rgba.r = 0; px_prev.rgba.g = 0; px_prev.rgba.b = 0; px_prev.rgba.a = 255;
    px = px_prev;
    const u8* src = pixels.data();
    const int px_len = static_cast<int>(width * height) * channels;
    const int px_end = px_len - channels;
    int run = 0;
    for (int px_pos = 0; px_pos < px_len; px_pos += channels) {
        px.rgba.r = src[px_pos + 0]; px.rgba.g = src[px_pos + 1]; px.rgba.b = src[px_pos + 2];
        if (channels == 4) px.rgba.a = src[px_pos + 3];
        if (use_run && px.v == px_prev.v) {
            ++run;
            if (run == 62 || px_pos == px_end) {
                out.push_back(static_cast<u8>(0xc0u | static_cast<u8>(run - 1)));
                st.run++; run = 0;
            }
        } else {
            if (run > 0) { out.push_back(static_cast<u8>(0xc0u | static_cast<u8>(run - 1))); st.run++; run = 0; }
            const int index_pos = (px.rgba.r * 3 + px.rgba.g * 5 + px.rgba.b * 7 + px.rgba.a * 11) & 63;
            if (use_index && index[index_pos].v == px.v) {
                out.push_back(static_cast<u8>(0x00u | static_cast<u8>(index_pos)));
                st.index++;
            } else {
                if (index[index_pos].v != px.v) index[index_pos] = px;
                if (px.rgba.a == px_prev.rgba.a) {
                    const signed char vr = static_cast<signed char>(px.rgba.r - px_prev.rgba.r);
                    const signed char vg = static_cast<signed char>(px.rgba.g - px_prev.rgba.g);
                    const signed char vb = static_cast<signed char>(px.rgba.b - px_prev.rgba.b);
                    const signed char vg_r = static_cast<signed char>(vr - vg);
                    const signed char vg_b = static_cast<signed char>(vb - vg);
                    if (vr > -3 && vr < 2 && vg > -3 && vg < 2 && vb > -3 && vb < 2) {
                        out.push_back(static_cast<u8>(0x40u | ((vr + 2) << 4) | ((vg + 2) << 2) | (vb + 2)));
                        st.diff++;
                    } else if (vg_r > -9 && vg_r < 8 && vg > -33 && vg < 32 && vg_b > -9 && vg_b < 8) {
                        out.push_back(static_cast<u8>(0x80u | static_cast<u8>(vg + 32)));
                        out.push_back(static_cast<u8>(((vg_r + 8) << 4) | (vg_b + 8)));
                        st.luma++;
                    } else {
                        out.push_back(0xfe); out.push_back(px.rgba.r); out.push_back(px.rgba.g); out.push_back(px.rgba.b);
                        st.rgb++;
                    }
                } else {
                    out.push_back(0xff); out.push_back(px.rgba.r); out.push_back(px.rgba.g);
                    out.push_back(px.rgba.b); out.push_back(px.rgba.a);
                    st.rgba++;
                }
            }
        }
        px_prev = px;
    }
    static const u8 pad[8] = {0, 0, 0, 0, 0, 0, 0, 1};
    for (int i = 0; i < 8; ++i) out.push_back(pad[i]);
}

int encode_proto(const Image& im, int dict, int rgb_transform, u64& out_size, bool& verified) {
    qn_desc src; std::memset(&src, 0, sizeof(src));
    src.width = im.w; src.height = im.h;
    src.format = (im.channels == 4) ? QN_FMT_RGBA32 : QN_FMT_RGB24;
    qn_options_default(&src.options);
    src.options.dict = static_cast<u8>(dict);
    src.options.rgb_transform = static_cast<u8>(rgb_transform);
    src.planes[0].data = const_cast<u8*>(im.pixels.data());
    src.planes[0].stride = static_cast<std::size_t>(im.w) * static_cast<std::size_t>(im.channels);
    src.planes[0].capacity = im.pixels.size();
    const size_t bound = qn_encode_bound(&src);
    if (bound == 0) return 1;
    std::vector<u8> stream(bound);
    size_t sz = 0;
    const int e = qn_encode(&src, stream.data(), stream.size(), &sz);
    if (e != QN_OK) return 2;
    std::vector<u8> back(im.pixels.size());
    qn_desc dst; std::memset(&dst, 0, sizeof(dst));
    dst.format = src.format;
    dst.planes[0].data = back.data();
    dst.planes[0].stride = static_cast<std::size_t>(im.w) * static_cast<std::size_t>(im.channels);
    dst.planes[0].capacity = back.size();
    const int d = qn_decode(stream.data(), sz, &dst, nullptr);
    verified = (d == QN_OK) && (back == im.pixels);
    out_size = sz;
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) { std::cerr << "usage: qoi_ablation <repo-root> <out_dir>\n"; return 2; }
    const std::string root = argv[1];
    const std::string out_dir = argv[2];

    std::vector<Image> images;
    for (const auto& sp : qoipp_bench::image_specs()) images.push_back(make_generated(sp));
    const std::string realdir = root + "/bin/qoi-next-research/data/real";
    images.push_back(make_real_rgb("win_img0", 3840, 2400, realdir + "/win_img0_rgb24.raw"));
    images.push_back(make_real_rgb("win_img28", 3840, 2400, realdir + "/win_img28_rgb24.raw"));
    images.push_back(make_real_rgb("win_img50", 280, 175, realdir + "/win_img50_rgb24.raw"));
    for (const auto& s : rgb_route::synthetic_images()) images.push_back(make_synthetic(s));

    const QoiVariant variants[4] = {
        {"full", true, true}, {"no_run", false, true}, {"no_index", true, false}, {"bare", false, false},
    };

    std::ofstream fa(out_dir + "/qoi_ablation.csv", std::ios::binary);
    std::ofstream fp(out_dir + "/qoi_vs_block_proto.csv", std::ios::binary);
    if (!fa || !fp) { std::cerr << "cannot write outputs\n"; return 4; }
    fa << "image,source,content,w,h,channels,variant,total_bytes,bpp,run,index,diff,luma,rgb,rgba,"
          "run_bytes,index_bytes,diff_bytes,luma_bytes,rgb_bytes,rgba_bytes,ref_match,roundtrip\n";
    fp << "image,source,content,dict,rgb_transform,stream_bytes,payload_bytes,payload_bpp,total_bpp,roundtrip\n";
    fa.setf(std::ios::fixed); fa.precision(7);
    fp.setf(std::ios::fixed); fp.precision(7);

    int failures = 0;
    for (const Image& im : images) {
        const u64 pixels = static_cast<u64>(im.w) * im.h;
        qoi_desc desc; std::memset(&desc, 0, sizeof(desc));
        desc.width = im.w; desc.height = im.h; desc.channels = static_cast<u8>(im.channels); desc.colorspace = 0;
        int ref_len = 0;
        void* ref = qoi_encode(im.pixels.data(), &desc, &ref_len);
        if (!ref) { std::cerr << "reference qoi_encode failed " << im.id << "\n"; return 5; }
        for (const QoiVariant& v : variants) {
            QoiCounts st;
            std::vector<u8> out;
            encode_variant(im.pixels, im.w, im.h, im.channels, v.use_run, v.use_index, out, st);
            bool ref_match = (static_cast<int>(out.size()) == ref_len) && std::memcmp(out.data(), ref, static_cast<std::size_t>(ref_len)) == 0;
            if (std::string(v.name) == "full" && !ref_match) { ++failures; std::cerr << "FULL MISMATCH " << im.id << "\n"; }
            qoi_desc dd; std::memset(&dd, 0, sizeof(dd));
            void* dec = qoi_decode(out.data(), static_cast<int>(out.size()), &dd, im.channels);
            bool ok = dec != nullptr && dd.width == im.w && dd.height == im.h && dd.channels == im.channels &&
                      std::memcmp(dec, im.pixels.data(), im.pixels.size()) == 0;
            if (!ok) { ++failures; std::cerr << "roundtrip failed " << im.id << "/" << v.name << "\n"; }
            if (dec) std::free(dec);
            const double bpp = static_cast<double>(out.size()) * 8.0 / static_cast<double>(pixels);
            fa << im.id << ',' << im.source << ',' << im.content << ',' << im.w << ',' << im.h << ',' << im.channels << ','
               << v.name << ',' << out.size() << ',' << bpp << ',' << st.run << ',' << st.index << ',' << st.diff << ','
               << st.luma << ',' << st.rgb << ',' << st.rgba << ',' << st.run << ',' << st.index << ',' << st.diff << ','
               << (st.luma * 2) << ',' << (st.rgb * 4) << ',' << (st.rgba * 5) << ','
               << (ref_match ? 1 : 0) << ',' << (ok ? 1 : 0) << '\n';
        }
        std::free(ref);
        for (int dict = 0; dict < 3; ++dict) {
            for (int xf = 0; xf < 2; ++xf) {
                u64 sz = 0; bool verified = false;
                const int e = encode_proto(im, dict, xf, sz, verified);
                if (e != 0 || !verified) { ++failures; std::cerr << "proto failed " << im.id << " dict=" << dict << " xf=" << xf << " e=" << e << " verified=" << verified << "\n"; }
                const u64 payload = sz >= 32 ? sz - 32 : 0;
                fp << im.id << ',' << im.source << ',' << im.content << ',' << dict << ',' << xf << ',' << sz << ','
                   << payload << ',' << (static_cast<double>(payload) * 8.0 / static_cast<double>(pixels)) << ','
                   << (static_cast<double>(sz) * 8.0 / static_cast<double>(pixels)) << ',' << (verified ? 1 : 0) << '\n';
            }
        }
        std::cerr << "done " << im.id << "\n";
    }
    if (!fa || !fp) { std::cerr << "write failed\n"; return 4; }
    std::cerr << "failures=" << failures << "\n";
    return failures == 0 ? 0 : 1;
}
