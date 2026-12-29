import os, json, csv
W='/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/wide16'
for f in ['results/raw/verify_i420.tsv','results/wide_i420.csv']:
    p=os.path.join(W,f); print('===',f,os.path.getsize(p)); lines=open(p,encoding='utf-8',errors='replace').read().splitlines(); print(lines[0]); print(lines[1] if len(lines)>1 else '')
d=json.load(open(os.path.join(W,'results/wide_i420.json'))); print('json keys', list(d.keys())); print(str(d)[:500])