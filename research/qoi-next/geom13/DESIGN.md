# GEOM13 DESIGN：最小 YUV 几何扩展提案（P1，未纳入正式格式）

状态：仅评估与可编译原型，不是正式 QNC2 profile，不改变 c99ref12 的四个正式布局与 798 行基线。是否采纳、是否调整 800 行预算均由 lead/user 决定。本轮 spec13 不加入任何未实现布局或新 flags。

## 1. 目标与边界

[qoi-next-plan.md](../../../qoi-next-plan.md) 的研究范围是每分量 8 bit 的 RGB、YUV 4:4:4、4:2:2、4:2:0，均可带全分辨率 alpha；复杂度要求纯 C99 参考实现累计不超过 800 计行（非空非纯注释），规范不超过两页 PDF。当前正式 C99 参考 [c99ref12/qoi_next.h](../c99ref12/qoi_next.h) 为 798 计行，只实现四个布局：

| 当前 profile | flags | 说明 |
|---|---:|---|
| RGB24 | `0x00` | RGB8 四模式组 |
| RGBA32 | `0x24` | RGBA10 + 第二表/INDEX2 |
| I420 | `0x01` | flags7 平面语法 |
| YUVA420P | `0x15` | ROW RUN + gap8（alpha） |

4:4:4 与 4:2:2 尚未实现。本提案只研究在**不新增解码操作码、不新增压缩机制、不改现有四布局字节语义**的前提下，把平面 4:2:2/4:4:4（无 alpha 与全分辨率 alpha）接入现有 QNC2 平面语法，并量出实现成本。

只覆盖 planar raw（Y、U、V、可选 A 平面连续存放，无行/平面 padding）。NV12/NV16/NV24、YUYV/UYVY 等 packed 或半平面布局属于内存适配层，可由同一逻辑 profile 在调用方拆分，不在本提案的 flags 或 C99 原型中新增。也不涉及 SIMD/CUDA、流式接口、固定历史/workspace 或性能结论。

## 2. layoutflags：用原保留位编码采样几何

QNC2 当前位义（仅历史定位，解码器只按完整 flags 查表）：

```
bit0..1  LAYOUT      (0 packed, 1 planar)
bit2     ALPHA
bit3..5  SYNTAX      (当前正式值：0 flags7, 2 ROW RUN+gap8, 4 RGBA 第二表)
bit6..7  当前保留、必须为 0
```

**提案：把 bits6..7 改为采样代码，低 6 位完全沿用当前定义。**

| sampling bits6..7 | 含义 |
|---:|---|
| 0 | 4:2:0（现有 I420/YUVA420P） |
| 1 | 4:2:2 |
| 2 | 4:4:4 |
| 3 | 保留，拒绝 |

新增四个精确 flags：

| fmt | 名称 | flags | LAYOUT | ALPHA | SYNTAX | sampling | sx×sy | 行包络/块语法 |
|---:|---|---:|---:|---:|---:|---:|---|---|
| 4 | I422 | `0x41` | 1 | 0 | 0 | 1 | 2×1 | flags7 |
| 5 | YUVA422P | `0x55` | 1 | 1 | 2 | 1 | 2×1 | ROW RUN + gap8 |
| 6 | I444 | `0x81` | 1 | 0 | 0 | 2 | 1×1 | flags7 |
| 7 | YUVA444P | `0x95` | 1 | 1 | 2 | 2 | 1×1 | ROW RUN + gap8 |

旧 flags `0x00`、`0x24`、`0x01`、`0x15` 的完整值与载荷均不变。历史非正式值 `0x04/0x05/0x0D/0x1C/0x2C` 仍拒绝，不复用；`0x41/0x55/0x81/0x95` 在仓库历史中未被用作 QNC2 正式或实验 profile。

### 2.1 兼容性

- **只按完整 flags 查表，不拆位猜解**的原规则保持不变。新解码器精确接受 8 个 flags；其它 248 个（包括 sampling=3、保留组合、旧实验值）一律 `ERR_FLAGS`。
- 旧 798 解码器不认识高两位非零值，对 4 个新 flags 返回 `ERR_FLAGS`，不会把新流误解为旧 4:2:0 流。这是安全的单向兼容：新流需要新解码器。
- 新解码器对旧 4 个 flags 的解析、raw 大小和载荷输出必须与旧基线相同；原型实测旧 4 布局 64 个跨版本用例逐字节相同、双向互解（见 REPORT）。
- magic 仍为 `QNC2`，不新版本号、不改 ULEB/头长/CRC/补零/尾随规则。新 flags 是 profile 扩展，不是容器改动；旧解码器报 `ERR_FLAGS` 足够明确。

