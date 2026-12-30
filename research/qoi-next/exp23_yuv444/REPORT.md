# 第23轮隔离实验：QNC4 块核扩展到 YUV 4:4:4（I444 / YUVA444P）

状态：**隔离实验完成，冻结 E+（release22）未改动**。结论先行：压缩率 **明确 Go**（449 项派生集 I444 32×1 **5.1664 bpp**，相对 QP **6.2482 bpp 省 17.31%**，远低于 Go 线 5.62 bpp）；正确性/SIMD/420 零回退全部通过；但**行数预算否决并入现行 QNC4**（仅 32×1 也需 **1,560 counted > 1,400 止损线**，双几何 1,755），且同台短筛 I444 解码比 QP 的 **1.25× Go 线处于边界噪声**（三次中位 1.246×，范围 1.209–1.293×；编码中位 1.045×，0.982–1.227×）。没有任何压缩/速度/420 的 No-Go 触发；按本轮完整 Go/No-Go 表，**正式判定为“未达 Go（行数否决，吞吐边界待静默复测），不进标准、不重开 E+ 封板”，归档为高价值研究结果**。若用户明确放宽 QNC4 预算并接受 32×1-only + 统一 trait 重构与规范重排，可再进入方案 A 评审。

所有写入仅限 `research/qoi-next/exp23_yuv444/` 与 ignored `bin/qoi-next-research/build-exp23-yuv444/`；未 git add/commit/stage；未修改 release22 / c99ref21_* / qnc4-spec22 / wide22 / gate22。

## 1. 原型与码流语法

复制 `release22/ext_yuv/qoi_yuv.h` → `qoi_yuv444_exp.h`（原文件 SHA-256 `553f4bb6…` 不变）。16 样本 SWAR 块原语（`qn_plan/qn_emit/qn_enc_core/qn_dec16/qn_dec_tail/qn_dec_blk`，tag 0..15、HALF_FIXED tag15、SPARSE/ESC 等）**逐字节未改**：提取 `#define QN_LO` 至 Alpha 子头注释前的 29,181 字节代码块，冻结版与本实验版 SHA-256 同为 `940fd421aa849e1e54eb2efb8dc98b314dcbc387b7d3ddfa429fe25c2b22dd24`（`results/block_code_identity.txt`）。

容器沿用 QNC4 14 B 头（`QNC4`+flags+hflags=0+LE32 w+LE32 h）；实验 flags：`0x81`=I444 32×1、`0x95`=YUVA444P 32×1、`0x89`=I444 16×1、`0x9D`=YUVA444P 16×1；旧 flags `0x01/0x15/0x41/0x55` 保持原义。旧 QNC4 解码器对四个新 flags 返回 `ERR_FLAGS`（实测 `results/old_reject.txt`），不会静默误解。实验 API 枚举 `QOI_NEXT_I444=6, YUVA444P=7, I444_16=8, YUVA444P_16=9`；C 名 `qy_yuv_encode/qy_yuv_decode` 直接按 flags 分派。

### 1.1 32×1 六块（推荐几何）
- 原始布局：I444 = Y(U,V,A 各为 W×H 紧排平面，无 padding)；YUVA444P 多一个全分辨率 A 平面。`ngx=ceil(W/32)`，`ngy=H`；每组 `x0=32·gx`，`pw=min(32,W−x0)`，`n0=min(pw,16)`，`n1=max(pw−16,0)`（0..16）。Y/U/V/A 都按同一 x0/pw 取两半（U/V 不再半分辨率），尾组 `pw<32` 时 `n0/n1` 走既有 `qn_enc_block/qn_dec_block`（p<16 用短块语义）。
- 普通组头（kind 0/3）：**4 B 小端**，全部 32 bit 用满、无保留位：`bits0..1=kind`，`bits2..6=Y0 field`，`7..11=Y1`，`12..16=U0`，`17..21=U1`，`22..26=V0`，`27..31=V1`；field = `pred | (tag<<1)`，pred=0 LEFT / 1 UP，tag=0..15 原块 tag。若 `n1==0`，Y1/U1/V1 三 field 必须为 0，否则 GRAMMAR。
- 载荷顺序：`Y0, Y1, U0, U1, V0, V1`（各块按 tag 原语法），kind=3 时再跟 **422 的 2 块 Alpha 子头**（`qn_enc_alpha/qn_dec_alpha` sy=1：am0 UP-copy（需 gy>0）、am1 CONST+1 值字节、am2 2 B 两字段且高 4 bit 必须 0、am3 1 B `2b am|1b slot|5b field`）；kind=3 仅 YUVA 合法，I444 出现即拒绝。kind=0 且 YUVA 时 A 按 LEFT 预测逐像素填（A 与左邻一致）。
- `kind=1` 跨行 zero-run：1 B token `1|dir<<2|count<<3`（count 1..31；count=31 再读 1 B 得 31..286），dir=0 LEFT（每平面等于左邻/行首 0）、dir=1 UP（复制上一行同 x）；每 token 覆盖 count 个 32×1 组（最大 286 组 = W=9152 宽一行）。`kind=2` 短组：1 B `2|achg<<3|yup<<4`，bits2/5/6/7 必须 0；YUV（含 A 当 achg=0）为 LEFT-zero（yup=0）或 UP-copy（yup=1，gy>0）；achg=1（仅 YUVA）后跟上述 2 块 Alpha 子头，yup=1 在 gy=0 拒绝。
- 行首 `gx=0` 所有平面的 LEFT 基值恒 0（rowzero 自带）；UP 仅 gy>0，且块内 `pred=1` 首行由 `qn_dec16/dec_tail` 拒绝。

