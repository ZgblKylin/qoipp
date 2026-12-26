# QOI Next 第六轮 headerless 共享标签语法验证报告（headerless）

对应共享任务 task-29 / 时间线 tree-e50939474661d410 / tasks=headerless。写入范围仅 research/qoi-next/headerless/ 与 bin/qoi-next-research/build-headerless/（ignored）。用户已写入的未提交修正（docs/qoi-next-validation-5.md、qoi-next-plan.md、research/qoi-next/PLAN.md 等）未修改或回退；未执行 git add / commit / stage。原始素材（win_img28 .raw 等）只在 ignored bin/ 下读取；项目目录只保留脚本、报告与汇总结果（JSON/CSV/MD），不包含原始帧数据。

本报告的码流是**实验码流**：bit20/bit21 两个 flags 位、保留标签 0x10/0x11 均为本实验约定。它们与旧 shared-hybrid 的 bit18/bit19 组头语法互斥（整字精确比较），不会与旧流混淆；但**正式并入 canonical 前必须把这两位和两个保留标签写入统一 flags/标签表**，并与第六轮集成工作流的「版本×位宽集合×字典×共享标签×alpha」合法组合表合并。本文不声称它们已经是定稿规范。

## 0. 结论摘要

- **取消混合组头的共享语法在字节上完全达到估算。** 固定 32 B 头、4:2:0、无字典、无 alpha、LEFT、16 样本块、{2,4,5}：
  - photo/nv12 与 photo/i420：base245 **908,650 B（6.9324 bpp）** → hl245 **846,825 B（6.4608 bpp）**。逐字节 908,650 − 5×12,365 = 846,825 与 total_tags 98,304 → 36,479 全部吻合。相对旧 shared245（850,844 B / 6.4914 bpp）少 **4,019 B = 全部混合组数**，即每个混合组多出的 1 B 全部消失。
  - UI/gradient 回落到 base245：**290,866 B / 2.2191 bpp**、**388,228 B / 2.9619 bpp**（不再有旧 shared245 的 +0.1250 bpp 膨胀）。
  - win_img28（3840×2400，NV12 与 I420 码流相同）：base245 6,057,162 → hl245 **6,051,947 B（5.2534 bpp）** = 6,057,162 − 5×1,043；比旧 shared245 少 142,957 B（= 混合组数）。hl245raw 再回收 189 个全 RAW 组到 **6,051,002 B（5.2526 bpp）**。
  - 全 RAW 噪声对照：hl245 = base245 = **1,671,200 B（12.7502 bpp）**（不再有旧 shared245 的 1,687,584 B 膨胀）；hl245raw = **1,589,280 B（12.1252 bpp）**，与旧 shared245raw 相同字节，解码 instr/B 1.035（旧 1.036），中位 2,223.4 MP/s（旧 2,183.2）。
- **正确性：114,852 checks / 0 failures**（主构建，标量+SSE2）；仅标量构建（-DQNH_NO_SIMD）**114,849 checks / 0 failures**（少 3 项为跳过的 SIMD 内核单测）。包含独立参考编码器逐字节一致、穷举小几何、命名奇尺寸/短尾/不完整组、NV12/I420 互转、保留标签非法位置全部拒绝、30 次旧组头流 flags 拒绝与 40 个「仅改 flags」的旧组头载荷用例 0 接受、19,341 个严格截断前缀（38,682 次解码）0 接受且标量/SIMD 状态码 0 不一致、容量/Writer、15 次 mmap 页尾保护。
- **性能（CPU2，25 样本×3 轮，7 场景）在并发高负载下测得**：loadavg 4.62→6.01（其他第六轮工作流同时在编译/基准）。相对同轮 base245：hl245 解码 instr/B photo/nv12 **2.657 对 3.288（−19.2%）**、photo/i420 2.642 对 3.235、win28 3.923 对 3.739（+4.9%）、gradient 4.634 对 4.029（+15.0%）、UI 3.693 对 3.703（≈0）、noise 4.096 对 4.106（≈0）。同轮解码吞吐中位数 hl245/base245：photo/nv12 **1.107×**、photo/i420 **1.098×**、win28/nv12 0.920×、win28/i420 1.073×、gradient 0.810×、UI 1.090×、noise 1.080×。对旧 shared245：instr/B 在 7 个场景都略低或持平（2.657 对 2.663 等），吞吐中位数在 0.959×–1.101× 之间波动（photo/nv12 0.959×、photo/i420 1.009×、win28/nv12 1.101×）。
- **高负载正式轮未达到 photo/nv12 ≥2,000 MP/s 的绝对判据**：hl245 三轮 1560.2 / 1582.3 / 1727.5 MP/s（中位 1582.3），base245 1386.6 / 1429.2 / 1457.4，旧 shared245 1622.9 / 1669.4 / 1649.7。对照组 memcpy 本轮中位约 4,823 MP/s（第四轮 17,712 MP/s），LZ4 解码 3,776（第四轮 5,901），说明主机严重被并发占用；该组仅作相对比较（instr/B、branch-miss/B、同轮比值），完整数据仍保留在 results/bench_round{1,2,3}.json。
- **低负载 quiet 复测（追加，§5.4）达到绝对判据**：安静窗口 loadavg 0.72→1.23、无其他计算进程，同一二进制同一 7 场景 25×3（results/quiet_round{1,2,3}.json）。photo/nv12 hl245 三轮 **2535.8 / 2614.9 / 2359.5 MP/s**（中位 2535.8，P95 613.7 µs），photo/i420 hl245 **2180.0 / 2620.1 / 2423.9 MP/s**（中位 2423.9，P95 588.6 µs），bpp 6.4608 在 6–7 内 → **photo/nv12 与 photo/i420 均 3/3 轮 ≥2,000 MP/s，判据达成**。同窗口 base245 也 3/3（photo/nv12 2332.8/2346.3/2334.3，i420 2336.9/2497.2/2088.8，bpp 6.9324）。quiet 中 hl245/base245 解码吞吐：photo/nv12 1.086×、photo/i420 1.037×、ui 1.027×、gradient 0.846×、noise 1.078×、win28 nv12 0.956×、win28 i420 0.947×；对旧 shared245：0.969× / 0.984× / 0.964× / 1.019× / 1.013× / 0.983× / 0.963×。instr/B、branch-miss/B 与高负载轮一致（见 §5.4）。
- **特殊标签分支成本**：解码器对「完整组首块」多做一次首标签判别（0x10 / 0x11）。在没有共享组的 UI/gradient 上，branch-miss/B 与 base245 持平（0.00120 对 0.00124、0.00076 对 0.00074），UI 的 instr/B 与 cycles/B 也与 base245 持平；gradient 的 instr/B +0.605（+15.0%）、cycles/B 1.933→2.420。相对旧组头语法，hl245 在 7 个场景解码 instr/B 均略低（−0.006 至 −0.068），没有看到额外 branch miss。编码器端每组做六块 all-DIFF4/all-RAW 判定，使非共享内容编码 instr/B 比 base245 高约 +0.87–0.95（photo 上只 +0.36–0.44，因省标签抵消），与旧 shared245 编码器基本相同（5.793 对 5.775 等）。**不是普适更优的默认编码**：需内容判定/单遍自适选择另行设计。quiet 复测同样显示：UI hl245 与 base245 的 instr/B 3.693 对 3.703、branch-miss/B 0.00129 对 0.00127、cycles/B 1.167 对 1.227（吞吐 1.027×）；gradient instr/B +0.605、cycles/B 1.364 对 1.144、吞吐 0.846×；noise hl245raw 4,535.4 MP/s（1.035 instr/B）。

## 1. 新语法（实验约定，需并入 canonical）

固定子集与第五轮相同：YUV 4:2:0、alpha=0、LEFT 预测、无字典、单 Slice（slice_rows 仍只是偶数对齐字段）、16 样本块、保留 RUN 与 RAW、32 B 头。NV12 与 I420 逻辑样本相同，同几何码流逐字节相同。

### 1.1 32 B 头（不变）

| 偏移 | 长度 | 字段 |
|---:|---:|---|
| 0 | 4 | magic QNXT |
| 4 | 1 | version = 1 |
| 5 | 1 | model = 1（YUV） |
| 6 | 1 | sampling = 2（4:2:0） |
| 7 | 1 | alpha = 0 |
| 8 | 4 | width，LE32 |
| 12 | 4 | height，LE32 |
| 16 | 4 | flags，LE32 |
| 20 | 1 | slice_rows（0 或偶数；payload 不含 Slice 目录） |
| 21 | 1 | group_n：headerless 模式 = 6，逐块 base245 = 0 |
| 22 | 2 | 保留，必须 0 |
| 24 | 4 | full_blocks：由几何推导的完整 16 样本块数，LE32 |
| 28 | 4 | 保留，必须 0 |

