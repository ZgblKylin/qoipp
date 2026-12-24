# QOI Next 资料调研：预测器、块编码、字典与并行解码

调研日期：2026-12-24。调研范围为仓库内 QOI/QOY 实现与现有基准，以及 PNG、JPEG-LS、WebP lossless、JPEG XL、LZ4 和 GPU 并行无损解码的公开资料。本笔记不新增实测；外部规范给出的事实与论文作者的主张分开标注，并明确写出推断和未知项。

证据标记：【规范/源码】表示标准、规范或参考源码可直接核对；【仓库数据】表示本仓库文档或基准报告中的测量值，不是本笔记复测；【作者主张】表示论文或实现作者自己的结论；【推断】表示由上述材料推出的设计判断；【未知】表示尚无直接证据，需要 E1–E11 实测或其他验证。

单位说明：仓库 README 使用 bps，即编码字节数乘 8 除以像素数；qoi-next-plan.md 使用 bpp。两者都是 bit/像素。16 样本块的位宽按 bit/样本计。

## 1. 仓库内基线与直接约束

已阅读的材料如下：[qoi-next-plan.md](../../../qoi-next-plan.md)、[docs/qoi-next-spec.md](../../../docs/qoi-next-spec.md)、[PLAN.md](../PLAN.md)、[progress.md](../progress.md)、[third_party/qoi.h](../../../third_party/qoi.h)、[third_party/qoy.h](../../../third_party/qoy.h)、[docs/design.md](../../../docs/design.md)、[docs/qoypp-design.md](../../../docs/qoypp-design.md)、[benchmark/README.md](../../../benchmark/README.md) 与 [README.md](../../../README.md)。

### 1.1 QOI 的逐像素机制

