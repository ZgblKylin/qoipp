#!/usr/bin/env python3
"""Independent structural verification of the actual RGBA11 stream files.

Uses only Python's stdlib on the already generated streams: file size, SHA-256,
QNC2 magic/flags, shortest ULEB128 width/height, whole-stream CRC-32, payload
padding, per-item rate.csv agreement and summary totals. Full syntax decoding /
roundtrip is done by the C++ encoder-decoder tests and batch records; this
script is a second, independent check of the actual files and tables.
"""
import csv
import hashlib
import json
import struct
import sys
import zlib
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
R = ROOT / 'research/qoi-next/rgba11'
RESULTS = R / 'results'
B = ROOT / 'bin/qoi-next-research/build-rgba11'
STREAMS = B / 'streams'
RATE = ROOT / 'bin/qoi-next-research/review-rate10/rate.csv'

FLAGS = {'base': 0x04, 'b6': 0x1C, 'b8': 0x24, 'b10': 0x2C, 'no17b8': 0x24}
BITS = {'base': 0, 'b6': 6, 'b8': 8, 'b10': 10, 'no17b8': 8}
RATE_COL = {'base': 'rgba', 'b6': 'cache64', 'b8': 'cache256', 'b10': 'cache1024', 'no17b8': 'cache256_no17'}


def read_uleb(data, off):
    val = 0
    for i in range(3):
        if off >= len(data):
            raise ValueError('truncated ULEB')
        b = data[off]; off += 1
        val |= (b & 0x7F) << (7 * i)
        if not (b & 0x80):
            if i > 0 and b == 0:
                raise ValueError('overlong ULEB')
            return val, off
    raise ValueError('ULEB longer than 3 bytes')


