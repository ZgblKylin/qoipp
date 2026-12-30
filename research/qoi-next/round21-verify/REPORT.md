# QOI Next 第21轮 T1/T2 独立复核报告（round21-verify）

- 复核者：agent `verify21`（独立复核，不参与 T1/T2 实现）；任务板 `task-115`；Timeline tree `tree-7b2472075ffc99a8`。
- 工作树：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`）；分支 `feat-qoi-next`。
- 写入范围：仅 `research/qoi-next/round21-verify/` 与 ignored `bin/qoi-next-research/build-verify21/`；未修改 T1/T2/T4 的目录与 `bin/data`，未执行 `git add/commit/stage`，未启动正式静默窗口。
- 复核时间：2026-12-30 17:07–17:30（Asia/Shanghai）。本报告所有计时均为**非最终短筛（无 95% CI）**，不构成封板 gate。
- 复核基准：`c99ref21_core`（qoi_unified.h 503 + qoi_unified_core.h 247）与 `c99ref21_yuv`（qoi_yuv.h 1382）；规范 `qp-spec21` 与 `qnc3-spec21` 在复核期间（17:22:32）生成最终 PDF，已纳入复核。

## 0. 结论摘要

| 项目 | 独立复核结论 |
|---|---|
| 身份/SHA/计行 | **PASS**：关键头 SHA 与报告一致；core 750/357/32,552 与 7/7 PASS 复算一致；yuv 1382/916/58,033、1 行 >120、0 逗号、0 压行复算一致；3 项硬检 FAIL（800/800/44KiB）与报告一致 |
| 严格 C99 编译 | **PASS**：x86-64 gcc 16.2.1 与 aarch64 gcc 16.2.0 独立 `-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 零告警（core/yuv 测试、real_check、derive422、monotonic444、插件） |
| 单测/QEMU | **PASS**：core x86 28,351/0、ASan+UBSan 28,351/0、aarch64 QEMU 28,351/0；yuv x86 5,950/0、ASan+UBSan 5,950/0、aarch64 QEMU 5,950/0；422 派生 QEMU 24 项/0 失败 |
| 字节等价/交叉解码 | **PASS**：core 256 项 diffs=0、504,117,674 B、双向交叉 0 失败；yuv 506 项 diffs=0、713,096,861 B、双向交叉 0 失败；QOY3 350/350 胜由逐项 CSV 复算一致 |
| 4:2:2 派生/回环 | **PASS**：来源 292 rgb24+157 rgba32=449（404 唯一 id）；公式/SHA/清单/抽样字节复算一致；全量 898 项回环 0 失败、1,258,944,777 B |
| 单调性 | **PASS**：独立全量重跑 `monotonic444` 与报告逐项一致；聚合 I420<I422<I444、YUVA420P<YUVA422P<YUVA444P 成立；逐项非全单调如实（436/333/323、442/326/321） |
| 性能声明 | **复算一致，非最终**：core/420/422/I444 所有报告数字可由原始样本复算；独立 CPU10 短筛指令数/字节指令率与报告一致，MB/s 方向总体一致但噪声大；YUVA vs exp19 0.95×/0.958× 如实披露，未达 pre-round 0.98 线；422 在我方短筛中噪声大、首次运行出现大幅偏离，需静默复核 |
| 规范 | **PASS（复核时点）**：两份 PDF 均 2 页 A4（MediaBox 594.96×841.92）、最小字号 QP 8.63pt/QNC3 8.05pt、PDF/MD SHA 与 BUILD_INFO 一致；独立重跑两份 crosscheck 均 ok=true 且计数与交付 JSON 完全一致（各 10,500 fuzz） |
| 正式封板 | **FAIL / 未完成**：无 formal quiet-window gate/95% CI、无 `verify21`/`gate21`、未集成 `wide16` 1,006 项、未集成 c99ref；用户 7 条约束整体未闭合 |

**技术证据总体：PASS（有前提）；封板 gate：FAIL/未完成。** 未发现正确性、字节等价、计行或规范造假/夸大；发现若干必须向用户明示的取舍与口径问题（§6）。

## 1. 身份、计行、编译与平台

### 1.1 SHA-256 独立重算（`sha256sum`）

| 文件 | 独立重算 SHA-256（前 16 位/完整） | 报告声明 | 判定 |
|---|---|---|---|
| `c99ref21_core/qoi_unified.h` | `b4933bdc24a73e71baed0b68a8f722fe75281a287ea9e5399c4c5b74844bcd3f` | 同 | PASS |
| `c99ref21_core/qoi_unified_core.h` | `a46cbe006f32d72173c02282c1fa67a15aef0ee64c5eaa4a3d73a0eb385d231c` | 同 | PASS |
| `c99ref21_yuv/qoi_yuv.h` | `7b226b677cf36720010e69f5dabf3383b211a169de6bdccda7b560b15458b426` | 同 | PASS |
| `exp19_rgb/qoi_plus.h`（基线） | `e6dc7c2772562679c0917b35c08516bcdee229f88d92d0f9e29cf35dc619048c` | 同 | PASS |
| `exp19_yuv/qoi_yuv.h`（基线） | `6565ca366241eeddb267df4a9928a3af6ccd95ae29ab7a4e372e0259831b6200` | 报告只给前/后缀（`6565ca36…31b6200`） | PASS |
| `exp19_yuv/qoi_yuv_api.h`（基线） | `eee6fac37d7d12d40475c73056b536aacd8e41ead49e7d2ada09a9863e127cfb` | 报告 `eee6fac3…127cfb` | PASS |

### 1.2 计行（独立运行 `research/qoi-next/tools18/count_lines18.py`）

