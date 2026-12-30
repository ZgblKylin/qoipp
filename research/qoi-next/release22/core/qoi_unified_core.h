/* qoi_unified_core.h - one-pass QOI-Plus core template, included once per trait/layout pair.
 * The instantiating block (in qoi_unified.h) defines the per-instance trait macros
 * QPU_ENC_FN, QPU_DEC_FN, QPU_ENC_SIG, QPU_DEC_SIG, QPU_CH (3/4), QPU_YUV (0/1), QPU_INIT
 * plus a shared layout hook group (QPU_DEC_STATE/ADVANCE/MORE/HAS_UP/RUN_OK, LOAD_AT/POS,
 * UP_VALUE/STORE/RUN/UPCOPY/AFTER_UP). The trait switch QPU_YUV selects the green-relative
 * RGB transform or the identity YUV transform at compile time.
 * Ops: INDEX64, DIFF, LUMA, WIDE_LUMA, RUN, UP_RUN, LUMA_A, OP_A, RGB, RGBA (exp19 order). */
QPU_LINKAGE size_t QPU_ENC_FN QPU_ENC_SIG {
    unsigned char *dst = (unsigned char *)out, *p;
    uint32_t cache[64], prev = QPU_INIT, x = 0u;
    size_t total, pos = 0u;
    total = (size_t)width * height;
    memset(cache, 0, sizeof cache);
    cache[qpu_hash(prev)] = prev;
    p = qpu_bytes(dst, 0x51u | (0x50u << 8) | (QPU_CH << 16) | (QPU_YUV << 24), 4u);
    p = qpu_bytes(p, width, 4u);
    p = qpu_bytes(p, height, 4u);
    while (pos < total) {
        uint32_t px = QPU_ENC_LOAD_AT(pos, total), u = 0u;
        if (px == prev) {
            size_t n = 1u, run;
            while (pos + n < total && QPU_ENC_LOAD_AT(pos + n, total) == prev) n++;
            for (run = n; run != 0u; ) {
                size_t k = run > 287u ? 287u : run;
                if (k <= 31u) *p++ = (unsigned char)(0xC0u + k - 1u);
                else p = qpu_bytes(p, 0xDFu | ((k - 32u) << 8), 2u);
                run -= k;
            }
            pos += n;
            x += (uint32_t)n;
            if (x >= width) {
                if (x < 2u * width) x -= width;
                else x %= width;
            }
            continue;
        }
        if (pos >= width) {
            u = QPU_ENC_LOAD_POS(pos - width);
            if (px == u) {
                size_t n = 1u;
                while (x + n < width && QPU_ENC_LOAD_AT(pos + n, total) == QPU_ENC_LOAD_POS(pos - width + n)) n++;
                if (n > 271u) n = 271u;
                if (n <= 15u) *p++ = (unsigned char)(0xE0u + n - 1u);
                else p = qpu_bytes(p, 0xEFu | ((n - 16u) << 8), 2u);
                pos += n;
                prev = QPU_ENC_LOAD_AT(pos - 1u, total);
                x += (uint32_t)n;
                if (x == width) x = 0u;
                continue;
            }
        }
        {
            uint32_t h = qpu_hash(px);
            if (cache[h] == px) {
                *p++ = (unsigned char)h;
            } else {
                uint32_t P = pos < width ? (prev & 0x00FFFFFFu) : qpu_pred(prev, u);
                uint32_t ar = ((px & 0xFFu) - (P & 0xFFu)) & 0xFFu;
                uint32_t ag = (((px >> 8) & 0xFFu) - ((P >> 8) & 0xFFu)) & 0xFFu;
                uint32_t ab = (((px >> 16) & 0xFFu) - ((P >> 16) & 0xFFu)) & 0xFFu;
#if QPU_CH == 4
                if ((px ^ prev) & 0xFF000000u) {
                    uint32_t q, t1, t2, tg, tr, tb;
#if QPU_YUV
                    q = ar;
                    t1 = ag;
                    t2 = ab;
#else
                    q = ag;
                    t1 = (ar - ag) & 0xFFu;
                    t2 = (ab - ag) & 0xFFu;
#endif
                    tg = (q + 8u) & 0xFFu;
                    tr = (t1 + 4u) & 0xFFu;
                    tb = (t2 + 4u) & 0xFFu;
                    if (((px ^ prev) & 0x00FFFFFFu) == 0u) {
                        p = qpu_bytes(p, 0xFCu | ((px >> 24) << 8), 2u);
                    } else if (tg < 16u && tr < 8u && tb < 8u) {
                        uint32_t v = (tg << 6) | (tr << 3) | tb;
                        p = qpu_bytes(p, (0xF8u | (v >> 8)) | ((v & 0xFFu) << 8) | ((px >> 8) & 0xFF0000u), 3u);
                    } else {
                        p = qpu_bytes(p, 0xFFu | (px << 8), 4u);
                        *p++ = (unsigned char)(px >> 24);
                    }
                } else
#endif
                {
                    uint32_t t = ((ar + 1u) & 0xFFu) | (((ag + 1u) & 0xFFu) << 8) | (((ab + 1u) & 0xFFu) << 16);
                    if ((t & 0xFCFCFCu) == 0u) {
                        *p++ = (unsigned char)(0x40u | ((t << 4) & 0x30u) | ((t >> 6) & 0x0Cu) | ((t >> 16) & 3u));
                    } else {
                        uint32_t q, t1, t2, tlg, tlr, tlb;
#if QPU_YUV
                        q = ar;
                        t1 = ag;
                        t2 = ab;
#else
                        q = ag;
                        t1 = (ar - ag) & 0xFFu;
                        t2 = (ab - ag) & 0xFFu;
#endif
                        tlg = (q + 32u) & 0xFFu;
                        tlr = (t1 + 8u) & 0xFFu;
                        tlb = (t2 + 8u) & 0xFFu;
                        if (tlg < 64u && tlr < 16u && tlb < 16u) {
                            p = qpu_bytes(p, (0x80u | tlg) | (((tlr << 4) | tlb) << 8), 2u);
                        } else {
                            uint32_t wg = (q + 64u) & 0xFFu, wr = (t1 + 32u) & 0xFFu, wb = (t2 + 32u) & 0xFFu;
                            if (wg < 128u && wr < 64u && wb < 64u) {
                                uint32_t v = (wg << 12) | (wr << 6) | wb;
                                p = qpu_bytes(p, (0xF0u | (v >> 16)) | (((v >> 8) & 0xFFu) << 8) |
                                              ((v & 0xFFu) << 16), 3u);
                            } else {
                                p = qpu_bytes(p, 0xFEu | (px << 8), 4u);
                            }
                        }
                    }
                }
                cache[h] = px;
            }
        }
        prev = px;
        pos++;
        x++;
        if (x == width) x = 0u;
    }
    return (size_t)(p - dst);
}

