#!/usr/bin/env python3
"""RGBA11 corpus runner and actual-vs-rate summarizer.

Run from the worktree root (WSL/Linux):
  python3 research/qoi-next/rgba11/summarize_rgba11.py

Only writes tracked small CSV/JSON/MD under research/qoi-next/rgba11/results and
ignored streams/logs under bin/qoi-next-research/build-rgba11. Raw inputs are read
from the existing ignored build-alpha9/build-round10-newdata paths.
"""
import csv
import hashlib
import json
import re
import subprocess
import sys
import time
from collections import OrderedDict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
R = ROOT / 'research/qoi-next/rgba11'
RESULTS = R / 'results'
B = ROOT / 'bin/qoi-next-research/build-rgba11'
TOOL = B / 'bin/rgba11_tool'
STREAMS = B / 'streams'
RATE_CSV = ROOT / 'bin/qoi-next-research/review-rate10/rate.csv'
ALPHA_TSV = ROOT / 'research/qoi-next/alpha9/items_alpha9.tsv'
NEW_RAW = ROOT / 'bin/qoi-next-research/build-round10-newdata/raw'

FORMAL = [('b6', 'cache64', 0x1C, 6), ('b8', 'cache256', 0x24, 8), ('b10', 'cache1024', 0x2C, 10)]
BASE = ('base', 'rgba', 0x04, 0)
ABL = ('no17b8', 'cache256_no17', 0x24, 8)


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        while True:
            b = f.read(1 << 20)
            if not b:
                break
            h.update(b)
    return h.hexdigest()


def group3(g):
    if g == 'old45':
        return 'old45'
    if g == 'new_sysui_fresh':
        return 'supplement13'
    return 'primary61'


def stream_path(rec):
    name = rec['profile']
    sub = 'ablation_no17_b8' if name == 'no17b8' else name
    return STREAMS / sub / (rec['id'] + '.qnc2')


