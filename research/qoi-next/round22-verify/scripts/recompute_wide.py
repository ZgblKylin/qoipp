import csv, json, hashlib
from pathlib import Path

ROOT = Path('.')
RES = ROOT / 'research/qoi-next/wide22/results'
RAW = RES / 'raw'
SUMMARY = json.loads((RES / 'wide_summary.json').read_text(encoding='utf-8'))
LAYOUTS = ['rgb24', 'rgba32', 'i420', 'yuva420p', 'nv12', 'nv12a']
CAND = {'rgb24': 'qpu21', 'rgba32': 'qpu21', 'i420': 'ref21yuv', 'yuva420p': 'ref21yuv', 'nv12': 'ref21yuv', 'nv12a': 'ref21yuv'}
UP = {'rgb24': 'qoi_c', 'rgba32': 'qoi_c', 'i420': 'qoy_e2e', 'yuva420p': 'qoy_e2e', 'nv12': 'qoy_e2e', 'nv12a': 'qoy_e2e'}
EXPECTED = {'rgb24': 292, 'rgba32': 157, 'i420': 400, 'yuva420p': 157, 'nv12': 118, 'nv12a': 15}
problems = []

def chk(name, cond, detail=''):
    if not cond:
        problems.append((name, detail))
    print(('PASS ' if cond else 'FAIL ') + name + ('' if cond else ' :: ' + str(detail)))

def sha_sizes(sizes):
    s = ','.join(f'{i}:{sizes[i]}' for i in sorted(sizes))
    return hashlib.sha256(s.encode()).hexdigest()

total_c = total_u = 0
total_w = total_l = 0
total_rows = 0
all_losses = []
for layout in LAYOUTS:
    rows = list(csv.DictReader((RAW / f'verify_{layout}.tsv').open(encoding='utf-8', newline=''), delimiter='\t'))
    cand = {r['id']: r for r in rows if r['plugin_label'] == CAND[layout]}
    up = {r['id']: r for r in rows if r['plugin_label'] == UP[layout]}
    chk(f'{layout} rows=2x{EXPECTED[layout]}', len(rows) == 2 * EXPECTED[layout], len(rows))
    chk(f'{layout} ids', set(cand) == set(up) and len(cand) == EXPECTED[layout] and len(up) == EXPECTED[layout], (len(cand), len(up)))
    bad = [r['id'] for r in rows if r['roundtrip_ok'] != '1' or r['codec_roundtrip_ok'] != '1' or r['conversion_ok'] != '1' or r['encode_rc'] != '0' or r['decode_rc'] != '0' or r['decoded_bytes'] != r['raw_bytes']]
    chk(f'{layout} all codec roundtrip/conversion ok', not bad, bad[:5])
    cs = {i: int(cand[i]['stream_bytes']) for i in cand}
    us = {i: int(up[i]['stream_bytes']) for i in up}
    tc, tu = sum(cs.values()), sum(us.values())
    wins = sum(1 for i in cs if cs[i] < us[i]); ties = sum(1 for i in cs if cs[i] == us[i]); losses = sum(1 for i in cs if cs[i] > us[i])
    rep = SUMMARY['layouts'][layout]
    chk(f'{layout} candidate total', tc == rep['candidate_stream_bytes_total'], (tc, rep['candidate_stream_bytes_total']))
    chk(f'{layout} upstream total', tu == rep['upstream_stream_bytes_total'], (tu, rep['upstream_stream_bytes_total']))
    chk(f'{layout} wins/ties/losses', (wins, ties, losses) == (rep['wins'], rep['ties'], rep['losses']), (wins, ties, losses))
    chk(f'{layout} raw total', sum(int(cand[i]['raw_bytes']) for i in cand) == rep['raw_bytes_total'])
    chk(f'{layout} candidate size hash', sha_sizes(cs) == rep['sha256_of_sizes']['candidate'])
    chk(f'{layout} upstream size hash', sha_sizes(us) == rep['sha256_of_sizes']['upstream'])
    loss_ids = sorted(i for i in cs if cs[i] > us[i])
    rep_loss_ids = sorted(x['id'] for x in rep['loss_items'])
    chk(f'{layout} loss list matches summary', loss_ids == rep_loss_ids, (loss_ids, rep_loss_ids))
    for i in loss_ids:
        all_losses.append((layout, i, cs[i], us[i], cs[i] - us[i]))
    total_c += tc; total_u += tu; total_w += wins; total_l += losses; total_rows += len(cand)

