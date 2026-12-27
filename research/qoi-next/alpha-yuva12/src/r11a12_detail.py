#!/usr/bin/env python3
# r11a12 deep-dive: binary-alpha edge geometry, block geometry, candidate plane/token
# accounting, QOY alpha-chunk types, and the exact additive delta decomposition.
import csv, json, os
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..', '..'))
SRC = os.path.join(ROOT, 'research', 'qoi-next', 'alpha-yuva12')
RES = os.path.join(SRC, 'results')
BUILD = os.path.join(ROOT, 'bin', 'qoi-next-research', 'build-alpha-yuva12')
ITEM = 'r11a12'
def load(path, delimiter=','):
    with open(path, encoding='utf-8', newline='') as f: return list(csv.DictReader(f, delimiter=delimiter))
def main():
    meta = {r['item']: r for r in load(os.path.join(RES, 'items14_meta.csv'))}[ITEM]
    w = int(meta['width']); h = int(meta['height']); wh = w * h; cw = (w + 1) // 2; ch = (h + 1) // 2; cc = cw * ch
    raw = open(os.path.join(ROOT, meta['yuva_path'] if 'yuva_path' in meta else '', ), 'rb').read() if False else None
    yuva_path = os.path.join(ROOT, 'bin', 'qoi-next-research', 'build-round11-newdata', 'raw', ITEM, 'yuva420p.raw')
    raw = open(yuva_path, 'rb').read()
    assert len(raw) == 2 * wh + 2 * cc
    Y = raw[:wh]; U = raw[wh:wh + cc]; V = raw[wh + cc:wh + 2 * cc]; A = raw[wh + 2 * cc:]
    hist = [0] * 256
    for v in A: hist[v] += 1
    values = [(v, hist[v]) for v in range(256) if hist[v]]
    assert values == [(0, 12894), (255, 14466)], values
    hp = sum(sum(1 for x in range(1, w) if A[y * w + x] != A[y * w + x - 1]) for y in range(h))
    vp = sum(sum(1 for x in range(w) if A[y * w + x] != A[(y - 1) * w + x]) for y in range(1, h))
    boundary_pixels = 0
    for y in range(h):
        for x in range(w):
            v = A[y * w + x]
            if (x > 0 and A[y * w + x - 1] != v) or (x + 1 < w and A[y * w + x + 1] != v) or \
               (y > 0 and A[(y - 1) * w + x] != v) or (y + 1 < h and A[(y + 1) * w + x] != v): boundary_pixels += 1
    row_all0 = row_all255 = row_mixed = row_repeat = 0
    for y in range(h):
        row = A[y * w:(y + 1) * w]; s = set(row)
        if s == {0}: row_all0 += 1
        elif s == {255}: row_all255 += 1
        else: row_mixed += 1
        if y > 0 and row == A[(y - 1) * w:y * w]: row_repeat += 1
    full_zero = full_ones = full_mixed = 0; fbx = w // 16
    for y in range(h):
        for bx in range(fbx):
            blk = A[y * w + bx * 16:y * w + bx * 16 + 16]
            if all(v == 0 for v in blk): full_zero += 1
            elif all(v == 255 for v in blk): full_ones += 1
            else: full_mixed += 1
    tail_zero = tail_ones = tail_mixed = 0; tail_n = w - fbx * 16
    if tail_n:
        for y in range(h):
            blk = A[y * w + fbx * 16:y * w + w]
            if all(v == 0 for v in blk): tail_zero += 1
            elif all(v == 255 for v in blk): tail_ones += 1
            else: tail_mixed += 1
    chroma_zero = chroma_ones = chroma_mixed = 0
    for by in range(ch):
        for bx in range(cw):
            vals = set()
            for dy in range(2):
                yy = min(2 * by + dy, h - 1)
                for dx in range(2):
                    xx = min(2 * bx + dx, w - 1); vals.add(A[yy * w + xx])
            if vals == {0}: chroma_zero += 1
            elif vals == {255}: chroma_ones += 1
            else: chroma_mixed += 1
    planes = {r['plane']: r for r in load(os.path.join(RES, 'plane_accounting.csv')) if r['item'] == ITEM}
    qoy = json.load(open(os.path.join(RES, 'qoy_chunk_counts.json'), encoding='utf-8'))[ITEM]
    bd = [r for r in load(os.path.join(RES, 'failures14_breakdown.csv')) if r['item'] == ITEM][0]
    summary = json.load(open(os.path.join(RES, 'summary.json'), encoding='utf-8'))
    def plane_summary(p):
        keys = ['width','height','samples','bits','bits_div8_decimal','row_coded','row_coded_prefix_bits','const_runs','const_rows','const_bits',
                'repeat_runs','repeat_rows','repeat_bits','gap8_blocks','gap8_full_blocks','gap8_tail_blocks','gap8_left_blocks','gap8_up_blocks',
                'gap8_bits','gap8_header_bits','gap8_body_bits','gap8_gamma_bits','gap8_value_bits','gap8_nonzero_samples',
                'legacy_left_blocks','legacy_left_nonzero_blocks','legacy_left_zero_tag0_blocks','legacy_left_zero_tag0_full_blocks',
                'legacy_left_zero_tag0_tail_blocks','legacy_left_bits','legacy_up_blocks','legacy_up_bits','zero_run_tokens','zero_run_blocks',
                'zero_run_bits','zero_left_full_blocks','coded_blocks_full','coded_blocks_tail']
        out = {k: (int(p[k]) if k not in ('bits_div8_decimal',) else p[k]) for k in keys}
        out['bits_div8'] = int(p['bits']) / 8.0; return out
    out = dict(item=ITEM, width=w, height=h, pixels=wh, chroma_width=cw, chroma_height=ch,
               alpha=dict(values={str(v): c for v, c in values}, zero_pct=round(100.0 * hist[0] / wh, 4), full_pct=round(100.0 * hist[255] / wh, 4),
                          horizontal_transitions=hp, vertical_transitions=vp, total_adjacent_transitions=hp + vp,
                          boundary_pixels=boundary_pixels, boundary_pixel_pct=round(100.0 * boundary_pixels / wh, 4),
                          rows_all_zero=row_all0, rows_all_255=row_all255, rows_mixed=row_mixed, rows_equal_previous=row_repeat),
               block_geometry=dict(full16_total=fbx * h, full16_all_zero=full_zero, full16_all_255=full_ones, full16_mixed=full_mixed,
                                   tail_total=h if tail_n else 0, tail_width=tail_n, tail_all_zero=tail_zero, tail_all_255=tail_ones, tail_mixed=tail_mixed,
                                   chroma2x2_total=cw * ch, chroma2x2_all_zero=chroma_zero, chroma2x2_all_255=chroma_ones,
                                   chroma2x2_crossing_alpha_edge=chroma_mixed),
               chroma=dict(U_distinct=len(set(U)), V_distinct=len(set(V)), U_min=min(U), U_max=max(U), V_min=min(V), V_max=max(V)),
               candidate=plane_summary if False else {k: plane_summary(p) for k, p in planes.items()},
               qoy=dict(qoy4_counts=qoy['qoy4']['counts'], qoy3_counts=qoy['qoy3']['counts'], qoy4_alpha_bytes=qoy['qoy4']['alpha_bytes'],
                        qoy4_colour_bytes=qoy['qoy4']['colour_bytes'], qoy4_run_bytes=qoy['qoy4']['run_bytes'],
                        qoy4_alpha_chunks=qoy['qoy4']['alpha_chunks'], qoy4_colour_chunks=qoy['qoy4']['colour_chunks'], qoy4_run_chunks=qoy['qoy4']['run_chunks'],
                        qoy3_colour_bytes=qoy['qoy3']['colour_bytes'], qoy3_run_bytes=qoy['qoy3']['run_bytes'],
                        marginal_bytes=qoy['marginal_bytes'], non_alpha_joint_delta_bytes=qoy['non_alpha_joint_delta_bytes']),
               breakdown=bd,
               binary_alpha_context=summary['binary_alpha'])
    # payload composition and additive delta terms for quick reading
    pb = int(bd['payload_bits'])
    out['composition'] = {k: dict(bits=int(planes[k]['bits']), bytes_div8=int(planes[k]['bits']) / 8.0, share_pct=round(100.0 * int(planes[k]['bits']) / pb, 4)) for k in ['Y','U','V','A']}
    out['delta_terms'] = dict(candidate_bytes=int(bd['candidate_bytes']), qoy4_bytes=int(bd['qoy4_bytes']), delta_vs_qoy4=int(bd['delta_vs_qoy4']),
                              yuv_minus_qoy3_chunks_bytes=float(bd['yuv_minus_qoy3_chunks_bytes']),
                              A_minus_marginal_bytes=float(bd['A_minus_marginal_bytes']),
                              A_minus_qoy_alpha_chunks_bytes=float(bd['A_minus_qoy_alpha_chunks_bytes']),
                              fixed_container_delta_bytes=int(bd['fixed_container_delta_bytes']), padding_bytes=float(bd['padding_bytes']),
                              delta_reconstructed=float(bd['delta_reconstructed']))
    with open(os.path.join(RES, 'r11a12_detail.json'), 'w', encoding='utf-8') as f: json.dump(out, f, ensure_ascii=False, indent=1)
    print(json.dumps({k: out[k] for k in ['alpha','block_geometry','chroma','composition','delta_terms']}, ensure_ascii=False, indent=1))
    print('A plane:', json.dumps(planes['A'], ensure_ascii=False)[:1200])
    print('QOY:', json.dumps(out['qoy'], ensure_ascii=False))
if __name__ == '__main__': main()
