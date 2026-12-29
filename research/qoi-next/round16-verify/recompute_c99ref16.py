#!/usr/bin/env python3
# Independent recomputation of c99ref16 bytes/timing numbers (verify16).
import csv, json, os, hashlib, statistics as st, sys
ROOT = '/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next'
RES = ROOT + '/research/qoi-next/c99ref16/results'
B = ROOT + '/bin/qoi-next-research/build-verify16'
REP = ROOT + '/bin/qoi-next-research/build-ref16'
MAN = ROOT + '/research/qoi-next/perf14/manifests'
MANIFESTS = ['i420_strat','i420_full320','yuva_strat','yuva_full119','bear_i420','bear_yuva','new4_i420','new4_yuva','rgb_strat','rgb_full59','rgba_strat','rgba_full148','bear_rgba','new4_rgba']
FMT = {'i420':'i420','yuva':'yuva','rgb':'rgb','rgba':'rgba'}
BASE = {'i420':'qoy_e2e','yuva':'qoy_e2e','rgb':'qoi_c','rgba':'qoi_c'}
LAYOUT_SIZE = {'rgb24': lambda w,h: 3*w*h, 'rgba32': lambda w,h: 4*w*h,
               'i420': lambda w,h: w*h + 2*((w+1)//2)*((h+1)//2),
               'yuva420p': lambda w,h: 2*w*h + 2*((w+1)//2)*((h+1)//2)}
out = {'bytes': {}, 'manifest': {}, 'summary_check': [], 'issues': []}
def issue(s): out['issues'].append(s); print('ISSUE:', s)
their_summary = {r['manifest']: r for r in json.load(open(RES + '/bytes_summary.json'))}
their_csv = {r['manifest']: r for r in csv.DictReader(open(RES + '/bytes_summary.csv'))}
total_qnc = total_base = total_items = 0
all_items = []
for m in MANIFESTS:
    fmt = None
    mrows = list(csv.DictReader(open(MAN + '/' + m + '.tsv'), delimiter='\t'))
    layouts = set(r['layout'] for r in mrows); assert len(layouts) == 1, (m, layouts)
    lay = layouts.pop(); fmt = {'rgb24':'rgb','rgba32':'rgba','i420':'i420','yuva420p':'yuva'}[lay]
    # manifest integrity
    rawsum = 0; manifest_ok = True
    for r in mrows:
        p = ROOT + '/' + r['raw_path']
        if not os.path.exists(p): issue('%s missing raw %s' % (m, r['id'])); manifest_ok = False; continue
        sz = os.path.getsize(p)
        if sz != int(r['raw_bytes']): issue('%s %s raw size %d != manifest %s' % (m, r['id'], sz, r['raw_bytes'])); manifest_ok = False
        exp = LAYOUT_SIZE[r['layout']](int(r['width']), int(r['height']))
        if exp != sz: issue('%s %s computed raw size %d != %d' % (m, r['id'], exp, sz)); manifest_ok = False
        h = hashlib.sha256(open(p, 'rb').read()).hexdigest()
        if h != r['raw_sha256']: issue('%s %s sha mismatch' % (m, r['id'])); manifest_ok = False
        rawsum += sz
    # my verify
    rows = list(csv.DictReader(open('%s/run_%s/verify.csv' % (B, m))))
    by = {}; badok = []
    for row in rows:
        by.setdefault(row['label'], {})[row['item']] = int(row['stream_bytes'])
        if row['own_public_ok'] != '1': badok.append((row['label'], row['item'], row['own_public_ok']))
    q = by.get('qnc3', {}); b = by.get(BASE[fmt], {})
    if badok: issue('%s own_public_ok failures %s' % (m, badok[:3]))
    my_items = sorted(q.keys())
    if sorted(b.keys()) != my_items: issue('%s label item sets differ' % m)
    qb = sum(q.values()); bb = sum(b.values()); items = len(my_items)
    wins = sum(1 for it in my_items if q[it] < b[it]); ties = sum(1 for it in my_items if q[it] == b[it])
    worse = sorted([(it, q[it] - b[it]) for it in my_items if q[it] > b[it]], key=lambda t: -t[1])
    pct = round(100.0 * (qb - bb) / bb, 3) if bb else None
    # compare their json
    tj = json.load(open(RES + '/verify_' + m + '.json'))
    tq = tj['labels']['qnc3']; tb = tj['labels'][BASE[fmt]]
    if tj['items'] != items: issue('%s their items %s != %s' % (m, tj['items'], items))
    if tq['total_stream_bytes'] != qb: issue('%s qnc total their %s != my %s' % (m, tq['total_stream_bytes'], qb))
    if tb['total_stream_bytes'] != bb: issue('%s base total their %s != my %s' % (m, tb['total_stream_bytes'], bb))
    if tj['failures']: issue('%s their failures nonempty' % m)
    if sorted(tj['per_item'].keys()) != my_items: issue('%s their per_item keys differ' % m)
    diffs = [(it, tj['per_item'][it].get('qnc3'), q[it], tj['per_item'][it].get(BASE[fmt]), b[it]) for it in my_items
             if tj['per_item'][it].get('qnc3') != q[it] or tj['per_item'][it].get(BASE[fmt]) != b[it]]
    if diffs: issue('%s per-item diffs %s' % (m, diffs[:3]))
    cmpj = tj['comparisons']['qnc3']
    if cmpj['vs_base_strict_smaller'] != wins or cmpj['vs_base_ties'] != ties: issue('%s wins/ties their %s/%s my %s/%s' % (m, cmpj['vs_base_strict_smaller'], cmpj['vs_base_ties'], wins, ties))
    if cmpj['vs_base_total_delta'] != qb - bb: issue('%s delta their %s my %s' % (m, cmpj['vs_base_total_delta'], qb - bb))
    if cmpj['vs_base_pct'] != pct: issue('%s pct their %s my %s' % (m, cmpj['vs_base_pct'], pct))
    worse_their = [(x['item'], x['delta']) for x in cmpj['vs_base_not_smaller']]
    if worse_their != worse: issue('%s worse list their %s my %s' % (m, worse_their, worse))
    # bytes_summary comparison
    s = their_summary.get(m)
    if not s: issue('missing bytes_summary row ' + m)
    else:
        for k, v in [('items', items), ('qnc3_bytes', qb), ('base_bytes', bb), ('delta_bytes', qb - bb), ('delta_pct', pct), ('strict_smaller', wins), ('ties', ties), ('not_smaller', len(worse)), ('failures', 0)]:
            if s[k] != v: issue('%s bytes_summary %s their %s my %s' % (m, k, s[k], v))
        if [tuple(x) for x in s['not_smaller_items']] != worse: issue('%s bytes_summary not_smaller_items differ' % m)
    c = their_csv.get(m)
    if c:
        for k, v in [('items', items), ('qnc3_bytes', qb), ('base_bytes', bb), ('delta_bytes', qb - bb), ('strict_smaller', wins), ('ties', ties), ('not_smaller', len(worse))]:
            if int(c[k]) != v: issue('%s bytes_summary.csv %s their %s my %s' % (m, k, c[k], v))
    out['bytes'][m] = {'format': fmt, 'layout': lay, 'items': items, 'qnc3_bytes': qb, 'base': BASE[fmt], 'base_bytes': bb, 'delta_bytes': qb - bb, 'delta_pct': pct, 'strict_smaller': wins, 'ties': ties, 'worse': worse, 'raw_bytes': rawsum, 'manifest_rows': len(mrows), 'manifest_integrity_ok': manifest_ok, 'my_verify_rows': len(rows), 'their_items': tj['items']}
    total_qnc += qb; total_base += bb; total_items += items
    all_items += [(m, it) for it in my_items]
print('TOTALS: manifests=%d items=%d qnc3_bytes=%d base_bytes=%d' % (len(MANIFESTS), total_items, total_qnc, total_base))
out['totals'] = {'manifests': len(MANIFESTS), 'items': total_items, 'qnc3_bytes': total_qnc, 'base_bytes': total_base}
# real_check results: O2 all 14 manifests(762 items); ASan subset 116 items
for fn in ['real_o2_small.txt', 'real_san.txt']:
    txt = open(RES + '/' + fn).read(); lines = txt.splitlines()
    rows = [l for l in lines if l.startswith('ROW,')]
    summ = [l for l in lines if l.startswith('SUMMARY')]
    tot = sum(int(l.split(',')[-1]) for l in rows)
    out.setdefault('real_check', {})[fn] = {'rows': len(rows), 'summary': summ[-1] if summ else None, 'sum_stream_bytes': tot, 'san_error': ('AddressSanitizer' in txt or 'runtime error' in txt or 'ERROR:' in txt)}
    print(fn, 'rows=%d sum_bytes=%d summary=%s san_error_marker=%s' % (len(rows), tot, summ[-1] if summ else None, out['real_check'][fn]['san_error']))
# expected stream sums from verify for the ASan subset
asan_manifests = ['i420_strat','yuva_strat','rgb_strat','rgba_strat','bear_i420','bear_yuva','bear_rgba','new4_i420','new4_yuva','new4_rgba']
asan_sum = sum(out['bytes'][m]['qnc3_bytes'] for m in asan_manifests)
asan_items = sum(out['bytes'][m]['items'] for m in asan_manifests)
print('ASan subset expected: items=%d bytes=%d' % (asan_items, asan_sum))
out['asan_subset'] = {'items': asan_items, 'stream_bytes': asan_sum}
# test outputs
for fn in ['test_o2.txt', 'test_san.txt', 'test_san.txt']:
    try: print(fn, '->', open(RES + '/' + fn).read().strip().splitlines()[-1])
    except Exception as e: print(fn, 'ERR', e)
# ---- timing recompute ----
timing = {}
for suite in ['i420_strat','yuva_strat','rgb_strat','rgba_strat']:
    rows = list(csv.DictReader(open('%s/run_time_%s/raw_samples.csv' % (REP, suite))))
    tj = json.load(open(RES + '/timing_' + suite + '.json'))
    data = {}
    for lab in tj['labels']:
        for op in ['encode','decode']:
            rr = [r for r in rows if r['label'] == lab and r['op'] == op and r['mode'] == 'public']
            rr.sort(key=lambda r: int(r['round']))
            mbps = [float(r['mbps']) for r in rr]
            ib = [int(r['instructions']) / int(r['total_bytes']) for r in rr]
            cb = [int(r['cycles']) / int(r['total_bytes']) for r in rr]
            calc = {'rounds': len(rr), 'mbps_median': st.median(mbps), 'instr_per_B_median': st.median(ib), 'cycles_per_B_median': st.median(cb), 'mbps_all': mbps, 'all_hw_ok': all(int(r['hw_ok']) == 1 for r in rr), 'cpu': sorted(set(r['cpu'] for r in rr))}
            their = tj['data'][lab][op]
            for k, v in calc.items():
                if their.get(k) != v: issue('timing %s/%s/%s %s their=%r calc=%r' % (suite, lab, op, k, their.get(k), v))
            data[(lab, op)] = calc
    # timing_summary rows
    ts = json.load(open(RES + '/timing_summary.json'))['rows']
    tsc = list(csv.DictReader(open(RES + '/timing_summary.csv')))
    for lab in tj['labels']:
        for op in ['encode','decode']:
            row = next((r for r in ts if r['suite'] == suite and r['label'] == lab and r['op'] == op), None)
            if not row: issue('timing_summary missing ' + suite + '/' + lab + '/' + op); continue
            calc = data[(lab, op)]
            for k in ['rounds','mbps_median','instr_per_B_median','cycles_per_B_median','all_hw_ok','cpu']:
                if k == 'cpu':
                    if str(row[k]) != (calc[k][0] if calc[k] else ''): issue('timing_summary %s/%s/%s cpu their=%r calc=%r' % (suite, lab, op, row[k], calc[k]))
                elif row[k] != calc[k]: issue('timing_summary %s/%s/%s %s their=%r calc=%r' % (suite, lab, op, k, row[k], calc[k]))
    timing[suite] = {('qnc3' if lab == 'qnc3' else lab) + '_' + op: data[(lab, op)] for lab in tj['labels'] for op in ['encode','decode']}
out['timing'] = timing
# directions vs upstream from raw data
for suite in ['i420_strat','yuva_strat','rgb_strat','rgba_strat']:
    t = timing[suite]; up = [k for k in t if k.startswith('qoy_e2e') or k.startswith('qoi_c')][0].split('_encode')[0].split('_decode')[0]
    for op in ['encode','decode']:
        a = t['qnc3_' + op]['mbps_median']; b = t[up + '_' + op]['mbps_median']
        print('DIRECTION %s %s qnc3=%.2f MB/s %s=%.2f ratio=%.3fx instrB=%.2f vs %.2f' % (suite, op, a, up, b, a/b, t['qnc3_' + op]['instr_per_B_median'], t[up + '_' + op]['instr_per_B_median']))
json.dump(out, open(ROOT + '/research/qoi-next/round16-verify/bytes_recompute.json', 'w'), indent=1)
# real_bytes.csv full 762 rows
real = open(RES + '/real_bytes.csv').read().splitlines()
rr = [l for l in real if l.startswith('ROW,')]
out['real_bytes_csv'] = {'rows': len(rr), 'sum_stream_bytes': sum(int(l.split(',')[-1]) for l in rr), 'summary': [l for l in real if l.startswith('SUMMARY')]}
print('real_bytes.csv rows=%d sum=%d summary=%s' % (len(rr), out['real_bytes_csv']['sum_stream_bytes'], out['real_bytes_csv']['summary']))
print('ISSUES:', len(out['issues']))
sys.exit(1 if out['issues'] else 0)