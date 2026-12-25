# QOI Next 第三轮验证（按 review）

本报告承接用户 review 后的 [docs/qoi-next-validation-2.md](qoi-next-validation-2.md)、[docs/qoi-next-evaluation.md](qoi-next-evaluation.md) 与 [research/qoi-next/PLAN.md](../research/qoi-next/PLAN.md) 的「第三轮验证」。本轮先测固定 YUV 4:2:0 `photo/nv12` 的码率/速度同一验收：同模式共享标签 N=6、精简位宽组合、严格单遍字典、E10 隐式批长/前缀和，以及 CUDA 同构建 CPU hotpath/索引/显存/端到端；另扩充验证素材。各工作流详细报告见 [shared-tag/REPORT.md](../research/qoi-next/shared-tag/REPORT.md)、[lean-tiers/REPORT.md](../research/qoi-next/lean-tiers/REPORT.md)、[single-pass/REPORT.md](../research/qoi-next/single-pass/REPORT.md)、[tag-sep/REPORT.md](../research/qoi-next/tag-sep/REPORT.md)、[cuda-round3/REPORT.md](../research/qoi-next/cuda-round3/REPORT.md)、[corpus/REPORT.md](../research/qoi-next/corpus/REPORT.md)。

## 结论摘要

- **精简档位 `{2,4,5}` 在安静条件下首次同时满足原目标**：`photo/nv12` 固定 1024²、无字典/无 alpha/单 Slice/LEFT/32 B 头下，码流 908,650 B = **6.9324 bpp**；三轮 25 样本解码中位数 **2524.3 / 2525.5 / 2653.3 MP/s**，`photo/i420` 为 **2732.1 / 2359.0 / 2436.3 MP/s**，两者三轮均 ≥2,000 MP/s（安静 loadavg 0.59–0.65）。并发负载 2.7–3.3 下正式记录中无策略能三轮均 ≥2 G，`{2,4,5}` 仅 2/3；应把安静结果视为候选通过、仍需独立复测。
- **同模式共享标签 N=6 也达到码率+速度判据，但只在 DIFF4 密集内容上成立**：`photo/nv12` 三轮解码中位 **3018.4 / 2896.6 / 3045.5 MP/s**，码流 876,506 B = **6.6872 bpp**；加整组 RAW 为 876,452 B = 6.6868 bpp、2797.7 / 2681.8 / 2914.3 MP/s，均三轮达标。对照组 `{2,4}` 逐块 7.1282 bpp 超出 7 bpp。该机制在 UI、gradient、真实 win_img28 上反而增大 bpp（+5.4%/+4.2%/+2.2%），因为这些内容全 DIFF4 组仅 0/0/0.72%；应作为内容相关的可选模式，而不是普适默认。
- **多档位的代价已被精确拆分**：安静复测中 `{2,4,5}` 只比 `{2,4}` 多约 10% 指令（3.01 对 2.73 instr/B），速度约 2525 对 2684 MP/s；`{2,3,4}` 主要因 DIFF3 分支变慢（1/3 轮 ≥2G，中位 1993.5），`{2,3,4,5}`（2/3）与完整 `{2,3,4,5,6}`（0/3，中位 1963.3）未稳定达标。删除 6 bit 对 `photo/nv12` 无码率影响（T6=0），对真实 win_img28 420 仅 +0.0976 bpp、生成 alpha 仅 +0.0142 bpp。
- **旧 hotpath 的 direct/FIFO 高速度包含乐观字典省略，不属于严格单遍/不可回退路径**。严格单遍（每个 DIFF2/DIFF4/RAW 正常写字典）下，`photo/nv12` 无 INDEX 流 strict direct/FIFO/none 为 **933.7 / 2683.8 / 2953.7 MP/s**，而旧 hot 乐观值为 **2968 / 3028 / 3064**；FIFO 的 3.0 G 主要来自跳过 98,304 次字典写。首 INDEX 位于 99% 时旧 hot FIFO 降到 1566 MP/s（约为 strict 2947 的 0.531×），旧 hot direct 734 对 strict 966（0.78×）；旧 hot 只适合可回退的整帧接口诊断，不能用于流式/不可回退输入或“严格单遍”验收。真实流首 INDEX 很早（win_img28 0.014%）时 strict≈hot，但真实 4K 只有 none 稳定 >2 G（strict none 2030–2161、FIFO 1738–1853、direct 846–986）。
- **E10 局部标签：隐式批长做到零字节开销，但 CPU 单线程更慢；前缀和定位本身很快，不还原像素**。基线连续 A 934,312 B、3458 MP/s；显式 B16 940,456 B、2537；隐式 C16 934,312 B、2364；前缀和 D16 934,312 B、1950；C32 2491、D32 2018 对 A 3458（photo/nv12，三轮中位）。D-locate16/32 仅 100.8 µs（约 10.4 G MP/s 等效，只做批目录/偏移定位）。切片单线程无稳定收益；真实图 C 与 A 同字节但更慢。结论：当前范围不进入 CPU 定稿格式；若做 GPU 路径，C 隐式批长 + D 批定位是候选基础。
- **CUDA 同构建复核收小了上一轮收益，并给出明确内存/索引结论**：同一 Windows Clang 22.1.8 CUDA 二进制中，`photo/nv12` GPU compact 全解析+CTA 端到端 333.4 µs 对同构建 CPU `qnhot` 解码→H2D 原图 491.5 µs（1.47×），但同构建 CPU 仅解码 322.5 µs 已快于 GPU compact；`win_img28/nv12` GPU compact+chains 2062.0 µs 对 CPU 6213.0 µs（3.01×），而非旧报告中相对 `qnfast` 的 4.4–4.9×。**若容器/Slice 外部提供行偏移**，GPU 端到端进一步降到 photo 146.5 µs（3.35×）、win_img28/nv12 1043.1 µs（5.96×）、win_img28/i420 1020.8 µs（6.48×）、win_img0/nv12 894.0 µs（6.37×）。`win_img28` 紧凑化解析 **1029.5 µs** 与解码 kernel 594.7 µs、码流 H2D 549.3 µs 同量级，是主瓶颈。峰值显存：紧凑化解码 331.02 MiB（其中跳表/索引 311.83 MiB），仅用外部行偏移时 **19.19 MiB**；含固定后处理代理时 541.96 MiB。
- **固定后处理代理不是真正模型推理**：Windows 无 torch/onnxruntime/tensorrt，也无模型夹具；本轮用固定 GPU 消费者（NV12/I420→RGB float + 3×3 卷积 + ReLU）代理。`photo/nv12` compact+consumer 421.7 µs 对 CPU hot+consumer 711.4 µs；`win_img28/nv12` 2788.4 µs 对 6978.6 µs；external+consumer 为 233.6 / 1734.1 µs。这些数字不能替代真实推理网络。
- **D2H 只切换拷贝后的增量**：同一路径 compact+chains 在 `win_img28/nv12` 从 2062.0→3339.0 µs（+1277.0），external+chains 1043.1→2409.1 µs（+1366.0）；photo compact+CTA 333.4→521.4 µs（+188.0）。输出留显存时不应当作 D2H 开销，旧版不同路径的耗时差也不能归因于 D2H。
- **素材从 3 张真实输入扩充到 37 项验证集（126 raw 文件、991.7 MB，ignored）**：17 张本机系统壁纸（含 6400×4000、3840×2401、3839×2400、3841×2400 等）、1 张用户截图、8 个真实系统透明 PNG 图标/插画/卡片、11 个确定性合成夹具（UI/代码/图表/透明文字/alpha 渐变/sprite/图标）。v3 基线：i420 全 37 项加权 base 3.6383→{2..6} 3.3214 bpp（−8.7%）；真实壁纸 i420 base 中位 3.341 对 QOY 2.660；RGBA 15 项中 QOI 在 13/15 小于块基线（仅 alpha_ramp/radial 两项块胜）；合成 UI QOI 0.69–1.33 对块 4.26–5.61 bpp。仍无真实桌面 UI 截图、真人像/实物、本地视频帧（ffmpeg 有但未找到视频文件），且扩展集尚未用于新候选复测。

