#!/usr/bin/env python3
"""verify15: independent in-process byte equivalence of engineering/candidate headers vs c99ref15."""
import argparse, csv, ctypes as ct, hashlib, json, sys, time
from pathlib import Path
ROOT = Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
sys.path.insert(0, str(ROOT/'research/qoi-next/round15-verify/tools'))
from ref15_equiv import load_items, fmtname
OUT = ROOT/'research/qoi-next/round15-verify/results'

def load_lib(path):
    lib = ct.CDLL(str(path))
    lib.w15_encode.argtypes = [ct.c_char_p, ct.c_size_t, ct.c_uint, ct.c_uint, ct.c_uint,
                               ct.POINTER(ct.c_void_p), ct.POINTER(ct.c_size_t)]
    lib.w15_encode.restype = ct.c_int
    lib.w15_decode.argtypes = [ct.c_char_p, ct.c_size_t, ct.POINTER(ct.c_void_p), ct.POINTER(ct.c_size_t), ct.POINTER(ct.c_uint)]
    lib.w15_decode.restype = ct.c_int
    lib.w15_free.argtypes = [ct.c_void_p]
    return lib

def enc(lib, raw, fmt, w, h):
    out = ct.c_void_p(); n = ct.c_size_t()
    rc = lib.w15_encode(raw, len(raw), fmt, w, h, ct.byref(out), ct.byref(n))
    if rc != 0: return rc, None
    b = ct.string_at(out, n.value); lib.w15_free(out)
    return rc, b

def dec(lib, stream):
    out = ct.c_void_p(); n = ct.c_size_t(); fmt = ct.c_uint()
    rc = lib.w15_decode(stream, len(stream), ct.byref(out), ct.byref(n), ct.byref(fmt))
    if rc != 0: return rc, None, None
    b = ct.string_at(out, n.value); lib.w15_free(out)
    return rc, b, fmt.value

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--ref', default=str(ROOT/'bin/qoi-next-research/build-verify15/lib_ref15.so'))
    ap.add_argument('--cand', default=str(ROOT/'bin/qoi-next-research/build-verify15/lib_eng15.so'))
    ap.add_argument('--cand-label', default='eng15')
    ap.add_argument('--tag', default='eng15')
    ap.add_argument('--groups', default='fixed29,old646')
    a = ap.parse_args()
    ref = load_lib(a.ref); cand = load_lib(a.cand)
    groups = set(a.groups.split(','))
    items = [it for it in load_items() if it['group'] in groups]
    t0 = time.time(); fails = []; counts = {}; rows = []
    for i, it in enumerate(items):
        ck = {}
        try:
            rawp = Path(it['raw']) if it['raw'] else None
            if rawp is None or not rawp.exists(): raise RuntimeError('raw missing')
            raw = rawp.read_bytes()
            needsha = it.get('raw_sha') or (it.get('rec') or {}).get('raw_sha')
            if needsha: ck['raw_sha'] = hashlib.sha256(raw).hexdigest() == needsha
            fmt = it['fmt']; w = it['w']; h = it['h']
            rc1, s1 = enc(ref, raw, fmt, w, h)
            rc2, s2 = enc(cand, raw, fmt, w, h)
            ck['enc_ok'] = rc1 == 0 and rc2 == 0
            if s1 is not None and s2 is not None:
                ck['bytes_equal'] = s1 == s2
                ck['len'] = len(s1)
                d1, o1, f1 = dec(ref, s1)
                d2, o2, f2 = dec(cand, s1)
                ck['dec_ref_rt'] = d1 == 0 and o1 == raw
                ck['dec_cand_rt'] = d2 == 0 and o2 == raw
                ck['dec_cand_fmt'] = f2 == fmt
            ok = all(ck.values())
            if not ok and not ck.get('bytes_equal', False):
                ck['err'] = 'bytes differ'
        except Exception as ex:
            ok = False; ck['error'] = str(ex)
        key = (it['group'], it['sub'])
        counts.setdefault(key, [0, 0]); counts[key][0] += 1; counts[key][1] += 1 if ok else 0
        if not ok: fails.append({'group': it['group'], 'sub': it['sub'], 'id': it['id'], 'checks': ck})
        rows.append({'group': it['group'], 'sub': it['sub'], 'id': it['id'], 'fmt': it['fmt'], 'w': it['w'], 'h': it['h'], 'ok': ok})
        if (i + 1) % 100 == 0: print('progress', i + 1, '/', len(items), 'fails', len(fails), flush=True)
    summary = {'candidate_label': a.cand_label, 'candidate_lib': a.cand, 'reference_lib': a.ref,
               'items': len(items), 'groups': {f'{k[0]}/{k[1]}': {'total': v[0], 'ok': v[1]} for k, v in counts.items()},
               'fails': fails, 'elapsed_s': round(time.time() - t0, 2)}
    (OUT/f'equiv_{a.tag}.json').write_text(json.dumps(summary, indent=2))
    with (OUT/f'equiv_{a.tag}.csv').open('w', newline='') as f:
        wr = csv.DictWriter(f, fieldnames=['group','sub','id','fmt','w','h','ok']); wr.writeheader(); wr.writerows(rows)
    print(json.dumps({k: summary[k] for k in ['items', 'groups', 'elapsed_s']}, indent=2))
    print('FAILS', len(fails)); [print(x) for x in fails[:10]]
    return 1 if fails else 0

if __name__ == '__main__':
    sys.exit(main())
