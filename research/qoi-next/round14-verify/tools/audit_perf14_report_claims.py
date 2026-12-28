#!/usr/bin/env python3
# Audit perf14 REPORT claims, file hashes, quiet logs and sample/suite totals independently.
import csv, hashlib, json, os, re, sys
from pathlib import Path
ROOT = Path('E:/Git/qoipp/.agents/worktrees/feat-qoi-next')
P = ROOT / 'research/qoi-next/perf14'; RES = P / 'results'
V = ROOT / 'research/qoi-next/round14-verify/results'
out = {'checks': {}, 'findings': [], 'claims': [], 'hashes': {}}
def ck(k, v, d=None):
    out['checks'][k] = bool(v)
    if not v: out['findings'].append({'check': k, 'detail': d})
def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''): h.update(b)
    return h.hexdigest()
expected = {
 'REPORT.md': '620861cf83aa7f04c3fff2a1db6ab4688fd7bd0a50bae16d7c1cc3315233e5a1',
 'results/final_runs.json': '23b1186288a7666af9fbfea1fa2e21cd8c221f200a3d36a82c269e81baa9ff78',
 'results/timing_summary.csv': 'deb12ffb7afc666a3f625615bb1592c7da4927fa425d91848485fddcce54bee8',
 'results/timing_summary.json': 'f87b003a62b500452d7cbf66c3c03274f74f270076335d3f2c6a5674673206af',
 'results/pairwise.csv': 'f9881ffcdd792d83e2dd17ae821401ad7c4eac78d2a07ac78b233da0ad4dfb60',
 'results/byte_summary.csv': 'f5c12aa87866350f6ace226460c8565f80b88ebd7c3f218cace0b5bea106229c',
 'results/derived_tables.md': 'b47edc7638abcc8dcebd7a41c4594c19564614d7822822b69934516fc9bcd431',
 'results/metrics.json': 'b58cdbcc85f520e9d586a9716fb589eaf1e24f002321130bd5ab4e7adce2556a',
 'results/verify_items.csv': '4d931ff3e64eb9a4a97bcd52c07d3841bb2bf8bdd1e2ee27736d49ae9fa4f48a',
 'results/verification_summary.json': '4f98e658821737f3faff667c2cbbbe149794b05ec51bbd9ff240bc69f219eae1',
 'results/cross_decode_798.json': '68c10741fb2ec4e393bb944fd4265f17a6aad35dd24b57a8b4f3f3cbb73d0691',
 'results/timing_sets_verify.csv': 'c9c6acbb2140bb3234084f4c73b54b322fabc9a0e23d0149cbe1caf33f56a1cb',
 'results/qoy_channel_check.json': '97fcb448c280f5c330814f8c9009db5ccac310c79f1657ee1b79df4a67cd50a2',
 'results/upstream_known_check.csv': 'afd3086b561e8fd29a2a163f6aa2596f394dd49ec41b2857a58f3b2999f46c8e',
 'results/gap8_counters.csv': '228b28b0fe26457b2437edc03b322bd9b14ff36df9076baabb3aca508abf1fb4',
 'results/gap8_summary.csv': '5e86d6dd988a2f35f4433ab854639138944030bd046272c6dd920152cc498ffd',
 'results/environment.json': '8415cbff0c344fad9342dceee412d8e4289f48a3c9730bf97e6932201928765c',
 'results/quiet_strat_before.txt': 'b8015ba467acc41d86d03778f9ac490243ced00a7fd9b4683cb4742fd2ac2157',
 'results/quiet_strat_after.txt': '77e835f343b1f158acbfb8367d12d7dfc4bd1cc20683f6a7dd5c96f4bb5c482e',
 'results/quiet_full_refs_alpha_before.txt': 'ea440b965fc85373998ed603fbed8643048ff2abe7d853912f6d0d33d040f576',
 'results/quiet_full_refs_alpha_after.txt': 'b3b2094e4decb4c3bcf48ed22dd45f669bb60ea4e4fa1c6f92302d4808110c77',
}
bad = []
for rel, want in expected.items():
    p = P / rel; got = sha(p) if p.exists() else None
    out['hashes'][rel] = got
    if got != want: bad.append((rel, got, want))
