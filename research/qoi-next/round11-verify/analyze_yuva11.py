#!/usr/bin/env python3
# Enrich verify11 YUVA11 batch results with SHA-256, rate targets, implementer CSV cross-checks and win/tie/loss.
import csv, hashlib, json, os, collections
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..'))
def sha(p):
    h=hashlib.sha256()
    with open(p,'rb') as f:
        for b in iter(lambda:f.read(1<<20), b''): h.update(b)
    return h.hexdigest()
def subset(g):
    if g=='old45': return 'old45'
    return 'supplement13' if g=='new_sysui_fresh' else 'main61'
def verdict(a,b): return 'win' if a<b else ('tie' if a==b else 'loss')
def load(p): return list(csv.DictReader(open(p, newline='')))
STATS=['coded_rows','const_rows','repeat_rows','const_runs','repeat_runs','full_blocks','tail_blocks','zero_run_blocks','legacy_left_blocks','legacy_up_blocks','gap8_blocks','gap8_full_blocks','gap8_tail_blocks','gap8_left_blocks','gap8_up_blocks','gap8_nonzero_samples']
def main():
    rate={r['item']:r for r in load(os.path.join(ROOT,'bin/qoi-next-research/review-rate10/rate.csv'))}
    with open(os.path.join(ROOT,'bin/qoi-next-research/round11-verify/items.tsv'), newline='') as f: man={r['id']:r for r in csv.DictReader(f, delimiter='\t')}
    batch=load(os.path.join(ROOT,'bin/qoi-next-research/round11-verify/yuva11_batch.csv'))
    impl={r['item']:r for r in load(os.path.join(ROOT,'research/qoi-next/yuva11/results/comparison.csv'))}
    sroot=os.path.join(ROOT,'bin/qoi-next-research/build-yuva11/streams')
    rows=[]
    for b in batch:
        i=b['id']; ref=rate[i]; rawfp=os.path.join(ROOT,man[i]['yuva420p']); streamp=os.path.join(sroot,i+'.qnc2')
        rs=sha(rawfp); ss=sha(streamp); sb=int(b['stream_bytes']); target=int(ref['all_gap8']); im=impl[i]
        row={'item':i,'group':ref['group'],'subset':subset(ref['group']),'width':ref['w'],'height':ref['h'],'stream_bytes':sb,'rate_all_gap8':target,'delta_vs_rate':sb-target,'estimate_match':1 if sb==target else 0,'payload_bits':b['payload_bits'],'payload_bytes':b['payload_bytes'],'pad_bits':int(b['payload_bytes'])*8-int(b['payload_bits']),'header_bytes':b['header_bytes'],'dec_status':b['dec_status'],'decode_raw_equal':b['decode_raw_equal'],'reencode_equal':b['reencode_equal'],'raw_sha256':rs,'raw_sha_match_impl':1 if rs==im['raw_sha256'] else 0,'stream_sha256':ss,'stream_sha_match_impl':1 if ss==im['stream_sha256'] else 0,'impl_stream_bytes_match':1 if sb==int(im['total_bytes']) else 0,'impl_payload_bits_match':1 if int(b['payload_bits'])==int(im['payload_bits']) else 0,'verdict_vs_qoy4':verdict(sb,int(ref['qoy4'])),'round10_rowrun_bytes':int(ref['yuva']),'delta_vs_rowrun':sb-int(ref['yuva']),'verdict_vs_rowrun':verdict(sb,int(ref['yuva']))}
        for k in STATS:
            row[k]=b[k]; row['impl_'+k+'_match']=1 if b[k]==im[k] else 0
        rows.append(row)
    fields=['item','group','subset','width','height','stream_bytes','rate_all_gap8','delta_vs_rate','estimate_match','payload_bits','payload_bytes','pad_bits','header_bytes','dec_status','decode_raw_equal','reencode_equal','raw_sha256','raw_sha_match_impl','stream_sha256','stream_sha_match_impl','impl_stream_bytes_match','impl_payload_bits_match','verdict_vs_qoy4','round10_rowrun_bytes','delta_vs_rowrun','verdict_vs_rowrun']+STATS+['impl_'+k+'_match' for k in STATS]
    with open(os.path.join(ROOT,'research/qoi-next/round11-verify/yuva11_verification.csv'),'w',newline='') as f:
        w=csv.DictWriter(f,fieldnames=fields); w.writeheader(); w.writerows(rows)
    summary={'rows':len(rows),'n':len(rows),'total_bytes':sum(int(r['stream_bytes']) for r in rows),'rate_total':sum(int(r['rate_all_gap8']) for r in rows),'delta_total':sum(int(r['delta_vs_rate']) for r in rows),'rate_match':sum(int(r['estimate_match']) for r in rows),'decode_raw_equal':sum(1 for r in rows if r['decode_raw_equal']=='1'),'reencode_equal':sum(1 for r in rows if r['reencode_equal']=='1'),'dec_ok':sum(1 for r in rows if r['dec_status']=='OK'),'raw_sha_match_impl':sum(int(r['raw_sha_match_impl']) for r in rows),'stream_sha_match_impl':sum(int(r['stream_sha_match_impl']) for r in rows),'impl_stream_bytes_match':sum(int(r['impl_stream_bytes_match']) for r in rows),'impl_payload_bits_match':sum(int(r['impl_payload_bits_match']) for r in rows),'vs_qoy4':dict(collections.Counter(r['verdict_vs_qoy4'] for r in rows)),'vs_rowrun':dict(collections.Counter(r['verdict_vs_rowrun'] for r in rows)),'rowrun_total':sum(int(r['round10_rowrun_bytes']) for r in rows),'rowrun_saving':sum(int(r['delta_vs_rowrun']) for r in rows),'subsets':{},'stats_mismatches':{k:sum(1 for r in rows if int(r['impl_'+k+'_match'])==0) for k in STATS},'stats_totals':{k:sum(int(r[k]) for r in rows) for k in STATS}}
    for s in ['old45','main61','supplement13']:
        rs=[r for r in rows if r['subset']==s]
        summary['subsets'][s]={'n':len(rs),'total_bytes':sum(int(r['stream_bytes']) for r in rs),'rate_total':sum(int(r['rate_all_gap8']) for r in rs),'qoy4_total':sum(int(rate[r['item']]['qoy4']) for r in rs),'delta_qoy4':sum(int(r['stream_bytes'])-int(rate[r['item']]['qoy4']) for r in rs),'vs_qoy4':dict(collections.Counter(r['verdict_vs_qoy4'] for r in rs))}
    with open(os.path.join(ROOT,'research/qoi-next/round11-verify/yuva11_summary.json'),'w') as f: json.dump(summary,f,indent=1)
    print({k:summary[k] for k in ['n','total_bytes','rate_total','rate_match','decode_raw_equal','reencode_equal','raw_sha_match_impl','stream_sha_match_impl','impl_stream_bytes_match','impl_payload_bits_match','vs_qoy4','vs_rowrun','rowrun_saving','stats_mismatches']})
    for s,v in summary['subsets'].items(): print(s,v)
    print('stats_totals',summary['stats_totals'])
if __name__=='__main__': main()