#!/usr/bin/env python3
# Round11 newdata: summarize ACTUAL upstream/candidate streams; no estimates, no performance claims.
import os,sys,json,csv,hashlib,zlib,collections,time
if hasattr(sys.stdout,'reconfigure'): sys.stdout.reconfigure(encoding='utf-8')
HERE=os.path.dirname(os.path.abspath(__file__)); ROOT=os.path.abspath(os.path.join(HERE,'..','..','..'))
BUILD=os.path.join(ROOT,'bin','qoi-next-research','build-round11-newdata'); RES=os.path.join(HERE,'results')
BUCKETS=['lt64','c256','thousands','continuous']
def sha(b): return hashlib.sha256(b).hexdigest()
def sha_file(p):
    h=hashlib.sha256()
    with open(p,'rb') as f:
        for c in iter(lambda:f.read(1<<20),b''): h.update(c)
    return h.hexdigest()
def parse_qnc2(stream):
    assert stream[:4]==b'QNC2', 'magic'
    flags=stream[4]; pos=5; dims=[]
    for _ in range(2):
        v=0; shift=0; start=pos
        while True:
            b=stream[pos]; pos+=1; v|=(b&0x7f)<<shift
            if not (b&0x80): break
            shift+=7; assert pos-start<4
        assert pos-start==1 or stream[pos-1]!=0, 'non-minimal ULEB128'
        dims.append(v)
    assert len(stream)>=pos+4
    crc_ok=(zlib.crc32(stream[:-4])&0xffffffff)==int.from_bytes(stream[-4:],'little')
    return flags,dims[0],dims[1],pos,crc_ok
def outcome(cand,up): return 'win' if cand<up else ('tie' if cand==up else 'loss')
def r6(x): return round(x,6)
def agg(rows, upstream_key, cand_key):
    n=len(rows)
    if n==0: return dict(items=0)
    px=sum(r['pixels'] for r in rows); up=sum(r[upstream_key] for r in rows); ca=sum(r[cand_key] for r in rows)
    ds=[r[cand_key]-r[upstream_key] for r in rows]
    return dict(items=n,pixels=px,upstream_bytes=up,candidate_bytes=ca,delta_bytes=ca-up,savings_pct=r6(100.0*(up-ca)/up),
        wins=sum(d<0 for d in ds),ties=sum(d==0 for d in ds),losses=sum(d>0 for d in ds),
        upstream_bpp=r6(8.0*up/px),candidate_bpp=r6(8.0*ca/px),
        best_item_delta=min(ds),worst_item_delta=max(ds),
        best_item_savings_pct=r6(max(100.0*(r[upstream_key]-r[cand_key])/r[upstream_key] for r in rows)),
        worst_item_savings_pct=r6(min(100.0*(r[upstream_key]-r[cand_key])/r[upstream_key] for r in rows)))
