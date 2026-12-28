#!/usr/bin/env python3
import csv, hashlib, json
from pathlib import Path
ROOT=Path.cwd(); B=ROOT/'bin/qoi-next-research/build-perf13'; V=B/'verification'; P=ROOT/'research/qoi-next/perf13'
OUT=ROOT/'bin/qoi-next-research/round13-verify/perf13'; OUT.mkdir(parents=True,exist_ok=True)
def rows(p):
    with open(p,encoding='utf-8',newline='') as f: return list(csv.DictReader(f))
def stream_map(verify_csv, dump_dir):
    rs=rows(verify_csv); m={}
    for r in rs:
        fp=Path(r['dump_path']); b=fp.read_bytes();
        m.setdefault(r['label'],{})[r['item']]=dict(sha=hashlib.sha256(b).hexdigest(),bytes=len(b),own=r['own_decode_ok'],cross=r['cross_decode_ok'],path=str(fp))
    return m
out={'notes':'verify13 independent audit of perf13 verification dumps; timing not retested','checks':[]}
def check(name,cond,detail=''):
    out['checks'].append({'check':name,'pass':bool(cond),'detail':detail})
# Q1
for fmt in ('rgb24','rgba32','i420','yuva420p'):
    m=stream_map(V/f'q1_{fmt}_verify.csv',V/f'q1_{fmt}_dump'); a=m['qn798']; b=m['qn873']
    eq=sum(1 for i in a if i in b and a[i]['sha']==b[i]['sha'] and a[i]['bytes']==b[i]['bytes'])
    check(f'q1_{fmt}_qn873_eq_qn798',eq==len(a),f'{eq}/{len(a)}')
    check(f'q1_{fmt}_all_own_cross_ok',all(r['own']=='1' and r['cross']=='1' for lab in m.values() for r in lab.values()))
# Q2/Q5
r11=stream_map(V/'full144_v11_verify.csv',V/'full144_v11_dump'); r10=stream_map(V/'full144_v10_verify.csv',V/'full144_v10_dump'); rc=stream_map(V/'full144_copy_verify.csv',V/'full144_copy_dump')
def same(a,b):
    return sum(1 for i in a if i in b and a[i]['sha']==b[i]['sha'] and a[i]['bytes']==b[i]['bytes']),len(a)
eq,n=same(r11['qn798'],r11['v11_formal']); check('q2_v11_formal_eq_qn798',eq==n,f'{eq}/{n}')
eq,n=same(r11['v11_noindex2'],r11['v11_notab2']); check('q2_noindex2_eq_notab2',eq==n,f'{eq}/{n}')
eqn=0; n=len(r11['v11_notab2']);
for i in r11['v11_notab2']:
    a=r11['v11_notab2'][i]['path']; b=r10['v10_rgba10'][i]['path']
    if a and b and Path(a).read_bytes()[5:-4]==Path(b).read_bytes()[5:-4] and r11['v11_notab2'][i]['bytes']==r10['v10_rgba10'][i]['bytes']: eqn+=1
check('q2_notab2_payload_eq_v10_rgba10_after_header',eqn==n,f'{eqn}/{n}')
eq,n=same(r10['v10_rgba10'],r10['qn10ref']); check('q2_v10_rgba10_eq_qn10ref',eq==n,f'{eq}/{n}')
check('q2_all_own_cross_ok',all(r['own']=='1' and r['cross']=='1' for m in (r11,r10) for lab in m.values() for r in lab.values()))
eq,n=same(rc['qn798'],rc['earlycmp']); check('q5_earlycmp_eq_qn798',eq==n,f'{eq}/{n}')
# compare copy/private to independent 148 CSV and review actual.csv
ours={r['item']:r for r in rows(ROOT/'bin/qoi-next-research/round13-verify/copy799/independent_copy799.csv')}
ids=[i for i in rc['qn798'] if i in ours]
baseok=sum(1 for i in ids if rc['qn798'][i]['sha']==ours[i]['base_sha256'] and rc['qn798'][i]['bytes']==int(ours[i]['base']))
copyok=sum(1 for i in ids if rc['copy799'][i]['sha']==ours[i]['copy_sha256'] and rc['copy799'][i]['bytes']==int(ours[i]['copy']))
check('q5_base_matches_independent',baseok==len(ids),f'{baseok}/{len(ids)}')
check('q5_copy_matches_independent',copyok==len(ids),f'{copyok}/{len(ids)}')
check('q5_totals',rc['qn798'][ids[0]]['bytes']>0 and sum(v['bytes'] for v in rc['qn798'].values())==38929148 and sum(v['bytes'] for v in rc['copy799'].values())==38796880,
      f"base={sum(v['bytes'] for v in rc['qn798'].values())} copy={sum(v['bytes'] for v in rc['copy799'].values())}")
