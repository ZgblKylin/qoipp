# QOI Next 第五轮验证：语料热路径、任意几何、alpha 覆盖、字典集成与 ISA 性能

本报告承接 [qoi-next-validation-4.md](qoi-next-validation-4.md)、[PLAN.md](../research/qoi-next/PLAN.md) 与第四轮建议：用 lean-hot `{2,4,5}` 在 37 项扩展语料上复测，补齐任意宽高 420 几何与 alpha（RGBA32/YUVA420P/NV12A）覆盖，把严格单遍 FIFO/direct-fast 与 `{2,4,5}` 集成，并验证 x86 AVX2/SSSE3 与 AArch64 功能。详细报告见 [corpus-hot/REPORT.md](../research/qoi-next/corpus-hot/REPORT.md)、[geometry/REPORT.md](../research/qoi-next/geometry/REPORT.md)、[alpha/REPORT.md](../research/qoi-next/alpha/REPORT.md)、[dict-tiers/REPORT.md](../research/qoi-next/dict-tiers/REPORT.md)、[isa-opt/REPORT.md](../research/qoi-next/isa-opt/REPORT.md)。

## 结论摘要

- **lean-hot 合并确实改善扩展语料，但真实 4K 仍处边缘**：低负载复测（loadavg 1.42–1.75，非严格独占）下，`{2,4,5}` 全不透明加权热解码 824 / 808 / 828 MP/s，较同轮 cold 1.137/1.138/1.148×、较旧 cold 1.054/1.081/1.088×；分布局较 cold：RGB24 1.103–1.122×、I420 1.198–1.224×、NV12 1.131–1.152×。4K 快路径 10 项 I420 2051 / 1990 / 2022 MP/s（R2 1990 略低于 2G），NV12 1930 / 1877 / 1889；13 个真实 4K I420 项加权 1304 / 1282 / 1321。`{2,4,5}` 仅 3 条真实 4K I420 流三轮全 ≥2G（paper_pink、paper_pale_blue、bloom_bright_uhd），另有 flat_blue 与合成 UI 等合计 11 条流三轮全 ≥2G（均 <6 bpp）；对照 `{2,4}` 有 17 条全 ≥2G 且 4K 更快，但 bpp 更高。
- **扩展语料证实 `{2,4,5}` 省字节但不改善严格判据**：与第四轮相同，`{2,4,5}` 在 63/66 条流省字节、0 回退（总省 12,367,464 B = 2,061,244 T5×6 B）；全不透明加权 bpp RGB24 9.0768→8.7025（−4.12%）、I420/NV12 3.6940→3.5596（−3.64%）。静默判据（6–7 bpp 且三轮 ≥2G）仍 0/66，两策略都不满足；但 44 条 I420/NV12 流全部 <6 bpp（压缩优于目标带，不是回退），11 条全 ≥2G 的流也全 <6 bpp。`{2,4,5}` 相对 `{2,4}` 的中位速度比 0.9088（正式）/约 0.9（quiet），多档位代价未消；**4K 真实速度仍需 ISA 专用实现**。
- **任意宽高 420 SIMD 快路径完成，奇尺寸提升 2.5–5.6×**：新增内部完整组 + 末条带 tail group + 奇数末单行 SIMD 路径，旧 `W%32==0 && H偶` 路径原样保留并 `QN_GEOM_FORCE_GENERAL` 对照。三套构建（默认 SIMD、仅标量、强制通用）各 **645,627 checks / 0 failures**；130,717 严格前缀、1,133 禁用/未知 tag 变异、3,360 穷举小几何全过。6 个奇尺寸语料项×2 布局×2 策略共 24 组高负载三轮：加速 **2.54–5.63×（中位 4.54×）**，24/24 三轮均 >1；before 0.264–1.467 G → after **1.343–3.847 G**；P95 中位 15.69→4.34 ms；instr/B 中位 12.88→2.26（约 5.5× 降）；与同内容裁切偶数对照 after/ctrl **0.912–1.160（中位 1.017）**，旧偶数路径无回退（1.00–1.03×）。剩余：4K odd 约 1.65–2.81 G（与偶数 4K 同档），6400×4000 1.62–1.90 G；奇数短尾仍有 ≤9% 差距。
- **alpha 覆盖补齐且与 prototype 互操作通过；但透明 UI 不是块模式强项**：RGBA32 / YUVA420P / NV12A、alpha=1、`{2,4}`/`{2,4,5}` 等已实现，**93,954 checks / 0 failures**（SIMD 与仅标量均同）；prototype `{2,4}` payload **522/522 逐字节相同**（仅实验 flags 不同），独立 Python 参考核验 `{2,4,5}` **222/222**。15 项透明语料：RGBA32 `{2,4}`→`{2,4,5}` **5.308→5.213 bpp**，QOI RGBA 3.267 bpp，比值 1.63→**1.60×**（逐项中位 4.50×）；仅连续 alpha 的 ramp/radial 块胜（0.73×/0.57×），13/15 项 QOI 更小。alpha 纯成本 **+1.145 bpp**（RGBA32 相对 RGB-only +28.1%；YUVA420P 相对 I420 +48.6%）；YUVA 解码约 **0.70×** 同 YUV（alpha ≈ +30% 代价），RGBA32 1.15–1.37 G、YUVA420P 1.10–1.53 G（并发 loadavg 5.1–5.3）。透明图标/UI 若要竞争需 QOI 兼容像素模式或内容适用开关；YUVA420P 当前是可用实验基线（3.50 bpp，约为无 alpha QOY 的 3.66×）。
- **严格单遍字典 + `{2,4,5}` 集成成功；字典选择按内容明确**：`dict_tiers` **29,632 checks / 0**，`{2,4,5}` 的 none/FNV/FIFO/direct-fast 与 DIFF5 单遍互通、无乐观省略、trace 全过；`{2,4}` 与 dict-opt 参考逐字节同。低争用复测（loadavg 4.0–4.6）：photo 6.9324 bpp（全部字典命中 0，none 编解码最快）、noise 12.7502（none）；**UI FIFO h256x2 0.7538 bpp、解码 5881 MP/s、编码 4852**（none 2.2191 bpp、direct-fast 0.9392、FNV 0.9538）；真实 win_img28 h256x2 5.1953 bpp vs none 5.2580（−1.19%）/direct-fast 5.2007，win_img0 3.7854 vs none 3.8684（−2.15%）。但真实 4K h256x2 解码仅为 none 的 0.873/0.937/0.731×（win28 nv12/i420、win0），仍快于 direct-fast 1.12–1.15×、FNV 1.75–1.94× → **速度优先真实 4K 用 none；需要省 1.2–2.2% 字节用 h256x2；UI 重复密集用 FIFO h256x2；photo/noise 用 none；direct-fast 仅无状态直接映射；FNV 淘汰**。`{2,4,5}` 对 `{2,4}` 的代价：I420/NV12 instr +5–24%（解码）/ +5–31%（编码）；UI 即使 FIFO h256x2，`{2,4,5}` 仅省 60 B（−0.06%）但解码 instr +9.0%，需内容/模式选择。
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
| 全不透明全轮≥2G | 11 条（3 条真实 4K I420、flat_blue I420/NV12、3 合成 UI×I420/NV12）；{2,4} 为 17 条 | {2,4,5} 全轮≥2G 的流仍全部 <6 bpp；严格判据 0/66；带内仅 2 条 RGB24（glow_purple/pale_blue ~0.5–0.6G） |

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