def main():
    items={}
    with open(os.path.join(RES,'r11_items.csv'),newline='',encoding='utf-8') as f:
        for r in csv.DictReader(f):
            for k in ['width','height','pixels','K_rgba','K_rgb','alpha_min','alpha_max','alpha_unique','png_bytes','rgba32_bytes','i420_bytes','alpha_bytes','yuva420p_bytes']: r[k]=int(r[k])
            items[r['id']]=r
    ids=list(items.keys()); assert len(ids)==25
    # ---------- upstream actual ----------
    up=collections.defaultdict(dict)
    with open(os.path.join(BUILD,'upstream_raw.csv'),newline='',encoding='utf-8') as f:
        for r in csv.DictReader(f):
            id=r['id']; assert id in items and int(r['width'])==items[id]['width'] and int(r['height'])==items[id]['height'] and int(r['pixels'])==items[id]['pixels']
            kind=r['layout']; up[id][kind]=r
    assert all(set(v)=={'rgba32','yuva420p'} for v in up.values()) and len(up)==25
    upstream_rows=[]
    for id in ids:
        it=items[id]; a=up[id]['rgba32']; b=up[id]['yuva420p']
        qp=os.path.join(BUILD,'upstream_streams',id+'_rgba32.qoi'); yp=os.path.join(BUILD,'upstream_streams',id+'_yuva420p.qoy')
        assert os.path.getsize(qp)==int(a['bytes']) and os.path.getsize(yp)==int(b['bytes'])
        assert int(a['qoi_roundtrip'])==1 and int(b['qoy_roundtrip'])==1 and int(b['layout_roundtrip'])==1
        upstream_rows.append(dict(id=id,bucket=it['bucket'],source_type=it['source_type'],width=it['width'],height=it['height'],pixels=it['pixels'],K_rgba=it['K_rgba'],
            qoi_bytes=int(a['bytes']),qoi_bpp=float(a['bpp']),qoi_roundtrip=int(a['qoi_roundtrip']),qoi_stream_sha256=sha_file(qp),
            qoy4_bytes=int(b['bytes']),qoy4_bpp=float(b['bpp']),qoy4_roundtrip=int(b['qoy_roundtrip']),qoy4_layout_roundtrip=int(b['layout_roundtrip']),qoy4_stream_sha256=sha_file(yp)))
        assert r6(8.0*int(a['bytes'])/it['pixels'])==r6(float(a['bpp'])) and r6(8.0*int(b['bytes'])/it['pixels'])==r6(float(b['bpp']))
    # ---------- candidate actual ----------
    RG_PROFILES=[('b8','0x24',True),('b6','0x1c',False),('b10','0x2c',False)]; YU_FLAG='0x15'
    rg={}; yu={}; verify=dict(items=len(ids),upstream_streams=50,upstream_roundtrip_ok=50,qoi_roundtrip_ok=25,qoy4_roundtrip_ok=25,qoy4_layout_roundtrip_ok=25)
    for prof,flag,primary in RG_PROFILES:
        base=os.path.join(BUILD,'candidate','rgba11',prof); rg[prof]={}
        for id in ids:
            it=items[id]; sp=os.path.join(base,'streams',id+'.qnc'); s=open(sp,'rb').read()
            ej=json.loads(open(os.path.join(base,'logs',id+'.encode.json'),encoding='utf-8').read()); dj=json.loads(open(os.path.join(base,'logs',id+'.decode.json'),encoding='utf-8').read())
            decp=os.path.join(base,'decoded',id+'.raw'); dec=open(decp,'rb').read()
            assert ej.get('ok') is True and ej['profile']==prof and ej['stream_bytes']==len(s) and ej['stats']['total_bytes']==len(s)
            assert dj.get('ok') is True and dj['width']==it['width'] and dj['height']==it['height'] and dj['raw_bytes']==len(dec)
            assert sha(dec)==it['rgba32_sha256'] and len(dec)==it['rgba32_bytes']
            flags,w,h,hdr,crc=parse_qnc2(s); assert flags==int(flag,16) and w==it['width'] and h==it['height'] and crc and hdr==ej['stats']['header_bytes']
            rg[prof][id]=dict(bytes=len(s),bpp=r6(8.0*len(s)/it['pixels']),header_bytes=hdr,stream_sha256=sha(s),roundtrip=1,crc_ok=1,stats=ej['stats'],decode_ok=1)
        verify['rgba11_'+prof+'_streams']=len(rg[prof]); verify['rgba11_'+prof+'_roundtrip_ok']=len(rg[prof]); verify['rgba11_'+prof+'_crc_ok']=len(rg[prof])
    base=os.path.join(BUILD,'candidate','yuva11','gap8'); yu={}
    for id in ids:
        it=items[id]; sp=os.path.join(base,'streams',id+'.qnc'); s=open(sp,'rb').read()
        enc=dict(kv.split('=',1) for kv in open(os.path.join(base,'logs',id+'.encode.txt'),encoding='utf-8').read().strip().split() if '=' in kv and not kv.startswith('mode='))
        enctext=open(os.path.join(base,'logs',id+'.encode.txt'),encoding='utf-8').read(); assert 'status=OK mode=gap8' in enctext
        vt=open(os.path.join(base,'logs',id+'.verify.txt'),encoding='utf-8').read(); assert 'verify mode=gap8 status=OK equal=1' in vt
        assert int(enc['bytes'])==len(s) and int(enc['raw_bytes'])==it['yuva420p_bytes'] and int(enc['payload_bytes'])+int(enc['header'])+4==len(s)
        dec=open(os.path.join(base,'decoded',id+'.raw'),'rb').read(); dec2=open(os.path.join(base,'decoded_chunk',id+'.raw'),'rb').read()
        assert sha(dec)==it['yuva420p_sha256'] and len(dec)==it['yuva420p_bytes'] and dec==dec2
        dt=open(os.path.join(base,'logs',id+'.decode.txt'),encoding='utf-8').read(); ct=open(os.path.join(base,'logs',id+'.chunk.json'),encoding='utf-8').read()
        assert ('layoutflags=0x15 %dx%d' % (it['width'],it['height'])) in dt and ('layoutflags=0x15 %dx%d' % (it['width'],it['height'])) in ct
        flags,w,h,hdr,crc=parse_qnc2(s); assert flags==0x15 and w==it['width'] and h==it['height'] and crc and hdr==int(enc['header'])
        yu[id]=dict(bytes=len(s),bpp=r6(8.0*len(s)/it['pixels']),header_bytes=hdr,stream_sha256=sha(s),roundtrip=1,chunk_roundtrip=1,crc_ok=1,
            gap8_blocks=int(enc['gap8_blocks']),gap8_full_blocks=int(enc['gap8_full_blocks']),gap8_tail_blocks=int(enc['gap8_tail_blocks']),gap8_left_blocks=int(enc['gap8_left_blocks']),gap8_up_blocks=int(enc['gap8_up_blocks']),gap8_nonzero_samples=int(enc['gap8_nonzero_samples']),full_blocks=int(enc['full_blocks']),tail_blocks=int(enc['tail_blocks']),zero_run_blocks=int(enc['zero_run_blocks']),const_rows=int(enc['const_rows']),repeat_rows=int(enc['repeat_rows']))
    verify['yuva11_0x15_streams']=len(yu); verify['yuva11_0x15_roundtrip_ok']=len(yu); verify['yuva11_0x15_chunk_roundtrip_ok']=len(yu); verify['yuva11_0x15_crc_ok']=len(yu); verify['all_passed']=True
    # ---------- tracked wide actual CSV ----------
    wide=[]
    for it,ur in zip([items[i] for i in ids],upstream_rows):
        id=it['id']; row=dict(id=id,bucket=it['bucket'],source_type=it['source_type'],width=it['width'],height=it['height'],pixels=it['pixels'],K_rgba=it['K_rgba'],K_rgb=it['K_rgb'],
            qoi_bytes=ur['qoi_bytes'],qoi_bpp=ur['qoi_bpp'],qoi_roundtrip=ur['qoi_roundtrip'],qoi_stream_sha256=ur['qoi_stream_sha256'],
            qoy4_bytes=ur['qoy4_bytes'],qoy4_bpp=ur['qoy4_bpp'],qoy4_roundtrip=ur['qoy4_roundtrip'],qoy4_layout_roundtrip=ur['qoy4_layout_roundtrip'],qoy4_stream_sha256=ur['qoy4_stream_sha256'])
        for prof,flag,primary in RG_PROFILES:
            c=rg[prof][id]; p='rgba11_'+flag; d=c['bytes']-ur['qoi_bytes']
            row.update({p+'_bytes':c['bytes'],p+'_bpp':c['bpp'],p+'_delta_bytes_vs_qoi':d,p+'_savings_pct':r6(100.0*(ur['qoi_bytes']-c['bytes'])/ur['qoi_bytes']),p+'_outcome':outcome(c['bytes'],ur['qoi_bytes']),
                p+'_roundtrip':1,p+'_crc_ok':1,p+'_stream_sha256':c['stream_sha256']})
            if prof=='b8': row.update({p+'_qoi_index2':c['stats']['qoi_index2'],p+'_qoi_ref17':c['stats']['qoi_ref17'],p+'_changed_pixels':c['stats']['changed_pixels']})
        c=yu[id]; p='yuva11_'+YU_FLAG; d=c['bytes']-ur['qoy4_bytes']
        row.update({p+'_bytes':c['bytes'],p+'_bpp':c['bpp'],p+'_delta_bytes_vs_qoy4':d,p+'_savings_pct':r6(100.0*(ur['qoy4_bytes']-c['bytes'])/ur['qoy4_bytes']),p+'_outcome':outcome(c['bytes'],ur['qoy4_bytes']),
            p+'_roundtrip':1,p+'_chunk_roundtrip':1,p+'_crc_ok':1,p+'_stream_sha256':c['stream_sha256'],
            p+'_gap8_blocks':c['gap8_blocks'],p+'_gap8_full_blocks':c['gap8_full_blocks'],p+'_gap8_tail_blocks':c['gap8_tail_blocks'],p+'_gap8_left_blocks':c['gap8_left_blocks'],p+'_gap8_up_blocks':c['gap8_up_blocks'],p+'_gap8_nonzero_samples':c['gap8_nonzero_samples'],
            p+'_full_blocks':c['full_blocks'],p+'_tail_blocks':c['tail_blocks'],p+'_zero_run_blocks':c['zero_run_blocks'],p+'_const_rows':c['const_rows'],p+'_repeat_rows':c['repeat_rows']})
        wide.append(row)
    def write_csv(name,rows):
        cols=list(rows[0].keys())
        with open(os.path.join(RES,name),'w',encoding='utf-8',newline='') as f:
            w=csv.DictWriter(f,fieldnames=cols); w.writeheader(); w.writerows(rows)
    write_csv('r11_upstream_actual.csv',upstream_rows); write_csv('r11_candidates_actual.csv',wide)
    # ---------- aggregates ----------
    metrics=[('rgba11_0x24_vs_qoi','qoi_bytes','rgba11_0x24_bytes',True),('rgba11_0x1c_vs_qoi','qoi_bytes','rgba11_0x1c_bytes',False),('rgba11_0x2c_vs_qoi','qoi_bytes','rgba11_0x2c_bytes',False),('yuva11_0x15_vs_qoy4','qoy4_bytes','yuva11_0x15_bytes',True)]
    groups=[]; summary=dict(schema='qoi-next-round11-newdata-results-v1',note='ACTUAL full streams only. Purposive stratified convenience sample of local software graphics (25 items); not random, not natural transparent photos, not independent character portraits, not population-representative. Do not infer generalization/performance from this small sample.',profiles=dict(rgba_primary='rgba11_0x24 (layoutflags 0x24, second table b=8/256 slots)',yuva_primary='yuva11_0x15 (layoutflags 0x15, ROW_RUN + four-plane gap8)',rgba_diagnostic=['rgba11_0x1c (b=6/64 slots)','rgba11_0x2c (b=10/1024 slots)']),verification=verify,metrics={})
    for metric,uk,ck,primary in metrics:
        mrow=dict(primary=primary,upstream=uk,candidate=ck,overall=agg(wide,uk,ck),by_bucket={},by_source_type={},by_bucket_source_type={})
        groups.append(dict(metric=metric,group_kind='all',group='ALL',**mrow['overall']))
        for b in BUCKETS:
            rs=[r for r in wide if r['bucket']==b]; mrow['by_bucket'][b]=agg(rs,uk,ck)
            groups.append(dict(metric=metric,group_kind='bucket',group=b,**mrow['by_bucket'][b]))
        for st in sorted(set(r['source_type'] for r in wide)):
            rs=[r for r in wide if r['source_type']==st]; mrow['by_source_type'][st]=agg(rs,uk,ck)
            groups.append(dict(metric=metric,group_kind='source_type',group=st,**mrow['by_source_type'][st]))
        for b in BUCKETS:
            for st in sorted(set(r['source_type'] for r in wide)):
                rs=[r for r in wide if r['bucket']==b and r['source_type']==st]
                if not rs: continue
                mrow['by_bucket_source_type'][b+'|'+st]=agg(rs,uk,ck); groups.append(dict(metric=metric,group_kind='bucket_source_type',group=b+'|'+st,**mrow['by_bucket_source_type'][b+'|'+st]))
        mrow['wins_ids']=[r['id'] for r in wide if r[ck]<r[uk]]; mrow['ties_ids']=[r['id'] for r in wide if r[ck]==r[uk]]; mrow['losses_ids']=[r['id'] for r in wide if r[ck]>r[uk]]
        summary['metrics'][metric]=mrow
    write_csv('r11_groups.csv',groups)
    json.dump(summary,open(os.path.join(RES,'r11_results_summary.json'),'w',encoding='utf-8'),ensure_ascii=False,indent=1)
    # ---------- tool freeze record (tracked, no local paths) ----------
    tool=dict(schema='qoi-next-round11-newdata-tool-freeze-v1',binaries={})
    for nm in ['rgba11_tool_frozen','yuva11_tool_frozen']:
        p=os.path.join(BUILD,'bin',nm); tool['binaries'][nm]=dict(sha256=sha_file(p),bytes=os.path.getsize(p))
    tool['format_and_source_sha256']={}
    for label,rel in [('rgba11_FORMAT','research/qoi-next/rgba11/FORMAT.md'),('rgba11_source_header','research/qoi-next/rgba11/qn_rgba11.hpp'),('yuva11_FORMAT','research/qoi-next/yuva11/FORMAT.md'),('yuva11_source_header','research/qoi-next/yuva11/qn_yuva11.hpp')]:
        tool['format_and_source_sha256'][label]=sha_file(os.path.join(ROOT,rel))
    tool['note']='Frozen copies in ignored build-round11-newdata/bin; read-only copies of implementer tools, invoked without modifying other agent dirs.'
    json.dump(tool,open(os.path.join(RES,'tool_freeze.json'),'w',encoding='utf-8'),ensure_ascii=False,indent=1)
    # ---------- console tables ----------
    print('[verification]',json.dumps(verify,ensure_ascii=False))
    for metric,uk,ck,primary in metrics:
        m=summary['metrics'][metric]; print('\n===',metric,'primary' if primary else 'diagnostic','===')
        for kind,rs in [('ALL',m['overall']),]+[('bucket:'+b,m['by_bucket'][b]) for b in BUCKETS]+[('type:'+st,m['by_source_type'][st]) for st in sorted(m['by_source_type'])]:
            print('%-8s %-48s n=%2d px=%7d up=%9d cand=%9d delta=%+8d save=%+8.4f%% W/T/L=%d/%d/%d %s' % (kind.split(':')[0],kind.split(':')[-1] if ':' in kind else 'ALL',rs['items'],rs['pixels'],rs['upstream_bytes'],rs['candidate_bytes'],rs['delta_bytes'],rs['savings_pct'],rs['wins'],rs['ties'],rs['losses'],''))
        print('wins',m['wins_ids']); print('losses',m['losses_ids'])
    print('\n[by bucket_source_type]')
    for metric in ['rgba11_0x24_vs_qoi','yuva11_0x15_vs_qoy4']:
        print('--',metric)
        for k,v in summary['metrics'][metric]['by_bucket_source_type'].items():
            print('%-45s n=%2d up=%8d cand=%8d delta=%+8d save=%+8.4f%% W/T/L=%d/%d/%d' % (k,v['items'],v['upstream_bytes'],v['candidate_bytes'],v['delta_bytes'],v['savings_pct'],v['wins'],v['ties'],v['losses']))
if __name__=='__main__': main()
