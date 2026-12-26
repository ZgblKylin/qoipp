import csv,struct
rows={r['id']:r for r in csv.DictReader(open('bin/qoi-next-research/build-alpha9/review9.tsv',encoding='utf-8'),delimiter='\t')}
r=rows['real_ui_card_paused']; w=int(r['width']); h=int(r['height']); raw=open(r['rgba32'],'rb').read()
y=174
def px(x): return list(raw[4*(y*w+x):4*(y*w+x)+4])
print('row174 pixels 24..40:')
for x in range(24,41): print(x,px(x))
a=open('bin/qoi-next-research/round10-verify/streams-old/real_ui_card_paused.qna9-rgba','rb').read(); b=open('bin/qoi-next-research/round10-verify/ref-alpha9-rgba/real_ui_card_paused.qna9-rgba','rb').read()
pa=a[20:-12]; pb=b[20:-12]
def bits(data,s,n):
    v=0
    for k in range(n): v|=((data[(s+k)>>3]>>((s+k)&7))&1)<<k
    return v
print('ref bits at 519114:', ''.join(str((pb[(519114+k)>>3]>>((519114+k)&7))&1) for k in range(40)))
print('mine bits at 519114:', ''.join(str((pa[(519114+k)>>3]>>((519114+k)&7))&1) for k in range(40)))
print('prefix mine/ref', bits(pa,519114,1), bits(pb,519114,1),'ref codes',[bits(pb,519114+1+3*c,3) for c in range(4)])