chk('wide16 total items 1139', total_rows == 1139, total_rows)
chk('wide16 candidate total 2016990320', total_c == 2016990320, total_c)
chk('wide16 upstream total 2350355613', total_u == 2350355613, total_u)
chk('wide16 wins/losses 1111/28', (total_w, total_l) == (1111, 28), (total_w, total_l))
pct = (total_c - total_u) / total_u * 100
print(f'RECOMPUTED wide: cand={total_c} up={total_u} delta={total_c-total_u} pct={pct:.6f}% wins={total_w} losses={total_l}')
chk('wide16 -14.184%', abs(pct - (-14.183611)) < 1e-5, pct)
chk('28 loss items', len(all_losses) == 28, len(all_losses))
print('LOSS ITEMS:')
for x in sorted(all_losses, key=lambda t: (-t[4], t[0], t[1])):
    print('  ', x)

# groups
def group(name, layouts):
    rows = []
    for layout in layouts:
        rows += list(csv.DictReader((RAW / f'verify_{layout}.tsv').open(encoding='utf-8', newline=''), delimiter='\t'))
    cand = {}
    up = {}
    for r in rows:
        key = (r['layout'], r['id'])
        if r['plugin_label'] == CAND[r['layout']]: cand[key] = int(r['stream_bytes'])
        if r['plugin_label'] == UP[r['layout']]: up[key] = int(r['stream_bytes'])
    g = SUMMARY['groups'][name]
    chk(f'group {name} items', len(cand) == g['items'] == g.get('items'), len(cand))
    chk(f'group {name} cand', sum(cand.values()) == g['candidate_stream_bytes'], (sum(cand.values()), g['candidate_stream_bytes']))
    chk(f'group {name} up', sum(up.values()) == g['upstream_stream_bytes'])
    wins = sum(1 for i in cand if cand[i] < up[i]); losses = sum(1 for i in cand if cand[i] > up[i])
    chk(f'group {name} wins/losses', (wins, losses) == (g['wins'], g['losses']), (wins, losses))
group('native_qp_449', ['rgb24', 'rgba32'])
group('native_qnc4_557', ['i420', 'yuva420p'])
group('native_total_1006', ['rgb24', 'rgba32', 'i420', 'yuva420p'])
group('conversion_133', ['nv12', 'nv12a'])
group('wide16_total_1139', LAYOUTS)

# derived
dstream = draw = 0
for layout in ['i422', 'yuva422p']:
    rows = list(csv.DictReader((RAW / f'verify_derived_{layout}.tsv').open(encoding='utf-8', newline=''), delimiter='\t'))
    bad = [r['id'] for r in rows if r['roundtrip_ok'] != '1' or r['header_ok'] != '1' or r['encode_rc'] != '0' or r['decode_rc'] != '0' or r['magic'] != 'QNC4' or r['decoded_bytes'] != r['raw_bytes']]
    flags = '0x41' if layout == 'i422' else '0x55'
    badflags = [r['id'] for r in rows if r['flags'].lower() != flags]
    chk(f'derived {layout} 449 rows', len(rows) == 449, len(rows))
    chk(f'derived {layout} all ok/magic QNC4/flags {flags}', not bad and not badflags, (bad[:3], badflags[:3]))
    st = sum(int(r['stream_bytes']) for r in rows); rw = sum(int(r['raw_bytes']) for r in rows)
    dstream += st; draw += rw
    rep = SUMMARY['derived'][layout]
    chk(f'derived {layout} stream total', st == rep['candidate_stream_bytes_total'], (st, rep['candidate_stream_bytes_total']))
    chk(f'derived {layout} raw total', rw == rep['raw_bytes_total'], (rw, rep['raw_bytes_total']))
    print(f'derived {layout}: items={len(rows)} stream={st} raw={rw} bpp={st*8/ (rw/ (3 if layout=="i422" else 4)):.4f}')
