#!/usr/bin/env python3
"""Round14-alpha final summaries, corrected hidden-RGB residual and audit update.

Stdlib only. Reads the existing bit-accurate ledgers in results/ (actual bits
from real QNC2/QOY/QOI streams) and raw RGBA/YUVA in the ignored build dir.
Writes only small tracked summaries plus the small hidden_rgb.csv (without the
per-pixel boundary bytearray that made the first run 22.5 MB) and updates audit.
"""
from pathlib import Path
from fractions import Fraction
import csv, hashlib, json, sys, time
from collections import defaultdict

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from analysis_common import alpha_stats

ROOT = Path(__file__).resolve().parents[4]
BUILD = ROOT / 'bin/qoi-next-research/build-alpha14'
RES = ROOT / 'research/qoi-next/round14-alpha/results'
DETAIL = BUILD / 'detail'
BG = (32, 36, 43)


def rows(name):
    return list(csv.DictReader((RES / name).open(encoding='utf-8')))


def fnum(v, nd=6):
    if isinstance(v, Fraction):
        if v.denominator == 1:
            return str(v.numerator)
        return ('%.' + str(nd) + 'f') % float(v)
    if isinstance(v, float):
        return ('%.' + str(nd) + 'f') % v
    return v


def wcsv(name, rs, cols):
    with (RES / name).open('w', encoding='utf-8', newline='') as f:
        wr = csv.DictWriter(f, fieldnames=cols, extrasaction='ignore')
        wr.writeheader()
        for r in rs:
            wr.writerow({k: fnum(r.get(k, '')) for k in cols})