## 1. 验收口径

按 review 后的 PLAN：固定 1024×1024 生成 `photo/nv12`（及 I420）、LEFT、无字典、无 alpha、单 Slice、16 样本块、32 B 头、保留 RUN/RAW；同一程序/编译参数/缓冲复用，绑核、预热、25 样本/轮、独立 3 轮，逐轮中位≥2,000 MP/s 且同码流 6–7 bpp 记为稳定达标。编码需对每种输入比较 LZ4 Frame level 0 的耗时、instr/B、码流字节，三项均低才记编码达标。并发负载下的结果保留为正式记录，另做安静复测。

## 2. 同模式共享标签 N=6（shared-tag）

实现与码流见 [shared-tag/REPORT.md](../research/qoi-next/shared-tag/REPORT.md)。固定 4:2:0、无字典、无 alpha、LEFT、16 样本块、32 B 头，N=6 对应一个 32×2 扫描组（上 Y 左右、下 Y 左右、U、V）；每组 1 B 组头，全 DIFF4 时省 6 个原标签并顺序写 6×8 B 载荷；混合组保留原标签+载荷；不完整几何组按逐块语法。编码每次只暂存一个扫描组（BlockRec 108 B + UV 32 B），Writer 只追加、无回填；解码左状态 4 B、静态 LUT 1 KB。验证 **33,875 checks / 0 failures**：标量/SIMD 全几何一致、26/26 条 {2,4} payload 与 prototype 相同、16,493 条截断前缀、NV12/I420、奇数尺寸/尾块、页尾保护、容量/损坏/容量精确。