- **正确性**：默认 SIMD 与仅标量均 **93,954 checks / 0 failures**；6 layouts×5 policies×24 尺寸（1×1…280×175）×3 图案；12,774 严格前缀全拒；1,314 单 bit 变异标量=SIMD；alpha=0 编码与 lean-hot 逐字节同 1,170 例。**prototype（未改 C99）`{2,4}`：payload 522/522 逐字节相同**（含 15 alpha 项×3 alpha 布局）；仅 flags 不同（proto 0x0004 vs lean-alpha 0x5C04/0x5C0D），补丁 flags 后整流逐字节相同 522/522，双向可解。`{2,4,5}` 由独立纯 Python 参考核验 222/222（132 矩阵 + 90 语料流），encode/decode 全等。
- **码率（15 alpha 项，6,839,496 px；2 real_system_asset 8 + synthetic 7）**：RGBA32 `{2,4}`→`{2,4,5}` **5.308→5.213 bpp**；QOI RGBA32 3.267 bpp → 加权 **1.60×**（2_4 1.63×），逐项中位 4.50×；真实资产组 2.91×、合成组 1.11×。仅 `syn_alpha_radial` 0.57×、`syn_alpha_ramp` 0.73× 块胜；其余 13/15 QOI 更小（flat_semitransparent 0.13 vs 4.00、sprite_flat 0.65 vs 10.00、icon_ribbon 1.02 vs 6.02）。
- **alpha 纯成本**：同数据 RGB-only 对照（alpha=0）4.069 vs RGBA32 5.213 → **+1.145 bpp（+28.1%）**；I420 2.357 vs YUVA420P 3.502 → 同样 **+1.145 bpp（+48.6%）**；逐项 0.500–4.559 bpp；A 占 alpha 流约 22%（RGBA32）/33%（YUVA）。`{2,4,5}` 在 alpha 流仅省 1.785%（RGBA32，80,988 B，T5=13,498）/0.898%（YUVA/NV12A，27,138 B，T5=4,523），全部 `saved==6×T5`。
- **YUVA 对 QOY**：QOY 只有 flattened I420 且无 alpha（0.956 bpp），仅下界参照：i420 alpha=0 2.357 bpp（2.47×）、YUVA420P 3.502 bpp（**3.66×** 加权，逐项中位 4.90×）；非等价 alpha 对比。
- **解码（CPU3，25×3 轮，loadavg 5.13–5.25 并发）**：YUVA420P `{2,4}`/`{2,4,5}` 加权 1.53/1.20、1.45/1.49、1.39/1.10 G；同 YUV I420 为 2.11/2.20/1.77 与 1.71/2.12/1.53 G → **alpha/I420 约 0.70/0.70/0.72（alpha ≈ +30% 解码代价）**；NV12A/NV12 0.56/1.01/0.69（噪声大）；RGBA32 1.34/1.36/1.15（2_4）、1.37/1.33/1.22 G（2_4_5）。RGBA32 比 RGB24 对照快 1.50–1.79× 是 SSE2 4 通道 vs 32-bit 打包 3 通道的实现不对称，**不代表 alpha 免费**；干净代价看 YUVA/I420。P95：splash RGBA 2.03–3.20 ms、YUVA 3.10–3.66 ms；小图 4–6 µs。
- **适用性结论**：块 alpha 仅适合连续 alpha（ramp/radial）及 YUV+alpha 视频基线；**透明 UI/图标/稀疏 alpha 不应作为块模式默认**（13/15 项 QOI 更小）。若保留 QOI 兼容像素模式/帧级模式，透明图标/文字走像素模式；YUVA 只是功能完整实验基线，alpha 约 +30% 解码代价且 3.66× QOY。

