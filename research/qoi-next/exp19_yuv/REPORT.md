# EXPERIMENTAL_OVER_BUDGET — exp19_yuv REPORT：qn_enc16 编译期 n==16 专路（Track 2）

- 工作树：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`），分支 `feat-qoi-next`。
- 任务：共享任务板 `task-107`；Timeline round19 树（当前活动树 `tree-9b4cd17f81663ca1`）；agent `exp19-yuv`。
- 写入范围：仅 `research/qoi-next/exp19_yuv/` 与 ignored `bin/qoi-next-research/build-exp19-yuv/`；**未修改** `exp18_yuv/`（`qoi_yuv.h` SHA-256 仍为 `92bf6ec0…738bc21`，与 exp18 REPORT 一致；`qoi_yuv_api.h` 仍为 `eee6fac3…127cfb`）、`exp18_rgb/`、`c99ref16/`、`perf14/`、`third_party/`、`tools18/`；未执行 git add/commit/stage。
- 状态：**本轮目标全部达成**（I420 编 18.23 instr/B ≤19.0 且 1.118× QOY3；I420 解 1.476×；YUVA 编 1.247× / 解 1.878×；I420 总字节 +0.285% ≤+0.5%，bear_i420 +0.076%，I420 350/350 胜 QOY3；合成 3820、ASan/UBSan、真实 506 项回环、exp18 交叉解码 762 项、aarch64 QEMU 全部 0 失败）。未启动正式静默窗口，全部计时为**短筛选（非最终）**。
- 标注：**EXPERIMENTAL_OVER_BUDGET** —— `qoi_yuv.h` core 1357 counted / 906 分号 / 52,780 B（+255 counted vs exp18），仍超 800 行预算；详见 §1。

## 1. 交付文件、SHA-256 与行数

| 文件 | 说明 | SHA-256 |
|---|---|---|
| `qoi_yuv.h` | YUV 快核（新增 `qn_halfmask`、`qn_plan16`、`qn_emit16`、`qn_enc16` 与满组 6 块分派） | `6565ca366241eeddb267df4a9928a3af6ccd95ae29ab7a4e372e0259831b6200` |
| `qoi_yuv_api.h` | QNC3 容器 + 公共 API 包装（与 exp18 逐字节相同复制） | `eee6fac37d7d12d40475c73056b536aacd8e41ead49e7d2ada09a9863e127cfb` |
| `tests_exp19_yuv.c` | 合成 + 负向 + 块级/A 子头/容器测试（3820 checks，仅注释改名） | `113f1fdffa9f22741efb215fd5e098a1957f33aacb0835acd39a50eda0962d5c` |
| `exp19_plugin.c` | perf14 插件（仅 I420/YUVA420P mask；默认 label `exp19yuv`） | `9449f93cadca9f89a177bb8d5c9b84d6c8c40c326917efb944b5ae42b6b13b9d` |
| `real_check.c` | manifest 逐项回环（YUV，仅注释改名） | `13a2ab43c131e3210aff9546a8e36be8f18d06d088f38d0ba32e67b898095f86` |
| `bench.py` / `verify_all.py` / `ablate_enc16.py` / `build.sh` / `check.sh` / `finalize.sh` | 短筛、14 manifests 逐项字节+交叉解码、字节消融、构建与复现 | 见 `results/sha256_inputs.txt` |

**行数（`tools18/count_lines18.py`，`results/line_count_core.txt`、`line_count_api.txt`）**：

| 文件 | counted | physical | semicolons | bytes | >120 行 | >140 行 | comma-chain | 2+ 语句/分号行 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `qoi_yuv.h`（exp19 core） | **1357** | 1393 | 906 | 52,780 | 0 | 0 | 0 | 0 |
| `qoi_yuv.h`（exp18 core，对照） | 1102 | 1134 | 742 | 43,870 | 0 | 0 | 0 | 0 |
| `qoi_yuv_api.h`（exp19） | 126 | 134 | 86 | 5,175 | 0 | 0 | 0 | 0 |
| 合计 Track2 core+API | **1483** | 1527 | 992 | 57,955 | 0 | 0 | 0 | 0 |

- **新增行数如实报告**：core counted **+255**（1102→1357），physical +259，分号 +164，字节 +8,910；未压行、未逗号串行（0 条顶层逗号语句、0 个 2+ 语句/分号行、最长行 120 字符）。新增主体为 `qn_halfmask`（5 计行）、`qn_plan16`（约 60 计行）、`qn_emit16`（约 130 计行）、`qn_enc16`（约 100 计行）与 `qy_yuv_encode` 满组分派（约 +14 计行）；原 `qn_plan`/`qn_emit`/`qn_enc_block` 保留给短尾/A 块未删。
- **超预算如实报告**：core 1357 counted / 906 分号 / 52,780 B，3 项 800/800/44KiB 门禁仍未过（属于第 18 轮已冻结的行数硬阻断；本轮按要求只做性能补证，不为凑行数删功能或压行）。`line_count_core.txt` 的 `RESULT: FAIL` 即此 3 项；其余 4 项排版审计全部 PASS。
- 语法：仍为小端主机 C99 标量实现，无 `__int128`/builtin/可写全局（仅 `static const` 只读表）；按任务书使用 GCC/Clang 的 `__attribute__((always_inline))` 于 `qn_plan16`/`qn_emit16`，已在 x86-64 gcc 16.2.1 与 aarch64-linux-gnu-gcc 16.2.0 的 `-std=c99 -Wall -Wextra -Wpedantic -Werror` 下 0 告警。

## 2. 本轮实现（对照 pre_round19_response §二）

1. **`qn_enc16` 编译期 n==16 专路**：在 `qy_yuv_encode` 的内部满宏组（`pw == 32 && rows == 2`，此时 6 个 YUV 块均 n==16）分派 `qn_enc16`，边缘尾块/短块继续走原 `qn_enc_block`（含 n==16 的尾组块）与 `qn_dec_tail` 对应的编码路径；`qn_enc16` 删除每块 4 次 `lomask/himask`、动态 `chunks`/`nb` 与 `n==16?` 分支，`best=2w`、`chunks=2`、`SPARSE8=2+c`、`ESC2/4=4/8+count_ge2`、`HALF=1+w0+w1` 全部常量化；`qn_plan16`/`qn_emit16` 标 `always_inline` 并入 `qn_enc16`（消除 out-of-line `qn_plan` 调用与 `QnBlk` 栈结构传递）；`qn_emit16` 对 `tag<=8 && w==8` 跳过 `qn_pack8` 直写 `qn_add8(d0,0x80…)`/`qn_add8(d1,0x80…)` 两 8B。`qn_enc16` 本身保留 `static inline`（非强制内联，6 个调用点由 GCC 决定；实测未触发 L1i 退化：I420 编 instr/B 23.79→18.23）。
2. **收紧双评（含一处按字节门禁的偏离，如实说明）**：
   - `wl == wu >= 5` 取消二次 `qn_plan16`，改非零计数 `c` 决胜（`cu < cl` 选 UP），`c` 传入 `plan16` 不再重算；`wl == wu <= 2` 维持原 `c` 决胜；`wl == wu == 3..4` **未**改为 `c` 决胜，保留原双评（因实测 18.23 instr/B 已 ≤19.0，无需触发条件项）。
   - **偏离**：`wl >= 5 && wu >= 5 && |wl-wu| == 1` 的双评曾按指示删除并实测（17.58 instr/B、I420 strat +0.407%、**bear_i420 +0.763%**），但 bear_i420 突破“相对 exp18 ≤+0.5%”门禁；因仍有 ~1.4 instr/B 余量，**恢复了该条件分支的双评**（只此一处），最终 18.23 instr/B、bear_i420 +0.076%。其余收紧均按指示保留。
3. **零损 HALF_FIXED 门控 + 轻剪 ESC2**：新增 9 项 `qn_halfmask[9]`（w=0..2 为 0x7F…、w=3..8 为 0x7F/7E/7C/78/70/60 × `QN_ONE`），`plan16` 用 `!(m0 & hm) || !(m1 & hm)` 预判 `1+w0+w1 < 2w`（已证明 w>=3 时严格等价于至少一半宽 ≤ w-2；w<3 时也逐例验证与原条件产出相同选择），跳过约 80% 块的两次 `qn_width_or`；**实测 HALF 强制全算 vs 门控字节差 = 0**（i420_strat/bear_i420/new4_i420 全部 0 B）。关闭 `w == 3` 的 ESC2 检测（仅 `w == 4 && c > 6` 仍试 ESC2，记录字节影响见 §4）。

## 3. 正确性与零语法漂移

- **严格编译 x86-64**：`gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 编译 tests/plugin 0 告警（`logs/strict_compile_x86.txt` 为空）；gcc 16.2.1。
- **严格编译 aarch64**：`aarch64-linux-gnu-gcc 16.2.0 -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 编译 tests（静态）与 plugin 均 0 告警（`logs/strict_compile_aarch64_tests.txt`、`…_plugin.txt` 均为 0 字节）。
- **合成（O2）**：`tests_exp19_yuv` **checks=3820 failures=0**（`results/tests_o2.txt`）。
- **ASan/UBSan**：`results/tests_san.txt` **checks=3820 failures=0**（leak 检测开启）；真实抽样 `real_san_yuv67` **items=67 failures=0**（34,093,872 B，exp19 编解码）、`real_san_rgb49` items=49 failures=0（ref16 代跑，未改动）；`results/check_final.txt`。
- **真实 manifest（O2）**：8 个 YUV manifest **506 项全回环 0 失败**，流 713,096,861 B（`results/real_o2_yuv.txt`）。
- **14 manifests / 762 项（perf14 public）**：`verify_all.py` 全部 `own_public_ok=1`，`failures=[]`，**762/762 通过**，`verify_final.txt` EXIT=0；同时加载 exp18yuv 插件对 **exp19 全部 506 条 YUV 码流做交叉解码**（`--cross-decoder exp18yuv --cross-labels exp19yuv`），**cross_decode_failures=[] → 100% 被 exp18_yuv 解码器解码，零语法漂移**（码流语法/解码器未改）。
- **aarch64 QEMU**：binfmt_misc aarch64 直接运行静态 aarch64 tests：`SUMMARY checks=3820 failures=0`（`results/tests_aarch64_qemu.txt`）。QEMU 只做功能验证。

## 4. 压缩率与字节门禁（perf14 public；`results/bytes_summary_exp19yuv.json`、`verify_all_items.csv`）

| manifest | items | exp19 B | exp18 B | Δ vs exp18 | ref16 B | QOY3/4 B | 胜/平/负 vs QOY |
|---|---:|---:|---:|---:|---:|---:|---|
| i420_full320 | 320 | 657,297,114 | 655,441,582 | +1,855,532 (+0.2831%) | 661,237,201 | 782,840,259 | **320/0/0** |
| i420_strat | 25 | 28,747,082 | 28,652,379 | +94,703 (+0.3305%) | 28,923,970 | 33,749,197 | **25/0/0** |
| new4_i420 | 4 | 536,744 | 535,261 | +1,483 (+0.2771%) | 543,596 | 644,203 | **4/0/0** |
| bear_i420 | 1 | 169,002 | 168,873 | +129 (+0.0764%) | 169,039 | 170,480 | **1/0/0**（余量 1,478 B / −0.867%） |
| **I420 合计** | 350 | 686,749,942 | 684,798,095 | **+1,951,847 (+0.2850%)** | 690,873,806 | 817,404,139 | **350/350** |
| yuva_full119 | 119 | 21,705,875 | 21,660,011 | +45,864 (+0.2117%) | 21,773,939 | 27,562,904 | 111/0/8（同 exp18） |
| yuva_strat | 32 | 3,697,133 | 3,693,466 | +3,667 (+0.0993%) | 3,703,203 | 5,573,189 | 28/0/4（同 exp18） |
| new4_yuva | 4 | 722,601 | 721,118 | +1,483 (+0.2056%) | 732,874 | 887,706 | 4/0/0 |
| bear_yuva | 1 | 221,310 | 221,181 | +129 (+0.0583%) | 221,385 | 228,958 | 1/0/0 |
| **YUVA 合计** | 156 | 26,346,919 | 26,295,776 | **+51,143 (+0.1945%)** | 26,431,401 | 34,252,757 | — |

- **验收**：I420 总字节 **+0.2850% ≤ +0.5%** ✓；**bear_i420 +0.0764% ≤ +0.5%** ✓（且仍胜 QOY3 1,478 B）；**I420 350/350 仍严格胜 QOY3** ✓；I420 350 项相对 ref16 −4,123,864 B（−0.5969%）。YUVA 相对 exp18 +0.1945%，胜率保持 111/119、28/32、4/4、1/1（未引入新败项）。
- **字节差分解（`ablate_enc16.py`，i420_strat / bear_i420 / new4_i420）**：最终差值完全由两项授权剪枝构成 —— 关闭 `w==3` ESC2：**+7,917 / +1 / +182 B**；`wl==wu>=5` 改 `c` 决胜：**+86,786 / +128 / +1,301 B**（合计恰为 +94,703 / +129 / +1,483）。`|wl-wu|==1` 双评恢复后字节与 exp18 一致（删去时曾 +21,878 / +1,159 / +410 B）；HALF 门控 0 B；`qn_enc16` 专路 0 B。
- YUV 506 项合计 713,096,861 B，较 ref16 717,305,207 B **−4,208,346 B（−0.5867%）**（exp18 为 −0.8659%）；14 manifests 全量 762 项相对 ref16 **−0.3619%**（exp18 为 −0.5342%），对上游全量 −18.8393%。

## 5. 性能短筛（**非最终**；CPU9 绑核、public API、3 轮 × 80 ms、20 ms warmup、seed 1607、`--hw-counters`）

环境：WSL x86-64，gcc 16.2.1，`-O2` 无 `-march=native`；**共享机 loadavg 1.87→1.96（I420）/ 1.96（YUVA）**；全部样本 `hw_ok=1`、cpu=9；`results/timing_i420_strat.json`、`timing_yuva_strat.json`、`timing_*_stdout.txt`。**短筛不可作最终验收。**

| suite | label | op | MB/s | instr/B | cyc/B | 配对 MB/s 倍率 vs QOY | hw_ok |
|---|---|---|---:|---:|---:|---:|---|
| i420_strat | exp19yuv | enc | **437.00** | **18.23** | **9.42** | **1.118×**（QOY3 390.81） | 1 |
| i420_strat | exp19yuv | dec | **717.39** | **10.78** | **5.40** | **1.476×**（QOY3 486.00） | 1 |
| i420_strat | ref16 | enc / dec | 288.12 / 588.89 | 31.47 / 16.27 | 13.58 / 6.81 | 0.737× / 1.212× | 1 |
| i420_strat | qoy_e2e | enc / dec | 390.81 / 486.00 | 19.33 / 17.00 | 10.26 / 7.75 | 1× | 1 |
| yuva_strat | exp19yuv | enc | **923.00** | **8.31** | **4.37** | **1.247×**（QOY4 740.46） | 1 |
| yuva_strat | exp19yuv | dec | **1582.18** | **4.49** | **2.58** | **1.878×**（QOY4 842.30） | 1 |
| yuva_strat | ref16 | enc / dec | 716.57 / 1287.19 | 12.12 / 6.81 | 5.72 / 3.19 | 0.968× / 1.528× | 1 |
| yuva_strat | qoy_e2e | enc / dec | 740.46 / 842.30 | 12.25 / 9.50 | 5.51 / 4.94 | 1× | 1 |

**对目标判定（短筛，实测）**：
- **I420 编码**：instr/B **18.23 ≤ 19.0** ✓（较 exp18 的 23.79 降 **5.56 instr/B，−23.4%**）；配对 MB/s **1.118× ≥ 1.05×** ✓；cycles/B 10.65→9.42（exp19 基线短筛于 loadavg 0.20，MB/s 372.51→437.00；最终值在 loadavg~1.9 下仍高于同轮 QOY3 1.118×）。→ **达标**。
- **I420 解码**：instr/B 10.78（≈ exp18 10.84/10.76，解码器未改，噪声内），配对 MB/s **1.476× ≥ 1.40×** ✓；cyc/B 5.40。→ **维持达标**。
- **YUVA 编码**：instr/B **8.31**（exp18 9.36），MB/s **1.247× ≥ 1.10×** ✓；cyc/B 4.37（exp18 4.59）。→ **维持达标**。
- **YUVA 解码**：instr/B **4.49**（不变），MB/s **1.878× ≥ 1.75×** ✓；cyc/B 2.58。→ **维持达标**。

## 6. 风险、剩余差距与复现

1. **行数硬阻断仍在**：core 1357 counted / 906 分号 / 52,780 B（较 exp18 +255 counted / +164 分号 / +8,910 B），+API 共 1483 counted / 992 分号 / 57,955 B，远超 800 行/800 分号/44 KiB 门禁；本轮未压行、未删短尾/解码器/测试功能。
2. **字节余量被本轮剪枝收窄**：I420 相对 exp18 +0.285%（+1.95 MB），相对 ref16 的领先从 −0.8659% 降到 −0.5867%；全量 762 项相对 ref16 从 −0.5342% 降到 −0.3619%（仍全部 I420 350/350 与 YUVA 111/119 胜率不变）。YUVA 111/119 缺口未补（同 exp18 的 8 项）。
3. **与 pre_round19 §二(2) 的一处偏离**：为满足 bear_i420 ≤+0.5% 门禁，恢复了 `wl>=5 && wu>=5 && |wl-wu|==1` 双评（该分支使 instr/B 17.58→18.23，仍 ≤19.0）；`wl==wu>=5` 的 `c` 决胜与关闭 `w==3` ESC2 均按指示保留；`wl==wu 3..4` 未改 `c` 决胜（未触发条件）。如需严格删该双评，需接受 bear_i420 +0.763% 或另寻补偿机制。
4. **计时非最终**：所有计时为 3×80 ms 短筛、非静默、共享机 loadavg≈1.9，无 95% CI；I420 解码比值在本次 loadavg 0.2–1.9 的多次短筛中于 1.34×–1.53× 波动（绝对值 instr/B 10.78 稳定），静默窗口需复测。
5. **语义边界**：小端主机；仅 I420/YUVA420P；行首 LEFT 前驱固定 0（rowzero，与 exp18 相同）；码流语法与 exp18_yuv 完全一致（无语法漂移）。

**复现命令**（worktree 根目录 WSL）：
```bash
bash research/qoi-next/exp19_yuv/build.sh                         # 严格编译 + 合成 3820 + 插件构建 + SHA/行数
bash research/qoi-next/exp19_yuv/check.sh                         # ASan/UBSan 合成 + 67+49 真实抽样 + 506 项 O2 回环
bash research/qoi-next/exp19_yuv/finalize.sh                      # check + verify_all + 两项短筛
python3 -B research/qoi-next/exp19_yuv/verify_all.py              # 14 manifests/762 项 + exp18 交叉解码
python3 -B research/qoi-next/exp19_yuv/bench.py i420_strat 3 80 20
python3 -B research/qoi-next/exp19_yuv/bench.py yuva_strat 3 80 20
python3 -B research/qoi-next/exp19_yuv/ablate_enc16.py            # 字节消融（ESC2 w3 / HALF 门控 / c 决胜 / 专路）
python3 -B research/qoi-next/tools18/count_lines18.py research/qoi-next/exp19_yuv/qoi_yuv.h
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -static -I research/qoi-next/exp19_yuv research/qoi-next/exp19_yuv/tests_exp19_yuv.c -o bin/qoi-next-research/build-exp19-yuv/tests_exp19_yuv_aarch64
bin/qoi-next-research/build-exp19-yuv/tests_exp19_yuv_aarch64   # binfmt_misc aarch64/QEMU
```

**结果索引**：`results/line_count_core.txt`、`line_count_api.txt`、`tests_o2.txt`、`tests_san.txt`、`tests_aarch64_qemu.txt`、`real_o2_yuv.txt`、`real_san_yuv67.txt`、`real_san_rgb49.txt`、`verify_final.txt`、`verify_all_items.csv`、`bytes_summary_exp19yuv.json`、`timing_i420_strat.json`、`timing_yuva_strat.json`、`timing_i420_stdout.txt`、`timing_yuva_stdout.txt`、`check_final.txt`、`sha256_inputs.txt`。ignored 构建/日志/原始样本在 `bin/qoi-next-research/build-exp19-yuv/`（`logs/`、`run_i420_strat/`、`run_yuva_strat/`、`verify/`、`quick/`、`ablation/`）。
