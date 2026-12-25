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
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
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
#include <utility>
#include <cmath>

#include "qn_fast_decode.hpp"
#include "qn_hot_decode.hpp"
#ifdef _WIN32
#include <windows.h>
#endif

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
// Fixed GPU consumer kernels (post-processing proxy; not a real model).
// Stage 1: NV12/I420 -> RGB float, BT.601 limited range, clamped to [0,1].
// Stage 2: fixed 3x3 binomial convolution [1,2,1;2,4,2;1,2,1]/16 + bias 0.05 + ReLU.
// ---------------------------------------------------------------------------
__device__ __forceinline__ float consumer_clamp01(float v) {
    return v < 0.f ? 0.f : (v > 1.f ? 1.f : v);
}

template <bool NV12>
__global__ void consumer_rgb_float_kernel(const uint8_t* __restrict__ frame, float* __restrict__ rgb,
                                        int W, int H) {
    const size_t npx = (size_t)W * (size_t)H;
    const size_t idx = (size_t)blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= npx) return;
    const int x = (int)(idx % (size_t)W);
    const int y = (int)(idx / (size_t)W);
    const int cw = W / 2;
    const size_t c = (size_t)(y >> 1) * (size_t)cw + (size_t)(x >> 1);
    float U, V;
    if (NV12) {
        const uint8_t* uv = frame + npx;
        U = (float)uv[2 * c];
        V = (float)uv[2 * c + 1];
    } else {
        const uint8_t* up = frame + npx;
        const uint8_t* vp = up + (size_t)cw * (size_t)(H / 2);
        U = (float)up[c];
        V = (float)vp[c];
    }
    const float Y = (float)frame[idx];
    const float yy = (Y - 16.f) * (1.f / 219.f);
    const float uu = (U - 128.f) * (1.f / 224.f);
    const float vv = (V - 128.f) * (1.f / 224.f);
    const float r = yy + 1.402f * vv;
    const float g = yy - 0.344136f * uu - 0.714136f * vv;
    const float b = yy + 1.772f * uu;
    rgb[idx * 3 + 0] = consumer_clamp01(r);
    rgb[idx * 3 + 1] = consumer_clamp01(g);
    rgb[idx * 3 + 2] = consumer_clamp01(b);
}

__global__ void consumer_conv3x3_relu_kernel(const float* __restrict__ in, float* __restrict__ out,
                                              int W, int H) {
    const size_t npx = (size_t)W * (size_t)H;
    const size_t idx = (size_t)blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= npx) return;
    const int x = (int)(idx % (size_t)W);
    const int y = (int)(idx / (size_t)W);
    float a0 = 0.05f, a1 = 0.05f, a2 = 0.05f;
    for (int dy = -1; dy <= 1; ++dy) {
        const int yy = y + dy;
        if (yy < 0 || yy >= H) continue;
        for (int dx = -1; dx <= 1; ++dx) {
            const int xx = x + dx;
            if (xx < 0 || xx >= W) continue;
            const float wy = (dy == 0) ? 2.f : 1.f;
            const float wx = (dx == 0) ? 2.f : 1.f;
            const float wgt = wx * wy * (1.f / 16.f);
            const float* p = in + (((size_t)yy * (size_t)W + (size_t)xx) * 3);
            a0 += wgt * p[0];
            a1 += wgt * p[1];
            a2 += wgt * p[2];
        }
    }
    out[idx * 3 + 0] = a0 > 0.f ? a0 : 0.f;
    out[idx * 3 + 1] = a1 > 0.f ? a1 : 0.f;
    out[idx * 3 + 2] = a2 > 0.f ? a2 : 0.f;
}

__global__ void noop_kernel() {}

// ---------------------------------------------------------------------------
// Host helpers
// ---------------------------------------------------------------------------
namespace {

struct SampleStats { double median = 0, min = 0, p95 = 0, max = 0; };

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

struct AffinityRecord {
    int requested = -1;
    bool applied = false;
    unsigned long long process_mask = 0;
    unsigned long long thread_mask_before = 0;
    unsigned long long thread_mask_after = 0;
};

#ifdef _WIN32
AffinityRecord pin_main_thread(int cpu) {
    AffinityRecord a;
    a.requested = cpu;
    if (cpu < 0) return a;
    DWORD_PTR pm = 0, sm = 0;
    if (!GetProcessAffinityMask(GetCurrentProcess(), &pm, &sm)) return a;
    a.process_mask = (unsigned long long)pm;
    if (cpu >= (int)(sizeof(DWORD_PTR) * 8)) return a;
    const DWORD_PTR bit = (DWORD_PTR)1 << cpu;
    if ((pm & bit) == 0) return a;
    const DWORD_PTR prev = SetThreadAffinityMask(GetCurrentThread(), bit);
    if (prev == 0) return a;
    a.thread_mask_before = (unsigned long long)prev;
    a.thread_mask_after = (unsigned long long)bit;
    a.applied = true;
    return a;
}
#else
AffinityRecord pin_main_thread(int cpu) { AffinityRecord a; a.requested = cpu; return a; }
#endif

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

template <class F>
void time_wall_split_us(F&& fn_issue, int warmup, int samples, int inner,
                        std::vector<double>& issue, std::vector<double>& wait) {
    for (int i = 0; i < warmup; ++i) fn_issue();
    CUDA_CHECK(cudaStreamSynchronize(0));
    for (int s = 0; s < samples; ++s) {
        double ti = 0, tw = 0;
        for (int i = 0; i < inner; ++i) {
            const double t0 = now_us();
            fn_issue();
            const double t1 = now_us();
            CUDA_CHECK(cudaStreamSynchronize(0));
            const double t2 = now_us();
            ti += t1 - t0;
            tw += t2 - t1;
        }
        issue.push_back(ti / (double)inner);
        wait.push_back(tw / (double)inner);
    }
}

std::string jnum(double v) {
    char b[64];
    std::snprintf(b, sizeof b, "%.3f", v);
    return b;
}

struct ScenarioResult {
    std::string id;
    uint32_t w = 0, h = 0;
    bool nv12 = true;
    size_t raw_bytes = 0;
    size_t stream_bytes[3] = {0, 0, 0};
    double bpp[3] = {0, 0, 0};
    int group_rows = 0, blocks_per_row = 0, blocks_total = 0;
    bool verify_ok = false;
    uint64_t mismatches = 0;
    int cpu_checks = 0, cpu_failures = 0;
    uint32_t consumer_checks = 0, consumer_failures = 0;
    bool consumer_ok = false;
    std::vector<std::string> verify_labels;
    std::vector<uint64_t> verify_mismatches;
    std::vector<unsigned> verify_errors;
    std::vector<std::string> ops;
    std::vector<SampleStats> us;
    std::vector<int> inner_used;
    size_t timed_resident_own_bytes = 0;
    size_t free_with_timed_bytes = 0;
    size_t scenario_free_before_bytes = 0;
    size_t total_bytes = 0;
    struct MemPart { std::string name; size_t bytes; };
    struct MemProbe {
        std::string name;
        size_t own_alloc_bytes = 0;
        size_t free_before = 0, free_after_alloc = 0, free_after_free = 0;
        size_t total = 0;
        std::vector<MemPart> parts;
    };
    std::vector<MemProbe> probes;
};

}  // namespace

