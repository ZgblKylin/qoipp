import csv, hashlib, json, os
ROOT = r'E:/Git/qoipp/.agents/worktrees/feat-qoi-next'
RES = ROOT + '/research/qoi-next/perf14/results'
B = ROOT + '/bin/qoi-next-research/build-perf14/verify'
def rows(p): return list(csv.DictReader(open(p, encoding='utf-8')))
vi = rows(RES + '/verify_items.csv')
by = {(r['set'], r['item'], r['label']): r for r in vi}
sets = sorted({r['set'] for r in vi})
checked = 0; bad = []
for g in sets:
    ids = sorted({r['item'] for r in vi if r['set'] == g})
    iid = ids[0]; refs = g.endswith('_refs')
    for lab in ['qn_base', 'qn798', 'qn_nogap', 'qn_merged']:
        if (g, iid, lab) not in by: continue
        d = B + '/' + g + ('_refs' if lab in ('qn798','qn_merged','qn_copy799_orig') else '_probes') + '/streams/' + lab + '/' + iid + '.stream'
        if not os.path.exists(d): bad.append((g, iid, lab, 'dump missing')); continue
        h = hashlib.sha256(open(d, 'rb').read()).hexdigest(); n = os.path.getsize(d)
        row = by[(g, iid, lab)]; checked += 1
        if h != row['stream_sha256'] or str(n) != row['stream_bytes']: bad.append((g, iid, lab, n, row['stream_bytes'], h[:12], row['stream_sha256'][:12]))
cd = json.load(open(RES + '/cross_decode_798.json', encoding='utf-8'))
dset = sorted({r['set'] for r in vi}); bad2 = []
for g in dset:
    if g not in cd['groups']: bad2.append((g, 'missing')); continue
    gd = cd['groups'][g]
    ids = sorted({r['item'] for r in vi if r['set'] == g})
    if gd['items'] != len(ids): bad2.append((g, gd['items'], len(ids)))
    for lab, ld in gd['labels'].items():
        if ld['ok'] != len(ids) or ld['total'] != len(ids) or ld['bad']: bad2.append((g, lab, ld['ok'], ld['total']))
print(json.dumps({'dump_sha_spot_checks': checked, 'dump_bad': bad, 'cross_decode_groups_bad': bad2}, indent=2))
open(ROOT + '/research/qoi-next/round14-verify/results/perf14_dump_spotcheck.json', 'w', encoding='utf-8').write(json.dumps({'dump_sha_spot_checks': checked, 'dump_bad': bad, 'cross_decode_groups_bad': bad2}, indent=2) + '\n')