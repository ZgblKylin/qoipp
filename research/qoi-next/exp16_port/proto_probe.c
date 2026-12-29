/* Disassembly probe: externally visible wrappers around prototype hot-path helpers. */
#include "ex16_port_proto.h"
uint64_t probe_rd64(const uint8_t *p) { return proto_rd64(p); }
uint64_t probe_rd64_off1(const uint8_t *p) { return proto_rd64(p + 1); }
void probe_wr64(uint8_t *p, uint64_t v) { proto_wr64(p, v); }
void probe_wr64_off1(uint8_t *p, uint64_t v) { proto_wr64(p + 1, v); }
uint64_t probe_pack8(uint64_t x, unsigned w) { return proto_pack8(x, w); }
uint64_t probe_unpack8(uint64_t p, unsigned w) { return proto_unpack8(p, w); }
uint64_t probe_line8(uint64_t u, uint64_t pv, unsigned w) { return proto_line8(u, pv, w); }
void probe_put16(uint8_t *d, uint64_t lo, uint64_t hi, unsigned w) { proto_put16(d, lo, hi, w); }
void probe_get16(const uint8_t *s, unsigned w, uint64_t *lo, uint64_t *hi) { proto_get16(s, w, lo, hi); }
uint64_t probe_bsub8(unsigned long a, unsigned long b) { return proto_bsub8((uint64_t)a, (uint64_t)b); }
unsigned probe_width(uint64_t d0, uint64_t d1) { return proto_width_d(d0, d1); }