## 4. 字典与 `{2,4,5}` 集成（dict-tiers）

见 [dict-tiers/REPORT.md](../research/qoi-next/dict-tiers/REPORT.md)。从 dict-opt 扩展 DIFF5（0x07/10B，flags bit10=0x400）到 `{2,4,5}`；保留 `{2,4}` flags 4/5/6/0x805；`{2,4,5}` none/FNV/FIFO/direct-fast flags 1028/1029/1030/0xC05；DIFF5 payload 与 lean-hot 逐字节同（仅头 flags 差）；`{2,4}` 与 dict-opt 参考编码器逐字节同；严格单遍无乐观省略、头 total_tags 预写无回填。

- **验证**：**29,632 checks / 0 failures**；90 帧×2 策略×4 模式×4 FIFO 查找，标量/SWAR/SIMD 三路；33,346 严格前缀全拒（prefix parity 0）；5,176 单字节异或 fuzz（4,580 合法）SIMD/scalar parity 0；32 组 decoder trace + 44 组 encoder trace（tags=满块、无重叠、字典写=durable 块、头不回填）；prototype/qnsp 解 `{2,4}` none/FNV/FIFO；`{2,4,5}` none/FNV/FIFO 可被 tiers-fast 三解包解码。
- **码率（`{2,4,5}`，低争用复测 loadavg 4.0–4.6）**：photo 908,650 B **6.9324 bpp**（相对 `{2,4}` −25,662 B，−2.75%）；noise 12.7502（0）；UI **FIFO h256x2 0.7538 bpp**（相对 `{2,4}` −60 B，DIFF5 仅 10 块）、none 2.2191、direct-fast 0.9392、FNV 0.9538；win_img28 h256x2 **5.1953** vs none 5.2580（−1.19%）/direct-fast 5.2007 / 相对 `{2,4}` −3.72%；win_img0 h256x2 **3.7854** vs none 3.8684（−2.15%）/direct-fast 3.7882 / 相对 `{2,4}` −3.01%。
- **速度**（同轮，低争用复测）：photo/nv12 none 解码 2485 vs h256x2 1983、direct-fast 1645；编码 none 1986 vs h256x2 903、direct-fast 1103；noise none 解码 3740 vs h256x2 3330、direct-fast 2130 — **photo/noise 全部 INDEX=0，码流与 none 同；应关字典**。UI：h256x2 解码 5881、instr 1.22、P95 273 µs；编码 4852、instr 1.44；none 解码 4875、instr1.39；direct-fast 解码 6111、instr1.29，编码 4766；FNV 5176、编码 3744；linear 编码 2540（x2 为 1.91×）— **UI 用 h256x2 明确优于 none/direct**。真实 4K：h256x2 解码 win28 nv12/i420 1397.8/1500.0、win0 1297.7 = none 的 0.873/0.937/0.731×，但为 direct-fast 的 1.121/1.149/1.058×、FNV 的 1.75–1.94×；h256x2 编码 744/876/795 = direct-fast 0.815/0.904/0.839×。**真实 4K 速度优先用 none；省 1.2–2.2% 字节用 h256x2；direct-fast 仅在必须无状态直接映射时；FNV 淘汰。**
- **FIFO 编码查找优化**（来自 dict-opt，集成后保持）：h128/h256 编码为 direct-fast 的 0.88–1.13×、h256x2 0.81–1.02×；相对 FNV 1.19–2.14×；相对线性 1.9–7.1×。优化后 FIFO 编码能耗可接受。
- **`{2,4,5}` vs `{2,4}` 代价**：解码 instr +5–24%、编码 instr +5–31%（photo/UI none 约 +23–31%）；换 photo −2.75%、真实 −3.67~3.72%、win0 −2.95~3.01%、UI none −4.08%；而 UI FIFO h256x2 仅 −0.06% bpp 但解码 instr +9.0%、编码 instr +4.7% → **若帧以 UI/重复为主，可考虑 `{2,4}`+FIFO h256x2**，节省多档位代价；若帧是 photo/混合则 `{2,4,5}`。需帧级或模式选择。