### 1.2 16×1 三块（对照几何）
- `ngx=ceil(W/16)`，`ngy=H`，每组 `x0=16·gx`，`pw=min(16,W−x0)`（1..16）；`1Y+1U+1V([+1A])`，每平面一块。
- 普通组头 3 B 小端：`bits0..1=kind`，`2..6=Y`，`7..11=U`，`12..16=V`。I444：`bits17..23` 必须全 0。YUVA：kind=0 时 `bits17..23` 必须全 0（A 随 LEFT）；kind=3 时 `bits17..21` 复用为 **A 块 field**（pred|tag<<1），`bits22..23` 必须 0。kind=3 仅 YUVA；载荷顺序 `Y,U,V[,A]`（A 载荷在 kind=3 时最后写）。
- `kind=1` zero-run / `kind=2` 短组 token 语义同 32×1，但每组覆盖 16 px×各平面。kind=2 且 achg=1 时用 **单块 1 B Alpha 子头**：`am=0`（a0==0，UP-copy，需 gy>0）、`am=1`（a0==1+值字节，CONST）、`am=3`（a0=`3|(field<<3)`，bit2 必须 0，5b field 后跟块载荷）；**am=2 一律拒绝**；非 YUVA 的 achg / 首行 yup 拒绝。
- 与原型设计一致：16×1 不额外使用 A 子头字节在普通 kind=3；只有短组 achg 才用 1B 子头。

### 1.3 解码器负向严格性
16×1 保留位（bits17..23、22..23、kind0 bits17..21）、32×1 空半块 field 非 0、kind2 保留位 `0xE4`、非 YUVA 的 kind3/achg、首行 kind2 yup、首行块 UP、zero-run count=0/超尾/扩展字节截断、任意前缀截断、尾随字节、alpha 子头所有非法 am/截断/高位/空槽、容器未知 flags（0x83/0x91）、hflags!=0、头截断——全部返回错误（`tests_exp23.c`）。

## 2. 数据与基线

- 449 项派生数据：`bin/data` 的 292 rgb24 + 157 rgba32（总 **1,227,064,457 像素**，其中 rgb24 1,104,573,212 = 90.0%，rgba32 122,491,245 = 10.0%）。按冻结 `monotonic444.c` 的同一整数公式逐像素派生全分辨率 Y/U/V/A（BT.601 limited-range；rgb24 的 A=255）。**非原生 4:4:4 采集数据；QOY 无 4:4:4 模式，因此没有 QOY444 上游基线**。
- QP 基线同源复算：`real_check_exp23.c` 内联只读 release22/core 头，对每项重新 `qpu_encode_planar444`，与 `c99ref21_yuv/results/monotonic.csv` 的 `i444/yuva444p` 列逐项比对 **449/449 相等（qp_mismatch=0）**；合计 **I444 958,362,300 B = 6.2482 bpp，YUVA444P 965,086,381 B = 6.2920 bpp**，与冻结发布值一致。
- 同源单调性（`results/compression_summary.json`）：I420 3.4042 < I422 4.0884 < exp23 I444 5.1664 < QP I444 6.2482 bpp；YUVA420P 3.4334 < YUVA422P 4.1195 < exp23 YUVA444P 5.1975 < QP YUVA444P 6.2920 bpp。
- 速度/对照子集：102 项固定子集（复用 `c99ref21_yuv/results/timing_422_subset_ids.txt`，覆盖 30 类；40,399,915 px；I444 raw 121,199,745 B，YUVA raw 161,599,660 B；见 `results/subset_102.json`）。

