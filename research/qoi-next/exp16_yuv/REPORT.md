# exp16_yuv REPORT：EX16 YUV 原型（I420 / YUVA420P，32×2 宏组 + 16 样本字节对齐块 + 跨行联合 Zero-Run）

- 工作树：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`），分支 `feat-qoi-next`。
- 写入范围：仅 `research/qoi-next/exp16_yuv/`（新目录）与 ignored `bin/qoi-next-research/build-exp16-yuv/`。**未修改** qoi-next-plan.md、c99ref15、exp15、perf14、third_party、bin/data 或其他用户文件；**未** git add/commit/stage。未启动正式静默窗口；全部计时为 CPU9 短筛选（**非最终验收**）。
- 性质：独立实验原型 EX16（私有码流，I420 + YUVA420P），不是 QNC3 正式规范/参考实现，不与 QNC2 互操作。任务板：`task-90`（tree-40048afbfdf1b8f5 / tasks=exp-yuv）。

## 0 结论摘要（含验收达成情况）

1. **正确性：全部通过**。合成 460 例（23 尺寸 × 10 图样 × 2 格式，含 1×1、奇宽高、短尾、>256 宏组长 run）+ 6 个负向用例（截断前缀、尾随字节、坏 magic、坏 fmt），O2 与 ASan/UBSan 均 **0 失败**；真实 67 项（i420_strat 25 + yuva_strat 32 + bear_i420 + bear_yuva + new4_i420 + new4_yuva）逐项 encode→decode 逐字节回环 **0 失败**（O2 与 ASan/UBSan；总流 34,759,292 B）。
2. **压缩率：I420 100% 逐流胜出；YUVA 仍差 8 条**。
   - `i420_strat`：25/25 严格小于 QOY3，总字节 **29,234,170 vs 33,749,197（−13.378%）**；`i420_full320`：**320/320**，668,814,077 vs 782,840,259（**−14.566%**）。
   - `yuva_strat`：30/32（3,853,634 vs 5,573,189，**−30.854%**）；`yuva_full119`：**111/119**（22,226,143 vs 27,562,904，**−19.362%**）。8 条失败均为 120×120 reaction（7 条）+ real_icon_family，差额仅 1–637 B：r10a52 9,266/8,629 (+637)、r10a44 12,583/12,196 (+387)、r10a37 11,175/10,876 (+299)、r10a41 8,443/8,264 (+179)、r10a42 13,370/13,244 (+126)、real_icon_family 16,031/15,913 (+118)、r10a33 8,450/8,392 (+58)、r10a31 12,084/12,083 (+1)（前者 EX16、后者 QOY4，括号为差额）。
   - `bear_i420`：169,201 vs 170,480（−0.750%，1/1，余量偏薄）；`bear_yuva`：221,549 vs 228,958（−3.236%，1/1）；`new4_i420`：545,502 vs 644,203（−15.321%，4/4）；`new4_yuva`：735,236 vs 887,706（−17.176%，4/4）。
3. **性能短筛选（非最终，CPU9，public API，3 轮 × 80 ms，loadavg≈1.5）**：
   - I420（i420_strat）：编 **24.11 instr/B**（目标 <16.5，**未达**；QOY3 19.33）、解 **10.74 instr/B**（目标 <12.0，**达成**；QOY3 17.00）；吞吐 353.9/703.1 MB/s（相对 QOY3 0.979×/1.467×）；cycles/B 11.86/5.69（QOY 11.33/9.08）。
   - YUVA（yuva_strat）：编 **9.42 instr/B**（目标 <10.5，**达成**；QOY4 12.25）、解 **4.54 instr/B**（目标 <7.5，**达成**；QOY4 9.50）；吞吐 771.6/1,609.5 MB/s（1.138×/1.979×）；cycles/B 5.24/2.56（QOY 6.06/5.23）。
   - I420 编码未达的直接原因与量化证据见 §4.2：按代价的预测器双评（bestpred）与 escape/稀疏试验约 +15 instr/B；去掉 bestpred 可降到 16.59 instr/B（字节回退 1.84% I420 / 6.48% YUVA）。
4. **原型规模**：`ex16_yuv.h` 物理 1,381 行（非空非注释约 1,302 counted 近似），**超过 800 行参考预算**；需 Stage 2 收敛（删计数器/调试开关与尾部重复、合并 helper）。本轮按 lead 指示未提前为省行数写晦涩代码。
5. **状态**：原型定稿；YUVA 8 条未过与 I420 编码指令门槛未达如实标注。

## 1 码流设计与编码规则（v1 定稿）

### 1.1 容器与几何
- 头 14 B：magic `EX16`(4B) + fmt(1B: 0=I420, 1=YUVA420P) + flags(1B=0) + u32le width + u32le height。**无 CRC**（与 QOI/QOY 同口径）；解码要求精确消费（p==end、run==0），逐读边界检查。整图 API 仅一次紧上界 malloc（编码 `14 + raw_n + G*(yuva?8:4) + 64`；解码 `raw_n`）。
- 平面：Y(w×h)、U(cw×ch)、V(cw×ch)、A(w×h)（仅 YUVA），cw=(w+1)/2、ch=(h+1)/2，输入顺序 Y,U,V[,A]。
- 宏组 32×2 像素，按 gy（0..ceil(h/2)-1）外、gx（0..ceil(w/32)-1）内扫描；每宏组 6 个逻辑块：Y0(行 y0, x0..)、Y1(行 y0, x0+16..)、Y2(行 y0+1, x0..)、Y3(行 y0+1, x0+16..)、U(色度行 gy, x=16gx)、V(同上)。YUVA 再加 4 个全分辨率 A 块（几何同 Y0..Y3）。每块有效样本 n：Y0/Y2 为 min(16,pw)、Y1/Y3 为 max(0,pw−16)（行 y0+1 不存在时为 0）、U/V 为 min(16,cw−16gx)；pw=min(32,w−32gx)。n=0 的块无载荷、字段写 0。
- 预测器（每块 1 bit）：**LEFT** = 同行前一样本；行首（x==0）规则：Y0/U/V/A0 在 gx==0 时若该行不是第 0 行则取**上一平面行最后一字节**（plane raster wrap），否则 0；Y2/A2 在 gx==0 时 LEFT 恒为 0（其上一行最后一字节在本宏组内尚未解码）。**UP** = 上一平面行同列样本（色度取上一色度行），仅 gy>0 可用。

### 1.2 组 token（2-bit kind）
- `kind=00` **普通组**：4 B 头 = 低位 2b `00` + 6 个 5-bit 字段（Y0,Y1,Y2,Y3,U,V 顺序，LSB-first）；字段 bit0=pred(0 LEFT/1 UP)、bit1..4=tag。YUVA 下 `00` 隐含 4 个 A 块全部 LEFT-zero（A 不变，0 额外字节）。
- `kind=01` **Zero-Run**：1 B token = bits0..1=01，bit2=dir（0 LEFT-zero / 1 UP-zero），bits3..7=count5；count 1..30 直接，31 表示再读 1 B ext（count=31+ext，最大 286）；count=0 非法。LEFT-zero 宏组 = 该宏组所有块（含 A）LEFT 残差全零；UP-zero 同理（要求 gy>0）。run 跨宏组行连续合并，短尾组参与。
- `kind=10` **短组**（I420 与 YUVA 均可）：1 B token = bits0..1=10，bit2 yconst，bit3 a_changed，bit4 yup，bits5..7 必须为 0。
  - yconst=1：6 个 YUV 块全为常量块；随后 6 B 常量值（顺序 Y0,Y1,Y2,Y3,U,V；n=0 槽写 0 并忽略）。
  - yup=1（要求 gy>0 且 yconst=0）：6 个 YUV 块全部等于 UP（按行从上一行拷贝）。
  - yconst=0 且 yup=0：6 个 YUV 块全部 LEFT-zero（按行左值填充，含 wrap 规则）。
  - YUVA：a_changed=1 时随后接 A 子头 + A 载荷；a_changed=0 时 A 按 LEFT-zero 填充。I420 下 a_changed 必须为 0。
- `kind=11` **A 变化组（仅 YUVA；I420 非法）**：4 B 普通 YUV 头，随后 YUV 块载荷，再 A 子头 + A 块载荷。
- 编码器优先级：所有平面（含 A）LEFT-zero → LEFT run；否则 UP-zero → UP run（pending run 同向优先延续；pending=UP 而当前 LEFT-zero 则切回 LEFT run；LEFT 优先于非延续 UP）；否则 YUV 满足 yup/yconst/left-zero → 短组；否则普通组（kind 11 如 A 变化）。

### 1.3 A 子头（kind 11 或短组 a_changed=1）
- amode byte 低 2 位：`0`=A-UP-zero（1 B，要求 gy>0）；`1`=A-CONST（2 B：amode + 值，全部有效 A 样本=该值）；`2`=A-tags 全 4 块（3 B：2b mode + 4×5b 字段自 bit2 起，字段=pred|tag<<1；随后 4 个 A 块载荷）；`3`=A-tags 紧凑（2 B：2b mode + bits2..5 为 4-bit 显式掩码（非 LEFT-zero 的 A 块），k=popcount(mask) 必须 1..2；随后按槽位顺序 k 个 5-bit 字段自 bit6 起，未置位块按 LEFT-zero 填充；显式块载荷随后）。
- 编码器 A 选择顺序：A 全 LEFT-zero → kind 00/短组 a_changed=0（0 B）；否则 A-UP-zero → amode 0；否则 A 全常量 → amode 1；否则掩码 k≤2 → amode 3，k≥3 → amode 2。

### 1.4 16 样本块 tag（载荷全字节对齐）
16 样本固定宽 w 严格 `2w` B；短尾 n<16 时固定宽载荷 `ceil(n*w/8)` B；短尾 sparse 位图用 `ceil(n/8)` B（n=16 为 2 B）。所有位打包 LSB-first。
- `0` ZERO：0 B。
- `1..8` FIXED w=1..8：d=(s−pred) mod 256 视为 [−128,127]，u=d+2^(w−1)∈[0,2^w−1]，16 样本按 w bit/样本打包；解码去偏置后 LEFT 前缀和（w≤5 用单乘法前缀和 + negvec 表）/UP 逐字节加。
- `9` ESCAPE2：基宽 k=2，基载荷 4 B（n<16: ceil(2n/8)），基值=min(u+2,3)，u∈[−2,0] 对应 0..2，3=转义；按样本顺序追加原始残差字节（d mod 256）。
- `10` SPARSE1：1 B = pos(4b) | d(4b 补码, [−8,7])；恰好 1 个非零残差（w≤4）。
- `11` SPARSE-SMALL：位图（ceil(n/8) B；n=16 为 16-bit）+ c 个 4-bit 补码残差按位置升序（低半字节先）；要求所有非零残差∈[−8,7]（w≤4）。c 由置位数确定。
- `12` SPARSE8：位图 + c 个原始残差字节（升序）。
- `13` SPARSE2：3 B = [pos0(4b) | pos1(4b)] + d0 + d1；恰好 2 个非零残差，pos0<pos1（解码拒绝非规范）。
- `14` ESCAPE4：基宽 k=4，基载荷 8 B（n<16: ceil(4n/8)），基值=min(u+8,15)，u≥15 转义（基覆盖 [−8,6]），转义字节按样本顺序。
- `15` ESCAPE3：基宽 k=3，基载荷 6 B（n<16: ceil(3n/8)），基值=min(u+4,7)，u≥7 转义（基覆盖 [−4,2]），转义字节按样本顺序。

### 1.5 编码器选择（剪枝规则）
- 每块先做零残差短路（LEFT 或 UP 全等）；组级 run/短组已前置。
- w 由 signed-fold m=d⊕((d&0x80)?0xFF:0) 的 OR 折叠 + 128 项表得出；LEFT/UP 两种预测器都计算残差与 w。
- **预测器按代价选择**：score16 用与 emit16 相同的剪枝模式集合估算字节代价，取较小者（相等取 LEFT）；短尾用 x16_tail_score 同样双评。剪枝：
  - w≤4：c=1→SPARSE1(1B)；w=2 c=2→SPARSE-SMALL(3B)；w=3 c≤6 / w=4 c≤10→SPARSE-SMALL；w=3,4 且 c>6（或关闭 sparse 消融时）尝试 ESC2（4+c2）与 w=4 的 ESC3（6+c3）。
  - w≥5：c=2→SPARSE2(3B)；否则 SPARSE8 若 2+c<2w；c≥4 时尝试 ESC2、ESC4、ESC3（更小者覆盖）；c=1 用 SPARSE8(3B)。
  - 所有模式选择严格 `<` 才替换（同代价偏好更早/fixed）。
- 短尾（n<16）用完整代价比较（含 SP1/SPS/SP8/SP2/ESC2/ESC3/ESC4 与固定宽），载荷按 ceil(n*w/8) 等公式。

### 1.6 解码器
- 逐读边界检查（`end-p` 差值比较避免越界指针运算）；n==16 固定宽快路径在剩余 ≥16 B 时一次 16 B 载入，否则拷贝到 16 B 临时缓冲；n<16 走标量路径。拒绝：非法 kind（I420 的 kind 11）、run count=0、A 子头非法 amode/掩码 k、SPARSE2 非升序、越界 tag 位图/位置、截断/尾随字节、run 超出图像、非法 header。解码不分配堆内存（整图 API 只分配输出像素）。

## 2 正确性

- [tests_ex16.c](tests_ex16.c)：23 尺寸 × 10 图样 × 2 格式 = 460 例；尺寸 {1×1,1×7,2×1,2×2,3×5,7×9,8×8,15×17,16×16,17×5,31×17,32×32,33×19,48×33,64×48,123×77,257×129,4096×2,8192×2,5000×3,13000×2,32×640,120×120}；图样含全零、全 255、渐变、伪随机、行重复、低值随机、稀疏、A=0 隐藏非零 RGB、alpha 梯度等。O2：`synthetic cases=460 failures=0 negative_cases=6 negative_failures=0`；ASan/UBSan（-O1 -g -fsanitize=address,undefined，detect_leaks=1，halt_on_error=1）同结果，日志 ignored `san_tests.log`。
- [real_check.c](real_check.c)：i420_strat、yuva_strat、bear_i420、bear_yuva、new4_i420、new4_yuva 共 67 项；O2 与 ASan/UBSan 均 `real_ok=67 failures=0 stream_bytes=34759292`（ignored `real_o2.log` / `san_real.log`）。
- perf_driver 验证（[results/verify_*.json]，320+119+25+32+1+1+4+4 项，own_public_ok 全 1，无 failures）：全部清单 `failures=[]`。
- 负向用例：小合成流的所有前缀截断（步长抽样）、尾随字节、坏 magic、坏 fmt 均被拒绝（6/6）。

## 3 压缩率（perf_driver public encode，QOY = third_party/qoy.h e2e）

| 清单 | 项数 | EX16 总字节 | QOY 总字节 | 严格更小 | 总差 |
|---|---:|---:|---:|---:|---:|
| i420_strat | 25 | 29,234,170 | 33,749,197 | **25/25** | −13.378% |
| yuva_strat | 32 | 3,853,634 | 5,573,189 | 30/32 | −30.854% |
| i420_full320 | 320 | 668,814,077 | 782,840,259 | **320/320** | −14.566% |
| yuva_full119 | 119 | 22,226,143 | 27,562,904 | 111/119 | −19.362% |
| bear_i420 | 1 | 169,201 | 170,480 | 1/1 | −0.750% |
| bear_yuva | 1 | 221,549 | 228,958 | 1/1 | −3.236% |
| new4_i420 | 4 | 545,502 | 644,203 | 4/4 | −15.321% |
| new4_yuva | 4 | 735,236 | 887,706 | 4/4 | −17.176% |

**YUVA 未过 8 条（yuva_full119）**：r10a52 (9,266 vs 8,629, +637)、r10a44 (12,583 vs 12,196, +387)、r10a37 (11,175 vs 10,876, +299)、r10a41 (8,443 vs 8,264, +179)、r10a42 (13,370 vs 13,244, +126)、real_icon_family (16,031 vs 15,913, +118)、r10a33 (8,450 vs 8,392, +58)、r10a31 (12,084 vs 12,083, +1)。yuva_strat 中未过的 2 条即 r10a42 与 real_icon_family。

### 3.1 逐决策字节消融（strat 集，verify_* 中同构建变体）

| 决策/变体 | i420_strat 字节 | Δ vs ex16 | yuva_strat 字节 | Δ vs ex16 |
|---|---:|---:|---:|---:|
| ex16（定稿） | 29,234,170 | — | 3,853,634 | — |
| 无 cost-based 预测器（oldpred，仅按宽度选） | 29,772,901 | +1.84% | 4,103,198 | **+6.48%** |
| 无 sparse 模式（nosparse） | 30,191,809 | +3.28% | 4,719,050 | **+22.5%** |
| 无 escape 模式（noesc） | 29,797,256 | +1.93% | 3,895,583 | +1.09% |
| 无 ESC3 | 29,386,211 | +0.52% | 3,861,942 | +0.22% |
| 无 ESC4 | 29,406,182 | +0.594% | 3,863,044 | +0.24% |
| 无 SP2 | 29,239,938 | +0.02% | 3,870,960 | +0.45% |

说明：CONST tag 的字节价值实测仅约 1.4–1.6 KB（strat 集），已被**短组 yconst** 取代；tag 15 先给 SP1_8（仅 0.01% 命中）后改给 ESC3（I420 −0.52%、YUVA −0.22%）。wrap 预测器、A-tags 紧凑子头、短尾代价预测器与短尾 ceil(n/8) 位图均在开发中以字节对比验证（分别带来 hphoto/hgame、r10a29/r10a42 等翻转或收窄）。

## 4 性能短筛选（**非最终验收**；CPU9，单线程 public API，seed=1607）

### 4.1 主筛选（3 轮 × 80 ms，warmup 20 ms；loadavg 1.52–1.56；elapsed 5.02 s / 2.52 s）
| 集 | label | 编 MB/s | 编 instr/B | 编 cyc/B | 解 MB/s | 解 instr/B | 解 cyc/B |
|---|---:|---:|---:|---:|---:|---:|---:|
| i420_strat | **ex16** | 353.9 | **24.11** | 11.86 | 703.1 | **10.74** | 5.69 |
| i420_strat | qoy_e2e | 357.6 | 19.33 | 11.33 | 462.0 | 17.00 | 9.08 |
| yuva_strat | **ex16** | 771.6 | **9.42** | 5.24 | 1609.5 | **4.54** | 2.56 |
| yuva_strat | qoy_e2e | 678.1 | 12.25 | 6.06 | 761.4 | 9.50 | 5.23 |

- 对照目标：i420_strat 编 <16.5（**未达**，实测 24.11；QOY3 19.33）、解 <12.0（**达成**，10.74）；yuva_strat 编 <10.5（**达成**，9.42）、解 <7.5（**达成**，4.54）。
- 吞吐相对 QOY（同驱动配对中位数之比）：i420 编 0.979×/解 1.467×；yuva 编 1.138×/解 1.979×。i420 编码吞吐与 QOY 基本持平但指令更多；解码指令少 36.8% / 52.2%。
- 文件：`results/timing_i420_strat_screen16.json`、`results/timing_yuva_strat_screen16.json`；原始样本在 ignored `run_time_*/raw_samples.csv`。

### 4.2 结构消融（2 轮 × 60 ms，warmup 20 ms；非最终）
| 集 | label | 编 instr/B | 解 instr/B | 字节 |
|---|---:|---:|---:|---:|
| i420_strat | ex16 | 24.11 | 10.74 | 29,234,170 |
| i420_strat | oldpred（仅宽度选预测） | 16.59 | 10.81 | 29,772,901 |
| i420_strat | nosparse | 22.17 | 10.65 | 30,191,809 |
| i420_strat | noesc | 16.11 | 10.69 | 29,797,256 |
| yuva_strat | ex16 | 9.42 | 4.54 | 3,853,634 |
| yuva_strat | oldpred | 7.67 | 4.73 | 4,103,198 |
| yuva_strat | nosparse | 9.08 | 4.92 | 4,719,050 |
| yuva_strat | noesc | 7.96 | 4.55 | 3,895,583 |

**I420 编码瓶颈**：按代价的预测器双评（score16 对 LEFT/UP 各跑一遍剪枝模式估算）+ 稀疏/escape 试验占编码指令大头（oldpred 16.59 → 24.11 即 +7.52 instr/B，换回 1.84% I420 / 6.48% YUVA 字节；noesc 16.11 → 24.11 即 escape 试验约 +8.00 instr/B，换回 1.93% I420 / 1.09% YUVA 字节）。解码 10.74 已达到 <12.0，SWAR 单乘法前缀和（w≤5）与 16 B 固定宽快路径有效；未加 CRC，避免 ~1.8 cyc/B 串行开销。

## 5 结构覆盖率（计数构建，非计时）

### 5.1 i420_strat（25 项）
- 组：普通组 803,668；LEFT run token 17,878 覆盖 61,934 组；UP run token 20,909 覆盖 133,123 组（跨行合并后）。
- 块 tag 使用（块数）：tag0(ZERO) 827,231；固定 w1..8 = 37,559 / 770,768 / 552,983 / 421,388 / 293,715 / 302,331 / 133,184 / 29,981；ESC2 55,731；SP1 330,920；SPARSE-SMALL 630,643；SPARSE8 68,530；SPARSE2 7,590；ESC4 189,732；ESC3 151,342。

### 5.2 yuva_strat（32 项）
- 组：普通组 153,948；kind3（A 变化）57,838（A-UP 5,397、A-CONST 188、A-tags 55,766）；LEFT run token 11,313 覆盖 45,741 组；UP run token 6,923 覆盖 127,506 组。
- 块 tag 使用：tag0 247,686；w1..8 = 18,214 / 177,966 / 27,979 / 7,530 / 6,807 / 6,578 / 3,312 / 575；ESC2 6,945；SP1 213,872；SPARSE-SMALL 222,944；SPARSE8 81,331；SPARSE2 23,507；ESC4 9,885；ESC3 8,058。

（见 `results/mode_counts_i420_strat.json`、`mode_counts_yuva_strat.json`。）

## 6 实现规模与文件

- `research/qoi-next/exp16_yuv/ex16_yuv.h`：**1,381 物理行**（非空 1,354；非空非注释近似 1,302 counted）——**原型超 800 行预算**；包含计数构建宏（EX16_COUNTERS）与消融开关（EX16_NO_SPARSE/NO_ESC/NO_ESC3/NO_ESC4/NO_SP2/BEST_PRED），正式参考可去掉 ~80 行诊断/开关并合并 tail/16 路径。SHA-256 `3f80cd313b32c22691944b27dccd2c188817ffee9b8de9a605e3278b0de30953`。
- 其它：`ex16_plugin.c`（perf14 ABI 插件，61 行）、`tests_ex16.c`（153 行）、`real_check.c`（79 行）、`count_stats.c`（59 行）、`bench.py`（211 行）、`build.sh`、`check.sh`、`count_stats.py`。哈希见 ignored `build_sha256.txt`。

## 7 限制与风险

1. **YUVA 8 条未过**（见 §3）：全部为 120×120 reaction（7 条）与 256×256 icon。根因量化：
   - 这些流的**载荷本身已不差于 QOY**，差距来自**宏组级固定开销**：普通组 4 B YUV 头（30-bit 字段）+ A 变化组 2–3 B A 子头 + 组级 run 粒度。120 宽每行 4 组，其中 1/4 是 24 样本短尾组，A 在多数普通组变化（r10a42：230 普通组 × 4 B = 920 B 头 + A 子头约 316 B，占 13.4 KB 的 ~9%；real_icon_family：1,992 B 头 + A 子头约 1,422 B，占 16.0 KB 的 ~21%）。
   - QOY 将模式/run 信息内嵌在每 2×2 块（6 样本）码字里，run 可在 2×2 块粒度开始/结束；EX16 的 run 与短组只到 32×2 宏组粒度，因此“大片相同 + 局部变化”的图标/反应图在开销上吃亏。EX16 载荷更小（real_icon_family 载荷 12,609 B ≪ QOY 总流 15,913 B），但开销抵消收益。
   - r10a31 差 1 B、r10a33 差 58 B 属边界摩擦（本轮按要求收口，未再调参）。
2. **I420 编码指令未达 <16.5**（24.11 instr/B；短筛选）：瓶颈为预测器双评 + escape 试验；解码 10.74 达成 <12.0。短筛选非最终（3 轮、非独占、loadavg≈1.5、无 CI），不能当验收结论。
3. **行数 1,381 > 800**：原型未收敛；需 Stage 2 删诊断/开关、合并 helper 与 tail 路径，并评估删减低收益模式以收口参考实现。
4. **数据/环境边界**：仅 I420+YUA420P（未做 I422/I444/NV12）；仅 GCC 16.2.1 x86-64 little-endian（memcpy 读 64-bit 依赖 LE）；未做 aarch64 QEMU 编译运行；无 CRC（按 QOI/QOY 口径，精确长度校验替代）；未做多线程/流式；ASan/UBSan 只覆盖 460 合成 + 67 真实项（未对 2 GB 全量跑 sanitizer；全量用 perf_driver O2 回环验证）。
5. **可比性**：QOY 为 e2e（含 planar↔native 转换在计时内）；字节为 third_party/qoy.h 输出；计时为非独占短筛选；所有性能数字需在 lead 的静默窗口复测。

## 8 下一步修复建议（给 lead / Stage 2）

1. **I420 编码降指令（当前最大缺口）**：用便宜的预测器近似选择（只在两预测器宽度差 ≤1 或一侧 c≤2 时做完整 score；或先做 4-op 零/常数/低宽度判定，只有可能改变选择时才评分），把 score16 的两次完整模式估算降为一次或两次轻量计数；再把 escape 试验从“全量 c2/c3/c4 三连”降为按宽度剪枝（w=5..8 只试最可能 k，或按 c 与阈值查表），噪声块（c 高）直接固定宽度。目标：不回退逐流字节前提下把 i420_strat 编 instr/B 压到 <16.5。
2. **YUVA 8 条收口（目标 119/119）**：
   - (a) **块级零掩码短组**（6-bit 非零块掩码 + 仅非零块 5-bit 字段，零块只需 pred 位；n=1 时 3 B 头 vs 4 B）；(b) **A 子头 4-bit 标签 + 由对应 Y 块派生预测器**，把 A 子头从平均 2.9 B 压到 2 B 常见（甚至考虑 3-bit A tag 子集）；(c) 扩展短组为“YUV 全 LEFT-zero/UP-zero/常量 + A 子头”的所有组合，减少普通 4 B 头；(d) 若要再加模式，考虑把 ESC2/ESC3/ESC4 的 k 选择编码进 payload 或合并 tag，腾出 tag 给 **SPARSE2-small（2 B）** 或 **8 样本分半宽度**（对 120 宽短尾与图标边缘收益最大）；(e) QOY 的 per-2×2 run 粒度是根本优势，若要 100% 逐流胜出，建议评估“2×2 块级零/同块 run”子语法（需控制行数）。
   - 先以 r10a52（+637）、r10a44（+387）、r10a37（+299）的 120×120 为例逐项消融确认开销占比。
3. **参考实现收敛**：在 c99ref16 中删去 EX16_COUNTERS/消融宏、合并 x16_enc_tail/x16_dec_tail 与 16 样本路径（长度参数统一），把 1,381 行压到 ≤800 counted；并加 I422/I444/NV12 适配。
4. **验收**：待 lead 在静默窗口用 gate16 重测 I420/YUVA 编解码 instr/B/cycles/B 与吞吐；ASan/UBSan 全量或抽检；aarch64 QEMU 编译/运行；与独立解码器交叉验证。
5. **风险提示**：bear_i420 余量仅 −0.75%（169,201 vs 170,480），后续任何字节回退都需监控该流；hphoto01 在无 ESC3 时失败、r10a29 对 ESC3 余量极小，说明当前 100% I420 胜利依赖全部 escape 模式，不可轻易删减。

## 9 复现（WSL，worktree 根目录）

``sh
bash research/qoi-next/exp16_yuv/build.sh          # driver + qoy_e2e + ex16(+消融变体) + tests；日志在 ignored build 目录
bash research/qoi-next/exp16_yuv/check.sh          # O2 tests + ASan/UBSan tests + 67 项真实回环 (O2/San)
# 字节/回环（full 集可用 EX16_LABELS=ex16,qoy_e2e 缩短时间）
python3 -B research/qoi-next/exp16_yuv/bench.py verify research/qoi-next/perf14/manifests/i420_strat.tsv i420_strat
python3 -B research/qoi-next/exp16_yuv/bench.py verify research/qoi-next/perf14/manifests/yuva_strat.tsv yuva_strat
env EX16_LABELS=ex16,qoy_e2e python3 -B research/qoi-next/exp16_yuv/bench.py verify research/qoi-next/perf14/manifests/i420_full320.tsv i420_full320
env EX16_LABELS=ex16,qoy_e2e python3 -B research/qoi-next/exp16_yuv/bench.py verify research/qoi-next/perf14/manifests/yuva_full119.tsv yuva_full119
# 同法 verify bear_i420/bear_yuva/new4_i420/new4_yuva
# 模式统计（计数构建，不用于计时）
python3 -B research/qoi-next/exp16_yuv/count_stats.py i420_strat research/qoi-next/perf14/manifests/i420_strat.tsv
python3 -B research/qoi-next/exp16_yuv/count_stats.py yuva_strat research/qoi-next/perf14/manifests/yuva_strat.tsv
# 非验收短筛选（CPU9，3 轮 × 80 ms；确认 bench.lock 空闲）
env EX16_LABELS=ex16,qoy_e2e EX16_CPU=9 python3 -B research/qoi-next/exp16_yuv/bench.py time research/qoi-next/perf14/manifests/i420_strat.tsv i420_strat_screen16 3 80 20
env EX16_LABELS=ex16,qoy_e2e EX16_CPU=9 python3 -B research/qoi-next/exp16_yuv/bench.py time research/qoi-next/perf14/manifests/yuva_strat.tsv yuva_strat_screen16 3 80 20
``

## 10 证据文件

- 跟踪内：`research/qoi-next/exp16_yuv/` 下 `ex16_yuv.h`、`ex16_plugin.c`、`tests_ex16.c`、`real_check.c`、`count_stats.c`、`count_stats.py`、`bench.py`、`build.sh`、`check.sh`；`results/verify_{i420_strat,yuva_strat,i420_full320,yuva_full119,bear_i420,bear_yuva,new4_i420,new4_yuva}.{json,csv}`；`results/mode_counts_{i420_strat,yuva_strat}.json`；`results/timing_i420_strat_screen16.json`、`timing_yuva_strat_screen16.json`、`timing_i420_strat_ablation16.json`、`timing_yuva_strat_ablation16.json`。
- ignored `bin/qoi-next-research/build-exp16-yuv/`：`logs/build.log`、`san_tests.log`、`san_real.log`、`real_o2.log`、`build_sha256.txt`；`run_verify_*/{verify.csv,driver.log}`、`run_time_*/{raw_samples.csv,run_info.json,driver.log}`；插件 `plugins/*.so`。

**最终状态：EX16 YUV 原型完成并定稿（正确性 0 失败；I420 100% 逐流胜出；YUVA 111/119；YUVA 性能双目标达成、I420 解码达成、I420 编码 instr/B 24.11 未达 <16.5；原型 1,381 行超 800 行预算，需 Stage 2 收敛）。task-90 完成；未 stage/commit；未修改授权范围外文件。**
