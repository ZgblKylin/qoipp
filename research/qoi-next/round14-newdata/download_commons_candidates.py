#!/usr/bin/env python3
"""Bounded, resumable download of pre-screened Commons candidates (round14-newdata).

Candidate titles/classes come from the ignored candidate_titles.json manifest so source page
titles are not written to tracked files. Network I/O only; pixel validation is separate.
"""
from pathlib import Path
import hashlib, json, time, sys, urllib.request, urllib.error, re
sys.stdout.reconfigure(encoding='utf-8', errors='replace')

ROOT = Path(__file__).resolve().parents[3]
B = ROOT / 'bin/qoi-next-research/build-alpha14/newdata'
OUT_IGN = ROOT / 'bin/qoi-next-research/build-alpha14/newdata14'
CACHE = json.loads((B / 'commons_meta.json').read_text(encoding='utf-8'))
DL = B / 'commons'
DL.mkdir(parents=True, exist_ok=True)
UA = {'User-Agent': 'qoi-next-alpha14-research/1.0 (one-off research; low volume)'}
DEADLINE = time.time() + 260.0
CAND = json.loads((OUT_IGN / 'candidate_titles.json').read_text(encoding='utf-8'))
TITLES = [(v['cls'], t) for t, v in CAND.items()]
OUT = B / 'commons_downloads.json'


def sha1(b): return hashlib.sha1(b).hexdigest()
def plain(s): return re.sub('<[^>]+>', ' ', s or '').strip()


def main():
    existing = {}
    for f in DL.glob('*.png'):
        existing[sha1(f.read_bytes())] = f
    print('existing', [(s[:8], f.name) for s, f in existing.items()], flush=True)
    result = json.loads(OUT.read_text(encoding='utf-8')) if OUT.exists() else {}
    for cls, title in TITLES:
        if title in result and result[title].get('ok'):
            continue
        ii = CACHE['info'].get(title)
        if not ii:
            result[title] = {'ok': False, 'error': 'no_metadata', 'cls': cls}
            continue
        meta = ii.get('extmetadata', {})
        rec = dict(cls=cls, title=title, w=ii.get('width'), h=ii.get('height'), bytes=ii.get('size'), mime=ii.get('mime'),
                   license=plain(meta.get('LicenseShortName', {}).get('value')),
                   artist=plain(meta.get('Artist', {}).get('value'))[:160],
                   page=ii.get('descriptionurl'), url=ii.get('url'))
        want = ii.get('sha1')
        if want in existing:
            path = existing[want]
            data = path.read_bytes()
            rec.update(ok=True, local=str(path), source_sha256=hashlib.sha256(data).hexdigest(), actual_bytes=len(data), reused=True)
            result[title] = rec
            OUT.write_text(json.dumps(result, ensure_ascii=False, indent=1), encoding='utf-8')
            print('REUSE', title, rec['source_sha256'][:16], flush=True)
            continue
        if time.time() > DEADLINE:
            result[title] = dict(rec, ok=False, error='deadline_not_attempted')
            OUT.write_text(json.dumps(result, ensure_ascii=False, indent=1), encoding='utf-8')
            print('SKIP_DEADLINE', title, flush=True)
            continue
        data = None; err = None
        for attempt in range(4):
            if time.time() > DEADLINE:
                err = 'deadline_mid_retry'; break
            try:
                req = urllib.request.Request(ii['url'], headers=UA)
                with urllib.request.urlopen(req, timeout=45) as r:
                    data = r.read(25000001)
                if len(data) > 25000000:
                    err = 'too_large'; data = None; break
                break
            except urllib.error.HTTPError as e:
                err = 'HTTP %s' % e.code
                if e.code == 429:
                    ra = e.headers.get('Retry-After') if e.headers else None
                    wait = float(ra) if ra and ra.replace('.', '', 1).isdigit() else 12.0 + 8.0 * attempt
                    print('429_WAIT', title, wait, flush=True)
                    time.sleep(min(wait, 60.0))
                else:
                    time.sleep(4 + 3 * attempt)
            except Exception as e:
                err = repr(e)
                time.sleep(2 + 2 * attempt)
        if data is None:
            result[title] = dict(rec, ok=False, error=err)
            OUT.write_text(json.dumps(result, ensure_ascii=False, indent=1), encoding='utf-8')
            print('FAIL', title, err, flush=True)
            continue
        if sha1(data) != want:
            result[title] = dict(rec, ok=False, error='sha1_mismatch')
            OUT.write_text(json.dumps(result, ensure_ascii=False, indent=1), encoding='utf-8')
            print('SHA1_MISMATCH', title, flush=True)
            continue
        sha = hashlib.sha256(data).hexdigest()
        path = DL / (sha[:16] + '.png')
        path.write_bytes(data); existing[want] = path
        rec.update(ok=True, local=str(path), source_sha256=sha, actual_bytes=len(data))
        result[title] = rec
        OUT.write_text(json.dumps(result, ensure_ascii=False, indent=1), encoding='utf-8')
        print('OK', title, len(data), sha[:16], flush=True)
        time.sleep(0.5)
    print('done', sum(1 for v in result.values() if v.get('ok')), 'of', len(TITLES))


if __name__ == '__main__':
    main()
