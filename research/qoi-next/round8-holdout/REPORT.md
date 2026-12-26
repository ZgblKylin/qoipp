# QOI Next 第八轮：新独立留出素材集、上游基线与 maskUp/up 实测（round8-holdout）

- 任务：共享任务 task-41（timeline tree-52c1655084dda56a，tasks=round8-holdout）。
- 工作目录：E:\Git\qoipp\.agents\worktrees\feat-qoi-next。
- 本轮范围：压缩率专项的新独立留出素材集、上游 QOI/QOY 基线、review-rate7 的 maskUp/up 规则估算与实际码流对账；不做 AVX2/NEON/CUDA 或纯性能优化，不改 round6/round7 数据，不执行 git add/commit/stage。
- 原始 raw 只在 ignored 的 `bin/qoi-next-research/data/round8/` 下；本报告与 `results/` 只含匿名 ID、匿名分组、尺寸、哈希和计数，不含本地文件名或目录路径。

## 摘要

- **留出集**：59 项、134 条流 = photo 24 项（48 流）、game 16 项（48 流）、screen 16 项（32 流）、window 3 项（6 流）；布局为 RGB24 59 条、I420 59 条、NV12 16 条（仅 game）。共 387,102,382 像素，raw 1,893,232,964 字节。全部只写入 ignored 的 round8 目录。
- **独立性**：59 个源文件 sha256、134 条 raw 的 sha256 分别与 round6+round7 的源/raw sha256 交集均为 0，路径交集 0，集内 raw sha256 两两不同；`validate_holdout.py` 通过（源文件 59/59、raw 134/134 复核，issues=0）。但 **52/59 项来自 round6/7 已采样的同一批文件夹**（20 photo、16 game、16 screen，同文件夹不同文件，来源级独立性有限）；仅 7/59 来自全新文件夹（photo_selfie8 4 项 + 3 张新 CUA 窗口）。
- **无独立 auto**：round6 已用唯一一份采集的 7 相机×10 帧（70 项）；本轮在 bin/ 与常见用户视频/下载目录及仓库中未发现其他 h265/hevc/fovs 素材。auto 留出缺口，不得把已用 70 帧当留出。
- **上游基线**（完整码流字节，全部 134/134 条 encode→decode 逐字节往返通过）：QOI RGB24 59 条 = **445,288,855 B / 9.202503 bpp**；QOY I420 59 条 = **217,455,550 B / 4.494016 bpp**；QOY NV12 仅 game 16 条 = 53,153,435 B / 4.216884 bpp（逐项与同项 I420 等长，不重复计）。
- **估算器一致性**：`estimator.cpp` 逐行移植 review-rate7 的 `rgb.ps1` / `i420.ps1` 规则；对 `review-rate7/rgb.csv` 的 105 行×25 列、`i420.csv` 的 175 行×6 列全部 bit-exact（0 差异）；round8 RGB 的 `ref_est` 与上游 QOI 实际字节 59/59 相等。
- **RGB24 maskUp（四模式：GW8 / 长RUN / 变化掩码+QOI码字 / COPY_UP）**：估算 = 实测 = **373,124,116 B / 7.711120 bpp**；对 QOI 严格小 **59/59**（0 平 0 负），总节省 72,164,739 B = **−16.2063%**；最差余量 r8game14 +4.6175%，最好 r8win01 38.3021%。逐类别：photo 24/24（−19.0166%）、game 16/16（−9.9364%）、screen 16/16（−14.2475%）、window 3/3（−23.4981%）。
- **I420 up（GH16+行内RUN+逐块可选UP残差）**：估算 = 实测 = **176,862,032 B / 3.655096 bpp**；对 QOY 严格小 **59/59**（0 平 0 负），总节省 40,593,518 B = **−18.6675%**；最差余量 r8screen11 +4.4166%，最好 r8photo23 35.2662%。逐类别：photo 24/24（−16.1350%）、game 16/16（−26.3145%）、screen 16/16（−16.2283%）、window 3/3（−19.7694%）。
- **实际码流确认**：yuv8-codec 官方 round8 结果与 rgb8-codec 官方 round8 结果分别 59 行；本工作流独立核对/独立解码后，两布局均 **实际字节 = 估算 59/59、对上游严格小 59/59、roundtrip exact 59/59、独立 CLI decode 的 raw sha256 匹配 59/59**；32 B 固定头尾开销均 59/59；官方 CSV 与我方独立结果的流 sha256、payload bits、CRC 等逐项一致（`actual_reconcile_summary.json`：双方 all_equal=true、mismatches=[]）。
- **单遍**：YUV 的 `round8_trace.csv` 59/59 `single_pass_ok=1`（先写头、逐行读/编码、最后写尾、只追加、无回填，行缓冲最大 10,304 B）；RGB 官方 round8 CSV 无逐事件 trace 列，本工作流未独立重跑其单遍事件审计（见 §5，rgb8-codec 报告中说明编码器逐行 push_row、无回填；深入独立审计属 round8-verify 范围）。
- **留出集上的主要局限**：无 auto；window 仅 3 项（4 张新 CUA 候选中 1 张与 round6 旧源 sha256 相同已剔除；另有 3 个应用因审批超时未抓，不重试）；screen 为两个历史截图目录的未用文件，不等同新 CUA 窗口；3 项 alpha_varying（r8game09、r8game11、r8win00，共 8 条流）按其 alpha 在 RGB(32,36,43) 上扁平化，仅诊断、不是 alpha 无损结论；照片/游戏来自既有来源文件夹的下一批未用文件，不能声称完全独立的新场景。

