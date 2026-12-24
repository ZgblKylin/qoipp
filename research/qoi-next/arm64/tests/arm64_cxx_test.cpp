/* QOI Next 原型 AArch64 C++14 驱动：验证头文件 extern "C"、C 对象链接与静态 libstdc++。 */
#include "qoi_next_proto.h"
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

static int g_pass = 0;
static int g_fail = 0;

static void check(bool ok, const char *what) {
    if (ok) { ++g_pass; return; }
    ++g_fail;
    std::printf("FAIL [cxx] %s\n", what);
}

static uint8_t sample(uint32_t x, uint32_t y, int c) {
    return static_cast<uint8_t>((x * 3u + y * 5u + static_cast<uint32_t>(c) * 71u + 17u) & 255u);
}

static bool test_rgb24() {
    const uint32_t w = 37u, h = 21u;
    const size_t n = static_cast<size_t>(w) * h * 3u;
    std::vector<uint8_t> src(n), dst(n), bgr(n), dstbgr(n);
    size_t x, y;
    for (y = 0; y < h; ++y) {
        for (x = 0; x < w; ++x) {
            size_t i = (y * w + x) * 3u;
            src[i + 0] = sample(static_cast<uint32_t>(x), static_cast<uint32_t>(y), 0);
            src[i + 1] = sample(static_cast<uint32_t>(x), static_cast<uint32_t>(y), 1);
            src[i + 2] = sample(static_cast<uint32_t>(x), static_cast<uint32_t>(y), 2);
            bgr[i + 0] = src[i + 2];
            bgr[i + 1] = src[i + 1];
            bgr[i + 2] = src[i + 0];
        }
    }
    qn_options opt;
    qn_options_default(&opt);
    qn_desc ed{};
    ed.width = w; ed.height = h; ed.format = QN_FMT_RGB24; ed.options = opt;
    ed.planes[0].data = src.data();
    ed.planes[0].stride = static_cast<size_t>(w) * 3u;
    ed.planes[0].capacity = src.size();
    size_t bound = qn_encode_bound(&ed);
    check(bound > 0u, "qn_encode_bound RGB24 > 0");
    std::vector<uint8_t> stream(bound ? bound : 1u);
    size_t len = 0;
    int err = qn_encode(&ed, stream.data(), stream.size(), &len);
    check(err == QN_OK, "qn_encode RGB24 returns QN_OK");
    check(len > 0u && len <= bound, "RGB24 compressed size within bound");
    if (err != QN_OK) return false;
    qn_info info{};
    err = qn_decode_info(stream.data(), len, &info);
    check(err == QN_OK, "qn_decode_info RGB24 returns QN_OK");
    check(info.width == w && info.height == h && info.model == QN_MODEL_RGB && info.alpha == 0,
          "decode_info RGB24 fields");
    qn_desc dd{};
    dd.format = QN_FMT_RGB24;
    dd.planes[0].data = dst.data();
    dd.planes[0].stride = static_cast<size_t>(w) * 3u;
    dd.planes[0].capacity = dst.size();
    size_t consumed = 0;
    err = qn_decode(stream.data(), len, &dd, &consumed);
    check(err == QN_OK && consumed == len, "qn_decode RGB24 succeeds and consumes all");
    check(dd.width == w && dd.height == h, "qn_decode fills width/height");
    check(std::memcmp(dst.data(), src.data(), n) == 0, "RGB24 whole-image roundtrip memcmp");
    qn_desc bd{};
    bd.format = QN_FMT_BGR24;
    bd.planes[0].data = dstbgr.data();
    bd.planes[0].stride = static_cast<size_t>(w) * 3u;
    bd.planes[0].capacity = dstbgr.size();
    err = qn_decode(stream.data(), len, &bd, &consumed);
    check(err == QN_OK && std::memcmp(dstbgr.data(), bgr.data(), n) == 0,
          "RGB24 stream -> BGR24 layout whole-image memcmp");
    std::printf("cxx/rgb24 %ux%u compressed=%lu bound=%lu\n", static_cast<unsigned>(w), static_cast<unsigned>(h),
                static_cast<unsigned long>(len), static_cast<unsigned long>(bound));
    return g_fail == 0;
}