chk('derived 898 total stream 1258944777', dstream == 1258944777, dstream)
chk('derived raw 6135384563', draw == 6135384563, draw)
chk('derived total items 898', SUMMARY['derived_total']['items'] == 898)

# round21 comparison for derived
r21 = json.loads((ROOT / 'research/qoi-next/c99ref21_yuv/results/bytes_422.json').read_text())
print('round21 bytes_422 keys:', list(r21.keys()))
print('round21 i422 total:', r21.get('i422', {}).get('stream_bytes'), 'yuva422p:', r21.get('yuva422p', {}).get('stream_bytes'))

# monotonic
mono = list(csv.DictReader((RES / 'monotonic444.csv').open(encoding='utf-8')))
print('monotonic rows', len(mono))
sums = {}
for f in ['i420', 'i422', 'i444', 'yuva420p', 'yuva422p', 'yuva444p']:
    sums[f] = sum(int(r[f]) for r in mono)
print('monotonic sums:', sums)
rep_sums = SUMMARY['monotonic444']['round21_comparison']['sums'] if 'sums' in SUMMARY['monotonic444'].get('round21_comparison', {}) else {}
print('summary round21_comparison:', json.dumps(SUMMARY['monotonic444'].get('round21_comparison', {}), ensure_ascii=False)[:900])
chk('monotonic 449 rows', len(mono) == 449)
chk('i444 958362300', sums['i444'] == 958362300, sums['i444'])
chk('yuva444p 965086381', sums['yuva444p'] == 965086381)
chk('aggregate strict', sums['i420'] < sums['i422'] < sums['i444'] and sums['yuva420p'] < sums['yuva422p'] < sums['yuva444p'])
c1 = sum(1 for r in mono if int(r['i420']) < int(r['i422']))
c2 = sum(1 for r in mono if int(r['i422']) < int(r['i444']))
c3 = sum(1 for r in mono if int(r['i420']) < int(r['i422']) < int(r['i444']))
c4 = sum(1 for r in mono if int(r['yuva420p']) < int(r['yuva422p']))
c5 = sum(1 for r in mono if int(r['yuva422p']) < int(r['yuva444p']))
c6 = sum(1 for r in mono if int(r['yuva420p']) < int(r['yuva422p']) < int(r['yuva444p']))
print('monotonic counts:', c1, c2, c3, c4, c5, c6)
chk('monotonic counts match 436/333/323/442/326/321', (c1, c2, c3, c4, c5, c6) == (436, 333, 323, 442, 326, 321), (c1, c2, c3, c4, c5, c6))
# compare round21 per-item
r21mono = list(csv.DictReader((ROOT / 'research/qoi-next/c99ref21_yuv/results/monotonic.csv').open(encoding='utf-8')))
m21 = {r['id']: r for r in r21mono}
diffs = 0
for r in mono:
    o = m21.get(r['id'])
    if o is None:
        diffs += 1; continue
    for f in ['i420', 'i422', 'i444', 'yuva420p', 'yuva422p', 'yuva444p']:
        if r[f] != o[f]:
            diffs += 1
chk('monotonic 6 fields x 449 identical to round21', diffs == 0, diffs)
print('problems:', len(problems))
for p in problems: print('PROBLEM', p)
print('RESULT', 'PASS' if not problems else 'FAIL')
