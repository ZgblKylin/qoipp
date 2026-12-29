import csv, hashlib, json
from collections import Counter
from pathlib import Path
ROOT = Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
G = ROOT/'research/qoi-next/gate15'; RES = G/'results'
OUT = ROOT/'research/qoi-next/round15-verify/results'
def sha(p): return hashlib.sha256(Path(p).read_bytes()).hexdigest()
pr = []
info = json.loads((RES/'build_info.json').read_text())
cur = {r: sha(ROOT/info[r]['dir']/'qoi_next.h') for r in ('reference','engineering')}
for r in cur:
    if cur[r] != info[r]['sha256']: pr.append(f'{r} header != build_info')
lc = json.loads((RES/'line_count.json').read_text())
for k,role in [('reference','reference'),('engineering','engineering')]:
    if lc['headers'][k]['sha256'] != cur[role]: pr.append(f'line_count {k} sha stale')
if lc['headers']['reference']['counted_lines'] != 800 or not lc['headers']['reference']['within_budget']: pr.append('ref line budget')
vs = json.loads((RES/'verify_summary.json').read_text())
if vs['candidate_sha256']['reference'] != cur['reference'] or vs['candidate_sha256']['engineering'] != cur['engineering']: pr.append('verify sha stale')
expected_suites = ['overall_rgb24','overall_rgba32','overall_i420','overall_yuva420p','hold_newdata14_rgba','hold_newdata14_yuva','hold_bear_rgba','hold_bear_i420','hold_bear_yuva']
if sorted(vs['suites_verified']) != sorted(expected_suites): pr.append('verify suites incomplete: '+str(vs['suites_verified']))
# expected strict failures from prior audit
rowsl = list(csv.DictReader(open(RES/'size_failures.csv', encoding='utf-8')))
exp = []
for cand in ['ref15','eng15']:
    exp.append((cand,'rgba32','r11a10'))
    for it in ['real_icon_ignore','real_icon_ribbon','real_icon_family','syn_icon_antialiased','r10a31','r10a33','r10a37','r10a41','r10a42','r10a44','r10a52','r10a54','r10u07']:
        exp.append((cand,'yuva420p',it))
    exp.append((cand,'i420','r13n00')); exp.append((cand,'yuva420p','r13n00'))
got = sorted((r['candidate'], r['layout'], r['item']) for r in rowsl)
if got != sorted(exp): pr.append(f'size failures differ: got {len(got)} expected {len(exp)} diff {set(got)^set(exp)}')
# checks
if vs['verify_failures_all_labels'] != 0 or vs['verify_failures_candidates'] != 0: pr.append('verify failures nonzero')
if not vs['upstream_anchors']['pass']: pr.append('anchors fail')
if any(x['mismatches'] for x in vs['upstream_anchors']['per_item_vs_perf14']): pr.append('per-item upstream mismatch')
if vs['verify_rows'] != 1995: pr.append('verify rows != 1995')
if vs['alpha']['items_checked'] != 285 or vs['alpha']['items_ok'] != 285: pr.append('alpha count')
if not vs['alpha_pass']: pr.append('alpha_pass false')
if vs['strict_size']['ref_eng_byte_differences']: pr.append('ref/eng byte differences')
if vs['strict_size']['items_audited'] != 1330: pr.append('audited != 1330')
fm = json.loads((RES/'frozen_manifest.json').read_text())
for rel, want in fm['files'].items():
    if sha(G/rel) != want: pr.append('frozen changed '+rel)
out = {'problems': pr, 'candidate_sha': cur, 'ref_counted': lc['headers']['reference']['counted_lines'], 'eng_counted': lc['headers']['engineering']['counted_lines'],
       'verify_rows': vs['verify_rows'], 'suites': len(vs['suites_verified']), 'strict_failures': len(rowsl), 'alpha_items': vs['alpha']['items_checked'],
       'ref_eng_byte_diff': len(vs['strict_size']['ref_eng_byte_differences']), 'anchors_pass': vs['upstream_anchors']['pass']}
(OUT/'gate15_verify_audit.json').write_text(json.dumps(out, indent=2))
print(json.dumps(out, indent=1))
