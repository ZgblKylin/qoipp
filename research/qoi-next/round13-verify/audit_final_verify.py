import csv, json
from pathlib import Path
ROOT=Path.cwd(); P=ROOT/'research/qoi-next/perf13'
runs=json.load(open(P/'results/final_runs.json'))
tot=0; ownbad=0; crossbad=[]; withcross=0
for run in runs:
    rows=list(csv.DictReader(open(ROOT/run['verify_csv'])))
    tot+=len(rows); ownbad+=sum(r['own_decode_ok']!='1' for r in rows)
    if run.get('cross_decoder'):
        withcross+=1
        bad=[r['item'] for r in rows if r['cross_decode_ok']!='1']
        if bad: crossbad.append((run['id'],len(bad),bad[:3]))
    else:
        bad=[r['item'] for r in rows if r['cross_decode_ok'] not in ('0','')]
        if bad: crossbad.append((run['id'],'expected0',len(bad)))
print('verify_rows',tot,'own_bad',ownbad,'runs_with_cross',withcross,'cross_issues',crossbad)
loads=[]
for run in runs:
    for k in ('env_start','env_end'):
        loads.append(float(run[k]['loadavg'].split()[0]))
print('load min/max',min(loads),max(loads))
