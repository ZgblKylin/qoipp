import csv, zlib, glob, os, json, hashlib
def uleb(b,p):
    v=0; shift=0; n=0
    while True:
        if p>=len(b): return None,None,None
        x=b[p]; p+=1; n+=1; v|=(x&0x7f)<<shift
        if not x&0x80: break
        shift+=7
        if n>=3: return None,None,None
    return v,p,n
def frame(s):
    if len(s)<5 or s[:4]!=b'QNC2': return ('bad_magic',)
    lf=s[4]; p=5; w,p,nw=uleb(s,p)
    if w is None: return ('bad_uleb',)
    h,p,nh=uleb(s,p)
    if h is None: return ('bad_uleb',)
    H=p; payload=s[H:-4]; crc=int.from_bytes(s[-4:],'little')
    crcok = (zlib.crc32(s[:len(s)-4])&0xffffffff)==crc
    return dict(layoutflags=lf,w=w,h=h,H=H,payload=payload,crcok=crcok)
rows={r['item']:r for r in csv.DictReader(open('research/qoi-next/container10/results/comparison.csv',encoding='utf-8'))}
man=list(csv.DictReader(open('bin/qoi-next-research/build-container10/streams.tsv',encoding='utf-8'),delimiter='\t'))
assert len(man)==90,len(man)
yuva={os.path.basename(p).split('.')[0]:p for p in glob.glob('bin/qoi-next-research/build-yuva10/streams/*/*.qna9v2-yuva')}
bad=[]; okframe=0; baseexact=0; crcflip_caught=0; trunc_caught=0; shaok=0
for m in man:
    i=m['id']; mode=m['mode']; s=open(m['stream'],'rb').read(); f=frame(s)
    if not isinstance(f,dict) or len(s)!=int(m['bytes']) or hashlib.sha256(s).hexdigest()!=m['sha256']: bad.append((i,mode,'frame/sha')); continue
    shaok+=1
    exp_lf = 0x05 if mode=='base' else 0x0D
    if f['layoutflags']!=exp_lf or f['w']!=int(m['width']) or f['h']!=int(m['height']) or not f['crcok']: bad.append((i,mode,'fields/crc')); continue
    okframe+=1
    r=rows[i]
    if f['H']!=int(r['header_bytes']): bad.append((i,mode,'H')); continue
    if mode=='base':
        y=open(yuva[i],'rb').read(); yp=y[20:-12]; yb=int.from_bytes(y[-12:-4],'little')
        if yp==f['payload'] and yb==int(r['qna9v2_payload_bits']) and int(r['base_payload_bits'])==yb: baseexact+=1
        else: bad.append((i,mode,'payload_not_equal'))
        if len(s)!=f['H']+len(f['payload'])+4: bad.append((i,mode,'len'))
    else:
        needH=f['H']+int(r['rowrun_payload_bytes'])+4
        if len(s)!=needH: bad.append((i,mode,'len',len(s),needH))
        if len(f['payload'])*8 - int(r['rowrun_pad_bits']) if False else False: pass
    # our framing check: flip last CRC byte -> crc fails
    t=bytearray(s); t[-1]^=1
    if not frame(bytes(t)).get('crcok',False): crcflip_caught+=1
    t=s[:-1]
    if frame(t) is None or not isinstance(frame(t),dict) or frame(t).get('crcok',False)==False: trunc_caught+=1
res={'streams':len(man),'sha_ok':shaok,'framing_ok':okframe,'base_payload_bit_exact_vs_yuva10':baseexact,'crc_flip_caught':crcflip_caught,'truncate_last_byte_crc_or_frame_fail':trunc_caught,'bad_count':len(bad),'bad_first':bad[:5]}
# sizes / pure colors / deltas from actual files
sizes={}
for m in man: sizes[(m['id'],m['mode'])]=os.path.getsize(m['stream'])
base=sum(v for (i,md),v in sizes.items() if md=='base'); rr=sum(v for (i,md),v in sizes.items() if md=='rowrun')
lt=sum(1 for i in rows if sizes[(i,'rowrun')]<sizes[(i,'base')]); eq=sum(1 for i in rows if sizes[(i,'rowrun')]==sizes[(i,'base')]); gt=sum(1 for i in rows if sizes[(i,'rowrun')]>sizes[(i,'base')])
assert base==14343413 and rr==14340714,(base,rr)
pure={i:(sizes[(i,'base')],sizes[(i,'rowrun')]) for i in ['syn_flat_transparent','syn_flat_semitransparent']}
qoy=sum(int(r['qoy4_bytes']) for r in rows.values()); qna=sum(int(r['qna9v2_bytes']) for r in rows.values())
res.update({'qnc2_base_total':base,'qnc2_rowrun_total':rr,'qna9v2_total':qna,'qoy4_total':qoy,'rowrun_vs_base':{'lt':lt,'eq':eq,'gt':gt,'delta':rr-base},'pure_color_base_rowrun_bytes':pure,'rowrun_vs_qoy4':{'lt':sum(1 for i in rows if sizes[(i,'rowrun')]<int(rows[i]['qoy4_bytes'])),'gt':sum(1 for i in rows if sizes[(i,'rowrun')]>int(rows[i]['qoy4_bytes']))},'deltas_match_comparison':all(sizes[(i,'rowrun')]-sizes[(i,'base')]==int(rows[i]['rowrun_minus_base_bytes']) for i in rows)})
json.dump(res,open('research/qoi-next/round10-verify/results/container10_crosscheck.json','w'),indent=1,ensure_ascii=False)
print(json.dumps(res,indent=1,ensure_ascii=False))