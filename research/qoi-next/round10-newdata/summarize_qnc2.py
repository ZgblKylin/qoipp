#!/usr/bin/env python3
# Final round10 actual results: formal C99 QNC2 RGBA (0x04) / YUVA baseline (0x05) / YUVA ROWRUN (0x0D) on 74 new items.
# Cross-checks against frozen container10 qnc2_tool and QNA9v2 intermediate streams (RGBA10 / YUVA10).
import collections, csv, json, os, re, sys, hashlib, zlib
if hasattr(sys.stdout,'reconfigure'): sys.stdout.reconfigure(encoding='utf-8')
HERE=os.path.dirname(os.path.abspath(__file__)); ROOT=os.path.abspath(os.path.join(HERE,'..','..','..'))
B=os.path.join(ROOT,'bin/qoi-next-research/build-round10-newdata'); RES=os.path.join(HERE,'results')
def rd(p): return open(p,'rb').read()
def sha(b): return hashlib.sha256(b).hexdigest()
def rcsv(p,delim=','):
    with open(p,newline='',encoding='utf-8-sig') as f: return list(csv.DictReader(f,delimiter=delim))
items=rcsv(os.path.join(RES,'newdata_items.csv')); item_by={x['id']:x for x in items}
ups={(r['id'],r['layout']):r for r in rcsv(os.path.join(RES,'upstream_baseline.csv'))}
comp={r['id']:r for r in rcsv(os.path.join(RES,'candidate_comparison.csv'))}
fq={ (r['fmt'],r['id']):r for r in rcsv(os.path.join(B,'formal_status.tsv'),'\t') }
qbase={r['id']:r for r in rcsv(os.path.join(B,'qnc2_status_base.tsv'),'\t')}
qrow={r['id']:r for r in rcsv(os.path.join(B,'qnc2_status_rowrun.tsv'),'\t')}
assert len(fq)==222 and len(qbase)==74 and len(qrow)==74, (len(fq),len(qbase),len(qrow))
def parse_qnc2(data):
    errs=[]; H=None
    if len(data)<12: return None,['too_short']
    if data[:4]!=b'QNC2': errs.append('magic')
    lf=data[4]; pos=5
    def uleb(pos):
        v=0; sh=0; n=0; last=0
        while True:
            if pos>=len(data): raise ValueError('truncated uleb')
            b=data[pos]; pos+=1; n+=1; last=b; v |= (b&0x7f)<<sh; sh+=7
            if not (b&0x80): break
            if n>=3: raise ValueError('uleb too long')
        if n>1 and last==0: raise ValueError('noncanonical uleb')
        if v>65536: raise ValueError('uleb limit')
        return v,pos,n
    try:
        w,pos,nw=uleb(5); h,pos,nh=uleb(pos); H=pos
    except Exception as e: return None,errs+['uleb:'+str(e)]
    if H!=4+1+nw+nh: errs.append('header_len')
    if len(data)<=H+4: errs.append('too_short_payload')
    crc=int.from_bytes(data[-4:],'little'); calc=zlib.crc32(data[:-4]) & 0xffffffff
    if crc!=calc: errs.append('crc')
    return dict(layoutflags=lf,width=w,height=h,header_bytes=H,payload_bytes=len(data)-H-4,total_bytes=len(data),crc_ok=(crc==calc),errs=errs),errs
def parse_stats(text):
    d={}
    for m in re.finditer(r'([A-Za-z_]+)=([^\s]+)',text):
        k,v=m.group(1),m.group(2)
        try: d[k]=int(v)
        except ValueError: d[k]=v
    return d
