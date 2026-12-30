/* qpu_dec_packed.h - pointer-state decode hooks shared by tight packed RGB/RGBA fast paths. */
#define QPU_DEC_STATE unsigned char *dp = dst, *dend = dst + total * QPU_CH; \
    unsigned char *row1 = dst + (size_t)width * QPU_CH; \
    size_t stride = (size_t)width * QPU_CH;
#define QPU_DEC_ADVANCE(n)
#define QPU_DEC_MORE (dp < dend)
#define QPU_DEC_HAS_UP (dp >= row1)
#define QPU_DEC_RUN_OK(n) ((n) * QPU_CH <= (size_t)(dend - dp))
#define QPU_DEC_UP_VALUE qpu_get32(dp - stride)
#define QPU_DEC_UPCOPY(n) (dp = qpu_upcopy_ptr(dp, (n), stride, QPU_CH))
