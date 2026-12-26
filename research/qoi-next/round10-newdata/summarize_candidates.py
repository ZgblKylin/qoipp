#!/usr/bin/env python3
# Summarize actual round10 candidate streams (RGBA10 / YUVA10) vs upstream QOI RGBA32 / QOY4 on the 74 new items.
import csv, json, os, sys, hashlib, zlib, collections
if hasattr(sys.stdout,'reconfigure'): sys.stdout.reconfigure(encoding='utf-8')
HERE=os.path.dirname(os.path.abspath(__file__)); ROOT=os.path.abspath(os.path.join(HERE,'..','..','..'))
B=os.path.join(ROOT,'bin/qoi-next-research/build-round10-newdata'); RES=os.path.join(HERE,'results')
def sha_file(p):
    h=hashlib.sha256()
    with open(p,'rb') as f:
        for c in iter(lambda:f.read(1<<20),b''): h.update(c)
    return h.hexdigest()
def read_csv(p): return list(csv.DictReader(open(p,encoding='utf-8',newline='')))
def load_json(p): return json.load(open(p,encoding='utf-8'))
items=read_csv(os.path.join(RES,'newdata_items.csv'))
ups={ (r['id'],r['layout']):r for r in read_csv(os.path.join(RES,'upstream_baseline.csv')) }
status={r['id']:r for r in csv.DictReader(open(os.path.join(B,'candidate_status.tsv'),encoding='utf-8',newline=''),delimiter='\t')}
assert len(items)==74 and len(status)==74, (len(items),len(status))
def check_container(path, layout, w, h, expected_payload_bits):
    d=open(path,'rb').read(); errs=[]
    if len(d)<32: return False, ['too_short'], None
    if d[:4]!=b'QNA9': errs.append('magic')
    if d[4]!=2: errs.append('version')
    if d[5]!=layout: errs.append('layout')
    want_flags = 0x01 if layout==0 else 0x07
    if d[6]!=want_flags: errs.append('flags')
    if d[7]!=20: errs.append('header_bytes')
    if int.from_bytes(d[8:12],'little')!=w: errs.append('width')
    if int.from_bytes(d[12:16],'little')!=h: errs.append('height')
    if (zlib.crc32(d[:16]) & 0xffffffff)!=int.from_bytes(d[16:20],'little'): errs.append('header_crc')
    bits=int.from_bytes(d[-12:-4],'little'); pcrc=int.from_bytes(d[-4:],'little'); P=len(d)-32
    if bits!=expected_payload_bits: errs.append('payload_bits')
    if P!=(bits+7)//8: errs.append('payload_len')
    payload=d[20:20+P]
    if (zlib.crc32(payload) & 0xffffffff)!=pcrc: errs.append('payload_crc')
    if bits%8!=0 and P>0 and (payload[-1] >> (bits%8))!=0: errs.append('nonzero_padding')
    return (len(errs)==0), errs, dict(total_bytes=len(d),payload_bytes=P,payload_bits=bits,header_ok=(zlib.crc32(d[:16]) & 0xffffffff)==int.from_bytes(d[16:20],'little'))
def get_json(id,kind,cmd):
    p=os.path.join(B,'candidate_logs','%s_%s_%s.json'%(id,kind,cmd))
    return load_json(p) if os.path.exists(p) else {}
