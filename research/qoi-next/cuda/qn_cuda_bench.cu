// QOI Next CUDA decode prototype and benchmark (fixed 4:2:0 layouts, single slice,
// dict=none, LEFT prediction, baseline 16-sample blocks RUN/DIFF2/DIFF4/RAW).
//
// Pipeline (single-slice stream, full geometry W%32==0 and H even):
//   1. jump_init_kernel / jump_double_kernel: pointer-jumping tables over every
//      payload byte position; levels[k][i] is the position reached after 2^k
//      blocks from candidate position i (sentinel n_payload = end of stream).
//   2. rows_from_levels_kernel: group-row byte offsets from the jump tables.
//   3. decode_rows_kernel<NV12>: one thread per scan-group row; each thread walks
//      its row's blocks sequentially and applies LEFT prediction per chain.
//
// Alternative host-precomputed offsets (kernel-only decode measurement) skip 1-2.
#include <cuda_runtime.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "qn_fast_decode.hpp"

#define CUDA_CHECK(call)                                                                  \
    do {                                                                                  \
        cudaError_t err_ = (call);                                                        \
        if (err_ != cudaSuccess) {                                                        \
            std::fprintf(stderr, "CUDA error %d (%s) at %s:%d\n", (int)err_,              \
                         cudaGetErrorString(err_), __FILE__, __LINE__);                   \
            std::exit(2);                                                                 \
        }                                                                                 \
    } while (0)

// ---------------------------------------------------------------------------
// Device code
// ---------------------------------------------------------------------------
__device__ __forceinline__ void decode_block16(const uint8_t* __restrict__& p, uint8_t& left,
                                               uint8_t* out, unsigned* err) {
    const uint8_t tag = *p++;
    if (tag == 0x02u) {  // DIFF4: 8 payload bytes, low nibble first
        uint32_t w0, w1;
        memcpy(&w0, p, 4);
        memcpy(&w1, p + 4, 4);
        p += 8;
        unsigned acc = left;
#pragma unroll
        for (int i = 0; i < 8; ++i) {
            int v = (int)((w0 >> (4 * i)) & 0xFu);
            v = (v ^ 8) - 8;
            acc += (unsigned)v;
            out[i] = (uint8_t)acc;
        }
#pragma unroll
        for (int i = 0; i < 8; ++i) {
            int v = (int)((w1 >> (4 * i)) & 0xFu);
            v = (v ^ 8) - 8;
            acc += (unsigned)v;
            out[8 + i] = (uint8_t)acc;
        }
        left = (uint8_t)acc;
        return;
    }
    if (tag == 0x00u) {  // RUN
#pragma unroll
        for (int i = 0; i < 16; ++i) out[i] = left;
        return;
    }
    if (tag == 0x01u) {  // DIFF2: 4 payload bytes, 2 bits per sample
        uint32_t w;
        memcpy(&w, p, 4);
        p += 4;
        unsigned acc = left;
#pragma unroll
        for (int i = 0; i < 16; ++i) {
            int v = (int)((w >> (2 * i)) & 3u);
            if (v >= 2) v -= 4;
            acc += (unsigned)v;
            out[i] = (uint8_t)acc;
        }
        left = (uint8_t)acc;
        return;
    }
    if (tag == 0x03u) {  // RAW
        memcpy(out, p, 16);
        p += 16;
        left = out[15];
        return;
    }
    atomicAdd(err, 1u);
}

__device__ __forceinline__ void store16(uint8_t* dst, const uint8_t* src) {
    uint4 v;
    memcpy(&v, src, 16);
    *reinterpret_cast<uint4*>(dst) = v;
}

// One thread per scan-group row. roff holds byte offsets of row starts (groupRows+1).
template <bool NV12>
__global__ void decode_rows_kernel(const uint8_t* __restrict__ s, const uint32_t* __restrict__ roff,
                                   uint8_t* __restrict__ out, int W, int H, unsigned* err) {
    const int gy = blockIdx.x * blockDim.x + threadIdx.x;
    const int group_rows = H / 2;
    if (gy >= group_rows) return;
    const int groups_x = W / 32;
    const int cw = W / 2;
    const uint8_t* p = s + roff[gy];
    const uint8_t* const pend = s + roff[gy + 1];

    uint8_t lY0 = 0, lY1 = 0, lU = 0, lV = 0;
    const size_t ysize = (size_t)W * (size_t)H;
    const size_t csize = (size_t)cw * (size_t)group_rows;
    uint8_t* const up = out + ysize;
    uint8_t* const vp = up + csize;
    uint8_t* const row0 = out + (size_t)(2 * gy) * W;
    uint8_t* const row1 = row0 + W;
    uint8_t* const urow = NV12 ? up + (size_t)gy * cw * 2 : up + (size_t)gy * cw;
    uint8_t* const vrow = NV12 ? nullptr : vp + (size_t)gy * cw;

    for (int gx = 0; gx < groups_x; ++gx) {
        alignas(16) uint8_t vals[16];
        const int x0 = gx * 32;
        decode_block16(p, lY0, vals, err);
        store16(row0 + x0, vals);
        decode_block16(p, lY0, vals, err);
        store16(row0 + x0 + 16, vals);
        decode_block16(p, lY1, vals, err);
        store16(row1 + x0, vals);
        decode_block16(p, lY1, vals, err);
        store16(row1 + x0 + 16, vals);
        alignas(16) uint8_t ub[16], vb[16];
        decode_block16(p, lU, ub, err);
        decode_block16(p, lV, vb, err);
        if (NV12) {
            uint8_t* o = urow + gx * 32;
#pragma unroll
            for (int i = 0; i < 16; ++i) {
                o[2 * i] = ub[i];
                o[2 * i + 1] = vb[i];
            }
        } else {
            store16(urow + gx * 16, ub);
            store16(vrow + gx * 16, vb);
        }
    }
    if (p != pend) atomicAdd(err, 1u);
}

// Four independent LEFT chains per group row (Y top, Y bottom, U, V): one thread
// per chain walks the row's tags, skipping blocks of other chains, and decodes
// only its own blocks. chain = blockIdx.y? we encode chain in thread index.
template <bool NV12>
__global__ void decode_chains_kernel(const uint8_t* __restrict__ s, const uint32_t* __restrict__ roff,
                                     uint8_t* __restrict__ out, int W, int H, unsigned* err) {
    const int tid = blockIdx.x * blockDim.x + threadIdx.x;
    const int group_rows = H / 2;
    // Warps are chain-homogeneous: warp w handles chain (w & 3) for 32 rows, so
    // the "mine" branches and the slot sequence stay uniform inside each warp.
    const int warp = tid >> 5;
    const int chain = warp & 3;
    const int gy = ((warp >> 2) << 5) + (tid & 31);
    if (gy >= group_rows) return;
    const int groups_x = W / 32;
    const int cw = W / 2;
    const uint8_t* p = s + roff[gy];
    const uint8_t* const pend = s + roff[gy + 1];

    uint8_t left = 0;
    const size_t ysize = (size_t)W * (size_t)H;
    const size_t csize = (size_t)cw * (size_t)group_rows;
    uint8_t* const up = out + ysize;
    uint8_t* const vp = up + csize;
    uint8_t* const row0 = out + (size_t)(2 * gy) * W;
    uint8_t* const row1 = row0 + W;
    uint8_t* const urow = NV12 ? up + (size_t)gy * cw * 2 : up + (size_t)gy * cw;
    uint8_t* const vrow = NV12 ? nullptr : vp + (size_t)gy * cw;

    for (int gx = 0; gx < groups_x; ++gx) {
        // Block sequence in the stream: Y0a, Y0b, Y1a, Y1b, U, V.
#pragma unroll
        for (int slot = 0; slot < 6; ++slot) {
            const uint8_t tag = *p;
            int len;
            switch (tag) {
                case 0x00: len = 1; break;
                case 0x01: len = 5; break;
                case 0x02: len = 9; break;
                case 0x03: len = 17; break;
                default: atomicAdd(err, 1u); len = 1; break;
            }
            const bool mine = (chain == 0 && (slot == 0 || slot == 1)) ||
                              (chain == 1 && (slot == 2 || slot == 3)) ||
                              (chain == 2 && slot == 4) || (chain == 3 && slot == 5);
            if (!mine) { p += len; continue; }
            alignas(16) uint8_t vals[16];
            decode_block16(p, left, vals, err);
            const int x0 = gx * 32 + (slot == 1 || slot == 3 ? 16 : 0);
            if (chain == 0) store16(row0 + x0, vals);
            else if (chain == 1) store16(row1 + x0, vals);
            else if (chain == 2) {
                if (NV12) {
                    uint8_t* o = urow + gx * 32;
#pragma unroll
                    for (int i = 0; i < 16; ++i) o[2 * i] = vals[i];
                } else store16(urow + gx * 16, vals);
            } else {
                if (NV12) {
                    uint8_t* o = urow + gx * 32;
#pragma unroll
                    for (int i = 0; i < 16; ++i) o[2 * i + 1] = vals[i];
                } else store16(vrow + gx * 16, vals);
            }
        }
    }
    if (p != pend) atomicAdd(err, 1u);
}