| 文件 | counted | 分号 | bytes | >120 | >140 | 逗号串行 | 3+分号行 | tools18 |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| `c99ref21_core/qoi_unified.h` | 503 | 205 | 22,677 | 0 | 0 | 0 | 0 | 7/7 PASS |
| `c99ref21_core/qoi_unified_core.h` | 247 | 152 | 9,875 | 0 | 0 | 0 | 0 | 7/7 PASS |
| **core 合计** | **750** | **357** | **32,552** | 0 | 0 | 0 | 0 | **7/7 PASS** |
| `c99ref21_yuv/qoi_yuv.h` | **1,382** | **916** | **58,033** | 1（第 913 行 = 121 字符） | 0 | 0 | 0 | 4/7 PASS，3 FAIL（counted>800、分号>800、bytes>44KiB） |

- core 与报告 750/357/32,552、7 项 PASS 完全一致；扩展核与报告 1382/916/58,033、1 行 121 字符、0 逗号、0 压行完全一致。
- 扩展核 1382 > 1350 目标 **32 行**，但 ≤1400 止损线；超 800/800/44KiB 三项硬检如实 FAIL（扩展核定位为可选扩展，非主标准）。
- `count_lines18.py` 为静态词法检查，不展开宏；T1 报告中调用 8 次 include 的宏生成方式未计入宏展开后的代码量，符合既有口径。

### 1.3 独立编译与单测（自建目录 `bin/qoi-next-research/build-verify21/`）

```sh
# core
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I research/qoi-next/c99ref21_core \
    research/qoi-next/c99ref21_core/tests/tests_qpu.c -o bin/qoi-next-research/build-verify21/core_tests
bin/.../core_tests                       -> checks=28351 failures=0
bin/.../core_tests_san (ASan+UBSan)       -> checks=28351 failures=0
aarch64-linux-gnu-gcc -std=c99 -O2 -static ... -> QEMU_CPU=cortex-a76 tests_a64 -> checks=28351 failures=0
# yuv
gcc 同严格选项 tests_c99ref21_yuv.c / real_check.c / derive422.c / monotonic444.c / c99ref21_plugin.c -> 0 告警
bin/.../yuv_tests                        -> SUMMARY checks=5950 failures=0
bin/.../yuv_tests_san                    -> SUMMARY checks=5950 failures=0
aarch64-linux-gnu-gcc -static ... -> QEMU tests -> SUMMARY checks=5950 failures=0
```

| 项目 | 结果 |
|---|---|
| core x86-64 严格 C99 + O2 单测 | 28,351 checks / 0 failures |
| core ASan+UBSan（`-fno-sanitize-recover=all`） | 28,351 / 0 |
| core aarch64 严格 C99 + 静态二进制 binfmt QEMU（cortex-a76） | 28,351 / 0 |
| yuv x86-64 严格 C99 + O2 单测 | 5,950 / 0 |
| yuv ASan+UBSan | 5,950 / 0 |
| yuv aarch64 严格 C99 + 静态 QEMU | 5,950 / 0 |
| yuv `real_check` QEMU 422 抽样 | 24 项 / 0 失败 / 14,004 B（与报告一致） |

### 1.4 语言/可移植性静态检查

- `__int128`：两个头均无。
- `__builtin`：`c99ref21_yuv/qoi_yuv.h` 无（除 guarded `always_inline` 属性）；`c99ref21_core/qoi_unified.h` 使用 **`__builtin_expect`**，但位于 `#if defined(__GNUC__)` 守卫内，else 分支为 `#define QP_LIKELY(x) (x)`；`QP_FORCE_INLINE`/`QN_INLINE` 的 `always_inline` 同样有 `__GNUC__`（yuv 为 `__GNUC__ || __clang__`）守卫，非 GCC 退化为 `static inline`。**判定：可接受**；但严格字面“无 builtin”仅对 yuv 成立，core 有受守卫的 `__builtin_expect`（低严重性披露）。
- 可写静态状态：两个头均无；仅 `static const` 查表（yuv 的 `qn_wtab/qn_negvec/qn_ctz_tab/qn_halfmask/qy_flags`）与 static 函数；无全局可变缓冲、无静态缓存、无线程状态。
- 无 `pthread/stdatomic/__m256/arm_neon/strip` 实现（core 与 yuv 头内 grep 确认）；纯 C99 标量。

## 2. 正确性与字节等价

### 2.1 core RGB/RGBA 256 项（独立重编插件 + ctypes 逐字节对比）

自建 `qpu21.so`（c99ref21_core/qpu_plugin.c）与 `qoi_plus19.so`（exp19_rgb/qoi_plus_plugin.c），对 6 个 manifest 的 256 项逐项 encode/decode：

| manifest | items | 双侧流字节 | diffs | own decode 失败 | 双向交叉 decode 失败 |
|---|---:|---:|---:|---:|---:|
| rgb_full59 | 59 | 399,878,127 | 0 | 0 | 0 |
| rgb_strat | 12 | 57,400,706 | 0 | 0 | 0 |
| rgba_full148 | 148 | 41,389,261 | 0 | 0 | 0 |
| rgba_strat | 32 | 3,593,152 | 0 | 0 | 0 |
| bear_rgba | 1 | 245,956 | 0 | 0 | 0 |
| new4_rgba | 4 | 1,610,472 | 0 | 0 | 0 |
| **合计** | **256** | **504,117,674** | **0** | **0** | **0** |

- 原始输入 1,747,636,114 B；两侧合并 SHA-256 均为 `49b2fef010c5c129605d6abf281bd0087029c72ea081a059025f2245192cd28b`（按 `manifest/id` + 流拼接的自定义框）。
- 与 `c99ref21_core/results/byte_equal.json` 的 504,117,674 B、diffs=0 一致；`bytes_summary.json` 的 RGB 71/71 −10.803%、RGBA 184/185 −25.761% 与报告一致。

### 2.2 yuv 420 506 项（独立重编插件 + ctypes 逐字节对比）

自建 `ref21yuv.so` 与 `exp19yuv.so`，对 8 个 YUV manifest 逐项 encode 与双向 decode：

