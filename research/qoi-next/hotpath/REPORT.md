# QOI Next 非 DIFF4 热路径优化（hotpath）报告

本报告对应 `task-10` / 时间线 `tree-97bb1ccc78382107`，写入范围为 `research/qoi-next/hotpath/` 与 `bin/qoi-next-research/build-hotpath/`。未修改 `fastpath/`、`prototype/`、`bench/` 等目录；未执行 git add/commit/stage。

## 0. 结论摘要

- **实现**：从 `fastpath/qn_fast_decode.hpp` 复制出 `qnhot` 解码器（`qn_hot_decode.hpp`），把 RAW / RUN / INDEX / DIFF2 / DIFF4 全部满块标签内联进 SIMD 热循环（仅 `<9` 字节边块与错误路径仍 out-of-line、按值返回）；新增 SSE2 DIFF2 解包（替代原来 SIMD 路径退回的逐样本标量表查表）；RUN 用向量写 leftv、RAW/INDEX 用 16 B load/store、字典写直接使用结果寄存器（RAW 从源指针哈希）；并实现第二版 kernel：对 4:2:0 全几何 SIMD 循环的 DIRECT/FIFO 做**乐观字典省略**（先按无字典写跑，遇到 INDEX 就从头按真实字典重跑；无 INDEX 的流字典写是死代码）。
- **正确性**：`hotpath_test` **61,443 checks / 0 failures**。包含 14 个尺寸 × RGB24/I420/NV12 × 3 种 pattern × 3 种字典 × 3 种 unpack 的 hot==fastpath==prototype==原图；1024² photo(RGB/I420/NV12)、ui/nv12、noise/nv12；真实 win_img28 nv12/i420、win_img0 nv12/i420、win_img50 nv12；容量/错误路径；以及全截断 + 采样单 bit 变异的状态等价 fuzz（详见 §3）。
- **主结果**（`-O2` SSE2，CPU2，25-sample × 3 轮中位数；fast 为同轮同数据 fastpath 基线，单位 MP/s）：

| 场景 | direct fast→hot | fifo fast→hot | none fast→hot |
| --- | --- | --- | --- |
| photo/nv12 | 953.9→**3498.8** (3.67×) | 2640.6→**3583.7** (1.36×) | 3261.5→**3554.5** (1.09×) |
| photo/i420 | 1003.8→**3751.6** (3.74×) | 2888.6→**3575.1** (1.24×) | 3378.1→**3732.9** (1.11×) |
| ui/nv12 | 2074.3→**6245.2** (3.01×) | 2417.2→**6683.1** (2.76×) | 2456.3→**6958.0** (2.83×) |
| noise/nv12 | 835.3→**4276.4** (5.12×) | 1869.8→**4097.6** (2.19×) | 1953.4→**4076.9** (2.09×) |
| real win_img28/nv12 | 632.8→**948.2** (1.50×) | 967.4→**1884.8** (1.95×) | 1010.7→**2145.8** (2.12×) |
| real win_img28/i420 | 641.8→**974.2** (1.52×) | 982.6→**1969.1** (2.00×) | 1018.5→**2428.2** (2.38×) |
| real win_img0/nv12 | 484.4→**1021.5** (2.11×) | 649.9→**2002.0** (3.08×) | 712.1→**2301.9** (3.23×) |

- **回答“优化后能否推广到 2,000–4,000 MP/s”**：
  - **UI/nv12**：三种字典模式全部达到 **6.2–7.0 G MP/s**（超出 4 G 上界；fast 约 2.1–2.5 G）。
  - **noise/nv12**：三种模式 **4.1–4.3 G MP/s**（fast 0.84–1.95 G）；direct/fifo 得益于字典省略，与 none 同速。
  - **photo/nv12、photo/i420**：三种模式 **3.5–3.8 G MP/s**（fast none 3.26–3.38 G ≈ 1.1×）；direct/fifo 的提升来自字典省略（否则仍被 FNV 卡在约 1.0/2.6 G）。
  - **真实 4K win_img28/nv12**：仅 none 达 **2.15 G**（2–4 G 下沿）；fifo **1.88 G**、direct **0.95 G** 未达 2 G。i420 的 none 2.43 G、fifo 1.97 G（临界）、direct 0.97 G；win_img0/nv12 的 none 2.30 G、fifo 2.00 G、direct 1.02 G。**仍受限**：混合标签的数据相关分支预测失败（每块 0.20–0.31 次，粗估占 TSC 周期 18–29%）、direct 模式 82% 满块写字典的 FNV-1a 串行依赖（理论约 1 G 上限），以及 4K 的流/输出工作集超出 L2。
