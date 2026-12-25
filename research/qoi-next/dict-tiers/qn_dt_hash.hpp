// QOI Next dict-tiers: shared low-cost block hash (encoder and decoder must use
// the exact same function for DICT_DIRECT_FAST streams).
//
// Hash rule "QND-H1" (experimental; replaces the 16-round FNV-1a used by the
// baseline DIRECT dictionary):
//   w0 = little-endian uint64 from block bytes  0.. 7
//   w1 = little-endian uint64 from block bytes  8..15
//   h  = (w0 * 0x9E3779B97F4A7C15) XOR rotl64(w1 * 0xC2B2AE3D27D4EB4F, 31)
//   h ^= h >> 33
//   h *= 0x165667B19E3779F9
//   h ^= h >> 29
//   slot = h & 63            (0..63)
// The encoder-only FIFO bucket index uses the same h with bucket = h & (B-1)
// for B in {128, 256}.  It is not part of the bitstream.
//
// Cross-platform equivalence rules:
//   * All arithmetic is unsigned (uint64_t) and wraps modulo 2^64; the rotate
//     is a 64-bit rotate-left by 31.  No signed overflow, no implementation
//     defined shift, no host-endian dependency: the two words are assembled
//     from explicit little-endian byte order, so a big-endian host produces
//     the same words (the SSE2 helper only runs on little-endian x86-64 and
//     yields the same values as the byte loader there).
//   * The function depends only on the 16 block bytes, never on memory
//     alignment, surrounding state or uninitialised padding.
//   * The only multiplication/rotation tree is the one above; compilers must
//     preserve unsigned wrap-around semantics, so -O0/-O2/O3/Clang produce the
//     same 64-bit h.  tests/dict_tiers_test checks known vectors and scalar vs
//     SSE2 equality.
#ifndef QN_DT_HASH_HPP
#define QN_DT_HASH_HPP

#include <cstdint>
#include <cstring>

namespace qndt {

inline uint64_t dt_rotl64(uint64_t x, unsigned r) {
    return (x << r) | (x >> (64u - r));
}

// Explicit little-endian 64-bit load (works on any byte order).
inline uint64_t dt_load_le64(const uint8_t* p) {
    return (uint64_t)p[0] | ((uint64_t)p[1] << 8) | ((uint64_t)p[2] << 16) |
           ((uint64_t)p[3] << 24) | ((uint64_t)p[4] << 32) | ((uint64_t)p[5] << 40) |
           ((uint64_t)p[6] << 48) | ((uint64_t)p[7] << 56);
}

static const uint64_t kDtHashMul0 = 0x9E3779B97F4A7C15ULL;
static const uint64_t kDtHashMul1 = 0xC2B2AE3D27D4EB4FULL;
static const uint64_t kDtHashMul2 = 0x165667B19E3779F9ULL;

// Mix the two little-endian words of a 16-byte block into one 64-bit hash.
inline uint64_t dt_hash_words(uint64_t w0, uint64_t w1) {
    uint64_t h = (w0 * kDtHashMul0) ^ dt_rotl64(w1 * kDtHashMul1, 31u);
    h ^= h >> 33;
    h *= kDtHashMul2;
    h ^= h >> 29;
    return h;
}

inline uint64_t dt_hash_block64(const uint8_t* block) {
#if defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
    // On little-endian hosts a host-endian 64-bit load is exactly the
    // little-endian word above and compiles to a single mov (the explicit
    // byte assembly is equivalent but is kept for big-endian hosts).
    uint64_t w0, w1;
    std::memcpy(&w0, block, 8u);
    std::memcpy(&w1, block + 8, 8u);
    return dt_hash_words(w0, w1);
#else
    return dt_hash_words(dt_load_le64(block), dt_load_le64(block + 8));
#endif
}

// Direct-mapped slot (6 bits).
inline uint32_t dt_hash_slot(const uint8_t* block) {
    return (uint32_t)(dt_hash_block64(block) & 63u);
}

// Encoder-only FIFO bucket index: low bits of the same 64-bit hash.
inline uint32_t dt_hash_bucket(const uint8_t* block, uint32_t mask) {
    return (uint32_t)(dt_hash_block64(block) & mask);
}

} // namespace qndt

#endif // QN_DT_HASH_HPP