## 5. x86 ISA 与 AArch64（isa-opt）

见 [isa-opt/REPORT.md](../research/qoi-next/isa-opt/REPORT.md)。同一 lean-hot 基线上做 10 变体：base_sse2、opt_sse2（constexpr LUT+按组 tags）、opt_ssse3（+pshufb bcast_last）、opt_avx2、opt_avx2_d1（重排）、d2（switch 表）、opt_avx2_nt（≥8MiB non-temporal store）、nt_all、mavx2_flags、mssse3_flags。仅测 `{2,4,5}` SIMD 解码；x86 7 套全 33,250 checks/0（4,920 原版对照 0）；AArch64 33,245/0。

### 5.1 低负载复测（loadavg 2.15→1.62；6 变体×25 样本×3 轮；CPU5）

| 场景 | opt_avx2 各轮 MP/s | ≥2G | 同轮配对加速中位 | 对照 base_sse2 ≥2G |
|---|---:|---:|---:|---:|
| win_img28/nv12 | **2187 / 2195 / 2358** | **3/3** | 1.26× | 0/3 |
| win_img28/i420 | **2073 / 2240 / 2106** | **3/3** | 1.12× | 0/3 |
| win_img0/nv12 | **2081 / 2477 / 2501** | **3/3** | 1.29× | 0/3 |
| photo/nv12 | 4473 / 3351 / 4426 | 3/3 | 1.33× | 3/3 |
| photo/i420 | 3957 / 4514 / 4220 | 3/3 | 1.40× | 3/3 |