## 1. 留出素材集

### 1.1 排除规则与抽样

- 读取 round6 的 118 项与 round7 的 57 项 manifest，建立已用源文件路径集合（112 个源路径）与已用源 sha256 集合；目录筛选时先排除旧路径，导出时再按源 sha256 排除一次；raw 导出后再按旧 raw sha256 复核。round7 已用过 files 全部排除，未修改 round6/round7 任何文件。
- **photo（24 项，r8photo00..23，rgb24+i420）**：① round6 原 12 个照片文件夹的下一批未用文件各 1 项（共 12 项；沿用 round6/round7 池条件：p_root 为横向 RGB/RGBA ≥1.5MP，其余为 ≥0.5×该文件夹剩余最大像素；sha1(文件名) 排序、优先不同尺寸）；② round7 用过的 6 个新照片组再取下一批未用文件各 1 项（共 6 项，匿名组 photo_newA..photo_newF）；③ 全新文件夹 photo_selfie8 取 4 项；④ photo_camroll8 再取 2 项未用照片。合计 24 项，其中 20 项所在文件夹此前已采样、4 项来自全新文件夹；未选到 alpha 变化的照片。
- **game（16 项，r8game00..15，rgb24+i420+nv12）**：game0..game3 各取 4 项 round6/round7 均未用过的截图（沿用 shots 列表、sha1(文件名) 排序、优先不同尺寸）；4 个游戏来源文件夹均与旧集同文件夹、不同文件。
- **screen（16 项，r8screen00..15，rgb24+i420）**：两个历史截图目录中 round6+round7 均未用过的文件；screen_snip8 取 8 张可变尺寸截图（宽≥600、高≥300、像素≥400k，按内容 sha256 去重、优先不同尺寸），screen_desktop4k8 取 8 张 3840×2400 全屏截图。16 张源色均为 RGBA 且 alpha 恒为 255，转 RGB 不丢透明信息；它们是历史屏幕截图，单独统计，不冒充 window_cua。
- **window（3 项，r8win00..02，rgb24+i420）**：lead 新抓 4 张 CUA 窗口候选；按源 sha256 复核，其中 1 张（Code - Insiders，1179976）与 round6 的 win06 源文件完全相同（sha256 f4d2dae8…），**剔除不计入**；其余 3 张纳入：HYP（1282×721，RGBA，alpha 最小 8，alpha_varying）、QQ（2058×833）、Code - Insiders 另一窗口（2058×833）。另有 3 个候选应用因审批超时未抓取，未重试；window 类仅 3 项，覆盖有限。
- 色彩转换沿用 round6/round7：RGB24 为 8-bit 行优先 RGB；I420 为 BT.601 limited-range 整数近似、色度 2×2 盒式平均（奇数宽高先边缘填充）；NV12 与 I420 使用同一组 Y/U/V 样本、UV 交错；NV12 只为 game 生成 16 条，不额外为 photo/screen/window 生成。

### 1.2 规模与覆盖

| 类别 | 项数 | 流数 | 布局（流数） | 像素 | raw 字节 |
|---|---:|---:|---|---:|---:|
| photo | 24 | 48 | rgb24 24, i420 24 | 189,758,406 | 853,914,558 |
| game | 16 | 48 | rgb24 16, i420 16, nv12 16 | 100,839,276 | 605,039,056 |
| screen | 16 | 32 | rgb24 16, i420 16 | 92,151,750 | 414,688,376 |
| window | 3 | 6 | rgb24 3, i420 3 | 4,352,950 | 19,590,974 |
| 合计 | 59 | 134 | RGB24 59, I420 59, NV12 16 | 387,102,382 | 1,893,232,964 |

