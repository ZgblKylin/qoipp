# gate15 PREREGISTRATION：QOI Next 第十五轮性能硬门槛预注册（测量前冻结）

- 任务：Timeline `tree-21b19fe07dab03c8`，`gate15` / 共享 `task-84`；工作树 `feat-qoi-next`。
- 写入范围：仅 `research/qoi-next/gate15/` 与 ignored `bin/qoi-next-research/build-gate15/`；未修改其他 scope、`research/qoi-next/bench-rounds/`（用户 staged）或其他实现目录；未 stage/commit。
- 冻结时间：2026-12-29T03:39:57+08:00（Asia/Shanghai），早于任何 gate15 计时。机器可读版本见 [PREREGISTRATION.json](PREREGISTRATION.json)；集合/场景/阈值的最终依据以 JSON 与 `results/frozen_manifest.json` 的 SHA 为准。
- 本文所有“当前状态”数字均来自既有 perf14 / review-rate14 / review-rate-ablation14 / round14-alpha / round14-newdata 数据，**不是 gate15 新计时**；gate15 最终计时尚未开始，须等 lead 确认静默并给出 GO。

## 1. 硬门槛（用户决定；对每个候选实现分别判定）

1. **整体吞吐**：对每个布局与编码、解码两个操作，候选/上游同轮配对比值中位数 **严格 > 1.0**（且 95% CI 下界 > 1.0）。
   - RGB24 / RGBA32 对原版 QOI C（`third_party/qoi.h`，channels=3/4）。
   - I420 对原版 QOY3 C（`third_party/qoy.h` channels=3），YUVA420P 对原版 QOY4 C（channels=4）；**平面↔2×2 原生块布局转换在计时调用内（e2e）**，码流也是布局端到端。
2. **固定内容场景/类别吞吐**：对每个布局、每个预先固定的内容类别与编码/解码，候选/上游配对吞吐比中位数 **≥ 0.95**；等价耗时比 ≤ 1/0.95 = 1.0526315789…。
3. **固定 holdout 块**（newdata14、BearSheet，单列不并入整体）：同样按 ≥ 0.95 判定；失败也阻塞验收。
4. **逐条完整码流严格更小**：每个条目（完整集与 holdout）候选完整码流字节数 **严格小于**对应上游（RGB/RGBA→QOI；I420→QOY3 e2e；YUVA→QOY4 e2e）；相等或更大即失败。
5. **Alpha 约束**：所有 RGBA32/YUVA420P 条目解码原始字节必须与输入逐字节相同（全分辨率 W×H alpha 平面；A==0 处隐藏 RGB 或 Y/U/V 不变）；候选码流 flags 必须为 0x24（RGBA）/0x15（YUVA ROW_RUN）；记录隐藏像素计数。
6. **C99 参考预算**：正式参考头按 c99ref14 计行规则（去注释后非空物理行）**≤ 800 counted**；工程头不纳入 800 行预算。

- 判定：PASS 当且仅当每个候选（正式参考与工程实现）上述全部成立；任一已测得硬门槛失败 → **FAIL**；必需单元未测或 CI 跨阈值待复跑 → **INCOMPLETE**，不得记为 PASS。
- **LZ4 Fast** 仅作远期目标在同一轮附记，**不参与 pass/fail**。
- 本轮不向正式 QNC2/规范新增操作码；SIMD/CUDA 暂缓；工程/参考分离列报，互不替代。

## 2. 候选与列报角色

| 角色 | 标签/来源 | 说明 |
|---|---|---|
| 正式参考候选 | `ref15` = `research/qoi-next/c99ref15/qoi_next.h`；若缺失则 `ref14` = `c99ref14` 并明确标注 fallback | 800 行预算；当前 ref15 头 SHA-256 `18cbf01b…b295`，计行 800 counted / 850 physical（见 §9） |
| 历史参考基线 | `c99ref14` | 仅作历史对照（perf14 已测）；不替代正式候选 |
| 工程候选 | `eng15` = `research/qoi-next/eng15/qoi_next.h` | 可用查表/展开/宽读/剪枝/独立 workspace；不限 800 行；最终以冻结 SHA 重编 |
| 上游 | `qoi_c`（RGB/RGBA）；`qoy_e2e`（I420=QOY3、YUVA=QOY4） | 同轮、同 suite、同插件 ABI，public API |
| 远期记录 | `lz4_fast`（liblz4 1.11.1 raw block acceleration=1） | 仅整体 4 个 suite 附记，不参与判定 |

