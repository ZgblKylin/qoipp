# QOI Next 第九轮：新增透明 alpha 小集与新视频帧素材（round9-newdata）

- 任务：共享任务 task-48（timeline tree-7174d07c5379306a，tasks=round9-newdata）。
- 工作目录：E:\Git\qoipp\.agents\worktrees\feat-qoi-next（WSL /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next）。
- 范围：P1 数据泛化的**有限时间盘点**与可用的新透明小集；未做 SIMD/CUDA/LZ4 或性能优化；未 git add/commit/stage；未改分配范围外目录。raw/码流/构建物只在 ignored 的 `bin/qoi-next-research/data/round9/`；本报告与 `results/` 只含匿名 ID/分组/尺寸/哈希/计数。

## 摘要

- **找到了真正未用于 round6/7/8 及 review-rate7/8 的新透明素材，并落了 27 项新 alpha 小集**：全部是真实 PNG、全部 alpha 变化（alpha_min<255 且 alpha_unique>1，无全不透明项），没有合成项；25,316,524 像素。raw 在 ignored `bin/qoi-next-research/data/round9/alpha/<id>/`（`rgba32.raw`、`i420.raw`、`yuva420p.raw`，另附 `rgb24.raw`、`nv12.raw`、`alpha.raw`）。
- **来源级独立性**：27 个源文件的 sha256 与 round6/7/8 manifest 及 round3 corpus inventory 的已用源 sha256 交集为 0；27 个源路径/源文件夹与已用路径/文件夹交集为 0；所有 raw 与 round6/7/8 的 raw sha256 交集为 0；跨项 raw 内容无重复。`results/alpha_new_validation.json`：passed=true、issues=[]。
- **alpha9 交接**：alpha9 已确认需要 RGBA32=R,G,B,A 交错、YUVA420P=Y|U|V|A（A 全分辨率在 V 后逐行），与本次落盘一致。给 alpha9 的 manifest（ignored）为 `bin/qoi-next-research/data/round9/alpha9_manifest.json`（27 项，含 alpha 统计、raw 相对路径与 sha256）；匿名项表为 `results/alpha_new_items.csv`。已通知 alpha 与 lead。**alpha9 实际结果已回填并核对**（`results/alpha9_actual_reconcile.json`：27 行上游字节+SHA 与本报告 CSV 27/27 全等）：RGBA32 候选 18,548,666 B / 5.8614 bpp（vs QOI −27.40%，逐流 23 胜 4 负）；YUVA420P 候选 9,244,546 B / 2.9213 bpp（vs QOY4 −20.43%，逐流 10 胜 17 负）；详见 §4。
- **上游完整基线已算出（54/54 往返通过）**：
  - QOI RGBA32（`third_party/qoi.h` channels=4，经 `benchmark/qoi_ref.cpp`）：27 条合计 **25,548,046 B / 8.073161 bpp**；
  - QOY4（`third_party/qoy.h` channels=4，YCbCr420A；`qoy_ref_encode_blocks` + `qoypp_bench::make_reference_blocks(planar,true)`，解码回 blocks 并 `blocks_to_layout` 回 Y/U/V/A 与 raw 逐字节比较）：27 条合计 **11,618,036 B / 3.671289 bpp**。
  - 逐项 `results/alpha_upstream.csv`（id/category/group/layout/bytes/bpp/stream_sha256/roundtrip_exact），上游码流 SHA-256 与文件一致。
- **没有发现新的独立车载/H.265 auto 片段**：上一轮唯一采集的 7 相机×10 帧（70 项）已用于 round6；本轮在 bin/、`E:\Video`、`E:\Downloads` 及此前检查过的目录未发现新的 auto 素材。不得把旧 70 帧或旧 auto 当独立留出；auto 缺口保留。
- **没有新的 CUA 窗口来源**：没有收到 round9 新窗口截图；未重试已审批超时的应用；没有新建 window 类数据。旧截图文件夹剩余文件是同文件夹不同文件，按任务口径不当作完全独立来源，未纳入。
- **限时补充（非 auto）**：`E:\Downloads` 中有未用过的视频文件，其中从一段新的 3.23 s 屏幕录制（842×1050, 30fps）与一段新的 143 s 4K H.264 测试视频（3840×2160, 60fps）中抽取 14 帧作为**新视频帧来源**（8 + 6），raw 在 ignored `data/round9/video/`，QOI RGB24 / QOY I420 / QOY NV12 上游 42/42 往返通过；它们是新来源文件但**不是 auto 片段，也不是新 CUA 窗口**，且同一视频多帧并不构成独立片段分布。是否用于后续候选泛化由 lead 决定。

