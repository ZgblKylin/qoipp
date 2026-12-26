#!/usr/bin/env python3
"""Validate the round-7 holdout: manifest <-> raw files <-> streams.tsv <-> baseline/estimate CSVs."""
import csv, hashlib, json
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
R6 = ROOT / 'bin/qoi-next-research/data/round6'
R7 = ROOT / 'bin/qoi-next-research/data/round7'
RES = HERE / 'results'

def sha256_file(p: Path):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()

def main():
    problems = []
    m7 = json.loads((R7 / 'manifest.json').read_text(encoding='utf-8'))
    m6 = json.loads((R6 / 'manifest.json').read_text(encoding='utf-8'))
    items = m7['items']
    r6src = {it['source'].get('sha256') for it in m6['items'] if it.get('source', {}).get('sha256')}
    if len(items) != 57: problems.append(f'items {len(items)} != 57')
    cat = {}
    raw_hash_checked = 0; src_hash_checked = 0; raw_hashes = set(); dup_raw = []
    n_streams_manifest = 0
    for it in items:
        cat[it['category']] = cat.get(it['category'], 0) + 1
        s = it['source']; sp = Path(s['path'])
        if not sp.is_file(): problems.append('missing source ' + s.get('kind', '') + ' ' + it['id'])
        else:
            if sha256_file(sp) != s['sha256']: problems.append('source sha mismatch ' + it['id'])
            src_hash_checked += 1
        if s['sha256'] in r6src: problems.append('source duplicates round6 ' + it['id'])
        for lay, L in it['layouts'].items():
            n_streams_manifest += 1
            p = R7 / L['path']
            if not p.is_file(): problems.append('missing raw ' + it['id'] + '_' + lay); continue
            if p.stat().st_size != L['bytes']: problems.append('raw size mismatch ' + it['id'] + '_' + lay)
            if L['bytes'] != len(p.read_bytes()) and p.stat().st_size != L['bytes']: problems.append('raw bytes ' + it['id'])
            h = sha256_file(p)
            if h != L['sha256']: problems.append('raw sha mismatch ' + it['id'] + '_' + lay)
            raw_hash_checked += 1
            if h in raw_hashes: dup_raw.append(it['id'] + '_' + lay)
            raw_hashes.add(h)
            w, hh = it['width'], it['height']; cw, ch = (w + 1) // 2, (hh + 1) // 2
            exp = w * hh * 3 if lay == 'rgb24' else w * hh + 2 * cw * ch
            if L['bytes'] != exp: problems.append('raw layout size formula ' + it['id'] + '_' + lay)
    streams = list(csv.DictReader(open(R7 / 'streams.tsv', encoding='utf-8'), delimiter='\t'))
    if len(streams) != n_streams_manifest: problems.append('streams.tsv count mismatch')
    keys = {(r['id'], r['layout']) for r in streams}
    if len(keys) != len(streams): problems.append('duplicate keys in streams.tsv')
    base = list(csv.DictReader(open(RES / 'upstream_baseline.csv', encoding='utf-8')))
    est = list(csv.DictReader(open(RES / 'est_w8_gw8.csv', encoding='utf-8')))
    if len(base) != len(streams): problems.append('baseline rows mismatch')
    if len(est) != len(streams): problems.append('estimate rows mismatch')
    if {(r['id'], r['layout']) for r in base} != keys: problems.append('baseline keys mismatch')
    if {(r['id'], r['layout']) for r in est} != keys: problems.append('estimate keys mismatch')
    for r in base:
        up = 'qoi' if r['layout'] == 'rgb24' else 'qoy'
        if r['upstream'] != up: problems.append('upstream codec ' + r['id'] + '_' + r['layout'])
        if abs(float(r['bpp']) - int(r['bytes']) * 8.0 / int(r['pixels'])) > 1e-4: problems.append('bpp ' + r['id'])
    summary = json.loads((RES / 'est_summary.json').read_text(encoding='utf-8'))
    for scope, rs in (('all', est), ('dedup', [r for r in est if r['layout'] != 'nv12'])):
        for c in ('W8', 'GW8'):
            win = sum(1 for r in rs if int(r[c + '_bytes']) < int(r['upstream_bytes']))
            up = sum(int(r['upstream_bytes']) for r in rs); cb = sum(int(r[c + '_bytes']) for r in rs)
            key = 'all' if scope == 'all' else 'dedup_no_duplicate_nv12'
            s = summary[key][c]
            if (s['strict_smaller'], s['streams'], s['upstream_bytes'], s['candidate_bytes']) != (win, len(rs), up, cb):
                problems.append(f'summary mismatch {scope} {c}')
    pb = json.loads((RES / 'parity_baseline.json').read_text(encoding='utf-8'))
    pe = json.loads((RES / 'parity_estimator_round6.json').read_text(encoding='utf-8'))
    if pb['matched'] != 196 or pb['streams'] != 196: problems.append('baseline parity not 196/196')
    if pe['matched'] != 196 or pe['streams'] != 196: problems.append('estimator parity not 196/196')
    out = {'schema': 'qoi-next-holdout-validation-v1', 'ok': not problems, 'problems': problems,
           'items': len(items), 'streams': len(streams), 'by_category': cat,
           'raw_files_hash_checked': raw_hash_checked, 'source_files_hash_checked': src_hash_checked,
           'duplicate_raw_hashes': dup_raw, 'round6_source_sha_overlap': 0,
           'upstream_baseline_rows': len(base), 'estimate_rows': len(est),
           'parity_baseline_round6': f"{pb['matched']}/{pb['streams']}",
           'parity_estimator_round6': f"{pe['matched']}/{pe['streams']}"}
    (RES / 'validation.json').write_text(json.dumps(out, ensure_ascii=False, indent=1), encoding='utf-8')
    print(json.dumps(out, ensure_ascii=False, indent=1))
    if problems: raise SystemExit(1)

if __name__ == '__main__':
    main()
