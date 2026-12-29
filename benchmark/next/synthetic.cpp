// Write the existing repository generators as raw files for compare.c.
#include "bench_image.hpp"
#include "qoypp_bench_image.hpp"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using buffer = std::vector<std::uint8_t>;
static const int dimension = 1024;

static void emit(std::string id, std::string layout, const buffer& b) {
    const auto path = id + "-" + layout + ".raw";
    auto f = std::fopen(path.c_str(), "wb");
    if (!f || std::fwrite(b.data(), 1, b.size(), f) != b.size() || std::fclose(f))
        std::exit(1);
    std::printf("%s synthetic %s %d %d %s\n", id.c_str(), layout.c_str(),
                dimension, dimension, path.c_str());
}

int main() {
    for (const auto& s : qoipp_bench::image_specs())
        emit(s.id, s.channels == 3 ? "rgb24" : "rgba32",
             qoipp_bench::generate_image(s, dimension).pixels);
    for (const auto& s : qoypp_bench::image_specs()) {
        if (s.odd || s.content == qoypp_bench::content_kind::external_nv12) continue;
        auto im = qoypp_bench::generate_planar(s, dimension, dimension);
        auto planar = im.y, semi = im.y;
        planar.insert(planar.end(), im.u.begin(), im.u.end());
        planar.insert(planar.end(), im.v.begin(), im.v.end());
        for (std::size_t i = 0; i < im.u.size(); ++i) {
            semi.push_back(im.u[i]);
            semi.push_back(im.v[i]);
        }
        if (s.alpha_varying) {
            planar.insert(planar.end(), im.a.begin(), im.a.end());
            semi.insert(semi.end(), im.a.begin(), im.a.end());
        }
        emit(s.id, s.alpha_varying ? "yuva420p" : "i420", planar);
        emit(s.id, s.alpha_varying ? "nv12a" : "nv12", semi);
    }
}
