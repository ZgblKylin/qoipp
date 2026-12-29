#!/usr/bin/env python3
"""Render markdown coverage tables from coverage_totals.json (fastpath15)."""
import json
from pathlib import Path
ROOT = Path(__file__).resolve().parents[4]
D = json.load(open(ROOT / 'research/qoi-next/fastpath15/results/coverage_totals.json'))
def row(name, keys):
    d = D[name]
    def f(k):
        v = d.get(k)
        if v is None: return '—'
        if isinstance(v, float): return ('%.1f' % v) if abs(v) >= 10 else ('%.3f' % v)
        return '{:,}'.format(v)
    return '| ' + name + ' | ' + ' | '.join(f(k) for k in keys) + ' |'
print('### RGB/RGBA（组=8像素；full 59/148, strat 12/32）')
print()
print('| 集 | 组数 | 组 repeat% | 组 up-only% | 字节 repeat% | 字节 up-only% | 跳过组% | 跳过字节% | qn_code 省% | run 数 | run≥2 组% | run max | 256 预冲刷 | COPY_UP run | GW% changed | 像素循环迭代省% |')
print('|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|')
for n in ['rgb_full59', 'rgb_strat', 'rgba_full148', 'rgba_strat']:
    print(row(n, ['groups', 'repeat_groups_pct', 'up_only_groups_pct', 'repeat_bytes_pct', 'up_only_bytes_pct', 'skipped_groups_pct', 'skipped_bytes_pct', 'qncode_saved_pct', 'run_count', 'run2plus_groups_pct', 'run_max', 'run_cap256', 'run_copyup', 'changed_gw_pct', 'skipped_pixelloop_pct']))
print()
print('### YUV（块=16样本；full 320/119, strat 25/32）')
print()
print('| 集 | 行数 | 常量行% | 上行% | 行包络样本% | 行常量段(≥2%) | 块数 | 完整零块% | 零块样本% | 零run | run≥2% | 零块在≥2run% | 在≥4run% | max零run | uu0 full% | uu0 tail% | C4 lp% | C4 pu% | gap8 选中% | gap pruned/ref% | 残差迭代省% |')
print('|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|')
for n in ['i420_full320', 'i420_strat', 'yuva_full119', 'yuva_strat']:
    print(row(n, ['rows_total', 'rows_const_pct', 'rows_up_pct', 'samples_envelope_pct', 'const_seg_ge2_pct', 'blocks', 'zero_blocks_pct_full', 'zero_samples_pct', 'zero_runs', 'zero_runs_ge2_pct', 'zero_blocks_ge2_pct', 'zero_blocks_ge4_pct', 'zero_runs_max', 'uu0_full_pct_upptr', 'uu0_tail_pct_upptr', 'c4_lp_pct', 'c4_pu_pct', 'sel_gap_pct' if False else 'sel_gap_left_pct', 'gap_pruned_pct_of_ref', 'residual_iter_skipped_pct']))
print()
print('### 预算/规则核对')
print()
print('| 集 | plan_lp | plan_pu | C4 lp | C4 pu | C4 有效上界% (扣C2-Y) | C2-Y 省 plan | C2-Y 省 gap | 零块省迭代 | C2-Y 省迭代 | 参考 gap 调用 | pruned gap 调用 | mismatch |')
print('|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|')
for n in ['i420_full320', 'i420_strat', 'yuva_full119', 'yuva_strat']:
    print(row(n, ['plan_lp', 'plan_pu', 'c4_lp', 'c4_pu', 'c4_eff_upper_pct_plans', 'skip_plan_c2y', 'skip_gap_c2y', 'skip_iter_zero', 'skip_iter_c2y', 'gap_ref_calls', 'gap_pruned_calls', 'mismatch_c4']))