## 1. 盘点范围与排除集合

- 已用源集合（排除表）：round6 manifest 118 项、round7 manifest 57 项、round8 manifest 59 项的 `source.path` 与 `source.sha256`，以及 round3 corpus `research/qoi-next/corpus/results/inventory.csv` 的 37 项 `source` / `source_sha256`（其中含旧 alpha 的 8 个真实系统透明资产与 7 个合成项）。合计排除 208 个源路径、208 个源 sha256。
- 候选只扫描与测试数据有关的位置：`E:\OneDrive\Pictures` 下未被旧集使用的文件夹；`C:\Windows\SystemResources`、`C:\Windows\SystemApps` 的未用透明 PNG；`E:\Video`、`E:\Downloads` 等已知视频目录；bin/ 中是否有新 auto。未访问与任务无关的隐私文档或长视频/电影目录，未重试超时 CUA 应用。
- 判定「新透明」：源文件不在旧路径/旧 sha 集合；文件能被 Pillow 打开为带 alpha 的图；alpha 数组 `min < 255` 且 `unique(a) > 1`（全不透明、全透明或常数 alpha 均排除）；记录 alpha 最小/最大值、unique、zero/full/partial 比例、水平/垂直 alpha 平均绝对差。

### 1.1 候选池盘点结果

| 候选来源（匿名类别） | 盘点数量 | 可用 alpha 变化 | 处理 |
|---|---:|---:|---|
| 未采样图片文件夹（插画） | 75 个文件，12 个 RGBA | 4 张 1152×2048，alpha 0..254 | 全部纳入 `new_art_alpha` |
| 未采样图片文件夹（小表情） | 24 个 PNG（RGBA） | 23 张 30×30（alpha 0..255，unique 17） | 取 8 张 `new_sprite_small` |
| 未采样图片文件夹（网页素材） | 222 个文件 | 1 张 190×38（alpha 0..255，unique 256） | 纳入 `new_logo_small` |
| 其他未采样图片文件夹（如 vtb、截图备份、壁纸等） | 数千个文件 | 仅 1 张 RGBA 但 alpha 恒 255；其余 RGBA 亦不透明 | 不符合「变化 alpha」，全部排除 |
| Windows SystemResources（旧 alpha 已用过 6 个目录的 8 项） | 392 个 PNG 中 386 张 alpha 变化 | 新的 7 个目录/位置共 183 张 | 每新目录按文件大小最大者取 1，共 7 项 `new_sysres_alpha` |
| Windows SystemApps | 2913 个 PNG，2866 张 alpha 变化、486 个目录 | 全部目录未用于旧集 | 取 7 张不同应用目录的较大透明资产 `new_sysapps_alpha` |
| E:\Downloads 视频 | 5 个 mp4（3 个 143 s 4K 变体、1 个 11.57 s AV1、1 个 3.23 s 屏幕录制） | 非 auto 的新视频来源 | 取屏幕录制 8 帧 + 4K 测试视频 6 帧（见 §5） |
| 新 auto/H.265 车载片段 | bin/ 无新片段；E:\Video 无视频；常见目录无新 fovs | 0 | 记录缺口，停止；不重试审批超时应用 |
| 新 CUA 窗口截图 | round9 未收到新抓图；旧 window 3 项已用于 round8 | 0 | 记录缺口，不用旧图冒充 |

