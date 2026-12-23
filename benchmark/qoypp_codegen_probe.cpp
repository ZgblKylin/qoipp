// Generated-code probe for the qoypp benchmark codegen check.
// Each wrapper forces one qoypp template instantiation per layout and call form
// and is kept out of line so the object file retains the generated code.
#include "qoypp.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

volatile std::uint64_t g_qoypp_codegen_sink = 0;

#if defined(__GNUC__) || defined(__clang__)
#define QOYPP_PROBE_NOINLINE __attribute__((noinline))
#else
#define QOYPP_PROBE_NOINLINE
#endif

using qoypp_probe_bytes = std::vector<std::uint8_t>;

static inline void probe_note(qoypp::error ec, std::uint64_t size) {
    g_qoypp_codegen_sink = g_qoypp_codegen_sink + ((ec == qoypp::error::ok) ? size : 0ULL);
}

static inline qoypp::byte_buffer probe_buf(qoypp_probe_bytes& v) {
    return qoypp::byte_buffer{v.data(), v.size()};
}

// --- range: raw pointer pair -------------------------------------------------

QOYPP_PROBE_NOINLINE void probe_range_encode_ptr_yuv(const qoypp::desc& desc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& u, qoypp_probe_bytes& v, qoypp_probe_bytes& out) {
    const std::uint8_t* yf = y.data();
    const std::uint8_t* uf = u.data();
    const std::uint8_t* vf = v.data();
    const auto r = qoypp::encode_range(desc, yf, yf + y.size(), uf, uf + u.size(), vf, vf + v.size(), out.data());
    probe_note(r.ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_range_decode_ptr_yuv(const qoypp_probe_bytes& enc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& u, qoypp_probe_bytes& v) {
    qoypp::desc d{};
    const std::uint8_t* ef = enc.data();
    const auto r = qoypp::decode_range(ef, ef + enc.size(), y.data(), u.data(), v.data(), &d);
    probe_note(r.ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_range_encode_ptr_yuva(const qoypp::desc& desc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& u, qoypp_probe_bytes& v, qoypp_probe_bytes& a, qoypp_probe_bytes& out) {
    const std::uint8_t* yf = y.data();
    const std::uint8_t* uf = u.data();
    const std::uint8_t* vf = v.data();
    const std::uint8_t* af = a.data();
    const auto r = qoypp::encode_range(desc, yf, yf + y.size(), uf, uf + u.size(), vf, vf + v.size(),
        af, af + a.size(), out.data());
    probe_note(r.ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_range_decode_ptr_yuva(const qoypp_probe_bytes& enc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& u, qoypp_probe_bytes& v, qoypp_probe_bytes& a) {
    qoypp::desc d{};
    const std::uint8_t* ef = enc.data();
    const auto r = qoypp::decode_range(ef, ef + enc.size(), y.data(), u.data(), v.data(), a.data(), &d);
    probe_note(r.ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_range_encode_ptr_nv12(const qoypp::desc& desc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& uv, qoypp_probe_bytes& out) {
    const std::uint8_t* yf = y.data();
    const std::uint8_t* uvf = uv.data();
    const auto r = qoypp::encode_range(desc, yf, yf + y.size(), uvf, uvf + uv.size(), out.data());
    probe_note(r.ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_range_decode_ptr_nv12(const qoypp_probe_bytes& enc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& uv) {
    qoypp::desc d{};
    const std::uint8_t* ef = enc.data();
    const auto r = qoypp::decode_range(ef, ef + enc.size(), y.data(), uv.data(), &d);
    probe_note(r.ec, r.size);
}

// --- range: std::vector<uint8_t>::iterator ----------------------------------

QOYPP_PROBE_NOINLINE void probe_range_encode_vec_yuv(const qoypp::desc& desc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& u, qoypp_probe_bytes& v, qoypp_probe_bytes& out) {
    const auto r = qoypp::encode_range(desc, y.begin(), y.end(), u.begin(), u.end(), v.begin(), v.end(), out.begin());
    probe_note(r.ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_range_decode_vec_yuv(qoypp_probe_bytes& enc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& u, qoypp_probe_bytes& v) {
    qoypp::desc d{};
    const auto r = qoypp::decode_range(enc.begin(), enc.end(), y.begin(), u.begin(), v.begin(), &d);
    probe_note(r.ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_range_encode_vec_yuva(const qoypp::desc& desc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& u, qoypp_probe_bytes& v, qoypp_probe_bytes& a, qoypp_probe_bytes& out) {
    const auto r = qoypp::encode_range(desc, y.begin(), y.end(), u.begin(), u.end(), v.begin(), v.end(),
        a.begin(), a.end(), out.begin());
    probe_note(r.ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_range_decode_vec_yuva(qoypp_probe_bytes& enc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& u, qoypp_probe_bytes& v, qoypp_probe_bytes& a) {
    qoypp::desc d{};
    const auto r = qoypp::decode_range(enc.begin(), enc.end(), y.begin(), u.begin(), v.begin(), a.begin(), &d);
    probe_note(r.ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_range_encode_vec_nv12(const qoypp::desc& desc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& uv, qoypp_probe_bytes& out) {
    const auto r = qoypp::encode_range(desc, y.begin(), y.end(), uv.begin(), uv.end(), out.begin());
    probe_note(r.ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_range_decode_vec_nv12(qoypp_probe_bytes& enc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& uv) {
    qoypp::desc d{};
    const auto r = qoypp::decode_range(enc.begin(), enc.end(), y.begin(), uv.begin(), &d);
    probe_note(r.ec, r.size);
}

// --- streaming: pointer append -----------------------------------------------

QOYPP_PROBE_NOINLINE void probe_stream_encode_ptr_yuv(const qoypp::desc& desc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& u, qoypp_probe_bytes& v, qoypp_probe_bytes& out) {
    auto enc = qoypp::encode_begin(desc, qoypp::buffer_sink{probe_buf(out)});
    const qoypp::error ec = enc.append(y.data(), y.size(), u.data(), u.size(), v.data(), v.size());
    const qoypp::result r = enc.end();
    probe_note((ec == qoypp::error::ok) ? r.ec : ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_stream_decode_ptr_yuv(const qoypp_probe_bytes& enc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& u, qoypp_probe_bytes& v) {
    auto dec = qoypp::decode_begin(probe_buf(y), probe_buf(u), probe_buf(v));
    const qoypp::error ec = dec.append(enc.data(), enc.size());
    const qoypp::result r = dec.end();
    probe_note((ec == qoypp::error::ok) ? r.ec : ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_stream_encode_ptr_yuva(const qoypp::desc& desc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& u, qoypp_probe_bytes& v, qoypp_probe_bytes& a, qoypp_probe_bytes& out) {
    auto enc = qoypp::encode_begin(desc, qoypp::buffer_sink{probe_buf(out)});
    const qoypp::error ec = enc.append(y.data(), y.size(), u.data(), u.size(), v.data(), v.size(),
        a.data(), a.size());
    const qoypp::result r = enc.end();
    probe_note((ec == qoypp::error::ok) ? r.ec : ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_stream_decode_ptr_yuva(const qoypp_probe_bytes& enc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& u, qoypp_probe_bytes& v, qoypp_probe_bytes& a) {
    auto dec = qoypp::decode_begin(probe_buf(y), probe_buf(u), probe_buf(v), probe_buf(a));
    const qoypp::error ec = dec.append(enc.data(), enc.size());
    const qoypp::result r = dec.end();
    probe_note((ec == qoypp::error::ok) ? r.ec : ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_stream_encode_ptr_nv12(const qoypp::desc& desc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& uv, qoypp_probe_bytes& out) {
    auto enc = qoypp::encode_begin(desc, qoypp::buffer_sink{probe_buf(out)});
    const qoypp::error ec = enc.append(y.data(), y.size(), uv.data(), uv.size());
    const qoypp::result r = enc.end();
    probe_note((ec == qoypp::error::ok) ? r.ec : ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_stream_decode_ptr_nv12(const qoypp_probe_bytes& enc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& uv) {
    auto dec = qoypp::decode_begin(probe_buf(y), probe_buf(uv));
    const qoypp::error ec = dec.append(enc.data(), enc.size());
    const qoypp::result r = dec.end();
    probe_note((ec == qoypp::error::ok) ? r.ec : ec, r.size);
}

// --- streaming: iterator-pair chunked append ---------------------------------

QOYPP_PROBE_NOINLINE void probe_stream_encode_iter_yuv(const qoypp::desc& desc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& u, qoypp_probe_bytes& v, qoypp_probe_bytes& out, std::uint32_t block_rows) {
    auto enc = qoypp::encode_begin(desc, qoypp::buffer_sink{probe_buf(out)});
    const std::uint64_t cw = (static_cast<std::uint64_t>(desc.width) + 1u) / 2u;
    const std::uint64_t ch = (static_cast<std::uint64_t>(desc.height) + 1u) / 2u;
    const std::uint64_t step = (block_rows == 0) ? 1u : block_rows;
    qoypp::error ec = qoypp::error::ok;
    for (std::uint64_t row = 0; row < ch && ec == qoypp::error::ok; ) {
        const std::uint64_t k = std::min<std::uint64_t>(step, ch - row);
        const std::uint64_t r0 = std::min<std::uint64_t>(row * 2u, desc.height);
        const std::uint64_t r1 = std::min<std::uint64_t>((row + k) * 2u, desc.height);
        const std::ptrdiff_t yo = static_cast<std::ptrdiff_t>(r0 * desc.width);
        const std::ptrdiff_t yl = static_cast<std::ptrdiff_t>((r1 - r0) * desc.width);
        const std::ptrdiff_t co = static_cast<std::ptrdiff_t>(row * cw);
        const std::ptrdiff_t cl = static_cast<std::ptrdiff_t>(row * cw + k * cw);
        ec = enc.append(y.begin() + yo, y.begin() + yo + yl, u.begin() + co, u.begin() + cl,
                        v.begin() + co, v.begin() + cl);
        row += k;
    }
    const qoypp::result r = enc.end();
    probe_note((ec == qoypp::error::ok) ? r.ec : ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_stream_decode_iter_yuv(qoypp_probe_bytes& enc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& u, qoypp_probe_bytes& v, std::uint32_t chunk) {
    auto dec = qoypp::decode_begin(probe_buf(y), probe_buf(u), probe_buf(v));
    const std::uint64_t total = enc.size();
    const std::uint64_t step = (chunk == 0) ? total : chunk;
    qoypp::error ec = qoypp::error::ok;
    for (std::uint64_t pos = 0; pos < total && ec == qoypp::error::ok; ) {
        const std::uint64_t len = std::min<std::uint64_t>(step, total - pos);
        ec = dec.append(enc.begin() + static_cast<std::ptrdiff_t>(pos),
                        enc.begin() + static_cast<std::ptrdiff_t>(pos + len));
        pos += len;
    }
    const qoypp::result r = dec.end();
    probe_note((ec == qoypp::error::ok) ? r.ec : ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_stream_encode_iter_yuva(const qoypp::desc& desc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& u, qoypp_probe_bytes& v, qoypp_probe_bytes& a, qoypp_probe_bytes& out,
    std::uint32_t block_rows) {
    auto enc = qoypp::encode_begin(desc, qoypp::buffer_sink{probe_buf(out)});
    const std::uint64_t cw = (static_cast<std::uint64_t>(desc.width) + 1u) / 2u;
    const std::uint64_t ch = (static_cast<std::uint64_t>(desc.height) + 1u) / 2u;
    const std::uint64_t step = (block_rows == 0) ? 1u : block_rows;
    qoypp::error ec = qoypp::error::ok;
    for (std::uint64_t row = 0; row < ch && ec == qoypp::error::ok; ) {
        const std::uint64_t k = std::min<std::uint64_t>(step, ch - row);
        const std::uint64_t r0 = std::min<std::uint64_t>(row * 2u, desc.height);
        const std::uint64_t r1 = std::min<std::uint64_t>((row + k) * 2u, desc.height);
        const std::ptrdiff_t yo = static_cast<std::ptrdiff_t>(r0 * desc.width);
        const std::ptrdiff_t yl = static_cast<std::ptrdiff_t>((r1 - r0) * desc.width);
        const std::ptrdiff_t co = static_cast<std::ptrdiff_t>(row * cw);
        const std::ptrdiff_t cl = static_cast<std::ptrdiff_t>(row * cw + k * cw);
        ec = enc.append(y.begin() + yo, y.begin() + yo + yl, u.begin() + co, u.begin() + cl,
                        v.begin() + co, v.begin() + cl, a.begin() + yo, a.begin() + yo + yl);
        row += k;
    }
    const qoypp::result r = enc.end();
    probe_note((ec == qoypp::error::ok) ? r.ec : ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_stream_decode_iter_yuva(qoypp_probe_bytes& enc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& u, qoypp_probe_bytes& v, qoypp_probe_bytes& a, std::uint32_t chunk) {
    auto dec = qoypp::decode_begin(probe_buf(y), probe_buf(u), probe_buf(v), probe_buf(a));
    const std::uint64_t total = enc.size();
    const std::uint64_t step = (chunk == 0) ? total : chunk;
    qoypp::error ec = qoypp::error::ok;
    for (std::uint64_t pos = 0; pos < total && ec == qoypp::error::ok; ) {
        const std::uint64_t len = std::min<std::uint64_t>(step, total - pos);
        ec = dec.append(enc.begin() + static_cast<std::ptrdiff_t>(pos),
                        enc.begin() + static_cast<std::ptrdiff_t>(pos + len));
        pos += len;
    }
    const qoypp::result r = dec.end();
    probe_note((ec == qoypp::error::ok) ? r.ec : ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_stream_encode_iter_nv12(const qoypp::desc& desc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& uv, qoypp_probe_bytes& out, std::uint32_t block_rows) {
    auto enc = qoypp::encode_begin(desc, qoypp::buffer_sink{probe_buf(out)});
    const std::uint64_t cw = (static_cast<std::uint64_t>(desc.width) + 1u) / 2u;
    const std::uint64_t ch = (static_cast<std::uint64_t>(desc.height) + 1u) / 2u;
    const std::uint64_t step = (block_rows == 0) ? 1u : block_rows;
    qoypp::error ec = qoypp::error::ok;
    for (std::uint64_t row = 0; row < ch && ec == qoypp::error::ok; ) {
        const std::uint64_t k = std::min<std::uint64_t>(step, ch - row);
        const std::uint64_t r0 = std::min<std::uint64_t>(row * 2u, desc.height);
        const std::uint64_t r1 = std::min<std::uint64_t>((row + k) * 2u, desc.height);
        const std::ptrdiff_t yo = static_cast<std::ptrdiff_t>(r0 * desc.width);
        const std::ptrdiff_t yl = static_cast<std::ptrdiff_t>((r1 - r0) * desc.width);
        const std::ptrdiff_t uo = static_cast<std::ptrdiff_t>(row * cw * 2u);
        const std::ptrdiff_t ul = static_cast<std::ptrdiff_t>((row + k) * cw * 2u);
        ec = enc.append(y.begin() + yo, y.begin() + yo + yl, uv.begin() + uo, uv.begin() + ul);
        row += k;
    }
    const qoypp::result r = enc.end();
    probe_note((ec == qoypp::error::ok) ? r.ec : ec, r.size);
}

QOYPP_PROBE_NOINLINE void probe_stream_decode_iter_nv12(qoypp_probe_bytes& enc, qoypp_probe_bytes& y,
    qoypp_probe_bytes& uv, std::uint32_t chunk) {
    auto dec = qoypp::decode_begin(probe_buf(y), probe_buf(uv));
    const std::uint64_t total = enc.size();
    const std::uint64_t step = (chunk == 0) ? total : chunk;
    qoypp::error ec = qoypp::error::ok;
    for (std::uint64_t pos = 0; pos < total && ec == qoypp::error::ok; ) {
        const std::uint64_t len = std::min<std::uint64_t>(step, total - pos);
        ec = dec.append(enc.begin() + static_cast<std::ptrdiff_t>(pos),
                        enc.begin() + static_cast<std::ptrdiff_t>(pos + len));
        pos += len;
    }
    const qoypp::result r = dec.end();
    probe_note((ec == qoypp::error::ok) ? r.ec : ec, r.size);
}
