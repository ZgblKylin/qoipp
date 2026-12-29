# qoi-next 全 14 轮同 run 配对对照（master-all）

- 生成时间（UTC）：2026-12-28T18:46:49Z
- 数据源：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/master-all/raw_samples.csv`（同一次 run，单 driver 调用）
- 配对明细：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/master-all/pairwise_rounds.csv`；主汇总表：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/master-all/round_primary_table.csv`；相对 upstream 完整报告：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/reports/master-all.md`

## 口径

- **同 run 配对**：同一 `round` 内取 A 与 B 的 `mbps`，逐轮计算 `A/B`；`ratio_median` 为 7 个配对比值的中位数。
- **比值方向**：`A/B > 1` 表示 A 更快（A 的吞吐更高）；`< 1` 表示 B 更快。
- **95% CI**：对配对比值做 2000 次有放回重采样（固定 seed 20261229），对重采样中位数取 2.5%/97.5% percentile（线性插值，与 `analyze.py` 相同口径）。
- **更快轮数**：`A_faster_rounds` 为同一 round 内 A 的 MB/s 严格大于 B 的轮数；`B_faster_rounds` 反之；相等计入 `ties`。
- **中位 MB/s**：两列分别取 A、B 在共同 7 轮样本的 median MB/s。
- **布局范围**：只生成两个插件都真实支持（均出现在 `raw_samples.csv`）的布局×操作单元格，不把不支持布局的插件混入。
- **格式语义限制**：各轮码流格式与语法不同（R1–R8 为各自实验格式与头；R9 为 legacy QNRG/QNA9/QNY9；R10+ 为 QNC2，且 R11 起 flags 为 0x00/0x24/0x01/0x15），不是一个统一码流的等价压缩率对照；本表只做同布局、同操作的实现吞吐成本对照，`bpp` 差异不能与吞吐倍率混为一谈。

## 结论摘要（由脚本按实测自动生成）

- **主轨迹（相邻对比，不含 r07_gw8 变体）最大跌幅**：r07_w8 → r06_integrate_alpha（I420 encode），发生在第 7 轮（R6→R7）；A/B = 0.101（95% CI [0.093, 0.105]），B 更快 7/7 轮、A 更快 0/7 轮；A median 140.89 MB/s，B median 1396.27 MB/s。
- **r07_gw8 变体最大跌幅**：r07_gw8 → r06_integrate_alpha（I420 encode），A/B = 0.101（95% CI [0.095, 0.106]），B 更快 7/7 轮；A median 138.39 MB/s，B median 1396.27 MB/s。GW8 的 green_transform 只作用于 RGB24，I420 路径与 W8 相同，因此该 I420 数值按同路径噪声理解。
- 主轨迹相邻对比共 80 项（含 r07_gw8 的 4 个单元格）；其中 ratio_median < 1 的 43 项，95% CI 上界 < 1.000 的显著回退 23 项。完整逐项数值见下方轨迹表与 `pairwise_rounds.csv`。
- **C99 谱系（r09→r14）**：6 组配对 × 4 布局 × 2 op 共 48 项；ratio_median < 1 的 22 项，其中 95% CI 上界 < 1.000 的显著回退 8 项如下：
  - r10_c99ref10 → r09_c99ref（RGB24 encode）：0.855，95% CI [0.771, 0.865]；B 更快 7/7 轮，A median 95.17 MB/s，B median 111.20 MB/s
  - r10_c99ref10 → r09_c99ref（RGBA32 decode）：0.812，95% CI [0.690, 0.940]；B 更快 7/7 轮，A median 431.92 MB/s，B median 570.02 MB/s
  - r10_c99ref10 → r09_c99ref（I420 decode）：0.877，95% CI [0.807, 0.942]；B 更快 7/7 轮，A median 58.49 MB/s，B median 64.57 MB/s
  - r11_c99ref11 → r10_c99ref10（I420 encode）：0.794，95% CI [0.731, 0.841]；B 更快 7/7 轮，A median 44.28 MB/s，B median 57.38 MB/s
  - r11_c99ref11 → r10_c99ref10（YUVA420P encode）：0.786，95% CI [0.740, 0.866]；B 更快 7/7 轮，A median 242.19 MB/s，B median 312.29 MB/s
  - r12_c99ref12 → r11_c99ref11（RGB24 encode）：0.957，95% CI [0.874, 0.995]；B 更快 6/7 轮，A median 95.40 MB/s，B median 97.08 MB/s
  - r13_copy799 → r12_c99ref12（I420 decode）：0.894，95% CI [0.827, 0.971]；B 更快 7/7 轮，A median 62.46 MB/s，B median 68.37 MB/s
  - r13_copy799 → r12_c99ref12（YUVA420P decode）：0.876，95% CI [0.827, 0.961]；B 更快 7/7 轮，A median 530.60 MB/s，B median 589.58 MB/s
- C99 谱系其余 14 项 ratio_median < 1 但 95% CI 包含 1.000，按本次 run 的配对 bootstrap 不判为显著回退；逐项数值见下表。

## C99 谱系相邻/跨步对比（每个布局 enc/dec 分开）

### RGB24

