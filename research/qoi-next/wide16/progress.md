# wide16 progress

- [x] 读取 bin/data/manifest.csv 与 README.md，确认 474 items / 1204 raw（6 布局 1139 raw + alpha 65）。
- [x] 确认 perf14 全部固定集均为 wide 清单子集（按 id），交集 raw SHA/bytes 全部一致。
- [x] 生成并校验 6 个布局清单 + perf14 交集/差集：1139 raw / 6,972,106,253 B，0 errors；7 对既有重复内容组；alpha 65 未纳入。
- [x] 构建 runner 与插件（gcc 16.2.1 WSL）；perf_driver 也构建于 ignored build-wide16。
- [x] 全量验证 6 个布局：2,278 codec 回环 0 失败；EX16 1,913,291,374 vs 上游 2,350,355,613（−18.596%），1,121 胜 / 0 平 / 18 负。
- [x] 独立重算 exp16 关键数字：14 个固定集全部吻合（all_match=true）；i420_full320 320/320 668,814,077 vs 782,840,259；rgba_full148 148/148 41,635,965 vs 54,569,269；rgb_full59 59/59；yuva_full119 111/119。
- [x] 短筛选计时（非最终，CPU5，3×50ms，min/max-per-provenance 样本）：完成；i420 23.80/10.25、yuva 8.48/3.90、rgb 59.39/19.39、rgba 20.37/9.25 instr/B（仅参考）。
- [x] REPORT.md 与 PLAN.md 更新；task-94 完成。

关键输出：results/wide_summary.json、results/recompute_exp16.json、results/perf14_overlap.json、results/manifest_summary.json、results/timing_screen_wide16.json、REPORT.md。
