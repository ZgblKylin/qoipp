#!/usr/bin/env python3
import csv, json, statistics as st, os
ROOT='/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next'
B=ROOT+'/bin/qoi-next-research/build-verify16'
RES=ROOT+'/research/qoi-next/c99ref16/results'
their_all=json.load(open(RES+'/timing_summary.json'))['rows']
out={}
print('suite op label MB/s instr/B cyc/B rounds hw_ok cpu | their MB/s instr/B | own/their MB/s')
for suite in ['i420_strat','yuva_strat','rgb_strat','rgba_strat']:
    rows=list(csv.DictReader(open('%s/time_%s/raw_samples.csv' % (B,suite))))
    t={}
    for lab in sorted(set(r['label'] for r in rows)):
        for op in ['encode','decode']:
            rr=[r for r in rows if r['label']==lab and r['op']==op and r['mode']=='public']
            mb=[float(r['mbps']) for r in rr]; ib=[int(r['instructions'])/int(r['total_bytes']) for r in rr]; cb=[int(r['cycles'])/int(r['total_bytes']) for r in rr]
            t[(lab,op)]={'mbps':st.median(mb),'instrB':st.median(ib),'cycB':st.median(cb),'rounds':len(rr),'hw':all(int(r['hw_ok'])==1 for r in rr),'cpu':sorted(set(r['cpu'] for r in rr)),'mbps_all':mb}
            th=next(x for x in their_all if x['suite']==suite and x['label']==lab and x['op']==op)
            print('%-11s %-6s %-8s %8.2f %6.2f %6.2f %d %s %s | %8.2f %6.2f | %.3f' % (suite, op, lab, t[(lab,op)]['mbps'], t[(lab,op)]['instrB'], t[(lab,op)]['cycB'], t[(lab,op)]['rounds'], t[(lab,op)]['hw'], t[(lab,op)]['cpu'], th['mbps_median'], th['instr_per_B_median'], t[(lab,op)]['mbps']/th['mbps_median']))
    up='qoy_e2e' if suite in ('i420_strat','yuva_strat') else 'qoi_c'
    for op in ['encode','decode']:
        a=t[('qnc3',op)]['mbps']; b=t[(up,op)]['mbps']
        print('  MY RATIO %s %s qnc3/upstream = %.3f (instr/B %.2f vs %.2f)' % (suite, op, a/b, t[('qnc3',op)]['instrB'], t[(up,op)]['instrB']))
    out[suite]={lab+'_'+op:t[(lab,op)] for lab in sorted(set(r['label'] for r in rows)) for op in ['encode','decode']}
json.dump({'note':'verify16 own short screening, CPU10, 3x80ms, NOT FINAL','data':out}, open(ROOT+'/research/qoi-next/round16-verify/my_timing.json','w'), indent=1)