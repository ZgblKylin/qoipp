以下是对 QOI Next 第 16 轮的交叉验收意见与第 17 轮高杠杆方案。所有判断均基于工作树实测代码与产物核查，实事求是、不回避短板。

---

### 1. 对第 16 轮定位、诚实边界与隐性失真的审查

**总体定性认可**：同意将第 16 轮定性为**“新架构验证/原型轮”**，同意 [round16-verify/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round16-verify/REPORT.md) 的**“技术证据 PASS、用户约束 FAIL”**判定——**绝不宣称达标**。同意**保留 [c99ref15/qoi_next.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref15/qoi_next.h)（QNC2）作为稳定历史基线**，将 [c99ref16/qoi_next.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref16/qoi_next.h)（QNC3）标为**“非达标候选 / 第 17 轮唯一演进起点”**（QNC2 吞吐天花板已证伪，不再回头维护）。

[c99ref16/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref16/REPORT.md) 对性能与范围缺口表述诚实，但逐行复查代码与产物后，发现 **3 处前序复核未点破的关键失真/遗漏**：

1. **【最严重口径失真】“724 counted 行 ≤ 800”靠重度压行（packing）换来**：[qoi-next-plan.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/qoi-next-plan.md#L33) 明确要求**“按正常格式化后的纯 C 源码计数”**。实测对比：
   - [c99ref15/qoi_next.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref15/qoi_next.h)：`36,260 B / 800 counted`，均长 `41.7 ch`，`>120 ch` 仅 4 行，`>200 ch` 0 行，**`749` 个分号**。
   - [c99ref16/qoi_next.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref16/qoi_next.h)：**`65,726 B / 724 counted`**（体积 **1.81×**），均长 **`84.2 ch`**，最长 **`346 ch`**，`>120 ch` 高达 **181 行**，`>200 ch` **54 行**，**`1,327` 个分号（1.77×）**（单行最多硬塞 10 条语句）。按正常格式化约 **1,250–1,400 行**，实质已超 800 行预算。
2. **【根因漏解释】`c99ref16` I420 比原型小 7.58 MB 源于原型 Bug，而非速度换字节**：[exp16_yuv/ex16_yuv.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp16_yuv/ex16_yuv.h#L257-L260) 的 `x16_emit16` 在 `w==1 && c∈[2..6]` 时漏写 `w>=3` 与 `cs<best` 判定，错把 2 B 的 `FIXED w=1` 写成了 3–5 B 的 `SPARSE-SMALL`（单 `r8photo23` 多写 125 KB）。`c99ref16` 无意间修掉了该 Bug（故省 7.58 MB 并翻正 `r10a31`），说明**原型的速度与 `c99ref16` 的字节可以同时拿回，二者并不冲突**。
3. **【口径与同步瑕疵】**：
   - `c99ref16` 相对 `c99ref15` 的 `2.0–8.2×` 吞吐是**跨条件对比**（静默窗口 vs 短筛选），仅方向成立，不能当最终倍数；
   - 当前工作树中 [QNC3-spec.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/qnc3-spec16/QNC3-spec.md#L18) 和 [QNC3-spec.pdf](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/qnc3-spec16/QNC3-spec.pdf)（新 SHA `5e0c58d7…`，515,459 B，2 页，与 [BUILD_INFO.json](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/qnc3-spec16/BUILD_INFO.json) / [validation.json](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/qnc3-spec16/validation.json) 一致）**已经修正了错误优先级文字歧义**，但 [qnc3-spec16/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/qnc3-spec16/REPORT.md) 与 [round16-verify/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round16-verify/REPORT.md) 仍引用旧哈希（`8930bb44`/`8e63dfe7`）；`c99ref16/REPORT.md` §6“未做独立解码交叉与 fuzz”已过时；根目录空文件 `1` 等 4 处残留须清理。

---

### 2. 第 17 轮主次优先级、定量目标与现实性评估

**明确排序：P0 性能全面拉过上游 ＞ P1 消灭 YUVA 7 条小超（119/119）与压行重构 ＞ P2 收窄相对 QNC2 的 I420/RGBA 字节回退。**

- **理由**：核心约束（约束 4）要求 C99 参考在**性能与压缩率上均优于上游**，当前 8 个“布局×编解”方向仅 2 个过上游，是致命短板；而约束 2 允许某项大幅进步（吞吐 2–8×）时另一项有“很低程度回退”。若本轮为追 QNC2 的 618.9M 极限压缩率而重引入 Rice/变长码，会直接毁掉新架构的性能根基。但 I420 `+6.84%` 确实超出“很低回退”舒适区，必须用不毁速度的块内结构压低到 **≤+3.0%**，RGBA `+2.91%` 则有高把握压回 **≤0.0%**（翻正）。
- **现实性坦诚评估**：**第 17 轮内“同时满足 8/8 性能双超上游 + 相对 QNC2 四布局零回退 + 正常格式化 ≤800 行 + 2 页 PDF”并不现实**，主要瓶颈有二：
  1. **RGB24 编码过 QOI C（18.31 instr/B / 371 MB/s）最硬**：现行 `c99ref16` 是“B1 块 + B2R 区域”每组双算（55.41 instr/B = 3.0× QOI），即便改成单轨门控，RGB 编码也是在 0.95–1.10× QOI 边缘搏杀；
  2. **正常格式化 ≤800 行**：按当前实现量，必须砍冗余并重构才能真正在“不压行”口径下压回 800 行以内。
- **建议取舍**：第 17 轮**只保四布局**、接受 **I420 相对 QNC2 保留 ≤+3.0% 极低回退**，全力换取 **I420/YUVA 4/4 + RGB/RGBA 解码 2/2 + RGBA 编码 1/1 稳超上游，RGB 编码冲 ≥1.00×（底线 ≥0.95×）**，且相对 `c99ref16` 实现全项严格帕累托改进（更小 + 更快 + 正常格式化 ≤800 行）。

---

### 3. 性能回退根因与 ≤800 行内的优化排序

#### 3.1 为什么 `c99ref16` 比原型慢（代码定位）
- **YUV 编码（`24.11 → 31.47 instr/B`）**：[qn_enc_block](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref16/qoi_next.h#L206-L216) 与 [qn_plan](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref16/qoi_next.h#L97-L113) 取消了 `n==16` 特化（每块动态算 `lomask/himask` 与 `(k*n+7)/8`）；`up` 在零检查和 `qn_load_n` 处**重复加载两次**；`qn_sum_msb(lo)+qn_sum_msb(hi)` 跑 2 次乘法而非原型的合并 1 次（LEFT+UP 双评+3 档 escape 单块最多 16 次 64-bit 乘法）；`qn_width` 的 16 项 `qn_bl` 引入条件分支（`exp16_port` 反汇编已证实）。
- **YUV/RGB 共享解码（I420 `10.74 → 16.27`、YUVA `4.54 → 6.81`、RGB `18.51 → 21.22`）**：
  1. [qn_dec_yuv_block](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref16/qoi_next.h#L696-L702) 和 [qn_rgb_b1](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref16/qoi_next.h#L406-L416) **对 `tag==0` 竟然没有短路**！占 ~20% 的全零块也在傻跑 6 次 SWAR `qn_add8` 前缀和；
  2. 丢失了 `exp16_yuv` 的 **`w≤5` 单乘法前缀和**（`negvec[6]`），LEFT 重建关键路径翻倍；`SPARSE1` 也走全块前缀和而非直接填两段；
  3. [qn_put_px](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref16/qoi_next.h#L417-L420) 逐像素双层循环 + 行回绕分支，拖慢 B2R 解码。（注：RGBA 解码反超原型至 1276.5 MB/s，正是因为删掉 `LONG_RUN/COPY_UP` 与 palette 后 decode loop 体积变小、分支预测变好。）
- **RGB/RGBA 编码（`55.41 / 18.44 instr/B`）**：根本死结在于**每非 run 宏组都完整执行双轨编码**——先提取当前+上行、两次颜色变换、双预测器残差与 `qn_plan`（~25 instr/B），再**强制拷贝 256 B `cache`** 跑逐像素 `qn_region_build`（~26 instr/B）。双轨相加绝不可能快过单遍 QOI。

#### 3.2 优化排序（按 `Δinstr/B ÷ Δcounted行` 降序，基于正常格式化口径）

| 排序 | 目标与具体手段 | 预计收益（instr/B） | 字节影响 | 正常行数增量 |
|---|---|---:|---:|---:|
| **1 (P0)** | **RGB/RGBA 改为“单轨门控 + 消除 256 B cache 拷贝”**：① 区域外先算 B1，仅当 `base_cost > 22/24 B` 才试探 B2R（照片 85%+ 块跳过 B2R 与拷贝）；② 区域内直接原地更新 `cache`（用 ≤16 项局部 undo 日志，且当本组 B2R 代价 ≤20 B 直接提交、**完全跳过 B1 提取/转置/plan**）；③ `qn_region_build` 用 `uint32_t` 像素比对替代 4 字节比较。 | RGB 编 **−24 ~ −30**<br>RGBA 编 **−6.5 ~ −8.0** | +0.2~0.5%（可由 §4 抵消） | **+15 ~ +25**（删双算缓冲后净增极小） |
| **2 (P0)** | **RGB 单预测器预筛（省 60–70% UP 提取/变换）**：保持 O(1) 栈内存，先用组内 4 个采样像素（0/5/10/15）的 `|cur-left|` vs `|cur-up|` 绝对差和预判，仅当 UP 更优或接近时才提取/变换 UP 行；同时把 `qn_tr4` RGB 抽取精简展开。 | RGB 编 **−6 ~ −8**<br>RGBA 编 **−1.5 ~ −2.2** | +0.3~0.6% | **+12 ~ +16** |
| **3 (P0)** | **YUV 编码预测器剪枝 + Escape 剪枝 + 单乘计数**：① `w_L==1` 直接选 LEFT 跳过 UP，`|w_L-w_U|>=2` 直接取小不双评；② `count_msb2` 合并双字为 1 次乘法；③ 按 `w` 限 1–2 次 escape（`w=3` 只 `ESC2`、`w=4` 仅 `c>7` 试 `ESC2/3`、`w=5..6` 试 `ESC3/4`、`w=7..8` 只 `ESC4`）；④ `n==16` 快路径 + 消 `up` 二次 load + 128 B `wtab`。 | I420 编 **−14 ~ −16**<br>YUVA 编 **−3.5 ~ −4.5** | +0.1~0.3% | **+20 ~ +28** |
| **4 (P0)** | **共享解码快路径（`tag==0` 短路 + `w≤5` 乘法前缀和 + `w≤4` 合并读）**：`tag==0` 直接填 `prev*ONE` / 拷 `up`；`n==16 && w≤5` 恢复 `negvec[6]` 单乘法重建；`qn_put_px` 批量写 `uint32_t` 且行内免回绕判断。 | I420 解 **−5.5 ~ −6.5**<br>YUVA 解 **−2.0 ~ −2.5**<br>RGB 解 **−6.0 ~ −8.0**<br>RGBA 解 **−2.0 ~ −2.8** | 0 | **+25 ~ +32** |

**落地后预测**：I420 编/解 **~15–17 / ~10 instr/B（~430 / 750 MB/s，1.15×/1.55× QOY3）**；YUVA 编/解 **~8.0 / ~4.4 instr/B（~900 / 1,650 MB/s，1.25×/2.05× QOY4）**；RGB 编/解 **~18–21 / ~13–15 instr/B（~360–420 / 630+ MB/s，0.97–1.13× / 1.18× QOI）**；RGBA 编/解 **~8.5–9.8 / ~5.2–5.8 instr/B（~900 / 1,600 MB/s，1.04× / 1.10× QOI）**。

---

### 4. 压缩率缺口定向修复与 KISS 三元组排序

实证根因：YUVA 7 条小超（总差仅 **1,603 B**）全因 32×2 宏组 4 B 头 + 2–3 B A 子头在小图/稀疏边缘过重；I420 相对 QNC2 的 `+6.84%`（42.3 MB）源于 16 样本块“前半平坦、后半纹理”被迫整块升档；RGBA 相对 QNC2 仅差 `+2.91%`（1.17 MB）。按三元组 `(Δbytes, Δinstr/B, Δ正常行)` 排序：

1. **【P0，最高杠杆】用“8+8 半宽固定块（`HALF_FIXED`）”替换低收益 `SPARSE2`（tag 12）**：
   - 依据：[exp16_yuv/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp16_yuv/REPORT.md#L76-L86) 消融显示无 `SPARSE2` 对 I420 仅差 **+0.02%**！腾出 tag 12 改为 `1 B [w0:4 | w1:4]` + 前 8 样 `w0` B + 后 8 样 `w1` B（`w=0` 表半块全零，直接复用现有 `pack8/unpack8` 与 `w≤5` 乘法前缀和！）。
   - 三元组：I420 **−2.5% ~ −4.0%（−16 ~ −26 MB，把对 QNC2 差距压到 ≤+3–4%，并加厚 `bear_i420` 仅 −0.85% 的薄余量）**、YUVA 图标半透明边缘显著受益；编码仅在 `n==16 && w>=4` 时算 `w0,w1`（**+0.3–0.5 instr/B**），解码 **≈0 instr/B**；删 `SPARSE2` 换 `HALF_FIXED`，**净增 ~0 ~ +8 行**；100% 字节对齐、SIMD/SIMT 友好。
2. **【P0，专治 YUVA 7 条】YUV 稀疏组头 + A 子头 `k=1` 压 1 B**：
   - 复用 `kind=2` 短组空闲 `bit5=1` 表示“6 块中仅 1–2 个非 LEFT-zero 块”（2–3 B 头替代 4 B 正常头），并复用 A 子头 `am=0/1` 高 6 bit（或重排 `am=3` 仅 1 槽常见 tag）将 `k=1` 的 2 B 子头压为 **1 B**（同步修掉 `am=3 k=0` 过接受边界）。
   - 三元组：定向砍掉 `r10a52/r10a44/r10a37/r10a41/real_icon_family/r10a42/r10a33` 固定头税（合计轻松覆盖 1.6 KB，**冲击 YUVA 119/119**），顺带 I420 **−0.5% ~ −0.8%**；编/解 **≤+0.1 instr/B**；**+25 ~ +35 行**。
3. **【P1，收口 RGBA 至 ≤QNC2】修 B2R 挂起 RUN 代价估计偏差 + 视字节余量选择性恢复 B2R `0xFC COPY_UP`**：
   - 先修 `spec16` §4.5 记录的 `rqc` 少算 1 B 挂起 RUN 偏差（**0 行净增**）；再评估加回 `COPY_UP`（UI 截图大段竖向复制）或让 `HALF_FIXED` 在 RGB/RGBA 同步生效（`tag 12` 共享！）。
   - 三元组：RGBA 预计再省 **−2.5% ~ −3.5%（−1.0 ~ −1.5 MB，把相对 QNC2 `+2.91%` 翻正至 ≤0%）**；编/解 **+0.1–0.2 instr/B**；**+10 ~ +18 行**（`HALF_FIXED` 共享 0 额外行）。
4. **【不做】**：不做 2×2 块级微语法、不做局部调色板（B2R 下仅省 0.003%）、不做 Rice/gamma。

---

### 5. 范围建议：第 17 轮坚持四布局，第 18 轮再扩八布局 + NV12

**建议第 17 轮严格维持四布局（RGB24/RGBA32/I420/YUVA420P），不补 I422/I444/NV12/NV12A。** 理由有三：
1. **行数欠账必须先还**：当前实质 ~1,300 正常行，第 17 轮第一要务是通过重构（合并 `n==16`/短尾重复、消除冗余 helper、统一块规划与发射）把四布局真正压进**正常格式化 ≤740 行**（为第 18 轮留出 ~60 行扩展余量）；
2. **核心矛盾在四布局**：上游 `third_party` 基准与 6/8 性能缺口全在四布局，先打穿双超上游才符合约束 4 与约束 5；
3. **扩展低风险**：`wide16` 已验证 NV12/NV12A 语义转换 133/133 无损，四布局块核定型后，第 18 轮仅需参数化平面步长 + ~30 行 SWAR UV 拆合即可接入 4:2:2 / 4:4:4 / NV12。

---

### 6. 规范修订与 SIMD/SIMT 最小证据

- **规范**：错误优先级歧义在当前 [QNC3-spec.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/qnc3-spec16/QNC3-spec.md#L18) 与 PDF 已修复，第 16 轮收尾只需刷新 `qnc3-spec16/REPORT.md` 哈希；第 17 轮在语法冻结前**不提前排 PDF**，冻结后随 `HALF_FIXED`/稀疏组头/`am=3` 严格化一起发 `QNC3 v2` 两页 PDF 并重跑 Python 独立解码交叉。同时去掉 RGB 末组多写 1 B 依赖 `raw+32` guard 的隐患。
- **SIMD / SIMT 最小证据（放独立目录 `research/qoi-next/simd17/`，不占 800 行参考预算）**：
  1. **SIMD 实测核**：编写 ~150 行 **AVX2（x86-64 实跑加速比）+ NEON（aarch64 交叉编译 + QEMU 逐字节对拍）** 16 样本块编解码内核（覆盖 `FIXED w=1..8`、`HALF_FIXED`、Offset-Binary、前缀和/UP 与 RGB `(R-G,G,B-G)` 16 px 批变换），证明与 `c99ref17` 逐字节等价且 AVX2 解码相对标量参考获得实质加速（目标 ≥2.0×）。
  2. **SIMT（CUDA）兼容性核查与消融**：明确点破当前格式的两处 SIMT 阻塞点——**YUV 行首 `yr0[-1]` 跨行 wrap + 跨行 Run** 与 **RGB 全局跨行 `cache`**。第 17 轮做一次字节消融：评估“行首 LEFT 固定 0（去跨行 wrap）”的字节代价（预计 <0.05%），并在 14 B 头 `hflags` 中明确定义**条带/Tile 独立复位位**（如每 64 行复位 `prev/cache/run`），形成 ≤1 页的 CUDA warp-cooperative / tile-parallel 映射说明（若环境有 `nvcc` 则加最小冒烟编译）。

---

### 7. 第 17 轮可测量验收清单（Acceptance Gates）

#### A. 必达指标闸门
1. **代码规模与规范卫生（硬闸门）**：
   - 经标准格式约束（单语句单行、`>120 ch` 行数 ≤10、无 `>140 ch` 压行，分号数 ≤850）后，`count_lines.py` **≤800 counted 行**（目标 ≤750 行留余量）。
   - `gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror`（x86-64 & aarch64）均 0 告警、无 `__int128`/builtin/可写静态；QEMU aarch64 全量功能回环 0 失败；无未跟踪残留文件；修复 `am=3 k=0` 过接受与 RGB 末组越界写依赖。
2. **压缩率（硬闸门，perf14 14 manifests + wide16 四布局 1,006 项）**：
   - 相对上游：`i420_full320` **320/320**、`yuva_full119` **119/119**（7 条全消灭）、`rgb_full59` **59/59**、`rgba_full148` **148/148**、`bear_*` **3/3**、`new4_*` **12/12**；`bin/data` 四布局全量回环 0 失败且胜率 **≥99.0%**。
   - 相对 `c99ref16`：四布局总量**全部严格更小**。
   - 相对 `c99ref15`（QNC2）：**RGBA ≤0.0%（≤40.25 MB）、RGB ≤−7.0%、YUVA ≤−1.5%、I420 ≤+3.0%（≤637.5 MB）**。
3. **性能（两阶段硬闸门）**：
   - **Stage 1 短筛 `instr/B` 准入**（未过不进静默计时、不排 PDF）：I420 编 **≤16.5**/解 **≤11.0**；YUVA 编 **≤9.0**/解 **≤4.8**；RGB 编 **≤19.0**/解 **≤13.0**；RGBA 编 **≤9.5**/解 **≤5.5**。
   - **Stage 2 静默窗口 `gate17` 正式验收**（CPU 独占绑定、同台配对 `third_party` + `c99ref15` + `c99ref16`，含 95% CI）：
     - I420 编/解 **≥1.10× / ≥1.45×** QOY3；YUVA 编/解 **≥1.15× / ≥1.80×** QOY4；
     - RGBA 编/解 **≥1.00× / ≥1.05×** QOI；RGB 解 **≥1.15×** QOI、RGB 编 **≥0.95×** QOI（冲刺 **≥1.05×** 达成 8/8 双超）。
4. **规范与 SIMD/SIMT**：
   - `QNC3 v2` 2 页 A4 PDF（三路页数=2，MD/HTML/PDF/BUILD_INFO/REPORT 哈希闭环一致）；独立 Python 解码器全覆盖交叉 + ≥10,000 次差分 fuzz 0 差异；
   - `simd17` AVX2+NEON 块核逐字节等价 + AVX2 实测加速比 + CUDA SIMT/Tile 切分消融说明。

#### B. 必须的独立复核（`verify17`）
- 独立检查格式化规范（行宽分布、分号数、重格式化后行数）并重算 `count_lines.py`；
- 独立构建重跑 14 manifest 字节、静默窗口 `raw_samples.csv` 重算、`c99ref15/16/17` 同台回归；
- 独立 O2 + ASan/UBSan + QEMU aarch64（合成、隐藏 RGB、负向、fuzz）与独立 Python 解码差分；
- 独立核验 PDF 页数/文本/哈希闭环及 `simd17` AVX2/NEON 对拍结果。

#### C. 明确“不做”清单（守住 KISS）
- **不做** I422/I444/YUVA422P/YUVA444P/NV12/NV12A 原生实现（推迟到第 18 轮）；
- **不做** QNC2 / `eng15` 任何维护，不另起 >800 行的工程超集代码；
- **不做** 默认 CRC、2×2 微语法、局部调色板、Rice/变长位流、流式/多线程 API；
- **不在** Stage 1 `instr/B` 闸门过关前撰写 2 页 PDF 或跑长静默窗口。