// CTA per scan-group row: copy the row payload into shared memory, parse block
// offsets once, decode every block in parallel to a carry-free base vector, then
// apply the per-chain (Y top, Y bottom, U, V) LEFT carry and scatter to the planes.
// Base vectors are additive in the LEFT value (RAW is a reset), so the carry for a
// block is a scalar recurrence along its chain (RUN = 0-base ADD, DIFF = prefix ADD).
template <bool NV12>
__global__ void decode_cta_row_kernel(const uint8_t* __restrict__ s, const uint32_t* __restrict__ roff,
                                      uint8_t* __restrict__ out, int W, int H, int blocks_per_row,
                                      int sh_off_off, int sh_base_off, int sh_info_off, int sh_carry_off,
                                      unsigned* err) {
    extern __shared__ uint8_t smem[];
    const int gy = blockIdx.x;
    const int tid = threadIdx.x;
    const int nthreads = blockDim.x;
    const int groups_x = W / 32;
    const int group_rows = H / 2;
    const int cw = W / 2;
    const int row_start = (int)roff[gy];
    const int row_end = (int)roff[gy + 1];
    const int row_len = row_end - row_start;
    if (gy >= group_rows) return;

    uint8_t* sdata = smem;
    uint16_t* soff = reinterpret_cast<uint16_t*>(smem + sh_off_off);
    uint8_t* sbase = smem + sh_base_off;
    uint16_t* sinfo = reinterpret_cast<uint16_t*>(smem + sh_info_off);
    uint8_t* scarry = smem + sh_carry_off;

    // Phase 1: cooperative copy of the row payload into shared memory.
    for (int i = tid; i < row_len; i += nthreads) sdata[i] = s[row_start + i];
    __syncthreads();

    // Phase 2: sequential tag walk (thread 0) recording block offsets.
    if (tid == 0) {
        int pos = 0;
        bool ok = true;
        for (int b = 0; b < blocks_per_row; ++b) {
            soff[b] = (uint16_t)pos;
            if (pos >= row_len) { ok = false; break; }
            const uint8_t tag = sdata[pos];
            int len;
            switch (tag) {
                case 0: len = 1; break;
                case 1: len = 5; break;
                case 2: len = 9; break;
                case 3: len = 17; break;
                default: len = -1; break;
            }
            if (len < 0) { ok = false; break; }
            pos += len;
        }
        if (!ok || pos != row_len) atomicAdd(err, 1u);
    }
    __syncthreads();

    // Phase 3: block-local base decode (left = 0), parallel over all blocks.
    // Blocks are numbered in stream order: b = gx*6 + slot, slot 0..3 = Y TL,TR,BL,BR;
    // 4 = U, 5 = V.  Every block covers 16 samples (full geometry).
    for (int b = tid; b < blocks_per_row; b += nthreads) {
        const uint8_t* p = sdata + soff[b];
        uint8_t* dst = sbase + b * 16;
        const uint8_t tag = *p++;
        if (tag == 2) {  // DIFF4
            uint32_t w0, w1;
            memcpy(&w0, p, 4);
            memcpy(&w1, p + 4, 4);
            unsigned acc = 0;
#pragma unroll
            for (int i = 0; i < 8; ++i) {
                int v = (int)((w0 >> (4 * i)) & 0xFu);
                v = (v ^ 8) - 8;
                acc += (unsigned)v;
                dst[i] = (uint8_t)acc;
            }
#pragma unroll
            for (int i = 0; i < 8; ++i) {
                int v = (int)((w1 >> (4 * i)) & 0xFu);
                v = (v ^ 8) - 8;
                acc += (unsigned)v;
                dst[8 + i] = (uint8_t)acc;
            }
            sinfo[b] = (uint16_t)((acc & 0xFFu) | 0x100u);
        } else if (tag == 1) {  // DIFF2
            uint32_t w;
            memcpy(&w, p, 4);
            unsigned acc = 0;
#pragma unroll
            for (int i = 0; i < 16; ++i) {
                int v = (int)((w >> (2 * i)) & 3u);
                if (v >= 2) v -= 4;
                acc += (unsigned)v;
                dst[i] = (uint8_t)acc;
            }
            sinfo[b] = (uint16_t)((acc & 0xFFu) | 0x100u);
        } else if (tag == 0) {  // RUN: zero base + carry
#pragma unroll
            for (int i = 0; i < 16; ++i) dst[i] = 0;
            sinfo[b] = 0x100u;
        } else if (tag == 3) {  // RAW: absolute, resets the carry
            memcpy(dst, p, 16);
            sinfo[b] = (uint16_t)dst[15];
        } else {
            atomicAdd(err, 1u);
            sinfo[b] = 0;
        }
    }
    __syncthreads();

    // Phase 4: LEFT carry scan per chain (threads 0..3).
    if (tid < 4) {
        const int chain = tid;
        unsigned L = 0;
        for (int gx = 0; gx < groups_x; ++gx) {
            if (chain < 2) {
#pragma unroll
                for (int j = 0; j < 2; ++j) {
                    const int b = gx * 6 + chain * 2 + j;
                    scarry[b] = (uint8_t)L;
                    const uint16_t info = sinfo[b];
                    L = (info & 0x100u) ? ((L + (info & 0xFFu)) & 0xFFu) : (info & 0xFFu);
                }
            } else {
                const int b = gx * 6 + (chain == 2 ? 4 : 5);
                scarry[b] = (uint8_t)L;
                const uint16_t info = sinfo[b];
                L = (info & 0x100u) ? ((L + (info & 0xFFu)) & 0xFFu) : (info & 0xFFu);
            }
        }
    }
    __syncthreads();

    // Phase 5: add carry and scatter to the plane layout.
    const size_t ysize = (size_t)W * (size_t)group_rows * 2u;
    const size_t csize = (size_t)cw * (size_t)group_rows;
    uint8_t* const up = out + ysize;
    uint8_t* const vp = up + csize;
    uint8_t* const row0 = out + (size_t)(2 * gy) * W;
    uint8_t* const row1 = row0 + W;
    uint8_t* const urow = NV12 ? up + (size_t)gy * cw * 2u : up + (size_t)gy * cw;
    uint8_t* const vrow = NV12 ? nullptr : vp + (size_t)gy * cw;
    for (int b = tid; b < blocks_per_row; b += nthreads) {
        const int slot = b % 6;
        if (slot >= 4) continue;
        const int gx = b / 6;
        const int x0 = gx * 32 + ((slot & 1) ? 16 : 0);
        uint8_t* dst = (slot < 2 ? row0 : row1) + x0;
        const uint8_t carry = scarry[b];
        const uint16_t info = sinfo[b];
        uint8_t vals[16];
        if (info & 0x100u) {
#pragma unroll
            for (int i = 0; i < 16; ++i) vals[i] = (uint8_t)(sbase[b * 16 + i] + carry);
        } else {
            memcpy(vals, sbase + b * 16, 16);
        }
        uint4 v;
        memcpy(&v, vals, 16);
        *reinterpret_cast<uint4*>(dst) = v;
    }
    for (int gx = tid; gx < groups_x; gx += nthreads) {
        const int bu = gx * 6 + 4, bv = gx * 6 + 5;
        const uint8_t cu = scarry[bu], cv = scarry[bv];
        const uint16_t iu = sinfo[bu], iv = sinfo[bv];
        uint8_t uu[16], vv[16];
        if (iu & 0x100u) {
#pragma unroll
            for (int i = 0; i < 16; ++i) uu[i] = (uint8_t)(sbase[bu * 16 + i] + cu);
        } else memcpy(uu, sbase + bu * 16, 16);
        if (iv & 0x100u) {
#pragma unroll
            for (int i = 0; i < 16; ++i) vv[i] = (uint8_t)(sbase[bv * 16 + i] + cv);
        } else memcpy(vv, sbase + bv * 16, 16);
        if (NV12) {
            uint8_t* o = urow + gx * 32;
#pragma unroll
            for (int i = 0; i < 16; ++i) {
                o[2 * i] = uu[i];
                o[2 * i + 1] = vv[i];
            }
        } else {
            uint4 a, b2;
            memcpy(&a, uu, 16);
            memcpy(&b2, vv, 16);
            *reinterpret_cast<uint4*>(urow + gx * 16) = a;
            *reinterpret_cast<uint4*>(vrow + gx * 16) = b2;
        }
    }
}

