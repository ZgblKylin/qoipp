import csv
a={r['item']:r for r in csv.DictReader(open('bin/qoi-next-research/review-rate9/alpha.csv',encoding='utf-8'))}
b={r['item']:r for r in csv.DictReader(open('research/qoi-next/round10-verify/results/alpha_recompute.csv',encoding='utf-8'))}
def cb(bits): return (bits+7)//8
for key,a_col,b_col in [('rgba_old','rgba_old','bits_rgba_old'),('rgba_a8','rgba_a8','bits_rgba_a8'),('rgba_hint17','rgba_hint17','bits_rgba_hint17'),('yuva_old','yuva_old','bits_yuva_old'),('yuva_flags7','yuva_flags7','bits_yuva_flags7')]:
    n28=n32=0; other=[]
    for i in a:
        av=int(a[i][a_col]); bits=int(b[i][b_col]); mine=int(b[i][a_col])
        if av==28+cb(bits): n28+=1
        if av==32+cb(bits): n32+=1
        if av!=32+cb(bits): other.append((i,av,32+cb(bits),28+cb(bits),bits))
    print(key,'alpha==28+ceil(bits/8):',n28,' alpha==32+ceil:',n32,' other:',other[:8])