- 最终计时所用头文件 SHA 必须在 `results/build_info.json`/`build_sha256.txt`/`final_runs.json` 记录；测量后头文件再变则该次运行按 §12 标 invalid/重测。
- **参考/工程分列**：`gate_matrix.csv` 每行带 `candidate`/`role`；报告不合并二者，不用工程数据代替参考，也不用参考数据代替工程。

## 3. 固定数据集与内容类别（测量前冻结；逐条 ID 见 JSON）

整体数据集采用既有完整集（`research/qoi-next/perf14/manifests/*_full*.tsv`，raw SHA-256 已在 gate15 `audit_raw.py` 复核 0 失败）：

| 布局 | 条目 | raw 字节 | 上游 | 类别数 |
|---|---:|---:|---|---:|
| RGB24 | 59 | 1,161,307,146 | qoi_c | 4 |
| RGBA32 | 148 | 318,129,564 | qoi_c | 11 |
| I420 | 320 | 2,078,679,780 | qoy_e2e (QOY3) | 7 |
| YUVA420P | 119 | 187,906,340 | qoy_e2e (QOY4) | 8 |

固定映射规则（源 manifest 的 `category` → gate 类别；`round8_alpha` 按 id 固定拆分）：

- `qt_leaf_photo_cutouts` / `qt_photographic_object_cutouts` → `photo_cutout`；`qt3d_solarsystemscope_texture_maps` / `qt3d_nasa_uranus_ring` → `texture_material`。
- `new_char_expressions` / `new_char_card` → `character_art`；`new_reaction_small` → `reaction_small`。
- `new_sysui_fresh` / `new_ui_logo` / `ui_card_alpha` → `ui_system`；`ui_icon_line` / `ui_icon_ribbon` / `ui_icon_color` / `ui_icon_sparse` / `illustration_alpha` → `icon_illustration`。
- `c256` / `thousands` / `lt64` / `continuous` → `software_ui_graphics`；`r9_alpha` → `r9_alpha_holdout`。
- `round8_alpha`：`r8win00` → `window_screenshot`；`r8game09`、`r8game11` → `game_screenshot`。
- 所有 `antialias_text_transparent` / `alpha_ramp` / `alpha_radial` / `flat_color_sprites` / `antialiased_icon` / `flat_transparent` / `flat_semitransparent` → `synthetic_fixtures`。
- RGB/I420 的 `photo`、`game`、`window`、`auto`、`i420 screen→ui_screen`、`ui_control`、`video` 保持/规范为同名 gate 类别。

类别统计（样本数 / raw 字节 / raw 占比；小占比场景与全部场景都单独列出，全部类别均参与判定，不止整体）：

**RGB24（59 条，1,161,307,146 B）**

| 类别 | 条目 | raw 字节 | 占比 |
|---|---:|---:|---:|
| photo | 24 | 569,275,218 | 49.02% |
| game | 16 | 302,517,828 | 26.05% |
| ui_screen | 16 | 276,455,250 | 23.81% |
| **window** | **3** | **13,058,850** | **1.12%** |

**RGBA32（148 条，318,129,564 B）**

| 类别 | 条目 | raw 字节 | 占比 |
|---|---:|---:|---:|
| photo_cutout | 2 | 530,000 | 0.17% |
| texture_material | 2 | 4,194,304 | 1.32% |
| character_art | 29 | 63,608,320 | 19.99% |
| reaction_small | 30 | 1,728,000 | 0.54% |
| ui_system | 16 | 51,353,520 | 16.14% |
| icon_illustration | 7 | 17,490,240 | 5.50% |
| software_ui_graphics | 25 | 12,757,500 | 4.01% |
| **window_screenshot** | **1** | **3,697,288** | **1.16%** |
| game_screenshot | 2 | 52,067,112 | 16.37% |
| r9_alpha_holdout | 27 | 101,266,096 | 31.83% |
| synthetic_fixtures | 7 | 9,437,184 | 2.97% |

