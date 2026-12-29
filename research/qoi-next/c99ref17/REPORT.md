# c99ref17 REPORT：QNC3 v1 正常格式化去重 + Step B 解码快路径 + Step C 编码优化

- 工作目录：E:\Git\qoipp\.agents\worktrees\feat-qoi-next（WSL /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next），分支 feat-qoi-next。
- 写入范围：仅 research/qoi-next/c99ref17/ 与 ignored bin/qoi-next-research/build-ref17/；未 git add/commit/stage。
- 最终头文件 SHA-256：**c35fe8b055968a3b61a3b4d8b551d1570ec43a31088d7eb191ee3732badf2262**（qoi_next.h，66502 B）。
- 状态：**未达正常格式化硬门禁（counted 1172 > 800；分号 945 > 850）；Stage 1 性能 8 项全部未达**。正确性/回环/ASan/UBSan/aarch64/QEMU 通过。Step A+B 已 762 项逐字节等价（已存快照），Step C 已实现但字节相对 c99ref16 回退 +1.405%。

## 0 结论摘要

1. **正常格式化**：counted **1172**（目标 ≤755，硬上限 800），物理 1189 行；>120 字符 **1** 行，最长 **126**；总分号 **945**（≤850 未达）；≥3 语句/分号行 **0**；模块：api_declarations 63 / swar_block_codec 269 / rgb_rgba 465 / yuv_planar 314 / container_api 61。**未达标**。
2. **Step A+B 字节等价**：在 Step C 前保存 `results/qoi_next_stageAB.h`（SHA-256 ff86e9fc660b55c9de272db92a3c9b114a08f08b1502d0064eb3bcb14040142a）。14 manifests（762 项）与 c99ref16 编码流逐字节比较 **diffs=0 / failures=0，总流 1,162,703,497 B**；同一 harness 对 ref17 解码回环 0 失败；合成 27 尺寸×12 图样×4 布局 **1296/1296**、负向 0 失败。
3. **Step C 字节**：14 manifests 合计 **1,179,037,082 B**，相对 c99ref16 **+1.405%**（+16,333,585 B），相对上游 **−17.400%**；逐项对上游严格更小 **698/762**，YUVA full 108/119、RGBA full 107/148（41 项超上游）。压缩率相对上一轮为回退，不满足帕累托。
4. **短筛选性能（非最终；CPU7，public，3 轮×80ms，20ms warmup，seed 1607）**：I420 编/解 31.06/15.13 instr/B（306.9/558.7 MB/s）；YUVA 11.90/5.98（756.4/1233.2）；RGB 43.36/22.29（224.2/460.8）；RGBA 13.03/7.94（750.5/1234.0）。相对 ref16：I420 编 31.47→31.06、解 16.27→15.13；YUVA 编 12.12→11.90、解 6.81→5.98；RGB 编 55.41→43.36、解 21.22→22.29；RGBA 编 18.44→13.03、解 7.79→7.94。
5. **正确性**：O2 合成 1296 例 0 失败；全量 762 项 O2 encode→decode 回环 0 失败（1,179,037,082 B）；ASan/UBSan 合成 1296 例 0 失败 + 真实抽样 116 项 0 失败（94,319,573 B）；x86-64 与 aarch64 严格 C99 编译 0 告警；aarch64 QEMU 合成 1296 例 0 失败。

## 1 文件与接口

- 核心：qoi_next.h（API/容器与 c99ref16 相同：parse_header/encode/decode；fmt RGB/RGBA/I420/YUVA420P；flags 0 与 YUVA ROW_RUN no-op）。
- 测试/脚本：tests/{test_qnc3.c,real_check.c,stream_cmp.c,ref16_wrap.c,ref17_wrap.c}、count_lines.py、build.sh、bench.py、qnc3_plugin.c、results/。
- 解码输出改为 malloc(raw)（不再 raw+32），解除 qn_store_group 末组多写 1B 依赖；RGB n==16 第 4 组末像素仅写 3B（dst[45..47]）。

## 2 正常格式化统计（count_lines.py）

