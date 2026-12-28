#!/usr/bin/env python3
# Independent flags cross-version probe (candidate vs old four-layout snapshots).
import json, subprocess, sys
from pathlib import Path
ROOT = Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
B = ROOT / 'bin/qoi-next-research/build-verify14'
V = ROOT / 'research/qoi-next/round14-verify'
EX = {0x00: (0, 0), 0x24: (1, 0), 0x01: (2, 0), 0x15: (3, 1), 0x41: (4, 0), 0x55: (5, 1), 0x81: (6, 0), 0x95: (7, 1)}
OLD = {0x00: (0, 0), 0x24: (1, 0), 0x01: (2, 0), 0x15: (3, 1)}
def run(binname, mode):
    p = subprocess.run([str(B / binname), mode], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
    return [line.split(',') for line in p.stdout.strip().splitlines()]
out = {}
for name, binname in [('candidate', 'myflags_cand'), ('c99ref12', 'myflags_c12'), ('copy799', 'myflags_copy799')]:
    hdr = run(binname, 'header')
    dec = run(binname, 'decode_hdr')
    enc = run(binname, 'encode_matrix')
    accepted = {}; err_hist = {}; decode_hist = {}; errors_ok = True
    for row in hdr:
        f = int(row[0]); r = int(row[1])
        if r == 0:
            accepted[f] = [int(row[2]), int(row[3]), int(row[4]), int(row[5]), int(row[6])]
        else:
            err_hist[str(r)] = err_hist.get(str(r), 0) + 1
            if r != 4: errors_ok = False
    for row in dec:
        f = int(row[0]); r = int(row[1])
        key = str(r); decode_hist[key] = decode_hist.get(key, 0) + 1
        if r == 0 or int(row[2]) != 1 or int(row[3]) != 1: errors_ok = False
    encmap = {}
    for row in enc:
        fmt, fl, r = int(row[0]), int(row[1]), int(row[2])
        encmap['%d/%d' % (fmt, fl)] = {'r': r, 'bytes': int(row[3])}
    out[name] = {
        'accepted_header': {'0x%02X' % k: v for k, v in sorted(accepted.items())},
        'accepted_count': len(accepted),
        'header_error_hist': err_hist,
        'decode_header_only_error_hist': decode_hist,
        'encode_matrix': encmap,
        'decode_failures_clean': errors_ok,
    }
out['expected_formal_8'] = {'0x%02X' % k: [1, 1, v[0], v[1], 7] for k, v in sorted(EX.items())}
out['candidate_exact_8'] = out['candidate']['accepted_count'] == 8 and set(int(k, 16) for k in out['candidate']['accepted_header']) == set(EX)
out['old_exact_4'] = all(out[n]['accepted_count'] == 4 and set(int(k, 16) for k in out[n]['accepted_header']) == set(OLD) for n in ('c99ref12', 'copy799'))
out['candidate_header_matches_expected'] = all(out['candidate']['accepted_header'].get('0x%02X' % k) == [1, 1, v[0], v[1], 7] for k, v in EX.items())
out['new4_old_reject_status'] = {n: {'0x%02X' % k: out[n]['accepted_header'].get('0x%02X' % k, 'ERR') for k in (0x41, 0x55, 0x81, 0x95)} for n in ('c99ref12', 'copy799')}
# header-only decode: accepted formats -> ERR_TRUNCATED(9); rejected -> ERR_FLAGS(4) for all three
out['decode_hdr_hist'] = {n: out[n]['decode_header_only_error_hist'] for n in ('candidate', 'c99ref12', 'copy799')}
(V / 'results/flags_independent.json').write_text(json.dumps(out, indent=2) + '\n', encoding='utf-8')
print(json.dumps({k: out[k] for k in ('candidate_exact_8', 'old_exact_4', 'candidate_header_matches_expected', 'new4_old_reject_status', 'decode_hdr_hist')}, indent=2))
for n in ('candidate', 'c99ref12', 'copy799'): print(n, 'header_err', out[n]['header_error_hist'])
