# simd17 REPORT：16 样本块 AVX2/NEON 内核与 CUDA/SIMT 兼容性消融

- 工作树：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`），分支 `feat-qoi-next`。
- 任务：共享任务板 `task-100`；Timeline `tree=tree-3053f99aede3b359`；agent `simd17`。
- 写入范围：仅 `research/qoi-next/simd17/` 与 ignored 的 `bin/qoi-next-research/build-simd17/`；未修改 `c99ref16/`、`perf14/`、`third_party/`、`bin/data/`；未执行 git add/commit/stage。
- 只读保护复核：`research/qoi-next/c99ref16/qoi_next.h` SHA-256 = `b4ceaba4b61ee0a9597be3b9fbe6c68e636883d757fcb3e546572a56ff01f88f`（与 c99ref16 REPORT 冻结值一致，见 [env.txt](results/env.txt)）。
- 状态：**16 样本块内核等价性、AVX2 短筛选、NEON 交叉编译/QEMU 功能对拍、CUDA 字节消融与 PTX 冒烟全部完成**；计时为**短筛选（非最终）**。

## 0. 结论摘要

1. **逐字节等价（0 失败）**：x86-64 AVX2 与 aarch64 NEON 各 **60,612** 个块级测试全部 0 失败；覆盖 FIXED w=1..8（n=1..16）、HALF_FIXED 8+8（n=9..16 × w0,w1=0..8）、LEFT/UP 残差与重建、RGB/RGBA 16px (R−G,G,B−G) 正逆变换，以及 4 个真实清单（rgb/rgba/i420/yuva strat）真实块。对照为 c99ref16 的静态块级 oracle；HALF_FIXED oracle 按 pre_round17 §三.1 定义用 c99ref16 `qn_pack8/qn_unpack8` 构造。
2. **x86-64 AVX2 短筛选（CPU13 绑核，非最终；3 次重复中位数）**：FIXED 块编码 **2.314×**（3 次 2.214–2.385×，目标 ≥1.8×）、FIXED 块解码 **4.263×**（3.866–4.263×，目标 ≥2.0×）；UP 编码 **2.361×**、UP 解码 **4.027×**；RGB/RGBA 批变换中位 **6.12–8.33×**（单轮 6.05–9.35×）。3 次重复的 enc_fixed/dec_fixed/enc_up/dec_up 最小倍率分别为 2.214/3.866/1.920/3.176，均不低于目标线。
3. **aarch64 NEON**：`aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 对 scalar/NEON/test **零告警**；静态二进制经 binfmt_misc/QEMU 10.2.3 运行 60,612 块 0 失败；反汇编确认 14 个 `_neon` 函数共 432 条指令、144 条 NEON 指令（含 `ld3/st3`、`ld4/st4`、`ext/add/sub v`、`cnt` 等），QEMU 只用于功能验证，不报性能。
4. **CUDA/SIMT 字节消融（14 manifests / 762 项，基线 c99ref16 编码器，0 回环失败）**：
   - (a) YUV 行首 LEFT 固定 0（去掉 `yr0[-1]/ur[-1]/ar0[-1]` 跨行 wrap）：**+54,369 B / +0.0047%**（I420 +0.0077%、YUVA +0.0054%；RGB/RGBA 0 字节变化）。
   - (b) hflags 每 64 行独立 strip 复位（prev/cache/run、截断 UP）：**+6,528,655 B / +0.5615%**（RGB24 +0.7478%、RGBA32 +1.5227%、I420 +0.3806%、YUVA420P +0.7815%）。
   - 二者合并：**+6,580,377 B / +0.5660%**；建议 (a) 合入 v2，其代价近零且直接消除 SIMT 跨行负索引；(b) 作为可选 hflags 位（bit0）在需要 tile 并行时合入，字节代价 ~0.56%（RGBA 1.52%，略高于预期 <1.5% 的区间上沿）。