| 流（photo/nv12） | 字节 | bpp | 相对 {2,4} | 三轮解码中位（MP/s） | 判定 |
|---|---:|---:|---:|---|---|
| {2,4} 逐块基线 | 934,312 | 7.1282 | — | 3046.4 / 2471.3 / 3099.5 | 超 7 bpp，不过码率判据 |
| 共享 N=6 | 876,506 | **6.6872** | −57,806 B / −0.4410 bpp | **3018.4 / 2896.6 / 3045.5** | 三轮≥2G 且 6–7 bpp：**达标** |
| 共享 N=6 + 整组 RAW | 876,452 | **6.6868** | −57,860 B | **2797.7 / 2681.8 / 2914.3** | **达标**（photo 有 9 个全 RAW 组） |

I420 趋势相同：shared 2967.9 / 2068.2 / 2666.1、sharedraw 2967.1 / 2008.8 / 3018.4（6.6872/6.6868 bpp），三轮均≥2G 但 round2 仅余 0.4–3.4%。组统计：16,384 组中全 DIFF4 12,365、混合 4,019、显式标签 24,114；计算 934,312+16,384−6×12,365=876,506 B，与 PLAN 逐字节一致。

编码对照 LZ4 Frame level0：`photo/nv12` 与 `photo/i420` 三轮 base/shared/sharedraw 耗时、instr/B、字节三项均低（shared photo/nv12 三轮 649.7/753.9/617.2 µs、4.43 instr/B、876,506 B 对 LZ4 1276.4/1168.6/1054.4 µs、7.55 instr/B、1,567,492 B）。**noise/nv12 编码验收不成立**：LZ4 耗时 441.8/535.5/467.8 µs、1.06 instr/B、1,572,971 B；我方最好 sharedraw 474.4/464.3/470.0 µs、3.93 instr/B、1,589,280 B（+1.04%）。噪声码流：base 12.7502 bpp（1.0625×原帧）、shared 12.8752（1.0729×）、sharedraw 12.1252（1.0104×）；sharedraw 解码 5539.2/2752.2/5796.4 MP/s，约同轮 memcpy 的 0.270/0.492/0.354×，比逐块 RAW 快 14–35%。

**适用范围**：`ui/nv12` 2.3135→2.4385、`gradient/nv12` 2.9649→3.0899、真实 win_img28 单轮 5.4585→5.5780 bpp；这些内容全 DIFF4 组为 0/0/0.72%，分组无速度收益且增大码率。`shared-tag` 仅应在 DIFF4 密集的 content 上启用（需帧级/模式标志与单遍选择策略），不可默认；N=4/8/16/32 未实现，仅 PLAN 字节模型。

## 3. 精简位宽组合同实现（lean-tiers）

