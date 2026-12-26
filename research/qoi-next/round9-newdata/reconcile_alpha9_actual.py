import csv, json
from pathlib import Path
from collections import Counter
ROOT=Path(r'E:/Git/qoipp/.agents/worktrees/feat-qoi-next')
c=ROOT/'research/qoi-next/alpha9/results/comparison.csv'
rows=list(csv.DictReader(open(c,encoding='utf-8')))
print('total rows',len(rows))
print('sets',Counter(r['set'] for r in rows))
r9=[r for r in rows if r['id'].startswith('r9a')]
print('r9 rows',len(r9), 'sets',Counter(r['set'] for r in r9))
ups=list(csv.DictReader(open(ROOT/'research/qoi-next/round9-newdata/results/alpha_upstream.csv',encoding='utf-8')))
u_by={(r['id'],r['layout']):r for r in ups}
bad=[]
for r in r9:
    for lay,ub,ush,col,sha_col in [('rgba32','qoi_rgba_bytes','qoi_rgba_sha256','rgba32_bytes','rgba32_sha256'),('yuva420p','qoy4_bytes','qoy4_sha256','yuva_bytes','yuva_sha256')]:
        u=u_by[(r['id'],lay)]
        if int(r[ub])!=int(u['bytes']) or r[ush].lower()!=u['stream_sha256'].lower(): bad.append((r['id'],lay,'upstream mismatch',r[ub],u['bytes']))
        if int(r[col])<=0 or len(r[sha_col])!=64: bad.append((r['id'],lay,'bad actual'))
print('reconcile bad',len(bad),bad[:5])
for r in r9[:1]: print({k:r[k] for k in ['id','group','rgba32_bytes','qoi_rgba_bytes','rgba_vs_qoi_verdict','rgba32_roundtrip','yuva_bytes','qoy4_bytes','yuva_vs_qoy_verdict','yuva_roundtrip','errors']})
print('rgba sum actual',sum(int(r['rgba32_bytes']) for r in r9),'qoi',sum(int(r['qoi_rgba_bytes']) for r in r9))
print('yuva sum actual',sum(int(r['yuva_bytes']) for r in r9),'qoy4',sum(int(r['qoy4_bytes']) for r in r9))
print('rgba verdicts',Counter(r['rgba_vs_qoi_verdict'] for r in r9))
print('yuva verdicts',Counter(r['yuva_vs_qoy_verdict'] for r in r9))
print('rgba losers',[(r['id'],r['group'],r['rgba32_bytes'],r['qoi_rgba_bytes']) for r in r9 if int(r['rgba32_bytes'])>int(r['qoi_rgba_bytes'])])
print('yuva winners',[(r['id'],r['group'],r['yuva_bytes'],r['qoy4_bytes']) for r in r9 if int(r['yuva_bytes'])<int(r['qoy4_bytes'])])
print('yuva losers count',sum(1 for r in r9 if int(r['yuva_bytes'])>int(r['qoy4_bytes'])))
print('roundtrips',Counter(r['rgba32_roundtrip'] for r in r9),Counter(r['yuva_roundtrip'] for r in r9),Counter(r['qoi_roundtrip'] for r in r9),Counter(r['qoy_roundtrip'] for r in r9),Counter(r['qoi_rgb_roundtrip'] for r in r9))
print('errors nonempty', [r['id'] for r in r9 if r['errors'].strip()][:5])
print('aggregates qoi_rgb', sum(int(r['qoi_rgb_bytes']) for r in r9), 'yuva', sum(int(r['yuva_bytes']) for r in r9), 'qoy4', sum(int(r['qoy4_bytes']) for r in r9))
for lay,a,b in [('rgba32','rgba32_bytes','qoi_rgba_bytes'),('yuva','yuva_bytes','qoy4_bytes')]:
    A=sum(int(r[a]) for r in r9); B=sum(int(r[b]) for r in r9)
    print(lay,'delta',A-B, 'pct',round(100*(A-B)/B,4))
# per-group totals for r9
for g in ['new_art_alpha','new_sprite_small','new_logo_small','new_sysres_alpha','new_sysapps_alpha']:
    rs=[r for r in r9 if r['group']==g]
    print('GROUP',g,len(rs),'rgba',sum(int(r['rgba32_bytes']) for r in rs),'qoi',sum(int(r['qoi_rgba_bytes']) for r in rs),'rgba_win',sum(1 for r in rs if int(r['rgba32_bytes'])<int(r['qoi_rgba_bytes'])),'yuva',sum(int(r['yuva_bytes']) for r in rs),'qoy4',sum(int(r['qoy4_bytes']) for r in rs),'yuva_win',sum(1 for r in rs if int(r['yuva_bytes'])<int(r['qoy4_bytes'])))
# alpha delta fields
for col in ['qoi_alpha_delta_bytes','qoy_alpha_delta_bytes','cand_yuva_a_bits']:
    if col in r9[0]: print(col, sum(int(float(r[col])) for r in r9))
# create reconcile json
out={'schema':'qoi-next-round9-newdata-alpha9-actual-reconcile-v1','alpha9_source':'research/qoi-next/alpha9/results/comparison.csv','round9_rows':len(r9),
     'upstream_bytes_and_sha_match':len(bad)==0,'bad':bad,
     'rgba32_candidate_bytes':sum(int(r['rgba32_bytes']) for r in r9),'rgba32_qoi_bytes':sum(int(r['qoi_rgba_bytes']) for r in r9),
     'rgba32_wins':sum(1 for r in r9 if int(r['rgba32_bytes'])<int(r['qoi_rgba_bytes'])),
     'rgba32_losses':sum(1 for r in r9 if int(r['rgba32_bytes'])>int(r['qoi_rgba_bytes'])),
     'yuva420p_candidate_bytes':sum(int(r['yuva_bytes']) for r in r9),'yuva420p_qoy4_bytes':sum(int(r['qoy4_bytes']) for r in r9),
     'yuva420p_wins':sum(1 for r in r9 if int(r['yuva_bytes'])<int(r['qoy4_bytes'])),
     'yuva420p_losses':sum(1 for r in r9 if int(r['yuva_bytes'])>int(r['qoy4_bytes'])),
     'roundtrip_counts':{'rgba32':dict(Counter(r['rgba32_roundtrip'] for r in r9)),'yuva':dict(Counter(r['yuva_roundtrip'] for r in r9)),'qoi':dict(Counter(r['qoi_roundtrip'] for r in r9)),'qoy4':dict(Counter(r['qoy_roundtrip'] for r in r9))},
     'errors_nonempty':[r['id'] for r in r9 if r['errors'].strip()]}
(ROOT/'research/qoi-next/round9-newdata/results/alpha9_actual_reconcile.json').write_text(json.dumps(out,ensure_ascii=False,indent=1),encoding='utf-8')
print('wrote alpha9_actual_reconcile.json', out['upstream_bytes_and_sha_match'])
