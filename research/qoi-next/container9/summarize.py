#!/usr/bin/env python3
"""Summarize container9 real trials, negative sweeps and workspace measurements."""
import csv, json, pathlib, collections, re, sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
HERE = pathlib.Path(__file__).resolve().parent
RES = HERE / 'results'

def read_csv(p):
    with open(p, newline='', encoding='utf-8') as f:
        return list(csv.DictReader(f))

summary = {'real': {}, 'selftest': {}, 'workspace': {}}

for mode in ('rgb8', 'yuv8', 'yuv9'):
    rows = read_csv(RES / f'qnc_real_{mode}.csv')
    d = {'rows': len(rows)}
    d['qnc_bytes_sum'] = sum(int(r['qnc_bytes']) for r in rows)
    d['legacy_bytes_sum'] = sum(int(r['legacy_bytes']) for r in rows)
    d['raw_bytes_sum'] = sum(int(r['raw_bytes']) for r in rows)
    d['payload_bits_sum'] = sum(int(r['payload_bits']) for r in rows)
    flags = collections.Counter(r['qnc_flags'] for r in rows)
    d['qnc_flags'] = dict(flags)
    d['syntax'] = dict(collections.Counter(r['syntax'] for r in rows))
    d['status'] = {
        'parse_OK': sum(1 for r in rows if r['parse_status'] == 'OK'),
        'migrate_OK': sum(1 for r in rows if r['migrate_status'] == 'OK'),
        'header_ok': sum(1 for r in rows if r['header_ok'] == '1'),
        'stream_total_eq': sum(1 for r in rows if r['stream_total_eq'] == '1'),
        'whole_status_OK': sum(1 for r in rows if r['whole_status'] == 'OK'),
        'whole_committed': sum(1 for r in rows if r['whole_committed'] == '1'),
        'whole_exact': sum(1 for r in rows if r['whole_exact'] == '1'),
        'qnc_eq_legacy_size': sum(1 for r in rows if r['qnc_bytes'] == r['legacy_bytes']),
    }
    subset = [r for r in rows if int(r['chunk_tests']) > 1]
    d['chunk_subset_rows'] = len(subset)
    d['chunk_subset_ids'] = [r['id'] for r in subset]
    d['chunk_tests'] = sum(int(r['chunk_tests']) for r in rows)
    d['chunk_pass'] = sum(int(r['chunk_pass']) for r in rows)
    d['one_byte_ms'] = {r['id']: round(float(r['one_byte_ms']), 3) for r in subset}
    d['encode_ms_sum'] = round(sum(float(r['encode_ms']) for r in rows), 3)
    d['migrate_ms_sum'] = round(sum(float(r['migrate_ms']) for r in rows), 3)
    d['decode_ms_sum'] = round(sum(float(r['decode_ms']) for r in rows), 3)
    # Compare with published round-8 holdout actual byte counts (if available).
    ref = None
    if mode == 'rgb8':
        refp = ROOT / 'research/qoi-next/rgb8/results/rgb8_round8_holdout_streams.csv'
        if refp.exists():
            ref = {r['id']: int(r['actual_bytes']) for r in read_csv(refp)}
    elif mode == 'yuv8':
        refp = ROOT / 'research/qoi-next/yuv8/results/round8_holdout.csv'
        if refp.exists():
            ref = {r['id']: int(r['encoded_bytes']) for r in read_csv(refp)}
    if ref:
        d['published_ref_rows_matched'] = sum(1 for r in rows if ref.get(r['id']) == int(r['qnc_bytes']))
        d['published_ref_rows'] = len(ref)
    summary['real'][mode] = d

# Selftest
neg = read_csv(RES / 'negative_tests.csv')
by = collections.defaultdict(lambda: collections.Counter())
for r in neg:
    k = r['kind']
    by[k]['cases'] += int(r['cases'])
    by[k]['rejected'] += int(r['rejected'])
    by[k]['accepted'] += int(r['accepted'])
    by[k]['committed'] += int(r['committed'])
summary['selftest']['negative'] = {k: dict(v) for k, v in by.items()}
summary['selftest']['negative_rows'] = len(neg)
chunks = read_csv(RES / 'streaming_chunks.csv')
summary['selftest']['chunk_rows'] = len(chunks)
summary['selftest']['chunk_ok'] = sum(1 for r in chunks if r['ok'] == '1')
summary['selftest']['chunk_committed_before_finish'] = sum(1 for r in chunks if r['committed_before_finish'] == '1')
summary['selftest']['chunk_early_error'] = sum(1 for r in chunks if r['early_error'] == '1')
log = RES / 'selftest.log'
if not log.exists():
    log = ROOT / 'bin/qoi-next-research/build-container9/qnc_selftest.log'