```
qoi_next.h: 1172 counted lines (non-blank, non-comment), 1189 physical lines
  module api_declarations         63
  module swar_block_codec        269
  module rgb_rgba                465
  module yuv_planar              314
  module container_api            61
  line width: max=126, >120=1, >140=0
  semicolons: total=945; lines with >=3 semicolons=0
  check counted <= 800                         FAIL
  check counted <= 755 (target)                FAIL
  check >120ch lines <= 10                     PASS
  check max line <= 140                        PASS
  check semicolons <= 850                      FAIL
  check no line with >=3 statements/semicolons PASS
```

说明：已按 pre_round17 思路删除 pack_bits/get_bits、合并短块固定/escape 发射与读取到 pack8/unpack8（n<16 清零+memset 零填充）、统一 slot 调度（qn_row_slots）、合并 RGB 抽取/alpha 子头循环、压缩后处理（K&R 大括号、单语句控制流、声明合并、≤2 语句/行）。但正常格式化计数仍超预算 372 行、分号超 95；未用“单行 ≥3 语句”或其他规避检查的方式压行。下一步需要真正删减功能分支或进一步结构化合并（见 §8）。

## 3 Step A+B 字节等价证据

- 快照：results/qoi_next_stageAB.h（Step A+B 完成、Step C 前），SHA-256 `ff86e9fc660b55c9de272db92a3c9b114a08f08b1502d0064eb3bcb14040142a`（results/stageAB.sha256）。
- `tests/stream_cmp.c` + ref16_wrap/ref17_wrap：对每个 manifest 项同时用 c99ref16 与 ref17 编码，比较长度与 memcmp 全字节；随后用 ref17 解码该流与原 raw 比较。
- 结果：`results/ab_byte_cmp.txt` → `SUMMARY items=762 failures=0 diffs=0 stream_bytes=1162703497`。
- 合成：O2 `synthetic cases=1296 failures=0 negative_failures=0`。

## 4 Step B/C 改动清单

- **解码快路径（Step B）**：qn_decode_chan：tag 0 直接填 prev/UP、tag 9 SP1 两段直接填；fixed w≤4 合并单次 ld64、n==16 && !pred && w≤5 用 qn_negvec[6] 单乘法前缀和（QN_ADD8 防 w=5 跨字节进位）；qn_dec_yuv_block / qn_rgb_b1 入口 tag0 短路；qn_put_px 行内批量写；RGB B2R 解码用 uint32_t 像素与 qn_addpx；qn_store_group 用 qn_w32 读取并按通道写回，末像素 3B 修复。
- **YUV 编码（Step C）**：wtab 128B 替代 qn_bl；qn_count2 单乘双字计数；qn_plan n==16 免除法、按 w 限 escape 次数（w=3 只 ESC2；w=4 c>6 试 ESC2/3；w=5..6 c≥4 试 ESC3/4；w≥7 c≥4 只 ESC4；n<16 保持旧全试）；qn_enc_block 只加载 up 一次、wL==1 跳过 UP、|wL−wU|≥2 直接选小（差值≥2 不做双 plan），否则双评比较；YUV 短组/alpha 走 slot 统一。
- **RGB/RGBA 编码（Step C）**：cache 改 uint32_t[64] 单次比较；原地更新 + ≤16 项 undo 日志（uidx/uval，倒序回滚），B2R 运行期间去掉冗余 flush cache note；单轨门控：非 rq 先算 B1，仅 base_cost>22(RGB)/24(RGBA alpha-const)/18(RGBA alpha 变化) 才试 B2R；rq 内先建区域，rqlen≤20 直接提交跳过 B1，否则算 B1 再按 `rqc = rqlen + (rq_open?0:2) + (rqrun_next?1:0)`（修挂起 RUN 1B 代价）与 `base_cost+1` 比较；4 点预筛（像素 0/5/10/15 的 |cur-left|/|cur-up| SAD，`sadu*8 < sadl*9` 才提取/变换 UP）；n==16 非末组去除 qn_ldpx 边界判断（end=0）。
- **接口/边界**：解码单次 malloc raw（去掉 +32 依赖）；RGB 末组只写 3B；qn_enc_alpha/dec_alpha am=2/3 统一循环；am=3 k=0 过接受仍保留（Step D 范围内，未在本轮修）。
- **未做**：Step D（HALF_FIXED/稀疏组头/A 子头/am3 严格化），待 lead 从 exp17-grammar 合并。

## 5 压缩率（perf14 14 manifests；ref17 bytes / ref16 / 上游）

