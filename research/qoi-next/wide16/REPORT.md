# wide16 REPORT：第16轮宽数据集（bin/data）验收准备与原型抽检

- 工作树：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`），分支 `feat-qoi-next`。
- 任务板：`task-94`（tree `tree-40048afbfdf1b8f5`，tasks `gate16-pre`）。
- 写入范围：仅 `research/qoi-next/wide16/` 与 ignored `bin/qoi-next-research/build-wide16/`。`bin/data`、`perf14`、`third_party`、`exp16_yuv`/`exp16_rgb` 未修改；未执行 git add/commit/stage。
- 环境：WSL x86-64 little-endian，GCC 16.2.1，WSL Python 3.14.10；清单 SHA 校验在 Windows Python 3.10.11 原生 NTFS 上执行（同一标准库脚本，WSL 也可运行，仅 /mnt/e 读取较慢）。16 vCPU、15 GiB RAM；计时使用 CPU5（短筛选，非最终）。
- 性质：**verification（正确性/流字节）**，不是正式计时验收；NV12/NV12A 为转换后语义口径（见 §4）。

## 0 结论摘要

1. **清单与数据校验全部通过**：6 个布局共 **1,139 raw / 6,972,106,253 B**（`alpha` 65 个不在本次布局范围），文件存在、大小、SHA-256、布局字节公式、路径规则、item 元数据一致性、重复 `(item,layout)` 冲突均为 **0 错误**；7 对重复内容（`r9a13`–`r9a19` 的 i420/nv12 同为常量色度）为数据集已记录去重组，不是 item 冲突。
2. **全量回环 0 失败**：6 个布局全部 1,139 个 item，EX16（YUV=`ex16`，RGB=`ex16rgb_final`）与上游（`qoi_c`/`qoy_e2e`）逐项 encode→decode 逐字节回环，**2,278 次 codec 回环 0 失败**；118 NV12 + 15 NV12A 的布局转换（NV12↔I420、NV12A↔YUVA420P）输入可逆性与解码后回转比对全部通过。
3. **字节胜负（EX16 vs 上游，全量）**：合计 **1,913,291,374 B vs 2,350,355,613 B（−437,064,239 B，−18.596%）**；**1,121 胜 / 0 平 / 18 负**（1,139 项）。逐布局：
   - i420：396/400 胜（−14.423%）；rgb24：289/292 胜（−21.684%）；rgba32：**157/157 胜**（−21.539%）；
   - yuva420p：149/157 胜（−14.439%）；nv12（转换语义）：116/118 胜（−16.820%）；nv12a（转换语义）：14/15 胜（−37.732%）。
   - 18 个字节负项全部列出（§3.2）； correctness 失败项为 **0**。
4. **独立重算全部吻合**：用 wide 全量新跑结果按 perf14 固定集 id 过滤，14 个固定集（含 `i420_full320` 320/320 = 668,814,077 vs 782,840,259；`rgba_full148` 148/148 = 41,635,965 vs 54,569,269；`rgb_full59` 59/59 = 347,514,651 vs 445,288,855；`yuva_full119` 111/119 = 22,226,143 vs 27,562,904）的 EX16/上游总量、胜平负数、`sha256_of_sizes` 与 exp16 原型报告/结果 JSON **全部一致**（`results/recompute_exp16.json` 中 `all_match=true`）；固定集输入 raw SHA 与 bin/data 清单全部一致。
5. **宽数据集泛化**：相对 perf14 固定集并集的新增项，i420 75 项中 71 胜（4 负有：r14n07/syn_icon_antialiased/r11a02/real_icon_family）、rgb24 233 项中 230 胜（3 负均为 real_icon_*）、rgba32 8 项全胜、yuva420p 33 项全胜；`yuva_full119` 原有 8 个负项未收敛（仍为那 8 项）。NV12/NV12A 在 perf14 无固定集，全为新覆盖。
6. **非最终短筛选**（CPU5，public API，3 轮 × 50 ms，min/max-per-provenance 样本）：指令数/周期数模式与原型报告一致（i420 编/解 23.80/10.25 instr/B；yuva 8.48/3.90；rgb 59.39/19.39；rgba 20.37/9.25），吞吐波动大，**不可作为验收性能结论**。

## 1 清单与 bin/data 校验（`manifests/`、`results/manifest_summary.json`）

清单生成脚本：`make_manifests.py`（只读 `bin/data/manifest.csv` + 原始文件）。TSV 列：

`id, layout, stratum, category, width, height, raw_path, raw_bytes, raw_sha256, group, provenance`

- `stratum = prov/<provenance>`；`raw_path` 为相对工作树根的 `bin/data/raw/<item_id>/<layout>.raw`。
- 前 9 列与 perf14 `perf_driver` / `real_check` 兼容（id/layout/stratum/category/width/height/raw_path/raw_bytes/raw_sha256）；`group/provenance` 追加在后。

| 布局 | items | raw bytes | 来源（provenance） |
|---|---:|---:|---|
| i420 | 400 | 2,197,916,237 | round6 118、round7 57、round8 59、round8-ui-control 72、round9-alpha 27、round9-video 14、alpha9-round3 15、round11 25、round12 4、round13 1、round14 8 |
| rgb24 | 292 | 3,313,719,636 | round6 48、round7 57、round8 59、round8-ui-control 72、round9-alpha 27、round9-video 14、alpha9-round3 15 |
| rgba32 | 157 | 489,964,980 | round9-alpha 27、alpha9-round3 15、alpha9-round8 3、round10 74、round11 25、round12 4、round13 1、round14 8 |
| yuva420p | 157 | 306,238,072 | 同 rgba32 |
| nv12 | 118 | 647,168,588 | round6 30、round7 16、round8 16、round9-alpha 27、round9-video 14、alpha9-round3 15 |
| nv12a | 15 | 17,098,740 | alpha9-round3 15 |
| **合计** | **1,139** | **6,972,106,253** | 另有 `alpha` 65 raw / 72,645,829 B 不在本次范围（数据集总计 474 items / 1,204 raw / 7,044,752,082 B） |

校验结果（`results/manifest_summary.json`，逐行证据 `results/manifest_audit.csv` 1,139 行）：

- 布局计数：i420 400、rgb24 292、rgba32 157、yuva420p 157、nv12 118、nv12a 15，全部匹配期望；raw 行总计 1,204 / 474 items（含 alpha）匹配 README。
- 文件检查：missing 0、not_regular 0、symlink 0、size_mismatch 0、formula_mismatch 0、sha_mismatch 0、path_rule 0。
- `pixels=W*H` 与各布局字节公式一致：rgb24=3WH；rgba32=4WH；i420/nv12=WH+2·cw·ch；yuva420p/nv12a=2WH+2·cw·ch（cw=ceil(W/2), ch=ceil(H/2)）。
- 重复 `(item,layout)` 冲突 0；同 item 跨布局 width/height/category/group 元数据不一致 0。
- 重复内容组 7 对（dataset README §7 已记录）：`r9a13`–`r9a19` 各自 i420.raw 与 nv12.raw SHA 相同（色度常量），非 item/layout 冲突，保留两个独立清单。

## 2 与 perf14 固定集的交集/差集（`results/perf14_overlap.json`）

perf14 `manifests/` 共 15 个清单，按 id 全部为 wide 清单子集（fixed-only=0）；所有交集项的 raw_bytes 与 raw_sha256 与 bin/data 完全一致（0 mismatch）。

| 布局 | wide | 主全集 | 交集 | 差集(wide-only vs 主全集) | 全部固定集并集 | wide-only vs 并集 | 并集新增项来源（era） |
|---|---:|---:|---:|---:|---:|---:|---|
| i420 | 400 | i420_full320 320 | 320 | 80 | 325（full320+bear_i420+new4_i420） | 75 | round9 27、alpha9 15、round11 25、round14 8 |
| rgb24 | 292 | rgb_full59 59 | 59 | 233 | 59 | 233 | round6 48、round7 57、round8 72、round9 41、alpha9 15 |
| rgba32 | 157 | rgba_full148 148 | 148 | 9 | 149（full148+bear_rgba） | 8 | round14 8（主全集差集另有 round13 r13n00 1） |
| yuva420p | 157 | yuva_full119 119 | 119 | 38 | 124（full119+bear_yuva+new4_yuva） | 33 | round11 25、round14 8（主全集差集另有 round12 4、round13 1） |

- i420 主全集 wide-only 80 = round9-alpha 27、alpha9-round3 15、round11 25、round12 4、round13 1、round14 8；并集剔除已纳入固定集的 round12/round13 各 4/1 项后为 75。
- rgb24 主全集 wide-only 233 = round6 48、round7 57、round8 59、round8-ui-control 72、round9-alpha 27、round9-video 14、alpha9-round3 15。
- rgba32 主全集 wide-only 9 = round13-newdata 1（r13n00，在 bear_rgba 中）+ round14-newdata 8。
- yuva420p 主全集 wide-only 38 = round11 25、round12 4、round13 1、round14 8。
- 注意 rgb24 的 provenance 语义差异（bin/data README §5）：round6/7/8/alpha9-round3 为合成到 RGB(32,36,43) 的诊断图，round9-alpha 为丢弃 alpha，round9-video 为视频帧，round8-ui-control 为不透明 UI；本次逐字节回环验证不声明 alpha 保真。
- NV12/NV12A 在 perf14 无固定集，全部 118/15 项属新增覆盖。

## 3 全量抽检结果（`results/wide_summary.json` + `results/wide_<layout>.{json,csv}` + `results/raw/verify_<layout>.tsv`）

执行命令：`bash research/qoi-next/wide16/run_all.sh`（WSL；runner=`bin/qoi-next-research/build-wide16/wide_runner`，插件见 `build_wide16.sh`）。每个 item 每个 codec 独立 encode→decode，对比输入逐字节；NV12/NV12A 先把 raw 无损转 I420/YUVA420P 再编码，解码后再转回 NV12/NV12A 与原 raw 对比（§4）。

### 3.1 逐布局字节比较与正确性

| 布局 | items | raw bytes | EX16 标签 | EX16 总流字节 | 上游标签 | 上游总流字节 | Δ | % | 胜/平/负 | 回环失败 |
|---|---:|---:|---|---:|---|---:|---:|---:|---|---:|
| i420 | 400 | 2,197,916,237 | ex16 | 691,785,591 | qoy_e2e | 808,374,815 | −116,589,224 | −14.423% | 396/0/4 | 0 |
| rgb24 | 292 | 3,313,719,636 | ex16rgb_final | 928,527,488 | qoi_c | 1,185,624,122 | −257,096,634 | −21.684% | 289/0/3 | 0 |
| rgba32 | 157 | 489,964,980 | ex16rgb_final | 70,221,808 | qoi_c | 89,498,784 | −19,276,976 | −21.539% | 157/0/0 | 0 |
| yuva420p | 157 | 306,238,072 | ex16 | 37,858,588 | qoy_e2e | 44,247,267 | −6,388,679 | −14.439% | 149/0/8 | 0 |
| nv12* | 118 | 647,168,588 | ex16 | 184,093,901 | qoy_e2e | 221,319,434 | −37,225,533 | −16.820% | 116/0/2 | 0 |
| nv12a* | 15 | 17,098,740 | ex16 | 803,998 | qoy_e2e | 1,291,191 | −487,193 | −37.732% | 14/0/1 | 0 |
| **合计** | **1,139** | **6,972,106,253** | — | **1,913,291,374** | — | **2,350,355,613** | **−437,064,239** | **−18.596%** | **1,121/0/18** | **0** |

* nv12/nv12a 为转换到 I420/YUVA420P 后的语义口径（§4），其余四个布局为原生布局。

- 正确性：所有 1,139 items × 2 codecs = **2,278 codec 回环全部 `roundtrip_ok=1`、`encode_rc=0`、`decode_rc=0`、`conversion_ok=1`**；raw 侧 upstream QOI/QOY 回环同样全部通过。分析脚本 `analyze.py` 输出 `ALL_OK`，`failures=[]`。
- 启动耗时（WSL，仅作运行记录）：rgb24 117 s、rgba32 13 s、i420 71 s、yuva420p 7 s、nv12 21 s、nv12a <1 s；全量约 4 分钟。

### 3.2 字节负项（EX16 流字节 > 上游；不是正确性失败）

- **rgb24（3 项，均为 alpha9-round3 新增项）**：`real_icon_answer` 1,769 vs 1,746（+23）；`real_icon_family` 7,499 vs 7,488（+11）；`real_icon_ignore` 1,509 vs 1,508（+1）。
- **rgba32**：无（157/157 胜）。
- **i420（4 项，均为 perf14 固定集并集之外的新增项）**：`r14n07` 2,514,644 vs 2,509,819（+4,825）；`syn_icon_antialiased` 24,602 vs 21,269（+3,333）；`r11a02` 12,466 vs 12,092（+374）；`real_icon_family` 10,428 vs 10,182（+246）。
- **yuva420p（8 项，全部为 yuva_full119 中已报告的未收敛项）**：`r10a52` 9,266 vs 8,629（+637）；`r10a44` 12,583 vs 12,196（+387）；`r10a37` 11,175 vs 10,876（+299）；`r10a41` 8,443 vs 8,264（+179）；`r10a42` 13,370 vs 13,244（+126）；`real_icon_family` 16,031 vs 15,913（+118）；`r10a33` 8,450 vs 8,392（+58）；`r10a31` 12,084 vs 12,083（+1）。
- **nv12*（2 项）**：`syn_icon_antialiased` 24,602 vs 21,269（+3,333）；`real_icon_family` 10,428 vs 10,182（+246）。（与 i420 对应项同输入、同转换口径）
- **nv12a*（1 项）**：`real_icon_family` 16,031 vs 15,913（+118）。（与 yuva420p 对应项同输入）
- 新覆盖小结：相对 perf14 固定集并集的 wide-only 项中，i420 71/75 胜、rgb24 230/233 胜、rgba32 8/8 胜、yuva420p 33/33 胜；yuva 的 8 个负项全部是原有 full119 项，新增 33 项全胜。NV12/NV12A 无固定集基线，分别 116/118、14/15 胜。
- 注：`r14n07` 在 exp16_yuv 报告固定集外；`real_icon_family` 同时是 rgb24/yuva 等布局的边界负项。`rgba_full148` 上 148/148 全胜，但宽集新增的 8 个 round14 rgba/yuva 项中 rgba 全胜、yuva 也全胜（yuva 新项 33/33 胜）。

## 4 NV12 / NV12A 布局口径与语义回环

`bin/data` 定义（README §5）：`i420 = Y∥U∥V`；`nv12 = Y∥UV`（UV 交替）；`yuva420p = Y∥U∥V∥A`；`nv12a = nv12∥A`。NV12/NV12A 与 I420/YUVA420P **字节布局不同**，不作直接字节比较。

- 清单独立：`manifests/nv12.tsv`（118 项）、`manifests/nv12a.tsv`（15 项），raw 原样指向 bin/data 的 `nv12.raw`/`nv12a.raw`。
- runner 转换（encode 前，双方 codec 共用同一转换输入）：
  - NV12→I420：复制 Y（W·H），色度 `U[i]=UV[2i]`、`V[i]=UV[2i+1]`，i=0..cw·ch−1；I420→NV12 逆变换用于解码后回转。
  - NV12A→YUVA420P：前段同 NV12→I420，再把位于 offset `W·H+2·cw·ch` 的 alpha 平面原样复制；YUVA420P→NV12A 逆变换用于解码后回转。
- 每项先自检 raw→conv→raw 逐字节一致（`conversion_ok=1`，133/133 项），再分别对 EX16/QOY 做 encode→decode；解码输出先校验与 conv 逐字节一致，再回转成 NV12/NV12A 与原始 raw 逐字节一致。
- 因此 §3 的 NV12/NV12A 流字节是 **转换后 I420/YUVA420P 码流** 的字节数，EX16 与 QOY 看到相同转换输入；EX16 YUV 原型不支持原生 NV12/NV12A 解码（`ex16_yuv` 仅 I420/YUVA420P），本报告不声明原生 NV12/NV12A 流格式支持。该口径与“同一逻辑样本、显式转换后比较”一致。
- 结果：NV12 118/118 转换可逆且回环通过，116 胜 2 负；NV12A 15/15 转换可逆且回环通过，14 胜 1 负；失败 0。另注意 7 对 `r9a13`–`r9a19` 的 i420/nv12 raw 字节相同（色度常量，数据集去重项），转换同样可逆。

## 5 独立重算 exp16 原型报告关键数字（`results/recompute_exp16.json`）

方法：固定集清单来自 `research/qoi-next/perf14/manifests/<set>.tsv`；输入 raw 身份用 `raw_sha256` 与 bin/data wide 清单核对（全部一致）；用本次 wide 全量新跑结果按固定集 id 过滤，重算 EX16/上游总量、胜平负数与 `sha256_of_sizes`（定义：`sha256(",".join(f"{id}:{size}" for id in sorted(ids)))`），与 exp16 原型 results JSON 对比。YUV 另从记录的 `per_item` 独立求和再与记录的 labels/comparisons 对比。

| 固定集 | items | 新跑 EX16 | 新跑 上游 | 新跑 胜/平/负 | 与记录一致 |
|---|---:|---:|---:|---|---|
| i420_full320 | 320 | 668,814,077 | 782,840,259 | 320/0/0 | 是（total/wins/ties/sha×2） |
| i420_strat | 25 | 29,234,170 | 33,749,197 | 25/0/0 | 是 |
| bear_i420 | 1 | 169,201 | 170,480 | 1/0/0 | 是 |
| new4_i420 | 4 | 545,502 | 644,203 | 4/0/0 | 是 |
| yuva_full119 | 119 | 22,226,143 | 27,562,904 | 111/0/8 | 是 |
| yuva_strat | 32 | 3,853,634 | 5,573,189 | 30/0/2 | 是 |
| bear_yuva | 1 | 221,549 | 228,958 | 1/0/0 | 是 |
| new4_yuva | 4 | 735,236 | 887,706 | 4/0/0 | 是 |
| rgb_full59 | 59 | 347,514,651 | 445,288,855 | 59/0/0 | 是 |
| rgb_strat | 12 | 52,871,010 | 67,372,146 | 12/0/0 | 是 |
| rgba_full148 | 148 | 41,635,965 | 54,569,269 | 148/0/0 | 是 |
| rgba_strat | 32 | 3,598,127 | 5,891,328 | 32/0/0 | 是 |
| bear_rgba | 1 | 264,801 | 287,187 | 1/0/0 | 是 |
| new4_rgba | 4 | 1,416,604 | 2,343,840 | 4/0/0 | 是 |

- `i420_full320`：新跑复现报告 **320/320**、668,814,077 vs 782,840,259；ex16/qoy `sha256_of_sizes` 分别为 `774d46f8…`/`6cf57459…`（与记录一致）。
- `rgba_full148`：新跑复现报告 **148/148**、41,635,965 vs 54,569,269；`rgb_full59` 复现 **59/59**、347,514,651 vs 445,288,855；`yuva_full119` 复现 **111/119**、22,226,143 vs 27,562,904。YUV 记录的 per_item → labels 重算与 fresh→recorded 对比全部 True；RGB 记录的 results JSON 仅含汇总（无 per_item），由本次新跑提供逐项并核对 total/wins/ties/`sha256_sizes` 全部一致。
- `results/recompute_exp16.json`：`all_match=true`（14/14 固定集全部字段吻合）。
- 说明：`rgba_full144.tsv` 是 `rgba_full148` 的子集，未重复重算；其原始清单已包含在 overlap 检查中（15 个清单全部通过）。

## 6 短筛选性能（**非最终、非验收**；`results/timing_screen_wide16.json`）

- 工具：perf14 `perf_driver.cpp`（编译到 ignored `build-wide16/perf_driver`），CPU5 绑定，`--modes public --ops encode,decode --hw-counters --samples 3 --target-ms 50 --warmup-ms 10 --seed 1607`，单线程；硬件计数器可用（`hw_ok=1`）。
- 样本规则（先声明，非验收集）：对每个布局的每个 provenance 取 raw_bytes 最小 + 最大各 1 项（并列按 id）；样本清单 `manifests/samples/*_strat.tsv`：i420 21 项/117,144,161 B；rgb24 14 项/178,606,881 B；rgba32 15 项/141,762,336 B；yuva420p 15 项/88,602,768 B。
- 运行前后 loadavg：1.38/1.41；无其他 perf_driver；非静默窗口。两次重复运行吞吐比值有明显波动（如 i420 编码相对 QOY 0.941→1.035），**MB/s 不作结论**；下表为第二次运行中位数，仅作筛选参考：

| 布局 | 标签 | 操作 | MB/s（中位） | instr/B（中位） | cyc/B（中位） | 相对上游吞吐 |
|---|---|---|---:|---:|---:|---:|
| i420 | ex16 | encode | 311.54 | 23.80 | 12.48 | 1.035× |
| i420 | ex16 | decode | 601.78 | 10.25 | 6.41 | 1.781× |
| i420 | qoy_e2e | encode | 302.96 | 19.26 | 12.12 | — |
| i420 | qoy_e2e | decode | 363.95 | 16.83 | 10.08 | — |
| yuva420p | ex16 | encode | 768.99 | 8.48 | 5.05 | 1.177× |
| yuva420p | ex16 | decode | 1200.42 | 3.90 | 2.94 | 2.258× |
| yuva420p | qoy_e2e | encode | 580.30 | 12.22 | 6.66 | — |
| yuva420p | qoy_e2e | decode | 562.56 | 9.33 | 6.54 | — |
| rgb24 | ex16rgb_final | encode | 124.69 | 59.39 | 30.65 | 0.402× |
| rgb24 | ex16rgb_final | decode | 439.74 | 19.39 | 8.67 | 1.327× |
| rgb24 | qoi_c | encode | 310.31 | 20.45 | 12.05 | — |
| rgb24 | qoi_c | decode | 331.33 | 15.48 | 10.00 | — |
| rgba32 | ex16rgb_final | encode | 355.57 | 20.37 | 11.13 | 0.532× |
| rgba32 | ex16rgb_final | decode | 802.33 | 9.25 | 4.42 | 0.870× |
| rgba32 | qoi_c | encode | 668.71 | 10.72 | 5.80 | — |
| rgba32 | qoi_c | decode | 958.85 | 6.40 | 3.79 | — |

- 与 exp16 报告的短筛选对照（非最终）：i420 编 23.80 instr/B（报告 24.11）、解 10.25（10.74）；yuva 编 8.48（9.42）、解 3.90（4.54）；rgb 编 59.39（50.10）、解 19.39（18.51）；rgba 编 20.37（17.01）、解 9.25（9.12）。差异来自样本集不同（wide 样本含 min/max 极端项及新增项）与短筛选噪声，均为非最终。
- 原始样本：`bin/qoi-next-research/build-wide16/timing/run_<layout>/{raw_samples.csv,verify.csv,meta.tsv,driver.log}`；状态 `timing/status.txt`。

## 7 如何运行 / 复用到 c99ref16

从工作树根（WSL）执行：

```bash
# 1) 清单生成 + 全量 raw 存在性/大小/SHA/字节公式/重复校验（写 manifests/ 与 results/manifest_*）
python3 -B research/qoi-next/wide16/make_manifests.py

# 2) 构建 runner + 上游 qoi_c/qoy_e2e + EX16 插件 + 可选 perf_driver
bash research/qoi-next/wide16/build_wide16.sh

# 3) 六布局全量 verification（约 4 分钟）+ analyze + recompute
bash research/qoi-next/wide16/run_all.sh

# 4) 可选非最终短筛选（CPU5；若另有 perf_driver 或 bench.lock 被占用会跳过）
bash research/qoi-next/wide16/run_timing_screen.sh

# 单独重跑分析
python3 -B research/qoi-next/wide16/analyze.py
python3 -B research/qoi-next/wide16/recompute_exp16.py
```

`make_manifests.py` 在本次用 Windows Python 执行（`python -B research/qoi-next/wide16/make_manifests.py`，约 63 s；WSL 读取 /mnt/e 较慢，等价）；`run_all.sh` 在 WSL 执行。

### 后续 c99ref16 复用 runner

`wide_runner` 只依赖 perf14 `p14_*` 插件 ABI（`p14_mask/p14_name/p14_info/p14_encode/p14_decode/p14_free`；本 runner 不要求 prealloc 符号）。c99ref16 只要把参考实现按 `research/qoi-next/perf14/plugins/perf_plugin.h` 封装成 `.so`（mask 支持对应 fmt），即可直接复用清单与 runner，无需修改 wide16 脚本：

```bash
B=bin/qoi-next-research/build-wide16
W=research/qoi-next/wide16
# 示例：i420（上游用 qoy_e2e；RGB/RGBA 上游用 qoi_c.so:qoi_c）
$B/wide_runner --manifest $W/manifests/i420.tsv \
  --plugin bin/qoi-next-research/build-c99ref16/plugins/ref16.so:ref16 \
  --plugin $B/plugins/qoy_e2e.so:qoy_e2e \
  --out $W/results/raw/verify_c99ref16_i420.tsv
# 其余布局同法，把输出命名为 verify_c99ref16_<layout>.tsv
python3 -B $W/analyze.py --raw-prefix verify_c99ref16_ --ex16-label ref16 --tag c99ref16
```

- `analyze.py` 默认按布局映射 EX16/上游标签（rgb24/rgba32: `ex16rgb_final`/`qoi_c`；i420/yuva420p/nv12/nv12a: `ex16`/`qoy_e2e`）；`--ex16-label ref16` 对全部布局覆盖 EX16 标签，`--tag c99ref16` 会把汇总写到 `results/c99ref16_*.{json,csv}`，不覆盖本次 wide 结果；上游标签若需改可用 `--upstream-label`。
- NV12/NV12A 的转换由 `wide_runner` 在调用插件前完成，所以对任何插件都按同一 I420/YUVA420P 语义口径测试；若 c99ref16 原生支持 NV12/NV12A 流，需要扩展 runner 的原生分支（本次不涉及）。
- 复核固定集：`recompute_exp16.py` 只认本次 wide 文件；c99ref16 可直接比较其 `--tag` 结果与 exp16 记录，或按其自身报告另写重算（本脚本可作模板）。

## 8 证据与限制

证据（相对工作树根）：

- 清单：`research/qoi-next/wide16/manifests/{i420,rgb24,rgba32,yuva420p,nv12,nv12a}.tsv`；短筛选样本 `manifests/samples/*_strat.tsv` + `summary.json`。
- 校验：`results/manifest_summary.json`、`results/manifest_audit.csv`（1,139 行逐文件）、`results/perf14_overlap.json`。
- 抽检：`results/wide_summary.json`；逐布局 `results/wide_<layout>.json`（含 per_item、by_category、by_provenance、loss_items、failures）、`results/wide_<layout>.csv`；runner 原始逐项行 `results/raw/verify_<layout>.tsv`（6 个，每个 2×items 行）。
- 独立重算：`results/recompute_exp16.json`（14 个固定集，`all_match=true`）。
- 非最终计时：`results/timing_screen_wide16.json`；ignored `bin/qoi-next-research/build-wide16/timing/run_<layout>/`。
- 构建与日志：ignored `bin/qoi-next-research/build-wide16/{wide_runner,perf_driver,build_sha256.txt,plugins/*.so,logs/build.log,logs/run_<layout>.log,logs/analyze.log,logs/recompute_exp16.log}`。
- 源码/脚本：`wide_runner.c`、`build_wide16.sh`、`run_all.sh`、`analyze.py`、`recompute_exp16.py`、`make_manifests.py`、`make_samples.py`、`analyze_timing.py`、`run_timing_screen.sh`、`results_breakdown.py`、`PLAN.md`、`progress.md`。

限制：

1. 本报告是 verification（正确性/字节），不是正式性能验收；§6 的计时仅为 CPU5 非最终短筛选，不能用于 gate16 性能结论。
2. EX16 原型（`ex16_yuv`）无原生 NV12/NV12A 码流；NV12/NV12A 仅按 §4 的显式转换语义口径比较，流字节是 I420/YUVA420P 码流字节。NV12/NV12A 结果不能被解释为原生 NV12 压缩率。
3. `bin/data` 的 rgb24 透明语义按 provenance 不同（见 §2 注）；验证只保证逐字节无损回环，不对 alpha 保真或 rgb24 预处理口径作声明。
4. 未修改任何只读目录/源码；未 git add/commit/stage；未做长期静默计时或 ARM/QEMU（不在本任务范围）。
5. 字节负项共 18 条（`yuva420p` 8 条为原 `yuva_full119` 已知未收敛，i420 4 条为宽集新增/边界项，rgb24 3 条新增 real_icon_*，NV12/NV12A 对应语义项）；正确性失败为 0。

**状态：清单 + 六布局全量 verification + 独立重算 + 非最终短筛选完成；`task-94` 完成。**