full_blocks = H·⌊W/16⌋ + 2·⌈H/2⌉·⌊⌈W/2⌉/16⌋，编码器在写首个载荷字节之前一次写入（无回填），解码器按几何重算并校验。

### 1.2 实验 flags 与三种模式

flags = (1<<2) | (1<<17) | (mask<<12) | (headerless ? 1<<20 : 0) | (sharedraw ? 1<<21 : 0)，mask 固定 0x0D（{2,4,5}）。

| 模式 | 名称 | headerless(bit20) | sharedraw(bit21) | flags（hex） | flags（十进制） | 含义 |
|---|---|---:|---:|---|---:|---|
| 0 | base245 | 0 | 0 | 0x2D004 | 184,324 | {2,4,5} 逐块（与第四轮 base245 **同 flags、同码流**） |
| 1 | hl245 | 1 | 0 | 0x12D004 | 1,232,900 | **主方案**：仅在完整组首块可共享全 DIFF4 |
| 2 | hl245raw | 1 | 1 | 0x32D004 | 3,330,052 | hl245 + 全 RAW 组另用独立保留标签（另测） |

- 旧第四轮组头语法 flags：shared245 = 0x6D004（446,468）、shared245raw = 0xED004（970,756），带 bit18/bit19。新解码器对 flags 整字**精确等于**期望值才接受，因此旧分组流以 DEC_ERR_FORMAT 在头部即被拒绝，不做「试解猜测」。
- 旧 base245 流（0x2D004）可被新 base245 解码器接受并解码（同语法）；旧 shared24/shared24raw 的 bit18/19 流同样以 flags 不匹配被拒。
- prototype（4/5/6）、lean-tiers（23556/56324）、shared-tag（0x804/0x1804/0x3804）等 flags 也全部被精确比较拒绝（测试覆盖）。
- **需并入 canonical**：bit20/bit21 目前是实验分配；并入时须确认不与统一 flags 表中其他特性位冲突，且同一 version+flags 唯一确定允许标签集合（base245 不允许 0x10/0x11；hl245 不允许 0x11；hl245raw 允许两者；其他模式/base24 等由统一表决定）。

### 1.3 标签与 headerless 共享语法

普通 16 样本块标签（与旧一致）：RUN=0x00、DIFF2=0x01、DIFF4=0x02、RAW=0x03、DIFF5=0x07。DIFFb = 标签后 2·b 字节（DIFF2 4 B、DIFF4 8 B、DIFF5 10 B），16 个残差按位偏移 i·b 小端 LSB-first 打包。短尾（<16 样本）直接写有效样本原值、无标签。

完整几何扫描组 = 32×2 的六块：上行 Y 左、上行 Y 右、下行 Y 左、下行 Y 右、U、V（96 样本）。**headerless 模式没有组头字节**，只在完整组首块位置允许一个新保留标签：

| 字节 | 名称 | 允许位置 | 后续内容 | 整组字节 |
|---:|---|---|---|---:|
| 0x10 | TAG_GROUP_DIFF4 | **仅**完整 32×2 扫描组的首块位置 | 六块全为 DIFF4；48 B = 6×8 B DIFF4 载荷（无块标签） | 49 |
| 0x11 | TAG_GROUP_RAW | **仅**完整组首块位置，且 flag bit21=1 | 六块全为 RAW；96 B = 6×16 B RAW 载荷（无块标签） | 97 |

- **普通首标签**（0x00/0x01/0x02/0x03/0x07 之一）直接按普通标签解第 0 块，其余五块照常（普通带标签块）。混合组**不写任何额外字节**（= base245 的六条普通记录）。
- 不完整几何组（尾部行/列）、短尾、逐块 base245 模式**永不使用/永不接受**保留标签：这些位置出现 0x10/0x11 在普通块解码处返回 DEC_ERR_CORRUPT。完整组的第 1..5 块位置出现 0x10/0x11 同样 DEC_ERR_CORRUPT（测试逐一覆盖）。
- 0x11 只在 sharedraw（bit21=1）下合法；hl245 流出现 0x11 → DEC_ERR_CORRUPT；把 0x11 流的 flags 改成 hl245 后同样 DEC_ERR_CORRUPT。hl245raw 接受 0x10 与 0x11 两种共享标签（hl245 的合法流把 flags 改为 hl245raw 后仍可解）。
- 逐块编码器分类顺序：RUN → DIFF2 → 最小可行已启用档位（DIFF4，若 mask 含 DIFF5 再 DIFF5）→ RAW。只有六块**全部恰为 DIFF4** 才写 0x10；只有六块**全部恰为 RAW** 且 sharedraw 才写 0x11；其余（含 RUN/DIFF2/DIFF5 混合）写六条普通记录。
- **与旧组头语法规格互斥**：旧流的组头字节 0x00/0x01/0x02 与普通标签重值，因此新语法必须由 flags bit20 独立标识，不能靠试解。

### 1.4 total_tags 语义

- 解码器公开 API 末尾可选 out 参数 uint32_t* total_tags = nullptr（decode_i420/decode_nv12/decode_frame；只在返回 DEC_OK 时写入，错误时不改）。它等于**载荷中实际消耗的标签字节数**：每个普通块标签计 1，每个保留组标签（0x10 或 0x11）计 1；32 B 头与短尾原值字节不计。
- 因此 headerless 模式：total_tags = ordinary_tags + shared_tags，shared_tags = group_diff4 + group_raw，total_tags = full_blocks − 5×(group_diff4+group_raw)；逐块 base245 模式 total_tags = full_blocks（= 98,304 于 1024²）。
- 举例（photo）：base245 98,304；hl245 36,479 = 普通 24,114（4,019 个混合组×6）+ 共享 12,365；比 full_blocks 少 61,825 = 5×12,365。
- 旧 shared245 在报告/JSON 中的 ordinary_tags 是它的显式块标签（24,114），其 16,384 个组头字节**不是** total_tags；比较时注意两套语法 total_tags 不可直接横比（新总标签 36,479 对旧显式标签 24,114 + 组头 16,384）。

### 1.5 容量上界与编码器暂存

- **encode_bound(W,H,mode) = 32 + raw_bytes_420(W,H) + expected_full_blocks(W,H)**（与前几轮 base 245 相同，**不再加 complete_groups**）。共享标签用 1 字节替代 6 个标签、载荷字节不变，因此永不需要额外容量；混合组与不完整组 0 额外字节。
- 编码器对每个完整组把六块分类结果暂存到栈上 BlockRec recs[6]（每项 18 B → **108 B**），六块判完后一次写入该组全部字节（全 DIFF4 → 0x10+48 B；全 RAW 且 sharedraw → 0x11+96 B；否则六条普通记录，首块普通标签自然位于组首）。每组通过一次容量检查后按顺序追加到 dst+pos，行内不做回填；32 B 头（含几何推导 full_blocks）在首个载荷字节前一次写出。没有 seek、没有跨组暂存、无堆分配。
- 解码器静态表同旧：mask 0x0D 的 lut2 1024 B + lut10 2048 B = **3,072 B**（首次使用初始化一次）。左状态：标量 4 B / SIMD 4×16 B 向量；NV12 UB/VB 2×16 B 栈临时量。aux_bytes=0。

## 2. 实现

- research/qoi-next/headerless/qn_hless_decode.hpp（namespace qnhless）：在共享第四轮实现结构上删除组头分派，新增 decode_group_scalar<MASK,HLESS,SHAREDRAW> 与 SIMD 快路径组首判别；保留标量参考路径与 SSE2 完整几何快路径（W%32==0 且 H 偶数）；其余尺寸走同一标量通用路径（含所有短尾/不完整组，返回相同状态码）。decode_frame/decode_nv12/decode_i420 增加可选 total_tags 输出参数。旧头（qnhybrid）单独保留在 ../shared-hybrid/，本实验只读引用。
- research/qoi-next/headerless/qn_hless_encode.hpp：模板 <NV12,MASK,HLESS,SHAREDRAW>；store_group/emit_group_checked 取消组头、按 all4/allraw 选择 0x10/0x11 或六条普通记录；完整几何用 SIMD 分类（无 SIMD 构建用标量分类）；通用几何逐组处理完整组与不完整组/短尾。Writer 仅追加、每组一次容量检查。
- 严格单遍：输入只按扫描组顺序读一次；输出只有 append-only Writer，无回填/无 seek；32 B 头一次写出。证据为代码结构 + 每组满/缺容量前缀哨兵测试 + 页尾保护测试；未做形式化证明。
- 兼容：旧 base245 编码器（qnhybrid）与新 base245 编码器在全部测试夹具上逐字节相同；新 base245 解码器接受旧 base245 流。

