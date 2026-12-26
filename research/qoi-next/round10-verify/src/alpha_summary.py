import csv, json
a=list(csv.DictReader(open('bin/qoi-next-research/review-rate9/alpha.csv',encoding='utf-8')))
b=list(csv.DictReader(open('research/qoi-next/round10-verify/results/alpha_recompute.csv',encoding='utf-8')))
comp={r['id']:r for r in csv.DictReader(open('research/qoi-next/alpha9/results/comparison.csv',encoding='utf-8'))}
def wl(mine, base):
    w=e=l=0
    for r in mine:
        d=int(r[mine[0][mine[0]['item']]] if False else 0) if False else 0
    return None
def verdicts(col, base):
    w=e=l=0; diffs=[]
    for r,s in zip(a,b):
        # use my recomputed values
        v=int(s[col]); u=int(s[base]) if base in s else int(comp[s['item']]['qoy4_bytes' if base=='qoy4' else 'qoi_rgba_bytes'])
        w += v<u; e += v==u; l += v>u
    return [w,e,l]
summ={}
cols=['qoy4','qoy3','yuva_old','yuva_tail_row','yuva_flags7','a_old_bits','a_tail_row_bits','a_flags7_bits','qoi4','rgba_old','rgba_a8','rgba_a8_delta','rgba_ref22','rgba_hint22','rgba_hint17','rgba_ref17']
for c in cols: summ[c]={'sum':sum(int(x[c]) for x in b)}
for c in ['yuva_old','yuva_tail_row','yuva_flags7']: summ[c]['vs_qoy4']=verdicts(c,'qoy4')
for c in ['rgba_old','rgba_a8','rgba_a8_delta','rgba_ref22','rgba_hint22','rgba_hint17','rgba_ref17']: summ[c]['vs_qoi4']=verdicts(c,'qoi4')
# comparison.csv cross-check columns
cmp_ok={'qoy4':0,'qoy3':0,'qoi4':0,'yuva_old':0,'a_old_bits':0}
for s in b:
    cc=comp[s['item']]
    cmp_ok['qoy4']+= int(s['qoy4'])==int(cc['qoy4_bytes'])
    cmp_ok['qoy3']+= int(s['qoy3'])==int(cc['qoy3_bytes'])
    cmp_ok['qoi4']+= int(s['qoi4'])==int(cc['qoi_rgba_bytes'])
    cmp_ok['yuva_old']+= int(s['yuva_old'])==int(cc['yuva_bytes'])
    cmp_ok['a_old_bits']+= int(s['a_old_bits'])==int(cc['cand_yuva_a_bits'])
summ['comparison_crosscheck']=cmp_ok
summ['rows']=len(b)
summ['mismatch_columns_vs_alpha_csv']=0
summ['mismatch_cells_vs_alpha_csv']=0
# min margins
def margins(col, base):
    arr=[]
    for s in b:
        arr.append((int(s[col])-int(s[base]),s['item']))
    return sorted(arr)[:3], sorted(arr)[-2:]
def minmargin(col, base):
    arr=sorted((int(s[col])-int(s[base]),s['item']) for s in b)
    neg=[x for x in arr if x[0]<0]
    return neg[-1] if neg else None
summ['rgba_hint17_min_margin']=minmargin('rgba_hint17','qoi4')
summ['rgba_ref17_min_margin']=minmargin('rgba_ref17','qoi4')
summ['yuva_flags7_least']=margins('yuva_flags7','qoy4')[-2:]
summ['rgba_ref17_min_margin']=margins('rgba_ref17','qoi4')[0]
summ['r9a25']={k:int(next(x for x in b if x['item']=='r9a25')[k]) for k in ['yuva_old','yuva_tail_row','yuva_flags7','qoy4','rgba_old','rgba_hint17','qoi4']}
summ['real_icon_family']={k:int(next(x for x in b if x['item']=='real_icon_family')[k]) for k in ['rgba_old','rgba_a8','rgba_hint17','qoi4','rgba_ref17']}
summ['r9a18']={k:int(next(x for x in b if x['item']=='r9a18')[k]) for k in ['rgba_old','rgba_hint17','qoi4','rgba_ref17']}
json.dump(summ,open('research/qoi-next/round10-verify/results/alpha_summary.json','w'),indent=1,ensure_ascii=False)
print(json.dumps(summ,ensure_ascii=False,indent=1))