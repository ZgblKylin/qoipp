// Test/benchmark-only dispatch: instantiate only the two target policies
// {2,4} and {2,4,5} from the public 5-policy headers so the parity suite
// stays fast to compile.  The reference headers and the geometry header are
// included unchanged; only the policy switch is narrowed here.
#ifndef QN_GEOM_DISPATCH_HPP
#define QN_GEOM_DISPATCH_HPP
#include "qn_geom_decode.hpp"
#include "qn_geom_encode.hpp"
#include "qnhot_decode.hpp"
#include "qnhot_encode.hpp"
#include "qntiers_decode.hpp"
#include "qntiers_encode.hpp"
namespace gdisp {
enum RefKind { REF_GEOM = 0, REF_HOT = 1, REF_TIERS = 2 };
template <int MASK>
inline int dec_geom(int layout, const uint8_t* src, size_t sn, uint8_t* dst, size_t dn, uint32_t w, uint32_t h, int unpack) {
    if (layout == qngeom::LAYOUT_RGB24) return qngeom::detail::decode_rgb24_impl<MASK>(src, sn, dst, dn, w, h, unpack);
    if (layout == qngeom::LAYOUT_I420) return qngeom::detail::decode_420_impl<false, MASK>(src, sn, dst, dn, w, h, unpack);
    if (layout == qngeom::LAYOUT_NV12) return qngeom::detail::decode_420_impl<true, MASK>(src, sn, dst, dn, w, h, unpack);
    return qngeom::DEC_ERR_ARGUMENT;
}
template <int MASK>
inline int dec_hot(int layout, const uint8_t* src, size_t sn, uint8_t* dst, size_t dn, uint32_t w, uint32_t h, int unpack) {
    if (layout == qnhot::LAYOUT_RGB24) return qnhot::detail::decode_rgb24_impl<MASK>(src, sn, dst, dn, w, h, unpack);
    if (layout == qnhot::LAYOUT_I420) return qnhot::detail::decode_420_impl<false, MASK>(src, sn, dst, dn, w, h, unpack);
    if (layout == qnhot::LAYOUT_NV12) return qnhot::detail::decode_420_impl<true, MASK>(src, sn, dst, dn, w, h, unpack);
    return qnhot::DEC_ERR_ARGUMENT;
}
template <int MASK>
inline int dec_tiers(int layout, const uint8_t* src, size_t sn, uint8_t* dst, size_t dn, uint32_t w, uint32_t h, int unpack) {
    if (layout == qntiers::LAYOUT_RGB24) return qntiers::detail::decode_rgb24_impl<MASK>(src, sn, dst, dn, w, h, unpack);
    if (layout == qntiers::LAYOUT_I420) return qntiers::detail::decode_420_impl<false, MASK>(src, sn, dst, dn, w, h, unpack);
    if (layout == qntiers::LAYOUT_NV12) return qntiers::detail::decode_420_impl<true, MASK>(src, sn, dst, dn, w, h, unpack);
    return qntiers::DEC_ERR_ARGUMENT;
}
template <int MASK>
inline int enc_geom(int layout, const uint8_t* src, uint32_t w, uint32_t h, uint8_t* dst, size_t cap, size_t* out) {
    if (layout == qngeom::LAYOUT_RGB24) return qngeom::detail::encode_rgb24_impl<MASK>(src, w, h, dst, cap, out);
    if (layout == qngeom::LAYOUT_I420) return qngeom::detail::encode_420_impl<false, MASK>(src, w, h, dst, cap, out);
    if (layout == qngeom::LAYOUT_NV12) return qngeom::detail::encode_420_impl<true, MASK>(src, w, h, dst, cap, out);
    return qngeom::DEC_ERR_ARGUMENT;
}
template <int MASK>
inline int enc_hot(int layout, const uint8_t* src, uint32_t w, uint32_t h, uint8_t* dst, size_t cap, size_t* out) {
    if (layout == qnhot::LAYOUT_RGB24) return qnhot::detail::encode_rgb24_impl<MASK>(src, w, h, dst, cap, out);
    if (layout == qnhot::LAYOUT_I420) return qnhot::detail::encode_420_impl<false, MASK>(src, w, h, dst, cap, out);
    if (layout == qnhot::LAYOUT_NV12) return qnhot::detail::encode_420_impl<true, MASK>(src, w, h, dst, cap, out);
    return qnhot::DEC_ERR_ARGUMENT;
}
template <int MASK>
inline int enc_tiers(int layout, const uint8_t* src, uint32_t w, uint32_t h, uint8_t* dst, size_t cap, size_t* out) {
    if (layout == qntiers::LAYOUT_RGB24) return qntiers::detail::encode_rgb24_impl<MASK>(src, w, h, dst, cap, out);
    if (layout == qntiers::LAYOUT_I420) return qntiers::detail::encode_420_impl<false, MASK>(src, w, h, dst, cap, out);
    if (layout == qntiers::LAYOUT_NV12) return qntiers::detail::encode_420_impl<true, MASK>(src, w, h, dst, cap, out);
    return qntiers::DEC_ERR_ARGUMENT;
}
inline int decode(int ref, int layout, const uint8_t* src, size_t sn, uint8_t* dst, size_t dn, uint32_t w, uint32_t h, int unpack, int policy) {
    if (policy == qngeom::POLICY_2_4) {
        if (ref == REF_GEOM) return dec_geom<0x05>(layout, src, sn, dst, dn, w, h, unpack);
        if (ref == REF_HOT) return dec_hot<0x05>(layout, src, sn, dst, dn, w, h, unpack);
        if (ref == REF_TIERS) return dec_tiers<0x05>(layout, src, sn, dst, dn, w, h, unpack);
    } else if (policy == qngeom::POLICY_2_4_5) {
        if (ref == REF_GEOM) return dec_geom<0x0D>(layout, src, sn, dst, dn, w, h, unpack);
        if (ref == REF_HOT) return dec_hot<0x0D>(layout, src, sn, dst, dn, w, h, unpack);
        if (ref == REF_TIERS) return dec_tiers<0x0D>(layout, src, sn, dst, dn, w, h, unpack);
    }
    return qngeom::DEC_ERR_UNSUPPORTED;
}
inline int encode(int ref, int layout, const uint8_t* src, uint32_t w, uint32_t h, uint8_t* dst, size_t cap, size_t* out, int policy) {
    if (policy == qngeom::POLICY_2_4) {
        if (ref == REF_GEOM) return enc_geom<0x05>(layout, src, w, h, dst, cap, out);
        if (ref == REF_HOT) return enc_hot<0x05>(layout, src, w, h, dst, cap, out);
        if (ref == REF_TIERS) return enc_tiers<0x05>(layout, src, w, h, dst, cap, out);
    } else if (policy == qngeom::POLICY_2_4_5) {
        if (ref == REF_GEOM) return enc_geom<0x0D>(layout, src, w, h, dst, cap, out);
        if (ref == REF_HOT) return enc_hot<0x0D>(layout, src, w, h, dst, cap, out);
        if (ref == REF_TIERS) return enc_tiers<0x0D>(layout, src, w, h, dst, cap, out);
    }
    return qngeom::DEC_ERR_UNSUPPORTED;
}
} // namespace gdisp
#endif // QN_GEOM_DISPATCH_HPP