- 分辨率覆盖 32 种；像素最多的尺寸：3840×2400（10 项：8 screen+2 game）、3648×2736（8 项 photo）、3840×2160（4 项 game）、3888×5152 与 5152×3888 各 1（photo）、4160×2336（2 项 photo）、3440×1440（3 项 game）、2560×1440（3 项 game）等；含 440×9598 的长条 photo、675×673/768×767 的小截图、1282×721 的小窗口。完整匿名清单见 `results/dataset_items.csv` 与 `results/dataset_stats.json`。
- **alpha**：30 项源图带 alpha 通道（screen 16 + game 13 + window 1）。其中 3 项 alpha 变化：r8game09（alpha_min=0）、r8game11（0）、r8win00（8），按 round6/round7 同规则在 RGB(32,36,43) 上扁平化并标 `alpha_varying`，仅为诊断（r8game09、r8game11 各 3 条布局 + r8win00 2 条布局，共 8 条流，不是 alpha 无损）；其余 27 项 alpha 恒 255。例如 r8win00 的 RGB24 字节为扁平化后的诊断流。
- 隐私与匿名：本地文件名、原始路径、窗口标题只在 ignored 的 `bin/qoi-next-research/data/round8/{manifest.json,streams.tsv,cua_windows_r8/}` 中；本报告与 `results/` 不含本地源文件名/路径，CSV/JSON 只有匿名 ID、匿名分组、尺寸、哈希与计数。

### 1.3 去重与完整性核查（`results/validation.json`）

| 检查 | 结果 |
|---|---|
| 源文件 sha256 复核 / 与 round6+7 源 sha256 交集 | 59/59 通过 / 0 |
| raw 文件大小与 sha256 复核 / 与 round6+7 raw sha256 交集 | 134/134 通过 / 0 |
| 源文件路径与旧 manifest 交集 / 集内重复源或重复 raw | 0 / 0 |
| streams.tsv 与 manifest layout 对齐 | 134/134 |
| 上游基线 CSV 行数 / baseline 日志验证行 | 134 / 已确认 `[done] 134 streams verified` |
| 估算 CSV 行数 / 汇总和一致性 | 118 = 59 RGB + 59 I420 / 通过 |
| 实际 YUV 行数 / 实际 RGB 行数 | 59 / 59 |
| validation issues | **0（passed=true）** |

### 1.4 缺口与来源级独立性局限

- **auto**：没有新的独立片段，round6 已用唯一采集的 70 帧（含 14 条 NV12）；本轮未找到其他 h265/hevc/fovs 素材。因此本留出集不包含 auto，不能用于声称 auto 泛化通过；需用户提供新采集片段。
- **窗口/屏幕**：window 仅 3 张新 CUA 窗口（HYP、QQ、Code - Insiders×2 中的另一窗口），且 HYP 为 alpha_varying 诊断流；另有 3 个应用审批超时未抓。screen 16 张是历史截图（8 可变尺寸 + 8 个 3840×2400 桌面截图），不是新窗口采集，不能按窗口应用种类分层。
- **同文件夹不同文件**：52/59 项的源文件夹在 round6 或 round7 已被采样（photo 20、game 16、screen 16）。源 sha 无交集只能排除同文件复用，不能排除同设备/同一场景/同一游戏/相邻截图的内容相关性；photo、game、screen 的结论应理解为「同一来源分布上的下一批独立文件」，不是全新内容域。
- **内容域**：photo 中含手机/自拍/长条图等；game 来自 4 个游戏来源；screen 内容包含桌面/窗口/游戏画面混合；window 仅 3 个应用类，均不代表真实桌面总体分布。
- **alpha**：3 项 alpha_varying（8 条流）为扁平化诊断，不是 alpha 无损；本轮不评估 RGBA32/YUVA420P 的 alpha 编码。
- 估算规则是码长模型（32 B 固定开销、位流跨组连续、帧末补零）；本轮实测编解码器的实际字节已逐项对上（见 §4），但估算器本身对「不同码流实现」不作保证。

## 2. 上游基线（QOI RGB24 / QOY I420、NV12）

- 工具与口径：`baseline.cpp` 复用 untouched 的 `third_party/qoi.h`（经 `benchmark/qoi_ref.cpp`，QOI RGB24）与 `third_party/qoy.h`（经 `benchmark/qoy_ref.c` + `benchmark/qoypp_bench_image.cpp` 的 layout_to_blocks/blocks_to_layout，QOY YCbCr420A）。WSL g++ 16.2.1 `-O2`；命令见 §7。
- 每条流先编码再解码并与 raw 逐字节比较：**134/134 通过**（含 16 条 NV12 往返）。所有 134 流均为完整上游码流字节（QOI 含 22 B 头尾；QOY 含其完整头尾）；bpp = 8×完整流字节/像素。
- NV12 仅 game 16 条，QOY 的 NV12 字节逐项等于同项 I420（16/16，因使用相同 Y/U/V 块样本，仅 UV 交错），不重复计入总体 bpp 结论。review-rate7 的估算只针对 RGB24 与 I420，未对 NV12 另算。

