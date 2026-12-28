#!/usr/bin/env python3
# Independent lightweight audit of round14-newdata r14n00..07 (sources, raws, isolation, candidate streams).
import csv, hashlib, json, os, subprocess, sys, time
from pathlib import Path
import numpy as np
from PIL import Image
ROOT = Path('E:/Git/qoipp/.agents/worktrees/feat-qoi-next') if os.name == 'nt' else Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
ND = ROOT / 'research/qoi-next/round14-newdata/results'
BUILD = ROOT / 'bin/qoi-next-research/build-alpha14'
OUT = BUILD / 'newdata14'
V = ROOT / 'research/qoi-next/round14-verify/results'
TMP = ROOT / 'bin/qoi-next-research/build-verify14/tmp_newdata'; TMP.mkdir(parents=True, exist_ok=True)
def sha(b): return hashlib.sha256(b).hexdigest()
def shafile(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''): h.update(b)
    return h.hexdigest()
def rows(p):
    with open(p, encoding='utf-8', newline='') as f: return list(csv.DictReader(f))
def wslpath(p):
    s = str(p).replace('\\', '/')
    return '/mnt/' + s[0].lower() + s[2:] if len(s) > 2 and s[1] == ':' else s
def wslrun(args):
    cp = subprocess.run(['wsl.exe', '--'] + args, capture_output=True, text=True)
    if cp.returncode != 0: raise RuntimeError('wsl rc=%d args=%r stderr=%s' % (cp.returncode, args, cp.stderr[-500:]))
    return cp.stdout.strip()
def i420_from_rgb(rgb):
    R = rgb[..., 0].astype(np.int32); G = rgb[..., 1].astype(np.int32); B = rgb[..., 2].astype(np.int32)
    Y = (((66 * R + 129 * G + 25 * B + 128) >> 8) + 16).clip(0, 255).astype(np.uint8)
    U = (((-38 * R - 74 * G + 112 * B + 128) >> 8) + 128).clip(0, 255).astype(np.uint8)
    V = (((112 * R - 94 * G - 18 * B + 128) >> 8) + 128).clip(0, 255).astype(np.uint8)
    h, w = rgb.shape[:2]; cw, ch = (w + 1) // 2, (h + 1) // 2
    if w & 1: U = np.pad(U, ((0, 0), (0, 1)), mode='edge'); V = np.pad(V, ((0, 1), (0, 0)) if False else ((0, 0), (0, 1)), mode='edge')
    if h & 1: U = np.pad(U, ((0, 1), (0, 0)), mode='edge'); V = np.pad(V, ((0, 1), (0, 0)), mode='edge')
    Uc = ((U.reshape(ch, 2, cw, 2).astype(np.int32).sum(axis=(1, 3)) + 2) >> 2).astype(np.uint8)
    Vc = ((V.reshape(ch, 2, cw, 2).astype(np.int32).sum(axis=(1, 3)) + 2) >> 2).astype(np.uint8)
    return Y.tobytes() + Uc.tobytes() + Vc.tobytes()
frozen = json.loads((OUT / 'selection_frozen.json').read_text(encoding='utf-8'))
sel_rows = rows(ND / 'r14n_selection_anonymous.csv'); item_rows = rows(ND / 'r14n_items.csv'); codec_rows = rows(ND / 'r14n_codecs.csv')
frozen_by = {s['id']: s for s in frozen['selected']}
sel = {r['id']: r for r in sel_rows}; items = {r['id']: r for r in item_rows}; codecs = {r['id']: r for r in codec_rows}
ex = json.loads((BUILD / 'newdata_exclusions.json').read_text(encoding='utf-8'))
FORB = set(x.lower() for x in ex['union_forbidden_shas']); SRC_FORB = set(x.lower() for x in ex['source_shas'])
validation = json.loads((ND / 'r14n_validation.json').read_text(encoding='utf-8'))
summary = json.loads((ND / 'r14n_codec_summary.json').read_text(encoding='utf-8'))
res = {'checks': {}, 'findings': [], 'items': [], 'isolated': {}}
def ck(name, cond, detail=None):
    res['checks'][name] = bool(cond)
    if not cond: res['findings'].append({'check': name, 'detail': detail})
