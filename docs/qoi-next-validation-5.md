# QOI Next 第五轮验证：语料热路径、任意几何、alpha 覆盖、字典集成与 ISA 性能

本报告承接 [qoi-next-validation-4.md](qoi-next-validation-4.md)、[PLAN.md](../research/qoi-next/PLAN.md) 与第四轮建议：用 lean-hot `{2,4,5}` 在 37 项扩展语料上复测，补齐任意宽高 420 几何与 alpha（RGBA32/YUVA420P/NV12A）覆盖，把严格单遍 FIFO/direct-fast 与 `{2,4,5}` 集成，并验证 x86 AVX2/SSSE3 与 AArch64 功能。详细报告见 [corpus-hot/REPORT.md](../research/qoi-next/corpus-hot/REPORT.md)、[geometry/REPORT.md](../research/qoi-next/geometry/REPORT.md)、[alpha/REPORT.md](../research/qoi-next/alpha/REPORT.md)、[dict-tiers/REPORT.md](../research/qoi-next/dict-tiers/REPORT.md)、[isa-opt/REPORT.md](../research/qoi-next/isa-opt/REPORT.md)。

## 结论摘要

- **lean-hot 合并确实改善扩展语料，但真实 4K 仍处边缘**：低负载复测（loadavg 1.42–1.75，非严格独占）下，`{2,4,5}` 全不透明加权热解码 824 / 808 / 828 MP/s，较同轮 cold 1.137/1.138/1.148×、较旧 cold 1.054/1.081/1.088×；分布局较 cold：RGB24 1.103–1.122×、I420 1.198–1.224×、NV12 1.131–1.152×。4K 快路径 10 项 I420 2051 / 1990 / 2022 MP/s（R2 1990 略低于 2G），NV12 1930 / 1877 / 1889；13 个真实 4K I420 项加权 1304 / 1282 / 1321。`{2,4,5}` 仅 3 条真实 4K I420 流三轮全 ≥2G（paper_pink、paper_pale_blue、bloom_bright_uhd），另有 flat_blue 与合成 UI 等合计 11 条流三轮全 ≥2G（均 <6 bpp）；对照 `{2,4}` 有 17 条全 ≥2G 且 4K 更快，但 bpp 更高。
- **扩展语料中 `{2,4,5}` 省字节，吞吐量有所下降**：与第四轮相同，`{2,4,5}` 在 63/66 条流省字节、0 回退（总省 12,367,464 B = 2,061,244 T5×6 B）；全不透明加权 bpp RGB24 9.0768→8.7025（−4.12%）、I420/NV12 3.6940→3.5596（−3.64%）。固定生成图的 6–7 bpp 目标不用于扩展语料验收，分布局结果见 §1.1。`{2,4,5}` 相对 `{2,4}` 的中位速度比 0.9088（正式）/约 0.9（quiet），多档位代价未消；**4K 真实速度仍需 ISA 专用实现**。
- **任意宽高 420 SIMD 快路径完成，奇尺寸提升 2.5–5.6×**：新增内部完整组 + 末条带 tail group + 奇数末单行 SIMD 路径，旧 `W%32==0 && H偶` 路径原样保留并 `QN_GEOM_FORCE_GENERAL` 对照。三套构建（默认 SIMD、仅标量、强制通用）各 **645,627 checks / 0 failures**；130,717 严格前缀、1,133 禁用/未知 tag 变异、3,360 穷举小几何全过。6 个奇尺寸语料项×2 布局×2 策略共 24 组高负载三轮：加速 **2.54–5.63×（中位 4.54×）**，24/24 三轮均 >1；before 0.264–1.467 G → after **1.343–3.847 G**；P95 中位 15.69→4.34 ms；instr/B 中位 12.88→2.26（约 5.5× 降）；与同内容裁切偶数对照 after/ctrl **0.912–1.160（中位 1.017）**，旧偶数路径无回退（1.00–1.03×）。剩余：4K odd 约 1.65–2.81 G（与偶数 4K 同档），6400×4000 1.62–1.90 G；奇数短尾仍有 ≤9% 差距。
- **保留全分辨率 alpha 支持**。RGBA32、YUVA420P、NV12A 已通过功能检查，两套构建各 93,954 项通过。`{2,4}` 与 prototype 的 522 条 payload 相同，改写 flags 后才可互解。`{2,4,5}` 的独立 Python 参考通过 222 条。15 项中有 13 项 QOI RGBA 更小。候选 YUVA420P 为 3.502 bpp，解码吞吐约为自身 I420 的 0.70×。原版 QOY 支持四通道，本轮漏测了这条路径，尚无法判断两者的 YUVA 码率和速度差距。
- **严格单遍字典 + `{2,4,5}` 集成成功；真实 UI 待测**：`dict_tiers` **29,632 checks / 0**，`{2,4,5}` 的 none/FNV/FIFO/direct-fast 与 DIFF5 单遍互通、无乐观省略、trace 全过；`{2,4}` 与 dict-opt 参考逐字节同。低争用复测（loadavg 4.0–4.6）：photo 6.9324 bpp（全部字典命中 0，none 编解码最快）、noise 12.7502（none）；**UI FIFO h256x2 0.7538 bpp、解码 5881 MP/s、编码 4852**（none 2.2191 bpp、direct-fast 0.9392、FNV 0.9538）；真实 win_img28 h256x2 5.1953 bpp vs none 5.2580（−1.19%）/direct-fast 5.2007，win_img0 3.7854 vs none 3.8684（−2.15%）。但真实 4K h256x2 解码仅为 none 的 0.873/0.937/0.731×（win28 nv12/i420、win0），仍快于 direct-fast 1.12–1.15×、FNV 1.75–1.94×。优先集成 none，保留 FIFO h256x2 作对照。`{2,4,5}` 对 `{2,4}` 的代价：I420/NV12 instr +5–24%（解码）/ +5–31%（编码）；UI 即使 FIFO h256x2，`{2,4,5}` 仅省 60 B（−0.06%）但解码 instr +9.0%，选择策略待验证。
- **x86 AVX2 专用解码把真实 4K 推过 2 G（低负载窗口 3/3），但余量薄**：`opt_avx2`（constexpr LUT 去 guard、按组 tag 计数、pshufb bcast_last、`-mavx2` VEX）将 instr/B 降至基线的 0.689–0.714×（win28 nv12 2.742→1.929、photo 2.585→1.840、win0 3.023→2.083）。低负载窗口（loadavg 2.15→1.62，仍有残余负载；Base R4/R5 被拖慢）：**win_img28/nv12 2187/2195/2358 MP/s、i420 2073/2240/2106、win_img0/nv12 2081/2477/2501，三个真实 4K 场景全部 3/3 ≥2G**，同轮配对加速中位 1.26×/1.12×/1.29×；photo/nv12 4473/3351/4426、i420 3957/4514/4220（3/3）。**但正式高并发轮（loadavg 4.5–5.7）opt_avx2 在三个真实 4K 均 0/3**；仅 `-mavx2` flags 1/3；opt_ssse3 1/3、2/3、2/3；base 0/3。branch-miss/B 全变体不变（win28 0.0204、win0 0.0140、photo 0.0036），仍是主瓶颈；NT 无安静一致收益，仅高并发 win0 3/3，建议默认 opt_avx2、NT 可选。**AArch64**：交叉编译+QEMU cortex-a76 完整套件 33,245 checks / 0（标量路径，无 NEON），仅正确性，不作性能结论。