| 类别 | RGB24 流 | QOI 字节 | QOI bpp | I420 流 | QOY I420 字节 | I420 bpp | NV12 流 | QOY NV12 字节 | NV12 bpp |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| photo | 24 | 280,342,843 | 11.8189 | 24 | 135,186,891 | 5.6993 | 0 | - | - |
| game | 16 | 115,651,227 | 9.1751 | 16 | 53,153,435 | 4.2169 | 16 | 53,153,435 | 4.2169 |
| screen | 16 | 45,639,946 | 3.9622 | 16 | 27,165,178 | 2.3583 | 0 | - | - |
| window | 3 | 3,654,839 | 6.7170 | 3 | 1,950,046 | 3.5839 | 0 | - | - |
| **合计** | **59** | **445,288,855** | **9.202503** | **59** | **217,455,550** | **4.494016** | **16** | **53,153,435** | **4.216884** |

- 结果文件：`results/upstream_baseline.csv`（id, category, group, layout, width, height, pixels, upstream, bytes, bpp）；原始日志在 ignored `bin/qoi-next-research/data/round8/baseline.log`。

## 3. review-rate7 maskUp / up 估算

### 3.1 规则与移植

- `estimator.cpp` 是把 `review-rate7/rgb.ps1` 的 Check7.Scan 与 `i420.ps1` 的 CheckY7.Scan 逐行 C++ 移植；只读取本地 raw，不接受上游字节作为输入。RGB24 输出 25 个估算列（ref_est、gw、mask、c64/c2k/mix、…、maskUp、noRun 等）；I420 输出 gh16、run、up、copy、spanBits、span 六列。
- **RGB24 候选 maskUp**：按 8 像素完整组比较 GW8、长 RUN（1–256 完整组）、变化掩码+QOI 像素码字（INDEX/DIFF/LUMA/RGB，0 复制前像素）、COPY_UP（3 bit，仅 y>0 且 w×3≤49152 时可用）四模式取较短者；短尾按原样 24 bit/像素；QOI 64 槽索引状态在每个变化像素更新（包括 GW8、复制、短尾中还原的像素）；前缀位与 22 B QOI 头尾、32 B 新码流固定开销均计入。`maskUp` = 四模式含 COPY_UP 的完整字节数。
- **I420 候选 up**：16 样本块 GH16（8 档定宽 {0,2..8 bit} + Rice k=0..6 取短，4-bit 标签；w=0 全零、w=8 原值）+ 行内零块 RUN（4 bit/块或 13 bit/1–256 段）+ 扩展标签 15/1 的逐块可选 UP（5 bit 前缀 + 相对上行同坐标重新计算残差、再付一次 GH16 码长，与 LEFT 取短；首行只 LEFT）；短尾直接 8 bit/样本；32 B 固定开销。`up` 对应 i420.csv 的 up 列（不是 copy/span 列）。
- **移植校验 `results/parity_review_rate7.json`**：对 round6+round7 的旧流重跑估算器，RGB `rgb.csv` **105/105 行 × 25 列全等**（105 条 rgb24；包含 ref、gw、maskUp 等全部列），I420 `i420.csv` **175/175 行 × 6 列全等**（gh16、run、up、copy、spanBits、span；w8/ref 来自 rate8/QOY 基线，不由 Scan 产生，故未参与此列对比）。0 mismatch。
- round8 上 `ref_est` 与上游 QOI 实际字节 **59/59 相等**（`estimate_summary.json` 的 mismatch 列表为空）。

### 3.2 总体（估算）

| 布局 | 候选 | 流数 | 上游字节 | 上游 bpp | 候选字节 | 候选 bpp | Δ字节 | Δ% | 严格更小 | 相等 | 严格更大 |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| RGB24 | maskUp | 59 | 445,288,855 | 9.202503 | 373,124,116 | 7.711120 | −72,164,739 | **−16.2063%** | **59** | 0 | 0 |
| I420 | up | 59 | 217,455,550 | 4.494016 | 176,862,032 | 3.655096 | −40,593,518 | **−18.6675%** | **59** | 0 | 0 |

- 两候选在留出集上均为 59/59 严格小；负号表示候选比上游小。逐流明细见 `results/estimate_streams.csv`，分组汇总见 `results/estimate_summary.json`。