- **与 fastpath 已发布旧值对照**（旧 JSON `fastpath/results/bench_o2_sse2.json` 对本次三轮中位，auto 表见 SUMMARY §6）：photo/nv12 direct 1035→3499 (3.38×)、none 3547→3555 (1.00×)；ui/nv12 direct 2367→6245、none 2552→6958；noise/nv12 direct 973→4276、none 2106→4077；real win_img28/nv12 direct 651→948、fifo 996→1885、none 1060→2146。

完整表：`results/SUMMARY.md`（由 `make_tables.py` 从 3 份 JSON 生成）；原始数据：`results/hotpath_bench_o2_sse2.json` 与 `_repeat1/_repeat2.json`；环境见 `results/ENV.txt`。

## 1. 范围与方法

### 1.1 语义边界

与 fastpath 相同：只接受固定布局基线头（magic `QNXT`、v1、alpha=0、flags 为 direct(5)/FIFO(6)/none(4)、slice_rows=0），RGB24 16×1 三通道块，4:2:0 的 32×2 扫描组（上/下 Y 各两块、U、V），16 样本块，标签 RUN=0x00、DIFF2=0x01+4 B、DIFF4=0x02+8 B、RAW=0x03+16 B、INDEX=0x40..0x7F；LEFT 预测、模 256 累加；64 槽 16 B 字典（direct 用 prototype 的 FNV-1a 16 B 折叠 6 bit，FIFO 写指针轮转，none 不写）；只有完整 DIFF2/DIFF4/RAW 写字典；短尾直接写有效样本。公共 API、枚举与错误码与 fastpath 一致（namespace 改为 `qnhot`，以便与 `qnfast` 同 TU 交叉验证）。

### 1.2 基准（改编自 fastpath_bench.cpp）

- 程序：`hotpath_bench.cpp`。场景：photo/nv12、photo/i420、ui/nv12、noise/nv12、real win_img28/nv12+i420、real win_img0/nv12（可用 `--scenarios` 过滤）。生成图来自与原基准相同的 `benchmark/` 生成器；真实图只读 `bin/qoi-next-research/data/real/`。
- ops：`memcpy`、`LZ4`、`qoipp/qoypp`、`proto-default`（仅生成图）、`fast-simd-{direct,fifo,none}`（旧 fastpath 解码器的同轮同数据基线）与 `hot-simd-{direct,fifo,none}`（新解码器）；编码测量用 `--no-encode` 跳过（编码不在本任务范围；fastpath 编码器仍保留在 bench 里做生成物自检，未改）。
- 三个字典模式各用 prototype `qn_encode` 生成自己的码流（direct/fifo/none），并用 prototype `qn_decode` 自检与原图逐字节一致；JSON 里记录 bpp 与标签直方图。每个计时样本结束后都必须 `memcmp(dst, raw)` 通过，否则程序退出。
- 计时：程序中 `sched_setaffinity` 绑核，外层再 `taskset -c 2`；`CLOCK_MONOTONIC_RAW` + `__rdtscp`；`perf_event_open` 每线程记 cycles/instructions/branch-instructions/branch-misses（exclude_kernel/hv，无复用）。每场景 warmup 3 次所有 op，然后 25 个样本、op 顺序按 `(sample+k)%n` 轮转。
- 主构建：`g++ -O2 -std=c++14 -DNDEBUG -Wall -Wextra`（SSE2 基线，无 `-march`/`-mssse3`）；GCC 16.2.1、WSL2、i9-9900K（16 逻辑 CPU）。实验运行期间另一个工作流在 CPU1 上（loadavg 1.95–2.18，见 §6 局限）。正式结果跑了 3 轮完整 25-sample（主 + repeat1 + repeat2），汇总表用三轮中位数并列出各轮值。

