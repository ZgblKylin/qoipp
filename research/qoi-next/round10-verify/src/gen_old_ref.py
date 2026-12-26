#!/usr/bin/env python3
# Differential diagnosis helper: run the untouched old alpha9 CLI (built into our ignored build dir)
# to obtain reference QNA9 v1 RGBA streams and diff them against the independent oracle streams.
import csv, os, subprocess, sys, hashlib
root=os.getcwd()
tsv='bin/qoi-next-research/build-alpha9/review9.tsv'
tool='bin/qoi-next-research/round10-verify/build/alpha9_tool_ref'
out='bin/qoi-next-research/round10-verify/ref-alpha9-rgba'
os.makedirs(out,exist_ok=True)
rows=list(csv.DictReader(open(tsv,encoding='utf-8'),delimiter='\t'))
for r in rows:
    dst=f"{out}/{r['id']}.qna9-rgba"
    if not os.path.exists(dst):
        subprocess.run([tool,'encode','--layout','rgba32','--width',r['width'],'--height',r['height'],'--raw',r['rgba32'],'--stream',dst],check=True,stdout=subprocess.DEVNULL)
a={x['item']:x for x in csv.DictReader(open('bin/qoi-next-research/review-rate9/alpha.csv',encoding='utf-8'))}
comp={x['id']:x for x in csv.DictReader(open('research/qoi-next/alpha9/results/comparison.csv',encoding='utf-8'))}
ok=0; bad=[]
for r in rows:
    i=r['id']; ref=open(f"{out}/{i}.qna9-rgba",'rb').read(); h=hashlib.sha256(ref).hexdigest()
    good = len(ref)==int(a[i]['rgba_old']) and h==comp[i]['rgba32_sha256']
    ok+=good
    if not good: bad.append((i,len(ref),a[i]['rgba_old'],h,comp[i]['rgba32_sha256']))
print('alpha9_ref_rgba_vs_alpha_csv_and_comparison ok',ok,'bad',len(bad),bad[:3])