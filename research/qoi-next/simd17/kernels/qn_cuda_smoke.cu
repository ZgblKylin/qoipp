/* qn_cuda_smoke.cu - minimal SIMT compile smoke for the warp-cooperative mapping.
 * A 16-lane group computes the 4-step LEFT prefix sum with __shfl_up_sync(width=16). */
extern "C" __global__ void qn_left_prefix16(unsigned char *out, const unsigned char *in, unsigned char prev)
{
    unsigned lane = threadIdx.x & 15u;
    unsigned x = (unsigned)in[threadIdx.x];
    #pragma unroll
    for (int d = 1; d < 16; d <<= 1) {
        unsigned up = __shfl_up_sync(0xffffffffu, x, (unsigned)d, 16);
        if (lane >= (unsigned)d) x += up;
    }
    out[threadIdx.x] = (unsigned char)(x + prev);
}