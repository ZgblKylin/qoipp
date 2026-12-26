#!/usr/bin/env python3
"""Round-7 holdout: W8/GW8 bit-exact estimator (port of review-rate6/probe.ps1 RateCheck).

Reads ignored round7 streams.tsv + upstream_baseline.csv, writes anonymous results:
  results/est_w8_gw8.csv       per-stream upstream / W8 / GW8 bytes + bpp + win flag
  results/est_summary.json     summary by scope/category/layout/group
  results/parity_estimator_round6.json  196/196 parity against review-rate6/sizes.csv
No raw or source names are written here."""
import csv, json, time
from datetime import datetime, timezone
from pathlib import Path
import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
R6 = ROOT / 'bin/qoi-next-research/data/round6'
R7 = ROOT / 'bin/qoi-next-research/data/round7'
RES = HERE / 'results'

# W: 0 if all-zero, else smallest bit width among {2,3,4,5,6,7,8}
LUT = np.zeros(256, dtype=np.int64)
for m in range(256):
    if m == 0: w = 0
    elif m < 4: w = 2
    elif m < 8: w = 3
    elif m < 16: w = 4
    elif m < 32: w = 5
    elif m < 64: w = 6
    elif m < 128: w = 7
    else: w = 8
    LUT[m] = w

def plane_w8_bits(vals: np.ndarray) -> int:
    h, w = vals.shape
    v = vals.astype(np.int32)
    prev = np.empty_like(v)
    prev[:, 0] = 0
    if w > 1: prev[:, 1:] = v[:, :-1]
    delta = ((v - prev + 128) & 255) - 128
    u = np.where(delta >= 0, delta * 2, -delta * 2 - 1).astype(np.int64)
    del delta, prev, v
    bits = 0
    nfull = w // 16
    if nfull:
        uf = u[:, :nfull * 16].reshape(h, nfull * 2, 8)
        mx = uf.max(axis=2)
        bits += int((3 + 8 * LUT[mx]).sum())
        del uf, mx
    rem = w - nfull * 16
    if rem:
        base = nfull * 16
        if rem >= 8:
            mx = u[:, base:base + 8].max(axis=1)
            bits += int((3 + 8 * LUT[mx]).sum())
            bits += h * 8 * (rem - 8)
        else:
            bits += h * 8 * rem
    return bits

