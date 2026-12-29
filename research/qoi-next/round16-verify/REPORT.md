# 第16轮独立复核报告（verify16）

- 任务：task-96（Timeline `tree=tree-40048afbfdf1b8f5`，tasks=`verify16`）；工作树 `E:/Git/qoipp/.agents/worktrees/feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`），分支 `feat-qoi-next`。
- 写入范围：仅 `research/qoi-next/round16-verify/` 与 ignored `bin/qoi-next-research/build-verify16/`；未修改任何被审计文件；未 `git add`/`commit`/`stage`。
- 环境：WSL2 x86-64；gcc 16.2.1；aarch64-linux-gnu-gcc 16.2.0；QEMU 10.2.3（WSL binfmt_misc，解释器由内核持有）；Python 3（pypdf 7.4.2 装在 /tmp/verify16venv）；独立短筛选 CPU10（**非最终**，仅方向性）；评审时间 2026-12-30 01:33–02:00（Asia/Shanghai）。

## 0 结论

- **技术证据复核：PASS。** 独立重算的身份/计行/编译/QEMU、回环/负向/隐藏 RGB/ASan/UBSan、字节与计时、原型/宽集/端口关键数字、规范两页 PDF 与独立解码交叉，**均与实现者记录一致**；未发现实现者日志造假、功能 bug 或数据不符。独立探针全部 0 失败（见 §2）。
- **用户约束/硬门槛：FAIL（本轮交付不能宣称达标）。** 关键差距：① C99 参考实现在 8 个「布局×编/解」方向中仅 I420/YUVA 解码 2 个方向吞吐高于上游，其余 6 个方向低于上游（RGB/RGBA 编解码均低）；② 相对上一轮 `c99ref15`，I420 总流字节 **+6.837%**、RGBA **+2.907%**（吞吐确有数倍提升），不满足帕累托；③ 仅实现四布局，未达本轮 PLAN 的八布局 + NV12/NV12A 目标。详见 §6。
- 被审计报告本身（`c99ref16/REPORT.md`）对未达成项陈述**诚实**：明确写出 I420/YUVA 未编解双超、RGB/RGBA 低于上游、YUVA 112/119、仅四布局、计时非最终。未发现夸大；需要更新的是其「未做独立解码器交叉验证与 fuzz」一句在 spec16/本轮复核后已过时。

## 1 c99ref16 身份、计行、严格编译与 QEMU

