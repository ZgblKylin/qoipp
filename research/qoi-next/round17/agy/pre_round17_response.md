以下为第 17 轮可执行实施方案，基于 [c99ref16/qoi_next.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref16/qoi_next.h)（69 函数 / 1,327 分号）、[post_round16_response.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round16/agy/post_round16_response.md) 与 [qoi-next-validation-16.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/docs/qoi-next-validation-16.md#L211-L261) 逐函数核定。

---

### 一、优先级、验收闸门与 ≤800 行重构变更清单

**总体优先级与闸门维持不变**：**P0 性能全面拉过上游 ＞ P1 YUVA 119/119 消灭 7 条小超 + 正常格式化 ≤800 行重构 ＞ P2 收窄相对 QNC2（`c99ref15`）的 I420/RGBA 回退**；第 17 轮坚持四布局（RGB24/RGBA32/I420/YUVA420P），第 18 轮再扩八布局 + NV12。作 **3 处细化**：
1. 依据 [qoi-next-plan.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/qoi-next-plan.md#L5-L11) 约束 4，本轮不另起 `eng17`，`c99ref17` 是唯一正式性能验收主体；
2. 正常格式化硬指标入脚本：`count_lines.py ≤ 800`（目标 ≤755），且 `>120 ch` 行 ≤10、最大行宽 ≤140、总分号 ≤850、禁止单行堆砌 ≥3 条语句；
3. Stage 1 短筛 RGB 解码放宽至 `≤14.0 instr/B`（冲刺 `≤13.0`；因其高 IPC 在 14.0 已稳超 1.25× QOI）。

**为什么能在提速同时压回 ≤800 正常行**：`c99ref16` 的 1,327 分号主要来自 4 处结构重复，去重可净砍 **~520–560 正常行**：
- **核心去重（−130 行，字节等价）**：LSB-first 打包下，`n<16` 清零尾部后调用 `qn_pack8(u0,w)`/`qn_pack8(u1,w)` 写入 16 B 栈缓冲 `b[0]`/`b[w]`，其前 `ceil(n·w/8)` 字节与 `qn_pack_bits` **逐比特等价**；解码同理（零填 `b[16]` + `memcpy` + `qn_unpack8` + 掩码）。由此**彻底删除** `qn_pack_bits`、`qn_get_bits` 及 `qn_emit`/`qn_get_block` 中 `FIXED`/`ESCAPE` 的 4 段短尾标量循环，`n==16` 仅留 2 行免拷贝直读/直写快路径。
- **收拢微型 helper（−110 行，字节等价）**：将 `qn_add8/sub8/signfold/nzmask/ge/lomask/himask` 改回简洁表达式宏；`qn_sum_msb` 换为单乘 `qn_count_msb2`；**删除** `qn_adv`、`qn_emit_run`、`qn_est`、`qn_cache_group`、`qn_res_left/up`、`qn_recon_left/up`（并入块编解码）；合并 `qn_eq_prev16/_n`、`qn_eq_up16/_n`（UP 直接 `memcmp`）。
- **统一 YUV 4 槽调度（−100 行，字节等价）**：抽 1 个 ~12 行 `qn_plane4` 填 4 槽 `(ptr, up, n, prev)`，消除 `qn_yuv_encode/decode` 与 `qn_enc_alpha/dec_alpha` 重复写 5 遍的 Y0..Y3/A0..A3 寻址；合并 `qn_dec_alpha` 的 `am=2/3` 循环；`kind=2`（`yup`/LEFT-zero）复用 `qn_fill_run`（加 `do_a` 标志）。
- **合并 RGB 抽取与单轨化（−100 行）**：合并 `qn_extract` 4 分支及 `qn_ext4_rgb/rgba`；消 `qn_rgb_encode` 的双轨 `du0/du1`、`rqcache` 拷贝和 `flat_long`/`cnt` 重复循环；修正 `qn_store_group` 末组多写 1 B（第 4 组末像素仅写 3 B，解除 `raw+32` 越界写依赖）。

**精确变更清单（新建 `research/qoi-next/c99ref17/`，只读保留 `c99ref16`；按序推进，每步过回归）**：
1. **Step A（字节等价重构）**：`c99ref17/qoi_next.h` 完成上述结构去重 + `qn_store_group` 末字节修复；`c99ref17/count_lines.py` 加行宽/分号硬检。验收：14 manifests 762 项流 SHA 与 `c99ref16` **100% 一致**，正常行压至 ~690。
2. **Step B（解码 P0，字节等价）**：改 `qn_dec_yuv_block`、`qn_rgb_b1`、`qn_get_block`、`qn_put_px`（`tag==0`/SP1 短路、`negvec[6]` 乘法前缀和、`w≤4` 合并读、批量写像素）。验收：762 项仍与 `c99ref16` **逐字节等价**，4 布局解码全过 Stage 1。
3. **Step C（编码 P0，允许小幅字节变化）**：改 `qn_width`/`qn_plan`/`qn_enc_block`（128 B `wtab`、单乘计数、去 `up` 二次读、预测/escape 剪枝）；改 `qn_rgb_encode`/`qn_region_build`（单轨门控、原地 cache + undo 日志、`uint32_t` 比对、4 点预筛、修挂起 RUN 1 B 偏差）。验收：编解码 8/8 达标或贴近 Stage 1 线。
4. **Step D（语法 QNC3 v2，P1/P2）**：删 `SPARSE2` 换 `HALF_FIXED`（tag 12）；加 YUV `kind=2` 稀疏组头 + A 子头 1 B 快捷码 + 修 `am=3 k=0`。冻结后建 `qnc3-spec17/`、`simd17/`、`gate17/`、`round17-verify/`。

---

### 二、P0 性能改动预期收益、置信度与实现注意点

基线为 `c99ref16` 短筛选 `instr/B`（I420 31.47/16.27、YUVA 12.12/6.81、RGB 55.41/21.22、RGBA 18.44/7.79）：

1. **RGB/RGBA 单轨门控 + 原地 `cache` + undo 日志 + `uint32_t` 比对**：RGB 编 **−24 ~ −30**、RGBA 编 **−6.5 ~ −8.0**（置信度：**高**）。注意点：`cache` 改为 `uint32_t[64]` 单次相等比较；`!rq_open` 先算 B1，仅当 `base_cost > 22/24 B`（`RGBA && !alpha_const` 放宽至 `18 B` 保图标）才试探 B2R；`rq_open` 先原地跑 `qn_region_build` 并用 `undo_idx[16]/undo_val[16]` 记录覆写，若 `rqlen <= 18–20 B` 直接提交**跳过 B1**，否则算 B1、B1 胜则倒序回滚 `cache`。
2. **RGB 4 点采样单预测器预筛**：RGB 编 **−5 ~ −8**、RGBA 编 **−1.5 ~ −2.2**（置信度：**中高**）。注意点：`n==16 && y>0` 时对像素 `0/5/10/15` 算粗 SAD，仅 `sad_u * 8 < sad_l * 9` 才提取/变换 UP 行；整行非末组省去 `qn_ldpx` 的 16 次 `p+4<=end` 边界判断。
3. **YUV 预测器/Escape 剪枝 + 单乘计数 + `n==16` 快路径 + `wtab`**：I420 编 **−14 ~ −16**、YUVA 编 **−3.5 ~ −4.5**（置信度：**高**）。注意点：`w_L==1` 跳过 UP，`|w_L−w_U|≥2` 直接取小不双评 `qn_plan`；按 `w` 限 escape（`w=3` 只 `ESC2`，`w=4` 且 `c>6` 试 `ESC2/3`，`w=5..6` 且 `c≥4` 试 `ESC3/4`，`w≥7` 只 `ESC4`，保留 ESC3 防 `hphoto01`/`r10a29` 回退）；复用零检已加载的 `u0/u1`；用 `(((g0>>7)+(g1>>7))*QN_ONE)>>56` 合并计数乘法；128 B `static const qn_wtab` 替代分支 `qn_bl`；`n==16` 消除 `(k*n+7)/8` 除法。
4. **共享解码快路径**：I420 解 **−5.5 ~ −6.5**、YUVA 解 **−2.0 ~ −2.5**、RGB 解 **−6.0 ~ −8.0**、RGBA 解 **−2.0 ~ −2.8**（置信度：**极高**）。注意点：`qn_dec_yuv_block` 与 `qn_rgb_b1` 入口对 `tag==0` 直接填 `prev`/拷 `up`，对 `SPARSE1` 直接填两段；`n==16 && !pred && w∈[1..5]` 统一复用 `qn_negvec[6]` 单乘法前缀和（RGB 颜色/A 块同步受益，必须用 `qn_add8` 避免 `w=5` 的 `0x80` 跨字节进位）；`w≤4` 合并单次 `qn_ld64`；`qn_put_px` 行内连续写 `uint32_t`/3B 免逐像素回绕分支。

---

### 三、P1/P2 语法改动、QNC3 v2 规范与独立解码最小要求

**全部 4 项均纳入第 17 轮（合计净增仅 ~25–35 行）**，唯一条件项是 B2R `0xFC COPY_UP`（仅当 `HALF_FIXED` 共享后 RGBA 相对 QNC2 仍 >0% 时才评估恢复）：
1. **`HALF_FIXED` 替换 `SPARSE2`（tag 12，YUV/RGB 共享）**：仅 `n>8` 合法（`n≤8`→`ERR_GRAMMAR`）；1 B 头 `w0 | (w1<<4)`（`w0,w1∈[0..8]`，`>8` 非法），前半 8 样 `w0` B + 后半 `n−8` 样 `ceil((n−8)·w1/8)` B，`w=0` 表该半块全零；复用 `pack8/unpack8` 与 `negvec[6]`。预计 I420 省 2.5–4.0%、RGBA 省 1.5–2.5%。
2. **YUV 稀疏组头（复用 `kind=2` 的 `sub=tok>>5`）**：`sub=0` 沿用 v1 短组；`sub=1`（`yconst=yup=0`，总头 **2 B**）接 1 B `idx(3b,0..5) | f0(5b)`，余 5 块 LEFT-zero；`sub=2`（总头 **3 B**）接 2 B 两对 `idx|f`（`idx0<idx1<6`）；`sub≥3` 拒绝。
3. **A 子头 1 B 单槽码 + 修 `am=3 k=0`**：`am=1` 承接原低频模式（`a0==0x01` 为 `A-UP-zero`，`a0==0x05` 为 `A-CONST`+1 B，余拒）；**`am=0` 改为 1 B 单槽头**（`slot=(a0>>2)&3`，`code4=a0>>4` 查 16 项只读表映射 `pred∈{0,1} × {w1..w4, SP1, SPS, SP8, HALF}`）；`am=3` 修为 `mask=(a0>>2)&15u` 并严格拒 `k==0` 或 `k>2`。与稀疏组头叠加可砍掉 7 条失败图标的固定头税（>1.6 KB）。
4. **修 B2R 挂起 RUN 1 B 偏差**：纯编码器 `E` 修正，0 行净增。

**`QNC3 v2` 规范与独立解码器最小要求**：保持 14 B 容器 `"QNC3"` + `hflags=0`（明确 v2 与 v1 原型不兼容、以头 SHA 区分）；语法冻结后按 [QNC3-spec.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/qnc3-spec16/QNC3-spec.md) 体例更新 §2/§3/§5，产出 2 页 A4 PDF（三路页数=2、MD/HTML/PDF/BUILD_INFO/REPORT 哈希闭环）；独立 Python 解码器仅按规范重写，须通过四布局参考流全模式命中交叉 + 全部新边界手写合法/非法流（`HALF_FIXED` `n≤8`/`w>8`、稀疏组 `idx` 越界/乱序、`am=0` 16 项、`am=1` 非法值、`am=3 k=0` 拒）+ **≥10,000 次** C-vs-Python 差分变异 fuzz 0 差异。

---

### 四、验证、门禁与完成定义

- **Stage 1 短筛 `instr/B` 准入**（未过不进静默计时、不排 PDF）：I420 ≤16.5/≤11.0；YUVA ≤9.0/≤4.8；RGBA ≤9.5/≤5.5；RGB ≤19.0/≤14.0（解码冲刺 ≤13.0）。
- **Stage 2 静默窗口 `gate17`**：预注册冻结头文件 SHA 与清单，单核独占绑核（静默核查 loadavg 与 `bench.lock`），`public` API 同轮交错配对。**主体**为 `c99ref17` vs 上游（`qoi_c`/`qoy_e2e`），4 个 overall 套件同时并跑 `c99ref15`、`c99ref16`（消除跨条件对比）并附记 `lz4_fast`。**套件**沿用 [gate15/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/gate15/REPORT.md) 的 4 overall + 5 holdout + 30 固定内容类别（含 4 布局 `window`）；每套件 **n=5 轮**（或 n=3、CI 跨阈值自动 +5 复跑），10,000 次 bootstrap 95% CI。**Overall 阈值**：I420 ≥1.10×/≥1.45×、YUVA ≥1.15×/≥1.80×、RGBA ≥1.00×/≥1.05×、RGB 解 ≥1.15× / 编冲刺 ≥1.00×（底线 ≥0.95× 须显式标未达 8/8）；30 类与 5 holdout 单独列报 ≥0.95× 达标率。
- **压缩率全集**：固定 **14 manifests（762 项）** 硬闸门——相对上游全部 100% 严格胜出（含 YUVA **119/119**、`bear_*` 3/3、`new4_*` 12/12）；相对 `c99ref16` 四布局严格更小；相对 `c99ref15` 满足 RGBA ≤0.0%（≤40.25 MB）、RGB ≤−7.0%、YUVA ≤−1.5%、I420 ≤+3.0%（≤637.5 MB）。同步复用 [wide16](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/wide16/REPORT.md#L168-L195) `wide_runner --ex16-label ref17 --tag c99ref17` 测 `bin/data` **四原生布局 1,006 项**（回环 0 失败、胜率 ≥99.0%）+ **NV12/NV12A 133 项**转换语义回环（0 失败，标注非原生支持，凑齐 1,139 项）。
- **本轮完成定义**：① `c99ref17` 过格式化/行数/严苛 C99（x86-64 & aarch64）/ASan+UBSan/QEMU aarch64；② 14 manifests + `wide16` 1,139 项压缩率与回环落盘；③ `gate17` 静默窗口与 CI 矩阵落盘；④ `qnc3-spec17` 2 页 PDF 与 Python 独立交叉/fuzz 闭环；⑤ `simd17` 落盘；⑥ 独立 `round17-verify`（技术证据与用户约束分判）与迭代后 `/agy-headless` 交叉验收完成、工作树无残留。

---

### 五、`simd17` 最小范围、预期输出与验收标准

独立目录 `research/qoi-next/simd17/`（不占 800 行预算）：
- **AVX2 + NEON 16 样本块核（各 ~150–200 行）**：覆盖 `FIXED w=1..8` 打包/解包、`HALF_FIXED` 8+8 拼接、16 样 LEFT 4 步移位前缀和/UP 加减、RGB/RGBA 16 px `(R−G,G,B−G)` 批变换（AVX2 `vpshufb`；NEON `vld3q/vld4q`/`vextq`）。验收：与 `c99ref17` 在 ≥10,000 真实+随机块上 **100% 逐字节等价**；x86-64 AVX2 实测相对标量块核解码 **≥2.0×**、编码 **≥1.8×**；aarch64 NEON 交叉编译零告警、反汇编确认真实 NEON 指令并过 **QEMU aarch64 功能对拍**（不报 QEMU 性能）。
- **CUDA（SIMT）兼容性审计与消融**：量化两项字节代价——① YUV 行首去跨行 `yr0[-1]` wrap（行首 LEFT 固定 0，预期 <0.05%，若近乎零损失可同步评估合入 v2）；② 在 14 B 头 `hflags` 定义每 64 行独立条带复位位（复位 `prev/cache/run`、截断 UP）的 4 布局字节开销（预期 <1.5%）。输出 ≤1 页 warp-cooperative（`__shfl_up_sync` 4 步前缀和）映射说明（有 `nvcc` 则加最小 `.cu` 冒烟编译）。

---

### 六、风险、取舍顺序与止损条件

1. **核心冲突取舍（正常格式化 ≤800 行 vs 8/8 性能双超）**：**绝对底线**依次为“正确性/零越界 ＞ 真实不压行 ≤800 行 ＞ 四布局对上游压缩率胜出”。若 800 行与 RGB 编码极致吞吐冲突，优先保 **7/8 稳超上游 + RGB 编 ≥0.95×**，绝不重演压行；若 I420 编码速度与 QNC2 字节冲突，允许 I420 对 QNC2 在 +3.0%–+3.5% 微让，绝不重引入变长码毁掉速度；不强塞 `COPY_UP`。
2. **四条硬止损线**：
   - **行数止损**：Step A–D 正常格式化后若 >800 行或分号 >850，立即停加特性，按“砍 YUV `sub=2` 双块稀疏头 → 砍 RGB 低命中标签”顺序减脂，禁止靠压行过检；
   - **RGB 编码止损**：单轨门控 + undo 日志 + 4 点预筛落地后，若 `rgb_strat` 编仍 >20.5 instr/B，停止在 B2R 启发式上继续打补丁，固定版本入 `gate17` 并诚实报差，第 18 轮重审 RGB 单轨路线；
   - **YUVA 防过拟合止损**：三项语法落地后若仍有 1–2 条小图微超，严禁针对单图加 2×2 子块或专用 magic，防止 `wide16` 泛化退化，如实披露剩余项；
   - **沉没成本止损**：两轮调优后 Stage 1 仍有核心项远超红线（如 I420 编 >18.5 或 RGBA 编 >11.0），立即中止不跑静默 `gate17` 与 PDF 排版，转热点反汇编复盘。
