# QOI Next 第三轮验证素材扩充（corpus）

对应共享任务 `task-17`（Timeline tree-ef590f593fe7e17f，tasks=corpus）。本目录只新增/修改 `research/qoi-next/corpus/` 与 git-ignored 的 `bin/qoi-next-research/data/round3/`；没有修改其他目录，没有 `git add/commit/stage`。

**一句话结论**：新增 **37 项**验证素材（17 张真实系统壁纸 + 1 张本机用户截图 + 8 个真实系统透明 PNG 图标/插画/卡片 + 11 个确定性合成夹具），统一导出 RGB24、I420、NV12（带 alpha 的项另有 RGBA32）共 **126 个 raw 文件 / 991.7 MB**（全部在 ignored bin，不进 git）。按既有 `stats_tool.cpp` 口径算出 **89 条**统计行（16 样本基线、残差、QOI/QOY 参考字节与 E2b 位宽档字节模型），并与既有 3 张真实图（win_img0/win_img28/win_img50）的 `analysis/results` 做了 **324 项逐项校验全部通过**。真实桌面 UI 截图、真人像/实物与本地视频帧仍未覆盖；UI/文字/图表/透明以系统真实 PNG + 确定性合成夹具补足，只能做机制与覆盖量化，不能当作真实屏幕分布。

## 0. 交付物与入口

| 路径 | 作用 |
|---|---|
| [build_corpus.py](build_corpus.py) | 真实源文件清单 + 合成清单；导出 raw、写 `../../../bin/qoi-next-research/data/round3/manifest.json` / dataset.tsv / validation_real.tsv；Windows CPython（需 Pillow+numpy） |
| [fixtures.py](fixtures.py) | 11 个确定性合成夹具（真实 Windows 字体；无随机数，固定常量/公式） |
| [corpus_stats.cpp](corpus_stats.cpp) | C++17 基线统计：残差、E2 16 样本块、E2b tier 模型、QOI 参考编码器（链接 `benchmark/qoi_ref.cpp`）、QOY 参考编码器（链接 `benchmark/qoy_ref.c` + `qoypp_bench_image.cpp`） |
| [run_stats.sh](run_stats.sh) | WSL 内编译 + 运行 + 校验 + 汇总；构建产物只写 `bin/.../round3/_build/` |
| [validate_against_stats_tool.py](validate_against_stats_tool.py) | manifest/raw sha256、尺寸、dataset 行、NV12↔I420 逻辑等值、与既有 stats_tool 结果的逐项比较 |
| [summarize_corpus.py](summarize_corpus.py) | 生成 CSV 与 `results/summary.md`（仅标准库） |
| [results/summary.md](results/summary.md) | 自动生成的完整逐项表（37 项 / 89 行） |
| [results/baseline.csv](results/baseline.csv) | 89 行基线：残差摘要、E2 模式计数/bpp、QOI/QOY bpp 等 |
| [results/tiers.csv](results/tiers.csv) | 89 行 × 7 个位宽档集合 = 623 行字节模型（bpp + 分档标签数） |
| [results/inventory.csv](results/inventory.csv) | 37 项清单（来源、模式、尺寸、alpha 统计、文件字节数等） |
| [results/corpus_stats.json](results/corpus_stats.json) | 完整结构化结果（含各分量残差/块计数、QOI/QOY 细分） |
| [results/validation_real_stats.json](results/validation_real_stats.json) | 对既有 win_img0/28/50 的复算（仅用于校验） |
| [results/verification.json](results/verification.json) | 7 项校验结果 + 324 项比较计数 |

原始数据全部位于 `bin/qoi-next-research/data/round3/`（git ignored）：`manifest.json`（112,726 B）、`dataset.tsv`（89 数据行）、`validation_real.tsv`、`<name>/{rgb24,i420,nv12}.raw`、带 alpha 项的 `<name>/rgba32.raw`、合成项的 `<name>/source.png`；`_build/`（构建产物与运行日志）也在该 ignored 目录下。目检用联系表已按 lead 收尾要求删除（非交付物；含系统壁纸缩略图，不发布）。

## 1. 本机素材盘点与筛选

### 1.1 C:\Windows\Web（递归共 36 个图像文件，不是 44）