- 文件：`research/qoi-next/c99ref16/qoi_next.h`，65,726 B；SHA-256 `b4ceaba4b61ee0a9597be3b9fbe6c68e636883d757fcb3e546572a56ff01f88f`（与 REPORT/BUILD 一致）。
- 计行：自写 `count_verify.py`（字符串/注释状态机）→ **724 counted**（≤800），按 marker 分模块 **33 / 162 / 265 / 213 / 51**（api/swar/rgb/yuv/container），与实现者一致；`wc -l`=771、`split("\n")` 得 772（末尾空串，非多一行内容）；REPORT 写「772 物理行」是后者口径，spec16 已解释。
- 严格编译：`gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 编译 `tests/test_qnc3.c`、`tests/real_check.c`、自写 `verify_qnc3.c`（4 布局 + 负向 + fuzz）均 **exit 0 / stderr 0 B**。
- 禁用物：`grep` 无 `__int128`/`__builtin`/`typeof`/`__attribute__`/`asm`；头文件只 include `<stddef.h> <stdint.h> <stdlib.h> <string.h>`。
- 可写静态：仅头实现的独立对象（`header_only.c`）`.data=0`、`.bss=0`、`.rodata=20`，仅有 `static const` 表（`qn_bl`、`qn_flags`；无 `data`/`bss` 符号）。`test_qnc3.c` 对象里的 `.data rng` 来自测试自身，不是头文件。
- aarch64：`aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -static` 编译 `test_qnc3.c` 与自写 harness 均 **exit 0 / stderr 0 B**；未定义符号仅 libc（`free/malloc/memcmp/memcpy/memset/printf/puts`），无 libgcc 辅助。动态 aarch64 二进制因 WSL 无 `/lib/ld-linux-aarch64.so.1` 无法直接运行（改用 `-static`，与 exp16_port 做法一致）。
- QEMU：静态 aarch64 `test_qnc3` 经 WSL binfmt 实际运行，**`synthetic cases=1296 failures=0 negative_failures=0`，exit 0**；从被测进程 `/proc/<pid>/exe` 复制解释器 `--version` 得 **qemu-aarch64 10.2.3**（复制件 SHA d8785ca8…0a8c）。自写 harness 在 QEMU 下 `VERIFY_QUICK=1` 跑 720 回环 + 11,253 负向 + 35,250 fuzz + 13 容忍流，**0 失败**。只作功能验证，未用 QEMU 测性能。
- 证据：`line_count_verify.txt`、`step1_compile.sh`、`step1b_qemu.sh`、`build-verify16/logs/*`。

## 2 独立正确性、负向、隐藏 RGB、ASan/UBSan

- 自写 harness：`verify_qnc3.c`（不基于实现者测试）。4 布局 × **46 尺寸**（1×1、1×2、2×1、1×7、1×65535、65535×1、65535×2、3×5、7×9、16×15/16×16、17×3、31×3、32×2、33×3、33×19、48×33、63×2、65×3、123×77、257×129、4096×2、5200×1、8192×2、13000×2、32×600、33×257、120×120、16×340 等）× **12 图样** = **2,208 例**。图样含：全零、全 255、**A=0 且隐藏 R/G/B 或 Y/U/V 随机**、行常量、长 LEFT/UP 游程、随机、低 2 bit、稀疏、渐变、alpha 分块、16×1/32×2 组常量、行对常量+隐藏 alpha。
- 每例独立断言：encode 返回 OK、头 `QNC3`+fmt+hflags=0+W/H、重复编码逐字节确定、decode(KEEP) 逐字节回环且描述符 W/H/format/colorspace=0/flags=0、decode(同 format) 回环、错误 out_format 拒绝、尾随字节拒绝、截断末字节拒绝、YUVA 的 `QOI_NEXT_ROW_RUN` 别名逐字节等价且非 YUVA 拒绝、flags=2 拒绝、colorspace 被忽略且流一致。**2,208/2,208 通过**（O2 与 ASan/UBSan 均通过）。
- 负向：**11,253 例**，全部返回非 0，且 `*out_pixels==NULL`、失败后描述符保持全零：自造非法头/载荷（magic、hflags、fmt、W/H=0 或 65536、size<14、RGB tag14/15、bit15、sub0/1/2/3、B2R cntg=0/FC/FD/FF/截断、run count0/UP 在 y0/超长、I420 pred-up 在 gy0、tag12 顺序、tag10/11 空位图/越界位、SP1 pos≥n、escape 截断/异常缺失、YUVA am0/am1/am2/am3 各非法、kind2 保留位/achg/yup 组合、kind3 在 I420、YUVA kind3 截断等）＋ 48 组有效流（4 布局 × 6 尺寸 × 2 图样）的**所有/抽样截断前缀**＋尾随＋API 空指针/非法参数。
- Fuzz：**35,250 次**（对 1×1/3×5/16×16/17×3/32×2/33×19 四布局有效流逐字节改 1 位/随机值、随机截断、随机载荷），ASan/UBSan 无崩溃、无泄漏、无 UB 报告；被接受的变异流也释放输出。
- ASan/UBSan：`-std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Werror`，`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`、`UBSAN_OPTIONS=halt_on_error=1` 跑完整 harness → **exit 0，0 失败**。
- 规范容忍流：13 条非最小编码（固定宽高位、SPARSE-SMALL 奇数高 nibble、非最短 RGB 16 零块、CONST13、RGBA 隐式 alpha、YUV ESCAPE 非最短、YUV n=0 字段、YUVA am=3 k=1/字段高位/掩码；另有 am=3 字段 ESCAPE 截断应拒绝）全部符合预期；与独立 Python 解码器逐字节一致（§5）。
- 实现者证据复核：`test_o2.txt`/`test_san.txt` 均为 `synthetic cases=1296 failures=0 negative_failures=0`；`real_bytes.csv` 762 行、SUM=**1,162,703,497**，与 14 个 manifest 的 `verify_*.json` 值完全一致；`real_o2_small.txt` 与 `real_san.txt` 各 116 行、SUM=**92,166,874**，无 `AddressSanitizer`/`runtime error`/`ERROR:` 标记，与四 strat + bear + new4 的字节和一致。
- 备注（低风险、非缺陷）：RGB n=16 的 `qn_store_group` 以 4×`qn_st32` 写回，每 12 B 组块最后一笔写 4 B，使最后一组在 raw 末尾之后多写 1 字节 0；它落在解码分配的 `raw+32` guard 内（多数组由下一笔覆盖），当前 API 内部分配故无越界/可见影响，ASan 全量无报错。若未来提供调用方缓冲解码接口需去掉此依赖。

## 3 字节与性能数字独立重算

- 独立构建：`g++ -O2 -std=c++14` 编 `perf_driver.cpp`；`gcc` 编 `qoi_c.so`、`qoy_e2e.so`（`-DP14_QOY_E2E=1`）、`qnc3_verify16.so`（本头文件）到 `build-verify16/`，**不使用 build-ref16 二进制**。对 14 个 manifest 逐一 `--samples 0` 重跑。
- 结果：**14 manifests / 762 items**，QNC3 总流 **1,162,703,497 B**，上游总流 **1,427,409,521 B**；逐项、逐 manifest、合计与他们的 `verify_*.json`、`bytes_summary.json/csv` 完全一致；`own_public_ok` 全 1。我自己的 `bytes_recompute.json` 记录 0 issue。

| manifest | items | QNC3 B | 上游 B | Δ% | 严格胜/项 |
|---|---:|---:|---:|---:|---:|
| i420_strat | 25 | 28,923,970 | 33,749,197 | −14.297 | 25/25 |
| i420_full320 | 320 | 661,237,201 | 782,840,259 | −15.534 | 320/320 |
| yuva_strat | 32 | 3,703,203 | 5,573,189 | −33.553 | 30/32 |
| yuva_full119 | 119 | 21,773,939 | 27,562,904 | −21.003 | 112/119 |
| bear_i420 | 1 | 169,039 | 170,480 | −0.845 | 1/1 |
| bear_yuva | 1 | 221,385 | 228,958 | −3.308 | 1/1 |
| new4_i420 | 4 | 543,596 | 644,203 | −15.617 | 4/4 |
| new4_yuva | 4 | 732,874 | 887,706 | −17.442 | 4/4 |
| rgb_strat | 12 | 52,609,167 | 67,372,146 | −21.913 | 12/12 |
| rgb_full59 | 59 | 346,103,237 | 445,288,855 | −22.274 | 59/59 |
| rgba_strat | 32 | 3,585,520 | 5,891,328 | −39.139 | 32/32 |
| rgba_full148 | 148 | 41,422,246 | 54,569,269 | −24.092 | 148/148 |
| bear_rgba | 1 | 265,089 | 287,187 | −7.695 | 1/1 |
| new4_rgba | 4 | 1,413,031 | 2,343,840 | −39.713 | 4/4 |

- YUVA full119 的 7 个非胜项与 REPORT 一致：r10a52 +608、r10a44 +351、r10a37 +263、r10a41 +144、real_icon_family +118、r10a42 +105、r10a33 +14；yuva_strat 2 项：real_icon_family +118、r10a42 +105。14 个 manifest 中 12 个全项严格胜；yuva_strat 30/32、yuva_full119 112/119。
- Manifest 完整性：对 762 行 manifest 的 `raw_path` 逐项核对存在、`raw_bytes`、布局字节公式（3WH/4WH/WH+2cwch/2WH+2cwch）与 `raw_sha256`，**0 错误**。
- 上游锚点：我用 `third_party` 插件同台重跑，得到 QOY3 i420_full320=782,840,259、QOY4 yuva_full119=27,562,904、QOI rgb_full59=445,288,855、QOI rgba_full148=54,569,269，与 round15 记录/实现者 base 完全一致；其余 10 个 manifest 的 base 也逐项一致。
- 计时一致性：从 ignored `build-ref16/run_time_*/raw_samples.csv` 对 4 个 suite × 2 标签 × 2 op 的 3 轮样本重算 median MB/s、instr/B、cyc/B、hw_ok、cpu，与 `timing_*.json`、`timing_summary.json/csv` **全部一致**（0 issue）；instr/B 为整数指令/字节，可复现。
- 我的独立短筛选（CPU10，public，3×80 ms，20 ms warmup，seed 1607；**非最终**；loadavg≈0.91）与实现者（CPU7）方向一致，instr/B 逐位相同：

| suite | op | their MB/s | my MB/s | upstream their/my | ratio their/my | instr/B |
|---|---|---:|---:|---:|---:|---:|
| i420_strat | enc | 273.40 | 259.80 | 373.87 / 344.28 | 0.731 / 0.755 | 31.47 |
| i420_strat | dec | 550.98 | 558.11 | 484.39 / 462.25 | 1.137 / 1.207 | 16.27 |
| yuva_strat | enc | 675.93 | 662.20 | 724.25 / 709.72 | 0.933 / 0.933 | 12.12 |
| yuva_strat | dec | 1214.84 | 1101.90 | 793.08 / 787.42 | 1.532 / 1.399 | 6.81 |
| rgb_strat | enc | 153.14 | 152.21 | 370.98 / 380.13 | 0.413 / 0.400 | 55.41 |
| rgb_strat | dec | 477.79 | 472.19 | 535.19 / 520.41 | 0.893 / 0.907 | 21.22 |
| rgba_strat | enc | 455.20 | 462.54 | 865.99 / 916.36 | 0.526 / 0.505 | 18.44 |
| rgba_strat | dec | 1276.54 | 1317.06 | 1463.01 / 1627.99 | 0.873 / 0.809 | 7.79 |

- 结论不变：I420/YUVA 解码吞吐高于上游；I420/YUVA 编码低于上游；RGB/RGBA 编解码均低于上游。计时均为短筛选，不是正式门槛。
- 相对 c99ref15（QNC2）字节（`c99ref15/REPORT.md` 记录的旧四 646 项总量；本轮未重跑 c99ref15）：i420_full320 618,922,107 → 661,237,201（**+42,315,094 / +6.837%**）；rgba_full148 40,251,951 → 41,422,246（**+1,170,295 / +2.907%**）；rgb_full59 373,122,995 → 346,103,237（−7.242%）；yuva_full119 21,851,087 → 21,773,939（−0.353%）。与任务描述「I420/RGBA 回退约 +6.8%/+2.9%」吻合。
- 相对 c99ref15 吞吐（`docs/qoi-next-validation-15.md` §gate15 静默窗口 ref15 数字 vs 本轮短筛选，**跨条件仅方向性**）：QNC3 约为 ref15 的 RGB 编/解 2.04×/4.46×、RGBA 2.77×/5.14×、I420 5.31×/6.77×、YUVA 8.22×/6.03×。因此「吞吐提升但 I420/RGBA 字节回退」成立。

## 4 原型/宽集/端口抽检

- **exp16_yuv**：从其 `verify_*.json` 的 per_item 独立重算：i420_full320 **320/320**，668,814,077 vs 782,840,259（−14.566%）；yuva_full119 **111/119**，22,226,143 vs 27,562,904（−19.362%）；i420_strat 25/25、29,234,170；yuva_strat 30/32、3,853,634。**我重新编译 `ex16_plugin.c` 并用自己的 driver 重跑** i420_strat/yuva_strat：字节 29,234,170 / 3,853,634、胜数 25 / 30，与记录逐字节一致。
- **exp16_rgb**：`bytes_final2.json` 重算：rgb_full59 **59/59**，347,514,651 vs 445,288,855（−21.957%）；rgba_full148 **148/148**，41,635,965 vs 54,569,269（−23.701%）；rgb_strat 12/12、52,871,010；rgba_strat 32/32、3,598,127。**我重新编译 final 插件并重跑** rgb_strat/rgba_strat：字节 52,871,010 / 3,598,127、胜数 12 / 32，完全一致。
- **wide16**：直接读 6 个 `results/raw/verify_*.tsv` 重算：**1,139 items / 6,972,106,253 raw B**；EX16 1,913,291,374 vs 上游 2,350,355,613 = **−437,064,239 B（−18.596%）**；**1,121 胜 / 0 平 / 18 负**；回环/编码/解码/转换标志全部为 1（**0 failures**）。逐布局：i420 400（396 胜，−14.423%）、rgb24 292（289 胜，−21.684%）、rgba32 157（157 胜，−21.539%）、yuva420p 157（149 胜，−14.439%）、nv12 118（116 胜，−16.820%）、nv12a 15（14 胜，−37.732%）；与 `wide_summary.json`/各 `wide_*.json` 完全一致。14 个 perf14 固定集按 wide raw 结果过滤后与 exp16 原型 JSON 的总量/胜数**14/14 全部一致**（含 i420_full320 320/320、yuva_full119 111/119、rgb_full59 59/59、rgba_full148 148/148）。另对 6 布局各随机 4 条 manifest raw 重算 sha256/大小，**24/24 通过**；`raw/verify_*.tsv` 哈希见 §9。NV12/NV12A 是转换到 I420/YUVA420P 的语义口径（报告已明确，不是原生 codec 支持）。
- **exp16_port**：从 `raw_samples_crc.csv` 重算 6 变体 × 2 op 的 median MB/s、instr/B、cyc/B，与 `timing_crc.json` 完全一致；从 `crc_ablation_summary.json` 的 end-to-end 值重算：解码 cycles 8.9718→6.7207 = **+25.091% of orig**（任务所述「约 25%」），编码 13.3468→10.8789 = **+18.490%**；解码 instr/B +2.486（+16.73%）、编码 instr/B +2.797（+10.98%），与 claims 一致。**独立严格编译并运行**：`proto_test.c` 在 x86-64 与 aarch64 均 `-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 零告警（aarch64 静态）；x86-64 与 QEMU aarch64 均 **`proto cases=160 real_probes=2 failures=0`**。`ex16_port_proto.h` 源码无 `__int128`/builtin（仅注释提及其缺席）。
- 原型/宽集/端口结果文件哈希见 §9；我重跑的插件产物在 `build-verify16/proto_runs/`。

