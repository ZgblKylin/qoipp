# QOI Next 第22轮 E+ 封板独立复核报告（round22-verify）

- 复核者：agent `verify22`（独立复核，不参与实现、规范、计时或打包）；共享任务板 `task-121`；Timeline `tree-f98d717a2e44818d`。
- 工作目录：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`）；分支 `feat-qoi-next`。
- 写入范围：仅 `research/qoi-next/round22-verify/` 与 ignored `bin/qoi-next-research/build-verify22/`；未修改任何被审计文件、其他目录、`bin/data`；未执行 `git add/commit/stage`；未修改任何阈值、预注册文件或结果。
- 复核时间：2026-12-30 18:50–19:05（Asia/Shanghai）。环境：WSL2 Linux 6.18.58.1-microsoft-standard-WSL2 x86-64，GCC 16.2.1，Python 3.14.10，`aarch64-linux-gnu-gcc`，binfmt QEMU。
- 复核对象：`c99ref21_yuv`（QNC4 更新）、`qnc4-spec22`、`wide22`、`gate22`（含 PREREGISTRATION、静默日志、原始样本）、`release22`，以及用户 7 条约束。

## 0. 结论摘要

| 复核块 | 独立结论 |
|---|---|
| QNC4 版本化 | **PASS**：头 SHA、计行、仅魔数差异、420 的 506 项 payload 等价与 713,096,861 B、422 的 898 项回环 1,258,944,777 B、O2/ASan/QEMU、规范 2 页 A4 与哈希闭环、crosscheck 504/108/10,500 全部独立复算一致 |
| wide22 | **PASS**：1,139 项 2,278 次回环 0 失败；2,016,990,320 vs 2,350,355,613 B（−14.184%，1,111 胜/0 平/28 负）；派生 898 项 1,258,944,777 B；444 单调 449 项 `bad=0` 且与 round21 逐项一致；28 负项清单与逐布局/分组汇总全部复算一致 |
| gate22 审计 | **数值与过程如实，正式判定 FAIL_POINT 确认**：36 个 gated 单元 = 22 PASS / 6 FAIL_POINT / 8 FAIL_CI / 0 UNMEASURED；72 条 summary、48 条 pairs、原始样本、CI、静默与冻结证据复算一致；两处执行偏差已披露 |
| release22 | **PASS（两处低严重性文档瑕疵）**：14 个文件 `sha256sum -c` 通过、9 个冻结复制件与源逐字节一致、两份 PDF 均 2 页 A4；gate22 FAIL_POINT、扩展核超预算、422 派生、strip64 延后、QNC3 作废均如实写明 |
| 用户 7 条约束 | **部分通过**：#1、#3（核心与规范）、#5、#7 PASS；#2 未闭合（相对 exp19 存在 2–4% 性能回退与 CI 失败）；#4 正式 gate FAIL（对上游点估计均 >1.0，但未达自设 stretch 线）；#6 仅块级 SIMD/SIMT 兼容证据成立，strip64 与 SIMT 端口延后 |
| E+ 封板建议 | **技术证据 PASS；封板 gate FAIL_POINT，不能宣称 gate 通过或 7 条约束全部通过**。可在用户明示接受 14 个失败单元与上述取舍后「带 FAIL 如实冻结/封板」；若要求 gate PASS 或全部约束闭合，则需第 23 轮微调或用户重新确认验收线。 |

关键独立复算数字：

- QNC4：`qoi_yuv.h` SHA-256 `553f4bb6d868e0b4013e16e4effb256e24ff257289cf1784df06066c5cf250b3`；与 round21 提交 `2d710a3` 的头文件相比仅 4 行差异（2 行头注释与 2 处 `QNC3`→`QNC4` 字面量）；`tools18` 计行 1,382 counted / 1,425 物理行 / 916 分号 / 58,033 B；506 项 420 流合计 713,096,861 B（payload 713,094,837 B），`stream[4:]` diffs=0；422 派生 898 项 0 失败、1,258,944,777 B。
- wide22：1,139 项 = 449 QP 原生 + 557 QNC4 原生 + 133 NV12/NV12A 转换；候选 2,016,990,320 B 对上游 2,350,355,613 B（−333,365,293 B，−14.183611%），1,111 胜/0 平/28 负；全部回环/转换 ok；派生 898 项 0 失败；444 单调聚合与逐项计数同 round21。
- gate22：36 个 gated 单元 = PASS 22 / FAIL_POINT 6 / FAIL_CI 8 / UNMEASURED 0；72 个 summary 行与 48 个 pair 独立复算最大偏差 4.98e-7；全部样本 `hw_ok=1`、`cpu=6`、`mode=public`；`instr/B` 逐轮相对极差最大 2.73e-5；静默窗口前后 `load1<0.30`、`CPU6 busy<5%`、`foreign_processes` 全空。
- release22：`SHA256SUMS.txt` 14/14 OK；`core/qoi_unified.h+core/qoi_unified_core.h` 750 counted / 357 分号 / 32,552 B（7/7 PASS）；`ext_yuv/qoi_yuv.h` 1,382 counted / 916 分号 / 58,033 B（4/7 PASS，3 项超主标准门禁）；`core/QP-spec.pdf` 460,831 B、`ext_yuv/QNC4-spec.pdf` 561,628 B，均 2 页 A4。

## 1. QNC4 版本化

### 1.1 SHA、计行与版本差异

独立 `sha256sum` 结果：

| 文件 | 独立 SHA-256 | 与报告声明 |
|---|---|---|
| `c99ref21_yuv/qoi_yuv.h` | `553f4bb6d868e0b4013e16e4effb256e24ff257289cf1784df06066c5cf250b3` | 一致 |
| `c99ref21_yuv/tests_c99ref21_yuv.c` | `53ca9c0c551b546f1d9526ba3fbb213b8eaf156cfe1abc9967f82f2f9d9bd3b5` | 一致 |
| `c99ref21_core/qoi_unified.h` | `b4933bdc24a73e71baed0b68a8f722fe75281a287ea9e5399c4c5b74844bcd3f` | 一致（未改） |
| `c99ref21_core/qoi_unified_core.h` | `a46cbe006f32d72173c02282c1fa67a15aef0ee64c5eaa4a3d73a0eb385d231c` | 一致（未改） |
| `qnc4-spec22/QNC4-spec.md` | `25ef48005032ec6b09216ded90363d4a7e0aa8196987fc6b9d71a7dca5a735f5` | 一致 |
| `qnc4-spec22/QNC4-spec.pdf` | `0eb18d0891b85d31b47962eb2c31bab8cbe2148f97ac1f60ab2bf79c026c2dfd` | 一致 |
| `qnc4-spec22/QNC4-spec.print.html` | `c7a9f63994550df7ecde881a3067da9fc27bb690fcbd506ff54743aaa0d617af` | 一致 |
| `qnc4-spec22/BUILD_INFO.json` | `46a9a97a37708c5be1588be663ca153d5e630d088744c558819a75e4ea65f38d` | 一致 |
| `qnc4-spec22/validation.json` | `936b0169d2b45607a2a406e39fea96ef2a7e82ec116a871bd9400218bcc00674` | 一致 |
| `qnc4-spec22/qnc4_decode.py` | `00e66d10fb191ddf8ca1be451866d36fbae3f5630b5ee576c48070c859c8b209` | 一致 |
| `qnc4-spec22/crosscheck_qnc4.py` | `d551500ce1b2bba71cf35327cd5189b3218adc611c6b38aaf4a096c0f5d987b6` | 一致 |
| `qnc4-spec22/crosscheck_results.json` | `0b06dc69aee21dcc0128f0432a517c5ee556c09a5e87226121b54622de6653c7` | 一致 |

版本差异独立验证：从 git 提交 `2d710a3` 取出第 21 轮的 `c99ref21_yuv/qoi_yuv.h`，其 SHA-256 为 `7b226b677cf36720010e69f5dabf3383b211a169de6bdccda7b560b15458b426`（与 round21 复核记录一致）。与当前头文件 `diff -u` 仅 4 行差异：头注释第 1 行与第 10 行 `QNC3`→`QNC4`；`qoi_next_parse_header` 中 `memcmp(stream, "QNC3", 4)`→`"QNC4"`；`qoi_next_encode` 中 `memcpy(buf, "QNC3", 4)`→`"QNC4"`。其余语法、载荷、行数不变。

`python3 -B research/qoi-next/tools18/count_lines18.py research/qoi-next/c99ref21_yuv/qoi_yuv.h` 独立输出：physical 1,425；counted 1,382；bytes 58,033；semicolons 916；max 121（>120=1，第 913 行；>140=0）；comma chains 0；packing audit 0 压行；硬检查 4 PASS / 3 FAIL（counted>800、semicolons>800、bytes>44×1024）。扩展目标 1,350 超 32 行，仍在 ≤1,400 止损线内。

### 1.2 420 零回退与 422/交叉验证

- 读取 `results/verify_420.json`：506 项；`stream_bytes_total=713096861`；`payload_bytes_total=713094837`；`magic_ref21yuv=QNC4`、`magic_exp19yuv=QNC3`；`stream_diffs=0`、`payload_diffs=0`、`header_diffs=0`、`length_diffs=0`、`cross_decode_failures=[]`；payload SHA 双方 `c71bf7ee…a5a010`；全流 SHA ref21 `8c783cac…463cb5`、exp19 `dad23a7c…aa9255d`。
- 独立从 `results/verify_420_items.csv` 复算：506 行；ref21 总字节 713,096,861 = exp19 总字节 713,096,861，逐项不等 0；QOY 总字节 851,656,896；I420 350 项对 QOY3 350 胜/0 平/0 负；YUVA 156 项 144 胜/0 平/12 负（与 round21 相同）。逐 manifest 合计与报告一致（i420_full320 657,297,114；i420_strat 28,747,082；new4_i420 536,744；bear_i420 169,002；yuva_full119 21,705,875；yuva_strat 3,697,133；new4_yuva 722,601；bear_yuva 221,310）。
- 独立重编 `ref21yuv.so` 与 `exp19yuv.so`（严格 `-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror`，均 0 告警），对 i420_full320 前 3 项、yuva_full119 前 3 项、i420_strat 前 3 项共 9 项运行时编码比对：首 4 字节分别 `QNC4`/`QNC3`，长度相等，`stream[4:]` 逐字节相等。
- 独立严格编译并运行：`tests_c99ref21_yuv`；x86 `-O2` **checks=5950 failures=0**；ASan+UBSan（`-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer`）**5950/0**；aarch64 静态严格编译 0 告警、QEMU 运行 **5950/0**。
- 独立编译 `real_check`：严格编译 0 告警；O2 全量 422 派生回环 **items=898 failures=0 stream_bytes=1258944777**（耗时 113 s）；ASan 抽样 54 项 **items=54 failures=0 stream_bytes=108163042**；aarch64 QEMU 抽样 24 项 **items=24 failures=0 stream_bytes=14004**。

### 1.3 规范与 PDF 闭环

- `cd research/qoi-next/qnc4-spec22 && sha256sum -c SHA256SUMS.txt`：12 个文件全部 OK（BUILD_INFO、build_print.py、crosscheck 脚本、crosscheck 结果、qnc4_decode.py、qnc4_harness.c、QNC4-spec.md、QNC4-spec.pdf、QNC4-spec.print.html、REPORT.md、validate_pdf.py、validation.json）。
- 独立解析 PDF 原始对象：`QNC4-spec.pdf` 561,628 B；`/Type /Pages /Count 2`；`/Type /Page` 对象 2 个；MediaBox `0 0 594.95996 841.91998`（A4）。`BUILD_INFO.json` 的 `md_sha256`/`html_sha256`/`pdf_sha256` 与当前文件一致；`source_header_sha256` 等于当前 `qoi_yuv.h` SHA；`pdf_pages=2`。`validation.json` 的 `checks` 记录 pypdf=2、MuPDF=2、原始 `/Count=2`、`pages_exactly_two=true`、`a4_pages=true`、`build_info_hashes_match=true`、`build_info_source_header_sha256_match=true`、196 个代码跨度无缺失、锚点与公式存在、`crosscheck_ok=true`；`page_sizes` 两页均 594.96×841.92 pt。
- 独立重跑规范交叉验证（复制 `qnc4_decode.py`、`crosscheck_qnc4.py`、`qnc4_harness.c` 至 `round22-verify/qnc4/`，仅在副本中把 ROOT/BUILD 指向本人复核目录与 ignored `build-verify22`；未改动源目录）：`ok=true`；`errors` 长度 0；编码/decode/roundtrip 各 **504**；手工 108（valid 56、invalid 52）；fuzz **10,500**（skipped 14、accept 765、reject 9,721）；harness 严格编译 `-Werror` 0 告警。与交付 `crosscheck_results.json` 除 `harness.command` 路径外逐字段相等（独立副本结果见 `qnc4/crosscheck_results.json`）。

**QNC4 小结论：PASS。** 仅有 4 字节魔数变更且运行时抽验 9/9 项 payload 相等；506 项总字节与 payload SHA 保持第 21 轮；422、单测、ASan/UBSan、QEMU、规范与 fuzz 均通过。

## 2. wide22

### 2.1 独立复算 wide16 汇总

本人脚本 `scripts/recompute_wide.py` 只读 8 个原始 TSV 与交付 JSON/CSV，独立计算逐项胜负、总字节、哈希、分组汇总与失败字段（不调用 wide22 `analyze.py`/`validate_outputs.py`）：

| 布局 | 项数 | 候选流 B | 上游流 B | Δ | 胜/平/负 | 回环/转换 |
|---|---:|---:|---:|---:|---|---|
| rgb24 | 292 | 1,047,677,910 | 1,185,624,122 | −137,946,212（−11.635%） | 291/0/1 | 0 失败 |
| rgba32 | 157 | 72,288,057 | 89,498,784 | −17,210,727（−19.230%） | 156/0/1 | 0 失败 |
| i420 | 400 | 679,943,810 | 808,374,815 | −128,431,005（−15.888%） | 392/0/8 | 0 失败 |
| yuva420p | 157 | 37,215,207 | 44,247,267 | −7,032,060（−15.893%） | 149/0/8 | 0 失败 |
| nv12（转换语义） | 118 | 179,109,452 | 221,319,434 | −42,209,982（−19.072%） | 111/0/7 | 0 失败，conversion_ok 全 1 |
| nv12a（转换语义） | 15 | 755,884 | 1,291,191 | −535,307（−41.458%） | 12/0/3 | 0 失败，conversion_ok 全 1 |
| **合计** | **1,139** | **2,016,990,320** | **2,350,355,613** | **−333,365,293（−14.183611%）** | **1,111/0/28** | **2,278 次 codec 回环 0 失败** |

分组独立复算一致：原生 QP 449 项 1,119,965,967 vs 1,275,122,906（−12.168%，447/0/2）；原生 QNC4 557 项 717,159,017 vs 852,622,082（−15.888%，541/0/16）；原生合计 1,006 项 1,837,124,984 vs 2,127,744,988（−13.659%，988/0/18）；转换语义 133 项 179,865,336 vs 222,610,625（−19.202%，123/0/10）。每个布局的行数、ID 集合、TOTAL raw 字节、`sha256_of_sizes`（候选与上游）、胜/平/负、失败列表与交付 JSON 完全一致；全部行 `roundtrip_ok=1`、`codec_roundtrip_ok=1`、`conversion_ok=1`、`encode_rc=0`、`decode_rc=0`、`decoded_bytes=raw_bytes`，无一行失败。

### 2.2 28 个字节负项清单（非正确性失败）

独立从原始 TSV 生成并按布局汇总，共 28 项，与宽报告 §3.2 一致：

- rgb24（1）：`real_icon_ignore` +14 B（1,522 vs 1,508）。
- rgba32（1）：`r10a50` +72 B（21,740 vs 21,668）。
- i420（8）：`syn_icon_antialiased` +3,293（24,562 vs 21,269）、`r11a02` +218、`real_icon_family` +209、`r9a05` +25、`syn_flat_semitransparent` +7、`syn_flat_transparent` +7、`r9a09` +3、`r9a18` +3。
- yuva420p（8）：`r10a52` +475、`r10a37` +304、`r10a44` +254、`r10a42` +210、`r10a41` +203、`real_icon_family` +116、`syn_flat_semitransparent` +7、`syn_flat_transparent` +5。
- nv12（7，转换语义）：`syn_icon_antialiased` +3,293、`real_icon_family` +209、`r9a05` +25、`syn_flat_semitransparent` +7、`syn_flat_transparent` +7、`r9a09` +3、`r9a18` +3。
- nv12a（3，转换语义）：`real_icon_family` +116、`syn_flat_semitransparent` +7、`syn_flat_transparent` +5。

### 2.3 派生 4:2:2、444 单调与抽样重编

- 派生 4:2:2 原始 TSV 独立复算：i422 449 项流 627,084,216 B（raw 2,454,160,053 B）、yuva422p 449 项流 631,860,561 B（raw 3,681,224,510 B），合计 898 项 **1,258,944,777 B**、raw 6,135,384,563 B；全部 898 项 `roundtrip_ok=1`、`header_ok=1`、`magic=QNC4`、`encode_rc=0`、`decode_rc=0`、`decoded_bytes=raw_bytes`；flags i422 `0x41` 449/449、yuva422p `0x55` 449/449；与 `c99ref21_yuv/results/bytes_422.json` 的 round21 总量 627,084,216/631,860,561 一致。
- 444 单调：`monotonic444.csv` 449 行；独立求和 I420 522,141,951、I422 627,084,216、I444 958,362,300、YUVA420P 526,627,097、YUVA422P 631,860,561、YUVA444P 965,086,381；聚合严格单调成立；逐项计数 i420<i422 436、i422<i444 333、联合 323、yuva420p<yuva422p 442、yuva422p<yuva444p 326、联合 321；与 round21 `c99ref21_yuv/results/monotonic.csv` 逐项比较 6 字段×449 项 0 差异。`monotonic444_ref21.c` 与 round21 源 `diff -u` 仅头注释与 include 说明变化，实际编码调用为 `qpu_encode_planar444`（include 路径改为冻结 `c99ref21_core`）；交付 `monotonic444_stdout.txt` 为 `MONO items=449 bad=0`。
- 独立样本重编：使用 wide22 冻结构建的 `build-wide22/wide_runner`、`derived_runner` 及其插件（`qpu21.so`、`qoi_c.so`、`ref21yuv.so`、`qoy_e2e.so`）重新编码 rgb24、i420、nv12a 各 2 项，并重编 i422、yuva422p 各 2 项；所有 `stream_bytes`、`encode_rc`、`decode_rc`、`decoded_bytes`、`roundtrip_ok`、`conversion_ok`、`magic`、`flags` 与交付原始 TSV 逐字段一致，0 mismatch。
- 交付的 `wide22/results/validate_outputs.txt` 为 `VALIDATION PASS`；本人独立复算问题数 0（`evidence/recompute_wide.txt`）。

**wide22 小结论：PASS。** 1,139 项与 898 项派生 4:2:2 正确性 0 失败，字节汇总、28 负项、444 单调与 round21 一致性全部复算吻合。限制：本人未重跑全部 1,139 项完整 wide16 流水线，仅全量重算原始 TSV、独立抽样重编 10 项（含两 codec/派生）；原始 TSV 由 wide22 冻结 runner 生成，其构建日志与严格编译记录已核对但未逐字节重算 6.97 GB raw。

## 3. gate22 审计

### 3.1 预注册、冻结与输入审计

- `PREREGISTRATION.md` SHA-256 `3362f03d715fdee5dbc761156918b2aef1e7b44d50de11fe589bd1a51b3a313a`、`PREREGISTRATION.json` SHA-256 `ad5a583f9f4619d91a40a657238cf689913ac9e12a161184f712820a1cd2eee0`，均与 gate22 REPORT 一致；文件 mtime 18:16:11，`frozen_at=2026-12-30T18:16:00+08:00`，首条计时尝试 started 18:16:36（冻结早于首次计时 36 s）；首个静默尝试前快照 18:16:28 `load1=0.31` 不满足、18:16:34 `load1=0.29` 满足后才开始计时。
- 冻结输入：`frozen_inputs_sha256.json` 41 项、`binaries_sha256` 24 项，逐文件重算 SHA；除 `research/qoi-next/gate22/run_gate22.py` 外全部一致。该文件冻结 SHA `652e5f29…`，当前 SHA `5b031a00…`，`runner_amendment.json` 记录在 18:19:25 因「运行后立即快照因计时进程自身 loadavg 为 0.53」而修改 runner：每次运行后等待自身 loadavg 回落再采 after 快照；静默判据、阈值、统计、seed、轮数、套件成员未变；首个无效 attempt 原始/verify/sizes 保留在 `raw_samples/invalid/rgb_strat__attempt1__rgb_strat.csv`，未进入判定。此为已披露偏差，不构成放水。
- `inputs_audit.json` 的 `ok=true`；独立核对 8 个套件 manifest 的条目数与 raw 字节与 PREREGISTRATION 完全一致，并逐套件抽验首条 raw 的 SHA-256 与 manifest 一致（8/8）；`PREREGISTRATION.json` 中 8 个 manifest SHA 全部与当前文件一致。

### 3.2 静默窗口与样本有效性

- `quiet_checks.jsonl` 共 177 条快照：`quiet=true` 41 条、`quiet=false` 136 条；所有 177 条 `foreign_processes` 均为空；所有 quiet=true 记录均满足 `load1<0.30` 且 `cpu6_busy_pct<5.0`（quiet 记录中最大 load1=0.29、最大 CPU6 busy=3.0%）。非 quiet 记录均为自身计时后的 loadavg 衰减或个别 CPU6 1 秒采样 7.0%/10.1% 被拒绝后继续等待。
- 窗口快照：首窗 18:19:42 `load1=0.25`、CPU6 1.0%、foreign 空；18:36:04 `load1=0.26`、CPU6 0.0%、foreign 空。补跑窗 18:36:31 `load1=0.17`、CPU6 0.0%、foreign 空；18:46:17 `load1=0.24`、CPU6 1.0%、foreign 空。与 REPORT 一致。
- `run_log.jsonl` 18 条 = 17 条有效运行（8 初始套件 + 6 补跑套件 + 422 + 2 个 444 参考）+ 1 条无效 attempt；17 条有效运行的 before/after 快照全部 `quiet=true`、`foreign=[]`、`load1<0.30`、`cpu6<5%`。有效运行前快照 load1 范围 0.17–0.29，后快照 0.24–0.29。

### 3.3 独立统计复算

本人脚本 `scripts/recompute_gate.py` 不调用 gate22 分析器，从 `raw_samples/*.csv` 重建全部样本索引：按预注册规则合并 initial 与 rerun（strat 补跑仅取 round 0..4，共 7+5=12 轮；full 为 5+5=10 轮）；`mbps=total_bytes*1000/elapsed_ns`；逐轮配对 `R_i`；中位数与固定 seed `20261230` 的 10,000 次 percentile bootstrap（下标 249/9749）；严格 `>`/非严格 `>=` 阈值判定：

- 72 个 (suite/layout × label × op) summary 行与 `summary_final.json` 在四舍五入容差 1e-3 内一致；48 条 pairs（36 gated + 记录的 LZ4）与 `pairs_final.json` 最大偏差：中位数 4.76e-7、CI 4.98e-7；状态与轮数逐项一致。
- 主分析所用 556 条 perf 原始样本、422 的 112 条与 444 的 84 条，共 752 条样本经检查 `hw_ok=1`、`cpu=6`；perf 样本 `mode=public`；全部 raw 行 `mbps` 与公式计算误差 0.0000；`instr/B` 逐轮相对极差最大 2.73e-5。
- 36 个 gated 单元：**PASS 22 / FAIL_POINT 6 / FAIL_CI 8 / UNMEASURED 0**；`gate_status.json` 的 `gated_counts` 与 `overall_status=FAIL_POINT` 与独立结果一致，`gated_failures` 数量 14。

14 个失败单元（独立复算，与 REPORT §5.1 完全一致）：

| 套件 | 对比 | op | R 中位 | 95% CI | 阈值 | 判定 |
|---|---|---|---:|---|---:|---|
| rgba_strat | qpu21/qoi_plus19 | encode | 0.9899 | [0.9637, 1.0586] | >=0.97 | FAIL_CI |
| rgba_full148 | qpu21/qoi_c | encode | 1.4458 | [1.4039, 1.5293] | >1.70 | FAIL_POINT |
| rgba_full148 | qpu21/qoi_c | decode | 1.2634 | [1.2291, 1.3152] | >1.45 | FAIL_POINT |
| i420_strat | ref21yuv/qoy_e2e | decode | 1.4312 | [1.3457, 1.4550] | >=1.35 | FAIL_CI |
| i420_strat | ref21yuv/exp19yuv | encode | 1.0098 | [0.9730, 1.0506] | >=0.98 | FAIL_CI |
| i420_strat | ref21yuv/exp19yuv | decode | 1.0272 | [0.9759, 1.0519] | >=0.98 | FAIL_CI |
| i420_full320 | ref21yuv/qoy_e2e | encode | 1.0664 | [1.0457, 1.0837] | >=1.05 | FAIL_CI |
| i420_full320 | ref21yuv/exp19yuv | encode | 0.9947 | [0.9668, 1.0291] | >=0.98 | FAIL_CI |
| i420_full320 | ref21yuv/exp19yuv | decode | 0.9574 | [0.9464, 0.9773] | >=0.98 | FAIL_POINT |
| yuva_strat | ref21yuv/exp19yuv | encode | 0.9865 | [0.9621, 1.0079] | >=0.98 | FAIL_CI |
| yuva_strat | ref21yuv/exp19yuv | decode | 0.9644 | [0.9419, 1.0293] | >=0.98 | FAIL_POINT |
| yuva_full119 | ref21yuv/qoy_e2e | encode | 1.0690 | [1.0470, 1.1065] | >=1.10 | FAIL_POINT |
| yuva_full119 | ref21yuv/qoy_e2e | decode | 1.6782 | [1.6380, 1.7787] | >=1.75 | FAIL_POINT |
| yuva_full119 | ref21yuv/exp19yuv | decode | 1.0251 | [0.9701, 1.0515] | >=0.98 | FAIL_CI |

关键通过单元（独立一致）：rgb_strat qpu21/qoi_c 编 1.1330、解 1.1942，vs qoi_plus19 编 1.0775、解 1.0221；rgb_full59 vs qoi_c 编 1.0686、解 1.1878，vs qoi_plus19 编 1.0339、解 1.0167；rgba_strat vs qoi_c 编 1.8546、解 1.5103，vs qoi_plus19 解 1.0125；rgba_full148 vs qoi_plus19 编 1.0062、解 1.0826；i420_strat vs qoy_e2e 编 1.1283；i420_full320 vs qoy_e2e 解 1.3822；yuva_strat vs qoy_e2e 编 1.2587、解 1.9562；yuva_full119 vs exp19yuv 编 1.0129。422 子集 4 项全部 PASS：i422/i420 编 1.0496 [1.0113, 1.1408]、解 1.0119 [0.9639, 1.0606]；yuva422p/yuva420p 编 0.9915 [0.9489, 1.0019]、解 0.9557 [0.9482, 0.9805]（阈值 >=0.85）。

444 参考独立复算（7 轮中位数）：I444 qpu_i444 编 407.01、解 559.25 MB/s；YUVA444P qpu_yuva444p 编 585.44、解 861.91 MB/s；全部 hw_ok=1、CPU=6；与 REPORT §6.2 一致，仅参考无阈值。

### 3.4 「36 单元相对上游点估计均 >1.0」核对

- 相对真正上游（RGB/RGBA 对 `qoi_c`，I420/YUVA 对 `qoy_e2e`）的 8 个方向（strat/full × 编/解）点估计均 >1.0：最低为 `i420_full320` 编 1.0664；其次 `rgb_full59` 编 1.0686、`yuva_full119` 编 1.0690。release22 的「8 个方向均 >1.0、最低 1.0664」准确。
- 但若按「36 个 gated 单元」全部 >1.0 理解，则不成立：**7 个单元点估计 ≤1.0**：`rgba_strat` qpu21/qoi_plus19 编 0.9899（FAIL_CI）；`i420_full320`/exp19 编 0.9947（FAIL_CI）、解 0.9574（FAIL_POINT）；`yuva_strat`/exp19 编 0.9865（FAIL_CI）、解 0.9644（FAIL_POINT）；422 的 `yuva422p/yuva420p` 编 0.9915、解 0.9557（因阈值 0.85 均 PASS）。其中相对上一轮基线 `exp19yuv` 的 4 个 YUV 单元低于 1.0，说明 QNC4 相对 exp19 在 I420/YUVA 存在约 0.6–4.3% 的性能回退（解码 0.9574/0.9644；编码 0.9947/0.9865），必须如实披露，不能以「对上游 8 方向 >1.0」掩盖。

### 3.5 补跑规则偏差与截断

- 检查原始补跑 CSV：`rgba_strat__rerun` 42 行/7 轮、`i420_strat__rerun` 56 行/7 轮、`yuva_strat__rerun` 56 行/7 轮（应为 +5 轮，实际 7 轮）；`rgba_full148__rerun` 30 行/5 轮、`i420_full320__rerun` 40 行/5 轮、`yuva_full119__rerun` 40 行/5 轮。
- 主分析按预注册「+5 轮、合并上限 12」确定性只保留 3 个 strat 补跑文件的 round 0..4（`gate_status.json.kept_rows` 记录 total_rerun_rows 56/42/56 → kept 40/30/40），与初始 7 轮合并为 12；full 6 个文件合并为 10；422 未补跑。原始 7 轮样本仍完整保留在 `raw_samples/`，未截断版本保存为 `*_final_uncapped14.*`。
- 独立复算未截断敏感性（全部 14 轮）：**PASS 23 / FAIL_POINT 6 / FAIL_CI 7**；唯一状态变化为 `i420_strat ref21yuv/qoy_e2e decode` 由 12 轮的 FAIL_CI（1.4312，CI [1.3457,1.4550]）变为 14 轮的 PASS（1.4477，CI [1.3762,1.5000]）；两种口径总体判定均为 **FAIL_POINT**。该结果与 REPORT §1.3 一致。偏差本身已由 `runner_amendment.json`、`rerun_deviation.json`、`kept_rows` 如实记录；未发现事后挑选轮次或删除样本（主分析截断方向固定在 round 0..4，非择优）。

### 3.6 gate22 独立结论

**认可 gate22 的 FAIL_POINT 判定与其全部关键数字。** 独立复算的 22/6/8/0、14 个失败单元、关键比值（RGBA full vs QOI 编 1.4458/解 1.2634；i420_full320 vs exp19 解 0.9574；yuva_strat vs exp19 解 0.9644；yuva_full119 vs QOY4 编 1.0690/解 1.6782）、静默阈值、冻结时间、样本数、hw_ok/CPU、`instr/B` 稳定性与 422/444 结果均与报告一致。未发现阈值修改、成员替换、样本删除、伪造静默或把失败项写成通过。两处执行偏差（runner 静默等待修正、补跑轮数误用后按预注册上限截断）均已披露且不改变总体 FAIL 判定；但它们是正式证据链中的过程瑕疵，封板文档必须继续如实保留。

## 4. release22

- release22 目录已落盘（冻结时间 UTC `2026-12-30T10:53:28Z`，Asia/Shanghai 18:53:28）；`cd research/qoi-next/release22 && sha256sum -c SHA256SUMS.txt` → **14/14 OK**（3 个顶层文件 + core 6 个 + ext_yuv 5 个，SHA256SUMS 自身不列入）。
- 9 个冻结产物与源目录逐字节一致：`core/qoi_unified.h` `b4933bdc…`、`core/qoi_unified_core.h` `a46cbe00…`、`core/QP-spec.md` `a1e525cc…`、`core/QP-spec.pdf` `3dbae3a9…`、`core/qp_decode.py` `da7fa196…`、`ext_yuv/qoi_yuv.h` `553f4bb6…`、`ext_yuv/QNC4-spec.md` `25ef4800…`、`ext_yuv/QNC4-spec.pdf` `0eb18d08…`、`ext_yuv/qnc4_decode.py` `00e66d10…`。
- 独立解析两个发布 PDF：`QP-spec.pdf` 460,831 B、2 页、MediaBox A4；`QNC4-spec.pdf` 561,628 B、2 页、MediaBox A4。
- `RELEASE_INFO.json`：`core.line_budget` 750/781/357/32,552，`tools18_hard_pass=true`；`ext_yuv.line_budget` 1,382/1,425/916/58,033，`exceeds_main_standard=['counted_lines','semicolons','bytes']`、`tools18_hard_pass=false`；`gate22.verdict=FAIL_POINT`、`passed=false`、counts `{PASS:22, FAIL_POINT:6, FAIL_CI:8, UNMEASURED:0}`、`upstream_8_directions.min_point_estimate=1.0664`；`wide22` 摘要与本人复算一致；`external_evidence.round22_verify_report.present_at_packaging=false`、`validation_22_doc.present_at_packaging=false`。
- README 边界核对：明确声明「本包不是 gate 通过声明」、gate22 FAIL_POINT；写明扩展核超 800/800/44 KiB 主标准三项门禁、1,382 > 1,350 目标（超 32）≤1,400 止损；422 为 RGB 派生非原生、无 QOY 422 基线、计时仅 102 项子集；`strip64` 未定义/延后；QNC3 旧草稿（spec16 与历史 qnc3-spec21）已被 QNC4 取代；4:4:4 无块内 SIMD、无上游 YUV 4:4:4 基线；28 个字节负项不是正确性失败。以上与独立复核事实一致。
- 低严重性文档瑕疵：README §5 与 REPORT §6 语句「8 套件中仅 rgb_strat、rgb_full59 与 422 子集通过」把独立的 422 子集并入「8 套件」计数（实际 8 个 perf 套件中通过 2 个，422 为另设 4 单元补充且全 PASS）；release22 链接的 `docs/qoi-next-validation-22.md` 在本次复核结束时尚未落盘（`present_at_packaging=false` 已如实记录），由 lead 收尾时补齐即可。

**release22 小结论：PASS（仅上述低严重性文档措辞/待补链接）。**

## 5. 用户 7 条约束现状

| # | 用户约束 | 第22轮独立事实 | 判定 |
|---|---|---|---|
| 1 | 纯 C99 参考为核心，`third_party/` 上游为基准 | QP/QNC4 均纯 C99 标量；x86-64 与 aarch64 严格 C99 零告警、ASan/UBSan、QEMU 全过；性能与字节以上游 QOI/QOY3/QOY4 为基线；`release22/` 已集成冻结参考头+规范+独立 Python 解码器 | **PASS** |
| 2 | 每轮性能-压缩率权衡进步，相对上游与上一轮保持帕累托改进 | QNC4 与 exp19 420 载荷逐字节等价（字节零进步亦零退步）；相对 QOI/QOY 字节大幅领先（wide22 −14.184%，1111 胜/28 负）；但相对上一轮 exp19，静默 gate 中 I420 full 解码 0.9574、YUVA strat 解码 0.9644、I420 full/YUVA strat 编码 0.9947/0.9865，7 个 gated 单元点估计 ≤1.0（含 422 内部 2 项）；相对 exp19 的 ≥0.98 线多点失败 | **FAIL / 未闭合，须诚实披露 2–4% 回退与 CI 失败** |
| 3 | 无需兼容上游；KISS；核心 ≤800 行；规范 ≤2 页 PDF | 主标准 2 头 750 counted / 357 分号 / 32,552 B，≤800/≤800/≤44 KiB，`tools18` 7/7 PASS；QP 规范 2 页 A4；扩展单头 1,382 > 1,350 目标 32 行但 ≤1,400 止损，超 800/800/44 KiB 三项（4/7 PASS、3/7 FAIL）如实披露；QNC4 规范 2 页 A4 | **PASS（主核与规范）；扩展核超 800 预算，为需用户明示接受的可选扩展** |
| 4 | 核心目标：性能-压缩率在 C99 参考上均优于上游 | 对 QOI/QOY：8 个上游方向点估计全部 >1.0（最低 1.0664）；wide22 全量字节 −14.184%、1,111 胜/28 负；但预注册自设 stretch 线多点未达：RGBA full vs QOI 编 1.4458<1.70、解 1.2634<1.45；I420 full 解 0.9574<0.98；YUVA full vs QOY4 编 1.0690<1.10、解 1.6782<1.75；正式 gate FAIL_POINT | **方向性优于上游（PASS 方向）；正式验收 FAIL** |
| 5 | 方向与计划不符时以实际改进为准，文档为初始参考 | E+ 双标准方向、QNC4 版本化、wide22/422 派生数据口径、strip64 延后、扩展核超预算、gate22 失败项与两处执行偏差均如实记录；release22、gate22、wide22 报告与 README 交叉一致；QNC3 旧草稿明确作废 | **PASS** |
| 6 | 算法兼容 SIMT（CUDA）与 SIMD（AVX2、NEON） | 扩展块核 AVX2/NEON 60,612 块逐字节等价（round21 证据，round22 头文件仅魔数变化已验证）；`rowzero` 已内建于 420/422 默认语法，SIMT 架构兼容依据为既有 `simd17/CUDA_COMPAT.md`（warp-cooperative 前缀和映射与 PTX 冒烟）与 762 项 strip64 消融；但 `strip64` 未实现并明确延后，4:4:4 像素核无块内 SIMD，无独立 CUDA/多线程端口 | **部分 PASS / 边界获批后闭合；须用户接受 strip64 与 SIMT 端口延后** |
| 7 | 无 ARM 设备用 QEMU 验证 aarch64 编译运行，不作性能参考 | QNC4 头 x86-64/aarch64 严格 C99 编译 0 告警；aarch64 静态二进制 QEMU 单测 5,950/0；422 抽样 24/0；QEMU 只用于功能验证，未用于性能 | **PASS** |

## 6. E+ 封板判断与第 23 轮建议

**技术证据总体 PASS；正式封板 gate 为 FAIL_POINT。** QNC4 版本化、wide22 全量正确性、规范与 release22 打包均无阻断性缺陷；gate22 的失败是真实性能验收失败，不是复核误读或数据错误。因此：

1. 若「如实封板」定义为：E+ 代码/规范/发布包冻结，且在所有对外文档中明示 gate22 FAIL_POINT、14 个失败单元、扩展核超预算、strip64 延后、422 派生非原生，并由用户明示接受这些取舍——**可以如实封板**；release22 README 已按此口径书写。任何「gate 通过」「7 条约束全部通过」「所有组件 ≤800 行」的表述都不允许出现。
2. 若「封板」要求 gate22 PASS 或用户 7 条约束全部通过——**当前不能封板，需要第 23 轮**。最小范围建议如下：
   - RGBA full148 vs QOI 的差距（1.4458 vs 1.70、1.2634 vs 1.45）不是微调可补（约 +17% 编、+15% 解）；pre-round 已说明 1.70/1.45 来自 strat 短筛口径、full 未达，建议由用户决定接受「full 集未达 stretch」或仅以 QOI 方向性胜利为验收，而不要为追线破坏与 exp19 的字节等价。
   - I420 full320 解码 0.9574、YUVA strat 解码 0.9644 以及编码 0.9947/0.9865 是 0.6–4.3% 的小幅回退，可在 ≤1,400 行内按 pre-round 允许的至多 1–2 次零语法 `QN_INLINE`/代码布局微调后复测静默 gate；若仍不足，则需用户接受或调整「≥0.98× exp19」线。
   - YUVA full119 vs QOY4 编 1.0690<1.10、解 1.6782<1.75 需约 3–4% 提升；先确认 full 集内容分布影响，再决定调优或用户接受。
   - 第 23 轮若重跑静默 gate，必须修正补跑轮数实现（严格 +5 轮，不得复用初始 7 轮），并保留本轮两处偏差记录；不得修改本轮已冻结的阈值/成员/seed 后宣称通过。
   - 可选收尾：release22 措辞修正（「8 套件」不含 422 子集）、补 `docs/qoi-next-validation-22.md`、round22-verify REPORT 链接；扩展核若要严格满足「所有组件 ≤800 行」，只能降级为纯 E（仅 QP 主标准）并归档 QNC4，需要用户明示选择。

**推荐：** 在用户明确接受 gate22 FAIL_POINT 及上述取舍的前提下，按「带 FAIL 如实封板」交付；否则进入第 23 轮聚焦 I420/YUVA 小幅回退与 YUVA full 阈值，不要宣称已达成 gate PASS。

## 7. 问题与严重性清单

| 级别 | 问题 | 证据与影响 | 建议 |
|---|---|---|---|
| High（阻断 gate PASS） | gate22 正式 FAIL_POINT：36 单元中 14 失败（6 FAIL_POINT + 8 FAIL_CI） | 关键：RGBA full vs QOI 编 1.4458/解 1.2634 未达 1.70/1.45；I420 full320 vs exp19 解 0.9574<0.98；YUVA strat vs exp19 解 0.9644<0.98；YUVA full119 vs QOY4 编 1.0690<1.10/解 1.6782<1.75；其余 CI 边界失败见 §3.3。独立复算与原始样本一致 | 不得声称 gate PASS；封板须明示这 14 项；或第 23 轮调优/用户重新确认门槛 |
| High（必须明示） | 用户约束 #2 未闭合：相对上一轮 exp19 存在 2–4% 性能回退/CI 失败 | I420 full320 解 0.9574、YUVA strat 解 0.9644、I420 full320 编 0.9947、YUVA strat 编 0.9865；7 个 gated 单元点估计 ≤1.0（含 rgba_strat vs exp19 编 0.9899 与 422 两项 0.9915/0.9557）；字节与 exp19 等价（无压缩率退步）但性能未保持帕累托 | 在封板文档与用户确认中如实列出；第 23 轮优先做 I420/YUVA 小幅布局微调或由用户接受 |
| High（必须明示/用户接受） | 扩展核 1,382 counted 超 1,350 目标 32 行，且 counted/分号/bytes 三项超 800/800/44 KiB 主标准门禁 | `tools18` 4/7 PASS、3/7 FAIL；仅 ≤1,400 止损；release22/README 已如实写明，E+ 整体不是 ≤800 行 | 需要用户接受「可选、超预算扩展核」；否则只能交付纯 E（QP） |
| Medium（过程偏差，已披露） | gate22 执行偏离冻结 runner/补跑规则 | ① 首次运行后因自身 loadavg 0.53 判无效，18:19:25 修改 runner 等待静默再采 after（冻结 SHA 652e→5b03，阈值/统计/seed/成员未改）；② 补跑复用初始轮数，3 个 strat 套件补跑 7 轮而非 +5，主分析按预注册上限确定性截断到 12 轮；未截断敏感性 23/6/7，仅 i420_strat qoy decode 由 FAIL_CI 变 PASS，总体仍 FAIL_POINT | 封板文档必须保留 amendment/rerun_deviation 披露；重跑时修正 +5 轮实现；本轮判定不受影响 |
| Medium | 422 仅 RGB 确定性派生数据、无原生采集、无 QOY 4:2:2 基线、计时仅 102 项子集 | wide22 898 项仅正确性/字节记录；gate22 422 仅 4 项 PASS（≥0.85），不能宣称原生 422 或对 QOY422 胜率 | 保持现有诚实口径；不扩大声明 |
| Medium | 约束 #6 仅部分闭合：strip64/SIMT 端口未实现且延后，4:4:4 像素核无块内 SIMD | 块核 AVX2/NEON 60,612 块等价与 `rowzero` 已内建；`strip64` 在 QP/QNC4 规范明确未定义；无多线程/CUDA 端口；约束 #6 依赖用户接受「延后」 | 封板前取得用户明示接受；不要用块级 SIMD 等价代表 4:4:4 核心 SIMD/SIMT 已完成 |
| Low | release22 文档措辞：「8 套件中仅 rgb_strat、rgb_full59 与 422 子集通过」把 422 补充算入 8 套件 | 实际 8 个 perf 套件通过 2 个；422_subset 为独立 4 单元补充且全 PASS；不改变 gate FAIL 结论 | 改为「8 个 perf 套件中 2 个通过；另有 422 子集 4/4 通过」；补 `docs/qoi-next-validation-22.md` 链接 |
| Low | 独立规范解码器与 crosscheck harness 由规范作者自写（非第三方实现） | 独立重跑结果一致（504/108/10,500、errors=[]），但证据性质仍是作者工具 + 独立重跑，不是第三方解码器 | 保留限制声明即可，不构成阻断 |
| Low | wide22 的 28 个字节负项与 6× 小图标差异 | 已在报告逐项列出；均为压缩率负项，不是正确性失败；1,139 项回环 0 失败 | 不需过拟合调参；继续披露 |
| Low | gate22 静默日志含 136 条非 quiet 快照（自身 loadavg 衰减/CPU6 瞬时采样）与首个 `load1=0.31` 快照 | 177 条中 41 条 quiet、17 条有效运行前后均 quiet、foreign 恒空；首条无效 attempt 保留 | 已如实记录；不是伪造静默；可接受 |

## 8. 复核产物、证据与复现

- 本报告：`research/qoi-next/round22-verify/REPORT.md`；文件清单与 SHA-256：`research/qoi-next/round22-verify/FILES.sha256`。
- 独立重跑规范：`research/qoi-next/round22-verify/qnc4/`（`qnc4_decode.py`、`crosscheck_qnc4.py` 副本、`qnc4_harness.c`、`crosscheck_results.json`）；脚本副本中的 `ROOT`/`BUILD` 指向本人目录与 ignored `build-verify22/qnc4`，源目录 `qnc4-spec22/` 未被改动。
- 独立脚本：`research/qoi-next/round22-verify/scripts/`：`recompute_verify420.py`（420 逐项 CSV 复算）、`recompute_wide.py`（wide/derived/monotonic 复算）、`recompute_gate.py`（gate 主分析）、`recompute_gate_uncapped.py`（14 轮敏感性）、`sample_reencode.py`（冻结 runner 抽样重编）、`spot_420_magic.py`（QNC4/QNC3 运行时 payload 抽验）、`compare_json.py`。均在 worktree 根从 WSL 运行；需要 ignored `bin/qoi-next-research/build-verify22/` 内的编译产物与 `build-wide22/` 的冻结 runner/插件。
- 关键输出：`research/qoi-next/round22-verify/evidence/`：`recompute_verify420.txt`、`recompute_wide.txt`、`recompute_gate.txt`、`recompute_gate_uncapped.txt`、`sample_reencode.txt`、`qnc4_spot_420_magic.txt`、`qnc4_tests_o2.txt`、`qnc4_tests_san.txt`、`qnc4_tests_a64_qemu.txt`、`qnc4_422_real_o2.txt`、`qnc4_422_real_san_sample.txt`、`qnc4_422_real_qemu_sample.txt`、`release22_check.txt`。
- 复现核心命令（WSL，worktree 根）：

```bash
# QNC4 SHA/计行/420 逐项复算
sha256sum research/qoi-next/c99ref21_yuv/qoi_yuv.h research/qoi-next/c99ref21_yuv/tests_c99ref21_yuv.c
python3 -B research/qoi-next/tools18/count_lines18.py research/qoi-next/c99ref21_yuv/qoi_yuv.h
python3 -B research/qoi-next/round22-verify/scripts/recompute_verify420.py
# QNC4 独立重跑 crosscheck（副本；不修改源目录）
python3 -B research/qoi-next/round22-verify/qnc4/crosscheck_qnc4.py
# QNC4 独立严格编译 + 单测（示例；x86 O2/ASan/aarch64 见 evidence）
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -Iresearch/qoi-next/c99ref21_yuv research/qoi-next/c99ref21_yuv/tests_c99ref21_yuv.c -o bin/qoi-next-research/build-verify22/yuv_tests
bin/qoi-next-research/build-verify22/yuv_tests
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -static -Iresearch/qoi-next/c99ref21_yuv research/qoi-next/c99ref21_yuv/tests_c99ref21_yuv.c -o bin/qoi-next-research/build-verify22/yuv_tests_a64
bin/qoi-next-research/build-verify22/yuv_tests_a64
# wide22 / gate22 独立统计
python3 -B research/qoi-next/round22-verify/scripts/recompute_wide.py
python3 -B research/qoi-next/round22-verify/scripts/recompute_gate.py
python3 -B research/qoi-next/round22-verify/scripts/recompute_gate_uncapped.py
# release22 校验
cd research/qoi-next/release22 && sha256sum -c SHA256SUMS.txt
```

**合规声明：** 本复核未修改任何被审计目录、被审计文件、`bin/data`、预注册或结果；未执行 `git add/commit/stage`；独立编译产物、临时脚本、官方源外的副本与日志仅位于授权范围 `research/qoi-next/round22-verify/` 与 ignored `bin/qoi-next-research/build-verify22/`。
