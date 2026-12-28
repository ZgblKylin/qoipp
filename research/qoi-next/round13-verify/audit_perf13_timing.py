#!/usr/bin/env python3
import csv, json, math, statistics, sys
from collections import defaultdict
from pathlib import Path
ROOT=Path.cwd(); P=ROOT/'research/qoi-next/perf13'; B=ROOT/'bin/qoi-next-research/build-perf13'
OUT=ROOT/'bin/qoi-next-research/round13-verify/perf13'; OUT.mkdir(parents=True,exist_ok=True)
def pct(vals,p):
    v=sorted(vals)
    if not v: return float('nan')
    if len(v)==1: return v[0]
    k=(len(v)-1)*p/100.0; f=math.floor(k); c=math.ceil(k)
    if f==c: return v[int(k)]
    return v[f]+(v[c]-v[f])*(k-f)
def st(vals):
    return dict(n=len(vals),median=pct(vals,50),mean=statistics.fmean(vals),stdev=statistics.stdev(vals) if len(vals)>1 else 0.0,
                min=min(vals),max=max(vals),p10=pct(vals,10),p90=pct(vals,90),cv=(100*statistics.stdev(vals)/statistics.fmean(vals)) if len(vals)>1 and statistics.fmean(vals) else 0.0)
def main():
    runs_path=P/'results/final_runs.json'
    if not runs_path.exists():
        print('NO final_runs.json yet'); return
    runs=json.load(open(runs_path,encoding='utf-8'))
    out={'runs':[],'checks':[]}
    for run in runs:
        rid=run['id']; rawp=ROOT/run['raw_csv']; rows=list(csv.DictReader(open(rawp,encoding='utf-8')));
        groups=defaultdict(list)
        for r in rows: groups[(r['label'],r['op'])].append(r)
        byround={(r['label'],r['op'],int(r['round'])):float(r['mbps']) for r in rows}
        meta=dict(id=rid,experiment=run['experiment'],samples=run['samples'],target_ms=run['target_ms'],warmup_ms=run['warmup_ms'],cpu=run['cpu'],
                  rows=len(rows),groups=len(groups),env_start=run.get('env_start'),env_end=run.get('env_end'),raw_csv=run['raw_csv'],verify_csv=run.get('verify_csv'))
        gs=[]
        for (label,op),grp in sorted(groups.items()):
            speeds=[float(r['mbps']) for r in grp]; s=st(speeds)
            passes=[int(r['passes']) for r in grp]
            cpus=sorted(set(int(r['cpu']) for r in grp))
            ratios=[]
            base=run.get('baseline')
            if base and (base,op) in groups:
                for r in grp:
                    b=byround.get((base,op,int(r['round'])))
                    if b: ratios.append(float(r['mbps'])/b)
            rs=st(ratios) if ratios else None
            gs.append(dict(label=label,op=op,n=len(grp),median_mbps=s['median'],p10=s['p10'],p90=s['p90'],min=s['min'],max=s['max'],cv_pct=s['cv'],
                           passes_median=statistics.median(passes),cpus=cpus,
                           ratio_median=rs['median'] if rs else None,ratio_p10=rs['p10'] if rs else None,ratio_p90=rs['p90'] if rs else None,paired_n=len(ratios)))
        meta['groups']=gs
        # checks
        exp_samples=int(run['samples']); okn=all(len(g)==exp_samples for g in groups.values())
        okcpu=all(int(r['cpu'])==int(run['cpu']) for r in rows)
        out['checks'].append({'run':rid,'rows_expected_groups_x_samples':okn,'cpu_pinned_all_samples':okcpu})
        out['runs'].append(meta)
    out['all_ok']=all(c['rows_expected_groups_x_samples'] and c['cpu_pinned_all_samples'] for c in out['checks'])
    (OUT/'independent_timing_audit.json').write_text(json.dumps(out,indent=2),encoding='utf-8')
    print('runs',len(out['runs']),'all_ok',out['all_ok'])
    for m in out['runs']:
        print(m['id'],'samples',m['samples'],'target',m['target_ms'],'cpu',m['cpu'],'rows',m['rows'],'groups',m['groups'],
              'load_start',(m['env_start'] or {}).get('loadavg','').split()[0] if m.get('env_start') else '?',
              'load_end',(m['env_end'] or {}).get('loadavg','').split()[0] if m.get('env_end') else '?')
    # print compact key groups
    for m in out['runs']:
        for g in m['groups']:
            if g['op'] in ('encode','decode'):
                pass
if __name__=='__main__': main()
