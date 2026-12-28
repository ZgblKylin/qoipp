import csv, json, os, statistics
ROOT = r'E:/Git/qoipp/.agents/worktrees/feat-qoi-next'
exp = json.load(open(ROOT + '/research/qoi-next/perf14/results/expected_full.json', encoding='utf-8'))
def rows(p, d=','):
    return list(csv.DictReader(open(p, encoding='utf-8-sig', newline=''), delimiter=d))
main = {}
for layout, fn in [('rgb','rgb_main.tsv'),('rgba','rgba_main.tsv'),('i420','i420_main.tsv'),('yuva','yuva_main.tsv')]:
    main[layout] = {r['id'] for r in rows(ROOT + '/research/qoi-next/perf13/manifests/' + fn, '\t')}
def savings(ids, layout):
    ids = [i for i in ids if i in exp[layout]]
    b798 = sum(exp[layout][i]['798_bytes'] for i in ids)
    bc = sum(exp[layout][i]['copy799_bytes'] for i in ids)
    return {'items': len(ids), '798_bytes': b798, 'copy799_bytes': bc, 'delta': b798-bc, 'saved_pct': 100.0*(b798-bc)/b798 if b798 else 0}
all_rgba = set(exp['rgba_full148'])
new4 = {'r12n00','r12n01','r12n02','r12n03'}
out = {
  'rgba_full148_copy': savings(all_rgba, 'rgba_full148'),
  'rgba_full144_copy': savings(all_rgba - new4, 'rgba_full148'),
  'rgba_main7_copy': savings(all_rgba & main['rgba'], 'rgba_full148'),
  'yuva_full119_copy': savings(set(exp['yuva_full119']), 'yuva_full119'),
  'yuva_main7_copy': savings(set(exp['yuva_full119']) & main['yuva'], 'yuva_full119'),
  'i420_full320_copy': savings(set(exp['i420_full320']), 'i420_full320'),
  'rgb_full59_copy': savings(set(exp['rgb_full59']), 'rgb_full59'),
  'rgba_main7_ids': sorted(all_rgba & main['rgba']),
  'yuva_main7_ids': sorted(set(exp['yuva_full119']) & main['yuva']),
}
print(json.dumps(out, indent=2))
open(ROOT + '/research/qoi-next/round14-verify/results/expected_copy_savings_precheck.json', 'w', encoding='utf-8').write(json.dumps(out, indent=2) + '\n')