## 3. 正确性

| 项目 | 结果 | 证据 |
|---|---|---|
| 合成/边界/负向测试 O2，x86-64 `-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` | **checks=5889 failures=0** | `results/tests_o2.txt`；源 `tests_exp23.c` |
| 同测试 ASan+UBSan（O1） | **5889 / 0**，退出 0 | `results/tests_san.txt` |
| aarch64 交叉严格编译（零告警静态） + QEMU(cortex-a76) | **5889 / 0** | `results/tests_aarch64_qemu.txt`、`results/logs/strict_tests_aarch64.txt`(0 B) |
| 449 项派生数据 4 变体（I444/YUVA444P × 32×1/16×1）全量回环 O2 | **1,796 流 0 失败**；`SUMMARY items=449 bad=0 rt_fail=0 qp_mismatch=0` | `results/real_o2_444.txt`、`results/real_o2_444.csv` |
| 容器 API（`qoi_next_encode/decode`）回环（每 8 项抽 1 项 × 4 格式 + 合成往返矩阵） | 0 失败 | `real_check_exp23.c`、`tests_exp23.c` |
| ASan+UBSan 派生抽样 61 项 × 4 变体 | **0 失败**（items=61） | `results/real_san_444.txt` |
| aarch64 QEMU 派生抽样 18 项 × 4 变体 | **0 失败**（items=18） | `results/real_aarch64_qemu_444.txt` |
| simd17 AVX2 / NEON 60,612 块对拍重跑 | **0 failures, PASS** ×2 | `results/simd17_equiv_avx2.txt`、`results/simd17_equiv_neon_qemu.txt` |
| 冻结块原语未改 | 29,181 B 代码块 SHA-256 相同 | `results/block_code_identity.txt` |
| 旧 QNC4 解码器拒绝 444 flags | 四个 flags `parse=4/decode=4 ERR_FLAGS`，旧 flags 接受 | `results/old_reject.txt` |

合成矩阵覆盖宽 1,2,3,4,5,7,8,9,15,16,17,23,31,32,33,47,48,49,63,64,65,95,96,97,127,128,129 × 高 1,2,3,4,5,7 × 4 flags × 8 图案（零、常量、渐变、随机、行复制、低频残差、稀疏 alpha、A=0 隐藏非零 YUV）；另加 10,000×2 长 zero-run、64×600 长 UP-run、YUV UP+alpha 变化短组、am0/1/2/3 两半 alpha 覆盖、420/422 回归往返。

## 4. 压缩率

全 449 项（字节含 QP 12 B / exp23 14 B 容器头；exp23 数字为 payload+14 B/项；QP 源列含头）：

| 分组 | 项/像素 | exp32 I444 | YUVA444P | exp16 I444 | YUVA444P | QP I444 | QP YUVA444P | 32×1 I444 节省 |
|---|---|---|---|---|---|---|---|---|
| 全部 | 449 / 1,227,064,457 | **792,433,217 B / 5.1664 bpp** | **797,210,380 / 5.1975** | 844,345,973 / 5.5048 | 847,967,929 / 5.5284 | 958,362,300 / 6.2482 | 965,086,381 / 6.2920 | **17.31%**（YUVA 17.39%） |
| rgb24（不透明源） | 292 / 1,104,573,212 | 738,474,587 / 5.3485 | 738,808,580 / 5.3509 | 787,238,991 / 5.7017 | 787,239,283 / 5.7017 | 902,996,456 / 6.5401 | 902,996,456 / 6.5401 | **18.22%** |
| rgba32（含真实 alpha） | 157 / 122,491,245 | 53,958,630 / 3.5241 | 58,401,800 / 3.8143 | 57,106,982 / 3.7297 | 60,728,646 / 3.9662 | 55,365,844 / 3.6160 | 62,089,925 / 4.0551 | **2.54%**（YUVA 5.94%） |

注：`results/real_o2_444.txt` 的 `BYTES/BPP` 来自 headerless 核心 payload（如 I444 32×1 为 792,426,931 B / 5.1663 bpp）；上表与 `compression_summary.json` 为每项加 14 B QNC4 容器头的对等口径（I444 32×1 为 792,433,217 B / 5.1664 bpp，差 6,286 B）；QP 列来自 `qpu_encode_planar444`，含 12 B 头。