见 [lean-tiers/REPORT.md](../research/qoi-next/lean-tiers/REPORT.md)。同一 C++14 专用实现（`qn_lean_decode.hpp`/`qn_lean_encode.hpp`）比较逐块档位集合：`{2,4}`、`{2,3,4}`、`{2,4,5}`、`{2,3,4,5}`、完整 `{2,3,4,5,6}`。严格单遍、无帧头回填，标量+SIMD 交叉；`lean_codec_test` **24,191 checks / 0 failures**（20 尺寸×3 布局×3 图案×5 策略、奇数尺寸/短尾、全部截断前缀、容量、NV12↔I420、禁用标签拒绝、E2b 19 行+105 条流字节/标签全等）。photo 1024² 字节与 PLAN 完全一致。

安静复测（25 样本×3 轮，CPU2，loadavg 0.59–0.65；同二进制）：

| 策略 | bpp | photo/nv12 各轮 MP/s | ≥2G | photo/i420 各轮 MP/s | ≥2G | instr/B |
|---|---:|---|---:|---|---:|---:|
| {2,4} | 7.1282 | 2671.5 / 2683.8 / 2818.8 | 3/3 | 2991.7 / 2621.4 / 2501.4 | 3/3 | 2.73 |
| {2,3,4} | 6.7036 | 1993.5 / 1961.1 / 2161.1 | 1/3 | 2242.9 / 1830.9 / 1975.1 | 1/3 | 3.69 |
| **{2,4,5}** | **6.9324** | **2524.3 / 2525.5 / 2653.3** | **3/3** | **2732.1 / 2359.0 / 2436.3** | **3/3** | 3.01 |
| {2,3,4,5} | 6.5078 | 2026.2 / 1964.0 / 2085.1 | 2/3 | 2073.5 / 1939.3 / 2031.3 | 2/3 | 3.97 |
| {2,3,4,5,6}（full） | 6.5078 | 1963.3 / 1846.4 / 1999.2 | 0/3 | 2041.6 / 1838.3 / 1959.2 | 1/3 | 4.11 |

并发正式记录（loadavg 2.7–3.3）保留：`{2,4}` 2/3、`{2,3,4}` 0/3、`{2,4,5}` 2/3、`{2,3,4,5}` 0/3、full 0/3；**按“并发下三轮均≥2G”无策略达标**。安静条件下 `{2,4,5}` 是唯一同时满足 photo/nv12 与 i420 三轮≥2G 且 6–7 bpp 的精简组合；`{2,4}` 虽三轮≥2G 但 bpp 7.1282 超 7；`{2,3,4}`/完整组合未稳定。

编码 vs LZ4：photo/nv12、photo/i420、真实 win_img28 nv12/i420 上五种策略全部 3/3 轮耗时、instr/B、字节三项均低；UI/gradient/noise 全部 0/3（字节为 LZ4 的 34–36×/19×/1.062×；noise 耗时 1.02–1.51×）。删除 6 bit 影响（E2b 字节模型）：真实 win_img28 420 +112,428 B/+0.0976 bpp（4.7043→4.8019）、生成 yuv420 alpha +1,864 B/+0.0142、ui_4ch +0.0605、alpha_4ch/noise 0；`{2,4,5}` 相对 full 在真实 +0.5537、yuv420/alpha +0.5485 bpp。静态表：{2,4}=1024 B、{2,3,4}=1024 B、{2,4,5}=3072 B、{2,3,4,5}=3072 B、full=11264 B；无堆分配。

**其他场景**：UI/nv12 2_4=2019.6（2/3），其余 1332.7–1795.5；gradient 2120.9–2582.7（多数3/3）；noise 1380.1–1584.0（0/3）；真实 win_img28 nv12 1177–1727.5、i420 1044.8–1677.2（0/3）——原因是 RUN/RAW 仍走 cold path，hotpath 的 RUN/RAW 内联尚未合并。布局消融（15样本趋势）：默认 layout2（全部启用档位内联）对含 T5 策略 instr/B 更低（2_4_5 3.01 对 layout1 3.15），layout0 仅 DIFF4 内联明显慢。

## 4. 严格单遍字典路径（single-pass）

