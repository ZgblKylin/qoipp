# QOI Next 第八轮：同一 UI 效果开关受控实验（ui-control）

- 任务：共享任务 task-42（timeline tree-52c1655084dda56a，tasks=ui-control）。
- 工作目录：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`。
- 范围：只做压缩率专项的受控合成实验。不做编解码器实现，不做 AVX2/NEON/CUDA 或纯性能优化，不改 round6/round7 素材，未执行 git add/commit/stage。
- 原始数据只写入 ignored 的 `bin/qoi-next-research/data/round8/ui_control/`；本报告的 CSV/JSON 只含匿名合成样本编号 `uic000`…`uic071` 与因子名。

## 摘要

- 样本为 72 项确定性合成 UI：3 个布局 × 3 种字体抗锯齿（`bin`/`gray`/`ss4`）× 模糊（0/0.8 px）× 阴影（无/有）× 背景（纯色 `flat`/半透明合成 `acrylic`）的全因子组合，每项 1280×800、1,024,000 像素，同时输出 RGB24 与 I420。72 条 RGB24 raw 与 72 条 I420 raw 的 sha256 两两不同，PNG 与 RGB24 raw 逐字节一致（72/72）。
- 规则复算与 review-rate7 对齐：`rgb.ps1` 的 26 列在 105 条 RGB 流上 2,730/2,730 一致，QOI 操作码恒等式 420/420 一致；`i420.ps1` 的 6 列在 175 条 I420 流上 1,050/1,050 一致；合计 4,200 项检查、0 项不一致。新建 144 条流用原版参考编码器（round7 `holdout_baseline`，QOI/QOY 原版）实际编码并往返验证，144/144 通过；其中 72 条 RGB24 的 QOI 上游字节数与规则复算的 QOI 字节数 72/72 相等。
- RGB24（72 项合计，上游 QOI 20,898,125 B）：纯 GW8 为 39,106,495 B（+87.13%，严格胜 0/72）；GW8+RUN +64.76%（0/72）；只加掩码含 INDEX 为 20,688,397 B（−1.00%，45/72）；maskUp 为 16,264,270 B（−22.17%，72/72，单项 −7.67%…−64.13%）；mask+跨行复制 512 组为 −17.07%（72/72）。**“纯色/少色文字/重复图案的 UI 让块格式吃亏”只对纯 GW8 一侧成立；round7 的掩码+COPY_UP 混合在全部 72 个合成 UI 上胜出，且 clean 场景优势最大。**
- I420（72 项合计，上游 QOY 14,069,632 B）：GH16 +31.73%（9/72 胜）；GH16+RUN +22.92%（12/72）；RUN+精确上行复制 −18.37%（66/72）；RUN+逐块可选 UP −24.43%（66/72）；RUN+UP+span −26.59%（67/72，−49.38%…+4.96%）。5 个 span 失败项全部是布局 A/B、AA 三档、无模糊无阴影纯色底的 clean 项（`uic000`、`uic008`、`uic024`、`uic032`、`uic040`，+0.66%…+4.96%）；布局 C 24/24 胜。**I420 的 GH16+UP 分支在最极端的 clean UI 上确实略输，支持该分支的弱点判断。**
- near（非重复且三分量绝对变化均 ≤3 的像素）占像素 0.0555%…20.1966%。四个效果开关可解释 near 的几乎全部方差（主效应 R²=0.9909，加二阶交互 R²=1.0000），但贡献悬殊：背景 86.49%、阴影 11.26%、模糊 0.98%、AA 约 0、布局 0.35%；配对均值上 `flat→acrylic` +12.85 pp、阴影 +4.64 pp、模糊 +1.37 pp、`bin→gray` AA 仅 +0.07 pp。
- **near 比例不是单一因果**：AA 使 near 只 +0.09 pp，却让 QOI bpp 从 0.434 升到 0.771、maskUp 相对优势从 −34.4% 收窄到 −18.2%（QOI 的 RAW 字节占比从 1.5% 升到 42.5%）；阴影与 acrylic 都提高 near，但对 maskUp 的方向相反（−12.2 pp 对 +22.1 pp）；同布局近邻占比差 ≤0.6 pp 的配对中，maskUp 余量最多差 21.0 pp；全 72 项 near~maskUpΔ 的 Pearson 为 +0.539，但 flat 子集为 −0.778、acrylic 子集为 −0.615（方向翻转）。near 单独 R²=0.290，加 eq 为 0.313，再加近邻连续长度均值升到 0.857。near 是结果位置的代理量，必须同时看 near 来自哪里（是否破坏精确重复）以及近邻像素的空间聚集。
- 单遍情况：本实验只做离线整图码长估算，没有实现或验收新的单遍/固定内存编解码器，没有时延、内存测量；新候选字节数均未产出真实码流。QOI/QOY 字节数是原版参考的实际编码结果并做了往返验证。

## 1. 实验设计

### 1.1 布局与固定内容

- 画布 1280×800，圆角窗口 (24,20)–(1256,780)、圆角 16 px；全部图形、文本位置、字号、颜色、文案在各开关水平之间完全固定。三套布局共用同一设计系统（中性灰底、白卡片、蓝色强调、绿/琥珀/红/紫状态色）。
- 只用 `C:/Windows/Fonts` 下的系统字体：Segoe UI、Segoe UI Semibold、Segoe UI Bold、Consolas、Microsoft YaHei（含 Bold）、Segoe MDL2 Assets（图标）。字体文件与 SHA-256 见 results/env.txt。无外部图片素材，无随机数，渲染完全确定。

| 布局 | 名称 | 固定内容与 UI 特征 |
|---|---|---|
| A | settings | 设置窗口（英文）：左侧 7 项带图标导航与选中胶囊；右侧 3 张设置卡片（分段选择器、滑杆、主题磁贴、单选描边）、预览卡片（Aa 文本样例 + Apply 按钮）、System 信息卡（6 行左右对齐文字 + 分隔线）。大量纯色卡片 + 少色文字。 |
| B | chat_feed | 聊天卡片流（英文）：顶栏搜索框/3 个图标/头像；4 张消息卡（头像、姓名、时间、两行正文、Like/Reply 胶囊、1 条等宽代码条）；Members 卡（8 行头像+姓名+角色+在线圆点，重复结构）；Shared files 卡（3 行文件）；输入条。 |
| C | dashboard | 中文仪表盘（中文用 Microsoft YaHei）：标题与分段标签；4 张统计卡（大数字 + 小字 + 图标方块）；24 根柱的吞吐图（重复柱形、网格线、坐标标签、2 根琥珀峰值柱）；6 行服务状态（圆点 + 文字 + 状态胶囊）；3 行最近事件表。重复图案最多。 |

- 唯一颜色数（对每项去重后）：101…40,053；其中 `flat` 无模糊无阴影 clean 配置下 A 布局为 101（`bin`）→ 2,367（`gray`）。

### 1.2 五个因子与开关实现

| 因子 | 水平 | 实现 | 仅改变的量 |
|---|---|---|---|
| `layout` | A / B / C | 三个固定绘制函数，各自的内容、坐标与色彩；同一因子下不受其他开关影响 | 布局内容 |
| `aa` | `bin` / `gray` / `ss4` | 同一字体、字号、坐标：`gray` 为 Pillow/FreeType 灰度抗锯齿遮罩；`bin` 对同一遮罩以 128 为阈值二值化；`ss4` 以 4× 字号在 4× 画布渲染后 BOX 下采样到 1×。所有文字与图标字形随该因子切换。 | 仅字形边缘覆盖率（矢量形状与圆角的抗锯齿固定为 4× 超采样，关闭/开启 AA 时完全相同） |
| `blur_px` | 0 / 0.8 | 在全部图层合成完成后，对整幅 RGB 施加 `GaussianBlur(0.8)` | 整图轻微模糊 |
| `shadow` | 0 / 1 | 开：窗口投影（偏移 (0,6)、σ=14、不透明度 0.20）+ 每张卡片投影（偏移 (0,4)、σ=10、不透明度 0.16），颜色 (15,23,42)，按窗口圆角遮罩裁剪；关：完全不画投影 | 软阴影 |
| `backdrop` | `flat` / `acrylic` | `flat`：桌面不透明纯色 (221,227,236)、窗面不透明 (246,248,251)、卡片白色；`acrylic`：桌面为确定性程序化柔和渐变壁纸（三个通道不同周期/相位的正弦场，周期 83–257 px，幅度 11–13 与 5 灰度级），窗面白色 α=0.76、卡片白色 α=0.70、侧栏白色 α=0.30 叠在该壁纸上 | 纯色背景 ↔ 半透明表面/透出壁纸的合成背景（同时改变底图与表面 alpha） |

- 全因子 3×3×2×2×2=72 项，`manifest.csv` 校验 72 个因子组合各出现一次；编号 `uic000`…`uic071`。
- I420 由最终 RGB24 按项目既有约定转换（`research/qoi-next/realset/build_dataset.py` 的 BT.601 limited-range 整数近似、2×2 色度盒式平均、奇数尺寸边缘填充、布局 Y|U|V）。本实验分辨率偶数，无奇数尾。

### 1.3 指标与规则

- **QOI（上游实际字节）**：每项 RGB24 用原版 QOI（`third_party/qoi.h`，经 round7 `holdout_baseline` 的 arena 封装）实际编码→解码；字节数为完整流（含 14 B 头与 8 B 尾标记）。`bpp = 8 × 字节 / 1,024,000`。
- **QOI 操作码占比**：另按 `qoi_encode` 的顺序记账：等于前像素→RUN（每次最多 62 像素、1 B）；否则先冲掉 RUN，再优先 INDEX（哈希槽命中），再 DIFF、LUMA、RGB。输出每项的 RUN/INDEX/DIFF/LUMA/RGB 的像素数与字节数；`qoi_*_byte_pct` 的分母为完整 QOI 字节数（含 22 B 头尾），五项之和略小于 100%，差额为头尾。账目与总字节数、eq（重复像素数）、long、near 逐项核对：72/72 通过（432/432 项恒等式）。
- **eq**：与前一像素完全相同的像素数（行主序，初始前像素为黑；跨行保持）；`eq_share_pct=eq/px`。**near**：非重复且 |ΔR|、|ΔG|、|ΔB| 相对前一像素均 ≤3 的像素数（与 `rgb.ps1` 同定义）；`near_share_pct=near/px`，另给 `near_nonrepeat_pct=near/(px−eq)`。
- **近邻空间统计**：`near_run_mean = near / near_runs`（行主序中连续 near 像素段的平均长度）；`near_ge4_pct` 为位于长度 ≥4 的 near 段内的 near 像素占比。
- **RGB24 候选估算**：完全按 `review-rate7/rgb.ps1`（`Check7.Scan`）规则，对每个 8 像素完整行组选择最小码长，32 bit 固定开销 + 向上取整到字节。列含义：`gw`=GW8；`run`=GW8+RUN；`mask`=变化掩码含 QOI INDEX/DIFF/LUMA/RGB；`maskUp`=掩码 + 仅复制上一行同位置组（仅当 w×3 ≤ 49,152 B）；`mix512`/`mix`=掩码+复制 512/2048 组历史；`mix64`/`mix256`/`noIdxCopy`/`noRun` 等为对照。所有新候选均为**码长估算**，不是实际码流。
- **I420 候选估算**：按 `review-rate7/i420.ps1`（`CheckY7.Scan`）规则：GH16（H 码，定宽或 Rice k=0…6 选短）；+行内 RUN；+精确上行复制；逐块可选 UP；再合并连续上行 span。`ref` 为原版 QOY 的实际完整字节（`third_party/qoy.h`，经 `layout_to_blocks`）。
- 验证计数（results/validation.json）：规则对齐 4,200 项 / 0 不一致（RGB 105 行×26 列 + 4 条 QOI 恒等式/行 = 3,150；I420 175 行×6 列 = 1,050）；新建数据 QOI 账目恒等式 432/432；上游 144/144 条流往返验证通过；QOI 上游字节=规则 QOI 字节 72/72；raw 大小与 sha256 144/144；PNG=RGB24 raw 72/72；sha256 去重 72+72。

### 1.4 样本规模

| 类别 | 项数 | 像素/项 | RGB24 原始字节 | I420 原始字节 | PNG |
|---|---:|---:|---:|---:|---:|
| 3 布局 × 24 配置的全因子 | 72 | 1,024,000 | 221,184,000 | 110,592,000 | 72 张 |

- 72 项覆盖 72 个因子组合；每布局 24 项（3 AA × 2 模糊 × 2 阴影 × 2 背景）。同一布局在 24 个配置间内容、文本、坐标完全一致。
- 原始数据位于 ignored 的 `bin/qoi-next-research/data/round8/ui_control/{raw,png,manifest.csv,baseline_streams.tsv,upstream_baseline.csv,upstream_baseline.log}`；无真实屏幕、无外部素材，与 round8-holdout 完全分开。
- round6/round7 的 raw 只在规则对齐步骤只读使用，未修改。

## 2. RGB24 结果

### 2.1 候选总览（72 项合计）

| 候选 | 严格胜/72 | 总字节 | 总比 | 相对 QOI |
|---|---:|---:|---:|---:|
| GW8 | 0 | 39,106,495 | 1.8713 | +87.13% |
| GW8+RUN | 0 | 34,431,669 | 1.6476 | +64.76% |
| RUN+掩码(无INDEX) | 15 | 23,268,270 | 1.1134 | +11.34% |
| 掩码含INDEX | 45 | 20,688,397 | 0.9900 | −1.00% |
| GW8+RUN+复制64 | 0 | 31,373,501 | 1.5013 | +50.13% |
| GW8+RUN+复制2048 | 27 | 23,055,693 | 1.1032 | +10.32% |
| 掩码+复制64 | 53 | 20,220,186 | 0.9676 | −3.24% |
| 掩码+复制256 | 72 | 17,256,802 | 0.8258 | −17.42% |
| 掩码+复制512 | 72 | 17,329,833 | 0.8293 | −17.07% |
| 掩码+复制2048 | 72 | 17,449,251 | 0.8350 | −16.50% |
| 掩码+复制2048(无INDEX) | 56 | 18,369,823 | 0.8790 | −12.10% |
| 掩码+复制正上方(maskUp) | 72 | 16,264,270 | 0.7783 | −22.17% |
| 掩码+复制2048(无专用RUN) | 25 | 23,059,492 | 1.1034 | +10.34% |
| QOI 上游 | — | 20,898,125 | 1.0000 | — |

按布局分列（QOI 字节、GW8/mask/maskUp 总比与严格胜数）：

| 布局 | QOI 字节 | GW8 比 | GW8 胜 | mask 比 | mask 胜 | maskUp 比 | maskUp 胜 | maskUp Δ 范围 |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| A | 6,959,172 | 1.7012 | 0/24 | 0.9726 | 18/24 | 0.7757 | 24/24 | −64.1% … −11.9% |
| B | 6,726,329 | 1.6927 | 0/24 | 0.9784 | 17/24 | 0.8135 | 24/24 | −60.8% … −7.7% |
| C | 7,212,624 | 2.2020 | 0/24 | 1.0176 | 10/24 | 0.7479 | 24/24 | −59.5% … −10.6% |

- 单项看，GW8 相对 QOI 的最差为布局 C 的 clean 二值仪表盘 `uic048`：+735.43%（QOI 0.461 bpp，GW8 约 3.85 bpp）；最好也为 +30.89%（布局 B 的 gray+acrylic `uic033`），GW8 在 72 项中从未接近追平 QOI。
- 只加掩码（含 INDEX）时合计只省 1.00%，且布局 C 合计反而 +1.76%（10/24 胜）；加入仅回看上一行的 COPY_UP 后（maskUp）全部 72 项转为胜出（−7.67%…−64.13%），布局 C 也达 −25.21%。跨行复制 512/2048 组同样 72/72 胜。因此“UI 上块格式吃亏”的结论**必须绑定到具体块方案**：纯 GW8/W8 分支被 UI 的 RUN/INDEX 击穿，掩码+COPY_UP 分支反而在重复与纯色结构上收益最大。

### 2.2 关键配置：near、QOI 操作码字节占比与胜负（3 布局均值）

| 配置 (aa/blur/shadow/backdrop) | near% | eq% | QOI bpp | GW8 Δ% | maskUp Δ% | RUN B% | INDEX B% | DIFF B% | LUMA B% | RAW B% | near 均长 | I420 span Δ% |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| bin/0/0/flat | 0.07 | 97.6 | 0.434 | +580.8 | −34.4 | 53.8 | 43.4 | 0.1 | 1.2 | 1.5 | 1.22 | −4.4 |
| gray/0/0/flat | 0.16 | 96.3 | 0.771 | +284.6 | −18.2 | 26.0 | 23.5 | 0.3 | 7.7 | 42.5 | 1.11 | −4.8 |
| ss4/0/0/flat | 0.21 | 96.0 | 0.865 | +249.1 | −17.3 | 23.5 | 20.6 | 0.4 | 9.9 | 45.7 | 1.10 | −4.3 |
| gray/0/1/flat | 6.05 | 90.4 | 1.402 | +139.3 | −46.1 | 21.0 | 31.4 | 12.7 | 8.0 | 26.9 | 3.50 | −28.7 |
| gray/0.8/0/flat | 2.32 | 90.9 | 1.475 | +118.1 | −30.0 | 12.5 | 23.3 | 2.7 | 30.1 | 31.4 | 1.37 | −22.8 |
| gray/0.8/1/flat | 7.36 | 85.4 | 2.061 | +71.1 | −44.0 | 13.3 | 27.0 | 11.0 | 25.7 | 23.0 | 2.64 | −36.5 |
| gray/0/0/acrylic | 14.18 | 82.3 | 2.710 | +86.8 | −10.1 | 31.1 | 13.9 | 31.6 | 4.0 | 19.4 | 1.47 | −20.1 |
| gray/0/1/acrylic | 18.43 | 78.0 | 3.097 | +67.0 | −14.0 | 24.8 | 12.8 | 34.5 | 10.6 | 17.4 | 2.02 | −27.2 |
| gray/0.8/1/acrylic | 19.02 | 73.8 | 3.686 | +42.8 | −18.7 | 20.1 | 11.9 | 29.7 | 22.5 | 15.7 | 1.98 | −31.1 |

（每行是 3 个布局同一配置的算术均值；27 条逐布局明细见 results/key_configs.csv；Δ 为相对 QOI 的变化，负值为节省。各占比之和约 100%，头尾 22 B 占 <0.05%。）

- clean 二值 UI（`bin/0/0/flat`）：eq 97.6%，QOI 仅 0.434 bpp；QOI 字节流里 RUN 53.8% + INDEX 43.4% 占 97.2%，DIFF/LUMA/RAW 合计 2.8%。这正是纯 GW8 的痛点：全零残差组仍要支付组头，GW8 合计 +580.8%。
- 打开灰度 AA（`gray/0/0/flat`）：near 仅从 0.07% 变为 0.16%（+0.09 pp），但 QOI 从 0.434 升到 0.771 bpp（+77.6%）；RAW 字节占比从 1.5% 跳到 42.5%，RUN 从 53.8% 降到 26.0%，INDEX 从 43.4% 降到 23.5%。AA 把二值字的两种纯色变成大量不同的边缘混色，QOI 从 RUN/INDEX 主导转为 RAW 主导；maskUp 相对优势从 −34.4% 收窄到 −18.2%（余量缩小 16.2 pp）。`ss4` 相对 `gray` 进一步极小（bpp 0.865，maskUp −17.3%）。
- 打开阴影（`gray/0/1/flat`）：near 6.05%，bpp 1.402，maskUp 优势扩大到 −46.1%，near 段平均长度 3.50（无阴影 1.11）。阴影形成的长段微小梯度让 QOI 每像素付 DIFF/RAW，而块码的左差分位宽小，块反而受益。
- 打开轻微模糊（`gray/0.8/0/flat`）：near 2.32%，bpp 1.475，LUMA 字节占比 30.1%，maskUp −30.0%。模糊把硬边抹成长尾，同时破坏精确重复（eq 96.3%→90.9%），效果介于 AA 与阴影之间。
- 透明合成背景（`gray/0/0/acrylic`）：near 14.18%，bpp 2.710，DIFF 字节占比 31.6%，maskUp 优势只剩 −10.1%。这是 near 最高、块优势最小的方向；soft 壁纸让 QOI 大量 DIFF，而掩码+COPY_UP 仍略胜，因为壁纸纹理与窗面仍有强的行间重复。
- 全开（`gray/0.8/1/acrylic`）：near 19.02%，bpp 3.686，maskUp −18.7%，每种模式的占比更均衡。
- maskUp 最大单点余量 −64.13%（`uic002`，A/bin/0/1/flat）；最小余量 −7.67%（`uic033`，B/gray/0/0/acrylic）。72 个单点中最小余量也近 8%。

### 2.3 GW8 与 maskUp 对 near 的相反响应

- GW8 相对 QOI 的膨胀率与 near 负相关（near 越高，膨胀越小）：全 72 项 Pearson −0.619、Spearman −0.786；AA 对 GW8 的缓解很明显（`bin` 均值 +166.0% → `gray` +108.0% → `ss4` +99.8%）；acrylic 时 +67.0% 对 flat +182.1%。但在这 72 个合成 UI 上 GW8 的最小膨胀仍有 +30.89%，near 从未足以让 GW8 翻盘。
- maskUp 相对 QOI 的余量与 near 的关系不单调（见 4.2 的相关性方向翻转与配对证据）：clean 二值 UI 的余量最大（−34.4%），AA 让余量收窄到 −18.2%，阴影又把余量拉大到 −46.1%，acrylic 把余量压到 −10.1%。

## 3. I420 结果

### 3.1 候选总览（72 项合计，相对 QOY 上游完整字节）

| 候选 | 胜/72 | 总比 | Δ | A 比/胜 | B 比/胜 | C 比/胜 |
|---|---:|---:|---:|---|---|---|
| GH16 | 9 | 1.3173 | +31.73% | 1.1963/6/24 | 1.2065/3/24 | 1.5149/0/24 |
| GH16+RUN | 12 | 1.2292 | +22.92% | 1.1061/7/24 | 1.0998/5/24 | 1.4441/0/24 |
| RUN+精确上行复制 | 66 | 0.8163 | −18.37% | 0.8166/21/24 | 0.8865/21/24 | 0.7572/24/24 |
| RUN+逐块可选UP | 66 | 0.7557 | −24.43% | 0.7686/21/24 | 0.8141/21/24 | 0.6955/24/24 |
| RUN+UP+连续上行span | 67 | 0.7341 | −26.59% | 0.7591/22/24 | 0.8089/21/24 | 0.6498/24/24 |
| QOY 上游 | — | 14,069,632 | — | — | — | — |

- GH16 单独为 +31.73%（9/72 胜，布局 C 0 胜，最差 +178.94%），加行内 RUN 仍 +22.92%（12/72）；加入块级上行复制后转负（copy −18.37%，66/72 胜），逐块可选 UP −24.43%（66/72 胜），span 再降到 −26.59%（67/72 胜，−49.38%…+4.96%）。
- span 的 5 个失败项全部是布局 A/B 的 clean 极简配置（无模糊、无阴影、纯色底）：`uic000` A bin +1.47%、`uic008` A gray +0.66%、`uic024` B bin +3.00%、`uic032` B gray +3.62%、`uic040` B ss4 +4.96%。布局 C 24/24 胜（最差也为负）。即：把 UI 做得越纯色、越少色文字、越少柔化，I420 的 GH16+UP 分支越接近失败并最终略输；画面一旦有模糊/阴影/壁纸透视（near 与 eq 被稀释），span 的胜率与幅度都明显提高（模糊：胜 31/36→36/36，Δ −22.5%→−30.1%；阴影：31/36→36/36，Δ −21.4%→−31.1%）。
- 注意：该分支的对照对象是 QOY（Quite OK YCbCr420A，块级 RUN + 位打包差分预测 + RAW），不是 RGB24 的 QOI；不能把 I420 的 5 个失败直接当作 QOI 对块格式的论据。

## 4. near 比例能解释什么，不能解释什么

### 4.1 效果开关对 near 的配对效应

| 开关 | 子集 | 对数 | Δnear pp 均值 [最小,最大] | ΔQOI bpp | ΔmaskUpΔ pp 均值 [最小,最大] | ΔGW8Δ pp |
|---|---|---:|---|---:|---|---:|
| backdrop flat→acrylic | all | 36 | +12.85 [+10.83,+15.32] | +1.781 | +22.1 [+5.6,+48.8] | −115.1 |
| shadow 0→1 | all | 36 | +4.64 [+3.25,+5.95] | +0.481 | −12.2 [−29.5,−2.9] | −72.9 |
| blur_px 0→0.8 | all | 36 | +1.37 [+0.36,+2.28] | +0.731 | −1.9 [−18.9,+23.6] | −102.5 |
| aa bin→gray | all | 24 | +0.07 [+0.02,+0.10] | +0.223 | +3.3 [−4.1,+19.5] | −58.0 |
| aa gray→ss4 | all | 24 | +0.03 [−0.01,+0.07] | +0.066 | +0.2 [−1.4,+2.6] | −8.3 |
| aa bin→ss4 | all | 24 | +0.10 [+0.03,+0.16] | +0.288 | +3.5 [−5.5,+21.0] | −66.2 |
| aa bin→gray | flat,noBlur,noShadow | 3 | +0.09 [+0.07,+0.10] | +0.337 | +16.2 [+11.3,+19.5] | −296.1 |
| aa gray→ss4 | flat,noBlur,noShadow | 3 | +0.05 [+0.02,+0.07] | +0.095 | +0.9 [+0.2,+1.4] | −35.5 |
| blur_px 0→0.8 | flat,noShadow | 9 | +2.15 [+1.97,+2.28] | +0.769 | −6.0 [−18.9,+14.5] | −249.9 |
| shadow 0→1 | flat,noBlur | 9 | +5.89 [+5.84,+5.95] | +0.625 | −27.2 [−29.5,−25.6] | −209.2 |

- 差值均为“开 − 关”的配对差；ΔmaskUpΔ 为正表示块相对 QOI 的优势缩小，为负表示优势扩大。
- 对 near 的单变量解释力（R²，n=72）：backdrop 0.8649、shadow 0.1126、blur 0.0098、layout 0.0035、aa 约 0；五主效应 0.9909，加二阶交互后 1.0000（AA 与背景/模糊/阴影的交互使 AA 的 near 效应在 acrylic 下几乎完全被淹没）。
- 结论：模糊、阴影、AA、透明合成背景都在推高 near，但量级差异巨大——背景与阴影能解释几乎全部 near 变化，AA 在 near 上几乎不可见；同时同一组开关对 maskUp 胜负的作用方向不同：阴影 +near 且块更占优，acrylic 更 +near 却让块优势缩小，AA 几乎不 +near 却明显缩小块优势。

### 4.2 同 near、不同结果：near 不是充分统计量

1. **AA 的强效应几乎不经过 near。** `flat,noBlur,noShadow` 下 `bin→gray`：near 仅 +0.09 pp，但 QOI bpp +0.337（0.434→0.771），maskUp 余量 +16.2 pp（−34.4%→−18.2%）；`gray→ss4` near 再 +0.05 pp，maskUp 只再 +0.9 pp。AA 主要破坏的是精确重复与颜色复用：clean `bin` 的 QOI 字节占比（3 布局均值）为 RAW 1.5%、RUN 53.8%、INDEX 43.4%（A 布局 `uic000` 唯一色仅 101：RUN 55.2%、INDEX 42.6%、RAW 1.2%），`gray` 均值变为 RAW 42.5%、RUN 26.0%、INDEX 23.5%（A `uic008` 唯一色 2,367：RAW 43.5%、RUN 25.0%、INDEX 22.7%）。
2. **同布局 near 几乎相同的配对，maskUp 余量最多差 21.0 pp。** 共 16 对（同布局、|Δnear| ≤0.6 pp、|ΔmaskUpΔ| ≥8 pp）。例如 `uic002`（A/bin/0/1/flat，near 5.92%）maskUp −64.1% 对 `uic010`（A/gray/0/1/flat，near 6.01%）−47.0%，余量差 17.2 pp；`uic000`（0.056%）−38.6% 对 `uic008`（0.151%）−19.0%，差 19.5 pp。完整 16 对见 results/matched_near_pairs.csv。
3. **同样让 near 上升，方向可以相反。** 以布局 A 的 `bin` 序列为例：`uic000`（flat，near 0.06%，maskUp −38.6%，QOI 52,551 B）→ `uic002`（加阴影，near 5.92%，maskUp −64.1%，128,274 B）：near +5.86 pp，块优势 +25.5 pp；`uic000` → `uic001`（acrylic，near 15.38%，maskUp −13.5%，317,064 B）：near +15.32 pp，块优势反而 −25.1 pp。两条路径都抬高 near，但对“块 vs QOI”的方向相反。
4. **相关性方向翻转。** near~maskUpΔ 的 Pearson / Spearman：全 72 项 +0.539 / +0.488（near 越高，块优势越小）；flat 36 项 −0.778 / −0.670（near 越高，块优势越大）；acrylic 36 项 −0.615 / −0.660；三个布局各自约 +0.53…+0.57。跨背景与背景内的方向相反，说明把 near 当作单变量预测会混淆“near 的来源”。（GW8 侧 near~GW8Δ 在全 72 项为 −0.619/−0.786，方向一致：near 越高 GW8 膨胀越小。）
5. **回归（n=72，描述性，非因果估计）**：maskUpΔ% ~ near 单独 R²=0.290；~eq 单独 0.223；near+eq 0.313；near+eq+`near_run_mean` 0.857；near+eq+`near_ge4_pct` 0.850；再加五个因子主效应 0.922。`near_run_mean` 把阴影的长段渐变（flat 无模糊：gray 无阴影 1.11，gray 有阴影 3.50；全 72 项 shadow=0 均值 1.37，shadow=1 均值 2.53）与 AA 的孤立边缘像素（1.1 左右）区分开。**near 像素是否成段聚集、是否伴随精确重复被破坏，比 near 占比本身更接近机制。**

## 5. 局限

- **合成分布，不是真实屏幕分布。** 只有 3 个手工布局、1 个分辨率（1280×800）、1 套主题/调色板、1 组字体；eq 占比 72.3%–97.8%，比 review-rate7 报告的真实截图/窗口分组更偏向高重复端。不能把这里的胜负率或比例外推到真实 UI、不能与 round8-holdout 或历史截图统计合并，也不能用这里的“72/72”声称真实数据上的胜率。没有使用任何新素材或真实壁纸。
- **效果参数是单点，不是扫描。** AA 只有 bin/gray/ss4 三档（阈值 128；ss4 为 4× BOX）；模糊只有 0 与 0.8 px 整图高斯；阴影只有一套固定偏移/σ/透明度；`backdrop=acrylic` 是程序化正弦场壁纸（非真实 Mica/Acrylic 材质），且该因子同时改变桌面底图与窗面/卡片透明度，是一个“透明合成背景”束，不是只换底图。
- **只覆盖 RGB24 与 I420 的静态整图。** 没有测试 RGBA/alpha 通道、透明窗口与 alpha 合成、NV12、真实视频帧间变化、子像素/LCD AA、ClearType、系统缩放重采样；I420 是 BT.601 limited-range 整数近似，与真实采集/合成管线可能不同。
- **新候选是估算，不是码流。** `gw`、`run`、`mask`、`maskUp`、`mix*`、`GH16`、`copy/up/span` 都按 review-rate7 的逐组贪心规则计位（32 bit 头 + 向上取整到字节），没有实现这些候选的编解码器，没有码流、解码往返、CRC、状态机或互操作验收；只有 QOI/QOY 上游是实际字节（144/144 往返通过）。本轮的估计结果不能替代 task-38/39/40 的实际单遍 codec 验收。
- **不含单遍/固定内存/时延验证。** 估算脚本整图读取；`maskUp` 只回看上一行，`mix` 系列需要 512/2048 组历史，`i420 span` 假设整图可读；本轮没有验证历史预算、单遍状态维护、内存或时延。
- **统计推断有限。** 72 项是确定性全因子设计（非随机抽样、无重复次测量意义），回归 R² 为样本内描述；`near_run_mean` 与因子高度共线，不能作为独立因果系数解释。`near` 阈值仅取 ≤3（与 review-rate7 相同），未扫描其他阈值。
- **布局细节。** 图形、圆角、圆点、图标等非文字矢量边缘固定用 4× 超采样抗锯齿，AA 因子只切换字形；这使 clean 配置的 near 基线不为 0（0.06%–0.08%），但不影响 AA 因子隔离。布局 C 使用 Microsoft YaHei 中文，A/B 为英文 Segoe UI；语言/字体没有做多语言扫描。

## 6. 复现

- 一键重建（PowerShell 7；需要 `uv` 与带 round7 `holdout_baseline` 的 WSL）：`pwsh -NoProfile -File research/qoi-next/ui-control/run_all.ps1`。
- 分步：`render_ui.py`（渲染 72 项 PNG + RGB24 + I420 到 ignored `bin/qoi-next-research/data/round8/ui_control/`）→ `make_baseline_tsv.py` → WSL 运行 `bin/qoi-next-research/data/round7/build/holdout_baseline` 得 `upstream_baseline.csv` → `measure.ps1 -Mode both`（先对 review-rate7 的 RGB 105 行 / I420 175 行做规则对齐，再测 72 项）→ `summarize.py` → `validate.py` → `collect_env.ps1`。
- 环境（results/env.txt）：Windows 10.0.28120、i9-9900K 16 逻辑核、PowerShell 7.6.11、Python 3.12.11、Pillow 13.0.0、numpy 2.5.5；WSL `g++ (GCC) 16.2.1`；原版参考二进制 `bin/qoi-next-research/data/round7/build/holdout_baseline` sha256 `aff55e8e…`。字体与脚本的 SHA-256 也在 env.txt。
- 数据目录（ignored）：`bin/qoi-next-research/data/round8/ui_control/` 下 `manifest.csv`（id↔因子、sha256、字节数、唯一色）、`png/uicNNN.png`、`raw/uicNNN_rgb24.raw`、`raw/uicNNN_i420.raw`、`baseline_streams.tsv`、`upstream_baseline.csv`、`upstream_baseline.log`、`render.log`。

## 7. 结果文件

| 文件 | 内容 |
|---|---|
| [results/headline.json](results/headline.json) | 核心汇总：72 项/各候选总字节、胜负、范围 |
| [results/item_summary.csv](results/item_summary.csv) | 72 行逐项指标：因子、QOI 字节/bpp、eq/near 占比与近邻统计、QOI 五类操作码字节/像素占比、GW8/mask/maskUp/mix512 等估算与胜负、I420 GH16/RUN/copy/up/span 估算与胜负 |
| [results/key_configs.csv](results/key_configs.csv) | 9 档关键配置 × 3 布局的逐项明细（报告表 2.2 的 27 行原表） |
| [results/factor_summary.csv](results/factor_summary.csv)、[results/factor_summary_by_layout.csv](results/factor_summary_by_layout.csv) | 因子水平边际均值（near、eq、bpp、各候选 Δ、QOI 操作码占比、近邻均长） |
| [results/near_effects.csv](results/near_effects.csv) | 配对开关对 near、bpp、maskUpΔ、GW8Δ 的均值与范围 |
| [results/near_models.csv](results/near_models.csv) | near 解释模型与结果回归的 R²、系数 |
| [results/correlations.csv](results/correlations.csv) | 全量/分布局/flat/acrylic 子集的 Pearson、Spearman |
| [results/matched_near_pairs.csv](results/matched_near_pairs.csv) | 同布局近邻占比相近但 maskUp 余量差 ≥8 pp 的 16 对 |
| [results/rgb_metrics.csv](results/rgb_metrics.csv)、[results/i420_metrics.csv](results/i420_metrics.csv) | 规则扫描的原始数值列（含 rgb.ps1 的 26 列与 i420.ps1 的 gh16/run/up/copy/spanBits/span） |
| [results/upstream_baseline.csv](results/upstream_baseline.csv)、[results/upstream_baseline.log](results/upstream_baseline.log) | 144 条流的原版 QOI/QOY 实际字节、bpp 与往返验证日志 |
| [results/manifest.csv](results/manifest.csv) | 72 项匿名清单（因子、路径名、sha256、唯一色数） |
| [results/parity_rate7.json](results/parity_rate7.json)、[results/validation.json](results/validation.json) | 与 review-rate7 的逐列一致性计数；样本/账目/上游校验计数 |
| [results/env.txt](results/env.txt) | 环境、字体、参考二进制与脚本哈希 |

脚本：`render_ui.py`、`UiMeasure.cs`、`measure.ps1`、`make_baseline_tsv.py`、`summarize.py`、`validate.py`、`collect_env.ps1`、`run_all.ps1`（均在本目录）。
