import csv
a={r['item']:r for r in csv.DictReader(open('bin/qoi-next-research/review-rate9/alpha.csv',encoding='utf-8'))}
b={r['item']:r for r in csv.DictReader(open('research/qoi-next/round10-verify/results/alpha_recompute.csv',encoding='utf-8'))}
for k in ['rgba_old','rgba_a8','rgba_a8_delta','rgba_ref22','rgba_hint22','rgba_hint17','rgba_ref17']:
    print('==',k)
    out=[]
    for i in a:
        d=int(b[i][k])-int(a[i][k])
        if d: out.append((i,d,a[i][k],b[i][k],a[i]['w'],a[i]['h']))
    print(out)