| 目录 | 数量 | 实际内容 | 采用 |
|---|---:|---|---|
| `Wallpaper\ThemeA` img20–23 | 4 | 暗底紫/蓝/橙红/绿光晕弧（4K） | img20、img23（2） |
| `Wallpaper\ThemeB` img24–27 | 4 | 暗底彩色立体缎带；img24=3840×2401（奇高）、img26=3841×2400（奇宽） | img24、img25（2）；奇宽另用 Screen img103 |
| `Wallpaper\ThemeC` img28–31 | 4 | 自然风景湖山；img28 是现有 win_img28 | img29、img30、img31（3） |
| `Wallpaper\ThemeD` img32–35 | 4 | 浅色折纸/纸花；img32/33=3841×2400（奇宽） | img33（奇宽）、img34（2） |
| `Wallpaper\Windows` img0、img19 | 2 | 蓝色花冠亮/暗版（4K）；img0 是现有 win_img0 | 不重复；暗版取 `4K\...\img19_1920x1200.jpg` |
| `Wallpaper\Spotlight` img14、img50 | 2 | img14 与现有 win_img0 源 sha256 相同；img50 是现有 | 不重复 |
| `4K\Wallpaper\Windows` | 2 | img0/img19 的 1920×1200 缩放版 | img19_1200；img0_1200 不重复 |
| `Screen` img100–105 | 6 | **锁屏壁纸，不是 UI 截图**：img100 亮蓝花冠 3840×2160；img101 与 ThemeA/img21 同 sha256；img102 日落湖 6400×4000；img103 暗底彩带 3839×2400；img104 浅蓝折面；img105 纯平蓝 1920×1200 | img100、img102、img103、img104、img105（5） |
| `touchkeyboard` 8 张 | 8 | 暗 4 + 亮 4 的抽象丝绸背景（2736×1539），**不含键盘 UI** | ThemeDark000、ThemeLight001（2） |

- 去重：`Spotlight\img14.jpg` 与现有 win_img0 同 sha256（a37491a5…）；`ThemeA\img21.jpg` 与 `Screen\img101.jpg` 同 sha256（25f520fc…）；4K 目录的 img0/img19 是原图缩放版。现有 win_img0/28/50 保持单独保留，没有重复导入。
- 结论：`Screen` 与 `touchkeyboard` 都不是真实 UI 截图；壁纸以渲染/插画风格的自然风景、抽象暗亮图、平滑纹理为主。

### 1.2 C:\Windows\Web 之外

- **用户截图**：`C:\Users\zgblc\Pictures\Screenshots\屏幕截图 2023-03-10 204757.png` 是本机唯一一张截图（891×800，RGBA 但 alpha 全 255）。内容为白底二次元游戏角色，**不是 UI 布局截图**；作为“真实截图/高调平底”样本纳入（`real_shot_game_character`）。
- **真实透明系统 PNG**：在 `C:\Windows\SystemResources`、`C:\Windows\ImmersiveControlPanel\images` 找到大量 RGBA/LA 资源，选择 8 个：白色线条电话/叉号/奖章图标（96–256²）、彩色 MicrosoftFamily（256²）、控制面板齿轮图标 TinyTile（284²）、极稀疏的 splashscreen 齿轮（2480×1200，94.7% 全透明）、OOBE 冰淇淋插画（1080×1080，52.4% 全透明、带抗锯齿圆）、ControlCenter PausedCapture 圆角卡片（414×260，alpha 64..255）。这些是**系统真实资产**，不是合成图。
- **本地视频**：Windows 的 ffmpeg 8.1.2 与 WSL 的 ffmpeg n9.0.2 均可用；但检查 `C:\Windows\Media`、`C:\Users\Public`、`C:\Users\zgblc\{Videos,Pictures,Downloads,Desktop}`、`C:\tools`、`C:\Temp` 及 `E:\Git\qoipp` 均未找到 mp4/mkv/avi/mov/webm 等本地视频文件 → **视频帧明确未覆盖**，没有用合成帧冒充。

### 1.3 最终成集（37 项）

| 组 | 条目 | 内容/分辨率 | 说明 |
|---|---:|---|---|
| real_wallpaper | 17 | 4K 风景 4（含 6400×4000）、暗底光晕 2、暗底缎带 3、浅色折纸 3、Windows 花冠 2、纯平蓝 1、丝绸纹理 2 | 17 张全为不透明 RGB24；含 3 个奇宽/奇高项与 3 个非 4K 尺寸（1920×1200、3840×2160、2736×1539） |
| real_screenshot | 1 | 891×800 游戏角色 | 非 UI；alpha 常量 255 |
| real_system_asset | 8 | 真实透明图标/插画/卡片 | 全为 alpha 项（LA 2、RGBA 6；LA 转 RGBA 时 L→RGB） |
| synthetic 不透明 | 4 | 浅色运营仪表盘 1600×900、深色集群监控 1600×900、深色代码编辑器 1280×800、3× 超采样矢量图表 1200×800 | RGB24；真实 Windows 字体（Microsoft YaHei / Segoe UI / Consolas）抗锯齿文字、大色块、柱/环/折线图 |
| synthetic 透明 | 7 | 透明底 6 行抗锯齿文字条 1536×384（CJK+拉丁+等宽、半透明行）、alpha 斜坡 1024×512、径向 alpha 光晕 768×768、平色 sprite 网格 512×512、4× 超采样抗锯齿图标 512×512、全透明平色 256×256、半透明平色 256×256 | RGBA32；覆盖连续 alpha、稀疏/密集 alpha、crisp 边缘、平色透明/半透明 |
| **合计** | **37** | 22 不透明 + 15 带 alpha；160,719,944 像素；22 种分辨率 | 6 个奇宽/奇高项；最小 96×96，最大 6400×4000 |