- **instr/B（稳定计数）**：opt_avx2 vs base：win28/nv12 2.742→**1.929（0.703×，−29.7%）**；photo 2.585→**1.840（0.712×）**；win28/i420 2.651→**1.893（0.714×）**；win0 3.023→**2.083（0.689×）**。仅 flags：-mssse3 基本不变；-mavx2 2.406（0.88×）；opt_sse2 2.384；opt_ssse3 2.227。
- **branch-miss/B 全变体不变**（win28 0.0204≈282k misses/帧、win0 0.0140、photo 0.0036）；d1/d2 未降。仍是主要剩余瓶颈（约 win28 硬件 cycles 的 20–30%）。
- **安静窗口对照**：opt_avx2_nt 2/3（win28 nv12）、3/3（win28 i420）、2/3（win0）；nt_all 2/3、2/3、3/3；opt_ssse3 1/3、2/3、2/3；mavx2_flags 1/3、1/3、1/3；base 0/3、0/3、0/3（base R4/R5 受残余负载拖慢，但 paired self ratio 1.00/0.99/0.94）。**opt_avx2 是唯一三个真实 4K 场景均 3/3 的统一变体**。
- **正式高负载轮（loadavg 4.51–5.72）**：opt_avx2 配对加速 win28/nv12 1.24/1.29/1.14、i420 1.19/1.11/1.19、win0 1.33/1.21/1.28，但绝对 MP/s 0/3、0/3、0/3（1688–1887、1776–1887、1852–1864）；opt_avx2_nt 在 win0 2191/2390/2016（3/3）。**只能表述为低负载/低并发窗口稳定 ≥2G（余量最低 +3.7%~+9.4%），高并发不保证。**
- **AArch64**：`aarch64-linux-gnu-g++ 16.2.0 -O2 -mcpu=cortex-a76 -static` + `QEMU_CPU=cortex-a76`：最小驱动 8,054 checks/0（720 帧、1,440 解码、853 错误）；完整套件 33,245/0（102,376 前缀 accepted=0、50,515 变异 parity 0）。ARM 走标量 `QNL_HAVE_SSE2=0`，无 NEON，仅功能正确性，不用于性能/周期结论。
- **局限**：未锁频、WSL2 虚拟化计数；安静窗口仍有约 0.6–1.0 残余负载；仅 3 轮；仅 `{2,4,5}` SIMD 解码，不含编码/字典/alpha/多 Slice/GPU；未测 Clang/其它 GCC/AArch64 实机。NT 阈值 8 MiB 经验值。

## 6. 收敛后的候选栈与下一步