- 旧 alpha 的 8 个真实系统资产仅覆盖 Windows.SystemToast.Calling、Windows.ParentalControlsSettings、Windows.UI.ShellCommon、Windows.UI.OobeWv2Host、Windows.UI.ControlCenter、ImmersiveControlPanel 的 6 个目录；本次 `new_sysres_alpha` 只取**目录级未用过**的 `Windows.UI.Shell\Images`、`Windows.UI.AccountsControl\Images`、`Windows.SystemToast.CapabilityAccess\Images`、`Windows.SystemToast.PresenceSensing.OnLookerDetection\Images`、`Windows.UI.Search\Images`、`Windows.ShellCommon.SharedResources\Images` 及 SystemResources 根目录，不复用旧目录。
- Windows SystemApps 的 2866 张 alpha 变化 PNG 全部位于旧集未使用的目录（486 个目录）；本次只取 7 张，其余仍为后续可扩展池。

## 2. 新的透明 alpha 小集（27 项）

### 2.1 构成（匿名分组）

| 分组 | 项数 | 尺寸 | alpha unique | zero% 范围 | full% 范围 | partial% 范围 | 说明 |
|---|---:|---|---:|---:|---:|---:|---|
| new_art_alpha | 4 | 1152×2048 | 255 | 36.91–56.96 | 0 | 43.04–63.09 | 未用插画文件夹的 4 张 RGBA 插画；alpha max=254（全部为半透明/透明，无全不透明） |
| new_sprite_small | 8 | 30×30 | 17 | 34.33–47.67 | 44.00–56.89 | 8.33–10.33 | 未用小表情文件夹，按 sha1(相对路径) 排序取前 8 张 alpha 变化图 |
| new_logo_small | 1 | 190×38 | 256 | 24.79 | 25.76 | 49.45 | 未用网页素材文件夹中唯一 alpha 变化 PNG（连续 alpha + 透明底） |
| new_sysres_alpha | 7 | 50×50..256×256（6 种尺寸） | 4–23 | 71.20–98.53 | 1.22–25.46 | 0.24–9.68 | Windows SystemResources 7 个新目录/位置各取最大透明 PNG |
| new_sysapps_alpha | 7 | 1536×1536、2480×1200、1208×1224、1224×966 | 163–256 | 1.38–96.31 | 2.40–44.19 | 1.28–95.67 | Windows SystemApps 的新透明应用资产（麦克风图标/启动图/半透明截图等） |
| **合计** | **27** | — | — | — | — | — | 25,316,524 像素；全部为真实 PNG 解码，无合成 |

- 全部 27 项 `alpha_min < 255` 且 `alpha_unique > 1`；其中 4 张插画 `alpha_max=254`（没有任何完全不透明像素），其余 `alpha_max=255`。alpha 覆盖从 30×30 小表情、190×38 连续 alpha logo，到 2480×1200 大尺寸稀疏透明/半透明资产；适合检验 alpha 平坦/稀疏/连续半透明/大图等情形。
- 注意：本集是**系统透明资源 + 插画**小集，不是自然照片/真实窗口截图分布；不能代表照片、视频、桌面 UI 的总体透明分布。四张插画像素占 9,437,184/25,316,524=37.3%，systemapps 大图占 62.0%；按项数则 27 项中 15 项为 ≤256×256 的小图标/表情。
- 同一新文件夹内多资源：8 个小表情来自同一文件夹、3 个 systemapps 语音隔离资产来自同一文件夹、2 张 2480×1200 splash 来自不同 app 目录但同属 SystemApps；它们是同来源的不同文件/资源，不构成 27 个独立分布。

### 2.2 raw 布局与文件

- 每个项目目录 `bin/qoi-next-research/data/round9/alpha/<id>/`：
  - `rgba32.raw`：8-bit straight-alpha RGBA，交错 R,G,B,A，W×H×4（保留原 RGB，不预乘、不扁平化）；
  - `rgb24.raw`：RGBA 的 RGB 通道（去 A，仅诊断）；
  - `i420.raw`：RFC 风格 BT.601 limited-range 整数近似由 straight RGB 得到（与 round6/7/8 数据准备公式完全相同），奇数宽高边缘填充、2×2 盒式平均；布局 Y|U|V；
  - `nv12.raw`：同 Y/U/V 样本，Y|UV 交错；
  - `yuva420p.raw`：`i420.raw` 后紧接全分辨率 alpha 平面（alpha.raw，行主序 W×H）；其 Y/U/V 前缀与 `i420.raw` 逐字节相同；
  - `alpha.raw`：A 平面本身。
