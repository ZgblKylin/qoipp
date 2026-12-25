import csv, statistics
def load(p): return list(csv.DictReader(open(p)))
def f(r,k): return float(r[k]) if r.get(k) not in (None,'') else None
cmp=load('research/qoi-next/geometry/results/round_compare.csv'); acc=load('research/qoi-next/geometry/results/round_acceptance.csv')
odd=[r for r in cmp if r['group']=='odd']
print('odd rows',len(odd))
for rr in (1,2,3):
    vals=[f(r,'speedup_r%d'%rr) for r in odd]
    print('round',rr,'speedup min %.3f med %.3f max %.3f'%(min(vals),statistics.median(vals),max(vals)),'n<1',sum(1 for v in vals if v<=1.0))
print('odd speedup rounds all >1:',sum(1 for r in odd if all(f(r,'speedup_r%d'%rr)>1.0 for rr in (1,2,3))),'/',len(odd))
print('odd after_mpps_r1..3 extremes:')
for r in odd:
    print(' ',r['id'],r['layout'],r['policy'],'before',[round(f(r,'before_mpps_r%d'%rr)/1000,3) for rr in (1,2,3)],'after',[round(f(r,'after_mpps_r%d'%rr)/1000,3) for rr in (1,2,3)],'speedup',[round(f(r,'speedup_r%d'%rr),2) for rr in (1,2,3)])
print('even_corpus:')
ev=[r for r in cmp if r['group']=='even_corpus']
sp=[f(r,'speedup_med') for r in ev]
print(' n',len(ev),'speedup min %.3f med %.3f max %.3f'%(min(sp),statistics.median(sp),max(sp)),'all rounds>0.9',sum(1 for r in ev if all(f(r,'speedup_r%d'%rr)>0.9 for rr in (1,2,3))))
for r in ev:
    print(' ',r['id'],r['layout'],r['policy'],'before %.3f after %.3f speed %.3f'%(f(r,'before_mpps_med')/1000,f(r,'after_mpps_med')/1000,f(r,'speedup_med')))
print('even_matched:')
for r in cmp:
    if r['group']=='even_matched': print(' ',r['id'],r['layout'],r['policy'],'before %.3f after %.3f speed %.3f'%(f(r,'before_mpps_med')/1000,f(r,'after_mpps_med')/1000,f(r,'speedup_med')))
print('rgb24:')
rc=load('research/qoi-next/geometry/results/rgb24_r1_compare.csv'); ra=load('research/qoi-next/geometry/results/rgb24_r1_acceptance.csv')
print(' odd rows',len(ra),'speedup min %.3f med %.3f max %.3f'%(min(f(r,'speedup') for r in ra),statistics.median(f(r,'speedup') for r in ra),max(f(r,'speedup') for r in ra)))
print(' instr/B same?', all(abs(f(r,'before_instr')-f(r,'after_instr'))<1e-9 for r in ra),' branches same?', all(abs(f(r,'before_branches')-f(r,'after_branches'))<1e-9 for r in ra))
for r in rc:
    if r['group']=='even_corpus': print(' even',r['id'],r['layout'],r['policy'],'speed %.3f'%f(r,'speedup_med'))
print('rgb24 odd p95 before range',min(f(r,'before_p95_ms') for r in ra),max(f(r,'before_p95_ms') for r in ra),'after',min(f(r,'after_p95_ms') for r in ra),max(f(r,'after_p95_ms') for r in ra))