### 1.3 复现

在 WSL 仓库根 `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`：

```bash
bash research/qoi-next/hotpath/build.sh          # 编译 test/bench 到 bin/qoi-next-research/build-hotpath/
bin/qoi-next-research/build-hotpath/hotpath_test  # 正确性：61443 checks, 0 failures
taskset -c 2 bin/qoi-next-research/build-hotpath/hotpath_bench --cpu 2 \
  --samples 25 --warmup 3 --no-encode \
  --out research/qoi-next/hotpath/results/hotpath_bench_o2_sse2.json
python3 research/qoi-next/hotpath/make_tables.py   # 生成 results/SUMMARY.md
```

一键脚本 `bash research/qoi-next/hotpath/run_all.sh` 会重建、跑测试、跑默认 2 轮 25-sample 基准（主 + repeat1）并生成表；本报告的 3 份 JSON 是手工再补了 repeat2 的结果（文件名 `hotpath_bench_o2_sse2.json`、`..._repeat1.json`、`..._repeat2.json`，`make_tables.py` 自动按 `repeat*` 通配读入）。

## 2. 优化内容

### 2.1 标签全部内联（核心改动）

fastpath 的 `decode_block_simd` 只把 DIFF4 放在循环内，其余标签走 `noinline decode_other`：一次调用 + 参数按值返回 + 标量 left↔向量 leftv 的 `_mm_cvtsi128_si32` → `_mm_set1_epi8` 往返，且 `decode_other` 内部还是 if 链（tag≥0x40 → RAW → DIFF2 → RUN）。实测 fast 的 ui/noise 每块热点开销约 15–20 TSC 周期。

hot 版 `decode_block_simd<D>`（`QNF_ALWAYS_INLINE`）的顺序为 DIFF4 → RUN → DIFF2 → RAW → INDEX，全部内联：

- `<9` 字节边块：调用 `noinline decode_block_edge_simd<D>`，用 by-value `SimdBlockState{err,p,tags,leftv}` 返回（避免热循环局部变量被取地址）；错误码/部分流语义不变。
- **RUN (0x00)**：`_mm_storeu_si128(out, leftv)`；leftv 已是 broadcast 向量，不再 memset 也不再经过标量转换。
- **RAW (0x03)**：先检查剩余 ≥16（内联分支），`loadu`→`storeu` 16 B，`bcast_last(v)` 更新 leftv，`p+=16`；字典直写用寄存器 v，DIRECT 哈希读**源指针 p**（避免 store→load 转发）。
- **INDEX (0x40..0x7F)**：槽号检查 `valid[slot]`；`_mm_load_si128(d.dict[slot])`（dict 16 B 对齐）→ `storeu(out)` → `bcast_last(v)` 更新 leftv。
- **DIFF2 (0x01)**：检查剩余 ≥4，调用新的 SSE2 DIFF2（见 2.2）。
- **DIFF4 (0x02)**：原有 SSE2 4 级 `paddb/slli_si128` 前缀和；改为 `diff4_block_vec()` 返回结果向量 x，调用方 `storeu(out,x)`、`leftv=bcast_last(x)`、`dict_write_vec<D>(d,x,out)`（同一寄存器进字典写，不再从 out 重载）。

### 2.2 SSE2 DIFF2 解包

fastpath 的 `Unpack<UNPACK_SIMD>::diff2` 直接退回 `Unpack<UNPACK_SCALAR>::diff2`（16 次 `kRes2` 表查表 + 逐样本 `acc` 依赖），这是真实图（DIFF2 28.7%）与 ui 里 4-B 块的主要瓶颈之一。hot 版在 SSE2 下用纯位运算+解交换实现：