**alpha 项**：真实 8 个 + 合成 7 个 = 15 个。每个带 alpha 项导出 `rgba32.raw`（主数据，直通 alpha）与 `rgb24.raw`、`i420.raw`、`nv12.raw`（后三者是把 alpha 合成到 `RGB(32,36,43)` 后的扁平化图，**仅用于 RGB24/YUV 诊断，不能代表带 alpha 编码**）。
**已知不足**：没有真实桌面/UI 截图；没有真人像/实拍人像（`real_shot_game_character` 是二次元游戏角色）；真实透明资产是系统图标/插画，不是复杂 App 界面；自然风景只有 4 张且都是系统渲染壁纸；无视频帧。

## 2. 目录、格式与转换口径

```text
bin/qoi-next-research/data/round3/            (git ignored)
  manifest.json  dataset.tsv  validation_real.tsv
  <name>/rgb24.raw  i420.raw  nv12.raw  [rgba32.raw]  [source.png for synthetic]
  _build/      # corpus_stats 可执行文件、qoy_ref.o、运行日志
research/qoi-next/corpus/                     (git tracked)
  build_corpus.py  fixtures.py  corpus_stats.cpp  run_stats.sh
  validate_against_stats_tool.py  summarize_corpus.py  REPORT.md
  results/{summary.md,baseline.csv,tiers.csv,inventory.csv,corpus_stats.json,
           validation_real_stats.json,verification.json}
```

**raw 布局**（top-down，8 bit/通道，无对齐填充）：

| layout | 字节顺序 | 大小 | 说明 |
|---|---|---|---|
| rgb24 | R,G,B 交错 | w·h·3 | 不透明项：源 RGB（Pillow 解码，不做 ICC 变换）；alpha 项：直通 alpha 合成到 RGB(32,36,43)（round((src·a+bg·(255−a))/255)） |
| rgba32 | R,G,B,A 交错，直通（非预乘） | w·h·4 | 仅 has_alpha 项；保留源 alpha；LA 源转为 RGBA（L 复制到 R,G,B） |
| i420 | Y 后 U 后 V | w·h + 2·cw·ch | cw=⌈w/2⌉，ch=⌈h/2⌉ |
| nv12 | Y 后 UV 交错 | w·h + 2·cw·ch | 与 i420 使用同一 Y、U、V 样本；逐项断言 Y 相同且去交错 U/V 相同 |

**外部转换（只作 dataset preparation，不属于编解码器行为）**：

```text
R,G,B → int32
Y = clip(((( 66R + 129G +  25B + 128) >> 8) + 16), 0, 255)
U = clip((((−38R −  74G + 112B + 128) >> 8) + 128), 0, 255)
V = clip((((112R −  94G −  18B + 128) >> 8) + 128), 0, 255)   # U/V 先全分辨率再 2×2 平均
奇宽/奇高：先对 U/V 每平面按 edge 复制补到偶数，再按 2×2 求和 (sum+2)>>2
i420 = Y | Uc | Vc；nv12 = Y | U0,V0,U1,V1,…
```
与既有 `analysis/prepare_real.py` 的公式/取整完全一致；对奇数尺寸补 edge 后求均值。**它不覆盖 4:4:4/4:2:2、10-bit/HDR、相机原生 YUV、YUVA；alpha 项的 I420/NV12 丢失 alpha（来自扁平化 rgb24），只能作诊断。**

**manifest.json**：schema `qoi-next-round3-corpus-v1`；每项含 `source / source_kind / source_format / source_mode / source_bytes / source_sha256`、`width/height/cw/ch`、`bit_depth_per_channel=8`、`channels`、`has_alpha`、alpha 的 `min/max/zero_share/opaque_share/partial_share`、`rgb24_semantics`、`flatten_bg_rgb`、`files`（每文件相对仓库路径、bytes、sha256）、`conversions`；顶层含 `tool_versions`（Python 3.10.11、Pillow 11.0.0、numpy 1.26.3）、字体文件 sha256、筛选/排除与负面发现（含“视频帧未覆盖”）。**版权/再分发**：Windows 壁纸与系统 PNG 是 Microsoft 系统内容，仅在原位置引用/读取，原始字节与派生数据只写 ignored bin；报告与 results 仅含元数据与数字。不要把 raw 或任何预览缩略图加入版本库。

## 3. 基线口径与校验

**E2 基线（16 样本分量块，无字典、无跨通道、LEFT）**：按平面逐行每 16 样本一块（RGB/RGBA 每行一层；4:2:0 为 Y 平面 + U/V 平面，各自按 16 样本块）；每块按 `RUN → DIFF2 → DIFF4 → RAW` 分类（残差=相对块首左样本/块内前一样本的模 256 有符号差；行首 left=0；RUN 全 0；DIFF2∈[−2,1]；DIFF4∈[−8,7]）；成本 `RUN 1 B、DIFF2 5 B、DIFF4 9 B、RAW 17 B`；短尾 <16 样本直接写原值 n B（无标签、不计块）。`baseline_bpp = 16·bytes / (w·h)`，**不含 32 B 帧头**；CSV 另存 `baseline_bpp_32h=(bytes+32)·8/(w·h)`。该口径与 `analysis/stats_tool.cpp` 的 E2 完全一致（见校验）。