- 【规范/源码】QOI 以逐像素方式编码。INDEX 为 64 项像素表，槽号为 `(r * 3 + g * 5 + b * 7 + a * 11) & 63`，命中需比较完整像素，碰撞覆盖；RUN 的单个字节可表示 1–62 个相同像素，并禁止连续两个指向同一槽的 INDEX。[qoi.h](../../../third_party/qoi.h#L87-L119) 与 [qoi.h](../../../third_party/qoi.h#L313-L322)。
- 【规范/源码】QOI_OP_DIFF 对 R、G、B 各给 2 bit，覆盖 `[-2, 1]`；QOI_OP_LUMA 以 G 为参考，给 G 差分 6 bit、R−G 与 B−G 各 4 bit；不满足时回退 RGB 或 RGBA 字面量。alpha 不参与 DIFF 与 LUMA。[qoi.h](../../../third_party/qoi.h#L122-L206) 与 [qoi.h](../../../third_party/qoi.h#L438-L474)。
- 【规范/源码】QOI 初始像素为 `{0, 0, 0, 255}`；PLAN 的 16 样本基线规定各分量行首左值为 0。比较 E1 的首行或首块时，应明确这一初始化差异，避免把 alpha 初值或首块码率差异误归因于编码粒度。[qoi.h](../../../third_party/qoi.h#L394-L400) 与 [qoi-next-plan.md](../../../qoi-next-plan.md#L26)。
- 【规范/源码】QOI 解码器在每个 chunk 后更新一次索引表，RUN 只更新一次而不为每个重复像素重复更新；编码器在非 RUN、非 INDEX 命中时写入当前像素。QOI Next 基线只允许完整 DIFF 与 RAW 块写入字典，RUN、INDEX 和短尾不写。这个写入策略差异会直接影响 E3 的命中率，不能只比较替换规则而不比较写入频率。[qoi.h](../../../third_party/qoi.h#L430-L436)、[qoi.h](../../../third_party/qoi.h#L547-L577)、[docs/design.md](../../../docs/design.md#L307-L307) 与 [qoi-next-plan.md](../../../qoi-next-plan.md#L28)。

### 1.2 QOY 的 2×2 块机制

- 【规范/源码】QOY 4:2:0 将一个 2×2 的 Y、一份 Cb、一份 Cr 组成一个块，共 6 个样本；仅 YCbCr 部分映射为 2–7 字节，alpha 另计。与 QOI Next 的分量块不同，QOY 在一个块内联合选择所有通道的位宽。[qoy.h](../../../third_party/qoy.h#L313-L400) 与 [qoy.h](../../../third_party/qoy.h#L606-L633)。
- 【规范/源码】QOY 的 Y 差分以同一行左侧的上一块像素为参考：`y[0]、y[1]` 对比上一块的 `y[2]、y[3]`，当前块的 `y[2]、y[3]` 对比当前块的 `y[0]、y[1]`；A 也按行差分，但 A 重复时有以上一块 `a[2]` 作为当前 `a[0..3]` 参考的例外。块内已经包含上下两行的水平差分，但没有 UP 或 Paeth。[qoy.h](../../../third_party/qoy.h#L237-L245)。
- 【规范/源码】QOY 预定义联合位宽元组为 321、433、554、666、865，以及 888 字面量；编码器对每个分量求残差最小与最大值，再选择能容纳这些残差的元组。部分中间位宽被注释为 UNUSED，说明生产格式也在控制位宽组合数量与规范规模，而不是对每个通道独立穷举任意位宽。[qoy.h](../../../third_party/qoy.h#L949-L1019)。
- 【规范/源码】QOY 没有 INDEX 字典；RUN 由 1 字节 RUN_1 与可扩展的 RUN_X 表示，最长可一次覆盖 32897 个块。[qoy.h](../../../third_party/qoy.h#L403-L435)。

### 1.3 现有同机对照：码率与速度必须一起看

下表取自 [README.md](../../../README.md#L28-L49) 的 x86-64 参考机结果（Intel Xeon Platinum 8580，GCC 12.2，liblz4 1.9.3，单线程绑核，25 组样本中位数），不是本工作流的 WSL 复测。QOI 与 QOY 分表中的生成图集合不同，不能把 QOI 行与 QOY 行当作同一输入互比。

| 场景 | 实现 | bpp | 编码 MP/s | 解码 MP/s | LZ4 bpp | LZ4 解码 MP/s |
|---|---|---:|---:|---:|---:|---:|
| QOI photo_4ch | qoipp | 18.010 | 82.51 | 192.77 | 32.002 | 3614.41 |
| QOI ui_4ch | qoipp | 0.195 | 1819.97 | 2360.62 | 0.289 | 4126.61 |
| QOI noise_4ch | qoipp | 39.969 | 505.17 | 404.61 | 32.002 | 3620.81 |
| QOI gradient_3ch | qoipp | 5.022 | 487.95 | 487.82 | 7.601 | 546.49 |
| QOY photo/nv12 | qoypp | 5.900 | 393.06 | 720.67 | 11.959 | 8000.18 |
| QOY ui/nv12 | qoypp | 0.235 | 2016.79 | 7895.67 | 0.094 | 11514.97 |
| QOY gradient/nv12 | qoypp | 2.349 | 1348.20 | 911.47 | 0.188 | 11566.28 |
| QOY noise/nv12 | qoypp | 13.938 | 534.50 | 958.75 | 12.001 | 9642.88 |

【仓库数据】几个直接反例：QOI 在 noise_4ch 上比原始 RGBA 的 32 bit/像素膨胀约 24.9%，且解码仅 404.61 MP/s，远低于 LZ4 的 3620.81 MP/s；QOY 在 gradient/nv12 上的码率约为 LZ4 的 12.5 倍，解码也慢约 12.7 倍。反过来，QOI 在 photo_4ch 上码率约为 LZ4 的 56.3%，但解码慢约 18.8 倍；QOY 在 photo/nv12 上约为 LZ4 的 49.3%，但解码慢约 11.1 倍。这些是不同内容类别与不同编码器的总体对照，说明单看码率或单看吞吐都会得出片面结论。

另一个仓库内反例是 [qoi-next-plan.md](../../../qoi-next-plan.md#L224-L240) 的固定尺寸探索性微基准：在同一 `photo/nv12` 上，16 样本标量原型的码率为 7.128 bpp（大于 qoypp 的 5.900 bpp）、解码为 1591 MP/s（快于 qoypp 的 432 MP/s），但 64 位 SWAR 原型在相同 7.128 bpp 下只有 1328 MP/s，低于标量。该微基准不计完整帧头、动态字典与通用尺寸逻辑，且 qoypp 同项与正式 README 的 720.67 MP/s 不一致，原因未定位。因此 E11 不能预设 SWAR 必然胜出。

### 1.4 同模式统计与块大小成本算术

【仓库数据】[qoi-next-plan.md](../../../qoi-next-plan.md#L224-L228) 在同一 `photo/nv12` 上给出：位置固定的 16 B 块中 DIFF4 占 93.30%、RAW 占 6.43%、DIFF2 占 0.27%；按码流顺序每 4、8、16、32 块分组，全组均为 DIFF4 的比例分别为 80.4%、69.2%、49.5%、23.4%。这组数据只来自一张合成 `photo/nv12`，不能外推到 RGB、UI、文字或实拍，但它已显示：组越长，全组同模式越难成立。

【推断】按 PLAN 的基线语法，完整 n 样本分量块在忽略帧头、尾块与布局成本时为：

| 块样本数 n | RUN/INDEX（bit/样本） | DIFF2（bit/样本） | DIFF4（bit/样本） | RAW（bit/样本） |
|---:|---:|---:|---:|---:|
| 8 | 1 | 3 | 5 | 9 |
| 16 | 0.5 | 2.5 | 4.5 | 8.5 |
| 32 | 0.25 | 2.25 | 4.25 | 8.25 |

计算方式为：每个块 1 B 标签，DIFF2 载荷 `2n/8` B，DIFF4 载荷 `4n/8` B，RAW 载荷 `n` B。由此可得三点用于 E5 的判据：块越大，标签摊薄越明显；DIFF4 与 RAW 的差额始终为 4 bit/样本，但块越大，块内出现超出 `[-8,7]` 残差的概率不降反升，一旦升档到 RAW，就比同尺寸 DIFF4 多 4 bit/样本；对纯噪声，块越大反而越接近 8 bit/样本的原始大小。哪种效应占优取决于真实残差分布，必须用 E5 的成本模型与原型测量回答。

## 2. 外部规范与工程经验

### 2.1 PNG：按行自适应滤波与 Paeth 的原始语境

来源：[W3C PNG Specification (Third Edition)](https://www.w3.org/TR/png-3/)，第 7.3、9.2、10.1、12.7 节；[libpng 16 `pngwutil.c`](https://github.com/pnggroup/libpng/blob/libpng16/pngwutil.c)。

- 【规范/源码】PNG filter method 0 有五种类型：None、Sub、Up、Average、Paeth。它们作用于字节而不是像素，a 是同一通道左侧像素的字节，b 是上一扫描线同位置字节，c 是 b 左侧像素的字节；所有运算按模 256，第一像素左侧与首行上方按 0 处理。[PNG §9.2](https://www.w3.org/TR/png-3/)。
- 【规范/源码】Average 先无溢出求和再 `floor((a + b) / 2)`；Paeth 计算 `p = a + b - c`，在 `(a, b, c)` 中取与 p 绝对差最小者，平局按 `a → b → c` 优先，即左、上、左上。这与 PLAN 的 Average 与 Paeth 平局顺序一致。[PNG §9.3–9.4](https://www.w3.org/TR/png-3/)。
- 【规范/源码】PNG 允许每条扫描线选择不同 filter type，选择策略由编码器决定；filter type 字节随行一起进入后续压缩。[PNG §7.3](https://www.w3.org/TR/png-3/)。规范第 12.7 节明确给出：对 truecolor 与灰度图，五种过滤器中任何一种都可能最有效；如果编码器只固定一种，Paeth 最可能最好；若更看重压缩率而不是编码速度，推荐逐扫描线自适应；对索引色图，None 通常最有效。该节同时提醒不同图像会有不同的最佳过滤器集合。
- 【规范/源码】PNG 在滤波之后用 DEFLATE 压缩，滑动窗口上限为 32768 B。[PNG §10.1](https://www.w3.org/TR/png-3/)。因此 PNG 的压缩率是「过滤器选择 + LZ77/Huffman」共同结果，不是 Paeth 或 Average 单独带来的收益。
- 【规范/源码】libpng 的 `png_write_find_filter` 注释说明其默认做法是最小绝对差之和（minimum sum of absolute differences）启发式：把字节当作带符号残留求绝对值并累加，选最小者；注释还明确列出未实现的 zlib predictive 等更昂贵方案。这说明一个被广泛使用的实现是用低保真代理指标挑过滤器，而不是每行尝试所有压缩结果。[libpng `pngwutil.c`](https://github.com/pnggroup/libpng/blob/libpng16/pngwutil.c)。

【推断】对 E6 的直接价值在于三点。第一，Paeth、Average 与 UP 类预测器有成熟先例，但 PNG 的结论依赖整行、逐字节与后续 DEFLATE，不能把「Paeth 很可能最好」直接搬到 16 样本块和 2/4 bit 分档上。第二，PNG 规范自己给出了反例：图像类型会改变最佳过滤器；因此 E6 必须在 UI、渐变、纹理、噪声和实拍上分别看。第三，PNG 每行只用一个过滤器，与本计划按固定预测器整分量实验不同；若未来考虑块内自适应方向，需要新增方向标签并计入位宽档位，不能只按原始样本挑选方向而不计码率与解码分支。

### 2.2 JPEG-LS：MED 与「边缘自适应」的经典基线

来源：[ITU-T T.87 (06/98)](https://www.itu.int/rec/T-REC-T.87/en)；[LOCO-I 论文摘要（PubMed）](https://pubmed.ncbi.nlm.nih.gov/18262969/)；[JPEG XL 论文](https://arxiv.org/html/2506.05987) §5.2.3；[MED 公式讲义](https://eva.fing.edu.uy/pluginfile.php/354813/mod_resource/content/12/ATIPI2023-4.pdf)。

- 【规范/源码】ITU-T T.87 是 JPEG-LS 无损与近无损压缩基线；其核心算法是 LOCO-I。设左、上、左上分别为 a、b、c，MED 预测为：若 `c >= max(a, b)` 则 `min(a, b)`；若 `c <= min(a, b)` 则 `max(a, b)`；否则 `a + b - c`。[ITU-T T.87](https://www.itu.int/rec/T-REC-T.87/en) 与 [MED 讲义](https://eva.fing.edu.uy/pluginfile.php/354813/mod_resource/content/12/ATIPI2023-4.pdf)。
- 【规范/源码】MED 等价于把线性梯度 `a + b - c` 夹在 `min(a,b)` 与 `max(a,b)` 之间，也等价于对这三个预测候选取中位数；JPEG XL 论文在讨论 Gradient 时也给出了这一等价关系。[JPEG XL 论文](https://arxiv.org/html/2506.05987) §5.2.3。需要注意，PLAN 的 Gradient 明确不截断，而 JPEG-LS 的 MED 与 JPEG XL、FFV1/FLIF 的 clamped gradient 会截断；两者不是同一个预测器。
- 【作者主张】LOCO-I 的压缩率来自 MED、固定上下文模型、按上下文自适应选择的 Golomb 类码以及低熵区域扩展的组合。论文摘要称其压缩比与当时先进的无损标准相当或更好。[LOCO-I 论文](https://pubmed.ncbi.nlm.nih.gov/18262969/) 与 [LOCO-I 原文入口](https://doi.org/10.1109/83.855427)。不能把 LOCO-I 的总体收益归给 MED 单独使用。

【推断】对 E6，MED 提供了「边缘处切换到上方或左方、平滑处使用梯度」的强动机，但当前 E6 清单只列了未截断的 Gradient、Average、Paeth 等，并未列 MED。建议先按 PLAN 测未截断 Gradient；如果它对平滑区域有效但对边缘产生较大残留，可把 clamped Gradient（即 MED）作为诊断变体单独统计，而不是悄悄改变 Gradient 的定义。JPEG-LS 的上下文建模与 Golomb 码不适配本计划的固定 1 B 标签、单遍固定内存预算，不应在本阶段引入。

### 2.3 WebP lossless：多预测器、颜色去相关与直接映射缓存的工程证据

来源：[RFC 9649: WebP Image Format](https://www.rfc-editor.org/rfc/rfc9649.html)（2024 年 11 月）第 3.5–3.7 节；[Google WebP 无损比特流规范](https://developers.google.com/speed/webp/docs/webp_lossless_bitstream_specification)。

- 【规范/源码】WebP 的 Predictor transform 先预测已解码邻域，再只对残差编码。它把图像划分为正方形块，块边长由 `size_bits = ReadBits(3) + 2` 决定，块内所有像素共用同一预测模式；预测模式存放在一张子分辨率图像中。共有 14 种模式，包括 0、L、T、TR、TL、若干 Average2 组合、`Select(L, T, TL)`、ClampAddSubtractFull 与 ClampAddSubtractHalf。[RFC 9649 §3.5.1](https://www.rfc-editor.org/rfc/rfc9649.html)。
- 【规范/源码】WebP 还提供 Color transform 与 Subtract Green 变换做颜色去相关；Subtract Green 直接把 R、B 替换为 `R−G mod 256`、`B−G mod 256`，解码时加回 G。[RFC 9649 §3.5.2–3.5.3](https://www.rfc-editor.org/rfc/rfc9649.html)。这为 E4 的 `G、R−G、B−G` 可逆变换提供了直接先例。
- 【规范/源码】WebP 图像数据有三类编码方法：前缀码字面量、LZ77 反向引用与颜色缓存码。distance code 中距离 1–120 保留给当前像素周围的二维邻域，更大的距离码再按扫描线距离解释；长度与距离都可用前缀码加额外位表示较大值。[RFC 9649 §3.6.2.2](https://www.rfc-editor.org/rfc/rfc9649.html)。
- 【规范/源码】颜色缓存大小由 4 bit 的信令给出，范围为 `1 << 1` 到 `1 << 11`，即 2–2048 项；索引为 `(0x1e35a7bd * color) >> (32 - color_cache_code_bits)`；规范明确写着只查一次、不存在冲突解决（no conflict resolution），且每个像素无论来自反向引用还是字面量都按顺序插入缓存。[RFC 9649 §3.6.2.3](https://www.rfc-editor.org/rfc/rfc9649.html)。

【推断】对 E3/E4/E6 的意义如下。WebP 证明在生产格式中，块级预测模式选择、跨通道减法以及直接映射颜色缓存都有位置；但 WebP 用熵编码和 LZ77 兜底，预测模式的子图像本身也要编码，所以这些机制的成本与收益都被不同的码率模型包裹。不能由 WebP 的 14 种预测器推出 QOI Next 也应扩展很多模式，更不能由颜色缓存「无冲突解决」推出直接映射必然优于 FIFO：缓存之外还有 LZ77 和前缀编码，缓存只负责短距离重复。WebP 的预测块是选择模式的区域，不是每个码字覆盖的样本粒度，不能拿来直接支持 E5 的 8/16/32 样本块大小。

### 2.4 JPEG XL：组并行、MA tree、上下文预测与 LZ77 的边界

来源：[JPEG XL 论文（2025）](https://arxiv.org/html/2506.05987)；[libjxl xl_overview.md](https://github.com/libjxl/libjxl/blob/main/doc/xl_overview.md)。

- 【规范/源码】JPEG XL 在 VarDCT 与 Modular 两种模式中都以矩形 group 组成帧数据；各 group 可以独立解码，帧头之后的 table of contents（TOC）记录各 section 的长度或起始偏移，从而支持并行解码、感兴趣区域解码与渐进预览。[JPEG XL 论文](https://arxiv.org/html/2506.05987) §2.3.3、§9.1.2；[xl_overview.md](https://github.com/libjxl/libjxl/blob/main/doc/xl_overview.md)。
- 【规范/源码】论文指出 Modular 模式在帧头中显式选择 128×128、256×256 或 512×512 的 group 大小；作者给出的原因是过大的组会让首行与首列的预测较差，而组大小也影响 RCT 与 Palette 等变换的效率。TOC 中每个 section 长度常用 12 或 16 bit 表达（短长度范围），说明有索引的分组本身有少量但非零的容器开销。[JPEG XL 论文](https://arxiv.org/html/2506.05987) §3.2、§9.1.2。
- 【作者主张】JPEG XL Modular 的预测器集合包含 West（L）、North（U）、Avg(W+N)、Select、Gradient、Weighted 等。论文作者称：Select 源自 lossless WebP，可看作 Paeth 的简化与改进，往往比 Paeth 更好，且更容易高效实现；Select 主要用于非摄影图像，Gradient 更通用且对平滑渐变有效；Weighted 自校正预测器对摄影图像特别有效，但其状态与行宽成正比。[JPEG XL 论文](https://arxiv.org/html/2506.05987) §5.2.3–5.2.4。
- 【规范/源码】Modular 可以从多种可逆颜色变换（RCT）中选择链式组合，其中包括把 RGB 置换为 G、B−G、R−G 的 SubtractGreen 形式，以及 YCoCg-R 等；MA tree 根据局部属性选择预测器与上下文；残差再进入 ANS、前缀码或混合整数编码。[JPEG XL 论文](https://arxiv.org/html/2506.05987) §5.1.1、§5.2、§8。
- 【规范/源码】JPEG XL 的 LZ77 是每个熵编码流可选的工具，窗口最多维护 2^20 个符号，论文称这可能占用最多 4 MB 内存；作者说明它主要适合游程与局部重复模式（如有序抖动），更大的重复矩形更适合用 Patches。[JPEG XL 论文](https://arxiv.org/html/2506.05987) §8.1.4–8.1.5。

【推断】JPEG XL 为本计划提供了三条最有用的经验。第一，组边界重置确实会损失压缩率，编码器需要选择组大小；同时 group 的索引开销可以做到每节 12–16 bit，因此 E9 不应只计线程启动，还要计 container/index 与重置损失。第二，Select 与 Gradient 的证据支持 E6 先测 Gradient 与 Paeth，且不应把 Paeth 视为唯一选项；Weighted 这类需要与行宽成正比状态的自适应预测器与固定内存要求冲突，本阶段应排除。第三，JPEG XL 的大窗口 LZ77 需要 4 MB 状态，而 QOI Next 只保留 1 KiB 字典与局部左侧组，E8 只能验证很小的局部重复，不能拿 JPEG XL、LZ4 或 WebP 的长匹配收益来预期 E8。JPEG XL 的 MA tree、ANS、RCT 链与 Palette 依赖复杂熵模型或图像级变换，超出两页规范、纯 C 预算或单遍固定内存时，应明确淘汰。

### 2.5 LZ4：编码器搜索、独立块与长匹配的直接参照

来源：[LZ4 Block Format](https://github.com/lz4/lz4/blob/dev/doc/lz4_Block_format.md)；[LZ4 Frame Format](https://github.com/lz4/lz4/blob/dev/doc/lz4_Frame_format.md)；[lz4.h API 文档](https://github.com/lz4/lz4/blob/dev/lib/lz4.h)。

- 【规范/源码】LZ4 是 LZ77 型、面向字节的格式，没有熵编码后端，也没有帧层；每个 sequence 是字面量后跟一次匹配拷贝。token 单字节分为字面量长度与匹配长度各 4 bit，达到 15 时再读扩展长度字节。匹配偏移为 2 B 小端，最大 65535，即 65536 字节之外无法表示；最小匹配长度为 4。[LZ4 Block Format](https://github.com/lz4/lz4/blob/dev/doc/lz4_Block_format.md)。
- 【规范/源码】LZ4 frame 的 Block Independence flag 为 1 时块独立；为 0 时每块依赖之前的块，最多回溯 LZ4 的 64 KB 窗口，必须按顺序解码全部块。规范明确写出：块依赖提高压缩率，尤其是小块时；但它使随机访问与多线程解码不可能。最大块大小可选 64 KB、256 KB、1 MB、4 MB；块大小最高位为 1 时表示未压缩存储。[LZ4 Frame Format](https://github.com/lz4/lz4/blob/dev/doc/lz4_Frame_format.md)。
- 【规范/源码】`LZ4_compress_fast()` 的 acceleration 参数越大，编码越快但压缩率越低；文档称 successive value 大约带来每次 +3% 的速度（应以当前库版本为准）。这是编码器搜索的内部控制，不改变 LZ4 块格式。[lz4.h](https://github.com/lz4/lz4/blob/dev/lib/lz4.h)。
- 【规范/源码】仓库 `codec_compare` 的 LZ4 对照使用 `LZ4F_max64KB`、`LZ4F_blockLinked`、无内容校验、level 0。[benchmark/README.md](../../../benchmark/README.md#L190)。因此 README 中 LZ4 的高压缩率与高解码吞吐是在 64 KB 依赖块、顺序解码的条件下测得，不能当作 64 KB 独立块或 QOI Next Slice 的现成预期。

【推断】E7 只需要 encoder-only 启发式：LZ4 的 acceleration 说明在高吞吐优先时降低匹配搜索频率是成熟做法；QOI Next 的 RAW 跳步跳过分类和字典探测，却仍必须输出合法 RAW 并维护字典同步，解码器完全不受影响，这是它优于引入新操作码的地方。E8 的长匹配与 LZ4 的 match extension 相似但约束强得多：QOI Next 若只匹配左侧相邻完整组，可用距离只有一个扫描组（例如 16 B 分量块几个相加：RGB 48 B、4:2:0 96 B、4:2:0 加 A 160 B），而 LZ4 可覆盖 64 KB；因此 E8 更可能在规则栅格、UI 或渐变中命中，在照片与噪声中的收益需要统计，不能由 LZ4 的普遍长匹配收益外推。E9 的关键教训来自 LZ4 frame：独立块换来并行，代价是失去跨块历史与上下文；这与 Slice 重置预测和字典是同一类权衡。

### 2.6 GPU 无损解码与局部标签分离的工程经验

来源：[NVIDIA nvImageCodec README](https://github.com/NVIDIA/nvImageCodec)、[nvImageCodec 文档](https://docs.nvidia.com/cuda/nvimagecodec/index.html)、[NVIDIA GDeflate 文档](https://docs.nvidia.com/cuda/nvcomp/gdeflate.html)、[Massively Parallel Huffman Decoding on GPUs](https://dl.acm.org/doi/10.1145/3225058.3225076)、[Blelloch, Prefix Sums and Their Applications](https://kilthub.cmu.edu/articles/journal_contribution/Prefix_sums_and_their_applications/6608579/1)。

- 【规范/源码】GPU 无损图像解码已有产品化路径。nvImageCodec 的 README 在本地 codec 扩展中列出 `CUDA lossless jpeg decoder`；其文档的 codec 优先级表在 JPEG Lossless 列给出 `nvjpeg(CUDA)`，在 PNG 解码列给出 `nvpng(CUDA)`。这些是能力存在的证据，不代表这些实现采用与本计划相同的预测或标签布局，也不能给出可移植的吞吐数值。[README](https://github.com/NVIDIA/nvImageCodec)、[文档](https://docs.nvidia.com/cuda/nvimagecodec/index.html)。
- 【规范/源码】GDeflate 把 DEFLATE 比特流重新排列成 32 条独立子流，以最多 32 路并行解压；实现依靠状态转移在 32 条子流间交错字面量与长度距离码，并保证一次匹配拷贝的长度与距离落在同一子流。文档称它保持 DEFLATE 的压缩率，仅有小的端部注意事项，并能在 GPU 上取得很高解压吞吐。[GDeflate 文档](https://docs.nvidia.com/cuda/nvcomp/gdeflate.html)。
- 【作者主张】《Massively Parallel Huffman Decoding on GPUs》（ICPP 2018）指出 Huffman 解码的根本难点是变长码字位置依赖前驱，并利用 Huffman 码的自同步性质做并行解码，再以同步信息与前缀和衔接。摘要称相对当时的 CPU Zstandard Huffman 解码器取得超过一个数量级的加速。[ACM DOI](https://dl.acm.org/doi/10.1145/3225058.3225076)。
- 【规范/源码】前缀和（exclusive scan）是 GPU 上把变长项转换为输出起点的标准原语；Blelloch 给出了 work-efficient 的并行前缀和算法与其应用。[Blelloch 1990](https://kilthub.cmu.edu/articles/journal_contribution/Prefix_sums_and_their_applications/6608579/1)。

【推断】这些材料支持的机制如下。GPU 无损解码不是本计划独有的难题，但主流 GPU 加速通常要为 GPU 重排码流（GDeflate 的 32 条位交错子流）或依赖熵码的可并行解码结构（Huffman 自同步），或干脆由专用解码器处理具体格式。QOI Next 的标签是字节对齐的，标签本身直接给出载荷长度，因此不需要 Huffman 论文里的码字同步与猜测起点；若采用局部标签分离，warp 的每个 lane 可以负责一个标签，查长度表后做一次 exclusive scan 得到各载荷偏移，再并行处理载荷。

【推断】但局部标签分离只解决「载荷在哪里」的问题，不能消除「能否现在还原」的数据依赖。QOI Next 的 LEFT 预测沿行串行，最后一个样本依赖前一个；INDEX 读取字典、DIFF/RAW 写字典也依赖全局执行顺序。GPU 上可以按 Slice 把解码分给不同线程块，或在 4:2:0 下行 Y 使用 UP 或 UP_LEFT 时按列并行；Gradient、Average、Paeth 仍使用 L 或 U/L 混合，其中只有 UP 与 UP_LEFT 完全不需要左邻居。局部 Tag 对 CPU 单线程的收益则更可疑：顺序解码读到一个标签后已经知道载荷长度，可以直接读紧随其后的载荷，无需前缀和；把标签集中在前面反而增加一次按组读取标签的步骤与临时缓冲。这个判断是机制推断，需要 E10 的 CPU 实测判定；GPU 端本轮没有原型，只能作为机制分析与未知项保留。

## 3. 直接映射到 E1–E11 的建议

以下每项均以 PLAN 的暂定基线与判据为准。所有候选必须先通过逐样本往返，再进入吞吐与码率对比；bpp 必须包含帧头和标签。

### E1 逐像素 QOI/QOY 对照 vs 16 样本分量块

【证据】QOI 的逐像素 INDEX/RUN 可以在任意像素位置命中，QOI 的 DIFF 与 LUMA 也是逐像素的；16 样本块把标签摊薄到 0.5 bit/样本，RAW 的额外开销也只有 0.5 bit/样本，而 QOI RGBA 最坏情况达 40 bit/像素（README 的 noise_4ch 为 39.969）。但是块内的 INDEX 只能匹配与 16 样本边界对齐的整块，RUN 也只能在整块相等时使用，小的透明图标、文字或短色块可能被 16 样本粒度错过。QOY 的 2×2 块是介于两者之间的独立数据点，但其采样与通道结构不同，不能代替 E1 的受控比较。[qoi.h](../../../third_party/qoi.h#L415-L475)、[qoy.h](../../../third_party/qoy.h#L313-L400)。

【建议】保留「逐像素 QOI/QOY 作为诊断对照，16 样本分量块作为候选基线」。E1 在相同 RGB/RGBA 输入上对照 QOI 与块原型；YUV 4:2:0 只对照 QOY。按 photo、ui、gradient、noise、alpha 分别报告 bpp、编码与解码 cycles/输入字节、吞吐与码率分解。重点看两类交叉：noise/照片中块原型的 RAW 开销是否远低于逐像素；UI/alpha/少色图中逐像素 INDEX/RUN 是否明显优于 16 样本块。基于现有数据，不能先验淘汰逐像素路径；若块原型在 UI 类也接近逐像素，才考虑统一码字。

### E2 残差分布与位宽（DIFF2、DIFF4、仅 DIFF4、RAW）

【证据】QOY 的联合位宽元组证明 2–8 bit 的差分档位在图像块中有应用价值，但它把多通道打包在固定元组中，且没有 16 样本粒度。QOI 的 DIFF 是一字节内的 3×2 bit（三种残差共用一字节），LUMA 则是 G 6 bit、R−G/B−G 4 bit 的较宽档位；WebP 与 JPEG XL 使用熵编码或混合整数编码来覆盖重尾残差。[qoy.h](../../../third_party/qoy.h#L606-L633)、[qoi.h](../../../third_party/qoi.h#L142-L165)、[RFC 9649 §3.6](https://www.rfc-editor.org/rfc/rfc9649.html)、[JPEG XL 论文 §8](https://arxiv.org/html/2506.05987)。

【建议】E2 首先复现 PLAN 要求的每块落入 RUN/INDEX/DIFF2/DIFF4/RAW 的占比与精确字节数。若 `photo/nv12` 的 DIFF2 仅 0.27%，不能据此删掉 DIFF2，因为 UI、文字和渐变可能不同。保留「仅 DIFF4」作为直接对照，回答 DIFF2 的标签空间和编码分支是否值得。另在统计分析中计算一个反事实：若存在 3 bit、5 bit 或逐分量独立位宽，能有多少块从 RAW 降到差分，能省多少字节、需要增加多少种标签与测试分支。只有该收益在多个类别上稳定且足以抵消复杂度，才考虑增加档位；不能仅因 QOY 有更多档位就增加。

### E3 字典：无、直接映射 64、FIFO 64

【证据】QOI 的 64 槽 4 B 像素索引在全帧持续更新；WebP 使用最多 2048 项的乘法哈希颜色缓存，只查一次、无冲突解决，并且每个像素都插入；QOI Next 的 64 槽 16 B 块字典是 1 KiB，基线只在完整 DIFF 与 RAW 后写入。尚无外部资料直接测量 16 样本对齐块字典的命中率或碰撞率。[qoi.h](../../../third_party/qoi.h#L87-L95)、[RFC 9649 §3.6.2.3](https://www.rfc-editor.org/rfc/rfc9649.html)、[qoi-next-plan.md](../../../qoi-next-plan.md#L199-L201)。

【建议】三态对照是必要的，先由统计与原型一起报告：各模式的块占比、字典写入与命中次数、每次写入的覆盖/碰撞数、有效槽数、命中省下的字节与 1 B INDEX 标签的净收益。另加一组「诊断性写入策略」：PLAN 基线只写 DIFF/RAW，建议同时测「所有完整块都写入」或「RUN/INDEX 后也写入」的潜在命中，尤其是 UI/渐变与透明图；若收益大，应让 lead 决定是否修改基线同步规则，而不是在原型里偷偷改。FIFO 的编码器查找成本与解码器成本要分开报；FIFO 解码器不需重算哈希但需要维护写指针，直接映射的解码器每次 DIFF/RAW 都要计算哈希。现有 WebP 证据只支持「直接映射在速度优先的生产格式中有位置」，不支持「直接映射一定比 FIFO 命中率高」，命中率仍是未知项。

### E4 RGB 跨通道变换 G、R−G、B−G

【证据】WebP 的 Subtract Green 与 Color transform、JPEG XL 的 RCT（含 SubtractGreen 形式与 YCoCg-R）都把颜色去相关作为可逆预处理；QOI 的 LUMA 已经用 G 与 R−G/B−G 的残差关系。未见外部资料在 16 样本、2/4 bit 分档和模 256 回绕下比较开启与关闭的结果。[RFC 9649 §3.5.2–3.5.3](https://www.rfc-editor.org/rfc/rfc9649.html)、[JPEG XL 论文 §5.1.1](https://arxiv.org/html/2506.05987)、[qoi.h](../../../third_party/qoi.h#L142-L165)。

【建议】按 PLAN 只在 RGB 上做受控开关：变换域为 `G、R−G、B−G`（模 256），A 不变，左值与字典都在变换域维护，解码后逆变换还原。对 photo、ui、gradient、alpha 分别报告 RAW 占比、各档位占比、bpp 与编解码耗时。需注意变换是双射，但可能把 UI 中原本很小的 RGB 差分变成较大的 `R−G/B−G` 变化，反之亦然；因此必须按类别看，不要只看照片。若开启后仅照片有轻微收益而 UI/透明图明显变差，应评估是否由头字段开关（须由格式版本或帧头确定）或淘汰，不能让编解码器各自约定。

### E5 块大小 8/16/32 的码率代理或原型对照

【证据】没有找到直接比较 8/16/32 个连续样本固定位宽块的外部研究；PNG 的按行过滤器、WebP 的预测模式平方块、JPEG XL 的组是不同维度的粒度，不能代替 E5。仓库内可用的证据是 1.4 节成本算术，以及 `photo/nv12` 上全组同 DIFF4 比例随组长度下降（4、8、16、32 块分别为 80.4%、69.2%、49.5%、23.4%）——后者针对的是「共享标签的组长度」，不是 E5 的块大小，但说明更长的聚合对同模式更不友好。[qoi-next-plan.md](../../../qoi-next-plan.md#L224-L228)。

【建议】先由统计工作流用真实残差分布计算 8/16/32 的精确成本模型（标签 + 各档载荷 + 尾块），再决定原型是否值得增加两个块大小。由于块大小影响码流语法与完整性的几何边界，应作为实验开关并在报告中说明非定稿。观察指标除了 bpp 和解码速度，还要看 RAW 升档率、DIFF2/DIFF4 占比和尾块成本。若 8 或 32 只在某一类图像上赢，而 16 在全部类别上无显著劣势，优先保留 16 以控制实现与规范复杂度。

### E6 4:2:0 下行 Y 的 LEFT、UP、UP_LEFT、Gradient、Average、Paeth

【证据】PNG 五种过滤器与 12.7 节的自适应建议；JPEG-LS MED（clamped gradient）与 LOCO-I；WebP 14 种预测器；JPEG XL 作者对 Select、Gradient 与 Weighted 的适用场景判断。PLAN 已将实验限定于 4:2:0 的下行 Y，使用当前组已解码的上行片段与跨组保留的上一上行样本，以限制历史数据。[PNG §9/§12.7](https://www.w3.org/TR/png-3/)、[JPEG XL 论文 §5.2.3](https://arxiv.org/html/2506.05987)、[qoi-next-plan.md](../../../qoi-next-plan.md#L265-L282)。

【建议】优先顺序：先做 LEFT、UP、Gradient 的固定预测器对照，再做 UP_LEFT、Average、Paeth。Gradient 与 Paeth 是平滑区域与边缘预测的主要候选；UP 与 UP_LEFT 是唯一不使用当前行左值 L 的两个候选（UP 只用 U；UP_LEFT 只用左上样本，组首的 UL 为跨组保留的上一上行末样本），因此在解码依赖上有额外吸引力：下行 Y 在每个当前组的上行已经还原后，UP 与 UP_LEFT 可以按列并行，而 LEFT、Gradient、Average、Paeth 仍有当前行内的 L 依赖。这一点应与 GPU/多线程机制分析一起记录，但本计划仅以 CPU 实测比较码率和耗时。Average 的 `floor` 与 Paeth 的平局顺序按 PNG 语义实现；Gradient 按 PLAN 用有符号 32 位中间值且不截断。JPEG-LS 的 MED 是 clamped Gradient，不应与 PLAN 的 Gradient 混用；若 Gradient 有希望，可额外做一个仅诊断的 clamped 变体。实现时还需照顾组首、组尾、上下行边界及跨组 UL 的保留；缺邻居回退 LEFT 的规则要统一。

### E7 编码器 RAW 跳步

【证据】LZ4 的 acceleration 是「编码更快、压缩更差」的成熟先例，且属于 encoder-only 的内部搜索策略；[lz4.h](https://github.com/lz4/lz4/blob/dev/lib/lz4.h)。PLAN 对 RAW 跳步的约束是：连续多次 RAW 后，在后续 2、4、8 个块逐步降低探测，定期恢复；被跳过的块仍输出 RAW 并同步字典。[qoi-next-plan.md](../../../qoi-next-plan.md#L258)。

【建议】只实现为编码器策略，保持解码语法完全不变；这使它不会增加参考实现解码行数和解码分支。对 noise、photo、gradient、UI 分别报告编码吞吐、总耗时与 bpp 代价，并确认跳步期间写入字典的规则与正常路径一致。由于 RAW 跳步只省掉分类与哈希匹配，若复制或位宽选择本身占主导，加速会有限（PLAN 已提示）；它也不会直接提高解码吞吐。若跳步只在 noise 上明显加速且码率损失可控，可保留为可选编码器策略而非格式必需项。

### E8 组级长匹配（同左侧完整组重复）

【证据】LZ4 用长度扩展的 match 以少量字节覆盖长重复，但可回溯 64 KB；WebP 与 JPEG XL 的 LZ77 主要覆盖游程与局部重复，JPEG XL 的 LZ77 窗口可达 2^20 个符号、且作者认为更大重复适合用 Patches；QOY 的 RUN_X 一次覆盖最多 32897 个 2×2 块，QOI 的 RUN 最多 62 个像素。[LZ4 Block Format](https://github.com/lz4/lz4/blob/dev/doc/lz4_Block_format.md)、[JPEG XL 论文 §8.1.4](https://arxiv.org/html/2506.05987)、[qoy.h](../../../third_party/qoy.h#L403-L435)。

【建议】先用统计回答「按左侧相邻完整组重复的连续长度分布和可节省字节」，再决定是否做原型。E8 的原型必须明确：只比较左侧完整组，不跨行首、不跨 Slice、尾组断开；命中的重复组是否仍写入字典、左值如何更新，要与解码器可独立按标签还原一致。它可用的距离只有一个扫描组（约 48–160 B），而 LZ4 可回溯 64 KB，两者相差约两到三个数量级；预期只在 UI 的重复控件、规则渐变或平铺图案中有效，照片与噪声很可能没有收益。若重复组比例很低，应直接淘汰或仅留统计结论，避免为窄收益增加标签、计数与字典同步规则。

### E9 Slice（8/16/32 行）单线程代价与多核扩展

【证据】LZ4 frame 明确写出：块依赖提高压缩率，尤其是小块时，但会使随机访问与多线程解码不可能；JPEG XL 组可独立解码并由 TOC 给出偏移，Modular 组大小可选 128/256/512，作者指出组边界会带来首行/首列预测损失与变换效率差异。[LZ4 Frame Format](https://github.com/lz4/lz4/blob/dev/doc/lz4_Frame_format.md)、[JPEG XL 论文](https://arxiv.org/html/2506.05987) §2.3.3、§3.2、§9.1.2。

【推断】Slice 同时改变两件事：并行任务边界与压缩状态边界。按行重置左值使每段首块失去跨段预测；按段重置 64 槽字典使每段重新预热；RUN 与 E8 长匹配也不能跨段。每段还有容器索引/偏移开销。对于 1024×1024 图像，PLAN 的 2,000–4,000 MP/s 目标分别对应整帧约 0.52–0.26 ms 的解码时间；在这种规模上，线程创建、唤醒、汇合等成本和内存带宽可能主导，多核扩展未必接近线性。应按 8、16、32 行分别报告单线程 bpp 代价、单线程解码相对单 Slice 的损失、2/4/8 线程的绝对耗时与加速比、每段索引字节数、最大负载不均衡。建议同时用 3840×2400 的辅助真实图验证，否则 1024×1024 的亚毫秒帧不能外推到大图。

【建议】先保留 Slice 为最优先的并行机制；Tile 仍按 PLAN 暂缓。E9 的 CPU 基准应包含线程池复用，也建议报告「按帧并行」与「按 Slice 并行」两种方式：批量小图时按帧并行不需要为格式增加 Slice 状态；单张大图才需要 Slice。Slice 段数与行数、采样网格对齐（4:2:0 的色度行）和末段规则要作为格式/测试项明确。若 Slice 压缩率损失很小而多核扩展明显，再考虑纳入格式；若 1024×1024 单帧不加速但大图加速，应按目标场景决定，不要用单帧否定整个机制。

### E10 局部 Tag 分离（16/32 码字）

【证据】GDeflate 通过 32 条交错的独立子流获得最多 32 路并行；GPU Huffman 解码依赖码字自同步与前缀和来定位变长码字；Blelloch 的前缀和是并行定位的标准工具。尚无直接文献证明「每个码字标签前置成组」能加速 QOI 风格的 CPU 或 GPU 解码。[GDeflate 文档](https://docs.nvidia.com/cuda/nvcomp/gdeflate.html)、[Huffman on GPUs](https://dl.acm.org/doi/10.1145/3225058.3225076)、[Blelloch 1990](https://kilthub.cmu.edu/articles/journal_contribution/Prefix_sums_and_their_applications/6608579/1)。

【推断】局部 Tag 分离的收益与代价需要分开测。CPU 单线程顺序解码中，读到标签就已知该码字长度，本来可以直接读取后面的载荷；先把 16/32 个标签集中再按前缀和跳到载荷，反而多一次按组扫描标签与缓冲的步骤，且让标签与对应载荷的局部性变差，因此预计单线程要么中性、要么负收益，必须由 E10 验证。只有希望批量预取标签、用 SIMD 做长度分类或无分支分发时，才可能在同一组内取得收益。对于编码器，标签必须先于载荷写出；如果输出是只写流，则要么为当前标签组预留位置，要么在内存中暂存一组（最多 32 个码字的分类结果与载荷，上界约 32×(1+16)=544 B，再加上遍历多个几何扫描组所需的有界输入窗口），这仍是宽度无关的固定内存，但比基线只保存一个扫描组更大，报告里必须计入这部分暂存和额外拷贝。标签组不能跨 Slice，末组长度由几何推断。

【建议】E10 在 CPU 上先做标量与 SWAR 两种标签解析的单独微基准，再接入完整解码；对照「连续码流」「仅局部 Tag」「仅 Slice」「两者组合」。记录标签读取、长度表/前缀和、载荷寻址、分支预测失败、工作内存峰值（含标签组缓冲）与解码时间。GPU 端只给出 warp 级机制设计：lane 负责标签、查长度表、exclusive scan 得偏移；不要在没有内核与端到端测量的情况下写成预期加速比。若 CPU 单线程无收益、GPU 端在可预见版本也没有实现条件，E10 应停在原型与机制分析，不进入定稿格式。

### E11 SWAR 批量位运算解码 vs 标量

【证据】PLAN 的既有微基准中，64 位 SWAR 在相同码率下解码 1328 MP/s，低于标量的 1591 MP/s。[qoi-next-plan.md](../../../qoi-next-plan.md#L230-L238)。这是对本计划直接的反例：更宽的批量操作没有自动转化为更高吞吐；可能与拆包、掩码、水平差分依赖或编译器生成代码有关，原笔记未定位。

【建议】E11 只作为 C++/标量实现的优化实验，不改变码流，也不进入纯 C 参考实现预算。先在标量基线稳定后，将 DIFF4 的 16 个差分还原作为独立内核比较标量前缀和与 SWAR 前缀和，再看反汇编与寄存器压力；AArch64 NEON 等架构专用路径也应在可移植 C++14 稳定后再考虑。由于 PLAN 已有 SWAR 落后于标量的测量，E11 需要给出可复现的收益来源，而不能以「SIMD/SWAR 更快」先验立项。

## 4. CPU 与 GPU 两端方案机制分析

### 4.1 Slice：CPU 与 GPU 的共同并行粒度

【推断】把图像按 8/16/32 行切成水平条带，每个 Slice 重置预测与字典状态；CPU 各线程解码不同 Slice、写入互不重叠的行区间，不需要逐样本同步；GPU 可以把 Slice 作为独立任务或线程块。它的主要优点是规则简单、不改变单行内顺序访问、可直接写入目标行；主要代价是边界重置、每段字典预热、E8 不能跨段以及索引/容器开销。LZ4 frame 的独立块与 JPEG XL 的独立 group 都说明「独立可解码」是常见并行化手段，但两者也都明确指出边界会损失压缩率或需要选择组大小。

【推断】对 1024×1024 单帧，切片越多，任务越细但每段工作量越小；当单帧总解码时间小于 1 ms 时，线程调度与内存带宽可能比核心计算更显著。Slice 的线程数扩展应以绝对时间与 P50/P95 报告，而不是只报加速比。GPU 上还有负载不均衡问题：同一行数下，噪声 Slice 的 RAW 拷贝工作与平坦 Slice 的 RUN 分支工作差异大，需要足够的 Slice 数量或动态调度。

### 4.2 局部 Tag 分离：先定位，再还原

【推断】局部 Tag 的基本流程是：先读取组内 N 个标签（N 为 16 或 32，末组更少），由标签查长度表得到每个码字的载荷字节数；对长度做排他前缀和，得到每个载荷在组内的偏移；随后按顺序还原像素。CPU 单线程仍需要按顺序遍历码字，但可以利用一次读入的标签批量决定分支，减少逐标签从码流读取时的分支；代价是标签与载荷分离导致的访问模式变化与额外缓冲。GPU 上可以让一个 warp 处理一个标签组：lane 读取标签、计算长度、做 warp 前缀和，再生成各载荷指针；但这只是把「定位」并行化，真正的像素还原仍要处理 L 依赖与字典读写依赖。GDeflate 和 GPU Huffman 的经验说明：要让 GPU 获得大幅并行，通常需要让数据本身具备更大的独立性（32 条子流）或利用码字的可并行结构（自同步）；QOI Next 的局部标签分离没有改变码流中块的基本顺序，因此不能仅凭这两项文献预期同样的加速。

【格式约束】局部 Tag 组只应改变组内标签与载荷的排列，不重置预测和字典；组边界不能跨 Slice；末组由剩余码字数确定；16/32 码字组可能跨越多个几何扫描组（例如 RGB 每个 16 像素组有 3 个分量码字、4:2:0 无 A 每个 32×2 组有 6 个码字），因此解码器必须按几何算出剩余码字数并处理组内短尾。编码器要写出「先标签、后载荷」，对只写流需要暂存或预留；这些都必须写入实验原型说明，不应悄悄改变基线语义。

### 4.3 GPU 推理流水线中的位置

【推断】从冷数据到推理的路径至少包括：压缩码流从主机/H2D 到设备、GPU 解码到设备内存、预处理与推理、同步。GPU 端解码若必须把结果回传 CPU 再上传，收益会被传输抵消；只应由基准任务在设备端或其他阶段验证。QOI Next 若只把 Slice 作为独立任务、把局部 Tag 作为寻址手段，GPU 需要处理的是每 Slice 内的串行 LEFT 预测与字典状态；因此较现实的并行组合是：按 Slice 跨线程块并行，在 Slice 内对用 UP/UP_LEFT 的 4:2:0 下行 Y 做按列并行，对 RAW 块做合并拷贝，对 RUN 块做批量写出。INDEX 字典与当前行左值使进一步并行受限。

【未知】本轮没有 GPU 原型、设备内核或端到端推理数据。上述均为机制推断，不能报告 GPU 吞吐、延迟或相对 CPU 的加速比；若需要 GPU 结论，应先固定模型、批大小、预处理与计时边界，再验证逐样本输出与完整流水线 P50/P95。

## 5. 候选取舍建议

| 类别 | 候选 | 建议 | 依据或退出条件 |
|---|---|---|---|
| 保留并优先实测 | 16 样本分量块、RUN/INDEX/DIFF2/DIFF4/RAW 基线 | 保留 | 成本算术与 PLAN 探索统计支持；E1 与逐像素对照后再决定是否统一 |
| 保留并优先实测 | 字典三态（无/直接映射/FIFO） | E3 核心对照 | WebP 直接映射缓存、QOI 持续索引；写入频率差异必须单独统计 |
| 保留并优先实测 | RGB 跨通道变换 E4 | 做开关实验 | WebP/JXL 颜色去相关先例；必须按 UI、照片等分别看 |
| 保留并优先实测 | E6 中的 UP、Gradient、Paeth，其次 UP_LEFT、Average | 先固定预测器后考虑自适应 | PNG/JPEG-LS/WebP/JXL 先例；UP 与 UP_LEFT 还能减少行内依赖；Gradient 不截断与 MED 区分 |
| 保留并优先实测 | Slice E9 | 最优先并行机制 | LZ4/JXL 独立分组先例；同时报告单线程代价、绝对耗时与大图扩展 |
| 条件保留 | DIFF2 及仅 DIFF4 对照 E2 | 先统计、后原型 | `photo/nv12` 的 DIFF2 0.27% 不能外推；若仅照片低收益而 UI 有收益，不应简单删除 |
| 条件保留 | 块大小 8/32 E5 | 先做成本模型 | 无直接外部对照；边界复杂度高，需多类别稳定收益 |
| 条件保留 | RAW 跳步 E7 | 只做 encoder-only | LZ4 acceleration 先例；若复制/哈希主导则收益有限 |
| 条件保留 | 组级长匹配 E8 | 先统计重复组，再决定是否实现 | 仅左侧组，覆盖远小于 LZ4/JXL；收益可能局限于 UI/规则图案 |
| 条件保留 | 局部 Tag E10 | CPU 微基准 + 机制分析，不预设加速 | 顺序解码本已直接知道载荷长度；收益主要看并行/批量路径 |
| 条件保留 | SWAR E11 | 标量稳定后再试 | 既有测量中 SWAR 慢于标量；须解释代码生成与依赖 |
| 本阶段不适配 | 全局熵编码（ANS/Huffman）、整帧直方图 | 淘汰 | 需要预扫描/回填或外部表、两遍统计，违背单遍与两页/预算；且不在 E1–E11 范围 |
| 本阶段不适配 | JPEG XL 的 MA tree、Weighted 自校正、Palette/RCT 链 | 淘汰 | 需要图像级变换声明、与行宽成正比状态或复杂上下文；超出固定内存与规范预算 |
| 本阶段不适配 | LZ4/WebP/JXL 级大窗口 LZ77（64 KB–4 MB） | 淘汰 | 固定内存允许的是 1 KiB 字典与可选局部左侧匹配，不是全局回访；E8 只能验证窄版本 |
| 本阶段不适配 | GDeflate 式 32 子流重排、GPU 专用码流 | 暂缓 | 会显著改变格式与编码器，先验证 Slice 与局部 Tag；没有证据前不进入格式 |
| 本阶段暂缓 | Tile（矩形分块） | 暂缓 | PLAN 已列；JXL 的二维组有边界/变换原因，QOI Next 需先看 Slice 是否满足 |

## 6. 未知项与证据缺口

1. 没有检索到直接研究「16 样本对齐的 1 KiB 块字典」「2/4 bit 固定档位 vs 熵编码」「局部 Tag 在 QOI 式逐样本预测下」的公开论文或标准；本计划的 E2、E3、E5、E10 必须自己提供统计或原型数据。
2. README 的 QOI/QOY/LZ4 数字来自参考机与仓库生成图；本机 WSL 的 CPU、liblz4 与 GCC 版本不同，必须按 PLAN 在同机、同输入、同绑核条件下重新测量，不能用本笔记的表格替代基准。QOI 与 QOY 的生成图集合不同，不能跨表比较具体 bpp 或 MP/s。
3. PNG、JPEG-LS、WebP、JPEG XL 的预测器收益都与各自熵编码器或行级选择机制绑定。E6 能确认的是固定预测器在 QOI Next 的 2/4 bit 分档与 4:2:0 下行 Y 上是否改善残差分布与总码率，不能直接继承其压缩率结论。
4. 现有 `photo/nv12` 统计只有一张合成图；真实图只有辅助诊断作用。E3 的命中率、E5 的最优块大小、E6 的最佳预测器都必须按 photo、ui、gradient、noise、alpha 以及实拍/屏幕内容分开报告，样本不足时明确标为探索性。
5. 多线程在该 WSL2 环境中的线程调度、绑核与虚拟化开销未知；单帧 1024×1024 的扩展性可能弱于大图或批量帧。GPU 端完全没有本轮原型，所有 GPU 吞吐与端到端收益都未验证。
6. 关于「直接映射 vs FIFO」，外部只有 WebP 的颜色缓存（直接映射、无冲突解决）和 QOI 的持续索引可作工程先例，没有 16 B 块条目的可迁移测量；最终取舍以 E3 的碰撞/命中/速度数据为准。
7. 本笔记的外部页面访问日期为 2026-12-24；NVIDIA 文档中的 codec 列表与 README 可能随版本变化，引用时保留版本语境，不把未列出的 GPU 支持当作既有事实。

## 7. 来源索引

本地来源：[qoi-next-plan.md](../../../qoi-next-plan.md)、[docs/qoi-next-spec.md](../../../docs/qoi-next-spec.md)、[PLAN.md](../PLAN.md)、[progress.md](../progress.md)、[third_party/qoi.h](../../../third_party/qoi.h)、[third_party/qoy.h](../../../third_party/qoy.h)、[docs/design.md](../../../docs/design.md)、[docs/qoypp-design.md](../../../docs/qoypp-design.md)、[benchmark/README.md](../../../benchmark/README.md)、[README.md](../../../README.md)。

外部来源：

- [W3C PNG Specification (Third Edition)](https://www.w3.org/TR/png-3/)：滤波类型、Paeth、按行选择、DEFLATE 32 KB 窗口。
- [libpng pngwutil.c](https://github.com/pnggroup/libpng/blob/libpng16/pngwutil.c)：`png_write_find_filter` 的最小绝对差启发式。
- [ITU-T T.87](https://www.itu.int/rec/T-REC-T.87/en)、[LOCO-I 论文（PubMed）](https://pubmed.ncbi.nlm.nih.gov/18262969/)、[DOI](https://doi.org/10.1109/83.855427)、[MED 公式讲义](https://eva.fing.edu.uy/pluginfile.php/354813/mod_resource/content/12/ATIPI2023-4.pdf)。
- [RFC 9649: WebP Image Format](https://www.rfc-editor.org/rfc/rfc9649.html) 与 [Google WebP 无损规范](https://developers.google.com/speed/webp/docs/webp_lossless_bitstream_specification)。
- [JPEG XL 论文（2025）](https://arxiv.org/html/2506.05987) 与 [libjxl xl_overview.md](https://github.com/libjxl/libjxl/blob/main/doc/xl_overview.md)。
- [LZ4 Block Format](https://github.com/lz4/lz4/blob/dev/doc/lz4_Block_format.md)、[LZ4 Frame Format](https://github.com/lz4/lz4/blob/dev/doc/lz4_Frame_format.md)、[lz4.h](https://github.com/lz4/lz4/blob/dev/lib/lz4.h)。
- [NVIDIA nvImageCodec](https://github.com/NVIDIA/nvImageCodec)、[nvImageCodec 文档](https://docs.nvidia.com/cuda/nvimagecodec/index.html)、[GDeflate 文档](https://docs.nvidia.com/cuda/nvcomp/gdeflate.html)。
- [Massively Parallel Huffman Decoding on GPUs（ICPP 2018）](https://dl.acm.org/doi/10.1145/3225058.3225076)、[Blelloch, Prefix Sums and Their Applications](https://kilthub.cmu.edu/articles/journal_contribution/Prefix_sums_and_their_applications/6608579/1)。

