同意启动第 19 轮“上报前最小高信息量速度补证”，严格限定为新建隔离副本、≤3 小时时间盒、不集成/不写 PDF/不跑正式静默 gate，完成后立即停机上报裁决。四项确认与细化如下：

### 一、Track 1（`exp19_rgb`）：具体改法与风险

保留 `exp18_rgb` 原样，主变体（`QOI_PLUS_DIFF_G=0`）**零语法、零字节变化**，直击 RGB 解码 `11.80 instr/B` 却 `7.81 cyc/B`（IPC 偏低）的根因：

1. **消除 RUN 64 位除法**：将 [qoi_plus.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp18_rgb/qoi_plus.h#L276-L277)（及编码 [L147-L148](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp18_rgb/qoi_plus.h#L147-L148)）的 `pos % w`/`pos / w` 改为行内快加 `x += (uint32_t)n; if (x >= w) { if (x < 2u * w) x -= w; else x %= w; }`（`w ≤ 400M` 无 32 位溢出）。用 `dp < row1`（`row1 = dst + stride`）替代 `y == 0u`，彻底删去循环中的 `y` 维护。
2. **消除逐像素乘法与索引寻址**：解码循环改维护字节指针 `dp`、`dend`、`last_px = dend - ch`、`stride = (size_t)w * ch` 与输入指针 `sp`/`send`。上行预测直接 `qp_load(dp - stride, ch)`（`w ≥ 1` 保证距 `dend` 至少差 1 像素，RGB 4B 读安全）。
3. **拆分 `WIDE_LUMA`/`LUMA_A` 并缩短 `prev` 依赖链**：拆开 [qoi_plus.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp18_rgb/qoi_plus.h#L297-L307) 的运行时 `is_a` 为 `if (b0 < 0xF8u)` 与 `else if (b0 < 0xFCu)`，使 `ch == 3` 专化版死码消除全部 Alpha 分支；同时将 `qp_add3` 改为无跨字节进位 SWAR 加（先打包 `dr/dg/db`，与 `qp_pred(prev, u)` 并行计算，再用 `((P & 0x007F7F7Fu) + (d & 0x007F7F7Fu)) ^ ((P ^ d) & 0x00808080u)` 合并），压低循环关键路径延迟。
4. **`DIFF_G` 10 分钟消融**：用 `#ifndef QOI_PLUS_DIFF_G`（默认 `0`）隔离；编码端提前算 `dgr/dgb` 供 `DIFF_G`/`LUMA`/`WIDE_LUMA` 复用。仅记录 256 项字节差（观察 RGB 是否能多省 ≥1%、`r10a50` 是否翻正）与 `instr/B`，绝不混入主变体。

**风险**：① 窄图（`w=1`）跨多行 RUN 若漏写 `else x %= w` 会错行；② `UP_RUN` 恰落至末像素（`dp == dend`）时禁止对 `dp - 3` 做 4B `qp_load`（ASan 越界读），改为 `if (dp < dend) prev = qp_load(dp - ch, ch)`；③ RGB 末像素写仍须走 3B 路径。

---

### 二、Track 2（`exp19_yuv`）：具体改法与风险

保留 `exp18_yuv` 原样，目标 `I420 enc ≤19.0 instr/B`（需较 23.79 降 ≥4.8 instr/B，即每 16 样块省 ≥77 条指令）：

1. **`qn_enc16` 编译期 `n==16` 专路与内联**：在 `qy_yuv_encode` 对内部满宏组（`pw == 32 && rows == 2`）分派 `qn_enc16`，边缘尾块留给 `qn_enc_tail`。`qn_enc16` 彻底移除 [qn_enc_block](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp18_yuv/qoi_yuv.h#L300-L376) 中每块 4 次 `lomask`/`himask` 及动态 `chunks`/`nb`；将 `qn_plan16`/`qn_emit16` 标 `always_inline` 并入 `qn_enc16`（消除 out-of-line 与 `QnBlk` 栈传递，且 `qn_emit16` 对 `w == 8` 跳过 `qn_pack8` 直写）。注意 `qn_enc16` 自身在 6 个宏组调用点是否强内联需实测，防止 L1i 膨胀。
2. **收紧双评**：删除 `wl >= 5 && wu >= 5 && |wl - wu| == 1` 的双评；对 `wl == wu >= 5` 取消二次 `qn_plan16`（改非零计数 `c` 决胜）。若仍高于 19.0 instr/B，再将 `wl == wu` 的 `3..4` 也改 `c` 决胜。
3. **零损门控 `HALF_FIXED` + 轻剪 `ESC2`**：`n == 16` 时 `1 + w0 + w1 < 2w` 严格等价于至少一半宽 `≤ w - 2`，用 9 项常量表 `qn_halfmask[w]`（`w=3..8` 对应 `0x7F/7E/7C/78/70/60 * QN_ONE`）预判 `!(m0 & hm) || !(m1 & hm)`，**零字节损失**跳过 ~80% 块的两次 `qn_width_or`；顺手关闭 `w == 3` 时的 `ESC2` 检测（仅 `esc ≤ 1` 才省字节，收益极微）。

**风险**：① **`bear_i420` 是 350/350 胜率最紧项**（仅领先 QOY3 1,607 B / −0.94%），剪枝后须首检该项与 I420 总字节 ≤+0.5%；② 须用 `exp18_yuv` 解码器解码 `exp19_yuv` 码流，确保零语法漂移；③ 预计新增 ~90–140 计行，如实用 [count_lines18.py](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/tools18/count_lines18.py) 报告，严禁压行/逗号串行。

---

### 三、是否并行做“行数极限验证”？明确结论：不必再试

[post_round18_response.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round18/agy/post_round18_response.md) 第二节已用格式无关的分号下界完成充分反证：仅 `qoi_yuv.h + api` 即 828 分号/1,228 计行，无损重构底线 ~1,333 行，强砍 6 项核心语法再废 `qn_dec16` 仍 ~872 行且压缩与解码全线崩盘。再造“残废 ≤800 / ≤460 版”无新增信息量，徒耗时间盒。**仅在用户明确裁决选项 B（宁砍 RGB 或弃标量速度也要守 800 行）后**，再按指定方向定向裁剪。

---

### 四、第 19 轮验收清单与上报口径

两项达标后即可**立即停机向用户提交 A/B/C/D 裁决**，但汇报措辞须准确克制——不能笼统宣称“仅行数阻止完美交付”，而应表述为：**“在纯 C99 标量 8/8 速度全胜上游且四布局大幅压缩胜上游的前提下，800 正常行是唯一硬阻断；同时明示 3 项既有折中：① 本轮仍属非静默短筛，最终 95% CI gate 留待裁决后封板；② RGB −10.80% 未达 −14% 软目标且较 `ref16` +14.69%、无块级 SIMD；③ 逐项胜率 RGBA 184/185（差 `r10a50` +72 B）、YUVA 111/119（差 8 项共 1,300 B），且两轨尚未合入统一容器。”**

**可测量验收清单**：
- **合规卫生**：x86-64/aarch64 严格 C99（`-Wall -Wextra -Wpedantic -Werror`）0 告警；`count_lines18.py` 0 逗号串行、0 压行、0 超 140 列；报告顶部标 `EXPERIMENTAL_OVER_BUDGET`。
- **正确性与字节**：两轨单测（O2 + ASan/UBSan，Track 2 含 aarch64 QEMU）与全集回环（256 RGB/RGBA + 506 YUV）0 失败；`exp19_rgb` 主变体 256 项**逐字节等于 `exp18_rgb`**；`exp19_yuv` 码流被 `exp18_yuv` 100% 兼容解码，I420 相对 `exp18_yuv` ≤+0.5% 且保持 **350/350 胜 QOY3**。
- **速度短筛**（两轨**串行**单核绑核、`hw_ok=1`、建议 5×120 ms 降噪并录 `loadavg`）：RGB 解 **≥1.05× QOI**（`instr/B ≤11.2`）且 RGB 编/RGBA 编解不退化；I420 编 **≤19.0 instr/B 且 ≥1.05× QOY3**，I420 解/YUVA 编解维持达标。
- **止损**：若任一项在时间盒内未达线，同样如实冻结并上报，不开启第 20 轮自迭代。
