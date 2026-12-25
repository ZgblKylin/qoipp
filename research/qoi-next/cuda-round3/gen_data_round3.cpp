// Generates QOI Next CUDA round-3 inputs: raw frames plus prototype-encoded
// single-slice, LEFT-predicted 4:2:0 streams for dict=none, direct and FIFO.
// Built and run in WSL with gcc/g++ (the frozen C99 prototype is the bitstream authority).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "qoi_next_proto.h"
#include "qoypp_bench_image.hpp"

static bool write_file(const std::string& path, const std::vector<uint8_t>& data) {
    std::ofstream out(path.c_str(), std::ios::binary);
    if (!out) return false;
    out.write(reinterpret_cast<const char*>(data.data()), (std::streamsize)data.size());
    return (bool)out;
}

static std::vector<uint8_t> read_file(const std::string& path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) { std::fprintf(stderr, "cannot read %s\n", path.c_str()); std::exit(2); }
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

struct Frame {
    std::string name;
    std::string layout;
    uint32_t w = 0, h = 0;
    std::vector<uint8_t> raw;
};

static qn_desc make_desc(Frame& f, uint8_t* data) {
    qn_desc d;
    std::memset(&d, 0, sizeof d);
    d.width = f.w; d.height = f.h;
    d.format = f.layout == "nv12" ? QN_FMT_NV12 : QN_FMT_I420;
    const uint32_t cw = (f.w + 1u) / 2u, ch = (f.h + 1u) / 2u;
    if (f.layout == "nv12") {
        d.planes[0].data = data; d.planes[0].stride = f.w; d.planes[0].capacity = (size_t)f.w * f.h;
        d.planes[1].data = data + (size_t)f.w * f.h; d.planes[1].stride = (size_t)cw * 2u; d.planes[1].capacity = (size_t)cw * ch * 2u;
    } else {
        const size_t ys = (size_t)f.w * f.h, cs = (size_t)cw * ch;
        d.planes[0].data = data; d.planes[0].stride = f.w; d.planes[0].capacity = ys;
        d.planes[1].data = data + ys; d.planes[1].stride = cw; d.planes[1].capacity = cs;
        d.planes[2].data = data + ys + cs; d.planes[2].stride = cw; d.planes[2].capacity = cs;
    }
    return d;
}

static void add_photo(std::vector<Frame>& frames, uint32_t dim, const std::string& layout) {
    const std::vector<qoypp_bench::image_spec> specs = qoypp_bench::image_specs();
    for (size_t i = 0; i < specs.size(); ++i) {
        if (specs[i].id != "photo") continue;
        const qoypp_bench::planar_image p = qoypp_bench::generate_planar(specs[i], dim, dim);
        const qoypp_bench::layout_kind lk = layout == "i420" ? qoypp_bench::layout_kind::yuv420p : qoypp_bench::layout_kind::nv12;
        const qoypp_bench::layout_image li = qoypp_bench::make_layout_image(p, lk);
        Frame f; f.name = "photo"; f.layout = layout; f.w = dim; f.h = dim;
        f.raw.insert(f.raw.end(), li.y.begin(), li.y.end());
        if (layout == "i420") { f.raw.insert(f.raw.end(), li.u.begin(), li.u.end()); f.raw.insert(f.raw.end(), li.v.begin(), li.v.end()); }
        else { f.raw.insert(f.raw.end(), li.uv.begin(), li.uv.end()); }
        frames.push_back(std::move(f));
        return;
    }
    std::fprintf(stderr, "photo spec not found\n"); std::exit(2);
}

static void add_real(std::vector<Frame>& frames, const std::string& real_dir, const std::string& name, uint32_t w, uint32_t h, const std::string& layout) {
    Frame f; f.name = name; f.layout = layout; f.w = w; f.h = h;
    f.raw = read_file(real_dir + "/" + name + "_" + layout + ".raw");
    const uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    const size_t expect = (size_t)w * h + 2u * (size_t)cw * ch;
    if (f.raw.size() != expect) { std::fprintf(stderr, "real raw size mismatch %s\n", name.c_str()); std::exit(2); }
    frames.push_back(std::move(f));
}

