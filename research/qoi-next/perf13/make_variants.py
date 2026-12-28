#!/usr/bin/env python3
"""Create bench-only source variants in ignored build-perf13 (never formal code)."""
import hashlib, json, shutil
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
FORMAL = ROOT / 'research/qoi-next/c99ref12/qoi_next.h'
OUT = ROOT / 'bin/qoi-next-research/build-perf13/variants'
OUT.mkdir(parents=True, exist_ok=True)

def sha_text(s):
    return hashlib.sha256(s.encode('utf-8')).hexdigest()

def once(text, old, new, label):
    if text.count(old) != 1:
        raise SystemExit(f'{label}: expected one occurrence, got {text.count(old)}')
    return text.replace(old, new)

def write_variant(name, text, meta):
    d = OUT / name
    d.mkdir(parents=True, exist_ok=True)
    p = d / 'qoi_next.h'
    p.write_text(text, encoding='utf-8', newline='\n')
    meta['name'] = name
    meta['header_path'] = str(p.relative_to(ROOT))
    meta['header_sha256'] = sha_text(text)
    return meta

formal = FORMAL.read_text(encoding='utf-8').replace('\r\n', '\n')
variants = []

# ------------------------------------------------------------------ RGBA ablations
def rgba_variant(name, layout_flag, tab2, index2, ref17, note):
    t = formal
    t = once(t, '#include <string.h>\n',
             '#include <string.h>\n' +
             f'/* perf13 bench-only ablation: {note}. NOT a formal profile. */\n' +
             f'#define QN_BENCH_TAB2 {tab2}\n' +
             f'#define QN_BENCH_INDEX2 {index2}\n' +
             f'#define QN_BENCH_REF17 {ref17}\n', name)
    t = once(t, 'typedef struct { uint32_t color[64], prev, tab2[256]; uint8_t hint[64]; } QnState;',
             'typedef struct { uint32_t color[64], prev;\n#if QN_BENCH_TAB2\n    uint32_t tab2[256];\n#endif\n    uint8_t hint[64]; } QnState;', name)
    t = once(t, '    memset(s->tab2, 0, sizeof s->tab2);\n',
             '#if QN_BENCH_TAB2\n    memset(s->tab2, 0, sizeof s->tab2);\n#endif\n', name)
    t = once(t, '        s->tab2[(v * 2654435761u) >> 24] = v;\n',
             '#if QN_BENCH_TAB2\n        s->tab2[(v * 2654435761u) >> 24] = v;\n#endif\n', name)
    old_ref = (
        '        if (ch == 4 && a != pa) {\n'
        '            unsigned slot = s->hint[qn_hash(r, g, b, 0)];\n'
        '            if ((s->color[slot] >> 8) == (v >> 8)) {\n'
        '                code = (0xC0u | (slot & 31u)) | ((uint64_t)(slot >> 5) << 8) | ((uint64_t)a << 9);\n'
        '                bits = 17;\n'
        '            } else {\n'
        '                code = 0xFFu | ((uint64_t)r << 8) | ((uint64_t)g << 16) | ((uint64_t)b << 24) | ((uint64_t)a << 32);\n'
        '                bits = 40;\n'
        '            }\n'
        '        } else if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {'
    )
    new_ref = (
        '        if (ch == 4 && a != pa) {\n'
        '#if QN_BENCH_REF17\n'
        '            unsigned slot = s->hint[qn_hash(r, g, b, 0)];\n'
        '            if ((s->color[slot] >> 8) == (v >> 8)) {\n'
        '                code = (0xC0u | (slot & 31u)) | ((uint64_t)(slot >> 5) << 8) | ((uint64_t)a << 9);\n'
        '                bits = 17;\n'
        '            } else\n'
        '#endif\n'
        '            {\n'
        '                code = 0xFFu | ((uint64_t)r << 8) | ((uint64_t)g << 16) | ((uint64_t)b << 24) | ((uint64_t)a << 32);\n'
        '                bits = 40;\n'
        '            }\n'
        '        } else if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {'
    )
    t = once(t, old_ref, new_ref, name + ':ref17')
    old_idx = (
        '    if (ch == 4) {\n'
        '        unsigned i2 = (unsigned)((v * 2654435761u) >> 24);\n'
        '        if (s->tab2[i2] == v && bits > 12u) {\n'
        '            code = (0xE0u | (i2 & 15u)) | ((uint64_t)(i2 >> 4) << 8);\n'
        '            bits = 12;\n'
        '        }\n'
        '    }\n'
    )
    new_idx = (
        '#if QN_BENCH_TAB2 && QN_BENCH_INDEX2\n' + old_idx + '#endif\n'
    )
    t = once(t, old_idx, new_idx, name + ':index2')
    t = once(t, '    if (ch == 4 && v != s->prev) s->tab2[(v * 2654435761u) >> 24] = v;\n',
             '#if QN_BENCH_TAB2\n    if (ch == 4 && v != s->prev) s->tab2[(v * 2654435761u) >> 24] = v;\n#endif\n', name)
    old_dec_idx = (
        '            } else if (ch == 4 && b >= 0xE0u && b <= 0xEFu) {\n'
        '                uint32_t hi, idx;\n'
        '                if (!qn_get(br, 4, &hi)) return 0;\n'
        '                idx = (b & 15u) | (hi << 4);\n'
        '                v = s->tab2[idx];\n'
        '                if (idx != ((v * 2654435761u) >> 24)) { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }\n'
        '                r = v >> 24; g = (v >> 16) & 255u; bl = (v >> 8) & 255u; a = v & 255u;\n'
        '            } else { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }\n'
    )
    new_dec_idx = (
        '#if QN_BENCH_TAB2\n'
        '            } else if (ch == 4 && b >= 0xE0u && b <= 0xEFu) {\n'
        '                uint32_t hi, idx;\n'
        '                if (!qn_get(br, 4, &hi)) return 0;\n'
        '                idx = (b & 15u) | (hi << 4);\n'
        '                v = s->tab2[idx];\n'
        '                if (idx != ((v * 2654435761u) >> 24)) { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }\n'
        '                r = v >> 24; g = (v >> 16) & 255u; bl = (v >> 8) & 255u; a = v & 255u;\n'
        '#endif\n'
        '            } else { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }\n'
    )
    t = once(t, old_dec_idx, new_dec_idx, name + ':dec_idx')
    t = once(t, '    static const uint8_t lf[4] = {0x00, 0x24, 0x01, 0x15};',
             f'    static const uint8_t lf[4] = {{0x00, 0x{layout_flag:02X}, 0x01, 0x15}};', name)
    return write_variant(name, t, {
        'family': 'rgba_ablation', 'layoutflag_rgba': f'0x{layout_flag:02X}',
        'tab2': tab2, 'index2': index2, 'ref17': ref17, 'note': note,
        'base': 'research/qoi-next/c99ref12/qoi_next.h',
    })