5. **CUDA 冒烟**：WSL 无 nvcc；Windows 有 nvcc 13.3.73 但与本机 MSVC 14.52 STL 不兼容（STL1002，nvcc 退出 1）；LLVM clang++ 22.1.8 CUDA 模式成功生成 sm_75 PTX（12,093 B，含 `__shfl_up_sync`），经 WSL libcuda driver API 在 RTX 2080 Ti 上执行 `qn_left_prefix16`，32 字节输出与期望 **mismatches=0**。

## 1. 交付文件

| 文件 | 说明 |
|---|---|
| `kernels/qn_kernel.h` | 公共接口与语义契约 |
| `kernels/qn_kernel_scalar.c`（231 行） | 纯 C99 SWAR 标量参考（与 c99ref16 同源） |
| `kernels/qn_kernel_avx2.c`（324 行） | AVX2/VEX 128/256 内核；含 1,280 B 展开参数表与 RGB shuffle 表 |
| `kernels/qn_kernel_neon.c`（165 行） | AArch64 NEON 内核（`vld3q/vld4q`、`vextq`、`vshlq_u64`） |
| `kernels/qn_cuda_smoke.cu` | 最小 warp-cooperative 4 步前缀和 PTX 冒烟 |
| `tests/test_equiv.c`（461 行） | 等价性对拍（x86 AVX2 / aarch64 NEON 共用源码） |
| `tests/bench_kernel.c`（184 行） | 标量 vs AVX2 短筛选基准（rdtsc + CLOCK_MONOTONIC） |
| `ablation/make_variants.py`、`ablation/ablate_run.c`、`ablation/analyze.py` | rowzero / strip64 / combined 头文件变体生成、762 项回环/字节统计、汇总 |
| `ablation/run_ablation.sh`、`ablation/run_combined.sh` | 消融复现脚本 |
| `tools/disasm_audit.py`、`tools/collect_env.sh`、`tools/bench_repeat.sh`、`tools/run_ptx_probe.py` | 反汇编审计、环境/哈希、重复计时、PTX GPU 执行 |
| `build.sh` | 全流程（严格编译→等价测试→CPU13 基准→反汇编→aarch64 编译/QEMU/反汇编→消融；`QN_SKIP_ABLATION=1` 可跳过消融） |
| `results/` | 见 [results/](results/)：等价/基准/反汇编/消融/环境日志（关键文件见 §7） |
| `CUDA_COMPAT.md` | SIMT 兼容性消融、warp-cooperative/tile-parallel 映射与结论 |

## 2. 内核覆盖与语义

- **FIXED（tag 1..8，n=1..16，w=1..8）**：输入残差 d，加 bias `1<<(w-1)` 后取低 w 位并 LSB-first 打包。n=16 用两条 64-bit 通道并行（AVX2: 128-bit VEX 内两个 64-bit lane；NEON: `uint64x2_t`），SWAR 3 级移位合并；输出两次 8 B 写（`dst` 与 `dst+w`，契约要求 dst 有 16 B 可写，2w 之外未指定）。n<16 写入恰好 `ceil(nw/8)` 字节且末字节高位清零。解包对称；n=16 读取 `src` 与 `src+w` 各 8 B（调用方保证 `w+8` 字节可读，流末端可先复制到零填充局部缓冲）。
- **HALF_FIXED（tag 12，按 pre_round17 §三.1 定义）**：仅 `9≤n≤16`、`w0,w1∈[0..8]` 合法；1 B 头 `w0|(w1<<4)`；前 8 样用 w0（w0 字节；0=全零残差、0 B），后 n−8 样用 w1（`ceil((n-8)w1/8)` 字节；0=全零残差）；两半各自独立加 bias。`emit` 返回 1+载荷字节数、非法返回 0；`get` 校验头/宽度/n/截断，返回消耗字节数或 −1。AVX2/NEON 用 8 样半块打包原语，末尾高位零填充由零尾输入+掩码保证。
- **LEFT/UP（n=16）**：LEFT 残差 `d_i = s_i − s_{i−1}`（lane0 用 prev），AVX2 用 `vpalignr`/NEON `vextq` 构造前驱；LEFT 重建为 16 字节 4 步前缀和（AVX2 `vpslldq`+`vpaddb` ×4；NEON `ext`+`add` ×4，偏移 15/14/12/8）再加 prev；UP 残差/重建为字节加减。
- **RGB/RGBA 16px 批变换**：前向输出 `(R−G, G, B−G)`（RGBA 另带 A），逆向恢复紧排像素。AVX2：RGB 用 3×3 个 `vpshufb` 掩码表 + OR 拼接（RGB 正逆各 27/25 条循环指令）；RGBA 用 256-bit `vpshufb` 4×4 转置 + `vpunpckldq/hdq` 拆平面（正逆 24 条）。NEON：RGB 用 `ld3/st3`，RGBA 用 `ld4/st4`，每方向仅 8 条指令。
- 所有内核无堆分配、无全局可变状态；x86 用 `gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror`，AVX2 加 `-mavx2`；aarch64 交叉编译同严格参数。

