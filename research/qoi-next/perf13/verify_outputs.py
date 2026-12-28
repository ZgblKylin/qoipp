#!/usr/bin/env python3
"""Audit perf13 manifests, dumped streams, and expected per-item hashes."""
import csv, hashlib, json, sys
from collections import OrderedDict, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
P = ROOT / 'research/qoi-next/perf13'
B = ROOT / 'bin/qoi-next-research/build-perf13'
V = B / 'verification'
RES = P / 'results'
SHA_DIR = RES / 'output_sha256'
SHA_DIR.mkdir(parents=True, exist_ok=True)

failures = []
def check(cond, msg):
    if not cond:
        failures.append(msg)
        print('FAIL:', msg)

def sha_file(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        while True:
            b = f.read(4 * 1024 * 1024)
            if not b: break
            h.update(b)
    return h.hexdigest()

def read_tsv(path):
    with open(path, encoding='utf-8', newline='') as f:
        return list(csv.DictReader(f, delimiter='\t'))

def read_csv(path):
    with open(path, encoding='utf-8', newline='') as f:
        return list(csv.DictReader(f))

# 1. Manifest raw SHA audit
manifest_rows = []
manifest_meta = {}
for p in sorted((P / 'manifests').glob('*.tsv')):
    rows = read_tsv(p)
    total = 0; ok = 0
    for r in rows:
        fp = ROOT / r['raw_path']
        good = fp.is_file() and fp.stat().st_size == int(r['raw_bytes']) and sha_file(fp) == r['raw_sha256']
        check(good, f"manifest raw mismatch {p.name} {r['id']}")
        ok += 1 if good else 0; total += int(r['raw_bytes'])
    manifest_rows.append({'manifest': p.name, 'items': len(rows), 'raw_bytes': total, 'sha256_verified_items': ok,
                          'strata': ';'.join(sorted(set(r['stratum'] for r in rows))), 'ids': ';'.join(r['id'] for r in rows)})
    manifest_meta[p.name] = rows
with open(RES / 'manifest_audit.csv', 'w', encoding='utf-8', newline='') as f:
    w = csv.DictWriter(f, fieldnames=['manifest','items','raw_bytes','sha256_verified_items','strata','ids'])
    w.writeheader(); w.writerows(manifest_rows)

def audit_run(verify_csv, dump_dir):
    rows = read_csv(verify_csv)
    by_label = OrderedDict()
    for r in rows:
        by_label.setdefault(r['label'], []).append(r)
        check(r['own_decode_ok'] == '1', f"own decode flag {verify_csv.name} {r['label']} {r['item']}")
        if r['cross_decode_ok'] not in ('0', '1', ''):
            check(False, f"cross decode value {verify_csv.name} {r['label']} {r['item']}")
    out = OrderedDict()
    for label, lr in by_label.items():
        agg = hashlib.sha256(); items = []; total = 0; cross_ok = True; cross_present = False
        for r in lr:
            fp = Path(r['dump_path']) if r['dump_path'] else (dump_dir / label / (r['item'] + '.stream'))
            check(fp.is_file(), f'missing dumped stream {fp}')
            if not fp.is_file(): continue
            data = fp.read_bytes()
            check(len(data) == int(r['stream_bytes']), f'stream size differs {label} {r["item"]}')
            h = hashlib.sha256(data).hexdigest()
            agg.update(data); total += len(data)
            items.append({'label': label, 'item': r['item'], 'width': int(r['width']), 'height': int(r['height']),
                          'raw_bytes': int(r['raw_bytes']), 'stream_bytes': len(data), 'sha256': h})
            if r['cross_decode_ok'] in ('0', '1'):
                cross_present = True
                if r['cross_decode_ok'] != '1': cross_ok = False
        out[label] = {'items': items, 'by_item': {x['item']: x for x in items}, 'total_bytes': total,
                      'aggregate_sha256': agg.hexdigest(), 'cross_all_ok': cross_ok if cross_present else None,
                      'order': [r['item'] for r in lr], 'plugin_name': lr[0]['plugin_name']}
    return out

def write_sha_csv(path, runs):
    with open(path, 'w', encoding='utf-8', newline='') as f:
        w = csv.writer(f)
        w.writerow(['run','label','item','width','height','raw_bytes','stream_bytes','sha256'])
        for run, labels in runs.items():
            for label, info in labels.items():
                for it in info['items']:
                    w.writerow([run, label, it['item'], it['width'], it['height'], it['raw_bytes'], it['stream_bytes'], it['sha256']])

def same_items(a, b, items):
    eq = 0; bad = []
    for iid in items:
        if iid in a['by_item'] and iid in b['by_item'] and a['by_item'][iid]['sha256'] == b['by_item'][iid]['sha256'] and a['by_item'][iid]['stream_bytes'] == b['by_item'][iid]['stream_bytes']:
            eq += 1
        else:
            bad.append(iid)
    return eq, bad

audit = {'q1': {}, 'q2': {}, 'q3': {}, 'q4': {}, 'q5': {}, 'checks': {}}

# 2. Q1 main sets
q1_rows = []
q1_runs = {}
for fmt in ('rgb24','rgba32','i420','yuva420p'):
    runs = audit_run(V / f'q1_{fmt}_verify.csv', V / f'q1_{fmt}_dump')
    q1_runs[fmt] = runs
    man_key = {'rgb24':'rgb_main.tsv','rgba32':'rgba_main.tsv','i420':'i420_main.tsv','yuva420p':'yuva_main.tsv'}[fmt]
    ids = [r['id'] for r in manifest_meta[man_key]]
    eq, bad = same_items(runs['qn873'], runs['qn798'], ids)
    check(eq == len(ids), f'Q1 {fmt} 873 vs 798 stream mismatch {bad}')
    q1_rows.append({'layout': fmt, 'items': len(ids), 'qn873_bytes': runs['qn873']['total_bytes'], 'qn798_bytes': runs['qn798']['total_bytes'],
                    'bytes_equal_items': eq, 'aggregate_sha256_qn873': runs['qn873']['aggregate_sha256'],
                    'aggregate_sha256_qn798': runs['qn798']['aggregate_sha256'], 'streams_byte_equal': '1' if eq == len(ids) else '0'})
with open(RES / 'q1_873_vs_798_outputs.csv', 'w', encoding='utf-8', newline='') as f:
    w = csv.DictWriter(f, fieldnames=list(q1_rows[0])); w.writeheader(); w.writerows(q1_rows)
write_sha_csv(SHA_DIR / 'q1_main_outputs.csv', {k: {kk: vv for kk, vv in v.items() if kk in ('qn798','qn873')} for k, v in q1_runs.items()})
audit['q1'] = {'layouts': q1_rows}

# 3. Q2/Q5 RGBA full144
actual = {r['item']: r for r in read_csv(ROOT / 'bin/qoi-next-research/review-rate12/copy799/actual.csv')}
ids144 = [r['id'] for r in manifest_meta['rgba_full144.tsv']]
r11 = audit_run(V / 'full144_v11_verify.csv', V / 'full144_v11_dump')
r10 = audit_run(V / 'full144_v10_verify.csv', V / 'full144_v10_dump')
rcopy = audit_run(V / 'full144_copy_verify.csv', V / 'full144_copy_dump')
q2_runs = {'rgba_full144': {**{k:v for k,v in r11.items()}, **{k:v for k,v in r10.items() if k not in r11}}}
# base/copy expected
eq, bad = (lambda a,b: (sum(1 for i in ids144 if a['by_item'][i]['stream_bytes']==b['by_item'][i]['stream_bytes']), [i for i in ids144 if a['by_item'][i]['stream_bytes']!=b['by_item'][i]['stream_bytes']]))(rcopy['qn798'], { 'by_item': {i: {'stream_bytes': int(actual[i]['base'])} for i in ids144} })
base_bytes_eq = eq
check(eq == 144, f'Q5 qn798 base bytes mismatch vs review actual.csv {bad[:5]}')
copy_eq=0; copy_sha_eq=0; copy_bad=[]
for i in ids144:
    if rcopy['copy799']['by_item'][i]['stream_bytes'] == int(actual[i]['copy']): copy_eq += 1
    else: copy_bad.append(i)
    if rcopy['copy799']['by_item'][i]['sha256'] == actual[i]['copySHA']: copy_sha_eq += 1
check(copy_eq == 144, f'Q5 copy799 bytes mismatch vs actual.csv {copy_bad[:5]}')
check(copy_sha_eq == 144, f'Q5 copy799 SHA mismatch vs actual.csv')
eq, bad = same_items(rcopy['earlycmp'], rcopy['qn798'], ids144)
check(eq == 144, f'Q5 earlycmp output differs from base {bad[:5]}')
check(rcopy['qn798']['total_bytes'] == 38929148, 'Q5 base total != 38929148')
check(rcopy['copy799']['total_bytes'] == 38796880, 'Q5 copy total != 38796880')
eq, bad = same_items(r11['v11_formal'], r11['qn798'], ids144)
check(eq == 144, f'Q2 v11_formal differs from qn798 {bad[:5]}')
eq, bad = same_items(r10['v10_rgba10'], r10['qn10ref'], ids144)
check(eq == 144, f'Q2 v10_rgba10 differs from qn10ref {bad[:5]}')
eq, bad = same_items(r11['v11_noindex2'], r11['v11_notab2'], ids144)
check(eq == 144, f'Q2 v11_noindex2 differs from v11_notab2 {bad[:5]}')
same_size_eq = sum(1 for i in ids144 if r11['v11_notab2']['by_item'][i]['stream_bytes'] == r10['v10_rgba10']['by_item'][i]['stream_bytes'])
check(same_size_eq == 144, 'Q2 v11_notab2/v10_rgba10 sizes differ (layoutflags 0x24 vs 0x04 means streams are not SHA-equal)')
# Their streams intentionally differ in the layoutflags byte and CRC; payload length equals.
for rn, runs in (('v11', r11), ('v10', r10), ('copy', rcopy)):
    for label, info in runs.items():
        check(info['cross_all_ok'] in (None, True), f'Q2/Q5 cross decode false {rn}/{label}')

formal_bytes = r11['v11_formal']['total_bytes']
q2_meta = {
    'v11_formal': ('0x24', 1, 1, 1, 'formal 798: REF17 and INDEX2 both enabled'),
    'v11_noref': ('0x24', 1, 1, 0, 'REF17 encoder branch disabled'),
    'v11_noindex2': ('0x24', 1, 0, 1, 'second table maintained, INDEX2 encoder emission disabled'),
    'v11_notab2': ('0x24', 0, 0, 1, 'second table removed, 0x24 layout kept, no INDEX2 emitted'),
    'v10_rgba10': ('0x04', 0, 0, 1, 'historical RGBA10: 0x04, REF17 enabled, no second table'),
    'v10_noref': ('0x04', 0, 0, 0, 'historical 0x04 with REF17 encoder branch disabled'),
}
def find_run(label):
    for runs in (r11, r10):
        if label in runs: return runs[label]
    return None
q2_rows = []
for label, (lf, tab2, idx2, ref17, note) in q2_meta.items():
    info = find_run(label)
    check(info is not None, f'Q2 missing {label}')
    b = info['total_bytes']; d = b - formal_bytes
    q2_rows.append({'label': label, 'layoutflags': lf, 'tab2': tab2, 'index2': idx2, 'ref17': ref17, 'items': len(ids144),
                    'total_bytes': b, 'delta_vs_v11_formal_bytes': d, 'delta_pct_vs_v11_formal': round(100.0 * d / formal_bytes, 6),
                    'aggregate_sha256': info['aggregate_sha256'], 'note': note})
with open(RES / 'q2_rgba_ablation_outputs.csv', 'w', encoding='utf-8', newline='') as f:
    w = csv.DictWriter(f, fieldnames=list(q2_rows[0])); w.writeheader(); w.writerows(q2_rows)
q2_all_for_sha = {}
for k, v in r11.items(): q2_all_for_sha[k] = v
for k, v in r10.items(): q2_all_for_sha[k] = v
write_sha_csv(SHA_DIR / 'q2_rgba_full144_outputs.csv', {'rgba_full144': q2_all_for_sha})
audit['q2'] = {'rows': q2_rows, 'expected_base_bytes': 38929148, 'expected_copy_bytes': 38796880}

# 4. Q3 YUVA full119
yuva_expected = {r['id']: r for r in read_csv(ROOT / 'research/qoi-next/c99ref12/results/yuva11_actual.csv')}
ids119 = [r['id'] for r in manifest_meta['yuva_full119.tsv']]
y15 = audit_run(V / 'full119_v15_verify.csv', V / 'full119_v15_dump')
y0d = audit_run(V / 'full119_v0d_verify.csv', V / 'full119_v0d_dump')
eq_sha = 0; eq_bytes = 0; bad_y = []
for i in ids119:
    if i not in yuva_expected: bad_y.append(i + ':missing_expected'); continue
    if y15['qn798']['by_item'][i]['sha256'] == yuva_expected[i]['sha256']: eq_sha += 1
    else: bad_y.append(i + ':sha')
    if y15['qn798']['by_item'][i]['stream_bytes'] == int(yuva_expected[i]['bytes']): eq_bytes += 1
    else: bad_y.append(i + ':bytes')
check(eq_sha == 119 and eq_bytes == 119, f'Q3 qn798 full119 mismatch vs yuva11_actual.csv {bad_y[:5]}')
check(y15['qn798']['total_bytes'] == 21851087, 'Q3 qn798 total bytes != 21851087')
eq, bad = same_items(y15['v15'], y15['qn798'], ids119)
check(eq == 119, f'Q3 v15 differs from qn798 {bad[:5]}')
eq, bad = same_items(y0d['v0d_noest'], y0d['qn10ref'], ids119)
check(eq == 119, f'Q3 v0d_noest differs from qn10ref {bad[:5]}')
eq, bad = same_items(y0d['v0d_est'], y0d['v0d_noest'], ids119)
check(eq == 119, f'Q3 v0d_est differs from v0d_noest {bad[:5]}')
for label, info in list(y15.items()) + list(y0d.items()):
    check(info['cross_all_ok'] in (None, True), f'Q3 cross decode false {label}')
q3_meta = [
    ('v15', '0x15', 1, 0, 'formal 798: ROW RUN + gap8 estimate/emission', y15['v15']),
    ('v0d_noest', '0x0D', 0, 0, 'ROW RUN only: no gap estimates, no gap emission', y0d['v0d_noest']),
    ('v0d_est', '0x0D', 0, 1, 'ROW RUN only: formal gap estimates computed into observable sink, no gap emission', y0d['v0d_est']),
    ('qn798', '0x15', 1, 0, 'formal reference stream', y15['qn798']),
    ('qn10ref', '0x0D', 0, 0, 'historical c99ref10 reference stream', y0d['qn10ref']),
]
q3_rows = []
ref15 = y15['v15']['total_bytes']; ref0d = y0d['v0d_noest']['total_bytes']
for label, lf, gap8, est, note, info in q3_meta:
    b = info['total_bytes']; d = b - ref15
    q3_rows.append({'label': label, 'layoutflags': lf, 'gap8': gap8, 'est_only': est, 'items': len(ids119), 'total_bytes': b,
                    'delta_vs_0x15_bytes': d, 'delta_vs_0x15_pct': round(100.0 * d / ref15, 6), 'delta_vs_0x0D_bytes': b - ref0d,
                    'aggregate_sha256': info['aggregate_sha256'], 'note': note})
with open(RES / 'q3_yuva_gap8_outputs.csv', 'w', encoding='utf-8', newline='') as f:
    w = csv.DictWriter(f, fieldnames=list(q3_rows[0])); w.writeheader(); w.writerows(q3_rows)
write_sha_csv(SHA_DIR / 'q3_yuva_full119_outputs.csv', {'yuva_full119': {**y15, **y0d}})
audit['q3'] = {'rows': q3_rows, 'v15_bytes': ref15, 'v0d_bytes': ref0d, 'delta_bytes': ref0d - ref15}

# 5. Q5 RGBA full144 outputs
q5_rows = []
q5_labels = [('qn798', 'formal 798 base encoder', rcopy['qn798']), ('earlycmp', '798 + unconditional per-group prev-row memcmp probe; output preserved', rcopy['earlycmp']), ('copy799', 'copy799 short-RUN to COPY_UP candidate', rcopy['copy799'])]
for label, note, info in q5_labels:
    q5_rows.append({'label': label, 'items': len(ids144), 'total_bytes': info['total_bytes'], 'delta_vs_qn798_bytes': info['total_bytes'] - rcopy['qn798']['total_bytes'],
                    'aggregate_sha256': info['aggregate_sha256'], 'note': note})
with open(RES / 'q5_copy799_outputs.csv', 'w', encoding='utf-8', newline='') as f:
    w = csv.DictWriter(f, fieldnames=list(q5_rows[0])); w.writeheader(); w.writerows(q5_rows)
write_sha_csv(SHA_DIR / 'q5_copy799_full144_outputs.csv', {'rgba_full144': rcopy})
audit['q5'] = {'rows': q5_rows, 'base_bytes': rcopy['qn798']['total_bytes'], 'copy_bytes': rcopy['copy799']['total_bytes'],
               'saved_bytes': rcopy['qn798']['total_bytes'] - rcopy['copy799']['total_bytes'],
               'base_bytes_match_actual_csv': base_bytes_eq, 'copy_bytes_match_actual_csv': copy_eq, 'copy_sha_match_actual_csv': copy_sha_eq}

# 6. Q4 stream13 main-set audits
q4_runs = {}
for fmt in ('rgb24','rgba32','i420','yuva420p'):
    q4_runs[fmt] = audit_run(V / f'q4_{fmt}_verify.csv', V / f'q4_{fmt}_dump')
q4_rows = []
for fmt, runs in q4_runs.items():
    man_key = {'rgb24':'rgb_main.tsv','rgba32':'rgba_main.tsv','i420':'i420_main.tsv','yuva420p':'yuva_main.tsv'}[fmt]
    ids = [r['id'] for r in manifest_meta[man_key]]
    ref = runs['qn798']
    for label, info in runs.items():
        eq, bad = same_items(info, ref, ids)
        if label != 'qn798': check(eq == len(ids), f'Q4 {fmt} stream plugin {label} differs from 798 {bad[:3]}')
        q4_rows.append({'layout': fmt, 'label': label, 'items': len(ids), 'total_bytes': info['total_bytes'],
                        'items_equal_to_798': eq, 'matches_798': 1 if eq == len(ids) else 0, 'aggregate_sha256': info['aggregate_sha256'],
                        'cross_all_ok': info['cross_all_ok']})
with open(RES / 'q4_stream_outputs.csv', 'w', encoding='utf-8', newline='') as f:
    w = csv.DictWriter(f, fieldnames=list(q4_rows[0])); w.writeheader(); w.writerows(q4_rows)
write_sha_csv(SHA_DIR / 'q4_stream_main_outputs.csv', q4_runs)
audit['q4'] = {'rows': q4_rows}

# 7. Supplementary upstream sanity check on r12n00 (recorded QOI/QOY/QNC2 stream hashes)
r12_actual = next((r for r in read_csv(ROOT / 'research/qoi-next/round12-newdata/results/r12_candidates_actual.csv') if r['id'] == 'r12n00'), None)
check(r12_actual is not None, 'r12n00 record missing')
supp_rows = []
supp_files = [
    ('rgba32', 'qn798', V / 'supp/r12n00_rgba_dump/qn798/r12n00.stream', 'rgba11_0x24_bytes', 'rgba11_0x24_stream_sha256'),
    ('rgba32', 'qoi_c', V / 'supp/r12n00_rgba_dump/qoi_c/r12n00.stream', 'qoi_bytes', 'qoi_stream_sha256'),
    ('yuva420p', 'qn798', V / 'supp/r12n00_yuva_dump/qn798/r12n00.stream', 'yuva11_0x15_bytes', 'yuva11_0x15_stream_sha256'),
    ('yuva420p', 'qoy_c', V / 'supp/r12n00_yuva_dump/qoy_c/r12n00.stream', 'qoy4_bytes', 'qoy4_stream_sha256'),
]
for fmt, label, fp, bkey, skey in supp_files:
    good = fp.is_file()
    h = sha_file(fp) if good else ''
    size = fp.stat().st_size if good else 0
    match = good and bool(r12_actual) and size == int(r12_actual[bkey]) and h == r12_actual[skey]
    check(match, f'supplementary r12n00 mismatch {fmt} {label}')
    supp_rows.append({'layout': fmt, 'label': label, 'stream_bytes': size, 'expected_bytes': r12_actual[bkey] if r12_actual else '',
                      'stream_sha256': h, 'expected_sha256': r12_actual[skey] if r12_actual else '', 'matches_record': 1 if match else 0})
with open(RES / 'supp_r12n00_upstream_check.csv', 'w', encoding='utf-8', newline='') as f:
    w = csv.DictWriter(f, fieldnames=list(supp_rows[0])); w.writeheader(); w.writerows(supp_rows)
audit['supp_r12n00'] = {'rows': supp_rows}

audit['checks'] = {'failures': failures, 'all_expected_matches': len(failures) == 0,
                   'note': 'Verification is functional/byte-level only; timing is stored separately.'}
with open(RES / 'output_audit_summary.json', 'w', encoding='utf-8') as f:
    json.dump(audit, f, ensure_ascii=False, indent=2)
print('FAILURES:', len(failures))
if failures:
    for m in failures[:20]: print(' -', m)
    sys.exit(1)
print('All output audits passed.')