1. 取 4 字节载荷到 32 位（`memcpy`→`cvtsi32_si128`）；
2. `v & 0x03030303`、`(v>>2)&...`、`(v>>4)&...`、`(v>>6)&...` 得到 4 个字节平面（每个源字节的 4 个 2-bit 残差）；
3. `punpcklbw(a0,a1)`、`punpcklbw(a2,a3)`、`punpcklwd(...)` 转置为输出序的 16 个残差字节；
4. `(x ^ 0x02) - 0x02` 做 2-bit 符号扩展；再 4 级 `paddb` + `pslldq` 前缀和；加 leftv；`bcast_last(x)` 得新 leftv。

`Unpack<UNPACK_SIMD>::diff2`（标量 left 版本，generic geometry/边块用）也走同一实现。DIFF2 从约 60–80 条串行指令降到与 DIFF4 相近的约 25–30 条。

### 2.3 字典写

`dict_write_vec<D>(d, xmm, vals)`：`DICT_NONE` 为空；`DICT_FIFO` 直接 `_mm_store_si128(d.dict[slot], v)` + `wptr` 轮转 + `valid[slot]=1`；`DICT_DIRECT` 用 `fnv_slot(vals)`（**保留 fastpath 的逐字节 FNV-1a**）。

两次被回退的微优化：

- （elision 之前的快测）先从寄存器拆字节做 FNV（`movq` 取两个 64 位半部再移位取字节）：photo fast-simd-direct 的 instr/B 从 7.09 涨到 9.86，**回退**为从 `vals` 指针读字节（DIFF4/DIFF2 传 out，RAW 传源 p）。
- FNV 逐字节从指针读取（而不是 `fnv_slot_u64` 的移位/掩码版本）后，真实 win_img28/nv12 direct 的 instr/B 8.54→6.34、MP/s 约 844（单轮）→948（三轮中位）；最终保留 fastpath 原始 `fnv_slot` 形式。

### 2.4 第二版 kernel：乐观字典省略（dict-elision）

观察：对没有 INDEX 标签的流，DIRECT/FIFO 的字典写对最终输出完全不可观测（字典只在 INDEX 读取）；生成 photo 的 INDEX=0、noise 的 INDEX=0，而 fastpath 上 direct 的 photo/nv12 只有 1035 MP/s（none 3547）——差值全是每块 16 次串行 `imul` 的 FNV 写字典。

实现（仅 4:2:0、`W%32==0 && H` 偶数的 SIMD 快速循环）：

1. 把原 fast SIMD 循环抽成 `decode_420_fast_simd<NV12,D>`（`QNF_ALWAYS_INLINE` 以确保循环内 `p/tags` 仍在寄存器；不内联时引用落内存，elide pass 的 instr/B 2.43→2.85，内联后与 none 路径一致）；
2. `D != NONE` 时先以内部模式 `DICT_SPEC` 跑一遍：`dict_write/dict_write_vec` 为空操作；遇到 INDEX（主路径或边块）返回内部哨兵 `DEC_ELIDE_INDEX=100`；
3. 若整帧没有 INDEX：这条 pass 的结果与正常解码逐字节相同（已验证），直接进入尾随/`total_tags` 校验并返回；**零额外扫描**；
4. 若遇到 INDEX：恢复 `p=payload, tags=0`、清零 `DictState`，用真实 `D` 从头重跑一次（输出被完整重写，语义与 fastpath 一致）。有 INDEX 的流只多付出了“首次 INDEX 之前的投机前缀”；生成的 UI INDEX 占 13.38%、真实图 1.71–2.44%，该前缀很短。

效果：INDEX-free 流上 DIRECT/FIFO 与 NONE 同速。photo/nv12：direct 953.9→3498.8（不再被 FNV 卡住）、fifo 2640.6→3583.7、none 3261.5→3554.5；noise/nv12：direct 835→4276（与 none 4077 同量级）。有 INDEX 的 UI/真实图仍走正常路径（UI 已靠内联达到 6.2–7.0 G；真实图 direct 仍受 FNV 限制）。elision 只改字典写，不改任何输出或错误码；测试里 UI/真实图（有 INDEX）与全 fuzz 截断/变异均通过。

### 2.5 负结果：switch/jump-table 派发

