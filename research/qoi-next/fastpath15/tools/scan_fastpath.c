/* fastpath15 coverage scanner (research only, not a reference implementation).
 * Replicates c99ref14 encoder predicates over the old four layouts and reports
 * condition coverage plus rule cross-checks. No stream is produced.
 * Build: gcc -std=c99 -O2 -Wall -Wextra -o <ignored>/scan_fastpath tools/scan_fastpath.c
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <string.h>
#include <stdint.h>

/* ---------- selection-state helpers copied from c99ref14 ---------- */
static unsigned qn_width_val(unsigned m) {
    return m == 0 ? 0 : m < 4 ? 2 : m < 8 ? 3 : m < 16 ? 4 : m < 32 ? 5 : m < 64 ? 6 : m < 128 ? 7 : 8;
}
static unsigned qn_zz(unsigned d) { d &= 255u; return d < 128u ? d * 2u : 511u - d * 2u; }
typedef struct { uint32_t color[64], prev, tab2[256]; uint8_t hint[64]; } QnState;
static uint32_t qn_pack(int ch, unsigned r, unsigned g, unsigned b, unsigned a) {
    return ch == 4 ? (r << 24) | (g << 16) | (b << 8) | a : (r << 16) | (g << 8) | b;
}
static unsigned qn_hash(unsigned r, unsigned g, unsigned b, unsigned a) {
    return (3u * r + 5u * g + 7u * b + 11u * a) & 63u;
}
static unsigned qn_slot(uint32_t v, int ch) {
    if (ch == 4) return qn_hash(v >> 24, (v >> 16) & 255u, (v >> 8) & 255u, v & 255u);
    return qn_hash((v >> 16) & 255u, (v >> 8) & 255u, v & 255u, 255u);
}
static void qn_init(QnState *s, int ch) {
    for (int i = 0; i < 64; i++) s->color[i] = ch == 4 ? 0u : 0xFFFFFFFFu;
    memset(s->hint, 0, sizeof s->hint);
    memset(s->tab2, 0, sizeof s->tab2);
    s->prev = ch == 4 ? 0x000000FFu : 0u;
}
static void qn_note(QnState *s, int ch, uint32_t v) {
    if (v == s->prev) return;
    if (ch == 4) {
        unsigned r = v >> 24, g = (v >> 16) & 255u, b = (v >> 8) & 255u, k = qn_hash(r, g, b, v & 255u);
        s->tab2[(v * 2654435761u) >> 24] = v;
        s->color[k] = v; s->hint[qn_hash(r, g, b, 0)] = (uint8_t)k;
    } else s->color[qn_slot(v, 3)] = v;
    s->prev = v;
}
static void qn_code(QnState *s, int ch, uint32_t v, unsigned *outbits) {
    unsigned r, g, b, a = 255u, k, bits = 8;
    uint32_t pv = s->prev;
    unsigned pr, pg, pb, pa = 255u;
    uint64_t code = 0;
    if (ch == 4) { r = v >> 24; g = (v >> 16) & 255u; b = (v >> 8) & 255u; a = v & 255u; }
    else { r = (v >> 16) & 255u; g = (v >> 8) & 255u; b = v & 255u; }
    if (ch == 4) { pr = pv >> 24; pg = (pv >> 16) & 255u; pb = (pv >> 8) & 255u; pa = pv & 255u; }
    else { pr = (pv >> 16) & 255u; pg = (pv >> 8) & 255u; pb = pv & 255u; }
    k = qn_hash(r, g, b, a);
    if (s->color[k] == v) code = k;
    else {
        int dr = (int)((r - pr) & 255u), dg = (int)((g - pg) & 255u), db = (int)((b - pb) & 255u), rd, bd;
        if (dr >= 128) dr -= 256;
        if (dg >= 128) dg -= 256;
        if (db >= 128) db -= 256;
        rd = (dr - dg) & 255; bd = (db - dg) & 255;
        if (rd >= 128) rd -= 256;
        if (bd >= 128) bd -= 256;
        if (ch == 4 && a != pa) {
            unsigned slot = s->hint[qn_hash(r, g, b, 0)];
            if ((s->color[slot] >> 8) == (v >> 8)) {
                code = (0xC0u | (slot & 31u)) | ((uint64_t)(slot >> 5) << 8) | ((uint64_t)a << 9);
                bits = 17;
            } else {
                code = 0xFFu | ((uint64_t)r << 8) | ((uint64_t)g << 16) | ((uint64_t)b << 24) | ((uint64_t)a << 32);
                bits = 40;
            }
        } else if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {
            code = 0x40u | (unsigned)((dr + 2) << 4) | (unsigned)((dg + 2) << 2) | (unsigned)(db + 2);
        } else if (dg >= -32 && dg < 32 && rd >= -8 && rd < 8 && bd >= -8 && bd < 8) {
            code = (0x80u | (unsigned)(dg + 32)) | ((uint64_t)(((rd + 8) << 4) | (bd + 8)) << 8);
            bits = 16;
        } else {
            code = 0xFEu | ((uint64_t)r << 8) | ((uint64_t)g << 16) | ((uint64_t)b << 24);
            bits = 32;
        }
    }
    if (ch == 4) {
        unsigned i2 = (unsigned)((v * 2654435761u) >> 24);
        if (s->tab2[i2] == v && bits > 12u) {
            code = (0xE0u | (i2 & 15u)) | ((uint64_t)(i2 >> 4) << 8);
            bits = 12;
        }
    }
    qn_note(s, ch, v);
    *outbits = bits;
    (void)code;
}