**E2b 位宽档模型**：每完整块求最小 b∈1..8 使全部残差落入有符号 b-bit `[−2^(b−1), 2^(b−1)−1]`；b=2/4 与 DIFF2/DIFF4 区间相同。档位载荷 = 1+2b B，超集回退 RAW 17 B，RUN 1 B，短尾原值。输出 7 个集合：`{4}`、`{2,4}`、`{2,3,4}`、`{2,4,5}`、`{2,3,4,5}`、`{2,3,4,5,6}`、`{2,3,4,5,6,7}`。**只是字节模型，不是已实现码流，也没有吞吐数据。** 本工具同时输出各档位块数（`tiers.csv`），便于后续候选核对。

**QOI 基线**：`rgb24`/`rgba32` 行用未改动的 `third_party/qoi.h` 参考编码器（经 `benchmark/qoi_ref.cpp` 的 arena）编码全部像素，`total_bpp` 为总字节（含 14 B 头+8 B 尾=22 B）×8/(w·h)；另有独立 chunk 计数（RUN/INDEX/DIFF/LUMA/RGB/RGBA、run_pixels 等）并与参考长度逐项校验相等。**QOY 基线**：`i420` 行用 `benchmark/qoy_ref.c` 的 `qoy_ref_encode_blocks`（输入为 `qoypp_bench::make_reference_blocks` 的平面 I420 参考块交错），总字节折 bpp（含 QOY 自身头）；NV12 与 I420 逻辑样本相同，共用同一行，不重复标成独立结果。**注意 QOI 自己的 22 B 头尾与块基线的 32 B 帧头口径不同，小图（如 96×96、256×256）头开销显著，必须用总字节同口径比较。**

**校验（`results/verification.json`，全部通过）**：

1. 126 个导出 raw 文件及全部 37 个源文件（真实源按 manifest 路径读取，合成项为 source.png）的存在性、字节数、SHA-256 与 manifest 一致。7 项检查、324 项比较全部通过。
2. `dataset.tsv` 89 行覆盖全部 37 项 ×（rgb24 + i420 + 带 alpha 的 rgba32）。
3. 全部 37 项的 NV12 与 I420 逻辑样本（Y、去交错 U/V）逐字节相等。
4. `corpus_stats` 内部检查（样本守恒、模式计数守恒、tier 块数守恒等）通过。
5. **对既有 stats_tool 的 324 项比较通过**：win_img0/win_img28/win_img50 的 rgb24 与 i420：E2 bytes/bpp/模式计数、残差聚合（samples/zero_share/mean_abs/in_diff2/in_diff4）、QOI/QOY 总字节与 bpp、QOI 6 类 chunk 数、E2b 四个既有变体（only4/two_four/tiers_2_3_4_5_6/tiers_2_to_7）的 bytes 与 8 类块数，全部一致（bpp 比较容差 1e-7 是受到 stats JSON 9 位数字格式影响；字节/计数为精确相等）。

**锁定的哈希**：manifest.json SHA-256 `b562c0e517924d4a995de1765c54becbf3417657cdaf9a4f09d35671e09f1cff`；dataset.tsv `22169bd3a9e6845329d3d86ce92899a558a1cb6b3c054f026a80333a405e187f`；corpus_stats.json `9c6aaa77295e20b6c1b76ad4643ac49d6011736d7901bb6e5d887963a0c4b2a0`；summary.md `029b5a33ceabb6751b0eea8e078189172b37c7f903d757c9c5f7bbc9840029d6`。重跑 `run_stats.sh` 两次得到相同结果文件哈希。

## 4. 覆盖量化（基线结果）

完整逐项数值见 `results/summary.md`、`baseline.csv`、`tiers.csv`。以下为报告摘录。

### 4.1 按 layout 的加权汇总（Σbytes / Σpixels；会被 4K 壁纸像素主导，仅作总览，不代表分布平均）

| layout | 行数 | 像素数 | 基线 bpp | 基线 +32B 头 | QOI/QOY 总字节 bpp |
|---|---:|---:|---:|---:|---:|
| rgb24 | 37 | 160,719,944 | 8.8868 | 8.8868 | **4.6197**（QOI） |
| rgba32 | 15 | 6,839,496 | 5.3076 | 5.3082 | **3.2668**（QOI） |
| i420 | 37 | 160,719,944 | 3.6383 | 3.6383 | **2.5827**（QOY） |

i420 加权 tier 模型（不含 32 B 头）：`{4}` 4.9055、`{2,4}` 3.6383（=基线）、`{2,3,4}` 3.5051、`{2,4,5}` 3.5084、`{2,3,4,5}` 3.3753、`{2,3,4,5,6}` 3.3214（−8.7%）、`{2..7}` 3.3038。7-bit 档的增量仅 −0.0176 bpp（相对 {2..6}），与第二轮结论方向一致。**生成/合成像素与真实 4K 壁纸像素混在同一加权总里，不能直接外推为真实语料码率。**

