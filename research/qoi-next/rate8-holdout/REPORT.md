# QOI Next 第七轮：独立留出素材集与上游基线（rate8-holdout）

- 任务：共享任务 task-36（timeline tree-044f6fa43d5db0ce，tasks=holdout）。
- 工作目录：E:\Git\qoipp\.agents\worktrees\feat-qoi-next。
- 本轮范围：只做压缩率专项验证的独立留出素材与上游基线；不做 AVX2/NEON/CUDA 等纯性能优化；不修改 round6 素材；不执行 git add/commit/stage。

## 摘要

- 建立 57 项、130 条布局流的留出集：photo 24 项（48 流）、game 16 项（48 流）、window 1 项（2 流）、screen 16 项（32 流）；其中 16 条 game NV12 与同项 I420 为同一组逻辑样本的两种布局，去重口径为 114 流。原始数据共 344,617,906 像素、1,684,388,122 字节，全部只写入被 .gitignore 忽略的 bin/qoi-next-research/data/round7/。
- 57 个源文件的 sha256 与 round6 manifest 中全部源 sha256 的交集为 0；130 条 raw 的 sha256 两两不同；validate_holdout.py 通过（raw 130/130、源文件 57/57 哈希复核，基线/估算/汇总逐项一致，问题 0 个）。
- 上游基线按第六轮同一口径用 third_party/qoi.h（RGB24）与 third_party/qoy.h（I420/NV12）原版参考计算；130/130 条流 encode→decode 逐字节验证；round6 196 条流的 QOI/QOY 字节与 realset/results/screen.json 的 qoi-enc/qoy-enc stream_bytes 196/196 一致。
- W8/GW8 按 review-rate6/probe.ps1 的 RateCheck 规则以 numpy 逐位复算，在 round6 的 review-rate6/sizes.csv 上 W8 与 GW8 两列均 196/196 一致。
- 留出集上 W8 的严格胜出为 51/130（39.2%），总字节比上游大 7.27%；GW8 为 74/130（56.9%），总字节比上游小 3.81%。去重口径（114 流）W8 42/114（36.8%）、+8.27%，GW8 65/114（57.0%）、−3.71%。
- round6 的同一估算结果为全部布局 W8 133/196（67.9%）、−1.56%，GW8 157/196（80.1%）、−8.25%。留出集上 GW8 仍有净节省但幅度收窄，W8 从净节省翻为净膨胀；round6 的 133/157 不能直接外推。
- GW8 的留出优势主要集中在照片 RGB24：22/24 严格胜、总字节 −14.43%、bpp 11.343→9.707；游戏 RGB24 为 12/16 胜、−1.44%。照片 I420 与游戏 I420 的 GW8 均为 15/24 与 9/16 胜，低于 round6 对应的 12/16 与 12/16。window/screen 的 UI 类仍大多失败：screen rgb24 GW8 仅 3/16 胜（+28.69%）、screen i420 3/16 胜（+17.66%）。
- **实测确认（rate8-codec 回填）**：实际标量 W8/GW8 编解码器对本集 130 条流逐条核对，实际字节与估算 W8/GW8 各 130/130 一致，逐流胜负判定 130/130 一致，encode→decode byte-exact W8/GW8 各 130/130，260 条流位计数 0 失败；raw 大小与 sha256 130/130 与 streams.tsv 一致，est_summary.json 的 92 个统计块全部与实测一致。因此下面所有 W8/GW8 预计数字已获实测确认；留出集的覆盖限制不变。
## 留出素材集

### 构建原则

