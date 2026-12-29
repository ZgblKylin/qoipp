#!/usr/bin/env python3
"""Audit raw size/SHA-256 for every gate15 manifest (before timing; no timing)."""
import csv, hashlib, json, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
G = ROOT / 'research/qoi-next/gate15'

def sha_file(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()

def main():
    suites = json.load(open(G / 'manifests/suites.json', encoding='utf-8'))
    seen = {}; rows = []
    for name in suites['suite_order']:
        cfg = suites['suites'][name]
        with open(ROOT / cfg['manifest'], encoding='utf-8', newline='') as f:
            for r in csv.DictReader(f, delimiter='\t'):
                p = ROOT / r['raw_path']
                key = r['raw_path']
                if key not in seen:
                    if not p.exists(): seen[key] = ('MISSING', None); continue
                    size = p.stat().st_size
                    if size != int(r['raw_bytes']): seen[key] = ('SIZE_MISMATCH', size); continue
                    seen[key] = ('OK', sha_file(p) == r['raw_sha256'])
                status, ok = seen[key]
                rows.append({'suite': name, 'id': r['id'], 'raw_path': r['raw_path'], 'status': status, 'sha_ok': ok})
    bad = [r for r in rows if r['status'] != 'OK' or r['sha_ok'] is not True]
    out = {'schema': 'qoi-next-gate15-raw-audit-v1', 'unique_raw_files': len(seen), 'rows': len(rows), 'failures': bad, 'pass': not bad}
    (G / 'results/raw_audit.json').write_text(json.dumps(out, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    print('unique raw files', len(seen), 'rows', len(rows), 'failures', len(bad))
    if bad:
        for b in bad[:10]: print('BAD', b)
        return 1
    return 0

if __name__ == '__main__':
    sys.exit(main())
