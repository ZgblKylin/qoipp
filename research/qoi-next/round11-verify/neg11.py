#!/usr/bin/env python3
# verify11 negative and boundary tests. Runs inside WSL; invokes independent + implementer + old decoders and records statuses.
import csv, hashlib, json, os, re, struct, subprocess, sys, zlib
ROOT=os.path.abspath(os.path.join(os.path.dirname(__file__),'..','..','..'))
NEG=os.path.join(ROOT,'bin/qoi-next-research/round11-verify/neg'); os.makedirs(os.path.join(NEG,'crafted'),exist_ok=True)
TMP='/tmp/verify11_neg_tmp.bin'; TMPOUT='/tmp/verify11_neg_out.raw'; TMPOUT2='/tmp/verify11_neg_out2.raw'
IND_R=os.path.join(ROOT,'bin/qoi-next-research/round11-verify/rgba11_indep'); IND_Y=os.path.join(ROOT,'bin/qoi-next-research/round11-verify/yuva11_indep')
IMPL_R=os.path.join(ROOT,'bin/qoi-next-research/build-rgba11/bin/rgba11_tool'); IMPL_Y=os.path.join(ROOT,'bin/qoi-next-research/build-yuva11/yuva11_tool')
OLD=os.path.join(ROOT,'bin/qoi-next-research/round11-verify/legacy_qnc2_tool')
RROOT=os.path.join(ROOT,'bin/qoi-next-research/build-rgba11/streams'); YROOT=os.path.join(ROOT,'bin/qoi-next-research/build-yuva11/streams')
cases=[]
def run(cmd): return subprocess.run(cmd,capture_output=True,text=True,timeout=120)
def write(path,data):
    with open(path,'wb') as f: f.write(data)
def ind_r(data):
    write(TMP,data); p=run([IND_R,'decode',TMP]); m=re.search(r'status=(\w+)',p.stdout); return m.group(1) if m else 'PARSE_FAIL:'+p.stdout[:80]
def ind_y(data):
    write(TMP,data); p=run([IND_Y,'decode',TMP]); m=re.search(r'status=(\w+)',p.stdout); return m.group(1) if m else 'PARSE_FAIL:'+p.stdout[:80]
def impl_r(data,expect='auto'):
    write(TMP,data)
    try: os.remove(TMPOUT)
    except FileNotFoundError: pass
    p=run([IMPL_R,'decode','--in',TMP,'--out',TMPOUT,'--expect',expect])
    m=re.search(r'"status"\s*:\s*"(\w+)"',p.stdout)
    if p.returncode==0: return 'OK'
    if m: return m.group(1)
    m2=re.search(r'(ERR_[A-Z_]+)',p.stderr)
    return m2.group(1) if m2 else 'PARSE_FAIL:'+(p.stdout+p.stderr)[:100]
def impl_y(data):
    write(TMP,data)
    try: os.remove(TMPOUT)
    except FileNotFoundError: pass
    p=run([IMPL_Y,'decode','--stream',TMP,'--out',TMPOUT])
    if p.returncode==0: return 'OK'
    m=re.search(r'(?:parseHeader|decode):\s*(ERR_[A-Z_]+)',p.stderr)
    return m.group(1) if m else 'PARSE_FAIL:'+(p.stdout+p.stderr)[:100]
def old_d(data):
    write(TMP,data); p=run([OLD,'decode','--stream',TMP,'--out',TMPOUT])
    if p.returncode==0: return 'OK'
    m=re.search(r'(?:parseHeader|decode):\s*(ERR_[A-Z_]+)',p.stderr)
    return m.group(1) if m else 'PARSE_FAIL:'+(p.stdout+p.stderr)[:100]
def record(cid,cat,profile,construct,exp_ind=None,exp_impl=None,exp_old=None,raw_eq_ind=None,raw_eq_impl=None,data=None,notes=''):
    write(os.path.join(NEG,'crafted',cid+'.bin'),data) if data is not None else None
    si=ind_r(data) if profile.startswith('rgba') else ind_y(data)
    sa=impl_r(data) if profile.startswith('rgba') else impl_y(data)
    so=old_d(data) if exp_old is not None else ''
    row={'case_id':cid,'category':cat,'profile':profile,'construct':construct,'expected_ind':exp_ind or (exp_impl or ''),'expected_impl':exp_impl or (exp_ind or ''),'expected_old':exp_old or '','ind_status':si,'impl_status':sa,'old_status':so,'pass_ind':int(exp_ind is None or si==exp_ind),'pass_impl':int(exp_impl is None or sa==exp_impl),'pass_old':int(exp_old is None or so==exp_old),'raw_equal_ind':'' if raw_eq_ind is None else raw_eq_ind,'raw_equal_impl':'' if raw_eq_impl is None else raw_eq_impl,'notes':notes}
    cases.append(row); return row
def uleb(v):
    out=bytearray()
    while True:
        c=v&127; v>>=7
        if v: c|=128
        out.append(c)
        if not v: return bytes(out)