- 以 round6 的 ignored manifest.json 与 source_inventory.json 为排除表：先按源文件路径排除 round6 用过的文件，再在导出时复核源文件 sha256 不与 round6 相交；两者同时成立才接收。
- 原 12 个 round6 照片文件夹：沿用 round6 的池条件（p_root 为 RGB/RGBA、横向且 ≥1.5MP；其他文件夹为 ≥0.5×该文件夹最大像素），按 sha1(文件名) 排序并优先不同尺寸，取排序中 round6 未用的下一批文件。共 16 项：photo_root 2、photo_g2010 2、photo_g2013 2、photo_g2014a 1、photo_g2014b 1、photo_g2016 2、photo_g2011 1、photo_gclass 1、photo_gtonghai 1、photo_gxilongtan 1、photo_gamp 1、photo_gcats 1。
- round6 未用的 6 个新照片文件夹（匿名 photo_newA..photo_newF，映射只在 ignored manifest 的 groups.photo_folder_map 中）：按文件相对路径 sha1 排序、优先不同尺寸，筛选条件为图像类型与像素范围；photo_newA 2 项（筛选 2–25MP，避免 >25MP 超大图）、photo_newB 2 项（筛选横向 2–25MP，取前 24 个有效候选）、photo_newC 1 项（RGB ≥3MP）、photo_newD 1 项、photo_newE 1 项（≥4MP）、photo_newF 1 项（≥5MP）。共 8 项。新文件夹中 photo_newC 为图形/壁纸类内容，非相机照片；结果中该分组单独列出。
- 游戏：game0..game3 各取 4 项未用文件，共 16 项；沿用 round6 的 shots 目录与 sha1(文件名) 排序，优先不同分辨率；不重复 round6 用过的 16 个文件名。
- window：本会话成功新增 1 张 CUA 窗口截图 hwin00（chat_assistant 类窗口，2058×833，JPEG RGB，sha256 120708be…），与 round6 的 16 张 window 截图的 sha256 均不相同。批量新增窗口抓取在委派会话中受 CUA 自动审批限制，未完成后继抓取；因此 window_cua 类只有 1 项，不能代表 round6 的 16 张窗口覆盖。
- screen：round6 未用的两个 OneDrive 截图文件夹共取 16 张历史屏幕截图，作为独立补充类别，不等同于 window_cua。其中 screen_snip 8 张来自可变尺寸截图文件夹（候选 126 张，筛选宽度 ≥600、高度 ≥300、像素 ≥400k 并按内容 sha256 去重，按 sha1(文件名) 排序优先不同尺寸）；screen_desktop4k 8 张为 3840×2400 桌面全屏截图（候选 177 张唯一内容，按 sha1(文件名) 排序取前 8）。这 16 张的源色 RGBA 在全部像素上 alpha 恒为 255，转 RGB 不丢失透明信息。
- 色彩与布局转换沿用 round6：RGB24 为 8-bit 行优先 RGB；I420 为 BT.601 limited-range 整数近似，色度 2×2 盒式平均（奇数宽高先边缘填充）；NV12 与 I420 使用相同 Y/U/V 样本，UV 交错。NV12 只为 game 生成 16 条，不额外为 photo/screen/window 生成。

### 规模与覆盖

| 类别 | 项目 | 流 | 布局 | 像素 | 原始字节 |
|---|---:|---:|---|---:|---:|
| photo | 24 | 48 | rgb24, i420 | 164,621,752 | 740,798,104 |
| game | 16 | 48 | rgb24, i420, nv12 | 89,062,940 | 534,380,692 |
| window | 1 | 2 | rgb24, i420 | 1,714,314 | 7,715,442 |
| screen | 16 | 32 | rgb24, i420 | 89,218,900 | 401,493,884 |
| 合计 | 57 | 130 | — | 344,617,906 | 1,684,388,122 |

- 分辨率覆盖 32 种；最常见的为 3840×2400（9 项）、3648×2736（7 项）、3840×2160（5 项）、3440×1440（3 项）、2560×1440（3 项）、2736×3648（3 项）、2976×1984（2 项），其余多为 1 项级尺寸（含 2058×833 的 window、8 个 1 项级 screen 尺寸等）。完整清单见 results/holdout_items.csv 与 results/dataset_stats.json 的 by_dimensions。
- alpha：29 项带 alpha 通道。13 项游戏源含 alpha，其中 hgame05、hgame08、hgame10 的 alpha 最小值分别为 155、0、0，属于 alpha_varying，按 round6 相同规则在 RGB(32,36,43) 上扁平化，仅为诊断（3 项 × 3 布局 = 9 条流，不是 alpha 无损）；其余 10 项游戏 alpha 恒为 255。16 张 screen 的 RGBA 源 alpha 恒为 255。photo 与 window 无 alpha。
- 数据缺口：round6 已使用 7 相机 ×10 帧共 70 项 auto（及 14 条 NV12），本留出集没有独立 auto 数据，不得用于声称「auto 70/70 泛化通过」；需要用户提供新采集片段才能补上。新增 CUA window 只有 1 项；screen 是历史桌面截图补充，不是新窗口采集，也不能按窗口应用种类分层。照片仍有 16 项来自 round6 的同一批目录（不同文件），属于同来源分布、不同文件；不能称完全独立的新场景。
- 隐私与匿名：本地文件名、目录路径、窗口标题只在 ignored 的 bin/qoi-next-research/data/round7/manifest.json、new_roots.json、cua_windows/capture_meta_r7.json 等文件中；research/qoi-next/rate8-holdout/results/ 下 CSV/JSON 只含匿名 ID、匿名分组、尺寸、哈希与计数；本报告不写个人目录名或源文件名。

