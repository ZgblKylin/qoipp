// 逐流拆解上游 QOI/QOY 参考编码器的实际输出字节与机制贡献。
// 输入仅匿名 raw，输出仅计数；不生成新格式码流。
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#define QOI_IMPLEMENTATION
#include "third_party/qoi.h"
#define QOY_IMPLEMENTATION
#define QOY_NO_STDIO
#include "third_party/qoy.h"

static bool read_raw(const char* path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end);
    std::streamoff n = f.tellg();
    if (n < 0) return false;
    f.seekg(0, std::ios::beg);
    out.resize((size_t)n);
    if (n > 0) f.read((char*)out.data(), n);
    return bool(f) || f.eof();
}

static int analyze_qoi(const std::vector<uint8_t>& raw, unsigned w, unsigned h) {
    const uint64_t pixels = (uint64_t)w * h;
    if (raw.size() != pixels * 3u) { std::fprintf(stderr, "rgb24 raw size mismatch\n"); return 2; }
    qoi_desc d; std::memset(&d, 0, sizeof(d));
    d.width = w; d.height = h; d.channels = 3; d.colorspace = 0;
    int len = 0;
    uint8_t* stream = (uint8_t*)qoi_encode(raw.data(), &d, &len);
    if (!stream || len < 22) { std::fprintf(stderr, "qoi_encode failed\n"); return 3; }
    const int chunks_end = len - 8;
    uint64_t index_chunks=0, index_bytes=0, diff_chunks=0, diff_bytes=0;
    uint64_t luma_chunks=0, luma_bytes=0, run_chunks=0, run_bytes=0, run_pixels=0;
    uint64_t run_max=0, run_single=0;
    uint64_t rgb_chunks=0, rgb_bytes=0, rgba_chunks=0, rgba_bytes=0;
    uint64_t index_mask=0;
    int p = 14;
    while (p < chunks_end) {
        const uint8_t b = stream[p];
        if (b == QOI_OP_RGB) { rgb_chunks++; rgb_bytes += 4; p += 4; }
        else if (b == QOI_OP_RGBA) { rgba_chunks++; rgba_bytes += 5; p += 5; }
        else if ((b & QOI_MASK_2) == QOI_OP_INDEX) { index_chunks++; index_bytes++; index_mask |= (uint64_t(1) << (b & 63)); p++; }
        else if ((b & QOI_MASK_2) == QOI_OP_DIFF) { diff_chunks++; diff_bytes++; p++; }
        else if ((b & QOI_MASK_2) == QOI_OP_LUMA) { luma_chunks++; luma_bytes += 2; p += 2; }
        else if ((b & QOI_MASK_2) == QOI_OP_RUN) {
            const uint64_t n = (uint64_t)(b & 63) + 1;
            run_chunks++; run_bytes++; run_pixels += n;
            if (n > run_max) run_max = n;
            if (n == 1) run_single++;
            p++;
        } else { std::fprintf(stderr, "unexpected qoi tag 0x%02x at %d\n", b, p); std::free(stream); return 4; }
        if (p > chunks_end) { std::fprintf(stderr, "qoi chunk overrun\n"); std::free(stream); return 5; }
    }
    const uint64_t covered = index_chunks + diff_chunks + luma_chunks + run_pixels + rgb_chunks + rgba_chunks;
    static const uint8_t pad[8] = {0,0,0,0,0,0,0,1};
    const bool pad_ok = p == chunks_end && std::memcmp(stream + chunks_end, pad, 8) == 0;
    if (!pad_ok || covered != pixels) { std::fprintf(stderr, "qoi verification failed p=%d end=%d covered=%llu px=%llu\n", p, chunks_end, (unsigned long long)covered, (unsigned long long)pixels); std::free(stream); return 6; }
    const uint64_t chunk_bytes = (uint64_t)len - 22;
    const uint64_t saved = pixels * 4 - chunk_bytes;
    const uint64_t run_saved = run_pixels * 4 - run_bytes;
    const uint64_t index_saved = index_chunks * 4 - index_bytes;
    const uint64_t diff_saved = diff_chunks * 4 - diff_bytes;
    const uint64_t luma_saved = luma_chunks * 4 - luma_bytes;
    const uint64_t rgb_saved = rgb_chunks * 4 - rgb_bytes;
    const uint64_t rgba_saved = rgba_chunks * 4 - rgba_bytes;
    if (run_saved + index_saved + diff_saved + luma_saved + rgb_saved + rgba_saved != saved) { std::fprintf(stderr, "qoi savings identity failed\n"); std::free(stream); return 7; }
    unsigned unique_slots = 0; for (int i=0;i<64;i++) if (index_mask & (uint64_t(1)<<i)) unique_slots++;
    std::printf("{\"codec\":\"qoi\",\"raw_bytes\":%zu,\"width\":%u,\"height\":%u,\"pixels\":%llu,", raw.size(), w, h, (unsigned long long)pixels);
    std::printf("\"stream_bytes\":%d,\"header_bytes\":14,\"padding_bytes\":8,\"chunks\":%llu,", len, (unsigned long long)(index_chunks+diff_chunks+luma_chunks+run_chunks+rgb_chunks+rgba_chunks));
    std::printf("\"index_chunks\":%llu,\"index_bytes\":%llu,\"index_pixels\":%llu,\"index_unique_slots\":%u,", (unsigned long long)index_chunks, (unsigned long long)index_bytes, (unsigned long long)index_chunks, unique_slots);
    std::printf("\"diff_chunks\":%llu,\"diff_bytes\":%llu,\"diff_pixels\":%llu,", (unsigned long long)diff_chunks, (unsigned long long)diff_bytes, (unsigned long long)diff_chunks);
    std::printf("\"luma_chunks\":%llu,\"luma_bytes\":%llu,\"luma_pixels\":%llu,", (unsigned long long)luma_chunks, (unsigned long long)luma_bytes, (unsigned long long)luma_chunks);
    std::printf("\"run_chunks\":%llu,\"run_bytes\":%llu,\"run_pixels\":%llu,\"run_max\":%llu,\"run_single_chunks\":%llu,", (unsigned long long)run_chunks, (unsigned long long)run_bytes, (unsigned long long)run_pixels, (unsigned long long)run_max, (unsigned long long)run_single);
    std::printf("\"rgb_chunks\":%llu,\"rgb_bytes\":%llu,\"rgb_pixels\":%llu,\"rgba_chunks\":%llu,\"rgba_bytes\":%llu,\"rgba_pixels\":%llu,", (unsigned long long)rgb_chunks, (unsigned long long)rgb_bytes, (unsigned long long)rgb_chunks, (unsigned long long)rgba_chunks, (unsigned long long)rgba_bytes, (unsigned long long)rgba_chunks);
    std::printf("\"chunk_bytes\":%llu,\"saved_vs_raw4_bytes\":%llu,\"run_saved_bytes\":%llu,\"index_saved_bytes\":%llu,\"diff_saved_bytes\":%llu,\"luma_saved_bytes\":%llu,\"rgb_saved_bytes\":%llu,\"rgba_saved_bytes\":%llu}\n", (unsigned long long)chunk_bytes, (unsigned long long)saved, (unsigned long long)run_saved, (unsigned long long)index_saved, (unsigned long long)diff_saved, (unsigned long long)luma_saved, (unsigned long long)rgb_saved, (unsigned long long)rgba_saved);
    std::free(stream);
    return 0;
}