## 3. 逐字节等价性（x86 AVX2 与 aarch64 NEON）

测试源码 [tests/test_equiv.c](tests/test_equiv.c)，结果 [results/test_equiv_avx2.txt](results/test_equiv_avx2.txt)、[results/test_equiv_neon_qemu.txt](results/test_equiv_neon_qemu.txt)。每个测试同时比较标量参考、SIMD 内核与 c99ref16 oracle（或 HALF_FIXED oracle）。

| 类别 | 块数 | 失败 | 覆盖 |
|---|---:|---:|---|
| fixed_n16 | 4,800 | 0 | n=16 任意残差字节 × w=1..8 × 600 随机块 |
| fixed_short | 4,800 | 0 | n=1..15 × w=1..8 × 40 随机块（有效残差域，见下） |
| half_fixed | 15,552 | 0 | n=9..16 × w0=0..8 × w1=0..8 × 24 随机块，emit+get+截断拒绝 |
| half_invalid | 4 | 0 | n=8、w0=9、avail=1、w1=9 拒绝 |
| left_residual / left_recon | 4,096 / 4,096 | 0 | 随机 16 样 + 随机 prev，重建回原样本 |
| up_residual / up_recon | 4,096 / 4,096 | 0 | 随机 s/u |
| rgb_forward / rgb_inverse | 4,096 / 4,096 | 0 | 随机 16 RGB 像素，对比 qn_extract+qn_fwd / qn_store_group |
| rgba_forward / rgba_inverse | 4,096 / 4,096 | 0 | 随机 16 RGBA 像素（含 A 原样传递） |
| real_* | 3,151 | 0 | 4 个清单各 48 个真实块（共 192）：RGB/RGBA 正逆、LEFT/UP 残差重建、FIXED w=1..8、HALF_FIXED |
| **总计** | **60,612** | **0** | AVX2 与 NEON 各一份，均 PASS |