**I420（320 条，2,078,679,780 B）**

| 类别 | 条目 | raw 字节 | 占比 |
|---|---:|---:|---:|
| photo | 64 | 682,486,304 | 32.83% |
| auto | 70 | 470,016,000 | 22.61% |
| game | 48 | 419,672,558 | 20.19% |
| ui_screen | 32 | 272,070,310 | 13.09% |
| ui_control | 72 | 110,592,000 | 5.32% |
| video | 14 | 85,258,800 | 4.10% |
| **window** | **20** | **38,583,808** | **1.86%** |

**YUVA420P（119 条，187,906,340 B）**

| 类别 | 条目 | raw 字节 | 占比 |
|---|---:|---:|---:|
| character_art | 29 | 39,755,200 | 21.16% |
| reaction_small | 30 | 1,080,000 | 0.57% |
| ui_system | 16 | 32,095,950 | 17.08% |
| icon_illustration | 7 | 10,931,400 | 5.82% |
| **window_screenshot** | **1** | **2,311,446** | **1.23%** |
| game_screenshot | 2 | 32,542,794 | 17.32% |
| r9_alpha_holdout | 27 | 63,291,310 | 33.68% |
| synthetic_fixtures | 7 | 5,898,240 | 3.14% |

- `ui_screen`（I420 原 `screen`）与 `ui_control` 等小占比类别不合并；`window`/`window_screenshot` 在四种布局均单列并单独判定。
- 类别是整体集的**完全划分**：每布局类别条目数之和 = 整体条目数、raw 字节之和 = 整体 raw 字节（`freeze_prereg.py` 断言，否则失败）。
- 每条 ID 的归属已固定在 `PREREGISTRATION.json` 的 `layouts.*.categories.*.items` 与 `manifests/cat_*.tsv`；测量后不得增删或改归属。

## 4. 固定 holdout 块（单列，不并入整体）

| 块 | 布局 | 条目 | raw 字节 | 上游 | 说明 |
|---|---|---:|---:|---|---|
| newdata14_rgba | RGBA32 | 8 | 163,446,808 | qoi_c | r14n00..r14n07，natural_cutout；raw 由 ignored 源 PNG 确定性重建并 SHA 对账 |
| newdata14_yuva | YUVA420P | 8 | 102,162,058 | qoy_e2e (QOY4) | 同上 |
| bear_rgba | RGBA32 | 1 | 8,388,608 | qoi_c | r13n00 BearSheet，character_sheet |
| bear_i420 | I420 | 1 | 3,145,728 | qoy_e2e (QOY3) | 同 r13n00 I420 raw |
| bear_yuva | YUVA420P | 1 | 5,242,880 | qoy_e2e (QOY4) | 同 r13n00 YUVA raw |

holdout 的原始 raw 存在性/SHA 已在 `audit_raw.py` 复核（newdata14 由 `make_newdata14_raw.py` 以源 PNG + round14 同一转换公式重建，逐项对 `r14n_items.csv` 的 bytes/SHA）。

## 5. 统计与判定规则

- **吞吐定义**：MB/s = raw_bytes × passes / elapsed_ns × 1000（perf14 driver 口径，raw 分母）；逐轮同 suite、同操作配对 R = MB/s(candidate) / MB/s(upstream)。
- **点估计**：逐轮配对 R 的中位数；同时给出候选/上游 MB/s 中位数、耗时比中位数、追平所需耗时削减 `1 - R`。
- **CI**：对 n 个逐轮配对比值做 10,000 次有放回 bootstrap 的中位数 95% percentile CI（固定 seed 20261515）；另报 p10/p90 与候选更快轮数。
- **初测轮数**：n=3（perf14 完整集先例）。若某门单元点估计在通过侧但 95% CI 跨阈值（整体 1.0；类别/holdout 0.95），对该 suite 补跑 **+5** 个样本（独立静默窗口、新 seed、同条件），合并全部轮次重算（最多 13 轮）；合并后 CI 仍跨阈值 → 该单元 **not certified = FAIL**。点估计已在失败侧 → 直接 FAIL，不用复跑掩盖。
- **样本不剔除**：全部样本保留；不按结果挑轮次、不事后裁剪类别或条目。
- **严格性**：整体需 R 中位数 > 1.0 且 CI 下界 > 1.0；类别/holdout 需 R 中位数 ≥ 0.95 且 CI 下界 ≥ 0.95（耗时比 ≤ 1/0.95）。
- 当前状态距门槛很远（见 §11），预计不会触发跨阈值复跑；若 eng15/ref15 有大改则按 §12 重新冻结/重测。

