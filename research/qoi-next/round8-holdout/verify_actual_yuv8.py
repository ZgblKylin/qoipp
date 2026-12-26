#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Round-8 holdout: independent reconciliation of yuv8 actual round8 streams against our baseline/estimates/raw.
Decodes every stream with the CLI into ignored bin/, compares raw sha256 with dataset raw; writes results/actual_yuv8.csv + summary."""
import csv, hashlib, json, subprocess, sys, time
from datetime import datetime, timezone
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
R8 = ROOT / 'bin/qoi-next-research/data/round8'
RES = HERE / 'results'
YUVDIR = ROOT / 'research/qoi-next/yuv8/results'
BUILD = ROOT / 'bin/qoi-next-research/build-yuv8'
TOOL = BUILD / 'yuv8_tool'
STREAMDIR = BUILD / 'streams/round8'
DECODE = R8 / 'actual_yuv8/decode'

def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for c in iter(lambda: f.read(1 << 20), b''): h.update(c)
    return h.hexdigest()

def main():
    do_decode = '--no-decode' not in sys.argv
    ds = list(csv.DictReader(open(R8 / 'streams.tsv', encoding='utf-8'), delimiter='\t'))
    ds_y = {r['id']: r for r in ds if r['layout'] == 'i420'}
    base = {r['id']: r for r in csv.DictReader(open(RES / 'upstream_baseline.csv', encoding='utf-8')) if r['layout'] == 'i420'}
    est = {r['id']: r for r in csv.DictReader(open(RES / 'est_review_rate7.csv', encoding='utf-8')) if r['layout'] == 'i420'}
    yv = list(csv.DictReader(open(YUVDIR / 'round8_holdout.csv', encoding='utf-8')))
    yvmap = {r['id']: r for r in yv}
    assert len(yvmap) == len(yv), 'duplicate ids'
    assert set(yvmap) == set(ds_y) == set(base) == set(est), (len(yvmap), len(ds_y), len(base), len(est))
    if do_decode: DECODE.mkdir(parents=True, exist_ok=True)
    rows = []; bad = []
    t0 = time.time()
    for i, (sid, d) in enumerate(sorted(ds_y.items())):
        b = base[sid]; e = est[sid]; y = yvmap[sid]
        rawp = ROOT / d['raw_path']
        rawsha = sha(rawp)
        if rawsha != d['sha256']: bad.append({'id': sid, 'issue': 'raw sha vs streams.tsv'})
        stream = STREAMDIR / (sid + '.yuv8')
        if not stream.exists(): bad.append({'id': sid, 'issue': 'missing stream'}); continue
        sbytes = stream.stat().st_size; ssha = sha(stream)
        checks = {
            'raw_bytes_match': int(y['raw_bytes']) == int(d['bytes']),
            'qoy_ref_match': int(y['qoy_ref']) == int(b['bytes']),
            'oracle_up_match': int(e['i420_up']) == int(y['encoded_bytes']),
            'stream_size_match': sbytes == int(y['encoded_bytes']),
            'roundtrip_exact_flag': y['roundtrip_exact'] == '1',
            'bits_match_flag': y['bits_match'] == '1',
            'single_pass_ok_flag': y['single_pass_ok'] == '1',
            'decode_stats_match_flag': y['decode_stats_match'] == '1',
            'header_tail_ok': y['header_first'] == '1' and y['tail_after_rows'] == '1',
            'overhead_32': int(y['overhead_bytes']) == 32,
            'strictly_smaller_flag': y['strictly_smaller'] == '1',
        }
        our_decode_ok = None; our_decode_bytes = None
        if do_decode:
            out = DECODE / (sid + '_decoded.raw')
            p = subprocess.run([str(TOOL), 'decode', '--stream', str(stream), '--out', str(out)], cwd=str(ROOT),
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            if p.returncode != 0:
                our_decode_ok = False; bad.append({'id': sid, 'issue': 'decode rc=' + str(p.returncode), 'stderr': p.stderr.decode('utf-8', 'replace')[:200]})
            else:
                our_decode_bytes = out.stat().st_size
                our_decode_ok = (our_decode_bytes == int(d['bytes']) and sha(out) == d['sha256'])
                if not our_decode_ok: bad.append({'id': sid, 'issue': 'independent decode raw sha/size mismatch', 'got_bytes': our_decode_bytes})
                out.unlink()
        for k, v in checks.items():
            if not v: bad.append({'id': sid, 'issue': k, 'value': y.get(k.replace('_flag', ''))})
        rows.append({
            'id': sid, 'category': d['category'], 'group': d['group'], 'layout': 'i420', 'width': int(d['width']),
            'height': int(d['height']), 'pixels': int(d['pixels']), 'raw_sha256': rawsha,
            'raw_bytes': int(d['bytes']), 'qoy_bytes': int(y['qoy_ref']), 'estimate_up_bytes': int(e['i420_up']),
            'actual_bytes': int(y['encoded_bytes']), 'stream_sha256': ssha,
            'stream_path': str(stream.relative_to(ROOT)).replace('\\', '/'),
            'delta_bytes_vs_qoy': int(y['delta_bytes']), 'delta_pct_vs_qoy': round(100.0 * (int(y['encoded_bytes']) - int(b['bytes'])) / int(b['bytes']), 4),
            'estimate_equal_actual': int(e['i420_up']) == int(y['encoded_bytes']),
            'roundtrip_exact': int(y['roundtrip_exact']), 'independent_cli_decode_sha_match': (None if not do_decode else int(bool(our_decode_ok))),
            'payload_bits': int(y['payload_bits']), 'oracle_bits': int(y['oracle_bits']), 'bits_match': int(y['bits_match']),
            'overhead_bytes': int(y['overhead_bytes']), 'single_pass_ok': int(y['single_pass_ok']),
            'left_blocks': int(y['left_blocks']), 'up_blocks': int(y['up_blocks']), 'zero_run_blocks': int(y['zero_run_blocks']),
            'run_segments': int(y['run_segments']), 'max_run_blocks': int(y['max_run_blocks']), 'tail_blocks': int(y['tail_blocks']),
        })
    cols = list(rows[0].keys())
    with open(RES / 'actual_yuv8.csv', 'w', newline='', encoding='utf-8') as f:
        w = csv.DictWriter(f, fieldnames=cols); w.writeheader(); w.writerows(rows)
    total = lambda k: sum(r[k] for r in rows)
    win = sum(1 for r in rows if r['actual_bytes'] < r['qoy_bytes'])
    summary = {'schema': 'qoi-next-round8-holdout-actual-yuv8-v1',
               'generated_utc': datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ'),
               'source_results': 'research/qoi-next/yuv8/results/round8_holdout.csv (yuv8-codec); independent decode by round8-holdout CLI',
               'streams': len(rows), 'two_roundtrip_and_sha_verified': sum(1 for r in rows if r['roundtrip_exact'] == 1 and r['independent_cli_decode_sha_match'] == 1),
               'estimate_equal_actual': sum(1 for r in rows if r['estimate_equal_actual']),
               'independent_cli_decode_sha_match': sum(1 for r in rows if r['independent_cli_decode_sha_match'] == 1),
               'qoy_bytes': total('qoy_bytes'), 'actual_bytes': total('actual_bytes'), 'estimate_up_bytes': total('estimate_up_bytes'),
               'delta_bytes': total('actual_bytes') - total('qoy_bytes'),
               'delta_pct': round(100.0 * (total('actual_bytes') - total('qoy_bytes')) / total('qoy_bytes'), 4),
               'strict_smaller': win, 'equal': sum(1 for r in rows if r['actual_bytes'] == r['qoy_bytes']), 'strict_larger': len(rows) - win - sum(1 for r in rows if r['actual_bytes'] == r['qoy_bytes']),
               'overhead_bytes_all_32': all(r['overhead_bytes'] == 32 for r in rows),
               'bad': bad, 'decoded_with_cli': do_decode}
    (RES / 'actual_yuv8_summary.json').write_text(json.dumps(summary, ensure_ascii=False, indent=1), encoding='utf-8')
    print(json.dumps(summary, ensure_ascii=False, indent=1))
    print('[done]', len(rows), 'rows in', round(time.time() - t0, 1), 's')

if __name__ == '__main__':
    main()