## 上游基线（QOI RGB24 / QOY I420、NV12）

- 工具与口径：research/qoi-next/rate8-holdout/baseline.cpp 用 g++ 16.2.1（WSL）编译；RGB24 走 third_party/qoi.h 原版 QOI（QOI_MALLOC 定向 arena，benchmark/qoi_ref.cpp），I420/NV12 走 third_party/qoy.h 原版 QOY 的 YCbCr420A 路径（benchmark/qoy_ref.c，经 qoypp_bench_image 的 layout_to_blocks / blocks_to_layout）。与 realset_bench.cpp 的 build_baselines 同规则。
- 每条流先编码再解码并与 raw 逐字节比较（含 odd 宽高、NV12 布局往返），130/130 通过；对 round6 的 196 条流复跑，QOI/QOY 字节与 realset/results/screen.json 中 qoi-enc/qoy-enc 的 stream_bytes 196/196 相同，见 results/parity_baseline.json。
- 输出 results/upstream_baseline.csv：id, category, group, layout, width, height, pixels, upstream, bytes, bpp；bpp = 8 × 完整流字节 / 像素。上游字节为各自完整码流（QOI 含 14B 头与 8B 尾标记，共 22B；QOY 含其帧头/尾），不是仅载荷。
- 留出集总计（全部 130 流）：上游 604,493,681 字节，加权 bpp 6.213；去重 114 流为 559,200,609 字节、bpp 6.491。分类别查看见下表及 results/est_w8_gw8.csv 的 upstream_bpp 列。

## W8 / GW8 预计结果

### 估算规则

- 用 numpy 逐位复现 review-rate6/probe.ps1 的 RateCheck：每 8 样本块一个 3-bit 标签，位宽取值 {0,2,3,4,5,6,7,8}；位宽 0 表示 8 个 ZigZag 残差全零，位宽 8 表示原值 8-bit；载荷为 8 × w 位。逐分量逐行 LEFT 预测（行首 prev=0），按模 256 差分并 ZigZag。
- 短尾按 probe.ps1：16 样本组不足 16 时，若剩余 ≥8，则把前 8 样本按一个 W8 块编码、其后每个样本 8-bit 原值；剩余 <8 时全部样本 8-bit 原值。位流跨行、跨平面连续，帧末一次补零到整字节；总字节 = 32 + ceil(总位数 / 8)。32B 帧头所有候选一致计入。
- GW8：RGB24 先做可逆的 (R−G, G, B−G) mod 256 变换，YUV 不变；YUV 的 GW8 与 W8 必然相等。该规则完全是用户估算口径的复算，未对 holdout 调参。
- 复算一致性：round6 review-rate6/sizes.csv 的 196 行中，W8 列与 GW8 列均 196/196 一致（results/parity_estimator_round6.json）；因此下面的 W8/GW8 数字可作为 rate8-codec 实际码流的字节核对基准，但仍是估算，不是实测码流大小。

### 按类别与布局

| 类别 | 布局 | 流数 | 上游 bpp | W8 bpp | W8 严格胜 | W8 总字节 Δ | GW8 bpp | GW8 严格胜 | GW8 总字节 Δ |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| photo | rgb24 | 24 | 11.343 | 12.305 | 5/24 (20.8%) | +8.48% | 9.707 | 22/24 (91.7%) | -14.43% |
| photo | i420 | 24 | 5.196 | 5.139 | 15/24 (62.5%) | -1.11% | 5.139 | 15/24 (62.5%) | -1.11% |
| game | rgb24 | 16 | 8.846 | 8.876 | 9/16 (56.3%) | +0.33% | 8.719 | 12/16 (75.0%) | -1.44% |
| game | i420 | 16 | 4.068 | 3.862 | 9/16 (56.3%) | -5.07% | 3.862 | 9/16 (56.3%) | -5.07% |
| game | nv12 | 16 | 4.068 | 3.862 | 9/16 (56.3%) | -5.07% | 3.862 | 9/16 (56.3%) | -5.07% |
| window | rgb24 | 1 | 7.335 | 9.063 | 0/1 (0.0%) | +23.56% | 6.739 | 1/1 (100.0%) | -8.12% |
| window | i420 | 1 | 3.638 | 3.697 | 0/1 (0.0%) | +1.62% | 3.697 | 0/1 (0.0%) | +1.62% |
| screen | rgb24 | 16 | 4.140 | 6.340 | 1/16 (6.3%) | +53.15% | 5.327 | 3/16 (18.8%) | +28.69% |
| screen | i420 | 16 | 2.382 | 2.803 | 3/16 (18.8%) | +17.66% | 2.803 | 3/16 (18.8%) | +17.66% |