| manifest | items | ref21 字节 | diffs | own decode 失败 | 双向交叉 decode 失败 |
|---|---:|---:|---:|---:|---:|
| i420_full320 | 320 | 657,297,114 | 0 | 0 | 0 |
| i420_strat | 25 | 28,747,082 | 0 | 0 | 0 |
| new4_i420 | 4 | 536,744 | 0 | 0 | 0 |
| bear_i420 | 1 | 169,002 | 0 | 0 | 0 |
| yuva_full119 | 119 | 21,705,875 | 0 | 0 | 0 |
| yuva_strat | 32 | 3,697,133 | 0 | 0 | 0 |
| new4_yuva | 4 | 722,601 | 0 | 0 | 0 |
| bear_yuva | 1 | 221,310 | 0 | 0 | 0 |
| **合计** | **506** | **713,096,861** | **0** | **0** | **0** |

- I420 小计 686,749,942 B、YUVA 小计 26,346,919 B；与报告 `713,096,861 B` 一致。
- 由 `verify_420_items.csv` 独立复算：506 项 `ref21==exp19` 全成立；I420 350 项对 QOY3 350 胜/0 平/0 负，QOY3 总量 851,656,896 B；与 `verify_420.json` 一致。
- 报告中的 `stream_sha_ref21yuv == stream_sha_exp19yuv == dad23a7c…` 来自其 dump 文件命名框；本次独立对比用内存逐项比较，结论等价（diffs=0）。

### 2.3 422 派生数据、全量回环与 QEMU

- **来源**：`bin/data/manifest.csv` 中 `raw` 行且 layout∈{rgb24,rgba32} → **292 rgb24 + 157 rgba32 = 449 项**（404 个唯一 item_id）；与 `derive_422_summary.json`、报告一致。
- **公式**：独立阅读 `derive422.c/derive_422.py` 并核对报告：BT.601 limited-range 整数式 `Y=((66R+129G+25B+128)>>8)+16`、`U=((-38R-74G+112B+128)>>8)+128`、`V=((112R-94G-18B+128)>>8)+128`、clip 0..255；4:2:0 2×2 盒平均 `(sum+2)>>2`；4:2:2 纯水平 2×1 盒平均 `(sum+1)>>1`，奇宽复制末列；rgb24 Alpha=255，rgba32 Alpha 原样；422 的 ch=H。
- **清单/SHA**：`derived_422_sha256.txt` 共 **1,796 行**（449×4）；4 个派生布局各 449 项、磁盘文件大小与 manifest 汇总一致，无缺失；总 raw **11,043,738,294 B**（i420 1,840,644,637；yuva420p 3,067,709,094；i422 2,454,160,053；yuva422p 3,681,224,510）。
- **独立字节复算**：用 Python 按上述公式从源 RGB/RGBA 重算派生文件，对 8 个索引 × 2 布局（含奇宽 2058×833、1 项小图 128×128 等）抽样比对；修正本人复核脚本的 alpha 处理（rgb24→yuva 补 255、rgba32→i422 丢弃 A）后 **16/16 字节一致**、全部 SHA 与清单一致。首次不一致为复核脚本自身错误，非派生数据问题。
- **派生标注**：报告明确“RGB 确定性派生，非原生 4:2:2 采集”，无 QOY 4:2:2 基线，未做跨采样对比——属实。
- **全量回环（独立二进制 `real_check`）**：`i422.tsv` + `yuva422p.tsv` → **items=898 failures=0 stream_bytes=1,258,944,777**，与报告一致。
- **QEMU 抽样**：aarch64 静态 `real_check` 跑 `qemu_422_sample.tsv` → **items=24 failures=0 stream_bytes=14,004**，与报告一致。
- **字节/bpp**：由 `bytes_422.json` 复核：I422 627,084,216 B = 4.0884 bpp（raw 2,454,160,053 B = 16.0002 bpp）；YUVA422P 631,860,561 B = 4.1195 bpp（raw 3,681,224,510 B = 24.0002 bpp）；统一像素数 1,227,064,457；与报告一致。

### 2.4 单调性（独立全量重跑 `monotonic444`）

用自编 `monotonic444` 传入 `bin/qoi-next-research/build-c99ref21-yuv/derive_tasks.tsv`，输出至本人目录后与交付 `monotonic.csv` 对照：

| 指标 | 报告/交付 | 独立重跑 | 判定 |
|---|---:|---:|---|
| items / bad | 449 / 0 | 449 / 0 | PASS |
| I420 总量 | 522,141,951 | 522,141,951 | PASS |
| I422 总量 | 627,084,216 | 627,084,216 | PASS |
| I444 总量（只读 exp20_unified 统一核） | 958,362,300 | 958,362,300 | PASS |
| YUVA420P | 526,627,097 | 526,627,097 | PASS |
| YUVA422P | 631,860,561 | 631,860,561 | PASS |
| YUVA444P | 965,086,381 | 965,086,381 | PASS |
| 逐项 i420<i422 / i422<i444 / joint | 436 / 333 / 323 | 436 / 333 / 323 | PASS |
| 逐项 a420<a422 / a422<a444 / joint | 442 / 326 / 321 | 442 / 326 / 321 | PASS |

- bpp：I420 3.4042、I422 4.0884、I444 6.2482、YUVA420P 3.4334、YUVA422P 4.1195、YUVA444P 6.2920（独立从 CSV 复算一致）。
- I422 比 I420 多 +20.10%、比 I444 少 34.57%；YUVA422P 比 YUVA420P 多 +19.98%、比 YUVA444P 少 34.53%。**聚合严格单调成立，逐项非普适，报告已如实披露。**
- I444/YUVA444P 使用只读 `exp20_unified` 的 4:4:4 像素核编码，与 T1 核心字节无冲突；74 项真实上采样回环与视图一致性由 T1 `real_yuv444_summary.json` 记录（failures=0），本次未单独重跑该 74 项夹具（单测 28,351 项覆盖布局/视图/负向，独立通过）。

## 3. 性能声明复核