逐项胜负（32×1 I444 vs QP I444，容器对等口径）：全 449 项 **胜 210 / 负 239 / 平 0**；rgb24 **胜 160/292**，rgba32 **胜 50/157**。即 32×1 并非逐项占优：大尺寸自然/游戏 rgb24 项带来巨大总量优势，而小图标/UI/透明项 QP 的 INDEX64 常更小。16×1 逐项胜 166 / 负 283（I444），总量 5.5048 也优于 QP（11.9% 节省），但比 32×1 差 0.3385 bpp（相对 6.2%）。

LZ4 对照仅为 **raw block level1（acceleration=1，非 Frame）**，子集 102 项 bpp：LZ4 I444 5.6698 / YUVA 5.8524；exp32 I444 **3.4580**（比 LZ4 小 **39.0%**）/ YUVA 3.6024（小 38.4%）；QP I444 3.5941 / YUVA 3.7933；exp16 I444 3.6565 / YUVA 3.7722。注意该子集偏多类别混合（QP 压缩率在这里 3.59 bpp，远低于全量 6.25），**权威压缩率以全 449 项表为准**；子集仅用于同台吞吐/相对 LZ4 筛查。

Go/No-Go（压缩率）：I444 5.1664 ≤ 5.62 → **Go**；>5.93 No-Go 未触发（YUVA 5.1975 同样达标）。

## 5. 吞吐短筛（非最终）

方法：WSL2 gcc 16.2.1 `-O2`，Intel i9-9900K 16 vCPU；`sched_setaffinity` 绑核 CPU9 或 CPU11；`CLOCK_MONOTONIC_RAW` 计时；`perf_event_open` 同时读 HW instructions 与 CPU cycles（exclude_kernel/hv，所有运行 `hw_ok=1`）；每轮时间窗 ≥ target_ms（3×80 / 5×80 / 7×80 ms），窗内反复遍历 102 项；MB/s 与 instr/B、cycles/B 的分母均为 `bench_exp23.c` 的 `raw_n`——**源图布局字节数**（rgb24 3 B/px、rgba32 4 B/px；102 项合计 **133,677,890 B ≈ 133.68 MB**），8 个配置统一使用同一分母。该分母既非 I444 真实 raw（121,199,745 B）也非 YUVA 真实 raw（161,599,660 B）：因此表中 I444 绝对值相对真实高估 **+10.30%**、YUVA 相对真实低估 **−17.28%**；同一布局内（exp23/QP、exp16/exp32、exp23/LZ4 等）比值分子分母同源消去，结论不受影响；跨布局绝对每字节值不可直接比较。按真实 raw 换算：**I444 32×1 真实 编约 642–695 / 解约 1143–1217 MB/s；YUVA 32×1 真实 编约 849–874 / 解约 1456–1527 MB/s**（三轮中位换算；instr/B、cycles/B 换算因子同向：I444 表值 ×1.103、YUVA 表值 ×0.827，同布局比值不变）。exp23 与 QP 均测**核心整图编码/解码入口**（输出/输入为调用方缓冲，无 malloc/free）：exp23 用 headerless `qy_yuv_encode/decode`（bpp 另加 14B 头），QP 用 `qpu_encode_planar444/qpu_decode_planar444`（流内含 12B 头）；LZ4 为 raw block level1。与 bench_yuv 的 public API（含 malloc/头）口径不同，数字不可直接与旧 407/559 参考值混用绝对值；同台比值与 instr/cycles 是本轮判据。

| run | 环境 | exp32 I444 编/解 MB/s | QP I444 编/解 | 比值 编/解 | exp32 YUVA 编/解 | QP YUVA 编/解 | 比值 编/解 | exp16 I444 编/解 | exp16 YUVA 编/解 | LZ4 I444 编/解 |
|---|---|---|---|---|---|---|---|---|---|---|
| run1 `bench_102.json` | CPU9, 3×80ms, loadavg 0.97 | 743.78 / 1261.14 | 606.11 / 1043.17 | **1.227 / 1.209** | 702.48 / 1263.37 | 586.37 / 782.98 | 1.198 / 1.614 | 675.29 / 1317.64 | 505.50 / 846.21 | 1033.30 / 4362.32 |
| run2 `bench_102_cpu11_5x.json` | CPU11, 5×80ms, loadavg 0.98 | 708.34 / 1342.02 | 721.47 / 1037.90 | **0.982 / 1.293** | 722.69 / 1204.77 | 624.69 / 858.41 | 1.157 / 1.403 | 719.93 / 1305.80 | 650.34 / 1266.12 | 1235.37 / 4570.56 |
| run3 `bench_102_cpu9_7x.json` | CPU9, 7×80ms, loadavg 0.55 | 766.71 / 1285.24 | 733.63 / 1031.15 | **1.045 / 1.246** | 704.86 / 1214.70 | 591.97 / 899.61 | 1.191 / 1.350 | 721.36 / 1290.08 | 667.79 / 1204.18 | 1116.98 / 4648.55 |