- 这些布局与 alpha9 回复确认的一致：RGBA32=R,G,B,A 交错；YUVA420P=Y|U|V|A（A 全分辨率在 V 后逐行）。
- 输出只写 ignored `bin/qoi-next-research/data/round9/`（alpha raw 约 131 MB、上游码流 35 MB、video raw 约 148 MB）。

### 2.3 与旧集的哈希/路径去重核查（`results/alpha_new_validation.json`）

| 检查 | 结果 |
|---|---|
| 源文件 sha256 复核 / 27 个源 sha 与旧集（round6/7/8 + round3 corpus inventory）交集 | 27/27 通过 / 0 |
| 源路径与旧路径交集 / 源文件夹与旧文件夹交集 | 0 / 0 |
| raw 文件大小与 sha256 复核 | 162/162 文件通过（27 项 × 6 布局；其中 7 项灰度/近灰图标的 i420 与 nv12 字节相同，使不同 sha 数为 155） |
| 跨项 raw 内容重复 | 0 |
| raw sha256 与 round6/7/8 raw 交集 | 0 |
| 所有项 alpha 变化 / 所有源文件夹未在旧集出现 | true / true |
| 上游流 sha256 与保存文件一致 / 上游 54 条 roundtrip | true / 54/54 |
| issues | **[]，passed=true** |

- 去重采用「路径 + 源 sha256」双排除；没有把旧文件改名/重采样后冒充独立。新集是本轮在**新文件夹/新目录**中实际取出的未用源文件（其中 `new_art_alpha`、`new_sprite_small`、`new_logo_small` 所在顶级图片文件夹从未在 round6/7/8 被采样）。

## 3. 新 alpha 集的上游完整码流基线

- 口径：QOI RGBA（`third_party/qoi.h` channels=4，QOI_MALLOC 定向 arena，`benchmark/qoi_ref.cpp`；完整 14 B 头 + 8 B 尾标记，bpp=8×完整字节/像素）；QOY4（`third_party/qoy.h` YCbCr420A，channels=4；`qoypp_bench::make_reference_blocks(planar,true)` → `qoy_ref_encode_blocks(...,4,0)`；完整 QOY 头尾；解码回 blocks 并 `blocks_to_layout` 回 Y/U/V/A 与 raw 比较）。
- 工具：`research/qoi-next/round9-newdata/baseline_alpha.cpp`，WSL g++ 16.2.1 `-O2 -std=c++14`；构建至 ignored `bin/qoi-next-research/data/round9/build/alpha_baseline`，用 `taskset -c 4` 运行（仅用于可复现，不作性能结论）。
- 结果：**54/54 条流 encode→decode byte-exact**（27 RGBA32 + 27 YUVA420P），日志 `[done] 27 items, 54 streams verified`；每条流 sha256 与保存文件一致。

| 布局（上游） | 条目 | 字节 | bpp | 往返回环 |
|---|---:|---:|---:|---:|
| QOI RGBA32（27 项） | 27 | 25,548,046 | 8.073161 | 27/27 |
| QOY4 YUVA420P（27 项） | 27 | 11,618,036 | 3.671289 | 27/27 |

