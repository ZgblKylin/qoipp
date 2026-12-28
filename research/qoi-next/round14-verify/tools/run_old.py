#!/usr/bin/env python3
# Independent full old-four-layout real corpus verification (round14-verify).
import argparse, csv, hashlib, json, os, struct, subprocess, sys, threading, zlib
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor, as_completed

ROOT = Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
V = ROOT / 'research/qoi-next/round14-verify'
B = ROOT / 'bin/qoi-next-research/build-verify14'
TMP = ROOT / 'bin/qoi-next-research/round14-verify/tmp_old'
CAND = B / 'myref_cand'
REF = {'c12': B / 'myref_c12', 'copy799': B / 'myref_copy799'}

def raw_len(fmt, w, h):
    sx = 2 if fmt in (2, 3, 4, 5) else 1
    sy = 2 if fmt in (2, 3) else 1
    cw, ch = (w + sx - 1) // sx, (h + sy - 1) // sy
    if fmt == 0: return w * h * 3
    if fmt == 1: return w * h * 4
    return w * h + 2 * cw * ch + (w * h if fmt in (3, 5, 7) else 0)

def sha(b): return hashlib.sha256(b).hexdigest()
def rb(p): return Path(p).read_bytes()
def read_csv(path, delim=','):
    with open(path, encoding='utf-8-sig', newline='') as f: return list(csv.DictReader(f, delimiter=delim))
def run(cmd):
    return subprocess.run([str(x) for x in cmd], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=7200)
def uleb(v):
    out = bytearray()
    while True:
        b = v & 127; v >>= 7
        if v: out.append(b | 128)
        else: out.append(b); return bytes(out)
def qnc2_wrap(lf, w, h, payload, bits):
    if bits is not None and bits % 8: assert (payload[-1] >> (bits % 8)) == 0, 'old payload padding'
    body = b'QNC2' + bytes([lf]) + uleb(w) + uleb(h) + payload
    return body + struct.pack('<I', zlib.crc32(body) & 0xFFFFFFFF)
def parse_qnrg(b):
    assert len(b) >= 32 and b[:4] == b'QNRG' and b[4] == 1 and b[5] == 0 and b[6] == 1 and b[7] == 20, 'qnrg header'
    assert (zlib.crc32(b[:16]) & 0xFFFFFFFF) == struct.unpack_from('<I', b, 16)[0], 'qnrg header crc'
    w, h = struct.unpack_from('<II', b, 8)
    bits = struct.unpack_from('<Q', b, len(b) - 12)[0]
    payload = b[20:-12]
    assert len(payload) == (bits + 7) // 8, 'qnrg payload len'
    assert (zlib.crc32(payload) & 0xFFFFFFFF) == struct.unpack_from('<I', b, len(b) - 4)[0], 'qnrg payload crc'
    if bits % 8: assert (payload[-1] >> (bits % 8)) == 0, 'qnrg padding'
    return w, h, bits, payload
def raw_index(suffix):
    idx = {}
    for base, dirs, files in os.walk(ROOT / 'bin/qoi-next-research/data'):
        for f in files:
            if f.endswith(suffix): idx.setdefault(f[:-len(suffix)], Path(base) / f)
    return idx
def file_eq(a, b):
    a = Path(a); b = Path(b)
    if a.stat().st_size != b.stat().st_size: return False
    with open(a, 'rb') as fa, open(b, 'rb') as fb:
        while True:
            x = fa.read(1 << 20); y = fb.read(1 << 20)
            if x != y: return False
            if not x: return True

