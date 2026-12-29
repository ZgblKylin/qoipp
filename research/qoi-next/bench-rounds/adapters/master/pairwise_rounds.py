#!/usr/bin/env python3
"""同一次 run 内跨轮配对对比：读取 master-all/raw_samples.csv，
输出 pairwise_rounds.csv 与 reports/master-all-deltas.md。

口径：A/B 为同一 round 内 A 的 mbps 除以 B 的 mbps；对 7 个 round 的配对
比值取中位数；95% CI 为对配对比值做 2000 次有放回重采样（固定 seed
20261229）后取 median 的 percentile 区间；A 更快轮数是指该 round 内
A 的 mbps 严格大于 B 的 mbps 的轮数（B 更快同理，相等记平局）。
只比较两个插件都真实支持（都出现在 raw_samples 中）的布局。
"""
import argparse
import csv
import math
import random
import statistics as st
from datetime import datetime, timezone
from pathlib import Path

BOOT_SEED = 20261229
BOOT_RESAMPLES = 2000
BOOT_CI = 0.95
FMT_ORDER = ['rgb24', 'rgba32', 'i420', 'yuva420p']
FMT_DISPLAY = {'rgb24': 'RGB24', 'rgba32': 'RGBA32', 'i420': 'I420', 'yuva420p': 'YUVA420P'}
OP_ORDER = ['encode', 'decode']

ROUND_OF_LABEL = {
    'r01_proto': 1,
    'r02_tiers_full': 2,
    'r03_lean_tiers': 3,
    'r04_lean_hot': 4,
    'r05_alpha': 5,
    'r06_integrate_alpha': 6,
    'r07_w8': 7,
    'r07_gw8': 7,
    'r08_rgb8': 8,
    'r08_yuv8': 8,
    'r09_c99ref': 9,
    'r10_c99ref10': 10,
    'r11_c99ref11': 11,
    'r12_c99ref12': 12,
    'r13_copy799': 13,
    'r14_c99ref14': 14,
}

C99_LINEAGE = [
    ('r10_c99ref10', 'r09_c99ref'),
    ('r11_c99ref11', 'r10_c99ref10'),
    ('r12_c99ref12', 'r11_c99ref11'),
    ('r13_copy799', 'r12_c99ref12'),
    ('r14_c99ref14', 'r13_copy799'),
    ('r14_c99ref14', 'r12_c99ref12'),
]

TRAJECTORY = [
    ('r02_tiers_full', 'r01_proto'),
    ('r03_lean_tiers', 'r02_tiers_full'),
    ('r04_lean_hot', 'r03_lean_tiers'),
    ('r05_alpha', 'r04_lean_hot'),
    ('r06_integrate_alpha', 'r05_alpha'),
    ('r07_w8', 'r06_integrate_alpha'),
    ('r07_gw8', 'r06_integrate_alpha'),
    ('r08_rgb8', 'r07_w8'),
    ('r08_yuv8', 'r07_w8'),
    ('r09_c99ref', 'r08_rgb8'),
    ('r09_c99ref', 'r08_yuv8'),
    ('r10_c99ref10', 'r09_c99ref'),
    ('r11_c99ref11', 'r10_c99ref10'),
    ('r12_c99ref12', 'r11_c99ref11'),
    ('r13_copy799', 'r12_c99ref12'),
    ('r14_c99ref14', 'r13_copy799'),
]


def pct(vals, p):
    a = sorted(vals)
    if len(a) == 1:
        return a[0]
    x = (len(a) - 1) * p
    lo = int(math.floor(x))
    hi = int(math.ceil(x))
    if lo == hi:
        return a[lo]
    return a[lo] + (a[hi] - a[lo]) * (x - lo)


def boot_median_ci(ratios):
    n = len(ratios)
    rng = random.Random(BOOT_SEED)
    meds = []
    for _ in range(BOOT_RESAMPLES):
        sample = [ratios[rng.randrange(n)] for _ in range(n)]
        meds.append(st.median(sample))
    alpha = (1.0 - BOOT_CI) / 2.0
    return pct(meds, alpha), pct(meds, 1.0 - alpha)