## 3. 正确性验证

主构建命令：g++ -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter（WSL x86-64，GCC 16.2.1，SSE2 基线，无 -march）。运行：

- bin/qoi-next-research/build-headerless/headerless_codec_test → **headerless_codec_test: 114852 checks, 0 failures**（results/test_output.txt）
- 仅标量构建（QNH_BUILD_DIR=.../varScalar，build.sh "-O2 -DQNH_NO_SIMD" test）→ **114849 checks, 0 failures**（results/test_output_scalar.txt；少 3 项为被 #if QNH_HAVE_SSE2 跳过的 expand 内核单测）

| 类别 | 覆盖与计数 |
|---|---|
| SIMD expand 内核 | expand2/4/5 各 3,000 组随机载荷与测试内逐位标量读取器比较，0 不一致（主构建 3 项 check） |
| 单完整组档位边界 | 17 个残差（0、±1、±2、−3/+3、±7/8、−8/−9、15/16、−16/−17、127、−128）×32×2 NV12×3 模式：验证 RUN/DIFF2/DIFF4/DIFF5/RAW 直方图；全 DIFF4 时 hl 流 81 B 且首字节 0x10、base 86 B；全 RAW 时 hl245 134 B=base、hl245raw 129 B 且首字节 0x11；DIFF5 全组 hl 也 98 B（混合，无共享） |
| 混合组精确字节 | 32×2 五块 DIFF4 + 一块 DIFF2（V 块改为 +1 残差）：base=hl=hlraw=82 B，hl 载荷逐字节等于 base（仅头 flags/group_n 不同），g_mixed=1、t2=1、t4=5、total_tags=6 |
| 穷举小几何 | 全部 W=1..48 × H=1..6 × NV12/I420（576 帧，混合 fill_plane 图案）+ W=1..40 × H=1..4 × NV12/I420（320 帧，+3 残差全 DIFF4 图案），每帧 3 模式；到命名尺寸阶段前累计 83,556 checks，0 失败 |
| 命名尺寸/图案 | 25 个尺寸（1×1、1×2、2×1、2×2、3×2、15×1、16×1、17×1、31×2、31×3、32×2、33×2、33×3、37×19、47×3、48×3、63×5、64×1、64×64、65×65、96×3、97×4、127×5、128×4、280×175）×6 图案（全零、2 种混合、全 DIFF4、全 DIFF5、全 RAW）×2 布局 ×3 模式 |
| 生成图与锁定字节 | photo 1024² NV12+I420：base 908,650 / hl245 846,825 / hl245raw 846,825（g_diff4=12,365、g_mixed=4,019）；ui 290,866（三模式同）；gradient 388,228（三模式同）；noise 1,671,200 / 1,671,200 / 1,589,280（hlraw g_raw=16,384） |
| 真实 win_img28 | 3840×2400 I420 与 NV12：base 6,057,162 / hl245 6,051,947（g_diff4=1,043）/ hl245raw 6,051,002（g_diff4=1,043、g_raw=189）；两种布局码流相同，标量+SIMD 往返逐样本相等 |
| 布局互转 | 9 个尺寸（1×1、2×2、16×1、17×1、31×3、33×3、37×19、64×64、280×175）I420/NV12 同码流逐字节相同；I420 流用 NV12 解码、NV12 流用 I420 解码均得逻辑对应帧；i420→nv12→i420 校验 |
| 参考编码器 | 测试内独立实现几何计数、逐位打包、分类、headerless 组决策（0x10 / 0x11 / 六普通记录），与编码器逐字节全等；独立扫描器统计与参考统计全等；每帧断言 bound=32+raw+full_blocks、哨兵尾未改、头部字段/flags/group_n/full_blocks、size + 5×(g_diff4+g_raw) == base245 size、total_tags == full_blocks − 5×(g_diff4+g_raw)、ordinary_tags == full_blocks − 6×(g_diff4+g_raw) |
| 保留标签非法位置 | 32×2 全 DIFF4 的 base 载荷（把 flags 改成 hl245/hl245raw 后）在块 1..5 任一位置替换为 0x10/0x11：两种 headerless 模式 ×标量/SIMD 全部 DEC_ERR_CORRUPT；逐块 base245 流首字节 0x10/0x11 → CORRUPT；16×2、17×1 不完整组（含 66 B 精确长度）首字节 0x10/0x11 → CORRUPT；hl245 下 0x11 → CORRUPT |
| sharedraw 门控 | hl245raw 的全 RAW 流 flags 改写为 hl245 后 0x11 → CORRUPT；hl245 的全 DIFF4 流 flags 改为 hl245raw 后 0x10 正常解；hl245 下伪造 0x11 → CORRUPT |
| 旧组头流拒绝 | 5 个夹具（32×2 全 DIFF4、32×2 全 RAW、64×64 mixed、37×19 mixed、256² photo）×旧 shared245/shared245raw：新三模式 flags 拒绝共 30 次 + **把旧流的 flags 字改成新 hl245/hl245raw flags（组头载荷保留）后 40 个用例（标量+SIMD）全部非 OK，0 接受**；旧 base245 流与新 base245 逐字节相同且可被新 base245 正常解码 |
| 头部错误 | 每个模式：魔数/版本/模型/采样/alpha、22 个坏 flags 值（旧 shared24/24raw/245/245raw、base24、prototype 4/5/6、lean-tiers 23556/56324、shared-tag 0x804/0x1804/0x3804、清 bit17/bit2、置 bit30/31/18/19、mask 0x05/0x0F、未知 bit22）、跨模式 flags、group_n 0/5/6/7、保留字节 22/23/28–31、full_blocks ±1、奇数 slice_rows、宽高不符/零宽高、坏 unpack/layout/mode、null src/dst、31 B 头、尾随 1 字节或 0x10，均返回约定错误码 |
| slice_rows | 偶数 2/4/6/8 编码成功、除 byte20 外载荷与 slice_rows=0 相同、解码成功；奇数 1/3 编码拒绝；256 拒绝；头部把 slice_rows 改奇数拒绝 |
| 截断前缀 | 9 条流（64×64 mixed 的 base/hl/hlraw、37×19 hl、33×3 hlraw、32×2 全 DIFF4 hl、32×2 全 RAW hlraw、17×1 I420 hl、64×64 I420 全 DIFF4 hlraw）：对每个 cut=32..size−1 标量/SIMD 各解一次 → **19,341 个前缀、38,682 次解码、0 接受、0 标量/SIMD 状态码不一致**；错误时 total_tags 不写（哨兵检查） |
| 容量/Writer | 3 模式 64×64：cap=actual 成功且 equals 参考、尾部哨兵不动；cap=actual−1 → DEC_ERR_CAPACITY、out_size=0、只写整组前缀（前缀逐字节等于参考，之后全哨兵）；cap=40 头部 32 B 与参考一致、≥40 未写；cap=31 一字节不写；cap=bound 成功；n 不累加 |
| 页尾保护 | mmap+PROT_NONE 页：64×64 mixed、37×19 mixed、32×2 全 DIFF4、32×2 全 RAW、17×1 共 5 夹具 ×3 模式 = **15 次 guarded encode + 标量/SIMD guarded decode**，与普通缓冲一致、无越界读 |
| 参数/其他 | 空指针、0 宽/高、坏 mode/layout/unpack 返回约定错误；旧 base245 流解码；旧 shared245/raw 1024² photo 锁定 850,844 B 复核（分别保留，旧实现未改） |

## 4. 字节对账与 total_tags（三轮一致；detailed in results/streams.csv）

### 4.1 码流字节（32 B 头包含）