| A | B | op | A median MB/s | B median MB/s | A/B ratio_median | 95% CI | A 更快轮数 | B 更快轮数 | 平局 |
|---|---|---|---:|---:|---:|---|---:|---:|---:|
| r10_c99ref10 | r09_c99ref | encode | 95.17 | 111.20 | 0.855 | [0.771, 0.865] | 0/7 | 7/7 | 0 |
| r10_c99ref10 | r09_c99ref | decode | 133.84 | 142.38 | 0.938 | [0.864, 1.263] | 2/7 | 5/7 | 0 |
| r11_c99ref11 | r10_c99ref10 | encode | 97.08 | 95.17 | 1.053 | [0.978, 1.096] | 5/7 | 2/7 | 0 |
| r11_c99ref11 | r10_c99ref10 | decode | 128.01 | 133.84 | 0.975 | [0.796, 1.084] | 3/7 | 4/7 | 0 |
| r12_c99ref12 | r11_c99ref11 | encode | 95.40 | 97.08 | 0.957 | [0.874, 0.995] | 1/7 | 6/7 | 0 |
| r12_c99ref12 | r11_c99ref11 | decode | 129.88 | 128.01 | 1.081 | [1.015, 1.163] | 6/7 | 1/7 | 0 |
| r13_copy799 | r12_c99ref12 | encode | 96.17 | 95.40 | 1.031 | [0.961, 1.058] | 5/7 | 2/7 | 0 |
| r13_copy799 | r12_c99ref12 | decode | 129.57 | 129.88 | 0.990 | [0.932, 1.043] | 2/7 | 5/7 | 0 |
| r14_c99ref14 | r13_copy799 | encode | 92.70 | 96.17 | 0.976 | [0.943, 1.021] | 3/7 | 4/7 | 0 |
| r14_c99ref14 | r13_copy799 | decode | 135.90 | 129.57 | 1.048 | [0.951, 1.128] | 5/7 | 2/7 | 0 |
| r14_c99ref14 | r12_c99ref12 | encode | 92.70 | 95.40 | 1.019 | [0.942, 1.103] | 4/7 | 3/7 | 0 |
| r14_c99ref14 | r12_c99ref12 | decode | 135.90 | 129.88 | 1.061 | [0.977, 1.110] | 5/7 | 2/7 | 0 |

### RGBA32

| A | B | op | A median MB/s | B median MB/s | A/B ratio_median | 95% CI | A 更快轮数 | B 更快轮数 | 平局 |
|---|---|---|---:|---:|---:|---|---:|---:|---:|
| r10_c99ref10 | r09_c99ref | encode | 281.82 | 275.98 | 1.012 | [0.830, 1.101] | 5/7 | 2/7 | 0 |
| r10_c99ref10 | r09_c99ref | decode | 431.92 | 570.02 | 0.812 | [0.690, 0.940] | 0/7 | 7/7 | 0 |
| r11_c99ref11 | r10_c99ref10 | encode | 297.70 | 281.82 | 1.070 | [1.025, 1.120] | 6/7 | 1/7 | 0 |
| r11_c99ref11 | r10_c99ref10 | decode | 551.89 | 431.92 | 1.208 | [1.128, 1.370] | 7/7 | 0/7 | 0 |
| r12_c99ref12 | r11_c99ref11 | encode | 302.15 | 297.70 | 1.069 | [0.986, 1.093] | 5/7 | 2/7 | 0 |
| r12_c99ref12 | r11_c99ref11 | decode | 543.48 | 551.89 | 0.945 | [0.734, 1.161] | 3/7 | 4/7 | 0 |
| r13_copy799 | r12_c99ref12 | encode | 298.05 | 302.15 | 1.007 | [0.975, 1.018] | 4/7 | 3/7 | 0 |
| r13_copy799 | r12_c99ref12 | decode | 516.19 | 543.48 | 0.950 | [0.847, 1.188] | 3/7 | 4/7 | 0 |
| r14_c99ref14 | r13_copy799 | encode | 303.11 | 298.05 | 0.984 | [0.972, 1.004] | 2/7 | 5/7 | 0 |
| r14_c99ref14 | r13_copy799 | decode | 573.26 | 516.19 | 1.111 | [1.039, 1.135] | 6/7 | 1/7 | 0 |
| r14_c99ref14 | r12_c99ref12 | encode | 303.11 | 302.15 | 0.980 | [0.960, 1.019] | 2/7 | 5/7 | 0 |
| r14_c99ref14 | r12_c99ref12 | decode | 573.26 | 543.48 | 1.078 | [1.029, 1.320] | 6/7 | 1/7 | 0 |

### I420