/* ---------- plans ---------- */
typedef struct { int tag, bits; unsigned nz; } Plan;
static Plan plan_ref(const uint8_t *u, int n) {
    unsigned m = 0;
    int sums[6] = {0, 0, 0, 0, 0, 0}, best, tag, c14 = 0, nz = 0;
    Plan p;
    for (int i = 0; i < n; i++) {
        unsigned v = u[i];
        m |= v;
        for (int k = 0; k < 6; k++) sums[k] += (int)(v >> k);
        c14 += v < 4 ? (int)v + 1 : 12;
        nz += v != 0;
    }
    {
        unsigned wv = qn_width_val(m);
        best = n * (int)wv; tag = wv == 0 ? 0 : (int)wv - 1;
    }
    for (int k = 0; k < 6; k++) {
        int c = n * (1 + k) + sums[k];
        if (c < best) { best = c; tag = 8 + k; }
    }
    if (c14 < best) { best = c14; tag = 14; }
    p.tag = tag; p.bits = 4 + best; p.nz = (unsigned)nz;
    return p;
}
static uint64_t qn_cost[256];
static void init_cost(void) {
    static const int shift[6] = {0, 12, 23, 33, 42, 50};
    for (int i = 0; i < 256; i++) {
        uint64_t v = 0;
        for (int k = 0; k < 6; k++) v += (uint64_t)(i >> k) << shift[k];
        v += (uint64_t)(i != 0) << 57;
        qn_cost[i] = v;
    }
}
static Plan plan_packed(const uint8_t *u, int n) {
    uint64_t sums = 0;
    unsigned m = 0;
    int c14 = 0;
    for (int i = 0; i < n; ++i) {
        unsigned v = u[i];
        sums += qn_cost[v];
        m |= v;
        c14 += v < 4 ? (int)v + 1 : 12;
    }
    int w = (int)qn_width_val(m);
    int best = n * w, tag = w ? w - 1 : 0, c;
    static const int sh[6] = {0, 12, 23, 33, 42, 50};
    for (int k = 0; k < 6; k++) {
        c = n * (k + 1) + (int)((sums >> sh[k]) & ((1u << (12 - k)) - 1u));
        if (c < best) { best = c; tag = 8 + k; }
    }
    if (c14 < best) { best = c14; tag = 14; }
    Plan p = {tag, best + 4, (unsigned)(sums >> 57)};
    return p;
}
/* C4 rule: residual bytes all < 4. *hit set when m<4. */
static Plan plan_c4(const uint8_t *u, int n, int *hit) {
    unsigned m = 0, s = 0;
    for (int i = 0; i < n; i++) { unsigned v = u[i]; m |= v; s += v; }
    Plan p;
    if (m >= 4u) { *hit = 0; p.tag = -1; p.bits = -1; p.nz = 0; return p; }
    *hit = 1;
    if (m == 0u) { p.tag = 0; p.bits = 4; }
    else if ((int)s < n) { p.tag = 8; p.bits = 4 + n + (int)s; }
    else { p.tag = 1; p.bits = 4 + 2 * n; }
    p.nz = s;
    return p;
}
static unsigned gap_bits(const uint8_t *u, int n) {
    unsigned bits = 0;
    for (int i = 0; i < n;) {
        int start = i;
        while (i < n && !u[i]) i++;
        unsigned g = (unsigned)(i - start) + 1u;
        int k = 0; while ((1u << (k + 1)) <= g) k++;
        bits += 2u * (unsigned)k + 1u;
        if (i == n) break;
        bits += 8; i++;
    }
    return bits;
}

