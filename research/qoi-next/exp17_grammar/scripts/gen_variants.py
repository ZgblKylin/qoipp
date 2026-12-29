#!/usr/bin/env python3
from pathlib import Path
P = Path(__file__).resolve().parent.parent
V = P / 'variants'
src = (V / 'v2_A.h').read_text(encoding='utf-8')

half_plan = '''    if (n > 8u) {
        unsigned w0 = lo ? qn_width(lo, 0) : 0u, w1 = (hi & qn_himask(n)) ? qn_width(hi & qn_himask(n), 0) : 0u;
        unsigned cs = 1u + w0 + (w1 ? ((n - 8u) * w1 + 7u) / 8u : 0u);
        if (cs < best) { best = cs; tag = 12; pl->w = (uint8_t)(w0 | (w1 << 4)); }
    }
'''
half_plan_b = half_plan.replace('tag = 12;', 'tag = 15;')
sparse2_plan = '    if (c == 2u && 3u < best) { best = 3u; tag = 12; }\n'
esc3_plan = '        if (w >= 4u) { u0 = qn_add8(lo, 4u * QN_ONE); u1 = qn_add8(hi, 4u * QN_ONE); cs = (3u * n + 7u) / 8u + qn_sum_msb(qn_ge(u0, 7u)) + qn_sum_msb(qn_ge(u1, 7u)); if (cs < best) { best = cs; tag = 15; } }\n'
# plan final w
w_a = '    if (tag != 12u) pl->w = (uint8_t)(tag <= 8u ? w : (tag == 13u ? 2u : (tag == 14u ? 4u : (tag == 15u ? 3u : 0u))));\n'
w_b = '    if (tag != 15u) pl->w = (uint8_t)(tag <= 8u ? w : (tag == 13u ? 2u : (tag == 14u ? 4u : 0u)));\n'
w_c = '    pl->w = (uint8_t)(tag <= 8u ? w : (tag == 13u ? 2u : (tag == 14u ? 4u : (tag == 15u ? 3u : 0u))));\n'
# emit HALF block (current tag12)
half_emit_a = '''    if (tag == 12u) {
        unsigned w0 = w & 15u, w1 = w >> 4, m = n - 8u, nb = (m * w1 + 7u) / 8u;
        *p++ = (uint8_t)(w0 | (w1 << 4));
        if (w0) { uint8_t t[8]; qn_st64(t, qn_pack8(qn_add8(lo, (uint64_t)(1u << (w0 - 1u)) * QN_ONE), w0)); memcpy(p, t, w0); p += w0; }
        if (w1) { uint64_t v = qn_pack8(qn_add8(hi, (uint64_t)(1u << (w1 - 1u)) * QN_ONE), w1); for (i = 0; i < nb; i++) p[i] = (uint8_t)(v >> (8u * i)); p += nb; }
        return p;
    }
'''
half_emit_b = half_emit_a.replace('tag == 12u', 'tag == 15u')
sparse2_emit = '    if (tag == 12u) { unsigned bm = qn_compact_msb(qn_nzmask(lo)) | (qn_compact_msb(qn_nzmask(hi)) << 8), p0 = qn_ctz16(bm); bm &= bm - 1u; p[0] = (uint8_t)((p0 & 15u) | ((qn_ctz16(bm) & 15u) << 4)); p[1] = (uint8_t)qn_byte(lo, hi, p0); p[2] = (uint8_t)qn_byte(lo, hi, qn_ctz16(bm)); return p + 3; }\n'
emit_k_a = '    { unsigned k = tag == 13u ? 2u : (tag == 14u ? 4u : 3u), bias = 1u << (k - 1u), esc = (1u << k) - 1u, bm;\n'
emit_k_b = '    { unsigned k = tag == 13u ? 2u : 4u, bias = 1u << (k - 1u), esc = (1u << k) - 1u, bm;\n'
# get HALF block
half_get_a = '''    } else if (tag == 12u) {
        unsigned byte, w0, w1, m = n - 8u, nb; uint64_t c0 = 0, c1 = 0;
        if (n <= 8u || p >= end) return 0;
        byte = *p++; w0 = byte & 15u; w1 = byte >> 4;
        if (w0 > 8u || w1 > 8u) return 0;
        nb = (m * w1 + 7u) / 8u;
        if ((size_t)(end - p) < (size_t)w0 + nb) return 0;
        for (i = 0; i < w0; i++) c0 |= (uint64_t)p[i] << (8u * i);
        p += w0;
        for (i = 0; i < nb; i++) c1 |= (uint64_t)p[i] << (8u * i);
        p += nb;
        a = w0 ? qn_sub8(qn_unpack8(c0, w0), (uint64_t)(1u << (w0 - 1u)) * QN_ONE) : 0ull;
        b = w1 ? qn_sub8(qn_unpack8(c1, w1), (uint64_t)(1u << (w1 - 1u)) * QN_ONE) : 0ull;
        a &= qn_lomask(n); b &= qn_himask(n);
    }
'''
half_get_b = half_get_a.replace('} else if (tag == 12u) {', '} else if (tag == 15u) {')
sparse2_get = '    } else if (tag == 12u) { unsigned byte, p0, p1; if ((size_t)(end - p) < 3u) return 0; byte = p[0]; p0 = byte & 15u; p1 = byte >> 4; if (p1 <= p0 || p1 >= n) return 0; qn_putb(&a, &b, p0, p[1]); qn_putb(&a, &b, p1, p[2]); p += 3; }\n'
get_k_a = '        unsigned k = tag == 13u ? 2u : (tag == 14u ? 4u : 3u), bias = 1u << (k - 1u), esc = (1u << k) - 1u, bm;\n'
get_k_b = '        unsigned k = tag == 13u ? 2u : 4u, bias = 1u << (k - 1u), esc = (1u << k) - 1u, bm;\n'