## 6. 计时协议（只在 lead 确认静默 + GO 后执行）

- **driver/插件**：只读复用 `research/qoi-next/perf14/perf_driver.cpp` 与 `perf14/plugins/*`，重编到 ignored `bin/qoi-next-research/build-gate15/`；g++ `-O2 -std=c++14`，gcc `-O2 -std=c99`；**无 `-march=native`、无 SIMD/CUDA**。
- **API 口径**：统一 public 整图 API（每次调用输出分配），参考/工程/上游同一口径；prealloc/into 不纳入本轮门槛。
- **线程/核**：单线程、`sched_setaffinity` 逻辑 CPU6；每轮全部 job 按固定 seed Fisher–Yates 随机交错；`CLOCK_MONOTONIC_RAW`；硬件计数器 instructions/cycles 记录但非门槛。
- **同轮同 suite**：每个 suite 的 driver 调用同时加载 ref15、eng15、对应上游（整体 4 个 suite 另附 lz4_fast）；保证同一随机轮内配对。
- **suite 划分**：39 个 = 4 overall + 30 category + 5 holdout。
- **采样参数**：overall：`target_ms=1`（每样本至少 1 个完整 pass）、`warmup_ms=0`（每 job 一次 warmup pass）、n=3；category/holdout：`target_ms=100`、`warmup_ms=100`、n=3。seed：overall 1511–1514，category 1515–1544，holdout 1545–1549；复跑 phase +1000。
- **静默**：`check_quiet.sh` 在窗口前后快照；lead 协调 CPU6 无其他重任务；WSL 无锁频，环境事实如实记录。
- **分窗（仅在窗口不够时的降级，不丢门槛）**：
  - **W1（13 suites）**：4 overall + 4 窗口类（`cat_rgb24_window`、`cat_i420_window`、`cat_rgba32_window_screenshot`、`cat_yuva420p_window_screenshot`）+ 5 holdout；含 ref/eng/上游（overall 附 LZ4）。
  - **W2（26 suites）**：其余固定 category（含 photo/auto/game/UI/角色/图标/软件图形/合成等）。
  - 两窗均须各自安静且在同一轮次条件；任何 suite 未测 → 该单元 UNMEASURED → 总判定 INCOMPLETE（不得 PASS）。**不得为省时间丢弃整体或 window 等关键小类**。

## 7. 字节口径、QOY 纠正与逐流尺寸

- **完整码流**：public API 返回的整条流：QOI 完整文件（14 B 头 + chunks + 8 B end marker）；QOY 完整流；QNC2 完整流（头 + payload + CRC 尾 + padding）。
- **QOY3/QOY4 纠正**：I420 用 `channels=3`（QOY3），YUVA420P 用 `channels=4`（QOY4）；e2e 转换在计时调用内；对照上游只与对应布局/通道比较。
- **上游锚点校验（计时前 verify）**：QOI RGB 总计 445,288,855 B；QOI RGBA 54,569,269 B；QOY3 I420 782,840,259 B；QOY4 YUVA 27,562,904 B；并与 perf14 逐项上游字节一致；newdata14 QOI 34,642,328 B、QOY4 14,929,378 B；BearSheet QOI 287,187 B、QOY3 170,480 B、QOY4 228,958 B。
- **raw vs layout**：吞吐分母统一 raw 布局字节（RGB24 3WH、RGBA32 4WH、I420 WH+2·cw·ch、YUVA 2WH+2·cw·ch）；QOY 原生 2×2 块可能因奇数尺寸填充而略大，仅作诊断记录，不作为 gate 分母。
- **逐流尺寸**：逐条目比较候选/上游完整流字节；严格 `<`；任何相等/更大即失败，并列出条目、双方字节与差值（`size_audit.csv` / `size_failures.csv`）。

## 8. Alpha 约束

