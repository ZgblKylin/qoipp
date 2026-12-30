import csv, subprocess, sys
from pathlib import Path
ROOT = Path('.')
B22 = ROOT / 'bin/qoi-next-research/build-verify22'
WB = ROOT / 'bin/qoi-next-research/build-wide22'
RES = ROOT / 'research/qoi-next/wide22/results'

def make_manifest(src, dst, n=2):
    rows = list(csv.DictReader(src.open(encoding='utf-8', newline=''), delimiter='\t'))
    fields = list(rows[0].keys())
    with dst.open('w', encoding='utf-8', newline='') as f:
        w = csv.DictWriter(f, fieldnames=fields, delimiter='\t', lineterminator='\n')
        w.writeheader()
        for r in rows[:n]:
            w.writerow(r)
    return [r['id'] for r in rows[:n]]

problems = []
for layout, plugins, src in [
    ('rgb24', [('qpu21', 'qpu21.so'), ('qoi_c', 'qoi_c.so')], 'research/qoi-next/wide16/manifests/rgb24.tsv'),
    ('i420', [('ref21yuv', 'ref21yuv.so'), ('qoy_e2e', 'qoy_e2e.so')], 'research/qoi-next/wide16/manifests/i420.tsv'),
    ('nv12a', [('ref21yuv', 'ref21yuv.so'), ('qoy_e2e', 'qoy_e2e.so')], 'research/qoi-next/wide16/manifests/nv12a.tsv'),
]:
    mf = B22 / f'sample_{layout}.tsv'
    ids = make_manifest(ROOT / src, mf, 2)
    out = B22 / f'sample_{layout}_out.tsv'
    cmd = [str(WB / 'wide_runner'), '--manifest', str(mf), '--out', str(out)]
    for label, so in plugins:
        cmd += ['--plugin', f'{WB}/plugins/{so}:{label}']
    p = subprocess.run(cmd, capture_output=True, text=True)
    print('RUN', layout, 'rc', p.returncode, p.stdout.strip()[:200], p.stderr.strip()[:200])
    if p.returncode != 0:
        problems.append((layout, 'rc', p.returncode)); continue
    got = {(r['layout'], r['id'], r['plugin_label']): r for r in csv.DictReader(out.open(encoding='utf-8', newline=''), delimiter='\t')}
    orig = {(r['layout'], r['id'], r['plugin_label']): r for r in csv.DictReader((RES / 'raw' / f'verify_{layout}.tsv').open(encoding='utf-8', newline=''), delimiter='\t')}
    for k, g in got.items():
        o = orig.get(k)
        if o is None:
            problems.append((layout, 'missing_orig', k)); continue
        for f in ['stream_bytes', 'encode_rc', 'decode_rc', 'decoded_bytes', 'codec_roundtrip_ok', 'roundtrip_ok', 'conversion_ok']:
            if g.get(f) != o.get(f):
                problems.append((layout, k, f, g.get(f), o.get(f)))
    print('  rows', len(got), 'ids', sorted({k[1] for k in got})) 

for layout in ['i422', 'yuva422p']:
    src = ROOT / 'bin/qoi-next-research/build-c99ref21-yuv/derived/manifests' / f'{layout}.tsv'
    mf = B22 / f'sample_derived_{layout}.tsv'
    ids = make_manifest(src, mf, 2)
    out = B22 / f'sample_derived_{layout}_out.tsv'
    cmd = [str(WB / 'derived_runner'), '--manifest', str(mf), '--layout', layout, '--out', str(out)]
    p = subprocess.run(cmd, capture_output=True, text=True)
    print('RUN derived', layout, 'rc', p.returncode, p.stdout.strip()[:200], p.stderr.strip()[:200])
    if p.returncode != 0:
        problems.append((layout, 'rc', p.returncode)); continue
    got = {r['id']: r for r in csv.DictReader(out.open(encoding='utf-8', newline=''), delimiter='\t')}
    orig = {r['id']: r for r in csv.DictReader((RES / 'raw' / f'verify_derived_{layout}.tsv').open(encoding='utf-8', newline=''), delimiter='\t')}
    for k, g in got.items():
        o = orig.get(k)
        if o is None:
            problems.append((layout, 'missing_orig', k)); continue
        for f in ['stream_bytes', 'magic', 'flags', 'encode_rc', 'decode_rc', 'decoded_bytes', 'roundtrip_ok', 'header_ok']:
            if g.get(f) != o.get(f):
                problems.append((layout, k, f, g.get(f), o.get(f)))
    print('  rows', len(got), 'ids', sorted(got))
print('SAMPLE problems:', problems if problems else 'NONE')
sys.exit(1 if problems else 0)