## 5 规范与独立解码交叉

- 当前版本（01:45 更新后）`QNC3-spec.md` 20,755 B，SHA `8930bb44d485633cd083f638879bdfc4b2fa2cc95bcf4bda700d4f28183e1280`；PDF 511,683 B，SHA `8e63dfe755c517e46b800b12d9da9dd22ddb0bba0df5d8bb94566754fab1c25e`；print HTML SHA `a0801be4…c226`；`BUILD_INFO.json`/`validation.json` 与当前文件哈希一致（无陈旧哈希）。早前 01:32 版本 `am=3` 的 mask 措辞问题已被 01:45 版修正，现与代码/Python 一致。
- 页数：用 **pypdf 7.4.2** 独立打开 → **2 页**，每页 A4 594.96×841.92 pt；PDF 文本可抽取并含全部关键规则词（`QNC3`、`hflags=0`、`ZERO`…`ESCAPE3`、`CONST`、`0x3C`、`popcount`、`am=0..3`、`B2R`、`0x13`、`FC/FD`、`INDEX/DIFF/LUMA/RUN/FE/FF`、`h16`/`h24`、`cache`、`ERR_GRAMMAR/TRAILING`、`KEEP`、`QOI_NEXT_ROW_RUN`、`724`、头 SHA 哈希等；仅颜色变换符号因排版抽取被拆开，源码/实现一致）。未逐条复验 spec16 声称的 188/188 code span，见 §8 限制。
- 解码必需规则覆盖（对照头文件逐项核对）：§1 容器/四 raw 布局/错误码/out_format；§2 共享块 tag 0..15（fixed、SPARSE1/SMALL/8/2、YUV ESCAPE2/4/3、RGB CONST13、RGB 14/15 拒绝）、位图、短尾/高位、n=0 字段；§3 YUV 32×2 宏组、kind 0..3、LEFT/UP 基值、跨行游程、短组、A 子头 am=0..3（含 am=3 bits2..5 掩码、k 计数与 k=0 宽容边界、n=0 槽、am=2 保留位）；§4 RGB 16×1、颜色变换、prev/cache、kind 0..3、sub0/sub4、B2R 表、cache 更新汇总；§5 严格/宽容清单；§6 E 编码器选择。关键语义（cache 在游程只记末次、Y2 UP 需 gy>0、RGBA 隐式 alpha、am=3 k=0、B2R 过冲/cache note 一次）均与代码一致。
- 实现者独立交叉：`crosscheck_results.json` 结构核对：**826** 条编码流（RGB24 196、RGBA32 245、I420 162、YUVA420P 223）＋ **67** 条手写流（24 合法 + 43 非法）＝893，`errors=[]`、`ok=true`；统计含 tags 0..15/0..13、YUV kind 0..3、RGB sub 0/4、A 子头 am 0..3、B2R 六类 op、四种 run 方向、LEFT/UP 预测等覆盖；`crosscheck_ref.py`/`qnc3_decode.py`/结果哈希与 spec16 REPORT 一致。
- 我的独立交叉：用自写 harness 生成的 **240 条** C 编码流（4 布局 × 10 尺寸 × 6 图样）+ **13 条**容忍非规范流交给 `qnc3_decode.py`：**240/240 逐字节一致、13/13 接受/拒绝与 raw 一致**。另做 **18,892 例** C 解码器 vs Python 解码器差分（60 条编码流逐字节变异、截断、随机多字节变异）：**接受/拒绝、raw 字节数、FNV64 哈希全部一致，0 mismatch，0 错误码差异**（`diff_fuzz.txt`）。
- **规范与实现不一致（仅发现 1 处低严重性文字歧义）**：§1 写「头内 `size<4` 或 `<14`→`ERR_TRUNCATED`；`magic≠QNC3`→`ERR_MAGIC`」。实际 C 与 Python 都是先查 `size<4`，再查 magic（在 ≥4 B 时），再查 `size<14`；探针：`XXXX`（4 B）与 `XXXXX`（5 B）→ **MAGIC**，`QNC3`（4 B）→ TRUNCATED。即 4≤size≤13 且 magic 错时返回 MAGIC，按规范字面「<14→TRUNCATED」会期望 TRUNCATED。建议规范明确错误优先级；不影响合法流互操作与编码器输出。
- 另：头文件注释的 `cache` 游程更新、`A unchanged` 措辞、`reserved fields fail` 过强、`am=3 k(1..2)`、B2R 关闭挂起 RUN 的 1 字节代价偏差，均已被 spec16 REPORT/规范 §3/§4/§5/§6 记录并按实际行为说明；不是隐藏问题。