def load_items(which):
    items = []
    if which == 'rgb':
        rows = read_csv(ROOT / 'research/qoi-next/rgb8/results/rgb8_round8_holdout_streams.csv')
        ridx = raw_index('_rgb24.raw')
        sdir = ROOT / 'bin/qoi-next-research/data/round8/actual_rgb8/streams'
        for r in rows:
            iid = r['id']; w = int(r['width']); h = int(r['height'])
            items.append({'layout': 'rgb', 'fmt': 0, 'id': iid, 'w': w, 'h': h, 'raw': ridx.get(iid), 'ref': 'c12',
                          'rec': {'payload_bits': int(r['payload_bits']), 'old_stream_sha256': r.get('stream_sha256'), 'raw_bytes': int(r['raw_bytes'])},
                          'old_stream': sdir / (iid + '.rgb8')})
    elif which == 'rgba':
        rows = read_csv(ROOT / 'research/qoi-next/copy799/actual_148.csv')
        rawmap = {r['item']: (ROOT / r['raw_path'], r['raw_sha256']) for r in read_csv(ROOT / 'research/qoi-next/rgba11/results/raw_inputs.csv')}
        r11 = {r['id']: r for r in read_csv(ROOT / 'research/qoi-next/round11-newdata/results/r11_items.csv')}
        r12 = {r['id']: r for r in read_csv(ROOT / 'research/qoi-next/round12-newdata/results/r12_items.csv')}
        for r in rows:
            iid = r['item']; w = int(r['width']); h = int(r['height'])
            if iid in rawmap: rawp, rsha = rawmap[iid]
            elif iid in r11: rawp, rsha = ROOT / ('bin/qoi-next-research/build-round11-newdata/raw/%s/rgba32.raw' % iid), r11[iid]['rgba32_sha256']
            elif iid in r12: rawp, rsha = ROOT / ('bin/qoi-next-research/build-round12-newdata/raw/%s/rgba32.raw' % iid), r12[iid]['rgba32_sha256']
            else: rawp, rsha = None, None
            items.append({'layout': 'rgba', 'fmt': 1, 'id': iid, 'w': w, 'h': h, 'raw': rawp, 'ref': 'copy799',
                          'rec': {'raw_sha256': rsha, 'copy_sha256': r['copy_sha256'], 'copy': int(r['copy'])}})
    elif which in ('i420', 'video'):
        rows = read_csv(ROOT / 'bin/qoi-next-research/review-rate8/i420.csv') if which == 'i420' else read_csv(ROOT / 'research/qoi-next/yuv9/results/round9_newdata_flags7.csv')
        ridx = raw_index('_i420.raw')
        for r in rows:
            iid = r['id']; w = int(r['width']); h = int(r['height'])
            rawp = ridx.get(iid)
            if rawp is None and iid.startswith('auto_cam'):
                rawp = ROOT / 'bin/qoi-next-research/data/round6/raw/auto' / (iid[len('auto_'):] + '_i420.raw')
            rec = {'payload_bits': int(r['payload_bits']) if r.get('payload_bits') else None}
            if r.get('raw_sha256_provided'): rec['raw_sha256'] = r['raw_sha256_provided']
            items.append({'layout': which, 'fmt': 2, 'id': iid, 'w': w, 'h': h, 'raw': rawp, 'ref': 'c12', 'rec': rec})
    elif which == 'yuva':
        rows = read_csv(ROOT / 'research/qoi-next/yuva11/results/comparison.csv')
        man = {r['id']: r for r in read_csv(ROOT / 'research/qoi-next/perf13/manifests/yuva_full119.tsv', '\t')}
        for r in rows:
            iid = r['item']; w = int(r['width']); h = int(r['height']); m = man.get(iid, {})
            rawp = ROOT / m['raw_path'] if m.get('raw_path') else None
            items.append({'layout': 'yuva', 'fmt': 3, 'id': iid, 'w': w, 'h': h, 'raw': rawp, 'ref': 'c12',
                          'rec': {'raw_sha256': r['raw_sha256'], 'stream_sha256': r.get('stream_sha256'), 'total_bytes': int(r['total_bytes']) if r.get('total_bytes') else None,
                                  'payload_bits': int(r['payload_bits']) if r.get('payload_bits') else None, 'header_bytes': int(r['header_bytes']) if r.get('header_bytes') else None}})
    return items

