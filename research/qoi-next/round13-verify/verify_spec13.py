#!/usr/bin/env python3
import csv, hashlib, json, re, struct, subprocess as sp, zlib
from pathlib import Path
import spec_decoder13 as sd
ROOT=Path.cwd(); OUT=ROOT/'bin/qoi-next-research/round13-verify/spec13'; OUT.mkdir(parents=True,exist_ok=True)
QN=ROOT/'bin/qoi-next-research/round13-verify/copy799/base798'
def run_decode(data,name,raw_hex,fmt=None):
    spath=OUT/(name+'.qnc'); rpath=OUT/(name+'.raw'); spath.write_bytes(data)
    a=[str(QN),'decode',str(spath),str(rpath)]+([fmt] if fmt else [])
    r=sp.run(a,capture_output=True,text=True)
    ok=r.returncode==0 and rpath.exists() and rpath.read_bytes()==bytes.fromhex(raw_hex)
    return ok, r.stderr.strip()
def check_padding(data, header_bytes, payload_bits):
    payload=data[header_bytes:-4]; totalbits=len(payload)*8
    if not (0 <= payload_bits <= totalbits and totalbits-payload_bits < 8): return False
    for i in range(payload_bits,totalbits):
        if (payload[i//8]>>(i%8))&1: return False
    return True

def main():
    result={'examples':[],'actual_rgba':[],'actual_rgb':[],'negative':[]}
    ex=json.load(open(ROOT/'research/qoi-next/qnc2-spec12/examples.json',encoding='utf-8'))['examples']
    for i,e in enumerate(ex):
        data=bytes.fromhex(e['hex']); name='ex%02d_%s'%(i,e['name'])
        ok798,msg=run_decode(data,name,e['raw_hex'])
        hdr=sp.run([str(QN),'header',str(OUT/(name+'.qnc'))],capture_output=True,text=True,check=True).stdout
        mw=re.search(r'width=(\d+)',hdr); mh=re.search(r'height=(\d+)',hdr); mf=re.search(r'flags=(\d+)',hdr); mhs=re.search(r'header_size=(\d+)',hdr)
        hdr_ok = bool(mw and mh and int(mw.group(1))==(int(e['raw_hex'],16) and 0 or 0))
        rec={'name':e['name'],'flags':e['flags'],'798_decode_ok':ok798,'798_err':msg,
             'hdr_width':int(mw.group(1)) if mw else None,'hdr_height':int(mh.group(1)) if mh else None,
             'hdr_flags':int(mf.group(1)) if mf else None,'hdr_header_size':int(mhs.group(1)) if mhs else None,
             'expected_header_bytes':e['header_bytes'],'total_bytes':len(data),'expected_total':e['total_bytes'],
             'crc_ok': (struct.unpack('<I',data[-4:])[0]==(zlib.crc32(data[:-4])&0xFFFFFFFF)),
             'padding_zero_recorded_bits':check_padding(data,e['header_bytes'],e['payload_bits'])}
        if e['flags'] in (0,0x24):
            try:
                d=sd.decode_rgb_rgba(data)
                rec['py_decode_ok']=True; rec['py_raw_ok']= d['raw']==bytes.fromhex(e['raw_hex']); rec['py_bits']=d['payload_bits']
                rec['py_payload_bits_match']= d['payload_bits']==e['payload_bits']
                rec['py_header_bytes']=d['header_bytes']; rec['py_flags']=d['flags']; rec['py_width']=d['width']; rec['py_height']=d['height']
            except Exception as x:
                rec['py_decode_ok']=False; rec['py_error']=str(x)
        result['examples'].append(rec)
        print(rec['name'],'798=',ok798,'flags',e['flags'],'py=',rec.get('py_decode_ok'),rec.get('py_error',''))
    # actual RGBA streams from copy799 independent run
    csvrows=list(csv.DictReader(open(ROOT/'bin/qoi-next-research/round13-verify/copy799/independent_copy799.csv',encoding='utf-8')))
    by={r['item']:r for r in csvrows}
    oldmap={r['id']:r for r in csv.DictReader(open(ROOT/'research/qoi-next/alpha9/items_alpha9.tsv',encoding='utf-8-sig'),delimiter='\t')}
    def rawpath(iid,group):
        if iid in oldmap: return ROOT/oldmap[iid]['rgba32']
        if group=='new4': return ROOT/'bin/qoi-next-research/build-round12-newdata/raw'/iid/'rgba32.raw'
        # decide by available build dirs
        p=ROOT/'bin/qoi-next-research/build-round11-newdata/raw'/iid/'rgba32.raw'
        if p.exists(): return p
        return ROOT/'bin/qoi-next-research/build-round10-newdata/raw'/iid/'rgba32.raw'
    prefer=['r11a10','r11a23','real_icon_answer','real_icon_ignore','r8win00','r9a00','r10a00','r11a00','r12n00','r12n01','r12n02','r12n03']
    picks=[x for x in prefer if x in by]
    for extra in ['r9a18','r10a60','r11a12']:
        if extra in by and extra not in picks: picks.append(extra)
    for iid in picks:
        r=by[iid]; stream=ROOT/'bin/qoi-next-research/round13-verify/copy799/work'/(iid+'.copy.qnc'); rawp=rawpath(iid,r['group'])
        try:
            d=sd.decode_rgb_rgba(stream.read_bytes()); raw=rawp.read_bytes()
            rec={'item':iid,'width':d['width'],'height':d['height'],'flags':d['flags'],'raw_match':d['raw']==raw,
                 'raw_sha256':hashlib.sha256(d['raw']).hexdigest(),'expected_sha256':r['raw_sha256'],
                 'payload_bits':d['payload_bits'],'bits_mod8':d['payload_bits']%8,'copy_bytes':len(stream.read_bytes()),
                 'expected_copy':int(r['copy'])}
        except Exception as x:
            rec={'item':iid,'error':str(x)}
        result['actual_rgba'].append(rec); print('rgba',iid,rec.get('raw_match'),rec.get('error',''))
    # actual RGB streams from our stream13 refs/manifest if available
    man=ROOT/'bin/qoi-next-research/round13-verify/stream13/manifest.tsv'
    if man.exists():
        rows=[l.rstrip('\n').split('\t') for l in open(man,encoding='utf-8')][1:]
        rgb=[r for r in rows if r[0]=='rgb']
        sel=rgb[:4]+rgb[-4:] if len(rgb)>=8 else rgb
        for r in sel:
            kind,iid,flags,w,h,rawrel,refrel=r; data=(ROOT/refrel).read_bytes()
            try:
                d=sd.decode_rgb_rgba(data); raw=(ROOT/rawrel).read_bytes()
                rec={'item':iid,'width':d['width'],'height':d['height'],'raw_match':d['raw']==raw,'payload_bits':d['payload_bits']}
            except Exception as x: rec={'item':iid,'error':str(x)}
            result['actual_rgb'].append(rec); print('rgb',iid,rec.get('raw_match'),rec.get('error',''))
    # negative checks on our decoder
    d0=bytes.fromhex(ex[4]['hex']) if len(ex)>4 else None
    if d0:
        for label,mut in [('crc_flip',lambda b: bytes([b[0],b[1],b[2],b[3],b[4],b[5],b[6],b[7],b[8],b[9],b[10],b[11]^(1 if len(b)>11 else 0)])),]: pass
        b=bytearray(d0); b[-1]^=1
        try: sd.decode_rgb_rgba(bytes(b)); ok=False; err='accepted'
        except sd.SpecError as x: ok=True; err=str(x)
        result['negative'].append({'case':'crc_flip','rejected':ok,'error':err})
        # padding flip when payload has padding
        try:
            dd=sd.decode_rgb_rgba(d0); pad=dd['payload_bytes']*8-dd['payload_bits']
            if pad>0:
                b=bytearray(d0); L=dd['header_bytes']; P=dd['payload_bytes']; bitpos=dd['payload_bits']
                b[L+bitpos//8] |= 1<<(bitpos%8); b[-4:]=struct.pack('<I',zlib.crc32(bytes(b[:-4]))&0xFFFFFFFF)
                try: sd.decode_rgb_rgba(bytes(b)); ok=False; err='accepted'
                except sd.SpecError as x: ok=True; err=str(x)
                result['negative'].append({'case':'padding_flip','rejected':ok,'error':err})
        except Exception as x: result['negative'].append({'case':'padding_setup','error':str(x)})
        b=bytearray(d0); b[4]=0x01
        try: sd.decode_rgb_rgba(bytes(b)); ok=False; err='accepted'
        except sd.SpecError as x: ok=True; err=str(x)
        result['negative'].append({'case':'flags_01_on_rgba','rejected':ok,'error':err})
    (OUT/'verify_spec13.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
    print('SUMMARY examples',len(result['examples']),'rgba',len(result['actual_rgba']),'rgb',len(result['actual_rgb']),'neg',len(result['negative']))
if __name__=='__main__': main()
