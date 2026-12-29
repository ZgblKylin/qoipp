基于第 15 轮实测数据（[qoi-next-validation-15.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/docs/qoi-next-validation-15.md)、[gate15/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/gate15/REPORT.md)、[exp15/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp15/REPORT.md)、[round14-alpha/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round14-alpha/REPORT.md)、[repeat15/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/repeat15/REPORT.md)）及 `gate15` 硬件计数器原始样本，先给出一句总判断，再逐项展开第 16 轮方案。

### 核心判断（先说底线）
1. **必须放弃 QNC2 语法**：等价标量工程做到 1362 行的 [eng15](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/eng15/REPORT.md) 仍只达到上游 0.28–0.53×，而新硬约束要求 **≤800 行的纯 C99 参考实现本身**在性能与压缩率上双超上游、且兼容 SIMD/SIMT。QNC2 的逐样本 Rice/gamma、非字节对齐 QOI 码字、每组双轨估选（GW8+QOI）及每像素强制字典更新是结构性瓶颈，继续微优化是死胡同。
2. **最核心的结构突破不是“继续微调 EX15 位流”，而是“16 样本块字节对齐载荷 + 宏组（Macro-Group）打包 Tag 头 + Offset-Binary 无 ZigZag + 跨行联合 Zero-Run”**：因为 16 样本块在任意固定位宽 $w\in[0..8]$ 下的载荷都是精确的 **$2w$ 字节**，把标签按宏组打包后，整个格式可以**彻底消灭 `unsigned __int128` 跨块位流滑窗**，同时解决速度、800 行纯 C99 可移植性、BearSheet/YUVA 13 项逐流失败与 SIMD/SIMT 兼容性四大问题。
3. **单轮可行性的诚实评估**：**I420 / YUVA420P** 在第 16 轮内用 ≤800 行 C99 参考双超 QOY3/QOY4 e2e 把握很高（约 80%+）；**RGB24** 双超 QOI C 把握中高（约 70%）；**RGBA32** 是最难的一关（QOI 解码 962 MB/s 仅 **7.17 instr/B、4.30 cyc/B**，且要同时消灭 `r11a10` 与保证 10 个子类别不回退），单轮内整体（overall）有望追平/反超，但“全部子类别 ≥0.95× 且 148/148 逐流胜”可能需要到第 17 轮收口。

---

## 1. 语法重构路线与 800 行最小集设计

**结论：放弃 QNC2 线格式（仅冻结 [c99ref15/qoi_next.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref15/qoi_next.h) 作历史基线），以“统一宏组 + 16 样本字节对齐分量块”构建新格式（暂称 QNC3/EX16）。**