### 3.3 按类别（估算；实际码流逐项相同，见 §4）

**RGB24 vs QOI（maskUp）**

| 类别 | 流 | 像素 | QOI 字节 | QOI bpp | maskUp 字节 | maskUp bpp | 节省字节 | Δ% | 严格胜/平/负 | 最差胜出余量 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|---|
| photo | 24 | 189,758,406 | 280,342,843 | 11.8189 | 227,031,044 | 9.5714 | 53,311,799 | −19.0166% | 24/0/0 | r8photo03 14.6743% |
| game | 16 | 100,839,276 | 115,651,227 | 9.1751 | 104,159,675 | 8.2634 | 11,491,552 | −9.9364% | 16/0/0 | r8game14 4.6175% |
| screen | 16 | 92,151,750 | 45,639,946 | 3.9622 | 39,137,374 | 3.3976 | 6,502,572 | −14.2475% | 16/0/0 | r8screen02 7.3973% |
| window | 3 | 4,352,950 | 3,654,839 | 6.7170 | 2,796,023 | 5.1386 | 858,816 | −23.4981% | 3/0/0 | r8win00 11.3161% |
| **合计** | **59** | **387,102,382** | **445,288,855** | **9.202503** | **373,124,116** | **7.711120** | **72,164,739** | **−16.2063%** | **59/0/0** | **r8game14 4.6175%** |

**I420 vs QOY（up）**

| 类别 | 流 | 像素 | QOY 字节 | QOY bpp | up 字节 | up bpp | 节省字节 | Δ% | 严格胜/平/负 | 最差胜出余量 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|---|
| photo | 24 | 189,758,406 | 135,186,891 | 5.6993 | 113,374,429 | 4.7797 | 21,812,462 | −16.1350% | 24/0/0 | r8photo14 8.0136% |
| game | 16 | 100,839,276 | 53,153,435 | 4.2169 | 39,166,352 | 3.1072 | 13,987,083 | −26.3145% | 16/0/0 | r8game00 15.9115% |
| screen | 16 | 92,151,750 | 27,165,178 | 2.3583 | 22,756,718 | 1.9756 | 4,408,460 | −16.2283% | 16/0/0 | r8screen11 4.4166% |
| window | 3 | 4,352,950 | 1,950,046 | 3.5839 | 1,564,533 | 2.8754 | 385,513 | −19.7694% | 3/0/0 | r8win00 12.1704% |
| **合计** | **59** | **387,102,382** | **217,455,550** | **4.494016** | **176,862,032** | **3.655096** | **40,593,518** | **−18.6675%** | **59/0/0** | **r8screen11 4.4166%** |

### 3.4 余量最小的流（全部仍严格胜）

- **RGB24 maskUp 最小 6 条**：r8game14 4.6175%、r8game15 4.9193%、r8game13 5.2399%、r8game12 5.3316%、r8screen02 7.3973%、r8screen04 7.5731%。四个 3840×2160 的 game3 流余量均不到 5.4%；screen 的 snip 组余量也较薄。
- **I420 up 最小 6 条**：r8screen11 4.4166%、r8screen10 4.4452%、r8screen09 7.5928%、r8screen15 7.6051%、r8screen08 7.7217%、r8photo14 8.0136%。多个 3840×2400 桌面截图的余量仅 4.4–7.7%。
- 因而「59/59 严格胜」成立，但部分 game/screen 流的余量很薄，外推到极相似或更难的 UI/游戏画面不能保证每一流都胜；余量分布与逐流数据见 `results/estimate_streams.csv`。

### 3.5 分组维度（估算；实际与估算相同）

- RGB24 maskUp：game0 −9.893%、game1 −16.0216%、game2 −12.7343%、game3 −5.028%（均 4/4 胜）；screen_snip8 −10.3602%、screen_desktop4k8 −18.6557%（各 8/8 胜）；photo_selfie8 −19.9512%（4/4）；window_cua_r8 −23.4981%（3/3）。
- I420 up：game0 −23.8994%、game1 −23.176%、game2 −27.4957%、game3 −29.1366%（均 4/4 胜）；screen_snip8 −18.4982%、screen_desktop4k8 −14.508%（各 8/8 胜）；photo_selfie8 −17.4071%（4/4）；window_cua_r8 −19.7694%（3/3）。
- 全部匿名分组（包括每个 photo 组）及汇总见 `results/estimate_summary.json` 的 by_group 字段。

## 4. 实际码流对账（实际 = 估算 59/59）

### 4.1 I420：yuv8-codec 实际（59 条）