int main(int argc, char** argv) {
    const std::string outdir = argc > 1 ? argv[1] : "bin/qoi-next-research/cuda-round3/data";
    const std::string real_dir = argc > 2 ? argv[2] : "bin/qoi-next-research/data/real";
    std::vector<Frame> frames;
    add_photo(frames, 1024, "nv12");
    add_photo(frames, 1024, "i420");
    add_real(frames, real_dir, "win_img28", 3840, 2400, "nv12");
    add_real(frames, real_dir, "win_img28", 3840, 2400, "i420");
    add_real(frames, real_dir, "win_img0", 3840, 2400, "nv12");
    const char* dict_names[3] = {"none", "direct", "fifo"};
    const uint8_t dict_values[3] = {QN_DICT_NONE, QN_DICT_DIRECT, QN_DICT_FIFO};
    std::printf("{\n  \"items\": [\n");
    bool first_item = true;
    for (size_t k = 0; k < frames.size(); ++k) {
        Frame& f = frames[k];
        const std::string base = f.name + "_" + f.layout;
        if (!write_file(outdir + "/" + base + ".raw", f.raw)) { std::fprintf(stderr, "write failed %s.raw\n", base.c_str()); return 2; }
        for (int di = 0; di < 3; ++di) {
            qn_options opt; qn_options_default(&opt);
            opt.dict = dict_values[di]; opt.diff2 = 1;
            qn_desc d = make_desc(f, f.raw.data());
            d.options = opt;
            const size_t bound = qn_encode_bound(&d);
            if (bound == 0) { std::fprintf(stderr, "encode_bound failed\n"); return 2; }
            std::vector<uint8_t> stream(bound, 0xA5u);
            size_t n = 0;
            const int e = qn_encode(&d, stream.data(), stream.size(), &n);
            if (e != QN_OK) { std::fprintf(stderr, "encode failed %s/%s: %s\n", base.c_str(), dict_names[di], qn_error_str(e)); return 2; }
            stream.resize(n);
            std::vector<uint8_t> dec(f.raw.size(), 0xCCu);
            qn_desc dd = make_desc(f, dec.data());
            size_t consumed = 0;
            const int de = qn_decode(stream.data(), stream.size(), &dd, &consumed);
            if (de != QN_OK || consumed != stream.size() || dec != f.raw) {
                std::fprintf(stderr, "prototype round-trip failed for %s/%s: %s\n", base.c_str(), dict_names[di], qn_error_str(de));
                return 2;
            }
            const std::string qnfile = base + "." + dict_names[di] + ".qn";
            if (!write_file(outdir + "/" + qnfile, stream)) { std::fprintf(stderr, "write failed %s\n", qnfile.c_str()); return 2; }
            const uint32_t flags = (uint32_t)stream[16] | ((uint32_t)stream[17] << 8) | ((uint32_t)stream[18] << 16) | ((uint32_t)stream[19] << 24);
            const uint32_t total_tags = (uint32_t)stream[24] | ((uint32_t)stream[25] << 8) | ((uint32_t)stream[26] << 16) | ((uint32_t)stream[27] << 24);
            if (!first_item) std::printf(",\n");
            first_item = false;
            std::printf("    {\"name\": \"%s\", \"layout\": \"%s\", \"width\": %u, \"height\": %u, \"dict\": \"%s\", \"raw_bytes\": %zu, \"stream_file\": \"%s\", \"stream_bytes\": %zu, \"bpp\": %.4f, \"flags\": %u, \"total_tags\": %u, \"proto_roundtrip\": \"ok\"}",
                        f.name.c_str(), f.layout.c_str(), f.w, f.h, dict_names[di], f.raw.size(), qnfile.c_str(), stream.size(), 8.0 * (double)stream.size() / ((double)f.w * f.h), flags, total_tags);
        }
    }
    std::printf("\n  ]\n}\n");
    return 0;
}