| A | B | op | A median MB/s | B median MB/s | A/B ratio_median | 95% CI | A 更快轮数 | B 更快轮数 | 平局 |
|---|---|---|---:|---:|---:|---|---:|---:|---:|
| r10_c99ref10 | r09_c99ref | encode | 57.38 | 61.18 | 0.953 | [0.903, 1.032] | 2/7 | 5/7 | 0 |
| r10_c99ref10 | r09_c99ref | decode | 58.49 | 64.57 | 0.877 | [0.807, 0.942] | 0/7 | 7/7 | 0 |
| r11_c99ref11 | r10_c99ref10 | encode | 44.28 | 57.38 | 0.794 | [0.731, 0.841] | 0/7 | 7/7 | 0 |
| r11_c99ref11 | r10_c99ref10 | decode | 61.35 | 58.49 | 1.040 | [1.001, 1.109] | 6/7 | 1/7 | 0 |
| r12_c99ref12 | r11_c99ref11 | encode | 55.96 | 44.28 | 1.264 | [1.153, 1.338] | 7/7 | 0/7 | 0 |
| r12_c99ref12 | r11_c99ref11 | decode | 68.37 | 61.35 | 1.142 | [1.071, 1.163] | 7/7 | 0/7 | 0 |
| r13_copy799 | r12_c99ref12 | encode | 57.27 | 55.96 | 1.030 | [0.968, 1.034] | 5/7 | 2/7 | 0 |
| r13_copy799 | r12_c99ref12 | decode | 62.46 | 68.37 | 0.894 | [0.827, 0.971] | 0/7 | 7/7 | 0 |
| r14_c99ref14 | r13_copy799 | encode | 55.23 | 57.27 | 0.959 | [0.857, 1.048] | 3/7 | 4/7 | 0 |
| r14_c99ref14 | r13_copy799 | decode | 90.89 | 62.46 | 1.510 | [1.319, 1.548] | 7/7 | 0/7 | 0 |
| r14_c99ref14 | r12_c99ref12 | encode | 55.23 | 55.96 | 0.929 | [0.879, 1.048] | 3/7 | 4/7 | 0 |
| r14_c99ref14 | r12_c99ref12 | decode | 90.89 | 68.37 | 1.281 | [1.184, 1.417] | 7/7 | 0/7 | 0 |

### YUVA420P

| A | B | op | A median MB/s | B median MB/s | A/B ratio_median | 95% CI | A 更快轮数 | B 更快轮数 | 平局 |
|---|---|---|---:|---:|---:|---|---:|---:|---:|
| r10_c99ref10 | r09_c99ref | encode | 312.29 | 249.55 | 1.249 | [1.105, 1.411] | 7/7 | 0/7 | 0 |
| r10_c99ref10 | r09_c99ref | decode | 482.79 | 399.26 | 1.087 | [1.050, 1.273] | 6/7 | 1/7 | 0 |
| r11_c99ref11 | r10_c99ref10 | encode | 242.19 | 312.29 | 0.786 | [0.740, 0.866] | 0/7 | 7/7 | 0 |
| r11_c99ref11 | r10_c99ref10 | decode | 543.94 | 482.79 | 1.137 | [1.110, 1.179] | 7/7 | 0/7 | 0 |
| r12_c99ref12 | r11_c99ref11 | encode | 262.04 | 242.19 | 1.082 | [0.994, 1.114] | 5/7 | 2/7 | 0 |
| r12_c99ref12 | r11_c99ref11 | decode | 589.58 | 543.94 | 1.071 | [1.039, 1.167] | 6/7 | 1/7 | 0 |
| r13_copy799 | r12_c99ref12 | encode | 251.10 | 262.04 | 0.968 | [0.920, 1.049] | 3/7 | 4/7 | 0 |
| r13_copy799 | r12_c99ref12 | decode | 530.60 | 589.58 | 0.876 | [0.827, 0.961] | 0/7 | 7/7 | 0 |
| r14_c99ref14 | r13_copy799 | encode | 256.29 | 251.10 | 0.927 | [0.897, 1.025] | 2/7 | 5/7 | 0 |
| r14_c99ref14 | r13_copy799 | decode | 768.78 | 530.60 | 1.425 | [1.374, 1.515] | 7/7 | 0/7 | 0 |
| r14_c99ref14 | r12_c99ref12 | encode | 256.29 | 262.04 | 0.942 | [0.857, 1.088] | 2/7 | 5/7 | 0 |
| r14_c99ref14 | r12_c99ref12 | decode | 768.78 | 589.58 | 1.297 | [1.221, 1.352] | 7/7 | 0/7 | 0 |

## 主实现轨迹相邻对比（共同支持布局；r07_gw8 单列）

### RGB24