variants.append(rgba_variant('rgba_v11_formal', 0x24, 1, 1, 1, 'formal 798 0x24, both REF17 and INDEX2'))
variants.append(rgba_variant('rgba_v11_noref', 0x24, 1, 1, 0, 'disable REF17 encoder branch, keep tab2+INDEX2'))
variants.append(rgba_variant('rgba_v11_noindex2', 0x24, 1, 0, 1, 'keep tab2 maintenance, disable INDEX2 emission'))
variants.append(rgba_variant('rgba_v11_notab2', 0x24, 0, 0, 1, 'remove second table entirely, keep 0x24 layout'))
variants.append(rgba_variant('rgba_v10_rgba10', 0x04, 0, 0, 1, 'historical RGBA10 profile 0x04, REF17, no second table'))
variants.append(rgba_variant('rgba_v10_noref', 0x04, 0, 0, 0, '0x04 RGBA10 with REF17 disabled'))

# ------------------------------------------------------------------ YUVA gap8 ablations
def yuva_variant(name, gap8, est, layout_flag, note):
    t = formal
    t = once(t, '#include <string.h>\n',
             '#include <string.h>\n' +
             f'/* perf13 bench-only ablation: {note}. NOT a formal profile. */\n' +
             f'#define QN_BENCH_GAP8 {gap8}\n' +
             f'#define QN_BENCH_EST {est}\n', name)
    t = once(t, '    static const uint8_t lf[4] = {0x00, 0x24, 0x01, 0x15};',
             f'    static const uint8_t lf[4] = {{0x00, 0x24, 0x01, 0x{layout_flag:02X}}};', name)
    t = once(t, '    h->width = w; h->height = hh; h->format = fmt; h->flags = stream[4] == 0x15u ? QOI_NEXT_ROW_RUN : 0u; h->header_size = pos;',
             '    h->width = w; h->height = hh; h->format = fmt; h->flags = (stream[4] == 0x15u || stream[4] == 0x0Du) ? QOI_NEXT_ROW_RUN : 0u; h->header_size = pos;', name)
    t = once(t, '            qn_row_put(w, cur, up, pw, rowrun);',
             '            qn_row_put(w, cur, up, pw, rowrun && QN_BENCH_GAP8);', name)
    t = once(t, '                    if (!qn_row_get(br, cur, up, pw, rowrun)) return 0;',
             '                    if (!qn_row_get(br, cur, up, pw, rowrun && QN_BENCH_GAP8)) return 0;', name)
    if est:
        t = once(t, '    unsigned gl = gap8 ? qn_gap(NULL, ul, n) : 0, gu = 0, pred_up = 0;',
                 '    unsigned gl = (gap8 || QN_BENCH_EST) ? qn_gap(NULL, ul, n) : 0, gu = 0, pred_up = 0;', name)
        t = once(t, '        gu = gap8 ? qn_gap(NULL, uu, n) : 0;',
                 '        gu = (gap8 || QN_BENCH_EST) ? qn_gap(NULL, uu, n) : 0;', name)
        anchor = (
            '        pred_up = gu < gl;\n'
            '    }\n'
            '    if (gap8 && 10u + (pred_up ? gu : gl) < (unsigned)(useup ? pu.bits + 5 : lp.bits)) {'
        )
        repl = (
            '        pred_up = gu < gl;\n'
            '    }\n'
            '#if QN_BENCH_EST\n'
            '    {\n'
            '        static volatile unsigned qn_bench_est_sink = 0;\n'
            '        unsigned gc = 10u + (pred_up ? gu : gl);\n'
            '        unsigned lc = useup ? (unsigned)pu.bits + 5u : (unsigned)lp.bits;\n'
            '        qn_bench_est_sink = (qn_bench_est_sink + (gc < lc ? 1u : 0u)) ^ gl ^ (gu << 1) ^ (unsigned)pred_up;\n'
            '    }\n'
            '#endif\n'
            '    if (gap8 && 10u + (pred_up ? gu : gl) < (unsigned)(useup ? pu.bits + 5 : lp.bits)) {'
        )
        t = once(t, anchor, repl, name + ':est_sink')
    return write_variant(name, t, {
        'family': 'yuva_ablation', 'layoutflag_yuva': f'0x{layout_flag:02X}', 'gap8': gap8,
        'est_only': est, 'note': note, 'base': 'research/qoi-next/c99ref12/qoi_next.h',
    })

