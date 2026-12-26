#!/usr/bin/env python3
"""Emit the 45-item QNC2 actual streams into the ignored build directory."""
import csv, hashlib, os, subprocess, sys
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..'))
TSV = os.path.join(ROOT, 'bin/qoi-next-research/build-alpha9/review9.tsv')
TOOL = os.path.join(ROOT, 'bin/qoi-next-research/build-container10/qnc2_tool')
OUTROOT = os.path.join(ROOT, 'bin/qoi-next-research/build-container10/streams')
def main():
    rows = list(csv.DictReader(open(TSV, newline='', encoding='utf-8'), delimiter='\t'))
    manifest = []
    for r in rows:
        raw = os.path.join(ROOT, r['yuva420p'])
        w, h = r['width'], r['height']
        for mode, tag in (('rowrun', 'qnc2-rowrun'), ('base', 'qnc2-base')):
            d = os.path.join(OUTROOT, r['set']); os.makedirs(d, exist_ok=True)
            sp = os.path.join(d, r['id'] + '.' + tag)
            subprocess.run([TOOL, 'encode', '--mode', mode, '--w', w, '--h', h, '--raw', raw, '--stream', sp], check=True)
            data = open(sp, 'rb').read()
            manifest.append((r['id'], r['set'], mode, w, h, len(data), hashlib.sha256(data).hexdigest(), os.path.relpath(sp, ROOT)))
    mp = os.path.join(ROOT, 'bin/qoi-next-research/build-container10/streams.tsv')
    with open(mp, 'w', newline='', encoding='utf-8') as f:
        wtr = csv.writer(f, delimiter='\t', lineterminator='\n'); wtr.writerow(['id','set','mode','width','height','bytes','sha256','stream'])
        wtr.writerows(manifest)
    print('emitted', len(manifest), 'streams; manifest', os.path.relpath(mp, ROOT))
if __name__ == '__main__': main()
