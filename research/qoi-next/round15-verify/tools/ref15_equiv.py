#!/usr/bin/env python3
"""verify15: independent byte-equivalence / CRC / roundtrip audit of c99ref15 vs c99ref14"""
import csv, hashlib, json, os, struct, subprocess, sys, time, zlib
from pathlib import Path

ROOT = Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
B = ROOT / 'bin/qoi-next-research/build-verify15'
OUT = ROOT / 'research/qoi-next/round15-verify/results'
TMP = B / 'equiv_tmp'
CLI15 = B / 'bin15' / 'qnref'
CLI14 = B / 'bin14' / 'qnref'
FMT = {'rgb24':0,'rgb':0,'rgba32':1,'rgba':1,'i420':2,'yuva420p':3,'yuva':3}

def read_csv(path, delim=','):
    with open(path, encoding='utf-8-sig', newline='') as f:
        return list(csv.DictReader(f, delimiter=delim))

def sha(b): return hashlib.sha256(b).hexdigest()

def run(cmd):
    return subprocess.run([str(x) for x in cmd], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=3600)

def raw_len(fmt, w, h):
    sx = 2 if fmt in (2,3,4,5) else 1
    sy = 2 if fmt in (2,3) else 1
    cw, ch = (w + sx - 1)//sx, (h + sy - 1)//sy
    if fmt == 0: return w*h*3
    if fmt == 1: return w*h*4
    return w*h + 2*cw*ch + (w*h if fmt in (3,5,7) else 0)

def raw_index(suffix):
    idx = {}
    for base, dirs, files in os.walk(ROOT / 'bin/qoi-next-research/data'):
        for f in files:
            if f.endswith(suffix): idx.setdefault(f[:-len(suffix)], Path(base)/f)
    return idx

def parse_qnc2(b):
    assert b[:4] == b'QNC2', 'magic'
    flags = b[4]; pos = 5
    def uleb():
        nonlocal pos
        v = 0; sh = 0
        while True:
            c = b[pos]; pos += 1
            v |= (c & 127) << sh
            if not (c & 128): return v
            sh += 7
            assert sh <= 28, 'uleb'
    w = uleb(); h = uleb()
    return flags, w, h, pos