| 场景 | base245 B / bpp | **hl245 B / bpp** | hl245raw B / bpp | 旧 shared245 B / bpp | 旧 shared245raw B / bpp | 全DIFF4组 | 全RAW组（hlraw） | 混合组（hl245） |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| photo/nv12 | 908,650 / 6.9324 | **846,825 / 6.4608** | 846,825 / 6.4608 | 850,844 / 6.4914 | 850,844 / 6.4914 | 12,365 | 0 | 4,019 |
| photo/i420 | 908,650 / 6.9324 | **846,825 / 6.4608** | 846,825 / 6.4608 | 850,844 / 6.4914 | 850,844 / 6.4914 | 12,365 | 0 | 4,019 |
| ui/nv12 | 290,866 / 2.2191 | **290,866 / 2.2191** | 290,866 / 2.2191 | 307,250 / 2.3441 | 307,250 / 2.3441 | 0 | 0 | 16,384 |
| gradient/nv12 | 388,228 / 2.9619 | **388,228 / 2.9619** | 388,228 / 2.9619 | 404,612 / 3.0869 | 404,612 / 3.0869 | 0 | 0 | 16,384 |
| noise/nv12 | 1,671,200 / 12.7502 | 1,671,200 / 12.7502 | **1,589,280 / 12.1252** | 1,687,584 / 12.8752 | 1,589,280 / 12.1252 | 0 | 16,384 | 16,384（hl245） |
| real/win_img28/nv12 | 6,057,162 / 5.2580 | **6,051,947 / 5.2534** | 6,051,002 / 5.2526 | 6,194,904 / 5.3775 | 6,193,770 / 5.3765 | 1,043 | 189 | 142,957 |
| real/win_img28/i420 | 6,057,162 / 5.2580 | **6,051,947 / 5.2534** | 6,051,002 / 5.2526 | 6,194,904 / 5.3775 | 6,193,770 / 5.3765 | 1,043 | 189 | 142,957 |

恒等式复核（全部逐字节相等）：

- photo：base245 − 5×12,365 = 908,650 − 61,825 = **846,825** = hl245；hl245 + 4,019（混合组）= 850,844 = 旧 shared245；旧 shared245 − hl245 = 4,019 = 混合组数。ui/gradient：hl = base（无共享组）；旧 = base + 16,384（每组 +1）。win28：6,057,162 − 5,215 = **6,051,947**；− 5×189 = **6,051,002**（hlraw）；6,051,947 + 142,957 = 6,194,904（旧 shared245）。
- noise：hl245 = base = 1,671,200；hl245raw = 1,671,200 − 5×16,384 = **1,589,280**；旧 shared245 = 1,687,584；旧 shared245raw = 1,589,280。
- 与 PLAN 估算逐字节一致：photo 6.4608、UI 2.2191、gradient 2.9619、win28 5.2534；photo 少 61,825 B（−6.80%）。

### 4.2 total_tags / 标签构成

| 场景 | base245 total_tags | hl245 total_tags（普通+共享） | hl245 共享组 | hl245raw total_tags（普通+共享） |
|---|---:|---|---:|---|
| photo | 98,304 | **36,479**（24,114 + 12,365） | 12,365 | 36,479（同 hl245） |
| ui | 98,304 | 98,304（98,304 + 0） | 0 | 98,304 |
| gradient | 98,304 | 98,304（98,304 + 0） | 0 | 98,304 |
| noise | 98,304 | 98,304（98,304 + 0） | 0 | **16,384**（0 + 16,384） |
| win_img28 | 864,000 | **858,785**（857,742 + 1,043） | 1,043 | **857,840**（856,608 + 1,232） |

恒定关系：total_tags = full_blocks − 5×(group_diff4 + group_raw)；普通标签 = full_blocks − 6×(group_diff4 + group_raw)。旧 shared245 显式块标签：photo 24,114、win28 857,742；其 16,384 / 144,000 个组头字节不计入 total_tags。

## 5. 性能（CPU2，25 样本×3 轮，7 场景；同轮对照）

- 环境：WSL2 x86-64，Intel Core i9-9900K @ 3.60 GHz（16 逻辑核），Linux 6.18.58.1-microsoft-standard-WSL2，g++ 16.2.1，TSC 3.6000 GHz；perf_event_open（cycles/instructions/branch-instructions/branch-misses，exclude_kernel=1, exclude_hv=1）三轮均未 multiplex。
- 编译：-O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter，SSE2 基线，无 -march；taskset -c 2 + 程序内 sched_setaffinity(cpu 2)，sched_getcpu 起点 2。
- 轮次：每场景 25 个时序样本、预热 3 次；每轮内同一二进制同轮比较：memcpy、LZ4 Frame level 0（max64KB/linked/no checksum/level0/autoFlush0）、qoypp、5 个解码算子（dec-simd-base245/hl245/hl245raw/old-shared245/old-shared245raw）、5 个编码算子（enc-*）。计时用 CLOCK_MONOTONIC_RAW + __rdtscp；校验在计时外；缓冲复用。每项均校验（编码 equals 预编码流，解码 equals 原始帧）。
- **负载**：三轮 loadavg 起/毕 = 4.62→5.42、5.42→6.01、6.01→5.87（其他第六轮工作流并发编译/基准：cc1plus 满载）。作为对照，同轮 photo/nv12 memcpy 解码中位仅 4,823 MP/s（第四轮 17,712），LZ4 解码 3,776（第四轮 5,901）；qoypp 388（第四轮 634）。**此窗口不适合判定绝对吞吐**，以下以 instr/B、branch-miss/B、cycles/B 与同轮相对比值为主。
- 指标：bpp=8×码流字节/像素（含 32 B 头）；MP/s=像素数/中位耗时；P95=25 样本线性插值；instr/B、branch-miss/B、cycles/B 按原始输入帧字节归一（1024² 420 = 1,572,864 B；3840×2400 = 13,824,000 B）。完整逐轮逐算子表见 results/SUMMARY.md §2/§3、bench_all.csv 与原始 bench_round{1,2,3}.json。

### 5.1 解码对照（中位为三轮中位数；括号内逐轮 MP/s）

| 场景 | 策略 | bpp | 三轮 MP/s（R1 / R2 / R3） | 中位 P95 µs | instr/B | branch-miss/B | hw cycles/B |
|---|---|---:|---|---:|---:|---:|---:|
| photo/nv12 | base245 | 6.9324 | 1386.6 / 1429.2 / 1457.4 | 1954.8 | 3.288 | 0.00405 | 1.935 |
| photo/nv12 | **hl245** | 6.4608 | **1560.2 / 1582.3 / 1727.5** | 5783.6 | **2.657** | 0.00648 | 1.697 |
| photo/nv12 | hl245raw | 6.4608 | 1609.2 / 1609.5 / 1614.2 | 2767.3 | 2.695 | 0.00632 | 1.706 |
| photo/nv12 | 旧 shared245 | 6.4914 | 1622.9 / 1669.4 / 1649.7 | 1152.8 | 2.663 | 0.00649 | 1.675 |
| photo/nv12 | 旧 shared245raw | 6.4914 | 1458.0 / 1598.2 / 1705.6 | 1375.9 | 2.719 | 0.00645 | 1.726 |
| photo/i420 | base245 | 6.9324 | 1488.4 / 1531.7 / 1512.4 | 1094.9 | 3.235 | 0.00400 | 1.779 |
| photo/i420 | **hl245** | 6.4608 | **1641.7 / 1661.2 / 1675.6** | 2546.0 | **2.642** | 0.00671 | 1.608 |
| photo/i420 | 旧 shared245 | 6.4914 | 1628.7 / 1646.9 / 1678.8 | 8858.9 | 2.684 | 0.00661 | 1.611 |
| ui/nv12 | base245 | 2.2191 | 1333.4 / 1330.2 / 1287.9 | 2450.3 | 3.703 | 0.00124 | 2.047 |
| ui/nv12 | **hl245** | 2.2191 | 1432.1 / 1450.3 / 1476.5 | 2602.9 | 3.693 | 0.00120 | 1.933 |
| ui/nv12 | 旧 shared245 | 2.3441 | 1285.3 / 1360.6 / 1358.6 | 1811.3 | 3.747 | 0.00121 | 1.952 |
| gradient/nv12 | base245 | 2.9619 | 1395.3 / 1508.1 / 1413.8 | 1692.0 | 4.029 | 0.00074 | 1.933 |
| gradient/nv12 | **hl245** | 2.9619 | 1056.0 / 1145.5 / 1162.4 | 3003.4 | 4.634 | 0.00076 | 2.420 |
| gradient/nv12 | 旧 shared245 | 3.0869 | 1141.4 / 1216.2 / 1155.2 | 2345.4 | 4.675 | 0.00075 | 2.317 |
| noise/nv12 | base245 | 12.7502 | 1079.1 / 1036.5 / 998.7 | 5097.7 | 4.106 | 0.00072 | 2.522 |
| noise/nv12 | **hl245** | 12.7502 | 1119.0 / 1167.2 / 1116.9 | 5180.5 | 4.096 | 0.00071 | 2.324 |
| noise/nv12 | hl245raw | 12.1252 | **2223.4 / 2326.6 / 2035.3** | 856.7 | **1.035** | 0.00039 | 1.218 |
| noise/nv12 | 旧 shared245 | 12.8752 | 1107.6 / 1124.0 / 1114.7 | 4536.2 | 4.148 | 0.00072 | 2.445 |
| noise/nv12 | 旧 shared245raw | 12.1252 | 2218.7 / 2183.2 / 2001.9 | 1600.3 | 1.036 | 0.00036 | 1.184 |
| real/win_img28/nv12 | base245 | 5.2580 | 942.2 / 728.9 / 893.0 | 15804.6 | 3.739 | 0.02072 | 2.505 |
| real/win_img28/nv12 | **hl245** | 5.2534 | 821.9 / 677.8 / 903.8 | 15765.2 | 3.923 | 0.02044 | 2.624 |
| real/win_img28/nv12 | hl245raw | 5.2526 | 835.8 / 670.0 / 845.9 | 17030.1 | 4.054 | 0.02048 | 2.715 |
| real/win_img28/nv12 | 旧 shared245 | 5.3775 | 724.1 / 746.5 / 832.0 | 19074.1 | 3.973 | 0.02048 | 2.618 |
| real/win_img28/i420 | base245 | 5.2580 | 877.1 / 662.0 / 898.2 | 17502.0 | 3.682 | 0.02070 | 2.483 |
| real/win_img28/i420 | **hl245** | 5.2534 | 944.9 / 626.8 / 940.8 | 17122.7 | 3.630 | 0.02073 | 2.531 |
| real/win_img28/i420 | 旧 shared245 | 5.3775 | 878.6 / 698.2 / 1019.1 | 15354.4 | 3.698 | 0.02067 | 2.487 |

