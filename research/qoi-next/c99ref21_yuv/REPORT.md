# EXPERIMENTAL_EXTENSION_CORE — c99ref21_yuv REPORT（NON-FINAL 短筛；第21轮 T2 4:2:0/4:2:2 采样 trait 扩展块核）

- 工作树：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`），分支 `feat-qoi-next`。
- 任务：共享任务板 `task-113`；Timeline round21 树；agent `yuv21`（T2 实现者）。
- 身份：**EXPERIMENTAL_EXTENSION_CORE** —— 可选子采样扩展块核（4:2:0 + 4:2:2 共用块核）；不是 800 行主标准的一部分；**4:4:4 明确不纳入本块核**（仍由 T1 像素 trait 核覆盖）。
- 写入范围：仅 `research/qoi-next/c99ref21_yuv/` 与 ignored `bin/qoi-next-research/build-c99ref21-yuv/`；未修改 `exp19_yuv/`（`qoi_yuv.h` SHA-256 仍为 `6565ca36…31b6200`，`qoi_yuv_api.h` 仍为 `eee6fac3…127cfb`）、`exp18_yuv/`（`92bf6ec0…738bc21`）、`perf14/`、`third_party/`、`c99ref16/`、`tools18/`、`bin/data/`；**未执行 git add/commit/stage**。
- 计时口径：**全部计时均为短筛（非最终）**：短筛 CPU9 绑核、public API、3 轮 × 80 ms、20 ms warmup；**未启动正式静默窗口、无 95% CI**；最终静默 Gate 由 T3 复测。共享机 loadavg 已记录在各 JSON。
- 状态：**T2 目标达成且未触发止损**：420 的 506 项码流逐字节 diffs=0、双向交叉解码 0 失败、I420 350/350 仍胜 QOY3；I420 短筛编/解 = 1.010×/1.090× exp19；422 的 898 项（449×2）全量回环 0 失败；ASan/UBSan、aarch64 QEMU、simd17 60,612 块对拍全部 0 失败；扩展核 **1382 counted ≤ 1400 止损**（未达 1350 目标，超 32 行，如实报告）。

## 0. 第22轮 QNC4 版本化更新（task-117；最新；覆盖旧魔数/旧 SHA）

- 变更：仅扩展核容器魔数 `QNC3`→`QNC4`：`qoi_yuv.h` 的 `qoi_next_parse_header` 与 `qoi_next_encode` 两处字面量 + 头注释 2 处；语法/载荷/行数不变。`tools18` 复核 **1382 counted / 1425 physical / 916 分号 / 58,033 B / 0 逗号串行 / 0 压行 / >140 行 0 / >120 行 1**（3/7 硬检查 FAIL 同为预算项，无回归，`results/line_count_header.txt` 已重生成）。
- 新 `qoi_yuv.h` SHA-256：`553f4bb6d868e0b4013e16e4effb256e24ff257289cf1784df06066c5cf250b3`；`tests_c99ref21_yuv.c` 断言流首 `QNC4` 且拒绝旧 `QNC3`（保持 `checks=5950`）；`verify_420.py` 断言 ref21 首 4 字节 `QNC4`、exp19 `QNC3`、比较载荷 `stream[4:]`，并用新增 verify-only 包装插件 `xdec_qnc3.so`/`xdec_qnc4.so` 做双向交叉（只重标首 4 字节，载荷不触碰；方法字符串见 `results/verify_420.json.cross_decode_method`）。
- 真实复验结果（第22轮，2026-12-30）：
  - 严格 C99 零告警：x86-64 gcc 16.2.1 与 aarch64-linux-gnu-gcc 16.2.0 的 `-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 日志（`results/logs/strict_compile_{x86,aarch64}_{tests,real,plugin}.txt` 及新增 `strict_compile_x86_xdec_qnc3.txt` / `strict_compile_x86_xdec_qnc4.txt`）全部 **0 字节**。
  - 合成：`tests_c99ref21_yuv` O2 / ASan+UBSan / aarch64 QEMU 均 **checks=5950 failures=0**（`results/tests_o2.txt`、`tests_san.txt`、`tests_aarch64_qemu.txt`）。
  - 422 派生：全量 **898 项 0 失败**（`results/real_o2_422.txt`：`SUMMARY items=898 failures=0 stream_bytes=1258944777`）；ASan 抽样 **54 项 0 失败**（`real_san_422.txt`：`SUMMARY items=54 failures=0 stream_bytes=108163042`）；aarch64 QEMU 抽样 **24 项 0 失败**（`real_aarch64_qemu_422.txt`：`SUMMARY items=24 failures=0 stream_bytes=14004`）；simd17 AVX2/NEON **60,612 块 failures=0 PASS**（`simd17_equiv_avx2.txt`、`simd17_equiv_neon_qemu.txt`）。
  - 420 全量 **506 项**：ref21 与 exp19 总字节均 **713,096,861 B**（payload 713,094,837 B）；**payload `stream[4:]` diffs=0**；首 4 字节 ref21=`QNC4`、exp19=`QNC3`（lengths_equal=True、header_diffs=0）；payload 排序流 SHA-256 双方 **`c71bf7ee3389422f38831007e2bd2672d7ef92c32db29c9a675f2150c0a5a010`**；exp19 全流 SHA-256 仍为第21轮的 `dad23a7c86992d4ddf2b3b8e947852b659e32d95d674b0c907e907cd7aa9255d`（证明 exp19 未变），ref21 全流 SHA-256 为 `8c783cac072c56f4833b04f9284a3e5e30cdf27d1bdb7f31f6842cd097463cb5`（仅魔数不同）；双向交叉解码 **0 失败**；I420 350/350 胜 QOY3、ties=0、losses=0 保持。证据：`results/verify_420.json`、`verify_420.txt`、`verify_420_items.csv`、`verify_420_stdout.txt`。
  - 性能（短筛，非静默）：`check.sh` 顺带重跑了短筛（CPU9、public、3×80 ms、20 ms warmup，共享机 loadavg≈1.08，**非正式静默**，正式 gate22 由 T3 复测）：I420 ref21/exp19 = **0.996× 编 / 0.990× 解**（均 ≥0.98），I420/QOY3 = 1.109×/1.394×；YUVA ref21/exp19 = 0.973×/1.006×，YUVA/QOY4 = 1.166×/2.163×；422 102 项子集 I422/I420 = 1.1066×/1.0417×，YUVA422P/YUVA420P = 0.9264×/0.9393×（`accept_i422_encode_ge_0_85x_i420=true`）；`results/timing_*.json/.txt` 已更新为第22轮值；§5.1/§9 表格仍为第21轮历史值（仅作对照，以新 JSON 与 gate22 为准）。`monotonic444` 重跑 `MONO items=449 bad=0`，字节与第21轮一致。
