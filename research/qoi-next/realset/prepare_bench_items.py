#!/usr/bin/env python3
"""Emit the bench harness TSV from the ignored round-6 manifest (anonymous IDs + raw paths only)."""
import argparse, csv, json
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
R6 = ROOT / 'bin/qoi-next-research/data/round6'

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--manifest', default=str(R6 / 'manifest.json'))
    ap.add_argument('--out', default=str(ROOT / 'bin/qoi-next-research/build-realset/items.tsv'))
    a = ap.parse_args()
    m = json.loads(Path(a.manifest).read_text(encoding='utf-8'))
    out = Path(a.out); out.parent.mkdir(parents=True, exist_ok=True)
    lines = ['id\tcategory\tgroup\twidth\theight\thas_alpha\talpha_varying\trgb24\ti420\tnv12']
    for it in m['items']:
        lay = it['layouts']
        rel = lambda k: str((R6 / lay[k]['path']).relative_to(ROOT)).replace('\\', '/') if k in lay else ''
        lines.append('\t'.join([it['id'], it['category'], it['group'], str(it['width']), str(it['height']),
                                '1' if it['has_alpha'] else '0', '1' if it['alpha_varying'] else '0',
                                rel('rgb24'), rel('i420'), rel('nv12')]))
    out.write_text('\n'.join(lines) + '\n', encoding='utf-8')
    print('wrote', out, 'rows', len(lines) - 1)

if __name__ == '__main__':
    main()