## 6 用户 7 条约束与每轮帕累托审计

| # | 约束（qoi-next-plan.md 顶部） | 现状 | 判定 |
|---|---|---|---|
| 1 | 以纯 C99 参考实现为开发核心，`third_party/` 上游为对比基准 | qoi_next.h 纯 ISO C99（x86-64/aarch64 严格编译零告警、无 u128/builtin/可写静态）；上游插件同台重跑锚点一致 | **PASS** |
| 2 | 每轮性能-压缩率权衡进步；相对上游与上一轮保持帕累托改进 | 相对上游：8 个方向仅 2 个吞吐高于上游；相对 c99ref15：I420 字节 +6.837%、RGBA +2.907%（吞吐确提升数倍），不满足帕累托 | **FAIL** |
| 3 | 算法无需兼容上游；KISS；核心 ≤800 行；spec ≤2 页 PDF | 724 counted（≤800）；spec 2 页 A4；格式较 QNC2 简化；无兼容性要求 | **PASS** |
| 4 | 核心目标：性能-压缩率在 C99 参考实现上均优于上游 | 压缩率：四布局总量均优于上游（14 个 manifest 中 12 个全项严格胜；yuva_strat 30/32、YUVA full119 112/119、7 项小超）；性能：仅 I420/YUVA 解码 2/8 方向优于上游，其余 6/8 低于上游（I420 编 0.731×、YUVA 编 0.933×、RGB 编/解 0.413×/0.893×、RGBA 编/解 0.526×/0.873×） | **FAIL** |
| 5 | 计划与当前方向不符时以实际改进方向为准；文档为初始参考 | 已记录从 QNC2 转向 QNC3（round16 PLAN/agy 预讨论）；但本轮 PLAN 的 ref16「八布局+NV12」目标未达成 | 方向记录 **PASS**；范围 **FAIL/缺口** |
| 6 | 算法同时兼容 SIMT（CUDA）与 SIMD（AVX2、NEON） | 设计为字节对齐 16 样本块/宏组、SWAR；本轮**无** AVX2/NEON/CUDA 实现或基准 | **未验证**（设计层面合理） |
| 7 | 无 ARM 时可用 QEMU 验证 aarch64 编译运行，但不作性能参考 | 已用 QEMU 10.2.3 跑 1296 例与自写 harness；仅功能，未用于性能 | **PASS** |

