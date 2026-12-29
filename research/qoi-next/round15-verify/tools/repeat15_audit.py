#!/usr/bin/env python3
"""verify15 independent audit of repeat15 ledger: genuine streams, parser roundtrip, arithmetic."""
import csv, hashlib, json, subprocess, sys
from pathlib import Path
ROOT = Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
REP = ROOT/'research/qoi-next/repeat15'
BUILD = ROOT/'bin/qoi-next-research/build-repeat15'
OUT = ROOT/'research/qoi-next/round15-verify/results'
sys.path.insert(0, str(ROOT/'research/qoi-next/round14-alpha/scripts'))
import alpha_ledger as A
CLI = ROOT/'bin/qoi-next-research/build-verify15/bin15/qnref'
def sha(b): return hashlib.sha256(b).hexdigest()
items = list(csv.DictReader((ROOT/'bin/qoi-next-research/build-alpha14/items.tsv').open(), delimiter='\t'))
summary = {r['id']: r for r in csv.DictReader((REP/'results'/'scheme_summary.csv').open())}
audit = {'items': [], 'problems': []}
tmp = ROOT/'bin/qoi-next-research/build-verify15/repeat_tmp'; tmp.mkdir(parents=True, exist_ok=True)
for it in items:
    iid = it['id']; w = int(it['width']); h = int(it['height'])
    raw = (ROOT/it['yuva_raw']).read_bytes()
    if sha(raw) != it['yuva_sha256']: audit['problems'].append([iid, 'raw sha'])
    sp = BUILD/'streams'/(iid + '.yuva.qnc')
    stream = sp.read_bytes()
    if len(stream) != int(it['yuva_expected_bytes']): audit['problems'].append([iid, 'stream bytes'])
    if sha(stream) != it['yuva_expected_sha256']: audit['problems'].append([iid, 'stream sha'])
    out = tmp/(iid + '.qnc')
    rc = subprocess.run([str(CLI), 'encode', 'yuva', str(w), str(h), str(ROOT/it['yuva_raw']), str(out)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode
    reenc_ok = rc == 0 and out.read_bytes() == stream
    if not reenc_ok: audit['problems'].append([iid, 'reencode mismatch rc', rc])
    out.unlink(missing_ok=True)
    L = A.analyze_stream_detailed(stream, raw)
    rt = (L['raw'] == raw)
    if not rt: audit['problems'].append([iid, 'ledger raw roundtrip'])
    def plane_upper(pname):
        zb = sum(t['bits'] for t in L['tokens'] if t['plane'] == pname)
        tl = sum(b['bits'] for b in L['blocks'] if b['plane'] == pname and b['kind'] == 'legacy_left' and b.get('tag') == 0)
        tu = sum(b['bits'] for b in L['blocks'] if b['plane'] == pname and b['kind'] == 'legacy_up' and b.get('tag') == 0)
        return zb, tl, tu
    zbl = sum(plane_upper(p)[0] for p in 'YUVA')
    tlb = sum(plane_upper(p)[1] for p in 'YUVA')
    tub = sum(plane_upper(p)[2] for p in 'YUVA')
    upper = zbl + tlb + tub
    row = summary.get(iid)
    rec_upper = float(row['repeat_upper_bits']) if row and row['repeat_upper_bits'] else None
    upper_ok = rec_upper is not None and abs(rec_upper - upper) < 1e-6
    if not upper_ok: audit['problems'].append([iid, 'repeat_upper mismatch', upper, rec_upper])
    audit['items'].append({'id': iid, 'stream_bytes': len(stream), 'stream_sha_ok': sha(stream) == it['yuva_expected_sha256'],
                          'reencode_ref15_byte_equal': reenc_ok, 'ledger_roundtrip': rt,
                          'repeat_upper_bits': upper, 'repeat_upper_bytes': upper/8, 'summary_upper_bits': rec_upper})
bb = list(csv.DictReader((REP/'results'/'bear_breakdown.csv').open()))
audit['bear_breakdown'] = {'planes': [r['plane'] for r in bb], 'cols': list(bb[0].keys()),
    's2b_saved_bits_sum': sum(float(r['s2b_saved']) for r in bb)}
audit['scheme_summary_bear'] = {k: summary['r13n00'].get(k) for k in ['bytes','qoy4_bytes','delta_bytes','repeat_upper_bits','repeat_upper_bytes','s2a_saved_bytes','s2b_saved_bytes','s2b_s3_saved_bytes','s3_merged_rects']}
audit['audit_json_checks'] = json.loads((REP/'results'/'audit.json').read_text())['checks']
audit['items_count'] = len(audit['items'])
(OUT/'repeat15_audit.json').write_text(json.dumps(audit, indent=2))
print('items', len(audit['items']), 'problems', len(audit['problems']))
for p in audit['problems'][:20]: print('PROBLEM', p)
print('bear s2b bits sum', audit['bear_breakdown']['s2b_saved_bits_sum'])
print(json.dumps(audit['scheme_summary_bear'], indent=1))
print('bear coverage vs delta:', float(summary['r13n00']['s2b_s3_saved_bytes']) - float(summary['r13n00']['delta_bytes']))
