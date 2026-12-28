#!/usr/bin/env python3
import json, re, os
from collections import Counter, defaultdict
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
BUILD = ROOT / 'bin' / 'qoi-next-research' / 'build-round13-newdata'
recs = [json.loads(l) for l in (BUILD/'alpha_capable_paths.jsonl').read_text(encoding='utf-8').splitlines() if l.strip()]
kw = re.compile(r'(bear|tiger|tux|penguin|mascot|robot|character|chibi|anime|anime|girl|boy|person|people|portrait|avatar|hero|illustration|artwork|painting|drawing|cartoon|comic|duke|panda|fox|rabbit|kitten|puppy|doll|teddy|flappy|bird|angel|devil|ninja|samurai|knight|wizard|dragon|monster|creature|sprite|sheet)', re.I)
by = defaultdict(list)
for r in recs:
    base = r['path'].replace('\\','/').split('/')[-1]
    if kw.search(base):
        by[base].append(r)
items = []
for base, rs in by.items():
    rs2 = sorted(rs, key=lambda x: x['path'])
    r = rs2[0]
    items.append((base, len(rs), r['w'], r['h'], r['bytes'], r['pool'], r['path']))
print('distinct basenames', len(items))
for it in sorted(items, key=lambda x: (-x[2]*x[3], x[0])):
    print(f"{it[0]:45s} n={it[1]:2d} {it[2]}x{it[3]} {it[4]}B {it[6]}")
print('--- skia resources paths')
seen = 0
for r in recs:
    p = r['path']
    if 'skia' in p.lower() and 'resources' in p.lower():
        print(r['w'], r['h'], r['bytes'], p)
        seen += 1
print('skia count', seen)