见 [single-pass/REPORT.md](../research/qoi-next/single-pass/REPORT.md)。从 hotpath 复制并移除 DICT_SPEC 乐观省略：strict 对 DIRECT/FIFO/NONE 都只走一次，每个 DIFF2/DIFF4/RAW 正常写字典；`single_pass_test` **104,141 checks / 0 failures**。trace 仅测试构建：所有流 tag 游标严格递增、输出交付区间 overlap=0、总字节=输出大小；无 INDEX photo/nv12 direct/fifo 字典写 98,304 次；注入首 INDEX 变体 98,303 次；win_img28 708,168（direct）/706,463（fifo）。

三轮 25 样本，CPU3，GCC -O2 SSE2（loadavg 2.9–3.2 并发；同轮配对中位）：

| 流 | strict direct | strict FIFO | strict none | 旧 hot 乐观 direct/FIFO |
|---|---:|---:|---:|---|
| photo/nv12 无 INDEX（0 个） | 933.7 | 2683.8 | 2953.7 | 2968.0 / 3027.9 |
| photo/nv12 首 INDEX 25% | 831.0 | 2308.6 | — | 841.2 / 2064.9 |
| 首 INDEX 50% | 926.4 | 2250.2 | — | 821.7 / 1965.8 |
| 首 INDEX 90% | 906.9 | 2699.7 | — | 746.5 / 1590.9 |
| 首 INDEX 99% | 966.0 | 2947.1 | — | 734.4 / 1566.2 |
| 真实 win_img28/nv12 | 888.2 | 1737.9 | 2030.1 | 822.4 / 1706.9 |
| 真实 win_img28/i420 | 846.2 | 1828.8 | 2086.8 | — |
| 真实 win_img0/nv12 | 986.3 | 1847.7 | 2161.2 | — |
| 真实 win_img0/i420 | 931.4 | 1852.7 | 2114.2 | — |

生成图 strict：photo/i420 direct871.3/fifo2683.2/none3316.2；ui/nv12 8269.5/6695.9/7543.7（首 INDEX block2）；noise/nv12 1256.1/2962.9/3653.6（无 INDEX，100% RAW）。旧 hot 在 photo/noise 的 direct/fifo 高值（3241–3469）来自跳过字典写，不可用于严格单遍；99% 首 INDEX 时旧 hot FIFO 只有 strict 的 0.531×（接近两遍），direct 0.78×；strict instr/B 各位置恒定（direct 7.18、fifo 3.02 左右）。真实流首 INDEX 很早（win_img28 block123/864000=0.014%、win_img0 block44=0.005%），strict≈hot；**真实 4K 仅 none 稳定 >2G，FIFO 1.74–1.85G，direct 0.85–0.99G**。

## 5. E10 隐式批长与前缀和（tag-sep）

见 [tag-sep/REPORT.md](../research/qoi-next/tag-sep/REPORT.md)。固定 photo/nv12、无字典、无 alpha、单 Slice、LEFT、16 样本块、32 B 头；对比 A 连续、B 显式批长（每批 1 B 计数）、C 隐式批长（几何/剩余块数推导，无计数）、D=C+前缀和批定位（D-locate 仅定位）。`tagsep_test` **22,614 checks / 0 failures**（NV12/I420、16 合成尺寸+photo 256²/1024²、奇数/短尾、标量+SIMD、Slice 8/16/32 独立解码、穷举截断、容量/损坏、locator）；所有编码 append_only=1。

| 项（photo/nv12，25×3，CPU4，loadavg 2.81） | 字节 | bpp | 解码中位 MP/s | instr/B |
|---|---:|---:|---:|---:|
| A 连续 | 934,312 | 7.1282 | **3458**（3605/3458/3011） | 2.36 |
| B16 显式批长 | 940,456 | 7.1751 | 2537 | 3.25 |
| C16 隐式批长 | **934,312** | 7.1282 | 2364 | 3.35 |
| D16 前缀和 | 934,312 | 7.1282 | 1950 | 4.01 |
| B32 显式批长 | 937,384 | 7.1517 | 2498 | — |
| C32 隐式批长 | 934,312 | 7.1282 | 2491 | — |
| D32 前缀和 | 934,312 | 7.1282 | 2018 | — |
| D-locate16 / 32（仅定位） | — | — | 10,403 / 10,413（约100.8 µs） | 0.55/0.49 |

