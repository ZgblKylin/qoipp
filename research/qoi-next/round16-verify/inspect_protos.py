import json, hashlib, os
R='/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/'
def rd(p): return json.load(open(R+p))
print('=== exp16_yuv ===')
for m in ['i420_full320','yuva_full119','i420_strat','yuva_strat','bear_i420','bear_yuva','new4_i420','new4_yuva']:
    d=rd('exp16_yuv/results/verify_%s.json' % m)
    lab=d['labels']; base='qoy_e2e'
    for k,v in lab.items():
        if k=='qoy_e2e': continue
        items=d['per_item']; wins=sum(1 for it in items if items[it].get(k,1<<60) < items[it].get(base,0)); tot=sum(items[it].get(k,0) for it in items); bt=sum(items[it].get(base,0) for it in items)
        print(' %-14s %-12s items=%d wins=%d tot=%d base=%d pct=%.3f' % (m,k,len(items),wins,tot,bt,100.0*(tot-bt)/bt))
print('=== exp16_rgb ===')
d=rd('exp16_rgb/results/bytes_final2.json')
for m,v in d['manifests'].items():
    for k,l in v['labels'].items():
        print(' %-12s %-16s items=%d total=%s delta=%s pct=%s wins=%s ties=%s worse=%s' % (m,k,v.get('items',0),l.get('total'),l.get('vs_qoi_delta'),l.get('vs_qoi_pct'),l.get('wins'),l.get('ties'),l.get('worse_count')))
print('=== wide16 ===')
w=rd('wide16/results/wide_summary.json')
print('top keys:', list(w.keys()))
tot_items=0; tot_fail=0; ex=0; up=0; raw=0
for k,v in w['layouts'].items():
    print(' ',k,{x:v.get(x) for x in ['items','expected_items','count_ok','raw_bytes_total','ex16_total_stream_bytes','upstream_total_stream_bytes','delta','pct','wins','ties','worse_count','failures','ex16_label','upstream_label'] if x in v})
    tot_items+=v.get('items',0); ex+=v.get('ex16_total_stream_bytes',0); up+=v.get('upstream_total_stream_bytes',0); raw+=v.get('raw_bytes_total',0)
print('wide sum items=%d ex16=%d upstream=%d raw=%d delta=%.3f pct=%.3f' % (tot_items, ex, up, raw, ex-up, 100.0*(ex-up)/up))
print('total_failures', w.get('total_failures'))
print('=== exp16_port ===')
c=rd('exp16_port/results/crc_ablation_summary.json')
print('claims:', json.dumps(c.get('claims'),indent=1))
for k,v in c.get('end_to_end',{}).items(): print(' e2e',k, {op: {kk: vv for kk,vv in x.items() if kk in ('mbps_median','instr_per_B_median','cycles_per_B_median')} for op,x in v.items() if isinstance(x,dict)})
print('=== spec16 ===')
print('crosscheck keys:', list(rd('qnc3-spec16/crosscheck_results.json').keys()))
print(json.dumps(rd('qnc3-spec16/crosscheck_results.json'), ensure_ascii=False)[:1500])
print('validation:', json.dumps(rd('qnc3-spec16/validation.json'), ensure_ascii=False)[:1200])