- RGBA32 alpha 为 1 B/像素；YUVA420P A 为 V 之后的**全分辨率 W×H 平面**。
- verify 断言：每一条 RGBA/YUVA（整体+holdout）raw 结构尺寸正确；候选 public 编码→解码与原 raw **逐字节相等**；候选流 flags = 0x24（RGBA）/0x15（YUVA）；隐藏像素统计（A==0 总数、A==0 且 RGB 非零 / Y 非零、chroma 非零）写入 `alpha_stats.csv`。
- 逐字节回环蕴含隐藏颜色与全分辨率 alpha 保留；任何回环失败即 Alpha 约束失败。

## 9. C99 参考预算

- 用 `c99ref14/count_lines.py` 的 strip_comments 规则计非空非注释物理行；正式参考 **≤ 800 counted**。
- 当前 ref15（SHA `18cbf01be6021396558c3ecb756147f65ef03cca50276882e0f1b57c9dbbc295`）实测 **800 counted / 850 physical**（与 review-ablation14 split 候选 SHA 一致）；c99ref14 历史基线 799/848。
- eng15 不纳入 800 行预算（当前临时头 1271 counted / 1327 physical，仍迭代中；最终以冻结 SHA 复算并记录）。

## 10. LZ4 Fast（独立记录，非门槛）

- 同轮在 4 个 overall suite 附记 `lz4_fast`；不作为 pass/fail。既有 perf14 完整集 public 配对（lz4 / qn_pruned）：RGB 8.385×/22.218×、RGBA 6.181×/13.573×、I420 9.729×/19.883×、YUVA 6.724×/21.769×（编/解，LZ4 更快）。

## 11. 测量前当前差距与失败清单（仅既有数据，非 gate15 结果）

### 11.1 整体吞吐（既有）

工程优化版（perf14 `qn_pruned`，full public，同轮配对；来源 review-rate14/full_audit.csv）：

| 布局 | 编码 R | 追平需削减耗时 | 解码 R | 追平需削减耗时 |
|---|---:|---:|---:|---:|
| RGB24 | 0.23036 | 76.96% | 0.34197 | 65.80% |
| RGBA32 | 0.24587 | 75.41% | 0.32196 | 67.80% |
| I420 | 0.17528 | 82.47% | 0.19065 | 80.94% |
| YUVA420P | 0.22235 | 77.77% | 0.29338 | 70.66% |

正式参考基线 c99ref14（`qn_merged`，perf14 Window B 同窗跨 suite 中位数、**非配对**）：RGBA 编码 0.2516（需削减 74.84%）、解码 0.2522（74.78%）；YUVA 编码 0.1255（87.45%）、解码 0.3413（65.87%）。**c99ref14 的 RGB24 / I420 full 参考计时在 perf14 Window B 未测**（仅 RGBA/YUVA ref full），属 UNMEASURED；ref15/eng15 的 full/category 计时均未做。

### 11.2 逐流尺寸（既有；按 perf14/review 数据）

| 布局/块 | 候选总字节 | 上游总字节 | 严格胜/平/负 | 失败条目 |
|---|---:|---:|---|---|
| RGB24 整体 | 373,122,995 | 445,288,855 | 59 / 0 / 0 | — |
| RGBA32 整体 | 40,251,951 | 54,569,269 | 147 / 0 / 1 | `r11a10`：1,625 vs 1,588（+37） |
| I420 整体 | 618,922,107 | 782,840,259 | 320 / 0 / 0 | — |
| YUVA420P 整体 | 21,851,087 | 27,562,904 | 106 / 0 / 13 | 13 项，合计 +14,116 B：`r10a31`(+13)、`r10a33`(+410)、`r10a37`(+362)、`r10a41`(+631)、`r10a42`(+167)、`r10a44`(+271)、`r10a52`(+998)、`r10a54`(+267)、`r10u07`(+293)、`real_icon_family`(+3,849)、`real_icon_ignore`(+103)、`real_icon_ribbon`(+1,982)、`syn_icon_antialiased`(+4,770) |
| newdata14 RGBA（holdout） | 30,057,193 | 34,642,328 | 8 / 0 / 0 | — |
| newdata14 YUVA（holdout） | 13,168,203 | 14,929,378 | 8 / 0 / 0 | — |
| BearSheet RGBA（holdout） | 242,357 | 287,187 | 1 / 0 / 0 | — |
| BearSheet I420（holdout） | 203,325 | 170,480 | 0 / 0 / 1 | +32,845 |
| BearSheet YUVA（holdout） | 262,061 | 228,958 | 0 / 0 / 1 | +33,103 |

