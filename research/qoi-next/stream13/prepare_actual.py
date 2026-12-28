#!/usr/bin/env python3
"""stream13: regenerate read-only reference streams for actual design/regression
sets with the c99ref12 whole-image reference (qnref). All generated streams and
manifests go to ignored bin/qoi-next-research/build-stream13; tracked results only
summaries. Design/regression sets only, not a new holdout."""
import concurrent.futures, csv, hashlib, json, os, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
BUILD = os.path.join(ROOT, 'bin', 'qoi-next-research', 'build-stream13')
QNREF = os.path.join(BUILD, 'qnref')

def rel(p):
    return os.path.relpath(p, ROOT).replace(os.sep, '/')

def read_csv(relpath):
    with open(os.path.join(ROOT, relpath), newline='', encoding='utf-8-sig') as f:
        return list(csv.DictReader(f))

def read_tsv(relpath):
    with open(os.path.join(ROOT, relpath), newline='', encoding='utf-8-sig') as f:
        return list(csv.DictReader(f, delimiter='\t'))

def sha256_file(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()

def job(jobs, spec):
    jobs.append(spec)

def run_jobs(jobs):
    def one(p):
        fmt, w, h, rawp, refp = p
        if os.path.exists(refp):
            tmp = refp + '.dec.tmp'
            try:
                cp = subprocess.run([QNREF, 'decode', refp, tmp, fmt], capture_output=True, text=True)
                if cp.returncode == 0 and os.path.getsize(tmp) == os.path.getsize(rawp):
                    with open(tmp, 'rb') as f1, open(rawp, 'rb') as f2:
                        if f1.read() == f2.read():
                            return (p, 0, 'cached')
            except OSError:
                pass
            finally:
                if os.path.exists(tmp):
                    try: os.remove(tmp)
                    except OSError: pass
        cp = subprocess.run([QNREF, 'encode', fmt, str(w), str(h), rawp, refp], capture_output=True, text=True)
        if cp.returncode != 0:
            return (p, cp.returncode, cp.stdout + cp.stderr)
        return (p, 0, cp.stdout.strip())
    bad = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=12) as ex:
        for i, (p, rc, msg) in enumerate(ex.map(one, jobs)):
            if rc != 0:
                print('refgen FAIL', p[0], p[1], p[2], p[3], rc, msg, flush=True); bad += 1
            if (i + 1) % 40 == 0: print('refgen %d/%d' % (i + 1, len(jobs)), flush=True)
    if bad: raise SystemExit('refgen failures: %d' % bad)