def load_samples(path):
    required = ['round', 'plugin', 'layout', 'op', 'mbps']
    with open(path, encoding='utf-8-sig', newline='') as f:
        reader = csv.DictReader(f)
        fields = reader.fieldnames or []
        missing = [c for c in required if c not in fields]
        if missing:
            raise SystemExit(f'{path}: missing columns {missing}')
        rows = list(reader)
    values = {}
    for line, row in enumerate(rows, start=2):
        label = (row.get('plugin') or '').strip()
        layout = (row.get('layout') or '').strip()
        op = (row.get('op') or '').strip()
        if layout not in FMT_ORDER or op not in OP_ORDER:
            raise SystemExit(f'{path}:{line}: bad layout/op {layout!r}/{op!r}')
        try:
            rnd = int(row['round'])
            mbps = float(row['mbps'])
        except (KeyError, TypeError, ValueError) as exc:
            raise SystemExit(f'{path}:{line}: bad round/mbps: {exc}')
        key = (label, layout, op)
        per = values.setdefault(key, {})
        if rnd in per:
            raise SystemExit(f'{path}:{line}: duplicate round {rnd} for {key}')
        per[rnd] = mbps
    return values


def build_pair_specs():
    specs = {}
    order = []
    for group, pairs in (('c99_lineage', C99_LINEAGE), ('trajectory', TRAJECTORY)):
        for a, b in pairs:
            key = (a, b)
            if key not in specs:
                specs[key] = {'order': len(order), 'categories': set()}
                order.append(key)
            specs[key]['categories'].add(group)
    return order, specs


def compute_rows(values):
    order, specs = build_pair_specs()
    rows = []
    for a, b in order:
        spec = specs[(a, b)]
        a_layouts = {layout for (label, layout, op) in values if label == a}
        b_layouts = {layout for (label, layout, op) in values if label == b}
        common_layouts = [l for l in FMT_ORDER if l in a_layouts and l in b_layouts]
        for layout in common_layouts:
            for op in OP_ORDER:
                ka = (a, layout, op)
                kb = (b, layout, op)
                if ka not in values or kb not in values:
                    continue
                common = sorted(set(values[ka]) & set(values[kb]))
                if not common:
                    continue
                ratios = [values[ka][r] / values[kb][r] for r in common]
                lo, hi = boot_median_ci(ratios)
                a_vals = [values[ka][r] for r in common]
                b_vals = [values[kb][r] for r in common]
                a_faster = sum(1 for x, y in zip(a_vals, b_vals) if x > y)
                b_faster = sum(1 for x, y in zip(a_vals, b_vals) if y > x)
                rows.append({
                    'pair_order': spec['order'],
                    'categories': ';'.join(sorted(spec['categories'])),
                    'A': a,
                    'B': b,
                    'A_round': ROUND_OF_LABEL.get(a, ''),
                    'B_round': ROUND_OF_LABEL.get(b, ''),
                    'layout': layout,
                    'layout_display': FMT_DISPLAY[layout],
                    'op': op,
                    'paired_rounds': len(common),
                    'ratio_median_raw': st.median(ratios),
                    'ratio_median': round(st.median(ratios), 6),
                    'ci_low': round(lo, 6),
                    'ci_high': round(hi, 6),
                    'A_mbps_median': round(st.median(a_vals), 3),
                    'B_mbps_median': round(st.median(b_vals), 3),
                    'A_faster_rounds': a_faster,
                    'B_faster_rounds': b_faster,
                    'ties': len(common) - a_faster - b_faster,
                })
    return rows


def write_csv(path, rows):
    fields = [
        'pair_order', 'categories', 'A', 'B', 'A_round', 'B_round', 'layout',
        'layout_display', 'op', 'paired_rounds', 'ratio_median', 'ci_low', 'ci_high',
        'A_mbps_median', 'B_mbps_median', 'A_faster_rounds', 'B_faster_rounds', 'ties',
    ]
    with open(path, 'w', encoding='utf-8', newline='') as f:
        w = csv.DictWriter(f, fieldnames=fields, extrasaction='ignore', lineterminator='\n')
        w.writeheader()
        for row in rows:
            w.writerow(row)