把 SIMD 块内的 if 链改为 `switch (tag) { case 0x02: ... 0x00 ... 0x01 ... 0x03 ... }`，GCC 生成了跳转表（二进制出现 85 处 `jmp QWORD PTR` 间接跳转）。5-sample 快测：noise/nv12 hot-none instr/B 1.84→1.65（间接跳转比 4 次比较便宜）、ui/nv12 1.13→1.17（略差）、真实 win_img28/nv12 的 branch miss/B 0.0193→0.0194（**没有减少**）、instr/B 2.51→2.49；照片基本不变。由于 ui 回退、真实图无收益，最终**回退**为 if 链（最终头文件即 v1 的 if 链 + 字节读 FNV）。这说明真实图的代价是**数据相关标签分支不可预测**，不是比较次数本身；不改变编码格式/分组无法靠调度消除。

### 2.6 其他设计备选（未实现）

- **按首标签特化/连续 RUN 合并**：UI 84.65% RUN，若检测连续 RUN 可省去每块 `tag` 调度与 `tags++`；但 4:2:0 组内流顺序是 Y0a,Y0b,Y1a,Y1b,U,V，跨行/跨平面，合并逻辑复杂。当前 UI 已到 6.2–7.0 G，收益边际小。
- **组级边界检查外提**：每块仍有 `end-p<9` 比较（约 2–3 条/块），若剩余 ≥102 B 可一次跳过组内 6 块的检查（估计省 ~5–8%）；代价是每个 D 再复制一份热循环，代码体积与 I-cache 风险大，未做。
- **SSSE3/AVX2 敏感性**：主构建是 SSE2；SSE2 下 `bcast_last` 需 4 条指令（`psrldq+punpcklbw+punpcklwd+pshufd`），SSSE3 一条 `pshufb` 可替代，预计对 DIFF2/DIFF4/INDEX/RAW 全部块都有小收益；本任务未构建 SSSE3/AVX2 变体。
- **编码器侧标注**：若编码器在头 flags 增加“本流无 INDEX”显式位，解码器可直接省字典写，不必投机；或定稿采用 FIFO（旧 fastpath 已建议）。本次不改码流格式。

## 3. 正确性验证

`hotpath_test.cpp`（改编自 fastpath_test.cpp；保留其中的 qnfast 编码器自检，解码部分扩展为 qnfast 与 qnhot 双重校验）输出：`hotpath_test: 61443 checks, 0 failures`（`results/hotpath_test.log`）。

覆盖：

- 尺寸矩阵（14 个）：1×1、2×2、15×1、16×1、17×1、31×3、32×2、33×3、37×19、47×3、48×3、63×5、64×64、280×175；每尺寸 × RGB24/I420/NV12 × 3 个 pattern（全零 RUN、混合低速差/复制块/随机、随机）。每组：prototype 编码 direct/fifo/none → prototype 解码回原图；qnfast 与 qnhot 各 3 unpack × 3 dict 解码 == 原图，且 hot 与 fast 的返回码/输出逐字节相同；容量减 1 必须返回 CAPACITY。
- 生成大图 1024²：photo（RGB24/I420/NV12）、ui/nv12、noise/nv12——3 unpack × 3 dict 全量验证。
- 真实图 3840×2400：win_img28/nv12、win_img28/i420、win_img0/nv12、win_img0/i420；280×175：win_img50/nv12 —— 同样全量验证。
- 错误路径（小帧）：magic、version、非法 flags、slice_rows、total_tags 不一致、截断、尾随、非法 tag 0x04、未初始化 INDEX 等；hot 的返回码与 fast 逐一相等（`expect_err` 交叉核对）。
- **fuzz 状态等价**：64×64/nv12 pattern2 与 48×3/rgb24 pattern1，对 direct/fifo/none 码流做**所有前缀长度截断**（从 0 到 size−1），对 direct 码流做逐字节采样 3 个 bit 的单 bit 变异；hot 与 fast 必须返回相同状态码；任何成功解码的输出必须相同。专门覆盖内联 RAW/DIFF2 的边界分支与 elision 的回退路径。
- bench 的每个计时样本结束后都 self-verify 输出 == 原图（见 1.2），三轮 7 场景全部通过。

