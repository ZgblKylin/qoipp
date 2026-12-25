import csv, statistics
acc=list(csv.DictReader(open('research/qoi-next/geometry/results/round_acceptance.csv')))
cmp=list(csv.DictReader(open('research/qoi-next/geometry/results/round_compare.csv')))
def f(r,k): return float(r[k]) if r.get(k) not in (None,'') else None
sp=[f(r,'speedup') for r in acc]; aft=[f(r,'after_mpps')/1000 for r in acc]; bef=[f(r,'before_mpps')/1000 for r in acc]; vc=[f(r,'after_vs_ctrl') for r in acc]
print('odd n',len(acc))
for nm,vals in [('speedup',sp),('before_G',bef),('after_G',aft),('after_vs_ctrl',vc),('p95_before',[f(r,'before_p95_ms') for r in acc]),('p95_after',[f(r,'after_p95_ms') for r in acc])]:
    print(nm,'min %.4f med %.4f max %.4f'%(min(vals),statistics.median(vals),max(vals)))
print('low after/ctrl <0.95:',[(r['odd_id'],r['layout'],r['policy'],round(f(r,'after_vs_ctrl'),3)) for r in acc if f(r,'after_vs_ctrl')<0.95])
print('speedup<3:',[(r['odd_id'],r['layout'],r['policy'],round(f(r,'speedup'),2)) for r in acc if f(r,'speedup')<3])
for nm,num,den in (('instr_ratio','after_instr','before_instr'),('branches_ratio','after_branches','before_branches'),('misses_ratio','after_misses','before_misses'),('p95_ratio','after_p95_ms','before_p95_ms')):
    vals=[f(r,num)/f(r,den) for r in acc if f(r,num) is not None and f(r,den)]
    print(nm,'min %.3f med %.3f max %.3f'%(min(vals),statistics.median(vals),max(vals)))
print('instr before range', min(f(r,'before_instr') for r in acc), max(f(r,'before_instr') for r in acc), 'after', min(f(r,'after_instr') for r in acc), max(f(r,'after_instr') for r in acc))
print('branches before range', min(f(r,'before_branches') for r in acc), max(f(r,'before_branches') for r in acc), 'after', min(f(r,'after_branches') for r in acc), max(f(r,'after_branches') for r in acc))
print('misses before range', min(f(r,'before_misses') for r in acc), max(f(r,'before_misses') for r in acc), 'after', min(f(r,'after_misses') for r in acc), max(f(r,'after_misses') for r in acc))
m={'real_ribbon_oddw':'ctrl_ribbon_oddw_3838x2400','real_ribbon_oddh':'ctrl_ribbon_oddh_3840x2400','real_paper_grey_oddw':'ctrl_paper_oddw_3840x2400','real_silk_dark':'ctrl_silk_dark_2736x1538','real_silk_light':'ctrl_silk_light_2736x1538','real_shot_game_character':'ctrl_shot_890x800'}
for name in m:
    rows=[r for r in cmp if r['id']==name]
    vals=[]
    for r in rows:
        c=[x for x in cmp if x['id']==m[name] and x['layout']==r['layout'] and x['policy']==r['policy']][0]
        vals.append(round(f(r,'after_mpps_med')/f(c,'after_mpps_med'),3))
    print(name,'after_vs_ctrl',vals)
print('even_corpus speedups:')
for r in cmp:
    if r['group']=='even_corpus': print(' ',r['id'],r['layout'],r['policy'],'before %.3f after %.3f speedup %.3f'%(f(r,'before_mpps_med')/1000,f(r,'after_mpps_med')/1000,f(r,'speedup_med')))
for cid in ('ctrl_ribbon_oddh_3840x2400','ctrl_paper_oddw_3840x2400','ctrl_ribbon_oddw_3808x2400'):
    rows=[r for r in cmp if r['id']==cid]
    print(cid,[(r['layout'],r['policy'],round(f(r,'before_mpps_med')/1000,3),round(f(r,'after_mpps_med')/1000,3),round(f(r,'speedup_med'),3)) for r in rows])