def verify_item(item, idx):
    iid = item['id']; fmt = item['fmt']; w = item['w']; h = item['h']; rec = item['rec']
    res = {'layout': item['layout'], 'id': iid, 'w': w, 'h': h, 'fmt': fmt, 'ok': False, 'error': None, 'checks': {}}
    c = res['checks']
    rawp = item['raw']
    if rawp is None or not Path(rawp).exists(): res['error'] = 'raw missing'; return res
    want_rn = raw_len(fmt, w, h)
    if Path(rawp).stat().st_size != want_rn: res['error'] = 'raw size'; return res
    c['raw_size'] = True
    if rec.get('raw_bytes') is not None and rec['raw_bytes'] != want_rn: res['error'] = 'recorded raw_bytes'; return res
    rawsha = None
    if rec.get('raw_sha256'):
        rawsha = sha(rb(rawp)); c['raw_sha'] = rawsha == rec['raw_sha256']
        if not c['raw_sha']: res['error'] = 'raw sha'; return res
    tmpd = TMP / ('w%d' % idx); tmpd.mkdir(parents=True, exist_ok=True)
    candp = tmpd / 'cand.qnc2'; refp = tmpd / 'ref.qnc2'; o1 = tmpd / 'o1.raw'; o2 = tmpd / 'o2.raw'; o3 = tmpd / 'o3.raw'
    for p in (candp, refp, o1, o2, o3): p.unlink(missing_ok=True)
    e1 = run([CAND, 'encode', fmt, w, h, rawp, candp])
    e2 = run([REF[item['ref']], 'encode', fmt, w, h, rawp, refp])
    c['encode_cand'] = e1.returncode == 0; c['encode_ref'] = e2.returncode == 0
    if not (c['encode_cand'] and c['encode_ref']):
        res['error'] = 'encode: ' + e1.stderr.strip() + ' | ' + e2.stderr.strip(); return res
    cb = candp.read_bytes(); rfb = refp.read_bytes(); res['stream_bytes'] = len(cb); res['stream_sha256'] = sha(cb)
    c['cand_eq_ref'] = cb == rfb
    if rec.get('stream_sha256'): c['stream_sha_record'] = res['stream_sha256'] == rec['stream_sha256']
    if rec.get('copy_sha256'): c['copy_sha_record'] = res['stream_sha256'] == rec['copy_sha256']
    if rec.get('copy') is not None: c['copy_bytes_record'] = len(cb) == rec['copy']
    if rec.get('total_bytes') is not None: c['total_bytes_record'] = len(cb) == rec['total_bytes']
    if rec.get('payload_bits') is not None:
        # header length
        L = 5 + len(uleb(w)) + len(uleb(h)); bits = (len(cb) - L - 4) * 8
        c['payload_bits_record'] = L + 4 + (rec['payload_bits'] + 7) // 8 == len(cb)
    if item.get('old_stream') is not None:
        try:
            ow, oh, obits, payload = parse_qnrg(rb(item['old_stream']))
            mig = qnc2_wrap(0, w, h, payload, obits)
            c['old_meta'] = ow == w and oh == h and obits == rec['payload_bits'] and sha(rb(item['old_stream'])) == rec['old_stream_sha256']
            c['old_payload_migrates'] = mig == cb
        except Exception as ex: res['error'] = 'old stream: ' + str(ex); c['old_meta'] = False; c['old_payload_migrates'] = False
    d1 = run([CAND, 'decode', candp, o1, fmt])
    c['cand_decodes_cand'] = d1.returncode == 0 and o1.exists() and file_eq(o1, rawp)
    d2 = run([CAND, 'decode', refp, o2, fmt])
    c['cand_decodes_ref'] = d2.returncode == 0 and o2.exists() and file_eq(o2, rawp)
    d3 = run([REF[item['ref']], 'decode', candp, o3, fmt])
    c['ref_decodes_cand'] = d3.returncode == 0 and o3.exists() and file_eq(o3, rawp)
    for p in (candp, refp, o1, o2, o3): p.unlink(missing_ok=True)
    try: tmpd.rmdir()
    except OSError: pass
    res['ok'] = all(c.values())
    if not res['ok']: res['error'] = 'check failed: ' + ','.join(k for k, v in c.items() if not v)
    return res

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--which', default='all')
    ap.add_argument('--jobs', type=int, default=4)
    ap.add_argument('--limit', type=int, default=0)
    ap.add_argument('--tag', default='full')
    args = ap.parse_args()
    TMP.mkdir(parents=True, exist_ok=True)
    (V / 'results').mkdir(parents=True, exist_ok=True)
    whiches = ['rgb', 'rgba', 'i420', 'video', 'yuva'] if args.which == 'all' else [args.which]
    summary = {'which': whiches, 'jobs': args.jobs, 'suites': {}, 'failures': []}
    for which in whiches:
        items = load_items(which)
        if args.limit: items = items[:args.limit]
        results = [None] * len(items)
        done = 0; started = __import__('time').time()
        print('START', which, len(items), 'items', flush=True)
        with ThreadPoolExecutor(max_workers=args.jobs) as ex:
            futs = {ex.submit(verify_item, it, i): i for i, it in enumerate(items)}
            for fut in as_completed(futs):
                i = futs[fut]
                try: results[i] = fut.result()
                except Exception as e: results[i] = {'layout': which, 'id': items[i]['id'], 'ok': False, 'error': 'exception: ' + repr(e), 'checks': {}}
                done += 1
                if done % 20 == 0 or done == len(items): print('PROGRESS', which, done, '/', len(items), 'elapsed=%.1fs' % (__import__('time').time() - started), flush=True)
        okn = sum(1 for r in results if r and r['ok']); fails = [r for r in results if not (r and r['ok'])]
        keys = sorted({k for r in results for k in r.get('checks', {})})
        counts = {k: sum(1 for r in results if r.get('checks', {}).get(k)) for k in keys}
        st = {'expected': len(items), 'ok': okn, 'failed': len(fails), 'checks': counts}
        summary['suites'][which] = st
        summary['failures'].extend([{'layout': which, 'id': r.get('id'), 'error': r.get('error'), 'checks': r.get('checks')} for r in fails])
        print('SUITE', which, json.dumps(st), flush=True)
        with open(V / 'results' / ('old_%s_%s.json' % (which, args.tag)), 'w', encoding='utf-8') as f: json.dump({'suite': st, 'results': results}, f, ensure_ascii=False, indent=1)
        with open(V / 'results' / ('old_%s_%s.csv' % (which, args.tag)), 'w', encoding='utf-8', newline='') as f:
            cols = ['layout', 'id', 'w', 'h', 'fmt', 'ok', 'stream_bytes', 'stream_sha256', 'error'] + keys
            wr = csv.DictWriter(f, fieldnames=cols); wr.writeheader()
            for r in results:
                row = {k: r.get(k) for k in cols if k in r}; row.update(r.get('checks', {})); wr.writerow(row)
        with open(V / 'results' / ('old_summary_%s.json' % args.tag), 'w', encoding='utf-8') as f: json.dump(summary, f, ensure_ascii=False, indent=2)
    print('TOTAL_OK', sum(s['ok'] for s in summary['suites'].values()), 'TOTAL', sum(s['expected'] for s in summary['suites'].values()), 'FAILS', len(summary['failures']))
    return 0 if not summary['failures'] else 1

if __name__ == '__main__':
    sys.exit(main())
