**总体判断**：用户的思路在**“4:4:4 统一编解码核（RGB/RGBA/YUV444/YUVA444）+ 零开销布局适配层”**上完全可行，可将正常格式化代码稳控在 **620–750 行（≤800 行、2 页规范）**且保住纯 C99 标量高速；但该路径**无法用 4:4:4 逐像素核在 4:2:0（I420/NV12/YUVA420P）上击败上游 QOY3/QOY4**。这不是工程技巧问题，而是字节对齐逐像素格式与 4:2:0 亚字节压缩之间的物理信息论壁垒。以下逐项给出明确判断与落地建议。

---

### 1. 架构可行性与行数估算

- **走“QOI-Plus 像素级单遍 + Trait”路径：行数可行，4:4:4 体验最优**。现 [qoi_plus.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp19_rgb/qoi_plus.h) 实测 366 计行（删 `DIFF_G`/`EDGE` 消融分支后约 320 行）。若核心仅处理 `RGB/RGBA/YUV444/YUVA444` 四种逻辑模型，共用 `INDEX64 / DIFF / LUMA / WIDE_LUMA / RUN / UP_RUN / LUMA_A / OP_A / RAW` 一套算子，Trait 仅在编译期切换四项参数：① 跨通道变换（RGB 开绿相对 `dr−dg, db−dg`；YUV 跳过变换，`Y` 占主位宽）；② 偏置/位宽常量；③ 初始像素与缺省 Alpha（RGB `0,0,0,255` vs YUV `0,128,128,255`）；④ 通道读写适配（32 位乘法哈希可直接复用）。行数估算：**统一像素核 ~340 行 + Trait/宏特化 ~70 行 + 容器/校验 API ~90 行 + 常用布局适配（紧排 RGB/BGR/RGBA/BGRA + 平面 I444/NV24 + 通用通道偏移表）~160 行 = 660 行左右（~450 分号）**，可稳过 `tools18` 7 项硬检。
- **走“16 样本分量块核 + Trait”路径：行数与 RGB 标量速度双不可行**。这正是 [qoi-next-plan.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/qoi-next-plan.md#L99-L224) 的原始假设，但第 16–17 轮已证伪：**纯 C99 标量下 RGB 转置墙无法逾越**（[qoi-next-validation-17.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/docs/qoi-next-validation-17.md#L76-L86) 实测 RGB 编/解高达 43.4–55.4 / 21.2–22.3 instr/B，仅 0.57–0.87× QOI；而 QOI-Plus 仅 16.68 / 10.87 instr/B）。同时仅 [qoi_yuv.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp19_yuv/qoi_yuv.h)（含 API）即 1,483 计行/992 分号，即便激进删算子也压不进 800 行且会摧毁 I420 编码速度。
- **“统一外层接口、内部保留双核”**：工程上可行且 API 更整洁，但**不能解决 800 行硬约束**（两核相加无损底线仍 ~1,550–1,650 行，实质仍是第 19 轮选项 A）。

---

### 2. 4:2:0 / 4:2:2 与布局抽象

- **严禁接口层把 4:2:0 上采样为 4:4:4 喂给逐像素核**。实测 `i420_full320`（320 图、13.86 亿像素，原始 1.500 B/px）上，[qoy.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/third_party/qoy.h)（QOY3）仅 **0.565 B/px（4.52 bpp）**（实拍 `photo` 0.697、`auto` 0.702、`game` 0.517 B/px），`exp19_yuv` 仅 **0.474 B/px**。而字节对齐逐像素核对非 `RUN`/`UP_RUN` 像素存在 **≥1.00 B/px（≥8.0 bpp）**的硬地板；将 I420 复制色度扩成 4:4:4 后，自然图像几乎无长 `RUN`，码流必然膨胀至 **~1.05–1.35 B/px**，比 QOY3 **大 +85%～+140%**，同时多处理 3 倍无效色度导致吞吐骤降。
- **将 4:2:0 伪装成 `uint8_t[4]` 打包同样失效**：若把 4 个 Y 打包为 1 个 `uint8_t[4]`，QOI-Plus 1 B `DIFF` 仅 6 位载荷，放不下 4 通道残差，全落入 2 B `LUMA`/3 B `WIDE`，叠加 UV 仍达 **~0.75–0.95 B/px**，继续大败于 QOY3。
- **最简无损抽象结论**：按 [qoi-next-plan.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/qoi-next-plan.md#L105-L111) 的分层，**布局适配层**只消解内存排布差异（RGB/BGR 30 种排列、NV12↔I420、YUYV↔I422、stride padding），**不改变采样网格**。若必须无损且胜 QOY3，核心层就必须保留“采样单元”抽象（2×2 联编 6/10 样本，或 16 样本平面分量块），使 I420/NV12/YV12 共享同一套 `(Y0,Y1,U,V[,A0,A1])` 逻辑视图；若坚持核心只看 4:4:4，则必须接受放弃 4:2:0 原生压缩与 QOY3/QOY4 对标。

---

### 3. 性能风险与 C99 Trait 落地

- **函数指针回调不可行**：[qoi-next-validation-19.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/docs/qoi-next-validation-19.md#L73-L90) 显示 RGB 解码仅 10.87 instr/B（~32 instr/px）、RGBA 仅 2.67 instr/B（~10.7 instr/px）。每像素一次间接函数调用（call/ret + 栈参 + 阻断寄存器分配与 `UP_RUN` 整段 `memcpy`）会增加 8–15 条指令，吞吐将下跌 **40%–65%**，直接输给上游 QOI。
- **C99 零开销 Trait 方案**：
  1. **X-Macro / 多次 `#include` 模板生成（主推）**：核心循环写一份（`counted` 只计一次），通过编译期宏 `TRAIT_IS_YUV / TRAIT_CH / TRAIT_LOAD / TRAIT_STORE / TRAIT_UP_COPY` 特化出 4–6 条高频热路径（RGB24/RGBA32/I444/YUVA444P），外加 1 条基于 [qoi-next-spec.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/docs/qoi-next-spec.md#L16-L24) 通道偏移表的通用路径覆盖全部 30 种排列。热路径可做到 **≤2–3% 零开销**。
  2. **核心像素用 `uint32_t` 标量打包替代 `uint8_t[4]` 数组**：内联适配器直接产出 `c0|(c1<<8)|(c2<<16)|(c3<<24)`，保留 SWAR `AVG`、SWAR 无进位加法与单指令像素比对；平面 I444 适配器可一次批量拼装 8/16 个 `uint32_t` 摊薄多指针寻址。
  3. **SIMD/SIMT 组织**：像素级 Trait 核无法做块内 AVX2/NEON 数据级向量化，仅能通过 **64 行 strip 复位**（[simd17/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/simd17/REPORT.md#L13-L16) 证实在 762 项上仅 +0.56% 字节）支持 CPU 多核与 CUDA SIMT 并行，并在布局加载层使用 `vld3q`/`vpshufb` 加速平面↔打包转换。

---

### 4. 压缩率风险与算子诚实评估

- **4:4:4 场景**：QOI-Plus + YUV444 Trait（去绿相对变换，改 `LUMA(ΔY:6b, ΔU:4b, ΔV:4b)`、`WIDE_LUMA(7,6,6)`）表现良好，因 YUV 通道已天然去相关，压缩率预计持平甚至略优于 RGB QOI-Plus（~0.85–1.05 B/px vs 原始 3 B/px）。
- **4:2:0 场景**：`exp19_yuv` 能以 350/350 胜 QOY3（−15.98%，`bear_i420` 余量仅 0.87%）和 YUVA 111/119（−21.25%），根本依赖 16 样本块的亚字节变宽（`FIXED 1..8`）、`HALF_FIXED`（贡献 92% 语法增量）与 `SPARSE/ESC`。**一套像素级算法绝无可能同时在 RGB 上胜 QOI 且在 4:2:0 上胜 QOY3/QOY4**；而一套块级算法又被 RGB 纯 C99 标量转置墙锁死。必须直面这一二选一：要么按场景分核，要么明确收缩单核适用域。

---

### 5. 第 20 轮并行最小验证方案（时间盒 ≤3 小时）

若在最终裁决前希望用实测数据定量核验该方向，建议并行跑三组最小实验（隔离在 `research/qoi-next/exp20_*`，不跑正式静默 gate/PDF）：

1. **`exp20_unified_qoi_traits`（统一 4:4:4 Trait 核心原型）**：用 `#include` 模板重构 `qoi_plus.h`，支持 RGB24/RGBA32/BGR/BGRA/I444/YUVA444P。
   - *验收*：`count_lines18.py` **7/7 PASS 且 ≤700 计行**；RGB/RGBA 256 项与 `exp19_rgb` **diffs=0**；短筛速度较 `exp19_rgb` 回退 **≤3%**（仍 ≥1.05× QOI）；I444/YUVA444P 100% 无损且编/解 ≥350 / ≥550 MB/s。
   - *止损*：Trait 导致 RGB 跌破 1.00× QOI 或超 780 行立即停止。
2. **`exp20_sampling_iface`（4:2:0 接口适配代价实测）**：在 `exp20_unified_qoi_traits` 外层接两种 4:2:0 适配——A 路（最近邻复制 UV→4:4:4）与 B 路（2×2 打包 `uint8_t[4]`/分平面尝试），实测 `i420_strat`（25 项）+ `bear_i420` + `yuva_strat`（32 项）的字节与吞吐。
   - *验收*：仅当某无损适配同时满足 **I420 总字节 < QOY3、`bear_i420` 胜、编/解 ≥1.0× QOY3、增量 ≤150 行**才判可行。
   - *止损*：只要总字节超 QOY3（大概率 +40%～+120%）或速度 <0.85× QOY3，立刻定案放弃该路径，不再调参。
3. **`exp20_simd`（Strip 并行与布局加载 SIMD 边界核对）**：为 Trait 核加可选 64 行 strip 复位，验证 4 线程并行与 AVX2/NEON 平面 I444 批加载对拍。
   - *验收*：0 字节差异、单线程开销 ≤2%、4 线程加速 ≥2.8×；明确记录无块内 SIMD 的边界。

---

### 6. 与既有裁定的关系：作为“第三条路（选项 E）”

用户提出的思路可正式立为既有 A/B/C/D 之外的**选项 E（统一 4:4:4 QOI-Plus + Trait + 布局接口层，单头 ≤750 正常行 / 2 页 PDF）**，但它并非无代价破解所有约束，核心取舍须用户明确拍板：

- **选选项 A（双头/双规范：`qoi_plus.h` ≤320 行 + `qoi_yuv.h` ≤1,350 行）**：唯一同时守住 **RGB/RGBA/I420/YUVA 8/8 标量速度全胜上游 + 762 项压缩 −14.73% + YUV 满血 AVX2/NEON 块核**，代价是突破 800 行且放弃单核统一。
- **选新选项 E（统一 4:4:4 单头 ≤750 行）**：真正守住 **≤800 正常行、KISS 单核、2 页规范、全布局矩阵与标量高速**，但必须由用户确认三项代价：① **放弃 4:2:0 原生压缩胜过 QOY3/QOY4**（要么将单核定位收缩为 4:4:4 标准、4:2:0 另置扩展头——即回归选项 A；要么接受 4:2:0 接口适配大幅落后 QOY）；② **RGB 相对不合规 `ref16` 维持 +14.69% 字节差**；③ **放弃块内数据级 SIMD**，改以 64 行 strip 并行满足多核与 SIMT 要求。

**行动建议**：先授权 **≤3 小时**跑完 `exp20_unified_qoi_traits` + `exp20_sampling_iface` 拿到 4:4:4 行数/速度和 4:2:0 字节代价的实测铁证，随即在 **A（保 4:2:0 压缩与块级 SIMD）** 与 **E（保 ≤800 行单核与 4:4:4 全布局）** 间一锤定音并进入单轮封板。
