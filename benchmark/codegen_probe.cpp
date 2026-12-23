// Generated-code probe for the benchmark's codegen check.
// Each wrapper forces one qoipp template instantiation with contiguous
// std::vector<std::uint8_t>::iterator arguments and keeps it out of line.
#include "qoipp.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

volatile std::uint64_t g_qoipp_codegen_sink = 0;

#if defined(__GNUC__) || defined(__clang__)
#define QOIPP_PROBE_NOINLINE __attribute__((noinline))
#else
#define QOIPP_PROBE_NOINLINE
#endif

QOIPP_PROBE_NOINLINE void probe_range_encode_vec(const qoipp::desc& desc,
                                                  std::vector<std::uint8_t>& pixels,
                                                  std::vector<std::uint8_t>& out) {
    const qoipp::range_result<std::vector<std::uint8_t>::iterator> r =
        qoipp::encode_range(desc, pixels.begin(), pixels.end(), out.begin());
    g_qoipp_codegen_sink = g_qoipp_codegen_sink + ((r.ec == qoipp::error::ok) ? r.size : 0ULL);
}

QOIPP_PROBE_NOINLINE void probe_range_decode_vec(std::vector<std::uint8_t>& encoded,
                                                  std::vector<std::uint8_t>& pixels,
                                                  unsigned channels) {
    qoipp::desc desc;
    const qoipp::range_result<std::vector<std::uint8_t>::iterator> r =
        qoipp::decode_range(encoded.begin(), encoded.end(), pixels.begin(), channels, &desc);
    g_qoipp_codegen_sink = g_qoipp_codegen_sink + ((r.ec == qoipp::error::ok) ? r.size : 0ULL);
}

QOIPP_PROBE_NOINLINE void probe_range_encode_ptr(const qoipp::desc& desc,
                                                  std::vector<std::uint8_t>& pixels,
                                                  std::vector<std::uint8_t>& out) {
    const std::uint8_t* first = pixels.data();
    const std::uint8_t* last = first + pixels.size();
    const qoipp::range_result<std::uint8_t*> r =
        qoipp::encode_range(desc, first, last, out.data());
    g_qoipp_codegen_sink = g_qoipp_codegen_sink + ((r.ec == qoipp::error::ok) ? r.size : 0ULL);
}

QOIPP_PROBE_NOINLINE void probe_range_decode_ptr(std::vector<std::uint8_t>& encoded,
                                                  std::vector<std::uint8_t>& pixels,
                                                  unsigned channels) {
    qoipp::desc desc;
    const std::uint8_t* first = encoded.data();
    const std::uint8_t* last = first + encoded.size();
    const qoipp::range_result<std::uint8_t*> r =
        qoipp::decode_range(first, last, pixels.data(), channels, &desc);
    g_qoipp_codegen_sink = g_qoipp_codegen_sink + ((r.ec == qoipp::error::ok) ? r.size : 0ULL);
}
QOIPP_PROBE_NOINLINE void probe_stream_encode_iter_vec(const qoipp::desc& desc,
                                                        std::vector<std::uint8_t>& pixels,
                                                        std::vector<std::uint8_t>& out,
                                                        std::size_t chunk) {
    auto enc = qoipp::encode_begin(desc, qoipp::buffer_sink{qoipp::byte_buffer{out.data(), out.size()}});
    const std::vector<std::uint8_t>::iterator first = pixels.begin();
    const std::size_t n = pixels.size();
    std::size_t pos = 0;
    qoipp::error ec = qoipp::error::ok;
    while (pos < n && ec == qoipp::error::ok) {
        std::size_t len = chunk;
        if (len == 0 || len > n - pos) len = n - pos;
        const std::ptrdiff_t a = static_cast<std::ptrdiff_t>(pos);
        const std::ptrdiff_t b = static_cast<std::ptrdiff_t>(pos + len);
        ec = enc.append(first + a, first + b);
        pos += len;
    }
    const qoipp::result r = enc.end();
    g_qoipp_codegen_sink = g_qoipp_codegen_sink + ((ec == qoipp::error::ok) ? r.size : 0ULL);
}

QOIPP_PROBE_NOINLINE void probe_stream_decode_iter_vec(std::vector<std::uint8_t>& encoded,
                                                        std::vector<std::uint8_t>& pixels,
                                                        unsigned channels,
                                                        std::size_t chunk) {
    auto dec = qoipp::decode_begin(qoipp::buffer_sink{qoipp::byte_buffer{pixels.data(), pixels.size()}}, channels);
    const std::vector<std::uint8_t>::iterator first = encoded.begin();
    const std::size_t n = encoded.size();
    std::size_t pos = 0;
    qoipp::error ec = qoipp::error::ok;
    while (pos < n && ec == qoipp::error::ok) {
        std::size_t len = chunk;
        if (len == 0 || len > n - pos) len = n - pos;
        const std::ptrdiff_t a = static_cast<std::ptrdiff_t>(pos);
        const std::ptrdiff_t b = static_cast<std::ptrdiff_t>(pos + len);
        ec = dec.append(first + a, first + b);
        pos += len;
    }
    const qoipp::result r = dec.end();
    g_qoipp_codegen_sink = g_qoipp_codegen_sink + ((ec == qoipp::error::ok) ? r.size : 0ULL);
}

QOIPP_PROBE_NOINLINE void probe_stream_encode_ptr(const qoipp::desc& desc,
                                                   const std::uint8_t* data,
                                                   std::size_t size,
                                                   std::vector<std::uint8_t>& out) {
    auto enc = qoipp::encode_begin(desc, qoipp::buffer_sink{qoipp::byte_buffer{out.data(), out.size()}});
    const qoipp::error ec = enc.append(data, size);
    const qoipp::result r = enc.end();
    g_qoipp_codegen_sink = g_qoipp_codegen_sink + ((ec == qoipp::error::ok) ? r.size : 0ULL);
}

QOIPP_PROBE_NOINLINE void probe_stream_decode_ptr(const std::uint8_t* data,
                                                   std::size_t size,
                                                   std::vector<std::uint8_t>& pixels,
                                                   unsigned channels) {
    auto dec = qoipp::decode_begin(qoipp::buffer_sink{qoipp::byte_buffer{pixels.data(), pixels.size()}}, channels);
    const qoipp::error ec = dec.append(data, size);
    const qoipp::result r = dec.end();
    g_qoipp_codegen_sink = g_qoipp_codegen_sink + ((ec == qoipp::error::ok) ? r.size : 0ULL);
}