| 分组 | 项 | 像素 | QOI RGBA 字节 | RGBA bpp | QOY4 字节 | YUVA bpp |
|---|---:|---:|---:|---:|---:|---:|
| new_art_alpha | 4 | 9,437,184 | 16,225,445 | 13.754480 | 7,123,704 | 6.038839 |
| new_sprite_small | 8 | 7,200 | 7,068 | 7.853333 | 6,316 | 7.017778 |
| new_logo_small | 1 | 7,220 | 17,496 | 19.386150 | 10,433 | 11.560111 |
| new_sysres_alpha | 7 | 174,056 | 19,774 | 0.908857 | 26,005 | 1.195248 |
| new_sysapps_alpha | 7 | 15,690,864 | 9,278,263 | 4.730530 | 4,451,578 | 2.269641 |
| **合计** | **27** | **25,316,524** | **25,548,046** | **8.073161** | **11,618,036** | **3.671289** |

- 观察（仅上游对照事实，不是候选结论）：小图标组 new_sysres_alpha 的 QOY4 26,005 B 大于 QOI RGBA 的 19,774 B（QOY 固定头尾/块头对小图不利）；大透明资产的 QOY4 通常更小（new_sysapps_alpha 4.45 MB vs QOI 9.28 MB）。这些数字为 alpha9 候选与上游比较提供基线。
- 结果文件：`results/alpha_upstream.csv`（逐项 + stream_sha256 + roundtrip_exact）、`results/alpha_upstream_summary.json`（按布局/分组汇总，mismatches=[]）、`results/alpha_new_items.csv`、`results/alpha_new_stats.json`。上游码流存 ignored `bin/qoi-next-research/data/round9/upstream_streams/<id>_{rgba32.qoi,yuva420p.qoy}`。

## 4. alpha9 交接与实际对账状态

- 已发送给 alpha（agent）：新集 27 项全部真实透明 PNG、alpha 变化 27/27；manifest `bin/qoi-next-research/data/round9/alpha9_manifest.json`；ignored 全布局流表 `bin/qoi-next-research/data/round9/alpha_streams.tsv`；匿名结果 CSV 在 `research/qoi-next/round9-newdata/results/`。
- alpha9 的 round9 实际结果已落盘：`research/qoi-next/alpha9/results/comparison.csv`（45 行 = round9_holdout 27 + legacy15 15 + round8_alpha 3）、`summary.md`/`summary.json` 与 `research/qoi-next/alpha9/REPORT.md`。本工作流核对写到 `results/alpha9_actual_reconcile.json`（脚本 `reconcile_alpha9_actual.py`）：r9a00..r9a26 共 27 行；其 qoi_rgba_bytes/qoi_rgba_sha256、qoy4_bytes/qoy4_sha256 与本报告 `results/alpha_upstream.csv` **27/27 字节与 SHA-256 全等**（bad=[]）；候选 actual 均有 64 位 hex SHA-256；`errors` 全空；候选 RGBA32/YUVA、QOI、QOY4 的 roundtrip 字段均 27/27 exact。
- **alpha9 对 round9 27 项的实际完整码流结果（已核对）**：

| 候选 / 布局 | 候选字节 | 候选 bpp | 上游字节 | 上游 bpp | Δ字节 | Δ% | 逐流严格胜/平/负 |
|---|---:|---:|---:|---:|---:|---:|---|
| RGBA32（QNA9 layout0） vs QOI RGBA32 | 18,548,666 | 5.8614 | 25,548,046 | 8.0732 | −6,999,380 | **−27.40%** | **23 / 0 / 4** |
| YUVA420P（QNA9 layout1） vs QOY4 | 9,244,546 | 2.9213 | 11,618,036 | 3.6713 | −2,373,490 | **−20.43%** | **10 / 0 / 17** |