> 重要：所有计时均为短筛，**无 95% CI、未锁核独占**；下文的“独立短筛”为本人于 17:10–17:25 在共享主机 CPU10 上跑的同参数（public, 3×80ms, 20ms warmup, seed 1607）复核，host loadavg 约 1.0–1.7，波动明显，**不是封板 gate**。

### 3.1 core RGB/RGBA（从 `build-c99ref21-core/run_time/raw_*.csv` 原始样本重算）

| manifest | label | op | MB/s 中位 | instr/B | cyc/B | 与报告一致 |
|---|---|---|---:|---:|---:|---|
| rgb_strat | qoi_c | encode | 366.65 | 18.311 | 10.455 | 是 |
| rgb_strat | qoi_c | decode | 507.81 | 12.771 | 7.579 | 是 |
| rgb_strat | qoi_plus19 | encode | 392.96 | 16.683 | 9.392 | 是 |
| rgb_strat | qoi_plus19 | decode | 613.50 | 10.867 | 6.259 | 是 |
| rgb_strat | qpu21 | encode | 411.32 | 16.697 | 8.938 | 是 |
| rgb_strat | qpu21 | decode | 628.81 | 10.326 | 6.459 | 是 |
| rgba_strat | qoi_c | encode | 852.62 | 9.476 | 4.233 | 是 |
| rgba_strat | qoi_c | decode | 1,438.63 | 5.292 | 2.625 | 是 |
| rgba_strat | qoi_plus19 | encode | 1,605.13 | 4.147 | 2.225 | 是 |
| rgba_strat | qoi_plus19 | decode | 2,096.35 | 2.666 | 1.780 | 是 |
| rgba_strat | qpu21 | encode | 1,753.66 | 4.147 | 2.270 | 是 |
| rgba_strat | qpu21 | decode | 2,308.92 | 2.519 | 1.667 | 是 |

- 配对/中位比（独立重算）：RGB encode qpu21/QOI **1.122**、qpu21/exp19 **1.071**（中位比 1.047）；RGB decode qpu21/QOI **1.238**、qpu21/exp19 **1.018**（中位 1.025）；RGBA encode qpu21/QOI **1.987**（中位 2.057）、qpu21/exp19 **0.984**（中位 1.093）；RGBA decode qpu21/QOI **1.585**、qpu21/exp19 **1.101**。与报告 P4 表逐项一致。
- 报告称“30 排列/布局缺口”等由单测覆盖；独立单测 28,351/0 通过。

**独立 CPU10 短筛（本人，非最终）**：

| 项 | qpu21 instr/B | qpu21 MB/s | QOI MB/s | exp19 MB/s | 配对 qpu21/QOI | 配对 qpu21/exp19 |
|---|---:|---:|---:|---:|---:|---:|
| rgb_strat encode | 16.697 | 414.80 | 358.34 | 411.02 | 1.145 | 1.009 |
| rgb_strat decode | 10.326 | 625.55 | 507.05 | 614.47 | 1.216 | 1.033 |
| rgba_strat encode | 4.147 | 1,723.07 | 980.44 | 1,693.86 | 1.815 | 1.056 |
| rgba_strat decode | 2.519 | 2,159.13 | 1,552.86 | 2,133.97 | 1.391 | 1.012 |

- 指令数（instr/B）与报告/原始结果**逐位一致**（16.697/10.326/4.147/2.519），说明代码路径与编译产物一致，性能差异为 MB/s 噪声。
- 方向复核：RGB 编/解 vs QOI 与 vs exp19 均 >1.0×；RGBA 编码 vs QOI 1.815（>1.70）；RGBA 解码 vs exp19 1.012；但 RGBA 解码 vs QOI 在本次为 **1.391（<1.45 旧目标、<1.585 报告值）**——报告本身已说明 `≥exp19` 为纠偏口径；正式 gate 需独占实测。

### 3.2 yuv 420（`timing_i420_strat.json` / `timing_yuva_strat.json` 原始轮次重算）

| suite | label | enc MB/s | enc instr/B | enc cyc/B | dec MB/s | dec instr/B | dec cyc/B |
|---|---|---:|---:|---:|---:|---:|---:|
| i420_strat | ref21yuv | 445.24 | 18.376 | 9.277 | 759.91 | 10.851 | 5.281 |
| i420_strat | exp19yuv | 440.76 | 18.228 | 9.223 | 697.10 | 10.778 | 5.485 |
| i420_strat | qoy_e2e | 396.15 | 19.331 | 10.317 | 524.75 | 17.001 | 7.861 |
| i420_strat | ref16 | 291.76 | 31.471 | 13.770 | 597.72 | 16.270 | 6.749 |
| i420_strat | lz4_fast | 750.13 | 9.472 | 5.323 | 3,348.07 | 2.325 | 1.228 |
| yuva_strat | ref21yuv | 903.92 | 8.173 | 4.184 | 1,650.31 | 4.519 | 2.382 |
| yuva_strat | exp19yuv | 951.61 | 8.308 | 4.229 | 1,722.48 | 4.486 | 2.313 |
| yuva_strat | qoy_e2e | 776.24 | 12.251 | 5.370 | 828.51 | 9.504 | 4.824 |

- 独立重算比值：I420 ref21/exp19 的 **中位比** 1.010/1.090（配对按轮：1.0015/1.1169）；YUVA 中位比 0.9499/0.9581、按轮配对 0.9574/0.9581。**报告 §5.1 把前一组标为“配对 1.010/1.090”、把 YUVA 编码标“配对 0.950”，实际为“中位比”；按轮配对值为 1.0015/1.1169 与 0.9574/0.9581。** 数量级结论不变（I420 ≥0.98、YUVA <0.98），属轻微术语/口径不精确（低严重性），不构成夸大。
- 报告 §5.1 对 YUVA 对 exp19 的 **0.950×/0.958×**、instr/B 8.17 vs 8.31（更优）、decode 4.52 vs 4.49（+0.7%）均已如实列出并标注需静默复核。
- QOY3 口径：I420 ref21/QOY3 中位比 1.124/1.448、QOY 字节 350/350 胜由 CSV 复核；YUVA/QOY4 中位比 1.164/1.992（报告 1.164/1.992）一致。