def main():
    os.makedirs(BUILD, exist_ok=True)
    if not os.path.exists(QNREF):
        raise SystemExit('missing qnref; build it first')
    out = {'note': 'references regenerated from restored raw with c99ref12 qnref (798-line baseline); all sets are design/regression sets, not a new holdout.', 'reference': 'research/qoi-next/c99ref12/qnref.c + qoi_next.h'}

    # ---- RGB59: rgb8 round8 holdout, flags 0x00 ----
    rows = read_csv('research/qoi-next/rgb8/results/rgb8_round8_holdout_streams.csv')
    # rgb8_round8_holdout_streams.csv records the old QNRG container (20+payload+12).
    # c99ref12 rgb8_holdout.csv records the formal QNC2 wrap (qnc2_bytes/payload_bits).
    rgbq = {r['id']: r for r in read_csv('research/qoi-next/c99ref12/results/rgb8_holdout.csv')}
    idx = {}
    for dp, _dn, fn in os.walk(os.path.join(ROOT, 'bin/qoi-next-research/data/round8/raw')):
        for n in fn:
            if n.endswith('_rgb24.raw'): idx[n[:-len('_rgb24.raw')]] = os.path.join(dp, n)
    refdir = os.path.join(BUILD, 'ref_rgb'); os.makedirs(refdir, exist_ok=True)
    jobs = []; meta = []
    for r in rows:
        iid = r['id']; w = int(r['width']); h = int(r['height']); rawp = idx[iid]
        if os.path.getsize(rawp) != w * h * 3: raise SystemExit('rgb raw size ' + iid)
        refp = os.path.join(refdir, iid + '.qnc2'); jobs.append(('rgb', w, h, rawp, refp)); meta.append((iid, r, rawp, refp))
    t0 = time.time(); run_jobs(jobs)
    ok = sha = byt = bits = 0; raw_total = ref_total = 0; bad = []
    for iid, r, rawp, refp in meta:
        b = open(refp, 'rb').read(); raw_total += os.path.getsize(rawp); ref_total += len(b)
        q = rgbq[iid]
        if len(b) == int(q['qnc2_bytes']): byt += 1
        else: bad.append((iid, 'bytes', len(b), q['qnc2_bytes']))
        hlen = 5 + uleb_len(int(r['width'])) + uleb_len(int(r['height']))
        pbytes = len(b) - hlen - 4; pad = pbytes * 8 - int(q['payload_bits'])
        if 0 <= pad < 8 and int(q['payload_bits']) == int(r['payload_bits']): bits += 1
        else: bad.append((iid, 'payload_bits', pbytes * 8, q['payload_bits'], r['payload_bits']))
        sha += 1  # no QNC2 SHA recorded for rgb59; qnc2_bytes + payload_bits + old payload SHA audited by c99ref12
        ok += 1
    if bad: raise SystemExit('RGB59 verification failed: %r' % (bad[:5],))
    with open(os.path.join(BUILD, 'actual_rgb.tsv'), 'w', newline='') as f:
        f.write('id\tflags\tw\th\traw\tref\n')
        for iid, r, rawp, refp in meta: f.write('%s\t00\t%s\t%s\t%s\t%s\n' % (iid, r['width'], r['height'], rel(rawp), rel(refp)))
    out['rgb59_0x00'] = {'items': ok, 'raw_bytes': raw_total, 'ref_bytes': ref_total, 'qnc2_bytes_match_c99ref12': byt, 'payload_bits_match_recorded_old_and_c99ref12': bits, 'qnc2_sha_recorded': 'none (old QNRG payload SHA is not comparable to QNC2 container)', 'elapsed_s': round(time.time() - t0, 1)}

    # ---- RGBA119: old45 (alpha9) + round10 new74, flags 0x24 ----
    oldmap = {r['id']: r for r in read_tsv('research/qoi-next/alpha9/items_alpha9.tsv')}
    def alpha_raw(iid, suffix):
        if iid in oldmap: return os.path.join(ROOT, oldmap[iid][suffix[:-4]])
        return os.path.join(ROOT, 'bin/qoi-next-research/build-round10-newdata/raw', iid, suffix)
    rows = read_csv('research/qoi-next/c99ref12/results/rgba11_actual.csv')
    refdir = os.path.join(BUILD, 'ref_rgba'); os.makedirs(refdir, exist_ok=True)
    jobs = []; meta = []
    for r in rows:
        iid = r['id']; w = int(r['width']); h = int(r['height']); rawp = alpha_raw(iid, 'rgba32.raw')
        if not os.path.exists(rawp): raise SystemExit('missing rgba raw ' + iid + ' ' + rawp)
        if os.path.getsize(rawp) != w * h * 4: raise SystemExit('rgba raw size ' + iid)
        refp = os.path.join(refdir, iid + '.qnc2'); jobs.append(('rgba', w, h, rawp, refp)); meta.append((iid, r, rawp, refp))
    t0 = time.time(); run_jobs(jobs)
    ok = sha = byt = 0; raw_total = ref_total = 0; bad = []
    for iid, r, rawp, refp in meta:
        b = open(refp, 'rb').read(); raw_total += os.path.getsize(rawp); ref_total += len(b)
        hd = sha256_file(refp)
        if hd == r['expected_sha256']: sha += 1
        else: bad.append((iid, 'sha', hd, r['expected_sha256']))
        if len(b) == int(r['expected_bytes']): byt += 1
        else: bad.append((iid, 'bytes', len(b), r['expected_bytes']))
        ok += 1
    if bad: raise SystemExit('RGBA119 verification failed: %r' % (bad[:5],))
    with open(os.path.join(BUILD, 'actual_rgba.tsv'), 'w', newline='') as f:
        f.write('id\tflags\tw\th\traw\tref\n')
        for iid, r, rawp, refp in meta: f.write('%s\t24\t%s\t%s\t%s\t%s\n' % (iid, r['width'], r['height'], rel(rawp), rel(refp)))
    out['rgba119_0x24'] = {'items': ok, 'raw_bytes': raw_total, 'ref_bytes': ref_total, 'sha_matches_recorded': sha, 'bytes_match_recorded': byt, 'elapsed_s': round(time.time() - t0, 1)}

    # ---- RGBA25: round11 new 25, flags 0x24 ----
    rows = read_csv('research/qoi-next/c99ref12/results/round11_new25_rgba.csv')
    refdir = os.path.join(BUILD, 'ref_rgba25'); os.makedirs(refdir, exist_ok=True)
    jobs = []; meta = []
    for r in rows:
        iid = r['id']; w = int(r['width']); h = int(r['height'])
        rawp = os.path.join(ROOT, 'bin/qoi-next-research/build-round11-newdata/raw', iid, 'rgba32.raw')
        if not os.path.exists(rawp) or os.path.getsize(rawp) != w * h * 4: raise SystemExit('rgba25 raw missing ' + iid)
        refp = os.path.join(refdir, iid + '.qnc2'); jobs.append(('rgba', w, h, rawp, refp)); meta.append((iid, r, rawp, refp))
    t0 = time.time(); run_jobs(jobs)
    ok = sha = byt = 0; raw_total = ref_total = 0; bad = []
    for iid, r, rawp, refp in meta:
        b = open(refp, 'rb').read(); raw_total += os.path.getsize(rawp); ref_total += len(b)
        hd = sha256_file(refp)
        if hd == r['expected_sha256']: sha += 1
        else: bad.append((iid, 'sha', hd, r['expected_sha256']))
        if len(b) == int(r['expected_bytes']): byt += 1
        else: bad.append((iid, 'bytes', len(b), r['expected_bytes']))
        ok += 1
    if bad: raise SystemExit('RGBA25 verification failed: %r' % (bad[:5],))
    with open(os.path.join(BUILD, 'actual_rgba25.tsv'), 'w', newline='') as f:
        f.write('id\tflags\tw\th\traw\tref\n')
        for iid, r, rawp, refp in meta: f.write('%s\t24\t%s\t%s\t%s\t%s\n' % (iid, r['width'], r['height'], rel(rawp), rel(refp)))
    out['rgba25_0x24'] = {'items': ok, 'raw_bytes': raw_total, 'ref_bytes': ref_total, 'sha_matches_recorded': sha, 'bytes_match_recorded': byt, 'elapsed_s': round(time.time() - t0, 1)}

    # ---- RGBA round12 new 4, flags 0x24 ----
    summary = json.load(open(os.path.join(ROOT, 'research/qoi-next/round12-newdata/results/r12_results_summary.json')))
    refdir = os.path.join(BUILD, 'ref_rgba4'); os.makedirs(refdir, exist_ok=True)
    jobs = []; meta = []
    for it in summary['items']:
        iid = it['id']; w = int(it['width']); h = int(it['height'])
        rawp = os.path.join(ROOT, 'bin/qoi-next-research/build-round12-newdata/raw', iid, 'rgba32.raw')
        if not os.path.exists(rawp) or os.path.getsize(rawp) != w * h * 4: raise SystemExit('rgba4 raw missing ' + iid)
        refp = os.path.join(refdir, iid + '.qnc2'); jobs.append(('rgba', w, h, rawp, refp)); meta.append((iid, it, rawp, refp))
    t0 = time.time(); run_jobs(jobs)
    ok = sha = byt = 0; raw_total = ref_total = 0; bad = []
    for iid, it, rawp, refp in meta:
        b = open(refp, 'rb').read(); raw_total += os.path.getsize(rawp); ref_total += len(b)
        hd = sha256_file(refp)
        if hd == it['rgba11_0x24_stream_sha256']: sha += 1
        else: bad.append((iid, 'sha', hd, it['rgba11_0x24_stream_sha256']))
        if len(b) == int(it['rgba11_0x24_bytes']): byt += 1
        else: bad.append((iid, 'bytes', len(b), it['rgba11_0x24_bytes']))
        ok += 1
    if bad: raise SystemExit('RGBA4 verification failed: %r' % (bad[:5],))
    with open(os.path.join(BUILD, 'actual_rgba4.tsv'), 'w', newline='') as f:
        f.write('id\tflags\tw\th\traw\tref\n')
        for iid, it, rawp, refp in meta: f.write('%s\t24\t%s\t%s\t%s\t%s\n' % (iid, it['width'], it['height'], rel(rawp), rel(refp)))
    out['rgba4_0x24_round12'] = {'items': ok, 'raw_bytes': raw_total, 'ref_bytes': ref_total, 'sha_matches_recorded': sha, 'bytes_match_recorded': byt, 'elapsed_s': round(time.time() - t0, 1)}

    # ---- YUVA119: old45 + round10 new74, flags 0x15 ----
    comp = read_csv('research/qoi-next/yuva11/results/comparison.csv')
    alpha = {r['id']: r for r in read_tsv('research/qoi-next/alpha9/items_alpha9.tsv')}
    refdir = os.path.join(BUILD, 'ref_yuva'); os.makedirs(refdir, exist_ok=True)
    jobs = []; meta = []
    for r in comp:
        iid = r['item']; w = int(r['width']); h = int(r['height'])
        if r['rate_group'] == 'old45': cand = os.path.join(ROOT, alpha[iid]['yuva420p'])
        else:
            cand = os.path.join(ROOT, 'bin/qoi-next-research/build-round10-newdata/raw', iid, 'yuva420p.raw')
            if not os.path.exists(cand): cand = os.path.join(ROOT, 'bin/qoi-next-research/build-round11-newdata/raw', iid, 'yuva420p.raw')
        if not os.path.exists(cand): raise SystemExit('missing yuva raw ' + iid)
        expect = 2 * w * h + 2 * ((w + 1) // 2) * ((h + 1) // 2)
        if os.path.getsize(cand) != expect: raise SystemExit('yuva raw size ' + iid)
        refp = os.path.join(refdir, iid + '.qnc2'); jobs.append(('yuva', w, h, cand, refp)); meta.append((iid, r, cand, refp))
    t0 = time.time(); run_jobs(jobs)
    ok = sha = byt = bits = 0; raw_total = ref_total = 0; bad = []
    for iid, r, rawp, refp in meta:
        b = open(refp, 'rb').read(); raw_total += os.path.getsize(rawp); ref_total += len(b)
        hd = sha256_file(refp)
        if hd == r['stream_sha256']: sha += 1
        else: bad.append((iid, 'sha', hd, r['stream_sha256']))
        if len(b) == int(r['total_bytes']): byt += 1
        else: bad.append((iid, 'bytes', len(b), r['total_bytes']))
        hlen = 5 + uleb_len(int(r['width'])) + uleb_len(int(r['height']))
        pad = (len(b) - hlen - 4) * 8 - int(r['payload_bits'])
        if 0 <= pad < 8: bits += 1
        else: bad.append((iid, 'payload_bits', pad, r['payload_bits']))
        ok += 1
    if bad: raise SystemExit('YUVA119 verification failed: %r' % (bad[:5],))
    with open(os.path.join(BUILD, 'actual_yuva.tsv'), 'w', newline='') as f:
        f.write('id\tflags\tw\th\traw\tref\n')
        for iid, r, rawp, refp in meta: f.write('%s\t15\t%s\t%s\t%s\t%s\n' % (iid, r['width'], r['height'], rel(rawp), rel(refp)))
    out['yuva119_0x15'] = {'items': ok, 'raw_bytes': raw_total, 'ref_bytes': ref_total, 'sha_matches_recorded': sha, 'bytes_match_recorded': byt, 'payload_bits_consistent': bits, 'elapsed_s': round(time.time() - t0, 1)}

    # ---- I420 320: 306 review-rate8 + 14 round9 video, flags 0x01 ----
    roots = ['bin/qoi-next-research/data/round6/raw', 'bin/qoi-next-research/data/round7/raw',
             'bin/qoi-next-research/data/round8/raw', 'bin/qoi-next-research/data/round8/ui_control/raw']
    index = {}
    for rr in roots:
        for dp, _dn, fn in os.walk(os.path.join(ROOT, rr)):
            for name in fn:
                if name.endswith('.raw'): index[name[:-4]] = os.path.join(dp, name)
    rows = read_csv('bin/qoi-next-research/review-rate8/i420.csv')
    vid = read_csv('research/qoi-next/round9-newdata/results/video_items.csv')
    recorded = {}
    for relp in ('research/qoi-next/c99ref12/results/i420_actual.csv', 'research/qoi-next/c99ref12/results/i420_newvideo.csv'):
        for r in read_csv(relp): recorded[r['id']] = r
    items = []
    for r in rows:
        iid = r['id']; w = int(r['width']); h = int(r['height'])
        stem = (iid[5:] if iid.startswith('auto_') else iid) + '_i420'
        cand = index.get(stem)
        if not cand: raise SystemExit('missing I420 raw ' + iid)
        items.append((iid, w, h, cand))
    for r in vid:
        iid = r['id']; w = int(r['width']); h = int(r['height'])
        cand = os.path.join(ROOT, 'bin/qoi-next-research/data/round9/video', iid + '_i420.raw')
        if not os.path.exists(cand): raise SystemExit('missing video raw ' + iid)
        items.append((iid, w, h, cand))
    if len(items) != 320: raise SystemExit('expected 320 I420 items, got %d' % len(items))
    refdir = os.path.join(BUILD, 'ref_i420'); os.makedirs(refdir, exist_ok=True)
    jobs = []; meta = []
    for iid, w, h, rawp in items:
        cw = (w + 1) // 2; ch = (h + 1) // 2
        if os.path.getsize(rawp) != w * h + 2 * cw * ch: raise SystemExit('i420 raw size ' + iid)
        refp = os.path.join(refdir, iid + '.qnc2'); jobs.append(('i420', w, h, rawp, refp)); meta.append((iid, w, h, rawp, refp))
    t0 = time.time(); run_jobs(jobs)
    ok = byt = bits = 0; raw_total = ref_total = 0; bad = []
    for iid, w, h, rawp, refp in meta:
        b = open(refp, 'rb').read(); raw_total += os.path.getsize(rawp); ref_total += len(b)
        if b[:5] != b'QNC2\x01': bad.append((iid, 'flags', b[:5]))
        rec = recorded.get(iid)
        if rec is None: bad.append((iid, 'no recorded row')); continue
        if len(b) == int(rec['qnc2_bytes']): byt += 1
        else: bad.append((iid, 'bytes', len(b), rec['qnc2_bytes']))
        hlen = 5 + uleb_len(w) + uleb_len(h)
        pbytes = len(b) - hlen - 4; pb = int(rec['payload_bits'])
        if 0 <= pbytes * 8 - pb < 8: bits += 1
        else: bad.append((iid, 'payload_bits', pbytes * 8, pb))
        ok += 1
    if bad: raise SystemExit('I420 320 verification failed: %r' % (bad[:5],))
    with open(os.path.join(BUILD, 'actual_i420.tsv'), 'w', newline='') as f:
        f.write('id\tflags\tw\th\traw\tref\n')
        for iid, w, h, rawp, refp in meta: f.write('%s\t01\t%d\t%d\t%s\t%s\n' % (iid, w, h, rel(rawp), rel(refp)))
    out['i420_320_0x01'] = {'items': ok, 'raw_bytes': raw_total, 'ref_bytes': ref_total, 'bytes_match_recorded': byt, 'payload_bits_consistent': bits, 'elapsed_s': round(time.time() - t0, 1)}

    with open(os.path.join(HERE, 'results', 'ref_generation_summary.json'), 'w') as f:
        json.dump(out, f, indent=2)
    print(json.dumps(out, indent=2))

def uleb_len(v):
    n = 1
    while v >= 128:
        v >>= 7; n += 1
    return n

if __name__ == '__main__':
    main()