### 4.2 分组中位数（每组条目等权，避免被大图和小图的数量淹没）

| layout / 组 | n | 基线 bpp 中位 | QOI 或 QOY bpp 中位 | 残差 mean_abs 中位 | zero_share 中位 | in_diff4 样本占比中位 |
|---|---:|---:|---:|---:|---:|---:|
| rgb24 real_wallpaper | 17 | 8.652 | QOI 4.975 | 0.622 | 0.709 | 0.993 |
| i420 real_wallpaper | 17 | 3.341 | QOY 2.660 | 0.392 | 0.801 | 0.996 |
| rgb24 real_screenshot（仅 1） | 1 | 5.904 | QOI 3.251 | 1.470 | 0.886 | 0.960 |
| i420 real_screenshot | 1 | 3.392 | QOY 1.454 | 1.166 | 0.854 | 0.966 |
| rgba32 real_system_asset | 8 | 6.974 | QOI 2.560 | — | — | — |
| rgba32 synthetic alpha | 7 | 6.672 | QOI 1.260 | — | — | — |
| rgb24 synthetic opaque | 4 | 4.26–5.61（范围） | QOI 0.69–1.33 | — | — | — |

### 4.3 代表性不透明项（bpp；base 不含 32 B 帧头；QOI/QOY 含自身头）

| name | 尺寸 | rgb24 base | QOI rgb24 | i420 base | i420 {2..6} | QOY i420 |
|---|---|---:|---:|---:|---:|---:|
| real_land_lake_forest | 3840×2400 | 14.8746 | 9.1603 | 6.0556 | 5.2744 | 4.6892 |
| real_land_sunrise | 3840×2400 | 11.5146 | 6.6560 | 4.4648 | 3.9530 | 3.6935 |
| real_land_sunset_hires | 6400×4000 | 8.6104 | 3.7183 | 3.3410 | 3.1216 | 2.3654 |
| real_glow_purple | 3840×2400 | 6.8334 | 3.1516 | 2.8092 | 2.7135 | 1.9374 |
| real_ribbon_orange | 3840×2400 | 10.5515 | 6.3761 | 4.5962 | 3.9771 | 2.8832 |
| real_ribbon_oddw（3839 奇宽） | 3839×2400 | 9.3313 | 5.8240 | 4.0874 | 3.5801 | 2.6596 |
| real_paper_pink | 3840×2400 | 8.6524 | 4.3127 | 3.3281 | 3.1473 | 2.7540 |
| real_bloom_bright_uhd | 3840×2160 | 8.1622 | 4.1795 | 3.2656 | 3.1428 | 2.5952 |
| real_silk_dark | 2736×1539 | 13.0281 | 7.8505 | 5.3001 | 4.6204 | 3.9299 |
| real_shot_game_character | 891×800 | 5.9037 | 3.2508 | 3.3916 | 3.0033 | 1.4540 |
| real_flat_blue（纯平色极端） | 1920×1200 | 1.6500 | 0.1291 | 0.8833 | 0.8833 | 0.0003 |
| syn_ui_dashboard_light | 1600×900 | 5.3856 | 0.7507 | 2.8789 | 2.6740 | 0.8135 |
| syn_ui_dashboard_dark | 1600×900 | 4.7016 | 0.6944 | 2.3460 | 2.1972 | 0.6748 |
| syn_ui_code_editor_dark | 1280×800 | 4.2615 | 0.8064 | 1.8753 | 1.8384 | 0.7262 |
| syn_chart_vector | 1200×800 | 5.6145 | 1.3260 | 3.6866 | 3.0497 | 0.9158 |

读法（只描述基线覆盖，不是新候选结论）：真实壁纸 i420 base 范围 0.88（纯平蓝）～6.06；排除纯平蓝后 2.69–6.06，tier {2..6} 逐项下降约 1.6%–13.6%（合成 chart 达 −17.3%）。真实壁纸/截图/纹理的 COLOR 组合中，RGB24 的 QOI 中位 4.975 明显低于 16 样本块基线 8.652；UI 合成图的 QOI 0.69–1.33 对块基线 4.26–5.61（机制与 rgb-route 一致），但这 4 张是合成图，不是真实截图。**QOY、QOI 与块基线是不同格式/不同头口径，这里只记录数值，不用于给第三轮候选下结论。**

### 4.4 代表性 alpha 项（rgba32；alpha 是主数据）