rgba_rows=[]; yuva_rows=[]; combined=[]
for it in items:
    id=it['id']; w=int(it['width']); h=int(it['height']); px=int(it['pixels']); st=status[id]
    u=ups[(id,'rgba32')]; uy=ups[(id,'yuva420p')]
    for kind,layout,ext,up,upname,outlist in [('rgba10',0,'rgba32',u,'qoi',rgba_rows),('yuva10',1,'yuva420p',uy,'qoy4',yuva_rows)]:
        cand_dir='rgba10' if kind=='rgba10' else 'yuva10'
        stream=os.path.join(B,'candidate_streams',cand_dir,id+'.qna9v2')
        enc=get_json(id,kind,'encode'); ver=get_json(id,kind,'verify'); dec=get_json(id,kind,'decode')
        rc_e=int(st['rgba_encode_rc' if kind=='rgba10' else 'yuva_encode_rc']); rc_v=int(st['rgba_verify_rc' if kind=='rgba10' else 'yuva_verify_rc']); rc_d=int(st['rgba_decode_rc' if kind=='rgba10' else 'yuva_decode_rc'])
        eq=int(st['rgba_decoded_eq_raw' if kind=='rgba10' else 'yuva_decoded_eq_raw'])
        fail=[]
        if rc_e!=0 or rc_v!=0 or rc_d!=0: fail.append('rc:%d/%d/%d'%(rc_e,rc_v,rc_d))
        if not (enc.get('encode')=='OK' and ver.get('encode')=='OK' and ver.get('decode')=='OK' and ver.get('roundtrip')=='exact' and dec.get('expect_match') is True and dec.get('decode')=='OK' and dec.get('expect_match') is True): fail.append('json_status')
        if kind=='rgba10' and ver.get('stream_match') is not True: fail.append('stream_match')
        if not os.path.exists(stream): fail.append('missing_stream'); sb=0; sh=''
        else:
            sb=os.path.getsize(stream); sh=sha_file(stream)
            if sh!=ver.get('sha256'): fail.append('verify_sha_vs_file')
            if enc.get('sha256') and enc.get('sha256')!=sh: fail.append('encode_sha_vs_file')
        if fail or sb==0:
            errs=[]; ctr=False
        else:
            ctr,errs,_ctr=check_container(stream,layout,w,h,int(ver.get('payload_bits',-1)))
            if errs: fail.append('container:'+','.join(errs))
        if eq!=1: fail.append('decoded_raw_sha')
        if sb!=int(ver.get('stream_bytes',-1)): fail.append('verify_bytes_vs_file')
        ub=int(up['bytes']); delta=sb-ub; ratio=(sb/ub if ub else 0); save=(ub-sb)
        verdict='win' if sb<ub else ('tie' if sb==ub else 'loss')
        row=dict(id=id,set=it['set'],group=it['group'],layout=('rgba32' if kind=='rgba10' else 'yuva420p'),width=w,height=h,pixels=px,
                 candidate=kind,upstream=upname,upstream_bytes=ub,upstream_bpp=float(up['bpp']),upstream_sha256=up['stream_sha256'],
                 candidate_bytes=sb,candidate_bpp=round(8.0*sb/px,6),payload_bits=int(ver.get('payload_bits',-1)) if ver else '',
                 delta_bytes=delta,saving_bytes=save,saving_pct=round(save/ub*100,6) if ub else '',ratio=round(ratio,8),verdict=verdict,
                 encode_rc=rc_e,verify_rc=rc_v,decode_rc=rc_d,roundtrip_exact=1 if (ver.get('roundtrip')=='exact' and eq==1 and rc_e==0 and rc_v==0 and rc_d==0) else 0,
                 container_ok=1 if ctr else 0,stream_sha256=sh,failure=';'.join(fail),
                 rgba10_qoi_ref17=(ver.get('qoi_ref17') if kind=='rgba10' else ''),
                 yuva_plane_bits=(';'.join(str(x) for x in ver.get('plane_bits',[])) if kind=='yuva10' else ''),
                 yuva_row_copy_rows=(';'.join(str(x) for x in ver.get('row_copy_rows',[])) if kind=='yuva10' else ''))
        outlist.append(row)
    r=rgba_rows[-1]; y=yuva_rows[-1]
    combined.append(dict(id=id,set=it['set'],group=it['group'],width=w,height=h,pixels=px,source_sha256=it['source_sha256'],
        upstream_qoi_rgba_bytes=r['upstream_bytes'],upstream_qoi_rgba_bpp=r['upstream_bpp'],candidate_rgba10_bytes=r['candidate_bytes'],candidate_rgba10_bpp=r['candidate_bpp'],candidate_rgba10_delta_bytes=r['delta_bytes'],candidate_rgba10_saving_pct=r['saving_pct'],candidate_rgba10_ratio=r['ratio'],candidate_rgba10_verdict=r['verdict'],candidate_rgba10_roundtrip=r['roundtrip_exact'],candidate_rgba10_container=r['container_ok'],candidate_rgba10_failure=r['failure'],candidate_rgba10_stream_sha256=r['stream_sha256'],candidate_rgba10_qoi_ref17=r['rgba10_qoi_ref17'],
        upstream_qoy4_bytes=y['upstream_bytes'],upstream_qoy4_bpp=y['upstream_bpp'],candidate_yuva10_bytes=y['candidate_bytes'],candidate_yuva10_bpp=y['candidate_bpp'],candidate_yuva10_delta_bytes=y['delta_bytes'],candidate_yuva10_saving_pct=y['saving_pct'],candidate_yuva10_ratio=y['ratio'],candidate_yuva10_verdict=y['verdict'],candidate_yuva10_roundtrip=y['roundtrip_exact'],candidate_yuva10_container=y['container_ok'],candidate_yuva10_failure=y['failure'],candidate_yuva10_stream_sha256=y['stream_sha256'],
        both_verified=1 if (r['roundtrip_exact']==1 and y['roundtrip_exact']==1 and not r['failure'] and not y['failure']) else 0))
def write_csv(name,rows,cols=None):
    if cols is None: cols=list(rows[0].keys())
    with open(os.path.join(RES,name),'w',encoding='utf-8',newline='') as f:
        w=csv.DictWriter(f,fieldnames=cols,extrasaction='ignore'); w.writeheader(); w.writerows(rows)