def sha_file(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()


def conv(r, g, b):
    Y = max(0, min(255, ((66 * r + 129 * g + 25 * b + 128) >> 8) + 16))
    U = max(0, min(255, (((-38 * r - 74 * g + 112 * b + 128) >> 8) + 128)))
    V = max(0, min(255, (((112 * r - 94 * g - 18 * b + 128) >> 8) + 128)))
    return Y, U, V


def corpus_of(it):
    if it['dataset'] == 'round13-newdata':
        return 'round13-straight'
    if it['dataset'] == 'round11-newdata25':
        return 'round11-straight'
    if it['group'] == 'legacy15':
        return 'legacy15-flatten-bg'
    return 'round10-straight'


def hidden_pass(rgba, Y, U, V, A, w, h, corpus):
    cw, ch = (w + 1) // 2, (h + 1) // 2
    assert w % 2 == 0 and h % 2 == 0, 'hidden pass assumes even dimensions (all round14-alpha items are even)'
    old = corpus == 'legacy15-flatten-bg'
    hidden_n = hidden_nz = 0
    hidden_colors = set()
    y_non16 = y_abs = 0
    y_vals = set()
    for i in range(w * h):
        if A[i] == 0:
            hidden_n += 1
            r, g, b = rgba[4 * i], rgba[4 * i + 1], rgba[4 * i + 2]
            if r or g or b:
                hidden_nz += 1
                hidden_colors.add((r, g, b))
            if Y[i] != 16:
                y_non16 += 1
                y_abs += abs(Y[i] - 16)
                y_vals.add(Y[i])
    allzero = u_non = v_non = 0
    mixed = mixed_hidden_nz = 0
    mixed_diff = mixed_u = mixed_v = mixed_max = 0
    chroma_aff = chroma_aff_all = chroma_aff_mixed = 0
    chroma_sum = chroma_max = 0
    formula_bad = 0
    bg_uv = set()
    for by in range(ch):
        y0 = 2 * by
        y1 = y0 + 1
        for bx in range(cw):
            x0 = 2 * bx
            x1 = x0 + 1
            idx = (y0 * w + x0, y0 * w + x1, y1 * w + x0, y1 * w + x1)
            ci = by * cw + bx
            al = [A[k] for k in idx]
            n0 = sum(1 for v in al if v == 0)
            nz = 4 - n0
            su = sv = 0
            fu = fv = 0
            for j, k in enumerate(idx):
                r, g, b = rgba[4 * k], rgba[4 * k + 1], rgba[4 * k + 2]
                _, u, v = conv(r, g, b)
                su += u; sv += v
                a = al[j]
                rr = (r * a + BG[0] * (255 - a) + 127) // 255
                gg = (g * a + BG[1] * (255 - a) + 127) // 255
                bb = (b * a + BG[2] * (255 - a) + 127) // 255
                _, u2, v2 = conv(rr, gg, bb)
                fu += u2; fv += v2
            uc = (su + 2) >> 2
            vc = (sv + 2) >> 2
            if old:
                if ((fu + 2) >> 2) != U[ci] or ((fv + 2) >> 2) != V[ci]:
                    formula_bad += 1
            else:
                if uc != U[ci] or vc != V[ci]:
                    formula_bad += 1
            if n0 == 4:
                allzero += 1
                if U[ci] != 128: u_non += 1
                if V[ci] != 128: v_non += 1
                if old:
                    bg_uv.add((U[ci], V[ci]))
            elif n0 > 0:
                mixed += 1
                if any(al[j] == 0 and (rgba[4 * idx[j]] or rgba[4 * idx[j] + 1] or rgba[4 * idx[j] + 2]) for j in range(4)):
                    mixed_hidden_nz += 1
                cnt = nz
                suv = sum(conv(rgba[4 * k], rgba[4 * k + 1], rgba[4 * k + 2])[1] for j, k in enumerate(idx) if al[j] != 0)
                svv = sum(conv(rgba[4 * k], rgba[4 * k + 1], rgba[4 * k + 2])[2] for j, k in enumerate(idx) if al[j] != 0)
                uu = (suv + (cnt >> 1)) // cnt
                vv = (svv + (cnt >> 1)) // cnt
                du = abs(uu - U[ci]); dv = abs(vv - V[ci])
                mixed_diff += du + dv; mixed_u += du; mixed_v += dv
                mixed_max = max(mixed_max, du, dv)
            if (not old) and n0 > 0:
                su0 = sv0 = 0
                for j, k in enumerate(idx):
                    if al[j] == 0:
                        su0 += 128; sv0 += 128
                    else:
                        _, u, v = conv(rgba[4 * k], rgba[4 * k + 1], rgba[4 * k + 2])
                        su0 += u; sv0 += v
                d = abs(U[ci] - ((su0 + 2) >> 2)) + abs(V[ci] - ((sv0 + 2) >> 2))
                if d:
                    chroma_aff += 1
                    chroma_sum += d
                    chroma_max = max(chroma_max, d)
                    if n0 == 4: chroma_aff_all += 1
                    else: chroma_aff_mixed += 1
    hid = dict(hidden_transparent_px=hidden_n, hidden_nonzero_rgb_px=hidden_nz,
               hidden_unique_rgb=len(hidden_colors), hidden_y_not16_px=y_non16,
               allzero_chroma_samples=allzero, allzero_chroma_u_not128=u_non,
               allzero_chroma_v_not128=v_non, mixed_alpha_chroma_samples=mixed,
               mixed_hidden_nonzero_chroma=mixed_hidden_nz, mixed_chroma_diff_sum=mixed_diff,
               mixed_u_diff_sum=mixed_u, mixed_v_diff_sum=mixed_v, mixed_chroma_absdiff_max=mixed_max)
    residual = dict(corpus=corpus, conversion=('flatten over RGB(32,36,43) then BT.601 4:2:0' if old else 'straight RGB (all pixels) BT.601 4:2:0'),
                    hidden_rgb_used_in_yuv=(0 if old else 1),
                    hidden_transparent_px=hidden_n, hidden_nonzero_rgb_px=hidden_nz,
                    hidden_unique_rgb=len(hidden_colors), hidden_y_non16_px=y_non16,
                    hidden_y_abs_sum=y_abs, hidden_y_unique=len(y_vals),
                    hidden_y_min=(min(y_vals) if y_vals else ''), hidden_y_max=(max(y_vals) if y_vals else ''),
                    allzero_chroma_samples=allzero, allzero_chroma_u_non128=u_non,
                    allzero_chroma_v_non128=v_non, mixed_alpha_chroma_samples=mixed,
                    mixed_hidden_nonzero_samples=mixed_hidden_nz,
                    hidden_chroma_affect_samples=(chroma_aff if not old else ''),
                    hidden_chroma_affect_allzero=(chroma_aff_all if not old else ''),
                    hidden_chroma_affect_mixed=(chroma_aff_mixed if not old else ''),
                    hidden_chroma_diff_sum=(chroma_sum if not old else ''),
                    hidden_chroma_diff_max=(chroma_max if not old else ''),
                    formula_bad_samples=formula_bad,
                    bg_y_values=(';'.join(str(v) for v in sorted(y_vals)) if old else ''),
                    bg_uv_values=(';'.join('%d/%d' % uv for uv in sorted(bg_uv)) if old else ''))
    return hid, residual


def main():
    t0 = time.time()
    items = list(csv.DictReader((BUILD / 'items.tsv').open(encoding='utf-8'), delimiter='\t'))
    fb = {r['id']: r for r in rows('failure_breakdown.csv')}
    fc = {r['id']: r for r in rows('failure_codecs.csv')}
    qoy = {r['id']: r for r in rows('qoy_summary.csv')}
    bounds = {r['id']: r for r in rows('bounds_summary.csv')}
    plane_rows = rows('plane_ledger.csv')
    zr = rows('zero_run_hist.csv')
    kh = rows('k_hist.csv')
    gh = rows('gap_gamma_hist.csv')
    tags = rows('legacy_tags.csv')
    reg = rows('region_ledger.csv')
    joint = rows('joint_repeat.csv')
    tile = rows('tile_patterns.csv')
    ids = [it['id'] for it in items]

    # ---------- hidden RGB / alpha recomputation from raw (fixes 22.5MB boundary field) ----------
    hidden_rgb_rows = []
    hidden_res_rows = []
    hidden_by_id = {}
    for it in items:
        ident = it['id']; w = int(it['width']); h = int(it['height'])
        corpus = corpus_of(it)
        raw = (ROOT / it['rgba_raw']).read_bytes()
        yuva = (ROOT / it['yuva_raw']).read_bytes()
        cw, ch = (w + 1) // 2, (h + 1) // 2
        ys = w * h; cs = cw * ch
        assert len(raw) == 4 * ys and len(yuva) == ys + 2 * cs + ys
        Y = yuva[:ys]; U = yuva[ys:ys + cs]; V = yuva[ys + cs:ys + 2 * cs]; A = yuva[ys + 2 * cs:]
        ast = alpha_stats(A, w, h)
        ast_out = {k: v for k, v in ast.items() if k != 'boundary'}
        hid, residual = hidden_pass(raw, Y, U, V, A, w, h, corpus)
        hidden_rgb_rows.append(dict(id=ident, width=w, height=h, **ast_out, **hid))
        hidden_res_rows.append(dict(id=ident, width=w, height=h, **residual))
        hidden_by_id[ident] = (ast_out, hid, residual)
        print('hidden', ident, corpus, residual['hidden_nonzero_rgb_px'], residual['formula_bad_samples'], round(time.time() - t0, 1), 's', flush=True)
    wcsv('hidden_rgb.csv', hidden_rgb_rows, ['id', 'width', 'height', 'alpha_zero_px', 'alpha_full_px', 'alpha_partial_px', 'alpha_unique', 'alpha_boundary_px', 'hidden_transparent_px', 'hidden_nonzero_rgb_px', 'hidden_unique_rgb', 'hidden_y_not16_px', 'allzero_chroma_samples', 'allzero_chroma_u_not128', 'allzero_chroma_v_not128', 'mixed_alpha_chroma_samples', 'mixed_hidden_nonzero_chroma', 'mixed_chroma_diff_sum', 'mixed_u_diff_sum', 'mixed_v_diff_sum', 'mixed_chroma_absdiff_max'])
    wcsv('hidden_residual.csv', hidden_res_rows, ['id', 'width', 'height', 'corpus', 'conversion', 'hidden_rgb_used_in_yuv', 'hidden_transparent_px', 'hidden_nonzero_rgb_px', 'hidden_unique_rgb', 'hidden_y_non16_px', 'hidden_y_abs_sum', 'hidden_y_unique', 'hidden_y_min', 'hidden_y_max', 'allzero_chroma_samples', 'allzero_chroma_u_non128', 'allzero_chroma_v_non128', 'mixed_alpha_chroma_samples', 'mixed_hidden_nonzero_samples', 'hidden_chroma_affect_samples', 'hidden_chroma_affect_allzero', 'hidden_chroma_affect_mixed', 'hidden_chroma_diff_sum', 'hidden_chroma_diff_max', 'formula_bad_samples', 'bg_y_values', 'bg_uv_values'])

    # ---------- per item mechanism ledger (actual bits) ----------
    mech_rows = []
    mech_by_item = {}
    for ident in ids:
        rows_i = []
        for plane in ('Y', 'U', 'V', 'A'):
            p = next(x for x in plane_rows if x['id'] == ident and x['plane'] == plane)
            t0l = sum(int(r['blocks']) for r in tags if r['id'] == ident and r['plane'] == plane and r['kind'] == 'legacy_left' and r['tag'] == '0')
            t0u = sum(int(r['blocks']) for r in tags if r['id'] == ident and r['plane'] == plane and r['kind'] == 'legacy_up' and r['tag'] == '0')
            row = dict(id=ident, plane=plane,
                       bits=int(p['bits']), row_envelope_bits=int(p['row_envelope_bits']),
                       zero_run_bits=int(p['zero_run_bits']), zero_run_tokens=int(p['zero_run_tokens']), zero_run_blocks=int(p['zero_run_blocks']),
                       gap8_blocks=int(p['gap8_blocks']), gap8_header_bits=int(p['gap8_header_bits']),
                       gap8_gamma_bits=int(p['gap8_gamma_bits']), gap8_value_bits=int(p['gap8_value_bits']),
                       gap8_nonzero_samples=int(p['gap8_nonzero_samples']),
                       legacy_blocks=int(p['legacy_blocks']), legacy_control_bits=int(p['legacy_control_bits']),
                       legacy_payload_bits=int(p['legacy_payload_bits']),
                       legacy_tag0_left_blocks=t0l, tag0_left_bits=4 * t0l,
                       legacy_tag0_up_blocks=t0u, tag0_up_bits=9 * t0u,
                       repeat_short_bits=4 * t0l + 9 * t0u,
                       repeat_long_bits=int(p['zero_run_bits']),
                       legacy_left_blocks=int(p['legacy_left_blocks']), legacy_up_blocks=int(p['legacy_up_blocks']))
            rows_i.append(row)
        for agg, planes in (('YUV', ('Y', 'U', 'V')), ('ALL', ('Y', 'U', 'V', 'A'))):
            row = dict(id=ident, plane=agg)
            for k in rows_i[0]:
                if k in ('id', 'plane'): continue
                row[k] = sum(r[k] for r in rows_i if r['plane'] in planes)
            rows_i.append(row)
        mech_rows.extend(rows_i)
        mech_by_item[ident] = {r['plane']: r for r in rows_i}
    wcsv('mechanism_summary.csv', mech_rows, ['id', 'plane', 'bits', 'row_envelope_bits', 'zero_run_bits', 'zero_run_tokens', 'zero_run_blocks', 'gap8_blocks', 'gap8_header_bits', 'gap8_gamma_bits', 'gap8_value_bits', 'gap8_nonzero_samples', 'legacy_blocks', 'legacy_control_bits', 'legacy_payload_bits', 'legacy_left_blocks', 'legacy_up_blocks', 'legacy_tag0_left_blocks', 'tag0_left_bits', 'legacy_tag0_up_blocks', 'tag0_up_bits', 'repeat_short_bits', 'repeat_long_bits'])

    # ---------- repeat / gap8 k / gamma summary ----------
    rg_rows = []
    for ident in ids:
        for plane in ('Y', 'U', 'V', 'A'):
            z = [r for r in zr if r['id'] == ident and r['plane'] == plane]
            def zbucket(b):
                return sum(int(r['tokens']) for r in z if r['bucket'] == b), sum(int(r['bits']) for r in z if r['bucket'] == b)
            kk = [r for r in kh if r['id'] == ident and r['plane'] == plane and r['kind'] == 'gap8']
            def kb(pred):
                return sum(int(r['blocks']) for r in kk if pred(int(r['k']))), sum(int(r['bits']) for r in kk if pred(int(r['k'])))
            gg = [r for r in gh if r['id'] == ident and r['plane'] == plane]
            def gb(lo, hi):
                return sum(int(r['count']) for r in gg if lo <= int(r['gap']) <= hi), sum(int(r['gamma_bits']) for r in gg if lo <= int(r['gap']) <= hi)
            tag0l = sum(int(r['blocks']) for r in tags if r['id'] == ident and r['plane'] == plane and r['kind'] == 'legacy_left' and r['tag'] == '0')
            tag0u = sum(int(r['blocks']) for r in tags if r['id'] == ident and r['plane'] == plane and r['kind'] == 'legacy_up' and r['tag'] == '0')
            row = dict(id=ident, plane=plane)
            # buckets in CSV are 1,2,3,4-8,9-16,17-64,65-256
            short_t = sum(int(r['tokens']) for r in z if r['bucket'] in ('1', '2', '3'))
            short_b = sum(int(r['bits']) for r in z if r['bucket'] in ('1', '2', '3'))
            row.update(zero_run_tokens=sum(int(r['tokens']) for r in z), zero_run_bits=sum(int(r['bits']) for r in z),
                       zero_run_short_1_3_tokens=short_t, zero_run_short_1_3_bits=short_b)
            for b, key in (('4-8', '4_8'), ('9-16', '9_16'), ('17-64', '17_64'), ('65-256', '65_256')):
                t, bits = zbucket(b)
                row['zero_run_%s_tokens' % key] = t; row['zero_run_%s_bits' % key] = bits
            row.update(legacy_tag0_left_blocks=tag0l, tag0_left_bits=4 * tag0l,
                       legacy_tag0_up_blocks=tag0u, tag0_up_bits=9 * tag0u,
                       repeat_short_bits=4 * tag0l + 9 * tag0u)
            for key, pred in (('1', lambda k: k == 1), ('2', lambda k: k == 2), ('ge3', lambda k: k >= 3)):
                n, bits = kb(pred)
                row['gap8_nz_%s_blocks' % key] = n; row['gap8_nz_%s_bits' % key] = bits
            for key, (lo, hi) in (('0', (0, 0)), ('1_2', (1, 2)), ('3_4', (3, 4)), ('5_8', (5, 8)), ('9_15', (9, 15))):
                n, bits = gb(lo, hi)
                row['gap_gamma_%s_events' % key] = n; row['gap_gamma_%s_bits' % key] = bits
            rg_rows.append(row)
    wcsv('repeat_gap_summary.csv', rg_rows, ['id', 'plane', 'zero_run_tokens', 'zero_run_bits', 'zero_run_short_1_3_tokens', 'zero_run_short_1_3_bits', 'zero_run_4_8_tokens', 'zero_run_4_8_bits', 'zero_run_9_16_tokens', 'zero_run_9_16_bits', 'zero_run_17_64_tokens', 'zero_run_17_64_bits', 'zero_run_65_256_tokens', 'zero_run_65_256_bits', 'legacy_tag0_left_blocks', 'tag0_left_bits', 'legacy_tag0_up_blocks', 'tag0_up_bits', 'repeat_short_bits', 'gap8_nz_1_blocks', 'gap8_nz_1_bits', 'gap8_nz_2_blocks', 'gap8_nz_2_bits', 'gap8_nz_ge3_blocks', 'gap8_nz_ge3_bits', 'gap_gamma_0_events', 'gap_gamma_0_bits', 'gap_gamma_1_2_events', 'gap_gamma_1_2_bits', 'gap_gamma_3_4_events', 'gap_gamma_3_4_bits', 'gap_gamma_5_8_events', 'gap_gamma_5_8_bits', 'gap_gamma_9_15_events', 'gap_gamma_9_15_bits'])

    # ---------- boundary summary (contour-adjacent 16-sample blocks) ----------
    bnd_rows = []
    bnd_by_item = {}
    for ident in ids:
        for plane in ('Y', 'U', 'V', 'A'):
            b1 = next(r for r in reg if r['id'] == ident and r['plane'] == plane and r['class_type'] == 'boundary' and r['cls'] == '1')
            b0 = next(r for r in reg if r['id'] == ident and r['plane'] == plane and r['class_type'] == 'boundary' and r['cls'] == '0')
            bits1 = Fraction(b1['bits']); bits0 = Fraction(b0['bits'])
            row = dict(id=ident, plane=plane,
                       boundary_blocks=int(b1['blocks']), boundary_bits=bits1, boundary_data_bits=Fraction(b1['data_bits']),
                       boundary_control_bits=Fraction(b1['control_bits']), boundary_nz_sum=int(b1['nz_sum']),
                       interior_blocks=int(b0['blocks']), interior_bits=bits0, interior_data_bits=Fraction(b0['data_bits']),
                       interior_control_bits=Fraction(b0['control_bits']), interior_nz_sum=int(b0['nz_sum']),
                       total_bits=bits1 + bits0, boundary_bit_share_pct=float(bits1 / (bits1 + bits0) * 100),
                       boundary_block_share_pct=float(int(b1['blocks']) / (int(b1['blocks']) + int(b0['blocks'])) * 100))
            bnd_rows.append(row)
            bnd_by_item[(ident, plane)] = row
    # aggregate YUV / ALL rows
    for ident in ids:
        for agg, planes in (('YUV', ('Y', 'U', 'V')), ('ALL', ('Y', 'U', 'V', 'A'))):
            rs = [bnd_by_item[(ident, p)] for p in planes]
            row = dict(id=ident, plane=agg)
            for k in ('boundary_blocks', 'boundary_bits', 'boundary_data_bits', 'boundary_control_bits', 'boundary_nz_sum',
                      'interior_blocks', 'interior_bits', 'interior_data_bits', 'interior_control_bits', 'interior_nz_sum', 'total_bits'):
                row[k] = sum(r[k] for r in rs)
            tb = row['boundary_bits'] + row['interior_bits']
            row['boundary_bit_share_pct'] = float(row['boundary_bits'] / tb * 100) if tb else 0.0
            row['boundary_block_share_pct'] = float(row['boundary_blocks'] / (row['boundary_blocks'] + row['interior_blocks']) * 100)
            bnd_rows.append(row)
    wcsv('boundary_summary.csv', bnd_rows, ['id', 'plane', 'boundary_blocks', 'boundary_bits', 'boundary_data_bits', 'boundary_control_bits', 'boundary_nz_sum', 'interior_blocks', 'interior_bits', 'interior_data_bits', 'interior_control_bits', 'interior_nz_sum', 'total_bits', 'boundary_bit_share_pct', 'boundary_block_share_pct'])

    # ---------- alpha class summary (trimmed copy of region_ledger alpha_class) ----------
    ac_rows = [dict(id=r['id'], plane=r['plane'], alpha_class=r['cls'], blocks=int(r['blocks']), bits=Fraction(r['bits']),
                    control_bits=Fraction(r['control_bits']), data_bits=Fraction(r['data_bits']), nz_sum=int(r['nz_sum']),
                    gap8_blocks=int(r['gap8_blocks']), legacy_left_blocks=int(r['legacy_left_blocks']),
                    legacy_up_blocks=int(r['legacy_up_blocks']), zero_run_blocks=int(r['zero_run_blocks']),
                    row_const_blocks=int(r['row_const_blocks']), encoded_blocks=int(r['encoded_blocks']))
               for r in reg if r['class_type'] == 'alpha_class']
    wcsv('alpha_class_summary.csv', ac_rows, ['id', 'plane', 'alpha_class', 'blocks', 'bits', 'control_bits', 'data_bits', 'nz_sum', 'gap8_blocks', 'legacy_left_blocks', 'legacy_up_blocks', 'zero_run_blocks', 'row_const_blocks', 'encoded_blocks'])

    # ---------- joint Y/A and U/V repeat relations from joint_repeat.csv ----------
    jrows = []
    for ident in ids:
        for scope in ('Y_A_same16', 'U_V_same16'):
            rs = [r for r in joint if r['id'] == ident and r['scope'] == scope]
            def rel(idx_l, idx_u):
                out = {}
                for name in ('both_zero', 'first_only', 'second_only', 'neither'):
                    out[name] = [0, Fraction(0)]
                for r in rs:
                    pat = r['pattern']
                    a = int(pat[idx_l]); b = int(pat[idx_u])
                    key = 'both_zero' if (a and b) else 'first_only' if (a and not b) else 'second_only' if (b and not a) else 'neither'
                    out[key][0] += int(r['units']); out[key][1] += Fraction(r['bits'])
                return out
            # pattern keys: Yzl0_Azl0_Yzu0_Azu0 -> Y left digit idx 3, A left idx 8; Y up idx 13, A up idx 18
            left = rel(3, 8)
            up = rel(13, 18)
            row = dict(id=ident, scope=scope, units=sum(int(r['units']) for r in rs), bits=sum(Fraction(r['bits']) for r in rs))
            for side, d in (('left', left), ('up', up)):
                for name, (u, b) in d.items():
                    row['%s_%s_units' % (side, name)] = u
                    row['%s_%s_bits' % (side, name)] = b
            row['both_left_and_up_zero_units'] = sum(int(r['units']) for r in rs if r['pattern'][3] == '1' and r['pattern'][8] == '1' and r['pattern'][13] == '1' and r['pattern'][18] == '1')
            row['both_left_and_up_zero_bits'] = sum(Fraction(r['bits']) for r in rs if r['pattern'][3] == '1' and r['pattern'][8] == '1' and r['pattern'][13] == '1' and r['pattern'][18] == '1')
            jrows.append(row)
    wcsv('joint_summary.csv', jrows, ['id', 'scope', 'units', 'bits', 'left_both_zero_units', 'left_both_zero_bits', 'left_first_only_units', 'left_first_only_bits', 'left_second_only_units', 'left_second_only_bits', 'left_neither_units', 'left_neither_bits', 'up_both_zero_units', 'up_both_zero_bits', 'up_first_only_units', 'up_first_only_bits', 'up_second_only_units', 'up_second_only_bits', 'up_neither_units', 'up_neither_bits', 'both_left_and_up_zero_units', 'both_left_and_up_zero_bits'])

    # ---------- tile summary (32x2 tiles vs co-located QOY4 cost) ----------
    trows = []
    for ident in ids:
        agg = defaultdict(lambda: dict(tiles=0, cand_bits=Fraction(0), cand_color_bits=Fraction(0), cand_a_bits=Fraction(0), qoy4_bytes=Fraction(0), qoy4_colour_bytes=Fraction(0), qoy4_alpha_bytes=Fraction(0), qoy3_bytes=Fraction(0)))
        for r in tile:
            if r['id'] != ident: continue
            a = agg[(r['alpha_class'], int(r['contour_tile']))]
            a['tiles'] += int(r['tiles'])
            a['cand_bits'] += Fraction(r['cand_bits']); a['cand_color_bits'] += Fraction(r['cand_color_bits']); a['cand_a_bits'] += Fraction(r['cand_a_bits'])
            a['qoy4_bytes'] += Fraction(r['qoy4_bytes']); a['qoy4_colour_bytes'] += Fraction(r['qoy4_colour_bytes']); a['qoy4_alpha_bytes'] += Fraction(r['qoy4_alpha_bytes']); a['qoy3_bytes'] += Fraction(r['qoy3_bytes'])
        for (cls, contour), a in sorted(agg.items()):
            trows.append(dict(id=ident, alpha_class=cls, contour_tile=contour, tiles=a['tiles'],
                              cand_bits=a['cand_bits'], cand_bytes=a['cand_bits'] / 8, cand_color_bits=a['cand_color_bits'],
                              cand_a_bits=a['cand_a_bits'], qoy4_bytes=a['qoy4_bytes'], qoy4_colour_bytes=a['qoy4_colour_bytes'],
                              qoy4_alpha_bytes=a['qoy4_alpha_bytes'], qoy3_bytes=a['qoy3_bytes'],
                              delta_bytes=a['cand_bits'] / 8 - a['qoy4_bytes']))
        # class total
        for cls in sorted(set(r[0] for r in agg)):
            aa = [a for (c, ct), a in agg.items() if c == cls]
            trows.append(dict(id=ident, alpha_class=cls, contour_tile='all', tiles=sum(a['tiles'] for a in aa),
                              cand_bits=sum(a['cand_bits'] for a in aa), cand_bytes=sum(a['cand_bits'] for a in aa) / 8,
                              cand_color_bits=sum(a['cand_color_bits'] for a in aa), cand_a_bits=sum(a['cand_a_bits'] for a in aa),
                              qoy4_bytes=sum(a['qoy4_bytes'] for a in aa), qoy4_colour_bytes=sum(a['qoy4_colour_bytes'] for a in aa),
                              qoy4_alpha_bytes=sum(a['qoy4_alpha_bytes'] for a in aa), qoy3_bytes=sum(a['qoy3_bytes'] for a in aa),
                              delta_bytes=sum(a['cand_bits'] for a in aa) / 8 - sum(a['qoy4_bytes'] for a in aa)))
    wcsv('tile_summary.csv', trows, ['id', 'alpha_class', 'contour_tile', 'tiles', 'cand_bits', 'cand_bytes', 'cand_color_bits', 'cand_a_bits', 'qoy4_bytes', 'qoy4_colour_bytes', 'qoy4_alpha_bytes', 'qoy3_bytes', 'delta_bytes'])

    # BearSheet tile-level wins/losses from the ignored per-tile detail (if present)
    bear_detail = DETAIL / 'bear_tiles_all.csv'
    bear_tile_summary = []
    if bear_detail.exists():
        bt = list(csv.DictReader(bear_detail.open(encoding='utf-8')))
        def tally(label, rs):
            deltas = [Fraction(r['delta_bytes']) for r in rs]
            return dict(scope=label, tiles=len(rs), wins=sum(1 for d in deltas if d < 0), losses=sum(1 for d in deltas if d > 0), equal=sum(1 for d in deltas if d == 0),
                        delta_sum=sum(deltas), best_win=min(deltas) if deltas else 0, worst_loss=max(deltas) if deltas else 0)
        bear_tile_summary.append(tally('all', bt))
        for cls in sorted(set(r['alpha_class'] for r in bt)):
            bear_tile_summary.append(tally('alpha_class=' + cls, [r for r in bt if r['alpha_class'] == cls]))
        for ct in ('0', '1'):
            bear_tile_summary.append(tally('contour=' + ct, [r for r in bt if r['contour'] == ct]))
        wcsv('bear_tile_summary.csv', bear_tile_summary, ['scope', 'tiles', 'wins', 'losses', 'equal', 'delta_sum', 'best_win', 'worst_loss'])
    else:
        print('detail bear_tiles_all.csv missing; bear_tile_summary skipped')

    # ---------- bounds reconciliation ----------
    br_rows = []
    for it in items:
        ident = it['id']
        m = mech_by_item[ident]['ALL']
        b = bounds[ident]
        f = fb[ident]
        q = qoy[ident]
        delta = Fraction(f['delta_bytes'])
        repeat_bits = m['repeat_short_bits'] + m['repeat_long_bits']
        repeat_bytes = Fraction(repeat_bits, 8)
        qoy_run = Fraction(q['run_bytes'])
        ctl = Fraction(b['control_only_upper_bytes'])
        sparse = Fraction(b['sparse_result_opt_upper_bytes'])
        br_rows.append(dict(id=ident, label=b['label'],
                            delta_bytes=delta, yuv_gap_vs_qoy3_bytes=Fraction(f['yuv_gap_vs_qoy3_bytes']),
                            yuv_gap_vs_qoy4_colourrun_bytes=Fraction(f['yuv_gap_vs_qoy4_colour_run_bytes']),
                            a_gap_vs_marginal_bytes=Fraction(f['a_gap_vs_marginal_bytes']),
                            a_gap_vs_alpha_chunk_bytes=Fraction(f['a_gap_vs_alpha_chunk_bytes']),
                            fixed_gap_bytes=Fraction(f['fixed_gap_bytes']), pad_gap_bytes=Fraction(f['pad_gap_bytes']),
                            row_envelope_bits=m['row_envelope_bits'], zero_run_bits=m['zero_run_bits'],
                            repeat_short_bits=m['repeat_short_bits'], repeat_long_bits=m['repeat_long_bits'],
                            repeat_upper_bytes=repeat_bytes, repeat_minus_delta_bytes=repeat_bytes - delta,
                            qoy4_run_bytes=qoy_run, repeat_minus_qoy_run_bytes=repeat_bytes - qoy_run,
                            gap8_header_bits=m['gap8_header_bits'], gap8_gamma_bits=m['gap8_gamma_bits'],
                            gap8_value_bits=m['gap8_value_bits'], legacy_control_bits=m['legacy_control_bits'],
                            legacy_payload_bits=m['legacy_payload_bits'],
                            control_only_upper_bytes=ctl, control_upper_minus_delta_bytes=ctl - delta,
                            sparse_result_opt_upper_bytes=sparse, sparse_upper_minus_delta_bytes=sparse - delta,
                            gap8_k_le2_upper_bytes=Fraction(b['gap8_k_le2_upper_bytes']),
                            zero_run_short_le3_upper_bytes=Fraction(b['zero_run_short_le3_upper_bytes'])))
    wcsv('bounds_reconcile.csv', br_rows, ['id', 'label', 'delta_bytes', 'yuv_gap_vs_qoy3_bytes', 'yuv_gap_vs_qoy4_colourrun_bytes', 'a_gap_vs_marginal_bytes', 'a_gap_vs_alpha_chunk_bytes', 'fixed_gap_bytes', 'pad_gap_bytes', 'row_envelope_bits', 'zero_run_bits', 'repeat_short_bits', 'repeat_long_bits', 'repeat_upper_bytes', 'repeat_minus_delta_bytes', 'qoy4_run_bytes', 'repeat_minus_qoy_run_bytes', 'gap8_header_bits', 'gap8_gamma_bits', 'gap8_value_bits', 'legacy_control_bits', 'legacy_payload_bits', 'control_only_upper_bytes', 'control_upper_minus_delta_bytes', 'sparse_result_opt_upper_bytes', 'sparse_upper_minus_delta_bytes', 'gap8_k_le2_upper_bytes', 'zero_run_short_le3_upper_bytes'])

    # ---------- item summary ----------
    isum = []
    for it in items:
        ident = it['id']; f = fb[ident]; q = qoy[ident]; b = bounds[ident]; fc_i = fc[ident]
        m = mech_by_item[ident]
        hidden = hidden_by_id[ident][1]; ast = hidden_by_id[ident][0]; residual = hidden_by_id[ident][2]
        delta = Fraction(f['delta_bytes'])
        repeat_bits = m['ALL']['repeat_short_bits'] + m['ALL']['repeat_long_bits']
        isum.append(dict(id=ident, dataset=it['dataset'], group=it['group'], kinds=it['kinds'], width=int(it['width']), height=int(it['height']),
                         corpus=corpus_of(it), yuva15_bytes=int(f['yuva15_bytes']), qoy4_bytes=int(f['qoy4_bytes']), qoy3_bytes=int(f['qoy3_bytes']),
                         rgba24_bytes=f.get('rgba24_bytes', ''), qoi_bytes=f.get('qoi_bytes', ''), delta_bytes=delta,
                         yuva_delta_bytes=delta,
                         rgba_delta_bytes=(int(f['rgba24_bytes']) - int(f['qoi_bytes']) if f.get('rgba24_bytes') else ''),
                         failure_basis=('rgba' if 'rgba_fail' in it['kinds'] else 'yuva'),
                         marginal_bytes=int(f['marginal_bytes']), joint_bytes=int(f['joint_bytes']), fixed_gap_bytes=Fraction(f['fixed_gap_bytes']),
                         pad_gap_bytes=Fraction(f['pad_gap_bytes']), payload_bits=int(f['payload_bits']), payload_bytes=int(f['payload_bytes']),
                         header_bytes=int(f['candidate_header_bytes']), yuv_bits=int(f['yuv_bits']), a_bits=int(f['a_bits']),
                         yuv_bytes=Fraction(int(f['yuv_bits']), 8), a_bytes=Fraction(int(f['a_bits']), 8),
                         yuv_gap_vs_qoy3_bytes=Fraction(f['yuv_gap_vs_qoy3_bytes']),
                         yuv_gap_vs_qoy4_colourrun_bytes=Fraction(f['yuv_gap_vs_qoy4_colour_run_bytes']),
                         a_gap_vs_marginal_bytes=Fraction(f['a_gap_vs_marginal_bytes']),
                         a_gap_vs_alpha_chunk_bytes=Fraction(f['a_gap_vs_alpha_chunk_bytes']),
                         reconstruct_error=int(f['reconstruct_error']),
                         alpha_zero_px=ast['alpha_zero_px'], alpha_full_px=ast['alpha_full_px'], alpha_partial_px=ast['alpha_partial_px'],
                         alpha_unique=ast['alpha_unique'], alpha_boundary_px=ast['alpha_boundary_px'],
                         hidden_transparent_px=hidden['hidden_transparent_px'], hidden_nonzero_rgb_px=hidden['hidden_nonzero_rgb_px'],
                         hidden_y_non16_px=hidden['hidden_y_not16_px'], allzero_chroma_samples=hidden['allzero_chroma_samples'],
                         hidden_chroma_affect_samples=residual['hidden_chroma_affect_samples'],
                         repeat_upper_bytes=Fraction(repeat_bits, 8), control_only_upper_bytes=Fraction(b['control_only_upper_bytes']),
                         sparse_result_opt_upper_bytes=Fraction(b['sparse_result_opt_upper_bytes']),
                         control_upper_minus_delta_bytes=Fraction(b['control_only_upper_bytes']) - delta,
                         sparse_upper_minus_delta_bytes=Fraction(b['sparse_result_opt_upper_bytes']) - delta,
                         repeat_upper_minus_delta_bytes=Fraction(repeat_bits, 8) - delta,
                         zero_run_bits=m['ALL']['zero_run_bits'], gap8_blocks=m['ALL']['gap8_blocks'],
                         legacy_tag0_blocks=m['ALL']['legacy_tag0_left_blocks'] + m['ALL']['legacy_tag0_up_blocks'],
                         repeat_short_bits=m['ALL']['repeat_short_bits']))
    wcsv('items_summary.csv', isum, ['id', 'dataset', 'group', 'kinds', 'width', 'height', 'corpus', 'yuva15_bytes', 'qoy4_bytes', 'qoy3_bytes', 'rgba24_bytes', 'qoi_bytes', 'delta_bytes', 'yuva_delta_bytes', 'rgba_delta_bytes', 'failure_basis', 'marginal_bytes', 'joint_bytes', 'fixed_gap_bytes', 'pad_gap_bytes', 'payload_bits', 'payload_bytes', 'header_bytes', 'yuv_bits', 'a_bits', 'yuv_bytes', 'a_bytes', 'yuv_gap_vs_qoy3_bytes', 'yuv_gap_vs_qoy4_colourrun_bytes', 'a_gap_vs_marginal_bytes', 'a_gap_vs_alpha_chunk_bytes', 'reconstruct_error', 'alpha_zero_px', 'alpha_full_px', 'alpha_partial_px', 'alpha_unique', 'alpha_boundary_px', 'hidden_transparent_px', 'hidden_nonzero_rgb_px', 'hidden_y_non16_px', 'allzero_chroma_samples', 'hidden_chroma_affect_samples', 'repeat_upper_bytes', 'control_only_upper_bytes', 'sparse_result_opt_upper_bytes', 'control_upper_minus_delta_bytes', 'sparse_upper_minus_delta_bytes', 'repeat_upper_minus_delta_bytes', 'zero_run_bits', 'gap8_blocks', 'legacy_tag0_blocks', 'repeat_short_bits'])

    # ---------- verification + audit update ----------
    checks = []
    bad = []
    for it in items:
        ident = it['id']; f = fb[ident]; fc_i = fc[ident]; m = mech_by_item[ident]
        expect_keys = ['yuva15_bytes_match', 'yuva15_sha_match', 'yuva15_roundtrip', 'qoy4_bytes_match', 'qoy4_sha_match', 'qoy4_roundtrip', 'qoy3_bytes_match', 'qoy3_roundtrip', 'rgba24_bytes_match', 'rgba24_sha_match', 'rgba24_roundtrip', 'qoi_bytes_match', 'qoi_sha_match', 'qoi_roundtrip']
        flags_ok = all(fc_i.get(k) in ('1', '') for k in expect_keys)
        c1 = int(f['reconstruct_error']) == 0
        c2 = sum(m[p]['bits'] for p in ('Y', 'U', 'V', 'A')) == int(f['payload_bits'])
        c3 = all(int(m[p]['row_envelope_bits']) + int(m[p]['zero_run_bits']) + int(m[p]['gap8_header_bits']) + int(m[p]['gap8_gamma_bits']) + int(m[p]['gap8_value_bits']) + int(m[p]['legacy_control_bits']) + int(m[p]['legacy_payload_bits']) == int(m[p]['bits']) for p in ('Y', 'U', 'V', 'A', 'YUV', 'ALL'))
        c4 = all(int(m[p]['gap8_header_bits']) == 10 * int(m[p]['gap8_blocks']) for p in ('Y', 'U', 'V', 'A'))
        c5 = all(int(m[p]['gap8_gamma_bits']) + int(m[p]['gap8_value_bits']) + int(m[p]['gap8_header_bits']) == int(m[p]['gap8_blocks']) * 10 + int(m[p]['gap8_gamma_bits']) + int(m[p]['gap8_value_bits']) for p in ('Y', 'U', 'V', 'A'))
        c6 = all(int(m[p]['legacy_control_bits']) <= int(m[p]['legacy_blocks']) * 9 for p in ('Y', 'U', 'V', 'A'))
        checks.append(dict(id=ident, expectations_ok=int(flags_ok), recon_error_zero=int(c1), plane_bits_sum_ok=int(c2), mechanism_parts_sum_ok=int(c3), gap8_header_10b_ok=int(c4), gap8_parts_ok=int(c5), legacy_control_bound_ok=int(c6), hidden_formula_bad=hidden_by_id[ident][2]['formula_bad_samples']))
        if not (flags_ok and c1 and c2 and c3 and c4 and c5 and c6):
            bad.append(ident)
    # identity: YUV bytes, A bytes, fixed/pad reconstruct delta
    ident_bad = []
    for it in items:
        ident = it['id']; f = fb[ident]
        delta = Fraction(f['delta_bytes'])
        rec = Fraction(int(f['yuv_bits']), 8) - (int(f['qoy3_bytes']) - 22) + Fraction(int(f['a_bits']), 8) - int(f['marginal_bytes']) + Fraction(f['fixed_gap_bytes']) + Fraction(f['pad_gap_bytes'])
        if rec != delta: ident_bad.append(ident)
    # 16-sample block/zero-run checks
    short_zero = sum(int(r['zero_run_short_1_3_tokens']) for r in rg_rows)
    # sha of result artifacts
    art = {}
    for p in sorted(RES.glob('*')):
        if p.is_file() and p.name != 'audit.json':
            art[p.name] = dict(bytes=p.stat().st_size, sha256=sha_file(p))
    det = {}
    for p in sorted(DETAIL.glob('*')) if DETAIL.exists() else []:
        if p.is_file():
            det[p.name] = dict(bytes=p.stat().st_size, sha256=sha_file(p))
    audit = json.loads((RES / 'audit.json').read_text(encoding='utf-8'))
    audit['finalize'] = dict(
        script='scripts/summarize.py',
        note='Actual bits are parsed from real QNC2/QOY/QOI streams; theoretical bounds are labeled NOT_MEASURED; fractions mark split attribution of RUN tokens.',
        items=len(items),
        yuva_failures=[x['id'] for x in items if 'yuva_fail' in x['kinds']],
        rgba_failures=[x['id'] for x in items if 'rgba_fail' in x['kinds']],
        corpus_conventions={it['id']: corpus_of(it) for it in items},
        checks=checks,
        bad=bad,
        identity_bad=ident_bad,
        zero_run_short_1_3_tokens_total=short_zero,
        labels=dict(actual='exact bits/bytes parsed or encoded streams (see failure_codecs.csv)',
                    bounds='THEORETICAL_UPPER_BOUND_NOT_MEASURED: optimistic eliminable budgets, not measured savings',
                    tile='32x2 tile attribution: row-envelope bits split evenly across row blocks; RUN tokens split evenly across covered blocks; QOY RUN chunks split evenly across covered 2x2 blocks',
                    hidden='round14-alpha hidden_residual.csv: straight corpora use RGB of all pixels; legacy15 uses RGB flattened over (32,36,43) before I420; background values are reported separately'),
        artifacts=art,
        detail_files=det,
        tool_digests=dict(merged_header='c514d01a12b5ee269de2ab052b164ffe2bb46aa13ba9c403ba757b740a6692f5',
                          copy799_qnref='ab639c4770c3eb0496421e9b60de687a11174836d405ff3da62814a1fc69b044',
                          qoy_header='be5bd3225fc4670ed5f3436895cc3793b718024932bfd84fd8f3b8b6e1ebdb53',
                          qoi_header='34e75142624c233469a08a2b30e5549cce07f03c6b44bb0d4b74f06fcacf12ac'),
    )
    (RES / 'audit.json').write_text(json.dumps(audit, indent=1), encoding='utf-8')
    print('items', len(items), 'bad', bad, 'identity_bad', ident_bad, 'short_zero_tokens', short_zero)
    print('DONE', round(time.time() - t0, 1), 's')


if __name__ == '__main__':
    main()
