#!/usr/bin/env python3
"""verify15: in-process eng15-vs-ref15 check on gate holdouts + new4 derived sets."""
import csv, hashlib, json, sys, time
from pathlib import Path
ROOT = Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
sys.path.insert(0, str(ROOT/'research/qoi-next/round15-verify/tools'))
from equiv_eng15 import load_lib, enc, dec
OUT = ROOT/'research/qoi-next/round15-verify/results'
def rd(p):
    return list(csv.DictReader(open(p, encoding='utf-8', newline=''), delimiter='\t'))
ref = load_lib(ROOT/'bin/qoi-next-research/build-verify15/lib_ref15.so')
eng = load_lib(ROOT/'bin/qoi-next-research/build-verify15/lib_eng15.so')
sets = []
for f in ['hold_newdata14_rgba','hold_newdata14_yuva','hold_bear_rgba','hold_bear_i420','hold_bear_yuva']:
    sets.append(('gate15', f, ROOT/'research/qoi-next/gate15/manifests'/(f+'.tsv')))
for f in ['new4_rgba','new4_i420','new4_yuva']:
    p = ROOT/'research/qoi-next/perf14/manifests'/(f+'.tsv')
    if p.exists(): sets.append(('perf14', f, p))
    else: print('MISSING manifest', p)
fmtmap = {'rgb24':0,'rgb':0,'rgba32':1,'rgba':1,'i420':2,'yuva420p':3}
res = []; fails = []; t0 = time.time()
for src, name, p in sets:
    rows = rd(p)
    okc = 0
    for r in rows:
        fmt = fmtmap[r['layout']]; w = int(r['width']); h = int(r['height'])
        raw = (ROOT/r['raw_path']).read_bytes()
        ck = {}
        ck['raw_sha'] = hashlib.sha256(raw).hexdigest() == r['raw_sha256'] if r.get('raw_sha256') else True
        rc1, s1 = enc(ref, raw, fmt, w, h); rc2, s2 = enc(eng, raw, fmt, w, h)
        ck['enc_ok'] = rc1 == 0 and rc2 == 0
        ck['bytes_equal'] = (s1 == s2) if (s1 and s2) else False
        d1, o1, f1 = dec(ref, s1); d2, o2, f2 = dec(eng, s1)
        ck['dec_ref_rt'] = d1 == 0 and o1 == raw
        ck['dec_eng_rt'] = d2 == 0 and o2 == raw
        ok = all(ck.values()); okc += ok
        if not ok: fails.append({'set': name, 'id': r['id'], 'checks': ck})
    res.append({'source': src, 'set': name, 'items': len(rows), 'ok': okc})
out = {'sets': res, 'fails': fails, 'elapsed_s': round(time.time()-t0, 2)}
(OUT/'equiv_eng15_holdouts.json').write_text(json.dumps(out, indent=2))
print(json.dumps(out, indent=1))
sys.exit(1 if fails else 0)
