import sys, struct
sys.path.insert(0,'research/qoi-next/round10-verify/src')
import qna9_rgba_parser as P
# instrument by re-implementing GW8 first group decode and compare to raw
i='real_icon_ignore'
b=open(f'bin/qoi-next-research/round10-verify/ref-alpha9-rgba/{i}.qna9-rgba','rb').read()
pb=b[20:-12]
def bits(data,s,n):
    v=0
    for k in range(n): v|=((data[(s+k)>>3]>>((s+k)&7))&1)<<k
    return v
def unz(z): return (z>>1)^-(z&1)
left=[0,0,0,0]
cs=[bits(pb,1+3*c,3) for c in range(4)]; ws=[0 if x==0 else x+1 for x in cs]; print('codes',cs,'ws',ws)
pos=13; u=[[0]*8 for _ in range(4)]
for c in range(4):
    for k in range(8):
        u[c][k]=bits(pb,pos,ws[c]) if ws[c] else 0; pos+=ws[c]
raw=open('bin/qoi-next-research/build-alpha9/round3_alpha_rebuild/real_icon_ignore/rgba32.raw','rb').read()
for k in range(8):
    lv=left[:]
    for c in range(4): lv[c]=(left[c]+unz(u[c][k]))&255
    # lv is cumulative left updated per channel for this pixel
    tr,tg,tb,ta=lv; p=[(tr+tg)&255,tg,(tb+tg)&255,ta] if False else None
    print(k,'u',[u[c][k] for c in range(4)],'lv',lv)
    left=lv
print('raw first 8', [list(raw[4*k:4*k+4]) for k in range(8)])