**独立 CPU10 短筛（本人，非最终）**：

| suite | label | enc MB/s | enc instr/B | dec MB/s | dec instr/B |
|---|---|---:|---:|---:|---:|
| i420_strat | ref21yuv | 403.26 | 18.376 | 718.78 | 10.851 |
| i420_strat | exp19yuv | 411.38 | 18.228 | 759.94 | 10.778 |
| i420_strat | qoy_e2e | 365.49 | 19.331 | 451.99 | 17.001 |
| yuva_strat | ref21yuv | 908.44 | 8.173 | 1,684.92 | 4.519 |
| yuva_strat | exp19yuv | 909.11 | 8.308 | 1,675.89 | 4.486 |
| yuva_strat | qoy_e2e | 784.05 | 12.251 | 841.41 | 9.504 |

- 方向：I420 ref21/exp19 中位 0.980/0.946、按轮配对 1.083/0.955；YUVA 0.999/1.005、按轮 1.048/1.005。instr/B 与报告完全一致。**YUVA vs exp19 在我方短筛 ~1.0×，未复现 0.95× 回落**，但主机负载高（loadavg ≈1.0–1.45），只能说明噪声大、需正式静默窗口定论。
- I420 enc instr/B 18.376 vs 18.228（+0.81%，<2% 止损）；速度中位 1.010、配对 1.0015（≥0.98）；YUVA 短筛 0.95–0.958 <0.98（pre-round 曾写“420 速度 ≥0.98×”，T2 报告称该硬线仅针对 I420，YUVA 留待 T3）——须由 lead/用户明确口径（见 §6）。

### 3.3 422 短筛（`timing_422_*.json` 重算 + 独立重跑）

| 格式 | items | raw B | codec enc MB/s | codec dec MB/s | LZ4 enc MB/s | LZ4 dec MB/s | bpp（子集） | LZ4 bpp | 省 vs LZ4 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| I420 | 102 | 60,605,445 | 631.20 | 988.84 | 976.14 | 4,066.29 | 2.1975 | 3.5485 | 38.07% |
| I422 | 102 | 80,804,225 | 617.84 | 1,067.39 | 1,007.75 | 4,259.01 | 2.6792 | 4.4270 | 39.48% |
| YUVA420P | 102 | 101,005,360 | 892.79 | 1,485.66 | 1,374.35 | 5,516.86 | 2.3355 | 3.7311 | 37.40% |
| YUVA422P | 102 | 121,204,140 | 845.98 | 1,478.59 | 1,384.97 | 5,655.39 | 2.8237 | 4.6096 | 38.74% |

- 从 JSON 轮次复算完全一致（I420 enc rounds 631.195/651.365/603.581 等）；比值：I422/I420 enc **0.9788**、dec **1.0794**；YUVA422P/YUVA420P enc **0.9476**、dec **0.9952**；I422/LZ4 enc 0.6131、dec 0.2506；与 `timing_422_summary.json` 一致。
- **独立重跑**：自建同一 102 项子集（逐 id 与交付 `timing_422_subset_ids.txt` diff 相同，30 类、i422 raw 80,804,225 B）与 `bench_yuv`，CPU10 3×80ms：
  - 首次：I420 611.53/1,027.76、I422 **358.38/710.75**（I422/I420 enc 0.586、dec 0.692）、YUVA420P 744.19/1,200.27、YUVA422P 758.02/1,339.01；同轮 LZ4 I422 enc 574.87 vs I420 955.90。
  - 随后两次交替重跑：I422 enc 619.47/561.67 vs I420 497.39/562.92（≈0.998–1.245），dec 940.03/974.83 vs 967.36/927.44（0.972–1.051）。
  - 结论：**422 的短筛对主机状态高度敏感**（loadavg 1.0–1.45），首次大幅偏离不能作为代码回归证据，但也说明报告 §9 的 0.9788/1.0794、0.9476/0.9952 尚不够稳健；正式封板必须以静默窗口复核 I422/YUVA422P 相对 I420/YUVA420P 的吞吐。
- LZ4 仅作参考、不与 QOY 跨采样对比、422 无上游 QOY 基线——报告口径正确。

### 3.4 I444/YUVA444P（短筛）

- 原始 `yuv444_timing.json` 复核：I444（auto_cam00_f00，3840×2160，流 7,568,870 B）enc **387.88 MB/s / 19.398 instr/B / 10.095 cyc/B**；dec **511.05 MB/s / 13.038 instr/B / 7.533 cyc/B**（轮次 468.34/511.46/511.05）。
- YUVA444P（r14n05，2700×1800，流 3,511,067 B）enc **539.54 / 14.878 / 7.247**；dec **732.80 / 9.995 / 5.021**。
- `planar_ablation.json` 复核：I444 decode instr/B 15.539→13.038、cyc/B 9.00→7.45；YUVA444P decode 11.904→9.995、5.86→5.15；encode instr 不变（19.398/14.878）。报告 §4.2 的 I444 511.05 低于 550 参考线但已说明；旧/新消融 MB/s 范围（I444 decode 525–573、YUVA 743–796）与 JSON 一致。

## 4. 规范（qp-spec21 / qnc3-spec21，复核时点 2026-12-30 17:22–17:25）

两份规范在复核期间完成并归档（QNC3 最终 PDF 17:22:32；QP 最终 MD/PDF 更新于 17:25:00–17:25:04，随后 17:25:17–17:25:19 更新 REPORT.md/SHA256SUMS.txt；两目录均含 REPORT.md、validation.json、SHA256SUMS.txt）；当前目录与文件：

