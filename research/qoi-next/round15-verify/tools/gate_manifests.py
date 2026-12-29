import csv, hashlib, json
from pathlib import Path
ROOT = Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
G = ROOT/'research/qoi-next/gate15'
pre = json.loads((G/'PREREGISTRATION.json').read_text())
def rd(p): return list(csv.DictReader(open(p, encoding='utf-8', newline=''), delimiter='\t'))
problems = []
for lay, d in pre['layouts'].items():
    rows = rd(G/'manifests'/f'overall_{lay}.tsv')
    full = rd(ROOT/d['full_manifest'])
    if [r['id'] for r in rows] != [r['id'] for r in full]:
        if set(r['id'] for r in rows) != set(r['id'] for r in full): problems.append(('overall ids', lay))
        else: print('note order differs overall', lay)
    if len(rows) != len(full): problems.append(('overall len', lay))
    for r in rows:
        if int(r['raw_bytes']) != int(full[[x['id'] for x in full].index(r['id'])]['raw_bytes']): problems.append(('overall bytes', lay, r['id']))
        if r['raw_sha256'] != full[[x['id'] for x in full].index(r['id'])]['raw_sha256']: problems.append(('overall sha', lay, r['id']))
    for c, cd in d['categories'].items():
        cr = rd(G/'manifests'/f'cat_{lay}_{c}.tsv')
        if [r['id'] for r in cr] != cd['items']:
            if set(r['id'] for r in cr) != set(cd['items']): problems.append(('cat ids', lay, c))
            else: print('note order differs cat', lay, c)
        if sum(int(r['raw_bytes']) for r in cr) != cd['raw_bytes']: problems.append(('cat bytes', lay, c))
        for r in cr:
            if not (r['raw_sha256'] and len(r['raw_sha256']) == 64): problems.append(('sha fmt', lay, c, r['id']))
    # no duplicate id across this layout's category manifests
    allids = [r['id'] for c in d['categories'] for r in rd(G/'manifests'/f'cat_{lay}_{c}.tsv')]
    if len(allids) != len(set(allids)): problems.append(('cat dup', lay))
for name, h in pre['holdouts'].items():
    rows = rd(G/'manifests'/f'hold_{name}.tsv')
    if [r['id'] for r in rows] != h['items']: problems.append(('hold ids', name, [r['id'] for r in rows], h['items']))
    if sum(int(r['raw_bytes']) for r in rows) != h['raw_bytes']: problems.append(('hold bytes', name))
    for r in rows:
        want = h['recorded_raw_sha256'].get(r['id'])
        if want and r['raw_sha256'] != want: problems.append(('hold sha', name, r['id']))
suites = json.loads((G/'manifests'/'suites.json').read_text())
print('suites.json type', type(suites).__name__, 'len', len(suites) if hasattr(suites, '__len__') else '-')
print(json.dumps(suites, ensure_ascii=False)[:2000])
print('PROBLEMS', len(problems))
for p in problems[:30]: print(p)