ck('file_hashes_match_perf14_final_notice', not bad, bad)
rep = (P / 'REPORT.md').read_text(encoding='utf-8')
ck('report_size_lines', (P / 'REPORT.md').stat().st_size == 35066 and len(rep.splitlines()) == 252, ((P/'REPORT.md').stat().st_size, len(rep.splitlines())))
ck('report_no_placeholders', not re.search(r'PENDING|TODO|TBD|占位|待填|PLACEHOLDER', rep))
ck('report_ci_typo_fixed', '1.950–1.135' not in rep and '0.950–1.135' in rep and rep.count('1.950') == 1)
ck('report_rounding_fix_no_residual', '1.447' not in rep and '1.163' not in rep)
# pairwise claims
pw = json.loads((RES / 'pairwise.json').read_text(encoding='utf-8'))
pidx = {}
for r in pw: pidx[(r['suite'], r['op'], r['a'], r['a_mode'], r['b'], r['b_mode'])] = r
bad_ci = [ (r['suite'],r['op'],r['a'],r['b'],r['ci95_low'],r['ci95_high']) for r in pw if r['ci95_low'] > r['ci95_high'] ]
ck('pairwise_ci_ordered', not bad_ci, bad_ci[:3])
def rat(suite, op, a, am, b, bm):
    r = pidx.get((suite, op, a, am, b, bm))
    return r
def expect_ratio(label, suite, op, a, am, b, bm, med=None, lo=None, hi=None):
    r = rat(suite, op, a, am, b, bm)
    ok = r is not None
    vals = {}
    if ok:
        if med is not None: vals['median'] = r['median_ratio']; ok = ok and round(r['median_ratio'], 3) == med
        if lo is not None: vals['lo'] = r['ci95_low']; ok = ok and round(r['ci95_low'], 3) == lo
        if hi is not None: vals['hi'] = r['ci95_high']; ok = ok and round(r['ci95_high'], 3) == hi
    out['claims'].append({'label': label, 'ok': bool(ok), 'values': vals})
    ck(label, ok, vals)