- **布局缺口**：计划/ref16 目标是「八布局 + NV12」；c99ref16 实际仅 RGB24/RGBA32/I420/YUVA420P，fmt flags 仅 0x00/0x24/0x01/0x15，其余 `ERR_FLAGS`；I422/YUVA422P/I444/YUVA444P/NV12/NV12A 未实现。wide16 的 NV12/NV12A 只是原型侧转换到 I420/YUVA420P 的语义比较，不是参考实现原生支持。
- **迭代流程**：`round16/agy/pre_round16_*` 有迭代前讨论（gemini-4-neon-xhigh）；截至复核结束（02:00）`round16/agy/` 尚未出现迭代后交叉验收文件（post-consult 由 lead 负责，待补）。
- **相对 c99ref15 的吞吐**：见 §3，约 2.0–8.2×（跨条件），方向成立；但 I420/RGBA 字节回退使「帕累托」不成立。
- **总体约束判定：FAIL**（技术证据完整、无造假，但核心性能目标与上一轮帕累托、布局范围未达成；`c99ref16/REPORT.md` §6 已如实列出这些未达成项）。

## 7 发现的问题与严重性

1. **P1（硬门槛/约束）性能未双超上游**：6/8 方向低于上游；最差 RGB 编码 0.413×、RGBA 编码 0.526×；仅 I420/YUVA 解码 1.137×/1.532×（我的 CPU10 短筛 1.207×/1.399×，方向一致）。详见 §3。
2. **P1（约束）相对上一轮非帕累托**：I420 +6.837%、RGBA +2.907% 字节回退（相对 c99ref15 记录）；吞吐虽提升数倍，但按用户要求「某一项进步时另一项只允许很低程度回退/帕累托改进」不成立。
3. **P1（范围）四布局 vs 计划八布局 + NV12/NV12A**：c99ref16 未实现 I422/YUVA422P/I444/YUVA444P/NV12/NV12A；`desc.format`≥4 返回 `ERR_FLAGS`。
4. **P2（文档同步）**：`c99ref16/REPORT.md` §0/§6 写「未做独立解码器交叉验证与 fuzz 工具」，但随后 spec16 已做 826+24+43 交叉、本轮又做 240+13 与 18,892差分；最终总报告应引用这些，不能保留「无独立解码交叉」的旧表述；同时应把「技术证据 PASS」与「用户约束 FAIL」分开写，避免误读。
5. **P3（规范文字）错误码优先级歧义**：4≤size≤13 且 magic 错时 C/Python 返回 MAGIC，规范 §1 字面 `<14→TRUNCATED`；建议补充明确优先级。证据见 §5。
6. **P3（计行口径）**：REPORT 的 772 物理行是 `split("\n")` 含末尾空串；`wc -l` 为 771；counted 724 与模块数无争议。建议统一注明。
7. **P3（工作区卫生）**：存在 4 处声明写入范围外的未跟踪残留（非本轮复核者创建）：仓库根空文件 `1`（0 B，23:48:56）；`research/bin/qoi-next-research/build-ref16/logs/build.log`（276 B，01:03）；`research/research/qoi-next/c99ref16/results/line_count.txt`（0 B，01:03）；`research/qoi-next/c99ref15/__pycache__/count_lines.cpython-314.pyc`（01:58 之前）。应清理/忽略，避免随提交进入仓库。
8. **P3（实现备注）**：RGB n=16 SWAR 写回多写 1 字节、依赖解码分配的 `raw+32` guard（当前 API 内部分配，无越界）；若未来加入调用方缓冲接口需处理。
9. **说明（非问题）**：YUVA am=3 k=0 的「过接受」边界、B2R 代价估计少 1 字节（仅 E）、头注释若干过强表述，均已由 spec16 记录；参考编码器不产生 k=0，不影响参考码流互操作；本轮按「不修实现」仅列证据。
10. **说明**：未发现实现者伪造日志/结果或抄写不一致；`c99ref16` 的未达成项在自身 REPORT §6 已实说，`wide16`/`exp16_port`/`spec16` 的限制也明确标注「非最终/预研/功能验证」。

