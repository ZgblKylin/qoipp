# QOI Next 第二十轮验证：Trait 统一核落地、4:2:0 接口适配实测否决与 E+/纯 E 路线建议

> **EXPERIMENTAL（4:4:4 统一核达标，4:2:0 接口适配被否决）**：`exp20_unified` 与 `exp20_sampling` 均为隔离原型，未集成、未排规范 PDF、未跑正式静默 gate。`exp20_unified` 五头合计 **748 counted / 339 分号 / 34,528 B**，满足 ≤750 目标与 ≤800 硬限，`tools18` 7/7 PASS；`exp20_sampling` 的 4:2:0 接口上采样与打包路径均被实测否决。
> **状态**：用户第 20 轮提议的“核心只考虑 RGB/RGBA/YUV/YUVA 4:4:4、Trait 复用一套算法、接口层封装布局与采样”在 **4:4:4 域成立**；4:2:0 经接口层适配不成立，需要独立块核扩展或收缩单核适用域。全部计时均为**非最终短筛**，无 95% CI。用户 7 条约束整体仍 **FAIL**（核心行数在 4:4:4 域已达标，但未集成、无正式 gate/PDF，4:2:0 不在单核内）。

本轮按用户提出的新方向（回到最初 [qoi-next-plan.md](../qoi-next-plan.md#L99-L224) 的分层设计：RGB 与 YUV 共用同一套核心编码算法，通过 trait 区分颜色格式常量参数组，外层 API 封装布局与采样；核心只考虑 RGB/RGBA/YUV/YUVA 4:4:4 四种逻辑模型，具体输入输出排布由接口层封装，例如 `get_pixel`/`write_pixel` 回调，像素为 `uint8_t[4]`）开展最小原型验证。执行第 19 轮后验收建议的“第三条路”验证：`exp20_unified` 验证 4:4:4 Trait 统一核的行数、正确性、字节与短筛速度；`exp20_sampling` 验证 4:2:0 在接口层最近邻上采样与 2×2 打包两条路径的字节与速度代价。本轮前后各调用一次 `/agy-headless`（`gemini-4-neon-xhigh`）讨论与交叉验收；后验收判定 **4:4:4 统一 Trait 核 PASS**、4:2:0 接口适配不可行，并给出 **E+ / 纯 E** 两条路线与第 21 轮封板清单。

子报告：[exp20_unified](../research/qoi-next/exp20_unified/REPORT.md) · [exp20_sampling](../research/qoi-next/exp20_sampling/REPORT.md) · 迭代前/后讨论 [pre](../research/qoi-next/round20/agy/design_traits_response.md) / [post](../research/qoi-next/round20/agy/post_round20_response.md)

## 0. 结论摘要

- **用户提议在 4:4:4 域成立（PASS）**：一套 QOI-Plus 单遍核心模板 `qoi_unified_core.h`（239 counted）按 trait（RGB24/RGBA32/I444/YUVA444P）× 2 类布局（紧排快速路径 + 通用 `qpu_view`）多次 `#include`，生成 16 个特化函数；逻辑像素为打包 `uint32_t` 四字节通道，无函数指针、无逐字节数组复制。五头合计 **748 counted / 339 分号 / 34,528 B**，`>120` 行 0、`>140` 行 0、逗号串联 0、≥3 分号行 0，`tools18` **7/7 PASS**（本报告写作时复跑一致）。
- **正确性与字节**：合成/布局/负向/手工语义 **28,351 checks** 在 O2 与 ASan/UBSan 下均 0 失败；严格 C99 x86-64 与 aarch64 零告警（aarch64 仅交叉编译，未跑 QEMU）；30 种 RGB/RGBA 通道排列全枚举，YV24/NV24/NV42/打包 YUV/YVU/AYUV/带 padding 平面等布局全测。RGB/RGBA **256 项（6 manifest）与 exp19 逐字节 diffs=0**，流合计 **504,117,674 B**，双向交叉解码 0 失败。I444/YUVA444P **74 个真实项**（39 个真实 I420 + 35 个真实 YUVA420P 经最近邻色度上采样）回环与 NV24/AYUV 视图互换 0 失败；I444 **0.7097 B/px**、YUVA444P **0.5552 B/px**。
- **Trait 实际切换项与用户提议的差异（如实披露）**：用户提议由 trait 区分位宽、哈希、预测器等常量参数组；本实现实际由 trait 切换颜色变换（RGB 绿相对变换，YUV 无变换）、初始像素（RGB `(0,0,0,255)`，YUV `(0,128,128,255)`）、通道数/alpha 算子。**位宽（6/4/4、7/6/6、4/3/3 偏置）、32 位乘法哈希与 AVG 预测器在四个 trait 中取值相同**；这些钩子已按 trait 宏暴露，后续给 YUV 单独调参只需改实例化参数。RGB/RGBA 需保持 exp19 字节等价，YUV 为单一算法与最小行数沿用同值。
- **短筛速度（CPU11，3×80 ms，public，seed 1607，非最终）**：RGB 编码 **437.11 MB/s / 16.79 instr/B = 1.090× QOI**，解码 **626.39 / 10.72 = 1.151×**；RGBA 编码 **1,802.23 / 4.15 = 1.793×**，解码 **2,273.41 / 2.63 = 1.467×**。相对 exp19 配对：RGB 编 1.036× / 解 **0.971×**（中位 0.961×，前一次 0.947×，**未稳健满足 ≤3% 回退**）；RGBA 编 0.965×（中位 0.980×，instr/B 持平、cyc/B 更优，属短筛噪声）/ 解 1.015×（中位 1.047×）。I444 编 **418.31** / 解 **457.71 MB/s**（19.40/15.54 instr/B）；YUVA444P 编 **531.67** / 解 **735.61 MB/s**（14.88/11.90 instr/B）。
- **4:2:0 接口适配被实测否决**：A 路（最近邻上采样到 4:4:4）接口层 130 counted、核心+适配器 543、含插件 615；I420 **350 项 1,253,995,455 B = +53.41% vs QOY3**，仅 91/350 胜，`i420_strat` 短筛 **0.514×/0.510× QOY3**（exp19 块核 1.163×/1.515×），`bear_i420` +20.64%；YUVA `yuva_strat` 5,310,164 B vs QOY4 5,573,189（−4.72%，16/32 胜），速度 0.828×/0.901×（exp19 1.327×/1.974×），相对 exp19 字节 +43.63%。B 路（2×2 打包 I420）**+85.83% vs QOY3**、20/350 胜，且已非 4:4:4 像素语义。结论：接口层上采样/打包不能使 4:2:0 胜过 QOY3/QOY4，需独立 4:2:0 块核扩展；4:2:0 绝无可能与 4:4:4 同时进 800 行。
- **后验收与路线**：post-agy 确认 4:4:4 统一 Trait 核 PASS；RGBA 解码 1.467×（<1.5×）不是回退，而是目标误设（同轮 exp19 自身 1.445×），应纠偏为 **≥exp19（约 >1.45× QOI）**；RGBA 编码 0.965× 属短筛噪声可接受；**RGB 解码须在封板前修至 ≤3% 回退**；I444 解码 457.71 MB/s 是单张 4K 难图夹具，且平面 RUN 短游程 3 次 `memset`/`memcpy` 可优化。最终路线首选 **选项 E+**：以 E（4:4:4 统一 Trait 单核 ≤750 行 / 2 页 PDF）为正式核心标准，同时将 exp19_yuv 4:2:0 块核（≤1,350 行 / 独立 2 页 PDF）作为可选独立扩展头；备选 **纯选项 E**：全局严守 ≤800 行与单一 2 页规范，仅交付 4:4:4 统一标准，4:2:0 块核归档。旧选项 A 被 E+ 严格支配，淘汰。
- **用户 7 条约束现状**：核心行数在 4:4:4 域 **PASS**（748 ≤ 800）；性能/压缩在 4:4:4 域与 exp19 一致（RGB/RGBA 字节等价；4 个方向短筛均 >1.0× QOI，但 RGBA 解码未达旧 >1.5× 目标、RGB 较非合规 ref16 仍 +14.69%）；4:2:0 需扩展头；未集成、未跑正式静默 gate、未排 PDF、未做 `wide16`/QEMU/Python 差分 fuzz/strip 对拍，**整体仍 FAIL**。

## 1. 流程、pre/post agy 与验收对照

- 本轮 Timeline 为 `tree=tree-5f918821574889c8`（“QOI Next 第20轮：Trait 统一核心与接口层适配”），tasks=`finalize`；本报告对应共享任务板 **`task-111`**。写入范围仅 `docs/qoi-next-validation-20.md` 与 `research/qoi-next/README.md`；`exp20_unified`（task-109）与 `exp20_sampling`（task-110）各自仅写本目录与 ignored `bin/qoi-next-research/build-exp20-{unified,sampling}/`；`exp19_rgb/`、`exp19_yuv/`、`perf14/`、`third_party/`、`tools18/` 保持只读；未执行 `git add`/`commit`/`stage`；未启动正式静默窗口。起跑时工作树 HEAD 为 `e5cea34` `docs: record nineteenth-round commit reference`，第 20 轮内容尚未提交。
- **用户第 20 轮提议**（要点）：第 20 轮回到最初 [qoi-next-plan.md](../qoi-next-plan.md) 设计，RGB/YUV 共用一套核心编码算法、trait 区分颜色格式常量参数组、外层 API 封装布局和采样；核心只考虑 RGB/RGBA/YUV/YUVA（4:4:4）四种模型并通过 trait 复用；接口层可提供获取/写入像素的回调，像素为 `uint8_t[4]`。该方向与第 19 轮“双头/双规范（选项 A）”不同，试图以统一核心同时守住 ≤800 行与标量高速。
- **迭代前讨论**：`gemini-4-neon-xhigh`，conversation **`d906c727-c194-424e-b509-30d8e8441976`**；提示词与响应保存在 [design_traits_prompt.md](../research/qoi-next/round20/agy/design_traits_prompt.md)、[design_traits_response.md](../research/qoi-next/round20/agy/design_traits_response.md)，另有 `design_traits_result.json`、`design_traits_agy.log`、`design_traits_stderr.log`。
- **预讨论要点**：确认 4:4:4 QOI-Plus 像素级单遍核 + Trait 可行，正常格式化估计 **620–750 行**；16 样本分量块核在纯 C99 标量下仍有 RGB 转置墙，且 `qoi_yuv.h` 本身远超 800 行；“统一外层接口、内部保留双核”不能解决行数（约 1,550–1,650 行）。函数指针逐像素回调不可行（每像素 +8–15 条指令，吞吐可能下降 40%–65%），应使用 X-Macro / 多次 `#include` 模板 + 静态内联 trait + `uint32_t` 打包像素；像素级 Trait 核无块内数据级 SIMD，仅能通过 64 行 strip 并行与布局加载层 SIMD。4:2:0 上采样为 4:4:4 会落入逐像素字节地板（预测 1.05–1.35 B/px），打包 2×2 像素也无法避免落入 2 B/3 B 码字，因此必须保留采样单元抽象或收缩单核适用域。建议原型包括 `exp20_unified`（≤700 计行、diffs=0、对 exp19 回退 ≤3%、I444/YUVA444P ≥350/≥550 MB/s）、`exp20_sampling`（仅当 I420 总量 < QOY3、bear 胜、编/解 ≥1.0× QOY3、增量 ≤150 行才判可行）与 `exp20_simd`（64 行 strip 对拍）。本轮实际执行前两项，SIMD/strip 留待第 21 轮（P1）。
- **迭代后交叉验收**：`gemini-4-neon-xhigh`，conversation **`0872221b-5bb8-4c80-90ae-de13e9a96571`**；提示词与响应保存在 [post_round20_prompt.md](../research/qoi-next/round20/agy/post_round20_prompt.md)、[post_round20_response.md](../research/qoi-next/round20/agy/post_round20_response.md)，另有 `post_round20_result.json`、`post_round20_agy.log`、`post_round20_stderr.log`。
- **后验收要点**：确认用户提议在 4:4:4 域成立，748 正常行 ≤800、RGB/RGBA 字节等同 exp19、28,351 项与 ASan/UBSan 零失败、覆盖全布局；对四项性能结果分别判定（详见 §5）；4:2:0 接口路径终局否决；路线首选 E+、备选纯 E、淘汰旧 A；列出第 21 轮 P0/P1/P2 封板清单。
- **范围与缺口**：本轮完成 `exp20_unified` 与 `exp20_sampling`；**未启动 `c99ref20` 集成**，未写规范 PDF、未排 `spec20`、未跑正式静默 `gate20`、未做 `simd20`/strip 对拍、未跑 `wide16` 1,006 项、未做 aarch64 QEMU 实跑、未做 ≥10k 独立 Python 解码器差分 fuzz、未建立独立复核。全部性能数字为短筛选，不能作为最终验收。

### 1.1 预讨论验收清单与实测对照

| 验收项（pre-round20） | 实测（短筛/原型） | 判定 |
|---|---|---|
| 统一 4:4:4 Trait 核 counted ≤800、tools18 7/7（pre 愿望线 ≤700） | 五头 **748 counted / 339 分号 / 34,528 B**，7/7 PASS；高于 pre 愿望线 48 行，满足用户 ≤800 与本轮 ≤750 目标 | **PASS（愿望线未达）** |
| RGB/RGBA 256 项与 exp19 逐字节等价、双向交叉解码 | 6 manifest 256 项 **diffs=0**，504,117,674 B，交叉解码 0 失败 | **PASS** |
| RGB/RGBA 短筛仍 ≥1.05× QOI、相对 exp19 回退 ≤3% | RGB 编 1.090× / 解 1.151× QOI；RGB 解 vs exp19 配对 0.971×、中位 0.961×、前次 0.947×；RGBA 编 1.793× / 解 1.467×（<1.5× 旧目标） | **部分 PASS**：RGB 解码回退不稳健 ≤3%；RGBA 解码未达旧 >1.5×（非回退） |
| I444/YUVA444P 100% 无损且编/解 ≥350 / ≥550 MB/s | 74 真实项 0 失败；I444 编 418.31 ✓ / 解 **457.71** ✗；YUVA444P 编 531.67 ✓ / 解 735.61 ✓ | **部分 PASS**（I444 解码低于 550 参考线） |
| 4:2:0 A 路：I420 总量 < QOY3、bear 胜、编/解 ≥1.0× QOY3、增量 ≤150 行 | I420 **+53.41%**（91/350 胜）、bear **+20.64%**、`i420_strat` **0.514×/0.510×**；适配器 130 counted | **FAIL（止损触发）**；仅增量与回环 PASS |
| 4:2:0 B 路：无损适配需同时胜 QOY3 与速度 | I420 **+85.83%**、20/350 胜，且已非 4:4:4 像素语义 | **FAIL** |
| `exp20_simd` / strip 对拍 | 未执行，留第 21 轮 P1 | 未验 |

- 统一核止损条件“Trait 导致 RGB 跌破 1.00× QOI 或超 780 行”未触发（RGB 编/解 1.090×/1.151×，748 行 ≤780）。
- 4:2:0 止损条件“总字节超 QOY3 或速度 <0.85×”已触发（I420 +53.41%、速度 0.514×/0.510×），按预设立即定案放弃该路径，不再调参。

## 2. exp20_unified：统一 Trait 核

### 2.1 交付、SHA 与行数

| 文件 | 作用 | counted | 分号 | bytes |
|---|---|---:|---:|---:|
| `qoi_unified.h` | 公共 API 声明、容器解析、适配 helper、8 个 trait×布局实例化块、公共入口 | 473 | 179 | 23,546 |
| `qoi_unified_core.h` | 唯一一套 QOI-Plus 单遍核心模板（encode+decode；索引/差分/游程/alpha 算子） | 239 | 156 | 9,626 |
| `qoi_unified_reset.h` | 每次模板实例化后清除 trait/布局宏（仅被 include） | 22 | 0 | 527 |
| `qpu_dec_packed.h` | 紧排 RGB/RGBA 解码的指针状态 hooks（零开销内联） | 9 | 3 | 558 |
| `qpu_dec_pos.h` | 平面/通用视图解码的按位置 hooks | 5 | 1 | 271 |
| **合计** |  | **748** | **339** | **34,528** |

- `tools18/count_lines18.py` 组合口径 **7/7 PASS**：counted≤800、semicolons≤800、bytes≤44 KiB、0 逗号串联、>140 行 0、>120 行 ≤10（实际 0）、≥3 分号行 0。无压行。
- 本报告写作时复跑 `python -B research/qoi-next/exp20_unified/count_lines.py` 得到相同的 748/339/34,528 与 7/7 PASS；复算五个头文件 SHA-256 与子报告 `results/logs/sha256.txt` 一致：

| 文件 | SHA-256 |
|---|---|
| `qoi_unified.h` | `a8e8e52590e61c4a579c815c10274a38218d7297d33d8cecfe5c739665a3013e` |
| `qoi_unified_core.h` | `8611012d12c5f6370df7b2847ffa2ff4670fd6f383b1568d62b854de111bca65` |
| `qoi_unified_reset.h` | `95952744b239ffaaae8dcb9d9f9146a690ea92a0b88337591267eee94c83490f` |
| `qpu_dec_packed.h` | `728ef095a513778de3304da38cb56d20eba6a348e1b43fe27ce8526cce75d345` |
| `qpu_dec_pos.h` | `a87de9ba5dc45076bb2a51bee663ba454525a6e6cc820358987ce00ec5195ab1` |

- 基线 `exp19_rgb/qoi_plus.h` SHA-256 仍为 `e6dc7c2772562679c0917b35c08516bcdee229f88d92d0f9e29cf35dc619048c`（本轮未修改）。

### 2.2 一套核心与 Trait 切换

- 核心模板源码只写一份；`qoi_unified.h` 以宏注入函数名、签名与像素 hooks 后 **include 8 次**（4 个 trait × 2 类布局：紧排快速路径 + 通用 view 路径），每次生成 encode+decode 两个静态函数，共 **16 个特化函数**；模板正文仅计一次行数。热路径无函数指针调用与运行时 trait 分支。
- **逻辑像素为打包 `uint32_t`**：lane0..3 为逻辑第 1/2/3/4 通道（RGB 为 R、G、B、A；YUV 为 Y、U、V、A），高字节 A 缺省 0xFF；紧排适配器按 3/4 字节安全读写，平面适配器按像素索引拼装/拆分，避免 `uint8_t[4]` 数组复制。

| Trait 参数 | RGB24 / RGBA32（模型 0） | I444 / YUVA444P（模型 1） |
|---|---|---|
| 逻辑字节通道 | R、G、B、A | Y、U、V、A |
| LUMA/WIDE_LUMA/LUMA_A 中心残差 | q=ΔG；t1=ΔR−ΔG；t2=ΔB−ΔG（绿相对变换） | q=ΔY；t1=ΔU；t2=ΔV（无变换） |
| LUMA 6/4/4 解码 dd | `(q+t1, q, q+t2) + 0x586058 ^ 0x808080` | `(q, t1, t2) + 0x787860 ^ 0x808080` |
| WIDE_LUMA 7/6/6 解码 dd | `(q+t1, q, q+t2) + 0xA0C0A0`（SWAR） | `(q, t1, t2) + 0xE0E0C0`（SWAR） |
| LUMA_A 4/3/3 解码 dd | `(q+t1, q, q+t2) + 0x747874 ^ 0x808080` | `(q, t1, t2) + 0x7C7C78 ^ 0x808080` |
| 初始像素 / 缺省 | RGB(0,0,0,255) → 0xFF000000 | YUV(0,128,128,255) → 0xFF808000 |
| 通道数 / alpha 算子 | 3 或 4；4 通道启用 LUMA_A/OP_A/RGBA | 3 或 4；4 通道启用 LUMA_A/OP_A/RGBA（YUVA） |
| INDEX64 哈希 | `((v ^ (v>>16)) * 0x45D9F3B) >> 26`（exp19 原式） | 同一 32 位乘法哈希作用于打包 YUVA |
| 预测器 | AVG（SWAR `(l&u)+(((l^u)&0xFEFEFE)>>1)`，低 3 字节） | 同一 AVG 预测器 |

- 算子表：INDEX64（<0x40）、DIFF（0x40–0x7F）、LUMA（0x80–0xBF）、RUN（0xC0–0xDF）、UP_RUN（0xE0–0xEF）、WIDE_LUMA（0xF0–0xF7）、LUMA_A（0xF8–0xFB）、OP_A（0xFC）、RGB 字面量（0xFE）、RGBA 字面量（0xFF）；0xFD 保留并拒绝。编码顺序与 exp19 相同：RUN → UP_RUN → INDEX → OP_A/LUMA_A/0xFF 或 DIFF → LUMA → WIDE_LUMA → 0xFE。
- **与用户提议的差异**：用户提议 trait 切换“位宽/哈希/预测参数”；本实现实际切换颜色变换、初始像素、通道数/alpha。位宽（6/4/4、7/6/6、4/3/3 偏置）、32 位乘法哈希与 AVG 预测器四种 trait 取值相同（钩子已按 trait 宏暴露）。RGB 必须保持与 exp19 字节等价；YUV 为单一算法与最小行数沿用同值，YUV 压缩率是默认共享参数下的首测，未做哈希/预测器/位宽寻优。
- **容器与公共 API**：容器 12 B：`"QP"`（2 B）、channels（1 B：3/4）、model（1 B：0=RGB，1=YUV 4:4:4）、LE32 width、LE32 height；无尾字节/CRC，解码要求精确消费。RGB/RGBA 与 exp19 完全相同；YUV 流把 exp19 的保留字节 `[3]` 定义为 1，exp19 解码器会拒绝 YUV 流，而 RGB/RGBA 流可被 exp19 解码器解码（256/256 验证）。
- 公共入口：`qpu_encode`/`qpu_decode`（紧排 RGB/RGBA，与 exp19 `qoi_plus_encode/decode` 同签名同语义同字节，容量上界 `12 + w*h*(ch+1)`）；`qpu_encode_planar444`/`qpu_decode_planar444`（紧排平面 I444，a=NULL；或 YUVA444P）；`qpu_encode_view`/`qpu_decode_view`（任意 4:4:4 view，编码按 `view->model/channels` 选 trait，解码要求头 model/ch 与 view 一致且 w/h 相同）。解码返回 0 表示失败；平面/视图缓冲区由调用方拥有（无 out_cap，需保证容量与 padding 不越界）。

### 2.3 像素接口层与布局覆盖

接口层只有三类内联适配器族：

1. **紧排 RGB24/RGBA32（快速路径）**：直接按 3/4 字节读写打包像素；RGB24 末像素按 3 字节安全读写；RUN 用 SWAR 填充，UP_RUN 用 `memcpy`；与 exp19 读写代码同构，保证字节与速度。
2. **紧排平面 I444/YUVA444P（快速路径）**：`py/pu/pv[/pa]` 四指针按像素索引拼装/拆分 `uint32_t`（Y→lane0，U→lane1，V→lane2，A→lane3）；RUN 逐平面 `memset`，UP_RUN 逐平面 `memcpy`；支持奇数宽高，`pa==NULL` 时为 3 通道。
3. **通用通道偏移表 `qpu_view`（其余 4:4:4 布局）**：`plane[4]`、`stride[4]`、`step[4]`、`offset[4]`、`channels`、`model`；通道 k 的像素 (x,y) 地址为 `plane[k] + y*stride[k] + x*step[k] + offset[k]`，`get` 拼成 `uint32_t`、`write` 拆回。一个 view 同时表达紧排通道置换、独立平面、半平面 NV24/NV42、打包 YUV/YVU/AYUV、带行距 padding 的平面/半平面。通用 view 由同一模板另 4 个实例化（RGB3/RGB4/YUV3/YUV4）完成，**非热路径，允许每像素除法重算 x/y；正确性已测，性能未承诺**。

| 模型 | 快速路径（紧排） | 通用 view 覆盖（测试覆盖） |
|---|---|---|
| RGB | RGB24 | 30 种通道排列中的 RGB 6 种（全枚举），含 BGR 等 |
| RGBA | RGBA32 | 30 种通道排列中的 RGBA 24 种（全枚举），含 BGRA/ARGB/ABGR 等 |
| YUV 4:4:4 | I444 紧排平面 | I444 带 padding、YV24、NV24/NV42（含 padding）、打包 YUV/YVU（含行距 padding） |
| YUVA 4:4:4 | YUVA444P 紧排平面 | 4 平面带 padding、AYUV、NV24+A 半平面（含 padding） |

### 2.4 正确性与字节

- **严格 C99**：x86-64 `gcc 16.2.1` 与 `aarch64-linux-gnu-gcc 16.2.0`，`-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror`，TU、`tests/tests_qpu.c`、插件、yuvbench 均 0 告警（aarch64 仅 `-c` 交叉编译，**未执行 QEMU**）。
- **合成/负向**：`tests/tests_qpu.c` O2 **checks=28,351 failures=0**；ASan+UBSan **28,351/0**。29 种尺寸 × 4 trait × 11 模式 = 1,276 回环（含全常量 RUN、行拷贝 UP_RUN、长 RUN、渐变、随机、调色板、隐藏 RGB 等）；≤400 B 小流逐长度截断均拒绝；尾随字节、容量不足、错误头/模型/通道、0xFD、截断算子、越界 RUN/UP_RUN、view 非法参数等负向测试全部拒绝。
- **布局**：30 种紧排通道置换全枚举，view 编码流与快速路径逐字节相等；YUV 布局互换（padding 平面、YV24、NV24/NV42、打包 YUV/YVU、AYUV、NV24+A）编码流与快速平面流相等，解码后有效样本正确且 padding 哨兵未被改写；NV24/YUVA 与快速平面 API 互相解码通过。
- **RGB/RGBA 真实 256 项（6 manifest）**：perf14 verify 全部 `failures=0`、`cross_failures=0`；`qpu_unified` 256/256 回环，并被 `qoi_plus19` 解码器 256/256 交叉解码。独立 ctypes 逐字节对比 **256 项 diffs=0**；RGB 457,278,833 B、RGBA 46,838,841 B，合计 **504,117,674 B** 两侧一致，逐项 SHA-256 相同，双向交叉解码 0 失败（`results/byte_equal.json`、`bytes_summary.json`）。对 QOI 压缩率与 exp19 完全一致：RGB 71/71 胜（−10.803%），RGBA 184/185（−25.761%，唯一负项 `r10a50` +72 B）；合计相对 QOI −12.442%（504,117,674 vs 575,752,625）。
- **I444/YUVA444P 真实 74 项**：39 个真实 I420 项与 35 个真实 YUVA420P 项按类别取中位/上四分位，以最近邻色度上采样生成 4:4:4 测试输入（原始 4:2:0 文件不修改）；**回环 0 失败**，NV24/AYUV 视图编码与快速平面流一致 0 失败（`results/real_yuv444.csv`、`real_yuv444_summary.json`）。

| 组 | 项数 | 原始 4:4:4 bytes | 码流 bytes | B/px | 同字节 QOI RGB 参考 | 同字节 QPU RGB 参考 |
|---|---:|---:|---:|---:|---:|---:|
| I444（来自 I420） | 39 | 294,709,665 | 69,716,832 | **0.70968** | 92,591,356 | 74,607,892 |
| YUVA444P（来自 YUVA420P） | 35 | 132,049,124 | 18,328,572 | **0.55520** | 26,728,546 | 19,617,798 |

- 说明：QOI RGB/QPU RGB 参考是把相同交错 YUV/YUVA 字节按 RGB24/RGBA32 模型编码（不同模型，仅作同字节量级参考）；**本实验没有 YUV444 上游基线**，4:4:4 码流小于参考不代表对 QOY3/QOY4 的 4:2:0 优势。

### 2.5 性能短筛（非最终）

环境：Intel i9-9900K（WSL2，Linux 6.18.58.1），GCC 16.2.1，`-O2` 标量、无 `-march=native`；CPU11、public、3×80 ms、20 ms warmup、seed 1607，全部 `hw_ok=1`；短筛开始 loadavg 0.98/0.66/0.53（`results/environment.json`），无其他 driver 并发。**非最终、无 95% CI。**

| manifest | label | op | MB/s | instr/B | cyc/B | 配对 vs QOI | 配对 vs exp19 |
|---|---|---|---:|---:|---:|---:|---:|
| rgb_strat | qoi_c | encode | 405.33 | 18.31 | 9.66 | — | — |
| rgb_strat | qoi_c | decode | 553.98 | 12.77 | 7.33 | — | — |
| rgb_strat | qoi_plus19 | encode | 425.75 | 16.68 | 9.28 | 1.041 | — |
| rgb_strat | qoi_plus19 | decode | 652.07 | 10.87 | 6.26 | 1.185 | — |
| rgb_strat | **qpu_unified** | encode | **437.11** | 16.79 | 8.88 | **1.090** | **1.036** |
| rgb_strat | **qpu_unified** | decode | **626.39** | 10.72 | 6.36 | **1.151** | **0.971** |
| rgba_strat | qoi_c | encode | 1,005.21 | 9.48 | 4.16 | — | — |
| rgba_strat | qoi_c | decode | 1,549.87 | 5.29 | 2.62 | — | — |
| rgba_strat | qoi_plus19 | encode | 1,839.09 | 4.15 | 2.27 | 1.857 | — |
| rgba_strat | qoi_plus19 | decode | 2,172.03 | 2.67 | 1.85 | 1.445 | — |
| rgba_strat | **qpu_unified** | encode | **1,802.23** | 4.15 | 2.23 | **1.793** | **0.965** |
| rgba_strat | **qpu_unified** | decode | **2,273.41** | 2.63 | 1.78 | **1.467** | **1.015** |

目标核对（配对为主，另列中位数比）：

| 项 | 目标 | 最终结果 | 判定 |
|---|---|---|---|
| RGB 编码 vs QOI | ≥1.05× | 配对 1.090；中位数 1.078 | 达标 |
| RGB 解码 vs QOI | ≥1.05× | 配对 1.151；中位数 1.131 | 达标 |
| RGB 编码 vs exp19 | 回退 ≤3% | 配对 1.036；中位数 1.027 | 达标 |
| RGB 解码 vs exp19 | 回退 ≤3% | 配对 **0.971（−2.9%）**；中位数 **0.961（−3.9%）**；前一次配对 0.947（−5.3%）、中位 0.939；instr/B 10.72 vs 10.87，cyc/B 6.36 vs 6.26（+1.6%） | **不稳健**：未稳健满足 ≤3% 回退 |
| RGBA 编码 vs QOI | 维持 >1.5× | 配对 1.793；中位数 1.793 | 达标 |
| RGBA 解码 vs QOI | 维持 >1.5× | 配对 **1.467**；中位数 **1.467**（同轮 exp19 自身 1.445/1.401） | **未达旧目标**（非回退，目标应纠偏） |
| RGBA 编码 vs exp19 | 回退 ≤3% | 配对 0.965（−3.5%）；中位数 0.980（−2.0%）；instr/B 相同 4.15、cyc/B 2.23 vs 2.27 | 配对口径略超 3%，中位数/计数器不回退（短筛噪声） |
| RGBA 解码 vs exp19 | 回退 ≤3% | 配对 1.015；中位数 1.047；instr/B 2.63 vs 2.67、cyc/B 1.78 vs 1.85 | 达标（略优） |

- **调优记录（如实）**：模板初版 713 行但解码行指针寄存器溢到栈（RGB/RGBA 解码出现约 −6%/−13% 回退）；改为独立静态核心函数、解码内部返回成功标志（释放返回寄存器）、紧排路径改用 dp/dend/row1/stride 指针状态并让 pos 在紧排特化中完全 DCE 后，指令数已低于 exp19（RGB 10.72 vs 10.87、RGBA 2.63 vs 2.67），但行数升至 748。未为凑行数删除算子或布局。
- **未消除项**：RGB 解码多次 3×80 ms 运行中比 exp19 高约 1.6–6% 周期/字节（配对 0.947–0.971 随运行波动）；反汇编显示热路径指令序列基本相同，模板生成的独立函数与 exp19 `.part.0` 在块布局/分支落点有差异（如 INDEX 分支 taken 跳转 vs fallthrough、循环头对齐不同），属未消除的微架构级布局差异，时间盒内按 lead 要求收口。
- **I444/YUVA444P 短筛**（自测；CPU11，3×80 ms；非最终）：夹具 I444 为 `auto_cam00_f00`（3840×2160，raw 24,883,200 B → 码流 7,568,870 B，0.304 B/px）；YUVA444P 为 `r14n05`（2700×1800，raw 19,440,000 B → 码流 3,511,067 B，0.181 B/px）。

| 模型 | label | op | MB/s | instr/B | cyc/B | 流字节 |
|---|---|---|---:|---:|---:|---:|
| I444 | **qpu_i444** | encode | **418.31** | 19.40 | 9.58 | 7,568,870 |
| I444 | **qpu_i444** | decode | **457.71** | 15.54 | 9.03 | 24,883,200 |
| I444 | qpu_rgb_ref（同字节 RGB 模型） | 编/解 | 366.66 / 476.73 | 18.39 / 12.46 | 10.71 / 7.98 | 8,484,384 |
| I444 | qoi_rgb_ref（同字节 QOI RGB） | 编/解 | 364.73 / 484.59 | 19.49 / 13.54 | 10.67 / 8.54 | 10,950,028 |
| YUVA444P | **qpu_yuva444p** | encode | **531.67** | 14.88 | 7.50 | 3,511,067 |
| YUVA444P | **qpu_yuva444p** | decode | **735.61** | 11.90 | 5.57 | 19,440,000 |
| YUVA444P | qpu_rgb_ref（同字节 RGBA 模型） | 编/解 | 721.53 / 898.41 | 10.20 / 7.71 | 5.39 / 4.42 | 3,579,890 |
| YUVA444P | qoi_rgb_ref（同字节 QOI RGBA） | 编/解 | 545.46 / 801.52 | 14.92 / 9.65 | 7.35 / 5.27 | 4,246,943 |

- 参考行均为不同模型（把相同交错字节当 RGB/RGBA 编码），QOI 参考含每次调用分配；**无上游 YUV444 基线，不能据此宣称相对 QOY3/QOY4 或任何 YUV444 实现的速度/压缩优势**。I444 与 YUVA444P 夹具不同，两者 MB/s/instr/B 不可直接横比。
- 按设计文档参考线（编 ≥350 MB/s、解 ≥550 MB/s）：I444 编 418 ✓、解 458 ✗（低于 550）；YUVA444P 编 532 ✓、解 736 ✓。后验收指出 I444 仅测单张 4K 难图（同图 QOI RGB 仅 484.59 MB/s），直接对标 550 失真；但 15.54 instr/B 确比同图 RGB 核 12.46 高 24.7%，主因是 `qpu_planar_fill`/`upcopy` 对短游程（n=1..4）也执行 3 次 `memset`/`memcpy` 调用，封板前须加短游程内联循环。
- 4:2:0 / 4:2:2 不在核心；本实现不包含任何 4:2:0/4:2:2 上采样或采样网格适配，不构成对 QOY3/QOY4 的 4:2:0 竞争方案。

## 3. exp20_sampling：4:2:0 接口适配代价

### 3.1 实现、行数与正确性

- **A 路（最近邻上采样到 4:4:4）**：`qoi_plus_yuv.h` 413 counted（基于 exp19 RGB 核复制后加入编译期 `QP_YUV` 两态：RGB 保留 exp19 分支，YUV 关闭绿相对变换、LUMA 改 Y:6b/U:4b/V:4b、WIDE 7/6/6、LUMA_A 4/3/3、初始像素 `(0,128,128,255)`，容器头第 3 字节置 1 表示 YUV 模式），`qoi_420_iface.h` 130 counted。`qoi420_encode` 把 I420/YUVA420P 最近邻上采样为 4:4:4 逻辑像素流（每 2×2 复制同 U/V；I420 3 通道、YUVA 4 通道），送入 YUV-trait 像素核，内部一次 `malloc` 临时 4:4:4 缓冲，调用结束释放；`qoi420_decode` 校验流头通道/模式/宽高后从每组 2×2 左上角取回色度，Y（与 YUVA 的 A）逐像素取回。核心+适配器 **543 counted**，含插件 **615 counted**，各文件 `tools18` 7/7 PASS。
- **B 路（2×2 打包 I420，选做）**：`qoi_420_pack.h` 107 counted；每个 2×2 组打包为两个 4 字节逻辑像素：`P0=(Y00,Y01,Y10,255)`、`P1=(Y11,U,V,255)`，复用同一个 `QP_YUV=1` 4 通道核，核心零修改。该表示不再是 4:4:4 颜色像素：通道混装空间 Y 样本与 U/V 色度；每组 8 个逻辑字节对应原始 I420 的 6 字节。YUVA 的 B 路未实现。
- **正确性**：严格 C99 x86-64 0 告警；合成 A 路 **2,354 checks / 0 失败**、B 路 **336 / 0**；ASan+UBSan A 2,354/0、B 336/0；真实数据 ASan/UBSan 抽样 I420 7 项 + YUVA 4 项共 11 项全部 OK；真实 manifest O2 全量 A 路 **382 项 0 失败**（5 个 YUV manifest）、B 路 I420 **350 项 0 失败**。**注意**：YUV 流头第 3 字节模式位与 I420 3 通道 / YUVA 4 通道的区分仅为实验约定，不是规范提案。
- 与 exp19 对比：exp19 RGB 像素核 366 counted/216 分号/15,282 B；本 YUV trait 两态核 413/231/17,132 B（Trait 增量 +47 counted/+15 分号/+1,850 B）；exp19 YUV 块核+API 1,483 counted/992 分号/57,955 B。**A 路核心+适配器+插件仅 615 counted，说明 800 行不是 A 路的障碍，压缩率与速度才是。**

### 3.2 A 路字节（perf14 public，同一 driver 同批）

所有 exp20 值含 12 B 头；QOY 值为 `qoy_e2e` 完整流（含头与布局转换，转换在调用内）；exp19 值为本机重测的 `exp19yuv` 插件流。

| manifest | items | raw B | exp20 字节 | exp20 bpp | vs QOY % | 胜/平/负 vs QOY | QOY 字节 | exp19 字节（vs QOY %） | exp19 胜/平/负 |
|---|---:|---:|---:|---:|---:|---|---:|---|---|
| `i420_strat` | 25 | 95,595,682 | 50,467,764 | 6.3354 | **+49.54%** | 7/0/18 | 33,749,197 | 28,747,082（−14.82%） | 25/0/0 |
| `bear_i420` | 1 | 3,145,728 | 205,669 | 0.7846 | **+20.64%** | 0/0/1 | 170,480 | 169,002（−0.87%） | 1/0/0 |
| `new4_i420` | 4 | 1,771,814 | 969,962 | 6.5700 | **+50.57%** | 0/0/4 | 644,203 | 536,744（−16.68%） | 4/0/0 |
| `i420_full320` | 320 | 2,078,679,780 | 1,202,352,060 | 6.9412 | **+53.59%** | 84/0/236 | 782,840,259 | 657,297,114（−16.04%） | 320/0/0 |
| **I420 合计** | **350** | 2,179,193,004 | **1,253,995,455** | **6.9054** | **+53.41%** | **91/0/259** | 817,404,139 | 686,749,942（−15.98%） | **350/0/0** |
| `yuva_strat` | 32 | 52,126,010 | 5,310,164 | 2.0374 | **−4.72%** | 16/0/16 | 5,573,189 | 3,697,133（−33.66%） | 28/0/4 |

- I420 合计相对 QOY3 大 **+53.41%（+436,591,316 B）**；相对 exp19 块核 686,749,942 B 大 **+82.60%**，逐项胜率由 350/350 降至 91/350。`bear_i420` +20.64% 未达“bear 胜 QOY3”验收，exp19 块核为 −0.87%。
- `yuva_strat` A 路总量 −4.72% 略胜 QOY4，但仅 16/32 项胜、16 项负，不是逐项胜；相对 exp19 块核 3,697,133 B 大 **+43.63%**，胜率由 28/32 降至 16/32。
- 实测 A 路 I420 速率为 **0.792 B/px（strat）/ 0.863 B/px（合计）/ 0.868 B/px（full320）**，低于 pre 讨论预测的 1.05–1.35 B/px（+85%～+140%）；但相对 QOY3 仍为 +53.41%，方向与结论不变。
- **B 路（2×2 打包 I420）**：`i420_strat` +80.25%、`bear_i420` +4.58%、`new4_i420` +74.70%、`i420_full320` +86.10%；**I420 合计 1,518,991,593 B / 8.3647 bpp = +85.83% vs QOY3（20/0/330）**；比 A 路还多 21.13%。实测 B 路 1.046–1.051 B/px，高于 pre 估计的 0.75–0.95 B/px。原因是每组 8 个逻辑字节（含 2 个常量 255 填充）对应 6 个原始 I420 字节，逐像素 `DIFF`/`LUMA` 处理混装的空间样本与色度，无法实现块核的 1..8 bit 变宽、半块固定宽度与稀疏语法。

### 3.3 速度短筛（非最终；CPU9，public，3×80 ms，seed 1607）

环境：i9-9900K（WSL2），GCC 16.2.1，`-O2` 标量、无 `-march=native`；`hw_ok=1`、CPU9；loadavg 约 0.77–1.03；共享机非静默窗口。MB/s 按原始 I420/YUVA raw 字节口径；A 路上/下采样与核心编解码均在调用内，QOY 布局转换也在调用内，口径一致。

| manifest | label | op | MB/s | instr/B | cyc/B | 配对 vs QOY | 配对 vs exp19 |
|---|---|---|---:|---:|---:|---:|---:|
| `i420_strat` | exp20qoi444 | encode | 199.07 | 36.50 | 19.92 | **0.514×** | **0.444×** |
| `i420_strat` | exp20qoi444 | decode | 268.48 | 26.77 | 14.90 | **0.510×** | **0.339×** |
| `i420_strat` | exp19yuv（块核参照） | encode | 448.35 | 18.23 | 9.08 | 1.163× | — |
| `i420_strat` | exp19yuv（块核参照） | decode | 792.16 | 10.78 | 5.25 | 1.515× | — |
| `i420_strat` | qoy_e2e | encode / decode | 388.41 / 538.42 | 19.33 / 17.00 | 10.40 / 7.74 | 1× | — |
| `bear_i420` | exp20qoi444 | encode / decode | 489.58 / 861.43 | 17.33 / 8.81 | 8.22 / 4.42 | **0.695× / 1.215×** | 0.377× / 0.394× |
| `yuva_strat` | exp20qoi444 | encode | 610.17 | 10.26 | 6.16 | **0.828×** | 0.620× |
| `yuva_strat` | exp20qoi444 | decode | 709.02 | 8.58 | 5.52 | **0.901×** | 0.435× |
| `yuva_strat` | exp19yuv（块核参照） | encode / decode | 1,007.85 / 1,599.10 | 8.31 / 4.49 | 4.14 / 2.42 | 1.327× / 1.974× | — |
| `yuva_strat` | qoy_e2e | encode / decode | 736.81 / 809.98 | 12.25 / 9.50 | 5.28 / 4.93 | 1× | — |

- A 路 I420 编/解仅 **0.514×/0.510× QOY3**（指令开销 36.50/26.77 instr/B，约为 QOY 的 1.89×/1.57×），比 exp19 块核慢 **2.25×/2.95×**，直接违背“I420 编/解 ≥1.0× QOY3”验收。
- A 路 YUVA 为 QOY4 的 **0.828×/0.901×**，比 exp19 块核慢 **1.61×/2.31×**；`bear_i420` 为单项小数据（raw 3 MB），短筛抖动大，仅其解码显示 1.215×，不足以改变结论。
- **B 路短筛**（`i420_strat` 单独一轮）：exp20pack2x2 编 421.49 MB/s / 24.67 instr/B = 1.035× QOY3，解 474.77 / 16.96 = 0.897×；QOY3 为 410.07 / 511.46 MB/s。B 路速度接近或略超 QOY3，但字节 +85.83% 比 A 更差，体现“打包可换速度、却换不回压缩率”：真正缺少的是块核的变宽/半块/稀疏语法，而非布局转换本身。
- 注：本轮 exp19 块核在 `i420_strat` 的 1.163×/1.515× 与第 19 轮报告 1.118×/1.476× 的差异为共享机短筛噪声。

### 3.4 验收判定与结论

| 条件（pre-round20） | A 路实测 | 判定 |
|---|---|---|
| I420 总字节 < QOY3 | 350 项 +53.41%（91/350 胜；full320 +53.59%） | **FAIL** |
| `bear_i420` 胜 QOY3 | 205,669 vs 170,480（+20.64%） | **FAIL** |
| 编/解 ≥1.0× QOY3 | `i420_strat` 0.514×/0.510×；`yuva_strat` 0.828×/0.901×；仅 `bear_i420` 解码 1.215× | **FAIL** |
| 增量 ≤150 行 | 适配器 130 counted（核心 413，核心+适配器 543 ≤800） | PASS（但无用） |
| 回环 0 失败 | 合成 2,354/0、真实 382 项 0、ASan/UBSan 0 | PASS |

**结论**：在保持“≤800 行、4:4:4 逐像素单核”的前提下，接口层上采样/打包无法使 4:2:0 压缩率超过 QOY3/QOY4。I420 A 路比 QOY3 大 53.41%、胜率 91/350、速度 0.514×/0.510×；B 路比 QOY3 大 85.83%、胜率 20/350 且破坏 4:4:4 像素语义；YUVA 在 `yuva_strat` 上 A 路总量 −4.72% 略胜 QOY4，但逐项 16/32 且速度 0.828×/0.901×，相对 exp19 块核字节 +43.63%。若 4:2:0 必须击败 QOY3/QOY4，应保留独立 4:2:0 扩展核（块/采样单元编码），而不是在 4:4:4 像素核外叠加接口适配；若坚持单核 ≤800，则只能把单核适用域收缩为 4:4:4。制约 4:2:0 的是亚字节块编码的信息论边界，而非 800 行预算。

## 4. 约束审计与取舍

### 4.1 用户 7 条约束审计

| # | 约束 | 第 20 轮现状 | 判定 |
|---|---|---|---|
| 1 | 纯 C99 参考为核心，`third_party/` 上游为基准 | `exp20_unified` 与 `exp20_sampling` 原型均纯 C99、x86-64 严格零告警（`exp20_unified` 另通过 aarch64 交叉编译）；压缩/速度直接以上游 QOI/QOY3/QOY4 为基准；但**未集成 `c99ref20`、无冻结参考头** | **PASS（原型层面；集成未完成）** |
| 2 | 每轮性能-压缩率权衡进步，相对上游与上一轮保持帕累托改进 | 4:4:4 域 RGB/RGBA 字节与 exp19 完全等价；短筛 4/4 方向 >1.0× QOI（RGB 编/解 1.090/1.151、RGBA 编/解 1.793/1.467），但 RGB 解码相对 exp19 0.971×（中位 0.961、前次 0.947）未稳健达标；RGBA 编码 0.965×（中位 0.980）属噪声；RGB 对非合规 ref16 仍 +14.69%、对 QOI −10.80% 未达 −14% 软目标；4:2:0 接口路径大幅退步 | **FAIL** |
| 3 | 无需兼容上游；KISS；核心 ≤800 行；spec ≤2 页 PDF | 统一 Trait 核五头 **748 counted / 339 分号 / 34,528 B**，`tools18` 7/7 PASS，**4:4:4 域核心行数达标**；但 4:2:0 不在核心、未排规范 PDF | **行数 PASS（4:4:4 域）；规范未排 → 部分** |
| 4 | 核心目标：性能-压缩率在 C99 参考实现上均优于上游 | 4:4:4 域短筛 4/4 方向 >1.0× QOI；RGB/RGBA 压缩与 exp19 一致（RGB 71/71 −10.80%、RGBA 184/185 −25.76%）；但 RGBA 解码 1.467× 未达旧 >1.5× 目标；YUV444 无上游基线；4:2:0 被否决；未集成、无正式静默 gate | **FAIL（部分证据正面，整体未结项）** |
| 5 | 计划与方向不符时以实际改进方向为准；文档为初始参考 | pre/post agy 已记录：计划中的 16 样本块方案被实测证伪为 RGB 标量不可行；用户的 4:4:4 统一 Trait 方向已验证；但计划中的 4:2:2、4:2:0 原生与八布局未实现 | 方向记录 **PASS**；范围 **FAIL** |
| 6 | 算法同时兼容 SIMT（CUDA）与 SIMD（AVX2、NEON） | 像素级 Trait 核无块内数据级 SIMD，仅能通过 64 行 strip 复位满足多核/SIMT 并行；布局加载层可用 SIMD；本轮未做 SIMD/多线程/strip 对拍 | **部分 / 未完成** |
| 7 | 无 ARM 设备可用 QEMU 验证 aarch64 编译运行，不作性能参考 | `exp20_unified` 仅 aarch64 严格交叉编译（`-c`），`exp20_sampling` 未做 aarch64 编译，两者均**未运行 QEMU**；均未用于性能结论 | **FAIL（本轮未跑）** |

- **布局缺口**：核心只覆盖 RGB/RGBA/YUV444/YUVA444 四种 4:4:4 模型及全 4:4:4 布局；I422、YUVA422P、NV12/NV12A 原生支持不在核心，4:2:0 仅以接口实验评估且被否决。
- **闸门缺口**：未集成 `c99ref20`，未跑正式静默 `gate20`、未排 `spec20` 2 页 PDF、未做 `simd20`/strip 对拍、未建立 `round20-verify` 独立复核、未跑 `wide16` 1,006 项、未做 ≥10k 独立 Python 解码差分 fuzz。
- **总结**：本轮在 4:4:4 域首次实现 ≤800 行核心行数约束（748 counted）并保持与 exp19 的字节等价，是行数约束上的实质突破；但按用户 7 条约束整体衡量仍为 **FAIL**，且必须同时披露：4:2:0 不在单核、RGB 解码回退待修、RGBA 解码目标应纠偏、无块级 SIMD、未集成/无正式 gate/PDF。

### 4.2 必须向用户明示的取舍

1. **4:2:0 绝无可能与 4:4:4 同时装进 800 行**：4:4:4 像素核在 4:2:0 上被实测否决（I420 +53.41%～+85.83%、速度 0.51×）；而 exp19 的 4:2:0 块核自身即约 1,300 行（core+API 1,483 counted），无法与 4:4:4 统一核共享 800 行预算。
2. **4:4:4 核在 RGB 上相对不合规 `ref16` 仍 +14.69%**（对 QOI −10.80%，未达 −14% 软目标，`r10a50` +72 B）；该结果与 exp19 完全一致，本轮未改变。
3. **无块内数据级 SIMD**：像素级单遍核无法做块内 AVX2/NEON 数据级向量化，只能通过 64 行 strip 复位支持多核与 CUDA SIMT 并行，并在布局加载层使用 SIMD；相对 exp19_yuv 的满血块级 SIMD 是功能取舍。
4. **YUV444 实测基于 4:2:0 上采样且无上游基线**：I444/YUVA444P 的 74 项输入由真实 4:2:0 最近邻上采样得到，同字节 RGB 参考是不同模型，不构成对 QOY3/QOY4 的 4:2:0 竞争声明；通用 `qpu_view` 为非热路径，性能未测，且解码由调用方保证缓冲容量与 stride/step 有效。

## 5. 后验收结论与 E+ / 纯 E / 旧 A 对比

### 5.1 后验收分项判断

- **整体：4:4:4 统一 Trait 核 PASS**。单一模板 239 行 + 编译期特化 + `uint32_t` 逻辑像素，5 头合计 748 counted/339 分号/34.5 KB，零压行通过 `tools18` 7/7；RGB/RGBA 256 项与 exp19 逐字节 `diffs=0`（504.1 MB）；28,351 checks 单测与 ASan/UBSan 零失败；覆盖 30 种 RGB/RGBA 排列与 I444/YUVA444P/NV24/AYUV 等 4:4:4 布局。位宽/哈希/AVG 预测器四 trait 共用同值（钩子保留）符合 KISS，可接受。
- **RGBA 解码 1.467×（<1.5× QOI）：非回退，系目标误设，应接受**。同台 exp19 自身仅 1.445×（第 19 轮报告为 1.472–1.484×）；qpu 反而反超 exp19（配对 1.015×、中位 1.047×，instr/B 2.63 优于 2.67）。封板口径应纠偏为 **≥exp19（约 >1.45× QOI）**。
- **RGBA 编码 vs exp19 0.965×（−3.5%）：属短筛噪声，可接受**。中位数比 0.980×，instr/B 持平（4.15）、cyc/B 反优（2.23 vs 2.27），静默窗口复核即可。
- **RGB 解码 vs exp19 0.971×（中位 0.961×，前次 0.947×）：须在封板前修至 ≤3% 回退**。instr/B 反低于 exp19（10.72 vs 10.87），但 cyc/B 偏高 1.6%（6.36 vs 6.26），源于独立静态函数与 `qoi_plus.h` 强制内联展开的分支落点/循环对齐差异（INDEX 分支未 fallthrough）；修补成本低（≤1 小时），不应带着 −5% 波动进静默 gate。
- **I444 解码 457.71 MB/s（低于 550 参考线）：夹具错配 + 真实平面开销**。仅测单张 4K 难图 `auto_cam00_f00`（同图 QOI RGB 仅 484.59 MB/s），直接对标 550 失真；但 15.54 instr/B 确比同图 RGB 核 12.46 高 24.7%，主因是平面 RUN 短游程（n=1..4）也执行 3 次 `memset`/`memcpy` 调用，封板前须加短游程内联循环。
- **4:2:0 定案**：A 路 543 行（核心+适配器）却比 QOY3 大 +53.41%、速度 0.514×/0.510×；B 路 +85.83%、20/350 胜且破坏 4:4:4 语义。证明制约 4:2:0 的是亚字节块编码的信息论边界，而非 800 行预算；接口适配方案正式否决。

### 5.2 路线选项：E+（推荐）、纯 E、旧 A

| 选项 | 内容 | 收益 | 代价 / 风险 |
|---|---|---|---|
| **E+（推荐）** | 以 **E（4:4:4 统一 Trait 单核，≤750 行 / 2 页 PDF）为正式核心标准**，覆盖 RGB24/RGBA32/I444/YUVA444P 及全 4:4:4 布局；将 **4:2:0 块核（`exp19_yuv`，≤1,350 行 / 独立 2 页 PDF）定位为可选独立扩展头** | 严格支配旧 A：主标准 100% 合规 ≤800 行（4:4:4 域），同时完整保住 exp19_yuv 的 I420 350/350 胜 QOY3、8/8 标量高速与满血块级 AVX2/NEON；用统一 4:4:4 核取代仅支持 RGB/RGBA 的 `qoi_plus.h` | 需要两份规范（主标准 2 页 + 可选扩展 2 页）；4:2:0 扩展头自身超 800 行；RGB 对 ref16 +14.69%、无块级 SIMD、YUV444 无上游基线等 §4.2 取舍仍在；封板前须修 RGB 解码与 I444 短游程、收敛头文件、补全量验证 |
| **纯 E（若用户严禁任何组件超 800 行）** | 仅交付 4:4:4 统一单核标准（≤750 行 / 2 页 PDF），正式收缩适用域；4:2:0 块核冻结为研究归档 | 全局严守 ≤800 行与单一 2 页规范；覆盖 RGB/RGBA/YUV444/YUVA444 及全 4:4:4 布局，标量高速 | 正式放弃 4:2:0 纳入标准（I420/YUVA420P 不再有击败 QOY3/QOY4 的交付物）；YUV 仅为 4:4:4，无上游基线；§4.2 其余取舍仍在 |
| **旧 A（淘汰）** | 第 19 轮双头/双规范（`qoi_plus.h` ≤320 行/1 页 + `qoi_yuv.h` ≤1,350 行/2 页，含 API）或单头 ≤1,700 正常行 | 保住 RGB/RGBA/I420/YUVA 8/8 与 4:2:0 压缩、YUV 块级 SIMD | 突破 800 行、放弃统一 4:4:4 核；被 E+ 严格支配（E+ 用统一 4:4:4 核取代仅 RGB/RGBA 的 `qoi_plus.h`，4:2:0 块核同留） |

- **需要用户拍板**：在 **E+（推荐）** 与 **纯 E** 之间选择，随后进入第 21 轮单轮封板。E+ 的“可选独立扩展头”意味着 4:2:0 支持不是主标准的一部分，而是单独授权的第二份规范与参考头；纯 E 则把 4:2:0 明确排除出交付范围。
- **一句话结论**：第 20 轮实测证实，用户的“4:4:4 统一 Trait 核 + 接口层布局适配”思路成立（748 正常行 ≤800、RGB/RGBA 字节完全等价、覆盖 30+ 种 4:4:4 布局且保持标量高速）；但 4:2:0 无法经由接口上采样/打包装入该像素核（比 QOY3 字节大 +53%～+86%、速度腰斩至 0.51×）。

## 6. 第 21 轮封板清单

### P0（封板硬阻断）

1. **定向微调与收敛**：修复 RGB 解码分支/对齐（vs exp19 回退 **≤3%**）；给 `qpu_planar_fill`/`upcopy` 加短游程快路并消除 `qpu_view` 每像素 `pos/w` 除法；将 5 个头文件收敛为 **1–2 头（≤750 counted、`tools18` 7/7 PASS）**。若选 E+，同步将 `exp19_yuv` 去重并加 `always_inline` 宏守卫（≤1,350 counted）。
2. **全量正确性与跨平台**：`wide16` **1,006 项** + RGB/RGBA 256 项（diffs=0 vs exp19）+ 原生 RGB 转 YUV444 真实样本全回环 0 失败；**aarch64 QEMU 实跑全部单测 0 失败**；ASan/UBSan 0 失败。
3. **独占静默 Gate（95% CI）**：低负载锁核实测，验收 **RGB 编/解 95% CI 下界 >1.05× QOI 且 vs exp19 ≥0.97×，RGBA 编 >1.70×、RGBA 解 ≥exp19（约 >1.45× QOI）**；补建分层 I444/YUVA444P 计时夹具；若选 E+，同窗复核 I420/YUVA 8/8 >1.0× QOY。
4. **规范与独立差分 Fuzz**：交付 **≤2 页正式 PDF 规范**（Trait 抽象、`uint32_t` 逻辑像素与视图契约、12 B 容器 `model=0/1`、算子表与安全边界）；**独立 Python 解码器 + ≥10k 随机/变异 fuzz**（覆盖 4 模型、截断、`0xFD`、非法头），0 差异/0 崩溃。

### P1（强建议，补齐约束 #6）

5. **Strip / SIMD 兼容**：按既有 64 行 strip 复位方案验证 4:4:4 核多线程/SIMT 兼容（字节增量 ≤0.6%、单线程开销 ≤2%、4 线程 ≥2.8×），明确边界为“布局加载层 SIMD + 行带并行”。若选 E+，补跑 `exp19_yuv` AVX2/NEON 逐字节对拍。

### P2（封板止损，不做）

6. 不硬追 RGBA 解码 >1.5× QOI（目标已纠偏为 ≥exp19）；不为 YUV444 重调哈希/位宽破坏单算法 KISS；不再试 4:2:0 接口适配；不追 `r10a50` 小图过拟合。

## 7. 限制与风险

1. **计时全部非最终**：`exp20_unified` 为 CPU11、3×80 ms；`exp20_sampling` 为 CPU9、3×80 ms；均无锁频、静默窗口与 95% CI，共享机 loadavg 约 0.77–1.6，不能作为 `gate20` 结论。
2. **未集成、无独立复核与规范**：无 `c99ref20` 参考头、无 `round20-verify`、无 `spec20` PDF、无正式 `gate20`、无 `wide16` 1,006 项、无 aarch64 QEMU 实跑、无 ≥10k 独立 Python 差分 fuzz、无 `simd20`/strip 对拍；用户 7 条约束仍 FAIL，任何原型正确性通过都不构成达标声明。
3. **性能未决项**：RGB 解码相对 exp19 配对回退在 −2.9%～−5.3% 之间波动（中位 0.961×～0.939×），未稳健满足 ≤3%；RGBA 解码 1.467× 低于旧 >1.5× 目标（非回退，须纠偏口径）；I444 解码 458 MB/s 低于设计 550 参考线（夹具错配 + 短游程开销）；RGBA 编码 0.965× 配对略超 3% 但中位数/计数器不回退。以上均需静默窗口或局部优化后再判。
4. **YUV444 证据边界**：I444/YUVA444P 的 74 项输入由真实 4:2:0 最近邻上采样生成，非原生 4:4:4 素材；同字节 QOI/QPU RGB 参考是不同模型；无 YUV444 上游基线，不能据此宣称对 QOY3/QOY4 的 4:2:0 竞争；`qpu_view` 通用路径未测速。
5. **4:2:0 接口适配的局限**：A 路调用内一次 `malloc` 临时 4:4:4 缓冲（非固定内存），B 路破坏 4:4:4 像素语义且 YUVA B 未实现；两者均已被否决，不应作为交付路径；若未来重开需独立块核与正式规范。
6. **Trait 参数同值**：颜色变换、初始像素、通道数/alpha 随 trait 切换；位宽、哈希、AVG 预测器四 trait 取值相同（钩子已参数化，未针对 YUV 单独调参）；YUV 压缩率（真实数据 0.71/0.56 B/px）是默认共享参数下的首测，未做哈希/预测器/位宽寻优。
7. **平台与测试边界**：仅 GCC x86-64（两者）与 aarch64（`exp20_unified` 交叉编译）小端验证；aarch64 未运行；未测 Clang/MSVC/32 位/大端；核心只支持 4 种 4:4:4 模型与全 4:4:4 布局，4:2:0/4:2:2 不在核心；未做随机变异 fuzz、独立 Python 解码器、400M 像素极值真实分配。
8. **行数证据与 pre 愿望线**：pre 讨论建议 `exp20_unified` ≤700 counted，实测 748（+48），满足用户 ≤800 硬约束与 ≤750 目标；`tools18` 为静态检查回退，不是完整 C 解析器（不检测括号分组逗号运算与宏展开后逗号链）。
9. **报告数据来源**：本报告写作时独立复跑了 `count_lines.py`（748/339/34,528，7/7 PASS）与五个头文件 SHA-256，并核对了 `byte_equal.json` 的总字节与 28,351/0 测试日志；其余正确性、字节与性能数字引自两份子报告与 post-agy，未在本报告重新执行完整测试与计时。

## 8. 交付物、证据与复现

**主要交付物**

- 本报告 [qoi-next-validation-20.md](qoi-next-validation-20.md) 与 [research/qoi-next/README.md](../research/qoi-next/README.md) 的第 20 轮索引/摘要更新。
- [round20/agy/](../research/qoi-next/round20/agy/)：`design_traits_prompt.md`、`design_traits_response.md`、`design_traits_result.json`、`design_traits_agy.log`、`design_traits_stderr.log`；`post_round20_prompt.md`、`post_round20_response.md`、`post_round20_result.json`、`post_round20_agy.log`、`post_round20_stderr.log`。
- [exp20_unified/REPORT.md](../research/qoi-next/exp20_unified/REPORT.md)、`qoi_unified.h`、`qoi_unified_core.h`（SHA-256 **`8611012d…11bca65`**）、`qoi_unified_reset.h`、`qpu_dec_packed.h`、`qpu_dec_pos.h`、`qpu_plugin.c`、`tests/tests_qpu.c`、`tests/yuvbench.c`、`bench.py`、`count_lines.py`、`build.sh`、`results/`（`logs/count_lines.txt`、`logs/tests_o2.log`、`logs/tests_san.log`、`logs/aarch64.log`、`logs/bench_verify.log`、`logs/bench_time.log`、`logs/bench_yuv.log`、`logs/sha256.txt`、`byte_equal.json`、`bytes_summary.{json,csv}`、`bytes_per_item.csv`、`timing.{json,csv}`、`time_runs.json`、`environment.json`、`yuv444_timing.{json,csv}`、`yuv444_timing_i444.csv`、`yuv444_timing_yuva444p.csv`、`yuv444_selection.json`、`yuv444_environment.json`、`real_yuv444.csv`、`real_yuv444_summary.json`、`verify_runs.json`）。
- [exp20_sampling/REPORT.md](../research/qoi-next/exp20_sampling/REPORT.md)、`qoi_plus_yuv.h`（413 counted）、`qoi_420_iface.h`（130 counted）、`qoi_420_pack.h`（107 counted）、`exp20_plugin.c`、`exp20_pack_plugin.c`、`tests_exp20.c`、`tests_exp20_pack.c`、`real_check_exp20.c`、`bench.py`、`bench_pack.py`、`build.sh`、`check.sh`、`results/`（`line_count_*.txt`、`tests_*.txt`、`real_san.txt`、`bytes_summary.json`、`bytes_per_item.csv`、`bytes_pack_summary.json`、`bytes_pack_per_item.csv`、`timing.{json,csv}`、`timing_pack.{json,csv}`、`time_runs.json`、`environment.json`、`verify/*.json`、`verify_pack/*.json`、`logs/build.log`、`logs/build_sha256.txt`、`logs/verify_*.log`、`logs/verify_pack_*.log`）。
- 大型构建物、原始流与计时样本位于 ignored `bin/qoi-next-research/build-exp20-{unified,sampling}/`，不纳入版本控制。

**关键证据（本报告写作时复跑/核对）**

- `python -B research/qoi-next/exp20_unified/count_lines.py`：五头 **748 counted / 339 分号 / 34,528 B**，7 项硬检全 PASS；与 `results/logs/count_lines.txt` 一致。
- 五个头文件 SHA-256 与 `results/logs/sha256.txt` 一致（见 §2.1）。
- `byte_equal.json`：RGB 71 项 + RGBA 185 项共 256 项 `diffs=0`；RGB 457,278,833 B、RGBA 46,838,841 B，合计 **504,117,674 B**；`decode_failures=0`、`cross_decode_failures=0`。
- `tests_o2.log`、`tests_san.log`：`checks=28351 failures=0`。
- `exp20_sampling`：`line_count_core.txt`（413/231/17,132 B，PASS 7/7）、`line_count_iface.txt`（130/103/5,509 B，PASS 7/7）；`bytes_summary.json` 中 I420 350 项 1,253,995,455 B、QOY 817,404,139 B（+53.41%）；`bytes_pack_summary.json` 中 B 路 1,518,991,593 B（+85.83%）。

**复现（WSL，工作树根目录）**

```sh
# exp20_unified
bash research/qoi-next/exp20_unified/build.sh                  # 严格 C99/O2 + ASan/UBSan + aarch64 + 插件/driver/yuvbench + 行数审计
python3 -B research/qoi-next/exp20_unified/bench.py verify     # 6 manifest × 3 插件回环 + qoi_plus19 交叉解码
python3 -B research/qoi-next/exp20_unified/bench.py bytes      # 256 项 qpu vs exp19 逐字节 + 双向解码
python3 -B research/qoi-next/exp20_unified/bench.py time       # CPU11 3×80 ms 短筛（非最终）
python3 -B research/qoi-next/exp20_unified/bench.py yuv        # I444/YUVA444P 计时 + 真实数据回环/压缩
python3 -B research/qoi-next/exp20_unified/count_lines.py      # 5 头文件组合审计
# exp20_sampling
bash research/qoi-next/exp20_sampling/build.sh                 # 严格编译 + 行数 + O2/ASan/UBSan 合成 + 插件
bash research/qoi-next/exp20_sampling/check.sh                 # 真实 manifest ASan/UBSan 抽样（11 项）
python3 -B research/qoi-next/exp20_sampling/bench.py verify i420_strat bear_i420 new4_i420 i420_full320 yuva_strat
python3 -B research/qoi-next/exp20_sampling/bench.py time i420_strat bear_i420 yuva_strat   # CPU9 非最终短筛
python3 -B research/qoi-next/exp20_sampling/bench_pack.py verify i420_strat bear_i420 new4_i420 i420_full320
python3 -B research/qoi-next/exp20_sampling/bench_pack.py time  # B 路 i420_strat 短筛（非最终）
```

## 9. Git 状态

- 第 20 轮**尚未提交**；本报告写作时 HEAD 为 `e5cea34` `docs: record nineteenth-round commit reference`。工作树 `feat-qoi-next` 当前为：本报告 `docs/qoi-next-validation-20.md` 与 `research/qoi-next/README.md` 更新（未暂存），`research/qoi-next/{round20,exp20_unified,exp20_sampling}` 未跟踪；按约定未执行 `git add`/`commit`/`stage`。
- **§Commit**：`15b127a` `docs: add twentieth-round unified trait core and 4:2:0 adapter evidence`（102 files changed, 34,031 insertions(+), 2 deletions(-)）；提交内容为本报告、`research/qoi-next/README.md` 更新与 `research/qoi-next/{round20,exp20_unified,exp20_sampling}`。另有补提交记录本 hash。