### 2.2 备选 flags 方案及取舍

| 方案 | 结果 | 评价 |
|---|---|---|
| **A. bits6..7=sampling（采用）** | 新 flags 0x41/0x55/0x81/0x95 | 低 6 位历史语义不变；正交、易表驱动；旧解码器天然拒绝 |
| B. bits0..1 LAYOUT 用值 2/3 表示 4:2:2/4:4:4 | 例如 0x02/0x03/0x16/0x17 | 把“内存布局/基础布局”字段改成采样字段，概念混淆；没有行数或实现优势；不采用 |
| C. 每个几何占用新 SYNTAX 值 | 需要多个新 syntax 值及采样×语法组合 | 把采样与载荷语法耦合，表项和规范矩阵膨胀；不采用 |
| D. 新增采样字节/新 magic/版本号 | 容器和头长变化 | 成本高、破坏 QNC2 外壳稳定；不采用 |

## 3. 平面几何与 alpha 选择

对采样因子 `(sx,sy)`，色度尺寸为：

```
cw = ceil(W / sx) = (W + sx - 1) / sx
ch = ceil(H / sy) = (H + sy - 1) / sy
```

| profile | 平面（按码流顺序） | raw 字节数 |
|---|---|---:|
| I420（现有） | Y=W×H，U=V=ceil(W/2)×ceil(H/2) | WH + 2·cw·ch |
| YUVA420P（现有） | Y，U，V，A=W×H | 2WH + 2·cw·ch |
| I422（新增） | Y=W×H，U=V=ceil(W/2)×H | WH + 2·cw·H |
| YUVA422P（新增） | Y，U，V，A=W×H | 2WH + 2·cw·H |
| I444（新增） | Y=U=V=W×H | 3WH |
| YUVA444P（新增） | Y，U，V，A=W×H | 4WH |

**alpha 选择：所有带 alpha 的 YUV profile 的 A 均为全分辨率 `W×H`，位于 V 之后（最后平面），straight alpha、不预乘、不转换。** 不采用“alpha 随色度降采样/随相应几何”的选项：原计划明确“可带全分辨率 alpha”，现有 `0x15` 也是 A=W×H；全分辨率 A 直接复用 flags7/gap8 的行、块与逐行 run 语法，不需要第二套 alpha 几何或额外状态。若需要色度尺寸的 alpha，应另立 profile 并说明适用场景，不属于本提案。

**平面独立**：Y/U/V/A 各自有独立的 `pw×ph`、行首 left 重置、上一行状态与行运行状态；无跨平面预测/复制；四平面结束后仅整帧末尾补零一次（沿用现有语法）。没有分块行/平面 padding。

**奇数尺寸**：`cw`/`ch` 使用上取整，不增加边缘补齐样本。W 或 H 为 1 时色度平面最小为 1×1（4:2:0/4:2:2 水平，4:4:4 全部保持 1）；1×1 的 plane 走短尾 n=1 的 GH 路径。4:2:2 的奇数 H 不改变色度高度（ch=H）；4:2:2 的奇数 W 只让色度宽度上取整（例如 W=7→cw=4）。4:4:4 的 U/V 与 Y 同尺寸，因此短尾、行复制与 alpha 路径和 W×H 完全相同。

**raw 上限**：沿用现有 64 位推导与 `raw>0xFFFFFFFF`→`ERR_LIMIT`。例如 65536×1 的 I422 raw=131072 B、I444=196608 B、YUVA422P=196608 B、YUVA444P=262144 B 均合法；65536×65536 对全部 profile 均超限。宽高仍限制为 1..65536。

## 4. 载荷复用与无需新增操作码

当前正式 QNC2 载荷是**按平面顺序**编码：每个平面内 16 样本块（短尾 n=1..15），没有早期计划表中的“扫描组内 32×1/16×1 分量块交错”。因此新增采样几何只需要改每个平面的 `pw,ph`，不需要新增组调度、组标签、字典或预测器状态。