（同轮对照中位 MP/s：photo/nv12 memcpy 4,823 / LZ4 解码 3,776 / qoypp 388；photo/i420 memcpy 4,398 / LZ4 3,013 / qoypp 355；ui memcpy 4,188 / LZ4 8,909 / qoypp 4,619；gradient memcpy 4,528 / LZ4 9,430 / qoypp 478；noise memcpy 4,426 / LZ4 5,093 / qoypp 429；win28/nv12 memcpy 4,354 / LZ4 1,051 / qoypp 309；win28/i420 memcpy 4,562 / LZ4 1,032 / qoypp 271。）

标量参考（单轮 25 样本，photo/nv12，loadavg 5.58→5.77，results/bench_scalar_photo.json）：dec-scalar-base245 266.1 MP/s / 20.45 instr/B，dec-scalar-hl245 193.8 / 20.53，dec-scalar-hl245raw 258.0 / 20.62，旧 dec-scalar-shared245 264.8 / 20.52，旧 raw 274.2 / 20.61。标量约 20 instr/B、200–270 MP/s（高负载下），仅作可移植参考，不是性能候选，且不代表 SIMD 路径。

**解码结论**

- 相对 base245：hl245 在有共享组的 photo 上 instr/B 2.657 对 3.288（−19.2%）、hw cycles/B 1.697 对 1.935（−12.3%）、中位吞吐 1.107×；photo/i420 instr 2.642 对 3.235（−18.3%）、吞吐 1.098×。win28/nv12 instr 3.923 对 3.739（+4.9%）、吞吐 0.920×；win28/i420 instr 3.630 对 3.682（−1.4%）、吞吐 1.073×。UI 吞吐 1.090× 而 instr 基本相同（3.693 vs 3.703）→ 差异在噪声内。gradient 吞吐 0.810× 且 instr +15.0%（4.634 vs 4.029）、cycles/B 2.420 vs 1.933 → 明确更慢（见 §5.3）。
- 相对旧 shared245：hl245 在全部 7 场景 instr/B 略低或持平（photo 2.657/2.663、photo i420 2.642/2.684、UI 3.693/3.747、gradient 4.634/4.675、noise 4.096/4.148、win28 nv12 3.923/3.973、win28 i420 3.630/3.698）；branch-miss/B 几乎相同（差 ≤0.0001）；吞吐中位比 0.959×–1.101×（photo/nv12 0.959×，photo/i420 1.009×，UI 1.067×，gradient 0.992×，noise 1.004×，win28 nv12 1.101×，win28 i420 1.071×）。**取消组头没有带来可辨的额外解码成本；相对旧语法略少指令，吞吐在高负载噪声下基本同级。**
- 全 RAW：hl245raw 在 noise 上 1,589,280 B、1.035 instr/B、2,223.4 MP/s（旧 shared245raw 1,036 instr/B、2,183.2）；对 base245（4.106 instr/B、1,036.5 MP/s）吞吐约 2.15×、指令 −75%。仍仅为 raw memcpy（4,426 MP/s）约 0.50×。win28 i420 上 hl245raw 804.3、旧 raw 773.0（同字节 6,051,002）。

### 5.2 编码对照（三轮中位数；逐轮与 LZ4 三项比较见 results/SUMMARY.md §3）

| 场景 | 策略 | 码流 B | 三轮编码 MP/s | 中位 P95 µs | instr/B | 耗时比 vs LZ4（R1/R2/R3） | instr 比 | 字节比 | 三项均低 |
|---|---|---:|---|---:|---:|---|---:|---:|---:|
| photo/nv12 | base245 | 908,650 | 821 / 918 / 906 | 8240.7 | 5.356 | 0.77 / 0.68 / 0.70 | 0.71 | 0.580 | 3/3 |
| photo/nv12 | **hl245** | **846,825** | 921 / 964 / 952 | 9173.5 | 5.793 | 0.69 / 0.64 / 0.66 | 0.77 | **0.540** | **3/3** |
| photo/nv12 | 旧 shared245 | 850,844 | 985 / 1000 / 961 | 4535.8 | 5.775 | 0.65 / 0.62 / 0.66 | 0.77 | 0.543 | 3/3 |
| photo/i420 | base245 | 908,650 | 928 / 1003 / 1027 | 2919.8 | 5.460 | 0.48 / 0.45 / 0.40 | 0.53 | 0.595 | 3/3 |
| photo/i420 | **hl245** | **846,825** | 924 / 892 / 950 | 4257.5 | 5.824 | 0.48 / 0.50 / 0.44 | 0.57 | **0.555** | **3/3** |
| photo/i420 | 旧 shared245 | 850,844 | 898 / 946 / 938 | 5119.7 | 5.816 | 0.50 / 0.47 / 0.44 | 0.57 | 0.557 | 3/3 |
| ui/nv12 | base245 | 290,866 | 1144 / 1114 / 1212 | 1910.9 | 3.898 | 2.77 / 3.34 / 2.88 | 3.77 | 34.809 | 0/3 |
| ui/nv12 | hl245 | 290,866 | 909 / 989 / 936 | 2968.0 | 4.846 | 3.48 / 3.76 / 3.73 | 4.69 | 34.809 | 0/3 |
| gradient/nv12 | base245 | 388,228 | 425 / 427 / 458 | 9588.4 | 11.340 | 7.18 / 6.71 / 6.90 | 9.44 | 19.015 | 0/3 |
| gradient/nv12 | hl245 | 388,228 | 385 / 414 / 432 | 6257.8 | 12.288 | 7.93 / 6.93 / 7.33 | 10.23 | 19.015 | 0/3 |
| noise/nv12 | base245 | 1,671,200 | 1005 / 1008 / 902 | 2596.9 | 5.036 | 1.73 / 1.68 / 1.82 | 4.76 | 1.062 | 0/3 |
| noise/nv12 | hl245 | 1,671,200 | 869 / 889 / 792 | 4685.9 | 5.984 | 2.00 / 1.90 / 2.07 | 5.65 | 1.062 | 0/3 |
| noise/nv12 | hl245raw | 1,589,280 | 979 / 982 / 918 | 3707.7 | 5.652 | 1.77 / 1.72 / 1.79 | 5.34 | 1.010 | 0/3 |
| noise/nv12 | 旧 shared245 | 1,687,584 | 912 / 887 / 840 | 3276.3 | 6.005 | 1.90 / 1.90 / 1.95 | 5.67 | 1.073 | 0/3 |
| real/win_img28/nv12 | base245 | 6,057,162 | 424 / 259 / 422 | 29465.7 | 8.360 | 0.56 / 0.59 / 0.55 | 0.76 | 0.825 | 3/3 |
| real/win_img28/nv12 | **hl245** | 6,051,947 | 414 / 241 / 381 | 35570.3 | 9.303 | 0.57 / 0.63 / 0.61 | 0.85 | 0.824 | 3/3 |
| real/win_img28/nv12 | 旧 shared245 | 6,194,904 | 375 / 294 / 413 | 32011.4 | 9.309 | 0.63 / 0.52 / 0.56 | 0.85 | 0.844 | 3/3 |
| real/win_img28/i420 | base245 | 6,057,162 | 329 / 343 / 441 | 37269.9 | 8.339 | 0.54 / 0.53 / 0.58 | 0.76 | 0.833 | 3/3 |
| real/win_img28/i420 | **hl245** | 6,051,947 | 265 / 265 / 400 | 45681.7 | 9.209 | 0.67 / 0.69 / 0.64 | 0.84 | 0.832 | 3/3 |
| real/win_img28/i420 | 旧 shared245 | 6,194,904 | 272 / 293 / 391 | 39939.2 | 9.235 | 0.65 / 0.62 / 0.65 | 0.85 | 0.852 | 3/3 |