#define STAT_FIELDS(X) \
    X(pixels) X(bytes) X(groups) X(tail_pixels) X(rows) X(hist_groups) \
    X(repeat_groups) X(up_groups) X(up_repeat_groups) X(up_only_groups) X(changed_groups) \
    X(changed_gw) X(changed_mask) \
    X(qncode_total) X(qncode_repeat) X(qncode_up) X(qncode_changed) X(qncode_tail) \
    X(run_count) X(run_groups) X(run2plus_count) X(run2plus_groups) X(run_ge4_groups) X(run_ge256_groups) X(run_max) X(run_copyup) X(run_run10) X(run_cap256) \
    X(skipped_groups) X(skipped_iters) \
    X(rows_total) X(rows_const) X(rows_up) X(rows_rowput) X(samples_rowput) X(samples_envelope) \
    X(const_segments) X(up_segments) X(const_seg_ge2) X(up_seg_ge2) X(const_samples) X(up_samples) X(rowrun_flush) \
    X(blocks) X(full_blocks) X(tail_blocks) X(zero_blocks) X(zero_runs) X(zero_runs_ge2) X(zero_blocks_ge2) X(zero_blocks_ge4) X(zero_runs_max) X(zero_runs_ge256) \
    X(qnblock_calls) X(upptr_blocks) X(uu0_full) X(uu0_tail) \
    X(plan_lp) X(plan_pu) X(c4_lp) X(c4_lp0) X(c4_lp8) X(c4_lp1) X(c4_pu) X(c4_pu0) X(c4_pu8) X(c4_pu1) \
    X(tag_lp0) X(tag_lp1) X(tag_lp8) X(tag_lp14) X(tag_lpother) \
    X(tag_pu0) X(tag_pu1) X(tag_pu8) X(tag_pu14) X(tag_puother) \
    X(sel_left) X(sel_up) X(sel_gap_left) X(sel_gap_up) \
    X(c4_mismatch) X(c2y_mismatch) X(packed_mismatch) \
    X(skip_plan_c2y) X(skip_gap_c2y) X(skip_iter_zero) X(skip_iter_c2y) \
    X(gap_ref_calls) X(gap_pruned_calls) X(tail_zero_block) X(ul_iters) X(uu_iters) X(one)
typedef struct {
    uint64_t pixels, bytes, groups, tail_pixels, rows, hist_groups;
    uint64_t repeat_groups, up_groups, up_repeat_groups, up_only_groups, changed_groups;
    uint64_t changed_gw, changed_mask;
    uint64_t qncode_total, qncode_repeat, qncode_up, qncode_changed, qncode_tail;
    uint64_t run_count, run_groups, run2plus_count, run2plus_groups, run_ge4_groups, run_ge256_groups, run_max, run_copyup, run_run10, run_cap256;
    uint64_t skipped_groups, skipped_iters;
    uint64_t rows_total, rows_const, rows_up, rows_rowput, samples_rowput, samples_envelope;
    uint64_t const_segments, up_segments, const_seg_ge2, up_seg_ge2, const_samples, up_samples, rowrun_flush;
    uint64_t blocks, full_blocks, tail_blocks, zero_blocks, zero_runs, zero_runs_ge2, zero_blocks_ge2, zero_blocks_ge4, zero_runs_max, zero_runs_ge256;
    uint64_t qnblock_calls, upptr_blocks, uu0_full, uu0_tail;
    uint64_t plan_lp, plan_pu, c4_lp, c4_lp0, c4_lp8, c4_lp1, c4_pu, c4_pu0, c4_pu8, c4_pu1;
    uint64_t tag_lp0, tag_lp1, tag_lp8, tag_lp14, tag_lpother;
    uint64_t tag_pu0, tag_pu1, tag_pu8, tag_pu14, tag_puother;
    uint64_t sel_left, sel_up, sel_gap_left, sel_gap_up;
    uint64_t c4_mismatch, c2y_mismatch, packed_mismatch;
    uint64_t skip_plan_c2y, skip_gap_c2y, skip_iter_zero, skip_iter_c2y;
    uint64_t gap_ref_calls, gap_pruned_calls, tail_zero_block, ul_iters, uu_iters, one;
} Stats;