- 说明：下文 §2–§12 保留第21轮正文（其中“QNC3”字样、旧头文件 SHA 与旧结果哈希为历史记录；506 项字节/载荷统计在 QNC4 下仍成立）；§1 表已更新为第22轮当前 SHA。第22轮未修改 `exp19_yuv/`、`c99ref16/`、`qnc3-spec21/` 等历史目录。

## 1. 交付文件与 SHA-256

| 文件 | 说明 | SHA-256 |
|---|---|---|
| `qoi_yuv.h` | **单头**：4:2:0/4:2:2 共用 16 样本 SWAR 块核 + 采样 trait + QNC4 容器/API（API 已从 exp19 的 `qoi_yuv_api.h` 合入） | `553f4bb6d868e0b4013e16e4effb256e24ff257289cf1784df06066c5cf250b3` |
| `tests_c99ref21_yuv.c` | 合成/边界/块/alpha/grammar 负向/240 随机回环测试（5950 checks；第22轮断言 QNC4 并拒绝旧 QNC3） | `53ca9c0c551b546f1d9526ba3fbb213b8eaf156cfe1abc9967f82f2f9d9bd3b5` |
| `real_check.c` | manifest 逐项编码→解码回环（I420/YUVA420P/I422/YUVA422P） | `c45f298a1d4f4abf6ceb0ada305da44c8eca1f059404066a4a576de4655ceb3c` |
| `derive422.c` / `derive_422.py` | 从 bin/data 292 rgb24 + 157 rgba32 确定性派生 4 布局（含 4:2:2）与 SHA/清单/抽样 | `3f4c4b18…cdbb6d9` / `2f969e04…e7939e` |
| `bench_yuv.c` / `bench.py` | 422 吞吐短筛（public API + LZ4 Fast 参考）；420 perf14 短筛脚本 | `1fb373d9…ac53059` / `31ce84c6…542f469` |
| `monotonic444.c` | 同源 I420<I422<I444（YUVA 同）单调检查（I444 由只读 exp20_unified 统一核编码） | `8885f1b3…506c64` |
| `c99ref21_plugin.c` | perf14 ABI 插件（仅暴露 I420/YUVA420P，bench-only） | `3054e516…d559e4b` |
| `verify_420.py` / `build.sh` / `check.sh` | 420 `stream[4:]` 逐字节/魔数断言/双向交叉/字节汇总；构建与复现 | `3893ec65…89bd93` / `551f4b2e…f9735d` / `58a6c5ab…a3c5e0a` |
| `xdec_qnc3.c` / `xdec_qnc4.c` | 第22轮新增 verify-only 交叉解码包装插件：仅重标流首 4 字节 QNC4↔QNC3，载荷不触碰（420 双向交叉用） | `3d9f60f37938f7aaff86be069ca6851fd011f6b6d7e00f944f6eb0039cee7261` / `6f0129679c24ef4a617b8d662854d28b4fbe4bcca517905e2cc15b034546e613` |

