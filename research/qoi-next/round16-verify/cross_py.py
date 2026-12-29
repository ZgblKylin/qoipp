#!/usr/bin/env python3
# Cross-check C-encoded QNC3 streams against the spec-derived Python decoder (qnc3_decode.py).
import glob, os, sys, importlib.util
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
spec = os.path.join(ROOT, 'qnc3-spec16', 'qnc3_decode.py')
specobj = importlib.util.spec_from_file_location('qnc3_decode', spec)
mod = importlib.util.module_from_spec(specobj); specobj.loader.exec_module(mod)
d = sys.argv[1]
can_ok = can_fail = 0; tol_ok = tol_fail = 0; mism = []
for q in sorted(glob.glob(os.path.join(d, 'c_*.qnc'))):
    rawp = q[:-4] + '.raw'
    data = open(q, 'rb').read(); want = open(rawp, 'rb').read()
    try:
        got = mod.decode(data)
    except Exception as e:
        can_fail += 1; mism.append((os.path.basename(q), 'REJECT:' + str(e))); continue
    if got != want: can_fail += 1; mism.append((os.path.basename(q), 'RAW-MISMATCH %d vs %d' % (len(got), len(want))))
    else: can_ok += 1
print('canonical C-encoded streams: python-decoded-ok=%d fail=%d' % (can_ok, can_fail))
for q in sorted(glob.glob(os.path.join(d, 't_*.qnc'))):
    data = open(q, 'rb').read(); rawp = q[:-4] + '.raw'
    name = os.path.basename(q); expect_reject = (name == 't_yuva_am3_esc_trunc.qnc')
    try:
        got = mod.decode(data)
        if expect_reject: tol_fail += 1; mism.append((name, 'ACCEPTED but C rejected'))
        elif os.path.exists(rawp):
            want = open(rawp, 'rb').read()
            if got != want: tol_fail += 1; mism.append((name, 'python raw differs from C raw'))
            else: tol_ok += 1
        else: tol_fail += 1; mism.append((name, 'missing C raw'))
    except Exception as e:
        if expect_reject: tol_ok += 1
        else: tol_fail += 1; mism.append((name, 'REJECT:' + str(e)))
print('tolerance streams: agree=%d disagree=%d' % (tol_ok, tol_fail))
for m in mism: print('  ', m[0], '->', m[1])
sys.exit(1 if mism else 0)