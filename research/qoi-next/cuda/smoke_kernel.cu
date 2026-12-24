// Minimal CUDA smoke test for the QOI Next CUDA workflow.
// One vector-add kernel verifies that the Windows native toolchain can compile,
// launch, synchronise and read back device results.
#include <cuda_runtime.h>
#include <cstdio>
#include <cstdlib>
#include <vector>

#define CHECK(x) do { cudaError_t e = (x); if (e != cudaSuccess) { \
    std::fprintf(stderr, "CUDA error %d (%s) at %s:%d\n", (int)e, cudaGetErrorString(e), __FILE__, __LINE__); \
    std::exit(2); } } while (0)

__global__ void saxpy_kernel(const float* a, const float* b, float* c, int n, float k) {
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n) c[i] = k * a[i] + b[i];
}

int main() {
    int drv = 0, rt = 0, count = 0;
    CHECK(cudaDriverGetVersion(&drv));
    CHECK(cudaRuntimeGetVersion(&rt));
    CHECK(cudaGetDeviceCount(&count));
    std::printf("cuda driver version: %d\n", drv);
    std::printf("cuda runtime version: %d\n", rt);
    std::printf("device count: %d\n", count);
    for (int d = 0; d < count; ++d) {
        cudaDeviceProp p;
        CHECK(cudaGetDeviceProperties(&p, d));
        size_t free_b = 0, total_b = 0;
        CHECK(cudaSetDevice(d));
        CHECK(cudaMemGetInfo(&free_b, &total_b));
        std::printf("device %d: %s sm_%d%d SMs=%d global_mem=%zu free=%zu\n", d, p.name,
                    p.major, p.minor, p.multiProcessorCount, (size_t)p.totalGlobalMem, free_b);
    }
    CHECK(cudaSetDevice(0));
    const int n = 1 << 20;
    std::vector<float> ha(n), hb(n), hc(n, 0.0f), href(n);
    for (int i = 0; i < n; ++i) { ha[i] = (float)(i % 97) * 0.5f; hb[i] = (float)(i % 31); href[i] = 2.0f * ha[i] + hb[i]; }
    float *da = nullptr, *db = nullptr, *dc = nullptr;
    CHECK(cudaMalloc(&da, n * sizeof(float)));
    CHECK(cudaMalloc(&db, n * sizeof(float)));
    CHECK(cudaMalloc(&dc, n * sizeof(float)));
    CHECK(cudaMemcpy(da, ha.data(), n * sizeof(float), cudaMemcpyHostToDevice));
    CHECK(cudaMemcpy(db, hb.data(), n * sizeof(float), cudaMemcpyHostToDevice));
    CHECK(cudaMemset(dc, 0, n * sizeof(float)));
    cudaEvent_t ev0, ev1;
    CHECK(cudaEventCreate(&ev0)); CHECK(cudaEventCreate(&ev1));
    const int block = 256, grid = (n + block - 1) / block;
    for (int i = 0; i < 10; ++i) saxpy_kernel<<<grid, block>>>(da, db, dc, n, 2.0f);
    CHECK(cudaGetLastError());
    CHECK(cudaDeviceSynchronize());
    float ms = 0.0f;
    CHECK(cudaEventRecord(ev0));
    const int reps = 100;
    for (int i = 0; i < reps; ++i) saxpy_kernel<<<grid, block>>>(da, db, dc, n, 2.0f);
    CHECK(cudaEventRecord(ev1));
    CHECK(cudaEventSynchronize(ev1));
    CHECK(cudaEventElapsedTime(&ms, ev0, ev1));
    CHECK(cudaMemcpy(hc.data(), dc, n * sizeof(float), cudaMemcpyDeviceToHost));
    int bad = 0;
    for (int i = 0; i < n; ++i) if (hc[i] != href[i]) bad++;
    std::printf("saxpy n=%d grid=%d block=%d reps=%d avg_ms=%.4f mismatches=%d\n", n, grid, block, reps, ms / reps, bad);
    std::printf("SMOKE_RESULT: %s\n", bad == 0 ? "PASS" : "FAIL");
    CHECK(cudaFree(da)); CHECK(cudaFree(db)); CHECK(cudaFree(dc));
    CHECK(cudaEventDestroy(ev0)); CHECK(cudaEventDestroy(ev1));
    return bad == 0 ? 0 : 1;
}
