import json
r='/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref16/results/'
for m in ['yuva_full119','yuva_strat']:
    d=json.load(open(r+'verify_'+m+'.json')); c=d['comparisons']['qnc3']
    print(m, 'items',d['items'],'wins',c['vs_base_strict_smaller'],'ties',c['vs_base_ties'],'not_smaller',[(x['item'],x['delta']) for x in c['vs_base_not_smaller']])
b=json.load(open(r+'bytes_summary.json'))
for row in b:
    print(row['manifest'], row['qnc3_bytes'], row['base_bytes'], row['delta_pct'], str(row['strict_smaller'])+'/'+str(row['items']), row['not_smaller'])