def load_items():
    items = []
    # fixed 29 main manifests
    for k in ['rgb','rgba','i420','yuva']:
        for r in read_csv(ROOT/'research/qoi-next/bench-rounds/manifests'/(k+'_main.tsv'), '\t'):
            items.append({'group':'fixed29','sub':k,'id':r['id'],'fmt':FMT[r['layout']],'w':int(r['width']),'h':int(r['height']),
                          'raw':ROOT/r['raw_path'],'raw_sha':r.get('raw_sha256'),'rec':{}})
    # old four 646
    # rgb 59
    ridx = raw_index('_rgb24.raw')
    sdir = ROOT/'bin/qoi-next-research/data/round8/actual_rgb8/streams'
    for r in read_csv(ROOT/'research/qoi-next/rgb8/results/rgb8_round8_holdout_streams.csv'):
        iid = r['id']
        items.append({'group':'old646','sub':'rgb','id':iid,'fmt':0,'w':int(r['width']),'h':int(r['height']),
                      'raw':ridx.get(iid),'raw_sha':None,'rec':{'old_stream':str(sdir/(iid+'.rgb8')),'payload_bits':int(r['payload_bits']),'raw_bytes':int(r['raw_bytes'])}})
    # rgba 148
    rawmap = {r['item']:(ROOT/r['raw_path'], r['raw_sha256']) for r in read_csv(ROOT/'research/qoi-next/rgba11/results/raw_inputs.csv')}
    r11 = {r['id']:r for r in read_csv(ROOT/'research/qoi-next/round11-newdata/results/r11_items.csv')}
    r12 = {r['id']:r for r in read_csv(ROOT/'research/qoi-next/round12-newdata/results/r12_items.csv')}
    for r in read_csv(ROOT/'research/qoi-next/copy799/actual_148.csv'):
        iid = r['item']
        if iid in rawmap: rawp, rsha = rawmap[iid]
        elif iid in r11: rawp, rsha = ROOT/('bin/qoi-next-research/build-round11-newdata/raw/%s/rgba32.raw'%iid), r11[iid]['rgba32_sha256']
        elif iid in r12: rawp, rsha = ROOT/('bin/qoi-next-research/build-round12-newdata/raw/%s/rgba32.raw'%iid), r12[iid]['rgba32_sha256']
        else: rawp, rsha = None, None
        items.append({'group':'old646','sub':'rgba','id':iid,'fmt':1,'w':int(r['width']),'h':int(r['height']),
                      'raw':rawp,'raw_sha':rsha,'rec':{'copy_sha256':r['copy_sha256'],'copy':int(r['copy'])}})
    # i420 306 + video 14
    iidx = raw_index('_i420.raw')
    for sub, path in [('i420', ROOT/'bin/qoi-next-research/review-rate8/i420.csv'), ('video', ROOT/'research/qoi-next/yuv9/results/round9_newdata_flags7.csv')]:
        for r in read_csv(path):
            iid = r['id']; rawp = iidx.get(iid)
            if rawp is None and iid.startswith('auto_cam'):
                rawp = ROOT/'bin/qoi-next-research/data/round6/raw/auto'/(iid[len('auto_'):]+'_i420.raw')
            rec = {}
            if r.get('payload_bits'): rec['payload_bits'] = int(r['payload_bits'])
            if r.get('raw_sha256_provided'): rec['raw_sha'] = r['raw_sha256_provided']
            items.append({'group':'old646','sub':sub,'id':iid,'fmt':2,'w':int(r['width']),'h':int(r['height']),
                          'raw':rawp,'raw_sha':r.get('raw_sha256_provided'),'rec':rec})
    # yuva 119
    man = {r['id']: r for r in read_csv(ROOT/'research/qoi-next/perf14/manifests/yuva_full119.tsv', '\t')}
    comp = {r['item']: r for r in read_csv(ROOT/'research/qoi-next/yuva11/results/comparison.csv')}
    for iid, m in man.items():
        c = comp.get(iid, {})
        items.append({'group':'old646','sub':'yuva','id':iid,'fmt':3,'w':int(m['width']),'h':int(m['height']),
                      'raw':ROOT/m['raw_path'],'raw_sha':m.get('raw_sha256'),'rec':{'stream_sha256':c.get('stream_sha256'),'total_bytes':int(c['total_bytes']) if c.get('total_bytes') else None}})
    return items

