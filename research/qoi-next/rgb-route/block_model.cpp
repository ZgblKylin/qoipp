// QOI Next RGB 路线评估：块模型组合估算（identity/cross 域 x 字典 x 档位）。
//
// 只读取仓库已有生成器/真实 raw 与自己的合成夹具，不写仓库其他目录。
// 模型沿用 research/qoi-next/analysis/stats_tool.cpp 的约定：
//   * 16 样本分量块，RGB/RGBA 扫描组 16x1，组内顺序 R,G,B(,A) 或 G,R-G,B-G(,A)；
//   * 完整块判定 RUN -> INDEX -> 最小可用档位 -> RAW；短尾写有效长度原值；
//   * 字典 64 槽 16 B，direct 用 FNV-1a 32 + fmix32 取低 6 位（同 stats E3/E4），
//     FIFO 为精确扫描 64 槽；仅非 RUN 的 DIFF/RAW miss 写入；
//   * 档位 b={2,4}，c={2,3,4,5,6}，d={2,3,4,5,6,7}，需要 need 位时选最小可用档；
//     档位载荷 1+2*bit B，RAW 17 B，RUN/INDEX 1 B。
//   * bpp 为载荷字节（不含 32 B 帧头）。
//
// 用法：block_model <repo-root> <out.csv>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "bench_image.hpp"
#include "synthetic_rgba.hpp"

using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

namespace {

struct Plane {
    std::string name;
    u32 w = 0;
    u32 h = 0;
    std::vector<u8> d;
};

struct Image {
    std::string id;
    std::string source;
    std::string content;
    u32 w = 0;
    u32 h = 0;
    int channels = 3;
    std::vector<Plane> planes;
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
    Image im;
    im.id = "gen/rgb/" + spec.id;
    im.source = "generated";
    im.content = spec.id;
    im.w = c.width; im.h = c.height; im.channels = static_cast<int>(c.channels);
    static const char* names[4] = {"R", "G", "B", "A"};
    for (int k = 0; k < im.channels; ++k) {
        Plane p; p.name = names[k]; p.w = im.w; p.h = im.h;
        p.d.resize(static_cast<std::size_t>(im.w) * im.h);
        for (std::size_t i = 0; i < p.d.size(); ++i) p.d[i] = c.pixels[i * static_cast<std::size_t>(im.channels) + static_cast<std::size_t>(k)];
        im.planes.push_back(std::move(p));
    }
    return im;
}

Image make_real_rgb(const std::string& name, u32 w, u32 h, const std::string& path) {
    std::vector<u8> raw = read_file(path);
    if (raw.size() != static_cast<std::size_t>(w) * h * 3u) { std::cerr << "unexpected raw size " << path << "\n"; std::exit(3); }
    Image im; im.id = "real/" + name + "/rgb24"; im.source = "real"; im.content = "real";
    im.w = w; im.h = h; im.channels = 3;
    static const char* names[3] = {"R", "G", "B"};
    for (int k = 0; k < 3; ++k) {
        Plane p; p.name = names[k]; p.w = w; p.h = h; p.d.resize(static_cast<std::size_t>(w) * h);
        for (std::size_t i = 0; i < p.d.size(); ++i) p.d[i] = raw[i * 3u + static_cast<std::size_t>(k)];
        im.planes.push_back(std::move(p));
    }
    return im;
}

Image make_synthetic(const rgb_route::SyntheticImage& s) {
    Image im; im.id = s.id; im.source = "synthetic"; im.content = "synthetic";
    im.w = s.w; im.h = s.h; im.channels = 4;
    static const char* names[4] = {"R", "G", "B", "A"};
    for (int k = 0; k < 4; ++k) {
        Plane p; p.name = names[k]; p.w = s.w; p.h = s.h; p.d.resize(static_cast<std::size_t>(s.w) * s.h);
        for (std::size_t i = 0; i < p.d.size(); ++i) p.d[i] = s.rgba[i * 4u + static_cast<std::size_t>(k)];
        im.planes.push_back(std::move(p));
    }
    return im;
}

std::vector<Plane> make_cross(const Image& im) {
    std::vector<Plane> out;
    const std::size_t n = static_cast<std::size_t>(im.w) * im.h;
    if (im.channels < 3) return im.planes;
    const Plane& R = im.planes[0];
    const Plane& G = im.planes[1];
    const Plane& B = im.planes[2];
    Plane g; g.name = "G"; g.w = im.w; g.h = im.h; g.d = G.d; out.push_back(std::move(g));
    Plane rg; rg.name = "R-G"; rg.w = im.w; rg.h = im.h; rg.d.resize(n);
    Plane bg; bg.name = "B-G"; bg.w = im.w; bg.h = im.h; bg.d.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        rg.d[i] = static_cast<u8>((static_cast<int>(R.d[i]) - static_cast<int>(G.d[i])) & 255);
        bg.d[i] = static_cast<u8>((static_cast<int>(B.d[i]) - static_cast<int>(G.d[i])) & 255);
    }
    out.push_back(std::move(rg)); out.push_back(std::move(bg));
    if (im.channels == 4) { Plane a = im.planes[3]; a.name = "A"; out.push_back(std::move(a)); }
    return out;
}

