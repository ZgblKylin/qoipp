以下基于方案 A（架构解耦）细化第 18 轮实施方案，对齐 [qoi-next-plan.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/qoi-next-plan.md) 硬约束与 [post_round17_response.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round17/agy/post_round17_response.md) 基线决策。

---

### 一、Track 1（`exp18-rgb-single`）：QOI-Plus 单遍快核

#### 1. 码流语法与熵设计（单字节前缀 256 码空间，字节对齐、无熵编码）
像素顺序按行扫描；状态仅 1 个 `prev` 像素（初值 `(0,0,0,255)`，RGB 可令高位为 0）与 64 槽 `uint32_t cache[64]`（帧首清零并预置 `cache[h(prev)] = prev`）。

| 前缀码 | 名称 | 长度 | 语义（残差均模 256，相对预测值 `P`） | 刷 `cache` |
|---|---|---:|---|---|
| `0x00..0x3F` | `INDEX` | 1 B | `px = cache[b0]` | **否** |
| `0x40..0x7F` | `DIFF` | 1 B | `dr,dg,db ∈ [-1,2]`（2+2+2b，贴合 `floor AVG` +0.5 偏置） | 是 |
| `0x80..0xBF` | `LUMA` | 2 B | `dg ∈ [-32,31]`(6b)，`dr−dg,db−dg ∈ [-8,7]`(4+4b) | 是 |
| `0xC0..0xDF` | `RUN` | 1/2 B | `0xC0..0xDE`: 重复 `L` `1..31` px；`0xDF`+ext: `32..287` px | **否** |
| `0xE0..0xEF` | `UP_RUN` | 1/2 B | `0xE0..0xEE`: 拷上行 `1..15` px；`0xEF`+ext: `16..271` px（`y==0` 拒） | **否** |
| `0xF0..0xF7` | `WIDE_LUMA` | 3 B | 19b=`dg ∈ [-64,63]`(7b)+`dr−dg,db−dg ∈ [-32,31]`(6+6b) | 是 |
| `0xF8..0xFB` | `LUMA_A` | 3 B | 仅 RGBA：10b=`dg∈[-8,7]`+`drg,dbg∈[-4,3]`(4+3+3b) + 8b `a` | 是 |
| `0xFC` | `OP_A` | 2 B | 仅 RGBA：`rgb = L_rgb`，新 8b `a`（纯 Alpha 变化省 60%） | 是 |
| `0xFD` | 保留 | — | 解码拒绝（`ERR_GRAMMAR`） | — |
| `0xFE` / `0xFF` | `RGB`/`RGBA` | 4/5 B | 字面 3B（保持 `L_a`）/ 4B（RGB 流中拒 `0xF8..0xFC,0xFF`） | 是 |

- **预测器 `P`**：`y==0` 恒为 `L`；`y>0` 默认用 5 指令无分支 SWAR 均值 `P = (L & U) + (((L ^ U) & 0xFEFEFEFEu) >> 1)`（无跨字节进位）。Track 1 必做 10 分钟消融对比 **AVG-Edge**：`P = (U == UL) ? L : ((L == UL) ? U : avg(L, U))`（仅 2 次 `uint32_t` 比较编译为 `cmov`，行首设 `UL=L` 自动退化为 `U`），可消除水平 UI 硬边振铃同时保留自然图 2D 降方差收益。
- **是否需要带位宽 DIFF/LUMA**：**不需要**块级可变位宽（16 样转置正是标量 RGB 编码 >30 instr/B 的硬件墙）。改用 **1B `DIFF` → 2B `LUMA` → 3B `WIDE_LUMA` → 4B `RGB`** 连续阶梯，直接填平 QOI 从 2B 跳 4B 的 2B 悬崖。
- **RGB/RGBA 差异与小图/图标/BearSheet**：RGB 全程无 Alpha 分支；RGBA 仅在 `px.a != L.a` 冷路径触发 `OP_A`/`LUMA_A`，将反锯齿文字/图标/BearSheet 边缘由 QOI 的 5B `OP_RGBA` 压至 2–3B；且无宏组头税，`INDEX64` + 2B 长 `RUN`/`UP_RUN` 在小图标与 `r8screen08` 上天然胜过 QOI。

