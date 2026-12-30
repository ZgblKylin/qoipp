from pathlib import Path
import hashlib
files = [Path("research/qoi-next/release22/ext_yuv/qoi_yuv.h"), Path("research/qoi-next/exp23_yuv444/qoi_yuv444_exp.h")]
def block_extract(p):
    t = p.read_text()
    a = t.index("#define QN_LO")
    b = t.index("/* Alpha subheader encoder.")
    return t[a:b]
res = []
for p in files:
    x = block_extract(p)
    res.append(hashlib.sha256(x.encode()).hexdigest())
    print(p.name, len(x), res[-1])
print("BLOCK_CODE_IDENTICAL", res[0] == res[1])