| name | 尺寸 | rgba32 base | {2..6} 模型 | QOI rgba32 | 相对块基线 |
|---|---|---:|---:|---:|---|
| real_icon_answer | 96×96 | 7.0590 | 7.0382 | 2.5990 | QOI 小 |
| real_icon_family | 256×256 | 9.4619 | 9.3635 | 1.0909 | QOI 小 |
| real_icon_splash（稀疏 logo） | 2480×1200 | 2.5186 | 2.5092 | 0.4861 | QOI 小 |
| real_ui_card_paused | 414×260 | 15.3638 | 13.5960 | 9.7252 | QOI 小 |
| syn_text_strip_aa（透明文字） | 1536×384 | 6.6715 | 6.3050 | 1.4097 | QOI 小 |
| syn_sprite_flat（平色 sprite） | 512×512 | 10.4113 | 9.6430 | 0.6470 | QOI 小 |
| syn_alpha_ramp（连续半透明） | 1024×512 | 9.9936 | 9.9370 | 13.6035 | **块小** |
| syn_alpha_radial（径向半透明） | 768×768 | 7.5800 | 7.5221 | 13.2742 | **块小** |
| syn_flat_transparent | 256×256 | 2.0000 | 2.0000 | 0.1320 | QOI 小 |
| syn_flat_semitransparent | 256×256 | 4.0000 | 4.0000 | 0.1324 | QOI 小 |

汇总：15 个带 alpha 项中 QOI 在 13 项小于块基线；只有 2 个连续半透明渐变由块基线胜出（且 {2..6} 相对 {2,4} 几乎不变，说明这类 alpha 的主要增益可能来自 RAW 以外档位/未来变换，而不是单纯 bit 档；本报告不做外推）。真实系统资产上 QOI 为块基线的 0.12–0.63×（8/8 均更小），合成平色 sprite 0.647 vs 10.411、透明文字 1.410 vs 6.672；与 rgb-route 的合成透明夹具结论同向，且现在包含真实系统 PNG 资产。**alpha 项的 i420/nv12 来自扁平化 RGB24，仅诊断用，未计入 alpha 结论。**

### 4.5 奇尺寸、短尾与极端值覆盖

- 6 个奇宽/奇高项：`real_shot_game_character` 891×800、`real_ribbon_oddh` 3840×2401（奇高，Y 无 16 块短尾，只触发色度边缘填充）、`real_ribbon_oddw` 3839×2400、`real_paper_grey_oddw` 3841×2400、`real_silk_dark/light` 2736×1539（色度宽 1368 产生短尾）。
- 短尾例（来自 baseline.csv）：`real_shot_game_character` rgb24 tails=2400/tail_samples=26400、i420 1600/20000；`real_ribbon_oddw` rgb24 7200/108000、i420 2400/36000；`real_paper_grey_oddw` rgb24 7200/7200、i420 4800/4800；`real_silk_dark` i420 1540/12320。这批样本能暴露“尾块不计字典/短尾按有效长度”等路径。
- 极端值：`real_flat_blue` i420 RUN 块占 98.89%，其余 1.11% 为每行首块 RAW（left=0），{2..6} 与 base 相同 0.8833，QOY 0.0003（总字节极小）；`real_icon_splash` rgba32 61.7% 零 alpha、i420 均来自扁平化；`syn_flat_transparent` 全透明平色 → 块基线 2.0、QOI 0.1320；`syn_flat_semitransparent` 块基线 4.0（4 个常量平面每行首块 RAW，其余 RUN；不是全 RUN）、QOI 0.1324。这些是边界测试，不代表真实分布。

## 5. 后续候选同范围复测建议

### 5.1 复测操作约定（避免再次口径不一）

1. **固定数据**：复测前记录 `manifest.json` SHA-256 `b562c0e5…`（或候选若用同一 bin 原样数据，只需 dataset.tsv SHA `22169bd3…`）。候选结果需写明 corpus 名称、layout、是否含 32 B 头，并与 `results/baseline.csv` 的同一 layout 比较；不要跨 layout、跨头口径比较。
2. **先全量正确性，再性能**：每个候选在全部 37 项相应 layout 上做逐字节往返/错误边界（尾块、奇尺寸、截断、容量）。性能用同机同构建、绑核、预热、交错、3 轮 ≥25 样本，报每轮中位与 P95；不把不同轮绝对 MP/s 混比。
3. **先小冒烟再全量**：冒烟子集（约 10 项）建议 `real_land_lake_forest`（i420+rgb24，自然风景主战场）、`real_land_sunrise`、`real_land_sunset_hires`（6400×4000）、`real_ribbon_oddw`（奇宽短尾）、`real_silk_dark`（奇数色度短尾）、`real_flat_blue`（RUN 极端）、`syn_ui_dashboard_light`（RGB 屏幕）、`syn_text_strip_aa`（RGBA 抗锯齿文字）、`syn_alpha_ramp`（连续 alpha）、`real_icon_splash`（稀疏 alpha）。通过后再跑全量 37 项 89 行。
4. **按内容分组报告**：真实壁纸/截图/系统资产/合成分别汇总；合成 UI 只证明机制，不写成“真实 UI 结论”。加权汇总必须注明被大图像素主导，附逐项或组中位。
5. **同配置指标**：码率（含 32 B 头的总字节与 bpp）、编码/解码 P50/P95 MP/s、往返错误数、指令/分支仅在有测量时报告；分别给出每档位的实际块数并与 `tiers.csv` 的字节模型核对（尤其 T6/T7/RAW）。

### 5.2 建议命名/用途/限制清单

