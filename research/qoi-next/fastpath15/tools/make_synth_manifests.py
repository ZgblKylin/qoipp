#!/usr/bin/env python3
"""Deterministic synthetic boundary corpus for fpyuv/fpyuv_c4 (I420/YUVA) fast paths."""
from pathlib import Path
import random, struct
ROOT = Path(__file__).resolve().parents[4]
B = ROOT / 'bin/qoi-next-research/build-fastpath15/synth'
B.mkdir(parents=True, exist_ok=True)
def zz(d):
    d &= 255
    return d * 2 if d < 128 else 511 - d * 2
def make_rows(W, H, kind, rng):
    rows = []
    base = [rng.randrange(256) for _ in range(W)]
    for y in range(H):
        if kind == 'zero-long':
            r = [0] * W; r[0] = (y + 1) & 255
        elif kind == 'rand':
            r = [rng.randrange(256) for _ in range(W)]
        elif kind == 'const-change':
            r = [((y * 37 + 11) & 255)] * W
        elif kind == 'up-tail':
            r = list(base)
            r[0] = (base[0] + y + 1) & 255
            if y % 2 == 1: r[-1] = 0
        elif kind == 'up-copy-change':
            r = list(base)
            r[0] = (base[0] + 1) & 255
        else:
            r = [rng.randrange(256) for _ in range(W)]
        rows.append(bytes(x & 255 for x in r))
    return b''.join(rows)
items = []
rng = random.Random(20261229)
kinds = ['zero-long', 'rand', 'const-change', 'up-tail', 'up-copy-change', 'zero-long', 'rand']
sizes = [(17, 3), (17, 5), (18, 4), (31, 4), (33, 4), (16, 3), (32, 3), (48, 5), (64, 4), (2056, 2), (2064, 2), (4112, 3), (4128, 3), (4129, 3), (8192, 2)]
for layout in ['i420', 'yuva']:
    rows_out = []
    for si, (W, H) in enumerate(sizes):
        for ki, kind in enumerate(kinds):
            name = '%s_%dx%d_%s' % (layout, W, H, kind)
            Y = make_rows(W, H, kind, rng)
            if layout == 'i420':
                cw, ch = (W + 1) // 2, (H + 1) // 2
                U = make_rows(cw, ch, kinds[(ki + 2) % len(kinds)], rng)
                V = make_rows(cw, ch, kinds[(ki + 4) % len(kinds)], rng)
                raw = Y + U + V
            else:
                cw, ch = (W + 1) // 2, (H + 1) // 2
                U = make_rows(cw, ch, kinds[(ki + 2) % len(kinds)], rng)
                V = make_rows(cw, ch, kinds[(ki + 4) % len(kinds)], rng)
                A = make_rows(W, H, kinds[(ki + 1) % len(kinds)], rng)
                raw = Y + U + V + A
            (B / (name + '.raw')).write_bytes(raw)
            rows_out.append((name, layout, W, H, len(raw)))
    with (B / (layout + '.tsv')).open('w') as f:
        f.write('id\tlayout\tstratum\tcategory\twidth\theight\traw_path\traw_bytes\traw_sha256\n')
        for (n, l, W, H, nb) in rows_out:
            f.write('%s\t%s\tsynth\tboundary\t%d\t%d\t%s\t%d\t0\n' % (n, l, W, H, 'bin/qoi-next-research/build-fastpath15/synth/' + n + '.raw', nb))
    print(layout, len(rows_out), sum(r[4] for r in rows_out))