def md_ratio(row):
    return f"{row['ratio_median']:.3f}"


def md_ci(row):
    return f"[{row['ci_low']:.3f}, {row['ci_high']:.3f}]"


def md_mbps(x):
    return f'{x:.2f}'


def load_summary_rows(path):
    if not path.is_file():
        return []
    with open(path, encoding='utf-8-sig', newline='') as f:
        return list(csv.DictReader(f))


def main(argv=None):
    bench = Path(__file__).resolve().parents[2]
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--result-dir', default=str(bench / 'results' / 'master-all'))
    ap.add_argument('--out-csv', default='')
    ap.add_argument('--out-md', default='')
    ap.add_argument('--summary-csv', default='')
    args = ap.parse_args(argv)
    result_dir = Path(args.result_dir)
    out_csv = Path(args.out_csv) if args.out_csv else result_dir / 'pairwise_rounds.csv'
    out_md = Path(args.out_md) if args.out_md else bench / 'reports' / 'master-all-deltas.md'
    summary_csv = Path(args.summary_csv) if args.summary_csv else result_dir / 'summary.csv'
    if not (result_dir / 'raw_samples.csv').is_file():
        raise SystemExit(f"missing {result_dir / 'raw_samples.csv'}")
    values = load_samples(result_dir / 'raw_samples.csv')
    rows = compute_rows(values)
    write_csv(out_csv, rows)

    c99_rows = [r for r in rows if 'c99_lineage' in r['categories'].split(';')]
    traj_rows = [r for r in rows if 'trajectory' in r['categories'].split(';')]
    traj_declines = sorted([r for r in traj_rows if r['ratio_median_raw'] < 1.0],
                           key=lambda r: (r['ratio_median_raw'], r['pair_order'], r['layout'], r['op']))
    primary_traj = [r for r in traj_rows if r['A'] != 'r07_gw8' and r['B'] != 'r07_gw8']
    primary_declines = sorted([r for r in primary_traj if r['ratio_median_raw'] < 1.0],
                              key=lambda r: (r['ratio_median_raw'], r['pair_order'], r['layout'], r['op']))
    variant_declines = sorted([r for r in traj_rows if (r['A'] == 'r07_gw8' or r['B'] == 'r07_gw8') and r['ratio_median_raw'] < 1.0],
                              key=lambda r: (r['ratio_median_raw'], r['layout'], r['op']))
    traj_sig = [r for r in traj_declines if r['ci_high'] < 1.0]
    c99_declines = [r for r in c99_rows if r['ratio_median_raw'] < 1.0]
    c99_sig = [r for r in c99_declines if r['ci_high'] < 1.0]
    c99_remaining = [r for r in c99_declines if r['ci_high'] >= 1.0]

    L = []
    L.append('# qoi-next 全 14 轮同 run 配对对照（master-all）')
    L.append('')
    L.append(f"- 生成时间（UTC）：{datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ')}")
    L.append(f"- 数据源：`{result_dir / 'raw_samples.csv'}`（同一次 run，单 driver 调用）")
    L.append(f"- 配对明细：`{out_csv}`；主汇总表：`{result_dir / 'round_primary_table.csv'}`；相对 upstream 完整报告：`{bench / 'reports' / 'master-all.md'}`")
    L.append('')
    L.append('## 口径')
    L.append('')
    L.append('- **同 run 配对**：同一 `round` 内取 A 与 B 的 `mbps`，逐轮计算 `A/B`；`ratio_median` 为 7 个配对比值的中位数。')
    L.append('- **比值方向**：`A/B > 1` 表示 A 更快（A 的吞吐更高）；`< 1` 表示 B 更快。')
    L.append('- **95% CI**：对配对比值做 2000 次有放回重采样（固定 seed 20261229），对重采样中位数取 2.5%/97.5% percentile（线性插值，与 `analyze.py` 相同口径）。')
    L.append('- **更快轮数**：`A_faster_rounds` 为同一 round 内 A 的 MB/s 严格大于 B 的轮数；`B_faster_rounds` 反之；相等计入 `ties`。')
    L.append('- **中位 MB/s**：两列分别取 A、B 在共同 7 轮样本的 median MB/s。')
    L.append('- **布局范围**：只生成两个插件都真实支持（均出现在 `raw_samples.csv`）的布局×操作单元格，不把不支持布局的插件混入。')
    L.append('- **格式语义限制**：各轮码流格式与语法不同（R1–R8 为各自实验格式与头；R9 为 legacy QNRG/QNA9/QNY9；R10+ 为 QNC2，且 R11 起 flags 为 0x00/0x24/0x01/0x15），不是一个统一码流的等价压缩率对照；本表只做同布局、同操作的实现吞吐成本对照，`bpp` 差异不能与吞吐倍率混为一谈。')
    L.append('')
    L.append('## 结论摘要（由脚本按实测自动生成）')
    L.append('')
    if primary_declines:
        worst = primary_declines[0]
        L.append(f"- **主轨迹（相邻对比，不含 r07_gw8 变体）最大跌幅**：{worst['A']} → {worst['B']}（{worst['layout_display']} {worst['op']}），发生在第 {worst['A_round']} 轮（R{worst['B_round']}→R{worst['A_round']}）；A/B = {md_ratio(worst)}（95% CI {md_ci(worst)}），B 更快 {worst['B_faster_rounds']}/{worst['paired_rounds']} 轮、A 更快 {worst['A_faster_rounds']}/{worst['paired_rounds']} 轮；A median {md_mbps(worst['A_mbps_median'])} MB/s，B median {md_mbps(worst['B_mbps_median'])} MB/s。")
        if variant_declines and variant_declines[0]['ratio_median_raw'] < worst['ratio_median_raw']:
            v = variant_declines[0]
            L.append(f"- **r07_gw8 变体最大跌幅**：{v['A']} → {v['B']}（{v['layout_display']} {v['op']}），A/B = {md_ratio(v)}（95% CI {md_ci(v)}），B 更快 {v['B_faster_rounds']}/{v['paired_rounds']} 轮；A median {md_mbps(v['A_mbps_median'])} MB/s，B median {md_mbps(v['B_mbps_median'])} MB/s。GW8 的 green_transform 只作用于 RGB24，I420 路径与 W8 相同，因此该 I420 数值按同路径噪声理解。")
        L.append(f"- 主轨迹相邻对比共 {len(traj_rows)} 项（含 r07_gw8 的 4 个单元格）；其中 ratio_median < 1 的 {len(traj_declines)} 项，95% CI 上界 < 1.000 的显著回退 {len(traj_sig)} 项。完整逐项数值见下方轨迹表与 `pairwise_rounds.csv`。")
    else:
        L.append('- **主轨迹**：未出现 ratio_median < 1.000 的项（所有主轨迹相邻对比的中位倍率均 >= 1.000）。')
    if c99_declines:
        L.append(f"- **C99 谱系（r09→r14）**：6 组配对 × 4 布局 × 2 op 共 {len(c99_rows)} 项；ratio_median < 1 的 {len(c99_declines)} 项，其中 95% CI 上界 < 1.000 的显著回退 {len(c99_sig)} 项如下：")
        for r in c99_sig:
            L.append(f"  - {r['A']} → {r['B']}（{r['layout_display']} {r['op']}）：{md_ratio(r)}，95% CI {md_ci(r)}；B 更快 {r['B_faster_rounds']}/{r['paired_rounds']} 轮，A median {md_mbps(r['A_mbps_median'])} MB/s，B median {md_mbps(r['B_mbps_median'])} MB/s")
        if c99_remaining:
            L.append(f"- C99 谱系其余 {len(c99_remaining)} 项 ratio_median < 1 但 95% CI 包含 1.000，按本次 run 的配对 bootstrap 不判为显著回退；逐项数值见下表。")
    else:
        L.append('- **C99 谱系（r09→r14）**：未出现 ratio_median < 1.000 的项。')
    L.append('')
    L.append('## C99 谱系相邻/跨步对比（每个布局 enc/dec 分开）')
    L.append('')
    for layout in FMT_ORDER:
        lr = [r for r in c99_rows if r['layout'] == layout]
        if not lr:
            continue
        L.append(f'### {FMT_DISPLAY[layout]}')
        L.append('')
        L.append('| A | B | op | A median MB/s | B median MB/s | A/B ratio_median | 95% CI | A 更快轮数 | B 更快轮数 | 平局 |')
        L.append('|---|---|---|---:|---:|---:|---|---:|---:|---:|')
        for r in lr:
            L.append(f"| {r['A']} | {r['B']} | {r['op']} | {md_mbps(r['A_mbps_median'])} | {md_mbps(r['B_mbps_median'])} | {md_ratio(r)} | {md_ci(r)} | {r['A_faster_rounds']}/{r['paired_rounds']} | {r['B_faster_rounds']}/{r['paired_rounds']} | {r['ties']} |")
        L.append('')
    L.append('## 主实现轨迹相邻对比（共同支持布局；r07_gw8 单列）')
    L.append('')
    for layout in FMT_ORDER:
        lr = [r for r in traj_rows if r['layout'] == layout]
        if not lr:
            continue
        L.append(f'### {FMT_DISPLAY[layout]}')
        L.append('')
        L.append('| A | B | op | A median MB/s | B median MB/s | A/B ratio_median | 95% CI | A 更快轮数 | B 更快轮数 | 平局 |')
        L.append('|---|---|---|---:|---:|---:|---|---:|---:|---:|')
        for r in lr:
            L.append(f"| {r['A']} | {r['B']} | {r['op']} | {md_mbps(r['A_mbps_median'])} | {md_mbps(r['B_mbps_median'])} | {md_ratio(r)} | {md_ci(r)} | {r['A_faster_rounds']}/{r['paired_rounds']} | {r['B_faster_rounds']}/{r['paired_rounds']} | {r['ties']} |")
        L.append('')
    summary_rows = load_summary_rows(summary_csv)
    primary_rows = [r for r in summary_rows if r.get('plugin') and not r.get('baseline') == '1' and not r.get('plugin', '').startswith('upstream_')]
    L.append('## 每个主实现 vs 对应 upstream（来自 analyze.py 的 summary.csv）')
    L.append('')
    L.append('说明：该节由 `results/master-all/summary.csv` 读取（analyze.py 已按同一 run 配对计算，CI 口径同上）；完整表与扫码流/Bpp/CV 见 `reports/master-all.md`。')
    L.append('')
    L.append('| 插件 | 布局 | op | median MB/s | vs upstream | 95% CI | 更快轮数 | upstream |')
    L.append('|---|---|---|---:|---:|---|---:|---|')
    for r in primary_rows:
        ratio = r.get('ratio_median', '')
        ci = f"[{float(r['ratio_ci_low']):.3f}, {float(r['ratio_ci_high']):.3f}]" if r.get('ratio_ci_low') not in ('', None) else '—'
        ratio_txt = f"{float(ratio):.3f}×" if ratio not in ('', None) else '—'
        med = f"{float(r['median_mbps']):.2f}" if r.get('median_mbps') not in ('', None) else '—'
        fast = f"{r['faster_rounds']}/{r['paired_rounds']}" if r.get('faster_rounds') not in ('', None) else '—'
        L.append(f"| {r['plugin']} | {r['layout']} | {r['op']} | {med} | {ratio_txt} | {ci} | {fast} | {r['upstream_label']} |")
    L.append('')
    L.append('## 输出文件')
    L.append('')
    L.append(f"- `{out_csv}`")
    L.append(f"- `{out_md}`")
    L.append(f"- `{result_dir / 'round_primary_table.csv'}`")
    L.append(f"- `{result_dir / 'summary.csv'}`、`{bench / 'reports' / 'master-all.md'}`")
    L.append('')
    out_md.parent.mkdir(parents=True, exist_ok=True)
    out_md.write_text('\n'.join(L), encoding='utf-8')
    print(f'wrote {out_csv} ({len(rows)} rows)')
    print(f'wrote {out_md}')
    print(f'c99 rows={len(c99_rows)}, trajectory rows={len(traj_rows)}, trajectory declines={len(traj_declines)}, c99 declines={len(c99_declines)}, c99 significant declines={len(c99_sig)}')


if __name__ == '__main__':
    main()