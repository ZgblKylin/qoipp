#!/usr/bin/env python3
import json, re, sys
from collections import defaultdict, Counter
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
BUILD = ROOT / 'bin/qoi-next-research/build-round12-newdata'
d = json.loads((BUILD/'inventory_candidates.json').read_text(encoding='utf-8'))
cands = d['candidates']
def group_key(r):
    p = r['path']; pool = r['pool']
    if pool == 'matlab_r2018b_sample_data':
        s = p[p.lower().index('r2018b\\')+7:] if 'r2018b\\' in p.lower() else p
        parts = s.split('\\')[:-1]
        return '\\'.join(parts[:4])
    if pool == 'wsl_arch_usr_share':
        s = p.replace('\\\\wsl.localhost\\archlinux\\usr\\share\\','')
        return '/'.join(s.split('\\')[:-1][:3])
    if pool == 'qt_bundle':
        s = p[4:] if p.lower().startswith('c:\\') else p
        return '/'.join(s.split('\\')[:-1][:4])
    if pool == 'microsoft_office_templates':
        parts = p.split('\\')[:-1]
        return '/'.join(parts[4:8])
    parts = p.replace('\\','/').split('/')[:-1]
    return '/'.join(parts[-3:])
groups = defaultdict(list)
for r in cands: groups[(r['pool'], group_key(r))].append(r)
summary = {f"{pool}::{k}": {'n': len(v), 'min_w': min(x['w'] for x in v), 'max_w': max(x['w'] for x in v), 'min_h': min(x['h'] for x in v), 'max_h': max(x['h'] for x in v), 'min_bytes': min(x['bytes'] for x in v), 'max_bytes': max(x['bytes'] for x in v)} for (pool,k),v in groups.items()}
(BUILD/'candidate_groups.json').write_text(json.dumps(summary, indent=1), encoding='utf-8')
for pool in sorted(set(r['pool'] for r in cands)):
    rows = sorted([(k,v) for (p,k),v in groups.items() if p == pool], key=lambda kv: -len(kv[1]))
    print('=====', pool, 'candidates', sum(len(v) for k,v in rows), 'groups', len(rows))
    for k,v in rows[:18]:
        ex = '; '.join(x['path'].replace('\\','/').split('/')[-1] for x in v[:4])
        print(f'{len(v):5d} {min(x["w"] for x in v)}x{min(x["h"] for x in v)}..{max(x["w"] for x in v)}x{max(x["h"] for x in v)} | {k} | {ex}')
    print('  --- small pools exact paths') if pool not in ('qt_bundle','matlab_r2018b_sample_data') else None
    if pool not in ('qt_bundle','matlab_r2018b_sample_data'):
        for r in cands:
            if r['pool'] == pool: print('   ', r['w'], 'x', r['h'], 'amin', r['alpha_min'], 'au', r['alpha_unique'], 'zero%', r['alpha_zero_pct'], r['path'])