def estimate_stream(path: Path, w: int, h: int, layout: str):
    raw = np.fromfile(path, dtype=np.uint8)
    if layout == 'rgb24':
        assert raw.size == w * h * 3, (path, raw.size, w, h)
        arr = raw.reshape(h, w, 3)
        c0 = arr[..., 0].astype(np.int32); c1 = arr[..., 1].astype(np.int32); c2 = arr[..., 2].astype(np.int32)
        w8 = plane_w8_bits(c0) + plane_w8_bits(c1) + plane_w8_bits(c2)
        gw8 = plane_w8_bits(c0 - c1) + plane_w8_bits(c1) + plane_w8_bits(c2 - c1)
    else:
        p = w * h; cw = (w + 1) // 2; ch = (h + 1) // 2; cn = cw * ch
        assert raw.size == p + 2 * cn, (path, raw.size, w, h, layout)
        y = raw[:p].reshape(h, w)
        if layout == 'i420':
            u = raw[p:p + cn].reshape(ch, cw); v = raw[p + cn:p + 2 * cn].reshape(ch, cw)
        else:  # nv12: interleaved uv, U at even / V at odd offsets (probe.ps1 Plane step=2)
            uv = raw[p:p + 2 * cn].reshape(ch, cw, 2)
            u = uv[..., 0]; v = uv[..., 1]
        w8 = plane_w8_bits(y) + plane_w8_bits(u) + plane_w8_bits(v)
        gw8 = w8  # YUV has no green transform
    return {'W8_bytes': 32 + (w8 + 7) // 8, 'GW8_bytes': 32 + (gw8 + 7) // 8}

def check_round6_parity():
    m6 = json.loads((R6 / 'manifest.json').read_text(encoding='utf-8'))
    rawmap = {}
    for it in m6['items']:
        for lay in ('rgb24', 'i420', 'nv12'):
            if lay in it['layouts']:
                rawmap[(it['id'], lay)] = (R6 / it['layouts'][lay]['path'], it['width'], it['height'])
    sizes = list(csv.DictReader(open(ROOT / 'bin/qoi-next-research/review-rate6/sizes.csv', encoding='utf-8-sig')))
    bad = []; n = 0; t0 = time.time()
    for row in sizes:
        item = row['item']; lay = row['layout']; n += 1
        path, w, h = rawmap[(item, lay)]
        got = estimate_stream(path, w, h, lay)
        if got['W8_bytes'] != int(row['W8']) or got['GW8_bytes'] != int(row['GW8']):
            bad.append({'item': item, 'layout': lay, 'got': got, 'ref': {'W8': int(row['W8']), 'GW8': int(row['GW8'])}})
    out = {'check': 'round6_sizes.csv_W8_GW8_parity', 'streams': n, 'matched': n - len(bad), 'mismatches': bad[:20],
           'seconds': round(time.time() - t0, 1)}
    (RES / 'parity_estimator_round6.json').write_text(json.dumps(out, ensure_ascii=False, indent=1), encoding='utf-8')
    print('[parity]', n - len(bad), '/', n, 'match W8+GW8 on round6 sizes.csv in', out['seconds'], 's', flush=True)
    if bad: raise SystemExit('round6 parity mismatch: ' + json.dumps(bad[:3]))
    return out

def agg(rows, cand):
    n = len(rows); up = sum(r['upstream_bytes'] for r in rows); cb = sum(r[cand + '_bytes'] for r in rows); px = sum(r['pixels'] for r in rows)
    if n == 0: return None
    win = sum(1 for r in rows if r[cand + '_bytes'] < r['upstream_bytes'])
    tie = sum(1 for r in rows if r[cand + '_bytes'] == r['upstream_bytes'])
    loss = n - win - tie
    return {'streams': n, 'pixels': px, 'upstream_bytes': up, 'candidate_bytes': cb,
            'upstream_bpp': round(8.0 * up / px, 6), 'candidate_bpp': round(8.0 * cb / px, 6),
            'delta_bytes': cb - up, 'delta_pct': round(100.0 * (cb - up) / up, 4),
            'strict_smaller': win, 'equal': tie, 'strict_larger': loss}

def group_summary(rows, keyf):
    groups = {}; labels = {}
    for r in rows:
        k = keyf(r); kt = tuple(sorted(k.items()))
        labels[kt] = k
        groups.setdefault(kt, []).append(r)
    out = []
    for kt in sorted(groups):
        rs = groups[kt]
        rec = dict(labels[kt])
        rec.update({'streams': len(rs), 'pixels': sum(r['pixels'] for r in rs),
                    'upstream_bytes': sum(r['upstream_bytes'] for r in rs),
                    'W8': agg(rs, 'W8'), 'GW8': agg(rs, 'GW8')})
        out.append(rec)
    return out

def main():
    RES.mkdir(parents=True, exist_ok=True)
    parity = check_round6_parity()
    base = {}
    for r in csv.DictReader(open(RES / 'upstream_baseline.csv', encoding='utf-8')):
        base[(r['id'], r['layout'])] = r
    rows = []; t0 = time.time()
    for s in csv.DictReader(open(R7 / 'streams.tsv', encoding='utf-8'), delimiter='\t'):
        key = (s['id'], s['layout']); b = base[key]
        w = int(s['width']); h = int(s['height'])
        est = estimate_stream(ROOT / s['raw_path'], w, h, s['layout'])
        up = int(b['bytes'])
        rec = {'id': s['id'], 'category': s['category'], 'group': s['group'], 'layout': s['layout'],
               'width': w, 'height': h, 'pixels': int(s['pixels']), 'upstream': b['upstream'], 'upstream_bytes': up,
               'upstream_bpp': round(8.0 * up / int(s['pixels']), 6),
               'W8_bytes': est['W8_bytes'], 'W8_bpp': round(8.0 * est['W8_bytes'] / int(s['pixels']), 6),
               'GW8_bytes': est['GW8_bytes'], 'GW8_bpp': round(8.0 * est['GW8_bytes'] / int(s['pixels']), 6),
               'W8_vs_upstream': ('smaller' if est['W8_bytes'] < up else ('equal' if est['W8_bytes'] == up else 'larger')),
               'GW8_vs_upstream': ('smaller' if est['GW8_bytes'] < up else ('equal' if est['GW8_bytes'] == up else 'larger'))}
        rows.append(rec)
        print('[est]', rec['id'], rec['layout'], rec['upstream'], rec['W8_bytes'], rec['GW8_bytes'], flush=True)
    with open(RES / 'est_w8_gw8.csv', 'w', newline='', encoding='utf-8') as f:
        cols = ['id', 'category', 'group', 'layout', 'width', 'height', 'pixels', 'upstream', 'upstream_bytes', 'upstream_bpp',
                'W8_bytes', 'W8_bpp', 'GW8_bytes', 'GW8_bpp', 'W8_vs_upstream', 'GW8_vs_upstream']
        wr = csv.DictWriter(f, fieldnames=cols); wr.writeheader(); wr.writerows(rows)
    dedup = [r for r in rows if r['layout'] != 'nv12']
    summary = {'schema': 'qoi-next-rate8-holdout-estimate-v1', 'generated_utc': datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ'),
               'model': 'review-rate6/probe.ps1 RateCheck W8/GW8 ported to numpy (bit-exact; parity on round6 196/196)',
               'parity_round6': parity,
               'all': {'streams': len(rows), 'W8': agg(rows, 'W8'), 'GW8': agg(rows, 'GW8')},
               'dedup_no_duplicate_nv12': {'streams': len(dedup), 'note': '同一 item 的 i420 已计入，不重复计 nv12（16 条游戏 NV12 被排除）',
                                             'W8': agg(dedup, 'W8'), 'GW8': agg(dedup, 'GW8')},
               'by_category_all': group_summary(rows, lambda r: {'category': r['category']}),
               'by_category_layout': group_summary(rows, lambda r: {'category': r['category'], 'layout': r['layout']}),
               'by_group': group_summary(rows, lambda r: {'category': r['category'], 'group': r['group']}),
               'by_group_layout': group_summary(rows, lambda r: {'category': r['category'], 'group': r['group'], 'layout': r['layout']}),
               'seconds': round(time.time() - t0, 1)}
    (RES / 'est_summary.json').write_text(json.dumps(summary, ensure_ascii=False, indent=1), encoding='utf-8')
    print('[done]', len(rows), 'streams in', round(time.time() - t0, 1), 's')
    for scope_name, rs in (('all', rows), ('dedup', dedup)):
        for cand in ('W8', 'GW8'):
            a = agg(rs, cand); print('[summary]', scope_name, cand, a['strict_smaller'], '/', a['streams'], 'strict smaller; bytes', a['candidate_bytes'], 'vs', a['upstream_bytes'], 'delta%', a['delta_pct'])

if __name__ == '__main__':
    main()