def main():
    errors = []
    rows = list(csv.DictReader(open(RATE, newline='', encoding='utf-8-sig')))
    rate = {r['item']: r for r in rows}
    assert len(rows) == 119
    comps = []
    for fn in ('comparison.csv', 'baseline_0x04.csv', 'ablation_no17_256.csv'):
        comps += list(csv.DictReader(open(RESULTS / fn, newline='', encoding='utf-8')))
    assert len(comps) == 595
    stats = Counter()
    by_kind = defaultdict(lambda: Counter())
    totals = defaultdict(int)
    shas = {}
    for row in comps:
        prof = row['profile']; item = row['item']
        sub = 'ablation_no17_b8' if prof == 'no17b8' else prof
        p = STREAMS / sub / (item + '.qnc2')
        stats['rows'] += 1
        by_kind[prof]['rows'] += 1
        if not p.exists():
            errors.append('missing file %s' % p); continue
        data = p.read_bytes()
        actual = int(row['actual_bytes'])
        if actual != len(data): errors.append('%s %s size %d != %d' % (item, prof, actual, len(data)))
        sha = hashlib.sha256(data).hexdigest()
        if sha != row['stream_sha256']: errors.append('%s %s sha mismatch' % (item, prof))
        shas[(item, prof)] = sha
        if len(data) < 9 or data[:4] != b'QNC2': errors.append('%s %s magic' % (item, prof)); continue
        if data[4] != FLAGS[prof]: errors.append('%s %s flags' % (item, prof))
        w, off = read_uleb(data, 5)
        h, off = read_uleb(data, off)
        if w != int(row['width']) or h != int(row['height']): errors.append('%s %s dims' % (item, prof))
        H = off
        if H != int(row['header_bytes']): errors.append('%s %s header_bytes' % (item, prof))
        if len(data) < H + 4: errors.append('%s %s short tail' % (item, prof)); continue
        payload = data[H:len(data) - 4]
        pb = int(row['payload_bits']); pad = int(row['pad_bits'])
        if int(row['payload_bytes']) != len(payload): errors.append('%s %s payload bytes' % (item, prof))
        if pb + pad != len(payload) * 8: errors.append('%s %s bit/pad arithmetic' % (item, prof))
        if pad < 0 or pad > 7: errors.append('%s %s pad range' % (item, prof))
        if pad and (payload[-1] >> (8 - pad)) != 0: errors.append('%s %s padding nonzero' % (item, prof))
        crc = zlib.crc32(data[:-4]) & 0xFFFFFFFF
        stored = struct.unpack('<I', data[-4:])[0]
        if crc != stored: errors.append('%s %s crc' % (item, prof))
        if row['estimate_match'] != '1': errors.append('%s %s estimate_match' % (item, prof))
        r = rate[item]
        est = int(r[RATE_COL[prof]])
        if int(row['estimate_bytes']) != est: errors.append('%s %s estimate field' % (item, prof))
        if actual != est: errors.append('%s %s actual!=estimate %d %d' % (item, prof, actual, est))
        if int(row['delta_bytes']) != actual - est: errors.append('%s %s delta' % (item, prof))
        qoi = int(r['qoi4'])
        expected_verdict = 'win' if actual < qoi else ('tie' if actual == qoi else 'loss')
        if row['verdict'] != expected_verdict or int(row['qoi4_bytes']) != qoi or int(row['margin_bytes']) != qoi - actual:
            errors.append('%s %s qoi verdict/margin' % (item, prof))
        if row['roundtrip_exact'] != '1' or row['roundtrip_auto_exact'] != '1' or row['modes_equal'] != '1' or row['layout_equal'] != '1':
            errors.append('%s %s roundtrip flag' % (item, prof))
        stats['struct_ok'] += 1
        stats[prof + '_bytes'] += actual
        stats[prof + '_wins'] += expected_verdict == 'win'
        stats[prof + '_ties'] += expected_verdict == 'tie'
        stats[prof + '_losses'] += expected_verdict == 'loss'
        by_kind[prof]['bytes'] += actual
        totals[prof] += actual
    # SHA list must contain exactly the same 595 files, each 3 columns consistent.
    sha_rows = list(csv.DictReader(open(RESULTS / 'streams_sha256.csv', newline='', encoding='utf-8')))
    if len(sha_rows) != 595: errors.append('streams_sha256 row count %d' % len(sha_rows))
    seen = set()
    for r in sha_rows:
        key = (r['item'], r['profile'])
        if key in seen: errors.append('duplicate sha row %s' % (key,))
        seen.add(key)
        if shas.get(key) != r['stream_sha256']: errors.append('sha list mismatch %s' % (key,))
        if r['flags'] != str(FLAGS[r['profile']]) or r['b'] != str(BITS[r['profile']]): errors.append('sha list flags/b %s' % (key,))
        if int(r['actual_bytes']) != totals_by_key(comps, key): errors.append('sha list bytes %s' % (key,))
    if len(seen) != 595: errors.append('sha list unique count %d' % len(seen))
    # Raw input inventory (size only here; hashes were computed when generated).
    raw_rows = list(csv.DictReader(open(RESULTS / 'raw_inputs.csv', newline='', encoding='utf-8')))
    if len(raw_rows) != 119: errors.append('raw_inputs rows %d' % len(raw_rows))
    for r in raw_rows:
        p = ROOT / r['raw_path']
        if not p.exists() or p.stat().st_size != int(r['raw_bytes']): errors.append('raw input %s' % r['item'])
    # Totals exactly equal the summary JSON and the stated target.
    s = json.load(open(RESULTS / 'summary.json', encoding='utf-8'))
    for prof, js in [('b6', s['formal']['b6']), ('b8', s['formal']['b8']), ('b10', s['formal']['b10'])]:
        if totals[prof] != js['actual_bytes'] or totals[prof] != js['estimate_bytes']: errors.append('summary totals %s' % prof)
        if stats[prof + '_wins'] != 119 or stats[prof + '_ties'] != 0 or stats[prof + '_losses'] != 0: errors.append('summary wins %s' % prof)
    if totals['base'] != s['baseline_0x04']['actual_bytes']: errors.append('summary baseline')
    if totals['no17b8'] != s['ablation_no17_256']['actual_bytes']: errors.append('summary ablation')
    targets = {'b6': 39550717, 'b8': 38428022, 'b10': 37933204}
    for prof, target in targets.items():
        if totals[prof] != target: errors.append('target mismatch %s %d != %d' % (prof, totals[prof], target))
    expected_groups = {
        'b6': (30670780, 8671162, 208775),
        'b8': (30582983, 7640489, 204550),
        'b10': (30401304, 7327583, 204317),
    }
    for prof, (go, gp, gs) in expected_groups.items():
        js = s['formal'][prof]['groups']
        if (js['old45']['actual_bytes'], js['primary61']['actual_bytes'], js['supplement13']['actual_bytes']) != (go, gp, gs):
            errors.append('group totals %s' % prof)
    out = dict(ok=not errors, errors=errors[:50], error_count=len(errors),
               rows=stats['rows'], struct_ok=stats['struct_ok'],
               totals={k: totals[k] for k in ('b6', 'b8', 'b10', 'base', 'no17b8')},
               wins={k: stats[k + '_wins'] for k in ('b6', 'b8', 'b10', 'base', 'no17b8')},
               losses={k: stats[k + '_losses'] for k in ('b6', 'b8', 'b10', 'base', 'no17b8')},
               note='Independent Python stdlib check of actual stream files, CRC, padding, ULEB/header, SHA list and rate/summary agreement.')
    print(json.dumps(out, ensure_ascii=False, indent=2))
    with open(RESULTS / 'independent_verify.json', 'w', encoding='utf-8') as f:
        json.dump(out, f, ensure_ascii=False, indent=2); f.write('\n')
    return 0 if not errors else 1


def totals_by_key(comps, key):
    for row in comps:
        if (row['item'], row['profile']) == key:
            return int(row['actual_bytes'])
    return None


if __name__ == '__main__':
    sys.exit(main())