- 官方结果：`research/qoi-next/yuv8/results/round8_holdout.csv`（59 行）+ `round8_trace.csv`、`round8_mode_stats.csv`、`round8_summary.json`；实际码流在 ignored `bin/qoi-next-research/build-yuv8/streams/round8/<id>.yuv8`。本工作流用 `yuv8_tool decode --stream … --out …` 对 59 条流逐条独立解码并比对 raw sha256（临时输出放 ignored `bin/qoi-next-research/data/round8/actual_yuv8/decode/`，比对后删除）。
- 对账计数：**59/59** 实际字节 = up 估算 = oracle bits；**59/59** `roundtrip_exact=1`、`bits_match=1`、`single_pass_ok=1`、`decode_stats_match=1`；**59/59** 我方独立 CLI 解码的 raw sha256 与数据集 raw 相同（`actual_yuv8_summary.json`: bad=[]）；**59/59** 严格小于 QOY。所有流 `overhead_bytes=32`。
- 汇总：QOY 217,455,550 B → 实际 176,862,032 B（−40,593,518 B，−18.6675%）；按类别 photo −16.1350%、game −26.3145%、screen −16.2283%、window −19.7694%，均为全胜。
- 码流 SHA 列表 `round8_streams.sha256` 与我方 `stream_sha256` 59/59 匹配；官方 `round8_summary.json` 的 checks 与本工作流一致（cases 59、roundtrip_exact 59、bits_parity_oracle 59、single_pass 59、decode_stats 59）。
- 模式计数（59 条合计，来自 yuv8 结果）：LEFT 块 20,197,609、UP 块 8,760,664、行内零块 7,291,541、RUN 段 1,221,040、tail 块 77,661；最大行缓冲 10,304 B，最大 write_calls 200，最大单行读取 5,152 B。结果文件：`results/actual_yuv8.csv`、`results/actual_yuv8_summary.json`。

### 4.2 RGB24：rgb8-codec 实际（59 条）

- 官方结果：`research/qoi-next/rgb8/results/rgb8_round8_holdout_streams.csv`（59 行）+ `round8_holdout_summary.json`、`round8_holdout_tables.md`、`round8_holdout_verification.json`。
- 本工作流按 rgb8-codec 协调，在 CPU4 用 `rgb8_cli roundtrip <w> <h> <raw> <stream>` 独立重编码 59 条到 ignored `bin/qoi-next-research/data/round8/actual_rgb8/streams/<id>.rgb8`，再 `rgb8_cli decode` 到临时 raw 并比对原 raw sha256；**59/59** `ok=true, roundtrip=exact, stats_match=1`，**59/59** 独立解码 raw sha256/size 匹配，**59/59** `rgb8_cli info` metadata_valid；**59/59** 实际字节 = 我们的 `rgb_maskUp` 估算 = 官方 `maskup_bytes`；`overhead_bytes=32` 全部 59 条（min=max=32）。
- 汇总：QOI 445,288,855 B → 实际 373,124,116 B（−72,164,739 B，−16.2063%）；**59/59 严格小**（0 平 0 负）；payload 总 bits 2,984,977,607；官方模式计数：完整组 48,378,234 = GW8 30,304,173 + RUN 8,691,974 + MASK 8,323,221 + COPY_UP 1,058,866；原始短尾像素 76,510；QOI 索引命中 18,932,655。结果文件：`results/actual_rgb8.csv`、`results/actual_rgb8_summary.json`。
- 官方与独立结果对账（`results/actual_reconcile_summary.json`）：59 个 id 集合相同；actual_bytes、ref_bytes、maskup_bytes、payload_bits、stream_sha256、payload_crc32、header_crc32（按 16 进制数值比较，官方带 0x 前缀）、roundtrip/stats_match/mode_bits_match/maskup_equal 全部一致，mismatches=[]，all_equal=true。

### 4.3 对账总表（实际 = 估算）

| 布局 | 流 | 上游字节 | 估算候选字节 | 实际字节 | Δ字节 | Δ% | 实际严格胜/平/负 | 实际=估算 | roundtrip exact | 独立 CLI decode sha 匹配 | 对比官方 CSV |
|---|---:|---:|---:|---:|---:|---:|---|---:|---:|---:|---|
| RGB24 maskUp | 59 | 445,288,855 | 373,124,116 | 373,124,116 | −72,164,739 | −16.2063% | 59/0/0 | 59/59 | 59/59 | 59/59 | 59/59 行全一致 |
| I420 up | 59 | 217,455,550 | 176,862,032 | 176,862,032 | −40,593,518 | −18.6675% | 59/0/0 | 59/59 | 59/59 | 59/59 | 59/59 行全一致 |

