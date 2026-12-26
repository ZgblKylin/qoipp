#!/usr/bin/env python3
# Enrich verify11 RGBA batch results with SHA-256, rate targets, implementer CSV cross-checks and win/tie/loss.
import csv, hashlib, json, os, collections
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..'))
def sha(p):
    h=hashlib.sha256(); f=open(p,'rb')
    for b in iter(lambda:f.read(1<<20),b''): h.update(b)
    f.close(); return h.hexdigest()
def subset(g):
    if g=='old45': return 'old45'
    return 'supplement13' if g=='new_sysui_fresh' else 'main61'
def verdict(a,b): return 'win' if a<b else ('tie' if a==b else 'loss')
def load(p): return list(csv.DictReader(open(p, newline='')))
def main():
    rate={r['item']:r for r in load(os.path.join(ROOT,'bin/qoi-next-research/review-rate10/rate.csv'))}
    man={r['id']:r for r in load(os.path.join(ROOT,'bin/qoi-next-research/round11-verify/items.tsv'))} if False else None
    with open(os.path.join(ROOT,'bin/qoi-next-research/round11-verify/items.tsv'), newline='') as f: man={r['id']:r for r in csv.DictReader(f, delimiter='\t')}
    batch=load(os.path.join(ROOT,'bin/qoi-next-research/round11-verify/rgba11_batch.csv'))
    ob=os.path.join(ROOT,'research/qoi-next/rgba11/results')
    impl_cmp={(r['item'],r['profile']):r for r in load(os.path.join(ob,'comparison.csv'))}
    impl_base={r['item']:r for r in load(os.path.join(ob,'baseline_0x04.csv'))}
    impl_raw={r['item']:r for r in load(os.path.join(ob,'raw_inputs.csv'))}
    impl_streams={(r['item'],r['profile']):r for r in load(os.path.join(ob,'streams_sha256.csv'))}
    cfgmap={'base':('0x04',0,'rgba'),'b6':('0x1C',6,'cache64'),'b8':('0x24',8,'cache256'),'b10':('0x2C',10,'cache1024')}
    sroot=os.path.join(ROOT,'bin/qoi-next-research/build-rgba11/streams')
    rawsha={}; streamsha={}
    rows=[]
    for b in batch:
        i=b['id']; cfg=b['config']; flags,bb,col=cfgmap[cfg]; ref=rate[i]
        rawfp=os.path.join(ROOT,man[i]['rgba32']); streamp=os.path.join(sroot,cfg,i+'.qnc2')
        if i not in rawsha: rawsha[i]=sha(rawfp)
        streamsha[(cfg,i)]=sha(streamp)
        sb=int(b['stream_bytes']); target=int(ref[col]); delta=sb-target
        ir=impl_base[i] if cfg=='base' else impl_cmp[(i,cfg)]
        isr=impl_streams.get((i,cfg),{})
        rows.append({'item':i,'group':ref['group'],'subset':subset(ref['group']),'width':ref['w'],'height':ref['h'],'config':cfg,'flags':flags,'b':bb,'stream_bytes':sb,'rate_column':col,'rate_target_bytes':target,'delta_vs_rate':delta,'estimate_match':1 if delta==0 else 0,'dec_status':b['dec_status'],'decode_raw_equal':b['decode_raw_equal'],'reencode_equal':b['reencode_equal'],'payload_bits':b['dec_payload_bits'],'payload_bytes':b['dec_payload_bytes'],'pad_bits':int(b['dec_payload_bytes'])*8-int(b['dec_payload_bits']),'header_bytes':int(b['dec_payload_bytes'])+int(b['dec_payload_bits'])*0+0 if False else 0,'raw_sha256':rawsha[i],'raw_sha_match_impl':1 if rawsha[i]==impl_raw[i]['raw_sha256'] else 0,'stream_sha256':streamsha[(cfg,i)],'stream_sha_match_impl':1 if streamsha[(cfg,i)]==isr.get('stream_sha256','') else 0,'impl_actual_bytes_match':1 if sb==int(ir['actual_bytes']) else 0,'impl_payload_bits_match':1 if int(b['dec_payload_bits'])==int(ir['payload_bits']) else 0,'verdict_vs_qoi4':verdict(sb,int(ref['qoi4'])),'verdict_vs_qoy4':verdict(sb,int(ref['qoy4']))})
    # header has to match; derive from stream flags/length: use our batch? decode stats did not emit header; compute from width/height ULEB length
    def uleb_len(v): return 1 if v<128 else (2 if v<16384 else 3)
    for r in rows: r['header_bytes']=5+uleb_len(int(r['width']))+uleb_len(int(r['height']))
    out=os.path.join(ROOT,'research/qoi-next/round11-verify/rgba11_verification.csv')
    fields=['item','group','subset','width','height','config','flags','b','stream_bytes','rate_column','rate_target_bytes','delta_vs_rate','estimate_match','dec_status','decode_raw_equal','reencode_equal','payload_bits','payload_bytes','pad_bits','header_bytes','raw_sha256','raw_sha_match_impl','stream_sha256','stream_sha_match_impl','impl_actual_bytes_match','impl_payload_bits_match','verdict_vs_qoi4','verdict_vs_qoy4']
    with open(out,'w',newline='') as f:
        w=csv.DictWriter(f,fieldnames=fields); w.writeheader(); w.writerows(rows)
    summary={'rows':len(rows),'configs':{}}
    for cfg in ['base','b6','b8','b10']:
        rr=[r for r in rows if r['config']==cfg]
        def cnt(pred): return sum(1 for r in rr if pred(r))
        def wl(k,field):
            c=collections.Counter(r[field] for r in rr); return {'win':c.get('win',0),'tie':c.get('tie',0),'loss':c.get('loss',0)}
        sub={}
        for s in ['old45','main61','supplement13']:
            rs=[r for r in rr if r['subset']==s]
            sub[s]={'n':len(rs),'bytes':sum(int(r['stream_bytes']) for r in rs),'vs_qoi4':dict(collections.Counter(r['verdict_vs_qoi4'] for r in rs)),'vs_qoy4':dict(collections.Counter(r['verdict_vs_qoy4'] for r in rs))}
        summary['configs'][cfg]={'n':len(rr),'flags':rr[0]['flags'],'b':int(rr[0]['b']),'rate_column':rr[0]['rate_column'],'total_bytes':sum(int(r['stream_bytes']) for r in rr),'rate_total':sum(int(r['rate_target_bytes']) for r in rr),'delta_total':sum(int(r['delta_vs_rate']) for r in rr),'rate_match':cnt(lambda r:int(r['estimate_match'])==1),'decode_raw_equal':cnt(lambda r:r['decode_raw_equal']=='1'),'reencode_equal':cnt(lambda r:r['reencode_equal']=='1'),'dec_ok':cnt(lambda r:r['dec_status']=='OK'),'raw_sha_match_impl':cnt(lambda r:r['raw_sha_match_impl']==1),'stream_sha_match_impl':cnt(lambda r:r['stream_sha_match_impl']==1),'impl_actual_bytes_match':cnt(lambda r:r['impl_actual_bytes_match']==1),'impl_payload_bits_match':cnt(lambda r:r['impl_payload_bits_match']==1),'vs_qoi4':wl('qoi4','verdict_vs_qoi4'),'vs_qoy4':wl('qoy4','verdict_vs_qoy4'),'subsets':sub}
    # no17 ablation decode-independent check via implementer CSV only (explicitly labelled non-independent stream check)
    abl=load(os.path.join(ob,'ablation_no17_256.csv'))
    summary['ablation_no17_impl_csv_crosscheck']={'n':len(abl),'sum_bytes':sum(int(r['actual_bytes']) for r in abl),'rate_target_sum':sum(int(rate[r['item']]['cache256_no17']) for r in abl),'match_rate':sum(1 for r in abl if int(r['actual_bytes'])==int(rate[r['item']]['cache256_no17'])),'note':'ablation_no17_256 is encoder-policy ablation; decoded-stream independence not included in 476 formal checks'}
    summary['implementer_sha_coverage']={'impl_streams_rows':len(impl_streams),'stream_sha_full_plus_ablation':len(impl_streams)}
    with open(os.path.join(ROOT,'research/qoi-next/round11-verify/rgba11_summary.json'),'w') as f: json.dump(summary,f,indent=1)
    for cfg,v in summary['configs'].items(): print(cfg,{k:v[k] for k in ['n','total_bytes','rate_total','rate_match','decode_raw_equal','reencode_equal','stream_sha_match_impl','raw_sha_match_impl','impl_actual_bytes_match','impl_payload_bits_match','vs_qoi4','vs_qoy4']})
    print('ablation_csv_crosscheck',summary['ablation_no17_impl_csv_crosscheck']['n'],summary['ablation_no17_impl_csv_crosscheck']['match_rate'],summary['ablation_no17_impl_csv_crosscheck']['sum_bytes'])
if __name__=='__main__': main()