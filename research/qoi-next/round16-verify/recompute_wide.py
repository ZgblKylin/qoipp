#!/usr/bin/env python3
# Independent recomputation of wide16 results and fixed-set cross checks (verify16).
import csv, json, os, hashlib, random, sys
ROOT='/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next'
W=ROOT+'/research/qoi-next/wide16'
out={'layouts':{}, 'issues':[]}
def issue(s): out['issues'].append(s); print('ISSUE:', s)
layouts=['i420','rgb24','rgba32','yuva420p','nv12','nv12a']
summ=json.load(open(W+'/results/wide_summary.json'))
tot_items=tot_fail=tot_ex=tot_up=tot_raw=0; wins=ties=losses=0; raw_hashes={}
for lay in layouts:
    p=W+'/results/raw/verify_'+lay+'.tsv'
    raw_hashes[os.path.basename(p)]=hashlib.sha256(open(p,'rb').read()).hexdigest()
    rows=list(csv.DictReader(open(p), delimiter='\t'))
    js=json.load(open(W+'/results/wide_'+lay+'.json'))
    wl=js['ex16_label']; ul=js['upstream_label']
    ids=set(r['id'] for r in rows); labels=set(r['plugin_label'] for r in rows)
    if wl not in labels or ul not in labels: issue('%s missing labels %s' % (lay,labels))
    ex={}; up={}; fails=0; bad=0
    for r in rows:
        if r['plugin_label']==wl: ex[r['id']]=int(r['stream_bytes'])
        if r['plugin_label']==ul: up[r['id']]=int(r['stream_bytes'])
        for k in ['encode_rc','decode_rc','codec_roundtrip_ok','roundtrip_ok','conversion_ok']:
            if r[k] != '0' and k in ('encode_rc','decode_rc'): fails += 1; bad += 1
            elif k not in ('encode_rc','decode_rc') and r[k] != '1': fails += 1; bad += 1
    if fails: issue('%s failures=%d' % (lay,fails))
    n=len(ids); tot=sum(ex.values()); ut=sum(up.values())
    w=sum(1 for i in ids if ex[i]<up[i]); t=sum(1 for i in ids if ex[i]==up[i]); l=sum(1 for i in ids if ex[i]>up[i])
    rawsum=sum(int(r['raw_bytes']) for r in rows if r['plugin_label']==wl)
    if n != js['items'] or n != js['expected_items']: issue('%s items %d vs json %s/%s' % (lay,n,js['items'],js['expected_items']))
    if tot != js['ex16_total_stream_bytes'] or ut != js['upstream_total_stream_bytes']: issue('%s totals differ from wide_%s.json (%d,%d vs %d,%d)' % (lay,tot,ut,js['ex16_total_stream_bytes'],js['upstream_total_stream_bytes']))
    if w != js['wins'] or l != js['losses'] or t != js['ties']: issue('%s wins/ties/losses %d/%d/%d vs json %d/%d/%d' % (lay,w,t,l,js['wins'],js['ties'],js['losses']))
    if rawsum != js['raw_bytes_total']: issue('%s raw sum %d vs json %d' % (lay,rawsum,js['raw_bytes_total']))
    s=summ['layouts'].get(lay)
    if s:
        for k,v in [('items',n),('ex16_total_stream_bytes',tot),('upstream_total_stream_bytes',ut),('raw_bytes_total',rawsum),('wins',w),('ties',t),('losses',l)]:
            if s.get(k) != v: issue('%s summary %s %s vs %s' % (lay,k,s.get(k),v))
    else: issue('summary missing ' + lay)
    out['layouts'][lay]={'items':n,'ex16':tot,'upstream':ut,'wins':w,'ties':t,'losses':l,'raw':rawsum,'failures':fails,'raw_result_rows':len(rows),'sha256_raw_result':raw_hashes[os.path.basename(p)]}
    tot_items+=n; tot_ex+=tot; tot_up+=ut; tot_raw+=rawsum; tot_fail+=fails; wins+=w; ties+=t; losses+=l
    print('%-8s items=%4d ex16=%12d upstream=%12d pct=%7.3f wins=%d ties=%d losses=%d failures=%d' % (lay,n,tot,ut,100.0*(tot-ut)/ut,w,t,l,fails))
