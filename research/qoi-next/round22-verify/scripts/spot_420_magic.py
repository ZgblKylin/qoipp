import ctypes, csv, sys
from pathlib import Path
ROOT = Path('.')
B = ROOT / 'bin/qoi-next-research/build-verify22'
P = ROOT / 'research/qoi-next'

lib_ref = ctypes.CDLL(str(B / 'plugins/ref21yuv.so'))
lib_exp = ctypes.CDLL(str(B / 'plugins/exp19yuv.so'))
for lib in (lib_ref, lib_exp):
    lib.p14_encode.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_int, ctypes.POINTER(ctypes.c_void_p), ctypes.POINTER(ctypes.c_size_t)]
    lib.p14_encode.restype = ctypes.c_int
    lib.p14_free.argtypes = [ctypes.c_void_p]
    lib.p14_free.restype = None
    lib.p14_name.restype = ctypes.c_char_p

print('plugins:', lib_ref.p14_name(), lib_exp.p14_name())
checks = 0
problems = []
for suite, mf, fmt in [
    ('i420_full320', P / 'perf14/manifests/i420_full320.tsv', 2),
    ('yuva_full119', P / 'perf14/manifests/yuva_full119.tsv', 3),
    ('i420_strat', P / 'perf14/manifests/i420_strat.tsv', 2),
]:
    rows = list(csv.DictReader(mf.open(encoding='utf-8', newline=''), delimiter='\t'))[:3]
    for r in rows:
        raw = (ROOT / r['raw_path']).read_bytes()
        assert len(raw) == int(r['raw_bytes'])
        w, h = int(r['width']), int(r['height'])
        outs = []
        for lib, name in ((lib_ref, 'ref21'), (lib_exp, 'exp19')):
            op = ctypes.c_void_p(); on = ctypes.c_size_t()
            buf = ctypes.create_string_buffer(raw, len(raw))
            rc = lib.p14_encode(ctypes.cast(buf, ctypes.c_void_p), len(raw), w, h, fmt, ctypes.byref(op), ctypes.byref(on))
            if rc != 0:
                problems.append((suite, r['id'], name, 'rc', rc)); outs.append(None); continue
            data = ctypes.string_at(op.value, on.value)
            lib.p14_free(op)
            outs.append(data)
        if outs[0] is None or outs[1] is None:
            continue
        a, b = outs
        checks += 1
        ok = len(a) == len(b) and a[:4] == b'QNC4' and b[:4] == b'QNC3' and a[4:] == b[4:]
        print(f'{suite}/{r["id"]}: len={len(a)} ref_magic={a[:4]} exp_magic={b[:4]} len_equal={len(a)==len(b)} payload_equal={a[4:]==b[4:]}')
        if not ok:
            problems.append((suite, r['id'], 'mismatch'))
print('checked', checks, 'items; problems:', problems if problems else 'NONE')
sys.exit(1 if problems else 0)