## 8 限制（本轮未做/不可外推）

- 未做正式静默窗口/最终门槛计时；§3 的 MB/s 仅 CPU10 短筛选（3×80 ms）与实现者 CPU7 短筛选；instr/B 是确定性的，但吞吐不可作为验收。
- 未重跑 `c99ref15` 的 646 实流与性能；其字节/吞吐基线取自 c99ref15 REPORT 与 validation-15 文档（ref15 gate15 静默窗口）；与 QNC3 短筛选为跨条件比较。
- 未重跑 exp16 原型的 i420_full320/yuva_full119/rgb_full59/rgba_full148 全量；full 集数字来自其 per-item JSON 独立重算，strat 集已用重编插件实际重跑；wide16 全量 4 分钟 runner 未重跑，但已从 6 个原始结果 TSV 全量重算并抽样校验 raw sha（24/24）。
- 未全量核对 6.97 GB bin/data 所有 raw 的 sha（只抽 24 条；wide16 manifest_summary 声称全量 0 错误，未逐条复跑）；未验证 `alpha` 65 条（不在 wide16 范围）。
- 规范：pypdf 页数/文本/关键术语与哈希已独立核对；未逐条重做 188 code span、未做人工逐页目视排版审查（实现者 validation/render 记录仅参考）。未运行 spec16 的 crosscheck 脚本（它写 build-spec16，超出本任务写入范围）；已用自写交叉与差分替代。
- 未做 SIMD（AVX2/NEON）/CUDA 实现或一致性；未测 Clang/MSVC/32 位/big-endian；QEMU 不等价于 ARM 硬件性能。
- 解码器正确性是测试/差分/规范对照证据，不是形式化证明；未穷举所有合法字节流组合。
- 未修改实现者任何文件，未对 `/tmp/verify16venv` 之外的系统作改动。