- 逐组（候选 / 上游字节；候选胜/项）：RGBA32 — new_art_alpha 12,582,257 / 16,225,445（4/4）、new_sprite_small 6,880 / 7,068（6/8）、new_logo_small 12,621 / 17,496（1/1）、new_sysres_alpha 19,911 / 19,774（5/7）、new_sysapps_alpha 5,926,997 / 9,278,263（7/7）。YUVA420P — new_art_alpha 5,830,227 / 7,123,704（4/4）、new_sprite_small 12,644 / 6,316（0/8）、new_logo_small 11,497 / 10,433（0/1）、new_sysres_alpha 40,663 / 26,005（0/7）、new_sysapps_alpha 3,349,515 / 4,451,578（6/7）。
- 逐流硬约束：RGBA32 的 4 条负为 r9a08（989 vs 987，+2 B）、r9a10（894 vs 893，+1 B）、r9a13（8,137 vs 7,571，+566 B）、r9a14（3,437 vs 3,085，+352 B）；YUVA420P 的 17 条负集中在 30×30 小精灵、logo、sysres 小图标及 r9a25（206,364 vs 201,684，+4,680 B）。**不得只看总字节：总字节优势主要来自大图（art 与 sysapps），小透明资产上 YUVA 仅 10/27 胜、RGBA 23/27 胜，未挑图；任何逐流全胜/硬约束结论须如实报告这些失败。**
- alpha9 报告的其他对照（同一 comparison.csv 字段可复算）：QOI RGBA 的 alpha 增量 6,719,894 B（2.1235 bpp），QOY4 的 alpha 增量 2,614,386 B（0.8261 bpp）；候选 YUVA A 平面位 16,635,214 bit ≈ 2,079,402 B（0.6571 bpp，约 0.795× QOY A）；候选 RGBA32 18,548,666 B 比 QOI RGB-only 18,828,152 B 还小 279,486 B。alpha9 报告往返/测试为 RGBA/YUVA/QOI/QOY4 27/27 exact、alpha9_test 4,881/0、artifact SHA 270/270（测试计数来自 alpha9 报告，本工作流独立核对的是 27 行的字节/SHA 对齐与 comparison.csv 的 roundtrip 字段）。
- 本工作流未对 alpha9 候选作估算（候选语法/标签/短尾等由 alpha9 设计与实测）；不使用旧第五轮 qnalpha 结果外推为新候选结果。

## 5. 新视频帧来源（限时补充，非 auto、非窗口）

- 在 `E:\Downloads` 发现 5 个 mp4（路径/文件名只在 ignored manifest）：其中新的屏幕录制 842×1050、30 fps、3.23 s、97 帧（H.264 yuv420p），以及新的 4K 测试视频 `pelican-test-4k.mp4` 3840×2160、60 fps、143 s、8580 帧（H.264 yuv420p）；另有 2 个 143 s 4K H.264 变体与 1 个 11.57 s 2560×1440 AV1 未使用。
- 用 WSL ffmpeg（`-ss <t> -i <video> -frames:v 1 -pix_fmt rgb24 -f rawvideo`）抽取：屏幕录制 t=0.05/0.45/0.85/1.25/1.65/2.05/2.45/2.85 s 共 8 帧（`new_screen_video_frame`，id r9v00..r9v07）；4K 视频 t=1/20/45/70/100/130 s 共 6 帧（`new_4k_video_frame`，id r9v08..r9v13）；按同一 BT.601 整数公式从 RGB24 生成 I420/NV12。raw 在 ignored `data/round9/video/`（rgb24/i420/nv12，约 148 MB）。
- 校验：14 帧 RGB 内容两两不同（raw sha 去重 0 重复）；两个源视频路径/sha 未出现在旧 manifest/inventory；14 × 3 = **42 条上游流 42/42 encode→decode 往返通过**（复用 round8 `holdout_baseline`，输出 `results/video_upstream_baseline.csv`，日志 `[done] 42 streams verified`）。
- 上游基线（完整 QOI RGB24 / QOY I420 / QOY NV12，bpp=8×字节/像素）：

| 分组 | 帧数 | 尺寸 | 像素 | QOI RGB24 字节 / bpp | QOY I420 字节 / bpp | QOY NV12 字节 / bpp |
|---|---:|---|---:|---:|---:|---:|
| new_screen_video_frame | 8 | 842×1050 | 7,072,800 | 1,954,084 / 2.210252 | 1,192,117 / 1.348396 | 1,192,117 / 1.348396 |
| new_4k_video_frame | 6 | 3840×2160 | 49,766,400 | 42,649,890 / 6.856014 | 22,443,872 / 3.607876 | 22,443,872 / 3.607876 |
| **合计** | **14** | — | **56,839,200** | **44,603,974 / 6.277917** | **23,635,989 / 3.326717** | **23,635,989 / 3.326717** |

