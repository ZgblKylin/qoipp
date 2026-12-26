import csv,os,sys,json,hashlib
sys.stdout.reconfigure(encoding='utf-8')
root=r'E:\Git\qoipp\.agents\worktrees\feat-qoi-next'
B=os.path.join(root,'bin/qoi-next-research/build-round10-newdata')
R=os.path.join(root,'research/qoi-next/round10-newdata')
def read(p): return list(csv.DictReader(open(p,encoding='utf-8-sig',newline='')))
rec=read(os.path.join(root,'research/qoi-next/yuv9/results/round9_newdata_flags7.csv'))
rec_ver=read(os.path.join(root,'research/qoi-next/round9-verify/stream_verify_yuv9_newdata.csv'))
items=read(os.path.join(root,'research/qoi-next/round9-newdata/results/video_items.csv'))
ind=read(os.path.join(B,'video14_independent.csv'))
rec_by={r['id']:r for r in rec}; rv_by={r['id']:r for r in rec_ver}; it_by={r['id']:r for r in items}
sha={}
for line in open(os.path.join(B,'video14_sha.tsv'),encoding='utf-8'):
    id,sz,h,raw=line.rstrip('\n').split('\t'); sha[id]=dict(stream_bytes=int(sz),stream_sha256=h,raw_sha256=raw)
bad=[]; rows=[]
for r in ind:
    id=r['id']; it=it_by[id]; rr=rec_by[id]; vv=rv_by[id]; sh=sha[id]
    checks=dict(header_ok=r['header_ok']=='1',container_ok=r['container_ok']=='1',decode_ok=r['decode_ok']=='1',raw_equal=r['raw_equal']=='1',reencode_equal=r['reencode_equal']=='1',expected_match=int(r['expected_bytes'])==int(rr['encoded_bytes']),ref_match=int(r['ref'])==int(rr['qoy_ref']),raw_sha_match=sh['raw_sha256']==it['i420_sha256'],recorded_actual_match=int(sh['stream_bytes'])==int(rr['encoded_bytes']),recorded_verify_match=(int(r['actual_bytes'])==int(vv['actual_bytes']) and int(r['payload_bits'])==int(vv['payload_bits'])) )
    if not all(checks.values()): bad.append((id,[k for k,v in checks.items() if not v]))
    actual=int(r['actual_bytes']); qoy=int(r['ref']); delta=actual-qoy
    rows.append(dict(id=id,group=it['group'],width=int(r['w']),height=int(r['h']),raw_bytes=int(rr['raw_bytes']),payload_bits=int(r['payload_bits']),actual_bytes=actual,qoy_ref=qoy,delta_bytes=delta,saving_bytes=-delta,saving_pct=round(-delta/qoy*100,6),ratio=round(actual/qoy,8),strict_win=int(actual<qoy),recorded_expected_bytes=int(r['expected_bytes']),payload_bits_ok=int(r['payload_bits']==r['reenc_payload_bits']),stream_sha256=sh['stream_sha256'],raw_sha256=sh['raw_sha256'],**{k:int(v) for k,v in checks.items()}))
tot_actual=sum(r['actual_bytes'] for r in rows); tot_qoy=sum(r['qoy_ref'] for r in rows)
res=dict(task='video14_flags7_reconcile',note='existing round9 new video I420 frames (8 screen recording + 6 4K test video); NOT included in 306 totals; all fields from actual regenerated flags=7 streams and independent decoder/re-encoder',source_record='research/qoi-next/yuv9/results/round9_newdata_flags7.csv',verifier='round9-verify/stream_verify_yuv9_independent.cpp (compiled read-only into ignored build)',n=len(rows),raw_sha_match=sum(r['raw_sha_match'] for r in rows),regenerated_streams=len(rows),recorded_actual_match=sum(r['recorded_actual_match'] for r in rows),recorded_verify_match=sum(r['recorded_verify_match'] for r in rows),payload_bits_ok=sum(r['payload_bits_ok'] for r in rows),header_ok=sum(r['header_ok'] for r in rows),container_ok=sum(r['container_ok'] for r in rows),decode_ok=sum(r['decode_ok'] for r in rows),raw_equal=sum(r['raw_equal'] for r in rows),reencode_equal=sum(r['reencode_equal'] for r in rows),actual_total=tot_actual,qoy_total=tot_qoy,delta=-sum(r['saving_bytes'] for r in rows),saving_pct=round((tot_qoy-tot_actual)/tot_qoy*100,6),ratio=round(tot_actual/tot_qoy,8),wins=sum(r['strict_win'] for r in rows),equal=sum(1 for r in rows if r['actual_bytes']==r['qoy_ref']),losses=sum(1 for r in rows if r['actual_bytes']>r['qoy_ref']),min_saving=min(rows,key=lambda r:r['saving_bytes']),max_saving=max(rows,key=lambda r:r['saving_bytes']),bad=bad,rows=rows)
os.makedirs(os.path.join(R,'results'),exist_ok=True)
json.dump(res,open(os.path.join(R,'results/video14_actual_reconcile.json'),'w',encoding='utf-8'),ensure_ascii=False,indent=1)
with open(os.path.join(R,'results/video14_actual.csv'),'w',encoding='utf-8',newline='') as f:
    cols=['id','group','width','height','raw_bytes','payload_bits','actual_bytes','qoy_ref','delta_bytes','saving_bytes','saving_pct','ratio','strict_win','recorded_expected_bytes','payload_bits_ok','header_ok','container_ok','decode_ok','raw_equal','reencode_equal','raw_sha_match','recorded_actual_match','recorded_verify_match','stream_sha256','raw_sha256']
    w=csv.DictWriter(f,fieldnames=cols,extrasaction='ignore'); w.writeheader(); w.writerows(rows)
print(json.dumps({k:v for k,v in res.items() if k not in ('rows',)},ensure_ascii=False,indent=1))
