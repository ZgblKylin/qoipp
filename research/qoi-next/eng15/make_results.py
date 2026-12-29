#!/usr/bin/env python3
"""Generate eng15 provenance/patch/line-count artifacts (no timing)."""
import difflib, hashlib, json, subprocess as sp
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
R = ROOT/'research/qoi-next'
D = R/'eng15'
B = ROOT/'bin/qoi-next-research/build-eng15'

def sha(p): return hashlib.sha256(Path(p).read_bytes()).hexdigest()

def main():
    eng = R/'eng15/qoi_next.h'
    ref = R/'c99ref14/qoi_next.h'
    ref15 = R/'c99ref15/qoi_next.h'
    comb = ROOT/'bin/qoi-next-research/review-rate14/combined/qoi_next.h'
    prov = {'eng15': {'path': 'research/qoi-next/eng15/qoi_next.h', 'sha256': sha(eng), 'bytes': eng.stat().st_size,
                      'physical_lines': len(eng.read_text().splitlines())},
            'sources': {'ref14': sha(ref), 'ref15': sha(ref15), 'combined': sha(comb),
                        'pruned_header_sha256': sha(B/'variants/pruned/qoi_next.h'),
                        'packed_header_sha256': sha(B/'variants/packed/qoi_next.h'),
                        'bitio_header_sha256': sha(B/'variants/bitio/qoi_next.h'),
                        'exact_header_sha256': sha(B/'variants/exact/qoi_next.h'),
                        'color_header_sha256': sha(B/'variants/color/qoi_next.h')},
            'plugins': {p.name: sha(p) for p in sorted((B/'plugins').glob('*.so'))},
            'driver_sha256': sha(B/'driver')}
    (D/'results'/'PROVENANCE.json').write_text(json.dumps(prov, indent=2) + '\n')
    for src, name in [(ref, 'eng15_vs_c99ref14.patch'), (comb, 'eng15_vs_combined.patch')]:
        a = src.read_text().splitlines(True)
        b = eng.read_text().splitlines(True)
        rel = 'research/qoi-next/eng15/qoi_next.h'
        diff = ''.join(difflib.unified_diff(a, b, 'a/' + str(src.relative_to(ROOT)).replace(chr(92), '/'), 'b/' + rel))
        (D/'results'/name).write_text(diff)
    out = sp.run(['python3', '-B', str(R/'c99ref14/count_lines.py'), str(eng)], cwd=ROOT, stdout=sp.PIPE, text=True)
    (D/'results'/'line_count_eng15.txt').write_text(out.stdout)
    print(out.stdout)
    print('PROVENANCE', prov['eng15'])

if __name__ == '__main__':
    main()