inline int sdiff(int x, int left) {
    const int d = (x - left) & 255;
    return d >= 128 ? d - 256 : d;
}

int needed_bits_block(const u8* p, int left) {
    int mn = 0, mx = 0, prev = left;
    for (int i = 0; i < 16; ++i) {
        const int r = sdiff(p[i], prev); prev = p[i];
        if (i == 0) { mn = mx = r; } else { if (r < mn) mn = r; if (r > mx) mx = r; }
    }
    if (mn == 0 && mx == 0) return 0;
    for (int b = 1; b <= 8; ++b) {
        const int lo = -(1 << (b - 1)), hi = (1 << (b - 1)) - 1;
        if (mn >= lo && mx <= hi) return b;
    }
    return 8;
}

// 0=RUN,1=T2,2=T3,3=T4,4=T5,5=T6,6=T7,7=RAW
const u64 kCost[8] = {1, 5, 7, 9, 11, 13, 15, 17};

int tier_for(int need, int variant) {
    if (variant == 0) { // b: {2,4}
        if (need <= 2) return 1;
        if (need <= 4) return 3;
        return 7;
    }
    if (need <= 2) return 1;
    if (need == 3) return 2;
    if (need == 4) return 3;
    if (need == 5) return 4;
    if (need == 6) return 5;
    if (variant == 1) return 7; // c: 7/8 -> RAW
    if (need == 7) return 6;
    return 7;
}

u32 hash_block_fmix(const u8* p) {
    u32 v = 2166136261u;
    for (int i = 0; i < 16; ++i) { v ^= p[i]; v *= 16777619u; }
    v ^= v >> 16; v *= 0x85ebca6bu; v ^= v >> 13; v *= 0xc2b2ae35u; v ^= v >> 16;
    return v & 63u;
}

struct Dict {
    std::array<std::array<u8, 16>, 64> tab{};
    std::array<bool, 64> valid{};
    u32 wp = 0;
};