### 1.1 必须删除的“负资产”
| 删除项 | 来源 | 删除理由（实测依据） |
|---|---|---|
| Rice ($k=0..5$)、tag14、Elias gamma、gap8 | QNC2 | 逐符号变长位流，导致 `eng15` I420 编/解高达 89.3/39.0 instr/B（上游 QOY3 仅 19.75/17.54），且对 AVX2/NEON/CUDA 极不友好。 |
| RGB 双轨估选（同时算 GW8 与 QOI）+ GW8/COPY_UP 强刷 `color[64]`/`tab2[256]` | QNC2 | `eng15` RGB 编/解 71.8/40.8 instr/B（QOI 仅 20.68/15.10）；强制每像素 `qn_note` 是解码最大杀手。 |
| `unsigned __int128` 跨块位流读写器 | [ex15.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp15/ex15.h) | 非标准 C99 扩展；且每块/每异常字节多次调用 `ex_bw_bits/ex_br_bits` 浪费 3–4 instr/B。 |
| 1-bit `rowfast` 行头与整行 `memcmp` 预扫 | EX15 / QNC2 | 仅 8.19% 行命中却迫使 91.8% 行被内存扫描两遍；可被“跨行联合 Zero-Run”零代价替代。 |
| `escape k=3, 5, 6`（保留稀疏+2 档 escape） | EX15 | 6 档全试 + 16 次标量循环导致编码 +5.13 instr/B（+25%）。 |
| `qn_grow` 从 256 B 起多次 `realloc` | [c99ref15/qoi_next.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref15/qoi_next.h#L88-L101) | 上游 [qoi.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/third_party/qoi.h#L371) 与 [qoy.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/third_party/qoy.h) 均按最坏上界**单次 `malloc`**；在 public API 计时里多次 `realloc` 拖慢小图和大图。 |
| 强制单字节串行 CRC32 | QNC2 / EX15 | QOI/QOY **均无 CRC32**。`ex_crc32` 串行查表在 31% 码率下占 **~1.85 cyc/raw B 与 ~2.0 instr/raw B**（吃掉 EX15 解码约 20% 耗时！）。建议改为头 flag 可选（默认关，仅精确长度+零尾校验），若产品强制需要校验则用 4-lane SWAR 校验和（~0.15 cyc/B）替代。 |

### 1.2 统一的最小语法集（同时覆盖 8 布局 + NV12 + 全分辨率 Alpha + 隐藏 RGB）

核心洞察：**16 样本块的任意固定宽度 $w\in\{0..8\}$ 载荷都是 $2w$ 整字节（0, 2, 4, 6, 8, 10, 12, 14, 16 B），稀疏/异常模式的载荷也天然是整字节**。只需把一个宏组内各块的 4/5-bit 标签打包到宏组头部的整字节中，载荷全流字节对齐。

1. **统一原子块（16 样本分量块，Offset-Binary 偏置编码，无 ZigZag）**
   - 残差 $d = (s - \text{pred}) \bmod 256 \in [-128, 127]$；宽度 $w\in[1..7]$ 存 $u = d + 2^{w-1} \in [0, 2^w-1]$（覆盖区间 $[-2^{w-1}, 2^{w-1}-1]$ 与 ZigZag **完全等价，0 字节压缩损失**）。
   - **4-bit 块标签（16 槽刚好用满）**：
     - `0`：全零残差（0 B）
     - `1..8`：固定宽度 $w=1..8$（严格 $2w$ B；$w=8$ 直接存原始残差或原样本 16 B）
     - `9`：`CONST`（1 B 常量值，覆盖跳变后的纯色 16 样本块）
     - `10`：`SPARSE1`（恰好 1 个非零残差：`[4b pos | 4b small val [-8..7]]` 仅 **1 B**；若越界则 `SPARSE8` 或用 `tag=11`）
     - `11`：`SPARSE-SMALL`（2 B 16-bit 位图 + 每非零 4-bit 残差 $[-8..7]$，共 $2+\lceil c/2\rceil$ B；专治 `hphoto01` 与轮廓稀疏小残差）
     - `12`：`SPARSE8`（2 B 16-bit 位图 + $c$ B 原始残差）
     - `13`：`ESCAPE2`（4 B 基宽 $k=2$ + $c$ B 异常字节，基值 `3` 表示转义）
     - `14`：`ESCAPE4`（8 B 基宽 $k=4$ + $c$ B 异常字节，基值 `15` 表示转义）
     - `15`：保留（或视实测给 `SPARSE1_8B` 2 B 单点任意残差 / `ESCAPE3`）
   - 行末短尾（$n<16$）：同一套逻辑，载荷占 $\lceil n\cdot w/8\rceil$ 字节（或直接走 `ZERO` / `SPARSE` / `n` B 原始）。

2. **统一宏组（Macro-Group）与跨行联合 Zero-Run**（直接继承 [qoi-next-plan.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/qoi-next-plan.md#L163-L175) 扫描几何）
   - **4:2:0（I420 / NV12 / YUVA420P / NV12A）**：32×2 像素 = 4Y + 1U + 1V（+ 4A）块，共 96 B / 160 B。
     - 宏组首字节低 2 位 `kind`：
       - `01` + 6b count（`63` 时再读 1 B 扩展至 318）：**跨行联合 LEFT-ZERO-RUN**（1 B 覆盖最多 62 个全平面不变宏组，且**行末短尾也参与合并、不因换行断开**！）。
       - `10` + 6b count：**跨行联合 UP-ZERO-RUN**（1 B 覆盖最多 62 个与上一宏组行完全相同的宏组，整行复制自动退化为 1 个 token）。
       - `00`：**普通 YUV 宏组（4 B 头 = 2b `00` + 6×5b 块标签 [1b pred + 4b tag]）**；对 YUVA，此 `00` 同时隐含 **“4 个 A 块全等于左值（0 额外字节！）”**。
       - `11`：对 I420 为保留/整组常量；对 YUVA 为 **“YUV 正常 + A 变化”**（4 B YUV 头 + A 子头：1 B `A=UP全零/A=常量` 或 3 B `4×5b A-tag`）。
   - **4:2:2（I422 / YUVA422P）**：32×1 = 2Y + 1U + 1V（+ 2A）块，同结构。
   - **4:4:4（I444 / YUVA444P）**：16×1 = 1Y + 1U + 1V（+ 1A）块，同结构。
   - **RGB24 / RGBA32**：16×1 = 3 块 `(R-G, G, B-G)`（+ 1A 块），共享 1-bit 预测器（LEFT/UP），`00` 宏组头恰好 **2 B**（2b kind + 1b pred + 3×4b tag + 1b 保留；RGBA 下 `00` 同样隐含 `A` 不变），`01/10` 同为跨行联合 LEFT/UP Zero-Run（1 B），`11` 用于 RGBA 变 Alpha / 局部调色板（见 §3）。
   - **NV12**：仅在宏组加载/写回层用 ~25 行 64-bit SWAR 拆合交错 UV，线格式与 I420 完全相同。

3. **800 行预算分配（纯 ISO C99，无 `__int128`）**
   - 容器/头校验/便携 `rd64le/wr64le`/表：~100 行
   - 统一 16 样本 SWAR 块编解码（Offset-Binary pack/unpack、乘法前缀和、SWAR 异常估选/发射）：~180 行
   - 平面宏组调度（4:2:0 / 4:2:2 / 4:4:4 + 跨行联合 Zero-Run + Alpha-skip + NV12 适配）：~210 行
   - RGB24 / RGBA32 宏组编解码（SWAR 色彩变换 + 4×4 字节转置 + 2/4 色局部调色板 / 可选回退）：~180–220 行
   - **合计 ~670–710 counted 行**（留 90–130 行安全余量），规范第 1 页写容器+16 样本块+宏组 Run，第 2 页写几何矩阵+RGB 变换+NV12/短尾+hex 示例，**稳控 2 页 PDF 内**。

---

## 2. 将 I420 编码从 25.48 压到 < 19.33 instr/B（并保住 `hphoto01`）

先看 `gate15` 与 `exp15` 的精确硬锚点：
- 上游 QOY3 e2e：`i420_strat` **19.33 / 17.00 instr/B**（11.09 / 9.01 cyc/B）；`overall_i420` **19.75 / 17.54 instr/B**（10.42 / 8.11 cyc/B）。
- EX15 现状：`i420_strat` **25.48 / 14.86 instr/B**（13.63–14.51 / 9.05–9.94 cyc/B），其中 `nosplit` 为 **20.35 / 14.27 instr/B**。

逐行剖析 [ex15.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp15/ex15.h) 后，发现 **4 处高杠杆结构性浪费**，可同步把编/解码指令压低 10+ / 7+ instr/B：

### 2.1 四项具体优化手段与精确算法
1. **去掉串行 1B CRC32（或换 4-lane SWAR 校验和）**
   - [ex15.h:68](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp15/ex15.h#L68-L72) 每压缩字节 1 次串行查表（6 周期依赖链），在 31% 压缩率下白耗 **~1.85 cyc/raw B** 与 **~2.0 instr/raw B**。仅此一项就能让 EX15 解码从 9.05 cyc/B 降到 ~7.2 cyc/B（直接反超 QOY3 的 8.63 cyc/B）。
2. **字节对齐载荷 + 宏组打包 Tag 头（消灭 `__int128` 滑窗）**
   - `w=1..4`（占 [mode_counts.json](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp15/results/mode_counts.json) 固定块的 **77.9%**）打包后仅 2/4/6/8 B，直接 `lo_p | (hi_p << (8*w))` **一次 64-bit 写**、`dst += 2*w`；`w=8` 直接 16 B 拷贝；异常字节直接 `*dst++` / `*src++`（1 条指令替代 `ex_br_bits(8)` 的 10+ 指令与分支）。边界检查从“每次读位”降为“每宏组 1 次”。
3. **SWAR 减法 + Offset-Binary 去 ZigZag + `w≤5` 单乘法前缀和 + 零块前置拦截**
   - **零块前置短路**：[ex15.h:439-488](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp15/ex15.h#L439-L488) 即使 LEFT 全零（20% 块）仍傻算完整 UP 差分和 ZigZag！改为先做 `((lo ^ pv8) | (hi ^ pv8)) == 0`（4 ops）与 `((lo ^ up_lo) | (hi ^ up_hi)) == 0`（4 ops），直接短路 28% 块。
   - **5-op SWAR 字节减法**：替换 [ex15.h:156](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp15/ex15.h#L156-L158) 的 11-op 双 `ex_badd` 为单步精确式：
     `bsub8(a, b) = ((a | EX_HI) - (b & EX_LO)) ^ ((a ^ ~b) & EX_HI)`（每块 LEFT+UP 省 24 ops）。
   - **去 ZigZag，改 Offset-Binary**：
     - 编码定宽：`mag = d ^ (((d & EX_HI) >> 7) * 0xFFull)`，OR 折叠后用 16 项半字节表 `w4[16]` 一步得 $w\in[1..8]$（纯 C99，无 `__builtin_clz` 依赖）；偏置 `u = (d ^ EX_HI) - C_unbias[w]`（2 ops，无跨字节借位，其中 `C_unbias[w] = (0x80 - (1<<(w-1))) * EX_ONE`）。
     - 解码去偏置：`unbias8(u, w) = (u + C_unbias[w]) ^ EX_HI`（**2 ops 替代 5-op `ex_unzz64`**，且 $u_i + 128 - 2^{w-1} \in [64, 191]$ 永不跨字节进位）。
     - **LEFT 解码杀手锏**：当 $w\le 5$（占固定块的 **87.9%**！），8 个偏置样本 $u_i \le 31$，累加和 $\le 8\times 31 = 248 < 256$ **永不溢出**！8 字节前缀和从 [ex15.h:150](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp15/ex15.h#L150-L154) 的 18-op `ex_prefix8` 直接坍缩为 **1 条乘法 `p = u * 0x0101010101010101ULL`**，再加预计算表 `C_neg_bias[w]` 与 `pv*EX_ONE` 即可还原 8 字节！同时砍半关键路径延迟。
     - **SIMD/SIMT 收益**：AVX2/NEON 下就是原生 `vsubb/vaddb` + `vpshufb`/前缀和，零 ZigZag 移位开销。
4. **把异常模式估选+发射从 +5.13 压到 ~1.3 instr/B**
   - [ex15.h:352-429](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp15/ex15.h#L352-L429) 之所以暴涨 +5.13 instr/B，一是每个块最多跑 6 次 `ex_ge8` 穷举，二是命中异常后**退回 16 次标量 `if/else` 循环和栈数组 `base[16]`**，分支预测失败严重！
   - **剪枝规则（按 `w` 查表最多 1–2 次 trial）**：
     - 仅保留 `{SPARSE1, SPARSE-SMALL, SPARSE8, ESCAPE2, ESCAPE4}`：
     - `w == 1`：**0 次试验**（2 B 已最小），且 `w_L == 1` 时仅做 4-op `UP==0` 检查、跳过非零 UP 残差计算（再省 ~0.6 instr/B）。
     - `w == 2`：只做 **1 次**非零计数 `nz`（`c==1`→`SPARSE1` 1 B，`c==2..3`→`SPARSE-SMALL` 3–4 B，否则 `w=2` 4 B）。
     - `w == 3, 4`：先做 `nz`（若 `nz <= 4` 走 `SPARSE1/SMALL/8`，不试 escape）；仅 `nz > 4` 时做 **1 次** `esc2` 试验。
     - `w == 5, 6`：做 `esc2`、`esc4`（最多 **2 次**；若 `c(esc2) > 6` 直接跳过 `esc2`）。
     - `w == 7, 8`：只做 `esc4`（**1 次**）及可选 `nz` 检查。
   - **无分支 SWAR 复用掩码（消灭 16 次标量循环）**：
     - 阈值比较已给出每字节 MSB 标志 `g_lo, g_hi`；直接 `mask = (g >> 7) * 0xFFull` 做无分支截断 `base = (u & ~mask) | (e_vec & mask)`，留在寄存器直接 `pack8`；
     - 16-bit 稀疏位图用精确 SWAR 乘法位聚合：`m8 = ((g >> 7) * 0x0102040810204080ULL) >> 56`（**3 条指令聚合 8 个 MSB，零进位、零循环**）；
     - 异常字节仅对置位槽做 `while (g) { *dst++ = ...; }`。

### 2.2 I420 指令预算汇总（对比上游 QOY3 e2e）
| 环节 | 编码 (instr/B) | 解码 (instr/B) | 备注 |
|---|---:|---:|---|
| EX15 实测基线（`i420_strat`） | 25.48 | 14.86 | 含 1B 串行 CRC32、u128 位流、6 档异常标量循环 |
| 去串行 CRC32（无 CRC 或 4-lane SWAR 校验） | −1.7 ~ −2.0 | −1.7 ~ −2.0 | 同时砍掉 ~1.5–1.85 cyc/B 串行依赖 |
| 字节对齐载荷 + 宏组打包 Tag（去 `__int128`） | −3.0 ~ −3.5 | −2.8 ~ −3.5 | `w=1..4` 单次 64-bit 读写，`*p++` 异常字节 |
| 零块前置 XOR + 5-op `bsub8` + Offset-Binary + `w≤5` 乘法前缀和 | −2.5 ~ −3.0 | −2.0 ~ −2.8 | 砍半 LEFT 解码延迟链 |
| 异常精简（1–2 trial）+ SWAR 无分支 clamp/位图 + `w_L≤1` 跳过 UP | −3.2 ~ −3.8 | −0.3 ~ −0.5 | 彻底消灭 16 次标量分支循环 |
| **EX16 预计预算（纯 C99 参考）** | **13.2 ~ 15.1** | **6.1 ~ 8.1** | **周期预计编 ~7.5–8.5、解 ~4.5–5.5 cyc/B** |
| **上游 QOY3 e2e 实测（`i420_strat` / `overall_i420`）** | **19.33 / 19.75** | **17.00 / 17.54** | 周期 10.42–11.09 / 8.11–9.01 cyc/B |

### 2.3 如何不涨字节并翻盘 `hphoto01`（+3,870 B）
EX15 在 `hphoto01` 败给 QOY3（78,012 vs 74,142 B）的根因是：`hphoto01` 充斥“12–15 个零 + 1–4 个 `±1/±2`”的块；EX15 下 `w=1` 只能表达 `{0,-1}`，哪怕出现一个 `+1` 就逼整块升档到 `w=2`（32 bit），而 `sparse8` 要 `16 + 8c` bit（$c=2$ 就要 32 bit、$c=3$ 要 40 bit），完全拼不过 QNC2 的 `tag14`。
新语法中：
- **`SPARSE1`**（1 个 `[-8..7]` 残差仅 **1 B = 8 bit**，比 `w=2` 省 3 B、比 EX15 `sparse8` 省 2 B）；
- **`SPARSE-SMALL`**（2 B 位图 + 4-bit 打包残差：2 个 `±1..±8` 仅 **3 B**，比 `w=2` 省 1 B、比 `w=4` 省 5 B、比 `sparse8` 省 1–2 B；3–4 个仅 **4 B**，比 `w=4` 省 4 B、比 `sparse8` 省 1–2 B）；
- 再加上 **32×2 跨行联合 Zero-Run** 去掉三平面重复零 run 与行头，**在编码快 40% 的同时，`hphoto01` 可直接翻盘并压低总字节**。

---

## 3. RGB24 / RGBA32 跑赢 QOI C 的可行性评估与混合策略

先看 `gate15` 全量（`overall_rgb24__p0.csv` / `overall_rgba32__p0.csv`）的硬件实测基准：
| 布局 | 上游 `qoi_c` 编/解 MB/s | `qoi_c` 编/解 instr/B | `qoi_c` 编/解 cyc/B | `eng15` 编/解 instr/B | `qoi_c` 压缩流 / QNC2 |
|---|---:|---:|---:|---:|---:|
| **RGB24** (59项, 1.16 GB) | 351.8 / 446.1 | **20.68 / 15.10** | **11.44 / 9.11** | 71.76 / 40.78 | 445.3 MB / 373.1 MB |
| **RGBA32** (148项, 318 MB) | 650.3 / 962.4 | **11.45 / 7.17** | **6.31 / 4.30** | 29.91 / 17.56 | 54.6 MB / 40.3 MB |

### 3.1 “块式/宏组式”在 RGB/RGBA 上能否比逐像素 QOI 更快？
**答案：在速度上可以（尤其是 RGB24 与平坦区占比高的 RGBA32），真正需要防备的是小图调色板/图标的逐流压缩率。**
1. **为什么能比 QOI 快**：
   - **RGB24（照片/游戏主战场）**：QOI 每次处理 1 像素（3 字节未对齐），每个像素算哈希、查/写 `index[64]`、跑 4 分支 `DIFF/LUMA/INDEX/RGB`，自然图上分支预测失败严重（IPC 仅 1.66–1.81），高达 **20.68 / 15.10 instr/B**。而 16 像素（48 B）SWAR 块编码器：
     - 用 8 次重叠 `uint32_t` 读写组成 8 个 `uint64_t`（每 word 放 2 像素 `[R G B 0 | R G B 0]`，~0.5 instr/B）；
     - 在打包域直接做 SWAR `(R-G, G, B-G)`（提取 `G` 并 byte-sub，~1.3 instr/B）+ `bsub8` 差分（~1.0 instr/B）；
     - 4×4 字节 SWAR 转置到 3 通道 × 2 个 `uint64_t`（`0,2,4,6,1,3,5,7` 固定交错序，每通道仅 10 条指令 = **~1.25 instr/B**）；
     - 走与 YUV **完全相同**的字节对齐 `pack8/unpack8` + Offset-Binary + `w≤5` 乘法前缀和，**全程无哈希表更新、几乎零分支误判（IPC ~2.5）**：
     - 估算 RGB24 满载（照片，0% 零块）：**编 ~11–13 instr/B（~5 cyc/B ≈ 750+ MB/s）、解 ~8–10 instr/B（~4 cyc/B ≈ 950+ MB/s）**，大幅领先 QOI RGB24 的 352 / 446 MB/s。
   - **RGBA32（650 / 962 MB/s）**：QOI 之所以达到 962 MB/s（7.17 instr/B），是因为全集约 55–65% 是平坦/透明区（`QOI_OP_RUN`），但 QOI 即使在 RUN 里也是**逐像素写 4 个单字节**（~3–4 instr/B）。而 16 像素（64 B）宏组在平坦区用 8×64-bit XOR 检测与 `memset`/`memcpy` 填充仅 **~0.5–0.6 instr/B**（`eng15` 已在 `ui_system` 上实测 **2,174 / 5,334 MB/s**，反超 QOI **1.58× / 1.79×**！）。加权 60% 平坦 + 40% 活跃块：
     - 估算 RGBA32 整体：**编 ~6.5–8.0 instr/B（< QOI 11.45）、解 ~5.0–6.2 instr/B（< QOI 7.17）**；
     - 另把 `qn_grow` 改为单次紧上界 `malloc`（约 `1.12×raw + 128`），且无 `tab2` 初始化，消除小图（`reaction_small`）启动开销。
2. **真正的风险点（绝不能低估）**：
   - 纯块式固定位宽在 **UI/文字/图标/少色图**（如 `r11a10` 80×80、120×120 `reaction_small`、`window_screenshot`）上会遇到“16 像素内在 2–6 个远距离颜色间反复跳变”——此时差分残差高达 ±200（$w=8$），而 QOI 用 `INDEX` 只需 1 B/像素。第 6 轮的 0/196 教训就栽在这里。

### 3.2 可落地的“两级渐进”混合策略（严控 ≤800 行 & ≤2 页规范）
把 RGB24 / RGBA32 放在与 YUV **相同的 16×1 宏组框架**下（共享 100% 块编解码器），用宏组 `kind = 11` 解决 UI/图标压缩，分两步实测定型：
- **首选方案 B1（纯局部调色板，零跨块字典，100% SIMD/SIMT 友好）**：
  - `kind = 01 / 10`：跨行含尾联合 LEFT/UP Zero-Run（1 B）；
  - `kind = 00`：固定位宽 `(R-G, G, B-G)`（LEFT 或 UP 共享 1b 预测器，2 B 头；RGBA 隐含 A 不变，0 额外头！）；
  - `kind = 11` 子模式：
    1. **RGBA 变 Alpha 固定块**（+1 B A-tag）；
    2. **2 色局部调色板**：隐含色 0 = `prev_px`（或显式 2 色）+ 1 个新色（3/4 B）+ 2 B 1-bpp 位图 = **5–6 B / 16 px**（文字/锐利边缘比 QOI `INDEX` 16 B 还小 3×！解码无分支，1.5 instr/B）；
    3. **4 色局部调色板**：`prev_px` + 3 新色 + 4 B 2-bpp 位图 = **13–16 B / 16 px**（专治抗锯齿文字与多色 UI 边框）；
    4. **编码器门控**：仅当固定宽度总字节 $> 18$ B（RGB）或 $> 20$ B（RGBA）时才扫描 2/4 色（照片块 90%+ 跳过，零开销）。
- **条件回退方案 B2（仅当 B1 在小图标如 `r11a10` / `reaction_small` 无法达成 100% 逐流小于 QOI 时启用）**：
  - 在 `kind = 11` 内加 1 个**字节对齐 `SPARSE_INDEX`** 子模式：2 B 变化掩码（0=沿用 `prev` 或 `up`，1=读字节对齐短码：64 槽 `INDEX` 1 B / `DIFF` 1 B / `LUMA` 2 B / `REF_RGB+A` 2 B / `RGB` 4 B / `RGBA` 5 B）。
  - **与 QNC2 的三个本质区别**：(a) **全字节对齐**（零位流移位）；(b) **编码门控**（固定块成本低时完全不进、零哈希开销）；(c) **64 槽缓存仅在 `SPARSE_INDEX` 块内更新，RUN / COPY_UP / FIXED / 2-色块永不刷表**（彻底消灭 `qn_note` 解码拖累！Slice 边界重置，保留 Slice 级 CPU 多核/GPU SIMT 并行）。代码增量仅 ~70 行、规范占 <0.25 页。

---

## 4. 逐流压缩率 16 项失败的精准修复与 Alpha/隐藏色表达

结合 [round14-alpha/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round14-alpha/REPORT.md) 与 [repeat15/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/repeat15/REPORT.md) 的逐位账本，16 项失败（总 +80,101 B）**无需 2D 矩形表、无需预扫描、无需丢弃隐藏 RGB**，全部由新宏组语法原生修复：

| 失败项（Δ vs 上游） | 实证根因 | 新语法（QNC3/EX16）精准修复 |
|---|---|---|
| **BearSheet I420** (+32,845 B)<br>**BearSheet YUVA** (+33,103 B) | 71.7% 差额在 `A0` 平坦透明区（非隐藏色，隐藏 RGB 全 0）：QNC2 分 4 平面各自写 15,141 个 13-bit zero-RUN + 21,424 个 tag0（共 **38,565 B**），且在行尾断开、无 UP-zero-RUN；轮廓上 4,153 个 `nz=1` 与 6,765 个 `nz=2` 块走 10-bit 头 `gap8` 均摊 28–37 bit/块。 | 1. **32×2 跨行联合 LEFT/UP Zero-Run**：BearSheet 81.4% 宏组四平面全常量、80.6% 等于上行，1 个 1 B token 同时覆盖 4Y+U+V+4A（160 B），且跨行不中断，直接压掉 ~30–34 KB 四平面重复税。<br>2. **`SPARSE1` (1 B) + `SPARSE-SMALL` (3–4 B)**：把 10,918 个 `nz≤2` 轮廓块从 28–37 bit 压到 12–28 bit，再省 ~10–14 KB（合计 >40 KB，稳过 +33 KB 门槛且无需 2D 表！）。 |
| **YUVA `r10a31..54` (8 项，120×120)** | 宽 120 → 色度宽 60 = 3 满块 + 12 样短尾。QNC2 **短尾不能进 zero-RUN**，且满块数 <4 导致 U/V 永远无法触发 zero-RUN；同时 A 独立平面在 `A0/A255` 平坦区白付行/块信令（QOY4 不变 A 为 0 bit）。 | 1. **含短尾的跨行联合 Zero-Run**：右边缘短尾与下一行左边缘合并成单一 1 B Run。<br>2. **宏组 `00` 隐含 `A==prev`（0 额外 bit）+ `11` 下 1 B `A==UP`**：平坦 `A=0`/`A=255` 彻底 0 bit 税，与 QOY4 拉平甚至反超。 |
| **`r10u07` (+293 B)、`real_icon_*` (3 项)、`syn_icon_antialiased` (+4,770 B)** | `r10u07` YUV 仅 11 B，纯输在 A 平面大量平坦段与边缘的 `gap8` 开销；`real_icon_family` / `syn_icon_antialiased` 输在 9-bit UP tag0 与无 UP-zero-RUN。 | 联合 Zero-Run + `0-bit A-unchanged` + `UP-zero-RUN` + `SPARSE1/SMALL` 同步消除 A 平坦税与抗锯齿稀疏边缘头开销。 |
| **RGBA `r11a10` (+37 B)** | 80×80 图标：QNC2 `MASK` 11-bit 组头浪费 245 B，180 个独立 3-bit COPY_UP 未合并，且 GW8 无 UP 预测。 | 跨行含尾联合 LEFT/UP Zero-Run（1 B 合并多组）+ 固定块加入 UP 预测 + 2/4 色局部调色板（或 B2 字节对齐 `SPARSE_INDEX`）轻松吃掉 +37 B。 |

**Alpha 与全零隐藏色的 KISS 表达原则**：
- **坚持直通（straight）、全分辨率 Alpha，严禁清零隐藏 RGB**（`round14-alpha` 已实证清零隐藏色对 BearSheet 省 0 B 且破坏无损契约）。
- 低成本表达只靠两条零假设规则：(1) **联合 Zero-Run 仅在 Y/U/V/A（或 R/G/B/A）全部真正等于预测值时触发**——透明区若隐藏 RGB 相同则零成本跳过，若隐藏 RGB 有变化则自动走普通块完整无损保留；(2) **普通块默认隐含 `A==left`（0 bit）**，只在 Alpha 真变化时写 A 块。规范 3 句话讲清，代码不到 20 行。

---

## 5. 第 16 轮具体执行计划、防空转铁律与交付物

### 5.1 并行子任务划分与最小验收指标

```
Stage 1（并行探索，快跑短验，不进长静默窗口、不压 800 行）：
  ├── Task A：exp16_yuv（I420 + YUVA420P 32×2 宏组字节对齐原型）
  ├── Task B：exp16_rgb（RGB24 + RGBA32 16×1 宏组：B1 纯局部调色板 vs B2 条件 SPARSE_INDEX 对照）
  └── Task C：校验/移植微验（无 CRC vs 4-lane SWAR 校验 vs slicing-by-4；x86-64 & aarch64 QEMU 汇编核查）
                │
                ▼ 【硬闸门：instr/B 低于上游 ≥15% 且逐流字节 100% 胜出才放行】
Stage 2（合入收口）：
  └── Task D：c99ref16/qoi_next.h（≤800 counted 纯 C99 统一参考，8 布局 + NV12）+ QNC3 两页规范草案 + 独立解码交叉验证
                │
                ▼
Stage 3（正式验收）：
  └── Task E：gate16 静默窗口验收（硬门槛主体改为 c99ref16！）+ verify16 独立复核 + aarch64 QEMU 全量回环
```

各子任务最小验收指标（必须用真实数据过关，不认模型估算）：
- **Task A (`exp16_yuv`)**：
  - 正确性：192 合成边界（含奇宽高、短尾、A=0 隐藏非零 RGB）+ 全量 `i420_full320` + `yuva_full119` + `BearSheet` + `newdata14` ASan/UBSan 0 错回环。
  - 压缩率：`i420_full320` **320/320** + `BearSheet I420` 严格 < QOY3（消灭 `hphoto01` 与 BearSheet）；`yuva_full119` **119/119** + `BearSheet YUVA` + `newdata14` 严格 < QOY4（15 项全翻盘）。
  - 硬件指令闸门（`i420_strat` / `yuva_strat`）：I420 编 **< 16.5**、解 **< 12.0** instr/B（上游 19.33/17.00）；YUVA 编 **< 10.5**、解 **< 7.5** instr/B（上游 12.25/9.50）。
- **Task B (`exp16_rgb`)**：
  - 必须先用 **同一驱动**跑出 **B1 vs B2** 的实测表（覆盖 `rgb_full59`、`rgba_full148`、`newdata14`、`BearSheet`，以及 `window`/`reaction_small`/`photo_cutout` 子类）。
  - 压缩率：RGB24 **59/59** 严格 < QOI；RGBA32 **148/148 + Bear + newdata14** 严格 < QOI（消灭 `r11a10`）。若 B1 达标则**直接弃用 B2**（省 70 行且零字典）；若 B1 仅在少数图标败给 QOI，则切 B2 并核验照片类指令零膨胀。
  - 硬件指令闸门：RGB24 编 **< 16.5**、解 **< 12.0** instr/B（上游 20.68/15.10）；RGBA32 编 **< 9.7**、解 **< 6.2** instr/B（上游 11.45/7.17）。
- **Task C (`crc_port16`)**：
  - 在 `perf_driver` 实测“无 CRC / 4-lane SWAR 校验 / slicing-by-4 CRC32”的精确 `cycles/B` 差与行数差，由 lead/用户拍板是否保留帧校验（推荐默认无 CRC 或头 flag 可选，与 QOI/QOY 同口径公平对比）。
  - 验证 `aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 零告警编译及 QEMU 运行通过，确认纯 C99 `rd64le/wr64le` 和 `w4[16]` 在 x86-64/aarch64 下编译为原生指令、零 `__int128`/libgcc 调用。
- **Task D (`c99ref16` & `qnc3-spec16`)**：
  - `count_lines.py` 严格 **≤800 counted 行**（含 RGB24、RGBA32、I420、NV12、I422、I444、YUVA420P/422P/444P，单次紧上界 `malloc`）；
  - 独立 Python 解码器仅按 2 页 PDF 规范写就，交叉解码全布局 0 差异；负向测试（截断/尾随/越界/非法 tag/分配失败）O2 + ASan/UBSan 全 exit=0。
- **Task E (`gate16` & `verify16`)**：
  - 预注册 `applies_to` 正式定为 **`c99ref16`（≤800 行参考实现本身）**，同时保留 `c99ref15`（QNC2）作“上一轮帕累托改进”对照；
  - 跑 39 suites 静默窗口 + `bin/data` 统一集抽检（覆盖 NV12/NV12A）+ Alpha 285/285 隐藏色审计。

### 5.2 防止再把预算耗在等价标量微优化上的 4 条铁律
1. **停止一切 QNC2 / `eng15` 维护**：第 16 轮不碰 `c99ref15` 和 `eng15` 的任何一行代码，只作只读对照基线。不再维护“参考 + 1362 行工程超集”双份实现——新格式的 C99 参考就是高性能本体。
2. **先过 `instr/B` 硬闸门，再进静默计时**：在短跑（<30 s）里，若编/解 `instr/B` 未**同时低于上游 ≥15%**，禁止调内联/循环展开/查表布局，直接回到语法或块结构找原因（上轮在 `packed` 表和简单快速路径上耗掉的预算就是前车之鉴）。
3. **未定型语法不压 800 行、不排 PDF**：Task A/B 未通过逐流字节与指令闸门前，禁止提前写 2 页规范或为省行数把代码写晦涩。
4. **量化 KISS 准入制（三元组记账）**：新语法每增加一个模式或分支，必须记录 `(Δbytes, Δinstr/B, Δlines)`；凡压缩增益 <0.5% 却带来 >0.5 instr/B 或 >20 行代码的设计一律直接砍掉。

### 5.3 优先级排序与诚实阶段目标
若第 16 轮资源有限，严格按 **P0 → P1 → P2** 推进，不求面面俱到而拖垮收口：
1. **P0（第 16 轮必保底线）**：**I420 + YUVA420P** 在 ≤800 行 C99 参考（含完整 4:2:0/4:2:2/4:4:4/NV12 平面路径）上**全面双杀 QOY3/QOY4 e2e**——目标 `overall` 编/解 R **≥ 1.15× / 1.40×**，固定类别与 holdout（含 `window`）全 ≥ 0.95×，`i420_full320` + `yuva_full119` + `BearSheet` **0 条逐流尺寸失败**（相对 QNC2 速度提升 5–10×，整体压缩率仍优于 QOY 12–18%）。
2. **P1（第 16 轮核心冲刺）**：**RGB24** 在同一 C99 参考上双杀 QOI C——目标 `overall` 编/解 R **≥ 1.10× / 1.15×**，59/59 逐流严格小于 QOI。
3. **P2（第 16 轮冲刺、容许第 17 轮精细收口）**：**RGBA32**——第 16 轮锁定 B1/B2 路线，冲击 `overall` 编/解 R **≥ 1.00× / 1.00×** 与 148/148 + Bear + newdata14 **0 条尺寸失败**；如果极难子类别（如 `reaction_small` 或 `photo_cutout` 解码）在第 16 轮停在 0.85–0.95×，如实记录具体指令/周期热点，留作第 17 轮定向攻克，同时保证第 16 轮交付的 `c99ref16` 在 4 类布局上相对于 `c99ref15` 实现数量级帕累托跃升。

### 5.4 第 16 轮预期交付物
1. 实验验证与消融证据：`research/qoi-next/exp16_yuv/`、`exp16_rgb/`、`crc_port16/`（含 B1 vs B2、CRC 消融、每模式三元组账本与 100% 逐流尺寸表）。
2. 新一代 C99 统一参考实现：`research/qoi-next/c99ref16/qoi_next.h`（≤800 counted 行、纯 ISO C99 无 `__int128`、覆盖 8 正式布局 + NV12、O2 + ASan/UBSan + aarch64 QEMU 全过）。
3. 两页规范草案与独立解码验证：`research/qoi-next/qnc3-spec16/QNC3-spec.md` 与 `QNC3-spec.pdf`（≤2 页 A4）+ 独立 Python 解码器交叉测试报告。
4. 静默窗口硬门槛验收与独立复核：`research/qoi-next/gate16/REPORT.md`（主体为 `c99ref16`，同台对比上游 QOI/QOY e2e 与历史基线 `c99ref15`）及 `docs/qoi-next-validation-16.md`。