#### 2. 去分支与零浪费编码策略、预算与陷阱
- **编码热循环顺序**：① `px == L` → 紧内层批扫整段 `RUN`（RGBA 64-bit 一次比 2 像素），消去 QOI 每像素 `if (run > 0)`；② `y>0 && px == U` → 行内 64-bit 批扫 `UP_RUN`；③ `h = ((px ^ (px >> 16)) * 0x45D9F3Bu) >> 26`（4 指令单乘替代 QOI 11 指令 4 通道乘加），命中 `cache[h] == px` 直接发 `INDEX` 跳过 `P` 与差分；④ 仅全部未命中才算 `P` 与差分，用无符号位或折叠范围判定（如 `(ur|ug|ub) < 4u`、`(lg<64u) & ((lrg|lbg)<16u)`）把 QOI 的 6 次有符号分支压成 **1 次分支**。解码按 `b0 >> 6` 四分派，`INDEX` 只读不回写，`UP_RUN` 走非重叠 `memcpy`。
- **延迟/批更新边界**：普通像素不可跨像素延迟更新 `cache`（会破坏后续 `INDEX` 语义）；唯一合法批跳过是 `RUN`/`UP_RUN` 内零更新（`UP_RUN` 像素已在上行入表）及解码 `INDEX` 零哈希。
- **预算**：行数 ~185–195 计行（helpers ~25 + enc ~85 + dec ~80，**≤200 行**）；预计 `instr/B`：RGB 编 16.0–18.5 / 解 10.5–12.5（0.98–1.20× QOI），RGBA 编 8.0–9.5 / 解 4.2–5.2（1.00–1.25× QOI）。
- **陷阱与禁止项**：严禁重引任何 B1 块核/转置/多预测器试算；严禁在 `RUN`/`UP_RUN` 内刷 `cache`；`UP_RUN` 单次长度必须受限于**行内剩余像素**（确保 `dst - stride` 严格非重叠，满足 `memcpy` 无 UB 且兼容 strip）；RGB24 末像素严禁 4B 越界读/写（坚持 `malloc(raw)` 零尾冗余）。

---

### 二、Track 2（`exp18-yuv-fast`）：YUV 正常格式快核（≤460 计行）

#### 1. 模块划分与保留/删除清单
- **行数预算（真正正常格式，0 逗号串行）**：SWAR 原语 + 16 样块编解码 **~220 行** + YUV 宏组/run/A 子头 **~160 行** + 行组调度与平面读写 **~80 行** = **≤460 行**（集成 `c99ref18` 加容器/公共 API ~85 行 + Track 1 ≤195 行 = **~740 行 ≤ 800**）。
- **块 tag（4b，YUV 独占，彻底删除 `rgb` 分支与 `CONST` tag13）**：
  - **保留**：`0` ZERO、`1..8` FIXED、`9` SPARSE1、`10` SPARSE-SMALL、`11` SPARSE8、`12` SPARSE2（护 BearSheet 与图标）、`13` ESCAPE2、`14` ESCAPE4、`15` **`HALF_FIXED`（替原 ESC3**，`n>8` 合法，1B `w0|(w1<<4)`，`w0,w1≤8`，0 表全零半块）。
  - **删除**：原 `tag 15 = ESCAPE3`、`qn_pack_bits`/`qn_get_bits`（短尾 `n<16` 零填后统一复用 `qn_pack8`/`qn_unpack8`）。
- **宏组 `kind` 与 A 子头**：
  - **保留**：`kind=00` 4B 普通头（YUVA 隐含 A 不变）；`kind=01` 跨行联合 Zero-Run；`kind=10` 极简短组（仅 `yup`/`a_changed`，复用 `qn_fill_run`，bit2/bits5..7 严格为 0）；`kind=11` YUVA 普通组+A 子头；**合入 `rowzero`**（`gx==0` 行首 LEFT 前驱恒为 0）。A 子头保留 `ref16` 4 码（`0` UP-zero、`1` CONST、`2` 全 4 槽 3B、`3` 1–2 槽紧凑 2B）并**修复 `am=3`**（`mask=(a0>>2)&15u`，严格拒 `k==0`/`k>2`/无效高位非零）。
  - **删除**：`yconst` 短组（及编码端 6 块常量预扫）、`kind=10 sub=1/2` 稀疏组头、`am=0` 16 项单槽表、全部 `[-1]` 跨行负索引。