instr/B（三次运行完全一致，确定性指令数）：exp32 I444 **编 10.58 / 解 6.11**；QP I444 编 12.11 / 解 6.22（exp32 编 −12.6%，解 −1.8%）；exp32 YUVA 11.55 / 6.55；QP YUVA 14.24 / 7.64（−18.9% / −14.3%）；exp16 I444 12.73 / 6.53；exp16 YUVA 13.77 / 7.00；LZ4 I444 4.99 / 1.78；LZ4 YUVA 5.40 / 1.92。cycles/B run1（CPU9）：exp32 I444 5.50 / 3.17，QP I444 6.59 / 3.96；exp32 YUVA 5.89 / 3.23，QP YUVA 6.95 / 5.13；run3 为 5.48 / 3.31 vs 5.78 / 3.98（YUVA 5.81 / 3.37 vs 6.99 / 4.63）。`results/` 中每次 JSON 记录全部轮次与 loadavg。

解读：
- 同台比值：I444 32×1 对 QP 编码 1.227 / 0.982 / 1.045（**中位 1.045×**，2/3 达 ≥1.0；最低 0.982 仅差 1.8%，且 QP 自身 606→721→734 MB/s 波动明显）；解码 1.209 / 1.293 / 1.246（**中位 1.246×**，1/3 达 ≥1.25；全部 ≥1.10 No-Go 线）。YUVA 32×1 对 QP YUVA：编码 1.198 / 1.157 / 1.191（中位 1.191），解码 1.614 / 1.403 / 1.350（中位 1.403）→ **YUVA 稳健通过编/解 Go 线**。
- 对设计文档参考值 407/559 MB/s：表口径 exp32 I444 编码 708–767、解码 1261–1342 MB/s（三轮区间，源图布局分母）；按 I444 真实 raw 换算为编码约 642–695（407 参考的 1.58–1.71×）、解码约 1143–1217（559 参考的 2.04–2.18×）；但子集与旧参考夹具不同，只能作量级参考。
- 32×1 vs 16×1：32×1 bpp 5.1664 vs 5.5048（少 6.2%），instr/B 10.58/6.11 vs 12.73/6.53（少 17%/6%），速度为同量级且有噪声（run1 编 1.10×、解 0.96×；run3 编 1.06×、解 1.00×）→ **32×1 在压缩率与指令数上明确胜出，推荐 32×1**。
- 头密度核对：32×1 普通组 4 B / 96 raw B = **0.333 bpp**，与 I420（4 B/96 B）相同、低于 I422（3 B/64 B = 0.375 bpp）；每组件数 6（与 I420 相同）且字段 6×5b 用满 32 bit 零浪费。16×1 为 3 B/48 B = **0.500 bpp**（约为 32×1 的 1.5×）。因此 32×1 的头开销与预期一致地回落到 420 水平，实测 instr/B 与 cycles/B 优于 QP 像素核对齐。
- Go/No-Go（吞吐）：No-Go 编码 <0.85× 与解码 <1.10× **三次均未触发**；Go 编码 ≥1.0× 中位通过但一次 0.982 边界；Go 解码 ≥1.25× 中位 1.246 差 0.3%（属非最终短筛噪声/频率波动，需静默复测）。**吞吐判定：无 No-Go，Go 线边界未稳定闭合（YUVA 子项稳健 Go）**。

## 6. 420/422 副作用

- 用同一 `enc_digest.c` 分别以冻结 `release22/ext_yuv/qoi_yuv.h` 与实验头编译，对 `build-c99ref21-yuv/derived/manifests` 的 449 项分别全量编码 i420/yuva420p/i422/yuva422p 并比较 `qoi_next_encode` 完整流字节（含 14B 头）：
  - i420 449 项 **522,141,951 B**、yuva420p **526,627,097 B**、i422 **627,084,216 B**、yuva422p **631,860,561 B**；四布局 ref/exp 的逐布局 FNV-1a 哈希与字节完全一致（`diff` 退出 0；`results/side_*_{ref,exp}.txt`）。