按类别合并（含该类别所有布局）：

| 类别 | 流数 | 上游 bpp | W8 严格胜 | W8 Δ | GW8 严格胜 | GW8 Δ |
|---|---:|---:|---:|---:|---:|---:|
| photo | 48 | 8.270 | 20/48 | +5.47% | 37/48 | -10.24% |
| game | 48 | 5.661 | 27/48 | -2.25% | 30/48 | -3.18% |
| window | 2 | 5.487 | 0/2 | +16.28% | 1/2 | -4.89% |
| screen | 32 | 3.261 | 4/32 | +40.19% | 6/32 | +24.66% |

### 总体

| 口径 | 方案 | 流数 | 上游字节 | 上游 bpp | 候选字节 | 候选 bpp | 总字节 Δ | 严格更小 | 相等 | 严格更大 |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 全部流 | W8 | 130 | 604,493,681 | 6.213 | 648,445,322 | 6.665 | +7.27% | 51/130 (39.2%) | 0 | 79 |
| 全部流 | GW8 | 130 | 604,493,681 | 6.213 | 581,446,668 | 5.977 | -3.81% | 74/130 (56.9%) | 0 | 56 |
| 去重（排除 16 条 NV12） | W8 | 114 | 559,200,609 | 6.491 | 605,448,418 | 7.027 | +8.27% | 42/114 (36.8%) | 0 | 72 |
| 去重（排除 16 条 NV12） | GW8 | 114 | 559,200,609 | 6.491 | 538,449,764 | 6.250 | -3.71% | 65/114 (57.0%) | 0 | 49 |

注：全部 130 流包含 16 条 NV12，它们与同 item 的 I420 使用相同的逻辑样本（仅 UV 交错），W8/GW8/QOY 估算字节相等；报告结论应以去重口径 114 流为主，带 NV12 的 130 流汇总只用于与 round6 的 196 条流口径对齐。所有流严格更小/相等/更大计数之和等于流数；留出集没有相等项。

### 分组明细（匿名）