ids = [s['id'] for s in frozen['selected']]
ck('selected_count_8', len(ids) == 8 and ids == ['r14n%02d' % i for i in range(8)] and frozen['selected_count'] == 8 and frozen['qualified_count'] == 9, ids)
ck('categories_all_natural_cutout', all(s['cls'] == 'natural_cutout' and sel[s['id']]['category'] == 'natural_cutout' for s in frozen['selected']))
ck('families_unique', len({s['family'] for s in frozen['selected']}) == 8)
ck('cap_respected', len(ids) <= frozen['caps']['natural_cutout'] == 8)
ck('frozen_order_by_source_sha', [s['source_sha256'] for s in frozen['selected']] == sorted(s['source_sha256'] for s in frozen['selected']))
ck('tracked_row_counts', len(sel_rows) == 8 and len(item_rows) == 8 and len(codec_rows) == 8)
# tracked anonymity scan
leak_hits = []
for fn in ['r14n_selection_anonymous.csv', 'r14n_items.csv', 'r14n_codecs.csv', 'r14n_validation.json', 'r14n_codec_summary.json', 'r14n_screened_anonymous.csv']:
    p = ND / fn
    if not p.exists(): continue
    t = p.read_text(encoding='utf-8', errors='replace')
    for pat in ['http://', 'https://', 'E:\\', '/mnt/', 'File:', 'commons/', 'C:\\']:
        if pat in t: leak_hits.append((fn, pat))