| A | B | op | A median MB/s | B median MB/s | A/B ratio_median | 95% CI | A 更快轮数 | B 更快轮数 | 平局 |
|---|---|---|---:|---:|---:|---|---:|---:|---:|
| r10_c99ref10 | r09_c99ref | encode | 95.17 | 111.20 | 0.855 | [0.771, 0.865] | 0/7 | 7/7 | 0 |
| r10_c99ref10 | r09_c99ref | decode | 133.84 | 142.38 | 0.938 | [0.864, 1.263] | 2/7 | 5/7 | 0 |
| r11_c99ref11 | r10_c99ref10 | encode | 97.08 | 95.17 | 1.053 | [0.978, 1.096] | 5/7 | 2/7 | 0 |
| r11_c99ref11 | r10_c99ref10 | decode | 128.01 | 133.84 | 0.975 | [0.796, 1.084] | 3/7 | 4/7 | 0 |
| r12_c99ref12 | r11_c99ref11 | encode | 95.40 | 97.08 | 0.957 | [0.874, 0.995] | 1/7 | 6/7 | 0 |
| r12_c99ref12 | r11_c99ref11 | decode | 129.88 | 128.01 | 1.081 | [1.015, 1.163] | 6/7 | 1/7 | 0 |
| r13_copy799 | r12_c99ref12 | encode | 96.17 | 95.40 | 1.031 | [0.961, 1.058] | 5/7 | 2/7 | 0 |
| r13_copy799 | r12_c99ref12 | decode | 129.57 | 129.88 | 0.990 | [0.932, 1.043] | 2/7 | 5/7 | 0 |
| r14_c99ref14 | r13_copy799 | encode | 92.70 | 96.17 | 0.976 | [0.943, 1.021] | 3/7 | 4/7 | 0 |
| r14_c99ref14 | r13_copy799 | decode | 135.90 | 129.57 | 1.048 | [0.951, 1.128] | 5/7 | 2/7 | 0 |
| r02_tiers_full | r01_proto | encode | 782.36 | 135.68 | 5.899 | [5.667, 6.020] | 7/7 | 0/7 | 0 |
| r02_tiers_full | r01_proto | decode | 636.60 | 166.81 | 3.903 | [3.230, 4.073] | 7/7 | 0/7 | 0 |
| r03_lean_tiers | r02_tiers_full | encode | 1324.95 | 782.36 | 1.705 | [1.456, 1.852] | 7/7 | 0/7 | 0 |
| r03_lean_tiers | r02_tiers_full | decode | 893.76 | 636.60 | 1.414 | [1.349, 1.607] | 7/7 | 0/7 | 0 |
| r04_lean_hot | r03_lean_tiers | encode | 1356.38 | 1324.95 | 1.038 | [1.004, 1.117] | 6/7 | 1/7 | 0 |
| r04_lean_hot | r03_lean_tiers | decode | 903.76 | 893.76 | 0.992 | [0.879, 1.128] | 2/7 | 5/7 | 0 |
| r05_alpha | r04_lean_hot | encode | 1251.47 | 1356.38 | 0.956 | [0.845, 0.999] | 1/7 | 6/7 | 0 |
| r05_alpha | r04_lean_hot | decode | 927.62 | 903.76 | 0.970 | [0.940, 1.070] | 2/7 | 5/7 | 0 |
| r06_integrate_alpha | r05_alpha | encode | 1343.28 | 1251.47 | 1.062 | [0.988, 1.127] | 5/7 | 2/7 | 0 |
| r06_integrate_alpha | r05_alpha | decode | 1032.32 | 927.62 | 1.121 | [1.068, 1.159] | 7/7 | 0/7 | 0 |
| r07_w8 | r06_integrate_alpha | encode | 145.71 | 1343.28 | 0.105 | [0.101, 0.110] | 0/7 | 7/7 | 0 |
| r07_w8 | r06_integrate_alpha | decode | 150.26 | 1032.32 | 0.145 | [0.136, 0.157] | 0/7 | 7/7 | 0 |
| r07_gw8 | r06_integrate_alpha | encode | 150.03 | 1343.28 | 0.114 | [0.111, 0.121] | 0/7 | 7/7 | 0 |
| r07_gw8 | r06_integrate_alpha | decode | 158.38 | 1032.32 | 0.159 | [0.146, 0.167] | 0/7 | 7/7 | 0 |
| r08_rgb8 | r07_w8 | encode | 128.92 | 145.71 | 0.885 | [0.817, 1.154] | 2/7 | 5/7 | 0 |
| r08_rgb8 | r07_w8 | decode | 205.86 | 150.26 | 1.366 | [1.312, 1.470] | 7/7 | 0/7 | 0 |
| r09_c99ref | r08_rgb8 | encode | 111.20 | 128.92 | 0.863 | [0.755, 0.938] | 0/7 | 7/7 | 0 |
| r09_c99ref | r08_rgb8 | decode | 142.38 | 205.86 | 0.683 | [0.594, 0.738] | 0/7 | 7/7 | 0 |

### RGBA32

| A | B | op | A median MB/s | B median MB/s | A/B ratio_median | 95% CI | A 更快轮数 | B 更快轮数 | 平局 |
|---|---|---|---:|---:|---:|---|---:|---:|---:|
| r10_c99ref10 | r09_c99ref | encode | 281.82 | 275.98 | 1.012 | [0.830, 1.101] | 5/7 | 2/7 | 0 |
| r10_c99ref10 | r09_c99ref | decode | 431.92 | 570.02 | 0.812 | [0.690, 0.940] | 0/7 | 7/7 | 0 |
| r11_c99ref11 | r10_c99ref10 | encode | 297.70 | 281.82 | 1.070 | [1.025, 1.120] | 6/7 | 1/7 | 0 |
| r11_c99ref11 | r10_c99ref10 | decode | 551.89 | 431.92 | 1.208 | [1.128, 1.370] | 7/7 | 0/7 | 0 |
| r12_c99ref12 | r11_c99ref11 | encode | 302.15 | 297.70 | 1.069 | [0.986, 1.093] | 5/7 | 2/7 | 0 |
| r12_c99ref12 | r11_c99ref11 | decode | 543.48 | 551.89 | 0.945 | [0.734, 1.161] | 3/7 | 4/7 | 0 |
| r13_copy799 | r12_c99ref12 | encode | 298.05 | 302.15 | 1.007 | [0.975, 1.018] | 4/7 | 3/7 | 0 |
| r13_copy799 | r12_c99ref12 | decode | 516.19 | 543.48 | 0.950 | [0.847, 1.188] | 3/7 | 4/7 | 0 |
| r14_c99ref14 | r13_copy799 | encode | 303.11 | 298.05 | 0.984 | [0.972, 1.004] | 2/7 | 5/7 | 0 |
| r14_c99ref14 | r13_copy799 | decode | 573.26 | 516.19 | 1.111 | [1.039, 1.135] | 6/7 | 1/7 | 0 |
| r06_integrate_alpha | r05_alpha | encode | 3534.96 | 3774.64 | 0.934 | [0.845, 1.032] | 2/7 | 5/7 | 0 |
| r06_integrate_alpha | r05_alpha | decode | 3662.64 | 3802.37 | 0.936 | [0.859, 0.998] | 1/7 | 6/7 | 0 |