## 9 文件与哈希

**本轮复核产物（`research/qoi-next/round16-verify/`，另有 ignored `bin/qoi-next-research/build-verify16/` 的二进制/日志/venv）**

- 脚本/源码：`count_verify.py`、`verify_qnc3.c`、`cross_py.py`、`diff_fuzz.py`、`batch_decode.c`、`decode_cli.c`、`recompute_c99ref16.py`、`parse_my_timing.py`、`recompute_wide.py`、`recompute_port.py`、`inspect_*.py`、`pdf_check.py`、`pdf_terms.py`、`compute_regressions.py`、`header_only.c`、`step*.sh`、`hashes_audited.sh`。
- 结果/日志：`line_count_verify.txt`、`logs_verify_o2.txt`、`logs_verify_san.txt`、`logs_verify_a64_qemu_quick.txt`、`cross_python.txt`、`diff_fuzz.txt`、`recompute_c99ref16.txt`、`bytes_recompute.json`、`my_timing.json`、`my_timing.txt`、`recompute_wide.txt`、`wide_recompute.json`、`recompute_port.txt`、`proto_test_a64_qemu.txt`、`c99ref15_delta.txt`、`hashes_audited.txt`、`FILES.sha256`。
- 复核产物哈希可用 `sha256sum research/qoi-next/round16-verify/FILES.sha256` 校验；`hashes_audited.txt` 含被审计关键文件哈希。

