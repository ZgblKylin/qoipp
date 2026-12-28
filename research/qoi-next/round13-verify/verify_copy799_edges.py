#!/usr/bin/env python3
"""verify13: independent boundary/state/differential/negative tests for copy799."""
import csv, hashlib, json, os, random, re, subprocess as sp, sys
from pathlib import Path
ROOT = Path.cwd()
OUT = ROOT / 'bin/qoi-next-research/round13-verify/copy799'
WORK = OUT / 'edge-work'
WORK.mkdir(parents=True, exist_ok=True)
BASE = OUT / 'base798'
CAND = OUT / 'cand799'
assert BASE.exists() and CAND.exists()

def run(args):
    return sp.run([str(a) for a in args], capture_output=True, text=True)

def encode(exe, fmt, w, h, raw, stream):
    r = run([exe, 'encode', fmt, w, h, raw, stream])
    if r.returncode != 0: raise RuntimeError('encode failed '+r.stderr)
    return stream.read_bytes()

def decode(exe, stream, outraw, fmt=None):
    a = [exe, 'decode', stream, outraw] + ([fmt] if fmt else [])
    r = run(a)
    m = re.search(r'status=(-?\d+)', r.stderr)
    st = int(m.group(1)) if m else (0 if r.returncode == 0 else -999)
    return st, (outraw.read_bytes() if r.returncode == 0 else None)

