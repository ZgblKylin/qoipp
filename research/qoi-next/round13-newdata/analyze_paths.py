#!/usr/bin/env python3
"""Path-level review helper for round13 header-passed alpha-capable candidates (read-only; local paths stay ignored)."""
from __future__ import annotations
import json, re, sys
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
BUILD = ROOT / 'bin' / 'qoi-next-research' / 'build-round13-newdata'
recs = [json.loads(l) for l in (BUILD/'alpha_capable_paths.jsonl').read_text(encoding='utf-8').splitlines() if l.strip()]

def pnorm(p): return p.replace('\\', '/')
def rel(p, pool):
    p = pnorm(p)
    if pool == 'qt_5_6_rescan':
        m = re.search(r'C:/Qt/(.*)', p, re.I)
        return m.group(1) if m else p
    if pool == 'matlab_rescan':
        m = re.search(r'R2018b/(.*)', p, re.I)
        return m.group(1) if m else p
    if pool in ('windows_apps_new','office_rescan','msys2_rescan','openttd_rescan'):
        return p.split(':/',1)[-1]
    if pool in ('wsl_usr_share_rescan','wsl_software_new'):
        m = re.search(r'archlinux/(.*)', p, re.I)
        return m.group(1) if m else p
    if pool == 'windows_web_rescan':
        return p.split(':/',1)[-1]
    if pool == 'appdata_program_resources':
        m = re.search(r'AppData/(?:Roaming|Local)/(.*)', p, re.I)
        s = m.group(1) if m else p
        return '/'.join(s.split('/')[:3])
    if pool == 'public_repos_tracked':
        m = re.search(r'E:/Git/(.*)', p, re.I)
        return m.group(1) if m else p
    return p

def key(pool, p):
    r = rel(p, pool)
    parts = r.split('/')
    if pool == 'qt_5_6_rescan':
        # keep src/example/docs split and first 4 segments
        return '/'.join(parts[:4])
    if pool == 'matlab_rescan':
        return '/'.join(parts[:3])
    if pool == 'windows_apps_new':
        # app bundle is first 1-3 segments; keep deeper directory
        if parts[0].lower() == 'program files (x86)': base = parts[1]
        elif parts[0].lower() == 'program files': base = '/'.join(parts[1:2])
        else: base = parts[0]
        return base + ' :: ' + '/'.join(parts[-3:-1])
    if pool == 'wsl_software_new':
        return '/'.join(parts[:4])
    if pool == 'appdata_program_resources':
        return '/'.join(parts[:4])
    return '/'.join(parts[:-1][:6])

groups = defaultdict(Counter)
for r in recs:
    g = key(r['pool'], r['path'])
    groups[r['pool']][g] += 1
out = {}
for pool, c in groups.items():
    print('=== POOL', pool, 'n=', sum(c.values()), 'groups=', len(c))
    for g, n in c.most_common(35):
        print(f'{n:6d}  {g}')
    out[pool] = dict(c)

KW = re.compile(r'(leaf|leaves|rose|flower|floral|duck|tree|forest|plant|butterfly|bird|cat|dog|animal|horse|fish|person|people|portrait|human|woman|man\b|girl|boy|child|baby|face|avatar|character|mascot|tux|artist|artwork|painting|photo|picture|texture|material|wood|fabric|cloth|paper|stone|rock|grass|land|ground|soil|mountain|river|water|sky|cloud|snow|beach|nature|autumn|fruit|apple|orange|lemon|pepper|onion|meat|food|flower|garden|scenic|landscape|wallpaper|background|earth|planet|saturn|uranus|mars|jupiter|moon|nasa|space|tiger|lion|panda|bear|fox|rabbit|flower|statue|sculpture|painting|drawing|sketch|anime|illustration|cartoon|comic|elf|knight|hero|villain|warrior|soldier|robot|mech)', re.I)
hits = []
for r in recs:
    p = pnorm(r['path'])
    m = KW.search(p)
    if m and not any(x in p.lower() for x in ('/icons/', '/icon/', 'share/icons', 'mpl-data/images', 'rdoc')):
        hits.append((r['pool'], r['w'], r['h'], r['bytes'], p, m.group(1)))
print('=== KEYWORD HITS', len(hits))
for h in sorted(hits, key=lambda x: (-x[1]*x[2], x[0]))[:250]:
    print(f"{h[0]} {h[1]}x{h[2]} {h[3]}B [{h[5]}] {h[4]}")
(BUILD/'path_groups.json').write_text(json.dumps({'schema':'qoi-next-round13-path-groups-v1','groups':out,'keyword_hits':[{'pool':a,'w':b,'h':c,'bytes':d,'path':e,'kw':f} for a,b,c,d,e,f in hits]}, indent=1, ensure_ascii=False), encoding='utf-8')
print('written path_groups.json')