#### 2. 恢复 `exp16_yuv` 级性能（I420 解 ≤11.0 / 编 ≤19.0）与 SIMD/SIMT 兼容
- **解码收复 4+ instr/B（对齐 [ex16_yuv.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp16_yuv/ex16_yuv.h) 的 10.74）**：
  1. 拆分 `static inline qn_dec16` 与冷路径 `qn_dec_tail`，`n==16` 零除法、零 `lomask/himask`；
  2. **彻底去除栈清零**：`qn_dec16` 顶部严禁 `tmp[16]={0}`（仅 `end-p < 16` 罕见末尾分支才走局部拷贝）；
  3. **`w==8` 直通**跳过 `qn_unpack8`，`w≤4` 单次 `qn_ld64` 拆两半；`tag==0`/SP1 入口短路直填；
  4. **编译期常量 `k`**：`ESC2`/`ESC4` 分别字面传 `2u`/`4u` 给 `static inline qn_unpack8`，消除变量移位；
  5. **`w≤5` 单乘法前缀和**：`n==16 && !pred && w≤5` 用 `qn_add8(qn_add8(u*QN_ONE, prev*QN_ONE), qn_negvec[w])`（`HALF_FIXED` 两半各自复用，`w==0` 半块跳过前缀和）。
- **编码压入 <19.0 instr/B（≥1.05× QOY3）**：
  1. **单次算宽**：`qn_enc16` 用 128B `qn_wtab` 算完 `wL/wU` 后直接透传给 `qn_score16`/`qn_emit16`，用单乘 `qn_count_msb2`；
  2. **预测器双评剪枝**：零短路复用已载入 `u0/u1`；`wL != wU && min(wL,wU) <= 4` 直接选窄侧不双评；`wL == wU <= 2` 仅比非零数 `cU < cL`；仅在 `wL == wU >= 3` 或 `min(wL,wU) >= 5 && |wL−wU| == 1` 时双评 `qn_score16`（双评率由 ~80% 降至 ~30%）；
  3. **每块最多 1 档 escape**：`w=3..4 && c>6` 只试 `ESC2`；`w≥5 && c≥4` 时 `c≤8` 只试 `ESC2`、`c>8` 只试 `ESC4`（兼顾脉冲与高纹理块，避免 `ref17` 误杀）；
  4. **`HALF_FIXED` 零重算**：直接复用 `signfold` 后的 `m0, m1` 查表得 `w0, w1`（仅 `w≥3 || d0==0 || d1==0` 评估，`cost=1+w0+w1`）。
- **SIMD/SIMT 保持**：16 样块核语义与 [simd17](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/simd17/REPORT.md) 60,612 块对拍 100% 兼容（仅同步 `HALF_FIXED=tag15`）；合入 `rowzero` 消去负索引满足 warp/tile 边界安全；容器 `hflags` bit0 保留为 64 行独立 strip 扩展位（RGB 与 YUV 均可在 strip 边界清零状态并行，不增首版核心行数）。

---

### 三、第 18 轮并行执行、隔离与集成策略

- **分工与时间盒**：
  - **Track 1（`exp18_rgb/`，CPU11，2.5–4h）** 与 **Track 2（`exp18_yuv/`，CPU9，2.5–4h）** 严格并行、独立构建目录（`bin/qoi-next-research/build-exp18-{rgb,yuv}/`），**2h 硬中点检查**；脚本禁止硬编码跨目录路径。
  - **Lead 工具轨（并行 30–45 min）**：复核 `c99ref16/results` 只读 SHA、归档 `c99ref17` 为 `FAILED_EXPERIMENT`；升级 `count_lines.py` 加入**零逗号语句串联检查**（`clang-format` 等价重排校验 + 顶层逗号赋值拦截）与 `bytes ≤ 44KB`、`semicolons ≤ 800` 硬检；准备 `gate18`/`wide16` 预注册脚本骨架。
  - **是否同步做 `spec18`/`verify18`**：**不同步写正文 PDF 或 Python 解码器**（避免语法未定返工），仅在 Track 1/2 均过关并完成 `c99ref18` 集成与静默 `gate18` 冻结 SHA 后一次性执行 `simd18` 对拍 + `spec18` 2 页 PDF + 10k 差分 fuzz + `round18-verify`。
