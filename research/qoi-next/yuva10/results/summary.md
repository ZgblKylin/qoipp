# YUVA10（QNA9 v2）45 项实际结果汇总

数据来源：[summary.csv](summary.csv)、[comparison.csv](comparison.csv)、[plane_stats.csv](plane_stats.csv)、[failure_analysis.csv](failure_analysis.csv)。所有字节均为实际编码/实际上游完整流字节（含头尾），非估算。

| 集合 | 项数 | 胜/平/负 | 实际 v2 总字节 | QOY4 实际 | 旧 YUVA9 实际 | review flags7 估算 | v2−估算 | v2≤旧YUVA9 |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| legacy15（旧15） | 15 | 8/0/7 | 913738 | 1291191 | 1086783 | 913738 | 0 | 15/15 |
| round8_alpha（3） | 3 | 3/0/0 | 4560583 | 6823870 | 4627646 | 4560583 | 0 | 3/3 |
| round9_holdout（新27） | 27 | 23/0/4 | 8869972 | 11618036 | 9244546 | 8869972 | 0 | 27/27 |
| 全部45 | 45 | 34/0/11 | 14344293 | 19733097 | 14958975 | 14344293 | 0 | 45/45 |

- r9a25：实际 **129168 B**，QOY4 **201684 B**，旧 YUVA9 **206364 B**，review 估算 129168 B，判定 win。
- 45/45 项实际字节等于 review-rate9 的 yuva_flags7 估算（逐项 actual_minus_estimate=0），并与旧 YUVA9 实际逐项比较 45/45 不大于；新 27 项 23 胜 4 负。
- 11 个失败项保留在 [failure_analysis.csv](failure_analysis.csv) / [failure_analysis.md](failure_analysis.md)，未删除或替换样本。

## 11 个失败项（actual − QOY4，B）

| 项 | Δ vs QOY4 | 分类 | YUV−QOY3 | A−(QOY4−QOY3) | 32+pad | A=0% | U==V 字节% | Y 块 bits 全透明/全不透明/混合 |
|---|---:|---|---:|---:|---:|---:|---:|---|
| real_icon_answer | 177 | A-dominant | -111.875 | 256.375 | 32.500 | 77.21% | 14.84% | 8.2 / 0.1 / 91.2% |
| real_icon_ignore | 736 | A-dominant | 288.875 | 415.125 | 32.000 | 78.65% | 11.63% | 8.3 / 0.0 / 91.2% |
| real_icon_ribbon | 3564 | A-dominant | 1637.125 | 1894.500 | 32.375 | 72.90% | 24.05% | 18.1 / 4.6 / 76.8% |
| real_icon_family | 6320 | YUV-dominant | 4150.250 | 2137.125 | 32.625 | 75.21% | 0.00% | 13.6 / 2.2 / 83.8% |
| syn_icon_antialiased | 5957 | YUV-dominant | 9433.500 | -3509.000 | 32.500 | 45.46% | 6.97% | 8.1 / 69.4 / 22.1% |
| syn_flat_transparent | 112 | constant-plane/row-flag overhead | 48.125 | 31.500 | 32.375 | 100.00% | 0.00% | 14.7 / 0.0 / 0.0% |
| syn_flat_semitransparent | 116 | constant-plane/row-flag overhead | 48.125 | 35.375 | 32.500 | 0.00% | 0.00% | 0.0 / 0.0 / 14.7% |
| r9a05 | 54 | YUV-dominant | 60.750 | -39.375 | 32.625 | 39.44% | 89.33% | 2.1 / 0.0 / 96.3% |
| r9a09 | 26 | YUV-dominant | 37.750 | -44.250 | 32.500 | 37.11% | 81.33% | 3.1 / 0.0 / 95.5% |
| r9a10 | 20 | YUV-dominant | 21.750 | -34.375 | 32.625 | 40.11% | 75.11% | 1.3 / 0.0 / 97.6% |
| r9a13 | 536 | A-dominant | -1211.000 | 1714.125 | 32.875 | 82.09% | 100.00% | 31.5 / 3.2 / 64.4% |

说明：YUV−QOY3 = (Y+U+V) bits/8 − QOY3实际字节；A−(QOY4−QOY3) = A平面精确bits/8 − QOY4与QOY3实际字节差，后者含联合编码的边际影响，只作诊断不能当成纯 A 成本。两者之和加 32+pad/8 恰好等于 Δ vs QOY4。