## 4. 结果

### 4.1 延时/吞吐与每条指令（3 轮 25-sample 中位数）

| 场景 | instr/B fast→hot (none) | instr/B fast→hot (direct) | branch miss/B fast→hot (none) | hot-none TSC cyc/B | hot-none instr/块 | hot-none TSC cyc/块 |
| --- | --- | --- | --- | ---: | ---: | ---: |
| photo/nv12 | 2.49→2.43 | 7.09→2.43 | 0.0038→0.0035 | 0.675 | 38.9 | 10.8 |
| photo/i420 | 2.44→2.36 | 7.05→2.39 | 0.0039→0.0035 | 0.643 | 37.7 | 10.3 |
| ui/nv12 | 3.99→1.13 | 4.21→1.21 | 0.0009→0.0004 | 0.345 | 18.2 | 5.5 |
| noise/nv12 | 3.99→1.84 | 9.24→1.85 | 0.0004→0.0004 | 0.589 | 29.5 | 9.4 |
| real win_img28/nv12 | 7.26→2.51 | 10.69→6.34 | 0.0204→0.0193 | 1.118 | 40.2 | 17.9 |
| real win_img28/i420 | 7.13→2.44 | 10.60→6.27 | 0.0201→0.0194 | 0.988 | 39.0 | 15.8 |
| real win_img0/nv12 | 11.89→2.80 | 14.67→6.30 | 0.0144→0.0127 | 1.042 | 44.8 | 16.7 |

（TSC cyc/B 与 HW cyc/B 的区别见 SUMMARY 主表：WSL 虚拟化下两者比值随频率约 0.9–1.3；hw cycles/B 一般比 TSC 高 8–20%。TSC cyc/块 = TSC cyc/B × 16。

### 4.2 标签占比（direct 码流；fifo/none 各场景与 direct 接近，详细在 SUMMARY §2）

| 场景 | 满块数 | RUN | INDEX | DIFF2 | DIFF4 | RAW | bpp direct / fifo / none |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| photo/nv12 | 98,304 | 0.00% | 0.00% | 0.27% | 93.30% | 6.43% | 7.128 / 7.128 / 7.128 |
| ui/nv12 | 98,304 | 84.65% | 13.38% | 0.00% | 0.40% | 1.58% | 0.964 / 0.754 / 2.313 |
| noise/nv12 | 98,304 | 0.00% | 0.00% | 0.00% | 0.00% | 100.00% | 12.750 / 12.750 / 12.750 |
| real win_img28/nv12 | 864,000 | 16.33% | 1.71% | 28.70% | 43.35% | 9.91% | 5.402 / 5.396 / 5.458 |
| real win_img28/i420 | 864,000 | 16.33% | 1.71% | 28.70% | 43.35% | 9.91% | 5.402 / 5.396 / 5.458 |
| real win_img0/nv12 | 864,000 | 22.97% | 2.44% | 59.23% | 7.75% | 7.62% | 3.906 / 3.903 / 3.986 |

### 4.3 每块成本（hot-simd-none，按 16 B 满块，三轮中位）

| 场景 | instr/块 | TSC cyc/块 | HW cyc/块 | miss/块 | miss 占 TSC 周期(15 cyc/miss 粗估) |
| --- | ---: | ---: | ---: | ---: | ---: |
| photo/i420 | 37.7 | 10.3 | 12.4 | 0.055 | 8% |
| photo/nv12 | 38.9 | 10.8 | 12.7 | 0.055 | 8% |
| ui/nv12 | 18.2 | 5.5 | 6.2 | 0.007 | 2% |
| noise/nv12 | 29.5 | 9.4 | 11.0 | 0.006 | 1% |
| real/win_img0/nv12 | 44.8 | 16.7 | 18.5 | 0.204 | 18% |
| real/win_img28/i420 | 39.0 | 15.8 | 18.7 | 0.310 | 29% |
| real/win_img28/nv12 | 40.2 | 17.9 | 19.8 | 0.309 | 26% |

### 4.4 与 fastpath 发布旧值对照

