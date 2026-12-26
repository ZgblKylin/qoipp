import csv, sys
a=list(csv.DictReader(open('bin/qoi-next-research/review-rate9/alpha.csv',encoding='utf-8')))
b=list(csv.DictReader(open('research/qoi-next/round10-verify/results/alpha_recompute.csv',encoding='utf-8')))
print(len(a),len(b))
cols=[k for k in a[0] if k not in ('item','w','h')]
for k in cols:
    mis=[(r['item'],r[k],s[k]) for r,s in zip(a,b) if r['item']==s['item'] and r[k]!=s[k]]
    sa=sum(int(r[k]) for r in a); sb=sum(int(s[k]) for s in b)
    print(k, 'mismatch', len(mis), 'sum alpha', sa, 'sum mine', sb, 'diff', sb-sa, mis[:6])