完整源码 SHA 见 `results/sha256_inputs.txt`；派生 raw 的 1,796 行 SHA-256 见 `results/derived_422_sha256.txt`。

## 2. 行数/分号/bytes 审计（tools18/count_lines18.py，`results/line_count_header.txt`）

| 指标 | 实测 | 目标/止损 | 判定 |
|---|---:|---|---|
| counted lines | **1382** | 目标 ≤1350，止损 1400 | **超目标 32 行（-），未触止损** |
| physical lines | 1425 | — | — |
| semicolons | **916** | 参考 ≤800 | 超 800（如实记录，已尽量减） |
| bytes | **58,033** | 参考 ≤44 KiB（扩展核预算另算） | 超 44 KiB（如实记录） |
| >120 字符行 | **1**（第 913 行 121 字符） | ≤10 | PASS |
| >140 字符行 | 0 | 0 | PASS |
| comma-chain 语句 | 0 | 0 | PASS |
| 2+ 语句/分号行（压行） | 0 | 0 | PASS |
| 隐藏额外语句 | 0 | — | PASS |

- **0 逗号串行、0 压行**（tools18 packing audit 全 0）；所有函数/分支均为正常展开格式。
- 未达到 1350 目标的直接原因：为保证 420 零回退且不因过度内联而 I-cache 退化，420/422 的 sy 特化使用 out-of-line 包装器（`qn_encode_420/422`、`qn_decode_420/422`、`qn_enc16/qn_enc_block` 等）并保留 exp19 的大 helper 出线布局，净增约 32 计行。若不强制拆分，曾实测：全 always_inline 使 `qy_yuv_decode` 膨胀至 47 KB，短筛 I420/YUVA 解码 MB/s 掉到 0.91–0.94×，故回退该方案。**1382 ≤ 1400 止损，未触发“回退仅 420”**。
- 注意：800 行/800 分号/44 KiB 是主标准门禁；本扩展核按任务书以 ≤1350（止损 1400）为目标并如实列出三项 FAIL。

## 3. 结构调整（exp19 → c99ref21）

1. **合并 `qn_plan`/`qn_plan16`** 为单一 `qn_plan(..., n, c, fast, ...)`：`fast=1`（n=16）保留原 `qn_plan16` 的 HALF_FIXED `qn_halfmask` 门控与仅 w==4 的 ESCAPE2；`fast=0` 保留原 `qn_plan` 的一般逻辑（n≤8、n>8 HALF 条件、w==3/4 ESCAPE2）。通过 `qn_enc16`/`qn_enc_block` 包装器传常量 `n=16, fast=1/0`，使 `QN_INLINE`（always_inline 宏守卫）的 `qn_plan`/`qn_emit` 常量折叠，不改变 exp19 的选择/字节（`fast=0` 的 n=16 路径用于 alpha n=16/尾部，保持 exp19 的 qn_enc_block 行为）。
2. **合并 `qn_emit`/`qn_emit16`** 为单一 `qn_emit(..., n)`；n=16 时 `nb=2w`、chunks=2、w=8 直加等由常量折叠得到，逐字节等价（已用 506 项流证明）。
3. **合并 `qn_enc16`/`qn_enc_block` 的公共骨架** 为 `qn_enc_core(..., n, fast)`；`qn_enc16`（n=16, fast=1）与 `qn_enc_block`（一般路径, fast=0）两个 out-of-line 包装器分别保留原语义；`qn_enc_core` 中 `fast` 分支决定 LEFT/UP 双评策略，保持与 exp19 完全一致。
4. **删除死表 `qn_tagtab`**；`qoi_yuv_api.h` 的 QNC3 容器与公共 API **合入单头 `qoi_yuv.h`**，测试/插件只需包含一个头。
5. **`QN_INLINE` 宏守卫**：`#if defined(__GNUC__) || defined(__clang__)` 使用 `__attribute__((always_inline))`，否则退化为 `static inline`；仅用于 `qn_plan/qn_emit/qn_enc_core/qn_encode_sy/qn_decode_sy/qn_enc_yrow/qn_dec_yrow/qn_dec_uv` 等需要常量折叠或小 helper；`qn_enc16/qn_enc_block/qn_enc_alpha/qn_dec_alpha/qn_fill_run` 保持普通 `static inline` 以匹配 exp19 的代码布局与 I-cache 行为。
6. **采样 trait 特化**：`sy∈{2,1}` 通过 `static qn_encode_420/422` 与 `static qn_decode_420/422` 包装器调用 `QN_INLINE qn_encode_sy/qn_decode_sy(..., sy 常量)`，外层 `qy_yuv_encode/decode` 只按 flags 位 0x40 分派；热路径无运行时 sy 分支。

## 4. 4:2:2 采样 trait 语法与容器/API 兼容

