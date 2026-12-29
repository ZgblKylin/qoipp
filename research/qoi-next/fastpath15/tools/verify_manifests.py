#!/usr/bin/env python3
"""Verify perf14 manifest raw_bytes and SHA-256 for fastpath15 inputs; writes JSON summary."""
import csv, hashlib, json, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[4]
MAN = ROOT / 'research/qoi-next/perf14/manifests'
SETS = {
    'rgb_full59': 'rgb', 'rgba_full148': 'rgba', 'i420_full320': 'i420', 'yuva_full119': 'yuva',
    'rgb_strat': 'rgb', 'rgba_strat': 'rgba', 'i420_strat': 'i420', 'yuva_strat': 'yuva',
}
OUT = Path(__file__).resolve().parents[1] / 'results'
OUT.mkdir(parents=True, exist_ok=True)
summary = {}
allok = True
for name, layout in SETS.items():
    rows = list(csv.DictReader((MAN / (name + '.tsv')).open(), delimiter='\t'))
    raw = 0; ok = 0; bad = []
    for r in rows:
        p = ROOT / r['raw_path']
        b = p.read_bytes()
        h = hashlib.sha256(b).hexdigest()
        good = (len(b) == int(r['raw_bytes']) and h == r['raw_sha256'])
        ok += good
        raw += len(b)
        if not good: bad.append(r['id'])
    allok = allok and not bad and len(rows) > 0
    summary[name] = {'layout': layout, 'items': len(rows), 'raw_bytes': raw, 'sha_ok': ok, 'bad': bad}
    print(name, len(rows), raw, ok, bad[:3])
json.dump({'all_ok': allok, 'sets': summary}, (OUT / 'manifest_verify.json').open('w'), indent=2)
print('ALL_OK' if allok else 'FAILED')
sys.exit(0 if allok else 1)