if log.exists():
    txt = log.read_text(encoding='utf-8', errors='replace')
    m = re.search(r'SELFTEST checks=(\d+) failures=(\d+)', txt)
    if m:
        summary['selftest']['checks'] = int(m.group(1)); summary['selftest']['failures'] = int(m.group(2))
    m = re.search(r'fuzz cases: rgb8=(\d+) yuv8=(\d+) yuv9=(\d+)', txt)
    if m:
        summary['selftest']['fuzz'] = {'rgb8': int(m.group(1)), 'yuv8': int(m.group(2)), 'yuv9': int(m.group(3))}
    summary['selftest']['fixtures'] = [l for l in txt.splitlines() if l.startswith('[fixture]')]

log_al = RES / 'alpha9_probe.log'
if log_al.exists():
    m = re.search(r'ALPHA9 checks=(\d+) failures=(\d+)', log_al.read_text(encoding='utf-8', errors='replace'))
    if m:
        summary['selftest']['alpha9_checks'] = int(m.group(1)); summary['selftest']['alpha9_failures'] = int(m.group(2))

# Workspace
ws = read_csv(RES / 'workspace_measurements.csv')
agg = {}
for r in ws:
    key = r['codec'] + '_' + r['op']
    a = agg.setdefault(key, {'rows': 0, 'alloc_counts': set(), 'alloc_bytes': {}, 'time_ms_min': 1e9, 'time_ms_max': 0,
                             'stream_bytes_sum': 0, 'raw_bytes_sum': 0, 'all_eq_note_ok': True})
    a['rows'] += 1
    a['alloc_counts'].add(int(r['alloc_count']))
    a['alloc_bytes'][int(r['width'])] = int(r['alloc_bytes'])
    a['time_ms_min'] = min(a['time_ms_min'], float(r['time_ms']))
    a['time_ms_max'] = max(a['time_ms_max'], float(r['time_ms']))
    a['stream_bytes_sum'] += int(r['stream_bytes'])
    a['raw_bytes_sum'] += int(r['raw_bytes'])
    if 'MISMATCH' in r['note']:
        a['all_eq_note_ok'] = False
for k, a in agg.items():
    a['alloc_counts'] = sorted(a['alloc_counts'])
summary['workspace']['by_codec_op'] = agg
summary['workspace']['sizeof_encoder'] = 53776
summary['workspace']['sizeof_stream_decoder'] = 51752
summary['workspace']['formula_yuv8_encode_alloc_bytes'] = '65536 + 2*w (3 allocations: output 65536, prevRow w, curRow w)'
summary['workspace']['formula_yuv8_decode_alloc_bytes'] = '2*w (2 allocations: prevRow w, curRow w)'
summary['workspace']['formula_rgb8'] = '0 heap allocations; Encoder sizeof 53776 B fixed; decode caller raw 3*w*h'
caps = []
for cap in (4096, 8192, 16384, 65536):
    caps.append({'cap': cap, 'fixed_enc_buffers': 65536 + 2 * cap, 'fixed_dec_buffers': 2 * cap,
                 'factor_vs_w64': round((65536 + 2 * cap) / (65536 + 2 * 64), 3),
                 'factor_vs_w1920': round((65536 + 2 * cap) / (65536 + 2 * 1920), 3)})
summary['workspace']['fixed_cap_options'] = caps

# Write workspace options CSV
with open(RES / 'workspace_options.csv', 'w', newline='', encoding='utf-8') as f:
    w = csv.writer(f)
    w.writerow(['cap_width', 'fixed_yuv_enc_row_plus_out_buffers', 'fixed_yuv_dec_row_buffers',
                'ratio_vs_caller_w64', 'ratio_vs_caller_w1920'])
    for c in caps:
        w.writerow([c['cap'], c['fixed_enc_buffers'], c['fixed_dec_buffers'], c['factor_vs_w64'], c['factor_vs_w1920']])

with open(RES / 'summary.json', 'w', encoding='utf-8') as f:
    json.dump(summary, f, ensure_ascii=False, indent=2)

print(json.dumps({k: summary[k] for k in ('real', 'workspace')}, ensure_ascii=False, indent=2)[:12000])
print('SELFTEST', json.dumps(summary['selftest'], ensure_ascii=False)[:2000])