def main():
    TMP.mkdir(parents=True, exist_ok=True)
    items = load_items()
    counts = {}
    fails = []
    rows = []
    t0 = time.time()
    for n, it in enumerate(items):
        ck = {}
        try:
            rawp = it['raw']
            if rawp is None or not Path(rawp).exists(): raise RuntimeError('raw missing: %s' % rawp)
            want = raw_len(it['fmt'], it['w'], it['h'])
            if Path(rawp).stat().st_size != want: raise RuntimeError('raw size')
            rawsha = sha(Path(rawp).read_bytes()) if it['raw_sha'] or it['rec'].get('raw_sha') else None
            needsha = it['raw_sha'] or it['rec'].get('raw_sha')
            ck['raw_sha'] = (rawsha == needsha) if needsha else True
            s15 = TMP/'s15.qnc'; s14 = TMP/'s14.qnc'; o = TMP/'out.raw'
            for p in (s15, s14, o): p.unlink(missing_ok=True)
            e15 = run([CLI15,'encode',fmtname(it['fmt']),it['w'],it['h'],rawp,s15])
            e14 = run([CLI14,'encode',fmtname(it['fmt']),it['w'],it['h'],rawp,s14])
            ck['enc15'] = e15.returncode == 0; ck['enc14'] = e14.returncode == 0
            if not (ck['enc15'] and ck['enc14']): raise RuntimeError('encode rc: %s | %s' % (e15.stderr.strip(), e14.stderr.strip()))
            b15 = s15.read_bytes(); b14 = s14.read_bytes()
            ck['bytes_equal'] = (b15 == b14)
            ck['len_gt_header'] = len(b15) > 7
            flags, w, h, hlen = parse_qnc2(b15)
            ck['hdr'] = (w == it['w'] and h == it['h'] and flags == (21 if it['fmt'] in (3,5,7) else [0,36,1,0,65,85,129,149][it['fmt']]))
            # independent CRC via zlib
            ck['crc_zlib'] = (zlib.crc32(b15[:-4]) & 0xFFFFFFFF) == struct.unpack_from('<I', b15, len(b15)-4)[0]
            ck['crc14_zlib'] = (zlib.crc32(b14[:-4]) & 0xFFFFFFFF) == struct.unpack_from('<I', b14, len(b14)-4)[0]
            rec = it['rec']
            if rec.get('copy_sha256'): ck['rec_sha'] = sha(b15) == rec['copy_sha256']
            if rec.get('copy') is not None: ck['rec_bytes'] = len(b15) == rec['copy']
            if rec.get('stream_sha256'): ck['rec_sha'] = sha(b15) == rec['stream_sha256']
            if rec.get('total_bytes') is not None: ck['rec_bytes'] = len(b15) == rec['total_bytes']
            if rec.get('payload_bits') is not None:
                ck['bits_reclen'] = hlen + 4 + (rec['payload_bits'] + 7)//8 == len(b15)
            # old rgb8 stream migrates to same QNC2 payload?
            if rec.get('old_stream') and Path(rec['old_stream']).exists():
                ob = Path(rec['old_stream']).read_bytes()
                # QNRG: 20B header, payload, 12B tail; migrate payload with KEEP/RGB flag 0
                bits = struct.unpack_from('<Q', ob, len(ob)-12)[0]
                payload = ob[20:-12]
                def uleb(v):
                    o = bytearray()
                    while True:
                        c = v & 127; v >>= 7
                        if v: o.append(c|128)
                        else: o.append(c); return bytes(o)
                body = b'QNC2' + bytes([0]) + uleb(it['w']) + uleb(it['h']) + payload
                mig = body + struct.pack('<I', zlib.crc32(body) & 0xFFFFFFFF)
                ck['old_qnrg_meta'] = (struct.unpack_from('<Q', ob, len(ob)-12)[0] == rec['payload_bits'] and len(payload) == (bits+7)//8)
                ck['old_migrates'] = (mig == b15)
            # decode with both
            d15 = run([CLI15,'decode',s15,o,fmtname(it['fmt'])]); ck['dec15'] = d15.returncode == 0 and o.exists() and o.read_bytes() == Path(rawp).read_bytes()
            o.unlink(missing_ok=True)
            d14 = run([CLI14,'decode',s15,o,fmtname(it['fmt'])]); ck['dec14'] = d14.returncode == 0 and o.exists() and o.read_bytes() == Path(rawp).read_bytes()
            o.unlink(missing_ok=True)
            for p in (s15, s14, o): p.unlink(missing_ok=True)
            ok = all(ck.values())
        except Exception as ex:
            ok = False; ck['error'] = str(ex)
        key = (it['group'], it['sub'])
        counts.setdefault(key, [0,0])
        counts[key][0] += 1; counts[key][1] += 1 if ok else 0
        if not ok: fails.append({'group':it['group'],'sub':it['sub'],'id':it['id'],'checks':ck})
        rows.append({'group':it['group'],'sub':it['sub'],'id':it['id'],'fmt':it['fmt'],'w':it['w'],'h':it['h'],'ok':ok,'checks':','.join(k for k,v in ck.items() if v)})
        if (n+1) % 100 == 0: print('progress', n+1, '/', len(items), 'fails', len(fails), flush=True)
    summary = {'items': len(items), 'groups': {str(k): {'total': v[0], 'ok': v[1]} for k,v in counts.items()}, 'fails': fails, 'elapsed_s': round(time.time()-t0, 2)}
    (OUT/'ref15_equiv.json').write_text(json.dumps(summary, indent=2))
    with (OUT/'ref15_equiv.csv').open('w', newline='') as f:
        wr = csv.DictWriter(f, fieldnames=['group','sub','id','fmt','w','h','ok','checks']); wr.writeheader(); wr.writerows(rows)
    print(json.dumps({k: summary[k] for k in ['items','groups','elapsed_s']}, indent=2))
    print('FAILS', len(fails))
    for x in fails[:20]: print(x)
    return 1 if fails else 0

def fmtname(fmt): return ['rgb','rgba','i420','yuva','i422','yuva422p','i444','yuva444p'][fmt]

if __name__ == '__main__':
    sys.exit(main())