expect_ratio('patch_rgb_enc', 'rgb_strat','encode','qn_pruned','public','qn_base','public',1.167)
expect_ratio('patch_rgb_dec', 'rgb_strat','decode','qn_pruned','public','qn_base','public',1.654)
expect_ratio('patch_rgba_enc', 'rgba_strat','encode','qn_pruned','public','qn_base','public',1.152)
expect_ratio('patch_rgba_dec', 'rgba_strat','decode','qn_pruned','public','qn_base','public',1.394)
expect_ratio('patch_i420_enc', 'i420_strat','encode','qn_pruned','public','qn_base','public',1.512)
expect_ratio('patch_i420_dec', 'i420_strat','decode','qn_pruned','public','qn_base','public',1.565)
expect_ratio('patch_yuva_enc', 'yuva_strat','encode','qn_pruned','public','qn_base','public',1.902)
expect_ratio('patch_yuva_dec', 'yuva_strat','decode','qn_pruned','public','qn_base','public',1.669)
expect_ratio('full_rgb_enc', 'rgb_full','encode','qn_pruned','public','qn_base','public',1.152)
expect_ratio('full_rgb_dec', 'rgb_full','decode','qn_pruned','public','qn_base','public',1.698)
expect_ratio('full_i420_enc', 'i420_full','encode','qn_pruned','public','qn_base','public',1.710)
expect_ratio('full_i420_dec', 'i420_full','decode','qn_pruned','public','qn_base','public',1.554)
expect_ratio('full_yuva_enc', 'yuva_full','encode','qn_pruned','public','qn_base','public',1.966)
expect_ratio('full_yuva_dec', 'yuva_full','decode','qn_pruned','public','qn_base','public',1.407, 0.964, 2.253)
expect_ratio('full_rgba_enc', 'rgba_full','encode','qn_pruned','public','qn_base','public',1.090, 0.968, 1.282)
expect_ratio('full_rgba_dec', 'rgba_full','decode','qn_pruned','public','qn_base','public',1.371)
expect_ratio('gap8_pruned_common_yuva_strat', 'yuva_strat','encode','qn_pruned','public','qn_common','public',1.409, 1.286, 1.446)
expect_ratio('full_nogap_pruned_yuva_enc', 'yuva_full','encode','qn_nogap','public','qn_pruned','public',1.089, 0.984, 1.151)
expect_ratio('copy799_rgba_full_enc', 'ref_rgba_full','encode','qn_copy799_orig','public','qn798','public',1.002, 0.950, 1.135)
expect_ratio('merged_rgba_full_enc', 'ref_rgba_full','encode','qn_merged','public','qn798','public',1.016, 0.990, 1.178)
expect_ratio('merged_rgba_full_dec', 'ref_rgba_full','decode','qn_merged','public','qn798','public',1.030, 0.990, 1.056)
expect_ratio('merged_i420_strat_dec', 'ref_i420_strat','decode','qn_merged','public','qn798','public',1.282)
expect_ratio('merged_yuva_strat_dec', 'ref_yuva_strat','decode','qn_merged','public','qn798','public',1.325)
expect_ratio('merged_yuva_full_dec', 'ref_yuva_full','decode','qn_merged','public','qn798','public',1.344)
expect_ratio('merged_i420_strat_enc', 'ref_i420_strat','encode','qn_merged','public','qn798','public',0.973, 0.928, 0.993)
expect_ratio('merged_yuva_full_enc', 'ref_yuva_full','encode','qn_merged','public','qn798','public',0.937, 0.931, 1.045)
expect_ratio('qoy_i420_enc', 'i420_strat','encode','qoy_core','public','qoy_e2e','public',1.162)
expect_ratio('qoy_i420_dec', 'i420_strat','decode','qoy_core','public','qoy_e2e','public',1.335)
expect_ratio('qoy_yuva_enc', 'yuva_strat','encode','qoy_core','public','qoy_e2e','public',1.406)
expect_ratio('qoy_yuva_dec', 'yuva_strat','decode','qoy_core','public','qoy_e2e','public',1.710)
expect_ratio('qoy_e2e_i420_full_enc', 'i420_full','encode','qoy_e2e','public','qn_pruned','public',5.705)
expect_ratio('qoy_e2e_i420_full_dec', 'i420_full','decode','qoy_e2e','public','qn_pruned','public',5.245)
expect_ratio('qoy_e2e_yuva_full_enc', 'yuva_full','encode','qoy_e2e','public','qn_pruned','public',4.497)
expect_ratio('qoy_e2e_yuva_full_dec', 'yuva_full','decode','qoy_e2e','public','qn_pruned','public',3.409)
expect_ratio('qoi_rgb_full_enc', 'rgb_full','encode','qoi_c','public','qn_pruned','public',4.341)
expect_ratio('qoi_rgb_full_dec', 'rgb_full','decode','qoi_c','public','qn_pruned','public',2.924)
expect_ratio('qoi_rgba_full_enc', 'rgba_full','encode','qoi_c','public','qn_pruned','public',4.067)
expect_ratio('qoi_rgba_full_dec', 'rgba_full','decode','qoi_c','public','qn_pruned','public',3.106)
# lz4 ranges full
lz_enc = [rat(s, 'encode', 'lz4_fast', 'public', 'qn_pruned', 'public')['median_ratio'] for s in ['rgb_full','rgba_full','i420_full','yuva_full'] if rat(s,'encode','lz4_fast','public','qn_pruned','public')]
lz_dec = [rat(s, 'decode', 'lz4_fast', 'public', 'qn_pruned', 'public')['median_ratio'] for s in ['rgb_full','rgba_full','i420_full','yuva_full'] if rat(s,'decode','lz4_fast','public','qn_pruned','public')]
out['claims'].append({'label': 'lz4_full_ranges', 'enc': sorted((round(x,2) for x in lz_enc)), 'dec': sorted((round(x,2) for x in lz_dec))})
ck('lz4_full_range_claim', len(lz_enc) == 4 and len(lz_dec) == 4 and round(min(lz_enc),2) == 6.18 and round(max(lz_enc),2) == 9.73 and round(min(lz_dec),2) == 13.57 and round(max(lz_dec),2) == 22.22, (lz_enc, lz_dec))
# timing_summary selected absolute values
ts = json.loads((RES / 'timing_summary.json').read_text(encoding='utf-8'))
tidx = {(r['suite'], r['label'], r['mode'], r['op']): r for r in ts}
def expect_abs(label, suite, lab, mode, op, key, val, nd=1):
    r = tidx.get((suite, lab, mode, op)); ok = r is not None and round(float(r[key]), nd) == val
    out['claims'].append({'label': label, 'ok': bool(ok), 'got': r.get(key) if r else None, 'want': val})
    ck(label, ok, (r.get(key) if r else None, val))