说明：额外字节 B−A 恰好等于批数（16:6144；32:3072），C 与 A 同字节（0 计数开销），但 CPU 单线程 C 反而比 B 慢、A 最快；D 前缀和最长。Slice 仅目录 +4+8×批数（8/16/32 行 +1028/516/260 B，载荷不变），A-slice8/16/32 3217/3476/3478，C16-slice 2324/2383/2324，单线程无稳定收益；i420 A3574/B16 2306/C16 2481/D16 2024；真实 win_img28/nv12 A1804/B16 1464/C16 1504/D16 1265/C32 1439/D32 1299（1 轮）；win_img0/nv12 A2121/B16 1502/C16 1551。编码 B/C 约 A 的 0.49–0.52×。结论：**隐式批长零字节但不零 CPU 开销；E10 当前不进入 CPU 格式；GPU 路线可用 C 隐式批长 + D 批定位（约 100 µs 定位大量批）作候选基础，尚未做 GPU kernel/端到端**。

## 6. CUDA 同构建对照、显存与端到端（cuda-round3）

见 [cuda-round3/REPORT.md](../research/qoi-next/cuda-round3/REPORT.md)。单个 Windows `clang++ 22.1.8` CUDA 模式二进制同时含 `qnhot`、`qnfast` 与 CUDA 原型；CPU 主线程用 `SetThreadAffinityMask` 绑逻辑 CPU14；5 场景×3 轮×25 样本；CPU 同构建 135 项、GPU 180 项、消费者 368,640 项检查 0 失败。

| 场景 | CPU qnhot 解码→H2D 原图留显存 | GPU compact 全解析 | GPU external 行偏移 | 加速 compact / external |
|---|---:|---:|---:|---:|
| photo/nv12 | 491.5 µs | 333.4 µs | 146.5 µs | 1.47× / 3.35× |
| photo/i420 | 474.5 µs | 411.8 µs | 139.1 µs | 1.15× / 3.41× |
| win_img28/nv12 | 6213.0 µs | 2062.0 µs | 1043.1 µs | 3.01× / 5.96× |
| win_img28/i420 | 6616.9 µs | 2018.8 µs | 1020.8 µs | 3.28× / 6.48× |
| win_img0/nv12 | 5691.3 µs | 1767.9 µs | 894.0 µs | 3.22× / 6.37× |

同构建 CPU `qnhot` 仅解码为 photo/nv12 none 322.5 µs、direct 397.6、fifo 398.9；`qnfast` 为 322.4/1090.2/350.8（Windows Clang 下 hot 在 none≈同速、fifo 略慢，对旧 WSL GCC 数值不能直接搬用）。GPU 三轮中位开销拆分（photo/nv12 / win_img28/nv12）：compact 解析 213.6 / 1029.5 µs，全位置解析 239.4 / 1483.5，kernel rows 134.8 / 1581.0、chains 70.7 / 594.7、CTA 34.8 / 884.1，h2d_stream 79.9 / 549.3，h2d_raw 132.9 / 1159.9，d2h_raw 129.1 / 1189.3，空同步 0.2，空 launch+sync 15.4 / 7.2。**外部行偏移省掉解析后收益最大**；单 Slice 解析与解码 kernel、H2D 同量级。

D2H 仅切换（同解析/内核/页锁定缓冲）：win_img28/nv12 compact+chains 2062.0→3339.0（+1277.0），external+chains 1043.1→2409.1（+1366.0）；photo compact+CTA 333.4→521.4（+188.0）。显存（自有分配）：win_img28 compact 解码 331.02 MiB（索引 311.83 + 输出 13.18 + 码流 6.00 + roff/err），external 解码仅 19.19 MiB（省 311.83 MiB 索引）；加固定消费者并同时驻留全部计时缓冲为 541.96 MiB（cudaMemGetInfo Δ546 MiB）；win_img0 compact 245.28 / external 17.57 MiB；photo compact 41.60 / external 2.39 MiB。

固定后处理代理（Windows 无 torch/onnxruntime/tensorrt）：photo/nv12 compact+consumer 421.7 µs 对 CPU hot+consumer 711.4 µs；win_img28/nv12 2788.4 µs 对 6978.6 µs；external+consumer 233.6 / 1734.1 µs。**不是真实模型推理，不能作为精度/端到端推理结论**。局限：GPU 仅 dict=none、固定 4:2:0、alpha=0、单 Slice、LEFT、完整块（W%32==0、H 偶）；未覆盖 GPU 字典/多档位/共享标签/RGB/alpha/短尾/多 Slice/2D/长匹配；共享桌面与并发工作流使 P95 抖动大；未锁频；显存为自有分配+点采样 cudaMemGetInfo，非全局连续峰值。