| manifest | items | ref17 B | ref16 B | Δ vs ref16 | Δ vs 上游 | 胜上游 | 输上游 |
|---|---:|---:|---:|---:|---:|---:|---:|
| i420_strat | 25 | 28,999,729 | 28,923,970 | +0.262% | −14.073% | 24 | 1 (hphoto01 +152) |
| i420_full320 | 320 | 662,356,955 | 661,237,201 | +0.169% | −15.391% | 319 | 1 |
| yuva_strat | 32 | 3,722,852 | 3,703,203 | +0.531% | −33.201% | 30 | 2 |
| yuva_full119 | 119 | 21,898,669 | 21,773,939 | +0.573% | −20.550% | 108 | 11 |
| bear_i420 | 1 | 170,145 | 169,039 | +0.654% | −0.197% | 1 | 0 |
| bear_yuva | 1 | 222,515 | 221,385 | +0.510% | −2.814% | 1 | 0 |
| bear_rgba | 1 | 274,825 | 265,089 | +3.673% | −4.305% | 1 | 0 |
| new4_i420 | 4 | 544,772 | 543,596 | +0.216% | −15.435% | 4 | 0 |
| new4_yuva | 4 | 734,522 | 732,874 | +0.225% | −17.256% | 4 | 0 |
| new4_rgba | 4 | 1,434,103 | 1,413,031 | +1.491% | −38.814% | 4 | 0 |
| rgb_strat | 12 | 54,461,178 | 52,609,167 | +3.520% | −19.164% | 11 | 1 |
| rgb_full59 | 59 | 357,563,930 | 346,103,237 | +3.311% | −19.701% | 58 | 1 |
| rgba_strat | 32 | 3,754,932 | 3,585,520 | +4.725% | −36.263% | 26 | 6 |
| rgba_full148 | 148 | 42,897,955 | 41,422,246 | +3.563% | −21.388% | 107 | 41 |
| **合计** | **762** | **1,179,037,082** | **1,162,703,497** | **+1.405%** | **−17.400%** | **698** | **64** |

相对 ref16 全项回退（YUVA/I420 +0.17~0.65%，RGB/RGBA +3.3~4.7%）；相对上游总量仍 −17.4%，但逐项 64 项超上游（RGBA 41、YUVA 11）。主要疑似原因：B2R 门控阈值/预筛/`+1` 松弛与 RUN 代价修正改变区域选择，且 escape 按 w 剪枝放弃部分 ESC2/ESC3 收益；未在剩余时间内调回，需下一轮以字节为约束重调阈值与 escape 条件。

## 6 性能（短筛选，NON-FINAL；CPU7，public，3 轮×80ms，20ms warmup，seed 1607）

| suite | op | ref17 instr/B | ref17 MB/s | ref16 instr/B | 上游 instr/B | 上游 MB/s | Stage1 目标 |
|---|---|---:|---:|---:|---:|---:|---:|
| i420_strat | enc | 31.06 | 306.86 | 31.47 | 19.33 (QOY3) | 388.55 | ≤16.5 |
| i420_strat | dec | 15.13 | 558.65 | 16.27 | 17.00 (QOY3) | 478.90 | ≤11.0 |
| yuva_strat | enc | 11.90 | 756.39 | 12.12 | 12.25 (QOY4) | 781.95 | ≤9.0 |
| yuva_strat | dec | 5.98 | 1233.22 | 6.81 | 9.50 (QOY4) | 808.89 | ≤4.8 |
| rgb_strat | enc | 43.36 | 224.19 | 55.41 | 18.31 (QOI) | 391.14 | ≤19.0 |
| rgb_strat | dec | 22.29 | 460.78 | 21.22 | 12.77 (QOI) | 526.39 | ≤14.0 |
| rgba_strat | enc | 13.03 | 750.50 | 18.44 | 9.48 (QOI) | 890.91 | ≤9.5 |
| rgba_strat | dec | 7.94 | 1233.97 | 7.79 | 5.29 (QOI) | 1439.55 | ≤5.5 |

全部 hw_ok=1；原始 JSON 在 results/timing_*.json。短筛非最终，不可作为 gate 验收。**8 个方向全部未过 Stage 1**；编码相对 ref16 有改善（RGB −12.05、RGBA −5.41、I420/YUVA 小幅），解码 I420/YUVA 改善但 RGB/RGBA 略回退（受流内容变化影响）。未在达到 Stage1 前跑静默窗口/排 PDF。