def gen(w, h, ch, pattern, seed):
    rnd = random.Random(seed)
    b = bytearray(w*h*ch)
    def putpix(x, y, rgb, a=255):
        i = (y*w+x)*ch
        b[i:i+ch] = bytes([rgb[0], rgb[1], rgb[2], a][:ch])
    def group_const(x0, y, color):
        a = color[3] if len(color) > 3 else 255
        for x in range(x0, min(w, x0+8)): putpix(x, y, color, a)
    groups = (w+7)//8
    if pattern == 'const_rows':
        c = (37, 129, 211, 123)
        for y in range(h):
            for x in range(w): putpix(x, y, c, c[3])
    elif pattern == 'blocks_same':
        base = [tuple(rnd.randrange(256) for _ in range(4)) for _ in range(groups)]
        for y in range(h):
            for g in range(groups): group_const(g*8, y, base[g])
    elif pattern == 'prefix_runs':
        # row 0 all C; row 1 = C for first L groups then D; rows 2+: copy new row
        cols = [(20, 40, 60, 200), (200, 10, 90, 50), (1, 2, 3, 4), (255, 254, 0, 128)]
        for y in range(h):
            C = cols[min(y, len(cols)-1)]
            L = max(1, (groups * (y+1)) // max(2, h+1))
            D = cols[(y+1) % len(cols)]
            for g in range(groups):
                group_const(g*8, y, C if g < L else D)
    elif pattern == 'blocks_then_change':
        base = [tuple(rnd.randrange(256) for _ in range(4)) for _ in range(groups)]
        for y in range(h):
            for g in range(groups):
                if y == 0 or g % 4 != 3:
                    group_const(g*8, y, base[g])
                else:
                    c = tuple(rnd.randrange(256) for _ in range(4))
                    group_const(g*8, y, c)
    elif pattern == 'noise':
        for y in range(h):
            for x in range(w):
                putpix(x, y, (rnd.randrange(256), rnd.randrange(256), rnd.randrange(256)), rnd.randrange(256))
    elif pattern == 'noise_groups':
        for y in range(h):
            for g in range(groups):
                c = (rnd.randrange(256), rnd.randrange(256), rnd.randrange(256), rnd.randrange(256))
                group_const(g*8, y, c)
    elif pattern == 'tail':
        c = (77, 88, 99, 111)
        for y in range(h):
            for g in range(groups):
                if g*8+8 <= w: group_const(g*8, y, c)
            for x in range((w//8)*8, w):
                putpix(x, y, (rnd.randrange(256), rnd.randrange(256), rnd.randrange(256)), rnd.randrange(256))
    elif pattern == 'alpha_noise':
        for y in range(h):
            for g in range(groups):
                a = rnd.randrange(256)
                group_const(g*8, y, (12, 34, 56, a))
    else: raise ValueError(pattern)
    return bytes(b)

records = []
def one_case(tag, w, h, ch, pattern, seed):
    rawb = gen(w, h, ch, pattern, seed)
    raw = WORK / f'{tag}.raw'; s1 = WORK / f'{tag}.base.qnc'; s2 = WORK / f'{tag}.copy.qnc'
    raw.write_bytes(rawb)
    bb = encode(BASE, 'rgba' if ch == 4 else 'rgb', w, h, raw, s1)
    cb = encode(CAND, 'rgba' if ch == 4 else 'rgb', w, h, raw, s2)
    st1, out1 = decode(BASE, s2, WORK / f'{tag}.dec1.raw', 'rgba' if ch == 4 else 'rgb')
    st2, out2 = decode(CAND, s1, WORK / f'{tag}.dec2.raw', 'rgba' if ch == 4 else 'rgb')
    ok1 = st1 == 0 and out1 == rawb
    ok2 = st2 == 0 and out2 == rawb
    rec = dict(tag=tag, w=w, h=h, ch=ch, pattern=pattern, base=len(bb), copy=len(cb), saved=len(bb)-len(cb),
        decode_cand_by_798=int(ok1), decode_base_by_799=int(ok2),
        rgb_identical=(int(bb == cb) if ch == 3 else None))
    records.append(rec)
    return rec

def main():
    seed = 130013
    # A. width sweep, height 1/2/4, row-up and block patterns (RGBA)
    widths = [1,2,3,4,5,6,7,8,9,10,15,16,17,23,24,25,31,32,33,40,48,56,63,64,65,255,256,257,2040,2047,2048,2056,4096,8191,8192,12280,12287,12288,12289,12296,16384]
    n=0
    for w in widths:
        for h in [1,2,4]:
            for pat in ['const_rows','blocks_same']:
                n+=1; one_case(f'a{n:04d}', w, h, 4, pat, seed+n)
    # B. focused pattern matrix at small/limit widths, heights 2/5/9
    for w in [8,16,24,32,40,64,2048,2056,12288,12296]:
        for h in [2,5,9]:
            for pat in ['prefix_runs','blocks_then_change','noise','noise_groups','tail','alpha_noise']:
                n+=1; one_case(f'b{n:04d}', w, h, 4, pat, seed+n)
    # C. RGB must be byte-identical (copy path is RGBA-only)
    for w in [1,7,8,16,24,32,64,255,2048,12288,12296]:
        for h in [2,4]:
            for pat in ['const_rows','blocks_same','prefix_runs','tail']:
                n+=1; one_case(f'c{n:04d}', w, h, 3, pat, seed+n+100000)
    # D. seeded differential fuzz
    rnd = random.Random(seed ^ 0x5a5a)
    patterns = ['const_rows','blocks_same','prefix_runs','blocks_then_change','noise','noise_groups','tail','alpha_noise']
    for i in range(180):
        w = rnd.choice([rnd.randrange(1, 260), rnd.choice([2040,2048,2056,12287,12288,12289,12296])])
        h = rnd.randrange(1, 10)
        ch = rnd.choice([4,4,4,3])
        n+=1; one_case(f'd{n:04d}', w, h, ch, rnd.choice(patterns), seed+n)
    # E. I420/YUVA unaffected check (bytes must equal baseline)
    fmt_cases=[]
    for i in range(12):
        w = [1,2,3,7,8,15,16,63,64,255,256,257][i]; h = [1,2,3,5,2,4,1,3,2,1,2,3][i]
        for fmt in ['i420','yuva']:
            cw=(w+1)//2; ch2=(h+1)//2
            if fmt == 'i420': sz = w*h + 2*cw*ch2; rawname='i420'
            else: sz = 2*w*h + 2*cw*ch2; rawname='yuva'
            rawb = bytes(random.Random(seed+i).randrange(256) for _ in range(sz))
            raw = WORK/f'e{i}_{fmt}.raw'; raw.write_bytes(rawb)
            s1=WORK/f'e{i}_{fmt}.base.qnc'; s2=WORK/f'e{i}_{fmt}.copy.qnc'
            bb=encode(BASE,fmt,w,h,raw,s1); cb=encode(CAND,fmt,w,h,raw,s2)
            st1,out1=decode(BASE,s2,WORK/f'e{i}_{fmt}.d1.raw'); st2,out2=decode(CAND,s1,WORK/f'e{i}_{fmt}.d2.raw')
            fmt_cases.append(dict(w=w,h=h,fmt=fmt,base=len(bb),copy=len(cb),identical=int(bb==cb),dec1=int(st1==0 and out1==rawb),dec2=int(st2==0 and out2==rawb)))
    # F. negative tests on a small valid RGBA candidate stream
    smallraw=WORK/'neg_small.raw'; smallraw.write_bytes(gen(8,8,4,'noise_groups',4242))
    valid=encode(CAND,'rgba',8,8,smallraw,WORK/'neg_valid.qnc')
    neg=[]
    def test_stream(name, data, want=None):
        sp1=WORK/'neg_tmp.qnc'; sp1.write_bytes(data)
        stb,_=decode(BASE,sp1,WORK/'neg_b.raw',want)
        stc,_=decode(CAND,sp1,WORK/'neg_c.raw',want)
        neg.append(dict(name=name,len=len(data),base_status=stb,cand_status=stc,equal=int(stb==stc),both_fail=int(stb!=0 and stc!=0)))
        return stb,stc
    for L in range(0,len(valid)): test_stream(f'trunc{L}',valid[:L])
    for idx in range(len(valid)):
        for bit in ([0x01,0x80] if idx<8 else [0x01,0xff]):
            b=bytearray(valid); b[idx]^=bit; test_stream(f'flip{idx}_{bit:02x}',bytes(b))
    test_stream('trail1',valid+b'\x00'); test_stream('trail3',valid+b'ABC')
    flags_success=[]
    for f in range(256):
        b=bytearray(valid); b[4]=f; stb,stc=test_stream(f'flags{f:02x}',bytes(b))
        if stb==0 or stc==0: flags_success.append((f,stb,stc))
    for fmt in ['rgb','rgba','i420','yuva']: test_stream('want_'+fmt,valid,fmt)
    def uleb(n):
        out=bytearray()
        while True:
            x=n&0x7f; n>>=7
            if n: out.append(x|0x80)
            else: out.append(x); return bytes(out)
    for name,w,h in [('zero_w',0,8),('zero_h',8,0),('big_w',65537,8),('big_h',8,65537)]:
        test_stream(name,b'QNC2'+bytes([0x24])+uleb(w)+uleb(h)+b'\x00\x00\x00\x00')
    for L in range(0,8): test_stream(f'hdr_trunc{L}',valid[:L])
    summary = dict(cases=len(records),
        min_saved=min(r['saved'] for r in records if r['ch']==4),
        max_saved=max(r['saved'] for r in records if r['ch']==4),
        any_rgba_larger=[r for r in records if r['ch']==4 and r['saved']<0],
        any_decode_fail=[r for r in records if not (r['decode_cand_by_798'] and r['decode_base_by_799'])],
        rgb_nonidentical=[r for r in records if r['ch']==3 and not r['rgb_identical']],
        rgb_cases=sum(1 for r in records if r['ch']==3),
        format_cases=fmt_cases,
        neg_total=len(neg), neg_too=[x for x in neg if not x['both_fail']],
        neg_status_mismatch=[x for x in neg if not x['equal']],
        flags_success=flags_success,
        copy_smaller_count=sum(1 for r in records if r['ch']==4 and r['saved']>0),
        copy_equal_count=sum(1 for r in records if r['ch']==4 and r['saved']==0),
        width_limit_checks=[r for r in records if r['w'] in (12287,12288,12289,12296) and r['pattern']=='const_rows' and r['h']==2][:40])
    (OUT/'edges_summary.json').write_text(json.dumps(summary,indent=2),encoding='utf-8')
    with open(OUT/'edges_cases.csv','w',newline='',encoding='utf-8') as f:
        wtr=csv.DictWriter(f,fieldnames=list(records[0].keys())); wtr.writeheader(); wtr.writerows(records)
    with open(OUT/'neg_cases.csv','w',newline='',encoding='utf-8') as f:
        wtr=csv.DictWriter(f,fieldnames=list(neg[0].keys())); wtr.writeheader(); wtr.writerows(neg)
    print(json.dumps({k:v for k,v in summary.items() if k not in ('format_cases','width_limit_checks','flags_success')},indent=2))
    print('flags_success_n',len(flags_success),flags_success[:10])
    print('format_cases',fmt_cases)
    print('limit_samples',[(r['w'],r['h'],r['pattern'],r['base'],r['copy'],r['saved']) for r in summary['width_limit_checks']])

if __name__ == '__main__': main()
