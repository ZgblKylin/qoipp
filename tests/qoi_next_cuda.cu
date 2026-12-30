#define QOI_NEXT_NO_STDIO
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
#include "qoi_next_cuda.cuh"
#include <cstdio>
#include <vector>

#define CUDA_OK(call) do { cudaError_t rc = (call); if (rc != cudaSuccess) { \
    std::fprintf(stderr, "%s at line %d: %s\n", #call, __LINE__, cudaGetErrorString(rc)); \
    std::exit(1); } } while (0)
#define REQUIRE(x) do { if (!(x)) { std::fprintf(stderr, "%s at line %d\n", #x, __LINE__); \
    std::exit(1); } } while (0)

using buffer = std::vector<qn_byte>;
static unsigned state = 42;
static unsigned rand32() {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static int test(unsigned w, unsigned h, unsigned fmt, unsigned kind) {
    qoi_next_desc d = {w,h,qn_byte(fmt),qn_byte(kind%2)}, dst = {};
    size_t n = qoi_next_size(&d), cap = qoi_next_bound(&d);
    if (!n) return 0;
    buffer pixels(n), wire(cap), gpu(cap), restored(n);
    for (size_t i = 0; i < n; i++) {
        switch (kind) {
        case 0: pixels[i] = 0; break;
        case 1: pixels[i] = qn_byte(rand32()); break;
        case 2: pixels[i] = qn_byte(30 + (i/111)%12 + (rand32() & 7)); break;
        case 3: pixels[i] = i%23 ? 255 : qn_byte(rand32()); break;
        case 4: pixels[i] = qn_byte(i % w); break;
        case 6: pixels[i] = qn_byte(i%w + 11*(i/w)); break;
        default: pixels[i] = qn_byte(rand32() % (1u << ((i/257)%9))); break;
        }
    }
    size_t size = qoi_next_encode_into(wire.data(), cap, pixels.data(), n, &d), used;
    REQUIRE(size && size <= cap);
    qn_byte *src, *encoded, *scratch;
    CUDA_OK(cudaMalloc(&src, n));
    CUDA_OK(cudaMalloc(&encoded, cap));
    CUDA_OK(cudaMalloc(&scratch, cap));
    auto error = reinterpret_cast<unsigned *>(scratch);
    CUDA_OK(cudaMemcpy(src, pixels.data(), n, cudaMemcpyHostToDevice));
    CUDA_OK(qoi_next_cuda::encode_into(encoded, cap, src, n, &d, scratch, cap, &used));
    REQUIRE(used <= cap);
    CUDA_OK(cudaMemcpy(gpu.data(), encoded, used, cudaMemcpyDeviceToHost));
    if (used != size || std::memcmp(wire.data(), gpu.data(), size)) {
        size_t i = 0;
        while (i < size && i < used && wire[i] == gpu[i]) i++;
        std::fprintf(stderr, "mismatch %ux%u fmt %02x kind %u: CPU %zu GPU %zu offset %zu\n",
                     w, h, fmt, kind, size, used, i);
        std::exit(1);
    }
    REQUIRE(qoi_next_decode_into(restored.data(), n, gpu.data(), used, &dst, fmt));
    REQUIRE(restored == pixels);
    CUDA_OK(cudaMemcpy(encoded, wire.data(), size, cudaMemcpyHostToDevice));
    CUDA_OK(cudaMemset(src, 0x5e, n));
    CUDA_OK(qoi_next_cuda::decode_into(src, n, encoded, size, &dst, int(fmt), error));
    CUDA_OK(cudaMemcpy(restored.data(), src, n, cudaMemcpyDeviceToHost));
    REQUIRE(restored == pixels && dst.width == w && dst.height == h &&
            dst.format == fmt && dst.colorspace == d.colorspace);
    REQUIRE(qoi_next_cuda::decode_into(src, n, encoded, size-1, &dst, fmt, error)
            == cudaErrorInvalidValue);
    if (kind == 3) {
        CUDA_OK(cudaMemset(encoded+16, 0xff, 4));
        REQUIRE(qoi_next_cuda::decode_into(src, n, encoded, size, &dst, fmt, error)
                == cudaErrorInvalidValue);
    }
    CUDA_OK(cudaFree(scratch));
    CUDA_OK(cudaFree(encoded));
    CUDA_OK(cudaFree(src));
    return 1;
}

int main() {
    int count = 0;
    for (unsigned f = 0; f < 256; f++) count += test(258, 66, f, f%6);
    REQUIRE(count == 94);
    for (unsigned f : {3, 4, 0x44, 0x88, 0x90, 0xb0, 0xc0, 0xc8, 0xd0, 0xd4})
        for (unsigned w : {1, 7, 8, 16, 17, 255, 256, 257, 514})
            for (unsigned k = 0; k < 6; k++) count += test(w, w == 1 ? 1 : 64+(k%3), f, k);
    for (unsigned f : {3, 4, 0xb0, 0xd4}) {
        count += test(1920, 1080, f, 5);
        count += test(257, 65, f, 6);
    }
    std::printf("CUDA: %d byte-identical streams and CPU/GPU cross-decodes passed\n", count);
}