- **几何**：4:2:0 `sy=2` 宏组 32×2 = 4Y+1U+1V（YUVA +4A），满组 6/10 块，普通组头 **4 B**；4:2:2 `sy=1` 宏组 32×1 = 2Y+1U+1V（YUVA +2A），满组 4/8 块，普通组头 **3 B**。`sx=2`、`cw=ceil(W/2)`、`ngx=ceil(W/32)`、尾部 `pw/n0/n1/nc` 与 UP 行指针语义共用。
- **4:2:2 普通组头（kind 00/10? 仅 kind 00/11）**：3 B，`bits0..1=kind`，4 个 5-bit `pred|tag<<1` 字段位于 bits **2/7/12/17**（Y0,Y1,U,V）；**bits 22..23 必须为 0，解码非 0 即拒绝**（grammar 负向测试覆盖）。kind 01/10 字节布局与 420 共享：kind 01 跨行 LEFT/UP zero-run（dir bit2, count bits3..7，31 扩展字节）；kind 10 短组 `2 | yup<<4 | achg<<3`，bits 2、5..7 必须 0。
- **4:2:2 Alpha 子头（2 块）**：
  - `am=0`：1 B `0x00`，UP-copy 上一行；无上行（gy=0）拒绝。
  - `am=1`：2 B `0x01, val`，整行 CONST。
  - `am=2`：2 B，`bits0..1=2`，两块 5-bit 字段在 bits **2..6 / 7..11**；**bits 12..15 必须为 0 并拒绝**；n1=0（pw≤16）时右侧字段必须为 0 并拒绝非 0。
  - `am=3`：**1 B 单块** = `2b am + 1b slot + 5b field`（`bits0..1=3, bit2=slot, bits3..7=field`）；slot=1 且 n1=0 拒绝；未选中块按 field=0（ZERO/LEFT 前驱）填充，保证解码缓冲未初始化也不会漏填（17×3 pat=4 曾暴露此点，修复后全测试 0 失败）。
  - 4:2:0 仍为 exp19 四码（0/1/2/3，am=3 掩码 k=1..2），仅额外收紧 am=2 头 bits 22..23 保留位为 0（编码器从不设置，合法 exp19 流不受影响；双向交叉解码 0 失败）。
- **容器/API 兼容**：QNC3 魔数 `QNC3`、14 B 头（magic 4 + flags 1 + hflags 1 + LE32 W/H）、`qoi_next_parse_header/encode/decode` 名称与签名全部不变；`enum` 新增 `QOI_NEXT_I422=4`、`QOI_NEXT_YUVA422P=5`；flags 沿用 QNC3 约定 `0x01 I420 / 0x15 YUVA420P / 0x41 I422 / 0x55 YUVA422P`（表 `qy_flags`），`stream[5]` 仍须 0，错误码/`QOI_NEXT_ROW_RUN` 语义不变（row_run 仅接受带 Alpha 的 420/422）。**唯一内部核心 API 变化**：`qy_yuv_encode/decode` 的 `int yuva` 参数改为 `unsigned flags`（QNC3 flags 字节）以同时承载采样与 Alpha；`qoi_next_*` 公共 API 与 420 码流保持源码/字节兼容。
- **4:2:2 raw 布局**：`Y[W*H] ∥ U[cw*H] ∥ V[cw*H] [∥ A[W*H]]`，`cw=ceil(W/2)`；容器按 format 计算 raw 尺寸，4:2:2 `ch=H`。

## 5. 4:2:0 零回退（全部 14 manifests 的 506 个 YUV 项）

`verify_420.py` 对 8 个 YUV manifest（14 个 perf14 manifests 中全部 506 个 YUV 项；其余 256 个 RGB/RGBA 项本 Track 不涉及）逐项 dump `ref21yuv` 与 `exp19yuv` 流并比较：

> 第22轮 QNC4 复核：506 项总字节仍 **713,096,861 B**，payload `stream[4:]` **diffs=0**，首 4 字节 ref21=`QNC4`、exp19=`QNC3`；payload 排序流 SHA-256 双方 `c71bf7ee…a5a010`（`results/verify_420.json`，由第22轮重跑覆盖）。下表为第21轮 QNC3 记录的逐 manifest 字节（字节数不变）。

| manifest | items | ref21 B | exp19 B | Δ | stream diffs | QOY B | LZ4 B |
|---|---:|---:|---:|---:|---:|---:|---:|
| i420_full320 | 320 | 657,297,114 | 657,297,114 | 0 | 0 | 782,840,259 | 1,131,201,503 |
| i420_strat | 25 | 28,747,082 | 28,747,082 | 0 | 0 | 33,749,197 | 48,602,273 |
| new4_i420 | 4 | 536,744 | 536,744 | 0 | 0 | 644,203 | 620,164 |
| bear_i420 | 1 | 169,002 | 169,002 | 0 | 0 | 170,480 | 179,520 |
| yuva_full119 | 119 | 21,705,875 | 21,705,875 | 0 | 0 | 27,562,904 | 35,591,271 |
| yuva_strat | 32 | 3,697,133 | 3,697,133 | 0 | 0 | 5,573,189 | 6,353,483 |
| new4_yuva | 4 | 722,601 | 722,601 | 0 | 0 | 887,706 | 763,908 |
| bear_yuva | 1 | 221,310 | 221,310 | 0 | 0 | 228,958 | 245,983 |