（LZ4 同轮：photo/nv12 1,567,492 B / 11.9590 bpp / 7.545 instr/B；photo/i420 1,526,236 B / 11.6443 / 10.239 instr/B；ui 8,356 B / 1.033 instr/B；gradient 20,417 B / 1.202 instr/B；noise 1,572,971 B / 1.059 instr/B；win28/nv12 7,344,026 B / 10.996 instr/B；win28/i420 7,272,249 B / 10.919 instr/B。全部 5 个编码器在 photo/nv12、photo/i420、win28/nv12、win28/i420 上均 3/3 轮三项低于 LZ4；UI/gradient/noise 为 0/3。hl245raw 与旧 raw 的逐场景行见 results/SUMMARY.md。）

**编码结论**

- hl245 相对 base245：码流更小（photo −61,825 B / −6.80%、win28 −5,215 B / −0.09%）；instr/B 更高：photo/nv12 5.793 vs 5.356（+0.437）、photo/i420 5.824 vs 5.460（+0.364）、UI 4.846 vs 3.898（+0.948）、gradient 12.288 vs 11.340（+0.948）、noise 5.984 vs 5.036（+0.948）、win28 nv12 9.303 vs 8.360（+0.943）、win28 i420 9.209 vs 8.339（+0.870）。即「每组六块 all4/allraw 判定 + 共享路径」的固定代价约 +0.9 instr/B，photo 上因少写 5 个标签部分抵消到 +0.36–0.44。与旧 shared245 编码器基本相同（5.793 vs 5.775、4.846 vs 4.867、12.288 vs 12.258、5.984 vs 6.005、9.303 vs 9.309、9.209 vs 9.235）→ 取消组头不增加编码指令，只省去写组头字节。
- 相比同轮 LZ4：photo/nv12 hl245 三轮耗时比 0.69/0.64/0.66、instr 比 0.77、字节比 0.540（三项均低 3/3）；photo/i420 0.48/0.50/0.44、0.57、0.555（3/3）；win28/nv12 0.57/0.63/0.61、0.85、0.824（3/3）；win28/i420 0.67/0.69/0.64、0.84、0.832（3/3）。UI/gradient 的 LZ4 字节小 19–35 倍；noise 的 hl245raw 字节为 LZ4 的 1.010×、instr 5.34×、耗时 1.72–2.07× → 均不达标（与第四轮同一结论）。噪声、UI、gradient 的编码不达 LZ4 属于内容结构性差距，不是测量噪声。

### 5.3 特殊标签分支成本（专项）

- **解码首标签判别**（每完整组多比较一次首字节是否为 0x10，再按需 0x11）：
  - 无共享组内容的纯成本：UI/gradient 的 hl245 与 base245 码流载荷完全相同（bytes 相同、g_diff4=0）。UI：instr/B 3.693 vs 3.703（−0.010）、branch-miss/B 0.00120 vs 0.00124、cycles/B 1.933 vs 2.047、吞吐 1.090×（噪声内）→ 基本零成本；gradient：instr/B 4.634 vs 4.029（+0.605，+15.0%）、cycles/B 2.420 vs 1.933（+25.2%）、branch-miss/B 0.00076 vs 0.00074（+0.00002）、吞吐 0.810× → 有可辨成本。旧 shared245 同样 4.675 instr/B、2.317 cycles/B，说明成本来自共享支路内联进主循环后的代码体积/寄存器分配（首标签比较本身不产生 branch miss），不是新语法特有；headerless 相对旧语法仍略低 0.041。
  - 有共享组内容时，跳过 5 个标签与逐块解析带来的节省超过判别成本：photo/nv12 instr 2.657 vs base 3.288（−0.631）、cycles/B 1.697 vs 1.935、吞吐 1.107×；photo/i420 −0.593 instr/B、1.098×；win28/i420 instr 3.630 vs 3.682（−0.052）、吞吐 1.073×；win28/nv12 例外：instr +0.184（+4.9%）、吞吐 0.920×（1,043/144,000 个共享组太少，抵不过分支成本；但仍略优于旧 shared245 的 746.5 MP/s → hl 821.9，且 instr 3.923 vs 3.973）。
  - branch-miss：photo 上 hl245 比 base245 高 0.00243/B（0.00648 vs 0.00405），来自 12,365 次进入共享组路径；与旧 shared245 的 0.00649 相同；UI/gradient/win28 与 base 差 ≤0.0002；noise hl245 = base。
- **编码 all4/allraw 判定**：见上，非共享内容约 +0.87–0.95 instr/B；photo 因实际省标签 +0.36–0.44；旧 shared 编码器（也做同一判定）数值相同，故这是「共享判定」的代价，不是取消组头的代价。
- 结论：**headerless 让「共享」在无共享内容上不再膨胀字节，但解码/编码仍支付固定判定成本；gradient 类的解码代价与旧共享语法相同。** 若作为默认开启，需按内容选择（例如仅在全 DIFF4 组密度高时选 hl245），或进一步精简共享支路代码布局；本实验未实现帧级自适应。

### 5.4 低负载 quiet 复测（追加；同一二进制、同一 7 场景、25 样本×3 轮、CPU2）

lead 在高负载正式轮结束后要求补齐安静窗口。原高负载三轮保留为 bench_round*（§5.1–§5.3 与 results/SUMMARY.md）；另跑 bash research/qoi-next/headerless/quiet_rounds.sh（现有 headerless_bench，参数与正式轮相同：--cpu 2 --samples 25 --warmup 3），结果写 results/quiet_round{1,2,3}.json 与 quiet_bench_all.csv、quiet_streams.csv、quiet_summary.json、QUIET_SUMMARY.md（python3 summarize.py quiet）。控制台日志在 ignored 的 bin/qoi-next-research/build-headerless/logs/quiet_round*.log。

- **负载**：第 1/2/3 轮起→毕 loadavg = 0.72→0.78、0.72→0.87、0.80→1.23；全程无其他计算进程（仅 udev/systemd），perf multiplexed 三轮均 False；TSC 3.6000 GHz，CPU2，sched_getcpu_start=2。同轮 photo/nv12 memcpy 解码中位 16,384 MP/s、LZ4 解码 6,465、qoypp 609。
- **过程说明**：安静窗口之前还有两次 quiet 尝试（results/quiet_attempt1_*、quiet_attempt2_*）：第 1、2 轮正常（hl245 photo/nv12 约 2.4–2.6 G）但第 3 轮所有算子（含 memcpy/LZ4）同步掉速约 25–30%，判断为主机侧瞬时干扰，整组归档不用于结论。quiet_round* 是第三次、也就是唯一各轮正常且 7 场景均完整的干净 3 轮（所有场景由 quiet_round1..3.json 的 7 个 scenario 与流字节核对）。另：04:07 左右外部清理删除了 ignored 的 bin 构建产物与 bin/.../data/real；本回复测前用未改动源码执行 build.sh -O2 bench 重建同一 headerless_bench，并按 analysis/prepare_real.py 从本地 Windows 壁纸重建 data/real；重建后 win_img28 的 5 个码流字节（6,057,162 / 6,051,947 / 6,051,002 / 6,194,904 / 6,193,770，NV12 与 I420 三轮皆同）与清理前完全一致。正确性测试未重跑，结果仍是 §3 的 114,852 / 114,849。

#### quiet 解码（SIMD，逐轮 MP/s；中位、P95、instr/B 为三轮中位）