### I420

| A | B | op | A median MB/s | B median MB/s | A/B ratio_median | 95% CI | A 更快轮数 | B 更快轮数 | 平局 |
|---|---|---|---:|---:|---:|---|---:|---:|---:|
| r10_c99ref10 | r09_c99ref | encode | 57.38 | 61.18 | 0.953 | [0.903, 1.032] | 2/7 | 5/7 | 0 |
| r10_c99ref10 | r09_c99ref | decode | 58.49 | 64.57 | 0.877 | [0.807, 0.942] | 0/7 | 7/7 | 0 |
| r11_c99ref11 | r10_c99ref10 | encode | 44.28 | 57.38 | 0.794 | [0.731, 0.841] | 0/7 | 7/7 | 0 |
| r11_c99ref11 | r10_c99ref10 | decode | 61.35 | 58.49 | 1.040 | [1.001, 1.109] | 6/7 | 1/7 | 0 |
| r12_c99ref12 | r11_c99ref11 | encode | 55.96 | 44.28 | 1.264 | [1.153, 1.338] | 7/7 | 0/7 | 0 |
| r12_c99ref12 | r11_c99ref11 | decode | 68.37 | 61.35 | 1.142 | [1.071, 1.163] | 7/7 | 0/7 | 0 |
| r13_copy799 | r12_c99ref12 | encode | 57.27 | 55.96 | 1.030 | [0.968, 1.034] | 5/7 | 2/7 | 0 |
| r13_copy799 | r12_c99ref12 | decode | 62.46 | 68.37 | 0.894 | [0.827, 0.971] | 0/7 | 7/7 | 0 |
| r14_c99ref14 | r13_copy799 | encode | 55.23 | 57.27 | 0.959 | [0.857, 1.048] | 3/7 | 4/7 | 0 |
| r14_c99ref14 | r13_copy799 | decode | 90.89 | 62.46 | 1.510 | [1.319, 1.548] | 7/7 | 0/7 | 0 |
| r02_tiers_full | r01_proto | encode | 862.32 | 105.38 | 7.648 | [7.399, 8.621] | 7/7 | 0/7 | 0 |
| r02_tiers_full | r01_proto | decode | 583.43 | 179.70 | 3.278 | [3.155, 3.437] | 7/7 | 0/7 | 0 |
| r03_lean_tiers | r02_tiers_full | encode | 1459.41 | 862.32 | 1.692 | [1.517, 1.745] | 7/7 | 0/7 | 0 |
| r03_lean_tiers | r02_tiers_full | decode | 805.80 | 583.43 | 1.426 | [1.132, 1.580] | 7/7 | 0/7 | 0 |
| r04_lean_hot | r03_lean_tiers | encode | 1439.55 | 1459.41 | 0.966 | [0.915, 1.114] | 3/7 | 4/7 | 0 |
| r04_lean_hot | r03_lean_tiers | decode | 1013.23 | 805.80 | 1.214 | [1.111, 1.409] | 6/7 | 1/7 | 0 |
| r05_alpha | r04_lean_hot | encode | 1463.85 | 1439.55 | 1.029 | [0.962, 1.096] | 4/7 | 3/7 | 0 |
| r05_alpha | r04_lean_hot | decode | 918.72 | 1013.23 | 0.955 | [0.903, 1.008] | 3/7 | 4/7 | 0 |
| r06_integrate_alpha | r05_alpha | encode | 1396.27 | 1463.85 | 0.922 | [0.893, 1.088] | 2/7 | 5/7 | 0 |
| r06_integrate_alpha | r05_alpha | decode | 871.56 | 918.72 | 0.964 | [0.892, 1.005] | 2/7 | 5/7 | 0 |
| r07_w8 | r06_integrate_alpha | encode | 140.89 | 1396.27 | 0.101 | [0.093, 0.105] | 0/7 | 7/7 | 0 |
| r07_w8 | r06_integrate_alpha | decode | 139.35 | 871.56 | 0.152 | [0.146, 0.169] | 0/7 | 7/7 | 0 |
| r07_gw8 | r06_integrate_alpha | encode | 138.39 | 1396.27 | 0.101 | [0.095, 0.106] | 0/7 | 7/7 | 0 |
| r07_gw8 | r06_integrate_alpha | decode | 139.57 | 871.56 | 0.157 | [0.154, 0.172] | 0/7 | 7/7 | 0 |
| r08_yuv8 | r07_w8 | encode | 59.56 | 140.89 | 0.418 | [0.379, 0.494] | 0/7 | 7/7 | 0 |
| r08_yuv8 | r07_w8 | decode | 107.56 | 139.35 | 0.748 | [0.688, 0.831] | 0/7 | 7/7 | 0 |
| r09_c99ref | r08_yuv8 | encode | 61.18 | 59.56 | 1.018 | [0.989, 1.075] | 4/7 | 3/7 | 0 |
| r09_c99ref | r08_yuv8 | decode | 64.57 | 107.56 | 0.643 | [0.570, 0.673] | 0/7 | 7/7 | 0 |

### YUVA420P