- **两轨最小交付报告格式（`REPORT.md` 6 节）**：① 源码 SHA + 升级版 `count_lines.py` 输出；② 严苛 C99 0 告警 + 合成/负向 O2 & ASan/UBSan 0 失败；③ 全布局清单压缩率（对上游与 `ref16` 胜/平/负 + 失败 Top-5）；④ 绑核短筛 `instr/B`、`cyc/B`、`MB/s` 及配对倍率（附 loadavg/`hw_ok`）；⑤ 关键消融（T1: `AVG` vs `AVG-Edge`/各 op；T2: 双评与单 escape）；⑥ 风险与复现命令。
- **集成顺序与防冲突**：前缀严格隔离（`qn_rgb_*` / `qn_yuv_*` / `qn_blk_*`），零共享可变状态；合并顺序为 `容器/API (~85行)` → `Track 2 (≤460行)` → `Track 1 (≤200行)`，集成后先做 762 项与单轨原型流 SHA 逐字节一致校验，再跑 `count_lines.py`、QEMU 与 `wide16`。

---

### 四、不对称失败处置、收敛停机判据与验收清单

- **不对称结果处理**：
  - **T1 过、T2 未过**：不放弃方案 A；给 T2 最多 1 次 90 min 热点反汇编定位（查内联/spill/双评）；若 I420 编在 19–20 instr/B 但 MB/s 已 ≥1.05× QOY3 且行数/字节达标，仍按帕累托集成。
  - **T2 过、T1 未过**：若仅压缩率微差（如 RGB −12%），最多 1 轮排查 `AVG-Edge`/`WIDE_LUMA`/`OP_A`，若可 100% 胜上游即放宽软目标集成；若速度 <0.90× QOI 或成片输 QOI，**立即停步不集成**，向用户呈报定量边界请裁决（放宽 800 行 / 接受标量 RGB 编靠 SIMD 补齐 / 拆分 RGB 与 YUV 规范）。
- **停止加语法与上报边界判据**：① 达到下方验收清单即冻结语法；② 新增语法对 762 项总字节收益 **<0.3%** 或每 50 行 **<0.2%** 即止；③ 仅修 ≤5 张小图（如 YUVA 剩余 4 条共 524 B）或致 `wide16` 退化即回滚；④ T1 方案 A 触底即停步上报用户。

#### 第 18 轮可执行验收清单
- [ ] **Track 1 准入**：≤200 正常行（0 逗号串行）；RGB 71/71（≤−14%）、RGBA 185/185（≤−24%）、Bear 1/1 胜 QOI；短筛编解 4/4 ≥0.95× QOI（目标 ≥1.00×）；ASan/UBSan 0 失败。
- [ ] **Track 2 准入**：≤460 正常行；I420 350/350 胜 QOY3、YUVA ≥114/119 胜 QOY4、总字节较 `ref16` ≤−0.8%；短筛 I420 ≤19.0/≤11.0（≥1.05×/≥1.40×）、YUVA ≤9.5/≤4.8（≥1.10×/≥1.75×）；ASan/UBSan 0 失败。
- [ ] **`c99ref18` 集成硬检**：升级版 `count_lines.py` 全 PASS（counted≤800、分号≤800、≤44KB、0 逗号串行）；x86-64/aarch64 严苛 C99 0 告警、QEMU/ASan/UBSan 全绿；762 项回环 0 失败（≥755/762 胜上游）且 `wide16` 1,006 项回环 0 失败、胜率 ≥99.0%。
- [ ] **闭环冻结（仅前三项全绿后执行）**：单核静默 `gate18`（95% CI，I420/YUVA 4/4 ≥1.05×、RGB/RGBA 解 ≥1.05× 编 ≥0.95×）→ 同步 `simd18` 块核对拍 → `spec18` 2 页 PDF + 独立 Python 解码 ≥10,000 差分 fuzz 0 差异 → `round18-verify` 与迭代后交叉验收。