## 7. 扩充验证素材（corpus）

见 [corpus/REPORT.md](../research/qoi-next/corpus/REPORT.md)。**37 项**（17 真实系统壁纸 + 1 用户截图 + 8 真实系统透明 PNG 图标/插画/卡片 + 11 确定性合成夹具）× RGB24/I420/NV12（alpha 项另 RGBA32）= **126 raw / 991.7 MB**，位于 ignored `bin/qoi-next-research/data/round3/`，manifest/脚本/结果在 `research/qoi-next/corpus/`。与既有 stats 324 项校验通过（含 win_img0/28/50 复算）。

基线结果：i420 全 37 项加权 base 3.6383→{2..6} 3.3214 bpp（−8.7%）；真实壁纸（17）i420 base 中位 3.341 对 QOY 2.660；RGBA 15 项中 QOI 在 13/15 小于块基线（仅 alpha_ramp 13.60 vs 9.99、alpha_radial 13.27 vs 7.58 块胜）；rgb24 合成 UI 4 项 base 4.26–5.61 对 QOI 0.69–1.33 bpp。缺口：没有真实桌面/UI 截图（Screen 目录实为锁屏壁纸）、真人像/实物、本地视频帧（Windows/WSL 有 ffmpeg 8.1.2 但本机未找到视频文件）；UI/文字/图表/透明以系统真实 PNG 与确定性合成夹具补足，不代表真实屏幕分布。**扩展集尚未用于第三轮新候选的同范围性能复测**，是下一阶段优先事项。

## 8. 建议与下一步

1. **把 `{2,4,5}` 作为下一版 YUV 逐块候选基线**：它在安静 3 轮下对 photo/nv12 与 i420 均 3/3≥2G 且 6.9324 bpp，指令仅比 `{2,4}` 多约 10%，逐块通用（不依赖内容分组），且无空字典写/重跑。保留 `{2,4}` 作 7.128 bpp 高速对照；暂不采用完整 `{2,3,4,5,6}`（full 0/3）。由于并发下未稳定，需独立安静复测确认，并在扩展 corpus/多档位 alpha/真实图上复测。
2. **把同模式共享标签 N=6 作为内容相关的可选路径**：photo/nv12 6.6872 bpp、3 轮 3.0 G 达标，且编码快于 LZ4；但 UI/gradient/真实图变差。若纳入需帧级开关/单遍选择策略（不能整帧试编取小）；下一步可在 DIFF4 密集内容上测试「共享标签 + {2,4,5}」组合（尚未测），并评估规则/组头对参考实现行数和规范复杂度的影响。无 DIFF4 密集统计时默认 {2,4,5} 或 {2,4}。
3. **严格单遍字典路径：禁止用旧 hot 的乐观省略值作正式结论**。严格路径下，无 INDEX 的 photo/nv12 FIFO 2.68 G、none 2.95 G；direct 0.93 G。真实 4K 只有 none >2G（2.03–2.16），FIFO 1.74–1.85、direct 0.85–0.99。若字典保留：FIFO 作为 UI 优化选项（需优化编码器查找，tiers-fast 的线性扫描仅 172 MP/s），direct+FNV 不适合作为通用默认；帧级关闭字典（至少 GPU/Slice 路径）仍有价值。所有流式/不可回退输入必须使用 strict 或 none。
4. **E10 局部标签当前不进 CPU 定稿格式**：隐式批长零字节但 CPU 更慢（C16 2364 对 A3458）；prefix/locate 仅 100 µs 但不还原像素。若做 GPU 原型，优先在 C 隐式批长 + D 批定位上测（并与 Slice/外部行偏移组合）。Slice 单线程无稳定收益，与 Tag 组合 C16-slice 2324 对 A3476，未显示相加收益。
5. **CUDA 下一步以 Slice/外部行偏移为一等入口并压缩索引内存**：同构建对照显示 GPU 对真实图 compact 3.0–3.3×、external 6.0–6.5× CPU hot→H2D；compact 在 photo 1024² 无净收益（333 vs CPU 仅解码 322）。win_img28 compact 索引 311.83 MiB 是主要显存代价，external 仅 19.19 MiB。优先验证：容器行偏移/多 Slice 的生成成本与 API、峰值显存；补多档位 {2,4,5}/共享标签 + GPU 解析；安装/提供真实推理模型后再测固定推理 P50/P95，当前消费者仅代理。GPU 字典/direct/FIFO 尚未实现。
6. **使用扩展 corpus 进行同实现复测**：37 项素材已可复现，但本轮候选（{2,4,5}、shared N=6、strict 字典）尚未在扩展集上同范围实测；下一步应先在真实壁纸/系统图标/合成 UI/透明集上测码率、编解码 MP/s 与 P95，并补真实桌面/UI 截图、视频帧与实拍样本。
7. **预算与规范仍未冻结**：{2,4,5} 只新增 DIFF5 标签，比完整多档位简单；shared N=6 增加组头与几何分组规则，E10 不进入 CPU 格式；双模式 RGB 仍暂缓。写最小 C99 参考实现/两页规范前应重新按选定特性实测行数，确保 800 行预算不倒退。