- **真实块来源**：`perf14/manifests/{rgb_strat,rgba_strat,i420_strat,yuva_strat}.tsv` 的 raw 文件；RGB/RGBA 取 16 像素整块，YUV 取 Y/U/A 平面 16 样行块（含 U/V 平面；I420 清单 48 块含 U 平面，YUVA 另含 A 平面）。
- **oracle**：直接包含只读 `c99ref16/qoi_next.h`，调用 `qn_emit`（FIXED）、`qn_get_block`、`qn_res_left/up`、`qn_recon_left/up`、`qn_extract`、`qn_fwd`、`qn_store_group`；HALF_FIXED 无现成 c99ref16 函数，按 pre_round17 定义用其 `qn_pack8/qn_unpack8/qn_add8/qn_sub8` 独立实现 oracle。对拍运行（02:40–02:42）时工作树尚无 `research/qoi-next/c99ref17/`；其后（02:54）另一工作流生成 `c99ref17/qoi_next.h`，但该版本尚未包含 HALF_FIXED，且 `qn_get_block` 等内部静态 helper 签名/结构与 c99ref16 不同并在继续迭代，故未直接对其对拍。冻结后建议按同一语义测试重跑（oracle 改用 c99ref17 的块级 helper 或整图 API 黑盒）。
- **FIXED n<16 的有效域说明**：c99ref16 的 n<16 FIXED 发射路径 `qn_pack_bits(tmp, n, w)` 不掩掉 `tmp[i]` 高于 w 的位，若传入超出 w 位范围的残差会在末字节留下高位；合法 FIXED 块由编码器 `qn_width` 保证 `d+bias < 2^w`，此时它与 pre_round17 Step-A 的“零尾 + pack8”逐字节相等。因此 `fixed_short` 测试为每个 w 生成有效残差域；n=16 因走 `pack8` 掩码，对任意残差字节均验证。
- **HALF_FIXED 定义未定稿风险**：若最终 v2 采用不同头/宽度/偏置规则，需按最终语法同步更新 `qn_half_*` 与 oracle 后重跑；当前 100% 对拍仅针对 pre_round17 文字定义。

## 4. x86-64 AVX2 短筛选（CPU13，绑核，标注非最终）

**方法**：`taskset -c 13 bin/qoi-next-research/build-simd17/bench_kernel`；进程核验 `affinity: 13 (count=1, running_cpu=13)`；每项先 `VERIFY_ALL=PASS`（标量与 AVX2 全缓冲逐字节比对，含 pack 只比较 2w 有效字节），2 次 warmup 后 7 轮取最佳，`__rdtsc`（TSC≈3.6 GHz）与 `CLOCK_MONOTONIC` 同时计时。FIXED 标量与 AVX2 循环都在各自 TU 内联了辅助函数（scalar 辅助改为 `static inline`；AVX2 的 pack/unpack 参数改为 1,280 B 静态表以消除逐块掩码计算）。工作负载：2,048 块（w=1..8 轮转）原位缓存，RGB/RGBA 1,024 块；字节吞吐按块输入字节（16/48/64 B）折算。

**3 次重复（run1/run2/run3 见 [results/bench_avx2_cpu13.txt](results/bench_avx2_cpu13.txt) 等；loadavg 分别约 1.8、4.1、4.3，存在其他工作负载）中位数：cycles/ns/MB/s 为 3 次各自中位值的中位数；倍率为 3 次逐轮配对倍率的中位数（范围取 3 次配对倍率的最小–最大）。**

| 操作 | scalar cyc/块 | AVX2 cyc/块 | 倍率（中位，范围） | AVX2 MB/s | 目标 |
|---|---:|---:|---|---:|---|
| enc_fixed（LEFT 残差 + FIXED 打包） | 27.11 | 12.25 | **2.314×**（2.214–2.385） | 4,704 | 编码 ≥1.8× **达成** |
| dec_fixed（FIXED 解包 + LEFT 前缀重建） | 51.22 | 12.50 | **4.263×**（3.866–4.263） | 4,607 | 解码 ≥2.0× **达成** |
| enc_up（UP 残差 + FIXED 打包） | 32.05 | 12.76 | **2.361×**（1.920–2.800） | 4,514 | — |
| dec_up（FIXED 解包 + UP 加法） | 38.55 | 9.94 | **4.027×**（3.176–4.138） | 5,792 | — |
| rgb_fwd | 53.66 | 8.61 | 6.230×（6.145–6.344） | 20,063 | — |
| rgb_inv | 53.28 | 7.93 | 6.718×（6.645–7.197） | 21,785 | — |
| rgba_fwd | 74.43 | 9.35 | 8.331×（7.959–9.349） | 24,636 | — |
| rgba_inv | 66.03 | 10.69 | 6.117×（6.050–6.970） | 21,549 | — |

