#!/usr/bin/env python3
"""Retry Commons searches that hit cirrussearch-too-busy-error; cache separately."""
from pathlib import Path
import json, time, urllib.request, urllib.parse, urllib.error
ROOT = Path(__file__).resolve().parents[3]
B = ROOT / 'bin/qoi-next-research/build-alpha14/newdata'
OUT = B / 'commons_searches_retry.json'
UA = {'User-Agent': 'qoi-next-alpha14-research/1.0 (one-off research; low volume)'}
QUERIES = [
    ('natural_cutout', 'objects on transparent background'),
    ('natural_cutout', 'people on transparent background'),
    ('natural_cutout', 'plants on transparent background'),
    ('natural_cutout', 'flowers on transparent background'),
    ('original_character_artwork', 'characters on transparent background'),
    ('texture_material', 'texture transparent background'),
    ('texture_material', 'feather transparent background'),
    ('texture_material', 'fabric transparent background'),
]
def api(params):
    params = dict(params, format='json')
    url = 'https://commons.wikimedia.org/w/api.php?' + urllib.parse.urlencode(params)
    for attempt in range(6):
        req = urllib.request.Request(url, headers=UA)
        try:
            with urllib.request.urlopen(req, timeout=30) as r:
                d = json.load(r)
        except Exception as e:
            print('HTTPERR', repr(e), flush=True); time.sleep(4 + 2 * attempt); continue
        if 'error' in d:
            print('APIERR', d['error'].get('code'), flush=True)
            time.sleep(5 + 3 * attempt); continue
        return d
    return None
if __name__ == '__main__':
    out = {}
    for cls, q in QUERIES:
        d = api(dict(action='query', list='search', srsearch=q, srnamespace='6', srlimit='20'))
        if d is None:
            out[q] = {'cls': cls, 'error': 'search_unavailable_after_retries', 'hits': []}
        else:
            hits = [x['title'] for x in d.get('query', {}).get('search', [])]
            total = d.get('query', {}).get('searchinfo', {}).get('totalhits')
            out[q] = {'cls': cls, 'totalhits': total, 'hits': hits}
        print(q, out[q].get('totalhits'), len(out[q]['hits']), out[q].get('error', ''), flush=True)
        OUT.write_text(json.dumps(out, ensure_ascii=False, indent=1), encoding='utf-8')
        time.sleep(1.5)
