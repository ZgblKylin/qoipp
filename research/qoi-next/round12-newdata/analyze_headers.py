#!/usr/bin/env python3
import json, re, sys
from collections import defaultdict
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
BUILD = ROOT / 'bin' / 'qoi-next-research' / 'build-round12-newdata'
recs = [json.loads(l) for l in (BUILD/'alpha_capable_paths.jsonl').read_text(encoding='utf-8').splitlines() if l.strip()]
def key(r):
    p = r['path']; pool = r['pool']
    if pool == 'matlab_r2018b_sample_data':
        s = p[p.lower().index('r2018b\\')+7:] if 'r2018b\\' in p.lower() else p
        parts = s.split('\\')[:-1]
        return '\\'.join(parts[:4])
    if pool == 'wsl_arch_usr_share':
        s = p.replace('\\\\wsl.localhost\\archlinux\\usr\\share\\','')
        parts = s.split('\\')[:-1]
        return '/'.join(parts[:2])
    if pool == 'qt_bundle':
        s = p[4:] if p.lower().startswith('c:\\') else p
        parts = s.split('\\')[:-1]
        return '/'.join(parts[:3])
    if pool == 'microsoft_office_templates':
        parts = p.split('\\')[:-1]
        return '/'.join(parts[4:7])
    parts = p.replace('\\','/').split('/')[:-1]
    return '/'.join(parts[-3:])
groups = defaultdict(lambda: {'n':0,'ws':[],'hs':[]})
for r in recs:
    g = groups[key(r)]; g['n'] += 1; g['ws'].append(r['w']); g['hs'].append(r['h'])
def emit(filter_regex, limit=80):
    rx = re.compile(filter_regex, re.I)
    rows = [(k,v) for k,v in groups.items() if rx.search(k)]
    rows.sort(key=lambda kv: -kv[1]['n'])
    print('--- matching', filter_regex, 'groups=', len(rows))
    for k,v in rows[:limit]:
        print(f"{v['n']:6d}  {min(v['ws'])}x{min(v['hs'])}..{max(v['ws'])}x{max(v['hs'])}  {k}")
emit(r'(?<!icons)(imdata|visiondata|drivingdata|sampledata|samples|sample|photos|pictures|textures|patterns|brushes|gallery|wallpapers|backgrounds|media|assets|examples|demos|data\\|imaux)', 160)
print('=== TOP 50 overall')
for k,v in sorted(groups.items(), key=lambda kv: -kv[1]['n'])[:50]: print(f"{v['n']:6d}  {k}")
out = {k: {'n': v['n'], 'min_w': min(v['ws']), 'max_w': max(v['ws']), 'min_h': min(v['hs']), 'max_h': max(v['hs'])} for k,v in groups.items()}
(BUILD/'alpha_header_groups.json').write_text(json.dumps(out, indent=1), encoding='utf-8')
print('groups total', len(groups))