| 场景 | 策略 | R1 / R2 / R3 MP/s | 中位 MP/s | 中位 P95 µs | instr/B | branch-miss/B | hw cycles/B |
|---|---|---:|---:|---:|---:|---:|---:|
| photo/nv12 | base245 | 2332.8 / 2346.3 / 2334.3 | 2334.3 | 726.8 | 3.288 | 0.00406 | 1.167 |
| photo/nv12 | **hl245** | **2535.8 / 2614.9 / 2359.5** | **2535.8** | 613.7 | **2.657** | 0.00643 | 1.068 |
| photo/nv12 | hl245raw | 2620.1 / 2557.5 / 2477.2 | 2557.5 | 596.8 | 2.695 | 0.00623 | 1.065 |
| photo/nv12 | 旧 shared245 | 2594.8 / 2616.2 / 2638.6 | 2616.2 | 527.3 | 2.663 | 0.00657 | 1.071 |
| photo/i420 | base245 | 2336.9 / 2497.2 / 2088.8 | 2336.9 | 690.4 | 3.235 | 0.00452 | 1.162 |
| photo/i420 | **hl245** | **2180.0 / 2620.1 / 2423.9** | **2423.9** | 588.6 | **2.642** | 0.00675 | 1.156 |
| photo/i420 | 旧 shared245 | 2463.8 / 2634.6 / 2430.6 | 2463.8 | 668.1 | 2.684 | 0.00657 | 1.103 |
| ui/nv12 | base245 | 2240.6 / 2196.0 / 2187.7 | 2196.0 | 765.2 | 3.703 | 0.00127 | 1.227 |
| ui/nv12 | **hl245** | 2337.4 / 2254.5 / 2252.6 | 2254.5 | 683.0 | 3.693 | 0.00129 | 1.167 |
| ui/nv12 | 旧 shared245 | 2316.3 / 2376.7 / 2338.5 | 2338.5 | 610.8 | 3.747 | 0.00133 | 1.167 |
| gradient/nv12 | base245 | 2463.2 / 2441.4 / 2415.0 | 2441.4 | 657.4 | 4.029 | 0.00085 | 1.144 |
| gradient/nv12 | **hl245** | 2064.9 / 2088.0 / 1895.5 | 2064.9 | 868.0 | 4.634 | 0.00088 | 1.364 |
| gradient/nv12 | 旧 shared245 | 1925.8 / 2130.0 / 2026.2 | 2026.2 | 639.1 | 4.675 | 0.00088 | 1.336 |
| noise/nv12 | base245 | 1813.8 / 1885.6 / 1822.7 | 1822.7 | 948.5 | 4.106 | 0.00084 | 1.516 |
| noise/nv12 | **hl245** | 1921.2 / 1990.5 / 1964.0 | 1964.0 | 877.8 | 4.096 | 0.00084 | 1.463 |
| noise/nv12 | hl245raw | **4535.4 / 4475.4 / 4727.6** | **4535.4** | 345.0 | **1.035** | 0.00049 | 0.605 |
| noise/nv12 | 旧 shared245 | 1972.5 / 1939.3 / 1869.1 | 1939.3 | 821.4 | 4.148 | 0.00084 | 1.442 |
| noise/nv12 | 旧 shared245raw | 4338.3 / 4746.8 / 4409.5 | 4409.5 | 317.0 | 1.036 | 0.00047 | 0.606 |
| real/win_img28/nv12 | base245 | 1566.3 / 1516.9 / 1504.5 | 1516.9 | 7575.0 | 3.739 | 0.02050 | 1.809 |
| real/win_img28/nv12 | **hl245** | 1378.4 / 1514.4 / 1449.8 | 1449.8 | 7884.8 | 3.923 | 0.02004 | 1.860 |
| real/win_img28/nv12 | 旧 shared245 | 1491.7 / 1470.8 / 1474.5 | 1474.5 | 7707.1 | 3.973 | 0.02022 | 1.889 |
| real/win_img28/i420 | base245 | 1530.5 / 1373.3 / 1640.3 | 1530.5 | 7836.1 | 3.682 | 0.02027 | 1.778 |
| real/win_img28/i420 | **hl245** | 1448.7 / 1449.1 / 1477.6 | 1449.1 | 8703.9 | 3.630 | 0.02051 | 1.910 |
| real/win_img28/i420 | 旧 shared245 | 1506.7 / 1409.3 / 1505.0 | 1505.0 | 7523.6 | 3.698 | 0.02034 | 1.825 |

同轮对照（中位 MP/s）：photo/nv12 memcpy 16,384 / LZ4 6,465 / qoypp 609；photo/i420 17,505 / 4,213 / 580；ui 16,913 / 18,173 / 8,560；gradient 14,170 / 17,389 / 764；noise 19,275 / 7,252 / 655；win28/nv12 8,047 / 1,728 / 499；win28/i420 7,221 / 1,618 / 448。

**quiet 解码结论**

- photo/nv12：hl245 2535.8 / 2614.9 / 2359.5（中位 2535.8，P95 613.7 µs），bpp 6.4608 → **三轮均 ≥2,000 MP/s，达标**；base245 2332.8 / 2346.3 / 2334.3、旧 shared245 2594.8 / 2616.2 / 2638.6 也均 ≥2,000。photo/i420：hl245 2180.0 / 2620.1 / 2423.9 → **达标**；base245 2336.9 / 2497.2 / 2088.8 也达标。hl245 的三轮中位与高负载轮（1582.3）相比绝对吞吐提高 1.60×，而 instr/B 2.657、branch-miss/B 0.00643、cycles/B 1.068 与高负载轮一致 → 高负载差异来自主机争用，不是代码行为。
- 相对 base245：photo/nv12 吞吐 1.086×（instr/B 2.657 对 3.288，−19.2%；cycles/B 1.068 对 1.167，−8.5%）；photo/i420 1.037×（2.642 对 3.235）；ui 1.027×（3.693 对 3.703）；gradient 0.846×（4.634 对 4.029，+0.605 instr/B）；noise 1.078×（4.096 对 4.106）；win28 nv12 0.956×（3.923 对 3.739，+4.9%）；win28 i420 0.947×（3.630 对 3.682）。与高负载轮同向：在 DIFF4 密集的 photo 上 hl245 更快，gradient/win28 上因共享判定仍略慢于 base245。
- 相对旧 shared245：吞吐比 0.969×（photo/nv12）、0.984×（i420）、0.964×（ui）、1.019×（gradient）、1.013×（noise）、0.983×（win28 nv12）、0.963×（win28 i420）；instr/B 仍全线略低（如 photo 2.657 对 2.663、i420 2.642 对 2.684、win28 nv12 3.923 对 3.973），branch-miss/B 基本持平（photo 0.00643 对 0.00657），cycles/B photo 1.068 对 1.071 → 取消组头相对旧语法约同速（±4% 内），而字节少 4,019 B（photo）。
- noise：hl245raw 4,535.4 / 4,475.4 / 4,727.6 MP/s（1.035 instr/B、0.605 cycles/B、P95 345.0 µs），比高负载轮 2,223.4 翻倍；base245 1,822.7（4.106 instr/B），旧 shared245raw 4,409.5（1.036 instr/B）。
- 特殊标签分支成本在 quiet 下复核：UI hl245 与 base245 的 instr/B 3.693 对 3.703、branch-miss/B 0.00129 对 0.00127、cycles/B 1.167 对 1.227、吞吐 1.027×；gradient instr/B 4.634 对 4.029（+0.605）、branch-miss/B 0.00088 对 0.00085、cycles/B 1.364 对 1.144、吞吐 0.846×。与 §5.3 结论一致：首标签判别几乎不增加 branch miss，gradient 的额外代价来自共享支路代码本身（旧语法同样 4.675 instr/B）。

#### quiet 编码（三轮中位；逐轮与同轮 LZ4 三项比较同 §5.2 口径）

| 场景 | 策略 | 三轮编码 MP/s | 中位 P95 µs | instr/B | 耗时比 vs LZ4（R1/R2/R3） | 三项均低 |
|---|---|---:|---:|---:|---|---:|
| photo/nv12 | base245 | 1460.2 / 1314.5 / 1554.4 | 973.4 | 5.356 | 0.72 / 0.71 / 0.66 | 3/3 |
| photo/nv12 | **hl245** | 1576.3 / 1476.2 / 1697.8 | 991.0 | 5.793 | 0.67 / 0.63 / 0.61 | **3/3** |
| photo/nv12 | 旧 shared245 | 1653.4 / 1372.8 / 1615.9 | 928.1 | 5.775 | 0.64 / 0.68 / 0.64 | 3/3 |
| photo/i420 | base245 | 1490.5 / 1635.3 / 1573.7 | 973.5 | 5.460 | 0.48 / 0.44 / 0.45 | 3/3 |
| photo/i420 | **hl245** | 1582.0 / 1593.1 / 1556.2 | 1003.6 | 5.824 | 0.45 / 0.45 / 0.45 | **3/3** |
| photo/i420 | 旧 shared245 | 1456.8 / 1604.3 / 1453.7 | 1230.3 | 5.816 | 0.49 / 0.45 / 0.48 | 3/3 |
| ui/nv12 | hl245 | 1811.0 / 1505.1 / 1656.3 | 1074.8 | 4.846 | 4.33 / 4.74 / 5.29 | 0/3 |
| gradient/nv12 | hl245 | 618.0 / 620.4 / 620.0 | 2197.2 | 12.288 | 10.37 / 10.40 / 10.81 | 0/3 |
| noise/nv12 | hl245 | 1377.4 / 1570.9 / 1413.9 | 1061.6 | 5.984 | 1.65 / 1.52 / 1.66 | 0/3 |
| noise/nv12 | hl245raw | 1528.5 / 1504.2 / 1572.1 | 1048.4 | 5.652 | 1.49 / 1.59 / 1.49 | 0/3 |
| win28/nv12 | hl245 | 620.1 / 658.1 / 652.4 | 17384.7 | 9.303 | 0.60 / 0.57 / 0.58 | 3/3 |
| win28/i420 | hl245 | 622.3 / 632.7 / 615.9 | 17469.8 | 9.209 | 0.60 / 0.58 / 0.57 | 3/3 |