| 项目 | QP spec | QNC3 spec |
|---|---|---|
| PDF / MD | `qp-spec21/QP-spec.pdf` / `QP-spec.md` | `qnc3-spec21/QNC3-spec.pdf` / `QNC3-spec.md` |
| PDF 字节 | 460,831 | 557,096 |
| PDF SHA-256 | `3dbae3a97ae7092a049eed48310ba7de48fcb27180cb7e929bd179a65c1755bf` | `4bac0931c5eb2581fd8a62f673e69df89e14d64371256de028eee62dbae4e3ce` |
| MD SHA-256 | `a1e525cc7be4652f5d3af6e8acb05ec6d2becd0f85ef3c40f9438441d2e2bef5` | `229a2e67cef8c2d61ae0c35649a9569fbf87a014a249804bbb651e0273f1a52a` |
| 页数（独立解析 `/Type /Pages /Count` 与 `/Type /Page` 计数） | **2** | **2** |
| MediaBox（pt） | `0 0 594.95996 841.91998`（A4） | 同（A4） |
| 最小字体（解压内容流提取 `Tf`；规范 REPORT 自述正文/表格字号） | 8.63pt（自述正文 8.6pt/表格 7.4pt，均 ≥7.0） | 8.05pt（自述正文 7.6pt/表格 6.9pt，均 ≥6.8） |
| PDF/MD SHA 与 `BUILD_INFO.json` | 一致 | 一致（更新后 `pdf_pages=2`、`pdf_sha256=4bac…`） |
| 引用头 SHA | `b493…cd3f`/`a46c…231c`（与实际头一致） | `7b22…b426`（与实际头一致） |

- **瞬态记录**：17:22:1x 首次检查时 `qnc3-spec21` 的 `BUILD_INFO.json` 为 `pdf_pages: 3`、PDF SHA `c3e5d2f6…`（3 页）；约 17:22:32 被重生成并更新为 2 页/`4bac0931…`。QP 也在 17:22–17:25 更新过一版（初版 MD `60fa4685…`/PDF `99e21d28…` 458,778 B，终版 MD `a1e525cc…`/PDF `3dbae3a9…` 460,831 B，仍 2 页 A4）。当前独立解析确认两者均 2 页 A4、BUILD_INFO/REPORT/SHA256SUMS 与当前文件一致。最终状态 PASS；以当前归档为准，中间态记录保留。QP 的 crosscheck 脚本与结果（17:17:54）未随 MD 更新而改变，其引用头 SHA 仍与当前头一致；本次未逐条核对终版 MD 锚点与 crosscheck 的对应关系，仅复核当前 PDF/MD 哈希、页数、A4、字号及独立重跑 crosscheck 结果。
- **独立重跑 crosscheck**：将 `crosscheck_qp.py/qp_decode.py`、`crosscheck_qnc3.py/qnc3_decode.py` 复制到本人目录，指向自编 harness（由交付 harness 源码用严格选项重编，`-Wno-unused-function`）与自建 work 目录，重跑结果（`research/qoi-next/round21-verify/spec21_qp_results.json` / `spec21_qnc3_results.json`）：
  - **QP**：`ok=true`、errors=0；encode/decode/roundtrip 各 384；view encode/decode/pad 各 385；handcraft 19/46；fuzz 10,500（skipped 197、accept 738、reject 9,565）；op coverage RGB 9,350 / LUMA 5,721 / RUN 583 / WIDE_LUMA 893 / UP_RUN 137 / DIFF 688 / INDEX 1,373 / RGBA 7,189 / LUMA_A 3,100 / OP_A 16；与交付 `crosscheck_results.json` 逐字段一致。
  - **QNC3**：`ok=true`、errors=0；encode/decode/roundtrip 各 504；handcraft 108（valid 56）；fuzz 10,500（skipped 14、accept 765、reject 9,721）；格式覆盖 I420/YUVA420P/I422/YUVA422P 各 126；与交付 JSON 逐字段一致（该 JSON 在复核期间由 106/54 更新到 108/56，本人独立结果为 108/56）。
- **规范覆盖**：QP 覆盖 12B 容器、bool/维度边界、4 模型 Trait、10 算子、逻辑像素/视图契约、安全边界、`strip64` 明确未定义（model 仅 0/1，≥2 拒绝）、锚点向量、E/D 区分；QNC3 覆盖 14B 容器、4 profile、420/422 几何 Trait、4B/3B 组头、kind 01/10/11、A 子头 0/1/2/3、保留位、错误码/API、无独立 rowzero 算子（kind 10 行首补零，明确声明）、锚点向量。
- **其他交付物**：两目录均含 `REPORT.md`、`validation.json`、`SHA256SUMS.txt`（QP 17:25、QNC3 17:24–17:25 落盘）；其 `validate_pdf.py` 的三路（pypdf/PyMuPDF/原始 Count）校验在 Windows 侧执行、结果 `validation.json` 记录 passed=true；本次在 WSL 独立用原始 PDF 解析验证页数/A4/字号/哈希，并重跑 crosscheck，未重复运行其 pypdf/PyMuPDF 校验。
- **边界**：crosscheck 的 C harness 与 Python 解码器均为 T4 交付物；本人独立重编 harness、重跑脚本并核对参考头 SHA，但 Python 解码器并非第三方实现。鉴于其 10,500 fuzz + 手工向量 + 双解码覆盖，作为规范锚点证据可接受；不是与本轮无关的全新独立实现。

## 5. 用户 7 条约束与 E+ 定位审计