const char* kDictName[3] = {"none", "direct_fmix", "fifo"};
const char* kTierName[3] = {"b_2_4", "c_2_3_4_5_6", "d_2_3_4_5_6_7"};
const char* kDomainName[2] = {"identity", "cross"};

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) { std::cerr << "usage: block_model <repo-root> <out.csv>\n"; return 2; }
    const std::string root = argv[1];
    const std::string out_path = argv[2];

    std::vector<Image> images;
    for (const auto& sp : qoipp_bench::image_specs()) images.push_back(make_generated(sp));
    const std::string realdir = root + "/bin/qoi-next-research/data/real";
    images.push_back(make_real_rgb("win_img0", 3840, 2400, realdir + "/win_img0_rgb24.raw"));
    images.push_back(make_real_rgb("win_img28", 3840, 2400, realdir + "/win_img28_rgb24.raw"));
    images.push_back(make_real_rgb("win_img50", 280, 175, realdir + "/win_img50_rgb24.raw"));
    for (const auto& s : rgb_route::synthetic_images()) images.push_back(make_synthetic(s));

    std::ofstream f(out_path, std::ios::binary);
    if (!f) { std::cerr << "cannot write " << out_path << "\n"; return 4; }
    f << "image,source,content,domain,dict,tiers,bpp,bytes,pixels,full_blocks,tails,tail_samples,"
         "run,index,t2,t3,t4,t5,t6,t7,raw,lookups,hits,inserts\n";
    f.setf(std::ios::fixed);
    f.precision(7);

    for (const Image& im : images) {
        const u64 pixels = static_cast<u64>(im.w) * im.h;
        for (int dom = 0; dom < 2; ++dom) {
            if (dom == 1 && im.channels < 3) continue;
            const std::vector<Plane> planes = (dom == 0) ? im.planes : make_cross(im);
            for (int policy = 0; policy < 3; ++policy) {
                std::array<u64, 3> bytes{};
                std::array<std::array<u64, 8>, 3> mode{};
                u64 full = 0, tails = 0, tail_samples = 0;
                u64 lookups = 0, hits = 0, inserts = 0;
                Dict dict;
                for (u32 y = 0; y < im.h; ++y) {
                    for (u32 x0 = 0; x0 < im.w; x0 += 16u) {
                        for (const Plane& pl : planes) {
                            const u8* p = pl.d.data() + static_cast<std::size_t>(y) * pl.w + x0;
                            const u32 len = std::min<u32>(16u, pl.w - x0);
                            if (len < 16u) {
                                ++tails; tail_samples += len;
                                for (int v = 0; v < 3; ++v) bytes[v] += len;
                                continue;
                            }
                            ++full;
                            const int left = x0 ? static_cast<int>(p[-1]) : 0;
                            const int need = needed_bits_block(p, left);
                            if (need == 0) {
                                for (int v = 0; v < 3; ++v) { ++mode[v][0]; ++bytes[v]; }
                                continue;
                            }
                            bool hit = false;
                            u32 slot = 0;
                            if (policy != 0) {
                                ++lookups;
                                if (policy == 1) {
                                    slot = hash_block_fmix(p);
                                    hit = dict.valid[slot] && std::memcmp(dict.tab[slot].data(), p, 16) == 0;
                                } else {
                                    for (u32 i = 0; i < 64; ++i)
                                        if (dict.valid[i] && std::memcmp(dict.tab[i].data(), p, 16) == 0) { hit = true; break; }
                                }
                            }
                            if (hit) {
                                ++hits;
                                for (int v = 0; v < 3; ++v) { ++mode[v][1]; ++bytes[v]; }
                                continue;
                            }
                            if (policy != 0) {
                                ++inserts;
                                if (policy == 1) { std::memcpy(dict.tab[slot].data(), p, 16); dict.valid[slot] = true; }
                                else { std::memcpy(dict.tab[dict.wp].data(), p, 16); dict.valid[dict.wp] = true; dict.wp = (dict.wp + 1) & 63u; }
                            }
                            for (int v = 0; v < 3; ++v) {
                                const int t = tier_for(need, v);
                                ++mode[v][static_cast<std::size_t>(t)];
                                bytes[v] += kCost[t];
                            }
                        }
                    }
                }
                for (int v = 0; v < 3; ++v) {
                    const double bpp = static_cast<double>(bytes[v]) * 8.0 / static_cast<double>(pixels);
                    f << im.id << ',' << im.source << ',' << im.content << ',' << kDomainName[dom] << ','
                      << kDictName[policy] << ',' << kTierName[v] << ',' << bpp << ',' << bytes[v] << ',' << pixels << ','
                      << full << ',' << tails << ',' << tail_samples << ',';
                    f << mode[v][0] << ',' << hits << ',';
                    for (int t = 1; t < 8; ++t) f << mode[v][static_cast<std::size_t>(t)] << ',';
                    f << lookups << ',' << hits << ',' << inserts << '\n';
                }
            }
        }
        std::cerr << "done " << im.id << "\n";
    }
    if (!f) { std::cerr << "write failed\n"; return 4; }
    return 0;
}