| 建议命名（候选/结果前缀） | 用途 | 首选语料与 layout | 限制/必须说明 |
|---|---|---|---|
| `r3-base24` | 逐块 {2,4}、dict=none、无变换的第三轮对照锚点 | 不透明项 rgb24 与 i420 全量；另 3 张既有真实图 | 仅 alpha=0、LEFT、单 Slice、完整几何；只作对照，不能宣称达到 6–7 bpp |
| `r3-shared6`（可加 `-n4/-n8/-n16/-n32` 灵敏度） | 同模式每 6 完整块共享标签（全 DIFF4 组省标签） | i420 不透明全量 + 奇数宽高/短尾项；另既有 win_img28 | 只按既有 PLAN 对全 DIFF4 组省标签；混合组保留原标签+组头；组不跨 Slice；不完整组回落逐块；**alpha/RGBA 组定义与 RGB 扫描组需另行规定，当前未定义，不应用此候选外推 alpha**；字节模型不是实测 |
| `r3-lean234` | {2,3,4} 精简档：量化 DIFF3 的收益与成本 | i420 不透明全量（地理风景、暗底光晕、缎带、纹理、UI 合成） | 去掉 5/6 bit 档；高方差/alpha 项（若支持）可能回退 RAW；需按类别报码率与吞吐，不能只看生成 photo |
| `r3-lean245` | {2,4,5} 精简档：量化 DIFF5 的收益 | 同上；特别看 RAW 占比高的缎带/丝绸/纹理 | 无 DIFF3/6；测试 T5 分支成本；与 {2,3,4} 不叠加对比 |
| `r3-lean2345` | {2,3,4,5} 去 DIFF6 的折中 | i420 全量；高 alpha/高残差项（rgba32 若实现） | 需报告删除 DIFF6 在 alpha/渐变上的损失（E2b 可见部分项）；字节模型只覆盖字节，不含解码成本 |
| `r3-full23456` | 完整 {2,3,4,5,6} 多档位同实现对照 | i420 全量 + rgba32（若支持 alpha）；与 `tiers.csv` 比对 T2..T6/RAW 块数 | 第二轮同实现吞吐未稳定达 2 G；解码中位、P95、分支/指令均需重测；旧实验码流 flags bit10 属实验性，需保持可控开关 |
| `r3-full234567`（可选） | 加入 7-bit 的灵敏度 | i420/rgba32；尤其 alpha 变化项 | E2b 实测增益很小（i420 加权 −0.0176 bpp；rgba32 加权 −0.0442 bpp），优先级低；不当作主候选 |
| `r3-dictnone` / `r3-dictfifo-opt` / `r3-dictdirect-cheap` | 优化 FIFO 查找与低成本直接映射对比；strict single-pass 与否分开 | i420 不透明全量；重点 `syn_ui_dashboard_*`、`syn_code_editor`、`real_flat_blue`、`real_icon_splash`、`real_ui_card_paused`（INDEX 多）及现有真实图 | 第二轮 direct 受 FNV 串行限制、FIFO 在真实 4K 仅 1.88–2.0 G；不要混合 direct/FIFO/none。若整帧重跑，需单列首次 INDEX 在 0/25/50/90/99%/无 INDEX 的样本；本语料有 INDEX 密集与无 INDEX 两类但未做“首次 INDEX 位置”标注 |
| `r3-tagsep` / `r3-slice{8,16,32}` / `r3-shared6+slice` | 局部 Tag 分离（隐式批长/前缀和）、Slice、两者组合 | i420 不透明全量；必含奇宽/奇高、短尾项；另既有真实图 | 组/批不跨 Slice，末 Slice 行数不足、短尾与组边界需单独测试；固定几何标签数不能沿用帧头回填（见 PLAN）；吞吐/内存/前缀和成本分别报告 |
| `r3-rgb-qoi`（逐像素 QOI 兼容） | RGB/RGBA 的 QOI 路线对照（含 QOI 自身 22 B 头尾） | 全部 37 项 rgb24 与 15 项 rgba32；重点合成 UI/图表/文字、系统图标、真实壁纸/截图 | 像素模式建议只支持 packed RGB24/RGBA32、显式 mode、不混用块内；真实 UI 缺失 → 合成 UI 只作机制；QOI 编解码相对块基线仍有不同头口径 |
| `r3-rgb-block` | RGB/RGBA 块路线（cross × dict × tiers 同实现复测） | 不透明真实壁纸 rgb24；alpha 项 rgba32（若支持）；合成 UI 作反例 | 当前 block 基线是 identity/无字典/{2,4}；cross+fifo+多档位组合**尚未同实现实测**，不能把字节模型 6.996/7.587/13.656 当结果；须报告同实现吞吐与码率；alpha 目前未进入 fastpath |
| `r3-alpha-block` | RGBA alpha 路径候选（平色透明/抗锯齿文字/图标 vs 连续半透明） | rgba32 全量 15 项；分别报真实系统资产与合成；`syn_alpha_ramp/radial` 与 `real_icon_*`/`syn_text_strip_aa` 对照 | alpha 项的 I420/NV12 是扁平化诊断，不可用于 alpha 结论；块基线不含 alpha 头；连续 alpha 主要靠未来实现验证，当前只有字节模型；QOI 的 22 B 头在 96² 图标上影响大 |
| `r3-video` | 视频帧复测（真实视频输入） | 需补采本地/授权视频后抽取 | **本次未覆盖**：本机有 ffmpeg（Windows 8.1.2 / WSL n9.0.2）但未找到本地视频文件；不要用合成帧替代后声称视频覆盖 |