见 `results/SUMMARY.md` §6。要点（MP/s，旧 fastpath 轮 → 本次 hot 三轮中位）：

- photo/nv12：direct 1035.1→3498.8（3.38×，instr/B 7.09→2.43）；fifo 2851.7→3583.7（1.26×）；none 3547.3→3554.5（1.00×，instr/B 2.49→2.43）。
- ui/nv12：direct 2367.0→6245.2（2.64×）；fifo 2525.5→6683.1（2.65×）；none 2552.5→6958.0（2.73×，instr/B 3.99→1.13）。
- noise/nv12：direct 972.8→4276.4（4.40×）；fifo 2279.0→4097.6（1.80×）；none 2106.0→4076.9（1.94×）。
- real win_img28/nv12：direct 651.2→948.2（1.46×）；fifo 995.7→1884.8（1.89×）；none 1059.5→2145.8（2.03×）。
- 同轮 fast-simd 基线（§0 表）与旧值相差约 ±5–15%，在负载波动范围内；倍数判断用同轮 A/B 更稳妥。

## 5. 瓶颈分析

### 5.1 “标签占比与成本”解释

- **photo（93.3% DIFF4 + 6.4% RAW）**：hot-none 38.9 instr/块、10.8 TSC cyc/块（约 3.55 G）。DIFF4 路径 ≈ 20 条 SSE 指令 + 4 条 `bcast_last`；每块 instruction 数已接近“解码+存储的最小值”。branch miss/块仅 0.055。
- **ui（84.65% RUN + 13.38% INDEX + 0.40% DIFF4 + 1.58% RAW）**：hot-none 18.2 instr/块、5.5 TSC cyc/块（约 7 G）。RUN 就是一次 16 B 向量 store；INDEX 是字典 16 B load + store + `bcast_last`。基本是吞吐上限（每块约 5.5 周期，主要是循环/分支/标签加载与 stores）。
- **noise（100% RAW）**：hot-none 29.5 instr/块、9.4 TSC cyc/块（约 4.1 G）。RAW 路径包含 load/store、`bcast_last`（4 条）、边界检查、`tags++` 与分支。再往上需要减少每块固定开销（`bcast_last` 的 SSSE3 `pshufb`、边界检查外提）。
- **真实 4K（win_img28/nv12：43% DIFF4、29% DIFF2、16% RUN、10% RAW、1.7% INDEX）**：hot-none 40.2 instr/块、17.9 TSC cyc/块（2.15 G）。instruction 数与 photo 相近（40 vs 39），但 TSC 周期多约 66%（17.9 vs 10.8）。差额主要来自：**branch miss 0.308 次/块**（photo 0.055），按一次 ~15–20 周期 = 4.6–6.2 周期/块；再叠加 4K 的流 6.2 MB + 输出 13.8 MB 超过 L2（256 KB），TLB/预取/缓存比 1024² 工作集差。`win_img0`（59% DIFF2 + 23% RUN）instruction 更高（44.8）但 branch miss 更低（0.204），TSC 周期 16.7。
- **direct 模式（真实图）**：DIRECT 在 82% 的块（DIFF2+DIFF4+RAW）写字典，每块 FNV-1a 需要 16 次串行 `(h^b)*prime`，`imul r64` 延迟 3 周期、`xor` 1 周期 → ≥64 周期链/写块，按 82% 加权 ≈ 52 周期/块 → 在 3.6 GHz 理论约 **0.85–1.0 G MP/s**；实测 0.95–1.02 G（win_img28/nv12 948.2、win_img0 1021.5）。因此 direct 4K 达不到 2–4 G 是**与语义绑定的 FNV 延迟上限**，不是内联能解决的。
- **FIFO（真实图）**：无 FNV，仍有每写块 `dict` 16 B 存储 + `wptr`/`valid` 记账（instr/B 2.98 vs none 2.51，约 +7.5 条/块），MP/s 1685–2000。它比 none 低 10–20%，但在 4G 目标以下。
- **字典省略**：对 photo/noise 的 direct/fifo 把 FNV/存储开销完全去掉（instr/B 从 7.09/3.03 降到 2.43/2.44；noise direct 9.24→1.85），并让它们与 none 同速。对含 INDEX 的 UI/真实图会回退正常路径，不改变速度（UI 依然 >6 G 是因为内联）。