- 59 项、134 流中，RGB24 59 条与 I420 59 条各有实际码流并已对账；NV12 16 条只做了上游 QOY 基线与往返（53,153,435 B），本轮没有 NV12 候选实际码流，不对 NV12 候选胜负作声明。
- `results/validation.json`（全部实际 CSV 就位后重跑）：items 59、streams 134、baseline_rows 134、estimate_rows 118、actual_rows {yuv8:59, rgb8:59}、issues=[]、passed=true。

## 5. 单遍与固定内存情况

- **I420（yuv8-codec）**：`research/qoi-next/yuv8/results/round8_trace.csv` 59/59 `single_pass_ok=1`，且 59/59 `header_first=1`、`tail_after_rows=1`、`rows_read == rows_encoded == expected_rows`、`raw_bytes_read == raw_bytes`、只追加（append_only）、无回填；最大行缓冲 10,304 B（`row_buffer_bytes`），最大 write_calls 200，头先写（首写 20 B 头）、尾在全部行编码后写（末写 12 B 尾）。yuv8 REPORT §3.3 另说明编码器按 Y→U→V 每行一次读取、只保留两条行缓冲与 64 KiB 固定输出缓冲。该 trace 由 yuv8-codec 产出，本工作流读取核对计数；深入独立审计以 round8-verify 为准。
- **RGB24（rgb8-codec）**：官方 round8 结果 CSV **没有逐事件单遍 trace 列**，本工作流也没有独立重跑单遍事件审计；仅能确认 59/59 roundtrip exact、stats_match/mode_bits_match 一致、32 B 头尾固定开销且无 payload 长度不符。rgb8-codec 的 `REPORT.md` §3 声明：Encoder::begin 只写 20 B header（header CRC 仅依赖 header），push_row 每次只接收一行并只读本行，finish 结束 pending RUN 并写 12 B tail（payload_bits 与增量 CRC 已累计），无回填；history 仅在整行处理完后复制；CLI encode 逐行 fread 后 push_row，不加载整张 raw；`test_streaming_and_sink` 用毒化行缓冲重编码与参考流逐字节相同。严格单遍/固定内存的独立代码级审计属 round8-verify（不在本工作流结论内）；本轮本工作流的独立验证范围是正确性（roundtrip/decode sha/字节对账），不是单遍事件审计。
- 本工作流未做任何性能/吞吐测量或性能结论；CPU4 绑核仅用于基线、估算器与 RGB 独立 roundtrip 的可复现运行。

## 6. 结论与局限

1. 全新留出集（59 项 134 流，无同源文件复用）支持两个方案在未见过的文件上继续成立：RGB24 maskUp 与 I420 up 均 **59/59 严格小于上游**，总字节分别节省 16.2063% 和 18.6675%，实际码流字节逐项等于估算（各 59/59）。与 review-rate7 的 105/105（−14.9%）和 169/175（−20.5%）方向一致；本轮 I420 在 59 条新流上没有出现旧集那 6 条失败项。
2. 但这不是「任何内容都必胜」的证明：最差胜出余量仅 4.62%（RGB r8game14）和 4.42%（I420 r8screen11），game3 的 4 条 4K 流 RGB 余量均 <5.4%，多个 4K 桌面截图 I420 余量 4.4–7.7%；部分边缘样本若稍有变化可能翻负。
3. 独立性是文件级而非来源级：52/59 项同文件夹不同文件，7/59 为全新文件夹（4 photo + 3 CUA window）；无新 auto 片段；window 仅 3 项；screen 是历史截图不是新 CUA 窗口；alpha_varying 3 项（8 流）仅扁平化诊断。结论不应外推到 auto、alpha 无损或全新来源域。
4. 实际码流来自 rgb8-codec 与 yuv8-codec 的官方 round8 结果；本工作流独立重跑了 RGB 的 59 条 roundtrip/decode 和 YUV 的 59 条 decode 并逐流比对 raw sha256，双方独立结果与官方 CSV 全量一致。单遍审计的适用范围见 §5（YUV trace 59/59；RGB 无逐事件 trace 列，本工作流未独立审计其单遍事件）。

## 7. 产物与复跑

### 脚本（research/qoi-next/round8-holdout/）