| 类别 | 分组（匿名） | 流数 | 上游 bpp | W8 严格胜 | W8 Δ | GW8 严格胜 | GW8 Δ |
|---|---|---:|---:|---:|---:|---:|---:|
| game | game0 | 12 | 6.829 | 5/12 | -1.89% | 6/12 | -2.17% |
| game | game1 | 12 | 4.441 | 4/12 | +9.10% | 6/12 | +2.63% |
| game | game2 | 12 | 4.925 | 6/12 | +4.21% | 6/12 | +0.50% |
| game | game3 | 12 | 6.372 | 12/12 | -10.53% | 12/12 | -7.97% |
| photo | photo_g2010 | 4 | 8.089 | 2/4 | +6.21% | 4/4 | -10.05% |
| photo | photo_g2011 | 2 | 7.611 | 1/2 | +4.82% | 2/2 | -7.21% |
| photo | photo_g2013 | 4 | 8.556 | 2/4 | +7.00% | 4/4 | -14.00% |
| photo | photo_g2014a | 2 | 8.935 | 1/2 | +8.70% | 2/2 | -8.61% |
| photo | photo_g2014b | 2 | 9.204 | 1/2 | -0.10% | 1/2 | -8.10% |
| photo | photo_g2016 | 4 | 10.710 | 2/4 | -2.16% | 3/4 | -11.68% |
| photo | photo_gamp | 2 | 9.523 | 1/2 | +4.61% | 2/2 | -12.70% |
| photo | photo_gcats | 2 | 7.905 | 0/2 | +4.78% | 1/2 | -5.97% |
| photo | photo_gclass | 2 | 8.272 | 0/2 | +4.77% | 1/2 | -11.34% |
| photo | photo_gtonghai | 2 | 9.439 | 2/2 | -7.33% | 2/2 | -9.32% |
| photo | photo_gxilongtan | 2 | 12.190 | 1/2 | +3.25% | 2/2 | -11.12% |
| photo | photo_newA | 4 | 9.169 | 2/4 | +1.68% | 3/4 | -11.28% |
| photo | photo_newB | 4 | 7.155 | 1/4 | +17.08% | 3/4 | -15.48% |
| photo | photo_newC | 2 | 3.090 | 0/2 | +31.80% | 0/2 | +39.23% |
| photo | photo_newD | 2 | 9.370 | 1/2 | +8.48% | 2/2 | -12.27% |
| photo | photo_newE | 2 | 8.795 | 1/2 | +6.41% | 2/2 | -10.95% |
| photo | photo_newF | 2 | 8.268 | 2/2 | -1.40% | 2/2 | -9.32% |
| photo | photo_root | 4 | 2.394 | 0/4 | +38.08% | 1/4 | +19.75% |
| screen | screen_desktop4k | 16 | 2.756 | 0/16 | +51.92% | 1/16 | +32.31% |
| screen | screen_snip | 16 | 5.665 | 4/16 | +13.02% | 5/16 | +6.95% |
| window | window_cua_r7 | 2 | 5.487 | 0/2 | +16.28% | 1/2 | -4.89% |

### 与 round6 的对照

| 桶 | round6 W8 | round6 GW8 | round7 对应桶 | holdout W8 | holdout GW8 |
|---|---:|---:|---|---:|---:|
| 照片 RGB24 | 2/16 | 16/16 | photo/rgb24 24 项流 | 5/24 | 22/24 |
| 照片 I420 | 12/16 | 12/16 | photo/i420 24 项流 | 15/24 | 15/24 |
| 游戏 RGB24 | 7/16 | 11/16 | game/rgb24 16 项流 | 9/16 | 12/16 |
| 游戏 I420 | 12/16 | 12/16 | game/i420 16 项流 | 9/16 | 9/16 |
| 窗口 RGB24 | 0/16 | 6/16 | window/rgb24 1 项流 | 0/1 | 1/1 |
| 窗口 I420 | 4/16 | 4/16 | window/i420 1 项流 | 0/1 | 0/1 |
| （无 round6 同类） | — | — | screen/rgb24 16 项流（历史截图） | 1/16 | 3/16 |
| （无 round6 同类） | — | — | screen/i420 16 项流（历史截图） | 3/16 | 3/16 |
| 车载 I420 | 70/70 | 70/70 | 未覆盖 | — | — |
| 全部布局 | 133/196 | 157/196 | 130 条流 | 51/130 | 74/130 |
| 不重复计 | 107/166 | 131/166 | 114 条流（排除 NV12） | 42/114 | 65/114 |

- 总量对照：round6 全部布局上游 712,547,186 字节，W8 701,416,601（−1.56%），GW8 653,792,673（−8.25%）；round7 holdout 上游 604,493,681 字节，W8 648,445,322（+7.27%），GW8 581,446,668（−3.81%）。round6 去重口径 W8 −0.74%、GW8 −8.39%；round7 去重 W8 +8.27%、GW8 −3.71%。
- round6 与 round7 的类别构成不同（round6 有 84 条 auto 流；round7 无 auto、含 32 条 screen 流），所以总体胜率只作趋势参照，不能直接当成同分布估计；按相同类别看，照片 I420、游戏 I420 胜率下降，照片 RGB24 的 GW8 从 16/16 降至 22/24，游戏 RGB24 则大致持平（W8 略高，GW8 12/16 对 11/16）。

## 解读与局限