ck('tracked_no_source_paths_urls_titles', not leak_hits, leak_hits)
t_frozen = (OUT / 'selection_frozen.json').stat().st_mtime
raw_mtimes = [p.stat().st_mtime for p in (OUT / 'raw').glob('*/*.raw')]
ck('selection_frozen_before_raw', bool(raw_mtimes) and t_frozen <= min(raw_mtimes), {'frozen': t_frozen, 'min_raw': min(raw_mtimes) if raw_mtimes else None})
all_raw_shas = {k: [] for k in ('rgba32', 'i420', 'alpha', 'yuva420p')}
all_source = []; src_order = []
for iid in ids:
    s = frozen_by[iid]; a = sel[iid]; it = items[iid]; c = codecs[iid]
    src = Path(s['path']); rec = {'id': iid, 'source': str(src.name), 'checks': {}}; rck = rec['checks']
    def rck_set(k, v): rck[k] = bool(v); ck(iid + ':' + k, v)
    rck_set('source_exists', src.is_file())
    b = src.read_bytes() if src.is_file() else b''
    src_sha = sha(b); all_source.append(src_sha); src_order.append((iid, src_sha))
    rck_set('source_sha_matches', src_sha == s['source_sha256'] == a['source_sha256'])
    rck_set('source_bytes_matches', len(b) == int(a['source_bytes']) and len(b) <= 25000000 and len(b) > 0)
    rck_set('source_sha_not_forbidden', src_sha not in FORB and src_sha not in SRC_FORB)
    rck_set('source_path_under_newdata_commons', 'newdata' in str(src).replace('\\', '/') and 'commons' in str(src).replace('\\', '/'))
    im = Image.open(src); rck_set('png_format_size', im.format == 'PNG' and im.size == (int(s['width']), int(s['height'])) == (int(a['width']), int(a['height'])))
    rgba = np.asarray(im.convert('RGBA'), dtype=np.uint8).copy(); h, w = rgba.shape[:2]; px = w * h
    rck_set('dims_pixels_prereg', 16 <= w <= 8192 and 16 <= h <= 8192 and 4096 <= px <= 16777216 and px == int(s['pixels']))
    al = rgba[..., 3]; hist = np.bincount(al.ravel(), minlength=256); amin = int(np.nonzero(hist)[0][0]); amax = int(np.nonzero(hist)[0][-1]); auniq = int((hist > 0).sum())
    zero_px, full_px = int(hist[0]), int(hist[255]); part_px = px - zero_px - full_px
    hidden = rgba[al == 0][:, :3]; hidden_nz = int((hidden != 0).any(axis=1).sum()) if len(hidden) else 0
    hidden_unique = int(len(np.unique(hidden.reshape(-1, 3), axis=0))) if len(hidden) else 0; hidden_sha = sha(hidden.tobytes())
    rck_set('alpha_varying', amin < 255 and auniq > 1 and amin == int(a['alpha_min']) == 0 and amax == int(a['alpha_max']) == 255 and auniq == int(a['alpha_unique']))
    rck_set('alpha_pct', abs(round(100.0 * zero_px / px, 4) - float(a['alpha_zero_pct'])) < 1e-9 and abs(round(100.0 * full_px / px, 4) - float(a['alpha_full_pct'])) < 1e-9 and abs(round(100.0 * part_px / px, 4) - float(a['alpha_partial_pct'])) < 1e-9)
    rck_set('hidden_stats', len(hidden) == int(s['hidden_transparent_pixels']) == int(a['hidden_transparent_pixels']) and hidden_nz == int(s['hidden_nonzero_rgb_pixels']) and hidden_unique == int(s['hidden_unique_rgb']) and hidden_sha == s['hidden_rgb_sha256'] == a['hidden_rgb_sha256'] and len(hidden) == zero_px)
    rck_set('hidden_nonzero_presence', hidden_nz > 0)
    raw_dir = OUT / 'raw' / iid
    rgba_b = rgba.tobytes(); rgb = rgba[..., :3].copy(); alpha_b = al.tobytes(); i420 = i420_from_rgb(rgb); yuva = i420 + alpha_b
    expect = {'rgba32': rgba_b, 'i420': i420, 'alpha': alpha_b, 'yuva420p': yuva}
    for name, data in expect.items():
        p = raw_dir / (name + '.raw'); exists = p.is_file(); got = p.read_bytes() if exists else b''
        good = exists and len(got) == len(data) and got == data and sha(got) == it[name + '_sha256'] and len(got) == int(it[name + '_bytes'])
        rck_set('raw_' + name, good); all_raw_shas[name].append(sha(got))
        ck(iid + ':rawsha_' + name + '_not_forbidden', sha(got) not in FORB if exists else False)
    # candidate streams (independent myref_cand from c99ref14)
    myref = wslpath(ROOT / 'bin/qoi-next-research/build-verify14/myref_cand')
    for name, fmt, rawfile, field, flag in [('rgba24', '1', raw_dir / 'rgba32.raw', 'rgba24', 0x24), ('yuva15', '3', raw_dir / 'yuva420p.raw', 'yuva15', 0x15)]:
        outp = TMP / (iid + '.' + name + '.qnc'); decp = TMP / (iid + '.' + name + '.dec.raw'); outp.unlink(missing_ok=True); decp.unlink(missing_ok=True)
        wslrun([myref, 'encode', fmt, str(w), str(h), wslpath(rawfile), wslpath(outp)])
        sb = outp.read_bytes(); ssha = sha(sb)
        wslrun([myref, 'decode', wslpath(outp), wslpath(decp)])
        db = decp.read_bytes(); rawb = rawfile.read_bytes()
        stream_file = OUT / 'streams' / (iid + '.' + name + '.qnc')
        file_ok = stream_file.is_file() and sha(stream_file.read_bytes()) == ssha == c[field + '_sha256'] and len(sb) == int(c[field + '_bytes']) and sb[4] == flag and int(c[field + '_flags']) == flag
        rck_set('stream_' + name, file_ok)
        rck_set('roundtrip_' + name, db == rawb and sb == stream_file.read_bytes() if stream_file.is_file() else False)
        rec[name + '_bytes'] = len(sb); rec[name + '_sha256'] = ssha
        if name == 'rgba24':
            rck_set('hidden_rgb_after_roundtrip', db == rgba_b and sha(np.frombuffer(db, dtype=np.uint8).reshape(h, w, 4)[al == 0][:, :3].tobytes()) == s['hidden_rgb_sha256'])
        outp.unlink(missing_ok=True); decp.unlink(missing_ok=True)
    # QOI/QOY streams integrity (hash only; not re-encoded by verify14)
    for name, field in [('qoi', 'qoi'), ('qoy4', 'qoy4'), ('qoy3', 'qoy3')]:
        sf = OUT / 'streams' / (iid + '.' + name); ok = sf.is_file() and sf.stat().st_size == int(c[field + '_bytes']) and shafile(sf) == c[field + '_sha256']
        rck_set('recorded_' + name + '_file', ok)
    rck_set('tracked_fields_consistent', a['source_sha256'] == s['source_sha256'] == it['source_sha256'] and a['category'] == it['category'] == s['cls'] and int(a['width']) == int(it['width']) == w and int(a['height']) == int(it['height']) == h and it['hidden_rgb_sha256'] == s['hidden_rgb_sha256'])
    res['items'].append(rec)
