#!/usr/bin/env python3
"""Build read-only exclusion manifest for round13-newdata (old 148 + round12 same-family)."""
from __future__ import annotations
import csv, json, os, re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
BIN = ROOT / 'bin' / 'qoi-next-research'
OUT = BIN / 'build-round13-newdata' / 'exclusions.json'
HEX64 = re.compile(r'^[0-9a-f]{64}$')

def norm_path(p: str) -> str:
    return os.path.normcase(os.path.normpath(p))

def norm_parent(p: str) -> str:
    return os.path.normcase(os.path.dirname(os.path.normpath(p)))

class Ex:
    def __init__(self):
        self.source_paths = {}
        self.source_shas = {}
        self.source_parents = {}
        self.raw_shas = {}
        self.all_json_shas = {}
    def add_source_path(self, p, origin):
        if isinstance(p, str) and p and ('\\' in p or ':' in p or p.startswith('/')):
            k = norm_path(p); self.source_paths.setdefault(k, []).append(origin)
            self.source_parents.setdefault(norm_parent(k), []).append(origin)
    def add_source_sha(self, h, origin):
        if isinstance(h, str) and HEX64.match(h.lower()): self.source_shas.setdefault(h.lower(), []).append(origin)
    def add_raw_sha(self, h, origin):
        if isinstance(h, str) and HEX64.match(h.lower()): self.raw_shas.setdefault(h.lower(), []).append(origin)
    def walk_hashes(self, obj, origin):
        if isinstance(obj, dict):
            for k, v in obj.items():
                if isinstance(v, str) and HEX64.match(v.lower()):
                    self.all_json_shas.setdefault(v.lower(), []).append(origin + ':' + str(k))
                else: self.walk_hashes(v, origin)
        elif isinstance(obj, list):
            for x in obj: self.walk_hashes(x, origin)

def load_manifest(ex, rel):
    p = BIN / rel
    if not p.exists():
        print('MISSING', rel); return 0
    j = json.loads(p.read_text(encoding='utf-8'))
    items = j.get('items', []) if isinstance(j, dict) else j
    for it in items:
        oid = str(it.get('id') or it.get('name') or '?')
        origin = f'{rel}#{oid}'
        for key in ('source', 'source_video'):
            s = it.get(key)
            if isinstance(s, dict):
                ex.add_source_path(s.get('path'), origin)
                ex.add_source_sha(s.get('sha256'), origin)
            elif isinstance(s, str):
                ex.add_source_path(s, origin)
        ex.add_source_sha(it.get('source_sha256'), origin)
        if isinstance(it.get('layouts'), dict):
            for lname, lv in it['layouts'].items():
                if isinstance(lv, dict): ex.add_raw_sha(lv.get('sha256'), origin + ':' + lname)
        if isinstance(it.get('files'), dict):
            for fname, fv in it['files'].items():
                if isinstance(fv, dict): ex.add_raw_sha(fv.get('sha256'), origin + ':' + fname)
    ex.walk_hashes(items, rel)
    return len(items)