- perf14 public 插件（`exp23_plugin.c` 仅暴露 420 ABI）对比冻结 `ref21yuv.so`：`results/timing_420_side_effect.json`：
  - i420_strat 25 项：流字节逐项相同；encode instr/B 18.376→18.364（0.9994×），decode 10.851→10.869（**1.0017×**）；MB/s 比 0.9970 / 1.0302（loadavg 1.48→1.44）。
  - yuva_strat 32 项：流字节逐项相同；encode instr/B 8.173→8.135（0.9954×），decode 4.519→4.504（0.9968×）；MB/s 比 0.9665 / 1.0946（loadavg 1.44→1.44）。
  - 判决：420 bytes **0 diff**，instr/B 最大退化 **+0.17%**（decode i420）≤ 1.0% Go 线、远小于 1.5% 止损；**无 420 副作用**。

## 7. 行数账本与 QP 去 YUV 消融

tools18 `count_lines18.py`：

| 文件 | counted | 分号 | bytes | 备注 |
|---|---|---|---|---|
| QNC4 冻结 `release22/ext_yuv/qoi_yuv.h` | 1,382 | 916 | 58,033 | 已超 1,350 目标、距 1,400 止损 18 行 |
| exp23 实验头（32×1+16×1+容器） | **1,755** | 1,179 | 75,171 | 相对冻结 **+373 counted** |
| 仅 32×1（脚本删 16×1 块+alpha1/enum/flags 后的临时副本实测） | **1,560** | — | — | **+178 counted**（临时副本在 ignored build，未公开） |
| 仅 16×1 | **1,606** | — | — | **+224 counted** |
| QP 冻结 `release22/core/qoi_unified.h` + `qoi_unified_core.h` | 503 + 247 = **750** | 205 + 152 = 357 | 22,677 + 9,875 = 32,552 | 7/7 PASS |
| QP RGB-only 消融 `qp_rgb_ablation/` 两头 | 340 + 222 = **562** | 143 + 143 = 286 | 14,139 + 9,013 = 23,152 | **−188 counted（−25.1%）**，−71 分号、−9,400 B；落在设计估算 550–570；7/7 账面仍 PASS（340/222 各自 ≤800） |

结论：即使**只保留 32×1** 的当前原型也 1,560 counted，**突破 1,400 止损线并超过设计 Go 线的 1,450**；双几何 1,755 更远超。必须注意：原型为清晰/隔离把 444 循环独立复制于 `qn_encode_sy/dec_sy` 之外；若未来按设计把 444 做成 `sx=1` 的采样 trait 合并进现有 420/422 共享循环（而非复制），预计可显著低于 +178（neon 估算 ~40–60 行，即 ~1,420–1,442，仍 >1,400 止损，接近 1,450）。**本轮未实现该重构，因此行数账本以实测原型为准；无论哪种，当前 1,400 止损不能通过，必须用户放宽预算或进一步重构/裁剪。** 2 页 PDF 未重排验证；现有 QNC4 PDF 已在 7.6pt 正文/6.9pt 表格/4.5–5.5mm 边距下限，增加 444 flags/几何且保持 2 页可行性存疑，须规范作者压缩后才可承诺。

### 7.1 QP 去 YUV 消融（未来方案 A：QP 纯 RGB + QNC4 全 YUV）
- 在 `qp_rgb_ablation/` 复制冻结两头，删除：YUV trait 变换（`qpu_dd_*_yuv`）、`qpu_planar_load/store/fill/upcopy/up_ok`、`planar444` 编码/解码与公开 API、view 的 yuv3/yuv4 与 `qpu_view.model`/MODEL_YUV444 分支；`qpu_parse` 只接受 model=RGB(0)。RGB/RGBA 路径逻辑未变（容器字节仍是 `QP`+channels+model0）。
- **256 项 RGB/RGBA 字节等同**：perf14 六集（rgb_full59、rgb_strat、rgba_full148、rgba_strat、bear_rgba、new4_rgba，合计 256 项）冻结 vs 消融：`TOTAL items=256 bytes=504,117,674 hash=dd6d7fd4a9e63faa fails=0`，输出逐字节相同（`results/rgb_ablation_ref.txt` 与 `rgb_ablation_ablation.txt` 相同；与 wide22 报告的 504,117,674 B 吻合）。
- **短筛 instr/B 不退化**（perf14 public 插件 `qpu21.so` vs `qpu_ablate.so`，CPU9 3×80ms，loadavg 1.76）：`rgb_strat` encode instr/B 16.697→16.697（**1.0000×**）、decode 10.326→10.326（1.0000×）；`rgba_strat` encode 4.147→4.147、decode 2.518→2.518（各 1.0000×）；MB/s 比率在 0.95–1.05 噪声内（`results/timing_rgb_ablation.json`）。证明删 YUV 不改变 RGB/RGBA 指令计数、无性能回退。
- 决策账本：QP 收缩后 **562 counted**（≪800，2 页宽松），RGB 行为零变化；代价是 QP 规范/头要删 I444/YUVA444P、主标准语义变更并重发 release（方案 A 的全部验证成本），且 QNC4 需吸收 444（+178~+373 counted → 1,560~1,755，仍破 1,400）。因此若用户接受“QP 纯 RGB + QNC4 32×1-only 且预算上调至 ~1,560+（或统一 trait 重构到 ≤1,450）”，方案 A 的代码账本成立；否则应先封板归档。