// Pointer-jumping parse over every payload byte position.
__global__ void jump_init_kernel(const uint8_t* __restrict__ s, int32_t n_payload,
                                 int32_t* __restrict__ level) {
    const int32_t i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i > n_payload) return;
    if (i == n_payload) { level[i] = n_payload; return; }
    const uint8_t tag = s[32 + i];
    int32_t len = 0;
    if (tag == 0) len = 1;
    else if (tag == 1) len = 5;
    else if (tag == 2) len = 9;
    else if (tag == 3) len = 17;
    int32_t j = -1;
    if (len > 0) {
        j = i + len;
        if (j > n_payload) j = -1;
    }
    level[i] = j;
}

__global__ void jump_double_kernel(const int32_t* __restrict__ prev, int32_t* __restrict__ next,
                                   int32_t n_payload) {
    const int32_t i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i > n_payload) return;
    const int32_t j = prev[i];
    next[i] = (j < 0) ? -1 : prev[j];
}

// Compose the block-jump levels into one group-row jump for every candidate.
__global__ void rowjump_from_levels_kernel(const int32_t* __restrict__ levels, int32_t stride,
                                           int32_t blocks_per_row, int n_levels,
                                           int32_t* __restrict__ rowjump, int32_t n_payload) {
    const int32_t i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i > n_payload) return;
    int32_t idx = i;
    for (int k = n_levels - 1; k >= 0; --k) {
        if ((blocks_per_row >> k) & 1) idx = (idx < 0) ? -1 : levels[(size_t)k * stride + idx];
    }
    rowjump[i] = idx;
}

// Single-thread walk of the group-row chain: group_rows dependent lookups.
__global__ void walk_rows_kernel(const int32_t* __restrict__ rowjump, uint32_t* __restrict__ roff,
                                 int group_rows) {
    if (threadIdx.x != 0 || blockIdx.x != 0) return;
    int32_t idx = 0;
    for (int r = 0; r < group_rows; ++r) {
        roff[r] = (idx < 0) ? 0xFFFFFFFFu : (uint32_t)(32 + idx);
        idx = (idx < 0) ? -1 : rowjump[idx];
    }
    roff[group_rows] = (idx < 0) ? 0xFFFFFFFFu : (uint32_t)(32 + idx);
}

// --- Candidate-compacted parse: only positions whose byte is a valid baseline
// tag (0..3) with in-bounds payload stay in the jump graph (photo: 16.6%,
// win_img28: 35.7%), shrinking every doubling pass. map[i] = compact index or -1.
__global__ void compact_init_kernel(const uint8_t* __restrict__ s, int32_t n_payload,
                                    int32_t* __restrict__ map, int32_t* __restrict__ list,
                                    int32_t* __restrict__ count) {
    const int32_t i = blockIdx.x * blockDim.x + threadIdx.x;
    bool valid = false;
    int32_t len = 0;
    if (i < n_payload) {
        const uint8_t tag = s[32 + i];
        if (tag == 0) len = 1;
        else if (tag == 1) len = 5;
        else if (tag == 2) len = 9;
        else if (tag == 3) len = 17;
        valid = (len > 0) && (i + len <= n_payload);
    }
    const unsigned mask = __ballot_sync(0xffffffffu, valid);
    const int lane = threadIdx.x & 31;
    const int leader = mask ? (__ffs((int)mask) - 1) : 0;
    int base = 0;
    if (lane == leader) base = atomicAdd(count, __popc(mask));
    base = __shfl_sync(0xffffffffu, base, leader);
    if (i < n_payload) {
        if (valid) {
            const int idx = base + __popc(mask & ((1u << lane) - 1u));
            map[i] = idx;
            list[idx] = i;
        } else {
            map[i] = -1;
        }
    }
}

__global__ void compact_jump_kernel(const uint8_t* __restrict__ s, int32_t n_payload,
                                    const int32_t* __restrict__ list, const int32_t* __restrict__ map,
                                    int32_t* __restrict__ level, int32_t m) {
    const int32_t k = blockIdx.x * blockDim.x + threadIdx.x;
    if (k > m) return;
    if (k == m) { level[k] = m; return; }
    const int32_t p = list[k];
    const uint8_t tag = s[32 + p];
    int32_t len = 0;
    if (tag == 0) len = 1;
    else if (tag == 1) len = 5;
    else if (tag == 2) len = 9;
    else if (tag == 3) len = 17;
    const int32_t j = p + len;
    if (len == 0 || j > n_payload) level[k] = -1;
    else if (j == n_payload) level[k] = m;
    else level[k] = map[j];
}

__global__ void rowjump_compact_kernel(const int32_t* __restrict__ levels, int32_t stride,
                                       int32_t blocks_per_row, int n_levels,
                                       int32_t* __restrict__ rowjump, int32_t m) {
    const int32_t k = blockIdx.x * blockDim.x + threadIdx.x;
    if (k > m) return;
    int32_t idx = k;
    for (int j = n_levels - 1; j >= 0; --j) {
        if ((blocks_per_row >> j) & 1) idx = (idx < 0) ? -1 : levels[(size_t)j * stride + idx];
    }
    rowjump[k] = idx;
}

__global__ void walk_compact_kernel(const int32_t* __restrict__ list, const int32_t* __restrict__ map,
                                    const int32_t* __restrict__ rowjump, uint32_t* __restrict__ roff,
                                    int group_rows, int32_t m, uint32_t stream_size) {
    if (threadIdx.x != 0 || blockIdx.x != 0) return;
    int32_t idx = map[0];
    for (int r = 0; r < group_rows; ++r) {
        roff[r] = (idx < 0 || idx >= m) ? 0xFFFFFFFFu : (uint32_t)(32 + list[idx]);
        idx = (idx < 0 || idx > m) ? -1 : rowjump[idx];
    }
    roff[group_rows] = (idx == m) ? stream_size : 0xFFFFFFFFu;
}

// ---------------------------------------------------------------------------
// Host helpers
// ---------------------------------------------------------------------------
namespace {

struct SampleStats {
    double median = 0, min = 0, p95 = 0, max = 0;
};

SampleStats summarize(std::vector<double> v) {
    SampleStats s;
    if (v.empty()) return s;
    std::sort(v.begin(), v.end());
    const size_t n = v.size();
    s.median = (n & 1) ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
    s.min = v.front();
    s.max = v.back();
    const double idx = 0.95 * (double)(n - 1);
    const size_t lo = (size_t)idx;
    const size_t hi = lo + 1 < n ? lo + 1 : lo;
    s.p95 = v[lo] + (v[hi] - v[lo]) * (idx - (double)lo);
    return s;
}

double now_us() {
    using namespace std::chrono;
    return duration<double, std::micro>(steady_clock::now().time_since_epoch()).count();
}

std::vector<uint8_t> read_file(const std::string& path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) { std::fprintf(stderr, "cannot read %s\n", path.c_str()); std::exit(2); }
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

uint32_t read_u32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

struct ScenarioResult {
    std::string id;
    uint32_t w = 0, h = 0;
    bool nv12 = true;
    size_t raw_bytes = 0, stream_bytes = 0;
    double bpp = 0;
    int group_rows = 0, blocks_per_row = 0, blocks_total = 0;
    bool verify_ok = false;
    uint64_t mismatches = 0;
    std::vector<std::string> ops;        // name list
    std::vector<SampleStats> us;         // per-call microseconds
    std::vector<int> inner_used;
};

template <class F>
std::vector<double> time_cuda_us(F&& fn, int warmup, int samples, int inner) {
    for (int i = 0; i < warmup; ++i) fn();
    CUDA_CHECK(cudaDeviceSynchronize());
    cudaEvent_t a, b;
    CUDA_CHECK(cudaEventCreate(&a));
    CUDA_CHECK(cudaEventCreate(&b));
    std::vector<double> out;
    for (int s = 0; s < samples; ++s) {
        CUDA_CHECK(cudaEventRecord(a));
        for (int i = 0; i < inner; ++i) fn();
        CUDA_CHECK(cudaEventRecord(b));
        CUDA_CHECK(cudaEventSynchronize(b));
        float ms = 0;
        CUDA_CHECK(cudaEventElapsedTime(&ms, a, b));
        out.push_back((double)ms * 1000.0 / (double)inner);
    }
    CUDA_CHECK(cudaEventDestroy(a));
    CUDA_CHECK(cudaEventDestroy(b));
    return out;
}

template <class F>
std::vector<double> time_wall_us(F&& fn, int warmup, int samples, int inner) {
    for (int i = 0; i < warmup; ++i) fn();
    std::vector<double> out;
    for (int s = 0; s < samples; ++s) {
        const double t0 = now_us();
        for (int i = 0; i < inner; ++i) fn();
        out.push_back((now_us() - t0) / (double)inner);
    }
    return out;
}

std::string jnum(double v) {
    char b[64];
    std::snprintf(b, sizeof b, "%.3f", v);
    return b;
}

}  // namespace