static bool test_i420() {
    const uint32_t w = 35u, h = 23u;
    const uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    const size_t yn = static_cast<size_t>(w) * h;
    const size_t cn = static_cast<size_t>(cw) * ch;
    std::vector<uint8_t> y(yn), u(cn), v(cn), oy(yn), ou(cn), ov(cn), nv(yn + 2u * cn);
    size_t x, i;
    for (i = 0; i < yn; ++i) y[i] = static_cast<uint8_t>((i * 37u + 11u) & 255u);
    for (i = 0; i < cn; ++i) {
        u[i] = static_cast<uint8_t>((i * 17u + 31u) & 255u);
        v[i] = static_cast<uint8_t>((i * 29u + 101u) & 255u);
    }
    qn_options opt;
    qn_options_default(&opt);
    qn_desc ed{};
    ed.width = w; ed.height = h; ed.format = QN_FMT_I420; ed.options = opt;
    ed.planes[0].data = y.data(); ed.planes[0].stride = w; ed.planes[0].capacity = y.size();
    ed.planes[1].data = u.data(); ed.planes[1].stride = cw; ed.planes[1].capacity = u.size();
    ed.planes[2].data = v.data(); ed.planes[2].stride = cw; ed.planes[2].capacity = v.size();
    size_t bound = qn_encode_bound(&ed);
    std::vector<uint8_t> stream(bound ? bound : 1u);
    size_t len = 0;
    int err = qn_encode(&ed, stream.data(), stream.size(), &len);
    check(err == QN_OK && len > 0u && len <= bound, "I420 encode within bound");
    if (err != QN_OK) return false;
    qn_desc dd{};
    dd.format = QN_FMT_I420;
    dd.planes[0].data = oy.data(); dd.planes[0].stride = w; dd.planes[0].capacity = oy.size();
    dd.planes[1].data = ou.data(); dd.planes[1].stride = cw; dd.planes[1].capacity = ou.size();
    dd.planes[2].data = ov.data(); dd.planes[2].stride = cw; dd.planes[2].capacity = ov.size();
    size_t consumed = 0;
    err = qn_decode(stream.data(), len, &dd, &consumed);
    check(err == QN_OK && consumed == len, "I420 decode succeeds and consumes all");
    check(oy == y && ou == u && ov == v, "I420 35x23 odd-size whole-plane roundtrip memcmp");
    qn_desc nd{};
    nd.format = QN_FMT_NV12;
    nd.planes[0].data = nv.data(); nd.planes[0].stride = w; nd.planes[0].capacity = yn;
    nd.planes[1].data = nv.data() + yn; nd.planes[1].stride = static_cast<size_t>(cw) * 2u;
    nd.planes[1].capacity = 2u * cn;
    err = qn_decode(stream.data(), len, &nd, &consumed);
    check(err == QN_OK && consumed == len, "I420 stream -> NV12 decode succeeds");
    if (err == QN_OK) {
        bool uv_ok = true;
        for (size_t row = 0; row < ch; ++row) {
            for (x = 0; x < cw; ++x) {
                size_t uv = yn + row * static_cast<size_t>(cw) * 2u + x * 2u;
                if (nv[uv] != u[row * cw + x] || nv[uv + 1u] != v[row * cw + x]) uv_ok = false;
            }
        }
        check(uv_ok && std::memcmp(nv.data(), y.data(), yn) == 0,
              "I420 stream -> NV12 Y and interleaved UV whole-image memcmp");
    }
    std::printf("cxx/i420 %ux%u compressed=%lu bound=%lu\n", static_cast<unsigned>(w), static_cast<unsigned>(h),
                static_cast<unsigned long>(len), static_cast<unsigned long>(bound));
    return g_fail == 0;
}

int main() {
    unsigned accepted = 0;
    for (unsigned f = 0; f < 256u; ++f) if (qn_format_check(f) == QN_OK) ++accepted;
    check(accepted == 94u, "qn_format_check accepts exactly 94 formats from C++");
    check(std::strcmp(qn_error_str(QN_ERR_CORRUPT), "unknown") != 0, "qn_error_str callable from C++");
    test_rgb24();
    test_i420();
    std::printf("CXX-SUMMARY pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