QPU_LINKAGE size_t QPU_DEC_FN QPU_DEC_SIG {
    uint32_t cache[64], prev = QPU_INIT;
    const unsigned char *sp = src + QPU_HEADER_SIZE, *send = src + size;
    size_t total = (size_t)width * height;
    QPU_DEC_STATE
    memset(cache, 0, sizeof cache);
    cache[qpu_hash(prev)] = prev;
    while (QPU_DEC_MORE) {
        unsigned b0;
        uint32_t px;
        if (sp >= send) return 0u;
        b0 = *sp++;
        if (QP_LIKELY(b0 < 0x40u)) {
            px = cache[b0];
#if QPU_CH == 3
            px |= 0xFF000000u;
#endif
        } else if (b0 < 0xC0u) {
            uint32_t pre, dd;
            if (b0 < 0x80u) {
                uint32_t raw = ((b0 >> 4) & 3u) | ((b0 & 0x0Cu) << 6) | ((b0 & 3u) << 16);
                dd = (raw + 0x007F7F7Fu) ^ 0x00808080u;
            } else {
                uint32_t b1;
                if (sp >= send) return 0u;
                b1 = *sp++;
#if QPU_YUV
                dd = qpu_dd_luma_yuv(b0 & 0x3Fu, b1 >> 4, b1 & 15u);
#else
                dd = qpu_dd_luma_rgb(b0 & 0x3Fu, b1 >> 4, b1 & 15u);
#endif
            }
            pre = QPU_DEC_HAS_UP ? qpu_pred(prev, QPU_DEC_UP_VALUE) : prev;
            px = qpu_pack_add(pre, dd) | (prev & 0xFF000000u);
            cache[qpu_hash(px)] = px;
        } else if (b0 < 0xE0u) {
            size_t n;
            if (b0 == 0xDFu) {
                if (sp >= send) return 0u;
                n = (size_t)*sp++ + 32u;
            } else {
                n = (size_t)b0 - 0xBFu;
            }
            if (!QPU_DEC_RUN_OK(n)) return 0u;
            QPU_DEC_RUN(n);
            QPU_DEC_ADVANCE(n);
            continue;
        } else if (b0 < 0xF0u) {
            size_t n;
            if (!QPU_DEC_HAS_UP) return 0u;
            if (b0 == 0xEFu) {
                if (sp >= send) return 0u;
                n = (size_t)*sp++ + 16u;
            } else {
                n = (size_t)b0 - 0xDFu;
            }
            if (!QPU_DEC_UP_OK(n)) return 0u;
            QPU_DEC_UPCOPY(n);
            QPU_DEC_ADVANCE(n);
            if (QPU_DEC_MORE) prev = QPU_DEC_AFTER_UP;
            continue;
        } else {
            uint32_t a = prev & 0xFF000000u;
            if (b0 < 0xF8u) {
                uint32_t v, pre, dd;
                if (send - sp < 2) return 0u;
                v = ((b0 & 7u) << 16) | ((uint32_t)sp[0] << 8) | sp[1];
                sp += 2;
#if QPU_YUV
                dd = qpu_dd_wide_yuv((v >> 12) & 0x7Fu, (v >> 6) & 0x3Fu, v & 0x3Fu);
#else
                dd = qpu_dd_wide_rgb((v >> 12) & 0x7Fu, (v >> 6) & 0x3Fu, v & 0x3Fu);
#endif
                pre = QPU_DEC_HAS_UP ? qpu_pred(prev, QPU_DEC_UP_VALUE) : prev;
                px = qpu_pack_add(pre, dd) | a;
            } else if (b0 < 0xFCu) {
#if QPU_CH == 4
                uint32_t pre, dd;
                if (send - sp < 2) return 0u;
#if QPU_YUV
                dd = qpu_dd_luma_a_yuv(((b0 & 3u) << 2) | (sp[0] >> 6), (sp[0] >> 3) & 7u, sp[0] & 7u);
#else
                dd = qpu_dd_luma_a_rgb(((b0 & 3u) << 2) | (sp[0] >> 6), (sp[0] >> 3) & 7u, sp[0] & 7u);
#endif
                pre = QPU_DEC_HAS_UP ? qpu_pred(prev, QPU_DEC_UP_VALUE) : prev;
                px = qpu_pack_add(pre, dd) | ((uint32_t)sp[1] << 24);
                sp += 2;
#else
                return 0u;
#endif
            } else if (b0 == 0xFCu) {
#if QPU_CH == 4
                if (sp >= send) return 0u;
                px = (prev & 0x00FFFFFFu) | ((uint32_t)*sp++ << 24);
#else
                return 0u;
#endif
            } else if (b0 == 0xFEu) {
                if (send - sp < 3) return 0u;
                px = a | sp[0] | ((uint32_t)sp[1] << 8) | ((uint32_t)sp[2] << 16);
                sp += 3;
            } else if (b0 == 0xFFu) {
#if QPU_CH == 4
                if (send - sp < 4) return 0u;
                px = qpu_get32(sp);
                sp += 4;
#else
                return 0u;
#endif
            } else {
                return 0u;
            }
            cache[qpu_hash(px)] = px;
        }
        QPU_DEC_STORE(px);
        prev = px;
        QPU_DEC_ADVANCE(1u);
    }
    if (sp != send) return 0u;
    return 1u;
}
#undef QPU_ENC_FN
#undef QPU_DEC_FN
#undef QPU_CH
#undef QPU_YUV
#undef QPU_INIT