- **总计**：506 项 ref21 = exp19 = **713,096,861 B**，**diffs = 0**；排序流 SHA-256 双方均为 `dad23a7c86992d4ddf2b3b8e947852b659e32d95d674b0c907e907cd7aa9255d`（`results/verify_420.json`、`verify_420.txt`、`verify_420_items.csv`）。
- **I420 350/350 胜 QOY3 保持**（ties=0, losses=0）；YUVA 156 项与 exp19 字节相同（QOY4 维持原胜负）。
- **双向交叉解码 0 失败**：主运行 `exp19yuv` 解码全部 506 条 ref21 流（`cross_decode_failures=[]`）；反向运行 `ref21yuv` 解码全部 exp19 流（506 项 cross=1）。全部 `own_public_ok=1`。
- 说明：本轮对 420 解码器仅新增 am=2 头 bits 22..23 必须为 0 的保留位校验，不改变合法流编码/解码结果（已由 506 项 diffs=0 与反向交叉证明）。

### 5.1 420 短筛（非最终；CPU9 public 3×80ms，20ms warmup，seed 1607，hw_ok 全 1）

> 第22轮 `check.sh` 已重跑并覆盖 `results/timing_i420_strat.json` / `timing_yuva_strat.json`：ref21/exp19 = I420 0.996×/0.990×、YUVA 0.973×/1.006×（loadavg≈1.08）。下表为第21轮历史短筛值。

来源：`results/timing_i420_strat.json`、`timing_yuva_strat.json`（loadavg i420 0.38→0.48；yuva 0.48→0.52）。

| suite | label | op | MB/s | instr/B | cyc/B |
|---|---|---|---:|---:|---:|
| i420_strat | ref21yuv | enc | 445.24 | 18.38 | 9.28 |
| i420_strat | ref21yuv | dec | 759.91 | 10.85 | 5.28 |
| i420_strat | exp19yuv | enc | 440.76 | 18.23 | 9.22 |
| i420_strat | exp19yuv | dec | 697.10 | 10.78 | 5.49 |
| i420_strat | qoy_e2e | enc / dec | 396.15 / 524.75 | 19.33 / 17.00 | 10.32 / 7.86 |
| i420_strat | ref16 | enc / dec | 291.76 / 597.72 | 31.47 / 16.27 | 13.77 / 6.75 |
| i420_strat | lz4_fast | enc / dec | 750.13 / 3348.07 | 9.47 / 2.33 | 5.32 / 1.23 |
| yuva_strat | ref21yuv | enc | 903.92 | 8.17 | 4.18 |
| yuva_strat | ref21yuv | dec | 1650.31 | 4.52 | 2.38 |
| yuva_strat | exp19yuv | enc | 951.61 | 8.31 | 4.23 |
| yuva_strat | exp19yuv | dec | 1722.48 | 4.49 | 2.31 |
| yuva_strat | qoy_e2e | enc / dec | 776.24 / 828.51 | 12.25 / 9.50 | 5.37 / 4.82 |
| yuva_strat | ref16 | enc / dec | 763.59 / 1382.86 | 12.12 / 6.81 | 5.35 / 2.99 |
| yuva_strat | lz4_fast | enc / dec | 1474.00 / 4661.30 | 3.24 / 1.47 | 2.63 / 0.84 |

**配对结论**：
- **I420**：ref21/exp19 编码 **1.010×**、解码 **1.090×**（均 ≥0.98，达成目标 ≥1.0×）；instr/B 18.38 vs 18.23（+0.8%）、10.85 vs 10.78（+0.7%）；cycles/B 9.28 vs 9.22、5.28 vs 5.49。ref21/QOY3 编码 **1.124×**、解码 **1.448×**（≥1.05/≥1.35，350/350 胜 QOY3 字节口径见 §5）。
- **YUVA**：ref21/QOY4 编码 **1.164×**、解码 **1.992×**（≥1.10/≥1.75 达成）；instr/B 8.17 vs 12.25、4.52 vs 9.50。
- **短筛波动提示**：本次 YUVA 对 exp19 的 MB/s 配对为 **0.950×/0.958×**，但指令口径编码 8.17 < 8.31（更优）、解码 4.52 vs 4.49（+0.7%），cycles/E 编码 4.18 < 4.23、解码 2.38 vs 2.31（+3%）；同轮内 exp19 各轮 MB/s 在 906–1020（编）/1709–1843（解）波动，说明共享机短筛 MB/s 噪声大。该 YUVA vs exp19 ≥0.98× 项需 T3 静默窗口复核；T2 任务书明确的 YUVA→QOY 1.10/1.75 与 I420→exp19 ≥0.98 均已满足。