## 7 正确性与构建

- 严格编译：`gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 通过（tests/test_qnc3.c）；aarch64 `aarch64-linux-gnu-gcc` 动态与静态链接均零告警（logs/strict_a64*.txt）。
- QEMU：aarch64 static 二进制通过 binfmt 运行 `synthetic cases=1296 failures=0`。
- O2：合成 1296/0 失败、负向 0；real_check 14 manifests 762 项 0 失败，流 1,179,037,082 B（results/real_o2_full.txt）。
- ASan/UBSan：合成 1296/0；真实抽样 116 项（4 strat + bear + new4）0 失败，流 94,319,573 B。
- 构建日志/哈希：bin/qoi-next-research/build-ref17/build_sha256.txt、logs/build_run.log。

## 8 未达项、根因与下一步

1. **正常格式化 ≤800/≤850 分号（硬门禁）未达**：1172 counted / 945 分号。虽然已删 pack_bits/get_bits、统一短块 pack8/unpack8、合并 slot/extract/alpha 循环并做正常格式压缩，但完整四布局 + B2R 编解码 + 快速路径的语句量仍超预算；未使用 ≥3 语句/行或 >140 列规避。下一步建议：（a）进一步把 `qn_rgb_decode` B2R op 解析抽成表驱动小函数/复用 qn_addpx 与公共读码；（b）把 YUV encode 的 lz/uz/yconst 判定改为公共 slot 循环；（c）合并 RGB encode 的 pred/apred 与 B1 header 计算；（d）若仍超，按 pre_round 止损顺序删 YUV 非常用分支（例如 n<16 escape 全试改为单一 ESC）与冗余 helper（qn_fill_prev 的 RGB 16 样本专用模式、qn_eq_prev 的 3 通道 64-bit 模式）并重测字节/性能。目标需再减 ~380 行（含分号 95 个）。
2. **Stage 1 全部未达**：I420 编码仍 31 instr/B（双评/qn_plan 仍重），RGB 编码 43 instr/B（预筛/单轨后仍高于目标 2×），RGB/RGBA 解码未恢复；需按 pre_round §二继续优化：qn_plan 内联化与 n==16 专用路径、qn_enc_block 去剩余变量、RGB 编码减少 cache/undo 反复、解码 B1 的 tag0/SP1 已做但 qn_store_group/qn_extract 仍为主要成本；并由 lead 在静默窗口复测。
3. **字节回退**：相对 ref16 +1.405%（RGBA +3.56%、RGB +3.31%），相对上游仍有 64 项超；需按 manifest 定位 B2R 阈值/预筛/escape 剪枝影响，优先恢复 RGBA 全胜与 YUVA 119/119（届时合并 exp17-grammar）。
4. **范围**：仅四布局；Step D 未做；am=3 k=0 过接受保留；短筛选非最终。
5. **事故说明（重要）**：运行 `bench.py verify` 时因复制脚本的 `E` 路径未替换，误将 14 个 `verify_*.{json,csv}` 写入了只读的 `research/qoi-next/c99ref16/results/`，覆盖了其原名文件（c99ref16 其余文件未动）。已用 c99ref16 插件在 `bin/qoi-next-research/build-ref17/restore_c99ref16/` 重新生成原始内容（14 个 verify JSON/CSV，合计 1,162,703,497 B，与 c99ref16 REPORT 一致），请 lead 复核后将其拷回 c99ref16/results 恢复（本 agent 的写权限不允许再写 c99ref16）。c99ref17/results 中保留的是本次 ref17 的 verify 输出。

## 9 复现

```sh
bash research/qoi-next/c99ref17/build.sh        # 严格编译 + 合成 O2 + perf14 插件（count_lines 仍 FAIL，不阻断构建）
# ASan/UBSan：见 results/test_san.txt、real_san.txt（命令与 c99ref16 check.sh 一致）
python3 -B research/qoi-next/c99ref17/count_lines.py --functions
# Step A+B 字节等价（用 stageAB 快照替换当前头后编译 stream_cmp）
# Step C 字节：results/verify_*.json，汇总 results/bytes_summary.txt
python3 -B research/qoi-next/c99ref17/bench.py time research/qoi-next/perf14/manifests/i420_strat.tsv i420_strat 3 80 20
```