- **局限**：这些是新的视频文件/帧，**不是车载 auto 片段**；同一源视频不同时间戳的 8 帧/6 帧不是 8/6 个独立片段（时间相关），也不能代表视频总体/相机分布；屏幕录制是新的屏幕/窗口视频内容，但不是新的静态 CUA 窗口截图。是否用于后续候选泛化及如何分组由 lead 决定；本轮仅建数据与上游基线，不宣称分布独立。

## 6. 缺口、未纳入项与独立性局限

1. **无新 auto**：没有发现新的独立车载/H.265 采集片段；round6 已用唯一一份采集的 70 帧仍不可当留出。旧 fovs 目录未再次纳入。
2. **无新 CUA 窗口截图**：round9 未收到新窗口图；3 个之前审批超时的应用没有重试；本轮未建 window 类。旧截图文件夹的未用文件仅同文件夹不同文件，未当完全独立来源。
3. **无新游戏截图/新照片文件夹的自然照片**：未发现新游戏目录；未被采样的图片文件夹中可用透明素材只有上述 4 张插画、若干 30×30 小表情与 1 个 logo（均为新文件夹），其余 RGBA 不透明或不属于透明素材；没有新增普通照片/游戏/UI 静态截图。
4. **alpha 新集分布局限**：27 项以系统透明资产/插画为主（2 组 system 资产 14 项 + 插画 4 + 小表情 8 + logo 1）；不包含真实照片的透明合成图/真实桌面窗口截图/视频透明素材；同新文件夹内多项（8 表情、3 个系统语音资产）只是同来源不同文件；系统图标多为小图/稀疏 alpha，插画多为全图大范围半透明，两者都偏极端，不能直接外推真实 UI/自然图像 alpha 分布。
5. **alpha9 实际结果（已回填并核对）**：RGBA32 候选总字节 −27.40%、逐流 23 胜 4 负；YUVA420P 总字节 −20.43%、逐流 10 胜 17 负（30×30 小精灵、logo、sysres 小图标全负，r9a25 也负）。总字节优势不等于逐流硬约束通过，详见 §4；该实际结果只覆盖本新透明小集（27 项 25.3Mpx 系统资源+插画），不代表自然图/UI 总体。
6. **视频帧**：仅新来源文件（非 auto、非窗口）；同源多帧时间相关；无候选实际/估算。
7. 未 git add/commit/stage；未修改 round6/7/8 或分配范围外文件；未重试超时审批的 CUA；未访问隐私无关目录。

## 7. 产物与复跑

### 脚本（research/qoi-next/round9-newdata/）

- `build_alpha_new.py`：盘点/选择 27 项新透明素材，生成 ignored `data/round9/alpha/<id>/{rgba32,rgb24,i420,nv12,yuva420p,alpha}.raw`、ignored `alpha_manifest.json` / `alpha_items.tsv` / `alpha_streams.tsv` 与匿名 `results/{alpha_new_items.csv,alpha_new_stats.json}`。需 Windows `py -3` + Pillow 11.0.0 + numpy 1.26.3（读取本地图片与 Windows 系统资源）。
- `baseline_alpha.cpp` + `build_baseline_alpha.sh`：编译/运行 QOI RGBA32 与 QOY4 上游基线（写入 ignored `data/round9/build/alpha_baseline`、`upstream_streams/`）。
- `summarize_alpha_upstream.py`：从 baseline 原始 CSV 生成带 stream_sha256 的 `results/alpha_upstream.csv`、`alpha_upstream_summary.json`、`alpha9_manifest.json`、`alpha_new_validation.json`（需在 Windows `py -3` 运行以解析源路径做清单校验；WSL 下仅数据处理同样会生成前述结果但源路径校验需可解析本地路径）。
- `build_video_frames.py`：将已抽取的 14 帧包装为 ignored round9 raw + manifest + `results/video_items.csv`（Windows `py -3`）；`summarize_video.py` 生成 `results/video_summary.json`。视频抽帧脚本在 ignored `bin/qoi-next-research/data/round9/extract_video_frames.sh`（含本地源路径，不入库）。
- `REPORT.md`：本文件。