- **I422 / I444（无 alpha）**：完整复用现有 flags7（SYNTAX=0）语义与 `qn_row_put/qn_row_get`。`y=0` 直接块流；`y>0` 行首 1 bit：1=整行 COPY_ROW、0=CODED_ROW；16 样本 GH 块（定宽/Rice/截断 Rice/zero-RUN/UP）；短尾 n=1..15 仍走 GH；没有 ROW RUN/gamma，没有 gap8。仅 `pw,ph` 改为上表。
- **YUVA422P / YUVA444P（alpha）**：完整复用现有 SYNTAX=2（ROW RUN+gap8）语义与 `qn_yuv_put/qn_yuv_get`：每平面行包络 `0`=CODED_ROW、`10`=REPEAT_RUN+gamma、`11`=CONST_RUN+value+gamma；CODED_ROW 内块为 GH/Rice/tag14/zero-RUN/legacy UP/gap8；A 用同一逐平面语法，pw=W, ph=H。块头、gamma、gap8 解析一字不变。
- **不新增解码操作码/状态**：无新标签、无新预测方向、无新字典、无新容器字段、无新错误码；只增加 4 个 profile 的 flags→几何/alpha/行包络映射。旧 flags 和旧载荷逐位不变。
- **无 alpha 与 alpha 语法仍分流**：沿用当前正式选择（I420 用 flags7、YUVA420P 用 ROW RUN+gap8）；本提案不为无 alpha 的 4:2:2/4:4:4 引入 gap8/ROW RUN，也不强行为 alpha 的 4:2:2/4:4:4 改用 flags7，保持现有规则最小改动。

## 5. 需参数化的共享函数

原型只有如下共享点改变；其余载荷/容器函数不变（详见 [REPORT](REPORT.md) 的逐函数 census）。

| 位置 | 改动 | 说明 |
|---|---|---|
| 格式枚举/表 | 新增 enum 4..7 与 `QnFmt {flags,sx,sy,alpha,rowrun}[8]` | 单表驱动：flags、采样、alpha、行包络；避免复制每 format 分支 |
| `qn_raw_size` | 用 `QnFmt.sx/sy/alpha` 计算 `cw,ch` 与 raw | RGB/RGBA 仍 fmt<2 特判；YUV 统一公式 |
| `qn_yuv_put` / `qn_yuv_get` | 参数由 `np,rowrun` 改为 `const QnFmt *f`；`cw=(W+sx-1)/sx`、`chh=(H+sy-1)/sy`；`np=f->alpha?4:3`、`rowrun=f->rowrun` | 现有 420 固定公式变为通用几何；所有 flags7/ROW RUN/gap8 逻辑继续共享 |
| `qoi_next_parse_header` | flags→fmt 查完整表；`h->flags` 由 profile 的 rowrun 决定 | 旧 flags 结果不变；新 flags 精确匹配 |
| `qoi_next_encode` | format 范围 0..7；desc.flags 必须为 profile 期望值（0 或 ROW_RUN）；flags 字节取表中值 | 新 alpha profile 要求 `desc.flags=QOI_NEXT_ROW_RUN`；无 alpha 要求 0 |
| `qoi_next_decode` | 按 format 的 alpha 选择 3/4 平面、sx/sy 传给 yuv_get | 输出 raw 布局顺序 Y,U,V[,A] |
| API enum | 追加 `QOI_NEXT_I422/YUVA422P/I444/YUVA444P = 4..7` | 旧枚举值 0..3、`QOI_NEXT_KEEP` 不变；无新 API 函数 |
| **不改变** | `qn_row_put/get`、`qn_block`、`qn_plan`、`qn_gh_put/get`、`qn_gap/qn_gap_get`、`qn_zero_run`、`qn_gamma_*`、`qn_rowrun_flush`、RGB/RGBA 全部、CRC/容器/ULEB | 已验收测试未发现需要修改 |

## 6. 建议的规范改动（提案，不应用到本轮 spec）

若未来采纳，规范最小改动是：

