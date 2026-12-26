# QOI Next 第十轮：全新透明留出泛化检验与 I420 新 14 视频复核（round10-newdata）

- 任务：共享任务 `task-55`；Timeline `tree-c5b3dc507eab6ee3`，`tasks=newdata10`。
- 工作目录：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`），分支 `feat-qoi-next`，基线 `ac9996f`。
- 写入范围：仅 `research/qoi-next/round10-newdata/` 与 ignored 的 `bin/qoi-next-research/build-round10-newdata/`；未修改其他 agent 目录、未改 `review-rate9` 或用户文档、未 `git add/commit/stage`。
- 内容：只用实际生成的完整码流与实际回环做码长/正确性报告；不做性能、SIMD、CUDA 结论；估算和实测分开（本报告除历史复核记录外全部为本轮实际数据）。路径/文件名只在 ignored 清单和日志中出现；本报告与 tracked 结果只含匿名 ID、哈希和统计。

## 摘要（先读结论）

- **没有把旧 45 项或旧素材换名当新留出**。旧 45 = alpha9 的 `round9_holdout` 27 + `legacy15` 15（8 真实 + 7 合成）+ `round8_alpha` 3（`r8win00/r8game09/r8game11`）；这 45 项全部能映射到历史 manifests/corpus 来源，本轮仅作回归参照，不进入任何新集统计。
- **冻结了两组全新留出，共 74 项，29,064,820 像素**：
  - 主组 `primary_st_default`：61 项，16,457,380 px，来自本机 **SillyTavern 仓库的软件随附默认素材**（不是自然透明照片/用户截图）：`new_char_expressions` 28（608×920 同角色表情立绘，强相关，只作相关变体）、`new_char_card` 1（400×600，alpha 仅 2 值且 99.8671% 不透明）、`new_reaction_small` 30（120×120 小表情/反应图）、`new_ui_logo` 2（330×330、160×90 透明 logo/小图）。
  - 补充组 `supplementary_sysui_fresh` / `new_sysui_fresh`：13 项，12,607,440 px，来自 **13 个历史从未采样过的 Windows SystemApps 包**的 splash/tile 透明 PNG（预注册规则见 §2；仍属系统随附稀疏 alpha 资产，不是自然图/截图）。
- **来源零重叠与 raw 校验通过**（`results/newdata_validation.json`，`passed=true`，`issues=[]`）：与历史 235 个源路径/235 个源 SHA/69 个源父目录交集均为 0；74 个源 SHA 全唯一；444 个 raw 文件（74×6 布局）大小/SHA 复核通过；跨项 raw 重复 0；与历史 raw SHA、旧 45 raw SHA 交集 0。
- **上游完整实际流**：QOI RGBA32 与 QOY4 YUVA420P 共 **148/148 条实际 encode→decode 往返通过**；QOI RGBA 合计 **10,185,453 B**，QOY4 合计 **7,829,807 B**。
- **中间对照（QNA9 v2，RGBA10/YUVA10，74×2 条实际流全部回环）**：
  - 主组 RGBA10 仅省 91,265 B（0.9425%），36 胜/25 负；其中 `new_char_expressions` 反增 **17,950 B（4 胜/24 负）**。
  - 主组 YUVA10 **反增 225,623 B（−2.9845% 节省，8 胜/53 负）**；`new_char_expressions` 0 胜/28 负；`new_reaction_small` 6 胜/24 负。
  - 补充组两项均为正（RGBA 省 288,824 B，13/0；YUVA 省 66,156 B，9/4），因此合并总数有正有负必须拆开看。
- **最终正式 C99 QNC2 实际结果（主表，见 §5）**：
  - **QNC2 RGBA17（format rgba，layoutflags 0x04）**：主组 9,590,861 B vs QOI 9,683,346 B，**仅省 92,485 B = 0.9551%，36 胜/0 平/25 负**；其中 expressions 组 **反增 17,418 B = −0.2051% 节省，4/0/24**；`new_reaction_small` 30/0 全胜（省 56,015 B，8.5853%）；补充组 13/0 全胜（省 289,071 B，57.5716%）。合并描述性总计 9,803,897 vs 10,185,453 B（省 381,556 B = 3.7461%，49/0/25）。
  - **QNC2 YUVA baseline（format yuva，layoutflags 0x05，四平面 flags7 语义）**：主组 **7,784,309 vs QOY4 7,559,906 B，反增 224,403 B = −2.9683% 节省，10 胜/0 平/51 负**；其中 expressions **0/0/28**、reaction_small **8/0/22**。合并描述性总计 7,987,807 vs 7,829,807 B（反增 158,000 B = −2.0179%，19/0/55）。
  - **QNC2 YUVA ROW_RUN（format yuvar，layoutflags 0x0D，SYNTAX=1）**：主组 **7,783,116 vs QOY4 7,559,906 B，反增 223,210 B = −2.9526%，10/0/51**；合并总计 7,984,285 vs 7,829,807 B（反增 154,478 B = −1.9729%，19/0/55）。
  - **ROW_RUN 相对同容器 baseline**：仅省 **3,522 B（0.0441%）**，70 胜/1 平/3 负；主组仅省 1,193 B（0.0153%，57/1/3），补充组省 2,329 B（1.1445%，13/0/0）。3 个负项为 `r10a33/r10a41/r10a42`（均 120×120，各 +1 B）；平项 `r10a34`；**ROW_RUN 并非逐项不劣**。
  - **正式 C99 正确性**：74 项 × 3 格式 = **222 条实际流**；每种格式 74/74 roundtrip exact，222/222 自检容器解析通过，222/222 独立 decode 输出 raw SHA 与原始 raw 相等；与 container10 `qnc2_tool` 对 yuva/yuvar 的流 **148/148 逐字节相等**；与 QNA9 v2 中间流的 payload **74/74（RGBA）与 74/74（YUVA baseline）逐字节相等**。
- **新 14 视频 I420 flags=7 复核（原记录不属 306）**：在 ignored 重建 `yuv9_tool` 与 round9-verify 独立验证器，实际重生成并解码/重编码 14 条流；**14/14 严格小于 QOY4**，合计 **18,207,831 B vs 23,635,989 B，省 5,428,158 B = 22.9656%**；与历史记录 14/14 字节/SHA 一致，raw SHA 14/14 一致。详见 §6，未计入 306，也不混入透明留出。
- **诚实概括**：这 74 项新留出上，最终正式候选 RGBA 的合并正数主要靠补充系统组；主组只有有限小幅节省，且在 28 张同角色立绘组（RGBA 4/24 负、YUVA 0/28 负）和部分小图上失败。**最终 YUVA baseline/ROW_RUN 在主组与合并总数均大于 QOY4，不能宣称泛化胜出/逐流全胜**；两组只能分开描述。新集全部是软件随附资产，仍不代表自然照片、真实桌面窗口或自然透明素材总体。

## 1. 口径、历史排除与新留出判定

- **历史来源并集**：`bin/qoi-next-research/data/round{6,7,8}/manifest.json`、`round9/alpha_manifest.json`、`round9/video_manifest.json` 的 `source`（含 source_videos）加上 `research/qoi-next/corpus/results/inventory.csv`。共得源路径 235、源 SHA-256 235、源父目录 69；历史 manifest 中 raw 布局 SHA 并集 657。
- **旧 45 映射**：`alpha9/items_alpha9.tsv` 的 set 计数严格等于 `round9_holdout:27`、`legacy15:15`、`round8_alpha:3`；legacy15 的 id 全部能在 corpus inventory 的 name 中找到（8 real system asset + 7 synthetic），round8_alpha 的 id 全部在 round8 manifest 中，round9 27 在 round9 alpha manifest 中。**旧 45 只作回归参照，不进入本轮任何新留出/候选总表**。
- **新透明 PNG 判定（预注册，盘点前写定）**：
  1. 文件确实可由 Pillow 打开为 PNG；alpha 变化：`alpha_min < 255` 且 `alpha_unique > 1`（全不透明/常数 alpha 排除）；
  2. 源路径不在历史源路径集合、源 SHA-256 不在历史源 SHA 集合、源父目录不在历史源父目录集合（目录边界=直接父目录；补充组再要求整个 SystemApps 包根历史从未采样）；
  3. 跨项源 SHA/内容不重复；不重采样、不改名复制、不把同一文件/同一系统图标重复项算独立；
  4. 不按压缩结果选图；不根据候选码长调参；对所有入选项不论输赢全部报告。
- **为什么主组是 SillyTavern 默认素材**：有限扫描本机已存在目录后，下载目录现有 35 张图片没有 alpha 变化（RGBA 项 `alpha_min=255`；一个 77 图压缩包里的图全为 RGB），Windows `SystemResources` 392 张 alpha 变化 PNG 的 12 个目录全部历史已用（未用目录=0）；`SystemApps` 有大量未用目录/包，其中 2609 张未用目录+未用 SHA 的变化图与 473 个未用目录，是可用池但属系统随附资产；其他本机应用/仓库扫描多为图标、重复 icon 家族或截图。为避免继续无界搜盘，主组预注册为 SillyTavern 默认 `content/img` 素材中满足条件的全部 61 张；补充组按固定规则从全新 SystemApps 包取 13 张。**没有把旧目录里的剩余变体、旧图、旧合成或系统图标重复当独立新来源**。
- **非目标/缺口**：没有发现新的自然透明照片、真实桌面/窗口 CUA 截图、车载/H.265 auto 片段；`round9-newdata` 的 14 个新视频帧只是旧新视频的既有素材，不是新透明图，也不能当新 alpha 留出。本报告不作自然透明分布总体推断。

### 1.1 两组严格分开（不合并宣称泛化）

| set | 组（匿名） | 项数 | 尺寸 | 像素 | 说明 |
|---|---|---:|---|---:|---|
| `primary_st_default` | `new_char_expressions` | 28 | 608×920 | 15,662,080 | 同角色 28 张表情变体，强相关；只算相关变体，不是 28 个独立分布 |
| `primary_st_default` | `new_char_card` | 1 | 400×600 | 240,000 | alpha 仅 2 值（99.8671% 全不透明）的角色卡 |
| `primary_st_default` | `new_reaction_small` | 30 | 120×120 | 432,000 | 软件随附小反应图，alpha unique 166–248 |
| `primary_st_default` | `new_ui_logo` | 2 | 330×330、160×90 | 123,300 | 透明 logo / 小透明 UI 图 |
| **主组小计** |  | **61** |  | **16,457,380** | 全部软件随附角色/UI 素材，不称自然透明分布 |
| `supplementary_sysui_fresh` | `new_sysui_fresh` | 13 | 620×300、1080×1080、1116×540、1240×600、2480×1200 | 12,607,440 | 13 个全新 SystemApps 包的 splash/tile；稀疏/binary alpha 为主，不是自然图/截图 |
| **合计** |  | **74** |  | **29,064,820** | 仅描述性合计；分别报告，不据此宣称总体泛化 |

- 主组 alpha 统计范围：expressions zero 47.047–47.0609% / partial 3.4094–4.3611% / full 48.578–49.53%；reaction_small zero 21.3125–62.9167% / partial 4.7778–10.5625%；logo zero 66.8926–80.0139%；card partial 0.1329%。补充组 zero 0–97.1411%、partial 0–7.3957%、alpha_unique 2–240。
- ID 范围：主组 `r10a00..r10a60`（`r10a00..27` expressions、`r10a28` card、`r10a29..58` reaction_small、`r10a59..60` logo）；补充 `r10u00..r10u12`。
- **预注册的补充组规则（未因结果改动）**：SystemApps 中 (a) 源父目录、源 SHA 均未在历史出现；(b) 整个包根历史从未采样（排除已用过的 CBS/Core/CoreAI 包）；(c) 排除 `Shared` 与文件名含 `contrast` 的变体；(d) 像素 ≥150,000；(e) 宽高比 ≤8（排除图标条/长条 misc_icons）；(f) 每个新包按文件字节最大取 1 张；(g) 跨包按源 SHA 去重。得到 55 个合格资产 / 19 个新包，最终冻结 13 项。

## 2. raw 布局、匿名清单与自检验证

- 每项 `bin/qoi-next-research/build-round10-newdata/raw/<id>/` 保存：`rgba32.raw`（直通 R,G,B,A，W×H×4，Pillow 解码，无 ICC/预乘/扁平化）、`rgb24.raw`（仅去 A 诊断）、`alpha.raw`（全分辨率 A）、`i420.raw`、`nv12.raw`、`yuva420p.raw`（= i420 + 全分辨率 A，Y|U|V|A 紧排）。
- I420 与 round9 数据准备公式逐字相同：`Y=((66R+129G+25B+128)>>8)+16`，`U=((-38R-74G+112B+128)>>8)+128`，`V=((112R-94G-18B+128)>>8)+128`（straight RGB），奇数边 `edge` 填充后 2×2 盒式平均；NV12 同 Y/U/V 样本；YUVA420P 为 Y|U|V|A（A 全分辨率，不参与预测）。
- **校验**（`results/newdata_validation.json`）：源 SHA 唯一 74、源 SHA 在历史集合 0、源路径在历史 0、源父目录在历史 0、所有项 alpha 变化 true、旧 45 源 SHA 出现在新集 0、旧 45 已有 raw SHA 命中 0；raw 文件数 444（74×6）全部大小/SHA 复核（`raw_bad=[]`）；跨项 raw 重复：rgba32/i420/nv12/yuva420p 均 0；`passed=true`、`issues=[]`。
- 匿名清单：`results/newdata_items.csv`（74 行，含 id/set/group/尺寸/alpha 统计/各 raw 字节与 SHA、源 SHA；**无本地路径/文件名**）；统计汇总 `results/newdata_stats.json`；盘点摘要 `results/inventory_summary.json`。
- 注意：`new_char_expressions` 28 张同角色强相关，只能作相关变体/压力子组；`new_sysui_fresh` 13 张是不同系统包的 splash/tile，仍属同一大类随附系统图形，**两组均不代表自然透明图总体**。

## 3. 上游 QOI RGBA32 / QOY4 实际完整流基线

- 复用只读 `research/qoi-next/round9-newdata/baseline_alpha.cpp`（未改其他目录），WSL g++ `-O2 -std=c++14`（qoy_ref.o 为 gcc C99）构建到 ignored `build-round10-newdata/build/alpha_baseline`；输入为本轮 `newdata_items.tsv`（相对路径 TSV，9 字段）与 raw。
- 口径：QOI RGBA32 = 仓库 `third_party/qoi.h` channels=4（经 `benchmark/qoi_ref.cpp`；完整头+尾，bpp=8×完整字节/像素）；QOY4 = `benchmark/qoy_ref.c` + `qoypp_bench::make_reference_blocks(...,true)` channels=4 YCbCr420A（完整 QOY 头尾；解码回 blocks 并 `blocks_to_layout` 回 Y/U/V/A 与 raw 逐字节比较）。
- **148/148 条流往返通过**（QOI 74/74、QOY4 74/74；QOY4 layout 回写 74/74）；所有上游流 SHA 与文件一致。流存 ignored `upstream_streams/`，逐项 `results/upstream_baseline.csv`，汇总 `results/upstream_baseline_summary.json`。

| 组 | 项 | 像素 | QOI RGBA32 字节 | QOI bpp | QOY4 YUVA 字节 | QOY bpp |
|---|---:|---:|---:|---:|---:|---:|
| `new_char_expressions` | 28 | 15,662,080 | 8,492,813 | 4.338026 | 6,962,172 | 3.556193 |
| `new_char_card` | 1 | 240,000 | 520,119 | 17.337300 | 230,532 | 7.684400 |
| `new_reaction_small` | 30 | 432,000 | 652,452 | 12.082444 | 327,757 | 6.069574 |
| `new_ui_logo` | 2 | 123,300 | 17,962 | 1.165418 | 39,445 | 2.559286 |
| **主组合计** | **61** | **16,457,380** | **9,683,346** | **4.707114** | **7,559,906** | **3.674901** |
| `new_sysui_fresh`（补充） | 13 | 12,607,440 | 502,107 | 0.318610 | 269,901 | 0.171265 |
| **合计（仅描述）** | **74** | **29,064,820** | **10,185,453** | **2.803514** | **7,829,807** | **2.155130** |

- 观察（上游事实）：`new_sysui_fresh` 的 QOI/QOY 字节都极小（大量透明/纯色行），而 `new_char_expressions` 的 QOI 字节最大（8.49 MB）；主组/补充组内容结构差异很大，合并 bpp 会被补充组稀疏大图显著拉低。

## 4. 中间对照：RGBA10 / YUVA10（QNA9 v2，实际流，全部回环）

- 使用冻结 CLI：`rgba10_tool_frozen`（sha256 `0e6f2852ac1d7fb34d693051ef2c7df92e471533640fc739a6f92bfb0bdaa5da`，52,664 B）与 `yuva10_tool_frozen`（sha256 `4a1ac18631ff9e5c908d3f75785c24257009ccf9fd3e16a17ae0aa5d49e9a168`，57,896 B），源码/FORMAT 哈希见 `results/tool_freeze.json`。实际对 74 项做 encode → verify（含 stream_match / roundtrip）→ decode `--expect raw`；RGBA10 74/74、YUVA10 74/74 roundtrip exact，全部容器字段/CRC/补零独立检查通过（`results/candidate_summary.json`、`candidate_*_actual.csv`）。
- 两格式完整流均含各自 20 B 头 + 12 B 尾（与正式 QNC2 不同，见 §5 的中间差）；下表的胜负是与上游 QOI RGBA / QOY4 直接比较。

| 组 | 项 | QOI RGBA B | RGBA10 B | ΔB（候选−上游） | 节省% | 胜/平/负 | QOY4 B | YUVA10 B | ΔB | 节省% | 胜/平/负 |
|---|---:|---:|---:|---:|---:|---|---:|---:|---:|---:|---|
| `new_char_expressions` | 28 | 8,492,813 | 8,510,763 | +17,950 | −0.211355 | 4/0/24 | 6,962,172 | 7,209,212 | +247,040 | −3.548318 | 0/0/28 |
| `new_char_card` | 1 | 520,119 | 467,157 | −52,962 | +10.182670 | 1/0/0 | 230,532 | 199,257 | −31,275 | +13.566446 | 1/0/0 |
| `new_reaction_small` | 30 | 652,452 | 597,067 | −55,385 | +8.488747 | 30/0/0 | 327,757 | 335,737 | +7,980 | −2.434731 | 6/0/24 |
| `new_ui_logo` | 2 | 17,962 | 17,094 | −868 | +4.832424 | 1/0/1 | 39,445 | 41,323 | +1,878 | −4.761060 | 1/0/1 |
| **主组小计** | **61** | **9,683,346** | **9,592,081** | **−91,265** | **+0.942494** | **36/0/25** | **7,559,906** | **7,785,529** | **+225,623** | **−2.984468** | **8/0/53** |
| `new_sysui_fresh`（补充） | 13 | 502,107 | 213,283 | −288,824 | +57.522401 | 13/0/0 | 269,901 | 203,745 | −66,156 | +24.511210 | 9/0/4 |
| **合计（仅描述）** | **74** | **10,185,453** | **9,805,364** | **−380,089** | **+3.731685** | **49/0/25** | **7,829,807** | **7,989,274** | **+159,467** | **−2.036666** | **17/0/57** |

- **RGBA10 诊断**：`qoi_ref17` 在 49 项使用、共 7,950 token；其中 `new_char_expressions` 只 5 项、85 token（其余 0），该组整体仍反增 17,950 B、24/28 负（`r10a10` 最大 +1,823 B、约 +0.62%）；`new_reaction_small` 30/30 全胜（最小 `r10a52` 省 600 B，3.78%）；`new_ui_logo` 的 `r10a60` 负 +416 B。新 17 bit 引用只在部分小图/稀疏补充组大量出现，不改变主组立绘组反增的事实。
- **YUVA10 诊断**：主组 61 项反增 225,623 B、53/61 负；expressions 0 胜/28 负、反增 247,040 B（最坏 `r10a08` +10,508 B，+4.28%）；reaction_small 6 胜/24 负、反增 7,980 B（最坏 `r10a52` +1,616 B，约 +18.7%）；logo 仅 `r10a59` 赢、`r10a60` 负 +3,000 B；card 省 31,275 B；补充组 9 胜/4 负（失败 `r10u07` +1,178 B、`r10u08`、`r10u10`、`r10u12`；最坏 `r10u07` +19.66%）。
- **小图失败（中间对照）**：YUVA10 在 30/30 的 120×120 `new_reaction_small` 中 24 负、总反增 7,980 B；RGBA10 在该 30 项全胜。不能只看合并总数或只看大图。

## 5. 最终正式 C99 QNC2 实际结果（主表）

- 正式 CLI：`bin/qoi-next-research/build-c99ref10/qnref` 的冻结副本 `build-round10-newdata/bin/qnref_frozen`（sha256 见 `results/tool_freeze.json`/ignored `formal_tools.txt`；核心 `qoi_next.h` 与 CLI `qnref.c` 的 SHA 记录在 ignored `formal_tools.txt`）；三条格式：`rgba`（QNC2 layoutflags 0x04，RGBA32/RGBA10 17-bit hint 载荷）、`yuva`（0x05，YUVA420P baseline 四平面 flags7 载荷）、`yuvar`（0x0D，YUVA420P SYNTAX=1 ROW_RUN）。
- 对全部 74 项逐项实际执行 `qnref roundtrip <fmt> <w> <h> <raw> <stream>`、独立 `qnref decode` 到 raw 并与原始 raw 做 SHA-256 比较、`qnref header`；同时用冻结 container10 `qnc2_tool`（sha256 见 ignored `qnc2_tools.txt`）对全部 74 项 `base`/`rowrun` 分别 encode → verify → decode → `--chunk 4096` 流式 decode，并逐字节比较两者码流。所有 log、stream、decoded raw 在 ignored `formal/`、`qnc2/`。
- **验证结果**：RGBA 74/74、YUVA baseline 74/74、YUVA ROWRUN 74/74 roundtrip exact；222/222 独立 decode raw SHA 与原始 raw 相等；222/222 自检 QNC2 容器（magic `QNC2`、layoutflags、最短 ULEB128 宽高、全流 CRC32/尾部）通过；与 container10 `qnc2_tool` 的 yuva/rowrun 流 **148/148 逐字节相等**；fatal=[]。逐项 `results/formal_qnc2_actual_long.csv` 与宽表 `results/formal_qnc2_comparison.csv`；汇总 `results/formal_qnc2_summary.json`。

### 5.1 正式 QNC2 RGBA17 vs QOI RGBA32（实际完整流）

| 组 | 项 | QOI RGBA B | QNC2 RGBA B | bpp（QOI→候选） | ΔB | 节省% | 胜/平/负 |
|---|---:|---:|---:|---|---:|---:|---|
| `new_char_expressions` | 28 | 8,492,813 | 8,510,231 | 4.338026→4.346923 | +17,418 | −0.205091 | 4/0/24 |
| `new_char_card` | 1 | 520,119 | 467,138 | 17.337300→15.571267 | −52,981 | +10.186323 | 1/0/0 |
| `new_reaction_small` | 30 | 652,452 | 596,437 | 12.082444→11.045130 | −56,015 | +8.585306 | 30/0/0 |
| `new_ui_logo` | 2 | 17,962 | 17,055 | 1.165418→1.106569 | −907 | +5.049549 | 1/0/1 |
| **主组小计** | **61** | **9,683,346** | **9,590,861** | **4.707114→4.662157** | **−92,485** | **+0.955093** | **36/0/25** |
| `new_sysui_fresh`（补充） | 13 | 502,107 | 213,036 | 0.318610→0.135181 | −289,071 | +57.571593 | 13/0/0 |
| **合计（仅描述）** | **74** | **10,185,453** | **9,803,897** | **2.803514→2.698492** | **−381,556** | **+3.746088** | **49/0/25** |

- 主组虽合计“省 0.9551%”，但 25 个负项中 24 个是 `new_char_expressions`（+17,418 B；最大 `r10a10` +1,804 B，+0.615%）；另一个负项是 `new_ui_logo` 的 `r10a60`（+397 B）。最小正赢在 expressions 的 `r10a01` 仅 +260 B（0.084%），补充组最小赢 `r10u12` +213 B（3.25%）。因此不能把主组描述为稳定逐流胜出。
- 中间差：QNC2 RGBA 与 RGBA10 的载荷 **74/74 逐字节相同**；QNC2 紧凑容器合计比 QNA9 v2 中间流少 **1,467 B**（每项 `28−header_bytes`，header 7–11 B）；`9,805,364 → 9,803,897`。`qoi_ref17` 使用 49 项 / 7,950 token 与 RGBA10 相同（属于载荷，不随容器变）。

### 5.2 正式 QNC2 YUVA baseline 与 YUVA ROW_RUN vs QOY4（实际完整流）

| 组 | 项 | QOY4 B | QNC2 baseline B | baseline ΔB | baseline 节省% | baseline 胜/平/负 | ROW_RUN B | ROW_RUN ΔB | ROW_RUN 节省% | ROW_RUN 胜/平/负 |
|---|---:|---:|---:|---:|---:|---|---:|---:|---:|---|
| `new_char_expressions` | 28 | 6,962,172 | 7,208,680 | +246,508 | −3.540677 | 0/0/28 | 7,208,202 | +246,030 | −3.533811 | 0/0/28 |
| `new_char_card` | 1 | 230,532 | 199,238 | −31,294 | +13.574688 | 1/0/0 | 198,789 | −31,743 | +13.769455 | 1/0/0 |
| `new_reaction_small` | 30 | 327,757 | 335,107 | +7,350 | −2.242515 | 8/0/22 | 334,900 | +7,143 | −2.179358 | 8/0/22 |
| `new_ui_logo` | 2 | 39,445 | 41,284 | +1,839 | −4.662188 | 1/0/1 | 41,225 | +1,780 | −4.512612 | 1/0/1 |
| **主组小计** | **61** | **7,559,906** | **7,784,309** | **+224,403** | **−2.968331** | **10/0/51** | **7,783,116** | **+223,210** | **−2.952550** | **10/0/51** |
| `new_sysui_fresh`（补充） | 13 | 269,901 | 203,498 | −66,403 | +24.602725 | 9/0/4 | 201,169 | −68,732 | +25.465634 | 9/0/4 |
| **合计（仅描述）** | **74** | **7,829,807** | **7,987,807** | **+158,000** | **−2.017930** | **19/0/55** | **7,984,285** | **+154,478** | **−1.972948** | **19/0/55** |

- bpp（QOY4→候选）：主组 baseline/ROW_RUN = 3.674901→3.783985 / 3.783405；合并 baseline/ROW_RUN = 2.155130→2.198619 / 2.197649。
- **小图失败**：`new_reaction_small` 30 项中 baseline 与 ROW_RUN 均为 **8 胜/0 平/22 负**，合计反增 7,350 / 7,143 B；最坏 `r10a52` 为 +1,595 / +1,587 B（约 +18.5% / +18.4%）；最小“胜”仅为 `r10a58` 的 8 / 12 B，属于容器/尾部量级。`new_ui_logo` 的 `r10a60` 为 +2,981 / +2,952 B。
- **补充组并非全胜**：YUVA baseline/ROW_RUN 在 13 项补充中均为 9 胜/0 平/4 负，负项 `r10u07`（+1,159 / +746 B）、`r10u08`（+388 / +320 B）、`r10u10`（+576 / +476 B）、`r10u12`（+747 / +698 B）。
- **YUVA 相对中间流**：baseline 的载荷 **74/74 与 YUVA10 逐字节相同**；QNC2 容器节省 **1,467 B**（`7,989,274→7,987,807`）。ROW_RUN 比 YUVA10 中间流少 **4,989 B** = 容器 1,467 B + ROW_RUN 载荷净省 3,522 B（`7,989,274→7,984,285`）。

### 5.3 ROW_RUN 相对 QNC2 baseline（同容器同载荷基线）

| 组 | 项 | baseline B | ROW_RUN B | ΔB | 节省% | 胜/平/负 |
|---|---:|---:|---:|---:|---:|---|
| `new_char_expressions` | 28 | 7,208,680 | 7,208,202 | −478 | +0.006631 | 28/0/0 |
| `new_char_card` | 1 | 199,238 | 198,789 | −449 | +0.225359 | 1/0/0 |
| `new_reaction_small` | 30 | 335,107 | 334,900 | −207 | +0.061771 | 26/1/3 |
| `new_ui_logo` | 2 | 41,284 | 41,225 | −59 | +0.142913 | 2/0/0 |
| **主组小计** | **61** | **7,784,309** | **7,783,116** | **−1,193** | **+0.015326** | **57/1/3** |
| `new_sysui_fresh`（补充） | 13 | 203,498 | 201,169 | −2,329 | +1.144483 | 13/0/0 |
| **合计（仅描述）** | **74** | **7,987,807** | **7,984,285** | **−3,522** | **+0.044092** | **70/1/3** |

- **逐项硬事实**：ROW_RUN 仍有 3 个负项：`r10a33`（9,101→9,102，+1 B）、`r10a41`（9,188→9,189，+1 B）、`r10a42`（13,848→13,849，+1 B），全部属于 `new_reaction_small`；`r10a34` 平（12,933→12,933）。不得宣称 ROW_RUN 逐项不增大。
- ROW_RUN 在补充系统组的收益来自常量/重复行大段：`new_sysui_fresh` 13 项共 const_rows 15,846、repeat_rows 3,199（coded_rows 7,055）；主组 const_rows 2,697、repeat_rows 194（coded_rows 88,249）。其中 expressions 28 项共 77,280 行中 const 1,904/repeat 6/coded 75,370，节省仅 478 B（0.0066%）；可见它对主组立绘的平滑复杂内容几乎没有帮助。
- **正式主表结论**：即使最终正式 C99 + QNC2 紧凑容器 + ROW_RUN 全开，主组相对 QOY4 仍反增 223,210 B（10/51）；合并总数也反增 154,478 B（19/55，−1.9729% 节省）。ROW_RUN 自身的 70/1/3 是相对 baseline 的小幅净省，不能改变其相对 QOY4 的失败结果。

## 6. 既有新 14 视频 I420 flags=7 实际流复核（不属于 306）

- 背景：`review-rate9` 与第九轮报告记录新 14 视频（8 新屏幕录制 842×1050 + 6 新 4K 测试 3840×2160）已实际跑 flags=7 YUV9，但原 ignored `build-yuv9` 已清理；本轮只读 `research/qoi-next/yuv9/src/yuv9_tool.cpp` 与 `research/qoi-next/round9-verify/stream_verify_yuv9_independent.cpp` 编译进 ignored `build-round10-newdata/bin/`，不修改源目录。
- 实际执行：从 `bin/qoi-next-research/data/round9/video/` 的 14 条 `_i420.raw`（SHA-256 与 round9-newdata `video_items.csv` 的 i420 SHA 14/14 一致）逐项 `yuv9_tool encode --flags 7` 生成实际流 → `yuv9_tool decode` 回 raw（SHA 与 raw 14/14 相同）→ 独立 verifier 解析/解码/重编码（`header_ok/container_ok/decode_ok/raw_equal/reencode_equal` 全部 14/14），并逐项核对历史 `yuv9/results/round9_newdata_flags7.csv` 与 `round9-verify/stream_verify_yuv9_newdata.csv` 的字节/位数/SHA（14/14 一致）。
- 队列：`regen_video14.sh` 生成 14 条实际流与 manifest；`summarize_video14.py` 输出 `results/video14_actual.csv` 与 `results/video14_actual_reconcile.json`；所有流/解码/log 在 ignored `streams/round9_newdata_flags7/`、`decoded_video14/`。

| 组 | 帧数 | 像素 | QOY4 I420 B | flags=7 实际 B | ΔB | 节省% | 严格胜/平/负 |
|---|---:|---:|---:|---:|---:|---:|---|
| `new_screen_video_frame` | 8 | 7,072,800 | 1,192,117 | 986,217 | −205,900 | 17.271795 | 8/0/0 |
| `new_4k_video_frame` | 6 | 49,766,400 | 22,443,872 | 17,221,614 | −5,222,258 | 23.268080 | 6/0/0 |
| **合计** | **14** | **56,839,200** | **23,635,989** | **18,207,831** | **−5,428,158** | **22.965648** | **14/0/0** |

- 最小相对节省 `r9v05`（屏幕录制帧）：122,051 vs 143,341 B，省 21,290 B（14.8527%）；最小绝对节省也是 `r9v05` 21,290 B。最大相对/绝对节省 `r9v08`（4K）：3,047,054 vs 4,413,897 B，省 1,366,843 B（30.9668%）。
- **对账**：`n=14`，`raw_sha_match=14`，`regenerated_streams=14`，`recorded_actual_match=14`，`recorded_verify_match=14`，`payload_bits_ok=14`，`header_ok=container_ok=decode_ok=raw_equal=reencode_equal=14`，`bad=[]`。
- **边界**：这是既有 14 条新视频帧的复核，**不是新透明留出，不是新 CUA 窗口，也不是 auto 片段**；不计入旧 306 总数，也不与本轮 74 项透明统计混合。只是实际流证明其 14/14 严格胜 QOY4。

## 7. 局限与未纳入项（诚实缺口）

1. **旧 45 只作回归**：本轮未将旧 45 纳入任何新留出统计；旧 45 是被 review9 参与设计过的集合，后续只能作回归。
2. **新集来源类型有限**：两组都是软件随附资产（主组 SillyTavern 默认角色/UI 图；补充组 Windows 新包 splash/tile），不是自然透明照片、真实桌面窗口截图或视频透明素材；不能外推到自然透明分布总体。
3. **相关性与非独立性**：28 张 608×920 同角色表情只算相关变体，不是 28 个独立分布；13 张系统 splash/tile 亦同属随附图形，且稀疏/binary alpha 较多。两组分开报告，主组权重/子组必须保留。
4. **没有新自然透明/窗口/auto 来源**：没有发现新的自然透明照片或新 CUA 窗口截图；没有新 auto 片段；`SystemResources` 未用目录为 0；下载目录现有图片无 alpha 变化；未把旧目录剩余变体/旧图标重复算独立。
5. **不调参/不挑图**：预注册规则一次性取全部合格 61 项和 13 项，不按压缩结果删图或调参；报告包含所有负项/平项和小图失败。
6. **码长/正确性 only**：不做性能/SIMD/CUDA 结论；所有候选对比均为本轮实际完整流，不使用估算外推；上游/候选/中间/正式结果均可追溯至文件与日志。
7. **负结果明确**：主组 RGBA QNC2 仅省 0.9551%（36/25）、expressions 组反增 0.2051%（4/24）；YUVA baseline/ROW_RUN 主组反增 2.9683%/2.9526%（10/51）；合并 YUVA 也反增约 2.0%；ROW_RUN 相对 baseline 只有 0.0441% 净省且 3 项 +1 B 负、1 项平。**不得据此宣称泛化全胜。**

## 8. 产物与复跑

### 8.1 tracked 源码/报告（`research/qoi-next/round10-newdata/`）

- `REPORT.md`（本文件）与结果CSV/JSON；过程草稿已清理。
- `build_newdata.py`：Python 3 + Pillow 11.0.0 + numpy 1.26.3，按 `--st-root <本机 SillyTavern 仓库根>` 做历史排除、选 61+13、生成 raw 与匿名 CSV/JSON/校验；不把源路径写入 tracked 输出。
- `build_upstream.sh`：WSL（GCC 16.2.1）编译并运行只读 round9 `baseline_alpha.cpp` 生成 QOI RGBA/QOY4 实际流。
- `run_candidates.sh`：WSL 复制冻结 rgba10/yuva10 CLI 并对 74 项实际 encode/verify/decode。
- `run_qnc2.sh`：WSL 复制冻结 container10 `qnc2_tool` 对 74 项 base/rowrun 实际 encode/verify/decode/分块 decode。
- `run_formal_c99.sh`：WSL 复制冻结 c99ref10 `qnref` 对 74×3 格式实际 roundtrip/decode/header。
- `summarize_upstream.py`、`summarize_candidates.py`、`summarize_qnc2.py`、`summarize_video14.py`；`regen_video14.sh` 重生成并独立验证新 14 flags7 流。
- 复跑示例（在 worktree 根目录）：
  ```powershell
  py -3 research/qoi-next/round10-newdata/build_newdata.py --st-root <local-SillyTavern-checkout>
  py -3 research/qoi-next/round10-newdata/summarize_upstream.py
  py -3 research/qoi-next/round10-newdata/summarize_candidates.py
  py -3 research/qoi-next/round10-newdata/summarize_qnc2.py
  py -3 research/qoi-next/round10-newdata/summarize_video14.py
  ```
  ```bash
  wsl -e bash research/qoi-next/round10-newdata/build_upstream.sh
  wsl -e bash research/qoi-next/round10-newdata/run_candidates.sh
  wsl -e bash research/qoi-next/round10-newdata/run_qnc2.sh
  wsl -e bash research/qoi-next/round10-newdata/run_formal_c99.sh
  wsl -e bash research/qoi-next/round10-newdata/regen_video14.sh
  ```
  （后四个 run 脚本分别只读复制冻结的本机 CLI；所需 build-rgba10/build-yuva10/build-container10/build-c99ref10 工具由对应并行 agent 提供。`build_newdata.py` 的本地源根参数仅运行时传入，不进报告。）

### 8.2 tracked 结果（`research/qoi-next/round10-newdata/results/`）

- `newdata_items.csv`：74 项匿名清单（ID/set/group/尺寸/alpha/raw 字节与 SHA/源 SHA，无路径/文件名）。
- `newdata_stats.json`、`newdata_validation.json`、`inventory_summary.json`、`tool_freeze.json`、`ENV.txt`。
- `upstream_baseline.csv`、`upstream_baseline_summary.json`：148 条上游实际完整流。
- `candidate_rgba10_actual.csv`、`candidate_yuva10_actual.csv`、`candidate_comparison.csv`、`candidate_summary.json`：QNA9 v2 中间对照（实际流）。
- `formal_qnc2_actual_long.csv`（222 行=74×3）、`formal_qnc2_comparison.csv`（每项宽表）、`formal_qnc2_summary.json`（正式主表；含全部 set/group 的胜平负、失败 ID、中间差、校验）。
- `video14_actual.csv`、`video14_actual_reconcile.json`：既有新 14 I420 flags7 复核。

### 8.3 ignored 数据（`bin/qoi-next-research/build-round10-newdata/`）

> **收尾清理说明**：以下为生成/验证期间的 ignored 布局。第十轮收尾已按项目惯例清理该临时构建目录（含 raw、实际流与编译物）；tracked 目录保留匿名清单、SHA/字节结果、源码和复跑脚本，可用 §8.1 的 `build_newdata.py --st-root <本机源根>`、`build_upstream.sh`、`run_candidates.sh`、`run_qnc2.sh`、正式 C99/QNC2流程重建。重建需原始软件素材与相应工具，报告中数字不依赖这些临时文件存在。

- `raw/<id>/{rgba32,rgb24,i420,nv12,yuva420p,alpha}.raw`（74 项，约 190 MB 量级）；`newdata_manifest.json`（本地路径清单，仅 ignored）、`newdata_items.tsv`、`newdata_anon.tsv`、`newdata_wsl.tsv`。
- `upstream_streams/<id>_{rgba32.qoi,yuva420p.qoy}`（148 条实际流）；`upstream_raw.csv`、`upstream_baseline.log`、`build/alpha_baseline`。
- `candidate_streams/{rgba10,yuva10}/<id>.qna9v2`、`candidate_decoded/`、`candidate_logs/`、`candidate_status.tsv`。
- `qnc2/streams/{base,rowrun}/<id>.qnc2`、`qnc2/decoded/`、`qnc2/logs/`、`qnc2_status_{base,rowrun}.tsv`；`bin/qnc2_tool_frozen`、`qnc2_tools.txt`。
- `formal/streams/{rgba,yuva,yuvar}/<id>.qnc2`（222 条）、`formal/decoded/`、`formal/logs/`、`formal_status.tsv`；`bin/qnref_frozen`、`formal_tools.txt`。
- `streams/round9_newdata_flags7/<id>.yuv9`、`decoded_video14/`、`video14_*`、`bin/yuv9_tool`、`bin/stream_verify_yuv9_independent`；以及盘点/探测/校验日志。

### 8.4 环境/工具快照

- Windows Python 3.10.11，Pillow 11.0.0，numpy 1.26.3；WSL Linux 6.18.58.1-microsoft-standard-WSL2 x86_64，GCC/G++ 16.2.1。
- 冻结候选工具 SHA-256：RGBA10 CLI `0e6f2852ac1d7fb34d693051ef2c7df92e471533640fc739a6f92bfb0bdaa5da`；YUVA10 CLI `4a1ac18631ff9e5c908d3f75785c24257009ccf9fd3e16a17ae0aa5d49e9a168`；RGBA/YUVA 正式 qnref 与 container10 qnc2 的哈希见 `tool_freeze.json` 与 ignored `formal_tools.txt`/`qnc2_tools.txt`。

## 9. 最终判断与交接

- **已交付**：74 项新留出的匿名清单、raw 生成与校验脚本、上游 148 条实际流、RGBA10/YUVA10 中间 148 条实际流、正式 QNC2 222 条实际流（含 ROW_RUN）的逐项 CSV/汇总与SHA、既有新 14 I420 flags7 实际复核、所有脚本和报告。临时 ignored raw/streams/编译物已在收尾清理，可按§8.1重建；本报告与tracked结果不依赖其留存。
- **主表以正式 C99 QNC2 为准**（§5）；RGBA10/YUVA10（§4）保留作中间对照；旧45仅回归；视频14单列不计 306。
- **诚实结论**：新留出不支持“候选普遍优于上游”的泛化结论；RGBA 正式候选主组仅 +0.9551%（36/25）且同角色立绘组 −0.2051%（4/24）；YUVA baseline/ROW_RUN 主组与合并均显著反增（主组 −2.9683%/−2.9526%，10/51），仅补充稀疏系统组显著受益。ROW_RUN 对 baseline 净省仅 0.0441% 且 3 负 1 平。所有结论按两组分开，不能以补充组掩盖主组失败。