注：表中 MB/s 取各操作 3 次中位数对应的一次值（最终一轮 [bench_avx2_cpu13.txt](results/bench_avx2_cpu13.txt) 的 MB/s：enc_fixed 5167.9、dec_fixed 4794.3、enc_up 4990.8、dec_up 5792.2、rgb_fwd 22678.5、rgb_inv 22295.5、rgba_fwd 27452.3、rgba_inv 22061.3）；3 次间因共享机负载与频率有波动，倍率用同一轮内 scalar/simd 配对计算。

**静态指令/块（objdump 内层循环体，见 [results/avx2_loop_instr.txt](results/avx2_loop_instr.txt)）**：

| 函数 | 总指令 | 循环体 |
|---|---:|---:|---|
| qn_bench_enc_fixed_avx2 / scalar | 76 / 139 | 46 / 109 |
| qn_bench_dec_fixed_avx2 / scalar | 77 / 212 | 48 / 179 |
| qn_bench_enc_up_avx2 / scalar | 78 / 136 | 45 / 107 |
| qn_bench_dec_up_avx2 / scalar | 69 / 148 | 41 / 121 |
| qn_bench_rgb_fwd_avx2 / scalar | 43 / 27 | 27 / 10* |
| qn_bench_rgb_inv_avx2 / scalar | 43 / 27 | 25 / 10* |
| qn_bench_rgba_fwd_avx2 / scalar | 34 / 27 | 24 / 10* |
| qn_bench_rgba_inv_avx2 / scalar | 31 / 27 | 24 / 10* |

\* RGB/RGBA 标量 bench 循环体只做函数调用（10 条），实际工作在未内联的 `qn_rgb_*_scalar`/`qn_rgb_*_avx2` 被调函数内；可比吞吐以周期/块倍率为准（5.9–9.3×）。FIXED/UP 的标量与 AVX2 循环体均为内联展开后的真实指令数。另：AVX2 的 `qn_unpack_lanes` 表驱动后 dec 循环从 72→48（fixed）、65→41（up）条；`rgb_fwd` 的 AVX2 3×16 B 加载 + 9 `vpshufb` + 6 `vpor` + 2 `vpsubb` 均实际执行。

**判定**：目标“相对同函数标量核解码 ≥2.0×、编码 ≥1.8×”在 FIXED 块主路径达成（编码 2.314×、解码 4.263×，3 次最低 2.214×/3.866×）；UP 路径编码最小 1.920×、解码最小 3.176×亦达标。**这是块级原语短筛选，不是整图编解码性能，也不是最终验收**；未测 AVX-512，未把内核接入 c99ref17 端到端。

## 5. aarch64 NEON 交叉编译、QEMU 对拍与反汇编