| # | 用户约束 | 本轮事实（独立复核） | 判定 |
|---|---|---|---|
| 1 | 纯 C99 参考、上游为基准 | core/yuv 均纯 C99 标量；x86-64 与 aarch64 严格 C99 零告警、ASan/UBSan、QEMU 全过；性能/压缩以上游 QOI/QOY3/QOY4 为基线；未集成 `c99ref`（仍为 research 原型） | **PASS（原型）；集成未完成** |
| 2 | 每轮权衡进步、相对上游/上轮帕累托 | RGB/RGBA 与 exp19 逐字节等价（diffs=0）；相对 QOI 字节 −10.80%/−25.76%；短筛核心≥exp19；但 RGB 对非合规 ref16 仍 +14.69%（未达软目标）、YUVA420P 对 exp19 短筛 0.95–0.958 <0.98、422 相对 I420 的吞吐因噪声未稳健复现；无静默 gate | **未证明 / FAIL（待 gate）** |
| 3 | 无需兼容上游、KISS、核心 ≤800 行、spec ≤2 页 PDF | core 750 counted ≤750/800、357 分号、32,552 B、tools18 7/7 PASS；扩展核 1,382 >1,350 目标（+32）但 ≤1,400 止损；扩展核 3 项硬检 FAIL（>800/>800/>44KiB）**如实报告**；两份 PDF 各 2 页 A4、字号达标 | **核心+规范 PASS；扩展核为超 800 的可选扩展（需明示接受）** |
| 4 | 核心目标：性能-压缩率优于上游 | RGB/RGBA、I420 有正面字节/短筛证据（I420 350/350 胜 QOY3）；YUVA 对 QOY4 沿用既有结果；4:4:4 无上游 YUV 基线、422 无 QOY 基线且仅派生数据；无静默 95% CI | **部分 / 未结项** |
| 5 | 方向不符以实际为准、文档可调整 | 4:4:4 统一 Trait 成立（2 头，750）；4:2:0/4:2:2 共用采样 Trait 已在 yuv 单头实现（`sy` 编译期特化、4B/3B 头、A 子头、flags 0x41/0x55），4:4:4 不纳入块核；但 4:2:2 仅 RGB 派生非原生产物、无原生 4:2:2 数据；`strip64`/独立 `rowzero` 未实现且规范明确未定义 | **方向 PASS；范围部分** |
| 6 | 兼容 SIMT(CUDA) 与 SIMD(AVX2/NEON) | 420/422 块核 AVX2/NEON 等价重跑 60,612 blocks failures=0（x86 与 QEMU NEON，均 PASS）；4:4:4 像素核无块内 SIMD；无 strip64/多线程/SIMT 实现，仅规范/报告声明边界 | **部分 / 未完成** |
| 7 | 无 ARM 设备用 QEMU 验证 aarch64 编译运行、不作性能参考 | core/yuv 均 aarch64 严格编译 + 静态二进制 QEMU 实跑全单测（28,351 与 5,950，0 失败）；422 QEMU 24 项 0 失败；QEMU 未用于性能 | **PASS** |

**E+ 定位结论**：主标准（QP/4:4:4）≤750 counted（≤800 硬限）、2 页 A4 规范成立；扩展核（QNC3/420+422）1,382 counted 超过 1,350 愿望线 32 行、且超 800/800/44KiB 三项硬检、仅以 ≤1,400 止损保留。**这不是隐藏的通过**：T2 报告已如实列出，本复核确认数字无误；但向用户对外表述必须明确“扩展核是可选的、超 800 行的研究/扩展组件”，不能宣称 E+ 整体满足 800 行约束。

## 6. 问题清单与严重性

| 级别 | 问题 | 证据/说明 |
|---|---|---|
| **High（阻断封板）** | 无正式静默窗口 gate、无 95% CI、无 `verify21`/`gate21`、未集成 `wide16` 1,006 项、未集成 c99ref | 目录不存在；所有计时为 3×80ms 短筛；无法给出最终性能判定 |
| **High（必须明示）** | 扩展核 1,382 counted 超 1,350 目标 32 行，且 counted/分号/bytes 三项 >800/800/44KiB；仅 ≤1,400 止损 | 独立 tools18 复算 1382/916/58,033；报告已如实披露；E+ 对外须定位为可选扩展 |
| **High（待定）** | YUVA420P vs exp19 短筛 0.950/0.958 < 0.98；pre-round 的“420 速度 ≥0.98×”若覆盖 YUVA 则未达标 | T2 JSON 复核；T2 报告称该硬线仅 I420；需 lead 明确口径并在静默 gate 复测 |
| Medium | 422 仅派生数据（非原生），无 QOY 4:2:2 基线；短筛仅 102 项子集、无 CI；独立重跑噪声大（首次 I422 0.586× I420，后续 1.0–1.25×） | 派生公式/回环/SHA 已验证；性能稳健性不足；不可宣称对原生 4:2:2 或上游胜率 |
| Medium | 4:4:4 核心无 SIMD/多线程/strip；`strip64` 在 QP/QNC3 规范中均明确未定义并拒绝；无独立 `rowzero`；`wide16` 未集成 | 约束 #6/#5 未闭合；报告已披露 |
| Medium | 4:2:2 的 I444/YUVA444P 单调性参照使用只读 `exp20_unified` 而非本轮核心；非独立统一编码路径 | 报告已说明；对 QPU 核无冲突，但属跨组件比较 |
| Low | T2 报告 §5.1 将“中位比”标注为“配对”（I420 1.010/1.090、YUVA enc 0.950）；真实按轮配对为 1.0015/1.1169 与 0.9574/0.9581 | 结论方向相同；已披露 YUVA<0.98；建议修正术语 |
| Low | core 使用受 `__GNUC__` 守卫的 `__builtin_expect`（有 else 回退），不是严格零 builtin；yuv 无 builtin | 守卫下可接受；不影响 C99 严格编译（gcc/clang 外回退） |
| Low | QNC3 PDF 在 17:22:1x 曾为 3 页（SHA `c3e5…`），约 17:22:32 重生成 2 页（`4bac…`） | 最终状态 2 页；BUILD_INFO 已同步；审计记录保留 |
| Low | 独立 CPU10 短筛中 RGBA decode vs QOI 1.391×（报告 1.585×、旧目标 >1.45×），但 vs exp19 1.012× | 主机 loadavg 1.0–1.7；说明短筛波动与“纠偏口径”合理性；静默 gate 需确认 |
| Low | `crosscheck` 夹具与 Python 解码器由 T4 自写；harness 在 `-Werror` 下因 unused function 需 `-Wno-unused-function` 才能重编 | 不影响规范锚点结论；建议清理未用函数以便严格编译 |