typedef struct { char id[160], layout[32]; uint32_t width, height; uint64_t raw_bytes; } Item;

static void scan_rgb(Item *it, const uint8_t *px, int ch, Stats *st) {
    uint32_t W = it->width, H = it->height;
    size_t row = (size_t)W * (size_t)ch;
    QnState s; qn_init(&s, ch);
    st->pixels = (uint64_t)W * H;
    st->bytes = (uint64_t)row * H;
    st->rows = H;
    st->tail_pixels = (uint64_t)(W % 8u) * H;
    int hist = row <= 49152u;
    for (uint32_t y = 0; y < H; y++) {
        const uint8_t *r = px + (size_t)y * row;
        unsigned lv[4] = {0, 0, 0, 0};
        int nc = ch;
        uint32_t x = 0;
        int run = 0, copy = 0;
        for (; x + 8u <= W; x += 8u) {
            const uint8_t *group = r + (size_t)x * ch;
            int up = y && hist && !memcmp(group, group - row, 8u * ch);
            uint32_t first = qn_pack(ch, group[0], group[1], group[2], ch == 4 ? group[3] : 255u);
            int repeat = first == s.prev && !memcmp(group, group + ch, 7u * ch);
            if (y && hist) st->hist_groups++;
            st->groups++;
            if (repeat || up) {
                const uint8_t *last = group + 7 * ch;
                lv[0] = (last[0] - last[1]) & 255u; lv[1] = last[1]; lv[2] = (last[2] - last[1]) & 255u;
                if (ch == 4) lv[3] = last[3];
                if (repeat) {
                    st->repeat_groups++;
                    if (up) { st->up_repeat_groups++; st->up_groups++; }
                    st->skipped_groups++;
                    if (run == 256) {
                        st->run_cap256++;
                        st->run_count++; st->run_groups += 256; st->run2plus_count++; st->run2plus_groups += 256;
                        st->run_ge4_groups += 256; st->run_ge256_groups += 256;
                        if (st->run_max < 256) st->run_max = 256;
                        if (copy) st->run_copyup++; else st->run_run10++;
                        run = 0;
                    }
                    copy = ch == 4 && up && (!run || copy);
                    run++;
                } else {
                    if (up) st->up_groups++;
                    st->up_only_groups++;
                    st->skipped_groups++;
                    if (run) {
                        st->run_count++; st->run_groups += (uint64_t)run;
                        if (run >= 2) { st->run2plus_count++; st->run2plus_groups += (uint64_t)run; }
                        if (run >= 4) st->run_ge4_groups += (uint64_t)run;
                        if (run >= 256) st->run_ge256_groups += (uint64_t)run;
                        if ((uint64_t)run > st->run_max) st->run_max = (uint64_t)run;
                        if (copy && run <= 3) st->run_copyup++; else st->run_run10++;
                    }
                    run = 0;
                    for (int i = 0; i < 8; i++) {
                        const uint8_t *p = group + i * ch;
                        uint32_t v = qn_pack(ch, p[0], p[1], p[2], ch == 4 ? p[3] : 255u);
                        if (v != s.prev) st->qncode_up++;
                        qn_note(&s, ch, v);
                    }
                }
                continue;
            }
            st->changed_groups++;
            unsigned z[4][8], a[4] = {0, 0, 0, 0}, qb[8], mask = 0;
            uint32_t maskCost = 11;
            for (int k = 0; k < 8; k++) {
                const uint8_t *p = r + (size_t)(x + (uint32_t)k) * (size_t)ch;
                unsigned rr = p[0], gg = p[1], bb = p[2], aa = ch == 4 ? p[3] : 255u, vv[4];
                uint32_t v;
                vv[0] = (rr - gg) & 255u; vv[1] = gg; vv[2] = (bb - gg) & 255u; vv[3] = aa;
                for (int j = 0; j < nc; j++) {
                    z[j][k] = (uint8_t)qn_zz(vv[j] - lv[j]);
                    a[j] |= z[j][k]; lv[j] = vv[j];
                }
                v = qn_pack(ch, rr, gg, bb, aa);
                if (v == s.prev) continue;
                mask |= 1u << k;
                qn_code(&s, ch, v, &qb[k]);
                maskCost += qb[k];
                st->qncode_changed++;
            }
            (void)mask;
            if (run) {
                st->run_count++; st->run_groups += (uint64_t)run;
                if (run >= 2) { st->run2plus_count++; st->run2plus_groups += (uint64_t)run; }
                if (run >= 4) st->run_ge4_groups += (uint64_t)run;
                if (run >= 256) st->run_ge256_groups += (uint64_t)run;
                if ((uint64_t)run > st->run_max) st->run_max = (uint64_t)run;
                if (copy && run <= 3) st->run_copyup++; else st->run_run10++;
            }
            run = 0;
            unsigned cg = ch == 4 ? 13u : 10u;
            for (int j = 0; j < nc; j++) cg += 8u * (unsigned)qn_width_val(a[j]);
            if (cg <= maskCost) st->changed_gw++; else st->changed_mask++;
        }
        if (run) {
            st->run_count++; st->run_groups += (uint64_t)run;
            if (run >= 2) { st->run2plus_count++; st->run2plus_groups += (uint64_t)run; }
            if (run >= 4) st->run_ge4_groups += (uint64_t)run;
            if (run >= 256) st->run_ge256_groups += (uint64_t)run;
            if ((uint64_t)run > st->run_max) st->run_max = (uint64_t)run;
            if (copy && run <= 3) st->run_copyup++; else st->run_run10++;
        }
        for (; x < W; x++) {
            const uint8_t *p = r + (size_t)x * (size_t)ch;
            uint32_t v = qn_pack(ch, p[0], p[1], p[2], ch == 4 ? p[3] : 255u);
            if (ch == 3) qn_note(&s, 3, v);
            else if (v != s.prev) { unsigned nb; qn_code(&s, 4, v, &nb); st->qncode_tail++; }
        }
    }
    st->skipped_iters = st->skipped_groups * 8;
    st->qncode_total = st->qncode_changed + st->qncode_tail + st->qncode_up;
    st->one = 1;
}

