import json, os, hashlib, csv
ROOT = r'E:/Git/qoipp/.agents/worktrees/feat-qoi-next'
V = ROOT + '/research/qoi-next/round14-verify/results'
exp = json.load(open(ROOT + '/research/qoi-next/perf14/results/expected_full.json', encoding='utf-8'))
mapping = {
  'rgb': ('old_rgb_full.json', 'rgb_full59', 'copy799'),
  'rgba': ('old_rgba_full.json', 'rgba_full148', 'copy799'),
  'i420': ('old_i420_full.json', 'i420_full320', 'copy799'),
  'video': ('old_video_full.json', 'i420_full320', 'copy799'),
  'yuva': ('old_yuva_full.json', 'yuva_full119', 'copy799'),
}
report = {}
for layout, (fn, ekey, field) in mapping.items():
    old = json.load(open(os.path.join(V, fn), encoding='utf-8'))['results']
    mism = []; checked = 0
    for r in old:
        iid = r['id']; e = exp[ekey].get(iid)
        if not e: mism.append((iid, 'missing expected')); continue
        checked += 1
        if r.get('stream_bytes') != e[field + '_bytes']: mism.append((iid, 'bytes', r.get('stream_bytes'), e[field+'_bytes']))
        if r.get('stream_sha256') != e[field + '_sha256']: mism.append((iid, 'sha'))
    report[layout] = {'checked': checked, 'mismatches': mism[:5], 'n_mismatch': len(mism)}
# RGBA qn798: check expected has 148, 144 subset, new4 ids present
exp_rgba = exp['rgba_full148']
new4 = ['r12n00','r12n01','r12n02','r12n03']
report['rgba_coverage'] = {'total': len(exp_rgba), 'new4': [i for i in new4 if i in exp_rgba], 'full144': len([i for i in exp_rgba if i not in new4])}
report['equal_798_copy_where_same_layout'] = {
  k: all(v['798_bytes'] == v['copy799_bytes'] and v['798_sha256'] == v['copy799_sha256'] for v in exp[k].values()) for k in ['yuva_full119','i420_full320','rgb_full59']}
print(json.dumps(report, indent=2))
open(V + '/perf14_expected_vs_old_full.json', 'w', encoding='utf-8').write(json.dumps(report, indent=2) + '\n')