- `build_dataset.py`：从 round6/7 manifest 排除旧源，写 ignored `bin/qoi-next-research/data/round8/{raw, manifest.json, streams.tsv}` 与匿名 `results/{dataset_items.csv,dataset_stats.json}`。Windows `py -3` + Pillow 11.0.0 + numpy 1.26.3；约 112 秒。
- `build_baseline.sh` + `baseline.cpp`：WSL g++ 16.2.1 编译上游 QOI/QOY 基线（输出到 ignored `bin/qoi-next-research/data/round8/build/`）。
- `estimator.cpp`：review-rate7 rgb.ps1/i420.ps1 的 C++ 精确移植；`parity_tools.py`：生成 round6+7 parity TSV 并输出 `results/parity_review_rate7.json`。
- `summarize_estimates.py`：合并基线+估算，输出 `results/{estimate_streams.csv,estimate_summary.json}`。
- `verify_actual_yuv8.py`：读取 yuv8-codec round8 CSV，逐条独立 decode、sha 对账，写 `results/{actual_yuv8.csv,actual_yuv8_summary.json}`。
- `verify_actual_rgb8.py`：用 rgb8_cli 在 CPU4 独立 roundtrip/decode 59 条、写码流到 ignored `bin/qoi-next-research/data/round8/actual_rgb8/streams/`，写 `results/{actual_rgb8.csv,actual_rgb8_summary.json}`。
- `reconcile_official.py`：对比两套官方 round8 CSV 与我方独立 actual CSV，写 `results/actual_reconcile_summary.json`。
- `validate_holdout.py`：哈希/规模/基线/估算/实际完整性校验，写 `results/validation.json`（passed=true，issues=[]）。

### 关键结果文件（research/qoi-next/round8-holdout/results/）

- `dataset_items.csv`、`dataset_stats.json`：匿名 59 项清单、类别/分组/尺寸/alpha/raw 字节与 sha256、缺口与独立性统计。
- `upstream_baseline.csv`：134 流上游 QOI/QOY 完整字节与 bpp。
- `est_review_rate7.csv`：59 RGB + 59 I420 的全部估算列（含 maskUp、up 及中间候选列）。
- `estimate_streams.csv`、`estimate_summary.json`：逐流与汇总（wins/losses/delta/最差余量）。
- `parity_review_rate7.json`：旧集 105/105×25 与 175/175×6 的精确复算证据。
- `actual_yuv8.csv`、`actual_yuv8_summary.json`；`actual_rgb8.csv`、`actual_rgb8_summary.json`；`actual_reconcile_summary.json`。
- `validation.json`、`ENV.txt`。

### 复跑命令（WSL，工作树根目录）

```bash
py -3 research/qoi-next/round8-holdout/build_dataset.py                          # Windows PowerShell 下运行（需要本地源图片目录）
bash research/qoi-next/round8-holdout/build_baseline.sh
taskset -c 4 bin/qoi-next-research/data/round8/build/holdout_baseline --tsv bin/qoi-next-research/data/round8/streams.tsv --out research/qoi-next/round8-holdout/results/upstream_baseline.csv
g++ -O2 -std=c++17 -DNDEBUG research/qoi-next/round8-holdout/estimator.cpp -o bin/qoi-next-research/data/round8/build/qoi_estimator
python3 research/qoi-next/round8-holdout/parity_tools.py
taskset -c 4 bin/qoi-next-research/data/round8/build/qoi_estimator --tsv bin/qoi-next-research/data/round8/parity_rate7_streams.tsv --out bin/qoi-next-research/data/round8/estimates_parity_rate7.csv
python3 research/qoi-next/round8-holdout/parity_tools.py check bin/qoi-next-research/data/round8/estimates_parity_rate7.csv bin/qoi-next-research/review-rate7/rgb.csv bin/qoi-next-research/review-rate7/i420.csv
taskset -c 4 bin/qoi-next-research/data/round8/build/qoi_estimator --tsv bin/qoi-next-research/data/round8/streams.tsv --out research/qoi-next/round8-holdout/results/est_review_rate7.csv
python3 research/qoi-next/round8-holdout/summarize_estimates.py
python3 research/qoi-next/round8-holdout/verify_actual_yuv8.py
python3 research/qoi-next/round8-holdout/verify_actual_rgb8.py
python3 research/qoi-next/round8-holdout/reconcile_official.py
python3 research/qoi-next/round8-holdout/validate_holdout.py
```

- 环境：WSL2 Linux 6.18.58.1-microsoft-standard-WSL2 x86_64，g++ (GCC) 16.2.1，Python 3.14.10；数据构建用 Windows Python 3.10.11 + Pillow 11.0.0 + numpy 1.26.3。运行期 loadavg 较高（记录于 `results/ENV.txt`），但本工作流只报告正确性/字节，无性能结论。
- 上游/官方实际结果的来源：`research/qoi-next/yuv8/results/round8_holdout.csv`、`round8_trace.csv`、`round8_mode_stats.csv`、`round8_summary.json`、`round8_streams.sha256`；`research/qoi-next/rgb8/results/rgb8_round8_holdout_streams.csv`、`round8_holdout_summary.json`、`round8_holdout_verification.json`。本报告不修改这些目录。