def main():
    RESULTS.mkdir(parents=True, exist_ok=True)
    (B / 'logs').mkdir(parents=True, exist_ok=True)
    STREAMS.mkdir(parents=True, exist_ok=True)
    rows = list(csv.DictReader(open(RATE_CSV, newline='', encoding='utf-8-sig')))
    assert len(rows) == 119, len(rows)
    rate = {r['item']: r for r in rows}
    assert len(rate) == 119
    alpha_rows = list(csv.DictReader(open(ALPHA_TSV, newline='', encoding='utf-8-sig'), delimiter='\t'))
    alpha_paths = {r['id']: ROOT / r['rgba32'] for r in alpha_rows}
    raw_map = OrderedDict()
    raw_rel = {}
    for r in rows:
        i = r['item']
        if i in alpha_paths and alpha_paths[i].exists():
            p = alpha_paths[i]
        else:
            p = NEW_RAW / i / 'rgba32.raw'
        assert p.exists(), p
        assert p.stat().st_size == int(r['w']) * int(r['h']) * 4, (i, p.stat().st_size)
        raw_map[i] = p
        raw_rel[i] = p.relative_to(ROOT).as_posix()
    print('items', len(rows), 'raw bytes', sum(p.stat().st_size for p in raw_map.values()))

    # Run the C++ batch tool: one process per item, reading raw once, encoding
    # base/b6/b8/b10 plus the separate no17 ablation policy and roundtripping all.
    records = []
    t0 = time.time()
    batchlog = B / 'logs' / 'batch.jsonl'
    reuse = '--reuse' in sys.argv and batchlog.exists()
    if reuse:
        with open(batchlog, encoding='utf-8') as f:
            records = [json.loads(x) for x in f if x.strip()]
        assert len(records) == 119 * 5, len(records)
        print('reused', len(records), 'batch records', flush=True)
    if not reuse:
        with open(batchlog, 'w', encoding='utf-8') as jf:
            for idx, r in enumerate(rows):
                i = r['item']
                cmd = [str(TOOL), 'batch', '--id', i, '--raw', str(raw_map[i]),
                       '--width', r['w'], '--height', r['h'], '--out-root', str(STREAMS),
                       '--profiles', 'base,b6,b8,b10', '--no17b8']
                cp = subprocess.run(cmd, capture_output=True, text=True)
                if cp.returncode != 0:
                    sys.stderr.write('batch failed for %s\n%s\n%s\n' % (i, cp.stdout[-2000:], cp.stderr[-4000:]))
                    raise SystemExit(1)
                lines = [json.loads(x) for x in cp.stdout.splitlines() if x.strip()]
                names = [x['profile'] for x in lines]
                assert names == ['base', 'b6', 'b8', 'b10', 'no17b8'], (i, names)
                for rec in lines:
                    assert rec['id'] == i and rec['width'] == int(r['w']) and rec['height'] == int(r['h'])
                    for flag in ('roundtrip', 'roundtrip_auto', 'modes_equal', 'layout_equal'):
                        assert rec[flag] is True, (i, rec['profile'], flag)
                    rec['group'] = r['group']
                    rec['group3'] = group3(r['group'])
                    jf.write(json.dumps(rec, separators=(',', ':')) + '\n')
                    records.append(rec)
                if idx % 10 == 0 or idx == len(rows) - 1:
                    print('batch', idx + 1, '/', len(rows), i, 'elapsed %.1fs' % (time.time() - t0), flush=True)
    assert len(records) == 119 * 5, len(records)
    rec_by = {(x['id'], x['profile']): x for x in records}
    assert len(rec_by) == len(records)

    # SHA-256 of every actual stream file, plus raw input inventory.
    for rec in records:
        p = stream_path(rec)
        assert p.exists(), p
        assert p.stat().st_size == rec['stream_bytes'], (p, p.stat().st_size, rec['stream_bytes'])
        rec['stream_sha256'] = sha256_file(p)
        rec['stream_rel'] = p.relative_to(ROOT).as_posix()
    raw_inputs = []
    for r in rows:
        i = r['item']
        p = raw_map[i]
        raw_inputs.append(dict(item=i, group=r['group'], group3=group3(r['group']),
                               width=r['w'], height=r['h'], raw_bytes=p.stat().st_size,
                               raw_sha256=sha256_file(p), raw_path=raw_rel[i]))
    with open(RESULTS / 'raw_inputs.csv', 'w', newline='', encoding='utf-8') as f:
        w = csv.DictWriter(f, fieldnames=list(raw_inputs[0].keys()))
        w.writeheader(); w.writerows(raw_inputs)

    comp_fields = ['item', 'group3', 'group', 'width', 'height', 'profile', 'flags', 'b',
                   'rate_column', 'actual_bytes', 'estimate_bytes', 'delta_bytes', 'estimate_match',
                   'payload_bits', 'header_bytes', 'payload_bytes', 'pad_bits', 'stream_sha256',
                   'qoi4_bytes', 'verdict', 'margin_bytes', 'roundtrip_exact', 'roundtrip_auto_exact',
                   'modes_equal', 'layout_equal', 'qoi_index', 'qoi_index2', 'qoi_ref17', 'qoi_rgba',
                   'gw8_groups', 'mask_groups', 'run_groups', 'copy_up_groups', 'raw_tail_pixels',
                   'changed_pixels']

    def fmt_row(rec, profile, rate_col):
        r = rate[rec['id']]
        est = int(r[rate_col])
        act = int(rec['stream_bytes'])
        qoi = int(r['qoi4'])
        verdict = 'win' if act < qoi else ('tie' if act == qoi else 'loss')
        return dict(item=rec['id'], group3=rec['group3'], group=rec['group'], width=rec['width'],
                    height=rec['height'], profile=profile, flags=rec['flags'], b=rec['b'],
                    rate_column=rate_col, actual_bytes=act, estimate_bytes=est,
                    delta_bytes=act - est, estimate_match=1 if act == est else 0,
                    payload_bits=rec['enc']['payload_bits'], header_bytes=rec['enc']['header_bytes'],
                    payload_bytes=rec['enc']['payload_bytes'], pad_bits=rec['enc']['pad_bits'],
                    stream_sha256=rec['stream_sha256'], qoi4_bytes=qoi, verdict=verdict,
                    margin_bytes=qoi - act, roundtrip_exact=1 if rec['roundtrip'] else 0,
                    roundtrip_auto_exact=1 if rec['roundtrip_auto'] else 0,
                    modes_equal=1 if rec['modes_equal'] else 0, layout_equal=1 if rec['layout_equal'] else 0,
                    qoi_index=rec['enc']['qoi_index'], qoi_index2=rec['enc']['qoi_index2'],
                    qoi_ref17=rec['enc']['qoi_ref17'], qoi_rgba=rec['enc']['qoi_rgba'],
                    gw8_groups=rec['enc']['gw8_groups'], mask_groups=rec['enc']['mask_groups'],
                    run_groups=rec['enc']['run_groups'], copy_up_groups=rec['enc']['copy_up_groups'],
                    raw_tail_pixels=rec['enc']['raw_tail_pixels'], changed_pixels=rec['enc']['changed_pixels'])

    main_rows = []
    for row in rows:
        item_id = row['item']
        for name, col, flags, bits in FORMAL:
            main_rows.append(fmt_row(rec_by[(item_id, name)], name, col))
    assert len(main_rows) == 357
    base_rows = [fmt_row(rec_by[(r['item'], BASE[0])], BASE[0], BASE[1]) for r in rows]
    abl_rows = [fmt_row(rec_by[(r['item'], ABL[0])], ABL[0], ABL[1]) for r in rows]
    for fn, data in [('comparison.csv', main_rows), ('baseline_0x04.csv', base_rows),
                     ('ablation_no17_256.csv', abl_rows)]:
        with open(RESULTS / fn, 'w', newline='', encoding='utf-8') as f:
            w = csv.DictWriter(f, fieldnames=comp_fields)
            w.writeheader(); w.writerows(data)
    sha_rows = []
    for rec in records:
        kind = 'formal_main' if rec['profile'] in ('b6', 'b8', 'b10') else ('baseline_regression' if rec['profile'] == 'base' else 'ablation_policy')
        sha_rows.append(dict(kind=kind, item=rec['id'], group=rec['group'], profile=rec['profile'],
                             flags=rec['flags'], b=rec['b'], width=rec['width'], height=rec['height'],
                             actual_bytes=rec['stream_bytes'], stream_sha256=rec['stream_sha256'],
                             roundtrip_exact=rec['roundtrip'], roundtrip_auto_exact=rec['roundtrip_auto'],
                             modes_equal=rec['modes_equal']))
    with open(RESULTS / 'streams_sha256.csv', 'w', newline='', encoding='utf-8') as f:
        w = csv.DictWriter(f, fieldnames=list(sha_rows[0].keys()))
        w.writeheader(); w.writerows(sha_rows)

    def profile_summary(profile, rate_col):
        prs = [fmt_row(rec_by[(r['item'], profile)], profile, rate_col) for r in rows]
        actual = sum(x['actual_bytes'] for x in prs)
        estimate = sum(x['estimate_bytes'] for x in prs)
        qoi = sum(x['qoi4_bytes'] for x in prs)
        mism = [x for x in prs if not x['estimate_match']]
        gsum = OrderedDict()
        for g in ('old45', 'primary61', 'supplement13'):
            grp = [x for x in prs if x['group3'] == g]
            gsum[g] = dict(items=len(grp), actual_bytes=sum(x['actual_bytes'] for x in grp),
                           estimate_bytes=sum(x['estimate_bytes'] for x in grp),
                           qoi4_bytes=sum(x['qoi4_bytes'] for x in grp),
                           wins=sum(x['verdict'] == 'win' for x in grp),
                           ties=sum(x['verdict'] == 'tie' for x in grp),
                           losses=sum(x['verdict'] == 'loss' for x in grp))
        rawg = OrderedDict()
        for g in sorted(set(x['group'] for x in prs)):
            grp = [x for x in prs if x['group'] == g]
            rawg[g] = dict(items=len(grp), actual_bytes=sum(x['actual_bytes'] for x in grp),
                           estimate_bytes=sum(x['estimate_bytes'] for x in grp),
                           wins=sum(x['verdict'] == 'win' for x in grp),
                           ties=sum(x['verdict'] == 'tie' for x in grp),
                           losses=sum(x['verdict'] == 'loss' for x in grp))
        smallest = sorted(((x['margin_bytes'], x['item'], x['actual_bytes'], x['qoi4_bytes']) for x in prs))[:5]
        return dict(items=len(prs), rate_column=rate_col, flags=prs[0]['flags'], b=prs[0]['b'],
                    actual_bytes=actual, estimate_bytes=estimate, delta_bytes=actual - estimate,
                    estimate_matches=len(prs) - len(mism), estimate_mismatches=mism,
                    qoi4_total_bytes=qoi, wins=sum(x['verdict'] == 'win' for x in prs),
                    ties=sum(x['verdict'] == 'tie' for x in prs),
                    losses=sum(x['verdict'] == 'loss' for x in prs),
                    min_margin=dict(bytes=smallest[0][0], item=smallest[0][1], actual_bytes=smallest[0][2], qoi4_bytes=smallest[0][3]),
                    smallest_margins=[dict(bytes=m, item=i, actual_bytes=a, qoi4_bytes=q) for m, i, a, q in smallest],
                    groups=gsum, raw_groups=rawg,
                    total_qoi_index=sum(x['qoi_index'] for x in prs),
                    total_qoi_index2=sum(x['qoi_index2'] for x in prs),
                    total_qoi_ref17=sum(x['qoi_ref17'] for x in prs),
                    total_qoi_rgba=sum(x['qoi_rgba'] for x in prs),
                    total_changed_pixels=sum(x['changed_pixels'] for x in prs))

    summaries = OrderedDict()
    for name, col, flags, bits in FORMAL:
        summaries[name] = profile_summary(name, col)
    baseline = profile_summary('base', 'rgba')
    ablation = profile_summary('no17b8', 'cache256_no17')
    for name in summaries:
        summaries[name]['actual_minus_baseline_0x04_actual_bytes'] = summaries[name]['actual_bytes'] - baseline['actual_bytes']
        summaries[name]['actual_minus_baseline_0x04_estimate_bytes'] = summaries[name]['estimate_bytes'] - baseline['estimate_bytes']
    # Ablation interpretation separate from the formal result.
    abl_losses = [x for x in abl_rows if x['verdict'] != 'win']
    abl_vs_main = {}
    for row in rows:
        item_id = row['item']
        a = int(rec_by[(item_id, 'no17b8')]['stream_bytes'])
        m = int(rec_by[(item_id, 'b8')]['stream_bytes'])
        if a != m:
            abl_vs_main[item_id] = a - m
    ablation['loss_items'] = [dict(item=x['item'], actual_bytes=x['actual_bytes'], qoi4_bytes=x['qoi4_bytes'], margin_bytes=x['margin_bytes']) for x in abl_losses]
    ablation['item_deltas_vs_cache256'] = abl_vs_main
    ablation['note'] = 'Encoder-only no17 policy using 0x24 syntax: old REF17 candidate is replaced by RGBA literal before the second-table candidate; not a formal profile and excluded from the 357 main streams.'

    test_path = B / 'logs/test.log'
    selftest = dict(present=test_path.exists())
    if test_path.exists():
        txt = test_path.read_text(encoding='utf-8', errors='replace')
        m = re.search(r'checks=(\d+) failures=(\d+)', txt)
        if m:
            selftest['checks'] = int(m.group(1)); selftest['failures'] = int(m.group(2))
        selftest['pass'] = 'rgba11_test PASS' in txt

    # Counts by mode over the 357 main streams, actual stream stats only.
    main_by = {name: [rec_by[(r['item'], name)] for r in rows] for name, _, _, _ in FORMAL}
    batch_checks = dict(total_records=len(records), formal_main_streams=len(main_rows),
                        baseline_streams=len(base_rows), ablation_streams=len(abl_rows),
                        roundtrip_exact=sum(1 for r in records if r['roundtrip']),
                        roundtrip_auto_exact=sum(1 for r in records if r['roundtrip_auto']),
                        modes_equal=sum(1 for r in records if r['modes_equal']),
                        layout_equal=sum(1 for r in records if r['layout_equal']))
    summary = OrderedDict(
        schema='qoi-next-rgba11-actual-summary-v1',
        task='task-56 / rgba11 / tree-63731d7c648bbd7a',
        candidate='QNC2 RGBA second direct-mapped colour tables: 0x1C(b=6), 0x24(b=8), 0x2C(b=10)',
        design_set_note='old45 and round10 new74 are both design sets already used for candidate selection; not a new holdout.',
        rate_source=dict(path=RATE_CSV.relative_to(ROOT).as_posix(), sha256=sha256_file(RATE_CSV), rows=len(rows),
                         columns=list(rows[0].keys()), note='rate.csv cache64/cache256/cache1024 are formula estimates, not generated streams until now.'),
        actual_artifact=dict(streams_root=STREAMS.relative_to(ROOT).as_posix(),
                             formal_dirs=['b6', 'b8', 'b10'], baseline_dir='base', ablation_dir='ablation_no17_b8',
                             stream_count=len(records)),
        batch_checks=batch_checks, selftest=selftest,
        formal=summaries, baseline_0x04=baseline, ablation_no17_256=ablation,
        notes=['All actual_bytes are actual full QNC2 stream byte counts from generated files; estimates are copied verbatim from rate.csv.',
               'delta_bytes = actual - estimate (0 means the formula estimate matched the actual stream byte count).',
               'qoi4_bytes is the upstream QOI RGBA actual byte count carried in rate.csv.',
               'All three formal profiles are fixed per image; no per-image profile selection.',
               'Old and new raw inputs are existing design sets; no performance/SIMD/CUDA claims.']
    )
    with open(RESULTS / 'summary.json', 'w', encoding='utf-8') as f:
        json.dump(summary, f, ensure_ascii=False, indent=2)
        f.write('\n')

    def fnum(x):
        return format(int(x), ',')
    md = []
    md.append('# RGBA11 实际码流汇总（自动生成）')
    md.append('')
    md.append('本文件由 `summarize_rgba11.py` 生成。**实际字节**来自实际生成并逐条回环的 QNC2 流；**估算**是 ignored `rate.csv` 的 `cache*` 码长公式列。两者分列，不以估算冒充实际。旧 45 与第十轮 74 同为设计集，不是新留出。仅本码流结果，不包含性能/SIMD/CUDA 结论。')
    md.append('')
    md.append('## 主结果：119 项 × 3 配置 = 357 条实际完整 QNC2 流')
    md.append('')
    md.append('| 配置 | layoutflags | b | 实际总字节 | rate.csv 估算 | 实际−估算 | 逐项估算一致 | 对 QOI 胜/平/负 | 最窄余量 |')
    md.append('|---|---:|---:|---:|---:|---:|---:|---:|---|')
    for name, col, flags, bits in FORMAL:
        s = summaries[name]
        md.append('| %s | 0x%02X | %d | %s | %s | %+d | %d/119 | %d/%d/%d | %d B (%s) |' % (
            name, flags, bits, fnum(s['actual_bytes']), fnum(s['estimate_bytes']), s['delta_bytes'],
            s['estimate_matches'], s['wins'], s['ties'], s['losses'], s['min_margin']['bytes'], s['min_margin']['item']))
    md.append('')
    md.append('分组实际字节：')
    md.append('')
    md.append('| 配置 | 旧45(45项) | 主组61 | 补充13 | 全119 |')
    md.append('|---|---:|---:|---:|---:|')
    for name, col, flags, bits in FORMAL:
        g = summaries[name]['groups']
        md.append('| %s | %s | %s | %s | %s |' % (name, fnum(g['old45']['actual_bytes']), fnum(g['primary61']['actual_bytes']), fnum(g['supplement13']['actual_bytes']), fnum(summaries[name]['actual_bytes'])))
    md.append('')
    md.append('| 配置 | 相对基线 0x04 实际减少 | 相对基线估算减少 |')
    md.append('|---|---:|---:|')
    for name, col, flags, bits in FORMAL:
        s = summaries[name]
        md.append('| %s | %s | %s |' % (name, fnum(-s['actual_minus_baseline_0x04_actual_bytes']), fnum(-s['actual_minus_baseline_0x04_estimate_bytes'])))
    md.append('')
    md.append('逐项明细（357 行，含实际/估算/差值/SHA-256/模式计数）：[comparison.csv](comparison.csv)。实际流 SHA 列表：[streams_sha256.csv](streams_sha256.csv)。')
    md.append('')
    md.append('## 基线回归：0x04 = RGBA10（无第二表，历史语义）')
    md.append('')
    md.append('- 实际总字节 %s；rate.csv `rgba` 估算总字节 %s；逐项一致 %d/119；实际−估算 %+d。' % (fnum(baseline['actual_bytes']), fnum(baseline['estimate_bytes']), baseline['estimate_matches'], baseline['delta_bytes']))
    md.append('- 对 QOI 胜/平/负 %d/%d/%d。详见 [baseline_0x04.csv](baseline_0x04.csv)。' % (baseline['wins'], baseline['ties'], baseline['losses']))
    md.append('')
    md.append('## no17 实际消融（非正式配置，不计入上面的 357 条）')
    md.append('')
    md.append('仅编码策略对照：仍用 0x24 载荷语法，但不考虑 17-bit REF17 候选（再与第二表按成本比较）。不是新 layoutflags，也不是逐图选择，不混入主结果。')
    md.append('')
    md.append('- 实际总字节 %s；rate.csv `cache256_no17` 估算 %s；逐项一致 %d/119；实际−估算 %+d。' % (fnum(ablation['actual_bytes']), fnum(ablation['estimate_bytes']), ablation['estimate_matches'], ablation['delta_bytes']))
    md.append('- 对 QOI 胜/平/负 %d/%d/%d；非胜项：%s。' % (ablation['wins'], ablation['ties'], ablation['losses'], ', '.join('%s(差 %+d B)' % (x['item'], x['margin_bytes']) for x in ablation['loss_items']) or '无'))
    fam = 'real_icon_family'
    if fam in abl_vs_main:
        md.append('- `real_icon_family`：no17 − cache256 = %+d B（实际）。' % abl_vs_main[fam])
    md.append('- no17 − cache256 实际总差 %+d B。详见 [ablation_no17_256.csv](ablation_no17_256.csv)。' % (ablation['actual_bytes'] - summaries['b8']['actual_bytes']))
    md.append('')
    md.append('## 自测与回环')
    md.append('')
    md.append('- 批量记录 %d 条（正式 357 + 基线 119 + 消融 119）；`roundtrip_exact` %d/%d、`roundtrip_auto_exact` %d/%d、编解码模式计数一致 %d/%d。' % (batch_checks['total_records'], batch_checks['roundtrip_exact'], batch_checks['total_records'], batch_checks['roundtrip_auto_exact'], batch_checks['total_records'], batch_checks['modes_equal'], batch_checks['total_records']))
    if selftest.get('present'):
        md.append('- 自测日志：checks=%s failures=%s pass=%s。覆盖规则与格式边界见 REPORT/FORMAT 与 [test.log](test.log)。' % (selftest.get('checks'), selftest.get('failures'), selftest.get('pass')))
    md.append('- 输入 raw 的 SHA-256、路径和字节数：[raw_inputs.csv](raw_inputs.csv)。rate.csv 的 SHA-256 记录在 summary.json。')
    md.append('')
    (RESULTS / 'summary.md').write_text('\n'.join(md) + '\n', encoding='utf-8')
    print(json.dumps(dict(ok=True, formal={k: {kk: v[kk] for kk in ('actual_bytes', 'estimate_bytes', 'delta_bytes', 'wins', 'ties', 'losses', 'estimate_matches')} for k, v in summaries.items()}, baseline={k: baseline[k] for k in ('actual_bytes', 'estimate_bytes', 'estimate_matches')}, ablation={k: ablation[k] for k in ('actual_bytes', 'estimate_bytes', 'wins', 'losses')}), ensure_ascii=False))


if __name__ == '__main__':
    main()