## 1. 扩展语料热路径复测（corpus-hot）

见 [corpus-hot/REPORT.md](../research/qoi-next/corpus-hot/REPORT.md)。22 个不透明项×RGB24/I420/NV12×{2,4}/{2,4,5}=132 流；15 alpha 项不支持（alpha 工作流另测，见 §3）。校验 4,796 checks/0；模型/尾块 1,584/0；旧流逐字段 2,244/0；正式 19,800 + quiet 19,800 计时样本 memcmp 全过；132 条流编码与旧 corpus-hot/lean 逐字段一致（编码器未改）。bpp 同第四轮：63/66 省字节、0 回退、3 无收益（flat_blue）；全不透明加权 RGB24 −4.12%、I420/NV12 −3.64%。

### 1.1 quiet 复测（loadavg 1.42–1.75，CPU1，25 样本×3 轮）

| 指标（{2,4,5}） | 数值 | 对比 |
|---|---|---|
| 全不透明加权 hot MP/s | 824 / 808 / 828 | 同轮 cold 725/710/721 → **1.137/1.138/1.148×**；旧 cold 782/748/761 → 1.054/1.081/1.088× |
| 分布局 hot/cold | RGB24 1.103–1.122×；I420 1.198–1.224×；NV12 1.131–1.152× | 逐项中位 1.283×（53 快/3 慢/10 混合） |
| 4K 快路径 10 项 I420 | **2051 / 1990 / 2022** | 同轮 cold 1.450/1.422/1.455×；旧 1.332/1.325/1.353×；R2 差 0.5% 未到 2G |
| 4K 快路径 10 项 NV12 | **1930 / 1877 / 1889** | 同轮 cold 1.325/1.307/1.300× |
| 13 个真实 4K I420 | 1304 / 1282 / 1321 | 无全轮≥2G；3 条 I420 流全轮≥2G：paper_pink 2301/2207/2154、paper_pale_blue 2182/2137/2218、bloom_bright_uhd 2045/2101/2042；6400×4000 sunset 2081/1940/2005（2/3） |
| 全不透明全轮 ≥2G | `{2,4,5}` 为 NV12 4/22、I420 7/22、RGB24 0/22 | `{2,4}` 分别为 8/22、9/22、0/22 |

