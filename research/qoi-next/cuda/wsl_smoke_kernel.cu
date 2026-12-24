// Device-only smoke kernel compiled for the WSL driver-API probe.
extern "C" __global__ void wsl_smoke_kernel(int* out, int n) {
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n) out[i] = out[i] + 1;
}