fmt_meta={'rgba':dict(layoutflags=0x04,raw='rgba32',up='rgba32',upname='qoi'),'yuva':dict(layoutflags=0x05,raw='yuva420p',up='yuva420p',upname='qoy4'),'yuvar':dict(layoutflags=0x0D,raw='yuva420p',up='yuva420p',upname='qoy4')}
fatal=[]; long_rows=[]; wide=[]
for it in items:
    id=it['id']; w=int(it['width']); h=int(it['height']); px=int(it['pixels'])
    mid=dict()
    for fmt,meta in fmt_meta.items():
        st=fq[(fmt,id)]; stream_path=os.path.join(B,'formal/streams',fmt,id+'.qnc2'); data=rd(stream_path)
        hdr,errs=parse_qnc2(data); fail=[]
        if errs: fail+=['container:'+','.join(errs)]
        if hdr and (hdr['layoutflags']!=meta['layoutflags'] or hdr['width']!=w or hdr['height']!=h): fail.append('header_fields')
        if hdr: fail+=['crc'] if not hdr['crc_ok'] else []
        if any(int(st[k])!=0 for k in ('roundtrip_rc','decode_rc','header_rc')): fail.append('rc')
        if int(st['decoded_eq_raw'])!=1: fail.append('decoded_sha')
        rtlog=open(os.path.join(B,'formal/logs','%s_%s_roundtrip.txt'%(id,fmt)),encoding='utf-8').read().strip()
        hlog=open(os.path.join(B,'formal/logs','%s_%s_header.txt'%(id,fmt)),encoding='utf-8').read().strip()
        if not rtlog.startswith('OK roundtrip'): fail.append('roundtrip_log')
        m=re.search(r'stream=(\d+)',rtlog)
        if m and int(m.group(1))!=len(data): fail.append('roundtrip_bytes')
        if not hlog.startswith('status=0'): fail.append('header_log')
        mh=re.search(r'header_size=(\d+)',hlog)
        if mh and hdr and int(mh.group(1))!=hdr['header_bytes']: fail.append('header_size')
        if st['stream_sha256']!=sha(data): fail.append('status_sha_vs_file')
        # comparison vs upstream
        up=ups[(id,meta['up'])]; ub=int(up['bytes']); sb=len(data); delta=sb-ub
        verdict='win' if sb<ub else ('tie' if sb==ub else 'loss')
        # payload bits / stats from container10 logs where payload-equivalent
        qmode='base' if fmt=='yuva' else ('rowrun' if fmt=='yuvar' else None)
        stats={}
        if qmode:
            txt=open(os.path.join(B,'qnc2/logs','%s_%s_encode.txt'%(id,qmode)),encoding='utf-8').read()
            stats=parse_stats(txt)
            pbits=stats.get('payload_bits')
            if not isinstance(pbits,int): fail.append('payload_bits')
            if hdr and hdr['payload_bytes']!=(pbits+7)//8: fail.append('payload_bytes_vs_bits')
        else:
            vr=json.load(open(os.path.join(B,'candidate_logs','%s_rgba10_verify.json'%id),encoding='utf-8')); pbits=int(vr['payload_bits'])
            stats={'payload_bits':pbits,'payload_bytes':(pbits+7)//8,'pad':0}
            if hdr and hdr['payload_bytes']!=stats['payload_bytes']: fail.append('payload_bytes_vs_bits')
        # cross-check formal C99 against container10 qnc2_tool stream bytes
        if fmt in ('yuva','yuvar'):
            qp=os.path.join(B,'qnc2/streams',('base' if fmt=='yuva' else 'rowrun'),id+'.qnc2')
            eq_c=os.path.exists(qp) and rd(qp)==data; qstatus=qbase[id] if fmt=='yuva' else qrow[id]
            if not eq_c: fail.append('container10_stream_diff')
            if any(int(qstatus[k])!=0 for k in ('encode_rc','verify_rc','decode_rc','chunk_decode_rc')) or int(qstatus['decoded_eq_raw'])!=1 or int(qstatus['chunk_decoded_eq_raw'])!=1: fail.append('container10_status')
            vlog=open(os.path.join(B,'qnc2/logs','%s_%s_verify.txt'%(id,('base' if fmt=='yuva' else 'rowrun'))),encoding='utf-8').read()
            if 'equal=1' not in vlog: fail.append('container10_verify')
        else: eq_c=True
        # intermediate QNA9v2 payload comparison
        inter_bytes=None; inter_payload_equal=None; inter_delta=None
        if fmt=='rgba': ip=os.path.join(B,'candidate_streams/rgba10',id+'.qna9v2')
        elif fmt=='yuva': ip=os.path.join(B,'candidate_streams/yuva10',id+'.qna9v2')
        else: ip=os.path.join(B,'candidate_streams/yuva10',id+'.qna9v2')
        if os.path.exists(ip):
            ib=rd(ip); inter_bytes=len(ib); inter_delta=sb-inter_bytes
            if fmt in ('rgba','yuva'):
                inter_payload_equal=(ib[20:-12]==data[hdr['header_bytes']:-4]);
                if not inter_payload_equal: fail.append('payload_mismatch_vs_intermediate')
            else:
                inter_payload_equal=False # ROWRUN payload differs by syntax; container delta only descriptive
        bpp=round(8.0*sb/px,6)
        row=dict(fmt=fmt,id=id,set=it['set'],group=it['group'],layout=meta['raw'],width=w,height=h,pixels=px,source_sha256=it['source_sha256'],
                 candidate_bytes=sb,candidate_bpp=bpp,header_bytes=(hdr['header_bytes'] if hdr else -1),payload_bytes=(hdr['payload_bytes'] if hdr else -1),payload_bits=pbits,
                 stream_sha256=sha(data),roundtrip_rc=int(st['roundtrip_rc']),decode_rc=int(st['decode_rc']),header_rc=int(st['header_rc']),decoded_eq_raw=int(st['decoded_eq_raw']),container_ok=1 if not errs else 0,roundtrip_exact=1 if not fail else 0,failure=';'.join(fail),
                 upstream=meta['upname'],upstream_bytes=ub,upstream_bpp=float(up['bpp']),upstream_sha256=up['stream_sha256'],delta_bytes=delta,saving_bytes=-delta,saving_pct=round(-delta/ub*100,6),ratio=round(sb/ub,8),verdict=verdict,
                 intermediate_qna9v2_bytes=inter_bytes,intermediate_delta_bytes=inter_delta,intermediate_payload_equal=inter_payload_equal,
                 container10_stream_equal=int(eq_c), rg17_tokens=(int(comp[id]['candidate_rgba10_qoi_ref17']) if fmt=='rgba' and comp[id]['candidate_rgba10_qoi_ref17']!='' else ''),
                 rowrun_const_rows=stats.get('const_rows',''),rowrun_repeat_rows=stats.get('repeat_rows',''),rowrun_const_runs=stats.get('const_runs',''),rowrun_repeat_runs=stats.get('repeat_runs',''),rowrun_coded_rows=stats.get('coded_rows',''))
        long_rows.append(row); mid[fmt]=row
        if fail: fatal.append((fmt,id,fail))
    r=mid['rgba']; y=mid['yuva']; yr=mid['yuvar']
    rbv_delta=yr['candidate_bytes']-y['candidate_bytes']; rbv_verdict='win' if rbv_delta<0 else ('tie' if rbv_delta==0 else 'loss')
    wide.append(dict(id=id,set=it['set'],group=it['group'],width=w,height=h,pixels=px,source_sha256=it['source_sha256'],
        upstream_qoi_rgba_bytes=r['upstream_bytes'],qnc2_rgba_bytes=r['candidate_bytes'],qnc2_rgba_bpp=r['candidate_bpp'],qnc2_rgba_payload_bits=r['payload_bits'],qnc2_rgba_delta_bytes=r['delta_bytes'],qnc2_rgba_saving_pct=r['saving_pct'],qnc2_rgba_ratio=r['ratio'],qnc2_rgba_verdict=r['verdict'],qnc2_rgba_roundtrip=r['roundtrip_exact'],qnc2_rgba_stream_sha256=r['stream_sha256'],qnc2_rgba_failure=r['failure'],
        upstream_qoy4_yuva_bytes=y['upstream_bytes'],qnc2_yuva_base_bytes=y['candidate_bytes'],qnc2_yuva_base_bpp=y['candidate_bpp'],qnc2_yuva_base_payload_bits=y['payload_bits'],qnc2_yuva_base_delta_bytes=y['delta_bytes'],qnc2_yuva_base_saving_pct=y['saving_pct'],qnc2_yuva_base_ratio=y['ratio'],qnc2_yuva_base_verdict=y['verdict'],qnc2_yuva_base_roundtrip=y['roundtrip_exact'],qnc2_yuva_base_stream_sha256=y['stream_sha256'],qnc2_yuva_base_failure=y['failure'],
        qnc2_yuvar_bytes=yr['candidate_bytes'],qnc2_yuvar_bpp=yr['candidate_bpp'],qnc2_yuvar_payload_bits=yr['payload_bits'],qnc2_yuvar_delta_bytes=yr['delta_bytes'],qnc2_yuvar_saving_pct=yr['saving_pct'],qnc2_yuvar_ratio=yr['ratio'],qnc2_yuvar_verdict=yr['verdict'],qnc2_yuvar_roundtrip=yr['roundtrip_exact'],qnc2_yuvar_stream_sha256=yr['stream_sha256'],qnc2_yuvar_failure=yr['failure'],
        qnc2_rowrun_minus_base_bytes=rbv_delta,qnc2_rowrun_vs_base_saving_pct=round(-rbv_delta/y['candidate_bytes']*100,6),qnc2_rowrun_vs_base_verdict=rbv_verdict,qnc2_rowrun_base_ratio=round(yr['candidate_bytes']/y['candidate_bytes'],8),
        rgba10_intermediate_bytes=comp[id]['candidate_rgba10_bytes'],yuva10_intermediate_bytes=comp[id]['candidate_yuva10_bytes'],
        qnc2_rgba_minus_intermediate=comp[id]['candidate_rgba10_bytes'] and int(r['candidate_bytes'])-int(comp[id]['candidate_rgba10_bytes']),
        qnc2_yuva_base_minus_intermediate=int(y['candidate_bytes'])-int(comp[id]['candidate_yuva10_bytes']),qnc2_yuvar_minus_intermediate=int(yr['candidate_bytes'])-int(comp[id]['candidate_yuva10_bytes']),
        qnc2_rowrun_const_rows=yr['rowrun_const_rows'],qnc2_rowrun_repeat_rows=yr['rowrun_repeat_rows'],qnc2_rowrun_const_runs=yr['rowrun_const_runs'],qnc2_rowrun_repeat_runs=yr['rowrun_repeat_runs'],
        both_verified=1 if (r['roundtrip_exact']==1 and y['roundtrip_exact']==1 and yr['roundtrip_exact']==1) else 0))
def write_csv(name,rows):
    with open(os.path.join(RES,name),'w',encoding='utf-8',newline='') as f:
        w=csv.DictWriter(f,fieldnames=list(rows[0].keys()),extrasaction='ignore'); w.writeheader(); w.writerows(rows)
write_csv('formal_qnc2_actual_long.csv',long_rows); write_csv('formal_qnc2_comparison.csv',wide)
def agg(rows, candkey, upkey):
    d={'n':len(rows),'pixels':sum(int(r['pixels']) for r in rows)}
    if candkey=='rowrun_vs_base':
        d['base_bytes']=sum(int(r['qnc2_yuva_base_bytes']) for r in rows); d['rowrun_bytes']=sum(int(r['qnc2_yuvar_bytes']) for r in rows); d['delta_bytes']=d['rowrun_bytes']-d['base_bytes']; d['saving_pct']=round(-d['delta_bytes']/d['base_bytes']*100,6) if d['base_bytes'] else 0; d['ratio']=round(d['rowrun_bytes']/d['base_bytes'],8) if d['base_bytes'] else 0
        d['wins']=sum(1 for r in rows if int(r['qnc2_yuvar_bytes'])<int(r['qnc2_yuva_base_bytes'])); d['ties']=sum(1 for r in rows if int(r['qnc2_yuvar_bytes'])==int(r['qnc2_yuva_base_bytes'])); d['losses']=len(rows)-d['wins']-d['ties']
        d['loss_ids']=[r['id'] for r in rows if int(r['qnc2_yuvar_bytes'])>int(r['qnc2_yuva_base_bytes'])]; d['tie_ids']=[r['id'] for r in rows if int(r['qnc2_yuvar_bytes'])==int(r['qnc2_yuva_base_bytes'])]; d['win_ids']=[r['id'] for r in rows if int(r['qnc2_yuvar_bytes'])<int(r['qnc2_yuva_base_bytes'])]
        return d
    d['upstream_bytes']=sum(int(r[upkey]) for r in rows); d['candidate_bytes']=sum(int(r[candkey]) for r in rows); d['delta_bytes']=d['candidate_bytes']-d['upstream_bytes']; d['saving_pct']=round(-d['delta_bytes']/d['upstream_bytes']*100,6) if d['upstream_bytes'] else 0; d['ratio']=round(d['candidate_bytes']/d['upstream_bytes'],8) if d['upstream_bytes'] else 0
    d['upstream_bpp']=round(8.0*d['upstream_bytes']/d['pixels'],6); d['candidate_bpp']=round(8.0*d['candidate_bytes']/d['pixels'],6)
    p=candkey[:-len('_bytes')]
    d['wins']=sum(1 for r in rows if r[p+'_verdict']=='win'); d['ties']=sum(1 for r in rows if r[p+'_verdict']=='tie'); d['losses']=sum(1 for r in rows if r[p+'_verdict']=='loss')
    d['loss_ids']=[r['id'] for r in rows if r[p+'_verdict']=='loss']; d['tie_ids']=[r['id'] for r in rows if r[p+'_verdict']=='tie']; d['win_ids']=[r['id'] for r in rows if r[p+'_verdict']=='win']
    d['min_win']=min([dict(id=r['id'],saving_bytes=int(r[upkey])-int(r[candkey]),saving_pct=r[p+'_saving_pct']) for r in rows if r[p+'_verdict']=='win'],key=lambda x:x['saving_bytes'],default=None)
    d['max_loss']=max([dict(id=r['id'],delta_bytes=int(r[candkey])-int(r[upkey]),ratio=r[p+'_ratio']) for r in rows if r[p+'_verdict']=='loss'],key=lambda x:x['delta_bytes'],default=None)
    return d
metrics={'rgba':('qnc2_rgba_bytes','upstream_qoi_rgba_bytes'),'yuva':('qnc2_yuva_base_bytes','upstream_qoy4_yuva_bytes'),'yuvar':('qnc2_yuvar_bytes','upstream_qoy4_yuva_bytes')}
summary=dict(n_items=len(wide),note='formal frozen C99 qnref CLI actual streams; QNC2 compact container; upstream QOI RGBA/QOY4 actual; QNA9v2 intermediate retained; groups/sets reported separately, no pooled generalization claim.')
for name,(ck,uk) in metrics.items():
    fn=lambda rows,ck=ck,uk=uk: agg(rows,ck,uk)
    res={'overall':fn(wide),'by_set':{},'by_group':{}}
    for sk in sorted(set(r['set'] for r in wide)): res['by_set'][sk]=fn([r for r in wide if r['set']==sk])
    for gk in sorted(set(r['group'] for r in wide)): res['by_group'][gk]=fn([r for r in wide if r['group']==gk])
    summary[name]=res
fnrb=lambda rows: agg(rows,'rowrun_vs_base',None)
summary['rowrun_vs_base']={'overall':fnrb(wide),'by_set':{k:fnrb([r for r in wide if r['set']==k]) for k in sorted(set(r['set'] for r in wide))},'by_group':{k:fnrb([r for r in wide if r['group']==k]) for k in sorted(set(r['group'] for r in wide))}}
summary['verification']=dict(rgba_roundtrip_exact=sum(r['roundtrip_exact'] for r in long_rows if r['fmt']=='rgba'),yuva_roundtrip_exact=sum(r['roundtrip_exact'] for r in long_rows if r['fmt']=='yuva'),yuvar_roundtrip_exact=sum(r['roundtrip_exact'] for r in long_rows if r['fmt']=='yuvar'),container_ok=sum(r['container_ok'] for r in long_rows),decoded_eq_raw=sum(r['decoded_eq_raw'] for r in long_rows),container10_stream_equal=sum(r['container10_stream_equal'] for r in long_rows if r['fmt'] in ('yuva','yuvar')),fatal=fatal)
summary['intermediate_checks']=dict(rgba_payload_equal_to_rgba10=sum(1 for r in long_rows if r['fmt']=='rgba' and r['intermediate_payload_equal']==True),yuva_payload_equal_to_yuva10=sum(1 for r in long_rows if r['fmt']=='yuva' and r['intermediate_payload_equal']==True),total_intermediate_rgba10_minus_formal_rgba=sum(int(r['intermediate_qna9v2_bytes'])-int(r['candidate_bytes']) for r in long_rows if r['fmt']=='rgba'),total_intermediate_yuva10_minus_formal_yuva=sum(int(r['intermediate_qna9v2_bytes'])-int(r['candidate_bytes']) for r in long_rows if r['fmt']=='yuva'),total_intermediate_yuva10_minus_formal_yuvar=sum(int(r['intermediate_qna9v2_bytes'])-int(r['candidate_bytes']) for r in long_rows if r['fmt']=='yuvar'),rgba17_tokens_total=sum(int(r['rg17_tokens']) for r in long_rows if r['fmt']=='rgba' and r['rg17_tokens']!=''),rgba17_used_items=sum(1 for r in long_rows if r['fmt']=='rgba' and r['rg17_tokens']!='' and int(r['rg17_tokens'])>0))
json.dump(summary,open(os.path.join(RES,'formal_qnc2_summary.json'),'w',encoding='utf-8'),ensure_ascii=False,indent=1)
print(json.dumps({'fatal':fatal,'verification':summary['verification'],'intermediate_checks':summary['intermediate_checks'],'overall':{k:summary[k]['overall'] for k in ('rgba','yuva','yuvar')},'rowrun_vs_base':summary['rowrun_vs_base']['overall']},ensure_ascii=False,indent=1))