def must(s, old, name):
    if old not in s:
        raise SystemExit('missing block: ' + name)
    return s

# ---- variant C: v1 SPARSE2/ESC3 restored, no HALF
c = src
c = must(c, half_plan, 'C half_plan'); c = c.replace(half_plan, '')
c = must(c, '    { unsigned cs = (n + 7u) / 8u + c; if (cs < best) { best = cs; tag = 11; } }\n', 'C sp8')
c = c.replace('    { unsigned cs = (n + 7u) / 8u + c; if (cs < best) { best = cs; tag = 11; } }\n', sparse2_plan + '    { unsigned cs = (n + 7u) / 8u + c; if (cs < best) { best = cs; tag = 11; } }\n')
c = must(c, w_a, 'C w'); c = c.replace(w_a, w_c)
c = must(c, half_emit_a, 'C half_emit'); c = c.replace(half_emit_a, sparse2_emit)
c = must(c, half_get_a, 'C half_get'); c = c.replace(half_get_a, sparse2_get)
(V / 'v2_C.h').write_text(c, encoding='utf-8')

# ---- variant B: HALF tag15 replaces ESC3, SPARSE2 kept at tag12
b = src
b = must(b, half_plan, 'B half_plan'); b = b.replace(half_plan, half_plan_b)
b = must(b, '    { unsigned cs = (n + 7u) / 8u + c; if (cs < best) { best = cs; tag = 11; } }\n', 'B sp8')
b = b.replace('    { unsigned cs = (n + 7u) / 8u + c; if (cs < best) { best = cs; tag = 11; } }\n', sparse2_plan + '    { unsigned cs = (n + 7u) / 8u + c; if (cs < best) { best = cs; tag = 11; } }\n')
b = must(b, esc3_plan, 'B esc3'); b = b.replace(esc3_plan, '')
b = must(b, w_a, 'B w'); b = b.replace(w_a, w_b)
# emit: tag12 -> sparse2, tag15 -> half, escape k 13/14
b = must(b, half_emit_a, 'B half_emit'); b = b.replace(half_emit_a, sparse2_emit + half_emit_b)
b = must(b, emit_k_a, 'B emit_k'); b = b.replace(emit_k_a, emit_k_b)
# get: rgb check tag14 only, tag12 -> sparse2, tag15 -> half, escape k 13/14
b = must(b, '    if (rgb && tag >= 14u) return 0;\n', 'B rgb check'); b = b.replace('    if (rgb && tag >= 14u) return 0;\n', '    if (rgb && tag == 14u) return 0;\n')
half_get_b2 = half_get_b.replace('    } else if (tag == 15u) {', '    else if (tag == 15u) {', 1)
b = must(b, half_get_a, 'B half_get'); b = b.replace(half_get_a, sparse2_get + half_get_b2)
b = must(b, get_k_a, 'B get_k'); b = b.replace(get_k_a, get_k_b)
(V / 'v2_B.h').write_text(b, encoding='utf-8')

# ---- B2R open-only charge variant of A
a2 = src.replace('rqc = (unsigned)rqlen + (rq_open ? 0u : 2u) + (rqrun_next ? 1u : 0u);',
                 'rqc = (unsigned)rqlen + (rq_open ? 0u : 2u) + ((!rq_open && rqrun_next) ? 1u : 0u);')
if a2 == src: raise SystemExit('B2R replace failed')
(V / 'v2_A_b2r_open.h').write_text(a2, encoding='utf-8')
a2b = b.replace('rqc = (unsigned)rqlen + (rq_open ? 0u : 2u) + (rqrun_next ? 1u : 0u);',
                'rqc = (unsigned)rqlen + (rq_open ? 0u : 2u) + ((!rq_open && rqrun_next) ? 1u : 0u);')
(V / 'v2_B_b2r_open.h').write_text(a2b, encoding='utf-8')
print('variants written')
