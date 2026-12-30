# wide22 REPORT：第22轮 wide16 1,139 + 派生 4:2:2 898 + 444 单调全量验证

- 工作树：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`，分支 `feat-qoi-next`）。
- 任务：共享任务板 **task-118**；Timeline **tree-f98d717a2e44818d**；agent **wide22**。
- 写入范围：仅 `research/qoi-next/wide22/` 与 ignored `bin/qoi-next-research/build-wide22/`。未修改 `c99ref21_core/`、`c99ref21_yuv/`、`wide16/`、`perf14/`、`third_party/`、`bin/data/`；未执行 git add/commit/stage；未启动正式静默窗口或性能验收。
- 环境：WSL2 Linux 6.18.58.1 x86-64 little-endian，GCC 16.2.1，Python 3.14.10，可选 `aarch64-linux-gnu-gcc` 16.2.0（仅严格编译对象）；16 vCPU。
- 性质：**verification-only（正确性 / 流字节）**。所有数字不含计时、不含 95% CI，不属于 `gate22` 性能验收。
- 冻结版本（build 前 SHA-256 校验通过，`results/sha256_inputs.txt`）：
  - `c99ref21_core/qoi_unified.h` = `b4933bdc24a73e71baed0b68a8f722fe75281a287ea9e5399c4c5b74844bcd3f`
  - `c99ref21_core/qoi_unified_core.h` = `a46cbe006f32d72173c02282c1fa67a15aef0ee64c5eaa4a3d73a0eb385d231c`
  - `c99ref21_yuv/qoi_yuv.h` = `553f4bb6d868e0b4013e16e4effb256e24ff257289cf1784df06066c5cf250b3`（QNC4）
  - 只读复用 `wide16/wide_runner.c` = `2625b8001fcd1dec853f4a73513a147f740585729b438422e2a3043691ebe089`。

## 0 结论摘要

1. **构建与冻结校验通过**：严格 C99 x86-64（`-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror`）构建 `qpu21.so`（c99ref21_core/qpu_plugin.c）、`ref21yuv.so`（c99ref21_yuv/c99ref21_plugin.c）、`qoi_c.so`、`qoy_e2e.so`、`wide_runner`、`derived_runner`、`monotonic444_ref21`，严格编译 transcript 全部 **0 字节**；aarch64 可选严格编译对象通过（本轮未在 aarch64 上运行，冻结头运行证据见 round21）。
2. **wide16 全量 1,139 项回环 0 失败**：6 布局 × 2 codec = **2,278 次 codec 回环**（编码→解码逐字节）全部 `roundtrip_ok=1 / encode_rc=0 / decode_rc=0`；另有 133 项 NV12/NV12A 布局转换可逆（`conversion_ok=1`）且解码回转与原 raw 逐字节一致。**失败项列表为空**。其中原生 **1,006 项 = QP 449 + QNC4 557**，转换语义 133 项。
3. **字节胜负（wide22 冻结实现 vs 上游）**：全 1,139 项候选合计 **2,016,990,320 B vs 2,350,355,613 B（−333,365,293 B，−14.184%）**，**1,111 胜 / 0 平 / 28 负**。
   - QP 原生 449（rgb24+rgba32）：1,119,965,967 vs 1,275,122,906（−12.168%），447 胜 / 2 负；
   - QNC4 原生 557（i420+yuva420p）：717,159,017 vs 852,622,082（−15.888%），541 胜 / 16 负；
   - 原生 1,006 项合计：1,837,124,984 vs 2,127,744,988（−13.659%），988 胜 / 18 负；
   - NV12/NV12A 转换语义 133 项：179,865,336 vs 222,610,625（−19.202%），123 胜 / 10 负。
   - 逐布局：rgb24 291/292 胜（−11.635%）、rgba32 156/157（−19.230%）、i420 392/400（−15.888%）、yuva420p 149/157（−15.893%）、nv12 111/118（−19.072%）、nv12a 12/15（−41.458%）。
4. **派生 4:2:2 898 项回环 0 失败**：i422 449 项 627,084,216 B（**4.0884 bpp**）、yuva422p 449 项 631,860,561 B（**4.1195 bpp**），合计 1,258,944,777 B（4.1039 bpp）；QNC4 魔数/flags 逐项校验 898/898；与 round21 的 `bytes_422.json` 总量与 `real_o2_422.txt` **逐项 898/898 字节一致**。数据为 RGB 确定性派生、**非原生 4:2:2**；**无 QOY 4:2:2 基线**。
5. **444 单调性（改用冻结 c99ref21_core）**：449 项同源任务 `bad=0`；聚合严格 **I420 522,141,951 < I422 627,084,216 < I444 958,362,300**，**YUVA420P 526,627,097 < YUVA422P 631,860,561 < YUVA444P 965,086,381**；逐项单调计数与 round21 完全一致（436 / 333 / 442 / 326，联合 323 / 321）。I444 = **958,362,300 B** 与 round21 相同，且六字段逐项 diffs 均为 0：冻结 c99ref21_core 的 `qpu_encode_planar444` 在该 449 项派生集上与 round21 的 `exp20_unified` 输出**逐项字节一致**（仅更换了核心来源，未改派生输入/公式）。
6. **固定集交叉核对 14/14 全部吻合**：RGB/RGBA 6 个 perf14 集与 round21 `c99ref21_core/results/bytes_summary.json` 的总量、`sha256_of_sizes`、对 QOI 胜负一致（合计 256 项 = 504,117,674 B）；YUV 8 个集与 `c99ref21_yuv/results/verify_420.json` 的总量、QOY 基线、I420 对 QOY3 胜负一致；wide16 历史各布局的上游总量逐项相等。
7. **28 个字节负项均为压缩率负项，不是正确性失败**（全部为小图标/微小 raw 项，见 §3.2）。相对 wide16 EX16 原型，QNC4 的 4 个 YUV 布局字节均下降；QP 的 RGB/RGBA 字节高于 `ex16rgb_final`（该原型为第16轮压缩优先 RGB 原型，冻结 QP 为 exp19/21 速度优先 trait 核），但 QP 仍对 QOI 取得 447/449 胜。与 wide16 相比新增/消解负项见 §3.3。

## 1 验证映射与方法

| 段 | 布局 | 项数 | 候选（冻结） | 上游基线 | 性质 |
|---|---|---:|---|---|---|
| QP 原生 | rgb24 292 + rgba32 157 | 449 | `qpu21` = c99ref21_core `qpu_encode/qpu_decode`（紧排 RGB/RGBA） | `qoi_c` = third_party/qoi.h | 原生 |
| QNC4 原生 | i420 400 + yuva420p 157 | 557 | `ref21yuv` = c99ref21_yuv `qoi_next_encode/decode`（QNC4） | `qoy_e2e`（QOY3/QOY4 e2e） | 原生 |
| NV12/NV12A | nv12 118 + nv12a 15 | 133 | `ref21yuv`（先转 I420/YUVA420P） | `qoy_e2e`（同一转换输入） | **转换语义，非原生码流** |
| **宽16 合计** | 6 布局 | **1,139** | — | — | 1,006 原生 + 133 转换 |
| 派生 4:2:2 | i422 449 + yuva422p 449 | 898 | `ref21yuv`（QNC4） | 无（QOY 无 4:2:2） | RGB 派生，非原生 |
| 444 单调 | 同源 449 | 449 | I420/I422/I444 + YUVA 各三档 | 同源聚合 | I444/YUVA444P 用冻结 c99ref21_core |

方法要点：

- `build_wide22.sh` 仅编译冻结源/包装/runner 到 ignored `build-wide22/`，并在编译前 `sha256sum -c` 校验 5 个冻结文件；不拷贝或改写冻结实现。
- `wide_runner`（wide16 源码只读复用）对每个 item 分别对候选与上游执行 encode→decode 并逐字节比较；NV12/NV12A 在 encode 前无损转 I420/YUVA420P，解码后回转 NV12/NV12A 与原 raw 比较，并先自检 raw→conv→raw 可逆（`conversion_ok`）。
- `derived_runner.c`（wide22 新增）直接调用冻结 `qoi_next_encode/decode`，逐项校验 raw 尺寸、QNC4 魔数/字符 flags 字节/W/H、解码后尺寸/格式与逐字节一致。
- `monotonic444_ref21.c` 是 `c99ref21_yuv/monotonic444.c` 的副本，仅把构建 include 路径由 `exp20_unified` 改为冻结 `c99ref21_core`（文件头注释同步）；其余逻辑未改。449 项同源任务由 `make_tasks.py` 从 `bin/data/manifest.csv` 生成，与 round21 `build-c99ref21-yuv/derive_tasks.tsv` **cmp 完全一致**（449 行）。
- `analyze.py` 读取 raw TSV 汇总；`validate_outputs.py` 从 raw TSV 独立复算总量/胜负/行数并与 `wide_summary.json` 比对。

## 2 构建与严格编译证据

| 项 | 结果 | 证据 |
|---|---|---|
| 冻结头 SHA-256 校验（5 文件） | 全部 OK | `bin/qoi-next-research/build-wide22/logs/build.log` |
| 严格 C99 x86-64 编译（3 个新 TU + 2 插件） | 0 告警（transcript 0 字节） | `results/logs/strict_x86_{derived_runner,monotonic444,wide_runner}.txt` |
| 严格 C99 aarch64 交叉编译（对象） | 通过（4 个对象，transcript 0 字节） | `results/logs/strict_aarch64_*.txt` |
| 上游 `qoi_c`/`qoy_e2e` 插件 | 构建成功（`third_party/qoy.h` 既有告警，非本轮源码） | `build.log` |
| 冒烟 | rgb24/i420/nv12a 各 2 项、派生 i422 1 项回环通过；派生 stream 与 round21 逐字节一致 | `bin/qoi-next-research/build-wide22/logs/smoke_*` |

输入与脚本 SHA 见 `results/sha256_inputs.txt`；交付与证据 SHA 见 `results/sha256_deliverables.txt`。

## 3 wide16 全量结果（1,139 项）

### 3.1 逐布局字节与正确性

| 布局 | 项数 | raw bytes | 候选 | 候选流字节 | 上游 | 上游流字节 | Δ | % | 胜/平/负 | 候选 bpp | 回环失败 |
|---|---:|---:|---|---:|---|---:|---:|---:|---|---:|---:|
| rgb24 | 292 | 3,313,719,636 | qpu21 | 1,047,677,910 | qoi_c | 1,185,624,122 | −137,946,212 | −11.635% | 291/0/1 | 7.5879 | 0 |
| rgba32 | 157 | 489,964,980 | qpu21 | 72,288,057 | qoi_c | 89,498,784 | −17,210,727 | −19.230% | 156/0/1 | 4.7212 | 0 |
| i420 | 400 | 2,197,916,237 | ref21yuv | 679,943,810 | qoy_e2e | 808,374,815 | −128,431,005 | −15.888% | 392/0/8 | 3.7124 | 0 |
| yuva420p | 157 | 306,238,072 | ref21yuv | 37,215,207 | qoy_e2e | 44,247,267 | −7,032,060 | −15.893% | 149/0/8 | 2.4306 | 0 |
| nv12* | 118 | 647,168,588 | ref21yuv | 179,109,452 | qoy_e2e | 221,319,434 | −42,209,982 | −19.072% | 111/0/7 | 3.3211 | 0 |
| nv12a* | 15 | 17,098,740 | ref21yuv | 755,884 | qoy_e2e | 1,291,191 | −535,307 | −41.458% | 12/0/3 | 0.8841 | 0 |

\* nv12/nv12a 为转换到 I420/YUVA420P 后的语义口径（§4）。

分组汇总：

| 分组 | 项数 | raw bytes | 候选流字节 | 上游流字节 | Δ | % | 胜/平/负 | 失败 |
|---|---:|---:|---:|---:|---:|---:|---|---:|
| 原生 QP（rgb24+rgba32） | 449 | 3,803,684,616 | 1,119,965,967 | 1,275,122,906 | −155,156,939 | −12.168% | 447/0/2 | 0 |
| 原生 QNC4（i420+yuva420p） | 557 | 2,504,154,309 | 717,159,017 | 852,622,082 | −135,463,065 | −15.888% | 541/0/16 | 0 |
| **原生合计** | **1,006** | 6,307,838,925 | 1,837,124,984 | 2,127,744,988 | −290,620,004 | −13.659% | 988/0/18 | 0 |
| 转换 NV12/NV12A | 133 | 664,267,328 | 179,865,336 | 222,610,625 | −42,745,289 | −19.202% | 123/0/10 | 0 |
| **wide16 合计** | **1,139** | 6,972,106,253 | 2,016,990,320 | 2,350,355,613 | −333,365,293 | −14.184% | **1,111/0/28** | **0** |

- 正确性：1,139 项 × 2 codec = **2,278 次 codec 回环**全部通过；133 项 NV12/NV12A 转换全部 `conversion_ok=1` 且解码回转与原 raw 逐字节一致。`wide_summary.json.failures=[]`、`checks.all_ok=true`。
- 范围外：`alpha` 65 项非图像布局按原 wide16 口径不在本次范围。

### 3.2 字节负项（28 项；不是正确性失败）

分类列：`fixed` = 属于该布局 perf14 固定集并集（与 round21 可比）；`wide-only` = 固定集并集之外的新覆盖项；`new vs w16` = wide16 EX16 原型未出现的负项；`same as w16` = wide16 原型同为负项。nv12/nv12a 无 perf14 固定集，全部按转换后对应 i420/yuva 的输入分类。

| # | 布局 | id | provenance | 候选 B | 上游 B | Δ | 分类 | 对比 wide16 |
|---:|---|---|---|---:|---:|---:|---|---|
| 1 | rgb24 | real_icon_ignore | alpha9-round3 | 1,522 | 1,508 | +14 | wide-only | same as w16 |
| 2 | rgba32 | r10a50 | round10-newdata | 21,740 | 21,668 | +72 | fixed | **new vs w16**（c99ref21_core 已知 185 项 RGBA 唯一负项） |
| 3 | i420 | syn_icon_antialiased | alpha9-round3 | 24,562 | 21,269 | +3,293 | wide-only | same as w16 |
| 4 | i420 | r11a02 | round11-newdata | 12,310 | 12,092 | +218 | wide-only | same as w16 |
| 5 | i420 | real_icon_family | alpha9-round3 | 10,391 | 10,182 | +209 | wide-only | same as w16 |
| 6 | i420 | r9a05 | round9-alpha | 331 | 306 | +25 | wide-only | **new vs w16** |
| 7 | i420 | syn_flat_semitransparent | alpha9-round3 | 39 | 32 | +7 | wide-only | **new vs w16** |
| 8 | i420 | syn_flat_transparent | alpha9-round3 | 39 | 32 | +7 | wide-only | **new vs w16** |
| 9 | i420 | r9a09 | round9-alpha | 408 | 405 | +3 | wide-only | **new vs w16** |
| 10 | i420 | r9a18 | round9-alpha | 35 | 32 | +3 | wide-only | **new vs w16** |
| 11 | yuva420p | r10a52 | round10-newdata | 9,104 | 8,629 | +475 | fixed | same as w16 |
| 12 | yuva420p | r10a37 | round10-newdata | 11,180 | 10,876 | +304 | fixed | same as w16 |
| 13 | yuva420p | r10a44 | round10-newdata | 12,450 | 12,196 | +254 | fixed | same as w16 |
| 14 | yuva420p | r10a42 | round10-newdata | 13,454 | 13,244 | +210 | fixed | same as w16 |
| 15 | yuva420p | r10a41 | round10-newdata | 8,467 | 8,264 | +203 | fixed | same as w16 |
| 16 | yuva420p | real_icon_family | alpha9-round3 | 16,029 | 15,913 | +116 | fixed | same as w16 |
| 17 | yuva420p | syn_flat_semitransparent | alpha9-round3 | 41 | 34 | +7 | fixed | **new vs w16** |
| 18 | yuva420p | syn_flat_transparent | alpha9-round3 | 39 | 34 | +5 | fixed | **new vs w16** |
| 19 | nv12* | syn_icon_antialiased | alpha9-round3 | 24,562 | 21,269 | +3,293 | wide-only | same as w16 |
| 20 | nv12* | real_icon_family | alpha9-round3 | 10,391 | 10,182 | +209 | wide-only | same as w16 |
| 21 | nv12* | r9a05 | round9-alpha | 331 | 306 | +25 | wide-only | **new vs w16** |
| 22 | nv12* | syn_flat_semitransparent | alpha9-round3 | 39 | 32 | +7 | wide-only | **new vs w16** |
| 23 | nv12* | syn_flat_transparent | alpha9-round3 | 39 | 32 | +7 | wide-only | **new vs w16** |
| 24 | nv12* | r9a09 | round9-alpha | 408 | 405 | +3 | wide-only | **new vs w16** |
| 25 | nv12* | r9a18 | round9-alpha | 35 | 32 | +3 | wide-only | **new vs w16** |
| 26 | nv12a* | real_icon_family | alpha9-round3 | 16,029 | 15,913 | +116 | wide-only | same as w16 |
| 27 | nv12a* | syn_flat_semitransparent | alpha9-round3 | 41 | 34 | +7 | wide-only | **new vs w16** |
| 28 | nv12a* | syn_flat_transparent | alpha9-round3 | 39 | 34 | +5 | wide-only | **new vs w16** |

### 3.3 宽集新增负项与消解（相对 perf14 固定集 / wide16）

- **相对 perf14 固定集并集的负项**：
  - QP：rgba32 `r10a50` +72 B（fixed；`c99ref21_core` 的 185 项 RGBA 中唯一负项，与 exp19 相同）；rgb24 固定集项 0 负。
  - QNC4 I420：固定集并集（350 项）**0 负**，保持 round21 `I420 350/350 胜 QOY3`；i420 的 8 个负项全部是 wide-only。
  - QNC4 YUVA：fixed 8 负 = 原 `yuva_full119` 的 6 项（r10a52/r10a37/r10a44/r10a42/r10a41/real_icon_family）+ 新增 2 项 `syn_flat_semitransparent`、`syn_flat_transparent`；round21 的 `r10a31`、`r10a33` 负项已转为胜。
- **wide-only 新增负项（相对固定集并集）**：i420 全部 8 项（syn_icon_antialiased、r11a02、real_icon_family、r9a05、r9a09、r9a18、syn_flat_semitransparent、syn_flat_transparent）；nv12 7 项（同源 7 项）；rgb24 1 项（real_icon_ignore，wide16 已存在）；nv12a 3 项（real_icon_family、syn_flat_semitransparent、syn_flat_transparent）。**没有正确性失败项**。
- **相对 wide16 EX16 原型新出现的负项**：i420 5 项（r9a05、r9a09、r9a18、syn_flat_semitransparent、syn_flat_transparent）；yuva420p 2 项（syn_flat_semitransparent、syn_flat_transparent）；rgba32 1 项（r10a50）；nv12 5 项（对应 i420 的 5 项）；nv12a 2 项（syn_flat_semitransparent、syn_flat_transparent）。
- **相对 wide16 EX16 已消解的负项**：rgb24 `real_icon_answer`、`real_icon_family`；i420 `r14n07`；yuva420p `r10a31`、`r10a33`。
- 以上均为小图标 / 极小 raw 的 1–3293 B 级差异，聚合总量仍大幅优于 QOI/QOY；按 round22 止损要求**不为这些负项做过拟合调参**。

## 4 NV12 / NV12A 转换语义（133 项）

- `bin/data` 定义：`nv12 = Y∥UV`（UV 交错）、`nv12a = nv12∥A`；`i420 = Y∥U∥V`、`yuva420p = Y∥U∥V∥A`。二者不是可直接比较的字节布局。
- runner 在 encode 前：NV12→I420 复制 Y（W·H），色度 `U[i]=UV[2i]`、`V[i]=UV[2i+1]`；NV12A→YUVA420P 再原样复制 alpha 平面。解码后执行逆变换（I420→NV12、YUVA420P→NV12A），与原 raw 逐字节比较。候选与 QOY 看到**同一转换输入**。
- 结果：nv12 118/118、nv12a 15/15 `conversion_ok=1`；解码回转 133/133 逐字节一致；回环失败 0。
- 字节：nv12 179,109,452 vs 221,319,434（−19.072%，111/0/7）；nv12a 755,884 vs 1,291,191（−41.458%，12/0/3）；合计 179,865,336 vs 222,610,625（−19.202%，123/0/10）。
- **明示**：上表流字节是**转换后 I420/YUVA420P 的 QNC4 码流**，不是原生 NV12/NV12A 码流；冻结 QNC4 公共 API 只接受 `QOI_NEXT_I420/YUVA420P/I422/YUVA422P`，本报告不声明原生 NV12/NV12A 流格式支持。

## 5 派生 4:2:2（898 项，非原生）

- 数据复用 ignored `bin/qoi-next-research/build-c99ref21-yuv/derived/`（round21 已派生）：
  - 来源：`bin/data/manifest.csv` 的 292 rgb24 + 157 rgba32 raw 行 = 449 项（45 个 id 同时两种源，派生 id = `<item>__<layout>`）；
  - 公式：BT.601 limited-range 整数式；4:2:0 色度 2×2 盒平均；**4:2:2 色度水平 2×1 盒平均**（奇宽复制末列）；rgb24 alpha=255；
  - 文件/清单检查：i422、yuva422p 清单各 449 行；raw 文件存在且大小与清单一致 449/449；清单 `raw_sha256` 与 round21 `results/derived_422_sha256.txt` 一致 449/449；未重新运行 11 GB 派生（现有数据完整）。
- 回环（`derived_runner`，冻结 QNC4 API）：898 项 **0 失败**；magic `QNC4` 898/898，flags `0x41`（i422）/ `0x55`（yuva422p）898/898；header W/H 与解码尺寸/格式逐项一致。
- 字节/bpp：

| 布局 | 项数 | raw bytes | 像素 | QNC4 流字节 | bpp | raw bpp | 回环失败 | round21 对照 |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| i422 | 449 | 2,454,160,053 | 1,227,064,457 | 627,084,216 | 4.0884 | 16.0002 | 0 | 总量 + 449/449 逐项一致 |
| yuva422p | 449 | 3,681,224,510 | 1,227,064,457 | 631,860,561 | 4.1195 | 24.0002 | 0 | 总量 + 449/449 逐项一致 |
| **合计** | **898** | 6,135,384,563 | 2,454,128,914 | **1,258,944,777** | **4.1039** | — | **0** | 898/898 |

- **标注**：这是从 RGB/RGBA 确定性派生的 4:2:2 数据，**不是原生 4:2:2 采集流**；上游 QOY 没有 4:2:2 模式，**不存在 QOY422 基线**，本报告不给出对 QOY 的 422 胜率，也不跨采样错比。该 898 项只用于 QNC4 4:2:2 正确性与字节规模记录。

## 6 444 同源单调性（冻结 c99ref21_core）

- 入口：`bin/qoi-next-research/build-wide22/monotonic444_ref21`，源码 `monotonic444_ref21.c`（仅替换核心 include 路径 + 注释）；449 项同源任务由 `make_tasks.py` 生成（与 round21 `derive_tasks.tsv` 逐字节一致）。
- 编码：I420/YUVA420P/I422/YUVA422P 用冻结 c99ref21_yuv QNC4；**I444/YUVA444P 用冻结 c99ref21_core 的 `qpu_encode_planar444`**（round21 使用 `exp20_unified`）。采集派生像素、BT.601 转换与标签公式与 round21 相同。
- 输出：`results/monotonic444.csv`（449 行）、`results/monotonic444_stdout.txt`：`MONO items=449 bad=0`。

| 格式 | 聚合流字节 | bpp | 相对相邻档增加 |
|---|---:|---:|---:|
| I420 | 522,141,951 | 3.4042 | — |
| I422 | 627,084,216 | 4.0884 | +20.10% vs I420 |
| I444 | **958,362,300** | 6.2482 | +52.83% vs I422 |
| YUVA420P | 526,627,097 | 3.4334 | — |
| YUVA422P | 631,860,561 | 4.1195 | +19.98% vs YUVA420P |
| YUVA444P | 965,086,381 | 6.2920 | +52.74% vs YUVA422P |

- **聚合严格单调成立**：I420 < I422 < I444（522,141,951 < 627,084,216 < 958,362,300）；YUVA420P < YUVA422P < YUVA444P（526,627,097 < 631,860,561 < 965,086,381）。
- **逐项分数（如实）**：i420<i422 **436/449**、i422<i444 **333/449**、联合 **323/449**；yuva420p<yuva422p **442/449**、yuva422p<yuva444p **326/449**、联合 **321/449**。熵编码字节数不随采样数逐项单调；验收口径为同源聚合严格单调。
- **与 round21 的 958,362,300 B 对照**：本轮 I444 聚合仍为 **958,362,300 B**，YUVA444P 仍为 **965,086,381 B**；六个字段（i420/i422/i444/yuva420p/yuva422p/yuva444p）与 round21 `results/monotonic.csv` **逐项 diffs 均为 0**，计数也一致（436/333/442/326/323/321）。即：以冻结 c99ref21_core 的 `qpu_encode_planar444` 替换 round21 的 `exp20_unified` 后，在该 449 项派生集上输出字节完全相同（核心来源不同、派生输入和公式相同、结果不变）；若存在差异，唯一口径变量应是 444 核心/容器实现，而本轮实测该变量为 0 差异。I420/I422/YUVA420P/YUVA422P 也分别与 round21 及本轮派生 422 结果一致（522,141,951 / 627,084,216 / 526,627,097 / 631,860,561）。

## 7 固定集交叉核对与历史对比

### 7.1 perf14 固定集（14 个）全部吻合

| 固定集 | 布局 | 项数 | wide22 候选 B | wide22 上游 B | 候选对上游胜 | round21 对照 |
|---|---|---:|---:|---:|---:|---|
| rgb_full59 | rgb24 | 59 | 399,878,127 | 445,288,855 | 59 | c99ref21_core qpu21 总量/SHA/胜 一致 |
| rgb_strat | rgb24 | 12 | 57,400,706 | 67,372,146 | 12 | 一致 |
| rgba_full148 | rgba32 | 148 | 41,389,261 | 54,569,269 | 147 | 一致（r10a50 唯一负项） |
| rgba_strat | rgba32 | 32 | 3,593,152 | 5,891,328 | 32 | 一致 |
| bear_rgba | rgba32 | 1 | 245,956 | 287,187 | 1 | 一致 |
| new4_rgba | rgba32 | 4 | 1,610,472 | 2,343,840 | 4 | 一致 |
| i420_full320 | i420 | 320 | 657,297,114 | 782,840,259 | 320 | verify_420 一致 |
| i420_strat | i420 | 25 | 28,747,082 | 33,749,197 | 25 | 一致 |
| bear_i420 | i420 | 1 | 169,002 | 170,480 | 1 | 一致 |
| new4_i420 | i420 | 4 | 536,744 | 644,203 | 4 | 一致 |
| yuva_full119 | yuva420p | 119 | 21,705,875 | 27,562,904 | 111 | verify_420 一致 |
| yuva_strat | yuva420p | 32 | 3,697,133 | 5,573,189 | 28 | 一致 |
| bear_yuva | yuva420p | 1 | 221,310 | 228,958 | 1 | 一致 |
| new4_yuva | yuva420p | 4 | 722,601 | 887,706 | 4 | 一致 |

- RGB/RGBA 6 集合计 256 项 = **504,117,674 B**，与 `c99ref21_core/results/bytes_summary.json` 的 qpu21 总量、`sha256_of_sizes`、对 QOI 胜负全部一致；与 exp19 字节等价沿用 round21 结论。
- YUV 8 集合计 506 项 = **713,096,861 B**，与 `c99ref21_yuv/results/verify_420.json` 的 ref21yuv 总量、qoy_e2e 总量、I420 350/350 胜 QOY3 一致；payload `stream[4:]` 与 exp19 的逐字节等价为 round21/round22 已验证结论（wide22 未改 QNC4 头）。
- raw 身份：所有固定集 id 均在 wide 结果中，raw_bytes 与 perf14 清单一致；raw_sha256 与 wide16 清单一致（0 例外）。
- `results/wide_summary.json.fixed_set_crosscheck.all_match=true`（14/14）。

### 7.2 与 wide16 EX16 原型历史对比（同一 1,139 清单与同一上游）

| 布局 | wide16 EX16 流字节 | wide22 候选流字节 | Δ wide22 vs wide16 | % | wide16 上游 | wide22 上游相等 |
|---|---:|---:|---:|---:|---:|---|
| rgb24 | 928,527,488 | 1,047,677,910 | +119,150,422 | +12.832% | 1,185,624,122 | 是 |
| rgba32 | 70,221,808 | 72,288,057 | +2,066,249 | +2.942% | 89,498,784 | 是 |
| i420 | 691,785,591 | 679,943,810 | −11,841,781 | −1.712% | 808,374,815 | 是 |
| yuva420p | 37,858,588 | 37,215,207 | −643,381 | −1.699% | 44,247,267 | 是 |
| nv12 | 184,093,901 | 179,109,452 | −4,984,449 | −2.708% | 221,319,434 | 是 |
| nv12a | 803,998 | 755,884 | −48,114 | −5.984% | 1,291,191 | 是 |
| **合计** | **1,913,291,374** | **2,016,990,320** | **+103,698,946** | **+5.420%** | 2,350,355,613 | 是 |

- 差异解释：wide16 的 RGB/RGBA 使用第16轮压缩优先原型 `ex16rgb_final`；wide22 使用第21轮冻结主核 QP（exp19 血统的速度优先 trait 核），因此 RGB 流字节上升，但仍对 QOI 保持 **−11.635% / −19.230%** 与 **291/292、156/157** 胜；**这是不同代际原型的预期差异，不是回退缺陷**，并且固定集 256 项与 round21 `qpu21` 逐项字节/汇总一致。
- QNC4 四个 YUV 布局相对 EX16 均下降（i420 −1.712%、yuva420p −1.699%、nv12 −2.708%、nv12a −5.984%）：YUV 四布局合计 **897,024,353 B vs wide16 的 914,542,078 B（−17,517,725 B，−1.915%）**。1,139 合计的上升（+103,698,946 B）全部来自 RGB/RGBA 的 QP 与 EX16 RGB 原型差异（RGB/RGBA 合计 1,119,965,967 vs 998,749,296，+121,216,671 B）。
- 上游总量逐布局与 wide16 相等，证明 QOI/QOY 基线、清单与转换口径一致；wide16 为 1,121 胜/18 负，wide22 为 1,111 胜/28 负（负项差异见 §3.2/§3.3，均非正确性失败）。

## 8 复现命令

在 WSL 中从工作树根执行：

```bash
# 1) 构建（严格 C99 x86-64 + 可选 aarch64 对象；写 ignored build-wide22 与 wide22/results/logs）
bash research/qoi-next/wide22/build_wide22.sh

