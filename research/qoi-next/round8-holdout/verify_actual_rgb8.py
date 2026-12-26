#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Round-8 holdout: independent RGB actual verification using rgb8_cli roundtrip on CPU4.
Writes ignored bin/qoi-next-research/data/round8/actual_rgb8/{streams,decode}; results/actual_rgb8.csv + summary."""
import csv, hashlib, json, subprocess, sys, time
from datetime import datetime, timezone
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
R8 = ROOT / 'bin/qoi-next-research/data/round8'
RES = HERE / 'results'
CLI = ROOT / 'bin/qoi-next-research/build-rgb8/rgb8_cli'
OUTDIR = R8 / 'actual_rgb8'
STREAMS = OUTDIR / 'streams'
DECODE = OUTDIR / 'decode'
MEASURE = ROOT / 'bin/qoi-next-research/build-rgb8/rgb8_round8_measure_raw.csv'

def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for c in iter(lambda: f.read(1 << 20), b''): h.update(c)
    return h.hexdigest()

def run_json(args, timeout=1200):
    p = subprocess.run(args, cwd=str(ROOT), stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=timeout)
    out = p.stdout.decode('utf-8', 'replace').strip()
    try:
        j = json.loads(out.splitlines()[-1]) if out else {}
    except Exception:
        j = {'_raw': out[:300]}
    return p.returncode, j, p.stderr.decode('utf-8', 'replace')[:300]

def main():
    STREAMS.mkdir(parents=True, exist_ok=True); DECODE.mkdir(parents=True, exist_ok=True)
    ds = [r for r in csv.DictReader(open(R8 / 'streams.tsv', encoding='utf-8'), delimiter='\t') if r['layout'] == 'rgb24']
    base = {r['id']: r for r in csv.DictReader(open(RES / 'upstream_baseline.csv', encoding='utf-8')) if r['layout'] == 'rgb24'}
    est = {r['id']: r for r in csv.DictReader(open(RES / 'est_review_rate7.csv', encoding='utf-8')) if r['layout'] == 'rgb24'}
    measure = {}
    if MEASURE.exists():
        measure = {r['id']: r for r in csv.DictReader(open(MEASURE, encoding='utf-8'))}
    rows = []; bad = []
    t0 = time.time()
    ids = sorted(r['id'] for r in ds)
    assert set(ids) == set(base) == set(est), (len(ids), len(base), len(est))
    for k, sid in enumerate(ids):
        d = next(r for r in ds if r['id'] == sid)
        w, h = int(d['width']), int(d['height']); rawp = ROOT / d['raw_path']; rawsha = sha(rawp)
        if rawsha != d['sha256']: bad.append({'id': sid, 'issue': 'raw sha vs streams.tsv'})
        stream = STREAMS / (sid + '.rgb8')
        rc, j, err = run_json(['taskset', '-c', '4', str(CLI), 'roundtrip', str(w), str(h), str(rawp), str(stream)])
        ok = rc == 0 and j.get('ok') is True and j.get('roundtrip') == 'exact' and str(j.get('stats_match')) == '1'
        if not ok: bad.append({'id': sid, 'issue': 'roundtrip failed', 'rc': rc, 'json': j, 'stderr': err})
        sbytes = stream.stat().st_size if stream.exists() else -1
        ssha = sha(stream) if stream.exists() else ''
        # independent decode to a file and compare raw sha
        dec = DECODE / (sid + '_decoded.raw')
        rc2, j2, err2 = run_json(['taskset', '-c', '4', str(CLI), 'decode', str(stream), str(dec)])
        indep = False
        if rc2 == 0 and j2.get('ok') is True and dec.exists():
            indep = dec.stat().st_size == int(d['bytes']) and sha(dec) == d['sha256']
            dec.unlink()
        else:
            bad.append({'id': sid, 'issue': 'decode failed', 'rc': rc2, 'json': j2, 'stderr': err2})
        if not indep: bad.append({'id': sid, 'issue': 'independent decode sha mismatch'})
        # stream info (header/tail CRC etc)
        rc3, j3, err3 = run_json(['taskset', '-c', '4', str(CLI), 'info', str(stream)])
        info_ok = rc3 == 0 and j3.get('ok') is True and j3.get('metadata_valid') is True
        if not info_ok: bad.append({'id': sid, 'issue': 'info failed', 'rc': rc3, 'json': j3})
        b = base[sid]; e = est[sid]
        actual = int(j.get('actual_bytes', -1)); estm = int(e['rgb_maskUp']); qoi = int(b['bytes'])
        checks = {
            'raw_bytes_match': j.get('raw_bytes') == int(d['bytes']),
            'qoi_bytes_match': qoi == int(b['bytes']),
            'stream_size_match': sbytes == actual,
            'estimate_equal_actual': actual == estm,
            'info_total_match': j3.get('total_bytes') == actual,
            'info_payload_bits_match': j3.get('payload_bits') == j.get('payload_bits'),
            'strictly_smaller': actual < qoi,
        }
        for ck, v in checks.items():
            if not v: bad.append({'id': sid, 'issue': ck, 'actual': actual, 'est': estm, 'qoi': qoi})
        if sid in measure:
            mm = measure[sid]
            if int(mm['actual_bytes']) != actual or int(mm['ref_bytes']) != qoi or int(mm['maskup_bytes']) != estm:
                bad.append({'id': sid, 'issue': 'measure.csv mismatch'})
            if mm['roundtrip'] != 'exact': bad.append({'id': sid, 'issue': 'measure roundtrip not exact'})
        else:
            bad.append({'id': sid, 'issue': 'missing measure csv row'})
        rec = {'id': sid, 'category': d['category'], 'group': d['group'], 'layout': 'rgb24', 'width': w, 'height': h,
               'pixels': int(d['pixels']), 'raw_sha256': rawsha, 'raw_bytes': int(d['bytes']), 'qoi_bytes': qoi,
               'estimate_maskUp_bytes': estm, 'actual_bytes': actual, 'stream_sha256': ssha,
               'stream_path': str(stream.relative_to(ROOT)).replace('\\', '/'), 'stream_bytes': sbytes,
               'delta_bytes_vs_qoi': actual - qoi, 'delta_pct_vs_qoi': round(100.0 * (actual - qoi) / qoi, 4),
               'estimate_equal_actual': actual == estm,
               'roundtrip_exact': int(j.get('roundtrip') == 'exact' and j.get('ok') is True),
               'stats_match': int(str(j.get('stats_match')) == '1'),
               'independent_cli_decode_sha_match': int(bool(indep)),
               'info_metadata_valid': int(bool(info_ok)),
               'payload_bits': int(j.get('payload_bits', -1)), 'payload_bytes': int(j.get('payload_bytes', -1)),
               'total_bytes': int(j.get('total_bytes', -1)), 'overhead_bytes': actual - int(j.get('payload_bytes', -1)),
               'header_crc32': j3.get('header_crc32', ''), 'payload_crc32': j3.get('payload_crc32', ''),
               'groups': j.get('groups'), 'gw8_groups': j.get('gw8_groups'), 'run_groups': j.get('run_groups'),
               'mask_groups': j.get('mask_groups'), 'copy_up_groups': j.get('copy_up_groups'), 'flat_groups': j.get('flat_groups'),
               'changed_pixels': j.get('changed_pixels'), 'raw_tail_pixels': j.get('raw_tail_pixels'),
               'qoi_index': j.get('qoi_index'), 'qoi_diff': j.get('qoi_diff'), 'qoi_luma': j.get('qoi_luma'), 'qoi_rgb': j.get('qoi_rgb')}
        rows.append(rec)
        if (k + 1) % 5 == 0 or k + 1 == len(ids):
            print('[rgb8] %d/%d %.1fs' % (k + 1, len(ids), time.time() - t0), flush=True)
    cols = list(rows[0].keys())
    with open(RES / 'actual_rgb8.csv', 'w', newline='', encoding='utf-8') as f:
        wr = csv.DictWriter(f, fieldnames=cols); wr.writeheader(); wr.writerows(rows)
    total = lambda k: sum(int(r[k]) for r in rows)
    win = sum(1 for r in rows if int(r['actual_bytes']) < int(r['qoi_bytes']))
    tie = sum(1 for r in rows if int(r['actual_bytes']) == int(r['qoi_bytes']))
    summary = {'schema': 'qoi-next-round8-holdout-actual-rgb8-v1',
               'generated_utc': datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ'),
               'source': 'rgb8_cli (rgb8-codec build) roundtrip on CPU4 by round8-holdout; streams in ignored bin/qoi-next-research/data/round8/actual_rgb8/streams',
               'streams': len(rows), 'roundtrip_exact': sum(r['roundtrip_exact'] for r in rows),
               'stats_match': sum(r['stats_match'] for r in rows),
               'independent_cli_decode_sha_match': sum(int(r['independent_cli_decode_sha_match']) for r in rows),
               'estimate_equal_actual': sum(int(r['estimate_equal_actual']) for r in rows),
               'info_metadata_valid': sum(int(r['info_metadata_valid']) for r in rows),
               'qoi_bytes': total('qoi_bytes'), 'actual_bytes': total('actual_bytes'),
               'estimate_maskUp_bytes': total('estimate_maskUp_bytes'),
               'delta_bytes': total('actual_bytes') - total('qoi_bytes'),
               'delta_pct': round(100.0 * (total('actual_bytes') - total('qoi_bytes')) / total('qoi_bytes'), 4),
               'strict_smaller': win, 'equal': tie, 'strict_larger': len(rows) - win - tie,
               'overhead_bytes_min': min(int(r['overhead_bytes']) for r in rows), 'overhead_bytes_max': max(int(r['overhead_bytes']) for r in rows),
               'bad': bad, 'seconds': round(time.time() - t0, 1)}
    (RES / 'actual_rgb8_summary.json').write_text(json.dumps(summary, ensure_ascii=False, indent=1), encoding='utf-8')
    print(json.dumps(summary, ensure_ascii=False, indent=1))
if __name__ == '__main__':
    main()
