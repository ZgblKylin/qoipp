#!/usr/bin/env python3
"""Bounded Commons metadata collector for round14-newdata.

Read-only metadata/category search per PREREGISTRATION.md. Saves ignored cache only;
downloads no pixels. Polite spacing, bounded queries, retries on 429/5xx.
"""
from pathlib import Path
import json, time, sys, re, urllib.request, urllib.parse, urllib.error

ROOT = Path(__file__).resolve().parents[3]
B = ROOT / 'bin/qoi-next-research/build-alpha14/newdata'
B.mkdir(parents=True, exist_ok=True)
CACHE = B / 'commons_meta.json'
UA = {'User-Agent': 'qoi-next-alpha14-research/1.0 (one-off research; low volume; local benchmark dataset curation)'}
API = 'https://commons.wikimedia.org/w/api.php'
LAST = [0.0]

ROOTS = [
    ('natural_cutout', 'Category:Fruits on transparent background'),
    ('natural_cutout', 'Category:Food on transparent background'),
    ('natural_cutout', 'Category:Animals on transparent background'),
    ('natural_cutout', 'Category:Objects on transparent background'),
    ('natural_cutout', 'Category:Objects with transparent background'),
    ('natural_cutout', 'Category:Food and beverages with transparent background'),
    ('natural_cutout', 'Category:Plants with transparent background'),
    ('natural_cutout', 'Category:Flowers with transparent background'),
    ('natural_cutout', 'Category:People on transparent background'),
    ('natural_cutout', 'Category:People with transparent background'),
    ('original_character_artwork', 'Category:Fictional characters on transparent background'),
    ('original_character_artwork', 'Category:Characters on transparent background'),
    ('original_character_artwork', 'Category:Cartoon characters on transparent background'),
    ('texture_material', 'Category:Textures on transparent background'),
    ('texture_material', 'Category:Textures with transparent background'),
    ('texture_material', 'Category:Feathers on transparent background'),
    ('texture_material', 'Category:Fabric on transparent background'),
    ('texture_material', 'Category:Leaves on transparent background'),
]
SEARCHES = [
    ('natural_cutout', 'objects on transparent background'),
    ('natural_cutout', 'people on transparent background'),
    ('natural_cutout', 'plants on transparent background'),
    ('natural_cutout', 'flowers on transparent background'),
    ('original_character_artwork', 'characters on transparent background'),
    ('texture_material', 'texture on transparent background'),
    ('texture_material', 'feather transparent background'),
    ('texture_material', 'fabric transparent background'),
]


def get(url, params):
    params = dict(params, format='json')
    url = API + '?' + urllib.parse.urlencode(params)
    for attempt in range(5):
        wait = 1.1 - (time.time() - LAST[0])
        if wait > 0:
            time.sleep(wait)
        req = urllib.request.Request(url, headers=UA)
        try:
            with urllib.request.urlopen(req, timeout=30) as r:
                data = r.read()
            LAST[0] = time.time()
            return json.loads(data)
        except urllib.error.HTTPError as e:
            LAST[0] = time.time()
            if e.code in (429, 500, 502, 503, 504):
                time.sleep(5.0 * (attempt + 1))
                continue
            raise
        except Exception:
            LAST[0] = time.time()
            if attempt == 4:
                raise
            time.sleep(2.0 * (attempt + 1))


def main():
    cache = json.loads(CACHE.read_text(encoding='utf-8')) if CACHE.exists() else {'cats': {}, 'searches': {}, 'info': {}}
    for cls, cat in ROOTS:
        if cat in cache['cats']:
            continue
        files = []
        cont = {}
        for page in range(4):
            try:
                d = get(API, dict(action='query', list='categorymembers', cmtitle=cat, cmtype='file', cmlimit='500', **cont))
            except Exception as e:
                print('CATERR', cat, repr(e), flush=True)
                break
            files += [m['title'] for m in d.get('query', {}).get('categorymembers', [])]
            if 'continue' not in d or len(files) >= 400:
                break
            cont = d['continue']
        cache['cats'][cat] = {'cls': cls, 'files': files}
        CACHE.write_text(json.dumps(cache, ensure_ascii=False, indent=1), encoding='utf-8')
        print('CAT', cat, len(files), flush=True)
    for cls, q in SEARCHES:
        if q in cache['searches']:
            continue
        try:
            d = get(API, dict(action='query', list='search', srsearch=q + ' filetype:bitmap', srnamespace='6', srlimit='50'))
            hits = [r['title'] for r in d.get('query', {}).get('search', [])]
        except Exception as e:
            print('SEARCHERR', q, repr(e), flush=True)
            hits = []
        cache['searches'][q] = {'cls': cls, 'files': hits}
        CACHE.write_text(json.dumps(cache, ensure_ascii=False, indent=1), encoding='utf-8')
        print('SEARCH', q, len(hits), flush=True)
    titles = set()
    for v in cache['cats'].values():
        titles.update(v['files'])
    for v in cache['searches'].values():
        titles.update(v['files'])
    pending = sorted(t for t in titles if t not in cache['info'])
    print('titles', len(titles), 'pending_info', len(pending), flush=True)
    for i in range(0, len(pending), 40):
        chunk = pending[i:i + 40]
        try:
            d = get(API, dict(action='query', titles='|'.join(chunk), prop='imageinfo',
                              iiprop='url|size|mime|sha1|extmetadata'))
        except Exception as e:
            print('INFOERR', i, repr(e), flush=True)
            continue
        norm = {n['to']: n['from'] for n in d.get('query', {}).get('normalized', [])}
        for p in d.get('query', {}).get('pages', {}).values():
            ii = (p.get('imageinfo') or [None])[0]
            title = p.get('title')
            if ii:
                cache['info'][title] = ii
            else:
                cache['info'][title] = None
        CACHE.write_text(json.dumps(cache, ensure_ascii=False, indent=1), encoding='utf-8')
        print('INFO', i, len(cache['info']), flush=True)
    # summarize
    def plain(s):
        return re.sub('<[^>]+>', ' ', s or '').strip()
    rows = []
    for title in sorted(titles):
        ii = cache['info'].get(title)
        hints = set()
        for cat, v in cache['cats'].items():
            if title in v['files']:
                hints.add(v['cls'])
        for q, v in cache['searches'].items():
            if title in v['files']:
                hints.add(v['cls'])
        if not ii:
            rows.append(dict(title=title, hints=';'.join(sorted(hints)), missing_info=True))
            continue
        meta = ii.get('extmetadata', {})
        rows.append(dict(title=title, hints=';'.join(sorted(hints)), w=ii.get('width'), h=ii.get('height'),
                         bytes=ii.get('size'), mime=ii.get('mime'), url=ii.get('url'), page=ii.get('descriptionurl'),
                         sha1=ii.get('sha1'), license=plain(meta.get('LicenseShortName', {}).get('value')),
                         license_raw=plain(meta.get('License', {}).get('value')),
                         artist=plain(meta.get('Artist', {}).get('value'))[:160],
                         credit=plain(meta.get('Credit', {}).get('value'))[:160],
                         desc=plain(meta.get('ImageDescription', {}).get('value'))[:300],
                         cats=plain(meta.get('Categories', {}).get('value'))[:400]))
    (B / 'commons_meta_rows.json').write_text(json.dumps(rows, ensure_ascii=False, indent=1), encoding='utf-8')
    print('rows', len(rows), 'with_info', sum(1 for r in rows if not r.get('missing_info')))


if __name__ == '__main__':
    main()