# 2) 全量验证（1,139 wide + 898 derived + 449 monotonic；约 7-8 分钟）
bash research/qoi-next/wide22/run_all.sh

# 3) 独立复算校验（从 raw TSV 重新汇总）
python3 -B research/qoi-next/wide22/validate_outputs.py
```

- `run_all.sh` 在派生数据缺失时会调用 `research/qoi-next/c99ref21_yuv/derive_422.py` 重新派生（约 5-6 分钟，写 ignored `build-c99ref21-yuv/derived` 与 c99ref21_yuv 的结果 SHA 清单；本次数据完整未触发）。
- 单独重跑 `python3 -B research/qoi-next/wide22/analyze.py` 只读 raw TSV 重新生成 `wide_summary.json/csv` 等。
- 构建/运行日志：`bin/qoi-next-research/build-wide22/logs/{build.log,run_<layout>.log,run_derived_<layout>.log,monotonic444.log,analyze.log,make_tasks.log}`。

## 9 限制与未覆盖

1. **无计时**：本报告不提供吞吐/instr/B/CI，不参与 `gate22` 静默判定；短筛与非静默数据见其他任务。
2. **NV12/NV12A 为转换语义**：仅验证 NV12↔I420、NV12A↔YUVA420P 可逆及转换后 QNC4/QOY 回环；不声明原生 NV12/NV12A 码流支持。
3. **派生 4:2:2 非原生**：898 项由 RGB/RGBA 按 BT.601 派生；无原生 4:2:2 采集，无 QOY422 基线；逐项字节与 round21 一致仅证明确定性，不代表通用 4:2:2 压缩优势。
4. **444 单调为聚合验收**：逐项存在 I444 小于 I422 的反例（i422<i444 333/449 等），如 round21；本轮与 round21 逐项一致。
5. **字节负项 28 个**：全部为小图标/极小 raw 的压缩率负项，非正确性失败；按 round22 止损未调参。
6. **aarch64**：本轮仅追加严格交叉编译对象（0 告警）；未重跑 aarch64 QEMU 运行（冻结头已有 round21 QEMU 单测/真实样本证据，wide22 未修改冻结源码）。
7. **raw SHA 重算范围**：wide16 清单 raw 存在性/大小/SHA 已由 wide16 冻结验证，本轮 runner 逐项校验大小并回环；派生 4:2:2 清单 SHA 与 round21 派生记录一致（449/449 ×2）且文件大小一致，未对 11 GB 全部 raw 重算 SHA；898 项逐项流字节与 round21 `real_o2_422.txt` 完全一致。
8. **未修改历史目录**：`bin/data`、`wide16`、`c99ref21_*`、`perf14`、`third_party` 保持不变；未执行 git add/commit/stage。

## 10 证据索引

- 汇总：`results/wide_summary.json`、`results/wide_summary.csv`（14 行：6 布局 + 5 汇总 + 派生 2 布局 + 派生总计）、`results/wide22_items.csv`（1,139 + 898 = 2,037 行）。
- 逐布局：`results/wide_<layout>.json/csv`（6 布局，含 per_item、loss_items、by_category、by_provenance、sha256_of_sizes）；`results/derived_i422.json/csv`、`results/derived_yuva422p.json/csv`。
- 原始逐项 TSV：`results/raw/verify_{rgb24,rgba32,i420,yuva420p,nv12,nv12a}.tsv`（每项 2 codec 行）、`results/raw/verify_derived_{i422,yuva422p}.tsv`。
- 444 单调：`results/monotonic444.csv`、`results/monotonic444_stdout.txt`。
- 校验/哈希：`results/validate_outputs.txt`（全 PASS）、`results/sha256_inputs.txt`、`results/sha256_deliverables.txt`、`results/logs/strict_*.txt`。
- 构建日志：`bin/qoi-next-research/build-wide22/logs/`（build/run/analyze/monotonic/smoke）；脚本：`research/qoi-next/wide22/{build_wide22.sh,run_all.sh,analyze.py,validate_outputs.py,derived_runner.c,monotonic444_ref21.c,make_tasks.py,PLAN.md,progress.md}`。