def pack_bits(bits):
    out=bytearray((len(bits)+7)//8)
    for i,b in enumerate(bits):
        if b&1: out[i//8]|=1<<(i%8)
    return bytes(out)
def frame(flags,w,h,bits,extra=0):
    hdr=b'QNC2'+bytes([flags])+uleb(w)+uleb(h); body=hdr+pack_bits(bits)+b'\0'*extra; return body+struct.pack('<I',zlib.crc32(body)&0xffffffff)
def put(bits,val,n):
    for i in range(n): bits.append((val>>i)&1)
def gamma(n):
    k=n.bit_length()-1; return [0]*k+[((n>>i)&1) for i in range(k,-1,-1)]
def add_gamma(bits,n): bits.extend(gamma(n))
def recalc(d):
    b=bytearray(d); c=zlib.crc32(bytes(b[:-4]))&0xffffffff; b[-4:]=struct.pack('<I',c); return bytes(b)
def setflag(d,flag):
    b=bytearray(d); b[4]=flag; return recalc(bytes(b))

# load formal actual streams metadata
rg_batch=list(csv.DictReader(open(os.path.join(ROOT,'bin/qoi-next-research/round11-verify/rgba11_batch.csv'))))
yv_batch=list(csv.DictReader(open(os.path.join(ROOT,'bin/qoi-next-research/round11-verify/yuva11_batch.csv'))))
def rg_bytes(id,cfg):
    return open(os.path.join(RROOT,cfg,id+'.qnc2'),'rb').read()
def yv_bytes(id): return open(os.path.join(YROOT,id+'.qnc2'),'rb').read()

# ---------- A. flags, legacy rejections ----------
small='syn_flat_transparent'
for cfg,flag,b in [('b6',0x1C,6),('b8',0x24,8),('b10',0x2C,10)]:
    d=rg_bytes(small,cfg)
    for f in [0x0C,0x14,0x34,0x3C,0x1D,0x25,0x2D,0x40,0x44,0x80,0x84,0xFF,0x3F]:
        record(f'rgba_{cfg}_illegalflag_{f:02X}','qnc2_flags',f'rgba_{cfg}','small actual stream flags mutated (CRC recalculated), illegal/unknown QNC2 flags',exp_ind='ERR_FLAGS',exp_impl='ERR_FLAGS',data=setflag(d,f))
    for f in [0x00,0x01,0x05,0x0D,0x15]:
        record(f'rgba_{cfg}_legalotherflag_{f:02X}','qnc2_flags',f'rgba_{cfg}','known legal non-RGBA QNC2 flags',exp_ind='ERR_UNSUPPORTED',exp_impl='ERR_UNSUPPORTED',data=setflag(d,f))
    record(f'rgba_{cfg}_old_decoder_rejects','old_decoder_reject',f'rgba_{cfg}','old container10 decoder on new flags stream',data=d,exp_old='ERR_FLAGS',notes='old decoder must not reinterpret new flags')
    # explicit expect mismatch on new profile decoder
    row=record(f'rgba_{cfg}_expect_base_mismatch','qnc2_flags',f'rgba_{cfg}','new flags decoded with explicit expect=base (0x04)',exp_ind='ERR_FLAGS',exp_impl='ERR_FLAGS',data=d,notes='status checked separately below')
    cases.pop(); write(TMP,d); p=run([IND_R,'decode',TMP,TMPOUT,'0x04']); mi=re.search(r'status=(\w+)',p.stdout); q=run([IMPL_R,'decode','--in',TMP,'--out',TMPOUT,'--expect','base']); ma=re.search(r'"status"\s*:\s*"(\w+)"',q.stdout) if q.returncode else None; cases.append({'case_id':f'rgba_{cfg}_expect_base_mismatch','category':'qnc2_flags','profile':f'rgba_{cfg}','construct':'new flags decoded with explicit expect=base (0x04)','expected_ind':'ERR_FLAGS','expected_impl':'ERR_FLAGS','expected_old':'','ind_status':mi.group(1) if mi else 'PARSE_FAIL','impl_status':(ma.group(1) if ma else ('OK' if q.returncode==0 else 'PARSE_FAIL')),'old_status':'','pass_ind':int(bool(mi and mi.group(1)=='ERR_FLAGS')),'pass_impl':int(q.returncode!=0 and bool(ma and ma.group(1)=='ERR_FLAGS')),'pass_old':1,'raw_equal_ind':'','raw_equal_impl':'','notes':''})
dy=yv_bytes(small)
for f in [0x11,0x16,0x1D,0x25,0x35,0x40,0x80,0xFF,0x3F,0x0C,0x2D]:
    record(f'yuva_illegalflag_{f:02X}','qnc2_flags','yuva_0x15','small actual 0x15 stream flags mutated (CRC recalculated)',exp_ind='ERR_FLAGS',exp_impl='ERR_FLAGS',data=setflag(dy,f))
for f in [0x00,0x01,0x04]:
    record(f'yuva_legalotherflag_{f:02X}','qnc2_flags','yuva_0x15','known legal non-YUVA QNC2 flags',exp_ind='ERR_UNSUPPORTED',exp_impl='ERR_UNSUPPORTED',data=setflag(dy,f))
record('yuva_old_decoder_rejects','old_decoder_reject','yuva_0x15','old container10 decoder on new flags stream',data=dy,exp_old='ERR_FLAGS')
record('rgba_on_0x15_unsupported','cross_profile','rgba_b8','RGBA decoder on YUVA 0x15 stream',exp_ind='ERR_UNSUPPORTED',exp_impl='ERR_UNSUPPORTED',data=dy)
record('yuva_on_0x04_unsupported','cross_profile','yuva_0x15','YUVA decoder on 0x04 RGBA10 stream',exp_ind='ERR_UNSUPPORTED',exp_impl='ERR_UNSUPPORTED',data=rg_bytes(small,'base'))

# ---------- B. shell/header negatives on actual small stream ----------
d=rg_bytes(small,'b8'); assert d[:5]==b'QNC2\x24' and d[5:9]==b'\x80\x02\x80\x02'
header=lambda wb,hb: b'QNC2\x24'+wb+hb
def slevel(dd,cid,construct,exp,impl_code=None,old=None): return record(cid,'shell_header','rgba_b8',construct,exp_ind=exp,exp_impl=impl_code or exp,exp_old=old,data=dd)
slevel(header(b'\x80\x82\x00',b'\x80\x02')+d[9:],'rgba_uleb_width_nonshort','width ULEB 80 82 00 (value 256, non-shortest)','ERR_GRAMMAR')
slevel(header(b'\x80\x02',b'\x80\x82\x00')+d[9:],'rgba_uleb_height_nonshort','height ULEB non-shortest','ERR_GRAMMAR')
slevel(header(b'\x00',b'\x80\x02')+d[9:],'rgba_uleb_width_zero','width ULEB value 0','ERR_DIMENSIONS')
slevel(header(b'\x80\x02',b'\x00')+d[9:],'rgba_uleb_height_zero','height ULEB value 0','ERR_DIMENSIONS')
slevel(header(b'\x81\x80\x04',b'\x80\x02')+d[9:],'rgba_uleb_width_limit','width ULEB value 65537','ERR_LIMIT')
slevel(header(b'\x80\x80\x80\x01',b'\x80\x02')+d[9:],'rgba_uleb_four_bytes','width ULEB needs a 4th byte','ERR_LIMIT')
slevel(b'QNC2\x24\x80','rgba_header_truncated_width','stream ends inside width ULEB','ERR_TRUNCATED')
slevel(b'QNC','rgba_len3','stream length 3','ERR_TRUNCATED')
slevel(b'QNC2','rgba_len4','stream length 4','ERR_TRUNCATED')
slevel(b'QNC1'+d[4:],'rgba_legacy_magic_qnc1','old QNC1 magic','ERR_LEGACY')
slevel(b'QNA9'+d[4:],'rgba_legacy_magic_qna9','old QNA9 magic','ERR_LEGACY')
slevel(b'XXXX'+d[4:],'rgba_bad_magic','unknown magic','ERR_MAGIC')
# same header checks on 0x15 small actual stream (width/height 256)
d15=dy; header15=lambda wb,hb: b'QNC2\x15'+wb+hb
def ylevel(dd,cid,construct,exp): return record(cid,'shell_header','yuva_0x15',construct,exp_ind=exp,exp_impl=exp,data=dd)
ylevel(header15(b'\x80\x82\x00',b'\x80\x02')+d15[9:],'yuva_uleb_width_nonshort','width ULEB non-shortest','ERR_GRAMMAR')
ylevel(header15(b'\x00',b'\x80\x02')+d15[9:],'yuva_uleb_width_zero','width ULEB value 0','ERR_DIMENSIONS')
ylevel(header15(b'\x81\x80\x04',b'\x80\x02')+d15[9:],'yuva_uleb_width_limit','width ULEB value 65537','ERR_LIMIT')
ylevel(b'QNC2\x15\x80','yuva_header_truncated_width','stream ends inside width ULEB','ERR_TRUNCATED')
ylevel(b'QNRG'+d15[4:],'yuva_legacy_magic','old QNRG magic','ERR_LEGACY')
ylevel(b'XXXX'+d15[4:],'yuva_bad_magic','unknown magic','ERR_MAGIC')

# ---------- C. RGBA crafted INDEX2 / table / positive vectors ----------
def rgba_idx2_slot(flags,b,w,h,pixels):
    # not used; builder for single-pixel cases below
    pass
for b in [6,8,10]:
    flags={6:0x1C,8:0x24,10:0x2C}[b]
    bits=[]; put(bits,0,1); put(bits,0xE0,8); put(bits,0,b-4)
    fr=frame(flags,1,1,bits)
    write(TMP,fr); p=run([IND_R,'decode',TMP,TMPOUT]); okraw=open(TMPOUT,'rb').read()==b'\0'*4 if p.returncode==0 and os.path.exists(TMPOUT) else False
    write(TMP,fr); q=run([IMPL_R,'decode','--in',TMP,'--out',TMPOUT])
    okraw_i=(open(TMPOUT,'rb').read()==b'\0'*4) if q.returncode==0 and os.path.exists(TMPOUT) else False
    record(f'rgba_b{b}_index2_zero_slot_valid','rgba_index2_positive',f'rgba_b{b}','W=H=1 tail same=0 + INDEX2 idx=0 on zero-initialized t2; decodes RGBA=0',exp_ind='OK',exp_impl='OK',raw_eq_ind=1 if okraw else 0,raw_eq_impl=1 if okraw_i else 0,data=fr)
    # unwritten nonzero idx=1
    bits=[]; put(bits,0,1); put(bits,0xE1,8); put(bits,0,b-4)
    record(f'rgba_b{b}_index2_unwritten_idx1','rgba_index2_negative',f'rgba_b{b}','W=H=1 tail same=0 + INDEX2 idx=1 unwritten slot t2[1]=0, bucket(0)=0!=1',exp_ind='ERR_GRAMMAR',exp_impl='ERR_GRAMMAR',data=frame(flags,1,1,bits))
    # max idx unwritten
    bits=[]; put(bits,0,1); put(bits,0xEF,8); put(bits,(1<<(b-4))-1,b-4)
    record(f'rgba_b{b}_index2_unwritten_maxidx','rgba_index2_negative',f'rgba_b{b}',f'W=H=1 tail same=0 + INDEX2 max idx={2**b-1} unwritten',exp_ind='ERR_GRAMMAR',exp_impl='ERR_GRAMMAR',data=frame(flags,1,1,bits))
# illegal first bytes in new b8 profile
for code in list(range(0xF0,0xFE)):
    bits=[]; put(bits,0,1); put(bits,code,8)
    record(f'rgba_b8_illegal_code_{code:02X}','rgba_index2_negative','rgba_b8',f'W=H=1 tail same=0 + reserved first byte 0x{code:02X}',exp_ind='ERR_GRAMMAR',exp_impl='ERR_GRAMMAR',data=frame(0x24,1,1,bits))
# old 0x04 rejects E0..EF and F0..FD
for code in [0xE0,0xE1,0xEF,0xF0,0xFD]:
    bits=[]; put(bits,0,1); put(bits,code,8)
    record(f'rgba_base_illegal_code_{code:02X}','rgba_index2_negative','rgba_base',f'0x04 W=H=1 tail same=0 + code 0x{code:02X} (no second table)',exp_ind='ERR_GRAMMAR',exp_impl='ERR_GRAMMAR',data=frame(0x04,1,1,bits))
# published vectors from rgba11/FORMAT.md
vectors=[('v1_b6','1c',bytes.fromhex('514e43321c01010000d72f089f'),bytes([0,0,0,0]),'a61ce90d9b5b0c63bbcf07a6766620805bb82ff763f064644a8777594cf21891'),
 ('v1_b8','24',bytes.fromhex('514e4332240101000090dc590e'),bytes([0,0,0,0]),'fd1fb76323b7dad4a6cc0f409e8e9e333c857cbaad97a98de1f29e23750e845d'),
 ('v1_b10','2c',bytes.fromhex('514e43322c010100005197293e'),bytes([0,0,0,0]),'82aeb739513ef1bd97f4ee288b49408201c8fccc0392e533f67921316840bce4'),
 ('v2_b8','24',bytes.fromhex('514e4332240101fe0304060800a25a58bf'),bytes([1,2,3,4]),'a51b0dbf657c56dbb14c31549a34815fff654e2cec2a35336ac6088d7dfb66a4'),
 ('v3_b8','24',bytes.fromhex('514e433224030180055816c43d01a7773d86'),bytes([0,0,0,1,0,0,0,0x41,0,0,0,1]),'8a943079766d17cc0c55177a43c452328f5be8e7f19bee82fb1baacc2eefde7b')]
for name,prof,st,raw,expectsha in vectors:
    sha=hashlib.sha256(st).hexdigest(); ok=(sha==expectsha); write(TMP,st); p=run([IND_R,'decode',TMP,TMPOUT]); ri=(open(TMPOUT,'rb').read()==raw) if p.returncode==0 and os.path.exists(TMPOUT) else False; q=run([IMPL_R,'decode','--in',TMP,'--out',TMPOUT]); ai=(open(TMPOUT,'rb').read()==raw) if q.returncode==0 else False
    record(f'rgba_vector_{name}','rgba_vector_positive',f'rgba_{prof} ',f'FORMAT vector {name}; published sha match={ok}; raw match ind={ri} impl={ai}',exp_ind='OK',exp_impl='OK',raw_eq_ind=1 if ri else 0,raw_eq_impl=1 if ai else 0,data=st,notes=('sha_expected_ok' if ok else 'SHA_MISMATCH'))

# ---------- D. YUVA gap8 negative/positive crafted ----------
def g8head(bits,pred): put(bits,15,4); put(bits,1,1); put(bits,15,4); put(bits,pred,1)
# first-row pred=1
bits=[]; put(bits,0,1); g8head(bits,1); put(bits,1,1)
record('yuva_gap8_first_row_pred1','yuva_gap8_negative','yuva_0x15','W=16,H=1 Y row0 gap8 pred=1',exp_ind='ERR_PREFIX',exp_impl='ERR_PREFIX',data=frame(0x15,16,1,bits,extra=4))
# first-row old UP inner=0
bits=[]; put(bits,0,1); put(bits,15,4); put(bits,1,1); put(bits,0,4)
record('yuva_first_row_old_up_gh','yuva_gap8_negative','yuva_0x15','W=16,H=1 Y row0 tag15 ext1 inner0 (old UP GH at y=0)',exp_ind='ERR_PREFIX',exp_impl='ERR_PREFIX',data=frame(0x15,16,1,bits,extra=4))
# gap8 gamma overlong (17 zeros)
bits=[]; put(bits,0,1); g8head(bits,0); bits.extend([0]*17)
record('yuva_gap8_gamma_overlong','yuva_gap8_negative','yuva_0x15','W=16,H=1 Y row0 gap8 pred0, readGamma sees 17 leading zeros before 1',exp_ind='ERR_RUN',exp_impl='ERR_RUN',data=frame(0x15,16,1,bits,extra=6))
# gap8 nonzero u field is zero
bits=[]; put(bits,0,1); g8head(bits,0); bits.append(1); put(bits,0,8)
record('yuva_gap8_nonzero_field_zero','yuva_gap8_negative','yuva_0x15','W=16,H=1 Y gap8 pred0 gamma(1) then 8-bit u=0',exp_ind='ERR_GRAMMAR',exp_impl='ERR_GRAMMAR',data=frame(0x15,16,1,bits,extra=4))
# cross block full n=16: gamma(18) -> g=17>16
bits=[]; put(bits,0,1); g8head(bits,0); add_gamma(bits,18)
record('yuva_gap8_cross_block_full','yuva_gap8_negative','yuva_0x15','W=16,H=1 Y gap8 pred0 gamma(18) => g=17 > remaining 16',exp_ind='ERR_RUN',exp_impl='ERR_RUN',data=frame(0x15,16,1,bits,extra=4))
# cross block tail n=8: gamma(10) -> g=9>8
bits=[]; put(bits,0,1); g8head(bits,0); add_gamma(bits,10)
record('yuva_gap8_cross_block_tail','yuva_gap8_negative','yuva_0x15','W=8,H=1 Y short-tail n=8 gap8 pred0 gamma(10) => g=9 > 8',exp_ind='ERR_RUN',exp_impl='ERR_RUN',data=frame(0x15,8,1,bits,extra=4))
# old tag14 noncanonical
bits=[]; put(bits,0,1); put(bits,14,4); put(bits,0,4); put(bits,2,8)
record('yuva_tag14_noncanonical','yuva_gap8_negative','yuva_0x15','W=16,H=1 Y row0 legacy tag14: 4 zero bits then 8-bit u=2 (<4)',exp_ind='ERR_GRAMMAR',exp_impl='ERR_GRAMMAR',data=frame(0x15,16,1,bits,extra=4))
# RUN token in tail
bits=[]; put(bits,0,1); put(bits,15,4); put(bits,0,1)
record('yuva_run_in_tail','yuva_gap8_negative','yuva_0x15','W=8,H=1 Y short-tail tag15 ext0 RUN',exp_ind='ERR_RUN',exp_impl='ERR_RUN',data=frame(0x15,8,1,bits,extra=4))
# RUN count over remaining full blocks
bits=[]; put(bits,0,1); put(bits,15,4); put(bits,0,1); put(bits,1,8)
record('yuva_run_count_over','yuva_gap8_negative','yuva_0x15','W=16,H=1 Y RUN count=2 > remaining full blocks 1',exp_ind='ERR_RUN',exp_impl='ERR_RUN',data=frame(0x15,16,1,bits,extra=4))
# ROW RUN repeat at y0
bits=[]; put(bits,1,2)
record('yuva_rowrun_repeat_y0','yuva_gap8_negative','yuva_0x15','W=16,H=1 row prefix 10 (REPEAT_RUN) at y=0',exp_ind='ERR_PREFIX',exp_impl='ERR_PREFIX',data=frame(0x15,16,1,bits,extra=4))
# ROW RUN const gamma overlong
bits=[]; put(bits,3,2); put(bits,0,8); bits.extend([0]*17)
record('yuva_rowrun_const_gamma_overlong','yuva_gap8_negative','yuva_0x15','W=16,H=1 Y CONST_RUN v=0 then 17 leading zeros in gamma',exp_ind='ERR_RUN',exp_impl='ERR_RUN',data=frame(0x15,16,1,bits,extra=6))
# ROW RUN const count over
bits=[]; put(bits,3,2); put(bits,0,8); add_gamma(bits,2)
record('yuva_rowrun_const_count_over','yuva_gap8_negative','yuva_0x15','W=16,H=1 Y CONST_RUN v=0 gamma(2) > ph=1',exp_ind='ERR_RUN',exp_impl='ERR_RUN',data=frame(0x15,16,1,bits,extra=4))
# old 0x0D nested tag15 (y>0)
bits=[]; put(bits,0,1); put(bits,0,4); put(bits,0,1); put(bits,15,4); put(bits,1,1); put(bits,15,4)
record('old0d_nested_tag15','legacy_gap8_interop','yuva_0x0D','flags 0x0D W=16,H=2 Y: row0 coded GH tag0; row1 tag15 ext1 inner15 => old nested illegal',exp_ind='ERR_GRAMMAR',exp_impl='ERR_GRAMMAR',data=frame(0x0D,16,2,bits,extra=6))
# old 0x0D first-row UP prefix
bits=[]; put(bits,0,1); put(bits,15,4); put(bits,1,1)
record('old0d_first_row_up','legacy_gap8_interop','yuva_0x0D','flags 0x0D W=16,H=1 Y row0 tag15 ext1 => first row UP ERR_PREFIX before inner',exp_ind='ERR_PREFIX',exp_impl='ERR_PREFIX',data=frame(0x0D,16,1,bits,extra=4))
# valid minimal gap8 example W=16,H=1 Y=[100,0...], U/V/A=0
raw=bytes([100]+[0]*15+[0]*8+[0]*8+[0]*16); bits=[]; put(bits,0,1); g8head(bits,0); bits.append(1); put(bits,200,8); bits.append(1); put(bits,199,8); add_gamma(bits,15); [put(bits,3,2) or put(bits,0,8) or bits.append(1) for _ in range(3)]
# NOTE list comprehension is fine: each const run writes prefix 3 (2b), 8b zero, gamma(1)=1
fr=frame(0x15,16,1,bits); write(TMP,fr); p=run([IND_Y,'decode',TMP,TMPOUT]); ri=(open(TMPOUT,'rb').read()==raw) if p.returncode==0 else False
q=run([IMPL_Y,'decode','--stream',TMP,'--out',TMPOUT]); ai=(open(TMPOUT,'rb').read()==raw) if q.returncode==0 else False
record('yuva_gap8_min_example_16x1','yuva_gap8_positive','yuva_0x15','FORMAT §5 minimal example W=16,H=1 Y=[100,0x15], U/V/A=0; expected 69 payload bits/20 B',exp_ind='OK',exp_impl='OK',raw_eq_ind=1 if ri else 0,raw_eq_impl=1 if ai else 0,data=fr,notes='total_bytes='+str(len(fr)))
# trailing nonzero residual: no extra terminator needed (FORMAT §5 second example)
bits=[]; put(bits,0,1); g8head(bits,0); add_gamma(bits,16); put(bits,10,8); [put(bits,3,2) or put(bits,0,8) or bits.append(1) for _ in range(3)]
raw2=bytes([0]*15+[5]+[0]*8+[0]*8+[0]*16); fr2=frame(0x15,16,1,bits); write(TMP,fr2); p=run([IND_Y,'decode',TMP,TMPOUT]); ri=(open(TMPOUT,'rb').read()==raw2) if p.returncode==0 else False; q=run([IMPL_Y,'decode','--stream',TMP,'--out',TMPOUT]); ai=(open(TMPOUT,'rb').read()==raw2) if q.returncode==0 else False
record('yuva_gap8_last_nonzero_no_terminator','yuva_gap8_positive','yuva_0x15','FORMAT §5 second example W=16,H=1 Y=[0x15,5], U/V/A=0; gap8 body gamma(16)+u=10 ends at block end',exp_ind='OK',exp_impl='OK',raw_eq_ind=1 if ri else 0,raw_eq_impl=1 if ai else 0,data=fr2,notes='total_bytes='+str(len(fr2)))

# non-minimal all-zero gap8 full block is legal
bits=[]; put(bits,0,1); g8head(bits,0); add_gamma(bits,17); [put(bits,3,2) or put(bits,0,8) or bits.append(1) for _ in range(3)]
fr=frame(0x15,16,1,bits); write(TMP,fr); p=run([IND_Y,'decode',TMP,TMPOUT]); ri=(open(TMPOUT,'rb').read()==b'\0'*48) if p.returncode==0 else False; q=run([IMPL_Y,'decode','--stream',TMP,'--out',TMPOUT]); ai=(open(TMPOUT,'rb').read()==b'\0'*48) if q.returncode==0 else False
record('yuva_gap8_nonminimal_allzero','yuva_gap8_positive','yuva_0x15','W=16,H=1 all-zero rows; Y uses gap8 pred0 gamma(17) (16 zeros); U/V/A CONST_RUN zero',exp_ind='OK',exp_impl='OK',raw_eq_ind=1 if ri else 0,raw_eq_impl=1 if ai else 0,data=fr)
# mutate minimal example flags to 0x0D, recompute CRC: old profile must reject gap8 at first row
record('gap8_flag_mutated_to_0d','legacy_gap8_interop','yuva_0x15','minimal gap8 example flags changed 0x15->0x0D with CRC recalculated; old 0x0D branch sees first-row tag15 ext1',exp_ind='ERR_PREFIX',exp_impl='ERR_PREFIX',data=setflag(fr,0x0D))
# NOTE above uses fr=nonminimal allzero gap8 example (still gap8 first row)

# ---------- E. actual-stream sweep: truncation/CRC/trailing, both decoders ----------
def sweep(entries,kind,dec_ind,dec_impl,expected):
    bad=[]; n=0
    for profile,path in entries:
        d=open(path,'rb').read(); n+=1
        if kind=='trunc1': m=d[:-1]
        elif kind=='crcflip': m=d[:-1]+bytes([d[-1]^1])
        elif kind=='trail': m=d+b'\0'
        si=dec_ind(m); sa=dec_impl(m)
        if si!=expected or sa!=expected: bad.append({'profile':profile,'path':os.path.relpath(path,ROOT),'ind':si,'impl':sa})
    return {'kind':kind,'n':n,'expected':expected,'bad_count':len(bad),'bad':bad[:20]}
entries=[('rgba_'+r['config'],os.path.join(RROOT,r['config'],r['id']+'.qnc2')) for r in rg_batch]
entries_y=[('yuva_0x15',os.path.join(YROOT,r['id']+'.qnc2')) for r in yv_batch]
sweep_res={}
for fam,ents,di,da in [('rgba_all_configs',entries,ind_r,impl_r),('yuva_0x15',entries_y,ind_y,impl_y)]:
    for kind,exp in [('trunc1','ERR_TRUNCATED'),('crcflip','ERR_CRC'),('trail','ERR_TRAILING')]:
        sweep_res[fam+'_'+kind]=sweep(ents,kind,di,da,exp)
        print(fam,kind,sweep_res[fam+'_'+kind]['n'],sweep_res[fam+'_'+kind]['bad_count'],flush=True)

# ---------- F. padding mutations on actual streams with pad_bits>0 ----------
pad_res={}
for fam,rows,root,di,da in [('rgba',rg_batch,RROOT,ind_r,impl_r),('yuva',yv_batch,YROOT,ind_y,impl_y)]:
    good=[]; picks=[]; seen=set()
    if fam=='rgba':
        for cfg in ['base','b6','b8','b10']:
            gg=sorted([r for r in rows if r['config']==cfg and int(r['dec_payload_bits'])%8!=0],key=lambda r:int(r['stream_bytes']))
            for r in ([gg[0],gg[-1]] if gg else []):
                key=(r['id'],r['config'])
                if key not in seen: seen.add(key); picks.append(r)
    else:
        gg=sorted([r for r in rows if int(r['payload_bits'])%8!=0],key=lambda r:int(r['stream_bytes']))
        picks=gg[:2]+gg[-2:]
    out=[]
    for r in picks:
        i=r['id']; cfg=r.get('config','')
        path=os.path.join(root,cfg,i+'.qnc2') if fam=='rgba' else os.path.join(root,i+'.qnc2')
        d=bytearray(open(path,'rb').read()); pb=int(r['dec_payload_bits'] if fam=='rgba' else r['payload_bits']); pos=pb%8
        d[len(d)-5]|=1<<pos
        m=bytes(d); bad_pad=bytearray(d); # no CRC recompute
        si=di(m); sa=da(m); m2=recalc(m)
        row={'profile':('rgba_'+cfg if fam=='rgba' else 'yuva_0x15'),'item':i,'payload_bits':pb,'pad_bit':pos,'without_crc_recalc_ind':si,'without_crc_recalc_impl':sa,'with_crc_recalc_ind':di(m2),'with_crc_recalc_impl':da(m2)}
        out.append(row)
    pad_res[fam]=out
print('padding cases',sum(len(v) for v in pad_res.values()),flush=True)

# ---------- G. simple synthetic positive roundtrips and encoder/decoder cross checks ----------
syn_res=[]
def enc_ind_r(raw,w,h,b):
    write(TMPOUT2,raw); out=os.path.join(NEG,'tmp_ind.qnc2'); p=run([IND_R,'encode',str(b),str(w),str(h),TMPOUT2,out]); return open(out,'rb').read() if p.returncode==0 else b''
def enc_impl_r(raw,w,h,prof):
    write(TMPOUT2,raw); out=os.path.join(NEG,'tmp_impl.qnc2'); p=run([IMPL_R,'encode','--profile',prof,'--raw',TMPOUT2,'--width',str(w),'--height',str(h),'--out',out]); return open(out,'rb').read() if p.returncode==0 else b''
def enc_ind_y(raw,w,h):
    write(TMPOUT2,raw); out=os.path.join(NEG,'tmp_ind.qnc2'); p=run([IND_Y,'encode',str(w),str(h),TMPOUT2,out]); return open(out,'rb').read() if p.returncode==0 else b''
def enc_impl_y(raw,w,h):
    write(TMPOUT2,raw); out=os.path.join(NEG,'tmp_impl.qnc2'); p=run([IMPL_Y,'encode','--mode','gap8','--w',str(w),'--h',str(h),'--raw',TMPOUT2,'--stream',out]); return open(out,'rb').read() if p.returncode==0 else b''
# rgba transparent hidden RGB, short tail + same
for name,raw,w,h in [('transparent_hidden_rgb_w2',bytes([12,34,56,0])*2,2,1),('transparent_hidden_rgb_w1',bytes([12,34,56,0]),1,1),('rgbanonflat_w10',bytes([v for i in range(10) for v in ((i*37+11)&255,(i*53+7)&255,(i*71+3)&255,0 if i%3==0 else 255)]),10,1)]:
    for b,prof in [(6,'b6'),(8,'b8'),(10,'b10')]:
        si=enc_ind_r(raw,w,h,b); sa=enc_impl_r(raw,w,h,prof); eq=(si==sa and len(si)>0); write(TMP,si); pi=run([IND_R,'decode',TMP,TMPOUT]); ri=(pi.returncode==0 and open(TMPOUT,'rb').read()==raw); q=run([IMPL_R,'decode','--in',TMP,'--out',TMPOUT]); ai=(q.returncode==0 and open(TMPOUT,'rb').read()==raw)
        syn_res.append({'case':name,'profile':prof,'stream_bytes':len(si),'encoders_byte_equal':1 if eq else 0,'decode_raw_equal_ind':1 if ri else 0,'decode_raw_equal_impl':1 if ai else 0})
# YUVA minimal example encoder agreement and mixed synthetic

raw=bytes([100]+[0]*15+[0]*8+[0]*8+[0]*16)
si=enc_ind_y(raw,16,1); sa=enc_impl_y(raw,16,1); write(TMP,si); pi=run([IND_Y,'decode',TMP,TMPOUT]); ri=(pi.returncode==0 and open(TMPOUT,'rb').read()==raw); q=run([IMPL_Y,'decode','--stream',TMP,'--out',TMPOUT]); ai=(q.returncode==0 and open(TMPOUT,'rb').read()==raw); syn_res.append({'case':'yuva_gap8_min_example','profile':'yuva_0x15','stream_bytes':len(si),'encoders_byte_equal':1 if si==sa and si else 0,'decode_raw_equal_ind':1 if ri else 0,'decode_raw_equal_impl':1 if ai else 0})
# mixed synthetic W=17,H=2 sparse
w,h=17,2; cw,ch=9,1
Y=bytearray(w*h); Y[0]=9; Y[5]=3; Y[16]=7; Y[w+1]=20; Y[w+8]=4; Y[w+16]=8
U=bytearray(cw*ch); U[0]=8; U[8]=2; V=bytearray(cw*ch); V[4]=6; A=bytearray(w*h); A[0]=200; A[w+2]=10; A[w+16]=128
raw=bytes(Y+U+V+A); si=enc_ind_y(raw,w,h); sa=enc_impl_y(raw,w,h); write(TMP,si); pi=run([IND_Y,'decode',TMP,TMPOUT]); ri=(pi.returncode==0 and open(TMPOUT,'rb').read()==raw); q=run([IMPL_Y,'decode','--stream',TMP,'--out',TMPOUT]); ai=(q.returncode==0 and open(TMPOUT,'rb').read()==raw); syn_res.append({'case':'yuva_gap8_mixed_w17_h2','profile':'yuva_0x15','stream_bytes':len(si),'encoders_byte_equal':1 if si==sa and si else 0,'decode_raw_equal_ind':1 if ri else 0,'decode_raw_equal_impl':1 if ai else 0})

# ---------- write outputs ----------
def wcsv(path,rows,fields):
    with open(path,'w',newline='') as f:
        wr=csv.DictWriter(f,fieldnames=fields); wr.writeheader(); wr.writerows(rows)
wcsv(os.path.join(ROOT,'research/qoi-next/round11-verify/negative_tests.csv'),cases,['case_id','category','profile','construct','expected_ind','expected_impl','expected_old','ind_status','impl_status','old_status','pass_ind','pass_impl','pass_old','raw_equal_ind','raw_equal_impl','notes'])
summary={'crafted_cases':len(cases),'passed_ind':sum(int(c['pass_ind']) for c in cases),'passed_impl':sum(int(c['pass_impl']) for c in cases),'passed_old':sum(int(c['pass_old']) for c in cases),'failed_cases':[c for c in cases if not (int(c['pass_ind']) and int(c['pass_impl']) and int(c['pass_old']))],'sweep':sweep_res,'padding':pad_res,'synthetic_positive':syn_res}
with open(os.path.join(ROOT,'research/qoi-next/round11-verify/negative_summary.json'),'w') as f: json.dump(summary,f,indent=1)
print('crafted',len(cases),'passed_ind',summary['passed_ind'],'passed_impl',summary['passed_impl'],'passed_old',summary['passed_old'],'failed',len(summary['failed_cases']))
for c in summary['failed_cases'][:20]: print('FAIL',c['case_id'],c['expected_ind'],c['ind_status'],c['expected_impl'],c['impl_status'],c['old_status'],c['notes'])
for k,v in sweep_res.items(): print(k,v['n'],v['expected'],'bad',v['bad_count'],v['bad'][:2])
print('padding',json.dumps(pad_res)[:1500])
print('synthetic',syn_res)