int main(int argc, char** argv) {
    std::string data_dir = "bin/qoi-next-research/cuda-round3/data";
    std::string out_path = "research/qoi-next/cuda-round3/results/cuda_round3_main.json";
    std::string only;
    int samples = 25, warmup = 3, cpu_pin = 14;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--data-dir" && i + 1 < argc) data_dir = argv[++i];
        else if (a == "--out" && i + 1 < argc) out_path = argv[++i];
        else if (a == "--samples" && i + 1 < argc) samples = std::atoi(argv[++i]);
        else if (a == "--warmup" && i + 1 < argc) warmup = std::atoi(argv[++i]);
        else if (a == "--only" && i + 1 < argc) only = argv[++i];
        else if (a == "--cpu" && i + 1 < argc) cpu_pin = std::atoi(argv[++i]);
        else { std::fprintf(stderr, "unknown argument %s\n", a.c_str()); return 2; }
    }
    const AffinityRecord aff = pin_main_thread(cpu_pin);
    std::printf("cpu affinity requested=%d applied=%s process_mask=0x%llx before=0x%llx after=0x%llx\n",
                aff.requested, aff.applied ? "yes" : "no", aff.process_mask,
                aff.thread_mask_before, aff.thread_mask_after);

    int drv = 0, rt = 0, dev_count = 0;
    CUDA_CHECK(cudaDriverGetVersion(&drv));
    CUDA_CHECK(cudaRuntimeGetVersion(&rt));
    CUDA_CHECK(cudaGetDeviceCount(&dev_count));
    CUDA_CHECK(cudaSetDevice(0));
    cudaDeviceProp prop;
    CUDA_CHECK(cudaGetDeviceProperties(&prop, 0));
    size_t free_mem_start = 0, total_mem = 0;
    CUDA_CHECK(cudaMemGetInfo(&free_mem_start, &total_mem));
    std::printf("device: %s sm_%d%d SMs=%d driver=%d runtime=%d free=%zu total=%zu\n", prop.name,
                prop.major, prop.minor, prop.multiProcessorCount, drv, rt, free_mem_start, total_mem);
    std::printf("compiler: %s\n", __VERSION__);

    const char* dict_names[3] = {"none", "direct", "fifo"};
    struct ScenarioSpec { const char* name; const char* layout; uint32_t w, h; };
    const ScenarioSpec specs[5] = {
        {"photo", "nv12", 1024, 1024},
        {"photo", "i420", 1024, 1024},
        {"win_img28", "nv12", 3840, 2400},
        {"win_img28", "i420", 3840, 2400},
        {"win_img0", "nv12", 3840, 2400},
    };

    std::vector<ScenarioResult> results;
    for (const ScenarioSpec& sp : specs) {
        const std::string id = std::string(sp.name) + "/" + sp.layout;
        if (!only.empty() && only.find(id) == std::string::npos) continue;
        const std::string base = data_dir + "/" + sp.name + "_" + sp.layout;
        const std::vector<uint8_t> raw = read_file(base + ".raw");
        std::vector<uint8_t> streams[3];
        for (int di = 0; di < 3; ++di) streams[di] = read_file(base + "." + dict_names[di] + ".qn");
        ScenarioResult R;
        R.id = id; R.w = sp.w; R.h = sp.h; R.nv12 = std::strcmp(sp.layout, "nv12") == 0;
        R.raw_bytes = raw.size();
        R.group_rows = (int)sp.h / 2;
        R.blocks_per_row = (int)(sp.w / 32) * 6;
        R.blocks_total = R.group_rows * R.blocks_per_row;
        const uint32_t cw = (sp.w + 1) / 2, ch = (sp.h + 1) / 2;
        const size_t expect_raw = (size_t)sp.w * sp.h + 2u * (size_t)cw * ch;
        if (raw.size() != expect_raw) { std::fprintf(stderr, "raw size mismatch for %s\n", id.c_str()); return 2; }
        if ((sp.w % 32) != 0 || (sp.h % 2) != 0) { std::fprintf(stderr, "unsupported geometry\n"); return 2; }
        for (int di = 0; di < 3; ++di) {
            const std::vector<uint8_t>& s = streams[di];
            const uint32_t want_flags = di == 0 ? 4u : (di == 1 ? 5u : 6u);
            const bool ok = s.size() >= 32 && std::memcmp(s.data(), "QNXT", 4) == 0 && s[4] == 1 && s[5] == 1 && s[6] == 2 &&
                s[7] == 0 && read_u32(s.data() + 8) == sp.w && read_u32(s.data() + 12) == sp.h &&
                read_u32(s.data() + 16) == want_flags && s[20] == 0 && s[21] == 0 && s[22] == 0 && s[23] == 0 &&
                read_u32(s.data() + 24) == (uint32_t)R.blocks_total && read_u32(s.data() + 28) == 0;
            if (!ok) { std::fprintf(stderr, "header validation failed for %s/%s\n", id.c_str(), dict_names[di]); return 2; }
            R.stream_bytes[di] = s.size();
            R.bpp[di] = 8.0 * (double)s.size() / ((double)sp.w * (double)sp.h);
        }
        const size_t raw_size = raw.size();
        const size_t stream_alloc_bytes = streams[0].size();

        auto fast_decode = [&](const std::vector<uint8_t>& s, int unpack, int dict, uint8_t* dst) -> int {
            if (R.nv12) return qnfast::decode_nv12(s.data(), s.size(), dst, raw_size, sp.w, sp.h, unpack, dict);
            return qnfast::decode_i420(s.data(), s.size(), dst, raw_size, sp.w, sp.h, unpack, dict);
        };
        auto hot_decode = [&](const std::vector<uint8_t>& s, int unpack, int dict, uint8_t* dst) -> int {
            if (R.nv12) return qnhot::decode_nv12(s.data(), s.size(), dst, raw_size, sp.w, sp.h, unpack, dict);
            return qnhot::decode_i420(s.data(), s.size(), dst, raw_size, sp.w, sp.h, unpack, dict);
        };

        // Same-build CPU correctness: qnfast vs qnhot vs raw for 3 dict streams x 3 unpack paths.
        std::vector<uint8_t> fast_buf(raw_size, 0xCCu), hot_buf(raw_size, 0xAAu);
        for (int di = 0; di < 3; ++di) {
            for (int ui = 0; ui < 3; ++ui) {
                std::fill(fast_buf.begin(), fast_buf.end(), 0xCCu);
                std::fill(hot_buf.begin(), hot_buf.end(), 0xAAu);
                const int rf = fast_decode(streams[di], ui, di, fast_buf.data());
                const int rh = hot_decode(streams[di], ui, di, hot_buf.data());
                ++R.cpu_checks;
                const bool ok = rf == 0 && rh == 0 &&
                    std::memcmp(fast_buf.data(), raw.data(), raw_size) == 0 &&
                    std::memcmp(hot_buf.data(), raw.data(), raw_size) == 0 &&
                    std::memcmp(fast_buf.data(), hot_buf.data(), raw_size) == 0;
                if (!ok) {
                    ++R.cpu_failures;
                    std::fprintf(stderr, "CPU check FAILED %s dict=%s unpack=%d rf=%d rh=%d\n", id.c_str(), dict_names[di], ui, rf, rh);
                }
            }
        }
        std::printf("[%s] cpu same-build checks=%d failures=%d\n", id.c_str(), R.cpu_checks, R.cpu_failures);

        // CPU decode-only timings (regular host output buffer).
        std::vector<uint8_t> cpu_out(raw_size, 0xCCu);
        const int cpu_inner = (sp.w >= 3000) ? 1 : 3;
        for (int di = 0; di < 3; ++di) {
            {
                const std::vector<double> v = time_wall_us([&]() {
                    const int rc = fast_decode(streams[di], qnfast::UNPACK_SIMD, di, cpu_out.data());
                    if (rc != 0) std::abort();
                }, warmup, samples, cpu_inner);
                R.ops.push_back(std::string("cpu_fast_simd_") + dict_names[di]);
                R.us.push_back(summarize(v)); R.inner_used.push_back(cpu_inner);
            }
            {
                const std::vector<double> v = time_wall_us([&]() {
                    const int rc = hot_decode(streams[di], qnhot::UNPACK_SIMD, di, cpu_out.data());
                    if (rc != 0) std::abort();
                }, warmup, samples, cpu_inner);
                R.ops.push_back(std::string("cpu_hot_simd_") + dict_names[di]);
                R.us.push_back(summarize(v)); R.inner_used.push_back(cpu_inner);
            }
        }

        // Pinned host buffers for upload/readback and row offsets.
        uint8_t* p_stream = nullptr;
        uint8_t* p_raw = nullptr;
        uint8_t* p_out = nullptr;
        uint32_t* p_roff = nullptr;
        const size_t roff_bytes = (size_t)(R.group_rows + 1) * sizeof(uint32_t);
        CUDA_CHECK(cudaHostAlloc(reinterpret_cast<void**>(&p_stream), stream_alloc_bytes, cudaHostAllocDefault));
        CUDA_CHECK(cudaHostAlloc(reinterpret_cast<void**>(&p_raw), raw_size, cudaHostAllocDefault));
        CUDA_CHECK(cudaHostAlloc(reinterpret_cast<void**>(&p_out), raw_size, cudaHostAllocDefault));
        CUDA_CHECK(cudaHostAlloc(reinterpret_cast<void**>(&p_roff), roff_bytes, cudaHostAllocDefault));
        std::memcpy(p_stream, streams[0].data(), stream_alloc_bytes);
        std::memcpy(p_raw, raw.data(), raw_size);
        std::memset(p_out, 0xCC, raw_size);

        // Host container/index generation: sequential tag walk into row offsets.
        auto host_parse = [&]() -> bool {
            size_t pos = 32;
            for (int gy = 0; gy < R.group_rows; ++gy) {
                p_roff[gy] = (uint32_t)pos;
                for (int b = 0; b < R.blocks_per_row; ++b) {
                    if (pos >= streams[0].size()) return false;
                    const uint8_t tag = streams[0][pos];
                    if (tag == 0) pos += 1; else if (tag == 1) pos += 5; else if (tag == 2) pos += 9; else if (tag == 3) pos += 17; else return false;
                }
            }
            p_roff[R.group_rows] = (uint32_t)pos;
            return pos == streams[0].size();
        };
        if (!host_parse()) { std::fprintf(stderr, "host row parse failed for %s\n", id.c_str()); return 2; }
        std::vector<uint32_t> h_roff(R.group_rows + 1);
        for (int i = 0; i <= R.group_rows; ++i) h_roff[i] = p_roff[i];
        {
            const std::vector<double> v = time_wall_us([&]() { if (!host_parse()) std::abort(); }, warmup, samples, 5);
            R.ops.push_back("host_row_parse"); R.us.push_back(summarize(v)); R.inner_used.push_back(5);
        }

        size_t scenario_free_before = 0, scenario_total = 0;
        CUDA_CHECK(cudaMemGetInfo(&scenario_free_before, &scenario_total));
        R.scenario_free_before_bytes = scenario_free_before;
        R.total_bytes = scenario_total;

        const int32_t n_payload = (int32_t)(streams[0].size() - 32);
        const int32_t stride = n_payload + 1;
        int n_levels = 0;
        while ((R.blocks_per_row >> n_levels) != 0) ++n_levels;
        const size_t stride_bytes = (size_t)stride * sizeof(int32_t);
        const size_t levels_bytes = (size_t)n_levels * stride_bytes;
        const size_t float_bytes = (size_t)sp.w * (size_t)sp.h * 3u * sizeof(float);
        uint8_t* d_stream = nullptr;
        uint8_t* d_out = nullptr;
        uint32_t* d_roff = nullptr;
        int32_t* d_levels = nullptr;
        int32_t* d_rowjump = nullptr;
        int32_t* d_map = nullptr;
        int32_t* d_list = nullptr;
        int32_t* d_count = nullptr;
        unsigned* d_err = nullptr;
        float* d_rgb = nullptr;
        float* d_conv = nullptr;
        CUDA_CHECK(cudaMalloc(&d_stream, stream_alloc_bytes));
        CUDA_CHECK(cudaMalloc(&d_out, raw_size));
        CUDA_CHECK(cudaMalloc(&d_roff, roff_bytes));
        CUDA_CHECK(cudaMalloc(&d_levels, levels_bytes));
        CUDA_CHECK(cudaMalloc(&d_rowjump, stride_bytes));
        CUDA_CHECK(cudaMalloc(&d_map, stride_bytes));
        CUDA_CHECK(cudaMalloc(&d_list, stride_bytes));
        CUDA_CHECK(cudaMalloc(&d_count, sizeof(int32_t)));
        CUDA_CHECK(cudaMalloc(&d_err, sizeof(unsigned)));
        CUDA_CHECK(cudaMalloc(&d_rgb, float_bytes));
        CUDA_CHECK(cudaMalloc(&d_conv, float_bytes));
        CUDA_CHECK(cudaMemset(d_err, 0, sizeof(unsigned)));
        CUDA_CHECK(cudaMemcpy(d_stream, streams[0].data(), stream_alloc_bytes, cudaMemcpyHostToDevice));
        const std::vector<std::pair<std::string, size_t>> timed_parts = {
            {"d_stream", stream_alloc_bytes}, {"d_out", raw_size}, {"d_roff", roff_bytes},
            {"d_levels", levels_bytes}, {"d_rowjump", stride_bytes}, {"d_map", stride_bytes},
            {"d_list", stride_bytes}, {"d_count", sizeof(int32_t)}, {"d_err", sizeof(unsigned)},
            {"d_rgb", float_bytes}, {"d_conv", float_bytes},
        };

        // CPU decode into pinned output, then decode + H2D raw -> VRAM (CPU baseline path).
        {
            const std::vector<double> v = time_wall_us([&]() {
                const int rc = fast_decode(streams[0], qnfast::UNPACK_SIMD, 0, p_out);
                if (rc != 0) std::abort();
            }, warmup, samples, cpu_inner);
            R.ops.push_back("cpu_fast_simd_pinned_none"); R.us.push_back(summarize(v)); R.inner_used.push_back(cpu_inner);
        }
        {
            const std::vector<double> v = time_wall_us([&]() {
                const int rc = hot_decode(streams[0], qnhot::UNPACK_SIMD, 0, p_out);
                if (rc != 0) std::abort();
            }, warmup, samples, cpu_inner);
            R.ops.push_back("cpu_hot_simd_pinned_none"); R.us.push_back(summarize(v)); R.inner_used.push_back(cpu_inner);
        }
        for (int di = 0; di < 3; ++di) {
            const std::vector<double> v = time_wall_us([&]() {
                const int rc = hot_decode(streams[di], qnhot::UNPACK_SIMD, di, p_out);
                if (rc != 0) std::abort();
                CUDA_CHECK(cudaMemcpyAsync(d_out, p_out, raw_size, cudaMemcpyHostToDevice));
                CUDA_CHECK(cudaStreamSynchronize(0));
            }, warmup, samples, 1);
            R.ops.push_back(std::string("cpu_hot_decode_plus_h2d_keep_vram_") + dict_names[di]);
            R.us.push_back(summarize(v)); R.inner_used.push_back(1);
        }
        {
            const std::vector<double> v = time_wall_us([&]() {
                const int rc = fast_decode(streams[0], qnfast::UNPACK_SIMD, 0, p_out);
                if (rc != 0) std::abort();
                CUDA_CHECK(cudaMemcpyAsync(d_out, p_out, raw_size, cudaMemcpyHostToDevice));
                CUDA_CHECK(cudaStreamSynchronize(0));
            }, warmup, samples, 1);
            R.ops.push_back("cpu_fast_decode_plus_h2d_keep_vram_none");
            R.us.push_back(summarize(v)); R.inner_used.push_back(1);
        }

        // ---- GPU workspace + parse/decode launchers ----
        const int kBlock = 128;
        const int kDecBlock = 32;
        auto launch_init = [&]() {
            const int grid = (int)((stride + kBlock - 1) / kBlock);
            jump_init_kernel<<<grid, kBlock>>>(d_stream, n_payload, d_levels);
        };
        auto launch_double = [&](int k) {
            const int grid = (int)((stride + kBlock - 1) / kBlock);
            jump_double_kernel<<<grid, kBlock>>>(d_levels + (size_t)(k - 1) * stride, d_levels + (size_t)k * stride, n_payload);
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
        auto launch_dec = [&](int which) {
            if (which == 0) launch_decode_rows();
            else if (which == 1) launch_decode_chains();
            else launch_decode_cta();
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
            walk_compact_kernel<<<1, 1>>>(d_list, d_map, d_rowjump, d_roff, R.group_rows, h_M, (uint32_t)streams[0].size());
        };
        auto launch_gpu_parse_compact = [&]() {
            launch_compact_init();
            launch_compact_transition();
            launch_compact_doubles();
            launch_compact_rowjump();
            launch_compact_walk();
        };
        auto launch_consumer_convert = [&]() {
            const size_t npx = (size_t)sp.w * (size_t)sp.h;
            const int grid = (int)((npx + 255) / 256);
            if (R.nv12) consumer_rgb_float_kernel<true><<<grid, 256>>>(d_out, d_rgb, (int)sp.w, (int)sp.h);
            else consumer_rgb_float_kernel<false><<<grid, 256>>>(d_out, d_rgb, (int)sp.w, (int)sp.h);
        };
        auto launch_consumer_conv = [&]() {
            const size_t npx = (size_t)sp.w * (size_t)sp.h;
            const int grid = (int)((npx + 255) / 256);
            consumer_conv3x3_relu_kernel<<<grid, 256>>>(d_rgb, d_conv, (int)sp.w, (int)sp.h);
        };
        auto launch_consumer = [&]() { launch_consumer_convert(); launch_consumer_conv(); };

        // ---- Correctness: GPU parse + three decoders vs raw; host roff vs GPU roff ----
        R.verify_ok = (R.cpu_failures == 0);
        auto record_verify = [&](const std::string& label, uint64_t mism, unsigned errc) {
            R.verify_labels.push_back(label);
            R.verify_mismatches.push_back(mism);
            R.verify_errors.push_back(errc);
            R.mismatches += mism;
            if (mism != 0 || errc != 0) R.verify_ok = false;
        };
        std::vector<uint8_t> gpu_out(raw_size, 0xAAu);
        auto verify_decoder = [&](const std::string& label, int which) {
            CUDA_CHECK(cudaMemset(d_err, 0, sizeof(unsigned)));
            launch_dec(which);
            CUDA_CHECK(cudaDeviceSynchronize());
            CUDA_CHECK(cudaGetLastError());
            unsigned herr = 0;
            CUDA_CHECK(cudaMemcpy(&herr, d_err, sizeof(unsigned), cudaMemcpyDeviceToHost));
            std::fill(gpu_out.begin(), gpu_out.end(), 0x5Au);
            CUDA_CHECK(cudaMemcpy(gpu_out.data(), d_out, raw_size, cudaMemcpyDeviceToHost));
            uint64_t mism = 0;
            for (size_t i = 0; i < raw_size; ++i) if (gpu_out[i] != raw[i]) ++mism;
            if (mism != 0 || herr != 0) std::fprintf(stderr, "GPU verify FAILED %s %s err=%u mism=%llu\n", id.c_str(), label.c_str(), herr, (unsigned long long)mism);
            record_verify(label, mism, herr);
        };
        auto compare_roff = [&](const std::string& label) {
            std::vector<uint32_t> gr(R.group_rows + 1);
            CUDA_CHECK(cudaMemcpy(gr.data(), d_roff, gr.size() * sizeof(uint32_t), cudaMemcpyDeviceToHost));
            uint64_t mism = 0;
            for (int i = 0; i <= R.group_rows; ++i) if (gr[i] != h_roff[i]) {
                ++mism;
                if (mism == 1) std::fprintf(stderr, "roff mismatch %s %s at %d gpu=%u host=%u\n", id.c_str(), label.c_str(), i, gr[i], h_roff[i]);
            }
            record_verify(label, mism, 0);
        };
        launch_gpu_parse();
        CUDA_CHECK(cudaDeviceSynchronize()); CUDA_CHECK(cudaGetLastError());
        compare_roff("gpu_full_parse_roff");
        verify_decoder("gpu_rows_after_full_parse", 0);
        verify_decoder("gpu_chains_after_full_parse", 1);
        verify_decoder("gpu_cta_after_full_parse", 2);
        launch_gpu_parse_compact();
        CUDA_CHECK(cudaDeviceSynchronize()); CUDA_CHECK(cudaGetLastError());
        compare_roff("gpu_compact_parse_roff");
        verify_decoder("gpu_rows_after_compact_parse", 0);
        verify_decoder("gpu_chains_after_compact_parse", 1);
        verify_decoder("gpu_cta_after_compact_parse", 2);
        CUDA_CHECK(cudaMemcpy(d_roff, p_roff, roff_bytes, cudaMemcpyHostToDevice));
        verify_decoder("gpu_rows_after_host_roff", 0);
        verify_decoder("gpu_chains_after_host_roff", 1);
        verify_decoder("gpu_cta_after_host_roff", 2);
        launch_gpu_parse();
        CUDA_CHECK(cudaDeviceSynchronize());

        // ---- Fixed consumer correctness (sample check against CPU formula) ----
        launch_consumer();
        CUDA_CHECK(cudaDeviceSynchronize()); CUDA_CHECK(cudaGetLastError());
        {
            const size_t npx = (size_t)sp.w * (size_t)sp.h;
            std::vector<float> h_rgb(npx * 3), h_conv(npx * 3);
            CUDA_CHECK(cudaMemcpy(h_rgb.data(), d_rgb, npx * 3 * sizeof(float), cudaMemcpyDeviceToHost));
            CUDA_CHECK(cudaMemcpy(h_conv.data(), d_conv, npx * 3 * sizeof(float), cudaMemcpyDeviceToHost));
            const int NS = 4096;
            uint32_t checks = 0, fails = 0;
            for (int k = 0; k < NS; ++k) {
                const size_t idx = (size_t)((unsigned long long)k * (unsigned long long)(npx - 1) / (unsigned long long)(NS - 1));
                const int x = (int)(idx % sp.w);
                const int y = (int)(idx / sp.w);
                const float Y = (float)raw[idx];
                float U, V;
                if (R.nv12) {
                    const uint8_t* uv = raw.data() + npx;
                    const size_t c = (size_t)(y >> 1) * (size_t)(sp.w / 2) + (size_t)(x >> 1);
                    U = (float)uv[2 * c]; V = (float)uv[2 * c + 1];
                } else {
                    const uint8_t* up = raw.data() + npx;
                    const uint8_t* vp = up + npx / 4;
                    const size_t c = (size_t)(y >> 1) * (size_t)(sp.w / 2) + (size_t)(x >> 1);
                    U = (float)up[c]; V = (float)vp[c];
                }
                const float yy = (Y - 16.f) * (1.f / 219.f);
                const float uu = (U - 128.f) * (1.f / 224.f);
                const float vv = (V - 128.f) * (1.f / 224.f);
                const float ev[3] = {yy + 1.402f * vv, yy - 0.344136f * uu - 0.714136f * vv, yy + 1.772f * uu};
                for (int c = 0; c < 3; ++c) {
                    const float e = ev[c] < 0.f ? 0.f : (ev[c] > 1.f ? 1.f : ev[c]);
                    ++checks;
                    if (std::fabs(h_rgb[idx * 3 + c] - e) > 2e-4f) ++fails;
                }
            }
            for (int k = 0; k < NS; ++k) {
                const size_t idx = (size_t)((unsigned long long)k * (unsigned long long)(npx - 1) / (unsigned long long)(NS - 1));
                const int x = (int)(idx % sp.w);
                const int y = (int)(idx / sp.w);
                float a[3] = {0.05f, 0.05f, 0.05f};
                for (int dy = -1; dy <= 1; ++dy) {
                    const int yy = y + dy;
                    if (yy < 0 || yy >= (int)sp.h) continue;
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int xx = x + dx;
                        if (xx < 0 || xx >= (int)sp.w) continue;
                        const float wy = (dy == 0) ? 2.f : 1.f;
                        const float wx = (dx == 0) ? 2.f : 1.f;
                        const float wgt = wx * wy * (1.f / 16.f);
                        const float* p = h_rgb.data() + (((size_t)yy * (size_t)sp.w + (size_t)xx) * 3);
                        a[0] += wgt * p[0]; a[1] += wgt * p[1]; a[2] += wgt * p[2];
                    }
                }
                for (int c = 0; c < 3; ++c) {
                    const float e = a[c] > 0.f ? a[c] : 0.f;
                    ++checks;
                    if (std::fabs(h_conv[idx * 3 + c] - e) > 2e-4f) ++fails;
                }
            }
            R.consumer_checks = checks; R.consumer_failures = fails; R.consumer_ok = (fails == 0);
            if (fails != 0) {
                std::fprintf(stderr, "consumer verify FAILED %s fails=%u/%u\n", id.c_str(), fails, checks);
                R.verify_ok = false;
            }
        }

        // ---- Timings ----
        auto push_gpu = [&](const std::string& name, auto&& fn, int inner) {
            const std::vector<double> v = time_cuda_us(fn, warmup, samples, inner);
            R.ops.push_back(name); R.us.push_back(summarize(v)); R.inner_used.push_back(inner);
        };
        auto push_wall = [&](const std::string& name, auto&& fn, int inner) {
            const std::vector<double> v = time_wall_us(fn, warmup, samples, inner);
            R.ops.push_back(name); R.us.push_back(summarize(v)); R.inner_used.push_back(inner);
        };
        const int inner_k = (sp.w >= 3000) ? 2 : 10;
        push_gpu("kernel_decode_rows", [&]() { launch_decode_rows(); }, inner_k);
        push_gpu("kernel_decode_chains", [&]() { launch_decode_chains(); }, inner_k);
        push_gpu("kernel_decode_cta_row", [&]() { launch_decode_cta(); }, inner_k);
        push_gpu("gpu_parse_levels_init", [&]() { launch_init(); }, inner_k);
        push_gpu("gpu_parse_levels_doubles", [&]() { for (int k = 1; k < n_levels; ++k) launch_double(k); }, inner_k);
        push_gpu("gpu_parse_levels_rowjump_compose", [&]() {
            const int grid = (int)((stride + kBlock - 1) / kBlock);
            rowjump_from_levels_kernel<<<grid, kBlock>>>(d_levels, stride, R.blocks_per_row, n_levels, d_rowjump, n_payload);
        }, inner_k);
        push_gpu("gpu_parse_levels_walk_rows", [&]() { walk_rows_kernel<<<1, 1>>>(d_rowjump, d_roff, R.group_rows); }, inner_k);
        push_gpu("gpu_parse_levels_total", [&]() { launch_gpu_parse(); }, inner_k);
        launch_compact_init();
        push_gpu("gpu_parse_compact_init_kernel", [&]() {
            CUDA_CHECK(cudaMemsetAsync(d_count, 0, sizeof(int32_t)));
            const int grid = (int)((n_payload + 255) / 256);
            compact_init_kernel<<<grid, 256>>>(d_stream, n_payload, d_map, d_list, d_count);
        }, inner_k);
        push_wall("gpu_parse_compact_init_with_readback", [&]() { launch_compact_init(); }, inner_k);
        launch_compact_init();
        push_gpu("gpu_parse_compact_transition", [&]() { launch_compact_transition(); }, inner_k);
        push_gpu("gpu_parse_compact_doubles", [&]() { launch_compact_doubles(); }, inner_k);
        push_gpu("gpu_parse_compact_rowjump", [&]() { launch_compact_rowjump(); }, inner_k);
        push_gpu("gpu_parse_compact_walk", [&]() { launch_compact_walk(); }, inner_k);
        push_wall("gpu_parse_compact_total", [&]() { launch_gpu_parse_compact(); CUDA_CHECK(cudaStreamSynchronize(0)); }, inner_k);
        push_gpu("h2d_stream", [&]() { CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream_alloc_bytes, cudaMemcpyHostToDevice)); }, 1);
        push_gpu("h2d_raw", [&]() { CUDA_CHECK(cudaMemcpyAsync(d_out, p_raw, raw_size, cudaMemcpyHostToDevice)); }, 1);
        push_gpu("d2h_raw", [&]() { CUDA_CHECK(cudaMemcpyAsync(p_out, d_out, raw_size, cudaMemcpyDeviceToHost)); }, 1);
        push_gpu("h2d_roff", [&]() { CUDA_CHECK(cudaMemcpyAsync(d_roff, p_roff, roff_bytes, cudaMemcpyHostToDevice)); }, 1);
        push_gpu("kernel_consumer_convert", [&]() { launch_consumer_convert(); }, inner_k);
        push_gpu("kernel_consumer_conv3x3", [&]() { launch_consumer_conv(); }, inner_k);
        push_gpu("kernel_consumer_chain", [&]() { launch_consumer(); }, inner_k);
        push_wall("sync_empty_stream", [&]() { CUDA_CHECK(cudaStreamSynchronize(0)); }, 100);
        push_wall("sync_noop_launch_plus_sync", [&]() { noop_kernel<<<1, 1>>>(); CUDA_CHECK(cudaStreamSynchronize(0)); }, 1);
        push_gpu("noop_kernel_event", [&]() { noop_kernel<<<1, 1>>>(); }, inner_k);
        auto run_e2e_compact = [&](int which, bool consumer, bool readback) {
            CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream_alloc_bytes, cudaMemcpyHostToDevice));
            launch_gpu_parse_compact();
            launch_dec(which);
            if (consumer) launch_consumer();
            if (readback) CUDA_CHECK(cudaMemcpyAsync(p_out, d_out, raw_size, cudaMemcpyDeviceToHost));
            CUDA_CHECK(cudaStreamSynchronize(0));
        };
        auto run_e2e_external = [&](int which, bool consumer, bool readback) {
            CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream_alloc_bytes, cudaMemcpyHostToDevice));
            CUDA_CHECK(cudaMemcpyAsync(d_roff, p_roff, roff_bytes, cudaMemcpyHostToDevice));
            launch_dec(which);
            if (consumer) launch_consumer();
            if (readback) CUDA_CHECK(cudaMemcpyAsync(p_out, d_out, raw_size, cudaMemcpyDeviceToHost));
            CUDA_CHECK(cudaStreamSynchronize(0));
        };
        auto run_e2e_host_parse = [&](int which) {
            if (!host_parse()) std::abort();
            CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream_alloc_bytes, cudaMemcpyHostToDevice));
            CUDA_CHECK(cudaMemcpyAsync(d_roff, p_roff, roff_bytes, cudaMemcpyHostToDevice));
            launch_dec(which);
            CUDA_CHECK(cudaStreamSynchronize(0));
        };
        push_wall("gpu_e2e_keep_vram_compact_plus_cta", [&]() { run_e2e_compact(2, false, false); }, 1);
        push_wall("gpu_e2e_keep_vram_compact_plus_chains", [&]() { run_e2e_compact(1, false, false); }, 1);
        push_wall("gpu_e2e_keep_vram_external_roff_plus_cta", [&]() { run_e2e_external(2, false, false); }, 1);
        push_wall("gpu_e2e_keep_vram_external_roff_plus_chains", [&]() { run_e2e_external(1, false, false); }, 1);
        push_wall("gpu_e2e_keep_vram_host_parse_plus_cta", [&]() { run_e2e_host_parse(2); }, 1);
        push_wall("gpu_e2e_keep_vram_host_parse_plus_chains", [&]() { run_e2e_host_parse(1); }, 1);
        push_wall("gpu_e2e_readback_compact_plus_cta", [&]() { run_e2e_compact(2, false, true); }, 1);
        push_wall("gpu_e2e_readback_compact_plus_chains", [&]() { run_e2e_compact(1, false, true); }, 1);
        push_wall("gpu_e2e_readback_external_roff_plus_cta", [&]() { run_e2e_external(2, false, true); }, 1);
        push_wall("gpu_e2e_readback_external_roff_plus_chains", [&]() { run_e2e_external(1, false, true); }, 1);
        push_gpu("gpu_event_span_compact_plus_cta", [&]() {
            CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream_alloc_bytes, cudaMemcpyHostToDevice));
            launch_gpu_parse_compact(); launch_decode_cta();
        }, 1);
        push_gpu("gpu_event_span_compact_plus_chains", [&]() {
            CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream_alloc_bytes, cudaMemcpyHostToDevice));
            launch_gpu_parse_compact(); launch_decode_chains();
        }, 1);
        push_gpu("gpu_event_span_external_roff_plus_cta", [&]() {
            CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream_alloc_bytes, cudaMemcpyHostToDevice));
            CUDA_CHECK(cudaMemcpyAsync(d_roff, p_roff, roff_bytes, cudaMemcpyHostToDevice));
            launch_decode_cta();
        }, 1);
        push_gpu("gpu_event_span_external_roff_plus_chains", [&]() {
            CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream_alloc_bytes, cudaMemcpyHostToDevice));
            CUDA_CHECK(cudaMemcpyAsync(d_roff, p_roff, roff_bytes, cudaMemcpyHostToDevice));
            launch_decode_chains();
        }, 1);
        auto add_split = [&](const std::string& name, auto&& issue_fn) {
            std::vector<double> issue, wait;
            time_wall_split_us(issue_fn, warmup, samples, 1, issue, wait);
            R.ops.push_back(name + "_host_issue"); R.us.push_back(summarize(issue)); R.inner_used.push_back(1);
            R.ops.push_back(name + "_syncwait"); R.us.push_back(summarize(wait)); R.inner_used.push_back(1);
        };
        add_split("gpu_e2e_keep_vram_compact_plus_cta", [&]() {
            CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream_alloc_bytes, cudaMemcpyHostToDevice));
            launch_gpu_parse_compact(); launch_decode_cta();
        });
        add_split("gpu_e2e_keep_vram_compact_plus_chains", [&]() {
            CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream_alloc_bytes, cudaMemcpyHostToDevice));
            launch_gpu_parse_compact(); launch_decode_chains();
        });
        add_split("gpu_e2e_keep_vram_external_roff_plus_cta", [&]() {
            CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream_alloc_bytes, cudaMemcpyHostToDevice));
            CUDA_CHECK(cudaMemcpyAsync(d_roff, p_roff, roff_bytes, cudaMemcpyHostToDevice));
            launch_decode_cta();
        });
        add_split("gpu_e2e_keep_vram_external_roff_plus_chains", [&]() {
            CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream_alloc_bytes, cudaMemcpyHostToDevice));
            CUDA_CHECK(cudaMemcpyAsync(d_roff, p_roff, roff_bytes, cudaMemcpyHostToDevice));
            launch_decode_chains();
        });
        push_wall("gpu_e2e_keep_vram_compact_plus_cta_plus_consumer", [&]() { run_e2e_compact(2, true, false); }, 1);
        push_wall("gpu_e2e_keep_vram_compact_plus_chains_plus_consumer", [&]() { run_e2e_compact(1, true, false); }, 1);
        push_wall("gpu_e2e_keep_vram_external_roff_plus_cta_plus_consumer", [&]() { run_e2e_external(2, true, false); }, 1);
        push_wall("gpu_e2e_keep_vram_external_roff_plus_chains_plus_consumer", [&]() { run_e2e_external(1, true, false); }, 1);
        push_gpu("gpu_event_span_compact_plus_cta_plus_consumer", [&]() {
            CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream_alloc_bytes, cudaMemcpyHostToDevice));
            launch_gpu_parse_compact(); launch_decode_cta(); launch_consumer();
        }, 1);
        push_gpu("gpu_event_span_compact_plus_chains_plus_consumer", [&]() {
            CUDA_CHECK(cudaMemcpyAsync(d_stream, p_stream, stream_alloc_bytes, cudaMemcpyHostToDevice));
            launch_gpu_parse_compact(); launch_decode_chains(); launch_consumer();
        }, 1);
        push_wall("cpu_hot_decode_plus_h2d_keep_vram_none_plus_consumer", [&]() {
            const int rc = hot_decode(streams[0], qnhot::UNPACK_SIMD, 0, p_out);
            if (rc != 0) std::abort();
            CUDA_CHECK(cudaMemcpyAsync(d_out, p_out, raw_size, cudaMemcpyHostToDevice));
            launch_consumer();
            CUDA_CHECK(cudaStreamSynchronize(0));
        }, 1);

        // Final measured-path output check after all timing.
        {
            std::vector<uint8_t> final_out(raw_size, 0);
            CUDA_CHECK(cudaStreamSynchronize(0));
            CUDA_CHECK(cudaMemcpy(final_out.data(), d_out, raw_size, cudaMemcpyDeviceToHost));
            const bool ok = std::memcmp(final_out.data(), raw.data(), raw_size) == 0;
            if (!ok) std::fprintf(stderr, "final GPU output check FAILED for %s\n", id.c_str());
            record_verify("final_gpu_output_after_timing", ok ? 0 : 1, 0);
        }

        // ---- Memory accounting ----
        {
            size_t timed_sum = 0;
            for (const auto& tp : timed_parts) timed_sum += tp.second;
            R.timed_resident_own_bytes = timed_sum;
            CUDA_CHECK(cudaDeviceSynchronize());
            size_t f = 0, t = 0;
            CUDA_CHECK(cudaMemGetInfo(&f, &t));
            R.free_with_timed_bytes = f;
            CUDA_CHECK(cudaFree(d_stream)); CUDA_CHECK(cudaFree(d_out)); CUDA_CHECK(cudaFree(d_roff));
            CUDA_CHECK(cudaFree(d_levels)); CUDA_CHECK(cudaFree(d_rowjump)); CUDA_CHECK(cudaFree(d_map));
            CUDA_CHECK(cudaFree(d_list)); CUDA_CHECK(cudaFree(d_count)); CUDA_CHECK(cudaFree(d_err));
            CUDA_CHECK(cudaFree(d_rgb)); CUDA_CHECK(cudaFree(d_conv));
            auto probe_path = [&](const std::string& pname, const std::vector<std::pair<std::string, size_t>>& parts) {
                ScenarioResult::MemProbe mp;
                mp.name = pname;
                size_t free_before = 0, total = 0;
                CUDA_CHECK(cudaDeviceSynchronize());
                CUDA_CHECK(cudaMemGetInfo(&free_before, &total));
                mp.free_before = free_before; mp.total = total;
                std::vector<void*> ptrs;
                for (const auto& kv : parts) {
                    void* p = nullptr;
                    CUDA_CHECK(cudaMalloc(&p, kv.second));
                    CUDA_CHECK(cudaMemset(p, 0, kv.second));
                    ptrs.push_back(p);
                    mp.parts.push_back({kv.first, kv.second});
                    mp.own_alloc_bytes += kv.second;
                }
                CUDA_CHECK(cudaDeviceSynchronize());
                size_t free_after = 0;
                CUDA_CHECK(cudaMemGetInfo(&free_after, &total));
                mp.free_after_alloc = free_after;
                for (void* p : ptrs) CUDA_CHECK(cudaFree(p));
                CUDA_CHECK(cudaDeviceSynchronize());
                size_t free_after_free = 0;
                CUDA_CHECK(cudaMemGetInfo(&free_after_free, &total));
                mp.free_after_free = free_after_free;
                R.probes.push_back(mp);
            };
            std::vector<std::pair<std::string, size_t>> ext = {
                {"d_stream", stream_alloc_bytes}, {"d_roff", roff_bytes}, {"d_out", raw_size}, {"d_err", sizeof(unsigned)}
            };
            std::vector<std::pair<std::string, size_t>> full = ext;
            full.push_back({"d_rowjump", stride_bytes});
            full.push_back({"d_levels", levels_bytes});
            std::vector<std::pair<std::string, size_t>> compact = full;
            compact.push_back({"d_map", stride_bytes});
            compact.push_back({"d_list", stride_bytes});
            compact.push_back({"d_count", sizeof(int32_t)});
            std::vector<std::pair<std::string, size_t>> ext_cons = ext;
            ext_cons.push_back({"d_rgb", float_bytes});
            ext_cons.push_back({"d_conv", float_bytes});
            std::vector<std::pair<std::string, size_t>> compact_cons = compact;
            compact_cons.push_back({"d_rgb", float_bytes});
            compact_cons.push_back({"d_conv", float_bytes});
            probe_path("cpu_h2d_raw_only", {{"d_out", raw_size}});
            probe_path("external_roff_decode", ext);
            probe_path("full_parse_decode", full);
            probe_path("compact_parse_decode", compact);
            probe_path("external_roff_decode_consumer", ext_cons);
            probe_path("compact_parse_decode_consumer", compact_cons);
        }
        CUDA_CHECK(cudaFreeHost(p_stream)); CUDA_CHECK(cudaFreeHost(p_raw));
        CUDA_CHECK(cudaFreeHost(p_out)); CUDA_CHECK(cudaFreeHost(p_roff));

        R.verify_ok = R.verify_ok && R.consumer_ok && R.cpu_failures == 0;
        std::printf("[%s] w=%u h=%u stream_bytes=/%zu/%zu/%zu bpp=%.4f/%.4f/%.4f raw=%zu verify=%s cpu=%d/%d consumer=%u/%u\n",
                    id.c_str(), sp.w, sp.h, R.stream_bytes[0], R.stream_bytes[1], R.stream_bytes[2],
                    R.bpp[0], R.bpp[1], R.bpp[2], raw_size, R.verify_ok ? "PASS" : "FAIL",
                    R.cpu_checks - R.cpu_failures, R.cpu_checks, R.consumer_checks - R.consumer_failures, R.consumer_checks);
        for (size_t i = 0; i < R.ops.size(); ++i) {
            const double px = (double)sp.w * (double)sp.h;
            std::printf("  %-58s median=%9.2f us  min=%9.2f  p95=%9.2f  max=%9.2f  (%.1f MP/s)\n",
                        R.ops[i].c_str(), R.us[i].median, R.us[i].min, R.us[i].p95, R.us[i].max,
                        px / (R.us[i].median * 1e-6) / 1e6);
        }
        std::printf("  memory timed_resident=%zu B (%.2f MiB) free_with_timed=%zu\n",
                    R.timed_resident_own_bytes, (double)R.timed_resident_own_bytes / 1048576.0, R.free_with_timed_bytes);
        for (const auto& mp : R.probes) {
            long long delta = (long long)mp.free_before - (long long)mp.free_after_alloc;
            std::printf("  memprobe %-32s own=%zu B (%.2f MiB) free_delta=%lld B\n",
                        mp.name.c_str(), mp.own_alloc_bytes, (double)mp.own_alloc_bytes / 1048576.0, delta);
        }
        results.push_back(std::move(R));
    }

    // ---- JSON ----
    std::string js;
    js += "{\n  \"meta\": {\n";
    js += "    \"round\": 3,\n";
    js += "    \"device\": \"" + std::string(prop.name) + "\",\n";
    js += "    \"compute_capability\": \"" + std::to_string(prop.major) + "." + std::to_string(prop.minor) + "\",\n";
    js += "    \"sm_count\": " + std::to_string(prop.multiProcessorCount) + ",\n";
    js += "    \"cuda_driver_version\": " + std::to_string(drv) + ",\n";
    js += "    \"cuda_runtime_version\": " + std::to_string(rt) + ",\n";
    js += "    \"total_mem_bytes\": " + std::to_string((unsigned long long)total_mem) + ",\n";
    js += "    \"free_mem_at_start_bytes\": " + std::to_string((unsigned long long)free_mem_start) + ",\n";
    js += "    \"host_compiler\": \"" + std::string(__VERSION__) + "\",\n";
    js += "    \"build\": \"clang++ 22.1.8 CUDA mode, -std=c++17 -O2 -DNDEBUG -x cuda --cuda-gpu-arch=sm_75, -lcudart; host includes qn_fast_decode.hpp and qn_hot_decode.hpp; SSE2 baseline\",\n";
    js += "    \"samples\": " + std::to_string(samples) + ",\n";
    js += "    \"warmup\": " + std::to_string(warmup) + ",\n";
    js += "    \"cpu_affinity\": {\"requested\": " + std::to_string(aff.requested) + ", \"applied\": " + std::string(aff.applied ? "true" : "false") +
          ", \"process_mask\": " + std::to_string(aff.process_mask) + ", \"thread_mask_before\": " + std::to_string(aff.thread_mask_before) +
          ", \"thread_mask_after\": " + std::to_string(aff.thread_mask_after) + "},\n";
    js += "    \"timing\": \"cudaEventElapsedTime for pure-GPU ops; steady_clock wall time with cudaStreamSynchronize for e2e/CPU/sync ops; compact parse total is wall time because it contains a host readback sync\",\n";
    js += "    \"inference_environment\": \"PyTorch / ONNX Runtime / TensorRT unavailable on Windows host (see results/inference_env_windows.txt); no real model run. Fixed GPU consumer is a post-processing proxy only.\",\n";
    js += "    \"fixed_consumer\": \"stage1 NV12/I420 -> RGB float normalized (BT.601 limited range, clamp 0..1); stage2 fixed 3x3 binomial conv (1,2,1 / 2,4,2 / 1,2,1)/16 + bias 0.05 + ReLU; float outputs stay in VRAM\",\n";
    js += "    \"note\": \"CPU and GPU timings are from the same Windows binary built by clang++ 22.1.8 in CUDA mode; CPU main thread pinned via SetThreadAffinityMask.\"\n";
    js += "  },\n  \"scenarios\": [\n";
    for (size_t si = 0; si < results.size(); ++si) {
        const ScenarioResult& R = results[si];
        js += "    {\n";
        js += "      \"id\": \"" + R.id + "\",\n";
        js += "      \"width\": " + std::to_string(R.w) + ", \"height\": " + std::to_string(R.h) + ", \"layout\": \"" + (R.nv12 ? "nv12" : "i420") + "\",\n";
        js += "      \"raw_bytes\": " + std::to_string((unsigned long long)R.raw_bytes) + ",\n";
        js += "      \"stream_bytes\": {\"none\": " + std::to_string((unsigned long long)R.stream_bytes[0]) + ", \"direct\": " + std::to_string((unsigned long long)R.stream_bytes[1]) + ", \"fifo\": " + std::to_string((unsigned long long)R.stream_bytes[2]) + "},\n";
        js += "      \"bpp\": {\"none\": " + jnum(R.bpp[0]) + ", \"direct\": " + jnum(R.bpp[1]) + ", \"fifo\": " + jnum(R.bpp[2]) + "},\n";
        js += "      \"group_rows\": " + std::to_string(R.group_rows) + ", \"blocks_per_row\": " + std::to_string(R.blocks_per_row) + ", \"blocks_total\": " + std::to_string(R.blocks_total) + ",\n";
        js += "      \"verify_ok\": " + std::string(R.verify_ok ? "true" : "false") + ",\n";
        js += "      \"mismatches\": " + std::to_string((unsigned long long)R.mismatches) + ",\n";
        js += "      \"cpu_checks\": " + std::to_string(R.cpu_checks) + ", \"cpu_failures\": " + std::to_string(R.cpu_failures) + ",\n";
        js += "      \"consumer_checks\": " + std::to_string(R.consumer_checks) + ", \"consumer_failures\": " + std::to_string(R.consumer_failures) + ", \"consumer_ok\": " + std::string(R.consumer_ok ? "true" : "false") + ",\n";
        js += "      \"verify\": [\n";
        for (size_t i = 0; i < R.verify_labels.size(); ++i) {
            js += "        {\"label\": \"" + R.verify_labels[i] + "\", \"mismatches\": " + std::to_string((unsigned long long)R.verify_mismatches[i]) + ", \"device_errors\": " + std::to_string((unsigned long long)R.verify_errors[i]) + "}" + (i + 1 < R.verify_labels.size() ? "," : "") + "\n";
        }
        js += "      ],\n";
        js += "      \"ops\": [\n";
        for (size_t i = 0; i < R.ops.size(); ++i) {
            const double px = (double)R.w * (double)R.h;
            js += "        {\"name\": \"" + R.ops[i] + "\", \"unit\": \"us\", \"inner\": " + std::to_string(R.inner_used[i]) +
                  ", \"median\": " + jnum(R.us[i].median) + ", \"min\": " + jnum(R.us[i].min) + ", \"p95\": " + jnum(R.us[i].p95) +
                  ", \"max\": " + jnum(R.us[i].max) + ", \"mpps_median\": " + jnum(px / (R.us[i].median * 1e-6) / 1e6) + "}" + (i + 1 < R.ops.size() ? "," : "") + "\n";
        }
        js += "      ],\n";
        js += "      \"memory\": {\n";
        js += "        \"timed_resident_own_bytes\": " + std::to_string((unsigned long long)R.timed_resident_own_bytes) + ",\n";
        js += "        \"free_with_timed_bytes\": " + std::to_string((unsigned long long)R.free_with_timed_bytes) + ",\n";
        js += "        \"scenario_free_before_bytes\": " + std::to_string((unsigned long long)R.scenario_free_before_bytes) + ",\n";
        js += "        \"total_bytes\": " + std::to_string((unsigned long long)R.total_bytes) + ",\n";
        js += "        \"probes\": [\n";
        for (size_t i = 0; i < R.probes.size(); ++i) {
            const ScenarioResult::MemProbe& mp = R.probes[i];
            js += "          {\"name\": \"" + mp.name + "\", \"own_alloc_bytes\": " + std::to_string((unsigned long long)mp.own_alloc_bytes) +
                  ", \"free_before_bytes\": " + std::to_string((unsigned long long)mp.free_before) + ", \"free_after_alloc_bytes\": " + std::to_string((unsigned long long)mp.free_after_alloc) +
                  ", \"free_after_free_bytes\": " + std::to_string((unsigned long long)mp.free_after_free) + ", \"total_bytes\": " + std::to_string((unsigned long long)mp.total) + ", \"parts\": [";
            for (size_t k = 0; k < mp.parts.size(); ++k) {
                js += "{\"name\": \"" + mp.parts[k].name + "\", \"bytes\": " + std::to_string((unsigned long long)mp.parts[k].bytes) + "}" + (k + 1 < mp.parts.size() ? ", " : "");
            }
            js += std::string("]}") + (i + 1 < R.probes.size() ? "," : "") + "\n";
        }
        js += "        ]\n      }\n";
        js += std::string("    }") + (si + 1 < results.size() ? "," : "") + "\n";
    }
    js += "  ]\n}\n";
    {
        std::ofstream out(out_path.c_str(), std::ios::binary);
        if (!out) { std::fprintf(stderr, "cannot write %s\n", out_path.c_str()); return 2; }
        out.write(js.data(), (std::streamsize)js.size());
    }
    std::printf("wrote %s\n", out_path.c_str());
    bool all_ok = true;
    for (const auto& R : results) if (!R.verify_ok) all_ok = false;
    std::printf("VERIFY: %s (%zu scenarios)\n", all_ok ? "ALL PASS" : "FAILURES", results.size());
    return all_ok ? 0 : 1;
}