- 附加（不属完整集）：`r11a12` YUVA 11,496 vs QOY4 11,026（+470）；round14-alpha 的 16 项失败集 = 13 + r11a12 + BearSheet YUVA + r11a10 RGBA。
- 这些字节在 `qn_pruned` / `qn_base` / `c99ref14 qn_merged` 上逐字节相同（既有验证）；ref15 的 split 候选线格式不变、既有 29 项与 c99ref14 流逐字节一致。最终 ref15/eng15 的逐流尺寸需在 GA verify 重算；当前既有数据已表明 **stream_size 硬门槛为 FAIL**（RGBA 1、YUVA 13、BearSheet I420+YUVA；newdata14 全胜）。

### 11.3 其他

- **类别吞吐**：既有数据**没有**类别级计时，UNMEASURED；不预设任何类别通过。
- **Alpha**：既有 c99ref14 回归 646/646 旧四布局实流 + 646/646 派生新布局 + 8/8 newdata14 回环通过；隐藏 RGB 对尺寸差贡献 0；YUVA A 为全分辨率；本轮尚无失败证据，最终以 gate15 alpha 审计为准。
- **C99 预算**：c99ref14 799/848（历史基线）；ref15 当前 800/850（刚好达预算）。
- **LZ4**：见 §10；仅远期记录。

## 12. 冻结、变更与重测规则

- 本预注册（MD+JSON）、`manifests/`、先验清单在首个 timed run 前落盘；`results/frozen_manifest.json` 记录 SHA-256 与时间。
- 测量后不得修改类别成员、阈值、统计方法或 holdout；不得事后挑选条目/类别/轮次。
- 候选头在冻结后若变化：必须重新编译（从最终冻结头）、重新 verify 并重测；若已产生计时后变化，旧运行标 invalid，不进入结论。
- 若某必需 suite 因时间/环境未测：如实记 INCOMPLETE 与未测项；不得用筛选数据/旧轮数据冒充最终 gate。
- 任何复跑只按 §5 的 CI 跨阈值规则，用新 seed 追加全部轮的样本，不替换旧样本。

## 13. 交付物与复跑

- 交付：`PREREGISTRATION.md/json`、`make_manifests.py`、`manifests/*.tsv`+`suites.json`、`build.sh`、`verify_gate.py`、`run_gate.py`、`analyze_gate.py`、`current_gap.py`、`audit_raw.py`、`count_candidate_lines.py`、`check_quiet.sh`、`results/`（build_info、raw_audit、verify_summary、size_audit/failures、alpha_stats、line_count、current_gap、gate_status、matrices、raw_samples、stream_sizes）与 `REPORT.md`。
- 复跑顺序（WSL，worktree 根）：

```sh
py -3 research/qoi-next/gate15/make_newdata14_raw.py        # 仅在 raw 缺失时；Windows py
python3 -B research/qoi-next/gate15/freeze_prereg.py        # 已冻结，勿重跑覆盖
python3 -B research/qoi-next/gate15/current_gap.py          # 既有数据先验
python3 -B research/qoi-next/gate15/make_manifests.py
ALLOW_MISSING_ENG=0 bash research/qoi-next/gate15/build.sh  # 最终：EXPECTED_REF_SHA/EXPECTED_ENG_SHA 锁定
python3 -B research/qoi-next/gate15/count_candidate_lines.py
python3 -B research/qoi-next/gate15/audit_raw.py
python3 -B research/qoi-next/gate15/verify_gate.py          # 正确性/上游锚点/逐流尺寸/Alpha/flags
# 仅 lead GO + 静默窗口后：
python3 -B research/qoi-next/gate15/run_gate.py --go --ga-message-file <GO.txt> --window all --tag gate_all
python3 -B research/qoi-next/gate15/analyze_gate.py
```

- 沟通：ready / GA / 最终结果均通过 lead 协调；verify15 审计本目录产物。