static int analyze_qoy(const std::vector<uint8_t>& raw, unsigned w, unsigned h) {
    const unsigned cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    const uint64_t pixels = (uint64_t)w * h;
    if (raw.size() != pixels + 2ull * cw * ch) { std::fprintf(stderr, "i420 raw size mismatch\n"); return 2; }
    const uint64_t nblocks = (uint64_t)cw * ch;
    std::vector<uint8_t> blocks((size_t)nblocks * 6u);
    const uint8_t* yp = raw.data();
    const uint8_t* up = raw.data() + pixels;
    const uint8_t* vp = up + (uint64_t)cw * ch;
    for (unsigned by = 0; by < ch; by++) {
        for (unsigned bx = 0; bx < cw; bx++) {
            const size_t x0 = 2u * bx;
            const size_t x1 = (x0 + 1u < w) ? x0 + 1u : w - 1u;
            const size_t yt = 2u * by;
            const size_t yb = (yt + 1u < h) ? yt + 1u : h - 1u;
            uint8_t* p = blocks.data() + ((size_t)by * cw + bx) * 6u;
            p[0] = yp[yt * w + x0]; p[1] = yp[yb * w + x0];
            p[2] = yp[yt * w + x1]; p[3] = yp[yb * w + x1];
            const size_t ci = (size_t)by * cw + bx;
            p[4] = up[ci]; p[5] = vp[ci];
        }
    }
    qoy_desc d; std::memset(&d, 0, sizeof(d));
    d.width = w; d.height = h; d.channels = 3; d.colorspace = 0;
    int len = 0;
    uint8_t* stream = (uint8_t*)qoy_encode(blocks.data(), &d, &len, 3, QOY_FORMAT_YCBCR420A);
    if (!stream || len < 22) { std::fprintf(stderr, "qoy_encode failed\n"); return 3; }
    const int chunks_end = len - 8;
    uint64_t run1_chunks=0, run1_bytes=0, run1_blocks=0;
    uint64_t runxs_chunks=0, runxs_bytes=0, runxs_blocks=0;
    uint64_t runxl_chunks=0, runxl_bytes=0, runxl_blocks=0;
    uint64_t c321=0,b321=0,c433=0,b433=0,c554=0,b554=0,c666=0,b666=0,c865=0,b865=0,c888=0,b888=0;
    uint64_t bits_y=0,bits_cb=0,bits_cr=0,diff_tag_bits=0;
    uint64_t covered=0, max_run=0;
    int p = 14;
    while (p < chunks_end) {
        const uint8_t b = stream[p];
        if ((b & QOY_OP_321_MASK) == QOY_OP_321) {
            if (p + 2 > chunks_end) goto bad;
            c321++; b321+=2; covered++; bits_y += 12; bits_cb += 2; bits_cr += 1; diff_tag_bits += 1; p += 2;
        } else if ((b & QOY_OP_433_MASK) == QOY_OP_433) {
            if (p + 3 > chunks_end) goto bad;
            c433++; b433+=3; covered++; bits_y += 16; bits_cb += 3; bits_cr += 3; diff_tag_bits += 2; p += 3;
        } else if ((b & QOY_OP_554_MASK) == QOY_OP_554) {
            if (p + 4 > chunks_end) goto bad;
            c554++; b554+=4; covered++; bits_y += 20; bits_cb += 5; bits_cr += 4; diff_tag_bits += 3; p += 4;
        } else if ((b & QOY_OP_666_MASK) == QOY_OP_666) {
            if (p + 5 > chunks_end) goto bad;
            c666++; b666+=5; covered++; bits_y += 24; bits_cb += 6; bits_cr += 6; diff_tag_bits += 4; p += 5;
        } else if ((b & QOY_OP_865_MASK) == QOY_OP_865) {
            if (p + 6 > chunks_end) goto bad;
            c865++; b865+=6; covered++; bits_y += 32; bits_cb += 6; bits_cr += 5; diff_tag_bits += 5; p += 6;
        } else if (b == QOY_OP_888) {
            if (p + 7 > chunks_end) goto bad;
            c888++; b888+=7; covered++; bits_y += 32; bits_cb += 8; bits_cr += 8; diff_tag_bits += 8; p += 7;
        } else if (b == QOY_OP_RUN_1) {
            run1_chunks++; run1_bytes++; run1_blocks++; covered++; if (max_run < 1) max_run = 1; p++;
        } else if (b == QOY_OP_RUN_X) {
            if (p + 2 > chunks_end) goto bad;
            const uint8_t b2 = stream[p+1];
            uint64_t n; int bytes;
            if (b2 < 128) { n = (uint64_t)b2 + 2; bytes = 2; runxs_chunks++; runxs_bytes += 2; runxs_blocks += n; }
            else { if (p + 3 > chunks_end) goto bad; n = ((uint64_t)(b2 & 127) << 8 | stream[p+2]) + 130; bytes = 3; runxl_chunks++; runxl_bytes += 3; runxl_blocks += n; }
            covered += n; if (n > max_run) max_run = n; p += bytes;
        } else { std::fprintf(stderr, "unexpected qoy tag 0x%02x at %d (channels=3)\n", b, p); std::free(stream); return 4; }
    }
    bad:;
    bool pad_ok = p == chunks_end;
    for (int i=0; pad_ok && i<8; i++) pad_ok = stream[chunks_end+i] == 0xff;
    if (!pad_ok || covered != nblocks) { std::fprintf(stderr, "qoy verification failed p=%d end=%d covered=%llu blocks=%llu\n", p, chunks_end, (unsigned long long)covered, (unsigned long long)nblocks); std::free(stream); return 6; }
    const uint64_t chunk_bytes = (uint64_t)len - 22;
    const uint64_t run_chunks = run1_chunks + runxs_chunks + runxl_chunks;
    const uint64_t run_bytes = run1_bytes + runxs_bytes + runxl_bytes;
    const uint64_t run_blocks = run1_blocks + runxs_blocks + runxl_blocks;
    const uint64_t pred_chunks = c321+c433+c554+c666+c865+c888;
    const uint64_t pred_bytes = b321+b433+b554+b666+b865+b888;
    const uint64_t narrow_chunks = c321+c433+c554+c666;
    const uint64_t narrow_bytes = b321+b433+b554+b666;
    const uint64_t saved = nblocks * 7 - chunk_bytes;
    const uint64_t run_saved = run_blocks * 7 - run_bytes;
    const uint64_t narrow_saved = narrow_chunks * 7 - narrow_bytes;
    const uint64_t wide_saved = c865 * 7 - b865;
    const uint64_t raw_saved = c888 * 7 - b888;
    if (run_saved + narrow_saved + wide_saved + raw_saved != saved) { std::fprintf(stderr, "qoy savings identity failed\n"); std::free(stream); return 7; }
    std::printf("{\"codec\":\"qoy\",\"raw_bytes\":%zu,\"width\":%u,\"height\":%u,\"pixels\":%llu,", raw.size(), w, h, (unsigned long long)pixels);
    std::printf("\"stream_bytes\":%d,\"header_bytes\":14,\"padding_bytes\":8,\"chunks\":%llu,\"blocks_total\":%llu,\"blocks_padded\":%llu,", len, (unsigned long long)(run_chunks+pred_chunks), (unsigned long long)nblocks, (unsigned long long)((uint64_t)(w+1)/2*2*((uint64_t)(h+1)/2*2)/4));
    std::printf("\"run1_chunks\":%llu,\"run1_bytes\":%llu,\"run1_blocks\":%llu,", (unsigned long long)run1_chunks, (unsigned long long)run1_bytes, (unsigned long long)run1_blocks);
    std::printf("\"runxs_chunks\":%llu,\"runxs_bytes\":%llu,\"runxs_blocks\":%llu,", (unsigned long long)runxs_chunks, (unsigned long long)runxs_bytes, (unsigned long long)runxs_blocks);
    std::printf("\"runxl_chunks\":%llu,\"runxl_bytes\":%llu,\"runxl_blocks\":%llu,", (unsigned long long)runxl_chunks, (unsigned long long)runxl_bytes, (unsigned long long)runxl_blocks);
    std::printf("\"run_chunks\":%llu,\"run_bytes\":%llu,\"run_blocks\":%llu,\"run_max_blocks\":%llu,", (unsigned long long)run_chunks, (unsigned long long)run_bytes, (unsigned long long)run_blocks, (unsigned long long)max_run);
    std::printf("\"pred_chunks\":%llu,\"pred_bytes\":%llu,", (unsigned long long)pred_chunks, (unsigned long long)pred_bytes);
    std::printf("\"c321_chunks\":%llu,\"c321_bytes\":%llu,\"c433_chunks\":%llu,\"c433_bytes\":%llu,\"c554_chunks\":%llu,\"c554_bytes\":%llu,\"c666_chunks\":%llu,\"c666_bytes\":%llu,\"c865_chunks\":%llu,\"c865_bytes\":%llu,\"c888_chunks\":%llu,\"c888_bytes\":%llu,", (unsigned long long)c321,(unsigned long long)b321,(unsigned long long)c433,(unsigned long long)b433,(unsigned long long)c554,(unsigned long long)b554,(unsigned long long)c666,(unsigned long long)b666,(unsigned long long)c865,(unsigned long long)b865,(unsigned long long)c888,(unsigned long long)b888);
    std::printf("\"narrow_chunks\":%llu,\"narrow_bytes\":%llu,\"wide_chunks\":%llu,\"wide_bytes\":%llu,\"raw_chunks\":%llu,\"raw_bytes\":%llu,", (unsigned long long)narrow_chunks,(unsigned long long)narrow_bytes,(unsigned long long)c865,(unsigned long long)b865,(unsigned long long)c888,(unsigned long long)b888);
    std::printf("\"payload_bits_y\":%llu,\"payload_bits_cb\":%llu,\"payload_bits_cr\":%llu,\"pred_tag_bits\":%llu,", (unsigned long long)bits_y,(unsigned long long)bits_cb,(unsigned long long)bits_cr,(unsigned long long)diff_tag_bits);
    std::printf("\"chunk_bytes\":%llu,\"saved_vs_all888_bytes\":%llu,\"run_saved_bytes\":%llu,\"narrow_saved_bytes\":%llu,\"wide_saved_bytes\":%llu,\"raw_saved_bytes\":%llu}\n", (unsigned long long)chunk_bytes,(unsigned long long)saved,(unsigned long long)run_saved,(unsigned long long)narrow_saved,(unsigned long long)wide_saved,(unsigned long long)raw_saved);
    std::free(stream);
    return 0;
}

int main(int argc, char** argv) {
    if (argc != 5) { std::fprintf(stderr, "usage: upstream_stats qoi|qoy raw width height\n"); return 1; }
    std::string mode = argv[1];
    unsigned w = (unsigned)std::strtoul(argv[3], nullptr, 10);
    unsigned h = (unsigned)std::strtoul(argv[4], nullptr, 10);
    std::vector<uint8_t> raw;
    if (!read_raw(argv[2], raw)) { std::fprintf(stderr, "cannot read raw\n"); return 1; }
    if (mode == "qoi") return analyze_qoi(raw, w, h);
    if (mode == "qoy") return analyze_qoy(raw, w, h);
    std::fprintf(stderr, "unknown mode\n"); return 1;
}