**quiet 编码结论**：五个编码器在 photo/nv12、photo/i420、win28/nv12、win28/i420 均 3/3 轮三项低于同轮 LZ4（photo/nv12 hl245：字节 846,825 对 1,567,492、instr 5.793 对 7.545、耗时比 0.61–0.67）；UI/gradient/noise 为 0/3。相对 base245 的 instr/B 增量与高负载轮一致（photo +0.36–0.44、其余约 +0.87–0.95；hl245 与旧 shared245 编码器基本相同）。quiet 编码吞吐中位：hl245 photo/nv12 1,576.3、photo/i420 1,582.0 MP/s（高负载轮 952.3 / 923.9）。完整逐轮表见 QUIET_SUMMARY.md §2/§3 与 quiet_bench_all.csv。

## 6. 局限与未解决项

- **高负载窗口无效、已由 quiet 复测补齐**：高负载正式轮 loadavg 4.62–6.01，memcpy/LZ4 等绝对对照慢 2–3.7×，该组 photo/nv12 的 ≥2,000 MP/s 判据未达（hl245 1560.2/1582.3/1727.5），只能作相对比较；原始数据仍保留在 bench_round*。随后的低负载 quiet 复测（§5.4，loadavg 0.72→1.23、无并发计算、7 场景均完整）中 hl245 photo/nv12 2535.8 / 2614.9 / 2359.5 MP/s、photo/i420 2180.0 / 2620.1 / 2423.9 MP/s，bpp 6.4608，三轮均 ≥2,000 → 两个布局的该判据**均已达成**；base245 两个布局也 3/3 达标。quiet 的 instr/B、branch-miss/B、cycles/B 与高负载轮一致，差异来自主机争用。标量参考仍只有高负载单轮（§5.1 脚注），未在 quiet 窗口重跑。
- **实验 flags/标签需并入 canonical**：bit20（headerless）、bit21（sharedraw）、标签 0x10/0x11 是本实验分配；按第六轮集成检查须进入统一的「flags×合法标签集合」表，并确认与 alpha/dict/其它位宽 flags 位不冲突。本实验只覆盖无字典、无 alpha、{2,4,5}、4:2:0、LEFT、16 样本、32 B 头；其他组合/带 A 的十块组/短尾行为按 PLAN 继续逐块，不在本报告验证范围。
- **不是普适默认**：无共享组内容的 gradient 解码 instr/B +15%、cycles/B +25%，win28/nv12 解码 instr +4.9%，编码端 +0.36–0.95 instr/B；UI/gradient 的 LZ4 字节仍小 19–35 倍；噪声仅 hl245raw 把膨胀压到 1.0104× 但仍大于 LZ4 1.04% 且编码不达标。内容自适应/帧级标志（单遍决策）未实现，仍为后续设计项。
- **total_tags 语义变化**：headerless 下 total_tags 不再等于 full_blocks（photo 36,479 对 98,304），下游若把 total_tags 当真值需同步修改；旧组头流的组头字节不计入 total_tags，与新语义不可直接横比（本报告已分别列出）。解码器 total_tags 只在 DEC_OK 时写入。
- **范围**：只测 7 个场景（photo/nv12+i420、ui、gradient、noise、win_img28 nv12+i420）与合成/真实图各一；未扩到完整 37 项语料、win_img0/win_img50、其他真实图、视频/透明素材；未测 AVX2/NEON/不同编译器；只用 g++ 16.2.1 -O2 SSE2 基线。未做形式化单遍证明/读写游标 trace；没有完整 fuzz（但覆盖严格截断前缀、头部字段与保留标签非法位置）。
- **兼容**：旧组头语法仅在 ../shared-hybrid/ 原样保留并作为对照，本目录不改它；新解码器拒绝旧分组 flags 与载荷级旧组头（40 例 0 接受）。old base245 与新 base245 字节相同、互解。未实现跨语法自动识别（按设计禁止试解）。
- **编码器暂存**：仍为每组 BlockRec[6]=108 B；没有把「首块先写」做到零暂存（要判全组必须知道六块类型）；单遍无回填由结构+测试支持，未做形式化验证。

## 7. 复现

在 WSL 仓库根 /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next：

    # 一键：构建、两套正确性测试、三轮正式（CPU2，25×3，7 场景）、标量参考轮、汇总
    bash research/qoi-next/headerless/run_all.sh

    # 分步
    bash research/qoi-next/headerless/build.sh -O2 all
    taskset -c 2 bin/qoi-next-research/build-headerless/headerless_codec_test
    QNH_BUILD_DIR="$PWD/bin/qoi-next-research/build-headerless/varScalar" \
      bash research/qoi-next/headerless/build.sh "-O2 -DQNH_NO_SIMD" test
    taskset -c 2 bin/qoi-next-research/build-headerless/varScalar/headerless_codec_test
    bash research/qoi-next/headerless/formal_rounds.sh
    taskset -c 2 bin/qoi-next-research/build-headerless/headerless_bench --cpu 2 --round 1 \
      --samples 25 --warmup 3 --with-scalar --scenarios photo/nv12 \
      --out research/qoi-next/headerless/results/bench_scalar_photo.json
    python3 research/qoi-next/headerless/summarize.py

    # 低负载复测（quiet，7 场景×25×3，CPU2；日志写 ignored bin/.../logs/）
    bash research/qoi-next/headerless/quiet_rounds.sh
    python3 research/qoi-next/headerless/summarize.py quiet

## 8. 文件清单

- research/qoi-next/headerless/qn_hless_decode.hpp：headerless 实验解码器（标量参考路径 + SSE2 快路径；三模式模板；0x10/0x11 仅完整组首块；total_tags 输出；flags 精确匹配）。
- research/qoi-next/headerless/qn_hless_encode.hpp：headerless 实验编码器（每完整组 recs[6] 108 B 暂存；全 DIFF4→0x10、全 RAW 且 sharedraw→0x11，否则六普通记录；append-only Writer；encode_bound 不加组头）。
- research/qoi-next/headerless/headerless_codec_test.cpp：114,852 项正确性/边界/错误/页尾保护/独立参考编码器测试。
- research/qoi-next/headerless/headerless_bench.cpp：同一二进制 5 解码算子 + 5 编码算子 + memcpy/LZ4/qoypp 对照的绑核基准，逐样本校验，输出 JSON。
- research/qoi-next/headerless/build.sh、formal_rounds.sh、quiet_rounds.sh、run_all.sh、summarize.py（可选参数 quiet 读取 quiet_round*.json 并写 quiet_*/QUIET_SUMMARY.md）。
- research/qoi-next/headerless/results/：原始逐样本 bench_round1..3.json（高负载正式轮）与 quiet_round1..3.json（低负载复测）；bench_scalar_photo.json；test_output.txt、test_output_scalar.txt；bench_all.csv（273 行）、streams.csv（105 行）、summary.json、SUMMARY.md（高负载轮汇总）；quiet_bench_all.csv、quiet_streams.csv、quiet_summary.json、QUIET_SUMMARY.md（quiet 汇总）；quiet_attempt1_*、quiet_attempt2_*（受主机瞬时干扰的两组尝试，仅存档）。注：原 results/*.log 在 04:07 左右被外部清理删除；quiet 控制台日志改存 ignored 的 bin/qoi-next-research/build-headerless/logs/。
- bin/qoi-next-research/build-headerless/（ignored 构建产物）：本轮复测时仅重建了 headerless_bench（04:08，源码未改）与 logs/quiet_round*.log；原 headerless_codec_test、varScalar/ 及 data/real 在 04:07 外部清理中被删除（data/real 已按 analysis/prepare_real.py 重建，win28 码流字节与清理前一致；headerless_codec_test/varScalar 未重建，按需 bash build.sh -O2 all 可重建）。
- 只读引用：research/qoi-next/shared-hybrid/qn_hybrid_encode.hpp / qn_hybrid_decode.hpp（旧组头语法的同轮对照与旧流拒绝测试；未修改）。