def main():
    ex = Ex(); counts = {}
    for rel in ['data/round6/manifest.json','data/round7/manifest.json','data/round8/manifest.json','data/round9/alpha_manifest.json','data/round9/video_manifest.json','build-alpha9/round3_alpha_rebuild/manifest.json']:
        counts[rel] = load_manifest(ex, rel)
    cp = ROOT / 'research/qoi-next/corpus/results/inventory.csv'
    with cp.open(encoding='utf-8', newline='') as f: rows = list(csv.DictReader(f))
    counts['corpus_inventory'] = len(rows)
    for r in rows:
        origin = 'corpus#' + r.get('name','?')
        ex.add_source_path(r.get('source'), origin)
        ex.add_source_sha(r.get('source_sha256'), origin)
    p10 = ROOT / 'research/qoi-next/round10-newdata/results/newdata_items.csv'
    with p10.open(encoding='utf-8', newline='') as f: rows10 = list(csv.DictReader(f))
    counts['round10_newdata_items'] = len(rows10)
    for r in rows10:
        origin = 'round10#' + r['id']
        ex.add_source_sha(r.get('source_sha256'), origin)
        for k, v in r.items():
            if k.endswith('sha256') and k != 'source_sha256': ex.add_raw_sha(v, origin + ':' + k)
    sf = BIN / 'build-round11-newdata/selection_frozen.json'
    j11 = json.loads(sf.read_text(encoding='utf-8'))
    items11 = j11['items'] if isinstance(j11, dict) else j11
    counts['round11_selection_frozen'] = len(items11)
    for it in items11:
        origin = 'round11#' + it['id']
        ex.add_source_path(it.get('path'), origin)
        ex.add_source_sha(it.get('source_sha256'), origin)
    p11 = ROOT / 'research/qoi-next/round11-newdata/results/r11_items.csv'
    with p11.open(encoding='utf-8', newline='') as f: rows11 = list(csv.DictReader(f))
    counts['round11_items_csv'] = len(rows11)
    for r in rows11:
        origin = 'round11raw#' + r['id']
        for k, v in r.items():
            if k.endswith('sha256') and k != 'source_sha256': ex.add_raw_sha(v, origin + ':' + k)
    ap = ROOT / 'research/qoi-next/alpha9/items_alpha9.tsv'
    with ap.open(encoding='utf-8', newline='') as f: rows_a9 = list(csv.DictReader(f, delimiter='\t'))
    from collections import Counter
    counts['alpha9_groups'] = dict(Counter(r.get('set','') for r in rows_a9))
    # round12 selected 4 (ignored selection_frozen restored) + tracked CSV fallback
    j12 = json.loads((BIN / 'build-round12-newdata/selection_frozen.json').read_text(encoding='utf-8'))
    items12 = j12['items']
    counts['round12_selection_frozen'] = len(items12)
    for it in items12:
        origin = 'round12#' + it['id']
        ex.add_source_path(it.get('path'), origin)
        ex.add_source_sha(it.get('source_sha256'), origin)
        for k, v in it.items():
            if k.endswith('sha256') and k != 'source_sha256': ex.add_raw_sha(v, origin + ':' + k)
    p12 = ROOT / 'research/qoi-next/round12-newdata/results/r12_items.csv'
    with p12.open(encoding='utf-8', newline='') as f: rows12 = list(csv.DictReader(f))
    counts['round12_items_csv'] = len(rows12)
    for r in rows12:
        origin = 'round12raw#' + r['id']
        ex.add_source_sha(r.get('source_sha256'), origin)
        for k, v in r.items():
            if k.endswith('sha256') and k != 'source_sha256': ex.add_raw_sha(v, origin + ':' + k)
    sfam = ROOT / 'research/qoi-next/round12-newdata/results/r12_same_family_excluded.csv'
    with sfam.open(encoding='utf-8', newline='') as f: rows_sf = list(csv.DictReader(f))
    counts['round12_same_family_excluded'] = len(rows_sf)
    for r in rows_sf:
        ex.add_source_sha(r.get('source_sha256'), 'round12same#' + r.get('family','?'))
    # explicit family path regexes (round12 families + Einstein/Hemingway + Qt leaf/skia/planets dirs)
    family_regex = [
      r'[\\/]examples[\\/]quick[\\/]particles[\\/](?:images|affectors[\\/]images)[\\/]',
      r'[\\/]skia[\\/]resources[\\/]images[\\/]',
      r'[\\/]planets-qml[\\/]images[\\/](?:solarsystemscope|nasa)[\\/]',
      r'[\\/]chattutorial[\\/]',
      r'[\\/]einstein\.png$',
    ]
    inv_specs = BIN / 'build-round11-newdata/inventory_specs.json'
    prev_roots = []
    if inv_specs.exists():
        specs = json.loads(inv_specs.read_text(encoding='utf-8'))
        for row in specs:
            if row: prev_roots.append(row[0])
    out = {
      'schema': 'qoi-next-round13-exclusions-v1',
      'counts': counts,
      'source_paths_n': len(ex.source_paths),
      'source_parents_n': len(ex.source_parents),
      'source_shas_n': len(ex.source_shas),
      'json_all_shas_n': len(ex.all_json_shas),
      'raw_shas_n': len(ex.raw_shas),
      'union_forbidden_shas_n': len(set(ex.raw_shas) | set(ex.source_shas) | set(ex.all_json_shas)),
      'source_paths': sorted(ex.source_paths),
      'source_parents': sorted(ex.source_parents),
      'source_shas': sorted(ex.source_shas),
      'raw_shas': sorted(ex.raw_shas),
      'union_forbidden_shas': sorted(set(ex.raw_shas) | set(ex.source_shas) | set(ex.all_json_shas)),
      'family_path_regexes': family_regex,
      'round11_inventory_pool_roots': prev_roots,
    }
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(json.dumps(out, indent=1), encoding='utf-8')
    print(json.dumps({k:v for k,v in out.items() if isinstance(v,(int,str,dict))}, indent=2))

if __name__ == '__main__': main()