- 留出集削弱了 round6 的乐观结论：W8 在全部流与多数桶上不再占到上游便宜（全流总字节反而 +7.27%，只有 photo/i420、game/i420 的合计略小，且游戏/照片 RGB24 均略膨胀），说明 round6 的 W8 133/196 很可能包含对特定 196 条流（尤其是 70 条 auto）和特定选样的依赖。
- GW8 的独立文件优势仍然存在，但不是「照片 RGB24 全胜」：22/24 胜、总字节 −14.43%、bpp 11.343→9.707 是留出集上最稳的正面证据；旧 12 文件夹中新取文件的 32 条照片流 GW8 为 25/32 胜（−10.82%），新 6 文件夹的 16 条照片流为 12/16 胜（−9.44%），两类都保持优势；但 photo_root 与 photo_newC（壁纸/图形）是弱分组，photo_root 仅 1/4 胜、photo_newC 0/2 胜。
- 照片 I420 的 GW8 15/24（62.5%）虽然总字节 −1.11%，但胜率从 round6 12/16 降下来；游戏 I420 9/16（56.3%，总字节 −5.07%）。游戏/照片 I420 的小幅净节省依赖少数大幅胜出样本，不能只看总字节就称稳。
- UI/窗口类仍是明显短板：screen（16 张历史截图、32 流）W8 4/32、GW8 6/32；screen rgb24 GW8 仅 3/16 且总字节 +28.69%，screen_desktop4k 的 16 条流中 W8 0/16、GW8 1/16。唯一新 CUA window hwin00 的 RGB24 上 GW8 胜（−8.12%），但 I420 的 W8/GW8 均略输（+1.62%）；1 项样本不能支撑对窗口类的泛化结论。
- 最关键的留出缺口是 auto：round6 的 W8 70/70 全部集中在车载 7 相机；本留出集完全未覆盖 auto，而用户提供的数据已被 round6 用完 70 帧。没有新采集片段时，W8 对真实 auto 泛化的证据仍然不足；新增自动驾驶 H.265 片段应优先于继续在 round6 上调参。
- 所有 W8/GW8 数字都是按用户估算规则的位长预测，不是实际码流，不含真实编码器的 header 细节之外的实现差异、也不证明能通过解码/边界测试；rate8-codec 需要在本留出集上实际编码并逐字节核对。上游 QOI/QOY 字节来自原版参考且与 round6 的参考字节 196/196 吻合。
- 留出集不是概率抽样意义上的独立测试集：照片仍复用了 round6 的 12 个文件夹中的未用文件，游戏仍是同一批游戏目录的未用截图，screen 是同一 OneDrive 下的历史截图；源文件级独立（sha256 零交集、文件未用）成立，集合/时间/应用分布级独立不成立。总体样本量 57 项/114 条去重流也较小，未做置信区间。
- alpha 仅按 round6 诊断口径扁平化 3 项 alpha_varying 游戏（9 条流），不能给出 RGBA/YUVA420 的无损压缩率结论；16 张 screen 的 RGBA alpha 恒 255，其 RGB24/I420 比较是无损等价的。
- 原始数据只在 ignored bin/ 下：bin/qoi-next-research/data/round7/raw 保存 57 项 × 各自布局 raw（1.684GB）；忽略的 manifest.json 记录本机源路径映射，禁止复制到 research/ 或提交。research 下本报告与 results/ 仅有匿名 ID/分组、尺寸、哈希、计数与统计。

## 文件与复跑

| 路径 | 内容 |
|---|---|
| research/qoi-next/rate8-holdout/build_dataset.py | 读取 round6 排除表与 ignored round7/new_roots.json，抽样写 ignored raw、manifest、streams.tsv，并写匿名 holdout_items.csv / dataset_stats.json |
| research/qoi-next/rate8-holdout/baseline.cpp、build_baseline.sh | 上游 QOI/QOY 基线工具与 WSL 构建脚本（构建到 bin/qoi-next-research/data/round7/build/） |
| research/qoi-next/rate8-holdout/estimate_holdout.py | W8/GW8 numpy 估算器、round6 196 流一致性检查、holdout 130 流汇总 |
| research/qoi-next/rate8-holdout/validate_holdout.py | raw/源哈希、manifest/streams/CSV/汇总的一致性验证 |
| research/qoi-next/rate8-holdout/results/holdout_items.csv | 57 项匿名清单（ID、类别、分组、宽高、alpha、各布局字节与 sha256） |
| research/qoi-next/rate8-holdout/results/dataset_stats.json | 匿名统计、alpha、分组、尺寸、缺口与转换说明 |
| research/qoi-next/rate8-holdout/results/upstream_baseline.csv | 130 条流的 QOI/QOY 上游字节与 bpp |
| research/qoi-next/rate8-holdout/results/est_w8_gw8.csv | 130 条流的 W8/GW8 预计字节、bpp、相对上游胜负 |
| research/qoi-next/rate8-holdout/results/est_summary.json | 总体、类别、布局、分组的汇总统计 |
| research/qoi-next/rate8-holdout/results/parity_baseline.json、parity_estimator_round6.json、validation.json | 196/196 基线一致性、196/196 估算一致性、留出集验证结果 |
| bin/qoi-next-research/data/round7/streams.tsv（ignored） | 供下游读取的 130 条流索引：id、category、group、layout、width、height、pixels、raw_path、bytes、sha256；raw_path 相对 worktree 根 |
| bin/qoi-next-research/data/round7/manifest.json（ignored） | 57 项完整 ignored manifest（含本机源路径/文件名、组映射、capture 元数据） |