### 关键结果文件（research/qoi-next/round9-newdata/results/）

- `alpha_new_items.csv`：27 项匿名清单与 alpha 统计、raw 字节/sha256、源 sha256（无本地路径/名称）；`alpha_new_stats.json`：分组/像素/alpha 变化计数。
- `alpha_upstream.csv`：54 条逐项上游 QOI RGBA32 / QOY4 字节、bpp、stream_sha256、roundtrip_exact；`alpha_upstream_summary.json`：按布局/分组汇总。
- `alpha_new_validation.json`：旧集去重、alpha 变化、raw sha、上游 sha/往返校验（passed=true，issues=[]）。
- `alpha9_actual_reconcile.json`：对 alpha9 `research/qoi-next/alpha9/results/comparison.csv` 的 round9 27 行独立核对（上游字节+SHA 27/27 全等；候选 actual 字节/roundtrip/胜负计数；bad=[]）。
- `video_items.csv`、`video_upstream_baseline.csv`、`video_summary.json`：14 帧新视频来源的匿名清单与 QOI RGB24/QOY I420/NV12 上游基线。
- `ENV.txt`：WSL/g++/Python 环境记录。

### ignored 数据（bin/qoi-next-research/data/round9/）

- `alpha/<id>/{rgba32,rgb24,i420,nv12,yuva420p,alpha}.raw`（27 项，约 131 MB）；`alpha_manifest.json`（本地源路径/名称，ignored；含选择说明与去重计数）；`alpha_items.tsv`、`alpha_streams.tsv`；
- `alpha9_manifest.json`（给 alpha9 的匿名/相对路径 manifest）；
- `upstream_streams/<id>_{rgba32.qoi,yuva420p.qoy`（54 条上游码流）；`build/alpha_baseline`；`alpha_upstream_raw.csv`、`alpha_baseline.log`；
- `video/<id>_{rgb24,i420,nv12}.raw`（14 帧，约 148 MB）、`video_manifest.json`、`video_streams.tsv`、`video_baseline.log`；
- 盘点脚本/日志 `inventory1.py/.txt`、`inventory2.py/.txt`、`extract_video_frames.sh`、`build_alpha_new.log`、`build_video.log`。

### 复跑命令（WSL，工作树根目录）

```bash
# 1) 构建新 alpha 小集（Windows PowerShell，需访问本地图片与 Windows 资源）
py -3 research/qoi-next/round9-newdata/build_alpha_new.py
# 2) 构建并运行上游基线（WSL）
bash research/qoi-next/round9-newdata/build_baseline_alpha.sh
taskset -c 4 bin/qoi-next-research/data/round9/build/alpha_baseline --tsv bin/qoi-next-research/data/round9/alpha_items.tsv --out bin/qoi-next-research/data/round9/alpha_upstream_raw.csv --stream-dir bin/qoi-next-research/data/round9/upstream_streams
# 3) 汇总/校验/生成 alpha9 manifest（Windows py -3 以解析本地源路径做清单校验）
py -3 research/qoi-next/round9-newdata/summarize_alpha_upstream.py
# 4) 视频帧（抽帧脚本为 ignored bin/.../round9/extract_video_frames.sh；然后 Windows py -3）
py -3 research/qoi-next/round9-newdata/build_video_frames.py
# baseline 使用 round8 既有 build/holdout_baseline（只读调用）：
taskset -c 4 bin/qoi-next-research/data/round8/build/holdout_baseline --tsv bin/qoi-next-research/data/round9/video_streams.tsv --out research/qoi-next/round9-newdata/results/video_upstream_baseline.csv
py -3 research/qoi-next/round9-newdata/summarize_video.py
```

- 环境记录见 `results/ENV.txt`；所有哈希/字节均来自本地实际文件与真实编解码运行，不使用旧结果推算新素材。