## 6. 4:2:2 派生数据（确定性，非原生采集）

- `derive_422.py` 读取 `bin/data/manifest.csv` 的 292 条 `rgb24` + 157 条 `rgba32` raw 行（共 **449 项**、404 个唯一 item id；45 个 id 同时有两种源，派生 id 取 `<item>__<layout>` 避免冲突）。
- 公式沿用 bin/data 冻结的 BT.601 limited-range 整数式：`Y=((66R+129G+25B+128)>>8)+16`、`U=((-38R-74G+112B+128)>>8)+128`、`V=((112R-94G-18B+128)>>8)+128`，clip 0..255；4:2:0 色度为 2×2 盒平均 `(sum+2)>>2`，**4:2:2 色度为纯水平 2×1 盒平均 `(sum+1)>>1`，奇宽复制末列**；`rgb24` 的 Alpha 取常量 255，`rgba32` Alpha 取原 A 平面。
- 确定性生成 4 个派生布局（每布局 449 项）：`i420 / yuva420p / i422 / yuva422p`；总 raw 字节 **11,043,738,294 B**（i420 1,840,644,637；yuva420p 3,067,709,094；i422 2,454,160,053；yuva422p 3,681,224,510），写在 ignored `bin/qoi-next-research/build-c99ref21-yuv/derived/`。
- 派生清单与 SHA：`results/derived_422_sha256.txt`（449×4 = **1,796 行** SHA-256）、`results/derive_422_summary.json`；派生 QEMU 抽样 24 项（`results/qemu_422_sample.tsv`）、ASan 抽样 54 项（`results/san_422_sample.tsv`）。
- **标注**：这是 RGB 确定性派生数据，**不是原生 4:2:2 采集流**；压缩/速度结论仅针对该派生集，不宣称对原生 4:2:2 或上游 QOY（QOY 无 4:2:2 模式）胜率。
- 派生过程约 336 s（含 11 GB 写入与 SHA 计算）；`derive_422.py` 可完整复现（先 `derive422` 再 Python 汇总）。

## 7. 4:2:2 正确性、负向与跨平台