- 交叉编译：`aarch64-linux-gnu-gcc 16.2.0 -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 编译 scalar/neon/test 三份日志均为 **0 字节**（[results/neon_compile.log](results/neon_compile.log)、[neon_compile_scalar.log](results/neon_compile_scalar.log)、[neon_compile_test.log](results/neon_compile_test.log)）；静态链接二进制 `bin/qoi-next-research/build-simd17/test_equiv_neon`。
- 运行：`env QEMU_CPU=cortex-a76` 通过 binfmt_misc（interpreter `/usr/bin/qemu-aarch64`，版本记录见 [env.txt](results/env.txt)：qemu-aarch64 10.2.3）运行静态二进制；结果 [results/test_equiv_neon_qemu.txt](results/test_equiv_neon_qemu.txt)：**TOTAL blocks=60612 failures=0 RESULT: PASS**。QEMU 仅用于功能验证，**不用于任何性能结论**。
- 反汇编审计（[results/neon_disasm_summary.txt](results/neon_disasm_summary.txt)）：14 个 `_neon` 符号，共 432 条指令，其中 144 条判定为 NEON（向量寄存器/向量助记符）。关键函数：`qn_rgb_forward_neon` 8 条指令（`ld3 {v29.16b-v31.16b}, [x3]`、2×`sub v`、`str q`×3），`qn_rgb_inverse_neon` 含 `st3`；`qn_rgba_forward_neon` 含 `ld4`，`qn_rgba_inverse_neon` 含 `st4`；`qn_left_recon_neon` 15 条指令（`ext` 4 次 + `add v` 4 步前缀 + `dup v31.16b`）；`qn_fixed_pack_neon` 61 条（9 NEON，含 `dup/and/ushl` 等，`qn_neon_pack` 40 条、22 NEON），`qn_fixed_unpack_neon` 67 条（29 NEON，`uzp1`、`sub v`、`cmhi`/`and`/`neg` 掩码等）。
- scalar/NEON/test 的严格编译日志均为空；编译器对 NEON 源文件有 out-of-line 调用（`bl qn_neon_pack/unpack`），但全部字节等价测试覆盖到每条路径。

## 6. CUDA/SIMT 兼容性消融（14 manifests / 762 项）

详见 [CUDA_COMPAT.md](CUDA_COMPAT.md) 与 [results/ablation_summary.txt](results/ablation_summary.txt) / [ablation_summary.json](results/ablation_summary.json)。

| 变体 | 762 项总字节 | 相对基线 | 变化项 | 回环失败 | I420 | YUVA420P | RGB24 | RGBA32 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| base（c99ref16 原样） | 1,162,703,497 | 0 | — | 0 | 690,873,806 | 26,431,401 | 398,712,404 | 46,685,886 |
| rowzero（YUV 行首 LEFT=0） | 1,162,757,866 | **+54,369 B (+0.0047%)** | 421 | 0 | +52,940 (+0.0077%) | +1,429 (+0.0054%) | +0 | +0 |
| strip64（hflags=1，64 行 strip 复位） | 1,169,232,152 | **+6,528,655 B (+0.5615%)** | 731 | 0 | +2,629,582 (+0.3806%) | +206,554 (+0.7815%) | +2,981,621 (+0.7478%) | +710,898 (+1.5227%) |
| 合并 rowzero+strip64 | 1,169,283,874 | **+6,580,377 B (+0.5660%)** | 744 | 0 | +2,679,881 (+0.3879%) | +207,977 (+0.7869%) | +2,981,621 (+0.7478%) | +710,898 (+1.5227%) |

- 基线 14 manifests 逐清单 total 与 `c99ref16/results/bytes_summary.json` **ALL MATCH**（含 1,162,703,497 B 总字节）；三个变体流均用同一变体头文件解码回环，762 项 0 失败。
- 变体通过 `ablation/make_variants.py` 从只读 c99ref16 头文件文本派生到 `ablation/work/`：rowzero 把 YUV 编码/解码中行首（gx==0）的 `(gx || y0)`/`(gx || gy)` 前驱条件改为仅 `gx`；strip64 增加 hflags 写 1、接受 flags 0/1、每 64 行（YUV 每 32 个 2 行宏组）复位 prev/UP/run、RGB 每 64 行复位 prev/cache 并在 strip 边界关闭 B2R 区与截断 run、解码端 B2R 区禁止跨 strip；合并变体在 strip64 上把 16 处 strip 内跨行前驱条件替换为行首 0。变体头文件只存在于 `simd17/ablation/work/`，不改 c99ref16。
- 结论：(a) 行首固定 0 几乎零字节代价（+0.0047%），推荐合入 v2，可直接消去 `yr0[-1]`/`ur[-1]`/`ar0[-1]` 跨行负索引，是 tile/warp 内核边界安全的前提；(b) strip64 代价 +0.56%（最差 RGBA +1.52%，略高于预期 1.5% 上沿），若追求 CUDA strip/tile 并行建议作为 hflags bit0 可选位合入，否则可不入；(c) 两规则同时采用总代价 +0.566%，无叠加惩罚。
- 限制：消融只改 c99ref16 编码/解码语义并测流字节与回环，未更新 spec/README 与 c99ref17；未为跨 strip 的畸形 run token 增加完备拒绝校验（合法编码器不产生）；合并变体未单独审计每条前驱路径，仅以 762 项 0 失败与总字节佐证。

## 7. 关键结果文件

- 等价：[test_equiv_avx2.txt](results/test_equiv_avx2.txt)、[test_equiv_neon_qemu.txt](results/test_equiv_neon_qemu.txt)
- 性能：[bench_avx2_cpu13.txt](results/bench_avx2_cpu13.txt)、[bench_avx2_cpu13_run2.txt](results/bench_avx2_cpu13_run2.txt)、[bench_avx2_cpu13_run3.txt](results/bench_avx2_cpu13_run3.txt)、[avx2_loop_instr.txt](results/avx2_loop_instr.txt)
- 编译/QEMU/反汇编：[compile_scalar_x86.log](results/compile_scalar_x86.log)、[compile_avx2.log](results/compile_avx2.log)、[compile_test_equiv_x86.log](results/compile_test_equiv_x86.log)、[compile_bench_x86.log](results/compile_bench_x86.log)、[neon_compile.log](results/neon_compile.log)、[neon_disasm_summary.txt](results/neon_disasm_summary.txt)
- 消融：[ablation_summary.txt](results/ablation_summary.txt)、[ablation_summary.json](results/ablation_summary.json)、`ablation_{base,rowzero,strip64,combined}.csv/.log`
- CUDA：[cuda_ptx_run.txt](results/cuda_ptx_run.txt)、[nvcc_smoke.log](results/nvcc_smoke.log)、[env.txt](results/env.txt)

## 8. 限制与未完成项

- 计时为**短筛选（非最终）**：CPU13 绑核、进程内 7 轮取最佳、3 次重复；受共享机其他工作负载影响（loadavg 1.8–4.3），未做静默窗口/置信区间。
- 基准对象是 16 样本**块原语**（含基准循环开销），不是整图编解码；未集成进 c99ref17 / 未测端到端码流性能；未测 AVX-512 或 SVE。
- NEON 仅在 QEMU 功能对拍，无 ARM 硬件性能数据。
- 对拍时无 `c99ref17/qoi_next.h`（测试后出现且仍在迭代、未含 HALF_FIXED）；等价性 oracle 为 c99ref16 静态函数 + 按 pre_round17 定义的 HALF_FIXED。若 c99ref17 后续语法/helper 冻结或调整，需同步重跑对拍。
- 内核契约：n=16 FIXED 解包要求 `src` 有 `w+8` 可读字节（末块可复制到 16 B 缓冲）；n=16 打包允许写 16 B 内越出 2w 的未指定字节（与 c99ref16 `qn_st64(p+w)` 一致）。整数端序假设小端。
- CUDA：WSL 无 nvcc；Windows nvcc 13.3 与 MSVC STL 版本不匹配失败；最终用 clang++ 22.1.8 生成 PTX 并在 RTX 2080 Ti 上执行最小前缀和验证（仅功能冒烟，不代表整 kernel 性能）。

## 9. 复现命令

```bash
# 全流程（严格编译 + 等价 + CPU13 短筛选 + NEON/QEMU + 反汇编 + 消融）
wsl bash research/qoi-next/simd17/build.sh
# 仅内核/等价/基准/NEON（跳过约 2–3 分钟的消融）
QN_SKIP_ABLATION=1 wsl bash research/qoi-next/simd17/build.sh
# 消融单独运行
wsl bash research/qoi-next/simd17/ablation/run_ablation.sh
# CUDA PTX 冒烟（Windows clang++ 22.1.8 + WSL libcuda）
& 'C:\Program Files\LLVM\bin\clang++.exe' -x cuda --cuda-path='C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v13.3' --cuda-gpu-arch=sm_75 --cuda-device-only -S research\qoi-next\simd17\kernels\qn_cuda_smoke.cu -o bin\qoi-next-research\build-simd17\qn_cuda_smoke_clang.ptx
wsl bash research/qoi-next/simd17/tools/run_cuda_smoke.sh
```