## 8. Go / No-Go 判定

| Go 条件（设计 §4） | 实测 | 判定 |
|---|---|---|
| 449 项回环 0 失败 | 449×4 变体 + 容器抽样 0 失败；5889 合成/负向、San/QEMU 0 失败 | **PASS** |
| I444 聚合 bpp ≤5.62（较 QP 省 ≥10%） | **5.1664**（省 **17.31%**；YUVA 5.1975 / 17.39%；16×1 5.5048 也 ≤5.62） | **PASS（压缩率 Go）** |
| 短筛 I444 编 ≥1.0× QP | 1.227 / 0.982 / 1.045，中位 **1.045×**；表口径 708–767 MB/s（I444 真实 raw 换算 642–695 MB/s，参考 407 的 1.58–1.71×） | **边界通过（2/3 轮）** |
| 短筛 I444 解 ≥1.25× QP | 1.209 / 1.293 / 1.246，中位 **1.246×**；表口径 1261–1342 MB/s（I444 真实 raw 换算 1143–1217 MB/s，参考 559 的 2.04–2.18×） | **边界未闭合（1/3 轮；距线 0.3%）** |
| YUVA 对照（加分项） | 编 1.198/1.157/1.191，解 1.614/1.403/1.350（中位 1.19/1.40） | **PASS** |
| 420 bytes 0 diff & instr/B 退化 ≤1.0% | 4×449 streams bytes 相同；instr/B 最大 +0.17% | **PASS** |
| 总计行 ≤1,450 且可排入 2 页 | 32×1-only **1,560** / 双几何 **1,755**；QNC4 原 1,382 | **FAIL（行数否决）** |
| No-Go：I444 >5.93 bpp | 5.1664 | 未触发 |
| No-Go：编 <0.85× / 解 <1.10× QP | 最小 0.982× / 1.209× | 未触发 |
| No-Go：420 instr/B 再恶化 >1.5% | 最大 +0.17% | 未触发 |

**明确结论**：
1. **压缩率：Go**（I444 5.1664 bpp、YUVA 5.1975 bpp，相对冻结 QP 省 17.3%/17.4%；rgb24 省 18.2%，rgba32 省 2.6%/5.9%；且比 LZ4 raw block 省约 39%）。
2. **吞吐：无 No-Go 触发；Go 线边界**（I444 解码同台比值中位 1.246× 差 0.3%，编码中位 1.045× 但一轮 0.982×；绝对吞吐远高于参考值；YUVA 稳健通过）。短筛非最终，需静默复测后再定论；不能把 16×1/noise 结果外推为最终性能。
3. **架构/行数：按现行约束否决并入**（仅 32×1 原型 1,560 counted > 1,400 止损且 > 1,450 Go 线；双几何 1,755；2 页规范尚未证明可容纳）。
4. **综合判定：未达 Go（行数否决 + 解码 Go 线边界）→ 不修改冻结 E+，不引入双 444 格式（方案 B 否决）；归档为第 23 轮研究结论。** 如用户明确选择方案 A，推荐路径为 **32×1-only**（bpp/指令数/alpha 均胜 16×1）+ 把 444 做成 `sx=1` 采样 trait 合并进 420/422 循环（目标 ≤1,450，并需先做 2 页 PDF 排版验证）+ 将 QNC4 预算由 1,400 上调（若重构后仍 >1,400）；QP 可收缩为纯 RGB 562 counted（已实测 RGB 字节/instr/B 零变化）。若用户不接受放宽行数/规范重排，则保持 release22 E+ 封板，444 仅留本实验。

