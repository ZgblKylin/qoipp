#!/usr/bin/env python3
"""Record SHA-256 of frozen preregistration artifacts (must precede first timed run)."""
import datetime, hashlib, json, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
G = ROOT / 'research/qoi-next/gate15'
def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()
def main():
    files = ['PREREGISTRATION.md', 'PREREGISTRATION.json', 'manifests/suites.json', 'results/current_gap.json', 'results/prereg_stats.json']
    files += sorted(str(p.relative_to(G)).replace('\\', '/') for p in (G / 'manifests').glob('*.tsv'))
    out = {'schema': 'qoi-next-gate15-frozen-manifest-v1', 'recorded_at': datetime.datetime.now().astimezone().isoformat(timespec='seconds'), 'note': 'Recorded before any gate15 timed run. run_gate.py refuses to start unless preregistration hashes match.',
           'preregistration_md_sha256': sha(G / 'PREREGISTRATION.md'), 'preregistration_json_sha256': sha(G / 'PREREGISTRATION.json'),
           'files': {f: sha(G / f) for f in files}}
    (G / 'results/frozen_manifest.json').write_text(json.dumps(out, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    print('recorded', len(files) + 2, 'hashes at', out['recorded_at'])
    print('PREREGISTRATION.md', out['preregistration_md_sha256'])
    print('PREREGISTRATION.json', out['preregistration_json_sha256'])
    return 0
if __name__ == '__main__':
    sys.exit(main())