| A | B | op | A median MB/s | B median MB/s | A/B ratio_median | 95% CI | A 更快轮数 | B 更快轮数 | 平局 |
|---|---|---|---:|---:|---:|---|---:|---:|---:|
| r10_c99ref10 | r09_c99ref | encode | 312.29 | 249.55 | 1.249 | [1.105, 1.411] | 7/7 | 0/7 | 0 |
| r10_c99ref10 | r09_c99ref | decode | 482.79 | 399.26 | 1.087 | [1.050, 1.273] | 6/7 | 1/7 | 0 |
| r11_c99ref11 | r10_c99ref10 | encode | 242.19 | 312.29 | 0.786 | [0.740, 0.866] | 0/7 | 7/7 | 0 |
| r11_c99ref11 | r10_c99ref10 | decode | 543.94 | 482.79 | 1.137 | [1.110, 1.179] | 7/7 | 0/7 | 0 |
| r12_c99ref12 | r11_c99ref11 | encode | 262.04 | 242.19 | 1.082 | [0.994, 1.114] | 5/7 | 2/7 | 0 |
| r12_c99ref12 | r11_c99ref11 | decode | 589.58 | 543.94 | 1.071 | [1.039, 1.167] | 6/7 | 1/7 | 0 |
| r13_copy799 | r12_c99ref12 | encode | 251.10 | 262.04 | 0.968 | [0.920, 1.049] | 3/7 | 4/7 | 0 |
| r13_copy799 | r12_c99ref12 | decode | 530.60 | 589.58 | 0.876 | [0.827, 0.961] | 0/7 | 7/7 | 0 |
| r14_c99ref14 | r13_copy799 | encode | 256.29 | 251.10 | 0.927 | [0.897, 1.025] | 2/7 | 5/7 | 0 |
| r14_c99ref14 | r13_copy799 | decode | 768.78 | 530.60 | 1.425 | [1.374, 1.515] | 7/7 | 0/7 | 0 |
| r06_integrate_alpha | r05_alpha | encode | 3527.20 | 3497.02 | 1.049 | [0.894, 1.188] | 4/7 | 3/7 | 0 |
| r06_integrate_alpha | r05_alpha | decode | 3206.29 | 3374.59 | 0.961 | [0.885, 1.056] | 2/7 | 5/7 | 0 |

## 每个主实现 vs 对应 upstream（来自 analyze.py 的 summary.csv）

说明：该节由 `results/master-all/summary.csv` 读取（analyze.py 已按同一 run 配对计算，CI 口径同上）；完整表与扫码流/Bpp/CV 见 `reports/master-all.md`。