## 9. 局限

- 所有 CPU 数值为单机 WSL2 i9-9900K（GCC 16.2.1 -O2 SSE2）；三轮并发时受其它工作流影响（loadavg 2.7–3.3），只有 `{2,4,5}` 安静复测覆盖 photo/nv12+i420，其余场景仅并发正式轮或单轮；绝对吞吐不可跨机/跨编译器比较。
- shared-tag 仅 N=6、4:2:0/LT/无字典/无 alpha/16样本完整块；奇数/尾块仅正确性；无真实 UI/视频/多档位组合。lean-tiers 仅 alpha=0 与 4:2:0/RGB24；alpha 删除 6 bit 影响为字节模型；无 AVX2/ARM/独立解码器。single-pass 仅全几何 4:2:0 SIMD 性能，RGB/奇数/尾块仅正确性；strict 与 hot 同构建/同轮对照，但 loadavg 高使绝对数波动。tag-sep 仅单线程 photo/I420/两张真实图；未做 GPU。cuda 仅 dict=none 固定布局，Windows 环境与 WSL 不可直接对比；消费者是代理非真实模型。corpus 缺少真实桌面 UI/视频/人像。
- 第三轮没有更新参考实现行数；PLAN 保留 2 页/≤800 行预算，最终仍需按选定特性重写规范与最小 C99 参考实现并做独立互操作验收。

## 10. 证据与复跑

- 计划：[PLAN.md](../research/qoi-next/PLAN.md)（「第三轮验证」）
- shared-tag：[REPORT.md](../research/qoi-next/shared-tag/REPORT.md)、`run_all.sh`、`results/`（`bench_round{1,2,3}.json`、`SUMMARY.md`）
- lean-tiers：[REPORT.md](../research/qoi-next/lean-tiers/REPORT.md)、`run_all.sh`、`quiet_retest.sh`、`results/`（`bench_round*.json`、`bench_quiet*.json`、`SUMMARY_quiet.md`）
- single-pass：[REPORT.md](../research/qoi-next/single-pass/REPORT.md)、`run_all.sh`、`results/`（三轮 JSON、`SUMMARY.md`）
- tag-sep：[REPORT.md](../research/qoi-next/tag-sep/REPORT.md)、`run_all.sh 3`、`results/`（各轮 JSON、`SUMMARY.md`）
- cuda-round3：[REPORT.md](../research/qoi-next/cuda-round3/REPORT.md)、`run_all.ps1`、`results/`（`SUMMARY.md`、`summary*.csv`、`memory*.csv`、`cuda_round3_*.json`）
- corpus：[REPORT.md](../research/qoi-next/corpus/REPORT.md)、`run_stats.sh`、`results/`（`summary.md`、`baseline.csv`、`tiers.csv`、`inventory.csv`）
- 前两轮：[qoi-next-evaluation.md](qoi-next-evaluation.md)、[qoi-next-validation-2.md](qoi-next-validation-2.md)