**关键被审计文件哈希（已独立重算）**

- `c99ref16/qoi_next.h` `b4ceaba4b61ee0a9597be3b9fbe6c68e636883d757fcb3e546572a56ff01f88f`；`c99ref16/REPORT.md` `e8c5308c…91c8`；`results/real_bytes.csv` `66408ebc…44de`；`results/timing_summary.json` `016c8d0c…e733`；`results/bytes_summary.json` `cb0c943e…b0c`。
- `qnc3-spec16/QNC3-spec.md` `8930bb44…1280`；`QNC3-spec.pdf` `8e63dfe7…1c25e`；`QNC3-spec.print.html` `a0801be4…c226`；`BUILD_INFO.json` `42d5a9b0…b47d`；`crosscheck_results.json` `6b4ce02c…9e7`；`validation.json` `4b9cedfe…96ae`；`qnc3_decode.py` `c06c8997…f6d6`；`crosscheck_ref.py` `5f91ff23…2107`。
- `exp16_yuv/results/verify_i420_full320.json` `3c6c71e1…c51b`；`verify_yuva_full119.json` `368b179a…af49`；`exp16_rgb/results/bytes_final2.json` `2f1fb1b3…50ee8`；`wide16/results/wide_summary.json` `399aaafa…14ae9`；`wide16/results/raw/verify_i420.tsv` `5d5b87f3…1e8e`、`verify_rgb24.tsv` `fde49478…aca6`、`verify_rgba32.tsv` `c05a5643…73f9`、`verify_yuva420p.tsv` `ea338e2e…0c07`、`verify_nv12.tsv` `d22e0983…8fa4`、`verify_nv12a.tsv` `d012152b…39a`；`exp16_port/results/crc_ablation_summary.json` `31120ac6…e390`；`timing_crc.json` `1af7d0f3…ccb4`；`qemu_version.txt` `578b04da…1d47`。

## 10 主要复跑命令

```sh
# 在 WSL 工作树根目录
bash research/qoi-next/round16-verify/step1_compile.sh      # SHA/行数未含；严格编译+符号+QEMU 见下
python3 -B research/qoi-next/round16-verify/count_verify.py research/qoi-next/c99ref16/qoi_next.h
bash research/qoi-next/round16-verify/step1b_qemu.sh         # 静态 aarch64 + QEMU
bash research/qoi-next/round16-verify/step2_harness.sh       # 2,208 回环 + 11,253 负向 + 35,250 fuzz + 13 容忍（O2）
bash research/qoi-next/round16-verify/step2b_san_qemu.sh     # 同上 ASan/UBSan + QEMU quick
bash research/qoi-next/round16-verify/step3_cross.sh         # 240/240 + 13/13 Python 交叉
bash research/qoi-next/round16-verify/step4_diff.sh          # 18,892 差分
bash research/qoi-next/round16-verify/step5_all_verify.sh    # 14 manifest 独立字节重算（约 2 分钟）
bash research/qoi-next/round16-verify/step6_time.sh          # CPU10 独立短筛选（非最终）
python3 -B research/qoi-next/round16-verify/parse_my_timing.py
python3 -B research/qoi-next/round16-verify/recompute_c99ref16.py
python3 -B research/qoi-next/round16-verify/recompute_wide.py
python3 -B research/qoi-next/round16-verify/recompute_port.py
bash research/qoi-next/round16-verify/step8_proto.sh         # 原型插件重编+strat 字节核对
bash research/qoi-next/round16-verify/step9_port.sh          # C99/QEMU 原型重跑
/tmp/verify16venv/bin/python -B research/qoi-next/round16-verify/pdf_check.py  # pypdf 2 页
```

复核者：verify16；task-96 状态：完成（本报告落盘后 complete）。