| 插件 | 布局 | op | median MB/s | vs upstream | 95% CI | 更快轮数 | upstream |
|---|---|---|---:|---:|---|---:|---|
| r01_proto | rgb24 | encode | 135.68 | 0.315× | [0.311, 0.327] | 0/7 | upstream_qoi |
| r02_tiers_full | rgb24 | encode | 782.36 | 1.865× | [1.617, 1.979] | 7/7 | upstream_qoi |
| r03_lean_tiers | rgb24 | encode | 1324.96 | 2.994× | [2.854, 3.175] | 7/7 | upstream_qoi |
| r04_lean_hot | rgb24 | encode | 1356.38 | 3.055× | [3.028, 3.357] | 7/7 | upstream_qoi |
| r05_alpha | rgb24 | encode | 1251.47 | 2.960× | [2.645, 3.165] | 7/7 | upstream_qoi |
| r06_integrate_alpha | rgb24 | encode | 1343.28 | 3.127× | [2.955, 3.237] | 7/7 | upstream_qoi |
| r07_w8 | rgb24 | encode | 145.71 | 0.334× | [0.279, 0.344] | 0/7 | upstream_qoi |
| r07_gw8 | rgb24 | encode | 150.03 | 0.358× | [0.337, 0.362] | 0/7 | upstream_qoi |
| r08_rgb8 | rgb24 | encode | 128.92 | 0.298× | [0.288, 0.322] | 0/7 | upstream_qoi |
| r09_c99ref | rgb24 | encode | 111.21 | 0.256× | [0.248, 0.263] | 0/7 | upstream_qoi |
| r10_c99ref10 | rgb24 | encode | 95.17 | 0.219× | [0.212, 0.225] | 0/7 | upstream_qoi |
| r11_c99ref11 | rgb24 | encode | 97.08 | 0.224× | [0.220, 0.234] | 0/7 | upstream_qoi |
| r12_c99ref12 | rgb24 | encode | 95.40 | 0.214× | [0.198, 0.231] | 0/7 | upstream_qoi |
| r13_copy799 | rgb24 | encode | 96.17 | 0.224× | [0.210, 0.238] | 0/7 | upstream_qoi |
| r14_c99ref14 | rgb24 | encode | 92.70 | 0.219× | [0.201, 0.242] | 0/7 | upstream_qoi |
| r01_proto | rgb24 | decode | 166.81 | 0.270× | [0.258, 0.301] | 0/7 | upstream_qoi |
| r02_tiers_full | rgb24 | decode | 636.60 | 1.054× | [0.973, 1.063] | 4/7 | upstream_qoi |
| r03_lean_tiers | rgb24 | decode | 893.76 | 1.489× | [1.342, 1.680] | 7/7 | upstream_qoi |
| r04_lean_hot | rgb24 | decode | 903.76 | 1.478× | [1.217, 1.727] | 6/7 | upstream_qoi |
| r05_alpha | rgb24 | decode | 927.62 | 1.506× | [1.266, 1.647] | 7/7 | upstream_qoi |
| r06_integrate_alpha | rgb24 | decode | 1032.32 | 1.647× | [1.607, 1.763] | 7/7 | upstream_qoi |
| r07_w8 | rgb24 | decode | 150.26 | 0.239× | [0.225, 0.276] | 0/7 | upstream_qoi |
| r07_gw8 | rgb24 | decode | 158.38 | 0.255× | [0.244, 0.285] | 0/7 | upstream_qoi |
| r08_rgb8 | rgb24 | decode | 205.86 | 0.332× | [0.319, 0.350] | 0/7 | upstream_qoi |
| r09_c99ref | rgb24 | decode | 142.38 | 0.220× | [0.194, 0.234] | 0/7 | upstream_qoi |
| r10_c99ref10 | rgb24 | decode | 133.84 | 0.213× | [0.203, 0.245] | 0/7 | upstream_qoi |
| r11_c99ref11 | rgb24 | decode | 128.01 | 0.199× | [0.176, 0.242] | 0/7 | upstream_qoi |
| r12_c99ref12 | rgb24 | decode | 129.88 | 0.207× | [0.205, 0.215] | 0/7 | upstream_qoi |
| r13_copy799 | rgb24 | decode | 129.57 | 0.203× | [0.201, 0.224] | 0/7 | upstream_qoi |
| r14_c99ref14 | rgb24 | decode | 135.90 | 0.218× | [0.208, 0.243] | 0/7 | upstream_qoi |
| r01_proto | rgba32 | encode | 142.90 | 0.128× | [0.104, 0.140] | 0/7 | upstream_qoi |
| r05_alpha | rgba32 | encode | 3774.64 | 3.562× | [3.371, 3.723] | 7/7 | upstream_qoi |
| r06_integrate_alpha | rgba32 | encode | 3534.96 | 3.231× | [3.147, 3.468] | 7/7 | upstream_qoi |
| r09_c99ref | rgba32 | encode | 275.98 | 0.267× | [0.244, 0.280] | 0/7 | upstream_qoi |
| r10_c99ref10 | rgba32 | encode | 281.82 | 0.252× | [0.246, 0.291] | 0/7 | upstream_qoi |
| r11_c99ref11 | rgba32 | encode | 297.70 | 0.278× | [0.252, 0.311] | 0/7 | upstream_qoi |
| r12_c99ref12 | rgba32 | encode | 302.15 | 0.276× | [0.268, 0.336] | 0/7 | upstream_qoi |
| r13_copy799 | rgba32 | encode | 298.05 | 0.283× | [0.264, 0.342] | 0/7 | upstream_qoi |
| r14_c99ref14 | rgba32 | encode | 303.11 | 0.286× | [0.265, 0.302] | 0/7 | upstream_qoi |
| r01_proto | rgba32 | decode | 208.27 | 0.109× | [0.106, 0.112] | 0/7 | upstream_qoi |
| r05_alpha | rgba32 | decode | 3802.37 | 1.989× | [1.948, 2.058] | 7/7 | upstream_qoi |
| r06_integrate_alpha | rgba32 | decode | 3662.64 | 1.888× | [1.743, 1.944] | 6/7 | upstream_qoi |
| r09_c99ref | rgba32 | decode | 570.02 | 0.298× | [0.260, 0.312] | 0/7 | upstream_qoi |
| r10_c99ref10 | rgba32 | decode | 431.92 | 0.228× | [0.215, 0.254] | 0/7 | upstream_qoi |
| r11_c99ref11 | rgba32 | decode | 551.89 | 0.294× | [0.254, 0.312] | 0/7 | upstream_qoi |
| r12_c99ref12 | rgba32 | decode | 543.48 | 0.283× | [0.229, 0.295] | 0/7 | upstream_qoi |
| r13_copy799 | rgba32 | decode | 516.19 | 0.272× | [0.261, 0.296] | 0/7 | upstream_qoi |
| r14_c99ref14 | rgba32 | decode | 573.26 | 0.303× | [0.296, 0.314] | 0/7 | upstream_qoi |
| r01_proto | i420 | encode | 105.38 | 0.256× | [0.240, 0.297] | 0/7 | upstream_qoy |
| r02_tiers_full | i420 | encode | 862.32 | 1.960× | [1.891, 2.386] | 7/7 | upstream_qoy |
| r03_lean_tiers | i420 | encode | 1459.41 | 3.355× | [3.117, 3.620] | 7/7 | upstream_qoy |
| r04_lean_hot | i420 | encode | 1439.55 | 3.436× | [2.999, 4.031] | 7/7 | upstream_qoy |
| r05_alpha | i420 | encode | 1463.85 | 3.434× | [3.024, 3.949] | 7/7 | upstream_qoy |
| r06_integrate_alpha | i420 | encode | 1396.27 | 3.135× | [3.047, 3.769] | 7/7 | upstream_qoy |
| r07_w8 | i420 | encode | 140.89 | 0.345× | [0.299, 0.389] | 0/7 | upstream_qoy |
| r07_gw8 | i420 | encode | 138.39 | 0.311× | [0.298, 0.378] | 0/7 | upstream_qoy |
| r08_yuv8 | i420 | encode | 59.57 | 0.137× | [0.120, 0.157] | 0/7 | upstream_qoy |
| r09_c99ref | i420 | encode | 61.18 | 0.143× | [0.136, 0.160] | 0/7 | upstream_qoy |
| r10_c99ref10 | i420 | encode | 57.38 | 0.134× | [0.129, 0.153] | 0/7 | upstream_qoy |
| r11_c99ref11 | i420 | encode | 44.28 | 0.107× | [0.091, 0.128] | 0/7 | upstream_qoy |
| r12_c99ref12 | i420 | encode | 55.96 | 0.135× | [0.122, 0.149] | 0/7 | upstream_qoy |
| r13_copy799 | i420 | encode | 57.27 | 0.131× | [0.126, 0.155] | 0/7 | upstream_qoy |
| r14_c99ref14 | i420 | encode | 55.22 | 0.134× | [0.119, 0.149] | 0/7 | upstream_qoy |
| r01_proto | i420 | decode | 179.70 | 0.368× | [0.350, 0.379] | 0/7 | upstream_qoy |
| r02_tiers_full | i420 | decode | 583.43 | 1.200× | [1.103, 1.268] | 7/7 | upstream_qoy |
| r03_lean_tiers | i420 | decode | 805.80 | 1.621× | [1.358, 1.913] | 7/7 | upstream_qoy |
| r04_lean_hot | i420 | decode | 1013.23 | 1.913× | [1.837, 1.972] | 7/7 | upstream_qoy |
| r05_alpha | i420 | decode | 918.72 | 1.976× | [1.685, 1.992] | 7/7 | upstream_qoy |
| r06_integrate_alpha | i420 | decode | 871.56 | 1.764× | [1.659, 2.069] | 7/7 | upstream_qoy |
| r07_w8 | i420 | decode | 139.35 | 0.270× | [0.257, 0.314] | 0/7 | upstream_qoy |
| r07_gw8 | i420 | decode | 139.57 | 0.276× | [0.262, 0.331] | 0/7 | upstream_qoy |
| r08_yuv8 | i420 | decode | 107.55 | 0.202× | [0.200, 0.216] | 0/7 | upstream_qoy |
| r09_c99ref | i420 | decode | 64.57 | 0.138× | [0.114, 0.145] | 0/7 | upstream_qoy |
| r10_c99ref10 | i420 | decode | 58.49 | 0.115× | [0.107, 0.117] | 0/7 | upstream_qoy |
| r11_c99ref11 | i420 | decode | 61.35 | 0.119× | [0.116, 0.146] | 0/7 | upstream_qoy |
| r12_c99ref12 | i420 | decode | 68.37 | 0.139× | [0.122, 0.161] | 0/7 | upstream_qoy |
| r13_copy799 | i420 | decode | 62.46 | 0.121× | [0.119, 0.122] | 0/7 | upstream_qoy |
| r14_c99ref14 | i420 | decode | 90.89 | 0.184× | [0.154, 0.199] | 0/7 | upstream_qoy |
| r01_proto | yuva420p | encode | 152.96 | 0.186× | [0.183, 0.249] | 0/7 | upstream_qoy |
| r05_alpha | yuva420p | encode | 3497.02 | 4.449× | [4.289, 5.222] | 7/7 | upstream_qoy |
| r06_integrate_alpha | yuva420p | encode | 3527.20 | 4.673× | [4.203, 5.629] | 7/7 | upstream_qoy |
| r09_c99ref | yuva420p | encode | 249.55 | 0.329× | [0.289, 0.363] | 0/7 | upstream_qoy |
| r10_c99ref10 | yuva420p | encode | 312.29 | 0.407× | [0.363, 0.495] | 0/7 | upstream_qoy |
| r11_c99ref11 | yuva420p | encode | 242.18 | 0.336× | [0.278, 0.389] | 0/7 | upstream_qoy |
| r12_c99ref12 | yuva420p | encode | 262.04 | 0.343× | [0.302, 0.430] | 0/7 | upstream_qoy |
| r13_copy799 | yuva420p | encode | 251.10 | 0.331× | [0.315, 0.399] | 0/7 | upstream_qoy |
| r14_c99ref14 | yuva420p | encode | 256.29 | 0.340× | [0.292, 0.405] | 0/7 | upstream_qoy |
| r01_proto | yuva420p | decode | 247.22 | 0.277× | [0.261, 0.295] | 0/7 | upstream_qoy |
| r05_alpha | yuva420p | decode | 3374.59 | 3.888× | [3.643, 4.068] | 7/7 | upstream_qoy |
| r06_integrate_alpha | yuva420p | decode | 3206.29 | 3.939× | [3.543, 4.084] | 7/7 | upstream_qoy |
| r09_c99ref | yuva420p | decode | 399.27 | 0.473× | [0.444, 0.541] | 0/7 | upstream_qoy |
| r10_c99ref10 | yuva420p | decode | 482.79 | 0.535× | [0.523, 0.593] | 0/7 | upstream_qoy |
| r11_c99ref11 | yuva420p | decode | 543.94 | 0.646× | [0.585, 0.667] | 0/7 | upstream_qoy |
| r12_c99ref12 | yuva420p | decode | 589.58 | 0.684× | [0.678, 0.714] | 0/7 | upstream_qoy |
| r13_copy799 | yuva420p | decode | 530.60 | 0.633× | [0.566, 0.659] | 0/7 | upstream_qoy |
| r14_c99ref14 | yuva420p | decode | 768.78 | 0.877× | [0.872, 0.924] | 0/7 | upstream_qoy |

## 输出文件

- `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/master-all/pairwise_rounds.csv`
- `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/reports/master-all-deltas.md`
- `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/master-all/round_primary_table.csv`
- `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/master-all/summary.csv`、`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/reports/master-all.md`
