/* Optional CUDA implementation. Include after qoi_next.h in the one .cu file
 * defining QOI_NEXT_IMPLEMENTATION. Device buffers must be disjoint. The two
 * host entry points at the end use the default stream and synchronize before
 * returning. No device allocation, no CPU staging of image or tile contents. */
#ifndef QOI_NEXT_CUDA_CUH
#define QOI_NEXT_CUDA_CUH
#ifndef QOI_NEXT_IMPLEMENTED
#error Include the implementation of qoi_next.h first
#endif
#include <cuda_runtime.h>

namespace qoi_next_cuda {
namespace detail {
using byte = qn_byte;
using word = unsigned long long;
constexpr unsigned full = 0xffffffffu;

struct tile {
    unsigned x, y, w, h, plane, channels, scratch;
};

/* A warp owns one tile, and each lane owns eight adjacent samples. */
__device__ inline tile locate(const qn_image &im, unsigned index) {
    unsigned offset = 0, channels = im.model < 2 ? im.model+3 : 1;
    for (unsigned c = 0; ; c += channels) {
        qn_plane p = im.plane[c];
        unsigned cols = (p.w+QN_W-1)/QN_W;
        unsigned tiles = cols*((p.h+QN_H-1)/QN_H);
        if (index < tiles) {
            unsigned x = index%cols * QN_W, y = index/cols * QN_H;
            unsigned h = min(p.h-y, unsigned(QN_H));
            offset += channels*(y*(p.w+cols) + h*(x+x/QN_W));
            return {x, y, min(p.w-x, unsigned(QN_W)), h, c, channels, offset};
        }
        offset += channels*(p.w+cols)*p.h;
        index -= tiles;
    }
}

__device__ inline unsigned address(const qn_plane &p, unsigned x, unsigned y) {
    if (p.step) return p.start + (y*p.w+x)*p.step;
    return ((y/2)*p.w+(x&~1u))*3 + (y&1)*2 + (x&1);
}

__device__ inline unsigned get32(const byte *p) {
    return p[0] | p[1]<<8 | p[2]<<16 | unsigned(p[3])<<24;
}

__device__ inline void put32(byte *p, unsigned v) {
    for (int i = 0; i < 4; i++) p[i] = byte(v >> (8*i));
}

__device__ inline unsigned scan(unsigned v, unsigned lane) {
    #pragma unroll
    for (unsigned step = 1; step < 32; step *= 2) {
        unsigned other = __shfl_up_sync(full, v, step);
        if (lane >= step) v += other;
    }
    return v;
}

__device__ inline unsigned length(unsigned code) {
    return code <= 8 ? code : code-8;
}

__device__ inline void write_octet(byte *dst, word x, unsigned n) {
    for (unsigned j = 0; j < n; j++) dst[j] = byte(x >> (8*j));
}

/* Eight independent byte lanes. The high bits prevent borrows from
 * crossing byte boundaries, as in the C implementation. */
__device__ inline word sub(word x, word y) {
    return ((x | QN_HIGH) - (y & ~QN_HIGH)) ^ ((x ^ ~y) & QN_HIGH);
}

__device__ inline word add(word x, word y) {
    return ((x & ~QN_HIGH) + (y & ~QN_HIGH)) ^ ((x ^ y) & QN_HIGH);
}

__device__ inline word zigzag(word d) {
    return ((d & ~QN_HIGH)<<1) ^ (((d & QN_HIGH)>>7)*255);
}

__device__ inline unsigned fold(word x) {
    unsigned v = unsigned(x | (x >> 32));
    v |= v >> 16;
    return (v | (v >> 8)) & 255;
}

__device__ inline unsigned pack(word z, unsigned used, unsigned mask, bool dense, word &payload) {
    unsigned k = 32u-__clz(used), count = __popc(mask);
    if (!dense && count+1 < k) {
        payload = mask;
        unsigned pos = 8;
        for (unsigned j = 0; j < 8; j++, z >>= 8) {
            if (byte(z)) {
                payload |= word(byte(z)) << pos;
                pos += 8;
            }
        }
        return count+9;
    }
    if (!dense && k > 1 && z == byte(z)*word(QN_ONES)) {
        payload = byte(z);
        return 9;
    }
    payload = 0;
    #pragma unroll
    for (unsigned i = 0; i < 8; i++) payload |= word(byte(z>>(8*i))) << (k*i);
    return k;
}

/* Compare the same two sampled octets as the C encoder. Only the
 * encoder uses this estimate. The row opcode tells the decoder. */
__device__ inline unsigned width(word x) {
    return 32u-__clz(fold((x ^ (x << 1)) >> 8));
}

__device__ inline bool gradient_row(word x, word up, unsigned w) {
    word d = x-up;
    unsigned widths = width(d) | (width(sub(d, d<<8)) << 8);
    unsigned sum = __shfl_sync(full, widths, w/32) + __shfl_sync(full, widths, 3*(w/32));
    return (sum & 255) > (sum >> 8)+1;
}

__device__ inline unsigned encode_row(byte *dst, word x, word up, unsigned n,
                                      unsigned w, bool first, bool rgb, bool &raw) {
    unsigned lane = threadIdx.x & 31, ref = __shfl_sync(full, unsigned(byte(x)), 0);
    unsigned last = __shfl_sync(full, unsigned(byte(x >> (8*((w-1)&7)))), (w-1)/8);
    word d = sub(x, up);
    bool literal = raw && w == QN_W && ref != last &&
        __all_sync(full, (lane&7) != 0 || (fold(zigzag(d))&192) == 192);
    raw = false;
    if (rgb && __all_sync(full, x == up)) {
        if (!lane) dst[0] = 0;
        return 1;
    }
    word valid = n == 8 ? ~word(0) : (word(1) << (8*n))-1;
    if (__all_sync(full, x == ((word(QN_ONES)*ref)&valid))) {
        if (!lane) {
            dst[0] = QN_FILL;
            dst[1] = byte(ref);
        }
        return 2;
    }

    bool gradient = first || (w >= 64 && gradient_row(x, up, w));
    if (gradient) {
        unsigned left = __shfl_up_sync(full, unsigned(d>>56), 1);
        d = sub(d, (d<<8) | (lane ? left : 0));
    }
    word z = zigzag(d) & valid;
    word flags = ((((z & ~QN_HIGH) + ~QN_HIGH) | z) & QN_HIGH) >> 7;
    unsigned mask = unsigned((flags*0x0102040810204080ull)>>56);
    unsigned blocks = (w+15)/16;
    bool dense = blocks == 16 && __all_sync(full, (lane&7) != 4 ||
        (unsigned(z) != unsigned(z>>32) && !(z & (QN_ONES*224))));
    word payload;
    unsigned tag = pack(z, fold(z), mask, dense, payload);
    unsigned len = length(tag), end = scan(len, lane);
    unsigned total = __shfl_sync(full, end, 31);
    unsigned lo = __shfl_sync(full, tag, 2*(lane&15));
    unsigned hi = __shfl_sync(full, tag, 2*(lane&15)+1);
    unsigned pair = lo | hi<<4;
    unsigned zeros = dense ? 0 : __popc(__ballot_sync(full, lane < blocks && pair == 0));
    unsigned base = __shfl_sync(full, tag, 0);
    if (zeros >= 3 || base > 8) base = 0;
    unsigned present = __ballot_sync(full, lane < blocks && pair != base*17);
    unsigned count = __popc(present);
    if (blocks == 16) {
        /* Match the reference encoder's second candidate and tie break. */
        unsigned alt = __shfl_sync(full, tag, 16);
        unsigned quarter = __shfl_sync(full, tag, 8);
        if (alt == base) alt = quarter;
        if (alt > 8) alt = 0;
        unsigned other = __ballot_sync(full, lane < blocks && pair != alt*17);
        if (__popc(other) < count) {
            base = alt;
            present = other;
            count = __popc(other);
        }
    }
    bool compact = count+2 < blocks;
    unsigned head = compact ? 3+count : 1+blocks;
    if (literal || head+total > w) {
        if (!lane) dst[0] = QN_RAW;
        if (n) write_octet(dst+1+lane*8, x, n);
        raw = true;
        return w+1;
    }
    if (!lane) {
        dst[0] = byte((compact ? QN_MASK+base : QN_PACKED) | (gradient ? 128 : 0));
        if (compact) {
            dst[1] = byte(present);
            dst[2] = byte(present>>8);
        }
    }
    if (lane < blocks) {
        if (!compact) dst[1+lane] = byte(pair);
        else if ((present>>lane)&1)
            dst[3+__popc(present & ((1u<<lane)-1))] = byte(pair);
    }
    if (len) write_octet(dst+head+end-len, payload, len);
    return head+total;
}

__global__ void compress(qn_image im, const byte *pixels, byte *temp, byte *frame) {
    unsigned id = (blockIdx.x*blockDim.x+threadIdx.x)/32, lane = threadIdx.x & 31;
    if (id >= im.tiles) return;
    tile t = locate(im, id);
    byte *dst = temp+t.scratch;
    unsigned pos = 0, run = 0, n = min(t.w, lane*8+8) - min(t.w, lane*8);
    word previous[4] = {}, current[4] = {};
    bool raw[4] = {};
    for (unsigned y = 0; y < t.h; y++) {
        bool same = true; /* previous starts at the virtual zero row. */
        for (unsigned c = 0; c < t.channels; c++) {
            const qn_plane &p = im.plane[t.plane+c];
            unsigned col = t.x+lane*8;
            word x = 0;
            /* A full octet with constant stride needs one address calculation. */
            if (n == 8 && p.step) {
                const byte *s = pixels+address(p, col, t.y+y);
                #pragma unroll
                for (unsigned j = 0; j < 8; j++) x |= word(s[j*p.step]) << (8*j);
            } else for (unsigned j = 0; j < n; j++)
                x |= word(pixels[address(p, col+j, t.y+y)]) << (8*j);
            if (c == 1 || c == 2) x = sub(x, current[0]);
            current[c] = x;
            same &= x == previous[c];
        }
        if (__all_sync(full, same)) {
            if (!run) pos++;
            run++;
            if (!lane) dst[pos-1] = byte(run);
        } else {
            run = 0;
            for (unsigned c = 0; c < t.channels; c++) {
                pos += encode_row(dst+pos, current[c], previous[c], n, t.w,
                                  !y, t.channels > 1, raw[c]);
                previous[c] = current[c];
            }
        }
    }
    if (!lane) put32(frame+QN_HEADER+4*id, pos);
}

/* Only four bytes per tile pass through this scan. No host round trip. */
__global__ void index_tiles(byte *frame, unsigned count) {
    unsigned end = QN_HEADER+4*count;
    for (unsigned i = 0; i < count; i++) {
        byte *p = frame+QN_HEADER+4*i;
        end += get32(p);
        put32(p, end);
    }
}

__global__ void collect(qn_image im, const byte *temp, byte *frame) {
    unsigned id = blockIdx.x;
    tile t = locate(im, id);
    const byte *p = frame+QN_HEADER+4*id;
    unsigned start = id ? get32(p-4) : QN_HEADER+4*im.tiles;
    unsigned size = get32(p)-start;
    for (unsigned i = threadIdx.x; i < size; i += blockDim.x)
        frame[start+i] = temp[t.scratch+i];
}

__device__ inline word unpack(const byte *p, unsigned tag, bool &ok) {
    word x = 0;
    if (tag <= 8) {
        for (unsigned j = 0; j < tag; j++) x |= word(p[j]) << (8*j);
        word z = 0;
        #pragma unroll
        for (unsigned j = 0; j < 8; j++)
            z |= ((x >> (j*tag)) & ((1u<<tag)-1)) << (8*j);
        return z;
    }
    if (tag == 9) return p[0]*word(QN_ONES);
    unsigned mask = *p++;
    if (__popc(mask) != tag-9) {
        ok = false;
        return 0;
    }
    for (unsigned j = 0; j < 8; j++)
        if ((mask>>j)&1) x |= word(*p++) << (8*j);
    return x;
}

/* Failure is warp-uniform: no lane may return while its peers still need it
 * for a prefix sum, vote or broadcast. */
__device__ inline unsigned decode_row(const byte *src, unsigned len, word &row,
                                      unsigned w, unsigned n) {
    unsigned lane = threadIdx.x & 31, op = src[0];
    if (!op) return 1;
    if (op == QN_RAW || op == QN_FILL) {
        unsigned size = op == QN_RAW ? 1+w : 2;
        if (size > len) return 0;
        row = 0;
        for (unsigned j = 0; j < n; j++)
            row |= word(src[op == QN_RAW ? 1+lane*8+j : 1]) << (8*j);
        return size;
    }
    bool gradient = (op & 128) != 0;
    op &= 127;
    if (op < QN_PACKED || op > QN_MASK+8) return 0;
    unsigned blocks = (w+15)/16, i = lane/2;
    unsigned prefix = 1, mask = (1u<<blocks)-1, pair = 0;
    if (op >= QN_MASK) {
        if (len < 3) return 0;
        prefix = 3;
        mask = src[1] | src[2]<<8;
        if (mask >> blocks) return 0;
        if (i < blocks) pair = (op-QN_MASK)*17;
    }
    unsigned head = prefix+__popc(mask);
    if (head > len) return 0;
    if ((mask>>i)&1) pair = src[prefix+__popc(mask & ((1u<<i)-1))];
    unsigned tag = (pair >> ((lane&1)*4)) & 15;
    unsigned bytes = length(tag), end = scan(bytes, lane);
    unsigned size = head+__shfl_sync(full, end, 31);
    if (size > len) return 0;
    bool ok = true;
    word z = unpack(src + head + (end-bytes), tag, ok);
    if (!__all_sync(full, ok)) return 0;
    word d = ((z>>1) & ~QN_HIGH) ^ ((z & QN_ONES)*255);
    if (gradient) {
        /* Scan four pairs locally, then carry between lanes with one warp scan. */
        constexpr word ones = QN_ONES & QN_PAIRS;
        word b = (d>>8) & QN_PAIRS;
        word sums = ((d & QN_PAIRS) + b)*ones;
        unsigned total = unsigned(sums>>48);
        word v = sums + (scan(total, lane)-total)*ones;
        d = ((v-b) & QN_PAIRS) | ((v<<8) & ~QN_PAIRS);
    }
    word valid = n == 8 ? ~word(0) : (word(1) << (8*n))-1;
    row = add(d, row) & valid;
    return size;
}

__global__ void decompress(qn_image im, const byte *frame, unsigned size,
                           byte *pixels, unsigned *error) {
    unsigned id = (blockIdx.x*blockDim.x+threadIdx.x)/32, lane = threadIdx.x & 31;
    if (id >= im.tiles) return;
    tile t = locate(im, id);
    unsigned base = QN_HEADER+4*im.tiles;
    const byte *p = frame+QN_HEADER+4*id;
    unsigned pos = id ? get32(p-4) : base, end = get32(p);
    if (pos < base || pos >= end || end > size || (id+1 == im.tiles && end != size)) {
        if (!lane) atomicExch(error, 1u);
        return;
    }
    unsigned n = min(t.w, lane*8+8) - min(t.w, lane*8);
    word rows[4] = {};
    unsigned run = 0;
    for (unsigned y = 0; y < t.h; y++) {
        if (!run && pos < end && frame[pos] && frame[pos] < QN_RAW)
            run = frame[pos++];
        if (run) {
            run--;
        } else {
            for (unsigned c = 0; c < t.channels; c++) {
                unsigned taken = pos == end ? 0 :
                    decode_row(frame+pos, end-pos, rows[c], t.w, n);
                if (!taken) {
                    if (!lane) atomicExch(error, 1u);
                    return;
                }
                pos += taken;
            }
        }
        for (unsigned c = 0; c < t.channels; c++) {
            const qn_plane &p = im.plane[t.plane+c];
            unsigned col = t.x+lane*8;
            word x = c == 1 || c == 2 ? add(rows[c], rows[0]) : rows[c];
            if (n == 8 && p.step) {
                byte *s = pixels+address(p, col, t.y+y);
                #pragma unroll
                for (unsigned j = 0; j < 8; j++) s[j*p.step] = byte(x >> (8*j));
            } else for (unsigned j = 0; j < n; j++)
                pixels[address(p, col+j, t.y+y)] = byte(x >> (8*j));
        }
    }
    if (!lane && (run || pos != end)) atomicExch(error, 1u);
}
} // namespace detail

/* pixels, frame and workspace point to device memory. The descriptor and
 * written are host pointers. Allocate qoi_next_bound(desc) bytes for each
 * of frame and workspace. */
inline cudaError_t encode_into(void *frame, size_t cap, const void *pixels, size_t len,
                               const qoi_next_desc *desc, void *workspace,
                               size_t scratch_size, size_t *written) {
    qn_image im = {};
    if (!frame || !pixels || !workspace || !written || !qn_layout(&im, desc) ||
        len < im.bytes || cap < qoi_next_bound(desc) || scratch_size < im.bytes+im.rows)
        return cudaErrorInvalidValue;
    auto dst = static_cast<qn_byte *>(frame);
    qn_byte header[QN_HEADER] = {'q','o','i','n',2,qn_byte(im.model),desc->colorspace,0};
    qn_write32(header+8, desc->width);
    qn_write32(header+12, desc->height);
    cudaError_t code = cudaMemcpy(dst, header, sizeof header, cudaMemcpyHostToDevice);
    if (code != cudaSuccess) return code;
    auto tmp = static_cast<qn_byte *>(workspace);
    detail::compress<<<(im.tiles+3)/4,128>>>(im, static_cast<const qn_byte *>(pixels), tmp, dst);
    if ((code = cudaGetLastError()) != cudaSuccess) return code;
    detail::index_tiles<<<1,1>>>(dst, im.tiles);
    if ((code = cudaGetLastError()) != cudaSuccess) return code;
    detail::collect<<<im.tiles,128>>>(im, tmp, dst);
    if ((code = cudaGetLastError()) != cudaSuccess) return code;
    code = cudaMemcpy(header, dst+QN_HEADER+4*(im.tiles-1), 4, cudaMemcpyDeviceToHost);
    if (code == cudaSuccess) *written = qn_read32(header);
    return code;
}

/* error is a caller-owned, aligned device word. A rejected frame may have
 * partially written the output. All stream offsets are checked on device. */
inline cudaError_t decode_into(void *pixels, size_t cap, const void *frame, size_t len,
                               qoi_next_desc *desc, int format, unsigned *error) {
    qn_byte header[QN_HEADER];
    qoi_next_desc d;
    qn_image im = {};
    if (!pixels || !frame || !desc || !error || len < sizeof header || len > UINT32_MAX ||
        unsigned(format) > 255) return cudaErrorInvalidValue;
    cudaError_t code = cudaMemcpy(header, frame, sizeof header, cudaMemcpyDeviceToHost);
    if (code != cudaSuccess) return code;
    if (!qoi_next_info(header, len, &d)) return cudaErrorInvalidValue;
    if (format) d.format = qn_byte(format);
    if (!qn_layout(&im, &d) || im.model != header[5] || cap < im.bytes)
        return cudaErrorInvalidValue;
    if ((code = cudaMemset(error, 0, sizeof *error)) != cudaSuccess) return code;
    detail::decompress<<<(im.tiles+3)/4,128>>>(im, static_cast<const qn_byte *>(frame),
        unsigned(len), static_cast<qn_byte *>(pixels), error);
    if ((code = cudaGetLastError()) != cudaSuccess) return code;
    unsigned bad;
    code = cudaMemcpy(&bad, error, sizeof bad, cudaMemcpyDeviceToHost);
    if (code != cudaSuccess) return code;
    if (bad) return cudaErrorInvalidValue;
    *desc = d;
    return cudaSuccess;
}
} // namespace qoi_next_cuda
#endif
