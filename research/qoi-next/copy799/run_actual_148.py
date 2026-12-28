"""Re-run all 148 RGBA actual items with baseline 798, copy799 candidate, and an
independent policy variant. Run from worktree root in WSL: python3 this.py."""
from pathlib import Path
import csv, hashlib, json, subprocess as sp, tempfile, sys

ROOT = Path(__file__).resolve().parents[3]
SCOPE = Path(__file__).resolve().parent
BUILD = ROOT / 'bin/qoi-next-research/build-copy799'
BIN = BUILD / 'bin'
LOGS = BUILD / 'logs'
STREAMS = BUILD / 'streams'

def rows(path, delim=','):
    with open(path, encoding='utf-8-sig', newline='') as fp:
        return list(csv.DictReader(fp, delimiter=delim))

def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as fp:
        for chunk in iter(lambda: fp.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()

# ---- collect the 144 design items and the 4 separate new items ----
items = []
raw_inputs = {r['item']: r for r in rows(ROOT / 'research/qoi-next/rgba11/results/raw_inputs.csv')}
comparison = [r for r in rows(ROOT / 'research/qoi-next/rgba11/results/comparison.csv') if r['profile'] == 'b8']
assert len(raw_inputs) == 119 and len(comparison) == 119
for r in comparison:
    it = r['item']
    ri = raw_inputs[it]
    items.append(dict(item=it, group=r['group3'], category='', width=int(r['width']), height=int(r['height']),
                      qoi=int(r['qoi4_bytes']), base_bytes=int(r['actual_bytes']), base_sha=r['stream_sha256'],
                      raw=ROOT / ri['raw_path'], raw_bytes=int(ri['raw_bytes']), raw_sha=ri['raw_sha256'],
                      source='rgba11/comparison.csv:b8'))
r11_items = {r['id']: r for r in rows(ROOT / 'research/qoi-next/round11-newdata/results/r11_items.csv')}
r11_actual = rows(ROOT / 'research/qoi-next/round11-newdata/results/r11_candidates_actual.csv')
assert len(r11_actual) == 25 and len(r11_items) == 25
for r in r11_actual:
    it = r['id']
    ri = r11_items[it]
    items.append(dict(item=it, group='new25', category='', width=int(r['width']), height=int(r['height']),
                      qoi=int(r['qoi_bytes']), base_bytes=int(r['rgba11_0x24_bytes']), base_sha=r['rgba11_0x24_stream_sha256'],
                      raw=ROOT / ('bin/qoi-next-research/build-round11-newdata/raw/%s/rgba32.raw' % it),
                      raw_bytes=int(ri['rgba32_bytes']), raw_sha=ri['rgba32_sha256'],
                      source='round11-newdata/r11_candidates_actual.csv'))
r12_items = {r['id']: r for r in rows(ROOT / 'research/qoi-next/round12-newdata/results/r12_items.csv')}
r12_actual = rows(ROOT / 'research/qoi-next/round12-newdata/results/r12_candidates_actual.csv')
assert len(r12_actual) == 4 and len(r12_items) == 4
for r in r12_actual:
    it = r['id']
    ri = r12_items[it]
    items.append(dict(item=it, group='new4', category=r['category'], width=int(r['width']), height=int(r['height']),
                      qoi=int(r['qoi_bytes']), base_bytes=int(r['rgba11_0x24_bytes']), base_sha=r['rgba11_0x24_stream_sha256'],
                      raw=ROOT / ('bin/qoi-next-research/build-round12-newdata/raw/%s/rgba32.raw' % it),
                      raw_bytes=int(ri['rgba32_bytes']), raw_sha=ri['rgba32_sha256'],
                      source='round12-newdata/r12_candidates_actual.csv'))
assert len(items) == 148 and len({x['item'] for x in items}) == 148
assert sum(x['group'] != 'new4' for x in items) == 144

# ---- validate every raw file ----
rawlog = []
for x in items:
    b = x['raw'].read_bytes()
    h = hashlib.sha256(b).hexdigest()
    assert len(b) == x['raw_bytes'], (x['item'], len(b), x['raw_bytes'])
    assert h == x['raw_sha'], (x['item'], h, x['raw_sha'])
    assert len(b) == x['width'] * x['height'] * 4, x['item']
    rawlog.append('%s	%s	%d	%s' % (x['item'], x['raw'], len(b), h))
(BUILD / 'logs/raw_validation.tsv').write_text('item\tpath\tbytes\tsha256\n' + '\n'.join(rawlog) + '\n')
print('raw validation: 148/148')

base_exe, copy_exe, indep_exe = BIN / 'qnref_base', BIN / 'qnref_copy', BIN / 'qnref_indep'
for exe in (base_exe, copy_exe, indep_exe):
    assert exe.exists(), exe

(BUILD / 'streams/base').mkdir(parents=True, exist_ok=True)
(BUILD / 'streams/copy').mkdir(parents=True, exist_ok=True)
(BUILD / 'streams/indep').mkdir(parents=True, exist_ok=True)

out_rows = []
issues = []
tmpdir = tempfile.TemporaryDirectory(dir=BUILD)
tmp = Path(tmpdir.name)
ok = 0
for x in items:
    it = x['item']
    raw = x['raw']
    base_out = STREAMS / 'base' / (it + '.qnc2')
    copy_out = STREAMS / 'copy' / (it + '.qnc2')
    indep_out = STREAMS / 'indep' / (it + '.qnc2')
    for exe, out in [(base_exe, base_out), (copy_exe, copy_out), (indep_exe, indep_out)]:
        sp.run([str(exe), 'encode', 'rgba', str(x['width']), str(x['height']), str(raw), str(out)],
               check=True, stdout=sp.DEVNULL)
    base_sha, copy_sha, indep_sha = sha256(base_out), sha256(copy_out), sha256(indep_out)
    if base_sha != x['base_sha']:
        issues.append('%s base sha mismatch %s != %s' % (it, base_sha, x['base_sha']))
    if base_out.stat().st_size != x['base_bytes']:
        issues.append('%s base size mismatch %d != %d' % (it, base_out.stat().st_size, x['base_bytes']))
    indep_match = indep_sha == copy_sha
    if not indep_match:
        issues.append('%s indep stream differs from candidate' % it)
    # header sanity: QNC2, flags 0x24, RGBA format
    cb = copy_out.read_bytes()
    if cb[:4] != b'QNC2' or cb[4] != 0x24:
        issues.append('%s candidate header/flags wrong: %r %r' % (it, cb[:4], cb[4]))
    # decodes
    def dec(exe, stream, tag):
        o = tmp / (it + '.' + tag + '.raw')
        sp.run([str(exe), 'decode', str(stream), str(o), 'rgba'], check=True, stdout=sp.DEVNULL)
        d = o.read_bytes()
        o.unlink()
        return hashlib.sha256(d).hexdigest() == x['raw_sha'] and len(d) == x['raw_bytes']
    checks = {
        'base_self': dec(base_exe, base_out, 'bs'),
        'base_stream_copy_decoder': dec(copy_exe, base_out, 'bc'),
        'copy_stream_old798_decoder': dec(base_exe, copy_out, 'oc'),
        'copy_self': dec(copy_exe, copy_out, 'cs'),
        'indep_stream_old798_decoder': dec(base_exe, indep_out, 'oi'),
        'indep_self': dec(indep_exe, indep_out, 'is'),
    }
    if not all(checks.values()):
        issues.append('%s decode failure %r' % (it, checks))
    base_n, copy_n = base_out.stat().st_size, copy_out.stat().st_size
    if copy_n > base_n:
        issues.append('%s copy larger than base: %d > %d' % (it, copy_n, base_n))
    out_rows.append(dict(item=it, group=x['group'], category=x['category'], width=x['width'], height=x['height'],
                         qoi=x['qoi'], base=base_n, copy=copy_n, saved=base_n - copy_n,
                         delta_vs_qoi=copy_n - x['qoi'], outcome_vs_qoi=('win' if copy_n < x['qoi'] else 'tie' if copy_n == x['qoi'] else 'loss'),
                         base_sha256=base_sha, copy_sha256=copy_sha, indep_sha256=indep_sha,
                         indep_match=int(indep_match), base_roundtrip=int(checks['base_self']),
                         base_stream_copy_decoder=int(checks['base_stream_copy_decoder']),
                         old798_decode_copy=int(checks['copy_stream_old798_decoder']),
                         copy_self_decode=int(checks['copy_self']),
                         indep_old798_decode=int(checks['indep_stream_old798_decoder']),
                         indep_self_decode=int(checks['indep_self'])))
    ok += 1
    if ok % 25 == 0:
        print('processed', ok, flush=True)
tmpdir.cleanup()
print('processed total', ok)

fields = ['item','group','category','width','height','qoi','base','copy','saved','delta_vs_qoi','outcome_vs_qoi',
          'base_sha256','copy_sha256','indep_sha256','indep_match','base_roundtrip','base_stream_copy_decoder',
          'old798_decode_copy','copy_self_decode','indep_old798_decode','indep_self_decode']
with open(SCOPE / 'actual_148.csv', 'w', newline='') as fp:
    w = csv.DictWriter(fp, fieldnames=fields)
    w.writeheader()
    w.writerows(out_rows)
with open(SCOPE / 'stream_sha256.csv', 'w', newline='') as fp:
    w = csv.writer(fp)
    w.writerow(['item','group','base_sha256','copy_sha256','indep_sha256'])
    for r in out_rows:
        w.writerow([r['item'], r['group'], r['base_sha256'], r['copy_sha256'], r['indep_sha256']])
# split new4 separately
new4 = [r for r in out_rows if r['group'] == 'new4']
with open(SCOPE / 'new4_actual.csv', 'w', newline='') as fp:
    w = csv.DictWriter(fp, fieldnames=fields)
    w.writeheader()
    w.writerows(new4)
with open(SCOPE / 'actual_144.csv', 'w', newline='') as fp:
    w = csv.DictWriter(fp, fieldnames=fields)
    w.writeheader()
    w.writerows([r for r in out_rows if r['group'] != 'new4'])

# ---- reconciliation with review actual.csv (144 only, 9 columns) ----
review = rows(ROOT / 'bin/qoi-next-research/review-rate12/copy799/actual.csv')
ours144 = [r for r in out_rows if r['group'] != 'new4']
our_map = {r['item']: r for r in ours144}
rev_map = {r['item']: r for r in review}
recon = []
diffs = 0
if len(review) != 144 or len(our_map) != 144 or set(our_map) != set(rev_map):
    recon.append('SET MISMATCH review=%d ours=%d' % (len(review), len(our_map)))
    diffs += 1
for it in sorted(set(our_map) | set(rev_map)):
    a, b = our_map.get(it), rev_map.get(it)
    if a is None or b is None:
        recon.append('%s missing' % it); diffs += 1; continue
    exp = {'item': it, 'group': a['group'], 'qoi': str(a['qoi']), 'base': str(a['base']),
           'copy': str(a['copy']), 'saved': str(a['saved']), 'delta': str(a['delta_vs_qoi']),
           'copySHA': a['copy_sha256'], 'roundtrip': str(a['copy_self_decode'])}
    bad = [k for k in exp if b[k] != exp[k]]
    if bad:
        diffs += 1
        recon.append('%s differs in %s: ours=%r review=%r' % (it, bad, {k: exp[k] for k in bad}, {k: b[k] for k in bad}))
(SCOPE / 'reconcile.txt').write_text(
    'review actual.csv rows: %d; independently produced rows: %d; fields compared: item,group,qoi,base,copy,saved,delta,copySHA,roundtrip\n'
    'mismatches: %d\n' % (len(review), len(our_map), diffs) + ('\n'.join(recon) + '\n' if recon else 'all 144 rows match\n'))

# ---- summaries ----
def total(rs, k): return sum(r[k] for r in rs)
summary = {'rows': len(out_rows), 'issues': issues}
grp = {}
for g in ['old45', 'primary61', 'supplement13', 'new25', 'new4']:
    rg = [r for r in out_rows if r['group'] == g]
    grp[g] = {'n': len(rg), 'qoi': total(rg, 'qoi'), 'base': total(rg, 'base'), 'copy': total(rg, 'copy'),
              'saved': total(rg, 'saved'), 'smaller': sum(r['saved'] > 0 for r in rg),
              'equal': sum(r['saved'] == 0 for r in rg), 'larger': sum(r['saved'] < 0 for r in rg),
              'base_win_qoi': sum(r['base'] < r['qoi'] for r in rg),
              'copy_win_qoi': sum(r['copy'] < r['qoi'] for r in rg)}
summary['groups'] = grp
r144 = [r for r in out_rows if r['group'] != 'new4']
summary['design144'] = {'qoi': total(r144, 'qoi'), 'base': total(r144, 'base'), 'copy': total(r144, 'copy'),
                        'saved': total(r144, 'saved'), 'smaller': sum(r['saved'] > 0 for r in r144),
                        'equal': sum(r['saved'] == 0 for r in r144), 'larger': sum(r['saved'] < 0 for r in r144),
                        'base_win_qoi': sum(r['base'] < r['qoi'] for r in r144),
                        'copy_win_qoi': sum(r['copy'] < r['qoi'] for r in r144)}
byid = {r['item']: r for r in out_rows}
summary['named'] = {k: {kk: byid[k][kk] for kk in ('qoi','base','copy','saved','delta_vs_qoi')} for k in ('r11a10','r11a23')}
summary['new4'] = {'qoi': total(new4, 'qoi'), 'base': total(new4, 'base'), 'copy': total(new4, 'copy'),
                   'saved': total(new4, 'saved'),
                   'rows': [{k: r[k] for k in ('item','category','width','height','qoi','base','copy','saved','delta_vs_qoi')} for r in new4]}
checks = {
    'raw_148_valid': True,
    'base_144_sha_reconciled': all(r['base_sha256'] == x['base_sha'] for r, x in zip(out_rows, items)),
    'issues_empty': not issues,
    'design144_base': summary['design144']['base'] == 38929148,
    'design144_copy': summary['design144']['copy'] == 38796880,
    'design144_saved': summary['design144']['saved'] == 132268,
    'design144_smaller137': summary['design144']['smaller'] == 137,
    'design144_equal7': summary['design144']['equal'] == 7,
    'design144_larger0': summary['design144']['larger'] == 0,
    'design144_qoi_total': summary['design144']['qoi'] == 52225429,
    'design144_copy_wins143': summary['design144']['copy_win_qoi'] == 143,
    'group_old45_saved42895': grp['old45']['saved'] == 42895,
    'group_primary61_saved80307': grp['primary61']['saved'] == 80307,
    'group_supplement13_saved3270': grp['supplement13']['saved'] == 3270,
    'group_new25_saved5796': grp['new25']['saved'] == 5796,
    'r11a10_1625': byid['r11a10']['copy'] == 1625 and byid['r11a10']['base'] == 1672 and byid['r11a10']['qoi'] == 1588,
    'r11a23_690': byid['r11a23']['copy'] == 690 and byid['r11a23']['base'] == 798 and byid['r11a23']['qoi'] == 701,
    'review_actual_144_identical': diffs == 0,
    'indep_all_144_and_4_match': all(r['indep_match'] for r in out_rows),
    'all_decodes_ok': all(r['base_roundtrip'] and r['base_stream_copy_decoder'] and r['old798_decode_copy'] and r['copy_self_decode'] for r in out_rows),
    'all_indep_decodes_ok': all(r['indep_old798_decode'] and r['indep_self_decode'] for r in out_rows),
}
summary['checks'] = checks
(SCOPE / 'summary.json').write_text(json.dumps(summary, indent=2, ensure_ascii=False) + '\n')
(BUILD / 'logs/summary.json').write_text(json.dumps(summary, indent=2, ensure_ascii=False) + '\n')
print(json.dumps(checks, indent=2))
print(json.dumps({k: grp[k] for k in grp}, indent=2))
print('new4:', json.dumps(summary['new4'], ensure_ascii=False))
if issues:
    print('ISSUES:')
    for s in issues: print(s)
    sys.exit(1)
if not all(checks.values()):
    print('CHECK FAILURES')
    sys.exit(2)
print('ALL DONE')