print('TOTAL items=%d ex16=%d upstream=%d delta=%d pct=%.3f wins=%d ties=%d losses=%d failures=%d raw=%d' % (tot_items,tot_ex,tot_up,tot_ex-tot_up,100.0*(tot_ex-tot_up)/tot_up,wins,ties,losses,tot_fail,tot_raw))
if tot_items != 1139: issue('total items %d != 1139' % tot_items)
if tot_fail: issue('total failures %d' % tot_fail)
if abs(100.0*(tot_ex-tot_up)/tot_up + 18.596) > 0.01: issue('total pct differs from -18.596')
out['total']={'items':tot_items,'ex16':tot_ex,'upstream':tot_up,'delta':tot_ex-tot_up,'pct':100.0*(tot_ex-tot_up)/tot_up,'wins':wins,'ties':ties,'losses':losses,'failures':tot_fail,'raw':tot_raw}
# fixed-set cross against exp16 prototype results
FIXED=[('i420','i420_full320'),('i420','i420_strat'),('i420','bear_i420'),('i420','new4_i420'),('yuva','yuva_full119'),('yuva','yuva_strat'),('yuva','bear_yuva'),('yuva','new4_yuva'),('rgb','rgb_full59'),('rgb','rgb_strat'),('rgba','rgba_full148'),('rgba','rgba_strat'),('rgba','bear_rgba'),('rgba','new4_rgba')]
def fixed_rows(lay):
    p=W+'/results/raw/verify_'+lay+'.tsv'; rows=list(csv.DictReader(open(p),delimiter='\t')); js=json.load(open(W+'/results/wide_'+lay+'.json'))
    wl=js['ex16_label']; ul=js['upstream_label']
    ex={}; up={}
    for r in rows:
        if r['plugin_label']==wl: ex[r['id']]=int(r['stream_bytes'])
        if r['plugin_label']==ul: up[r['id']]=int(r['stream_bytes'])
    return ex,up
FX={l:fixed_rows(l) for l in ['i420','yuva420p','rgb24','rgba32']}
out['fixed']={}
for kind,setname in FIXED:
    mf=ROOT+'/research/qoi-next/perf14/manifests/'+setname+'.tsv'
    ids=[r['id'] for r in csv.DictReader(open(mf),delimiter='\t')]
    ex,up=FX[{'i420':'i420','yuva':'yuva420p','rgb':'rgb24','rgba':'rgba32'}[kind]]
    exs=sum(ex[i] for i in ids); ups=sum(up[i] for i in ids)
    w=sum(1 for i in ids if ex[i]<up[i]); t=sum(1 for i in ids if ex[i]==up[i]); l=sum(1 for i in ids if ex[i]>up[i])
    proto=None
    if kind in ('i420','yuva'):
        d=json.load(open(ROOT+'/research/qoi-next/exp16_yuv/results/verify_%s.json' % setname))
        lab='ex16'; proto={'ex16': d['labels'][lab]['total_stream_bytes'], 'up': d['per_item'][ids[0]]['qoy_e2e'] if False else None, 'wins': d['comparisons'][lab]['vs_qoy_strict_smaller'], 'total_up': d['labels']['qoy_e2e']['total_stream_bytes']}
    else:
        d=json.load(open(ROOT+'/research/qoi-next/exp16_rgb/results/bytes_final2.json'))
        sm=d['manifests'][setname]; lab='ex16rgb_final'; proto={'ex16': sm['labels'][lab]['total'], 'total_up': sm['labels']['qoi_c']['total'], 'wins': sm['labels'][lab]['wins']}
    ok = (exs == proto['ex16'] and ups == proto['total_up'] and w == proto['wins'] and len(ids) == len(set(ids)))
    out['fixed'][setname]={'items':len(ids),'ex16':exs,'upstream':ups,'wins':w,'ties':t,'losses':l,'proto_ex16':proto['ex16'],'proto_up':proto['total_up'],'proto_wins':proto['wins'],'match':ok}
    if not ok: issue('fixed %s mismatch %s vs %s' % (setname, out['fixed'][setname], proto))
    print('FIXED %-14s items=%3d ex16=%12d up=%12d wins=%d/%d proto_match=%s' % (setname,len(ids),exs,ups,w,len(ids),ok))
# manifest sample raw hash checks (24 deterministic rows, 4 per layout)
rnd=random.Random(1616); checked=0; bad=0
for lay in layouts:
    mf=W+'/manifests/'+lay+'.tsv'; rows=list(csv.DictReader(open(mf),delimiter='\t'))
    for r in rnd.sample(rows,4):
        p=ROOT+'/'+r['raw_path']; checked+=1
        if not os.path.exists(p): bad+=1; issue('wide sample missing '+p); continue
        sz=os.path.getsize(p); h=hashlib.sha256(open(p,'rb').read()).hexdigest()
        if sz != int(r['raw_bytes']) or h != r['raw_sha256']: bad+=1; issue('wide sample mismatch '+r['id']+'/'+lay)
print('wide manifest sample sha checks: checked=%d bad=%d' % (checked,bad))
out['manifest_sample']={'checked':checked,'bad':bad}
out['raw_hashes']=raw_hashes
out['issues_count']=len(out['issues'])
json.dump(out,open(ROOT+'/research/qoi-next/round16-verify/wide_recompute.json','w'),indent=1)
print('ISSUES:',len(out['issues']))
sys.exit(1 if out['issues'] else 0)