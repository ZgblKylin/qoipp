# QOI Next 第六轮验证：canonical 格式、集成回归、headerless 共享标签、编码器、QOY 四通道与真实素材

本报告按用户审阅后的 [第六轮验证计划](../research/qoi-next/PLAN.md#第六轮验证) 执行，承接 [qoi-next-validation-5.md](qoi-next-validation-5.md)。详细报告见 [integrate-core/REPORT.md](../research/qoi-next/integrate-core/REPORT.md)、[integrate-alpha/REPORT.md](../research/qoi-next/integrate-alpha/REPORT.md)、[headerless/REPORT.md](../research/qoi-next/headerless/REPORT.md)、[encoder-bench/REPORT.md](../research/qoi-next/encoder-bench/REPORT.md)、[qoy4-bench/REPORT.md](../research/qoi-next/qoy4-bench/REPORT.md)、[realset/REPORT.md](../research/qoi-next/realset/REPORT.md)。

## 结论摘要

> **用户复核后的首要约束（2026-12-26）：完整码流尺寸必须严格小于上游 QOI/QOY；第六轮真实集 0/196 条流更小（196/196 全更大），当前未通过。详见 §0 与 §7、PLAN「第七轮重点」。**

- **canonical 格式落地，flags 冲突已消除**：`integrate-core` 定义 `QNXC` + version1 头，flags `bit31=canonical`、`bits0..4=tier_mask`（合法仅 `0x05/0x07/0x0D/0x0F/0x1F`），dict/alpha_coding/shared/slice 位保留必须 0；合法 flags 仅 `0x80000005/0D/0F/1F`。旧 `QNXT` 返回 `DEC_ERR_LEGACY(12)`，旧 flags（4/5/6、0x404–0x406、0x805、0x5C04、0xDC04 等）在 `QNXC` 下返回 `FORMAT`，不猜测映射。四套构建（AVX2/标量/强制通用/NT）各 **1,254,636 checks / 0 failures**；完整档位 DIFF3/5/6 不可冒充精简档、legacy/header/tag/截断/容量全部覆盖。
- **集成 geometry + AVX2 对非快路径收益巨大，但偶数快路径仍有未解决回退**：奇数 6 项+`syn_chart_vector` 相比 `opt_avx2`（无几何）加速 **3.294–7.018×**，相比 `geometry`（无 AVX2）1.086–1.317×；odd 20/36 轮 ≥2G、syn_chart 6/6。**但偶数 1024²/真实 4K 的 instr/B 与 opt_avx2 完全相同（0.999–1.001×），配对吞吐中位只有 0.961（gen1024）/0.945（real4k）；真正空闲窗口复测仍为 0.951 / 0.957，部分 NV12/UI 场景低至 0.89–0.93×**。判断为合并后解码函数增大导致的代码布局/取指效应，指令/分支计数相同，`-falign-*` 对照未消除。**这阻止把集成构建直接定为候选：应把偶数快路径拆回独立 noinline 函数/翻译单元，保留 opt_avx2 的原始布局。**
- **alpha 集成正确性完成；性能数据需在修复 canonical 头校验后重跑**：`integrate-alpha` 与 `integrate-core` canonical 互通（117 条 alpha=0 整流逐字节相同、互解；alpha=1 头由 core 按预期拒绝/UNSUPPORTED）；默认/标量/强制通用各 **283,134 checks / 0**；alpha 旧 payload 1668/1668、geometry 旧 834/834、prototype `{2,4}` 90/90、独立 Python 282/282、core 互解 1,242/0；71,316 严格前缀/134,548 解码、2,306 变异、156 legacy flags 全过。性能发现：`qncanon::parse_header` 每次重算 O(组数) 的 `expected_full_tags`，使旧构建 420 路径 instr +8–11%、吞吐 −3–17%（RGBA32 无此路径持平）；`integrate-core` 已于 03:35 改为 O(1)，旧 alpha bench 仍用旧头编译。修复后微测 photo 1024² 4,197,041 instr vs geometry 4,197,316（≈持平）。**结论：当前 alpha bench 的 420 项数字是旧头开销，不可当集成回退；需重建重跑三轮。alpha 码率/alpha 布局相对旧实现的改善仍成立（YUVA {2,4,5} 1039 vs 旧 780 MP/s、NV12A 1111 vs 755）。**
- **headerless 共享标签解决码率回退，但解码并非无代价**：只保留组首标签 `0x10`（六块全 DIFF4，后随 48B）与可选 `0x11`（六块全 RAW，后随 96B）；混合/不完整组零开销，普通首标签照古。**114,852 checks / 0**（标量 114,849/0）。字节：photo 908,650→**846,825 B = 6.4608 bpp**（比旧 shared245 少 4,019 B）；UI 2.2191、gradient 2.9619 回到 base245（旧 shared 的 +0.125 bpp 回退消失）；win28 6,057,162→6,051,947（5.2534 bpp）；noise hl245raw 1,589,280（12.1252）。**干净低负载复测**（loadavg 0.72→0.78 / 0.72→0.87 / 0.80→1.23，CPU2，无其他计算进程；前两次被外部掉速的尝试作废归档）：photo/nv12 hl245 **2535.8 / 2614.9 / 2359.5 MP/s**（中位 2535.8、P95 613.7 µs、instr 2.657）→ **三轮均 ≥2G、6.4608 bpp 达标**；base245 2332.8 / 2346.3 / 2334.3（3/3）；photo/i420 hl245 2180.0 / 2620.1 / 2423.9（3/3）、base 2336.9 / 2497.2 / 2088.8（3/3）。hl245/base245 解码吞吐比：photo/nv12 **1.086×**、i420 1.037×、ui 1.027×、noise 1.078×；**gradient 0.846×、win28 nv12 0.956×、i420 0.947× 仍回退**；相对旧 shared245 为 0.969/0.984/0.964/1.019/1.013/0.983/0.963。`hl245raw` 对 noise 4535.4/4475.4/4727.6 MP/s（instr 1.035、P95 345 µs）。编码 hl245 在 photo/nv12、photo/i420、win28 均 3/3 轮耗时/instr/字节低于同轮 LZ4；ui/gradient/noise 0/3。**字节严格不差；photo 在干净条件下同时达成 6.46 bpp 与 3/3 ≥2G，但 gradient/win28 解码仍慢 4–15%，需内容筛选或优化，暂不能无条件默认。**
- **编码器同轮验证：`dict-tiers none` 让 `win_img0` 三项全过**：80 场景 1,292 checks/0；116/116 对 payload 逐字节同、总字节同、仅 flags 1B 不同；32,700 计时样本全过。`win_img0/nv12` `{2,4,5}`：4,456,446 B（LZ4 0.9113×）、instr 3.1115（0.3489×）、time 比 0.2525/0.2546/0.2452 → **3/3 全过**；`{2,4}` 亦 3/3；win0/i420 也 3/3。lean-hot 编码器仍 9.6915 instr/B（1.0869× LZ4）→ 0/3，证明跨轮 9.692→3.111 的降幅只有换成 dt-none 编码器才在同轮转为通过。固定真实 6/6 场景三轮全过（dt-none，两策略）；固定生成仅 photo 2/8；语料 22 不透明流：dt-none `{2,4,5}` I420 **11/22**、NV12 **11/22**（`{2,4}` 9/22、11/22）；lean-hot 6/22、5/22；**RGB24 两策略 0/22**（无 dt 编码器，字节加权 1.176× LZ4）。
- **QOY 四通道补测推翻旧 YUVA 对比**：同一份 15 项 Y/U/V/A 样本上，QOY4=qoypp **1.5103 bpp**（1,291,191 B）；候选 YUVA420P `{2,4}`/`{2,4,5}` **3.5340/3.5022 bpp**，是 QOY4 的 **2.340×/2.319×**，QOY4 在 **15/15 项**都更小。QOY 从 3 通道 0.9561 到 4 通道 1.5103，alpha 增量 **+0.5542 bpp**；候选 I420→YUVA 增 **+1.145 bpp**（约 2.07× QOY 的 alpha 增量）。速度：QOY4 core 编码 367.7 / 解码 454.9 MP/s，qoypp 473.6/931.5，候选 YUVA `{2,4,5}` **758.0/1078.8**；候选/QOY4 core = 编码 2.18×、解码 2.31×，对 QOY4 e2e（含布局转换）3.37×/5.16×；qoypp 与 QOY4 码流逐字节相同。RGBA32 对 QOI：候选 bpp 5.308/5.213 vs QOI 3.267（QOI 13/15 更小），但编码 2.79/2.65×、解码 2.96/3.25× 快于 QOI。**结论：YUVA 块路线相对 QOY4 不具码率优势、速度更快；RGBA 块相对 QOI 也不具码率优势、速度更快。**
- **真实测试集建立（仅 ignored bin）**：118 items / 196 raw 文件 / 523,473,704 px / 1.644 GB raw：auto 70 帧（7 相机×10；**仅 cam00/cam01 是 3840×2160，其余 5 台 1920×1536，不是 7 台全 4K**）+ NV12 子集 14；16 个 CUA 窗口（RGB24+I420；7 不透明、9 带 alpha<255 诊断）；16 张游戏（4 来源×4；13 不透明、3 alpha 诊断）；16 张照片（12 组，覆盖全部点名文件夹；，“本机照片”未找到）。匿名化 CSV/报告；原图、来源名只留在 ignored manifest。
- **真实集码率/速度（高并发 loadavg 4.3–9.5，非安静）**：`{2,4,5}` 在 **196/196 流**省字节，总 −70,045,722 B（**−7.27%**）；4K auto I420 6.2488→5.9049（−5.50%）、1920×1536 I420 7.7050→7.0653（−8.30%）；window opaque RGB24 10.385→9.795、I420 4.381→4.110；game RGB24 12.933→12.399；photo RGB24 19.571→17.505（−10.56%）、I420 8.068→7.365。对照：**0/196 条流比 QOI/QOY 小**（auto4K 1.189× QOY、photo RGB241.354× QOI、window RGB241.615× QOI）；比 LZ4 小：auto 84/84、game 13–14/16、photo RGB2414/16、I42016/16，而 **window RGB240/16、I420仅3/16**——真实 UI 正是候选字节不如 LZ4 的区间。解码：4K auto I420 geom 1421 MP/s vs hot 1380、LZ4 1638、QOY 188；**0/4 项≥2G**（高负载）；window opaque I420 **1943 vs hot 676（2.87×）**，4/7≥2G；window alpha_diag I420 2590 vs hot1082（2.39×），7/9≥2G；16 窗口 I420 11/16≥2G；window RGB24 geom≈hot 511–521 vs LZ4 1408–1477、QOI 191–241，0/16≥2G；game/photo I420 1382/1163 vs hot 537/526；4K auto pilot load≈5 时 ~1.95–1.97G 仅线索。**几何路径对非 32 对齐窗口/游戏/photo 提升 2–3×；4K auto 仍未稳定 2G；真实 UI RGB24 仍是短板。**
- **编码 vs LZ4（真实集，{2,4,5}）**：三轮全过 I420 **24/39**、NV12 **13/15**、RGB24 **7/30**；4K auto I420/NV12 各 4/4；photo I420 8/8、RGB24 4/8；window opaque RGB24 0/7、I420 2/7；game opaque RGB24 2/4、I420/NV123/4。编码吞吐（geom）：4K auto I420 616 vs LZ4 350 vs QOY 175；photo I420 569 vs LZ4 291；window opaque I420 980 vs LZ4 629；window RGB24 418 vs LZ4 340。
- **仍未完成/重要缺口**：① 真实 UI 的 FIFO h256x2 未验证——dict-tiers 只有 420 字典，窗口/桌面是 RGB24；需要 RGB24 字典实现后才能测；当前只在 I420 诊断流上跑了无字典。② CUA 窗口中有 9/16 带 alpha<255、游戏 3/16，但 realset 只做扁平化诊断；真正的 RGBA32/YUVA 无损 alpha 未在真实窗口上测（alpha 语料仍是 15 项合成/系统资产）。③ 集成偶数快路径回退未解决（见上）；alpha bench 需重建重跑。④ 4K auto 非安静负载下未稳定 2G；真实桌面/游戏 RGB24 解码仅 ~0.5 G，远低于 2G。⑤ 2-page 规范/C99 参考、NEON 实机、CUDA 尚未开始（见 PLAN P1/P2）。

## 0. 用户复核后的硬性约束（2026-12-26）

> **候选完整码流尺寸必须严格小于上游 QOI/QOY，这是硬性约束。** 如果尺寸不比上游小，引入这些块格式设计只是为了性能，不如继续在上游方案上深挖 SIMD 等优化。

- **判定：未通过。** 真实集 196 条流全部大于对应 QOI/QOY（I420 118/118、NV12 30/30、RGB24 48/48；0 条更小、0 条相等；最小比值 1.065/1.065/1.08，中位 1.16/1.171/1.418，最大 3.408/1.731/5.702）。此前 37 项语料与 alpha 对照同样全部大于上游（YUVA 3.502 vs QOY4 1.510 bpp；RGBA 5.213 vs QOI 3.267 bpp）。
- **含义**：当前块格式原型只能作为研究原型，不能作为格式定稿候选；第六轮的 canonical、headerless、集成、编码器、QOY4、真实集与速度数据保留为证据与实现基础，但在尺寸门通过前不应继续把集成/AVX2/NEON/CUDA/字典等纯性能工作作为主线。
- **后续重点**见本报告 §7 与 [PLAN.md「第七轮重点：码流尺寸硬约束」](../research/qoi-next/PLAN.md#第七轮重点码流尺寸硬约束)：先逐流过尺寸门，再回到压缩算法假设；若一轮有边界实验仍无任何内容/布局稳定严格小于上游，建议停止新块格式、转而优化上游 QOI/QOY/qoypp。

## 1. Canonical 帧头/flags 与 geometry+AVX2 集成（integrate-core）

见 [integrate-core/REPORT.md](../research/qoi-next/integrate-core/REPORT.md)、[CANONICAL_FLAGS.md](../research/qoi-next/integrate-core/CANONICAL_FLAGS.md)。`QNXC` version1，32B 小端头：byte5 layout（0=RGB24,1=I420,2=NV12；alpha=1 用 RGBA32/YUVA420P/NV12A 的 layout 值）、byte6 model、byte7 alpha；flags bit31=canonical、bits0..4=tier_mask（bits b-2 使能 b-bit tier）；其余位保留为 0；旧 magic 返回 `DEC_ERR_LEGACY(12)`、旧 flags 返回 `FORMAT`；`parse_header` 已改为 O(1) 校验（不再每次计算 expected_full_tags）。

**正确性**（四套构建：默认 `-O2 -mavx2`、`-DQN_LEAN_NO_SIMD`、`-DQN_CORE_FORCE_GENERAL=1`、NT）：各 **1,254,636 checks / 0 failures**。main 1,590 流/3,180 解码（26 尺寸×3 布局×5 档位）、sweep 7,040/14,080、截断 266,927 切点/533,854 解码、corrupt 10,812、tag_swaps 1,584、header mutations 101、legacy 15、alpha headers 15、full 档 DIFF3/5/6 6.4M/3.2M/9.6M 标签、disabled_tag 2,052、mask swap 30,309 ok/4,211 reject。

**性能**（CPU1，25×3，正式 loadavg 5.3；{2,4,5} SIMD）：

| 组 | integrated vs opt_avx2 | integrated vs geometry | 备注 |
|---|---:|---:|---|
| odd 6 项 + syn_chart（i420/nv12） | **3.294–7.018×**（中位比中位 5.492×） | **1.086–1.317×**（中位 1.249×） | instr 为 opt_avx2 的 0.111–0.220×、geometry 的 0.676–0.736×；odd 20/36、syn_chart 6/6 ≥2G |
| 偶数 1024² 与真实 4K | 正式中位 **0.961 / 0.945** | gen1024 1.147×、real4k 1.154–1.210× | instr 与 opt_avx2 0.999–1.001×；差别在 cycles/B 1.01–1.25× |

低负载偶数复测（loadavg 1.96–2.04 与随后空闲窗口 0.82–1.08）：load=2 时 integrated/opt_avx2 中位比 gen1024 0.995、real4k 0.972；**空闲窗口仍为 gen1024 0.951（0.891–1.115）、real4k 0.957（0.952–0.961）**。空闲场景中 `gradient/nv12` 0.891、`photo/i420` 0.926、`ui/nv12` 0.921、`ui/i420` 0.926、`win_img0/nv12` 0.952、`win_img28/nv12` 0.957、`i420` 0.961；`gradient/i420` 1.102、`noise/i420` 1.116 反而更快。instr/B 比仍 0.999–1.001，branch/branch-miss 逐项相同，偏慢场景 cycles/B 中位高 1.03–1.15×。空闲 ≥2G：gen1024 24/24、real4k **8/9**（win_img28/nv12 3/3、i420 2/3、win_img0/nv12 3/3）；相对 geometry 中位 gen1024 1.101×、real4k 1.151×。结论：**合并后代码布局回退在真正空闲下仍存在（约 −4%～−5% 中位，部分 NV12/UI −8%～−11%），需把偶数快路径独立 noinline/TU 保留原 opt_avx2 布局，并重跑回归。**

## 2. Alpha + 任意几何集成（integrate-alpha）

见 [integrate-alpha/REPORT.md](../research/qoi-next/integrate-alpha/REPORT.md)。`qn_int_decode/encode.hpp` 直接 include `qn_canonical.hpp`；6 布局（RGB24/I420/NV12 与 RGBA32/YUVA420P/NV12A）；geometry 任意宽高 420 快路径扩展到 YUVA/NV12A（10 块/组、170B guard、奇数末行 6 块/102B guard，A 独立行 LEFT）；alpha=0 的旧偶数快路径保留；原实验流与 canonical 互斥。

- 正确性：默认 O2、仅标量 O0、强制通用 O0 各 **283,134 checks / 0 failures**；1668 流；alpha 旧 payload 1668/1668、geometry 旧 payload 834/834、prototype `{2,4}` 90/90（payload 相同、换 flags 后双向互解）、独立 Python 参考 282/282、core 互解 1,242/0（117 alpha=0 整流逐字节同）。截断 71,316 前缀/134,548 解码、2,306 变异、156 legacy flags 拒、30 disabled tags、full 24 流、语料 15 项/6,839,496 px/180 流。
- 性能（旧 canonical 头构建的旧 bench，需重跑；见摘要说明）：{2,4,5} YUVA420P 1343/1039/1039 MP/s（旧 alpha 中位 780）；NV12A 1187/1111/1079（旧 755）；RGBA32 逐项 0.93–1.04×（与旧持平）；奇尺寸 YUVA/NV12A 对旧 alpha 2.08–4.05×。photo/nv12 1357/1586/1472、instr 2.932；alpha=0 420 路径因旧头 O(组数) 计算显示 −3–17%，修复后微测与 geometry 持平（photo 4,197,041 vs 4,197,316 instr），但正式三轮未重跑。
- 另：alpha `{2,4}`/`{2,4,5}` flags 与 canonical 的冲突已通过 `qn_canonical` 解决；alpha 旧实验 flags 0x5C04/0xDC04 只在旧源码保留作证据。

## 3. Headerless 共享标签（headerless）

见 [headerless/REPORT.md](../research/qoi-next/headerless/REPORT.md)。实验 flags：base245 `0x2D004`、hl245 `0x12D004`（bit20）、hl245raw `0x32D004`（bit21）；保留标签仅完整六块组首：`0x10`=全 DIFF4（后随48B，整组49B）、`0x11`=全 RAW（仅 bit21，后随96B，整组97B）；非组首/不完整组/逐块流/未开 bit21 的 0x11 返回 CORRUPT；旧组头 flags（0x6D004/0xED004）精确拒绝。`total_tags = full_blocks − 5×(g_diff4+g_raw)`（photo 98,304→36,479；旧 shared 为24,114），`encode_bound=32+raw+full_blocks`，编码器暂存 108B、单遍无回填。

| 场景 | base245 | hl245 | hl245raw | 旧 shared245 |
|---|---:|---:|---:|---:|
| photo/nv12 | 908,650（6.9324） | **846,825（6.4608）** | 846,825 | 850,844（6.4914） |
| photo/i420 | 908,650（6.9324） | **846,825（6.4608）** | 846,825 | 850,844（6.4914） |
| ui/nv12 | 290,866（2.2191） | 290,866（2.2191） | 290,866 | 307,250（2.3441） |
| gradient/nv12 | 388,228（2.9619） | 388,228（2.9619） | 388,228 | 404,612（3.0869） |
| noise/nv12 | 1,671,200（12.7502） | 1,671,200（12.7502） | **1,589,280（12.1252）** | raw 1,589,280 |
| win28/nv12·i420 | 6,057,162（5.2580） | **6,051,947（5.2534）** | 6,051,002（5.2526） | 6,194,904（5.3775） |

正确性 **114,852 / 0**（标量 114,849/0）：独立参考编码器逐字节、17 残差×3 模式、896 穷举小几何、25 尺寸×6 图案×2 布局、锁定字节、9 布局互转、非法位置/错误/19,341 截断前缀×2、容量/Writer、mmap 页尾。速度（干净低负载 loadavg 0.72–1.23，CPU2，25×3；P95 与 instr/B 见 [QUIET_SUMMARY.md](../research/qoi-next/headerless/results/QUIET_SUMMARY.md)）：photo/nv12 hl245 **2535.8/2614.9/2359.5**（中位 2535.8，P95 613.7 µs，instr 2.657）→ 3/3≥2G，base245 2332.8/2346.3/2334.3（中位 2332.8、instr 3.288，3/3）→ hl/base 1.086×；photo/i420 hl245 2180.0/2620.1/2423.9、base 2336.9/2497.2/2088.8（均3/3）；hl/base：ui 1.027×、noise 1.078×、gradient **0.846×**、win28 nv12 **0.956×**/i420 **0.947×**；对旧 shared245：0.969/0.984/0.964/1.019/1.013/0.983/0.963。noise hlraw 4535.4/4475.4/4727.6（instr 1.035、P95 345 µs）。前两次 quiet 尝试出现整组 memcpy/LZ4 同步掉速25–30%，已归档作废（attempt1/2 文件保留）。编码：hl245 photo/nv12、i420、win28 均 3/3 轮三项低于同轮 LZ4；ui/gradient/noise 0/3。**字节严格不差；photo 在干净条件下同时达成 6.46 bpp 与 3/3≥2G；gradient/win28 解码仍慢 4–15%，需要内容筛选或单独快路径，暂不能无条件默认。**

## 4. 编码器同轮 LZ4（encoder-bench）

见 [encoder-bench/REPORT.md](../research/qoi-next/encoder-bench/REPORT.md)。同一进程同一轮比较 `dict-tiers none`（420）、lean-hot、LZ4 Frame level0（64KB linked、无 checksum、liblz4 1.11.1）；80 场景（8 fixed-gen + 6 fixed-real + 66 corpus opaque 流）1,292 checks/0；116/116 payload 逐字节同（flags 仅 offset17 不同）；三轮 32,700 计时样本校验全过；loadavg 3.3–9.6（非安静），判定全用同轮配对。

- `win_img0/nv12` `{2,4,5}` dt-none：4,456,446 B（0.9113× LZ4）、instr 3.1115（0.3489×）、time ratio 0.2525/0.2546/0.2452 → **3/3 全过**；`{2,4}` 也 3/3；win0/i420 dt-none `{2,4,5}` instr 2.8443（0.3287×）、bytes 0.9237×、time 0.249–0.258 → 3/3。lean-hot `{2,4,5}` win0/nv12 instr 9.6915（1.0869×）→ 0/3（只败指令数）。
- 固定实拍 win0/win28/win50 × nv12/i420：dt-none 两策略 6/6 场景三轮全过；lean-hot 4/6。固定生成 8 场景：仅 photo 两布局通过（每候选 2/8）；ui/gradient/noise 全败（UI bytes 34.81×、gradient 19.01×、noise bytes1.0624×且instr2.98×）。
- 语料 22 不透明×3 布局：dt-none `{2,4,5}` I420 11/22、NV12 11/22；`{2,4}` 9/22、11/22；lean-hot `{2,4,5}` I420 6/22、NV12 5/22；RGB24 0/22（无 dt 编码器；lean-hot 字节加权 1.176× LZ4、instr 中位 1.793×）。通过流集中于自然照/纸/部分丝带/部分彩带；UI 类、flat_blue、chart、纹理因字节失败。

## 5. QOY 四通道 / qoypp / QOI（qoy4-bench）

见 [qoy4-bench/REPORT.md](../research/qoi-next/qoy4-bench/REPORT.md)。15 个 alpha 项同一份 Y/U/V/A；QOY4 与 qoypp 码流逐字节相同；三轮 20,250 timed/4,050 instr 校验全过；loadavg 4.0–4.4。

| 指标 | QOY4 / qoypp | 候选 YUVA `{2,4}` | 候选 YUVA `{2,4,5}` | 候选/QOY4 |
|---|---:|---:|---:|---:|
| bpp（加权） | **1.5103** | 3.5340 | 3.5022 | 2.340× / 2.319× |
| 编码 MP/s core / e2e | 367.7 / 233.7（qoypp 473.6） | 768.8 | 758.0 | 2.08×/2.18× core；3.31×/3.37× e2e |
| 解码 MP/s core / e2e | 454.9 / 220.2（qoypp 931.5） | 1067.0 | 1078.8 | 2.35×/2.31× core；5.32×/5.16× e2e |
| instr/B 编码/解码 | core 7.874 / 4.643；e2e 13.078 / 11.248；qoypp 6.612 / 2.603 | — | 3.585 / 2.927 | — |

QOY4 在 15/15 项 bpp 更小；分组真实资产 0.7063 vs 候选 2.5959（3.676×）、合成 3.0371 vs 5.2232（1.720×）。alpha 增量：QOY3 0.9561→QOY4 1.5103（+0.5542 bpp，+58.0%）；候选 I420 2.357→YUVA 3.502（+1.145 bpp，约 2.07× QOY 的增量）。RGBA32 vs QOI：候选 5.308/5.213 vs QOI 3.267（1.625×/1.596×；QOI 13/15 项更小），编码快 2.79×/2.65×、解码快 2.96×/3.25×。布局转换单列：planar→blocks 640.3 MP/s、blocks→planar 404.9；QOY4 e2e/core 编码 0.633×、解码 0.448×。**YUVA 必须保留 alpha，但不是码率优势；对 QOY4 是速度优势。**

## 6. 真实测试集（realset）

见 [realset/REPORT.md](../research/qoi-next/realset/REPORT.md)、[README.md](../research/qoi-next/realset/README.md)。**数据只在 ignored `bin/qoi-next-research/data/round6/`**（118 items、196 raw、523,473,704 px、1.644 GB）；研究目录只有匿名 CSV/JSON。来源：auto 7 相机×10 帧（2 台 3840×2160、5 台 1920×1536，I420 全部 70 帧+每相机 f00/f05 NV12 14 条；H265 原为 yuvj420p，解码字节与 yuv420p 输出 md5 一致）；CUA 当前窗口 16 张（7 不透明、9 带 alpha<255，RGB24+I420；只作匿名 bucket）；游戏 16 张（4 来源×4，13 不透明+3 alpha 诊断；RGB24/I420/NV12）；照片 16 张（12 组，全部点名文件夹；“本机照片”未找到，Camera Roll 未替代；RGB24/I420）。原始 PNG/来源映射仅在 ignored manifest/source_inventory；报告不含本机文件名/窗口标题。

- **码率**：{2,4,5} 在 196/196 流省字节，总 −7.27%；完整全量筛查 1,960 行逐字节校验。4K auto I420 6.2488→5.9049（−5.50%）、NV124 帧 6.1565→5.8150；1920×1536 I420 7.7050→7.0653（−8.30%）；window opaque RGB24 10.385→9.795、I420 4.381→4.110；window alpha diag RGB24 8.169→7.902、I420 3.635→3.477；game opaque RGB24 12.933→12.399、I420/NV12 5.398→5.173；photo RGB24 19.571→17.505、I420 8.068→7.365。
- **对照**：0/196 流比 QOI/QOY 小；auto4K I420 1.189× QOY；auto1920 1.114×；window opaque RGB24 1.615× QOI、I4201.329× QOY；window alpha diag RGB242.050× QOI、I4201.512×；game opaque RGB241.338× QOI、I4201.220×；photo RGB241.354× QOI、I4201.231×。比 LZ4 字节更小：auto 84/84、game 13–14/16、photo RGB2414/16、I42016/16；window RGB240/16、I4203/16。
- **代表性三轮速度**（39 items，84 pairs/轮，25×3；loadavg 6.4–9.5 高并发；P95 项中位）：4K auto I420 geom 1203/1421/1468→**1421** vs hot 1380、LZ4 1638、QOY 188（0/4≥2G）；4K NV12 geom 1233、hot 1235、LZ4 1523；window opaque I420 **1943** vs hot 676（2.87×）、LZ4 2536、QOY 245，**4/7≥2G**（16 窗口 I420 11/16≥2G）；window alpha_diag I420 **2590** vs hot1082（2.39×），**7/9≥2G**；window RGB24 geom≈hot 511–521 vs LZ4 1408–1477、QOI 191–241（0/16≥2G）；game opaque I420 1382 vs hot537、LZ4 1170；photo I420 1163 vs hot526、LZ4 1521；game/photo RGB24 303–355。
- **编码 vs LZ4（{2,4,5}，三轮全过）**：I420 24/39、NV12 13/15、RGB24 7/30；4K auto I420/NV12 各 4/4；photo I4208/8、RGB244/8；window opaque RGB240/7、I4202/7；window alpha RGB240/9、I4201/9；game opaque RGB242/4、I420/NV123/4。编码 MP/s：4K auto I420 616 vs LZ4 350 vs QOY175；photo I420 569 vs LZ4 291；window opaque I420980 vs LZ4 629；window RGB24418 vs LZ4340。
- **缺口**：真实 UI 的 FIFO h256x2 未验证（dict-tiers 只有420字典；window RGB24 无字典；I420 仅是扁平化诊断，不能代表 RGB UI）；真实窗口/游戏 alpha<255 未做无损 RGBA/YUVA；4K auto 高负载下 0/4≥2G；RGB24 解码约0.5G。

## 7. 下一步重点（用户复核后的硬性约束优先）

**硬性门槛（2026-12-26 用户要求）**：候选完整码流必须严格小于上游 QOI/QOY；未过门之前，速度/集成优化不能作为推进格式的理由。当前 **未通过**（真实集 0/196 小、196/196 大；此前 37 语料与 alpha 也全大）。

### 7.1 先回到压缩率

1. **逐流过尺寸门**：同输入、同布局、同语义完整码流（含各自头尾）严格小于上游参考；逐流统计 `< / = / >`，不能用加权平均掩盖单流变大。只有全部目标流更小才通过；若只有部分内容能赢，须把方案限定到该内容 profile 并重新论证是否值得引入新格式。
2. **暂停纯性能扩张**：尺寸门通过前，集成、AVX2/NEON、CUDA、字典查找优化、编码器速度与规范/C99 工作均不以主线投入；第六轮已完成的 canonical、headerless、集成、encoder、QOY4、realset 结果封存为参考与实现基础。
3. **拆解与上游的码率差距**：在真实集上对比 QOI 的 RUN/INDEX/DIFF 字节级编码与 QOY 的通道/预测器/字典/RAW 策略，逐项评估块残差、跨通道变换、块大小/位宽、预测器、字典、RAW 直存、熵编码等压缩杠杆；先做小规模可证伪实验，再决定是否继续工程化。
4. **去留决策点**：若一轮有边界的压缩实验后，仍没有任何目标内容/布局能稳定严格小于上游，建议停止 QOI Next 新块格式，转为在上游 QOI/QOY/qoypp 上深挖 SIMD/多线程/内存布局；若某类内容过门，再恢复 canonical/集成/alpha/规范路线。

### 7.2 若尺寸门后续通过，再恢复的工程项（现有证据）

- 修集成代码布局回退：`integrate-core` 偶数快路径独立 noinline/TU，保留 opt_avx2 原布局；重跑 alpha 新 canonical 头（旧 bench 有 O(组数) 头开销，修复后微测≈geometry）。
- headerless 与 canonical 合并（字节严格更优、photo 6.4608bpp 3/3≥2G；但 gradient/win28 解码仍慢 4–15%，需内容筛选/独立快路径）。
- 420 编码器用 `dict-tiers none`（win0/实拍全过）；RGB24 编码器需优化；真实 UI 需先补 RGB24 字典再验证 FIFO；真实 alpha 窗口需保留 RGBA raw 做无损验证。
- 两页规范 + C99 参考实现、NEON 实机、CUDA 等仍在格式/压缩率成立后评估。

## 8. 局限

- 负载：大多数第六轮基准在 loadavg 4–9 并发下；仅 headerless clean quiet（0.72–1.23）与 integrate-core idle（0.82–1.08）较低；绝对 MP/s 不可跨轮/跨构建比较；仅同轮配对与 instr/B 稳定。
- integrate-alpha 旧 bench 用旧 canonical 头（O(组数) 校验）；修复后只做了微测，未重跑正式三轮；其 420 回退数字作废但 alpha 布局/编码正确性结论仍成立。
- 集成构建仍只支持 canonical 无字典/无共享/无多 Slice/无 padding；alpha=1 core 返回 UNSUPPORTED（由 integrate-alpha 实现）；headerless 用实验 flags/标签，尚未进 canonical；字典只有420；真实 UI FIFO 与真实 alpha 未测。
- 真实测试集是抽样（照片16、游戏16、窗口16、auto70帧），auto 不是全部4K，“本机照片”缺失；alpha 真实窗口仅扁平化诊断；高并发使4K≥2G未证实。
- 没有真实推理模型/NEON实机/CUDA更新；C99参考/规范预算、GPU状态同前。

## 9. 证据与复跑

- [PLAN.md](../research/qoi-next/PLAN.md)、[README.md](../research/qoi-next/README.md)
- integrate-core：[REPORT.md](../research/qoi-next/integrate-core/REPORT.md)、[CANONICAL_FLAGS.md](../research/qoi-next/integrate-core/CANONICAL_FLAGS.md)、`run_all.sh`、`results/`
- integrate-alpha：[REPORT.md](../research/qoi-next/integrate-alpha/REPORT.md)、`run_all.sh`、`results/`
- headerless：[REPORT.md](../research/qoi-next/headerless/REPORT.md)、`run_all.sh`、`results/QUIET_SUMMARY.md`
- encoder-bench：[REPORT.md](../research/qoi-next/encoder-bench/REPORT.md)、`run_all.sh`、`results/`
- qoy4-bench：[REPORT.md](../research/qoi-next/qoy4-bench/REPORT.md)、`run_all.sh`、`results/`
- realset：[REPORT.md](../research/qoi-next/realset/REPORT.md)、[README.md](../research/qoi-next/realset/README.md)、`run_rounds.sh`、`results/`；原始数据在 ignored `bin/qoi-next-research/data/round6/`
- 前五轮：[qoi-next-evaluation.md](qoi-next-evaluation.md)、[qoi-next-validation-2.md](qoi-next-validation-2.md)、[qoi-next-validation-3.md](qoi-next-validation-3.md)、[qoi-next-validation-4.md](qoi-next-validation-4.md)、[qoi-next-validation-5.md](qoi-next-validation-5.md)
