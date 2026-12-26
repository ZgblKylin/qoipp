import csv, hashlib, json, os, collections
def rd(p): return list(csv.DictReader(open(p,encoding='utf-8-sig')))
out={}
my=rd('research/qoi-next/mem10/results/matrix_yuv9.csv')
out['matrix_yuv9']={'rows':len(my),'all_ok':sum(r.get('all_ok')=='1' for r in my),'expected_match':sum(r.get('expected_match')=='1' for r in my),'bytes_equal':sum(r.get('bytes_equal')=='1' for r in my),'dec_row_ip_eq':sum(r.get('dec_row_ip_eq')=='1' for r in my),'actual_bytes_sum':sum(int(r.get('actual_bytes') or 0) for r in my),'ref_bytes_sum':sum(int(r.get('ref_bytes') or 0) for r in my),'max_stage_peak_row':max(int(r.get('stage_peak_row') or 0) for r in my)}
mv=rd('research/qoi-next/mem10/results/matrix_yuva10.csv')
out['matrix_yuva10']={'rows':len(mv),'all_ok':sum(r.get('all_ok')=='1' for r in mv),'actual_match':sum(r.get('actual_match')=='1' for r in mv),'dec_row_ip_eq':sum(r.get('dec_row_ip_eq')=='1' for r in mv),'actual_bytes_sum':sum(int(r.get('actual_bytes') or 0) for r in mv),'max_stage_peak_row':max(int(r.get('stage_peak_row') or 0) for r in mv)}
b=rd('research/qoi-next/mem10/results/boundary.csv')
out['boundary']={'rows':len(b),'cols':list(b[0].keys())[:20],'passed_1':sum(1 for r in b if r.get('ok') in ('1','true','True'))}
# sha manifest check
sh=rd('research/qoi-next/mem10/results/streams_sha256.csv')
cnt=collections.Counter(r['stream_set'] for r in sh); out['sha_sets']=dict(cnt)
ok=0; bad=[]
for r in sh:
    if r['stream_set']!='yuv9_prototype_flags7': continue
    p='bin/qoi-next-research/build-mem10/streams/yuv9/'+r['id']+'.qny9-flags7'
    if os.path.exists(p) and hashlib.sha256(open(p,'rb').read()).hexdigest()==r['sha256']: ok+=1
    else: bad.append(r['id'])
out['yuv9_stream_sha_match']=ok; out['yuv9_sha_bad']=len(bad)
print(json.dumps(out,indent=1)[:3000])
json.dump(out,open('research/qoi-next/round10-verify/results/mem10_crosscheck.json','w'),indent=1)