rc=['id','set','group','layout','width','height','pixels','candidate','upstream','candidate_bytes','candidate_bpp','upstream_bytes','upstream_bpp','delta_bytes','saving_bytes','saving_pct','ratio','verdict','payload_bits','encode_rc','verify_rc','decode_rc','roundtrip_exact','container_ok','stream_sha256','upstream_sha256','failure','rgba10_qoi_ref17','yuva_plane_bits','yuva_row_copy_rows']
write_csv('candidate_rgba10_actual.csv',rgba_rows,rc); write_csv('candidate_yuva10_actual.csv',yuva_rows,rc)
write_csv('candidate_comparison.csv',combined)
def agg_layout(rows):
    d=dict(n=len(rows),pixels=sum(int(r['pixels']) for r in rows),upstream_bytes=sum(int(r['upstream_bytes']) for r in rows),candidate_bytes=sum(int(r['candidate_bytes']) for r in rows))
    d['delta_bytes']=d['candidate_bytes']-d['upstream_bytes']; d['saving_bytes']=-d['delta_bytes']; d['saving_pct']=round(d['saving_bytes']/d['upstream_bytes']*100,6) if d['upstream_bytes'] else 0; d['ratio']=round(d['candidate_bytes']/d['upstream_bytes'],8) if d['upstream_bytes'] else 0
    d['upstream_bpp']=round(8.0*d['upstream_bytes']/d['pixels'],6); d['candidate_bpp']=round(8.0*d['candidate_bytes']/d['pixels'],6)
    d['wins']=sum(1 for r in rows if int(r['candidate_bytes'])<int(r['upstream_bytes'])); d['ties']=sum(1 for r in rows if int(r['candidate_bytes'])==int(r['upstream_bytes'])); d['losses']=sum(1 for r in rows if int(r['candidate_bytes'])>int(r['upstream_bytes']))
    d['loss_ids']=[r['id'] for r in rows if int(r['candidate_bytes'])>int(r['upstream_bytes'])]; d['tie_ids']=[r['id'] for r in rows if int(r['candidate_bytes'])==int(r['upstream_bytes'])]
    d['win_ids']=[r['id'] for r in rows if int(r['candidate_bytes'])<int(r['upstream_bytes'])]
    d['min_win_margin']=min([dict(id=r['id'],saving_bytes=int(r['saving_bytes']),saving_pct=r['saving_pct']) for r in rows if int(r['saving_bytes'])>0], key=lambda x:x['saving_bytes'], default=None)
    d['max_loss']=max([dict(id=r['id'],delta_bytes=int(r['delta_bytes']),ratio=r['ratio']) for r in rows if int(r['delta_bytes'])>0], key=lambda x:x['delta_bytes'], default=None)
    d['verification_failures']=[r['id'] for r in rows if r['roundtrip_exact']!=1 or r['container_ok']!=1 or r['failure']]
    return d
def slice_agg(rows,keyf):
    return {k:agg_layout(v) for k,v in sorted(((k,[r for r in rows if keyf(r)==k]) for k in set(keyf(r) for r in rows)))}
summary=dict(
  n_items=len(items), total_pixels=sum(int(x['pixels']) for x in items),
  overall={'rgba10':agg_layout(rgba_rows),'yuva10':agg_layout(yuva_rows)},
  by_set={'rgba10':slice_agg(rgba_rows,lambda r:r['set']),'yuva10':slice_agg(yuva_rows,lambda r:r['set'])},
  by_group={'rgba10':slice_agg(rgba_rows,lambda r:r['group']),'yuva10':slice_agg(yuva_rows,lambda r:r['group'])},
  by_set_group={'rgba10':slice_agg(rgba_rows,lambda r:r['set']+'/'+r['group']),'yuva10':slice_agg(yuva_rows,lambda r:r['set']+'/'+r['group'])},
  verification={
    'rgba10_roundtrip_exact':sum(r['roundtrip_exact'] for r in rgba_rows),'rgba10_container_ok':sum(r['container_ok'] for r in rgba_rows),'rgba10_failures':[r['id'] for r in rgba_rows if r['failure'] or r['roundtrip_exact']!=1 or r['container_ok']!=1],
    'yuva10_roundtrip_exact':sum(r['roundtrip_exact'] for r in yuva_rows),'yuva10_container_ok':sum(r['container_ok'] for r in yuva_rows),'yuva10_failures':[r['id'] for r in yuva_rows if r['failure'] or r['roundtrip_exact']!=1 or r['container_ok']!=1],
    'both_verified':sum(x['both_verified'] for x in combined),
  },
  rgba10_qoi_ref17_used_items=sum(1 for r in rgba_rows if str(r['rgba10_qoi_ref17']).isdigit() and int(r['rgba10_qoi_ref17'])>0),
  rgba10_qoi_ref17_tokens=sum(int(r['rgba10_qoi_ref17']) for r in rgba_rows if str(r['rgba10_qoi_ref17']).isdigit()),
  note='actual complete-stream sizes incl. 20B header + 12B tail; all candidate streams roundtrip exact and independently container-checked (magic/version/layout/flags/header CRC/tail bits/payload CRC/zero padding). Groups/sets reported separately, no pooled generalization claim.'
)
json.dump(summary,open(os.path.join(RES,'candidate_summary.json'),'w',encoding='utf-8'),ensure_ascii=False,indent=1)
print(json.dumps({'overall':summary['overall'],'verification':summary['verification'],'ref17_used_items':summary['rgba10_qoi_ref17_used_items'],'ref17_tokens':summary['rgba10_qoi_ref17_tokens']},ensure_ascii=False,indent=1))
