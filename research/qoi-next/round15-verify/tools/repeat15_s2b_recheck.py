#!/usr/bin/env python3
"""verify15 independent reimplementation of repeat15 S2b row-stacked constant-region accounting."""
import csv, hashlib, json, sys
from collections import defaultdict
from fractions import Fraction
from pathlib import Path
ROOT = Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
REP = ROOT/'research/qoi-next/repeat15'
BUILD = ROOT/'bin/qoi-next-research/build-repeat15'
OUT = ROOT/'research/qoi-next/round15-verify/results'
sys.path.insert(0, str(ROOT/'research/qoi-next/round14-alpha/scripts'))
import alpha_ledger as A
def gbits(n): return 2 * (n.bit_length()-1) + 1
def value_mode(data, pw, y0, x0, v):
    if v == 0: return 0, 0
    x = x0 * 16
    if x > 0: prev = data[y0*pw + x - 1]
    elif y0 > 0: prev = data[(y0-1)*pw + pw - 1]
    else: prev = 0
    if v == prev: return 1, 0
    if y0 > 0 and data[(y0-1)*pw + x] == v: return 2, 0
    return 3, 8
items = list(csv.DictReader((ROOT/'bin/qoi-next-research/build-alpha14/items.tsv').open(), delimiter='\t'))
summary = {r['id']: r for r in csv.DictReader((REP/'results'/'scheme_summary.csv').open())}
res = []; problems = []
for it in items:
    iid = it['id']; w = int(it['width']); h = int(it['height'])
    raw = (ROOT/it['yuva_raw']).read_bytes()
    stream = (BUILD/'streams'/(iid + '.yuva.qnc')).read_bytes()
    L = A.analyze_stream_detailed(stream, raw)
    cw, ch = (w+1)//2, (h+1)//2
    offs = {'Y':0, 'U':w*h, 'V':w*h+cw*ch, 'A':w*h+2*cw*ch}
    pws = {'Y':w, 'U':cw, 'V':cw, 'A':w}
    phs = {'Y':h, 'U':ch, 'V':ch, 'A':h}
    total_saved = Fraction(0); per_plane = {}
    for name in 'YUVA':
        pw = pws[name]; ph = phs[name]; data = raw[offs[name]:offs[name]+pw*ph]
        bpr = pw // 16
        blocks = {(b['y'], b['bi']): b for b in L['blocks'] if b['plane'] == name}
        coded_rows = sorted(r['y'] for r in L['rows'] if r['plane'] == name and r['kind'] == 'coded')
        rowset = set(coded_rows)
        # horizontal constant runs per coded row
        hruns = {}
        for y in coded_rows:
            rs = []; bi = 0
            while bi < bpr:
                seg = data[y*pw+bi*16:y*pw+bi*16+16]
                if len(seg) == 16 and seg == bytes([seg[0]])*16:
                    v = seg[0]; b0 = bi; bits = Fraction(0)
                    while bi < bpr and data[y*pw+bi*16:y*pw+bi*16+16] == bytes([v])*16:
                        bits += Fraction(blocks[(y,bi)]['bits']); bi += 1
                    rs.append((b0, bi-b0, v, bits))
                else:
                    bi += 1
            hruns[y] = rs
        used = set(); saved = Fraction(0); groups = 0; usedgroups = 0
        for y in coded_rows:
            for (x0, ww, v, bits0) in hruns[y]:
                if (y, x0, ww, v) in used: continue
                used.add((y, x0, ww, v))
                yy = y; tot = bits0; n = 1
                while yy + 1 in rowset:
                    nxt = [q for q in hruns[yy+1] if q[0] == x0 and q[1] == ww and q[2] == v]
                    if not nxt: break
                    yy += 1; n += 1; tot += nxt[0][3]
                    used.add((yy, x0, ww, v))
                mode, extra = value_mode(data, pw, y, x0, v)
                tok = 5 + 2 + extra + gbits(ww) + gbits(n)
                groups += 1
                if tot > tok:
                    saved += tot - tok; usedgroups += 1
        per_plane[name] = float(saved)
        total_saved += saved
    rec = summary[iid]
    rec_bits = float(rec['s2b_saved_bits'])
    ok = abs(rec_bits - float(total_saved)) < 1e-6
    if not ok: problems.append([iid, 's2b mismatch', float(total_saved), rec_bits])
    res.append({'id': iid, 's2b_bits_recomputed': float(total_saved), 's2b_bytes_recomputed': float(total_saved/8), 'recorded_bits': rec_bits, 'ok': ok, 'per_plane_bits': per_plane})
out = {'items': len(res), 'problems': problems, 'results': res}
(OUT/'repeat15_s2b_recheck.json').write_text(json.dumps(out, indent=2))
print('items', len(res), 'problems', len(problems))
for p in problems[:20]: print('PROBLEM', p)
bear = [r for r in res if r['id']=='r13n00'][0]
print('bear s2b bits', bear['s2b_bits_recomputed'], 'bytes', bear['s2b_bytes_recomputed'], 'recorded', bear['recorded_bits'])
print('bear per-plane', {k: v/8 for k,v in bear['per_plane_bits'].items()})