1. §1 flags 位说明：把 bits6..7 从“保留且为 0”改为采样代码 0=4:2:0、1=4:2:2、2=4:4:4、3=保留；保留“只按完整 flags 精确查表、其它一律 ERR_FLAGS”。
2. §1 profile 表增加四行：I422 `0x41`、YUVA422P `0x55`、I444 `0x81`、YUVA444P `0x95`，列出平面/raw 字节与载荷章节引用。
3. §4/§5 各加一句几何说明：无 alpha 的 flags7 与 alpha 的 ROW RUN+gap8 分别对采样代码 0/1/2 使用第 3 节公式；平面顺序 Y,U,V[,A]，A 全分辨率最后。
4. 补充短边界示例/边界规则：W=1、奇数宽高、A 全分辨率；其余解码规则、错误码、码字与码流顺序不变。

**成本估算（估算，未渲染 PDF）**：约 4 个 profile 表行 + 1 条位定义 + 两条几何公式 + 两处复用说明，约 15–25 行 Markdown；按当前两页 A4 版面密度估计增加约 0.1–0.25 页。该数字不是实测页数；当前 PDF 四 profile 已是两页，加入后能否仍保持严格两页需 spec 负责人实际排版、逐页渲染与文本抽取验证。本轮 spec13 明确只做修正、不加未实现布局；不要将本提案写入当前 PDF。

## 7. 边界测试向量

以下均来自独立 Python 计算的 [results/boundary_vectors.csv](results/boundary_vectors.csv)；原型已对全部 8 个 profile 在 26 组尺寸（含下列尺寸及 1×2、2×1、2×2 等）用 6 种确定性图案做往返，并对每个新 profile 做逐前缀截断/尾随/CRC/格式错误测试。

| W×H | I422 平面/raw | YUVA422P raw | I444 平面/raw | YUVA444P raw |
|---|---:|---:|---:|---:|
| 1×1 | Y1×1,U/V1×1 / 3 B | 4 B（A1×1） | Y/U/V1×1 / 3 B | 4 B（A1×1） |
| 2×1 | U/V1×1 / 4 B | 6 B（A2×1） | U/V2×1 / 6 B | 8 B（A2×1） |
| 1×2 | U/V1×2 / 6 B | 8 B（A1×2） | 6 B | 8 B |
| 3×3 | U/V2×3 / 21 B | 30 B（A3×3） | 27 B | 36 B（A3×3） |
| 7×5 | U/V4×5 / 75 B | 110 B（A7×5，非 4×5） | 105 B | 140 B（A7×5） |
| 17×5 | U/V9×5 / 175 B | 260 B（A17×5） | 255 B | 340 B |
| 33×3 | U/V17×3 / 201 B | 300 B（A33×3） | 297 B | 396 B |
| 65536×1 | 131072 B | 196608 B | 196608 B | 262144 B |
| 65536×65536 | ERR_LIMIT | ERR_LIMIT | ERR_LIMIT | ERR_LIMIT |

关键边界：W=1/H=1 迫使 U/V 为 1×1 短尾 n=1；W=7/H=5 同时覆盖 4:2:2 色度 4×5 与 alpha 7×5 的不同几何；W=17 覆盖 16+1 短尾；W=65536 覆盖最大宽度与满块；H=1 覆盖无行复制/首行；H>1 的 rowrep/const 图案覆盖 flags7 COPY_ROW 与 ROW RUN/gap8 的行包络。边界向量的实际 raw 由 Python 独立几何计算并与编码输入的字节数核对。

## 8. 预算/规范风险摘要

- 当前 798/800 已只剩 2 行；YUV/planar 模块已 303 计行，超过计划表建议的约 200 行。原计划 800 总预算几乎没有结构性余量。
- 自然实现的四 profile 扩展示测 803 计行（+5），超 800 3 行；仅把单次使用的 flags 反向查找内联（不改语义/可读性结构）后为 799 计行（+1），余 1 行。详见 REPORT 的实测表。
- 800 行内可行，但完全依赖保持表驱动和不再增加其它 C99 功能；任何后续 bug fix 或功能增补都可能再次超支。建议 lead/user 明确：按 800 冻结（余 1 行风险）或给小量 8-profile 预算余量（如 810/820）。
- 规范页数未实测；两页限制可能比 C 行数更紧。需要在采纳前由 spec 负责人做一次带新表的排版实验。
- 本提案不冻结 alpha 载荷；只把现有 alpha 语法扩展到新采样几何。RGBA/YUVA 的 Alpha 是否最终冻结仍按 lead/user 的独立决定。