static void flush_zero_run(Stats *st, uint32_t pending) {
    if (!pending) return;
    st->zero_runs++;
    if (pending >= 2) { st->zero_runs_ge2++; st->zero_blocks_ge2 += pending; }
    if (pending >= 4) st->zero_blocks_ge4 += pending;
    if (pending >= 256) st->zero_runs_ge256++;
    if (pending > st->zero_runs_max) st->zero_runs_max = pending;
    st->skip_iter_zero += (uint64_t)pending * 16u;
}

static void scan_yuv(Item *it, const uint8_t *px, int alpha, int rowrun, Stats *st) {
    uint32_t W = it->width, H = it->height;
    uint32_t cw = (W + 1u) / 2u, chh = (H + 1u) / 2u;
    uint32_t tw[4] = {W, cw, cw, W}, th[4] = {H, chh, chh, H};
    int np = alpha ? 4 : 3;
    size_t off = 0;
    st->bytes = it->raw_bytes; st->pixels = it->raw_bytes; st->one = 1;
    for (int c = 0; c < np; c++) {
        uint32_t pw = tw[c], ph = th[c];
        const uint8_t *plane = px + off;
        uint32_t rkind = 0, rv = 0, rn = 0;
        for (uint32_t y = 0; y < ph; y++) {
            const uint8_t *cur = plane + (size_t)y * pw;
            const uint8_t *up = y ? cur - pw : 0;
            uint32_t kind = 0, v = 0, i;
            st->rows_total++;
            if (!rowrun) {
                int same = y && memcmp(cur, up, pw) == 0;
                if (same) { st->rows_up++; st->samples_envelope += pw; continue; }
                st->rows_rowput++; st->samples_rowput += pw;
            } else {
                for (i = 1; i < pw; i++) if (cur[i] != cur[0]) break;
                if (i == pw) { kind = 2; v = cur[0]; }
                else if (up && memcmp(cur, up, pw) == 0) kind = 1;
                if (kind && kind == rkind && (kind == 1 || v == rv)) {
                    rn++;
                    if (kind == 2) { st->rows_const++; st->samples_envelope += pw; }
                    else { st->rows_up++; st->samples_envelope += pw; }
                    continue;
                }
                if (rn) {
                    st->rowrun_flush++;
                    if (rkind == 2) { st->const_segments++; st->const_samples += (uint64_t)rn * pw; if (rn >= 2) st->const_seg_ge2++; }
                    else { st->up_segments++; st->up_samples += (uint64_t)rn * pw; if (rn >= 2) st->up_seg_ge2++; }
                }
                rn = 0;
                if (kind) {
                    rkind = kind; rv = v; rn = 1;
                    if (kind == 2) { st->rows_const++; st->samples_envelope += pw; }
                    else { st->rows_up++; st->samples_envelope += pw; }
                    continue;
                }
                st->rows_rowput++; st->samples_rowput += pw;
            }
            uint32_t pending = 0, x = 0;
            while (x < pw) {
                uint32_t n = pw - x < 16u ? pw - x : 16u;
                uint8_t ul[16];
                unsigned ml = 0;
                int prev = x ? cur[x - 1] : 0;
                for (uint32_t j = 0; j < n; j++) { ul[j] = (uint8_t)qn_zz((unsigned)((int)cur[x + j] - prev)); prev = cur[x + j]; ml |= ul[j]; }
                st->ul_iters += n;
                st->blocks++; if (n == 16u) st->full_blocks++; else st->tail_blocks++;
                if (n == 16u && ml == 0) { st->zero_blocks++; pending++; x += 16u; continue; }
                if (pending) { flush_zero_run(st, pending); pending = 0; }
                st->qnblock_calls++;
                int n16 = n == 16u;
                Plan lp = plan_ref(ul, (int)n);
                Plan lpk = plan_packed(ul, (int)n);
                if (lpk.tag != lp.tag || lpk.bits != lp.bits) st->packed_mismatch++;
                int hit = 0; Plan c4 = plan_c4(ul, (int)n, &hit);
                st->plan_lp++;
                if (hit) {
                    st->c4_lp++;
                    if (c4.tag == 0) st->c4_lp0++; else if (c4.tag == 8) st->c4_lp8++; else st->c4_lp1++;
                    if (c4.tag != lp.tag || c4.bits != lp.bits) st->c4_mismatch++;
                }
                if (lp.tag == 0) st->tag_lp0++; else if (lp.tag == 1) st->tag_lp1++; else if (lp.tag == 8) st->tag_lp8++; else if (lp.tag == 14) st->tag_lp14++; else st->tag_lpother++;
                if (n < 16u && ml == 0) st->tail_zero_block++;
                int gap8 = rowrun ? 1 : 0;
                unsigned gl = gap8 ? gap_bits(ul, (int)n) : 0;
                if (gap8) st->gap_ref_calls++;
                if (gap8 && 10u + 9u * lp.nz < (unsigned)lp.bits) st->gap_pruned_calls++;
                int useup = 0; unsigned gu = 0; int pred_up = 0; Plan pu = {0, 0, 0, };
                int uu0 = 0;
                if (up) {
                    uint8_t uu[16];
                    st->upptr_blocks++;
                    for (uint32_t j = 0; j < n; j++) uu[j] = (uint8_t)qn_zz((unsigned)((int)cur[x + j] - (int)up[x + j]));
                    st->uu_iters += n;
                    st->plan_pu++;
                    pu = plan_ref(uu, (int)n);
                    Plan pk2 = plan_packed(uu, (int)n);
                    if (pk2.tag != pu.tag || pk2.bits != pu.bits) st->packed_mismatch++;
                    int hit2 = 0; Plan c2 = plan_c4(uu, (int)n, &hit2);
                    if (hit2) {
                        st->c4_pu++;
                        if (c2.tag == 0) st->c4_pu0++; else if (c2.tag == 8) st->c4_pu8++; else st->c4_pu1++;
                        if (c2.tag != pu.tag || c2.bits != pu.bits) st->c4_mismatch++;
                    }
                    uu0 = 1; for (uint32_t j = 0; j < n; j++) if (uu[j]) { uu0 = 0; break; }
                    if (pu.tag == 0) st->tag_pu0++; else if (pu.tag == 1) st->tag_pu1++; else if (pu.tag == 8) st->tag_pu8++; else if (pu.tag == 14) st->tag_pu14++; else st->tag_puother++;
                    useup = pu.bits + 5 < lp.bits;
                    if (gap8) {
                        gu = gap_bits(uu, (int)n);
                        pred_up = gu < gl;
                        if (10u + 9u * pu.nz < (unsigned)(useup ? pu.bits + 5 : lp.bits)) st->gap_pruned_calls++;
                    }
                }
                int gapwin = gap8 && (10u + (pred_up ? gu : gl) < (unsigned)(useup ? pu.bits + 5 : lp.bits));
                if (gapwin) { if (pred_up) st->sel_gap_up++; else st->sel_gap_left++; }
                else if (useup) st->sel_up++; else st->sel_left++;
                if (uu0) {
                    if (n16) {
                        st->uu0_full++;
                        if (!(useup && !gapwin && pu.tag == 0 && pu.bits == 4)) st->c2y_mismatch++;
                        st->skip_plan_c2y += 2; st->skip_iter_c2y += 32;
                        if (gap8) st->skip_gap_c2y += 2;
                    } else {
                        st->uu0_tail++;
                        int rule_up = (9u < (unsigned)lp.bits);
                        int chosen_up = useup && !gapwin;
                        if (rule_up != chosen_up || gapwin) st->c2y_mismatch++;
                        st->skip_plan_c2y += 1; st->skip_iter_c2y += n;
                        if (gap8) st->skip_gap_c2y += 2;
                    }
                }
                x += n;
            }
            if (pending) { flush_zero_run(st, pending); pending = 0; }
        }
        if (rowrun && rn) {
            st->rowrun_flush++;
            if (rkind == 2) { st->const_segments++; st->const_samples += (uint64_t)rn * pw; if (rn >= 2) st->const_seg_ge2++; }
            else { st->up_segments++; st->up_samples += (uint64_t)rn * pw; if (rn >= 2) st->up_seg_ge2++; }
        }
        off += (size_t)pw * ph;
    }
}

