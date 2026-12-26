#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Round-9 new-alpha mini holdout: finalize anonymous upstream results (sha256), alpha9 manifest, validation."""
import csv, hashlib, json, time
from datetime import datetime, timezone
from pathlib import Path
from collections import Counter
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
R9 = ROOT / 'bin/qoi-next-research/data/round9'
RES = HERE / 'results'

def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for c in iter(lambda: f.read(1 << 20), b''): h.update(c)
    return h.hexdigest()

def main():
    manifest = json.loads((R9 / 'alpha_manifest.json').read_text(encoding='utf-8'))
    items = manifest['items']
    items_by_id = {it['id']: it for it in items}
    raw = list(csv.DictReader(open(R9 / 'alpha_upstream_raw.csv', encoding='utf-8')))
    assert len(raw) == 54, len(raw)
    rows = []; bad = []
    for r in raw:
        it = items_by_id[r['id']]
        sid = r['id']; lay = r['layout']
        fn = sid + ('_rgba32.qoi' if lay == 'rgba32' else '_yuva420p.qoy')
        sp = R9 / 'upstream_streams' / fn
        if not sp.exists(): bad.append([sid, lay, 'missing stream']); continue
        sbytes = sp.stat().st_size; ssha = sha(sp)
        if sbytes != int(r['bytes']): bad.append([sid, lay, 'stream size', sbytes, r['bytes']])
        rt = int(r['qoi_roundtrip']) if lay == 'rgba32' else (int(r['qoy_roundtrip']) and int(r['layout_roundtrip']))
        if not rt: bad.append([sid, lay, 'roundtrip flag 0'])
        rows.append({'id': sid, 'category': it['category'], 'group': it['group'], 'layout': lay,
                     'width': int(r['width']), 'height': int(r['height']), 'pixels': int(r['pixels']),
                     'upstream': r['upstream'], 'bytes': int(r['bytes']), 'bpp': float(r['bpp']),
                     'stream_sha256': ssha, 'roundtrip_exact': int(rt)})
    rows.sort(key=lambda x: (x['id'], 0 if x['layout'] == 'rgba32' else 1))
    with open(RES / 'alpha_upstream.csv', 'w', newline='', encoding='utf-8') as f:
        cols = ['id', 'category', 'group', 'layout', 'width', 'height', 'pixels', 'upstream', 'bytes', 'bpp', 'stream_sha256', 'roundtrip_exact']
        w = csv.DictWriter(f, fieldnames=cols); w.writeheader(); w.writerows(rows)
    def agg(rs):
        n = len(rs); px = sum(r['pixels'] for r in rs); b = sum(r['bytes'] for r in rs)
        return {'streams': n, 'items': len(set(r['id'] for r in rs)), 'pixels': px, 'bytes': b, 'bpp': round(8.0 * b / px, 6),
                'roundtrip_exact': sum(r['roundtrip_exact'] for r in rs)}
    summary = {'schema': 'qoi-next-round9-alpha-new-upstream-v1',
               'generated_utc': datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ'),
               'tool': 'baseline_alpha.cpp (third_party/qoi.h channels=4 via benchmark/qoi_ref.cpp; third_party/qoy.h channels=4 via benchmark/qoy_ref.c + qoypp_bench_image make_reference_blocks/blocks_to_layout)',
               'streams': len(rows), 'items': len(items),
               'roundtrip_exact_streams': sum(r['roundtrip_exact'] for r in rows),
               'mismatches': bad,
               'by_layout': {lay: agg([r for r in rows if r['layout'] == lay]) for lay in ('rgba32', 'yuva420p')},
               'by_group_layout': []}
    for g in [x for x in ('new_art_alpha', 'new_sprite_small', 'new_logo_small', 'new_sysres_alpha', 'new_sysapps_alpha')]:
        for lay in ('rgba32', 'yuva420p'):
            rs = [r for r in rows if r['group'] == g and r['layout'] == lay]
            rec = {'group': g, 'layout': lay}; rec.update(agg(rs)); summary['by_group_layout'].append(rec)
    (RES / 'alpha_upstream_summary.json').write_text(json.dumps(summary, ensure_ascii=False, indent=1), encoding='utf-8')
    print('[upstream]', json.dumps(summary['by_layout'], ensure_ascii=False), 'roundtrip', summary['roundtrip_exact_streams'], '/', len(rows), 'bad', len(bad))
    for t in summary['by_group_layout']: print(' ', t['group'], t['layout'], t['items'], t['bytes'], t['bpp'])

    # ---- alpha9-friendly ignored manifest ----
    a9 = {'schema': 'qoi-next-round9-alpha9-manifest-v1', 'generated_utc': datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ'),
          'note': 'IGNORED local manifest for alpha9 (task-45). Raw paths are relative to worktree root. All items are real transparent PNGs with varying alpha; none were used by round6/7/8 or the round3 corpus inventory.',
          'worktree_root': str(ROOT).replace('\\', '/'), 'data_root': 'bin/qoi-next-research/data/round9',
          'layouts': {'rgba32': 'R,G,B,A interleaved, W*H*4, straight alpha',
                      'yuva420p': 'Y|U|V|A contiguous; A full-resolution follows V; W*H + 2*cw*ch + W*H',
                      'i420': 'Y|U|V from straight RGB (BT.601 limited-range integer approx; 2x2 box chroma); same Y/U/V bytes as yuva420p prefix',
                      'rgb24/nv12/alpha': 'diagnostic/extra'},
          'source_kind_policy': 'all real source files (PNG decoded with Pillow 11.0.0); no synthetic items in this set',
          'counts': {'items': len(items), 'streams_rgba32_and_yuva420p': len(rows), 'by_group': dict(Counter(it['group'] for it in items)),
                     'total_pixels': sum(it['pixels'] for it in items)},
          'items': []}
    for it in items:
        l = it['layouts']; a = it['alpha']
        a9['items'].append({'id': it['id'], 'category': it['category'], 'group': it['group'], 'source_kind': it['source_kind'],
                            'width': it['width'], 'height': it['height'], 'pixels': it['pixels'],
                            'alpha': {'min': a['alpha_min'], 'max': a['alpha_max'], 'unique': a['alpha_unique'],
                                      'zero_pct': a['alpha_zero_pct'], 'full_pct': a['alpha_full_pct'], 'partial_pct': a['alpha_partial_pct'],
                                      'mean_abs_dh': a['alpha_mean_abs_dh'], 'mean_abs_dv': a['alpha_mean_abs_dv']},
                            'raw': {k: 'bin/qoi-next-research/data/round9/' + l[k]['path'] for k in ('rgba32', 'i420', 'yuva420p', 'alpha', 'rgb24', 'nv12')},
                            'sha256': {k: l[k]['sha256'] for k in ('rgba32', 'i420', 'yuva420p')},
                            'bytes': {k: l[k]['bytes'] for k in ('rgba32', 'i420', 'yuva420p')}})
    (R9 / 'alpha9_manifest.json').write_text(json.dumps(a9, ensure_ascii=False, indent=1), encoding='utf-8')
    print('[alpha9 manifest]', R9 / 'alpha9_manifest.json', 'items', len(a9['items']))

    # ---- validation ----
    issues = []
    used_paths = set(); used_sha = set(); old_raw = set()
    for rd in ('round6', 'round7', 'round8'):
        m = json.loads((ROOT / 'bin/qoi-next-research/data' / rd / 'manifest.json').read_text(encoding='utf-8'))
        for it in m['items']:
            s = it.get('source', {})
            if s.get('path'): used_paths.add(str(Path(s['path']).resolve()).lower())
            if s.get('sha256'): used_sha.add(s['sha256'].lower())
            for layv in it.get('layouts', {}).values(): old_raw.add(layv['sha256'])
    for r in csv.DictReader(open(ROOT / 'research/qoi-next/corpus/results/inventory.csv', encoding='utf-8')):
        if r.get('source'):
            try: used_paths.add(str(Path(r['source']).resolve()).lower())
            except OSError: pass
        if r.get('source_sha256'): used_sha.add(r['source_sha256'].lower())
    src_shas = set(); raw_shas = set()
    for it in items:
        sp = Path(it['source']['path'])
        if not sp.exists(): issues.append('missing source ' + it['id'])
        else:
            hs = sha(sp)
            if hs != it['source']['sha256']: issues.append('source sha mismatch ' + it['id'])
            if hs in used_sha: issues.append('source sha overlaps used ' + it['id'])
            if hs in src_shas: issues.append('dup source sha ' + it['id'])
            src_shas.add(hs)
            if str(sp.resolve()).lower() in used_paths: issues.append('source path overlaps used ' + it['id'])
            if str(sp.parent.resolve()).lower() in set(str(Path(p).parent) for p in used_paths): issues.append('source folder used before ' + it['id'])
        if not (it['alpha']['alpha_min'] < 255 and it['alpha']['alpha_unique'] > 1): issues.append('alpha not varying ' + it['id'])
        for lay, f in it['layouts'].items():
            fp = R9 / f['path']
            if not fp.exists(): issues.append('missing raw ' + it['id'] + ' ' + lay); continue
            if fp.stat().st_size != f['bytes']: issues.append('size ' + it['id'] + ' ' + lay)
            hraw = sha(fp)
            if hraw != f['sha256']: issues.append('raw sha mismatch ' + it['id'] + ' ' + lay)
            if hraw in old_raw: issues.append('raw sha overlaps old ' + it['id'] + ' ' + lay)
            raw_shas.add(hraw)
        # alpha profile vs rgba raw
        l = it['layouts']; a = it['alpha']
        if l['rgba32']['bytes'] != it['width'] * it['height'] * 4: issues.append('rgba size formula ' + it['id'])
        if l['yuva420p']['bytes'] != l['i420']['bytes'] + it['width'] * it['height']: issues.append('yuva size formula ' + it['id'])
    for r in rows:
        if not (R9 / 'upstream_streams' / (r['id'] + ('_rgba32.qoi' if r['layout'] == 'rgba32' else '_yuva420p.qoy'))).exists(): issues.append('missing upstream stream ' + r['id'])
    val = {'schema': 'qoi-next-round9-alpha-new-validation-v1', 'items': len(items), 'raw_files': len(raw_shas),
           'source_files_checked': len(src_shas), 'source_sha_overlap_round6_7_8_corpus': len(src_shas & used_sha),
           'raw_sha_overlap_round6_7_8': len(raw_shas & old_raw),
           'all_alpha_varying': all(it['alpha']['alpha_min'] < 255 and it['alpha']['alpha_unique'] > 1 for it in items),
           'all_source_folders_new': all(not it['source_folder_used_before'] for it in items),
           'upstream_rows': len(rows), 'upstream_roundtrip_exact': sum(r['roundtrip_exact'] for r in rows),
           'upstream_sha256_matches': all(r['stream_sha256'] == sha(R9 / 'upstream_streams' / (r['id'] + ('_rgba32.qoi' if r['layout'] == 'rgba32' else '_yuva420p.qoy'))) for r in rows),
           'issues': issues, 'passed': len(issues) == 0}
    (RES / 'alpha_new_validation.json').write_text(json.dumps(val, ensure_ascii=False, indent=1), encoding='utf-8')
    print('[validation]', json.dumps(val, ensure_ascii=False))

if __name__ == '__main__':
    main()