## 6. 限制与未覆盖

- **真实桌面/UI 截图缺失**：`C:\Windows\Web\Screen` 6 张全是锁屏壁纸；touchkeyboard 8 张只是丝绸背景；唯一用户截图是白底游戏角色。UI/文字/图表为确定性合成（PIL + 真实 Windows 字体），不含真实应用窗口、控件、字体次像素渲染（ClearType 未启用）、弹窗/滚动/视频叠加等；不能代表真实屏幕内容分布。
- **视频帧缺失**：ffmpeg 存在但本机未找到本地视频；未使用网上资源或合成视频帧。
- **无真人像/实拍实物**：自然风景是 4 张系统渲染壁纸（其中 1 张 6400×4000）；无手机/相机原始照片、无 EXIF 方向、无 RAW/多帧；二次元游戏截图不是人像。
- **透明资产范围**：8 个真实系统 PNG 是图标、插画、圆角卡片，尺寸 96²–2480×1200；没有真实 App 截图或复杂分层 PSD；真实 alpha 项少（8 个）且部分很小。
- **位深/格式**：全部 8 bit/通道、RGB/RGBA/I420/NV12；无 10/12/16-bit、HDR/色调映射、4:4:4/4:2:2、YUVA、行业色彩空间/ICC 变换（Pillow 仅解码 JPEG 像素，不做色彩管理）。alpha 项 YUV 来自扁平化 RGB24（丢失 alpha）。
- **转换非规范行为**：I420/NV12 是外部 BT.601 limited-range 整数近似（2×2 均值、奇数 edge 填充），仅供候选验证数据准备；不是相机原生 YUV，不影响码流定义。
- **统计口径局限**：只测字节/残差，不测吞吐、编码时间、内存；E2b 是字节模型（不含共享标签/字典/跨通道组合）；QOI/QOY 是参考编码器字节数，不是优化实现速度。基线是无字典无变换的 16 样本 E2；不能把它当作第三轮最优候选的对手下结论。
- **加权汇总局限**：按像素加权被 4K 壁纸主导；报告已给分组中位/逐项 CSV。合成小图的加权影响很小（合成仅 7.2M/160.7M 像素），但逐项表可见其机制。纯平蓝/全透明等极端样本会拉低或抬高平均值，不能代表内容分布。
- **可移植性/再生成**：raw 在 ignored bin，不随 git 分发；在其他机器重建需有相同的 Windows 源文件/权限，并且 Pillow/libjpeg/FreeType 版本可能造成像素级差异（本机版本已记入 manifest；源文件与 raw SHA-256 固定）。合成 PNG 保存依赖 Pillow 版本，脚本本身无随机数；运行完整构建需 Windows 源路径存在。`--only` 可重建子集，但只有在完整运行时才重写 manifest/dataset。字体是系统字体（`C:\Windows\Fonts`），未复制进仓库；manifest 记录其 SHA-256。系统壁纸/图标/截图亦不进 git。
- **路径/时间**：manifest 中源路径含 `C:\...` 与本机绝对路径，换机需按同源复制；工具版本记录的是本次生成版本。优先保留确定性，未在 manifest 写生成时间戳。

## 7. 复现命令与本次环境

```powershell
# 1) 在 Windows 仓库根（本工作树）导出 raw + manifest：
#    CPython 3.10.11, Pillow 11.0.0, numpy 1.26.3
python research/qoi-next/corpus/build_corpus.py

# 2) 在 WSL/Linux（gcc/g++ 16.2.1, Python 3.14.10）编译并计算、校验、汇总：
bash research/qoi-next/corpus/run_stats.sh

# 可选：只重建某些条目的 raw（不会重写 manifest/dataset；之后需完整重跑才能恢复完整 manifest）
python research/qoi-next/corpus/build_corpus.py --only real_land_lake_forest,syn_ui_dashboard_light
```

- 构建产物：`bin/qoi-next-research/data/round3/_build/{corpus_stats,qoy_ref.o,*.log,last_run_meta.txt}`。
- 本次运行：Windows Python 3.10.11 / Pillow 11.0.0 / numpy 1.26.3；WSL Linux 6.18.58.1-microsoft-standard-WSL2 x86_64，gcc/g++ 16.2.1，Python 3.14.10。
- 运行 `run_stats.sh` 后验证：`verification.json` passed=true、7 checks、324 comparisons；结果文件哈希见第 3 节（两次重跑一致）。
- 与既有文件的边界：仅新增本目录与 `bin/.../round3/`；未改 `analysis/`、`prototype/`、`bench/`、`rgb-route/` 等，未执行 git add/commit/stage。