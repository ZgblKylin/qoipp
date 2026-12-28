#!/usr/bin/env python3
"""Character/natural basename scan over header-passed alpha candidates (local paths only in ignored output)."""
import json, re, sys
from collections import Counter
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
BUILD = ROOT / 'bin' / 'qoi-next-research' / 'build-round13-newdata'
recs = [json.loads(l) for l in (BUILD/'alpha_capable_paths.jsonl').read_text(encoding='utf-8').splitlines() if l.strip()]
CHAR = re.compile(r'(^|[ _\-./])(bear|bears|tiger|tigress|bird|birds|fox|rabbit|bunny|panda|lion|cat|kitten|dog|puppy|animal|mascot|character|char|guy|girl|boy|person|people|man|woman|kid|child|baby|face|portrait|avatar|artist|hero|heroine|knight|robot|mech|elf|dwarf|warrior|princess|king|queen|wizard|witch|dragon|monster|creature|sprite|flappy|angel|devil|pirate|ninja|samurai|soldier|pirate|clown|doll|teddy|robot)([ _\-./0-9@]|$)', re.I)
ART = re.compile(r'(illustrat|artwork|painting|drawing|sketch|cartoon|anime|comic|portrait|poster|cover|mascot|chibi|立绘|原画)', re.I)
hits = []
for r in recs:
    p = r['path']; base = p.replace('\\','/').split('/')[-1]
    m = CHAR.search(base) or ART.search(base)
    if m:
        hits.append((r['pool'], r['w'], r['h'], r['bytes'], p, m.group(0).strip()))
print('CHAR/ART basename hits', len(hits))
for h in sorted(hits, key=lambda x: (-x[1]*x[2], x[0])):
    print(f"{h[0]} {h[1]}x{h[2]} {h[3]}B {h[4]}")
(BUILD/'character_basename_hits.json').write_text(json.dumps({'hits':[{'pool':a,'w':b,'h':c,'bytes':d,'path':e,'match':f} for a,b,c,d,e,f in hits]}, indent=1, ensure_ascii=False), encoding='utf-8')
