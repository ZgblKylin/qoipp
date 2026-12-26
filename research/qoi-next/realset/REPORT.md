# QOI Next 第六轮：真实素材测试集与基线基准（realset）

日期：2026-12-26（Asia/Shanghai）。范围：task-32 / realset（CPU5）。本轮只新增 research/qoi-next/realset/ 与 ignored bin/qoi-next-research/{build-realset,data/round6}；未改动用户未提交的 docs/qoi-next-validation-5.md、qoi-next-plan.md、research/qoi-next/PLAN.md 等文件，未 git add / commit / stage。原始素材和逐项 raw、映射表只在 ignored bin/；本报告与所有 CSV/JSON 只含匿名 ID 与匿名 bucket（auto_camXX_fYY、winXX、gameXX、photoXX）。本机来源名、游戏/照片目录名与窗口标题不在本报告出现。

## 结论摘要

> **用户复核（2026-12-26）的硬性约束**：候选完整码流尺寸必须严格小于上游 QOI/QOY；本报告 0/196 条流更小＝196/196 全部更大，因此当前块方案**未通过尺寸硬约束**，速度与几何优化不能替代压缩率收益；后续先回到算法压缩率验证，详见 [PLAN 第七轮重点](../PLAN.md#第七轮重点码流尺寸硬约束) 与 [第六轮报告](../../../docs/qoi-next-validation-6.md#0-用户复核后的硬性约束2026-12-26)。

1. **数据集**：从用户给出的真实源建立 **118 items / 196 个布局 raw / 523,473,704 px / 1,644,433,628 B**：auto 70 帧（7 相机 × 10 帧）、CUA 真实窗口 16 张、游戏截图 16 张（4 个来源 × 4）、照片 16 张（12 个分组，覆盖全部用户点名文件夹；"本机照片"未找到，已记录）。全部在 ignored bin。
2. **码率（全量筛查 196 条布局流）**：{2,4,5} 相对 {2,4} 全部 196/196 条流都更小，964,200,757 → 894,155,035 B（−70,045,722 B，−7.27%）。4K auto I420（20 帧）6.2488 → **5.9049 bpp**（−5.50%），低于同轮 LZ4 6.5368，高于原版 QOY 4.9646（1.189×）；20 帧中 14 帧 <6 bpp。1920×1536 的 50 帧为 7.7050 → 7.0653 bpp。
3. **真实窗口（重点）**：geometry 的任意宽高 420 解码把非 32 对齐窗口 I420 从不带 geometry 的 lean-hot 提升到 **1943 MP/s（2_4_5，三轮加权中位；hot 676，2.87×）**；9 张 alpha 诊断窗口的 I420 为 2590 vs 1082（2.39×）。16 张窗口中 11 张（opaque 4/7，alpha 诊断 7/9）三轮均 ≥2G。**RGB24 仍是约 0.51G（opaque）/0.52G（alpha 诊断），geometry 对 RGB24 无改动**。窗口码率与编码仍明显落后于 QOI/LZ4。
4. **几何候选 vs QOI/QOY**：**0/196 条布局流** bpp 小于对应 QOI（RGB24）或 QOY（I420/NV12）。4K auto 是相对最接近的（QOY 的 1.19×）；真实窗口 RGB24 为 QOI 的 1.62×（opaque）/2.05×（alpha 诊断），逐项中位 2.45×（范围 1.33–5.70×）。真实游戏/照片也不及 QOI/QOY。块内预测路线主要适用于视频帧，不适合作为真实 UI 的文字/平面主路线。
5. **4K auto 解码**：代表性 4 条 4K 项（2 相机 × f00/f05；I420）三轮加权几何解码 2_4_5 为 1203/1421/1468（中位 1421 MP/s），2_4 中位 1619；LZ4 1638/QOY 188。**本轮 0/4 项三轮均 ≥2G**；测试窗口 loadavg 6.4–9.5（与其他工作流并发），不是安静窗口。早先 3 样本 pilot（load≈5）cam01_f00 I420 2_4 约 1.95–1.97G，说明负载影响明显；本轮不将 4K 2G 达标写成已证。
6. **编码 vs LZ4（三指标逐轮）**：{2,4,5}/I420 总体（39 项）三轮全过 24/39（61.5%）；NV12 13/15（86.7%）；RGB24 7/30（23.3%）。4K auto 全部 4/4 项三轮全过（两个档位、I420/NV12 均 100%）；真实窗口 opaque RGB24 0/7、I420 2/7，alpha 诊断 I420 1/9；照片 I420 8/8。
7. **alpha 缺口**：窗口 16 张中 9 张、游戏 16 张中 3 张的 alpha 不是全 255（共 12 项）。这些项的 RGB24/I420/NV12 是把 alpha 扁平化到 RGB(32,36,43) 的**诊断输入**，不是 alpha 无损结果，也不当作真实像素质量；RGBA32/YUVA420P/NV12A alpha 路径不在本轮范围。
8. **FIFO 缺口**：当前 dict-tiers 仅有 420 平面字典，没有 RGB24 字典；真实窗口 RGB24 的 FIFO h256x2 收益无法验证。本轮只给 geometry/lean-hot（无字典）的 I420 诊断与 RGB24 数据，**不声称 FIFO 在真实 UI 的收益**；需要扩展 RGB 字典后再测。

## 1. 数据清单（匿名）

源目录以只读方式通过 ignored round6/sources/ 匿名符号链接引用：auto、windows、game0..game3、photo_root 与 photo_g*。源路径到匿名 ID 的完整映射只在 ignored bin/qoi-next-research/data/round6/manifest.json 与 source_inventory.json。

| category | items | 布局流 | 像素（每项一次） | raw 字节（所有布局） | 来源说明 |
|---|---:|---|---:|---:|---|
| auto | 70 | I420×70 + NV12×14 = 84 | 313,344,000 | 564,019,200 | H.265 7 路 × 10 帧；2 路 3840×2160 + 5 路 1920×1536 |
| window | 16 | RGB24×16 + I420×16 = 32 | 19,646,570 | 88,418,894 | CUA 实际桌面窗口截图（PNG） |
| game | 16 | RGB24×16 + I420×16 + NV12×16 = 48 | 89,875,328 | 539,258,000 | 4 个匿名游戏来源各 4 张截图 |
| photo | 16 | RGB24×16 + I420×16 = 32 | 100,607,806 | 452,737,534 | 12 个匿名分组的实拍照片 |
| **合计** | **118** | **196 个 raw 文件** | **523,473,704** | **1,644,433,628** | |

### 1.1 auto（70 帧，全部 I420；每相机 f00/f05 另 NV12 共 14）

- 逐路实测（ffprobe + ffmpeg 解码字节数）：
  - cam00：3840×2160，10 帧；cam01：3840×2160，10 帧。
  - cam02、cam03、cam04、cam05、cam06：1920×1536，各 10 帧。
  - 合计 70 帧（20 帧 4K + 50 帧 1920×1536）。**任务说明写"7 相机各 10 帧，4K"，实际只有 2 路是 4K；与源不符处按实测记录，不修改源。**
- 像素格式 yuvj420p；ffmpeg rawvideo 以 yuvj420p 输出与 yuv420p 输出 md5 相同（用 cam00 验证：两者逐字节一致），因此 I420 为不经范围缩放的原始解码样本。每帧 3840×2160 I420=12,441,600 B；1920×1536=4,423,680 B。
- NV12 由同帧 I420 仅交错 UV 得到；每相机第 0、5 帧。全部 70 个 I420 raw 的字节数与帧数、每帧尺寸核对通过。

### 1.2 window（16 张 CUA 截图，RGB24 + I420）

- 16 张均为 CUA 后台截图 PNG；尺寸 800×548 到 2058×833（其中 7 张 2058×833；另有 1600×1000、1282×721、1202×832、1118×698、1125×634×2、1074×723、1115×628 等，大多不是 32 的倍数或偶高）。匿名 ID 为 win00..win15。
- 10 张 PNG 带 alpha 通道；其中仅 win02 的 alpha 全 255，其余 **9 张 alpha<255**（详见 §1.5）。全不透明项按 RGB24；alpha 非不透明项按扁平化诊断（§1.5）。
- 原始文件未改动，仅只读解码。

### 1.3 game（16 张，4 个匿名来源 × 4；RGB24 + I420 + NV12）

- 匿名 ID game00..game15；group 为 game0..game3（映射仅在 ignored manifest）。
- 尺寸覆盖：1350×2925（竖屏）、1480×1079（奇高）、1500×1981（奇高）、2560×1440、3440×1440、3549×1702（奇宽）、3840×1824、3840×2400、3840×2160 等；每个来源 4 个不同分辨率优先抽样。
- 10 张带 alpha 通道；其中 3 张 alpha<255（game07 4.90%，game08 64.16%，game10 64.02%，见 §1.5），其余带 A 的 7 张 alpha 全 255。

### 1.4 photo（16 张，12 个分组；RGB24 + I420；全部不透明）

- 分组：photo_root 2、photo_g2010 2、photo_g2013 2、photo_g2014a 1、photo_g2014b 1、photo_g2016 2、photo_g2011 1、photo_gclass 1、photo_gtonghai 1、photo_gxilongtan 1、photo_gamp 1、photo_gcats 1 = 16 张；覆盖用户点名的全部文件夹（含 2014 的两个子目录），root 取 2 张。
- 尺寸：3648×2736×5、2976×1984×2、1024×768×2、1024×1280、1280×1024、3840×2160、3232×1167（奇高）、2736×3648（竖）、7641×1142（奇宽全景）、440×8925（奇宽/奇高长条）。共 100,607,806 px。
- **"本机照片"未找到**：E:/OneDrive/Pictures 下无同名目录；C:/Users/.../Pictures 仅 Screenshots。E:/OneDrive/Pictures 下存在 Camera Roll，但按用户说明只标注"本机照片"缺失，未用 Camera Roll 冒充或替代。

### 1.5 alpha 统计与处理

- 118 项中 **20 项带 alpha 通道**（window 10、game 10）；其中 **12 项 alpha 非全 255**（window 9、game 3），另 8 项（window 的 win02 + game 7 张）alpha 全 255，可按不透明处理（丢弃恒 255 的 A 不改变像素）。
- 12 项 alpha 诊断明细节：

| id | 类别/分组 | 尺寸 | alpha_min | 非不透明占比 | 全透明像素数 |
|---|---|---:|---:|---:|---:|
| win01 | window_alpha_diag | 1600×1000 | 8 | 0.33% | 0 |
| win03 | window_alpha_diag | 1282×721 | 14 | 0.44% | 0 |
| win04 | window_alpha_diag | 2058×833 | 162 | 3.88% | 0 |
| win07 | window_alpha_diag | 1202×832 | 35 | 0.41% | 0 |
| win08 | window_alpha_diag | 1118×698 | 0 | 4.15% | 132 |
| win09 | window_alpha_diag | 1125×634 | 20 | 0.50% | 0 |
| win10 | window_alpha_diag | 1125×634 | 20 | 0.50% | 0 |
| win12 | window_alpha_diag | 1074×723 | 20 | 0.47% | 0 |
| win13 | window_alpha_diag | 1115×628 | 20 | **95.11%** | 0 |
| game07 | game_alpha_diag | 2560×1440 | 155 | 4.90% | 0 |
| game08 | game_alpha_diag | 3549×1702 | 0 | 64.16% | 1767 |
| game10 | game_alpha_diag | 3840×1824 | 0 | 64.02% | 35444 |

- 处理：alpha 非全 255 时，RGB24 = round((src·a + (32,36,43)·(255−a))/255)（与 corpus 同口径的扁平化诊断）；I420/NV12 再由该 RGB24 按数据集统一转换生成。**它们不代表原透明窗口/透明游戏截图在真实合成背景下的像素，也不是任何 alpha 编解码结果。** alpha 项全部单列为 window_alpha_diag / game_alpha_diag，不混入 opaque 结论。

### 1.6 数据转换口径

- RGB→I420（仅数据集制备）：BT.601 limited-range 整数近似（Y=((66R+129G+25B+128)>>8)+16；U=((-38R−74G+112B+128)>>8)+128；V=((112R−94G−18B+128)>>8)+128；2×2 box 平均 chroma，奇宽高 edge 填充；布局 Y|U|V）。与第三轮 corpus 的 i420_from_rgb 相同。
- NV12：同 Y 与 chroma 样本，布局 Y|interleaved UV。照片/窗口未生成 NV12（逻辑样本与 I420 相同）；auto 与 games 覆盖 NV12。
- 全量 dataset stats 见 [results/dataset_stats.json](results/dataset_stats.json)、逐项匿名清单见 [results/dataset_items.csv](results/dataset_items.csv)。原始 manifest（含来源名）只在 ignored bin，未复制进 research。

## 2. 基准方法

- 单程序 realset_bench.cpp，WSL2 x86-64，g++ 16.2.1 -O2 -DNDEBUG -std=c++14（SSE2 基线；未用 AVX2/AVX-512 专用路径），绑 **CPU5**。主机 i9-9900K、16 逻辑核；perf_event_open 可用，全部轮次 perf_multiplexed_any=false。liblz4 1.11.1。
- 候选流：geometry 编码器生成（每项/布局/策略；与未改 lean-hot 编码器逐字节相同）。解码候选：geometry 解码器（geom，任意宽高 420 SIMD，RGB24 与原 lean-hot 同一实现）与未改 lean-hot 解码器（hot）；档位 {2,4}、{2,4,5}；无字典、alpha=0、单 Slice、16 样本块、LEFT、SIMD unpack。32 B 帧头计入 bpp。
- 对照（同轮、同 item/layout/策略）：LZ4 Frame（level 0，64KB linked block，无 content checksum）；QOI 原版（third_party/qoi.h，经 benchmark/qoi_ref.cpp arena）仅 RGB24；QOY 原版（third_party/qoy.h，经 benchmark/qoy_ref.c arena）仅 I420/NV12、3 通道 YCbCr420A 块交错。QOY 的编码/解码计时包含平面↔QOY 块的转换（qoypp_bench::layout_to_blocks/blocks_to_layout）；QOI 原生 RGB24 无转换。QOI/QOY 均为参照实现，不是优化基线。
- 指标：bpp = 8×完整流字节/像素；MP/s = 像素数/CLOCK_MONOTONIC_RAW 中位数 ns；P95 = 每项 25 样本 P95（聚合表为项中位数）；instr/B = perf instructions 中位数 / raw 布局输入字节（不是码流字节）；另记 branches/B、branch-misses/B、hw cycles/B 于逐项 CSV。每样本（含 warmup）输出逐字节校验；每项/布局/策略预检 geometry 编码 = lean-hot 编码、hot/geom SIMD 往返。
- 两次运行：
  1. **全量筛查 screen.json**：118 items × 可用布局 × 2 策略，1 sample、warmup 0，共 1960 行（196 项-布局对 × 10 op），只用于码率、覆盖和正确性；每行 1 次验证。loadavg 4.49→9.48，其单样本速度不用于结论。
  2. **代表性 3 轮**：39 items（auto 9、window 16、game 6、photo 8），每轮 84 item-layout 对 × 10 op = 840 行，25 samples + 3 warmup；3 轮共 2520 行、70,560 次 op 调用验证（840×28×3）。逐轮 loadavg 记录于下；测试期间有并发工作流负载，不是安静窗口。

| 轮次 | UTC 开始 | CPU | samples/warmup | 行数 | loadavg 开始 → 结束 | perf multiplexed |
|---:|---|---:|---|---:|---|---|
| 1 | 2026-12-25T19:25:45Z | 5 | 25/3 | 840 | 9.54 → 8.26 | false |
| 2 | 2026-12-25T19:32:14Z | 5 | 25/3 | 840 | 8.26 → 6.48 | false |
| 3 | 2026-12-25T19:38:36Z | 5 | 25/3 | 840 | 6.44 → 4.26 | false |

- 代表性 39 items：auto：cam00/cam01 的 f00 与 f05（4 条 4K，I420+NV12），cam02..cam06 的 f00（5 条 1920×1536，I420+NV12）；window：全部 16 张（RGB24+I420）；game：game00、game04、game07（alpha 诊断）、game08（alpha 诊断）、game11、game12（4 个匿名来源均覆盖）；photo：photo00、photo01、photo02、photo05、photo06、photo08、photo12、photo15（覆盖 root、2010、2013、2014a、2016、tonghai、cats 与多个奇尺寸）。

## 3. 结果

### 3.1 码率（全量 118 items / 196 条布局流，筛查）

| bucket | layout | n | 2_4 bpp | 2_4_5 bpp | Δ% | LZ4 bpp | 参照 | 参照 bpp | 2_4_5/参照（加权） | 逐项比值中位 | 2_4_5 ≥6bpp |
|---|---|---:|---:|---:|---:|---:|---|---:|---:|---:|---:|
| auto_3840x2160 | i420 | 20 | 6.2488 | 5.9049 | −5.50 | 6.5368 | qoy | 4.9646 | 1.189 | 1.197 | 6/20 |
| auto_3840x2160 | nv12 | 4 | 6.1565 | 5.8150 | −5.55 | 6.5999 | qoy | 4.8863 | 1.190 | 1.197 | 1/4 |
| auto_1920x1536 | i420 | 50 | 7.7050 | 7.0653 | −8.30 | 7.6374 | qoy | 6.3451 | 1.114 | 1.106 | 39/50 |
| auto_1920x1536 | nv12 | 10 | 7.5891 | 6.9435 | −8.51 | 7.6875 | qoy | 6.2080 | 1.118 | 1.114 | 7/10 |
| window_opaque | i420 | 7 | 4.3809 | 4.1100 | −6.18 | 3.7690 | qoy | 3.0932 | 1.329 | 1.476 | 1/7 |
| window_opaque | rgb24 | 7 | 10.3850 | 9.7953 | −5.68 | 8.1353 | qoi | 6.0638 | 1.615 | 1.816 | 6/7 |
| window_alpha_diag | i420 | 9 | 3.6347 | 3.4768 | −4.35 | 2.2565 | qoy | 2.2999 | 1.512 | 2.061 | 2/9 |
| window_alpha_diag | rgb24 | 9 | 8.1685 | 7.9023 | −3.26 | 4.6707 | qoi | 3.8546 | 2.050 | 4.552 | 3/9 |
| game_opaque | i420 | 13 | 5.3980 | 5.1728 | −4.17 | 6.5695 | qoy | 4.2412 | 1.220 | 1.263 | 3/13 |
| game_opaque | nv12 | 13 | 5.3980 | 5.1728 | −4.17 | 6.6786 | qoy | 4.2412 | 1.220 | 1.263 | 3/13 |
| game_opaque | rgb24 | 13 | 12.9333 | 12.3988 | −4.13 | 17.3083 | qoi | 9.2636 | 1.338 | 1.360 | 13/13 |
| game_alpha_diag | i420 | 3 | 4.7295 | 4.5309 | −4.20 | 5.4209 | qoy | 3.5805 | 1.265 | 1.317 | 1/3 |
| game_alpha_diag | nv12 | 3 | 4.7295 | 4.5309 | −4.20 | 5.4808 | qoy | 3.5805 | 1.265 | 1.317 | 1/3 |
| game_alpha_diag | rgb24 | 3 | 10.4309 | 9.9309 | −4.79 | 13.8593 | qoi | 7.3378 | 1.353 | 1.381 | 3/3 |
| photo | i420 | 16 | 8.0675 | 7.3651 | −8.71 | 9.5196 | qoy | 5.9824 | 1.231 | 1.250 | 15/16 |
| photo | rgb24 | 16 | 19.5713 | 17.5049 | −10.56 | 20.8277 | qoi | 12.9254 | 1.354 | 1.335 | 16/16 |

读法/要点：
- 全部 196/196 条流 {2,4,5} 省字节；总字节 964,200,757→894,155,035（−70,045,722 B，−7.27%）。按类别省：auto −6.99%（84 流）、window −4.94%（32 流）、game −4.21%（48 流）、photo −10.02%（32 流）。
- **与 LZ4 比码率**：auto 84/84 几何更小；game 13/16 RGB24、14/16 I420、14/16 NV12 更小；photo 14/16 RGB24、16/16 I420 更小；**window RGB24 0/16 更小（几何是 LZ4 的 1.01–6.63×），window I420 仅 3/16 更小（0.94–4.64×）**。屏幕/平面 UI 仍是 LZ4/QOI 的强区。
- **与 QOI/QOY 比**：0/196 条流更小。auto 与 QOY 最接近（加权 1.11–1.19×），真实 UI 最远（window RGB24 逐项中位 2.45×，最高 5.70×）。照片 I420 1.231× QOY，RGB24 1.354× QOI；游戏 420 1.220× QOY、RGB24 1.338× QOI。
- 4K auto 20 帧 I420 中 14/20 <6bpp（6.2488→5.9049 加权）；1920×1536 相机 50 帧为 7.0653 bpp（39/50 ≥6bpp，即 11/50 <6bpp）。相机间差异大于同相机帧间差异（cam00 各帧 5.80–5.94，cam01 5.45–6.15；1920×1536 相机均值 7.07）。
- 逐项见 [results/all_streams.csv](results/all_streams.csv)；分组表见 [results/all_streams_summary.csv](results/all_streams_summary.csv)。

### 3.2 解码吞吐（代表性 39 items，25 样本×3 轮）

表列加权 MP/s 为 Σ像素/Σ项中位耗时（每轮），同行同轮交错测量；三轮中位为三轮加权值的中位数；instr/B 为三轮加权中位；P95 为项 P95 的项中位数（µs）。

| bucket | layout | n | geom 2_4 r1/r2/r3 → 中位 | geom 2_4_5 r1/r2/r3 → 中位 | hot 2_4_5 中位 | LZ4 dec 中位 | QOI/QOY dec 中位 | geom 2_4_5 instr/B | geom 2_4_5 P95 µs |
|---|---|---:|---|---|---:|---:|---:|---:|---:|
| auto_3840x2160 | i420 | 4 | 1163/1629/1619 → 1619 | 1203/1421/1468 → 1421 | 1380 | 1638 | 188 | 2.553 | 11678.2 |
| auto_3840x2160 | nv12 | 4 | 1254/1437/1781 → 1437 | 1193/1233/1446 → 1233 | 1235 | 1523 | 167 | 2.602 | 10933.9 |
| auto_1920x1536 | i420 | 5 | 1627/1585/1860 → 1627 | 1284/1225/1404 → 1284 | 1283 | 1876 | 163 | 2.796 | 3987.7 |
| auto_1920x1536 | nv12 | 5 | 1626/1531/1762 → 1626 | 1262/1223/1397 → 1262 | 1315 | 1840 | 160 | 2.847 | 3958.5 |
| window_opaque | rgb24 | 7 | 516/646/586 → 586 | 472/570/511 → 511 | 501 | 1477 | 191 | 6.443 | 4639.8 |
| window_opaque | i420 | 7 | 2383/2548/2512 → 2512 | 1901/2063/1943 → 1943 | 676 | 2536 | 245 | 1.857 | 1295.1 |
| window_alpha_diag | rgb24 | 9 | 564/594/617 → 594 | 515/521/573 → 521 | 538 | 1408 | 241 | 6.318 | 1824.5 |
| window_alpha_diag | i420 | 9 | 2748/2944/3020 → 2944 | 2414/2590/2641 → 2590 | 1082 | 3066 | 274 | 1.680 | 404.0 |
| game_opaque | rgb24 | 4 | 390/395/430 → 395 | 355/345/385 → 355 | 344 | 705 | 97 | 7.471 | 14611.4 |
| game_opaque | i420 | 4 | 1292/1560/1554 → 1554 | 1240/1406/1382 → 1382 | 537 | 1170 | 216 | 3.014 | 4311.5 |
| game_opaque | nv12 | 4 | 1341/1407/1648 → 1407 | 1131/1233/1476 → 1233 | 498 | 1071 | 197 | 3.079 | 4597.6 |
| game_alpha_diag | rgb24 | 2 | 437/461/443 → 443 | 385/405/391 → 391 | 386 | 737 | 120 | 7.622 | 16617.6 |
| game_alpha_diag | i420 | 2 | 1523/1626/1705 → 1626 | 1328/1373/1482 → 1373 | 457 | 1395 | 239 | 2.988 | 5005.9 |
| game_alpha_diag | nv12 | 2 | 1497/1866/1623 → 1623 | 1282/1608/1376 → 1376 | 438 | 1380 | 221 | 3.065 | 6478.2 |
| photo | rgb24 | 8 | 381/386/470 → 386 | 301/303/393 → 303 | 309 | 824 | 89 | 7.626 | 19942.4 |
| photo | i420 | 8 | 1406/1456/1828 → 1456 | 1163/1106/1415 → 1163 | 526 | 1521 | 175 | 2.906 | 7843.7 |

要点（2_4_5，三轮加权中位）：
- **geometry 对非 32 对齐/奇几何的 420 提升明显**：window_opaque I420 1943 vs hot 676（2.87×），window_alpha_diag I420 2590 vs 1082（2.39×），game_opaque I420 1382 vs 537（2.58×），game_alpha_diag I420 1373 vs 457（3.00×），photo I420 1163 vs 526（2.21×）。几何 instr/B 也大幅下降（如 window opaque I420 1.857；hot 通常 4–8）。
- **宽度为 32 倍数且高偶的 auto 4K/1920×1536**：geom 与 hot 同一原快路径（比值 0.96–1.03×，噪声范围）；auto 4K I420 2_4_5 1421 中位（hot 1380，LZ4 1638，QOY 188）；未达 2G（详见 §3.4）。
- **RGB24**：geometry 未改此路径，hot 与 geom instr/B 完全相同；速度比约 0.97–1.03×（噪声）。RGB24 解码 303–594 MP/s，远低于 LZ4（705–1477）与 420 候选；真实窗口/照片/游戏 RGB24 均不达 2G。
- **≥2G 项数（三轮均 ≥2000 MP/s）**：2_4_5 下 window_opaque I420 4/7、window_alpha_diag I420 7/9；其余 bucket 0/n（auto4K 0/4、auto1536 0/5、game opaque 0/4、game alpha 0/2、photo 0/8）；RGB24 全部 0。2_4 相比 2_4_5 略快，但同一组达标项（2_4 window opaque I420 6/7、alpha diag 8/9）。
- 逐项三轮中位、各轮数值、P95、instr/B 见 [results/rep_items.csv](results/rep_items.csv)；逐项比值见 [results/rep_vs_baseline.csv](results/rep_vs_baseline.csv)。

### 3.3 编码吞吐与 LZ4 三指标

| bucket | layout | n | geom enc 2_4 中位 | geom enc 2_4_5 中位 | LZ4 enc 中位 | QOI/QOY enc 中位 | geom 2_4_5 enc instr/B | geom 2_4_5 enc P95 µs |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| auto_3840x2160 | i420 | 4 | 700 | 616 | 350 | 175 | 6.862 | 18728.3 |
| auto_3840x2160 | nv12 | 4 | 662 | 585 | 328 | 166 | 6.991 | 19318.5 |
| auto_1920x1536 | i420 | 5 | 774 | 553 | 343 | 130 | 7.324 | 10909.0 |
| auto_1920x1536 | nv12 | 5 | 743 | 588 | 370 | 141 | 7.437 | 8098.2 |
| window_opaque | rgb24 | 7 | 485 | 418 | 340 | 152 | 7.406 | 5031.1 |
| window_opaque | i420 | 7 | 1212 | 980 | 629 | 238 | 4.505 | 2924.3 |
| window_alpha_diag | rgb24 | 9 | 475 | 443 | 428 | 186 | 7.154 | 2181.2 |
| window_alpha_diag | i420 | 9 | 1380 | 1208 | 788 | 276 | 3.947 | 764.3 |
| game_opaque | rgb24 | 4 | 264 | 245 | 140 | 88 | 10.622 | 30299.6 |
| game_opaque | i420 | 4 | 521 | 474 | 251 | 225 | 9.177 | 11589.0 |
| game_opaque | nv12 | 4 | 472 | 456 | 237 | 190 | 9.304 | 12054.3 |
| game_alpha_diag | rgb24 | 2 | 255 | 235 | 159 | 103 | 11.641 | 28711.4 |
| game_alpha_diag | i420 | 2 | 602 | 522 | 274 | 219 | 8.962 | 13859.2 |
| game_alpha_diag | nv12 | 2 | 560 | 499 | 287 | 214 | 9.058 | 12508.1 |
| photo | rgb24 | 8 | 312 | 236 | 160 | 69 | 9.999 | 23481.2 |
| photo | i420 | 8 | 751 | 569 | 291 | 142 | 6.991 | 12516.0 |

- 编码吞吐整体：geometry 较 LZ4 快约 1.0–2.0×（加权中位；如 auto 4K I420 616 vs 350=1.76×，photo I420 569 vs 291=1.96×，window opaque RGB24 418 vs 340=1.23×），但码率不一定更小；QOY/QOI 参照编码吞吐仅 69–276 MP/s。
- **三指标同轮通过**（完整字节数、耗时、instr/B 均严格更低才记该轮通过；每项每轮取同轮 geom 2_4/2_4_5 对应 LZ4）：

| bucket | layout | policy | n | bytes 更低 | 逐轮通过 r1/r2/r3 | 轮通过合计 | 三轮全过 |
|---|---|---|---:|---:|---|---:|---:|
| auto_3840x2160 | i420 | 2_4 | 4 | 4/4 | 4/4/4 | 12/12 | 4/4 (100%) |
| auto_3840x2160 | i420 | 2_4_5 | 4 | 4/4 | 4/4/4 | 12/12 | 4/4 (100%) |
| auto_3840x2160 | nv12 | 2_4 | 4 | 4/4 | 4/4/4 | 12/12 | 4/4 (100%) |
| auto_3840x2160 | nv12 | 2_4_5 | 4 | 4/4 | 4/4/4 | 12/12 | 4/4 (100%) |
| auto_1920x1536 | i420 | 2_4 | 5 | 2/5 | 2/2/2 | 6/15 | 2/5 (40%) |
| auto_1920x1536 | i420 | 2_4_5 | 5 | 5/5 | 5/5/5 | 15/15 | 5/5 (100%) |
| auto_1920x1536 | nv12 | 2_4 | 5 | 5/5 | 5/5/5 | 15/15 | 5/5 (100%) |
| auto_1920x1536 | nv12 | 2_4_5 | 5 | 5/5 | 5/5/5 | 15/15 | 5/5 (100%) |
| window_opaque | rgb24 | 2_4 | 7 | 0/7 | 0/0/0 | 0/21 | 0/7 (0%) |
| window_opaque | rgb24 | 2_4_5 | 7 | 0/7 | 0/0/0 | 0/21 | 0/7 (0%) |
| window_opaque | i420 | 2_4 | 7 | 0/7 | 0/0/0 | 0/21 | 0/7 (0%) |
| window_opaque | i420 | 2_4_5 | 7 | 2/7 | 2/2/2 | 6/21 | 2/7 (29%) |
| window_alpha_diag | rgb24 | 2_4 | 9 | 0/9 | 0/0/0 | 0/27 | 0/9 (0%) |
| window_alpha_diag | rgb24 | 2_4_5 | 9 | 0/9 | 0/0/0 | 0/27 | 0/9 (0%) |
| window_alpha_diag | i420 | 2_4 | 9 | 0/9 | 0/0/0 | 0/27 | 0/9 (0%) |
| window_alpha_diag | i420 | 2_4_5 | 9 | 1/9 | 1/1/1 | 3/27 | 1/9 (11%) |
| **ALL** | rgb24 | 2_4 | 30 | 9/30 | 8/8/8 | 24/90 | 8/30 (27%) |
| **ALL** | rgb24 | 2_4_5 | 30 | 10/30 | 7/7/7 | 21/90 | 7/30 (23%) |
| **ALL** | i420 | 2_4 | 39 | 19/39 | 18/18/18 | 54/117 | 18/39 (46%) |
| **ALL** | i420 | 2_4_5 | 39 | 25/39 | 24/24/24 | 72/117 | 24/39 (62%) |
| **ALL** | nv12 | 2_4 / 2_4_5 | 15 | 14/15 | 13/13/13 | 39/45 | 13/15 (87%) |

- 各 bucket 精确行（含 game 与 photo）见 [results/rep_encode_vs_lz4_summary.csv](results/rep_encode_vs_lz4_summary.csv)；上表只摘录关键 bucket 与 ALL。要点：**4K auto 是编码唯一几乎全过 LZ4 三指标的类别**；真实窗口 opacity RGB24 0/16 三轮全过（opaque 0/7、alpha 0/9），I420 仅 3/16（opaque 2/7、alpha 1/9）；照片 I420 8/8 全过；游戏 opaque 2/4 RGB24、3/4 I420/NV12；alpha 游戏 1/2。ALL 混合了 alpha 诊断与不等量类别，只作总量参考，不能替代 bucket 细表。
- 逐项三指标见 [results/rep_encode_vs_lz4.csv](results/rep_encode_vs_lz4.csv)；汇总见 [results/rep_encode_vs_lz4_summary.csv](results/rep_encode_vs_lz4_summary.csv)。

### 3.4 重点：4K auto

- 4K = cam00、cam01，各 10 帧；I420 全部 20 帧；NV12 取各相机 f00/f05（4 帧）。
- 码率：I420 20 帧加权 2_4 6.2488→2_4_5 **5.9049**（−5.50%）；NV12 4 帧 6.1565→5.8150。I420 有 14/20 帧 <6 bpp（cam00 10/10；cam01 4/10）。QOY=4.9646、LZ4=6.5368：几何 I420 2_4_5 比 QOY 大 1.189×，比 LZ4 小 9.7%。**4K auto 是几何路线在码率上明显优于 LZ4 的真实类别（auto 84/84 流小于 LZ4）。**
- 代表性 4 条 4K 项（cam00_f00/f05、cam01_f00/f05）：
  - decode 2_4_5 I420 三轮中位：1424.8 / 1356.7 / 1374.2 / 1421.4 MP/s；NV12：1288.3 / 1143.3 / 1328.6 / 1254.6。逐项 ge2g_rounds 均为 0；加权中位 I420 1421、NV12 1233。2_4 略快：I420 四项 1492–1629，加权 1619。
  - encode 2_4_5 I420：504.7 / 648.2 / 675.4 / 538.6 MP/s（P95 14.7–23.7 ms）；NV12 519–600；I420 2_4 更高 529–780。4K 编码比同轮 LZ4（I420 350 MP/s）快 1.76×，且字节更少（5.9049 vs 6.5368）、instr/B 6.862 vs LZ4 10.103 → 全部 4/4 项三轮全过。
- **2G 解读**：本轮 loadavg 6.4–9.5 下 4K 2_4_5 未达 2G；早先 pilot（load≈5、3 样本）cam01_f00 I420 2_4 达 1950–1972 MP/s，说明 2G 门槛对负载非常敏感。这里不把 4K 2_4_5 三轮都 ≥2G 写成已证；需要安静窗口复测（§5）。

### 3.5 重点：真实窗口、FIFO 缺口

- 16 张真实桌面/应用窗口，7 张 opaque、9 张 alpha 诊断（§1.5）；GUI 文本、列表、边框、聊天等实际界面，非合成 UI。
- 解码（2_4_5 三轮加权中位）：
  - opaque I420：geom 1943 vs hot 676（**2.87×**）、LZ4 2536、QOY 245；instr/B 1.857；P95 项中位 1295 µs；**4/7 项三轮均 ≥2G**（win00、win02、win06、win14；win05 1644、win11 1534、win15 1384 不到 2G）。
  - alpha 诊断 I420：geom 2590 vs hot 1082（2.39×）、LZ4 3066、QOY 274；**7/9 项三轮均 ≥2G**（win01 1743、win03 1388 不到；其余 7 项过）。
  - RGB24：opaque geom 511（hot 501，同代码路径噪声）、LZ4 1477、QOI 191；alpha 诊断 521（hot 538）、LZ4 1408、QOI 241；全部 16 项均 0/3 轮 ≥2G，速度约 0.41–0.75G。geometry 对 RGB24 没有任何优化，说明**真实 UI 的 RGB 快路径是缺口**。
  - 16 张窗口 I420 geom 2_4_5 逐项 1383.7–4378.5 MP/s；11/16 项三轮均≥2G。2_4 下 I420 opaque 6/7、alpha 诊断 8/9。
- 码率与编码（2_4_5 加权）：
  - opaque：RGB24 9.7953 bpp（QOI 6.0638，1.615×；LZ4 8.1353），I420 4.1100（QOY 3.0932，1.329×；LZ4 3.7690）。alpha 诊断：RGB24 7.9023（QOI 3.8546，2.050×；LZ4 4.6707），I420 3.4768（QOY 2.2999，1.512×；LZ4 2.2565）。
  - 编码 vs LZ4 三指标：opaque RGB24 0/7 三轮全过、I420 2/7（2_4_5）、alpha 诊断 RGB24 0/9、I420 1/9。窗口类整体（16 张）i420 2_4_5 只有 2+1=3/16 三轮全过；RGB24 0/16。**真实 UI 不适合当前块编码：码率比 QOI/LZ4 高，编码多数过不了 LZ4 三指标；只有解码（I420 几何快路径）是明确的收益区。**
- **FIFO 验证缺口**：当前 dict-tiers 只对 420 平面实现字典（FIFO h256x2 等），没有 RGB24 字典；真实窗口的 RGB24 是 UI 的主布局，所以**真实 UI 的 FIFO h256x2 收益尚未验证**。本轮 geometry/lean-hot 均为无字典（none），因此上面的 RGB24/I420 数字不是 FIFO 结果；需要先扩展 RGB 字典（或在 420 平面做 FIFO 对照并声明只是诊断）后再测。**I420 诊断**只能说明真实窗口 420 的几何/无字典基线，不能替代 RGB24 FIFO 验证。
- 逐项：窗口 winXX 的 bpp/速度/三指标见 [results/rep_items.csv](results/rep_items.csv) 与 [results/rep_vs_baseline.csv](results/rep_vs_baseline.csv)。

### 3.6 alpha 诊断结果（不可作为 alpha 无损结论）

- 12 项 alpha_varying 单列为 *_alpha_diag。代表性中含 window 9 项、game 2 项（game07、game08）；game10 只在全量筛查。
- 使用扁平化 RGB24 后，window alpha 诊断 I420 2_4_5 解码 2590 MP/s、bpp 3.4768；RGB24 521 MP/s、7.9023 bpp。game alpha 诊断 I420 1373 MP/s、bpp 4.5309；RGB24 391 MP/s、9.9309 bpp。
- 这些数字只说明"如果先把透明内容压到暗底上，再走无 alpha 的块路径"的机制；**不包含 A 通道、不是 alpha 保持、不代表透明视觉质量**。RGBA32/YUVA420P/NV12A 的 alpha 验证在其他工作流（integrate-alpha / qoy4-bench）覆盖，本轮不复述。

### 3.7 QOI/QOY 原版参照速度

- QOI/QOY 参照解码约 89–274 MP/s、编码约 69–276 MP/s（加权中位）；QOI instr/B 约 8–18，QOY 约 16–22（含块转换）。都比 geometry 慢很多，但它们是标量参照实现，不是优化过的实际产品；用途是码率参照与同轮基线，不能据此声称 geometry 比真实 QOI/QOY 库快。逐项见 [results/rep_vs_baseline.csv](results/rep_vs_baseline.csv)。
- LZ4 解码 705–3066 MP/s（按 bucket），通常快于候选 420 解码（auto 4K LZ4 1638 vs 1421；window opaque 2536 vs 1943；game opaque 1170 vs 1382 候选稍快；photo 1521 vs 1163）；LZ4 编码 160–788 MP/s，geometry 约 1.0–2.0× 于其，但码率优势仅在 auto/game/photo 部分成立。

## 4. 验证与计数

- 全量筛查：118 items、196 item-layout pairs、1960 行（10 op/对），每行 1 sample 逐字节验证（1960 次）；预检 geometry 编码与 lean-hot 编码逐字节相等、hot/geom SIMD 往返与 raw 逐字节相等（全部通过，无失败）。
- 代表性三轮：39 items、每轮 84 对、840 行；每 op 3 warmup + 25 timed 全部验证 → 每轮 840×28=23,520 次，三轮 **70,560 次 op 调用验证**；无失败。results/checks.json 记录行数/轮次。
- perf_event_open 在 screen 与三轮全部可用且未 multiplex；instr/B、branches/B、branch-misses/B、cycles/B 在逐项 CSV 中。
- 所有原始 raw 尺寸、帧数已核对：auto 70 帧 = 2×10 4K + 5×10 1536；window 16；game 16；photo 16；196 raw 文件、523,473,704 项像素、1,644,433,628 raw 字节。
- 未改任何源文件名或源文件；未提交；ignored manifest 保留来源映射。CSV/报告匿名核验：all_streams.csv 的 item/group/bucket 仅为匿名值。

## 5. 局限与未解决项

1. **不是安静窗口**：三轮 loadavg 1 分钟值约 4.3–9.5（首轮 9.5→8.3，末轮 6.4→4.3），并发来自其他第六轮工作流；绝对 MP/s 比独占低（pilot load≈5 明显更高）。同轮相对值最可靠；4K 2G 门槛未能在本轮证明。
2. **4K 实测与用户描述差异**：只有 cam00/cam01 是 3840×2160；其余 5 台是 1920×1536。没有把 1920×1536 帧冒称 4K。4K 只有 20 帧（全 I420）与 4 个 NV12 帧。
3. **alpha**：12 项 alpha<255 只做扁平化诊断；任何 alpha 保持/透明视频结论不在本轮。alpha=0 的 geometry/lean-hot 流不能解码 alpha。
4. **FIFO/字典**：本轮未测字典；dict-tiers 仅 420 无 RGB 字典，真实 UI RGB24 FIFO 验证是缺口（§3.5）。也没有测 direct/FNV 等字典变体；真实 4K 窗口（如 3840×2400 桌面）未单独分组，本轮 4K 只有 auto 视频帧。
5. **硬件/ISA**：WSL2 虚拟化 x86-64 i9-9900K，SSE2 通用构建；未测 AVX2/ISA 专用、ARM64、CUDA；绝对性能不能直接外推到目标 Xeon/A78AE。无 cache flush、仅 SIMD unpack（scalar 未计时，正确性由 geometry 报告的大套件另行覆盖，本轮 harness 只测 SIMD 往返）。
6. **屏幕参考**：geometry 对 RGB24 没有改动，RGB24 的 hot/geom 差异是噪声；QOI/QOY 是参照实现的字节/速度，不是优化库。真实窗口中的 alpha 项与部分 UI 内容可能含降采样/混合边界；没有对窗口的原始 UI 语义做人工语义标注。
7. **"本机照片"缺失**：未找到；Camera Roll 存在但未替代。照片样本每分组 1–2 张，不能代表所有个人照片分布；16 张偏大/多样，均无 alpha。
8. **代表性 vs 全量**：25 样本×3 轮只覆盖 39 items（84 对/轮）；全量 118 items 的 1-sample screen 仅用于 bpp/覆盖，不能把 screen 的单样本速度当结果。完整逐项性能仅代表性项。

## 6. 复现与文件索引

见 [README.md](README.md) 的操作顺序。关键命令（worktree 根，WSL）：
```bash
wsl -- bash research/qoi-next/realset/scripts/decode_auto.sh
# Windows Python（numpy+Pillow）:
#   python research/qoi-next/realset/inventory_sources.py
#   python research/qoi-next/realset/build_dataset.py
#   python research/qoi-next/realset/prepare_bench_items.py
wsl -- bash research/qoi-next/realset/scripts/link_sources.sh
wsl -- bash research/qoi-next/realset/build.sh
wsl -- bash -c 'cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next && bin/qoi-next-research/build-realset/realset_bench --out research/qoi-next/realset/results/screen.json --samples 1 --warmup 0 --cpu 5 --round 1'
wsl -- bash research/qoi-next/realset/run_rounds.sh
python research/qoi-next/realset/summarize.py
```

- 本目录：REPORT.md、README.md、realset_bench.cpp、build.sh、build_dataset.py、inventory_sources.py、prepare_bench_items.py、run_rounds.sh、summarize.py、scripts/{decode_auto.sh,link_sources.sh}。
- 结果：results/SUMMARY.md、all_streams.csv、all_streams_summary.csv、rep_summary.csv、rep_items.csv、rep_vs_baseline.csv、rep_encode_vs_lz4.csv、rep_encode_vs_lz4_summary.csv、dataset_stats.json、dataset_items.csv、checks.json、ENV.txt、screen.json、round1.json/round2.json/round3.json。
- ignored 数据与构建：bin/qoi-next-research/data/round6/{manifest.json,source_inventory.json,raw/,sources/,cua_windows/}、bin/qoi-next-research/build-realset/{realset_bench,items.tsv,ref/}。
- 预期行数：screen 1960 行 / 196 对 / 118 items；每轮 840 行 / 84 对 / 39 items；checks.json 可核对。

**注意**：本报告所有 MP/s/P95 均来自本次并发负载窗口（loadavg 见上），不是安静独占测量；2G 项数与比值按本轮同轮数据计算。完整证据与逐项数值在 CSV 中。