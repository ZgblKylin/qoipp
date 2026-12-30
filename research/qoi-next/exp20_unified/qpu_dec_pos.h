/* qpu_dec_pos.h - position-based decode hooks for non-packed layouts. */
#define QPU_DEC_STATE size_t pos = 0u;
#define QPU_DEC_ADVANCE(n) pos += (n)
#define QPU_DEC_MORE (pos < total)
#define QPU_DEC_HAS_UP (pos >= width)
#define QPU_DEC_RUN_OK(n) ((n) <= total - pos)
