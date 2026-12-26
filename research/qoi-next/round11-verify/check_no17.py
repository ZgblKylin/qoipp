#!/usr/bin/env python3
# Independent decode check of the implementer's no17 ablation streams (same 0x24 syntax, non-canonical encoder policy).
import csv, hashlib, json, os, re, subprocess
ROOT=os.path.abspath(os.path.join(os.path.dirname(__file__),'..','..','..'))
IND=os.path.join(ROOT,'bin/qoi-next-research/round11-verify/rgba11_indep')
def sha(p):
    h=hashlib.sha256()
    with open(p,'rb') as f:
        for b in iter(lambda:f.read(1<<20),b''): h.update(b)
    return h.hexdigest()
def main():
    rate={r['item']:r for r in csv.DictReader(open(os.path.join(ROOT,'bin/qoi-next-research/review-rate10/rate.csv')))}
    with open(os.path.join(ROOT,'bin/qoi-next-research/round11-verify/items.tsv'),newline='') as f: man={r['id']:r for r in csv.DictReader(f,delimiter='\t')}
    impl={r['item']:r for r in csv.DictReader(open(os.path.join(ROOT,'research/qoi-next/rgba11/results/ablation_no17_256.csv')))}
    sroot=os.path.join(ROOT,'bin/qoi-next-research/build-rgba11/streams/ablation_no17_b8')
    out=os.path.join(ROOT,'research/qoi-next/round11-verify/rgba11_no17_ablation.json')
    bad=[]; rows=[]; total=0
    for i in man:
        sp=os.path.join(sroot,i+'.qnc2'); rp=os.path.join(ROOT,man[i]['rgba32'])
        tmp='/tmp/verify11_no17.raw'; p=subprocess.run([IND,'decode',sp,tmp],capture_output=True,text=True)
        m=re.search(r'status=(\w+)',p.stdout); st=m.group(1) if m else 'PARSE_FAIL'
        pb=re.search(r'payload_bits=(\d+)',p.stdout); bits=int(pb.group(1)) if pb else -1
        raw_ok=(st=='OK' and open(tmp,'rb').read()==open(rp,'rb').read())
        sb=os.path.getsize(sp); target=int(rate[i]['cache256_no17']); ss=sha(sp)
        row={'item':i,'stream_bytes':sb,'rate_cache256_no17':target,'delta':sb-target,'payload_bits':bits,'status':st,'raw_equal':1 if raw_ok else 0,'sha256':ss,'impl_actual_bytes_match':1 if sb==int(impl[i]['actual_bytes']) else 0,'impl_payload_bits_match':1 if bits==int(impl[i]['payload_bits']) else 0,'impl_sha_match':1 if ss==impl[i]['stream_sha256'] else 0}
        rows.append(row); total+=sb
        if not (st=='OK' and raw_ok and sb==target and sb==int(impl[i]['actual_bytes']) and bits==int(impl[i]['payload_bits']) and row['impl_sha_match']): bad.append(i)
    res={'n':len(rows),'total_bytes':total,'rate_target_total':sum(int(rate[i]['cache256_no17']) for i in man),'decode_raw_equal':sum(r['raw_equal'] for r in rows),'rate_match':sum(1 for r in rows if r['delta']==0),'impl_actual_bytes_match':sum(r['impl_actual_bytes_match'] for r in rows),'impl_payload_bits_match':sum(r['impl_payload_bits_match'] for r in rows),'impl_sha_match':sum(r['impl_sha_match'] for r in rows),'bad':bad[:20],'rows':rows}
    json.dump(res,open(out,'w'),indent=1)
    print({k:res[k] for k in ['n','total_bytes','rate_target_total','decode_raw_equal','rate_match','impl_actual_bytes_match','impl_payload_bits_match','impl_sha_match']},'bad',len(bad))
if __name__=='__main__': main()