expect_abs('abs_rgba_enc_strat', 'rgba_strat','qn_pruned','public','encode','median',198.4)
expect_abs('abs_rgba_enc_full', 'rgba_full','qn_pruned','public','encode','median',140.2)
expect_abs('abs_rgba_dec_strat', 'rgba_strat','qn_pruned','public','decode','median',324.9)
expect_abs('abs_rgba_dec_full', 'rgba_full','qn_pruned','public','decode','median',259.0)
expect_abs('abs_yuva_enc_strat', 'yuva_strat','qn_pruned','public','encode','median',170.2)
expect_abs('abs_yuva_enc_full', 'yuva_full','qn_pruned','public','encode','median',124.8)
expect_abs('abs_yuva_dec_strat', 'yuva_strat','qn_pruned','public','decode','median',325.5)
expect_abs('abs_yuva_dec_full', 'yuva_full','qn_pruned','public','decode','median',187.8)
expect_abs('abs_i420_enc_strat', 'i420_strat','qn_pruned','public','encode','median',64.2)
expect_abs('abs_i420_enc_full', 'i420_full','qn_pruned','public','encode','median',63.2)
expect_abs('abs_i420_dec_strat', 'i420_strat','qn_pruned','public','decode','median',83.8)
expect_abs('abs_i420_dec_full', 'i420_full','qn_pruned','public','decode','median',76.6)
expect_abs('abs_rgb_enc_strat', 'rgb_strat','qn_pruned','public','encode','median',82.5)
expect_abs('abs_rgb_enc_full', 'rgb_full','qn_pruned','public','encode','median',76.0)
expect_abs('abs_rgb_dec_strat', 'rgb_strat','qn_pruned','public','decode','median',163.5)
expect_abs('abs_rgb_dec_full', 'rgb_full','qn_pruned','public','decode','median',146.6)
# hw stats report table
for lab, suite, op, ib, ic, cb, cc in [('qn_base','rgba_full','encode',51.06,43.09,30.37,26.96), ('qn_pruned','rgba_full','encode',43.09,43.09,26.96,26.96)]:
    pass
def hw(suite, lab, op):
    r = tidx[(suite, lab, 'public', op)]; return (round(r['instr_per_byte'],2), round(r['cycles_per_byte'],2))
pairs = [(('rgba_full','qn_base','encode'),(51.06,30.37)), (('rgba_full','qn_pruned','encode'),(43.09,26.96)), (('rgba_full','qn_base','decode'),(51.18,21.75)), (('rgba_full','qn_pruned','decode'),(30.54,15.05)), (('yuva_full','qn_base','encode'),(111.30,61.61)), (('yuva_full','qn_pruned','encode'),(60.17,32.40)), (('yuva_full','qn_base','decode'),(64.74,31.54)), (('yuva_full','qn_pruned','decode'),(28.09,20.62)), (('rgb_full','qn_base','encode'),(117.44,62.57)), (('rgb_full','qn_pruned','encode'),(97.19,53.43)), (('rgb_full','qn_base','decode'),(121.98,47.13)), (('rgb_full','qn_pruned','decode'),(65.87,27.69)), (('i420_full','qn_base','encode'),(205.98,103.09)), (('i420_full','qn_pruned','encode'),(114.55,64.06)), (('i420_full','qn_base','decode'),(162.56,79.69)), (('i420_full','qn_pruned','decode'),(67.87,50.95))]
hwbad = [(s,l,o,hw(s,l,o),want) for (s,l,o), want in pairs if hw(s,l,o) != want]
ck('hw_report_table', not hwbad, hwbad[:3])
# suite/sample counts and elapsed sums
runs = json.loads((RES / 'final_runs.json').read_text(encoding='utf-8'))['runs']
strat = ['rgb_strat','rgba_strat','i420_strat','yuva_strat','ref_rgb_strat','ref_rgba_strat','ref_i420_strat','ref_yuva_strat']
full = ['rgba_full','yuva_full','rgb_full','i420_full','ref_rgba_full','ref_yuva_full']
rows = {}; hw_ok = 0; samples = 0; allcpu = True
for s, cfg in runs.items():
    p = ROOT / cfg['raw_csv']; rr = list(csv.DictReader(open(p, encoding='utf-8-sig', newline='')))
    rows[s] = len(rr); samples += len(rr); hw_ok += sum(int(x['hw_ok']) for x in rr); allcpu = allcpu and all(x['cpu'] == str(cfg['cpu']) for x in rr)