## 9. 限制与未覆盖

- 449 项是 RGB/RGBA 按既有公式派生的 4:4:4 数据，**不是原生 4:4:4（相机/视频）**；无 QOY444 上游基线，不能声称对 QOY 的胜负。
- 吞吐为非最终短筛：WSL2/i9-9900K 共享主机、loadavg 0.55–1.77，无 cache 预热控制/频率锁定；核心 headerless 口径与旧 public API 参考值不同，故同台比值与 instr/cycles 为主、绝对值仅量级；I444 解码 Go 线未稳定达标。
- 未对 32×1/16×1 的**组级调度/头编解码**写 AVX2/NEON 实现或测 SIMD 吞吐；仅验证未改的 16 样本块核（simd17 60,612 块 AVX2+NEON QEMU 通过、块代码 SHA 相同）。SIMD/SIMT 兼容性在该层级成立，但团体性能不能由本轮推算。
- aarch64 仅 QEMU 功能验证（静态编译 0 告警），不用于性能/周期结论；QEMU 版本本轮未重测（沿用既有 binfmt；旧报告 10.2.3）。
- 2 页 PDF 未重排/验证；行数仅 tools18 统计（含临时单变体复本估计）。
- 逐项比较中 32×1 I444 仍负于 QP 239/449 项（小 UI/图标/透明项），实际选型需按内容分布；全量聚合优势由大 rgb24 项主导。
- 16×1 的 `am=2` 禁用、32×1 复用 422 的 2 块 alpha（含 am2）是设计取舍；16×1 的 `bits17..23` 保留位严格校验导致比 3B 头部多 7 bit 检查。
- LZ4 对照为 raw block level1（非 Frame），无帧头/校验；bpp 仅 102 子集。容器沿用 `QNC4` magic + 新 flags 仅为隔离实验，不是最终版本号/规范。
- 本轮未改 release22/c99ref21_yuv/qnc4-spec22 等冻结目录，未提交；若后续并入需重新跑 gate22/wide22/独立复核全套流程，不能引用本实验替代。

## 10. 交付文件与复跑

- 头文件：`qoi_yuv444_exp.h`（原型）；`qp_rgb_ablation/qoi_unified.h`、`qoi_unified_core.h`（QP 纯 RGB 消融）。
- 测试/工具：`tests_exp23.c`、`real_check_exp23.c`、`bench_exp23.c`、`bench420_compare.py`、`bench_rgb_ablation.py`、`rgb_ablation_check.c`、`enc_digest.c`、`old_reject.c`、`exp23_plugin.c`、`make_subsets.py`、`analyze_compression.py`、`block_hash.py`、`line_variants.py`、`summarize_bench.py`、`repair_bench_json.py`、`build.sh`。
- 结果：`results/`（tests、real_o2/san/qemu、compression_summary.json/txt、subset_102.json/ids、bench 三次 JSON/TXT、timing_420_side_effect.json、timing_rgb_ablation.json、side_*_{ref,exp}.txt、old_reject.txt、simd17_equiv_*.txt、block_code_identity.txt、line_count_*.txt、line_count_variants.txt、rgb_ablation_*.txt、logs/strict_*.txt 全部 0 B 零告警）。
- 复跑（WSL2，工作根目录）：`bash research/qoi-next/exp23_yuv444/build.sh`（默认编译+合成测试 O2/San/QEMU+SIMD 重跑+行数+256 项 RGB 消融；`EXP23_SKIP_REAL=1 EXP23_SKIP_BENCH=1` 可跳过重跑；`EXP23_FULL=1` 额外重跑 4×449 420/422 字节摘要；bench 默认 CPU9 3×80ms 写 `results/bench_102.json`，完整 420/RGB 插件对照需已有 perf_driver）。
- 依赖：gcc/g++ 16.2.1、aarch64-linux-gnu-gcc 16.2.0、liblz4、python3、bin/qoi-next-research/build-simd17 既有二进制、bin/data 449 项源 raw、bin/qoi-next-research/build-c99ref21-yuv/derived（或 `EXP23_FULL=1` 前由既有 derive 流程生成）。`bin/data` 与 `build-*` 均为 ignored 原始/构建数据，不在交付的 git 跟踪范围内。

（本报告所有数字来自 `research/qoi-next/exp23_yuv444/results/` 的实际运行输出；未修改冻结 E+ 产物。）
