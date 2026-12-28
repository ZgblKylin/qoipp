import subprocess as sp, sys, os, random
from pathlib import Path
sys.path.insert(0,'research/qoi-next/round13-verify')
import spec_decoder13 as sd
ROOT=Path.cwd(); QN=ROOT/'bin/qoi-next-research/round13-verify/copy799/base798'
OUT=ROOT/'bin/qoi-next-research/round13-verify/spec13'; OUT.mkdir(parents=True,exist_ok=True)
def test(name,w,h,ch,pattern):
    raw=bytearray(w*h*ch); rnd=random.Random(1)
    for y in range(h):
        for x in range(w):
            i=(y*w+x)*ch
            if pattern=='const': px=(10,20,30,40)
            elif pattern=='row': px=((x*7)&255,(x*3)&255,(y*5)&255,(x+y)&255)
            elif pattern=='rand': px=tuple(rnd.randrange(256) for _ in range(4))
            raw[i:i+ch]=bytes(px[:ch])
    rp=OUT/(name+'.raw'); spth=OUT/(name+'.qnc'); rp.write_bytes(raw)
    r=sp.run([str(QN),'encode','rgba' if ch==4 else 'rgb',str(w),str(h),str(rp),str(spth)],capture_output=True,text=True)
    data=spth.read_bytes()
    try:
        d=sd.decode_rgb_rgba(data); print(name,'OK',d['raw']==bytes(raw),'bits',d['payload_bits'])
    except Exception as e:
        import traceback; print(name,'ERR',e); traceback.print_exc(limit=3)
for pat in ['const','row','rand']:
    for ch in [4,3]:
        test(f't_{pat}_{ch}_8x8',8,8,ch,pat)
        test(f't_{pat}_{ch}_16x4',16,4,ch,pat)
        test(f't_{pat}_{ch}_24x4',24,4,ch,pat)