1. **性能候选栈**：`{2,4,5}` + lean-hot 内联 + 任意几何快路径 + `opt_avx2` 解码（constexpr LUT/组级 tags/pshufb bcast_last/VEX）。它已在 photo/UI/gradient/noise 与真实 4K 低负载窗口均达 ≥2G，4K 三个场景 3/3；但只对 x86 AVX2 + 低并发成立，ARM/高并发仍需 NEON/优化。`{2,4,5}` 仍比 `{2,4}` 慢约 9%，UI FIFO 模式 `{2,4}` 可能更划算，需模式/帧级选择。
2. **几何与 alpha 集成**：geometry 的任意 420 路径应并入候选（修复 7 个非快路径项，奇尺寸 2.5–5.6×）；alpha 支持可作为可选布局（RGBA32/YUVA420P/NV12A）；但透明 UI 应走 QOI 像素模式/内容开关，不建议作为块默认。后续测试需证明 geometry+AVX2+alpha+dict 组合无交互回退。
3. **字典规则**：photo/noise/真实 4K 速度优先用 none；UI/重复密集用 FIFO h256x2（编码查找哈希桶、严格单遍）；真实 4K 需要省字节可选 h256x2（−1.2–2.2% bpp，但解码慢 7–27%）；direct-fast 仅无状态映射备选；FNV 淘汰。UI+`{2,4}` FIFO h256x2 与 photo/混合+`{2,4,5}` 的帧级选择器是下一步工程化重点。
4. **共享标签 shared245 仍待决策**：第四轮 shared245 6.4914 bpp + 3/3≥2G（loadavg 3.1），但仅 DIFF4 密集内容，UI/gradient/真实 +0.12–0.125 bpp；本轮未将其与 hotpath/geometry/AVX2 组合。若纳入需帧级模式标志、单遍选择策略、并与新候选同机静默复测；否则保留为研究分支。
5. **规范/参考实现预算**：本轮新增了任意几何、alpha 10 块/组、字典 hash 规则、DIFF5 等；写最小 C99 参考实现和两页规范前，需按选定特性栈重新统计行数，并决定 alpha/字典/多 Slice 的规范优先级。当前仍没有独立第二实现做互操作验收（prototype 仅覆盖 baseline `{2,4}` alpha=0/1 的 payload，flags 实验位不同）。
6. **语料与硬件缺口**：仍无真实桌面 UI 截图、视频帧、实拍人像；alpha 语料 YUVA 为构造帧（flattened YUV + A），非真实采集；AArch64 只有 QEMU 标量正确性、无 NEON/实机性能；CUDA 仍只 baseline/无新数据。下一步需要真实 UI/视频/人像/透明采集 + 真实推理模型，再谈端到端。

## 7. 证据与复跑

- [PLAN.md](../research/qoi-next/PLAN.md)、[research/qoi-next/README.md](../research/qoi-next/README.md)
- corpus-hot：[REPORT.md](../research/qoi-next/corpus-hot/REPORT.md)、`run_all.sh`、`quiet_retest.sh`、`results/`（summary、quiet_*、hot_vs_cold）
- geometry：[REPORT.md](../research/qoi-next/geometry/REPORT.md)、`run_all.sh`、`results/`（round、test_summary、quick420）
- alpha：[REPORT.md](../research/qoi-next/alpha/REPORT.md)、`run_all.sh`、`results/`（summary、verification、ref_check_*、alpha_cost）
- dict-tiers：[REPORT.md](../research/qoi-next/dict-tiers/REPORT.md)、`run_all.sh`、`results/`（test.log、SUMMARY、key_compare、round/quiet JSON）
- isa-opt：[REPORT.md](../research/qoi-next/isa-opt/REPORT.md)、`run_tests.sh`、`run_bench.sh`、`arm64/`、`results/`（round_summary、quiet_summary、TABLES/quiet_TABLES）
- 前四轮：[qoi-next-evaluation.md](qoi-next-evaluation.md)、[qoi-next-validation-2.md](qoi-next-validation-2.md)、[qoi-next-validation-3.md](qoi-next-validation-3.md)、[qoi-next-validation-4.md](qoi-next-validation-4.md)