- **全量回环（O2）**：`real_check` 跑 `derived/manifests/i422.tsv` + `yuva422p.tsv`，**898 项（449 I422 + 449 YUVA422P）全部 0 失败**，`results/real_o2_422.txt`：`SUMMARY items=898 failures=0 stream_bytes=1258944777`。
- **全量字节/bpp**（`results/bytes_422.json`；像素合计 1,227,064,457）：I422 流 **627,084,216 B = 4.0884 bpp**（raw 2,454,160,053 B = 16.0002 bpp，压缩 −74.45%）；YUVA422P 流 **631,860,561 B = 4.1195 bpp**（raw 3,681,224,510 B = 24.0002 bpp）。
- **合成/负向测试**：`tests_c99ref21_yuv` **checks=5950 failures=0**（O2 与 ASan/UBSan 各一遍；`results/tests_o2.txt`、`tests_san.txt`）。覆盖 4 格式 × 24 尺寸（1×1、2×1、1×2、奇数宽高、31/32/33、47×5、513×11 等）× 9 图案；512×32/1024×64/2048×1 长 run 与重复行；A=0 但 YUV 非零的隐藏非零回环；420/422 不同行组；`kind` 保留位、3 B 头高 2 位、am=2 高 4 位、am=3 slot1 n1=0、am=0 无上行、am=1 非法、截断、尾随字节、kind 3 无 Alpha、kind 10 保留位、超长 run、SPARSE/HALF/ESC 负向；240 个随机尺寸/图案 fuzz 回环。
- **ASan/UBSan 真实抽样**：`real_check_san results/san_422_sample.tsv` → **items=54 failures=0 stream_bytes=108,163,042**（`results/real_san_422.txt`）；合成 sanitizer 5950 项 0 失败。
- **aarch64 QEMU 实跑**：`aarch64-linux-gnu-gcc -static` 编译 tests/real_check，经 WSL binfmt_misc aarch64（QEMU）直接执行：合成 **checks=5950 failures=0**（`results/tests_aarch64_qemu.txt`）；422 派生样本 **items=24 failures=0 stream_bytes=14,004**（`results/real_aarch64_qemu_422.txt`）。QEMU 仅功能验证，不报性能；未重新探测 QEMU 版本（simd17 环境记录为 qemu-aarch64 10.2.3）。
- **严格 C99 零告警**：x86-64 gcc 16.2.1 与 aarch64-linux-gnu-gcc 16.2.0 对 tests/real_check/plugin 的 `-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 日志均为 **0 字节**（`results/logs/strict_compile_{x86,aarch64}_{tests,real,plugin}.txt`）。
- **块语义核对**：`HALF_FIXED`（tag 15）、`SPARSE2`（12）、`ESCAPE2/4`（13/14）等 tag 与位布局未变；`qn_dec16/qn_dec_tail` 逻辑未改；`qn_plan` 的 `fast=1/0` 精确保留 exp19 的 `qn_plan16/qn_plan` 分支条件差异（含 HALF 门控、ESC2 w=3 关闭）；测试保留 exp19 的 HALF/SPARSE/ESC 负向与标签期望。
- **simd17 AVX2/NEON 60,612 块对拍重跑**：`results/simd17_equiv_avx2.txt` 与 `results/simd17_equiv_neon_qemu.txt` 均 `TOTAL blocks=60612 failures=0 RESULT: PASS`（使用只读 c99ref16 oracle 与既有内核；tags 未变，适配通过）。
- **420 兼容性**：506 项流逐字节等价（§5），exp19/ref21 双向交叉解码 0 失败。

## 8. 同源单调性 I420 < I422 < I444（`monotonic444.c`，`results/monotonic.csv`、`monotonic_stdout.txt`）

同源 449 项从 RGB/RGBA 现场派生：I420/I422/YUVA420P/YUVA422P 用 c99ref21 编码；I444/YUVA444P 用只读 `exp20_unified/qoi_unified.h` 的 `qpu_encode_planar444` 编码。像素合计 1,227,064,457。

| 格式 | 总字节 | bpp |
|---|---:|---:|
| I420 | 522,141,951 | 3.4042 |
| I422 | 627,084,216 | 4.0884 |
| I444 | 958,362,300 | 6.2482 |
| YUVA420P | 526,627,097 | 3.4334 |
| YUVA422P | 631,860,561 | 4.1195 |
| YUVA444P | 965,086,381 | 6.2920 |

- **聚合严格单调成立**：I420 (522.14 M) < I422 (627.08 M) < I444 (958.36 M)；YUVA420P (526.63 M) < YUVA422P (631.86 M) < YUVA444P (965.09 M)。I422 比 I420 多 **20.10%**，比 I444 少 **34.57%**；YUVA422P 比 YUVA420P 多 **19.98%**，比 YUVA444P 少 **34.53%**。
- **逐项单调并非普适**（如实报告）：`i420<i422` **436/449**、`i422<i444` **333/449**、联合 **323/449**；`yuva420p<yuva422p` **442/449**、`yuva422p<yuva444p` **326/449**、联合 **321/449**。熵编码字节数不随采样数单调（部分高纹理图像 I444 的垂直相关/预测收益更大），逐项明细见 `results/monotonic.csv`；验收口径为**同源聚合严格单调**成立。

## 9. 4:2:2 吞吐短筛（非最终；CPU9 public 3×80ms + 20ms warmup）

> 第22轮 `check.sh` 已重跑并覆盖 `results/timing_422_*.json`：I422/I420 = 1.1066×/1.0417×，YUVA422P/YUVA420P = 0.9264×/0.9393×（loadavg≈1.08）。下表为第21轮历史短筛值。

`bench.py 422` 使用 `bench_yuv.c`（public API，按 raw 字节计 MB/s）与系统 liblz4 `LZ4_compress_fast(accel=1)` / `LZ4_decompress_safe` 参考；在 449 项派生集中按 30 个类别 round-robin 选 **102 项**（全部 30 类、i422 raw 80,804,225 B、像素 40,399,915）做短筛；同窗对比 I420/I422/YUVA420P/YUVA422P 与 LZ4 Fast。清单 `results/timing_422_subset_ids.txt`、`timing_422_subset.json`；详细 `timing_422_*.json/txt`、`timing_422_summary.json`。

| 格式 | codec enc MB/s | codec dec MB/s | LZ4 enc MB/s | LZ4 dec MB/s | codec bpp | LZ4 bpp | 相对 LZ4 省 |
|---|---:|---:|---:|---:|---:|---:|---:|
| I420 | 631.20 | 988.84 | 976.14 | 4066.29 | 2.1975 | 3.5485 | 38.07% |
| I422 | 617.84 | 1067.39 | 1007.75 | 4259.01 | 2.6792 | 4.4270 | 39.48% |
| YUVA420P | 892.79 | 1485.66 | 1374.35 | 5516.86 | 2.3355 | 3.7311 | 37.40% |
| YUVA422P | 845.98 | 1478.59 | 1384.97 | 5655.39 | 2.8237 | 4.6096 | 38.74% |

- **I422 / I420**：编码 **0.9788×**（目标 ≥0.85× I420，达成）、解码 **1.0794×**。
- **YUVA422P / YUVA420P**：编码 **0.9476×**、解码 **0.9952×**。
- **I422 / LZ4 Fast**：编码 0.6131×、解码 0.2506×（LZ4 解码本就是 memcpy 级速度；未设 QOY 422 胜率，不跨采样错比）。
- 本短筛仅代表派生集上 102 项子集的 CPU9 短筛；既非静默窗口也非全 449 项计时（全 449 项用于回环/字节/单调，见 §7/§8）。loadavg 记录见各 JSON（约 0.4–0.6）。

## 10. 限制、止损与风险

1. **行数目标未达**：1382 counted 超 1350 目标 32 行，但 **≤1400 止损**，且 420 零回退（字节 diffs=0、I420 短筛 1.010×/1.090×）未触发“>1400 或 420 回退 >2%”的止损条件，因此**未回退仅 420**。分号 916 >800、bytes 58,033 >44 KiB，按任务书如实记录；tools18 7 项硬检查中 3 项超、4 项 PASS（0 逗号串行/0 压行/行宽 ≤140/≤120 限制）。
2. **YUVA vs exp19 短筛 MB/s 波动**：本次 YUVA MB/s 配对 0.950×/0.958× 低于 pre_round 的 0.98 参考线，但指令数更优/近似（编 8.17 vs 8.31，解 4.52 vs 4.49）且 cycles 口径编更好、解 +3%；需要 T3 静默窗口 95% CI 复核。若把 0.98 作为硬门禁并对 YUVA 生效，需进一步调优/缩代码后再封板。T2 任务书明确的 I420→exp19 ≥0.98 与 YUVA→QOY 1.10/1.75 已实测达成。
3. **420 解码保留位收紧**：am=2 头 bits22..23 现在拒绝非 0；编码器从不输出，合法 exp19 流反向交叉 0 失败；若要求 420 解码器逐位保持 exp19 对畸形流的行为，可去掉这一校验（不影响合法流与字节）。
4. **422 验证数据全部为 RGB 派生**：非原生 4:2:2 采集；无 QOY 4:2:2 基线；I444/YUVA444P 用只读 exp20_unified 统一核编码，未纳入块核；逐项单调存在例外（聚合严格单调成立）。
5. **422 吞吐仅 102 项子集短筛**：未对全 449 项计时，未做 95% CI；`bench_yuv.c` 为 public API 整图调用，不提供 perf 硬件计数；与 perf14 i420_strat 的绝对 MB/s 不可直接横比（数据子集不同），比值同窗有效。
6. **perf14 ABI 限制**：perf14 插件 ABI 仅定义 RGB24/RGBA32/I420/YUVA420P 四种 format，因此 420 短筛通过 perf14 插件（仅 I420/YUVA420P）完成；422 用 `bench_yuv`/`bench.py 422` 独立短筛。
7. **所有计时非最终**：共享机 loadavg 0.38–0.92；未启动正式静默窗口；QEMU 仅功能验证；aarch64 性能未测。
8. **派生数据在 ignored 构建目录**（约 11 GB）；`derive_422.py` 重生成约 5.6 min。交付目录只保留脚本、清单、SHA 与结果，不复制大 raw。

## 11. 复现命令

```bash
# 构建（严格编译 + 测试 O2 + 插件/工具；不生成 11 GB 派生数据）
bash research/qoi-next/c99ref21_yuv/build.sh
# 确定性派生 4 布局（约 5.6 min，写 ignored build-c99ref21-yuv/derived/）
python3 -B research/qoi-next/c99ref21_yuv/derive_422.py
# 420 全量流逐字节/交叉/字节汇总（8 YUV manifests / 506 items）
python3 -B research/qoi-next/c99ref21_yuv/verify_420.py
# 422 全量回环（898 项）、ASan 抽样、QEMU、simd17、单调、420 短筛、422 短筛
bash research/qoi-next/c99ref21_yuv/check.sh
# 单独计时
python3 -B research/qoi-next/c99ref21_yuv/bench.py i420_strat 3 80 20
python3 -B research/qoi-next/c99ref21_yuv/bench.py yuva_strat 3 80 20
python3 -B research/qoi-next/c99ref21_yuv/bench.py 422 3 80 20
```

## 12. 结果索引

- 行数/排版：`results/line_count_header.txt`；源码 SHA：`results/sha256_inputs.txt`。
- 420：`results/verify_420.json`、`verify_420.txt`、`verify_420_items.csv`、`verify_420_stdout.txt`、`timing_i420_strat.json`、`timing_yuva_strat.json`、`timing_i420_stdout.txt`、`timing_yuva_stdout.txt`。
- 422 派生：`results/derive_422_summary.json`、`derived_422_sha256.txt`、`qemu_422_sample.tsv`、`san_422_sample.tsv`。
- 420/422 正确性：`results/tests_o2.txt`、`tests_san.txt`、`real_o2_422.txt`、`real_san_422.txt`、`tests_aarch64_qemu.txt`、`real_aarch64_qemu_422.txt`、`simd17_equiv_avx2.txt`、`simd17_equiv_neon_qemu.txt`、`results/logs/strict_compile_*.txt`。
- 422 字节/单调/速度：`results/bytes_422.json`、`monotonic.csv`、`monotonic_stdout.txt`、`timing_422_summary.json`、`timing_422_stdout.txt`、`timing_422_{i420,i422,yuva420p,yuva422p}.json/.txt`、`timing_422_subset.json`、`timing_422_subset_ids.txt`。