int main(int argc, char** argv) {
    std::string data_dir = "bin/qoi-next-research/cuda/data";
    std::string out_path = "research/qoi-next/cuda/results/cuda_bench.json";
    std::string only;
    int samples = 25, warmup = 3;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--data-dir" && i + 1 < argc) data_dir = argv[++i];
        else if (a == "--out" && i + 1 < argc) out_path = argv[++i];
        else if (a == "--samples" && i + 1 < argc) samples = std::atoi(argv[++i]);
        else if (a == "--warmup" && i + 1 < argc) warmup = std::atoi(argv[++i]);
        else if (a == "--only" && i + 1 < argc) only = argv[++i];
        else { std::fprintf(stderr, "unknown argument %s\n", a.c_str()); return 2; }
    }

    int drv = 0, rt = 0, dev_count = 0;
    CUDA_CHECK(cudaDriverGetVersion(&drv));
    CUDA_CHECK(cudaRuntimeGetVersion(&rt));
    CUDA_CHECK(cudaGetDeviceCount(&dev_count));
    CUDA_CHECK(cudaSetDevice(0));
    cudaDeviceProp prop;
    CUDA_CHECK(cudaGetDeviceProperties(&prop, 0));
    size_t free_mem = 0, total_mem = 0;
    CUDA_CHECK(cudaMemGetInfo(&free_mem, &total_mem));
    std::printf("device: %s sm_%d%d SMs=%d driver=%d runtime=%d free=%zu total=%zu\n", prop.name,
                prop.major, prop.minor, prop.multiProcessorCount, drv, rt, free_mem, total_mem);
    std::printf("compiler: %s\n", __VERSION__);

    struct ScenarioSpec { const char* name; const char* layout; uint32_t w, h; };
    const ScenarioSpec specs[4] = {
        {"photo", "nv12", 1024, 1024}, {"photo", "i420", 1024, 1024},
        {"win_img28", "nv12", 3840, 2400}, {"win_img28", "i420", 3840, 2400},
    };

    std::vector<ScenarioResult> results;
    for (const ScenarioSpec& sp : specs) {
        const std::string id = std::string(sp.name) + "/" + sp.layout;
        if (!only.empty() && only.find(id) == std::string::npos) continue;
        const std::string base = data_dir + "/" + sp.name + "_" + sp.layout;
        const std::vector<uint8_t> raw = read_file(base + ".raw");
        const std::vector<uint8_t> stream = read_file(base + ".qn");
        ScenarioResult R;
        R.id = id; R.w = sp.w; R.h = sp.h; R.nv12 = std::strcmp(sp.layout, "nv12") == 0;
        R.raw_bytes = raw.size(); R.stream_bytes = stream.size();
        R.bpp = 8.0 * (double)stream.size() / ((double)sp.w * (double)sp.h);
        R.group_rows = (int)sp.h / 2;
        R.blocks_per_row = (int)(sp.w / 32) * 6;
        R.blocks_total = R.group_rows * R.blocks_per_row;

        // Validate the frozen fixed-layout header: YUV 4:2:0, alpha=0, dict=none,
        // diff2=1, LEFT, no long-match/tag-group, single slice.
        if (stream.size() < 32 || std::memcmp(stream.data(), "QNXT", 4) != 0 || stream[4] != 1 ||
            stream[5] != 1 || stream[6] != 2 || stream[7] != 0 || read_u32(stream.data() + 8) != sp.w ||
            read_u32(stream.data() + 12) != sp.h || read_u32(stream.data() + 16) != 4 ||
            stream[20] != 0 || stream[21] != 0 || stream[22] != 0 || stream[23] != 0 ||
            read_u32(stream.data() + 28) != 0 || read_u32(stream.data() + 24) != (uint32_t)R.blocks_total) {
            std::fprintf(stderr, "header validation failed for %s\n", id.c_str());
            return 2;
        }
        if ((sp.w % 32) != 0 || (sp.h % 2) != 0) { std::fprintf(stderr, "unsupported geometry\n"); return 2; }

        // Pinned host buffers for realistic H2D/D2H bandwidth (pageable copies are
        // WDDM-staged and several times slower).
        uint8_t* p_stream = nullptr;
        uint8_t* p_raw = nullptr;
        uint8_t* p_out = nullptr;
        CUDA_CHECK(cudaHostAlloc(&p_stream, stream.size(), cudaHostAllocDefault));
        CUDA_CHECK(cudaHostAlloc(&p_raw, raw.size(), cudaHostAllocDefault));
        CUDA_CHECK(cudaHostAlloc(&p_out, raw.size(), cudaHostAllocDefault));
        std::memcpy(p_stream, stream.data(), stream.size());
        std::memcpy(p_raw, raw.data(), raw.size());
        std::memset(p_out, 0xCC, raw.size());
        auto cpu_decode_pinned = [&]() -> int {
            if (R.nv12) return qnfast::decode_nv12(stream.data(), stream.size(), p_out, raw.size(), sp.w, sp.h, qnfast::UNPACK_SIMD, qnfast::DICT_NONE);
            return qnfast::decode_i420(stream.data(), stream.size(), p_out, raw.size(), sp.w, sp.h, qnfast::UNPACK_SIMD, qnfast::DICT_NONE);
        };
        if (cpu_decode_pinned() != qnfast::DEC_OK || std::memcmp(p_out, raw.data(), raw.size()) != 0) {
            std::fprintf(stderr, "pinned CPU fastpath verify failed for %s\n", id.c_str());
            return 2;
        }

        // ---- CPU fastpath reference (same fastpath header as the CPU report) ----
        std::vector<uint8_t> cpu_out(raw.size(), 0xCCu);
        auto cpu_decode = [&]() -> int {
            if (R.nv12) return qnfast::decode_nv12(stream.data(), stream.size(), cpu_out.data(), cpu_out.size(), sp.w, sp.h, qnfast::UNPACK_SIMD, qnfast::DICT_NONE);
            return qnfast::decode_i420(stream.data(), stream.size(), cpu_out.data(), cpu_out.size(), sp.w, sp.h, qnfast::UNPACK_SIMD, qnfast::DICT_NONE);
        };
        if (cpu_decode() != qnfast::DEC_OK || std::memcmp(cpu_out.data(), raw.data(), raw.size()) != 0) {
            std::fprintf(stderr, "CPU fastpath verify failed for %s\n", id.c_str());
            return 2;
        }
        {
            const std::vector<double> v = time_wall_us([&]() { cpu_decode(); }, warmup, samples, 3);
            R.ops.push_back("cpu_fastpath_simd_none"); R.us.push_back(summarize(v)); R.inner_used.push_back(3);
        }
        // scalar CPU reference as well (diagnostic)
        {
            auto cpu_scalar = [&]() -> int {
                if (R.nv12) return qnfast::decode_nv12(stream.data(), stream.size(), cpu_out.data(), cpu_out.size(), sp.w, sp.h, qnfast::UNPACK_SCALAR, qnfast::DICT_NONE);
                return qnfast::decode_i420(stream.data(), stream.size(), cpu_out.data(), cpu_out.size(), sp.w, sp.h, qnfast::UNPACK_SCALAR, qnfast::DICT_NONE);
            };
            if (cpu_scalar() != qnfast::DEC_OK) { std::fprintf(stderr, "CPU scalar failed\n"); return 2; }
            const std::vector<double> v = time_wall_us([&]() { cpu_scalar(); }, warmup, samples, 1);
            R.ops.push_back("cpu_fastpath_scalar_none"); R.us.push_back(summarize(v)); R.inner_used.push_back(1);
        }

        // ---- Host-side group-row offset parse (sequential tag walk) ----
        std::vector<uint32_t> h_roff(R.group_rows + 1);
        auto host_parse = [&]() -> bool {
            size_t pos = 32;
            for (int gy = 0; gy < R.group_rows; ++gy) {
                h_roff[gy] = (uint32_t)pos;
                for (int b = 0; b < R.blocks_per_row; ++b) {
                    if (pos >= stream.size()) return false;
                    const uint8_t tag = stream[pos];
                    pos += tag == 0 ? 1 : tag == 1 ? 5 : tag == 2 ? 9 : tag == 3 ? 17 : 0;
                    if (tag > 3) return false;
                }
            }
            h_roff[R.group_rows] = (uint32_t)pos;
            return pos == stream.size();
        };
        if (!host_parse()) { std::fprintf(stderr, "host row parse failed for %s\n", id.c_str()); return 2; }
        {
            const std::vector<double> v = time_wall_us([&]() { host_parse(); }, warmup, samples, 5);
            R.ops.push_back("host_row_parse"); R.us.push_back(summarize(v)); R.inner_used.push_back(5);
        }

        // ---- GPU workspace ----
        const int32_t n_payload = (int32_t)(stream.size() - 32);
        const int32_t stride = n_payload + 1;
        int n_levels = 0;
        while ((R.blocks_per_row >> n_levels) != 0) ++n_levels;
        uint8_t* d_stream = nullptr;
        uint8_t* d_out = nullptr;
        uint32_t* d_roff = nullptr;
        int32_t* d_levels = nullptr;
        int32_t* d_rowjump = nullptr;
        int32_t* d_map = nullptr;
        int32_t* d_list = nullptr;
        int32_t* d_count = nullptr;
        unsigned* d_err = nullptr;
        CUDA_CHECK(cudaMalloc(&d_stream, stream.size()));
        CUDA_CHECK(cudaMalloc(&d_out, raw.size()));
        CUDA_CHECK(cudaMalloc(&d_roff, (R.group_rows + 1) * sizeof(uint32_t)));
        CUDA_CHECK(cudaMalloc(&d_levels, (size_t)n_levels * stride * sizeof(int32_t)));
        CUDA_CHECK(cudaMalloc(&d_rowjump, (size_t)stride * sizeof(int32_t)));
        CUDA_CHECK(cudaMalloc(&d_map, (size_t)stride * sizeof(int32_t)));
        CUDA_CHECK(cudaMalloc(&d_list, (size_t)stride * sizeof(int32_t)));
        CUDA_CHECK(cudaMalloc(&d_count, sizeof(int32_t)));
        CUDA_CHECK(cudaMalloc(&d_err, sizeof(unsigned)));
        CUDA_CHECK(cudaMemset(d_err, 0, sizeof(unsigned)));
        CUDA_CHECK(cudaMemcpy(d_stream, stream.data(), stream.size(), cudaMemcpyHostToDevice));

        const int kBlock = 128;          // jump-table kernels (bandwidth bound)
        const int kDecBlock = 32;        // decoder kernels: 32 threads/CTA spreads small grids over more SMs
        auto launch_init = [&]() {
            const int grid = (int)((stride + kBlock - 1) / kBlock);
            jump_init_kernel<<<grid, kBlock>>>(d_stream, n_payload, d_levels);
        };
        auto launch_double = [&](int k) {
            const int grid = (int)((stride + kBlock - 1) / kBlock);
            jump_double_kernel<<<grid, kBlock>>>(d_levels + (size_t)(k - 1) * stride,
                                                  d_levels + (size_t)k * stride, n_payload);
        };
        auto launch_rows = [&]() {
            const int grid = (int)((stride + kBlock - 1) / kBlock);
            rowjump_from_levels_kernel<<<grid, kBlock>>>(d_levels, stride, R.blocks_per_row, n_levels, d_rowjump, n_payload);
            walk_rows_kernel<<<1, 1>>>(d_rowjump, d_roff, R.group_rows);
        };
        auto launch_decode_rows = [&]() {
            const int grid = (R.group_rows + kDecBlock - 1) / kDecBlock;
            if (R.nv12) decode_rows_kernel<true><<<grid, kDecBlock>>>(d_stream, d_roff, d_out, (int)sp.w, (int)sp.h, d_err);
            else decode_rows_kernel<false><<<grid, kDecBlock>>>(d_stream, d_roff, d_out, (int)sp.w, (int)sp.h, d_err);
        };
        auto launch_decode_chains = [&]() {
            const int warps_per_chain = (R.group_rows + 31) / 32;
            const int threads = 4 * warps_per_chain * 32;
            const int grid = threads / kDecBlock;
            if (R.nv12) decode_chains_kernel<true><<<grid, kDecBlock>>>(d_stream, d_roff, d_out, (int)sp.w, (int)sp.h, d_err);
            else decode_chains_kernel<false><<<grid, kDecBlock>>>(d_stream, d_roff, d_out, (int)sp.w, (int)sp.h, d_err);
        };
        // CTA-per-row variant: dynamic shared memory layout.
        auto cta_smem_layout = [&](int& off_off, int& base_off, int& info_off, int& carry_off, int& total) {
            const int max_row = R.blocks_per_row * 17;
            auto align16 = [](int v) { return (v + 15) & ~15; };
            off_off = align16(max_row);
            base_off = align16(off_off + R.blocks_per_row * 2);
            info_off = align16(base_off + R.blocks_per_row * 16);
            carry_off = align16(info_off + R.blocks_per_row * 2);
            total = align16(carry_off + R.blocks_per_row);
        };
        int cta_off = 0, cta_base = 0, cta_info = 0, cta_carry = 0, cta_smem = 0;
        cta_smem_layout(cta_off, cta_base, cta_info, cta_carry, cta_smem);
        auto launch_decode_cta = [&]() {
            const int nthreads = (sp.w >= 3000) ? 256 : 128;
            if (R.nv12)
                decode_cta_row_kernel<true><<<R.group_rows, nthreads, cta_smem>>>(d_stream, d_roff, d_out, (int)sp.w, (int)sp.h, R.blocks_per_row, cta_off, cta_base, cta_info, cta_carry, d_err);
            else
                decode_cta_row_kernel<false><<<R.group_rows, nthreads, cta_smem>>>(d_stream, d_roff, d_out, (int)sp.w, (int)sp.h, R.blocks_per_row, cta_off, cta_base, cta_info, cta_carry, d_err);
        };
        auto launch_gpu_parse = [&]() {
            launch_init();
            for (int k = 1; k < n_levels; ++k) launch_double(k);
            launch_rows();
        };
        int32_t h_M = 0;
        auto launch_compact_init = [&]() {
            CUDA_CHECK(cudaMemsetAsync(d_count, 0, sizeof(int32_t)));
            const int grid = (int)((n_payload + 255) / 256);
            compact_init_kernel<<<grid, 256>>>(d_stream, n_payload, d_map, d_list, d_count);
            CUDA_CHECK(cudaMemcpyAsync(&h_M, d_count, sizeof(int32_t), cudaMemcpyDeviceToHost));
            CUDA_CHECK(cudaStreamSynchronize(0));
        };
        auto launch_compact_transition = [&]() {
            const int grid = (int)((h_M + 1 + 255) / 256);
            compact_jump_kernel<<<grid, 256>>>(d_stream, n_payload, d_list, d_map, d_levels, h_M);
        };
        auto launch_compact_doubles = [&]() {
            const int grid = (int)((h_M + 1 + 255) / 256);
            for (int k = 1; k < n_levels; ++k)
                jump_double_kernel<<<grid, 256>>>(d_levels + (size_t)(k - 1) * stride, d_levels + (size_t)k * stride, h_M);
        };
        auto launch_compact_rowjump = [&]() {
            const int grid = (int)((h_M + 1 + 255) / 256);
            rowjump_compact_kernel<<<grid, 256>>>(d_levels, stride, R.blocks_per_row, n_levels, d_rowjump, h_M);
        };
        auto launch_compact_walk = [&]() {
            walk_compact_kernel<<<1, 1>>>(d_list, d_map, d_rowjump, d_roff, R.group_rows, h_M, (uint32_t)stream.size());
        };
        auto launch_gpu_parse_compact = [&]() {
            launch_compact_init();
            launch_compact_transition();
            launch_compact_doubles();
            launch_compact_rowjump();
            launch_compact_walk();
        };

        // ---- Correctness: full GPU-only pipeline (parser + row decoder) ----
        {
            launch_gpu_parse();
            CUDA_CHECK(cudaDeviceSynchronize());
            {
                std::vector<uint32_t> gr(R.group_rows + 1);
                CUDA_CHECK(cudaMemcpy(gr.data(), d_roff, gr.size() * sizeof(uint32_t), cudaMemcpyDeviceToHost));
                int bad_off = -1;
                for (int i = 0; i <= R.group_rows; ++i) if (gr[i] != h_roff[i]) { bad_off = i; break; }
                if (bad_off >= 0) {
                    std::fprintf(stderr, "gpu roff mismatch %s at %d: gpu=%u host=%u (gpu prev=%d host prev=%d gpu next=%d host next=%d)\n", id.c_str(), bad_off, gr[bad_off], h_roff[bad_off], bad_off ? (int)gr[bad_off-1] : -1, bad_off ? (int)h_roff[bad_off-1] : -1, bad_off < R.group_rows ? (int)gr[bad_off+1] : -1, bad_off < R.group_rows ? (int)h_roff[bad_off+1] : -1);
                }
            }
            launch_decode_rows();
            CUDA_CHECK(cudaDeviceSynchronize());
            CUDA_CHECK(cudaGetLastError());
            unsigned herr = 0;
            CUDA_CHECK(cudaMemcpy(&herr, d_err, sizeof(unsigned), cudaMemcpyDeviceToHost));
            std::vector<uint8_t> gpu_out(raw.size(), 0xAAu);
            CUDA_CHECK(cudaMemcpy(gpu_out.data(), d_out, raw.size(), cudaMemcpyDeviceToHost));
            size_t mism = 0;
            for (size_t i = 0; i < raw.size(); ++i) if (gpu_out[i] != raw[i]) ++mism;
            R.mismatches = mism;
            R.verify_ok = (mism == 0 && herr == 0);
            if (!R.verify_ok) std::fprintf(stderr, "GPU verify FAILED for %s err=%u mism=%zu\n", id.c_str(), herr, mism);
            // Also verify the host-offset driven decode and chain variant.
            CUDA_CHECK(cudaMemset(d_err, 0, sizeof(unsigned)));
            CUDA_CHECK(cudaMemcpy(d_roff, h_roff.data(), h_roff.size() * sizeof(uint32_t), cudaMemcpyHostToDevice));
            launch_decode_rows();
            CUDA_CHECK(cudaDeviceSynchronize());
            CUDA_CHECK(cudaMemcpy(&herr, d_err, sizeof(unsigned), cudaMemcpyDeviceToHost));
            std::fill(gpu_out.begin(), gpu_out.end(), 0x55u);
            CUDA_CHECK(cudaMemcpy(gpu_out.data(), d_out, raw.size(), cudaMemcpyDeviceToHost));
            mism = 0;
            for (size_t i = 0; i < raw.size(); ++i) if (gpu_out[i] != raw[i]) ++mism;
            if (mism != 0 || herr != 0) { std::fprintf(stderr, "host-offset rows verify FAILED %s err=%u mism=%zu\n", id.c_str(), herr, mism); R.verify_ok = false; }
            std::fill(gpu_out.begin(), gpu_out.end(), 0x77u);
            CUDA_CHECK(cudaMemset(d_err, 0, sizeof(unsigned)));
            launch_decode_chains();
            CUDA_CHECK(cudaDeviceSynchronize());
            CUDA_CHECK(cudaMemcpy(&herr, d_err, sizeof(unsigned), cudaMemcpyDeviceToHost));
            CUDA_CHECK(cudaMemcpy(gpu_out.data(), d_out, raw.size(), cudaMemcpyDeviceToHost));
            mism = 0;
            for (size_t i = 0; i < raw.size(); ++i) if (gpu_out[i] != raw[i]) ++mism;
            if (mism != 0 || herr != 0) { std::fprintf(stderr, "chain verify FAILED %s err=%u mism=%zu\n", id.c_str(), herr, mism); R.verify_ok = false; }
            std::fill(gpu_out.begin(), gpu_out.end(), 0x33u);
            CUDA_CHECK(cudaMemset(d_err, 0, sizeof(unsigned)));
            launch_decode_cta();
            CUDA_CHECK(cudaDeviceSynchronize());
            CUDA_CHECK(cudaMemcpy(&herr, d_err, sizeof(unsigned), cudaMemcpyDeviceToHost));
            CUDA_CHECK(cudaMemcpy(gpu_out.data(), d_out, raw.size(), cudaMemcpyDeviceToHost));
            mism = 0;
            for (size_t i = 0; i < raw.size(); ++i) if (gpu_out[i] != raw[i]) ++mism;
            if (mism != 0 || herr != 0) { std::fprintf(stderr, "cta verify FAILED %s err=%u mism=%zu\n", id.c_str(), herr, mism); R.verify_ok = false; }
            // Compacted GPU parse + CTA decode.
            CUDA_CHECK(cudaMemset(d_err, 0, sizeof(unsigned)));
            launch_gpu_parse_compact();
            {
                std::vector<uint32_t> gr(R.group_rows + 1);
                CUDA_CHECK(cudaMemcpy(gr.data(), d_roff, gr.size() * sizeof(uint32_t), cudaMemcpyDeviceToHost));
                int bad_off = -1;
                for (int i = 0; i <= R.group_rows; ++i) if (gr[i] != h_roff[i]) { bad_off = i; break; }
                if (bad_off >= 0) { std::fprintf(stderr, "compact roff mismatch %s at %d: gpu=%u host=%u M=%d\n", id.c_str(), bad_off, gr[bad_off], h_roff[bad_off], h_M); R.verify_ok = false; }
            }
            launch_decode_cta();
            CUDA_CHECK(cudaDeviceSynchronize());
            CUDA_CHECK(cudaMemcpy(&herr, d_err, sizeof(unsigned), cudaMemcpyDeviceToHost));
            std::fill(gpu_out.begin(), gpu_out.end(), 0x44u);
            CUDA_CHECK(cudaMemcpy(gpu_out.data(), d_out, raw.size(), cudaMemcpyDeviceToHost));
            mism = 0;
            for (size_t i = 0; i < raw.size(); ++i) if (gpu_out[i] != raw[i]) ++mism;
            if (mism != 0 || herr != 0) { std::fprintf(stderr, "compact parse + cta verify FAILED %s err=%u mism=%zu\n", id.c_str(), herr, mism); R.verify_ok = false; }
        }

        // Restore the GPU-parsed roff for the measurements below.
        CUDA_CHECK(cudaMemset(d_err, 0, sizeof(unsigned)));
        launch_gpu_parse();

        // ---- Timings ----
        const int inner_k = (sp.w >= 3000) ? 2 : 10;  // kernel-only inner repeats per event pair
        // 1. kernel-only: row decoder with precomputed offsets, stream already in VRAM
        {
            const std::vector<double> v = time_cuda_us([&]() { launch_decode_rows(); }, warmup, samples, inner_k);
            R.ops.push_back("kernel_decode_rows"); R.us.push_back(summarize(v)); R.inner_used.push_back(inner_k);
        }
        // 2. kernel-only: chain-parallel decoder (4 threads per group row)
        {
            const std::vector<double> v = time_cuda_us([&]() { launch_decode_chains(); }, warmup, samples, inner_k);
            R.ops.push_back("kernel_decode_chains"); R.us.push_back(summarize(v)); R.inner_used.push_back(inner_k);
        }
        // 2b. kernel-only: CTA-per-row decoder (shared-memory parse, block-parallel)
        {
            const std::vector<double> v = time_cuda_us([&]() { launch_decode_cta(); }, warmup, samples, inner_k);
            R.ops.push_back("kernel_decode_cta_row"); R.us.push_back(summarize(v)); R.inner_used.push_back(inner_k);
        }
        // 3. GPU parse only (init + doubling + row offsets)
        {
            const std::vector<double> v = time_cuda_us([&]() { launch_gpu_parse(); }, warmup, samples, inner_k);
            R.ops.push_back("gpu_parse_levels_rows"); R.us.push_back(summarize(v)); R.inner_used.push_back(inner_k);
        }
        // 3b. parse components
        {
            const std::vector<double> v = time_cuda_us([&]() { launch_init(); }, warmup, samples, inner_k);
            R.ops.push_back("gpu_parse_init"); R.us.push_back(summarize(v)); R.inner_used.push_back(inner_k);
        }
        {
            const std::vector<double> v = time_cuda_us([&]() { for (int k = 1; k < n_levels; ++k) launch_double(k); }, warmup, samples, inner_k);
            R.ops.push_back("gpu_parse_doubles"); R.us.push_back(summarize(v)); R.inner_used.push_back(inner_k);
        }
        {
            const int grid = (int)((stride + kBlock - 1) / kBlock);
            const std::vector<double> v = time_cuda_us([&]() { rowjump_from_levels_kernel<<<grid, kBlock>>>(d_levels, stride, R.blocks_per_row, n_levels, d_rowjump, n_payload); }, warmup, samples, inner_k);
            R.ops.push_back("gpu_parse_rowjump_compose"); R.us.push_back(summarize(v)); R.inner_used.push_back(inner_k);
        }
        {
            const std::vector<double> v = time_cuda_us([&]() { walk_rows_kernel<<<1, 1>>>(d_rowjump, d_roff, R.group_rows); }, warmup, samples, inner_k);
            R.ops.push_back("gpu_parse_walk_rows"); R.us.push_back(summarize(v)); R.inner_used.push_back(inner_k);
        }
        // 3c. compacted parse timings (init includes the one host sync to read M)
        {
            launch_compact_init();  // establish h_M for the following sub-ops
            const std::vector<double> v = time_cuda_us([&]() { launch_compact_init(); }, warmup, samples, inner_k);
            R.ops.push_back("gpu_parse_compact_init"); R.us.push_back(summarize(v)); R.inner_used.push_back(inner_k);
            const std::vector<double> v2 = time_cuda_us([&]() { launch_compact_transition(); }, warmup, samples, inner_k);
            R.ops.push_back("gpu_parse_compact_transition"); R.us.push_back(summarize(v2)); R.inner_used.push_back(inner_k);
            const std::vector<double> v3 = time_cuda_us([&]() { launch_compact_doubles(); }, warmup, samples, inner_k);
            R.ops.push_back("gpu_parse_compact_doubles"); R.us.push_back(summarize(v3)); R.inner_used.push_back(inner_k);
            const std::vector<double> v4 = time_cuda_us([&]() { launch_compact_rowjump(); }, warmup, samples, inner_k);
            R.ops.push_back("gpu_parse_compact_rowjump"); R.us.push_back(summarize(v4)); R.inner_used.push_back(inner_k);
            const std::vector<double> v5 = time_cuda_us([&]() { launch_compact_walk(); }, warmup, samples, inner_k);
            R.ops.push_back("gpu_parse_compact_walk"); R.us.push_back(summarize(v5)); R.inner_used.push_back(inner_k);
            const std::vector<double> v6 = time_cuda_us([&]() { launch_gpu_parse_compact(); }, warmup, samples, inner_k);
            R.ops.push_back("gpu_parse_compact_total"); R.us.push_back(summarize(v6)); R.inner_used.push_back(inner_k);
            const std::vector<double> v7 = time_cuda_us([&]() { launch_gpu_parse_compact(); launch_decode_cta(); }, warmup, samples, inner_k);
            R.ops.push_back("gpu_parse_compact_plus_cta"); R.us.push_back(summarize(v7)); R.inner_used.push_back(inner_k);
            const std::vector<double> v8 = time_cuda_us([&]() { launch_gpu_parse_compact(); launch_decode_chains(); }, warmup, samples, inner_k);
            R.ops.push_back("gpu_parse_compact_plus_chains"); R.us.push_back(summarize(v8)); R.inner_used.push_back(inner_k);
        }
        // 4. GPU parse + row decode (single-slice, GPU-only)
        {
            const std::vector<double> v = time_cuda_us([&]() { launch_gpu_parse(); launch_decode_rows(); }, warmup, samples, inner_k);
            R.ops.push_back("gpu_parse_plus_decode_rows"); R.us.push_back(summarize(v)); R.inner_used.push_back(inner_k);
        }
        // 4b. GPU parse + CTA row decode
        {
            const std::vector<double> v = time_cuda_us([&]() { launch_gpu_parse(); launch_decode_cta(); }, warmup, samples, inner_k);
            R.ops.push_back("gpu_parse_plus_decode_cta_row"); R.us.push_back(summarize(v)); R.inner_used.push_back(inner_k);
        }
        // 5. GPU parse + chain decode
        {
            const std::vector<double> v = time_cuda_us([&]() { launch_gpu_parse(); launch_decode_chains(); }, warmup, samples, inner_k);
            R.ops.push_back("gpu_parse_plus_decode_chains"); R.us.push_back(summarize(v)); R.inner_used.push_back(inner_k);
        }
        // 6. H2D stream upload only
        {
            const std::vector<double> v = time_cuda_us([&]() { CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream.size(), cudaMemcpyHostToDevice)); }, warmup, samples, 1);
            R.ops.push_back("h2d_stream"); R.us.push_back(summarize(v)); R.inner_used.push_back(1);
        }
        // 7. H2D raw upload only (same size as decoded output)
        {
            const std::vector<double> v = time_cuda_us([&]() { CUDA_CHECK(cudaMemcpyAsync(d_out, p_raw, raw.size(), cudaMemcpyHostToDevice)); }, warmup, samples, 1);
            R.ops.push_back("h2d_raw"); R.us.push_back(summarize(v)); R.inner_used.push_back(1);
        }
        // 8. D2H output readback only
        {
            const std::vector<double> v = time_cuda_us([&]() { CUDA_CHECK(cudaMemcpyAsync(p_out, d_out, raw.size(), cudaMemcpyDeviceToHost)); }, warmup, samples, 1);
            R.ops.push_back("d2h_raw"); R.us.push_back(summarize(v)); R.inner_used.push_back(1);
        }
        // 9. GPU end-to-end: upload stream -> GPU decode -> output kept in VRAM
        {
            auto fn = [&]() {
                CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream.size(), cudaMemcpyHostToDevice));
                launch_gpu_parse();
                launch_decode_rows();
                CUDA_CHECK(cudaStreamSynchronize(0));
            };
            const std::vector<double> v = time_wall_us(fn, warmup, samples, 1);
            R.ops.push_back("gpu_e2e_keep_vram_parse_plus_rows"); R.us.push_back(summarize(v)); R.inner_used.push_back(1);
        }
        // 9b. GPU end-to-end: upload stream -> GPU parse -> CTA row decode -> VRAM
        {
            auto fn = [&]() {
                CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream.size(), cudaMemcpyHostToDevice));
                launch_gpu_parse();
                launch_decode_cta();
                CUDA_CHECK(cudaStreamSynchronize(0));
            };
            const std::vector<double> v = time_wall_us(fn, warmup, samples, 1);
            R.ops.push_back("gpu_e2e_keep_vram_parse_plus_cta"); R.us.push_back(summarize(v)); R.inner_used.push_back(1);
        }
        // 9c. GPU end-to-end with host offsets -> CTA decode
        {
            auto fn = [&]() {
                CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream.size(), cudaMemcpyHostToDevice));
                CUDA_CHECK(cudaMemcpyAsync(d_roff, h_roff.data(), h_roff.size() * sizeof(uint32_t), cudaMemcpyHostToDevice));
                launch_decode_cta();
                CUDA_CHECK(cudaStreamSynchronize(0));
            };
            const std::vector<double> v = time_wall_us(fn, warmup, samples, 1);
            R.ops.push_back("gpu_e2e_keep_vram_host_offsets_cta"); R.us.push_back(summarize(v)); R.inner_used.push_back(1);
        }
        // 9d. GPU end-to-end: upload stream -> compacted GPU parse -> CTA / chain decode -> VRAM
        {
            auto fn = [&]() {
                CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream.size(), cudaMemcpyHostToDevice));
                launch_gpu_parse_compact();
                launch_decode_cta();
                CUDA_CHECK(cudaStreamSynchronize(0));
            };
            const std::vector<double> v = time_wall_us(fn, warmup, samples, 1);
            R.ops.push_back("gpu_e2e_keep_vram_compact_parse_plus_cta"); R.us.push_back(summarize(v)); R.inner_used.push_back(1);
        }
        {
            auto fn = [&]() {
                CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream.size(), cudaMemcpyHostToDevice));
                launch_gpu_parse_compact();
                launch_decode_chains();
                CUDA_CHECK(cudaStreamSynchronize(0));
            };
            const std::vector<double> v = time_wall_us(fn, warmup, samples, 1);
            R.ops.push_back("gpu_e2e_keep_vram_compact_parse_plus_chains"); R.us.push_back(summarize(v)); R.inner_used.push_back(1);
        }
        // 9e. GPU end-to-end with host row-offset parse + CTA decode
        {
            auto fn = [&]() {
                host_parse();
                CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream.size(), cudaMemcpyHostToDevice));
                CUDA_CHECK(cudaMemcpyAsync(d_roff, h_roff.data(), h_roff.size() * sizeof(uint32_t), cudaMemcpyHostToDevice));
                launch_decode_cta();
                CUDA_CHECK(cudaStreamSynchronize(0));
            };
            const std::vector<double> v = time_wall_us(fn, warmup, samples, 1);
            R.ops.push_back("gpu_e2e_keep_vram_host_parse_plus_cta"); R.us.push_back(summarize(v)); R.inner_used.push_back(1);
        }
        // 10. GPU end-to-end with precomputed host offsets (upload offsets+stream -> decode -> VRAM)
        {
            auto fn = [&]() {
                CUDA_CHECK(cudaMemcpyAsync(d_stream, stream.data(), stream.size(), cudaMemcpyHostToDevice));
                CUDA_CHECK(cudaMemcpyAsync(d_roff, h_roff.data(), h_roff.size() * sizeof(uint32_t), cudaMemcpyHostToDevice));
                launch_decode_rows();
                CUDA_CHECK(cudaStreamSynchronize(0));
            };
            const std::vector<double> v = time_wall_us(fn, warmup, samples, 1);
            R.ops.push_back("gpu_e2e_keep_vram_host_offsets_rows"); R.us.push_back(summarize(v)); R.inner_used.push_back(1);
        }
        // 11. GPU end-to-end with host offset parse + chain decode
        {
            auto fn = [&]() {
                host_parse();
                CUDA_CHECK(cudaMemcpyAsync(d_stream, stream.data(), stream.size(), cudaMemcpyHostToDevice));
                CUDA_CHECK(cudaMemcpyAsync(d_roff, h_roff.data(), h_roff.size() * sizeof(uint32_t), cudaMemcpyHostToDevice));
                launch_decode_chains();
                CUDA_CHECK(cudaStreamSynchronize(0));
            };
            const std::vector<double> v = time_wall_us(fn, warmup, samples, 1);
            R.ops.push_back("gpu_e2e_keep_vram_host_parse_plus_chains"); R.us.push_back(summarize(v)); R.inner_used.push_back(1);
        }
        // 12. CPU decode -> upload raw to VRAM (the baseline "original image in VRAM" path)
        {
            auto fn = [&]() {
                cpu_decode_pinned();
                CUDA_CHECK(cudaMemcpyAsync(d_out, p_out, raw.size(), cudaMemcpyHostToDevice));
                CUDA_CHECK(cudaStreamSynchronize(0));
            };
            const std::vector<double> v = time_wall_us(fn, warmup, samples, 1);
            R.ops.push_back("cpu_decode_plus_h2d_raw_keep_vram"); R.us.push_back(summarize(v)); R.inner_used.push_back(1);
        }
        // 13. GPU end-to-end with D2H readback (verification-inclusive)
        {
            std::vector<uint8_t> tmp(raw.size());
            auto fn = [&]() {
                CUDA_CHECK(cudaMemcpyAsync(d_stream, stream.data(), stream.size(), cudaMemcpyHostToDevice));
                launch_gpu_parse();
                launch_decode_rows();
                CUDA_CHECK(cudaMemcpyAsync(tmp.data(), d_out, raw.size(), cudaMemcpyDeviceToHost));
                CUDA_CHECK(cudaStreamSynchronize(0));
            };
            const std::vector<double> v = time_wall_us(fn, warmup, samples, 1);
            R.ops.push_back("gpu_e2e_with_d2h_readback"); R.us.push_back(summarize(v)); R.inner_used.push_back(1);
        }

        // Final verification of the measured output.
        {
            std::vector<uint8_t> tmp(raw.size());
            CUDA_CHECK(cudaMemcpy(tmp.data(), d_out, raw.size(), cudaMemcpyDeviceToHost));
            R.verify_ok = R.verify_ok && (std::memcmp(tmp.data(), raw.data(), raw.size()) == 0);
        }

        std::printf("[%s] w=%u h=%u stream=%zu raw=%zu bpp=%.4f verify=%s mism=%llu\n", id.c_str(), sp.w,
                    sp.h, stream.size(), raw.size(), R.bpp, R.verify_ok ? "PASS" : "FAIL",
                    (unsigned long long)R.mismatches);
        for (size_t i = 0; i < R.ops.size(); ++i) {
            const double px = (double)sp.w * (double)sp.h;
            std::printf("  %-44s median=%9.2f us  min=%9.2f  p95=%9.2f  (%.1f MP/s)\n", R.ops[i].c_str(),
                        R.us[i].median, R.us[i].min, R.us[i].p95, px / (R.us[i].median * 1e-6) / 1e6);
        }
        results.push_back(std::move(R));
        CUDA_CHECK(cudaFreeHost(p_stream));
        CUDA_CHECK(cudaFreeHost(p_raw));
        CUDA_CHECK(cudaFreeHost(p_out));
        CUDA_CHECK(cudaFree(d_stream));
        CUDA_CHECK(cudaFree(d_out));
        CUDA_CHECK(cudaFree(d_roff));
        CUDA_CHECK(cudaFree(d_levels));
        CUDA_CHECK(cudaFree(d_rowjump));
        CUDA_CHECK(cudaFree(d_map));
        CUDA_CHECK(cudaFree(d_list));
        CUDA_CHECK(cudaFree(d_count));
        CUDA_CHECK(cudaFree(d_err));
    }

    // ---- JSON ----
    std::string js;
    js += "{\n";
    js += "  \"meta\": {\n";
    js += "    \"device\": \"" + std::string(prop.name) + "\",\n";
    js += "    \"compute_capability\": \"" + std::to_string(prop.major) + "." + std::to_string(prop.minor) + "\",\n";
    js += "    \"sm_count\": " + std::to_string(prop.multiProcessorCount) + ",\n";
    js += "    \"cuda_driver_version\": " + std::to_string(drv) + ",\n";
    js += "    \"cuda_runtime_version\": " + std::to_string(rt) + ",\n";
    js += "    \"free_mem_bytes\": " + std::to_string((unsigned long long)free_mem) + ",\n";
    js += "    \"total_mem_bytes\": " + std::to_string((unsigned long long)total_mem) + ",\n";
    js += "    \"host_compiler\": \"" + std::string(__VERSION__) + "\",\n";
    js += "    \"samples\": " + std::to_string(samples) + ",\n";
    js += "    \"warmup\": " + std::to_string(warmup) + ",\n";
    js += "    \"timing\": \"cudaEventElapsedTime for GPU-only ops; steady_clock wall time with stream sync for e2e/CPU ops\"\n";
    js += "  },\n";
    js += "  \"scenarios\": [\n";
    for (size_t si = 0; si < results.size(); ++si) {
        const ScenarioResult& R = results[si];
        js += "    {\n";
        js += "      \"id\": \"" + R.id + "\",\n";
        js += "      \"width\": " + std::to_string(R.w) + ", \"height\": " + std::to_string(R.h) + ",\n";
        js += "      \"raw_bytes\": " + std::to_string(R.raw_bytes) + ", \"stream_bytes\": " + std::to_string(R.stream_bytes) + ",\n";
        js += "      \"bpp\": " + jnum(R.bpp) + ",\n";
        js += "      \"group_rows\": " + std::to_string(R.group_rows) + ", \"blocks_per_row\": " + std::to_string(R.blocks_per_row) + ",\n";
        js += "      \"verify_ok\": " + std::string(R.verify_ok ? "true" : "false") + ",\n";
        js += "      \"ops\": [\n";
        for (size_t i = 0; i < R.ops.size(); ++i) {
            const double px = (double)R.w * (double)R.h;
            js += "        {\"name\": \"" + R.ops[i] + "\", \"unit\": \"us\", \"inner\": " + std::to_string(R.inner_used[i]) +
                  ", \"median\": " + jnum(R.us[i].median) + ", \"min\": " + jnum(R.us[i].min) + ", \"p95\": " + jnum(R.us[i].p95) +
                  ", \"max\": " + jnum(R.us[i].max) + ", \"mpps_median\": " +
                  jnum(px / (R.us[i].median * 1e-6) / 1e6) + "}" + (i + 1 < R.ops.size() ? "," : "") + "\n";
        }
        js += "      ]\n";
        js += std::string("    }") + (si + 1 < results.size() ? "," : "") + "\n";
    }
    js += "  ]\n}\n";
    {
        std::ofstream out(out_path.c_str(), std::ios::binary);
        if (!out) { std::fprintf(stderr, "cannot write %s\n", out_path.c_str()); return 2; }
        out.write(js.data(), (std::streamsize)js.size());
    }
    std::printf("wrote %s\n", out_path.c_str());
    return 0;
}