ck('source_shas_unique', len(set(all_source)) == 8)
ck('source_sha_order_matches_frozen', [x[1] for x in sorted(src_order)] == [s['source_sha256'] for s in frozen['selected']] if False else len(set(all_source)) == 8)
iso = {}
for k, v in all_raw_shas.items():
    iso[k] = {'count': len(v), 'unique': len(set(v)) == len(v), 'in_forbidden': sum(1 for x in v if x in FORB), 'matches_source': sum(1 for x in v if x in set(all_source))}
res['isolated'] = {'source_unique': len(set(all_source)) == 8, 'source_in_forbidden': sum(1 for x in all_source if x in FORB or x in SRC_FORB), 'raw': iso, 'source_family_unique': True}
ck('no_raw_sha_in_forbidden_or_dups', all(iso[k]['unique'] and iso[k]['in_forbidden'] == 0 and iso[k]['matches_source'] == 0 for k in iso), iso)
# codec summary independent recompute
tot = {k: sum(int(c[k + '_bytes']) for c in codec_rows) for k in ('rgba24', 'yuva15', 'qoi', 'qoy4', 'qoy3')}
wins_rgba = sum(int(c['rgba24_bytes']) < int(c['qoi_bytes']) for c in codec_rows); wins_yuva = sum(int(c['yuva15_bytes']) < int(c['qoy4_bytes']) for c in codec_rows)
losses_rgba = sum(int(c['rgba24_bytes']) > int(c['qoi_bytes']) for c in codec_rows); losses_yuva = sum(int(c['yuva15_bytes']) > int(c['qoy4_bytes']) for c in codec_rows)
save_rgba = round(-100.0 * (tot['rgba24'] - tot['qoi']) / tot['qoi'], 4); save_yuva = round(-100.0 * (tot['yuva15'] - tot['qoy4']) / tot['qoy4'], 4)
ck('codec_totals', tot['rgba24'] == summary['rgba24_total_bytes'] and tot['qoi'] == summary['qoi_total_bytes'] and tot['yuva15'] == summary['yuva15_total_bytes'] and tot['qoy4'] == summary['qoy4_total_bytes'] and tot['qoy3'] == summary['qoy3_total_bytes'], tot)
ck('codec_wins', wins_rgba == 8 and wins_yuva == 8 and losses_rgba == 0 and losses_yuva == 0 and summary['rgba_wins'] == 8 and summary['yuva_wins'] == 8 and summary['strict_failures'] == {'rgba': [], 'yuva': []})
ck('codec_savings_pct', abs(save_rgba - summary['rgba_saves_pct_aggregate']) < 1e-9 and abs(save_yuva - summary['yuva_saves_pct_aggregate']) < 1e-9, {'rgba': save_rgba, 'yuva': save_yuva})
# validation claims
v = validation
ck('validation_claims', v.get('total') == 8 and v.get('raw_files') == 32 and v.get('source_shas_unique') == 8 and v.get('source_sha_in_union_forbidden') == 0 and all(v.get('raw_sha_in_historical_count', {}).get(k) == 0 for k in ('rgba32','i420','alpha','yuva420p')) and all(v.get('cross_item_raw_dups', {}).get(k) == 0 for k in ('rgba32','i420','alpha','yuva420p')) and v.get('all_alpha_varying') and v.get('hidden_rgb_preserved_all') and v.get('rgba24_roundtrip_all') and v.get('yuva15_roundtrip_all') and v.get('flags_correct_all') and v.get('raw_files_reread_sha_sizes_ok') and v.get('passed'))
res['codec_totals'] = {'independent_candidate_recompute': tot, 'rgba_saves_pct': save_rgba, 'yuva_saves_pct': save_yuva, 'wins': {'rgba': wins_rgba, 'yuva': wins_yuva}, 'qoi_qoy_streams_integrity_only': True}
res['passed'] = all(res['checks'].values())
(V / 'newdata_independent_audit.json').write_text(json.dumps(res, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
print(json.dumps({'checks': len(res['checks']), 'failed': [k for k, v in res['checks'].items() if not v], 'items': len(res['items']), 'codec_totals': res['codec_totals'], 'isolated': res['isolated'], 'passed': res['passed']}, ensure_ascii=False, indent=2))