variants.append(yuva_variant('yuva_0d_noest', 0, 0, 0x0D, '0x0D ROW RUN without gap8; estimates and gap emission disabled'))
variants.append(yuva_variant('yuva_0d_est', 0, 1, 0x0D, '0x0D; compute formal gap estimates into volatile sink, no gap emission'))
variants.append(yuva_variant('yuva_15_formal', 1, 0, 0x15, 'formal 798 0x15 ROW RUN + gap8 estimate/emission'))

# ------------------------------------------------------------------ early memcmp probe for Q5
t = formal
t = once(t, 'typedef struct { const uint8_t *d; uint64_t bits, pos; int code; } QnBR;\n',
         'typedef struct { const uint8_t *d; uint64_t bits, pos; int code; } QnBR;\n' +
         '/* perf13 bench-only probe: save previous-row comparison for pure-RUN groups. */\n' +
         'static volatile unsigned qn_bench_early_sink;\n', 'earlycmp:sink')
old_cmp = (
            '            if (changes == 0) { if (run == 256) qn_run_put(w, &run); run++; continue; }\n'
            '            qn_run_put(w, &run);\n'
            '            {\n'
            '                int up = y > 0 && hist && memcmp(r + (size_t)x * (size_t)ch,\n'
            '                           px + (size_t)(y - 1) * row + (size_t)x * (size_t)ch, (size_t)8 * (size_t)ch) == 0;\n'
            '                unsigned cg = ch == 4 ? 13u : 10u;'
)
new_cmp = (
            '            const uint8_t *group = r + (size_t)x * (size_t)ch;\n'
            '            int early_up = y > 0 && hist && memcmp(group, group - row, (size_t)8 * (size_t)ch) == 0;\n'
            '            if (changes == 0) { if (early_up) qn_bench_early_sink++; if (run == 256) qn_run_put(w, &run); run++; continue; }\n'
            '            qn_run_put(w, &run);\n'
            '            {\n'
            '                int up = early_up;\n'
            '                unsigned cg = ch == 4 ? 13u : 10u;'
)
t = once(t, old_cmp, new_cmp, 'earlycmp:body')
variants.append(write_variant('earlycmp_probe', t, {
    'family': 'copy799_probe', 'note': 'base 798 encoder + unconditional per-group previous-row memcmp observable via sink; output unchanged',
    'base': 'research/qoi-next/c99ref12/qoi_next.h',
}))

(OUT / 'variants.json').write_text(json.dumps(variants, indent=2) + '\n', encoding='utf-8')
for v in variants:
    print(v['name'], v['header_sha256'][:16], v.get('note', ''))