static void print_row(FILE *out, Item *it, Stats *st) {
    fprintf(out, "%s,%s,%u,%u,%llu", it->id, it->layout, it->width, it->height, (unsigned long long)it->raw_bytes);
#define X(m) fprintf(out, ",%llu", (unsigned long long)st->m);
    STAT_FIELDS(X)
#undef X
    fprintf(out, "\n");
}

int main(int argc, char **argv) {
    const char *manifest = 0, *layout = 0, *outp = 0;
    long limit = -1;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--manifest") && i + 1 < argc) manifest = argv[++i];
        else if (!strcmp(argv[i], "--layout") && i + 1 < argc) layout = argv[++i];
        else if (!strcmp(argv[i], "--out") && i + 1 < argc) outp = argv[++i];
        else if (!strcmp(argv[i], "--limit") && i + 1 < argc) limit = atol(argv[++i]);
        else { fprintf(stderr, "unknown arg %s\n", argv[i]); return 2; }
    }
    if (!manifest || !layout || !outp) { fprintf(stderr, "need --manifest --layout --out\n"); return 2; }
    int ch = 0, alpha = 0, rowrun = 0;
    if (!strcmp(layout, "rgb")) ch = 3;
    else if (!strcmp(layout, "rgba")) ch = 4;
    else if (!strcmp(layout, "i420")) rowrun = 0;
    else if (!strcmp(layout, "yuva")) { alpha = 1; rowrun = 1; }
    else { fprintf(stderr, "layout must be rgb|rgba|i420|yuva\n"); return 2; }
    init_cost();
    FILE *mf = fopen(manifest, "rb");
    if (!mf) { perror(manifest); return 3; }
    FILE *of = fopen(outp, "wb");
    if (!of) { perror(outp); return 3; }
    fprintf(of, "id,layout,width,height,raw_bytes");