check('q5_all_own_cross_ok',all(r['own']=='1' and r['cross']=='1' for lab in rc.values() for r in lab.values()))
# Q3
y15=stream_map(V/'full119_v15_verify.csv',V/'full119_v15_dump'); y0d=stream_map(V/'full119_v0d_verify.csv',V/'full119_v0d_dump')
eq,n=same(y15['qn798'],y15['v15']); check('q3_v15_eq_qn798',eq==n,f'{eq}/{n}')
eq,n=same(y0d['v0d_noest'],y0d['qn10ref']); check('q3_v0d_noest_eq_qn10ref',eq==n,f'{eq}/{n}')
eq,n=same(y0d['v0d_est'],y0d['v0d_noest']); check('q3_v0d_est_eq_noest',eq==n,f'{eq}/{n}')
check('q3_totals',sum(v['bytes'] for v in y15['qn798'].values())==21851087 and sum(v['bytes'] for v in y15['v15'].values())==21851087,
      f"qn798={sum(v['bytes'] for v in y15['qn798'].values())} v15={sum(v['bytes'] for v in y15['v15'].values())}")
check('q3_all_own_cross_ok',all(r['own']=='1' and r['cross']=='1' for m in (y15,y0d) for lab in m.values() for r in lab.values()))
# Q4
q4={}
for fmt in ('rgb24','rgba32','i420','yuva420p'):
    m=stream_map(V/f'q4_{fmt}_verify.csv',V/f'q4_{fmt}_dump'); q4[fmt]={k:len(v) for k,v in m.items()}
    ref=m['qn798']
    for lab,labm in m.items():
        eq,n=same(labm,ref); check(f'q4_{fmt}_{lab}_eq_qn798',eq==n,f'{eq}/{n}')
    check(f'q4_{fmt}_all_own_cross_ok',all(r['own']=='1' and r['cross']=='1' for labm in m.values() for r in labm.values()))
# manifests: compare full144 raw sha to our independent raw sha; counts/bytes known
man={}
for f in (P/'manifests').glob('*.tsv'):
    with open(f,encoding='utf-8',newline='') as fh: man[f.name]=list(csv.DictReader(fh,delimiter='\t'))
full=man['rgba_full144.tsv']; ok=sum(1 for r in full if r['id'] in ours and r['raw_sha256']==ours[r['id']]['raw_sha256'])
check('manifest_rgba_full144_raw_sha_matches_independent',ok==len(full),f'{ok}/{len(full)}')
check('manifest_counts',len(full)==144 and len(man['yuva_full119.tsv'])==119 and len(man['rgb_main.tsv'])==7 and len(man['rgba_main.tsv'])==7 and len(man['i420_main.tsv'])==8 and len(man['yuva_main.tsv'])==7,
      str({k:len(v) for k,v in man.items()}))
out['q4_counts']=q4; out['all_pass']=all(c['pass'] for c in out['checks']); out['failed']=[c for c in out['checks'] if not c['pass']]
(OUT/'independent_perf13_verification_audit.json').write_text(json.dumps(out,indent=2),encoding='utf-8')
print(json.dumps({'all_pass':out['all_pass'],'failed':out['failed'],'checks':len(out['checks']),'q4_counts':q4},indent=2))
