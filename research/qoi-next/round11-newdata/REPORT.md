# QOI Next 第十一轮：全新透明素材分层诊断（round11-newdata / newdata11）

- 任务：共享任务 `task-59`；Timeline `tree-63731d7c648bbd7a`，`tasks=newdata11`；负责人 `newdata11`。
- 工作目录：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`），分支 `feat-qoi-next`，用户已提交 `17a3a38`。
- 写入范围：仅 `research/qoi-next/round11-newdata/` 与 ignored `bin/qoi-next-research/build-round11-newdata/`。旧目录只读；未修改其他 agent scope；未 `git add/commit/stage`。
- **口径**：本报告的所有字节、差值、节省率均来自 **实际完整码流** 与 **实际回环**；没有估算列，也没有性能/SIMD/CUDA 结论。

## 摘要（先读结论与边界）

- **不冒充新留出**：旧 45 项与第十轮 74 项（合计 119）都是设计集，只用于排除与历史对照，不进入本报告统计。本轮另建 **25 项**与历史/旧119来源及 raw 均不相交的透明 PNG 分层目的性样本，ID `r11a00..r11a24`；不是随机样本、不是盲留出、不是自然透明总体代表。
- **数量与缺口**：`lt64` 8 项、`c256` 8 项、`thousands` 8 项、`continuous` **仅 1 项**；合计 25 项、3,189,375 px。全部是本地**软件随附/开源图形**：11 项软件 UI 图、8 项开源应用自带图、5 项开源交通标志资产、1 项软件运行时图块图集（480×256 的 256 色 tileset）。**没有找到任何真正独立的自然透明图或独立角色立绘**；`continuous` 只有 1 张 210×221、K=19,199 的应用插图，不把它当作“自然真彩”代表。因此本集只支持小样本机制/颜色基数诊断，不支持总体泛化或“普遍胜出”结论。
- **独立性与 raw 校验通过**：25 个源 SHA 全唯一；源路径、源 SHA、源父目录与历史及旧119/round10 交集均为 0；25 个直接父目录/来源族全唯一；100 个 raw 文件（25×4 布局）重读大小/SHA 全对；RGBA32/i420/alpha/YUVA420P 与历史 raw SHA 命中各 0；新集内跨项 raw 重复各 0。
- **上游实际基线**：QOI RGBA32 与 QOY4 共 **50/50 条实际流回环通过**；QOI 合计 **810,122 B**，QOY4 合计 **638,321 B**。
- **主候选 RGBA11 0x24（第二表 b=8/256 槽）**：**501,126 B vs QOI 810,122 B**，实际省 **308,996 B = 38.1419%**，**23 胜 / 0 平 / 2 负**；两个负项为 `r11a23`（lt64，+97 B）与 `r11a10`（c256，+84 B）。不是全胜。
- **主候选 YUVA11 0x15（ROW_RUN + 四平面 gap8）**：**427,760 B vs QOY4 638,321 B**，实际省 **210,561 B = 32.9867%**，**24 胜 / 0 平 / 1 负**；唯一负项 `r11a12`（c256，+470 B）。不是全胜。
- **逐项关系**：22/25 项两种主候选都赢；3 项各在一种格式负：`r11a10`、`r11a23` 仅 RGBA 负，`r11a12` 仅 YUVA 负。没有任何一项两种格式都负。
- **诊断性实际流**：RGBA 第二表 b6/0x1C 为 517,667 B（21/0/4），b10/0x2C 为 497,076 B（22/0/3）；b10 在这 25 项上比主候选 b8 少 4,050 B，但负项更多；b6 比 b8 多 16,541 B。它们只是诊断，不据此改 lead 暂定的最终 profile `0x24`/`0x15`，也不混入主表。
- **验证**：主候选 RGBA 0x24 25/25 实际 encode→decode raw 精确，25/25 CRC 通过；YUVA 0x15 25/25 encode、verify、decode、4096 B 分片 decode 均精确，25/25 CRC 通过；b6/b10 各 25/25 回环。另与 c99ref11 当前 `qnref` 快照对拍：25/25 项 RGBA 0x24 码流、25/25 项 YUVA 0x15 码流 **逐字节相等**（快照证据，非最终审核）。

## 1. 与旧集切割、预注册与排除

- 旧 45 = `alpha9/items_alpha9.tsv` 的 `round9_holdout` 27 + `legacy15` 15 + `round8_alpha` 3；第十轮 74 = `round10-newdata` 的 61 主组 + 13 补充组。两者都是设计集，本轮只在排除集合里读取，不用于任何新集统计。
- 排除并集读取自 `data/round{6,7,8}/manifest.json`、`data/round9/{alpha,video}_manifest.json`、`corpus/results/inventory.csv`、`round10-newdata/results/newdata_items.csv`（源 SHA 与所有 layout raw SHA），以及 `alpha9` 现有 raw 文件 SHA。载入的排除集合大小：源路径 235、源 SHA 309、旧源父目录 69、历史 raw SHA 1,151（含 round10 CSV 的全部 layout SHA 与旧 45 raw）。
- 因为 round10 的 ignored 本地 manifest 目前不在 build 目录，round10 的三个 owner 源根（其 SillyTavern 仓库根与两个 Windows 系统资源根）整体排除；根清单只保存在 ignored `excluded_roots.json`，未写进本报告或 tracked 结果。
- 未纳入：私人成人角色卡图目录、Steam 商业游戏目录、用户个人媒体/模型/项目目录、`_references`、harness 用户数据/NSFW 目录；未联网；未扫描整盘。
- **透明 PNG 预注册**：Pillow 实际打开为 PNG；`alpha_min < 255` 且 `alpha_unique > 1`；文件 4,096–4,000,000 px、≤12,000,000 B；直通解码 RGBA，不预乘/ICC/去透明 RGB/扁平化；不重采样；源 SHA 跨副本去重。
- **来源独立预注册**：源路径、源 SHA、直接父目录、来源族均不得与历史并集或旧119重叠；每来源族最多 1 项。RPG Maker RTP 的 2000/2003 及多安装副本按素材类别规范化成同一族；VS Code 与其 fork 共用规范化族；某云端盘应用的多个分辨率目录按模块级归族。同一角色/同目录剩余变体/同包其他资源不冒充独立。
- **raw 级预注册**：RGBA32、i420、alpha、YUVA420P 任一 SHA 与历史/旧119 raw 重合即该来源族跳过；新集内也不得有两项相同 RGBA/i420/YUVA raw。该条在实际建 raw 时触发并修正（见 §2.1）。
- **颜色基数分桶（唯一桶，按直通 RGBA 解码的精确 RGBA 四元组去重数 K）**：`lt64` 2≤K≤63；`c256` 64≤K≤512（约 256 色带）；`thousands` 513≤K≤16,384；`continuous` K≥16,385（高色数代理，不把 K 单独等同连续；报告同时给 K 与 K_RGB、alpha 统计）。阈值在读取任何新候选 K 前写定，未因结果修改。
- **选样规则（非按码率/结果）**：盘点只计算 alpha、K、尺寸与来源哈希；纳入清单冻结前未运行任何 QOI/QOY/候选编码器。每桶最多 8 项；超额时先按预注册来源类型优先级、再按源 SHA-256 字典序取；同族在该桶的代表=桶内最小源 SHA；分配顺序按稀缺度固定为 `continuous → thousands → c256 → lt64`。源类型优先级从高到低：运行时精灵/图块图集、开源应用自带插图、开源项目交通图形、软件 UI/图标、系统壳 UI、软件文档图、其他。

## 2. 本地盘点、冻结与最终样本

- 有限盘点 16 个本地根规格（安装软件随附资源、开源应用包、开源仓库素材、软件文档/主题图、启动器图等）；实际分析 751 条 alpha 变化候选行，跨副本/版本/池按源 SHA 去重后 **556 个唯一来源、89 个规范族**。具体本机路径、应用名与文件名只在 ignored 的 `inventory_specs.json`、`inventory_candidates.json`、`newdata_manifest.json` 与日志中；tracked 脚本不含本机用户路径。
- 去重后、分配前各族可落入的桶（同族可能跨桶，合计大于 89）：`lt64` 22 族、`c256` 47 族、`thousands` 42 族、`continuous` **1 族**。这说明本地这种“软件随附图形”盘点里，连续高色数透明资产极稀缺；不能把该结论外推到未扫描的素材。

### 2.1 冻结过程中按预注册规则处理的两次重复

1. **解码像素重复**：首次建 raw 时，两个不同源 SHA 的 UI 图（不同模块、同应用族）解码 RGBA 完全相同，触发新集 raw 唯一性。未运行任何编码器前，按族优先级与源 SHA 字典序保留规范项，跳过重复族并从同桶下一顺位补位（`lt64` 1 族）。脚本 `select_items.py` 增加了解码 RGBA 哈希去重，源级/raw 级均为0重复后才冻结。
2. **与历史 raw 的跨应用同像**：再次补位后，一个 300×300 启动图形的 rgba32/i420/alpha/yuva 四个 raw SHA 与第十轮补充组 `r10u11` 的四个 raw SHA 分别完全相同（源 PNG 字节与源路径不同，像素相同）。于是把“待生成四布局任一 raw 与历史 raw 集合命中”加入冻结跳过条件，跳过该来源族，再从同桶下一顺位补位，得到最终 25 项。两次处理都发生在任何编码器执行之前，不依据码长；最终 100 raw 校验通过。

### 2.2 最终 25 项分层清单（冻结于任何编码之前）

| 桶 | ID 范围 | 项 | 像素 | K_RGBA 范围 | 宽/高范围 | partial-alpha 范围 | 来源类型构成 |
|---|---|---:|---:|---|---|---|---|
| `lt64` | `r11a17..r11a24` | 8 | 347,518 | 11–59 | 宽 64–730，高 58–300 | 0–7.2656% | `software_ui_graphics` 7 + `open_source_traffic_sign_assets` 1 |
| `c256` | `r11a09..r11a16` | 8 | 1,762,340 | 137–511 | 宽 68–1702，高 68–738 | 0–69.0156% | `installed_runtime_sprite_atlas` 1 + `open_source_app_graphics` 3 + `open_source_traffic_sign_assets` 2 + `software_ui_graphics` 2 |
| `thousands` | `r11a01..r11a08` | 8 | 1,033,107 | 811–12,652 | 宽 92–1000，高 39–768 | 4.727–59.4334% | `open_source_app_graphics` 4 + `open_source_traffic_sign_assets` 2 + `software_ui_graphics` 2 |
| `continuous` | `r11a00` | 1 | 46,410 | 19,199 | 210×221 | 52.3357% | `open_source_app_graphics` 1 |
| **合计** | `r11a00..r11a24` | **25** | **3,189,375** | 11–19,199 | — | — | 软件 UI 11 + 开源应用图 8 + 交通标志 5 + 运行时图集 1 |

- `continuous` 唯一项：K=19,199、K_RGB=16,780、alpha_unique=247、partial-alpha=52.3357%、210×221 的开源应用插图（并非自然照片）。
- `lt64` 8 项包含 K=11–59；`c256` 包括 K=511 的 68×68 UI 图与 K=256 的 480×256 256 色图集；`thousands` 最高 K=12,652（398×266 UI 图）。完整逐项 K、K_RGB、alpha 统计、尺寸与 raw SHA 见 `results/r11_items.csv` 与 `results/r11_stats.json`。

## 3. 实际 raw 构造与独立校验

- 每项写 4 个 raw 到 ignored：`rgba32.raw`＝直通 RGBA R,G,B,A（W×H×4）；`i420.raw`＝由同一直通 RGB 用 round10/round9 相同 BT.601 有限范围整数公式（`Y=((66R+129G+25B+128)>>8)+16`，`U=((-38R-74G+112B+128)>>8)+128`，`V=((112R-94G-18B+128)>>8)+128`，奇边复制后 2×2 盒式平均 `(sum+2)>>2`）；`alpha.raw`＝全分辨率 straight A；`yuva420p.raw`＝`i420`+全分辨率 A（Y｜U｜V｜A）。不丢弃透明像素 RGB。
- 100 个 raw（25×4）全部重读校验大小与 SHA；结果 `results/r11_validation.json`：`passed=true`、`raw_bad=[]`、`source_sha_in_historical_or_round10=0`、`source_path_in_historical=0`、`source_parent_dir_in_historical_or_round10root=0`、`round10_source_sha_hits=0`、`explicit_round10_root_hits=0`、`all_alpha_varying=true`、`selected_parent_dirs_unique=25`、`selected_dir_dups=0`、跨项 raw 重复四布局均 0、四布局历史 raw SHA 命中均 0。
- raw、实际流、解码回环文件与编译物只在 ignored；tracked 的 `r11_items.csv` 仅匿名 ID、统计、源 SHA 与 raw 长度/SHA，不含本地路径/文件名。

## 4. 上游实际完整流基线（QOI RGBA32 / QOY4）

- 复用只读 `round9-newdata/baseline_alpha.cpp` 经 WSL 编译到 ignored：QOI＝仓库 `third_party/qoi.h` channels=4 RGBA32（经 benchmark `qoi_ref.cpp`，完整头尾）；QOY4＝benchmark `qoy_ref.c` + `qoypp_bench::make_reference_blocks(..., true)` channels=4 YCbCr420A（完整头尾；解码回 blocks 并回写四平面与原始 i420/A 逐字节比较）。输入为上述 `rgba32.raw` 与 `i420.raw` 加 RGBA alpha。
- **50/50 条实际流往返通过**（QOI 25/25；QOY4 25/25；QOY4 layout 回写 25/25）；逐项实际字节见 `results/r11_upstream_actual.csv` 与 `r11_candidates_actual.csv` 的 `qoi_*`/`qoy4_*` 列，流 SHA 见 CSV。

| 颜色基数桶 | 项 | 像素 | QOI RGBA32 B | QOI bpp | QOY4 B | QOY4 bpp |
|---|---:|---:|---:|---:|---:|---:|
| `lt64` | 8 | 347,518 | 22,540 | 0.518880 | 30,465 | 0.701316 |
| `c256` | 8 | 1,762,340 | 226,991 | 1.030407 | 252,436 | 1.145913 |
| `thousands` | 8 | 1,033,107 | 481,370 | 3.727552 | 319,954 | 2.477606 |
| `continuous` | 1 | 46,410 | 79,221 | 13.655850 | 35,466 | 6.113510 |
| **合计** | **25** | **3,189,375** | **810,122** | **2.032052** | **638,321** | **1.601119** |

## 5. 主候选实际结果（全部 25 项逐项实际 encode→decode）

### 5.1 工具与主 profile

- 主 RGBA 候选：`rgba11_tool`（冻结副本 sha256 `04a46a5e529f2e21e906c544c4702fdd24a9cc4421dd1eb786a04e6c81fbb586`），`encode --profile b8` → QNC2 `layoutflags=0x24` 第二颜色表 b=8（256 槽，总12 bit 索引）；规格 `research/qoi-next/rgba11/FORMAT.md`（sha256 `4981cce479f18652d62b0cd40a15a5e307ba78513be50c7a94afa167bfff36b8`）。
- 主 YUVA 候选：`yuva11_tool`（冻结副本 sha256 `f47b8fb8c32e0245ebaaf424802d952abef60a8613e13daa0c8579e15c28983f`），`encode --mode gap8` → QNC2 `layoutflags=0x15`（LAYOUT1|ALPHA|SYNTAX2，ROW_RUN + 四平面 gap8）；规格 `research/qoi-next/yuva11/FORMAT.md`（sha256 `0a789ba679181135983e19b06934d375b129444d921bcfebb3bd4dba916ada72`）。
- 工具副本、FORMAT/源码头 SHA 与大小见 `results/tool_freeze.json`；两实现者任务 `task-56`/`task-57` 已完成；本任务只读调用，不修改其 scope。

### 5.2 主表：四类颜色基数桶 × 最终主候选（实际完整码流）

| 颜色基数桶 | 项 | QOI RGBA32 B | RGBA11 0x24 B | ΔB（候选−上游） | 节省% | 胜/平/负 | QOY4 B | YUVA11 0x15 B | ΔB（候选−上游） | 节省% | 胜/平/负 |
|---|---:|---:|---:|---:|---:|---|---:|---:|---:|---:|---|
| `lt64` | 8 | 22,540 | 14,781 | -7759 | 34.4232 | 7/0/1 | 30,465 | 16,053 | -14412 | 47.3067 | 8/0/0 |
| `c256` | 8 | 226,991 | 157,788 | -69203 | 30.4871 | 7/0/1 | 252,436 | 212,077 | -40359 | 15.9878 | 7/0/1 |
| `thousands` | 8 | 481,370 | 271,582 | -209788 | 43.5814 | 8/0/0 | 319,954 | 170,013 | -149941 | 46.8633 | 8/0/0 |
| `continuous` | 1 | 79,221 | 56,975 | -22246 | 28.0809 | 1/0/0 | 35,466 | 29,617 | -5849 | 16.4919 | 1/0/0 |
| **合计** | 25 | 810,122 | 501,126 | -308996 | 38.1419 | 23/0/2 | 638,321 | 427,760 | -210561 | 32.9867 | 24/0/1 |

- **RGBA11 0x24 vs QOI**：总节省来自实际字节差；`thousands` 8/8 全胜，`continuous` 唯一项胜，但 `lt64` 7/8、`c256` 7/8 各有 1 项反增，不能称逐项全胜。
- **YUVA11 0x15 vs QOY4**：总节省 210,561 B；`lt64` 8/8、`thousands` 8/8、`continuous` 1/1 胜，`c256` 7/8（唯一负项 `r11a12`）。`c256` 的节省率 15.9878% 低于 `lt64`（47.31%）与 `thousands`（46.86%），与仅 1 项的 `continuous`（16.49%）接近；样本小，不做总体推断。
- **负载集中警告**：按像素加权，`c256` 占 1,762,340 / 3,189,375 = 55.26%；其中两张 c256 交通标志类大图合计 1,264,176 px，占总像素 39.64%。所以合并百分比主要被少数大图驱动，不是 25 项等权的普遍效应。

### 5.3 按来源类型合并（每种来源类型跨桶描述性汇总）

| 来源类型 | 项 | 像素 | QOI B | RGBA11 0x24 B | ΔB | 节省% | 胜/平/负 | QOY4 B | YUVA11 0x15 B | ΔB | 节省% | 胜/平/负 |
|---|---:|---:|---:|---:|---:|---:|---|---:|---:|---:|---:|---|
| `installed_runtime_sprite_atlas` | 1 | 122,880 | 105,674 | 84,261 | -21413 | 20.2633 | 1/0/0 | 142,541 | 109,564 | -32977 | 23.1351 | 1/0/0 |
| `open_source_app_graphics` | 8 | 972,381 | 348,541 | 183,434 | -165107 | 47.3709 | 7/0/1 | 230,605 | 119,632 | -110973 | 48.1225 | 7/0/1 |
| `open_source_traffic_sign_assets` | 5 | 1,289,538 | 82,444 | 48,068 | -34376 | 41.6962 | 5/0/0 | 74,961 | 69,457 | -5504 | 7.3425 | 5/0/0 |
| `software_ui_graphics` | 11 | 804,576 | 273,463 | 185,363 | -88100 | 32.2164 | 10/0/1 | 190,214 | 129,107 | -61107 | 32.1254 | 11/0/0 |

### 5.4 基数桶 × 来源类型（所有非空组合；实际字节与胜/平/负）

| 基数桶 | 来源类型 | 项 | 像素 | QOI B | RGBA11 0x24 B | ΔB | 节省% | 胜/平/负 | QOY4 B | YUVA11 0x15 B | ΔB | 节省% | 胜/平/负 |
|---|---|---:|---:|---:|---:|---:|---:|---|---:|---:|---:|---:|---|
| `lt64` | `open_source_traffic_sign_assets` | 1 | 4,698 | 312 | 186 | -126 | 40.3846 | 1/0/0 | 536 | 81 | -455 | 84.8881 | 1/0/0 |
| `lt64` | `software_ui_graphics` | 7 | 342,820 | 22,228 | 14,595 | -7633 | 34.3396 | 6/0/1 | 29,929 | 15,972 | -13957 | 46.6337 | 7/0/0 |
| `c256` | `installed_runtime_sprite_atlas` | 1 | 122,880 | 105,674 | 84,261 | -21413 | 20.2633 | 1/0/0 | 142,541 | 109,564 | -32977 | 23.1351 | 1/0/0 |
| `c256` | `open_source_app_graphics` | 3 | 56,260 | 18,625 | 16,001 | -2624 | 14.0886 | 2/0/1 | 14,368 | 14,218 | -150 | 1.0440 | 2/0/1 |
| `c256` | `open_source_traffic_sign_assets` | 2 | 1,264,176 | 62,080 | 33,645 | -28435 | 45.8038 | 2/0/0 | 59,220 | 56,780 | -2440 | 4.1202 | 2/0/0 |
| `c256` | `software_ui_graphics` | 2 | 319,024 | 40,612 | 23,881 | -16731 | 41.1972 | 2/0/0 | 36,307 | 31,515 | -4792 | 13.1986 | 2/0/0 |
| `thousands` | `open_source_app_graphics` | 4 | 869,711 | 250,695 | 110,458 | -140237 | 55.9393 | 4/0/0 | 180,771 | 75,797 | -104974 | 58.0702 | 4/0/0 |
| `thousands` | `open_source_traffic_sign_assets` | 2 | 20,664 | 20,052 | 14,237 | -5815 | 28.9996 | 2/0/0 | 15,205 | 12,596 | -2609 | 17.1588 | 2/0/0 |
| `thousands` | `software_ui_graphics` | 2 | 142,732 | 210,623 | 146,887 | -63736 | 30.2607 | 2/0/0 | 123,978 | 81,620 | -42358 | 34.1657 | 2/0/0 |
| `continuous` | `open_source_app_graphics` | 1 | 46,410 | 79,221 | 56,975 | -22246 | 28.0809 | 1/0/0 | 35,466 | 29,617 | -5849 | 16.4919 | 1/0/0 |

注：每个交叉单元样本量 1–7；`open_source_app_graphics` 的 c256 3 项为 2 胜 1 负（两种格式各自的唯一负项分别落在不同项）；`software_ui_graphics` 11 项在 YUVA 0x15 全胜，但在 RGBA 0x24 有 1 项负（`r11a23`）。交叉表只是描述，不用于挑图或外推。

### 5.5 负项明细（节省%为负=候选反增）

| 格式/主 profile | 匿名 ID | 桶 | K_RGBA | 尺寸 | 来源类型 | 上游 B | 候选 B | ΔB | 节省% |
|---|---|---|---:|---|---|---:|---:|---:|---:|
| RGBA11 0x24 | `r11a10` | `c256` | 210 | 80×80 | `open_source_app_graphics` | 1,588 | 1,672 | +84 | −5.289673 |
| RGBA11 0x24 | `r11a23` | `lt64` | 29 | 96×96 | `software_ui_graphics` | 701 | 798 | +97 | −13.837375 |
| YUVA11 0x15 | `r11a12` | `c256` | 255 | 152×180 | `open_source_app_graphics` | 11,026 | 11,496 | +470 | −4.262652 |

- `r11a10` 在 YUVA 0x15 是胜项（1,664 vs 1,958，省294 B）；`r11a23` 在 YUVA 0x15 也是胜项（1,207 vs 1,364，省157 B）；`r11a12` 在 RGBA 0x24 是胜项（12,862 vs 15,164，省2,302 B）。因此没有同一项两种格式都负。
- YUVA 0x15 最小正节省为 `r11a13`（3,653 vs 3,664，仅省11 B=0.3002%）；RGBA 0x24 最小正节省为 `r11a20`（924 vs 929，仅省5 B=0.5382%）。这些近零项也在表中，未剔除。

### 5.6 新机制实际 token/块统计（工具自报统计；非估算）

- RGBA 0x24 的 `qoi_index2` 实际共 27,687 次：`lt64` 153（7/8 项出现）、`c256` 16,159（8/8）、`thousands` 10,823（8/8）、`continuous` 552（1/1）。`qoi_ref17` 共 4,954 次。说明第二表在全部四桶实际被使用，但 `c256` 的用量最大且该桶仍有 1 项负。
- YUVA 0x15 的 `gap8_blocks` 实际共 25,885 块：`lt64` 1,752、`c256` 18,289、`thousands` 5,431、`continuous` 413；25/25 项均出现 gap8 块。`gap8_nonzero_samples` 共 89,652。说明稀疏残差在全部四桶被使用；c256 的 gap8 块数最多但该桶仍有唯一 YUVA 负项。

### 5.7 RGBA 第二表槽数诊断（同一实现工具的实际流，非主表）

| RGBA profile | flags | 用途 | 项 | 上游 QOI B | 实际候选 B | ΔB | 节省% | 胜/平/负 |
|---|---|---|---:|---:|---:|---:|---:|---|
| `b6` | `0x1C` | 诊断（非主） | 25 | 810,122 | 517,667 | -292455 | 36.1001 | 21/0/4 |
| `b8` | `0x24` | 主候选 | 25 | 810,122 | 501,126 | -308996 | 38.1419 | 23/0/2 |
| `b10` | `0x2C` | 诊断（非主） | 25 | 810,122 | 497,076 | -313046 | 38.6418 | 22/0/3 |

- 本表三行均为对同一 25 项的实际完整流；b6/b10 只是诊断，不改变最终候选 b8/0x24，也不与主表混计。b10 总字节比 b8 少 4,050 B（约为 b8 的 0.8082%），但负项 3 个多于 b8 的 2 个；b6 比 b8 多 16,541 B，负项 4 个。该小样本不能决定槽数优劣，也不据此改变 lead 暂定 profile。

## 6. 实际验证、逐字节对拍与产物

- **上游**：QOI RGBA32 25/25、QOY4 25/25、QOY4 layout 回写 25/25；50 条流 SHA 与字节大小落 `results/r11_upstream_actual.csv`。
- **候选主/诊断**：RGBA 0x1C/0x24/0x2C 各 25/25 encode→decode raw 精确，各 25/25 QNC2 CRC 通过；YUVA 0x15 25/25 encode+verify+decode 精确、25/25 `--chunk 4096` 分片 decode 精确、25/25 CRC 通过。实际流均为文件（非估算），总候选流 100 条（RGBA 3×25 + YUVA 25），加 50 条上游共 150 条实际流；若只计主候选则 50 条候选 +50 条上游。逐项 `*_roundtrip`、`*_crc_ok` 与流 SHA 在 `results/r11_candidates_actual.csv`，汇总在 `results/r11_results_summary.json` 的 `verification`。
- **容器检查**：对全部 100 条候选流独立解析 magic=`QNC2`、flags（RGBA 0x1C/0x24/0x2C，YUVA 0x15）、最短 ULEB128 宽高，并重算全流 CRC32/ISO-HDLC 与尾 4 B 小端比较，全部通过；编码器 JSON/txt 自报头长与总字节也与实际文件一致。未从零重写 payload 解码器；独立 payload 解码/负向由 verify11 负责。
- **c99ref11 快照对拍（仅编码逐字节）**：从 `build-c99ref11` 只读复制当前 `qnref` 到 ignored `bin/qnref11_snapshot`（sha256 `8cd7b8ed7b544efb5dc05c92d57f8a1912612583ce53b1d13184a94a047e5600`），对 25 项重新 encode `rgba` 与 `yuva`：RGBA 0x24 与主候选 b8 码流 **25/25 逐字节相等**；YUVA 0x15 与主候选 gap8 码流 **25/25 逐字节相等**（`results/r11_c99xref.json`，脚本 `run_c99xref.sh`）。此时 `task-60` 仍为 in_progress，故这是快照证据，不是最终 c99ref11 审核声明。
- **未做**：未声称独立于实现者的往返（本任务往返用实现者冻结工具自身，及 c99ref11 快照仅编码对拍）；未做负向/截断/CRC 损坏注入（由 verify11/实现者覆盖）；未做性能、SIMD、CUDA。

## 7. 局限与诚实边界

- **非概率样本**：25 项按颜色基数、来源类型优先级与固定字典序有目的地分层选出，不是随机抽样；不能估计总体比例、不能称新盲留出。所谓“独立”仅指相对历史/旧119的来源路径、源 SHA、父目录、来源族与解码 raw 不相交，及新集内每族 1 项；不代表统计独立随机样本。
- **来源类型偏弱/缺口**：没有任何自然透明照片、真实窗口/自然透明截图或独立角色立绘。仅有 1 张运行时 256 色图集；其余是应用 UI/图标、应用插图与交通标志图。`continuous` 只有 1 张 210×221 小图；`lt64`/`c256`/`thousands` 各 8 项。无法回答“自然透明图/独立立绘/连续真彩”上的总体行为，也不能把本报告的 38.14%/32.99% 等描述性节省外推到其它素材。
- **少数大图主导**：c256 占 55.26% 像素；两张 c256 交通标志大图占 39.64% 像素；顶部单个大图的字节权重也很大。因此合并百分比不等权、不是中位数；跨来源类型的汇总同样受像素数影响，必须和交叉表及逐项 CSV 一起读，不能当总体结论。
- **负项与近零胜**：RGBA 0x24 有 2 个负项（+84 B、+97 B），YUVA 0x15 有 1 个负项（+470 B）；另有多项仅省个位数到几字节。不能宣称“稳定逐项胜出”。
- **没有估算**：本报告不提供估算列；b6/b10 诊断与主结果均为实际文件。槽数优劣、来源偏好或总体泛化均不据这 25 项下结论；未写性能/SIMD/CUDA 结论。
- 盘点只覆盖有限本地公共软件/开源图形根；未找到不等于不存在，其他未扫描来源仍可能补充这些缺口（尤其自然透明与立绘/连续真彩）。

## 8. 产物与复现

- tracked 脚本：`inventory_assets.py`（需 ignored `inventory_specs.json`+`excluded_roots.json` 的本机根规格）、`select_items.py`、`build_newdata.py`、`run_upstream.sh`、`run_candidates.sh`、`run_c99xref.sh`、`summarize_actual.py`；过程预注册规则已并入本报告口径；过程草稿已清理。
- tracked 结果：`results/r11_items.csv`（匿名逐项元数据/raw SHA）、`r11_stats.json`（按桶/类型统计）、`r11_validation.json`、`selection_summary.json`（预冻结汇总，无路径）、`r11_upstream_actual.csv`、`r11_candidates_actual.csv`（逐项实际字节/差值/节省%/胜负/token/流 SHA）、`r11_groups.csv`（全部实际分组汇总长表）、`r11_results_summary.json`、`tool_freeze.json`、`r11_c99xref.json`、`environment.json`。
- ignored 构建（不入库）：`bin/qoi-next-research/build-round11-newdata/raw/<id>/{rgba32,i420,alpha,yuva420p}.raw`、`upstream_streams/`、`candidate/rgba11/{b8,b6,b10}/{streams,decoded,logs}/`、`candidate/yuva11/gap8/{streams,decoded,decoded_chunk,logs}/`、`c99xref/`、`bin/*_frozen`、`bin/qnref11_snapshot`、`newdata_manifest.json`（含本机源路径，仅 ignored）、`newdata_anon.tsv`、`newdata_items.tsv`、`inventory_candidates.json`、`inventory_summary.json`、`inventory_specs.json`、`excluded_roots.json`。
- 复现顺序（在仓库根）：`python research/qoi-next/round11-newdata/inventory_assets.py` → `python .../select_items.py` → `python .../build_newdata.py` → `wsl -e bash /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round11-newdata/run_upstream.sh` → `wsl -e bash .../run_candidates.sh` → `python .../summarize_actual.py` → `wsl -e bash .../run_c99xref.sh`。`run_upstream.sh`/`run_candidates.sh` 用 WSL g++/bin 工具，编译物与日志只写 ignored build-round11-newdata。
- 未 `git add/commit/stage`；本轮只写本任务两个 scope。