#define X(f) fprintf(of, ",%s", #f);
    STAT_FIELDS(X)
#undef X
    fprintf(of, "\n");
    char *line = 0; size_t cap = 0; ssize_t len;
    int line_no = 0, n_items = 0, bad = 0;
    int col_id = -1, col_layout = -1, col_w = -1, col_h = -1, col_path = -1, col_bytes = -1;
    char colnames[64][64]; int ncol = 0;
    while ((len = getline(&line, &cap, mf)) > 0) {
        line_no++;
        if (len && line[len - 1] == '\n') line[--len] = 0;
        if (!len) continue;
        char *fields[64]; int nf = 0;
        char *p = line;
        while (nf < 64) { fields[nf++] = p; char *t = strchr(p, '\t'); if (!t) break; *t = 0; p = t + 1; }
        if (line_no == 1 && strstr(fields[0], "id")) {
            ncol = nf;
            for (int j = 0; j < nf && j < 64; j++) { strncpy(colnames[j], fields[j], 63); colnames[j][63] = 0; }
            for (int j = 0; j < ncol; j++) {
                if (!strcmp(colnames[j], "id")) col_id = j;
                else if (!strcmp(colnames[j], "layout")) col_layout = j;
                else if (!strcmp(colnames[j], "width")) col_w = j;
                else if (!strcmp(colnames[j], "height")) col_h = j;
                else if (!strcmp(colnames[j], "raw_path")) col_path = j;
                else if (!strcmp(colnames[j], "raw_bytes")) col_bytes = j;
            }
            if (col_id < 0 || col_w < 0 || col_h < 0 || col_path < 0 || col_bytes < 0) { fprintf(stderr, "manifest columns missing\n"); return 4; }
            continue;
        }
        if (ncol == 0 || nf < ncol) { fprintf(stderr, "bad line %d\n", line_no); return 4; }
        if (limit >= 0 && n_items >= limit) break;
        Item it; memset(&it, 0, sizeof it);
        strncpy(it.id, fields[col_id], sizeof it.id - 1);
        if (col_layout >= 0) strncpy(it.layout, fields[col_layout], sizeof it.layout - 1);
        else strncpy(it.layout, layout, sizeof it.layout - 1);
        it.width = (uint32_t)strtoul(fields[col_w], 0, 10);
        it.height = (uint32_t)strtoul(fields[col_h], 0, 10);
        it.raw_bytes = strtoull(fields[col_bytes], 0, 10);
        const char *path = fields[col_path];
        FILE *rf = fopen(path, "rb");
        if (!rf) { perror(path); bad++; continue; }
        uint64_t calc;
        uint32_t cw = (it.width + 1u) / 2u, chh = (it.height + 1u) / 2u;
        if (ch == 3) calc = (uint64_t)it.width * it.height * 3u;
        else if (ch == 4) calc = (uint64_t)it.width * it.height * 4u;
        else if (!alpha) calc = (uint64_t)it.width * it.height + 2ull * cw * chh;
        else calc = 2ull * it.width * it.height + 2ull * cw * chh;
        if (calc != it.raw_bytes) { fprintf(stderr, "%s: manifest bytes %llu != calc %llu\n", it.id, (unsigned long long)it.raw_bytes, (unsigned long long)calc); bad++; fclose(rf); continue; }
        uint8_t *buf = (uint8_t *)malloc((size_t)it.raw_bytes ? (size_t)it.raw_bytes : 1);
        if (!buf) { fprintf(stderr, "oom %s\n", it.id); return 5; }
        size_t rd = fread(buf, 1, (size_t)it.raw_bytes, rf);
        int extra = fgetc(rf);
        fclose(rf);
        if (rd != it.raw_bytes || extra != EOF) { fprintf(stderr, "%s: read %zu / %llu extra=%d\n", it.id, rd, (unsigned long long)it.raw_bytes, extra); bad++; free(buf); continue; }
        Stats st; memset(&st, 0, sizeof st);
        if (ch) scan_rgb(&it, buf, ch, &st); else scan_yuv(&it, buf, alpha, rowrun, &st);
        print_row(of, &it, &st);
        free(buf);
        n_items++;
        if ((n_items % 20) == 0) fprintf(stderr, "%s: %d items\n", layout, n_items);
    }
    fclose(mf); fclose(of); free(line);
    fprintf(stderr, "%s: done items=%d bad=%d\n", layout, n_items, bad);
    return bad ? 6 : 0;
}