ck('runs_14', sorted(runs) == sorted(strat + full), sorted(runs))
ck('samples_1300_windowA_924_B_376', samples == 1300 and sum(rows[s] for s in strat if s in rows) == 924 and sum(rows[s] for s in full if s in rows) == 376, (samples, sum(rows[s] for s in strat if s in rows), sum(rows[s] for s in full if s in rows)))
ck('all_hw_ok_cpu6', hw_ok == 1300 and allcpu, (hw_ok, allcpu))
elapsedA = sum(runs[s]['elapsed_s'] for s in strat); elapsedB = sum(runs[s]['elapsed_s'] for s in full)
out['suite_elapsed'] = {'A': round(elapsedA, 2), 'B': round(elapsedB, 2), 'total': round(elapsedA + elapsedB, 2)}
ck('window_elapsed_claims', abs(elapsedA - 927.65) < 1.0 and abs(elapsedB - 2637.32) < 1.0, (elapsedA, elapsedB))
# quiet logs check
for fn in ['quiet_strat_before.txt', 'quiet_strat_after.txt', 'quiet_full_refs_alpha_before.txt', 'quiet_full_refs_alpha_after.txt']:
    t = (RES / fn).read_text(encoding='utf-8', errors='replace')
    out.setdefault('quiet', {})[fn] = t[:800]
# gap8 summary values
gs = {r['set']: r for r in json.loads((RES / 'gap8_summary.json').read_text(encoding='utf-8'))}
y = gs.get('yuva_full119', {})
ck('gap8_summary_claim', int(y.get('checks', -1)) == 8424773 and int(y.get('skips', -1)) == 6366363 and int(y.get('gap8_emits', -1)) == 454439 and abs(float(y.get('skip_rate_pct', 0)) - 75.567) < 0.001, y)
# byte summary key values
bs = json.loads((RES / 'byte_summary.json').read_text(encoding='utf-8'))
bidx = {(r['view'], r['comparison']): r for r in bs}
ck('byte_summary_len_45', len(bs) == 45, len(bs))
for view, comp, items, base, var, delta, pct in [('rgba_full144','copy799_vs_798',144,38929148,38796880,132268,0.339766), ('rgba_full148','copy799_vs_798',148,40385214,40251951,133263,0.329980), ('rgba_main7','copy799_vs_798',7,329255,325177,4078,1.238554), ('bear_rgba','copy799_vs_798',1,245266,242357,2909,1.186059), ('yuva_full119','gap8_vs_nogap',119,22324999,21851087,473912,2.122786), ('yuva_main7','gap8_vs_nogap',7,385226,367118,18108,4.700617)]:
    r = bidx.get((view, comp), {})
    ok = r.get('items') == items and r.get('baseline_bytes') == base and r.get('variant_bytes') == var and r.get('delta_bytes') == delta and round(r.get('saved_pct', -1), 6) == round(pct, 6)
    ck('byte_' + view + '_' + comp, ok, r)
out['passed'] = all(out['checks'].values())
(V / 'perf14_report_claims_audit.json').write_text(json.dumps(out, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
failed = [k for k, v in out['checks'].items() if not v]
print(json.dumps({'checks': len(out['checks']), 'failed': failed, 'findings': out['findings'][:10], 'suite_elapsed': out['suite_elapsed'], 'passed': out['passed']}, ensure_ascii=False, indent=2))
sys.exit(0 if out['passed'] else 1)