## 7. 未完成项（截至 17:25）

1. **T3 全量验证**：`research/qoi-next/verify21`、`gate21` 尚不存在；`wide16` 1,006 原生项（+133 NV12/NV12A）与 RGB256、新派生 444/422 全量未跑；无正式静默窗口（loadavg<0.3、锁核、≥7×120ms、95% CI）。
2. **集成**：尚未产生正式 `c99ref` 冻结参考头与公开文档；`docs/qoi-next-validation-21.md`/README 待 T5。
3. **strip64/rowzero/SIMT**：未实现（规范明确未定义），用户约束 #6 仍部分；若封板要满足“SIMD/SIMT 兼容”，需实现 64 行 strip 复位与多线程/CUDA 端口验证，或在用户侧明确收缩为“扩展块核 SIMD 等价 + 布局层 SIMD”口径。
4. **422 原生与性能**：无原生 4:2:2 数据、无上游 QOY 4:2:2 基线；422 的 102 项短筛未做全量 449 项计时、无 CI；需在静默窗口确认 I422/YUVA422P 0.85× I420 与 YUVA 422 不退化。
5. **YUVA420P vs exp19 ≥0.98 口径与实测**：待 T3 静默 gate 定案（若仍 <0.98，需调优或用户接受）。
6. **T4 规范报告**：已补齐（两目录 REPORT.md/validation.json/SHA256SUMS.txt，17:24–17:25 落盘）；本次已复核当前 PDF/MD、页数/字号/哈希与 crosscheck 重跑，未重复运行其 Windows pypdf/PyMuPDF 校验（属同一 T4 工具链，非第三方）。

## 8. 对第 22 轮封板的建议

1. **以正式静默 gate 作为唯一封板性能证据**：低负载独占、绑核、≥7×120ms、95% CI 下界；覆盖（a）RGB/RGBA vs QOI/exp19/ref16 参考；（b）I420/YUVA420P vs QOY3/QOY4 与 exp19（特别复核 YUVA ≥0.98）；（c）I444/YUVA444P 分层夹具；（d）I422/YUVA422P 的 449 项或确认子集，至少把 422/I420 与 YUVA422P/YUVA420P 的吞吐下界纳入门禁。
2. **封板前完成 T3 全量正确性**：`wide16` 1,006（+133 NV12/NV12A）、RGB256（diffs=0）、派生 I420/YUVA420P/I422/YUVA422P 全回环、ASan/UBSan、aarch64 QEMU、独立 Python 解码器 ≥10k fuzz；将本次独立 verify 的脚本/产物纳入 `round21-verify` 索引便于复跑。
3. **冻结参考与集成**：将 `c99ref21_core`（2 头）与 `c99ref21_yuv`（1 头）冻结为第 21 轮参考头（保留 SHA），在 `docs/qoi-next-validation-21.md` 明确 E+ 定位：QP 为主标准（750≤750/800、2 页规范），QNC3 为可选扩展（1382≤1400 止损但 >800/800/44KiB、仅派生 422 数据与 LZ4 参考），并让用户显式接受该取舍。
4. **YUVA 0.95× 问题先定口径再封板**：lead 需明确“420 零回退 ≥0.98×”是否覆盖 YUVA420P；若覆盖，先调优（或记录风险并由用户免除），否则不要用 I420 的 1.010× 代表整个 420；同时修正报告中“配对/中位”术语。
5. **SIMD/SIMT/strip 范围**：若本轮仍不实现 strip64/rowzero，建议在验收文档把约束 #6 明确记为“部分满足/延后到 22 轮”，不要以 60,612 块等价测试代表 4:4:4 核心 SIMD 或 SIMT 已完成。
6. **不要扩大声明**：继续禁止宣称 4:2:2/4:4:4 相对 QOY 的胜率、禁止把 LZ4 参考当上游基线、禁止把派生 422 数据描述为原生采集；规范 PDF/MD/SHA 保持同步，任何 MD 修改后重排并复核 2 页 A4 与字号。
7. **第 22 轮建议顺序**：T3 静默 gate + wide16/全量回环 → 修复/接受 YUVA 与 422 性能 → 集成与文档 → 最终三路复核（C99/Python/QEMU）→ 向用户交付并封板。

## 9. 复核产物与复现入口（本人目录）

- 复核报告：`research/qoi-next/round21-verify/REPORT.md`（本文件）。
- 规范独立重跑：`research/qoi-next/round21-verify/spec21_qp_results.json`、`spec21_qnc3_results.json`、`qp_cross.log`、`qnc3_cross.log`；复制脚本位于 `round21-verify/spec21_qp/`、`spec21_qnc3/`。
- 构建/复核脚本（ignored）：`bin/qoi-next-research/build-verify21/`：
  - `verify_build.sh`（严格 x86/aarch64 编译 + 单测 + QEMU）、`build_plugins.sh`（qpu21/qoi_plus19/qoi_c/exp19yuv/ref21yuv/ref16/qoy_e2e/lz4_fast/driver）、
  - `verify_bytes.py`（256+506 项逐字节/交叉解码）、`verify_derive.py`/`verify_derive2.py`（422 派生抽样复算）、`verify_422.sh`（898 项回环 + QEMU 24 项）、
  - `screen_core420.sh`/`analyze_screen.py`（独立 CPU10 短筛）、`make_subset.py`/`screen_422.sh`/`rerun_422.sh`（422 独立短筛）、`recompute_perf.py`/`recompute_perf2.py`/`recompute_mono.py`（原始结果复算）、`verify_last.sh`（ASan + 单调 + simd17）、`pdf_fonts.py`（PDF 字号）。
- 关键日志：`bin/qoi-next-research/build-verify21/logs/`（core_tests_o2/san/a64_qemu、yuv_tests_o2/san/a64_qemu、yuv_real_o2_422/yuv_real_a64_qemu_422、monotonic_mine 等）。
- 未改动任何 T1/T2/T4 交付目录；未执行 git 操作。