#!/usr/bin/env python3
"""从 master-all/summary.csv 生成每轮主实现 × 布局 × op 的精简汇总表。

输出 results/master-all/round_primary_table.csv。每一行含：轮次、label、角色、
布局、op、median MB/s、vs upstream 倍率与 95% CI、bpp、instr/B、cycles/B。
第 7 轮包含 r07_w8（primary）与 r07_gw8（variant）；第 8 轮为 r08_rgb8 /
r08_yuv8 两个布局专用 primary。
"""
import argparse
import csv
from pathlib import Path

FMT_ORDER = ['rgb24', 'rgba32', 'i420', 'yuva420p']
OP_ORDER = ['encode', 'decode']
PRIMARY = [
    (1, 'r01_proto', 'primary'),
    (2, 'r02_tiers_full', 'primary'),
    (3, 'r03_lean_tiers', 'primary'),
    (4, 'r04_lean_hot', 'primary'),
    (5, 'r05_alpha', 'primary'),
    (6, 'r06_integrate_alpha', 'primary'),
    (7, 'r07_w8', 'primary'),
    (7, 'r07_gw8', 'variant'),
    (8, 'r08_rgb8', 'primary'),
    (8, 'r08_yuv8', 'primary'),
    (9, 'r09_c99ref', 'primary'),
    (10, 'r10_c99ref10', 'primary'),
    (11, 'r11_c99ref11', 'primary'),
    (12, 'r12_c99ref12', 'primary'),
    (13, 'r13_copy799', 'primary'),
    (14, 'r14_c99ref14', 'primary'),
]


def main(argv=None):
    bench = Path(__file__).resolve().parents[2]
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--result-dir', default=str(bench / 'results' / 'master-all'))
    ap.add_argument('--out-csv', default='')
    args = ap.parse_args(argv)
    result_dir = Path(args.result_dir)
    out_csv = Path(args.out_csv) if args.out_csv else result_dir / 'round_primary_table.csv'
    summary_csv = result_dir / 'summary.csv'
    if not summary_csv.is_file():
        raise SystemExit(f'missing {summary_csv}')
    with open(summary_csv, encoding='utf-8-sig', newline='') as f:
        rows = list(csv.DictReader(f))
    by_key = {(r['plugin'], r['layout'], r['op']): r for r in rows}
    exact_round = {(round_no, label, role): idx for idx, (round_no, label, role) in enumerate(PRIMARY)}
    out_rows = []
    for round_no, label, role in PRIMARY:
        for layout in FMT_ORDER:
            for op in OP_ORDER:
                r = by_key.get((label, layout, op))
                if r is None:
                    continue
                out_rows.append({
                    'round': round_no,
                    'label': label,
                    'role': role,
                    'plugin_name': r.get('plugin_name', ''),
                    'layout': layout,
                    'op': op,
                    'median_mbps': r.get('median_mbps', ''),
                    'vs_upstream_ratio_median': r.get('ratio_median', ''),
                    'vs_upstream_ci_low': r.get('ratio_ci_low', ''),
                    'vs_upstream_ci_high': r.get('ratio_ci_high', ''),
                    'vs_upstream_faster_rounds': r.get('faster_rounds', ''),
                    'paired_rounds': r.get('paired_rounds', ''),
                    'bpp': r.get('bpp', ''),
                    'median_instr_per_byte': r.get('median_instr_per_byte', ''),
                    'median_cycles_per_byte': r.get('median_cycles_per_byte', ''),
                    'upstream_label': r.get('upstream_label', ''),
                })
    expected_labels = {label for _, label, _ in PRIMARY}
    missing = sorted(expected_labels - {r['label'] for r in out_rows})
    if missing:
        raise SystemExit(f'missing primary labels in summary.csv: {missing}')
    fields = [
        'round', 'label', 'role', 'plugin_name', 'layout', 'op', 'median_mbps',
        'vs_upstream_ratio_median', 'vs_upstream_ci_low', 'vs_upstream_ci_high',
        'vs_upstream_faster_rounds', 'paired_rounds', 'bpp',
        'median_instr_per_byte', 'median_cycles_per_byte', 'upstream_label',
    ]
    with open(out_csv, 'w', encoding='utf-8', newline='') as f:
        w = csv.DictWriter(f, fieldnames=fields, extrasaction='ignore', lineterminator='\n')
        w.writeheader()
        for row in out_rows:
            w.writerow(row)
    print(f'wrote {out_csv} ({len(out_rows)} rows)')


if __name__ == '__main__':
    main()