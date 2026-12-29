import csv, json, statistics as st, sys
ROOT='/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next'
E=ROOT+'/research/qoi-next/exp16_port/results'
raw=ROOT+'/research/qoi-next/exp16_port/results/raw_samples_crc.csv'
print('raw exists', __import__('os').path.exists(raw))
rows=list(csv.DictReader(open(raw)))
print('rows', len(rows), 'labels', sorted(set(r['label'] for r in rows)))
tj=json.load(open(E+'/timing_crc.json'))
issues=[]
for lab in tj['labels']:
    for op in ['encode','decode']:
        rr=[r for r in rows if r['label']==lab and r['op']==op and r['mode']=='public']; rr.sort(key=lambda r:int(r['round']))
        mb=[float(r['mbps']) for r in rr]; ib=[int(r['instructions'])/int(r['total_bytes']) for r in rr]; cb=[int(r['cycles'])/int(r['total_bytes']) for r in rr]
        calc={'rounds':len(rr),'mbps_median':st.median(mb),'instr_per_B_median':st.median(ib),'cycles_per_B_median':st.median(cb),'mbps_all':mb,'all_hw_ok':all(int(r['hw_ok'])==1 for r in rr),'cpu':sorted(set(r['cpu'] for r in rr))}
        th=tj['data'][lab][op]
        for k,v in calc.items():
            if k == 'cpu' and 'cpu' not in th: continue
            if th.get(k)!=v: issues.append((lab,op,k,th.get(k),v))
print('timing_crc recompute issues:', issues[:10], 'count', len(issues))
ab=json.load(open(E+'/crc_ablation_summary.json'))
e2e=ab['end_to_end']
for op in ['encode','decode']:
    orig=e2e['crc_orig'][op]; none=e2e['crc_none'][op]
    print(op, 'orig cyc', orig['cycles_per_B_median'], 'none cyc', none['cycles_per_B_median'], 'delta pct of orig', 100*(orig['cycles_per_B_median']-none['cycles_per_B_median'])/orig['cycles_per_B_median'], 'claim', ab['claims'][op+'_cycles_increase_pct_orig_vs_none'])
    print(op, 'orig instr', orig['instr_per_B_median'], 'none instr', none['instr_per_B_median'], 'delta pct', 100*(orig['instr_per_B_median']-none['instr_per_B_median'])/orig['instr_per_B_median'], 'claim', ab['claims'].get(op+'_instr_increase_pct_orig_vs_none'), 'delta_perB', orig['instr_per_B_median']-none['instr_per_B_median'], 'claim_delta', ab['claims'].get(op+'_instr_delta_per_B_orig_vs_none'))
print('stream_bytes', ab['stream_bytes'], 'raw', ab['raw_bytes'], 'ratio', ab['compression_ratio'])
sys.exit(1 if issues else 0)