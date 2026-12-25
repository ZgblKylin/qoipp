// QOI Next E10 tag-separation test suite: round trips, scalar/SIMD crossing,
// byte relations, slices, tails, truncation, capacity, corruption and locator.
#include "qn_tagsep.hpp"
#include "qn_fast_encode.hpp"
#include "qoypp_bench_image.hpp"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

unsigned long long g_checks = 0, g_failures = 0;

void check(bool cond, const std::string& what) {
    g_checks++;
    if (!cond) {
        g_failures++;
        if (g_failures <= 80) std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

uint32_t g_rng = 0x1234567u;
uint32_t rnd() { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return g_rng; }

std::string tagf(const char* a, uint32_t W, uint32_t H, int layout, int kind, const std::string& extra) {
    char buf[256];
    std::snprintf(buf, sizeof buf, "%s W=%u H=%u layout=%d kind=%d %s", a, W, H, layout, kind, extra.c_str());
    return std::string(buf);
}

std::vector<uint8_t> synth_raw(uint32_t W, uint32_t H, int layout, int kind) {
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    std::vector<uint8_t> raw((size_t)W * H + 2u * (size_t)cw * ch);
    uint8_t* yp = raw.data();
    uint8_t* up = yp + (size_t)W * H;
    uint8_t* vp = up + (size_t)cw * ch;
    g_rng = 0x9E3779B9u ^ (W * 65537u) ^ (H * 4099u) ^ ((uint32_t)kind * 131u) ^ ((uint32_t)layout * 97u);
    for (uint32_t y = 0; y < H; ++y) for (uint32_t x = 0; x < W; ++x) {
        uint8_t v;
        if (kind == 0) v = (uint8_t)rnd();
        else if (kind == 1) v = 128u;
        else if (kind == 2) v = (uint8_t)((x * 3u + y * 5u + ((x * y) >> 3)) & 255u);
        else v = (uint8_t)(((x < W / 2u) ? (x * 3u + y * 5u) : (int)rnd()) & 255u);
        yp[(size_t)y * W + x] = v;
    }
    for (uint32_t y = 0; y < ch; ++y) for (uint32_t x = 0; x < cw; ++x) {
        uint8_t u, v;
        if (kind == 0) { u = (uint8_t)rnd(); v = (uint8_t)rnd(); }
        else if (kind == 1) { u = 91u; v = 200u; }
        else if (kind == 2) { u = (uint8_t)(70u + 2u * x + y); v = (uint8_t)(180u + x - 2u * y); }
        else { u = (uint8_t)(((x ^ y) * 7u) & 255u); v = (uint8_t)rnd(); }
        up[(size_t)y * cw + x] = u; vp[(size_t)y * cw + x] = v;
    }
    std::vector<uint8_t> out;
    if (layout == qnts::LAYOUT_I420) {
        out.resize((size_t)W * H + 2u * (size_t)cw * ch);
        std::memcpy(out.data(), yp, (size_t)W * H);
        std::memcpy(out.data() + (size_t)W * H, up, (size_t)cw * ch);
        std::memcpy(out.data() + (size_t)W * H + (size_t)cw * ch, vp, (size_t)cw * ch);
    } else {
        out.resize((size_t)W * H + 2u * (size_t)cw * ch);
        std::memcpy(out.data(), yp, (size_t)W * H);
        uint8_t* uv = out.data() + (size_t)W * H;
        for (size_t i = 0; i < (size_t)cw * ch; ++i) { uv[2 * i] = up[i]; uv[2 * i + 1] = vp[i]; }
    }
    return out;
}

std::vector<uint8_t> photo_raw(uint32_t W, uint32_t H, int layout, int kind) {
    const char* ids[2] = {"photo", "ui"};
    const std::vector<qoypp_bench::image_spec> specs = qoypp_bench::image_specs();
    const qoypp_bench::image_spec* sp = nullptr;
    for (size_t i = 0; i < specs.size(); ++i) if (specs[i].id == ids[kind]) sp = &specs[i];
    if (!sp) return synth_raw(W, H, layout, 0);
    const qoypp_bench::planar_image p = qoypp_bench::generate_planar(*sp, W, H);
    const qoypp_bench::layout_kind lk = layout == qnts::LAYOUT_I420 ? qoypp_bench::layout_kind::yuv420p : qoypp_bench::layout_kind::nv12;
    const qoypp_bench::layout_image li = qoypp_bench::make_layout_image(p, lk);
    std::vector<uint8_t> out;
    out.insert(out.end(), li.y.begin(), li.y.end());
    if (layout == qnts::LAYOUT_I420) { out.insert(out.end(), li.u.begin(), li.u.end()); out.insert(out.end(), li.v.begin(), li.v.end()); }
    else out.insert(out.end(), li.uv.begin(), li.uv.end());
    return out;
}

struct EncOut { qnts::Options opt; std::vector<uint8_t> s; size_t sz = 0; qnts::EncStats st; };

EncOut encode_case(const std::vector<uint8_t>& raw, uint32_t W, uint32_t H, const qnts::Options& o, const std::string& tag) {
    EncOut r; r.opt = o;
    const size_t bound = qnts::encode_bound(W, H, o);
    check(bound > 0, tag + " bound>0");
    if (bound == 0) return r;
    r.s.assign(bound + 16u, 0xA5u);
    const int e = qnts::encode(raw.data(), W, H, o, r.s.data(), bound, &r.sz, &r.st);
    check(e == qnts::DEC_OK, tag + " encode ok got " + qnts::error_name(e));
    check(r.sz <= bound, tag + " actual<=bound");
    check(r.st.append_only == 1, tag + " append_only");
    check(qnts::encode_bound(W, H, o) == bound, tag + " bound deterministic");
    r.s.resize(r.sz);
    return r;
}

bool decode_equals(const std::vector<uint8_t>& s, const std::vector<uint8_t>& raw, uint32_t W, uint32_t H,
                   int layout, int unpack, int algo, std::string* why, const std::string& tag) {
    std::vector<uint8_t> out(raw.size(), 0xCCu);
    qnts::DecStats ds;
    const int e = qnts::decode(s.data(), s.size(), out.data(), out.size(), W, H, layout, unpack, algo, &ds);
    if (e != qnts::DEC_OK) { if (why) *why = "err=" + std::string(qnts::error_name(e)); return false; }
    if (out != raw) { if (why) *why = "output mismatch"; return false; }
    return true;
}

int decode_code(const std::vector<uint8_t>& s, uint32_t W, uint32_t H, int layout, int unpack, int algo) {
    std::vector<uint8_t> out((size_t)W * H + 2u * (size_t)((W + 1u) / 2u) * ((H + 1u) / 2u), 0);
    return qnts::decode(s.data(), s.size(), out.data(), out.size(), W, H, layout, unpack, algo);
}

// Copies the rows covered by a slice range from a full-frame layout buffer into 'dst'.
void copy_slice_rows(const std::vector<uint8_t>& raw, uint32_t W, uint32_t H, int layout,
                     uint32_t rs, uint32_t re, std::vector<uint8_t>& dst) {
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const size_t ys = (size_t)W * H, cs = (size_t)cw * ch;
    std::memcpy(dst.data() + (size_t)rs * W, raw.data() + (size_t)rs * W, (size_t)(re - rs) * W);
    const uint32_t gy0 = rs / 2u, gy1 = (re + 1u) / 2u;
    if (layout == qnts::LAYOUT_I420) {
        for (int c = 0; c < 2; ++c) {
            const size_t off = ys + (size_t)c * cs + (size_t)gy0 * cw;
            std::memcpy(dst.data() + off, raw.data() + off, (size_t)(gy1 - gy0) * cw);
        }
    } else {
        const size_t off = ys + (size_t)gy0 * cw * 2u;
        std::memcpy(dst.data() + off, raw.data() + off, (size_t)(gy1 - gy0) * cw * 2u);
    }
}

void test_slice_decode(const std::vector<uint8_t>& s, const std::vector<uint8_t>& raw, uint32_t W, uint32_t H,
                       int layout, const qnts::Header& h, const std::string& tag, bool with_scalar) {
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const size_t need = (size_t)W * H + 2u * (size_t)cw * ch;
    for (int i = 0; i < h.slices; ++i) {
        const uint32_t rs = h.slice_rows == 0 ? 0u : (uint32_t)i * (uint32_t)h.slice_rows;
        uint32_t re = rs + (uint32_t)(h.slice_rows == 0 ? H : h.slice_rows); if (re > H) re = H;
        std::vector<uint8_t> expect(need, 0xAAu), got(need, 0xAAu);
        copy_slice_rows(raw, W, H, layout, rs, re, expect);
        qnts::DecStats ds;
        const int e = qnts::decode_slice(s.data(), s.size(), (uint32_t)i, got.data(), got.size(), W, H, layout,
                                         qnts::UNPACK_SIMD, qnts::ALGO_NORMAL, &ds);
        char b[96]; std::snprintf(b, sizeof b, " slice=%d", i);
        check(e == qnts::DEC_OK, tag + b + " decode_slice simd ok got " + qnts::error_name(e));
        check(got == expect, tag + b + " decode_slice simd rows");
        if (with_scalar) {
            std::vector<uint8_t> got2(need, 0xAAu);
            const int e2 = qnts::decode_slice(s.data(), s.size(), (uint32_t)i, got2.data(), got2.size(), W, H, layout,
                                             qnts::UNPACK_SCALAR, qnts::ALGO_NORMAL);
            check(e2 == qnts::DEC_OK && got2 == expect, tag + b + " decode_slice scalar rows");
        }
    }
}

void test_one_case(const std::vector<uint8_t>& raw, uint32_t W, uint32_t H, int layout, int kind, bool big) {
    const size_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const size_t need = (size_t)W * H + 2u * (size_t)cw * ch;
    const bool full = (W % 32u == 0u) && ((H & 1u) == 0u);
    {
        qnts::Options o; o.layout = layout; o.mode = qnts::MODE_CONTINUOUS;
        const EncOut a = encode_case(raw, W, H, o, tagf("A", W, H, layout, kind, ""));
        const int slice_rows_list[4] = {0, 8, 16, 32};
        std::vector<uint8_t> ref(qnts::encode_bound(W, H, o) + 256u, 0);
        size_t rsz = 0;
        const int re = layout == qnts::LAYOUT_NV12
            ? qnfast::encode_nv12(raw.data(), W, H, ref.data(), ref.size(), &rsz, qnfast::DICT_NONE)
            : qnfast::encode_i420(raw.data(), W, H, ref.data(), ref.size(), &rsz, qnfast::DICT_NONE);
        check(re == qnts::DEC_OK && rsz == a.sz, tagf("A", W, H, layout, kind, " qnfast size"));
        check(rsz == a.sz && std::memcmp(ref.data() + 32, a.s.data() + 32, a.sz - 32) == 0,
              tagf("A", W, H, layout, kind, " payload equals qnfast none"));
        check(qnts::rd32(ref.data() + 24) == qnts::rd32(a.s.data() + 24), tagf("A", W, H, layout, kind, " tag count"));
        const EncOut a_single = a;
        for (int si = 0; si < 4; ++si) {
            const int sr = slice_rows_list[si];
            const uint32_t slices = sr == 0 ? 1u : (H + (uint32_t)sr - 1u) / (uint32_t)sr;
            qnts::Options oa; oa.layout = layout; oa.mode = qnts::MODE_CONTINUOUS; oa.slice_rows = sr;
            const EncOut A = si == 0 ? a : encode_case(raw, W, H, oa, tagf("A", W, H, layout, kind, std::to_string(sr)));
            if (si != 0) {
                const size_t trailer = 4u + 8u * slices;
                check(A.sz == a_single.sz + trailer, tagf("A", W, H, layout, kind, "slice bytes = payload+trailer"));
                check(std::memcmp(A.s.data() + 32, a_single.s.data() + 32, a_single.sz - 32) == 0,
                      tagf("A", W, H, layout, kind, "slice payload unchanged for LEFT"));
                std::vector<uint8_t> refs(qnts::encode_bound(W, H, oa) + 256u, 0);
                size_t rszs = 0;
                const int res = layout == qnts::LAYOUT_NV12
                    ? qnfast::encode_nv12(raw.data(), W, H, refs.data(), refs.size(), &rszs, qnfast::DICT_NONE)
                    : qnfast::encode_i420(raw.data(), W, H, refs.data(), refs.size(), &rszs, qnfast::DICT_NONE);
                check(res == qnts::DEC_OK && std::memcmp(refs.data() + 32, A.s.data() + 32, rszs - 32) == 0,
                      tagf("A", W, H, layout, kind, "slice payload equals qnfast"));
            }
            qnts::Header h;
            check(qnts::parse_header(A.s.data(), A.sz, W, H, &h) == qnts::DEC_OK, tagf("A", W, H, layout, kind, "header"));
            check(A.st.total_tags == qnts::count_geo(W, H, sr).full,
                  tagf("A", W, H, layout, kind, "total tags"));
            std::string why;
            check(decode_equals(A.s, raw, W, H, layout, qnts::UNPACK_SIMD, qnts::ALGO_NORMAL, &why, ""), 
                  tagf("A", W, H, layout, kind, std::to_string(sr) + " simd " + why));
            check(decode_equals(A.s, raw, W, H, layout, qnts::UNPACK_SCALAR, qnts::ALGO_NORMAL, &why, ""),
                  tagf("A", W, H, layout, kind, std::to_string(sr) + " scalar " + why));
            check(decode_code(A.s, W, H, layout, qnts::UNPACK_SIMD, qnts::ALGO_PREFIX) != qnts::DEC_OK,
                  tagf("A", W, H, layout, kind, "prefix rejected"));
            test_slice_decode(A.s, raw, W, H, layout, h, tagf("A", W, H, layout, kind, std::to_string(sr)), false);
        }
    }
    const int slice_rows_list[4] = {0, 8, 16, 32};
    for (int si = 0; si < 4; ++si) {
        const int sr = slice_rows_list[si];
        const uint32_t slices = sr == 0 ? 1u : (H + (uint32_t)sr - 1u) / (uint32_t)sr;
        qnts::Options obase; obase.layout = layout; obase.slice_rows = sr;
        const EncOut A = [&]() {
            qnts::Options oo = obase; oo.mode = qnts::MODE_CONTINUOUS;
            return encode_case(raw, W, H, oo, tagf("A", W, H, layout, kind, std::to_string(sr)));
        }();
        for (int ni = 0; ni < 2; ++ni) {
            const int N = ni == 0 ? 16 : 32;
            qnts::Options ob = obase; ob.mode = qnts::MODE_EXPLICIT; ob.batch_n = N;
            const EncOut B = encode_case(raw, W, H, ob, tagf("B", W, H, layout, kind, std::to_string(N) + " sl=" + std::to_string(sr)));
            qnts::Options oc = obase; oc.mode = qnts::MODE_IMPLICIT; oc.batch_n = N;
            const EncOut C = encode_case(raw, W, H, oc, tagf("C", W, H, layout, kind, std::to_string(N) + " sl=" + std::to_string(sr)));
            const std::string bt = tagf("B", W, H, layout, kind, std::to_string(N) + " sl=" + std::to_string(sr));
            const std::string ct = tagf("C", W, H, layout, kind, std::to_string(N) + " sl=" + std::to_string(sr));
            // Byte relations.
            check(C.sz == A.sz, ct + " implicit byte count equals continuous");
            check(B.sz == A.sz + A.st.tail_blocks + B.st.batches, bt + " explicit = continuous + tail tags + count bytes");
            check(C.st.batches == B.st.batches, ct + " same batch count as explicit");
            check(B.st.count_bytes == B.st.batches && C.st.count_bytes == 0u, bt + " count byte accounting");
            check(A.st.append_only && B.st.append_only && C.st.append_only, ct + " append-only flags");
            check(B.st.total_tags == B.st.positions && C.st.total_tags == B.st.full_blocks, ct + " tag totals");
            check(A.st.tail_blocks == B.st.tail_blocks && C.st.tail_blocks == B.st.tail_blocks, ct + " tail accounting");
            qnts::Header hb, hc;
            check(qnts::parse_header(B.s.data(), B.sz, W, H, &hb) == qnts::DEC_OK, bt + " header");
            check(qnts::parse_header(C.s.data(), C.sz, W, H, &hc) == qnts::DEC_OK, ct + " header");
            check(hb.mode == qnts::MODE_EXPLICIT && hb.batch_n == N && hb.slices == (int)slices && hb.has_trailer == (sr != 0),
                  bt + " parsed fields");
            check(hc.mode == qnts::MODE_IMPLICIT && hc.batch_n == N && hc.total_tags == B.st.full_blocks, ct + " parsed fields");
            // Full-frame decodes, scalar/SIMD crossing and prefix reference.
            std::string why;
            check(decode_equals(B.s, raw, W, H, layout, qnts::UNPACK_SIMD, qnts::ALGO_NORMAL, &why, ""), bt + " simd " + why);
            check(decode_equals(B.s, raw, W, H, layout, qnts::UNPACK_SCALAR, qnts::ALGO_NORMAL, &why, ""), bt + " scalar " + why);
            check(decode_equals(C.s, raw, W, H, layout, qnts::UNPACK_SIMD, qnts::ALGO_NORMAL, &why, ""), ct + " simd " + why);
            check(decode_equals(C.s, raw, W, H, layout, qnts::UNPACK_SCALAR, qnts::ALGO_NORMAL, &why, ""), ct + " scalar " + why);
            check(decode_equals(C.s, raw, W, H, layout, qnts::UNPACK_SIMD, qnts::ALGO_PREFIX, &why, ""), ct + " prefix simd " + why);
            check(decode_equals(C.s, raw, W, H, layout, qnts::UNPACK_SCALAR, qnts::ALGO_PREFIX, &why, ""), ct + " prefix scalar " + why);
            check(decode_code(B.s, W, H, layout, qnts::UNPACK_SIMD, qnts::ALGO_PREFIX) != qnts::DEC_OK, bt + " prefix rejected");
            check(decode_code(A.s, W, H, layout, qnts::UNPACK_SIMD, qnts::ALGO_PREFIX) != qnts::DEC_OK, "A prefix rejected");
            // Independent per-slice decode.
            test_slice_decode(B.s, raw, W, H, layout, hb, bt, sr != 0 && N == 16);
            test_slice_decode(C.s, raw, W, H, layout, hc, ct, sr != 0 && N == 16);
            // Parse-only locator (implicit, full geometry only).
            if (full) {
                std::vector<uint32_t> offs(C.st.batches + 4u, 0xFFFFFFFFu);
                size_t cnt = 0; uint32_t tg = 0;
                const int le = qnts::locate_batches(C.s.data(), C.sz, W, H, offs.data(), offs.size(), &cnt, &tg);
                check(le == qnts::DEC_OK && cnt == (size_t)C.st.batches && tg == C.st.total_tags, ct + " locate count");
                check(cnt == 0 || offs[0] == 32u, ct + " locate first offset");
                bool inc = true; for (size_t i = 1; i < cnt; ++i) if (offs[i] <= offs[i-1]) inc = false;
                check(inc, ct + " locate offsets increasing");
                check(cnt == 0 || (size_t)offs[cnt-1] < C.s.size(), ct + " locate last offset in stream");
                if (cnt > 0) {
                    size_t tmpc = 0;
                    check(qnts::locate_batches(C.s.data(), C.sz, W, H, offs.data(), cnt - 1u, &tmpc, nullptr) == qnts::DEC_ERR_CAPACITY,
                          ct + " locate capacity");
                }
            } else {
                uint32_t offs[8]; size_t cnt = 0;
                check(qnts::locate_batches(C.s.data(), C.sz, W, H, offs, 8, &cnt, nullptr) == qnts::DEC_ERR_UNSUPPORTED,
                      ct + " locate unsupported on odd geometry");
            }
        }
    }
    (void)big; (void)need;
}

void test_truncation_stream(const std::vector<uint8_t>& s, const std::vector<uint8_t>& raw, uint32_t W, uint32_t H,
                            int layout, int unpack, int algo, const std::string& tag, bool exhaustive) {
    std::vector<uint8_t> out(raw.size(), 0);
    size_t bad = 0; size_t tested = 0;
    if (exhaustive) {
        for (size_t cut = 0; cut < s.size(); ++cut) {
            const int e = qnts::decode(s.data(), cut, out.data(), out.size(), W, H, layout, unpack, algo);
            tested++;
            if (e == qnts::DEC_OK) { bad++; if (bad <= 3) std::fprintf(stderr, "FAIL truncation accepted %s cut=%zu/%zu\n", tag.c_str(), cut, s.size()); }
        }
    } else {
        g_rng = 0xC0FFEEu ^ (uint32_t)s.size();
        for (int k = 0; k < 400; ++k) {
            const size_t cut = (size_t)(rnd() % s.size());
            const int e = qnts::decode(s.data(), cut, out.data(), out.size(), W, H, layout, unpack, algo);
            tested++;
            if (e == qnts::DEC_OK) { bad++; if (bad <= 3) std::fprintf(stderr, "FAIL truncation accepted %s cut=%zu/%zu\n", tag.c_str(), cut, s.size()); }
        }
    }
    check(bad == 0, tag + " truncations rejected");
    // One appended byte must not be silently accepted.
    std::vector<uint8_t> extra(s); extra.push_back(0x5Au);
    check(qnts::decode(extra.data(), extra.size(), out.data(), out.size(), W, H, layout, unpack, algo) != qnts::DEC_OK,
          tag + " trailing byte rejected");
    check(tested > 0, tag + " truncation tested");
}

int decode_code_safe(const std::vector<uint8_t>& s, uint32_t W, uint32_t H, int layout);

void test_errors(const std::vector<uint8_t>& raw, uint32_t W, uint32_t H, int layout, const std::string& base) {
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const size_t need = (size_t)W * H + 2u * (size_t)cw * ch;
    qnts::Options o; o.layout = layout; o.mode = qnts::MODE_IMPLICIT; o.batch_n = 16; o.slice_rows = 16;
    const EncOut C = encode_case(raw, W, H, o, base + " errors C");
    std::vector<uint8_t> out(need, 0);
    // Capacity and argument errors.
    check(qnts::decode(C.s.data(), C.sz, out.data(), need - 1u, W, H, layout, qnts::UNPACK_SIMD, qnts::ALGO_NORMAL) == qnts::DEC_ERR_CAPACITY,
          base + " decode capacity");
    check(qnts::decode(nullptr, C.sz, out.data(), need, W, H, layout, qnts::UNPACK_SIMD, qnts::ALGO_NORMAL) == qnts::DEC_ERR_ARGUMENT,
          base + " decode null src");
    check(qnts::decode(C.s.data(), C.sz, nullptr, need, W, H, layout, qnts::UNPACK_SIMD, qnts::ALGO_NORMAL) == qnts::DEC_ERR_ARGUMENT,
          base + " decode null dst");
    check(qnts::decode(C.s.data(), C.sz, out.data(), need, W, H, layout, 7, qnts::ALGO_NORMAL) == qnts::DEC_ERR_UNSUPPORTED,
          base + " decode bad unpack");
    const size_t bound = qnts::encode_bound(W, H, o);
    std::vector<uint8_t> eb(bound, 0); size_t esz = 0;
    check(qnts::encode(raw.data(), W, H, o, eb.data(), bound - 1u, &esz) == qnts::DEC_ERR_CAPACITY, base + " encode capacity");
    check(qnts::encode(nullptr, W, H, o, eb.data(), bound, &esz) == qnts::DEC_ERR_ARGUMENT, base + " encode null src");
    check(qnts::encode(raw.data(), W, H, o, nullptr, bound, &esz) == qnts::DEC_ERR_ARGUMENT, base + " encode null dst");
    qnts::Options bad = o; bad.mode = 9; check(qnts::encode(raw.data(), W, H, bad, eb.data(), bound, &esz) == qnts::DEC_ERR_UNSUPPORTED, base + " encode bad mode");
    bad = o; bad.batch_n = 8; check(qnts::encode(raw.data(), W, H, bad, eb.data(), bound, &esz) == qnts::DEC_ERR_UNSUPPORTED, base + " encode bad batch");
    bad = o; bad.slice_rows = 7; check(qnts::encode(raw.data(), W, H, bad, eb.data(), bound, &esz) == qnts::DEC_ERR_UNSUPPORTED, base + " encode bad slice rows");
    // Header corruptions.
    { std::vector<uint8_t> m = C.s; m[0] = 'X'; check(decode_code_safe(m, W, H, layout) != qnts::DEC_OK, base + " bad magic"); }
    { std::vector<uint8_t> m = C.s; m[4] = 2; check(decode_code_safe(m, W, H, layout) != qnts::DEC_OK, base + " bad version"); }
    { std::vector<uint8_t> m = C.s; m[5] = 0; check(decode_code_safe(m, W, H, layout) != qnts::DEC_OK, base + " bad model"); }
    { std::vector<uint8_t> m = C.s; m[7] = 1; check(decode_code_safe(m, W, H, layout) != qnts::DEC_OK, base + " bad alpha"); }
    { std::vector<uint8_t> m = C.s; m[20] = 8; check(decode_code_safe(m, W, H, layout) != qnts::DEC_OK, base + " reserved byte"); }
    { std::vector<uint8_t> m = C.s; m[28] = 1; check(decode_code_safe(m, W, H, layout) != qnts::DEC_OK, base + " reserved tail"); }
    { std::vector<uint8_t> m = C.s; m[17] &= (uint8_t)~0x08u; check(decode_code_safe(m, W, H, layout) != qnts::DEC_OK, base + " no marker"); }
    { std::vector<uint8_t> m = C.s; m[17] = (uint8_t)(m[17] | 0x30u); check(decode_code_safe(m, W, H, layout) != qnts::DEC_OK, base + " bad mode"); }
    { std::vector<uint8_t> m = C.s; m[24] = (uint8_t)(m[24] ^ 1u); check(decode_code_safe(m, W, H, layout) != qnts::DEC_OK, base + " tag count mismatch"); }
    { std::vector<uint8_t> m = C.s; check(qnts::decode(m.data(), m.size(), out.data(), need, W, H, layout, qnts::UNPACK_SIMD, qnts::ALGO_NORMAL, nullptr) == qnts::DEC_OK, base + " original still ok");
      // Trailer corruptions only when H is large enough to have more than one slice.
      if (W >= 8 && H > 16) {
          const size_t tlen = 4u + 8u * (size_t)((H + 15u) / 16u);
          { std::vector<uint8_t> t = m; t[t.size() - tlen] ^= 1u; check(decode_code_safe(t, W, H, layout) != qnts::DEC_OK, base + " trailer count"); }
          { std::vector<uint8_t> t = m; t[t.size() - tlen + 4u] ^= 4u; check(decode_code_safe(t, W, H, layout) != qnts::DEC_OK, base + " trailer first offset"); }
          { std::vector<uint8_t> t = m; t[t.size() - 3u] ^= 0x10u; check(decode_code_safe(t, W, H, layout) != qnts::DEC_OK, base + " trailer length"); }
      }
      // Invalid tag byte at first block (C: offset 32 is the first tag, batch covers 16 blocks).
      if (W >= 16) { std::vector<uint8_t> t = m; t[32] = 0xFFu; check(decode_code_safe(t, W, H, layout) != qnts::DEC_OK, base + " invalid tag"); }
    }
    // Explicit B count byte errors at offset 32.
    { qnts::Options ob = o; ob.mode = qnts::MODE_EXPLICIT; const EncOut B = encode_case(raw, W, H, ob, base + " errors B");
      if (B.sz > 33 && W >= 16) {
          std::vector<uint8_t> m = B.s; m[32] = 0; check(decode_code_safe(m, W, H, layout) != qnts::DEC_OK, base + " B zero count");
          m = B.s; m[32] = 33; check(decode_code_safe(m, W, H, layout) != qnts::DEC_OK, base + " B oversized count");
          m = B.s; m[32] = 1; check(decode_code_safe(m, W, H, layout) != qnts::DEC_OK, base + " B short noncanonical batch rejected");
          check(qnts::locate_batches(B.s.data(), B.sz, W, H, out.empty() ? nullptr : nullptr, 0, nullptr) == qnts::DEC_ERR_UNSUPPORTED, base + " locate rejects B");
      }
    }
    // Truncated header.
    check(qnts::decode(C.s.data(), 31, out.data(), out.size(), W, H, layout, qnts::UNPACK_SIMD, qnts::ALGO_NORMAL) != qnts::DEC_OK, base + " short header");
}

// Small wrapper: runs decode on a byte vector and discards output.
int decode_code_safe(const std::vector<uint8_t>& s, uint32_t W, uint32_t H, int layout) {
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    std::vector<uint8_t> out((size_t)W * H + 2u * (size_t)cw * ch, 0);
    return qnts::decode(s.data(), s.size(), out.data(), out.size(), W, H, layout, qnts::UNPACK_SIMD, qnts::ALGO_NORMAL);
}

} // namespace

int main() {
    const struct Dim { uint32_t W, H; int kind; } dims[] = {
        {64, 32, 0}, {64, 16, 2}, {128, 64, 3}, {32, 2, 1},
        {33, 7, 0}, {17, 5, 2}, {31, 31, 0}, {34, 10, 3},
        {35, 9, 2}, {63, 17, 0}, {100, 15, 3}, {1, 1, 0}, {2, 2, 2}, {16, 16, 1}, {33, 1, 0}, {1, 33, 2}
    };
    for (size_t di = 0; di < sizeof dims / sizeof dims[0]; ++di) {
        for (int layout = 0; layout < 2; ++layout) {
            const std::vector<uint8_t> raw = synth_raw(dims[di].W, dims[di].H, layout, dims[di].kind);
            test_one_case(raw, dims[di].W, dims[di].H, layout, dims[di].kind, false);
        }
    }
    std::printf("[matrix] checks=%llu failures=%llu\n", g_checks, g_failures);
    // Exhaustive truncation on small streams of every stream kind; sampled on larger ones.
    {
        const struct T { uint32_t W, H; int layout, kind; bool exhaustive; } ts[] = {
            {33, 7, qnts::LAYOUT_NV12, 0, true}, {34, 10, qnts::LAYOUT_I420, 3, true},
            {64, 16, qnts::LAYOUT_NV12, 2, true}, {100, 15, qnts::LAYOUT_I420, 0, false},
        };
        for (size_t ti = 0; ti < sizeof ts / sizeof ts[0]; ++ti) {
            const std::vector<uint8_t> raw = synth_raw(ts[ti].W, ts[ti].H, ts[ti].layout, ts[ti].kind);
            const int srs[3] = {0, 8, 16};
            for (int si = 0; si < 3; ++si) {
                for (int mode = 0; mode < 3; ++mode) {
                    for (int ni = 0; ni < (mode == 0 ? 1 : 2); ++ni) {
                        qnts::Options o; o.layout = ts[ti].layout; o.mode = mode; o.batch_n = ni ? 32 : 16; o.slice_rows = srs[si];
                        const EncOut eo = encode_case(raw, ts[ti].W, ts[ti].H, o, "trunc");
                        const int unos[2] = {qnts::UNPACK_SIMD, qnts::UNPACK_SCALAR};
                        for (int ui = 0; ui < 2; ++ui) {
                            char b[160]; std::snprintf(b, sizeof b, "trunc W=%u H=%u lay=%d mode=%d N=%d sr=%d u=%d", ts[ti].W, ts[ti].H, ts[ti].layout, mode, o.batch_n, srs[si], unos[ui]);
                            test_truncation_stream(eo.s, raw, ts[ti].W, ts[ti].H, ts[ti].layout, unos[ui], qnts::ALGO_NORMAL, b, ts[ti].exhaustive);
                            if (mode == 2) test_truncation_stream(eo.s, raw, ts[ti].W, ts[ti].H, ts[ti].layout, unos[ui], qnts::ALGO_PREFIX, std::string(b) + " prefix", ts[ti].exhaustive);
                        }
                    }
                }
            }
        }
    }
    std::printf("[trunc] checks=%llu failures=%llu\n", g_checks, g_failures);
    // Header/trailer/capacity errors.
    for (size_t di = 0; di < sizeof dims / sizeof dims[0]; ++di) {
        for (int layout = 0; layout < 2; ++layout) {
            const std::vector<uint8_t> raw = synth_raw(dims[di].W, dims[di].H, layout, dims[di].kind);
            char b[96]; std::snprintf(b, sizeof b, "errors W=%u H=%u lay=%d", dims[di].W, dims[di].H, layout);
            test_errors(raw, dims[di].W, dims[di].H, layout, b);
        }
    }
    std::printf("[errors] checks=%llu failures=%llu\n", g_checks, g_failures);
    // Generated image at the target geometry and a reduced photo/UI sample.
    for (int layout = 0; layout < 2; ++layout) {
        {
            const std::vector<uint8_t> raw = photo_raw(256, 256, layout, 0);
            test_one_case(raw, 256, 256, layout, 0, false);
        }
        {
            const std::vector<uint8_t> raw = photo_raw(1024, 1024, layout, 0);
            test_one_case(raw, 1024, 1024, layout, 0, true);
        }
    }
    std::printf("[photo] checks=%llu failures=%llu\n", g_checks, g_failures);
    // Working-set sizes for the report.
    std::printf("workmem enc_batch=%zu bytes decode_cursor=%zu bytes scalar_state=%zu bytes simd_state=%zu bytes gblock=%zu\n",
                sizeof(qnts::enc_detail::EncBatch), sizeof(qnts::FastCursor<1>), sizeof(qnts::BlockState<qnts::UNPACK_SCALAR>),
                sizeof(qnts::BlockState<qnts::UNPACK_SIMD>), sizeof(qnts::GBlock));
    std::printf("TAGSEP_TEST checks=%llu failures=%llu\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}