### 5.2 对“优化后真实 4K/UI/noise 是否能接近 2–4 G”的逐项回答

| 场景 | 结论 | 主导限制 |
| --- | --- | --- |
| UI/nv12 | **是**（6.2–7.0 G，三模式） | RUN/INDEX 向量读写的固定每块成本（~5 周期/块） |
| noise/nv12 | **是**（4.1–4.3 G，三模式，含字典省略） | 每块约 30 条指令的 RAW 路径固定开销；SSSE3 的 `bcast_last` 还能再省 |
| photo/nv12 | **是**（3.5–3.6 G，三模式）；none 与 fastpath 持平、direct/fifo 靠省略提速 | DIFF4 前缀和 + 每块固定开销 |
| 真实 4K none | **边缘达到**（win_img28/nv12 2.15 G、i420 2.43 G、win_img0 2.30 G） | 混合标签分支预测失败（0.20–0.31 miss/块，占 18–29% TSC）+ 4K 工作集 |
| 真实 4K fifo | **未达**（1.88–2.00 G，i420 1.97、win_img0 2.00 临界） | 上述 + 字典写 16 B 存储/记账（+7.5 条/块） |
| 真实 4K direct | **不可达**（0.95–1.02 G） | FNV-1a 16 次串行 imul 的延迟上限；除非流无 INDEX（可省略）或改字典规则（FIFO/新哈希） |

## 6. 局限

- 单机 WSL2 虚拟化（i9-9900K）；运行期间同机另一工作流占用 CPU1（loadavg 1.95–2.18），三轮 MP/s 跨轮波动约 ±10–20%（SUMMARY 主表列出了每轮值）；instr/B 基本稳定（同一实现跨轮几乎相同）。绝对吞吐只作同机相对参考。
- `perf_event_open` 的 branch-miss 和 cycles 受虚拟化与频率影响；§5 的“15–20 周期/miss”是经验粗估，不是精确归因。
- elision 仅接入 4:2:0 的 SIMD 全几何快速循环（W%32==0、H 偶）；RGB24 与 generic geometry 的 SIMD 路径仍用普通树（正确性已验证，但未做省略）。有 INDEX 的流会多跑“首次 INDEX 之前”的投机前缀（成本小但非零）。
- 解码器只支持 fastpath 同款固定基线码流（单 Slice、LEFT、DIFF2/DIFF4/RAW/RUN/INDEX、三种字典模式）；不支持 3/5/6 bit 档、RGB 变换、2D 预测、长匹配、Tag 分组等。错误码语义与 fastpath 对齐，但未覆盖 prototype 的全部畸形组合；fuzz 只验证 hot 与 fast 状态一致。
- SWAR/SSE2 依赖小端 x86；未测 AArch64；SSSE3/AVX2 未实测（仅设计讨论）。
- 分析用的吞吐是单线程；多 Slice/多线程不在本任务范围。

## 7. 文件清单

- `qn_hot_decode.hpp`：优化后的解码器（namespace `qnhot`；sha256 `67f62df4b2c449e5207658bfe489e79312b779073b046c664ec726743876ef4f`）。
- `hotpath_test.cpp`：正确性/错误路径/fuzz 测试（61,443 checks）。
- `hotpath_bench.cpp`：基准（fastpath 旧 SIMD 与新 SIMD 同轮 A/B + 基线 ops）。
- `build.sh`、`run_all.sh`、`make_tables.py`：构建、一键复现与汇总。
- `results/hotpath_bench_o2_sse2.json`、`_repeat1.json`、`_repeat2.json`：3 轮原始 JSON；对应 `.log`；`results/hotpath_test.log`；`results/SUMMARY.md`（自动表）；`results/ENV.txt`。
- 编译产物：`bin/qoi-next-research/build-hotpath/{hotpath_test,hotpath_bench,qoi_next_proto.o}`（不入库）。