按[逐流记录](../research/qoi-next/corpus-hot/results/quiet_criterion.csv)复核，`{2,4,5}` 的 44 条 420 流最高仅 5.7238 bpp。旧表要求 6–7 bpp 且三轮 ≥2G，因而所有这些流都会落在带外。历史统计 0/66 仅记录落带且达速的交集。[原计划](../qoi-next-plan.md#L240)将该码率区间用于固定生成 `photo/nv12`。扩展集按布局分别报告速度和同输入的码率差。

正式高负载轮（loadavg 2.89–4.26）同轮 hot/cold：RGB24 1.123–1.134×、I420 1.200–1.228×、NV12 1.131–1.165×；vs 旧 cold 因同轮 cold 仅 0.82–0.84× 旧而不能归因。正式 4K 无全轮≥2G。`{2,4,5}` 相对 `{2,4}`（hot，正式）中位速度比 0.9088（43 慢/2 快/21 混合），instr 中位比 1.085；quiet 下 `{2,4}` 4K 余量更大、bpp 更高。

### 1.2 异常与路径

- 按实际快路径条件 `W%32==0 && H偶`，420 非快路径是 **7 项**（6 个奇尺寸项 + `syn_chart_vector` 1200×800，1200%32=16）；此前报告说 6 项漏计该合成项。非快路径在 hot 下无提升（quiet I420 0.982/0.999/1.014、NV12 0.988/0.977/0.971；instr≈cold），4K 非快路径 P95 18–37 ms → geometry 工作流（§2）解决。
- instr/B：`{2,4,5}` hot vs cold 全不透明 I420 5.02/6.18（−18.8%）、NV12 5.41/6.53（−17.2%）、RGB24 7.43/8.29（−10.4%）；4K 快路径 I420 2.61/4.03（−35.3%）；合成 I420 1.87/4.69（−60.1%）。branch-miss/B 基本不变（全 I420 0.01594/0.01597；4K fast 0.01690/0.01692；真实 4K 0.013–0.021）。**提速来自指令数/内联，不是分支 miss 降低。**
- P95（quiet）：全不透明 I420 逐项中位 5.9/6.2/5.6 ms（max 25.1/25.7/24.4）；4K fast I420 中位 6.1/6.2/5.8（max 14.8/19.7/16.3）；慢路径中位 14.1/14.7/12.9（max 25.1–29.3）。

## 2. 任意宽高 420 几何快路径（geometry）

见 [geometry/REPORT.md](../research/qoi-next/geometry/REPORT.md)。`qn_geom_decode.hpp` 在 lean-hot 基础上：内部 32 列完整组沿用原六块内联；末条带（W%32!=0）Y/U/V 短尾 SIMD/raw 尾处理；奇数 H 的末单行四块 SIMD；原快速路径保持。编码器仅 namespace 改，未动码流。

- **正确性**：默认、仅标量 `-DQN_LEAN_NO_SIMD`、强制通用 `QN_GEOM_FORCE_GENERAL=1` 三套各 **645,627 checks / 0 failures**。25 尺寸（含 3840×2401、3839×2400、3841×2400、2736×1539、6400×4000、3840×2400）×5 图案×3 布局×{2,4}/{2,4,5}=750 流；几何 SIMD/scalar 与原版/raw 逐字节一致；130,717 严格前缀（392,151 解码）全部拒绝、SIMD=标量=原版状态一致；1,133 禁用/未知 tag 变异、399 启用 tag 替换；穷举小几何 3,360 流/20,160 解码。
- **性能**（CPU2，25 样本×3 轮，loadavg 5.13→3.92→4.33→5.15，高负载）：6 个奇尺寸语料项×2 布局×2 策略共 24 组：加速 **2.54–5.63×（中位 4.54×）**，24/24 三轮全部 >1；before **0.264–1.467 G** → after **1.343–3.847 G**；P95 三轮中位 **15.69→4.34 ms**（最大 33.78→7.15 ms）；instr/B 4.51–19.38→1.26–3.14（中位比 0.181）；branches/B 0.79–2.84→0.23–0.29；branch misses/B 0.0074–0.0207→0.0072–0.0189（基本持平）。
- **对照**：同内容裁切偶数项 after/ctrl **0.912–1.160（中位 1.017）**；ribbon_oddh 1.01–1.08、ribbon_oddw 0.95–1.12、paper_oddw 0.91–1.08、silk 0.92–1.16、shot 1.01–1.14。未改动偶数语料 20 行加权 1.00–1.03×，旧快路径保持。RGB24 路径未改（instr 逐项完全相等；奇数行加速中位 0.983 属噪声）。
- **剩余**：4K odd after 约 1.65–2.81 G、6400×4000 1.62–1.90 G（与偶数 4K 同档，不是奇尺寸独有）；短尾仍标量 read_tail/交错、每行尾组多一次 guard，或解释 ≤9% 差距；891×800 shot 小图加速最小（2.54–3.01×）；高负载非严格安静；仅 420 无 alpha/字典/RGB24 性能/AVX2/NEON/GPU。

## 3. alpha 覆盖：RGBA32 / YUVA420P / NV12A（alpha）

见 [alpha/REPORT.md](../research/qoi-next/alpha/REPORT.md)。从 lean-hot 扩展 `qn_alpha_decode/encode.hpp`（6 layouts × 5 policies）；组块顺序按 prototype：RGB 组 R,G,B,A；420 组 Y上左/上右/下左/下右,U,V,A上左/上右/下左/下右；A 独立行 LEFT；组级守卫 170 B（alpha=0 保持 102 B）。

- **正确性**：默认 SIMD 与仅标量均 **93,954 checks / 0 failures**；6 layouts×5 policies×24 尺寸（1×1…280×175）×3 图案；12,774 严格前缀全拒；1,314 单 bit 变异标量=SIMD；alpha=0 编码与 lean-hot 逐字节同 1,170 例。**prototype（未改 C99）`{2,4}`：payload 522/522 逐字节相同**（含 15 alpha 项×3 alpha 布局）；仅 flags 不同（proto 0x0004 vs lean-alpha 0x5C04），改写 flags 后整条码流逐字节相同 522/522，双向可解。`{2,4,5}` 由独立纯 Python 参考核验 222/222（132 矩阵 + 90 语料流），encode/decode 全等。
- **码率（15 alpha 项，6,839,496 px；8 个真实系统资产 + 7 个合成项）**：RGBA32 `{2,4}`→`{2,4,5}` **5.308→5.213 bpp**；QOI RGBA32 3.267 bpp → 加权 **1.60×**（2_4 1.63×），逐项中位 4.50×；真实资产组 2.91×、合成组 1.11×。仅 `syn_alpha_radial` 0.57×、`syn_alpha_ramp` 0.73× 块胜；其余 13/15 QOI 更小（flat_semitransparent 0.13 vs 4.00、sprite_flat 0.65 vs 10.00、icon_ribbon 1.02 vs 6.02）。
- **alpha 纯成本**：同数据 RGB-only 对照（alpha=0）4.069 vs RGBA32 5.213 → **+1.145 bpp（+28.1%）**；I420 2.357 vs YUVA420P 3.502 → 同样 **+1.145 bpp（+48.6%）**；逐项 0.500–4.559 bpp；A 占 alpha 流约 22%（RGBA32）/33%（YUVA）。`{2,4,5}` 在 alpha 流仅省 1.785%（RGBA32，80,988 B，T5=13,498）/0.898%（YUVA/NV12A，27,138 B，T5=4,523），全部 `saved==6×T5`。
- **同输入对照**。[原版 QOY](../third_party/qoy.h#L207) 支持 `channels=4`。[语料脚本](../research/qoi-next/corpus/corpus_stats.cpp#L479)将 A 填为 255，按 3 通道编码，[alpha 汇总](../research/qoi-next/alpha/prepare_items.py#L108)沿用了这份 I420 数据。0.956 bpp 只能与候选 I420 的 2.357 bpp 比较。YUVA420P 的主对照须补测同一份 Y/U/V/A 上的原版 QOY，另列 qoypp。
- **增加 A 平面的成本**。CPU3，25 样本 × 3 轮，loadavg 5.13–5.25。`{2,4,5}` 的 YUVA420P 加权吞吐为 1195 / 1490 / 1103 MP/s，同一实现、同一 YUV 的 I420 为 1711 / 2115 / 1533 MP/s。两者之比为 **0.698 / 0.704 / 0.720**，即吞吐量下降约 28%–30%，同像素数耗时增加约 39%–43%。NV12A/NV12 波动较大，RGBA32/RGB24 还受 SIMD 交织实现差异影响，详见 [alpha §4.3](../research/qoi-next/alpha/REPORT.md#L199)。
- **适用范围**。透明 UI 和图标的结果只影响编码方式的选择。RGBA32、YUVA420P、NV12A 都须保留。15 项 YUVA 使用扁平化后转换的 YUV 加原始 A，真实透明视频另行验证。

## 4. 字典与 `{2,4,5}` 集成（dict-tiers）

见 [dict-tiers/REPORT.md](../research/qoi-next/dict-tiers/REPORT.md)。从 dict-opt 扩展 DIFF5（0x07/10B，flags bit10=0x400）到 `{2,4,5}`；保留 `{2,4}` flags 4/5/6/0x805；`{2,4,5}` none/FNV/FIFO/direct-fast flags 1028/1029/1030/0xC05；DIFF5 payload 与 lean-hot 逐字节同（仅头 flags 差）；`{2,4}` 与 dict-opt 参考编码器逐字节同；严格单遍无乐观省略、头 total_tags 预写无回填。

- **验证**：**29,632 checks / 0 failures**；90 帧×2 策略×4 模式×4 FIFO 查找，标量/SWAR/SIMD 三路；33,346 严格前缀全拒（prefix parity 0）；5,176 单字节异或 fuzz（4,580 合法）SIMD/scalar parity 0；32 组 decoder trace + 44 组 encoder trace（tags=满块、无重叠、字典写=durable 块、头不回填）；prototype/qnsp 解 `{2,4}` none/FNV/FIFO；`{2,4,5}` none/FNV/FIFO 可被 tiers-fast 三解包解码。
- **码率（`{2,4,5}`，低争用复测 loadavg 4.0–4.6）**：photo 908,650 B **6.9324 bpp**（相对 `{2,4}` −25,662 B，−2.75%）；noise 12.7502（0）；UI **FIFO h256x2 0.7538 bpp**（相对 `{2,4}` −60 B，DIFF5 仅 10 块）、none 2.2191、direct-fast 0.9392、FNV 0.9538；win_img28 h256x2 **5.1953** vs none 5.2580（−1.19%）/direct-fast 5.2007 / 相对 `{2,4}` −3.72%；win_img0 h256x2 **3.7854** vs none 3.8684（−2.15%）/direct-fast 3.7882 / 相对 `{2,4}` −3.01%。
- **速度**（同轮，低争用复测）：photo/nv12 none 解码 2485 vs h256x2 1983、direct-fast 1645；编码 none 1986 vs h256x2 903、direct-fast 1103；noise none 解码 3740 vs h256x2 3330、direct-fast 2130 — **photo/noise 全部 INDEX=0，码流长度与 none 相同；应关字典**。UI：h256x2 解码 5881、instr 1.22、P95 273 µs；编码 4852、instr 1.44；none 解码 4875、instr1.39；direct-fast 解码 6111、instr1.29，编码 4766；FNV 5176、编码 3744；linear 编码 2540（x2 为 1.91×）— **该合成 UI 上 h256x2 的码流更小，direct-fast 解码更快**。真实 4K：h256x2 解码 win28 nv12/i420 1397.8/1500.0、win0 1297.7 = none 的 0.873/0.937/0.731×，但为 direct-fast 的 1.121/1.149/1.058×、FNV 的 1.75–1.94×；h256x2 编码 744/876/795 = direct-fast 0.815/0.904/0.839×。**真实 4K 速度优先用 none；省 1.2–2.2% 字节用 h256x2。**
- **FIFO 编码查找优化**（来自 dict-opt，集成后保持）：h128/h256 编码为 direct-fast 的 0.88–1.13×、h256x2 0.81–1.02×；相对 FNV 1.19–2.14×；相对线性 1.9–7.1×。本轮未测能耗。
- **`{2,4,5}` vs `{2,4}` 代价**：解码 instr +5–24%、编码 instr +5–31%（photo/UI none 约 +23–31%）；换 photo −2.75%、真实 −3.67~3.72%、win0 −2.95~3.01%、UI none −4.08%；而 UI FIFO h256x2 仅 −0.06% bpp 但解码 instr +9.0%、编码 instr +4.7% → **若帧以 UI/重复为主，可考虑 `{2,4}`+FIFO h256x2**，节省多档位代价；若帧是 photo/混合则 `{2,4,5}`。需帧级或模式选择。

## 5. x86 ISA 与 AArch64（isa-opt）

见 [isa-opt/REPORT.md](../research/qoi-next/isa-opt/REPORT.md)。同一 lean-hot 基线上做 10 变体：base_sse2、opt_sse2（constexpr LUT+按组 tags）、opt_ssse3（+pshufb bcast_last）、opt_avx2、opt_avx2_d1（重排）、d2（switch 表）、opt_avx2_nt（≥8MiB non-temporal store）、nt_all、mavx2_flags、mssse3_flags。仅测 `{2,4,5}` SIMD 解码；x86 7 套全 33,250 checks/0（4,920 原版对照 0）；AArch64 33,245/0。

### 5.1 低负载复测（loadavg 2.15→1.62；6 变体×25 样本×3 轮；CPU5）

| 场景 | opt_avx2 各轮 MP/s | ≥2G | 同轮配对加速中位 | 同轮配对 base_sse2 ≥2G |
|---|---:|---:|---:|---:|
| win_img28/nv12 | **2187 / 2195 / 2358** | **3/3** | 1.26× | 0/3 |
| win_img28/i420 | **2073 / 2240 / 2106** | **3/3** | 1.12× | 0/3 |
| win_img0/nv12 | **2081 / 2477 / 2501** | **3/3** | 1.29× | 0/3 |
| photo/nv12 | 4473 / 3351 / 4426 | 3/3 | 1.33× | 3/3 |
| photo/i420 | 3957 / 4514 / 4220 | 3/3 | 1.40× | 3/3 |

这两张图片均为 3840×2400，2,000 MP/s 对应 4.608 ms/帧。[低负载记录](../research/qoi-next/isa-opt/results/quiet_summary.csv)中，上表三个真实场景的 P95 耗时依次有 1/3、0/3、1/3 轮不超过 4.608 ms。三轮中位数均达标，尾延迟仍有波动。末列取 `opt_avx2` 行的 `baseline_mpps_per_round`，单独运行的 `base_sse2` 在两个 photo 场景分别为 1/3、2/3。

- **instr/B（稳定计数）**：opt_avx2 vs base：win28/nv12 2.742→**1.929（0.703×，−29.7%）**；photo 2.585→**1.840（0.712×）**；win28/i420 2.651→**1.893（0.714×）**；win0 3.023→**2.083（0.689×）**。仅 flags：-mssse3 基本不变；-mavx2 2.406（0.88×）；opt_sse2 2.384；opt_ssse3 2.227。
- **branch-miss/B 全变体不变**（win28 0.0204≈282k misses/帧、win0 0.0140、photo 0.0036）；d1/d2 未降。仍是主要剩余瓶颈（约 win28 硬件 cycles 的 20–30%）。
- **安静窗口对照**：opt_avx2_nt 2/3（win28 nv12）、3/3（win28 i420）、2/3（win0）；nt_all 2/3、2/3、3/3；opt_ssse3 1/3、2/3、2/3；mavx2_flags 1/3、1/3、1/3；base 0/3、0/3、0/3（base R4/R5 受残余负载拖慢，但 paired self ratio 1.00/0.99/0.94）。**opt_avx2 是唯一三个真实 4K 场景均 3/3 的统一变体**。
- **正式高负载轮（loadavg 4.51–5.72）**：opt_avx2 配对加速 win28/nv12 1.24/1.29/1.14、i420 1.19/1.11/1.19、win0 1.33/1.21/1.28，但绝对 MP/s 0/3、0/3、0/3（1688–1887、1776–1887、1852–1864）；opt_avx2_nt 在 win0 2191/2390/2016（3/3）。**只能表述为低负载/低并发窗口稳定 ≥2G（余量最低 +3.7%~+9.4%），高并发不保证。**
- **AArch64**：`aarch64-linux-gnu-g++ 16.2.0 -O2 -mcpu=cortex-a76 -static` + `QEMU_CPU=cortex-a76`：最小驱动 8,054 checks/0（720 帧、1,440 解码、853 错误）；完整套件 33,245/0（102,376 前缀 accepted=0、50,515 变异 parity 0）。ARM 走标量 `QNL_HAVE_SSE2=0`，无 NEON，仅功能正确性，不用于性能/周期结论。
- **局限**：未锁频、WSL2 虚拟化计数；安静窗口仍有约 0.6–1.0 残余负载；仅 3 轮；仅 `{2,4,5}` SIMD 解码，不含编码/字典/alpha/多 Slice/GPU；未测 Clang/其它 GCC/AArch64 实机。NT 阈值 8 MiB 经验值。

## 6. 第三至第五轮审阅意见

**保留 alpha，先验证一套完整实现。** 第三轮确认固定 `photo/nv12` 上 `{2,4,5}` 可以同时达到 6.9324 bpp 和三轮中位数 ≥2G，[第四轮](qoi-next-validation-4.md#L34)复测支持这一结论。第五轮分别验证了几何、alpha、字典和 ISA。下一轮按[第六轮验证计划](../research/qoi-next/PLAN.md#第六轮验证)收敛，暂缓增加新的编码模式。

### 6.1 集成与互操作

- **alpha 是格式要求**。帧可不带 A，编解码器须支持全分辨率 A，并逐样本还原透明区域的颜色和 A。保留 RGBA32、YUVA420P、NV12A。YUVA 主对照用原版 QOY 四通道，内部增量另列，见 §3。
- **集成性能待测**。[isa-opt](../research/qoi-next/isa-opt/qn_isa_decode.hpp#L893) 的 420 快路径要求宽度为 32 的倍数且高度为偶数。[geometry](../research/qoi-next/geometry/qn_geom_decode.hpp#L878) 独立测了 6 个奇尺寸项。将两者与 alpha、无字典编码器放进同一构建，用两个已测 4K 输入、6 个奇尺寸项及 1200×800 的 `syn_chart_vector` 检查回退，再跑全语料。§5 的 3/3 仅适用于原 AVX2 构建和低负载中位数。
- **统一 flags**。[dict-tiers](../research/qoi-next/dict-tiers/qn_dt_decode.hpp#L136) 的 `{2,4,5}` 与 [tiers-fast](../research/qoi-next/tiers-fast/qn_tier_decode.hpp#L86) 的完整档位共用 `0x404/0x405/0x406`。前者不接受 DIFF3/6，现有互解证据只有一个方向。[lean-alpha](../research/qoi-next/alpha/qn_alpha_decode.hpp#L170) 的 `{2,4}` 和 `{2,4,5}` 分别为 `0x5C04`、`0xDC04`。统一版本和标志定义后，以不修改帧头的双向互解验收，加入 DIFF3/6 和禁用标签反例。

### 6.2 优先复测无字典编码器

同为 `{2,4,5}`、LEFT、无字典，下表对照[第四轮 lean-hot](../research/qoi-next/lean-hot/results/encode_summary.csv)与[第五轮 dict-tiers none](../research/qoi-next/dict-tiers/results/key_compare_quiet.csv)。两轮输出字节数相同，实验标志不同。

| NV12 输入 | 码流 B | 第四轮 instr/B | 第五轮 instr/B | 降幅 |
|---|---:|---:|---:|---:|
| photo | 908,650 | 3.876 | 3.756 | 3% |
| win_img28 | 6,057,162 | 6.763 | 3.455 | 49% |
| win_img0 | 4,456,446 | 9.692 | 3.111 | 68% |

第四轮 `win_img0` 的 LZ4 为 8.917 instr/B，当时只差指令数一项。第五轮缺少同轮 LZ4，尚不能判定通过。先用 `dict-tiers none` 集成编码，配对测耗时、指令数和字节数。FIFO h256x2 在合成 UI 上省字节，真实 4K 仅省 1.2%–2.2% 且降速，保留为对照，待真实 UI 验证后再决定是否引入内容选择。

### 6.3 共享标签先试取消混合组头

[第四轮实现](../research/qoi-next/shared-hybrid/qn_hybrid_encode.hpp#L203)为每个混合组多写 1 B。建议只在完整 32×2 扫描组的首块位置识别一个新的保留标签，表示六块全为 DIFF4。普通首标签直接解第一块，其余五块照常读取。混合组和不完整组均不写组头。原组头与普通标签[取值重叠](../research/qoi-next/shared-hybrid/qn_hybrid_decode.hpp#L26)，新语法需独立标识。全 RAW 组另做对照。

| NV12 输入 | base245 实测 bpp | shared245 实测 bpp | 取消混合组头估算 bpp |
|---|---:|---:|---:|
| photo | 6.9324 | 6.4914 | 6.4608 |
| UI | 2.2191 | 2.3441 | 2.2191 |
| gradient | 2.9619 | 3.0869 | 2.9619 |
| win_img28 | 5.2580 | 5.3775 | 5.2534 |

按[分组记录](../research/qoi-next/shared-hybrid/results/streams.csv)，固定 32 B 帧头、分组和逐块选档，只共享 DIFF4 时，估算字节数为 `base245_bytes − 5 × 全 DIFF4 组数`，等于 `shared245_bytes − 混合组数`。photo 可减至 846,825 B，win_img28 比逐块少 5,215 B。在这些条件下无需预判帧内容即可避免混合组膨胀。分支、暂存和 AVX2 吞吐仍待实测。

## 7. 证据与复跑

- [PLAN.md](../research/qoi-next/PLAN.md)、[research/qoi-next/README.md](../research/qoi-next/README.md)
- corpus-hot：[REPORT.md](../research/qoi-next/corpus-hot/REPORT.md)、`run_all.sh`、`quiet_retest.sh`、`results/`（summary、quiet_*、hot_vs_cold）
- geometry：[REPORT.md](../research/qoi-next/geometry/REPORT.md)、`run_all.sh`、`results/`（round、test_summary、quick420）
- alpha：[REPORT.md](../research/qoi-next/alpha/REPORT.md)、`run_all.sh`、`results/`（summary、verification、ref_check_*、alpha_cost）
- dict-tiers：[REPORT.md](../research/qoi-next/dict-tiers/REPORT.md)、`run_all.sh`、`results/`（test.log、SUMMARY、key_compare、round/quiet JSON）
- isa-opt：[REPORT.md](../research/qoi-next/isa-opt/REPORT.md)、`run_tests.sh`、`run_bench.sh`、`arm64/`、`results/`（round_summary、quiet_summary、TABLES/quiet_TABLES）
- 前四轮：[qoi-next-evaluation.md](qoi-next-evaluation.md)、[qoi-next-validation-2.md](qoi-next-validation-2.md)、[qoi-next-validation-3.md](qoi-next-validation-3.md)、[qoi-next-validation-4.md](qoi-next-validation-4.md)