复跑命令（工作目录=worktree 根）：

- Windows 侧（有 numpy+Pillow 的 Python 3.10）：python research/qoi-next/rate8-holdout/build_dataset.py（依赖 ignored round6 数据、round7/new_roots.json 与 cua_windows/hwin00 元数据）。
- WSL：bash research/qoi-next/rate8-holdout/build_baseline.sh，再运行 bin/qoi-next-research/data/round7/build/holdout_baseline --tsv bin/qoi-next-research/data/round7/streams.tsv --out research/qoi-next/rate8-holdout/results/upstream_baseline.csv。
- Windows：python research/qoi-next/rate8-holdout/estimate_holdout.py；python research/qoi-next/rate8-holdout/validate_holdout.py。
- 本次调用日志保存在 ignored 的 bin/qoi-next-research/data/round7/{build_dataset.log,baseline.log,estimate.log,parity_round6.log}；其它 ignored 探索脚本和中间数据保留在该目录，未复制到 research。

## 后续 rate8-codec 使用（验证入口）

- 直接读取 bin/qoi-next-research/data/round7/streams.tsv 的 130 条流（列同第 6 节文件表），逐条运行实际 W8/GW8 编码/解码，并核对 results/est_w8_gw8.csv 的 W8_bytes/GW8_bytes（以及两端实际流是否满足 32B header + 规则）；注意 GW8 只对 RGB24 生效，YUV 的 GW8 与 W8 相同。
- 先对 130 条流核对实际字节 = 估算字节；逐字节解码回 raw 时应对 130/130 成立；其中 hgame05、hgame08、hgame10 的 9 条流是 alpha_varying 的扁平化诊断，不算 alpha 无损验收。
- 若需要与 round6 直接拼接报告，请分别使用「全部布局 130 流」与「去重 114 流」两套口径；不要将 16 条 game NV12 作为独立内容重复计权。

## 实际编解码复核（rate8-codec 回填）

rate8-codec 已用实际的标量 W8/GW8 编解码器对 task-36 的 130 条流完成实测并逐流对账，结果与上文估算完全一致，无需修正本报告的预计数字：

- 实际字节 == 估算列：W8 130/130、GW8 130/130；与上游胜负判定 130/130；encode→decode byte-exact：W8 130/130、GW8 130/130；encode/decode stats 130/130 一致；260 条流位计数 0 失败。
- raw 大小与 sha256 130/130 与 ignored streams.tsv 一致；upstream_baseline 130/130 匹配；est_summary.json 的 all、去重、by_category_all、by_category_layout、by_group、by_group_layout 共 92 个统计块全部与实测一致。
- 实测总计：全部 130 流 W8 51/0/79、648,445,322 B（+7.27%），GW8 74/0/56、581,446,668 B（−3.81%）；去重 114 流 W8 42/0/72、605,448,418 B（+8.27%），GW8 65/0/49、538,449,764 B（−3.71%）。
- 产出文件：research/qoi-next/rate8/results/holdout_actual.csv（130 行逐流实际字节、估算、上游、胜负、roundtrip、标签直方图）、holdout_summary.json、holdout_tables.md、holdout_stream_sha256.csv（260 条 .qn8，缺失 0、字节不符 0）；报告见 research/qoi-next/rate8/REPORT.md §10。
- 口径与局限按本文保留：全部 130 与去重 114 两行并列；无 auto、window 仅 1 项、screen 为历史截图、3 项 alpha_varying 游戏为扁平化诊断；round6 的 133/157 不外推；全量尺寸硬门槛仍未通过。
