# QOI Next 第四轮 共享标签 N=6 + 精简档位 {2,4,5} 组合验证报告（shared-hybrid）

对应共享任务 `task-19` / 时间线 `tree-e2c8932445f9bd14` / tasks=`shared-hybrid`。写入范围仅 `research/qoi-next/shared-hybrid/` 与 `bin/qoi-next-research/build-shared-hybrid/`；`lean-tiers/`、`shared-tag/`、`hotpath/`、`prototype/` 等目录未修改；未执行 git add / commit / stage。本报告的码流是**实验码流**：flags、标签值与组头均为本实验约定，不是定稿规范，也不是 prototype 兼容码流（flags/标签实验性明确，见第 1 节）。

## 0. 结论摘要

- **组合码率更低，符合 PLAN 预期。** 生成 `photo` 1024×1024 4:2:0（LEFT、无字典、无 alpha、单 Slice、16 样本块、32 B 头、保留 RUN/RAW）上，`shared245`（{2,4}∪{5} 逐块判型 + N=6 同模式共享组头）为 **850,844 B = 6.4914 bpp**。相对第三轮 `shared6`（876,506 B / 6.6872 bpp）少 25,662 B（**−0.1958 bpp，−2.93%**）；相对 `base245`（{2,4,5} 逐块，908,650 B / 6.9324 bpp）少 57,806 B（**−0.4410 bpp，−6.36%**）；相对 `base24`（934,312 B / 7.1282 bpp）少 83,468 B（−0.6368 bpp，−8.93%）。与 PLAN 的约 6.49 bpp 估算一致（6.4914，逐字节 850,844）。`shared245raw` 在本图也是 850,844 B（该图没有全 RAW 组）。
- **速度仍稳定 ≥2,000 MP/s（photo/nv12 与 photo/i420，三轮均达标）。** 同一程序、绑核 CPU2、25 样本×3 轮、loadavg 3.13–3.17（并发第四轮其它工作流）：`shared245` 的 photo/nv12 逐轮中位 **2633.3 / 2473.6 / 2644.6 MP/s**（逐轮 P95 550.1 / 658.9 / 742.0 µs），photo/i420 为 **2394.6 / 2516.4 / 2413.3 MP/s**（P95 693.8 / 807.8 / 720.4 µs），且同一码流 6.4914 bpp 落在 6–7 → 按第三轮沿用判据，**组合方案达标**。四个必比方案（base24、shared24、base245、shared245）及 `shared24raw` / `shared245raw` 在 photo/nv12 与 i420 上均 **3/3 轮 ≥2,000 MP/s**；base24 仍因 7.1282 bpp 超 7 而不满足码率判据。
- **代价是每个混合组 +1 B，但组内省标签使其净赢。** photo 的 16,384 个完整组中全 DIFF4 组 12,365、混合组 4,019、全 RAW 组 0：`908,650 + 16,384 − 6×12,365 = 850,844 B`；显式块标签从 98,304 降到 24,114。加入 DIFF5 只把 4,277 个原本 {2,4} 的 RAW 块改成 DIFF5（RAW 6,325→2,048），**不改变任何全 DIFF4 组**（全 DIFF4 组数仍为 12,365），因此 6.6872→6.4914 的 −0.1958 bpp 全部来自 DIFF5 对 RAW 的替换（与 shared6 相比）。
- **指令/分支代价：** `shared245` 解码 nv12 为 **2.66 instr/B、0.0066 branch-miss/B**（i420 2.68 / 0.0066），低于 `base245` 的 3.29（i420 3.24）和 `base24` 的 2.96（2.91），略高于 `shared24` 的 2.53（2.43）；多出的 branch miss（0.0066 对 base245 0.0042）来自组头/混合组分支，但省下的块标签指令仍占优。
- **内容相关，不能默认启用。** `shared245` 相对 `base245` 在 UI 上 bpp 2.2191→2.3441（+0.1250，+5.63%）、gradient 2.9619→3.0869（+0.1250，+4.22%）、真实 win_img28 5.2580→5.3775（+0.1195，+2.27%），因为它们的全 DIFF4 组只有 0 / 0 / 1,043（占 0.72%）；速度也没有一致收益（win_img28 1485.6 对 1533.8 MP/s 同轮）。**只应在 DIFF4 密集内容上经帧级标志/单遍选择启用**；分组共享不能作为普适默认（默认仍应是 `base245` 或由内容判定）。
- **整组 RAW 只对噪声/全 RAW 内容有意义：** `noise/nv12` 的 shared245 为 12.8752 bpp（比 base245 12.7502 多 16,384 B）；`shared245raw` 把 16,384 个全 RAW 组写为组头+96 B，降到 **12.1252 bpp**（比 base245 少 81,920 B，仍是原始帧的 1.0104×），解码 1900.0 / 4481.1 / 5031.6 MP/s（P95 870.0 / 332.9 / 439.2 µs；instr/B 1.04，br-miss/B 0.0005）。photo 没有全 RAW 组，groupraw 无收益（与 shared245 同字节）；win_img28 仅 189 个全 RAW 组（省 1,134 B），UI 85 组（省 510 B，仅共享 24 的 raw 模式），gradient 0。
- **编码对比 LZ4 Frame level 0：** photo/nv12 与 photo/i420 上六种模式的编码**三轮全部满足耗时、instr/B、字节三项均低于同轮 LZ4**（例如 photo/nv12 shared245：6.4914 bpp；编码中位 703.7 / 693.0 / 658.6 µs 对 LZ4 1105.6 / 1060.6 / 1004.0 µs；5.78 instr/B 对 7.55；850,844 B 对 1,567,492 B）。真实 win_img28 nv12/i420 的单轮补充也六模式全部三项均低（字节比 0.825–0.884，耗时比 0.49–0.70，instr 比 0.70–0.89）。**噪声、UI、gradient 不达标**：噪声字节为 LZ4 的 1.010–1.073×、instr 为 4.29–5.67×、耗时为 1.37–2.03×；UI/gradient 的 LZ4 字节小 19–38 倍。
- **正确性：** `hybrid_codec_test` **53,584 checks / 0 failures**；仅标量构建（`-DQNH_NO_SIMD`）**53,581 checks / 0 failures**（少 3 项为被跳过的 SIMD 内核单测）。覆盖 20 尺寸×2 布局×6 图案×6 模式矩阵、独立参考编码器逐字节比对、独立流扫描器、14 个档位边界残差×6 模式、整组语法精确字节数、生成图与真实 win_img28、NV12↔I420、容量与严格单遍 Writer、6 模式头部/载荷损坏与 **53,764 条严格截断前缀（0 接受、标量/SIMD 状态码 0 不一致）**、36 次 mmap 页尾保护运行。

## 1. 实验码流（非定稿，不依赖 prototype）

固定子集沿用 shared-tag / lean-tiers：YUV 4:2:0、alpha=0、LEFT 预测、无字典、单 Slice（`slice_rows` 仅作偶数对齐约束，不是 Slice 目录）、16 样本块、保留 RUN 与 RAW、32 B 头；NV12 与 I420 的逻辑样本相同，因此同几何下两者编码码流逐字节相同。

### 1.1 32 B 头

| 偏移 | 长度 | 字段 |
|---:|---:|---|
| 0 | 4 | magic `QNXT` |
| 4 | 1 | version = 1 |
| 5 | 1 | model = 1（YUV） |
| 6 | 1 | sampling = 2（4:2:0） |
| 7 | 1 | alpha = 0 |
| 8 | 4 | width，LE32 |
| 12 | 4 | height，LE32 |
| 16 | 4 | flags，LE32 |
| 20 | 1 | slice_rows（0 或偶数；只记录/校验，不改变 payload） |
| 21 | 1 | group_n（分组模式 6；逐块模式 0） |
| 22 | 2 | 保留，必须 0 |
| 24 | 4 | full_blocks：由几何推导的完整 16 样本块数，LE32 |
| 28 | 4 | 保留，必须 0 |

`full_blocks = H·⌊W/16⌋ + 2·⌈H/2⌉·⌊⌈W/2⌉/16⌋`，编码器在写任何载荷字节之前一次写入（无回填）；解码器按几何重算并校验。`slice_rows` 仅要求为偶数以保证 32×2 组不跨 Slice 边界；本实验不实现 Slice 目录。

### 1.2 flags 与六种模式（实验位）

`flags = (1<<2) | (1<<17) | (mask << 12) | (grouped ? 1<<18 : 0) | (groupraw ? 1<<19 : 0)`。`mask` 的 bit0 启用 DIFF2（恒为 1），bit3 启用 DIFF5；本实验只接受 `0x05`（{2,4}）与 `0x0D`（{2,4,5}）。bit17 是 hybrid 实验族标志；prototype（flags 4/5/6）、lean-tiers（bit10/11；例如 23556、56324）、shared-tag（bit11；0x804、0x1804、0x3804）都与本实验 flags 不同，本解码器要求整个 flags 字**精确等于**请求模式的期望值，否则 `DEC_ERR_FORMAT`。

| 模式 | mask | flags（十进制） | flags（hex） | 分组 | 允许 GROUP_RAW | 说明 |
|---|---:|---:|---|---|---|---|
| base24 | 0x05 | 151556 | 0x25004 | 否 | 否 | {2,4} 逐块（对照） |
| shared24 | 0x05 | 413700 | 0x65004 | 是 | 否 | {2,4} 共享组（对照） |
| base245 | 0x0D | 184324 | 0x2D004 | 否 | 否 | {2,4,5} 逐块（对照） |
| shared245 | 0x0D | 446468 | 0x6D004 | 是 | 否 | **本任务组合主方案** |
| shared24raw | 0x05 | 937988 | 0xE5004 | 是 | 是 | {2,4} 共享 + 整组 RAW |
| shared245raw | 0x0D | 970756 | 0xED004 | 是 | 是 | {2,4,5} 共享 + 整组 RAW |

### 1.3 标签与组头（实验约定）

完整 16 样本块标签：`RUN=0x00`、`DIFF2=0x01`、`DIFF4=0x02`、`RAW=0x03`、`DIFF5=0x07`；`DIFFb` = 标签后 2·b B（DIFF2=4 B、DIFF4=8 B、DIFF5=10 B），16 个残差按位偏移 i·b LSB-first 小端打包（与 prototype 的 DIFF2/DIFF4 布局相同）。未启用标签（如 {2,4} 模式中的 DIFF5）及 DIFF3/DIFF6/INDEX 等一律拒绝。短尾块直接写有效长度原值、无标签，不查/不写字典。

完整几何扫描组为 32×2 的六块：上行 Y 左、上行 Y 右、下行 Y 左、下行 Y 右、U、V（共 96 样本）。分组模式对每个**完整组**先写 1 B 组头：

| 组头 | 名称 | 后续内容 | 字节 |
|---:|---|---|---:|
| 0x00 | GROUP_MIXED | 6 条普通块记录（各自标签+载荷） | 1 + Σ(1+payload) |
| 0x01 | GROUP_DIFF4 | 6×8 B DIFF4 载荷，无块标签 | 49 |
| 0x02 | GROUP_RAW | 6×16 B RAW 载荷，无块标签；仅 groupraw 模式允许 | 97 |

- 逐块分类顺序为 **RUN → DIFF2 → 最小可行已启用档位（DIFF4，若 mask 含 DIFF5 则 DIFF5）→ RAW**；“全 DIFF4 组”指 {2,4,5} 分类后六块**全部恰为 DIFF4**（不含 DIFF2/DIFF5/RUN/RAW）；“全 RAW 组”同理。
- 不完整几何组（尾部行/列）不写组头，全部块按逐块语法/原值短尾处理；逐块模式永不写组头。
- **字节推算（photo）**：{2,4,5} 逐块 32B 头+98,304 标签+载荷 = 908,650 B。`shared245 = 908,650 + 16,384 − 6×12,365 = 850,844 B`。等价地：每个全 DIFF4 组由逐块 54 B 变 49 B（省 5 B），其它完整组各 +1 B；总变化 = +完整组数 − 6×全DIFF4组数。全 RAW 组由混合写法 103 B 变 97 B（省 6 B；较逐块 102 B 省 5 B）。
- **容量上界**：`encode_bound(W,H,mode) = 32 + raw_bytes + full_blocks + (grouped ? complete_groups : 0)`，共 32 B 头 + 原始采样 + 每完整块最多 17 B + 分组每完整组最多 1 B 组头（混合组最坏 103 B）。实际码流通常更小。
- 该实验码流不复用 prototype 的任何 flags/组语法；测试断言 prototype/lean/shared-tag 的 flags 被本解码器拒绝，跨模式（包括 base↔shared、24↔245）也全部 `DEC_ERR_FORMAT`。

## 2. 实现

- [qn_hybrid_decode.hpp](qn_hybrid_decode.hpp)：C++14 独立头文件（namespace `qnhybrid`）；`decode_nv12` / `decode_i420(src,src_size,dst,dst_size,W,H,unpack,mode)`；`unpack ∈ {UNPACK_SCALAR, UNPACK_SIMD}`。标量路径覆盖任意尺寸/短尾/奇数 Slice；SSE2 快路径仅用于 `W % 32 == 0 && H 为偶数` 的完整几何（其余尺寸走同一标量参考路径，即使请求 SIMD）。
- [qn_hybrid_encode.hpp](qn_hybrid_encode.hpp)：`encode_nv12` / `encode_i420(src,W,H,dst,cap,&n,mode,slice_rows=0)`，任意尺寸/短尾走通用标量几何路径；完整几何用 SSE2 分类（无 SIMD 构建用标量分类）。`encode_bound` 给出最坏上界。
- **严格单遍**：编码器按扫描组顺序读输入一次；输出经 append-only Writer 只向 `dst+pos` 追加，`pos` 只增不减，没有 seek/回填接口；32 B 头（含几何推导的 `full_blocks`）在首个载荷字节之前一次写出，之后不改写。每组只保留一个 `BlockRec recs[6]`（判完成员后立即写出），不跨组缓存。完整几何中先临时分类 6 块（`plen` 0/4/8/10/16 = RUN/DIFF2/DIFF4/DIFF5/RAW），统计组大小后做一次容量检查，再直接写 `dst+pos` 并推进 `pos`：仍然只追加，不覆盖已交付字节，也不会写到 `cap` 之外。
- **解码器**：SIMD 快路径把六块展开、四个左值（Y0/Y1/U/V）全部放在 xmm 寄存器，不构造左值/输出指针数组；DIFF4/DIFF2/DIFF5 在主路径内联，RUN/RAW 经 `noinline` 的 `decode_other_slow`；组头直接在主循环内分派 GROUP_DIFF4（六次展开）→ GROUP_RAW（六次 16 B 复制+重建左值）→ GROUP_MIXED（六次带标签块解码）。该实现把第一版数组辅助实现的 instr/B 从 4.0–4.6 降到 2.66–3.29。
- **工作内存/静态表/暂存**：{2,4} 模式解码静态查找表 **1,024 B**（256×4 B `lut2`）；{2,4,5} 模式 **3,072 B**（+1024×2 B `lut10`）；首次使用时以 `static const` 初始化一次，进程内复用。编码器无堆分配、无静态查找表；每组暂存 `BlockRec recs[6]`，`sizeof(BlockRec)=18 B` → **108 B**，另有 NV12 去交织的 2×16 B 栈临时量。解码器无堆分配；四个左状态（标量 4 B；SIMD 4×16 B 向量寄存器）+ NV12 `ub/vb` 2×16 B 栈临时量。
- **SIMD 内联**：本实验仅为 SSE2 `-O2`；无 AVX2/NEON，无 `-march`；标量构建用 `-DQNH_NO_SIMD` 验证可移植路径。

## 3. 正确性验证

主构建（`g++ -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter`，WSL x86-64，SSE2 基线）运行 `hybrid_codec_test`：输出 **`hybrid_codec_test: 53584 checks, 0 failures`**（[test_output.txt](results/test_output.txt)）。仅标量构建（`-O2 -DQNH_NO_SIMD`）输出 **53,581 checks, 0 failures**（[test_output_scalar.txt](results/test_output_scalar.txt)；少 3 项为被 `#if QNH_HAVE_SSE2` 跳过的 expand 内核单测）。

| 类别 | 覆盖与计数 |
|---|---|
| 尺寸/布局/图案/模式矩阵 | 20 尺寸（1×1、1×2、2×1、2×2、3×2、15×1、16×1、17×1、31×2、31×3、32×2、33×2、33×3、37×19、47×3、48×3、63×5、64×64、65×65、280×175）× I420/NV12 × 6 图案（全零 RUN、两种混合 fill_plane、+3 残差斜坡全 DIFF4、+10 残差斜坡全 DIFF5/RAW、均匀随机全 RAW）× 6 模式 = **1,440 组**。每组与独立参考编码器逐字节相同、独立扫描器统计一致；标量+SIMD 双解码等于原帧且互为一致；容量 actual−1 拒绝且不写、actual 成功且与参考一致，尾部字节不写；尾随字节拒绝；其余 5 模式均 `DEC_ERR_FORMAT`。 |
| 独立参考模型 | 测试内独立实现几何计数、规范标签判定、逐位打包（非调用 codec 的打包器）、组分类与组头选择、完整参考码流生成器；另写独立组头感知的流扫描器。每个 `encode_checked` 都检查大小上界、头部全字段、`full_blocks`、字节与独立模型全等、扫描器统计全等。 |
| 档位边界 | 14 个残差（0、±1、±2、±7/8、±15/16、±32、−128、127）构成 32×2 单完整组帧（六块同为该残差）×6 模式：验证 RUN/DIFF2/DIFF4/DIFF5/RAW 标签计数、在 {2,4} 下 DIFF5 退为 RAW、组头分别为 0x01（全 DIFF4）、0x02（groupraw 全 RAW）、0x00（混合）及精确字节数。 |
| 整组语法精确字节 | 32×2 单组四类帧的六模式流长（见 5.1 下表）；例如 ramp3 全 DIFF4 的 shared245 为 32+49=81 B，随机全 RAW 的 shared245raw 为 32+97=129 B，shared245 为混合 32+1+6×17=135 B。 |
| 生成图与锁定字节 | photo 1024² NV12+I420、ui/gradient/noise NV12 的 1024²；六模式往返（标量+SIMD）并锁定流字节（见 5.1 表）。photo 的 NV12 与 I420 码流逐字节相同。 |
| 真实图 | `win_img28` 3840×2400 的 I420 与 NV12：六模式往返与锁定字节（见 5.1 表）；两种布局码流相同。 |
| NV12 ↔ I420 | 9 个尺寸（1×1、2×2、16×1、17×1、31×3、33×3、37×19、64×64、280×175）先 i420→nv12→i420 校验；六模式下 I420/NV12 编码码流逐字节相同，解码分别为对应布局，解出的逻辑平面互转一致。 |
| Slice 对齐 | 64×64 mixed 帧上六模式 × `slice_rows ∈ {2,4,…,32}`：除偏移 20 外整条码流逐字节相同，标量/SIMD 都正确解码；奇数 `slice_rows`（1、3）编码返回 `DEC_ERR_FORMAT`，头部注入奇数返回 `DEC_ERR_FORMAT`。 |
| 头部/错误流 | 六模式逐一：魔数、version、model、sampling、alpha、缺 DIFF2 位、缺 hybrid family 位、额外字典位、翻转 mask 位、翻转 grouped/groupraw 位、未知高位、prototype flags（4）、lean-tiers flags（23556）、shared-tag flags（0x1804）、group_n、保留 22/23/28/31、full_blocks±1、宽高不符、奇数 slice_rows、尾随字节，均返回约定错误码。payload：非法组头 0x03/0xFF；无 groupraw 标志的 GROUP_RAW；打开 groupraw 标志仍可解原混合流；{2,4} 解码器拒绝 DIFF5 标签；混合组非法标签 0x04/0x05/0x06/0x08/0x40；截断 GROUP_DIFF4 体（少 1 B → `DEC_ERR_TRUNCATED`）。 |
| 严格截断前缀 | 10 条流（64×64 mixed 的 5 个模式、37×19 shared245、33×3 shared245raw、32×2 DIFF5 shared245、32×2 all-RAW shared245raw、17×1 I420 shared24raw）：对每个 cut=32..size−1 标量/SIMD 各解一次，**53,764 例，0 例被接受，0 例标量/SIMD 状态码不一致**。 |
| 容量与 Writer | 解码 `dst_size=need−1` → `DEC_ERR_CAPACITY` 且输出缓冲一个字节也未写；空 dst/src、坏 unpack、坏 layout、坏 mode、0 宽/高均被拒绝。编码：`cap=40` 返回容量错误，前 32 B 头与参考流相同、索引 40 及以后未写；`cap=31` 一字节未写；`cap=actual` 成功且与参考相同、尾后哨兵未动；`cap=bound` 成功。 |
| 页尾保护 | mmap 后紧接 `PROT_NONE` 页：6 个帧夹具（64×64 mixed、37×19 mixed、32×2 四种图案、17×1 短尾）×6 模式 = **36 次** guarded encode + scalar/SIMD guarded decode；编码与普通缓冲逐字节相同、解码等于原帧，无越界读。 |
| SIMD 内核 | expand2/expand4/expand5 各 3,000 组随机载荷与测试内逐位标量读取器比较，0 不一致。 |

测试同时断言：`shared245` 等分组流的组数等于 `complete_group_count(W,H)`，且 `group_diff4+group_mixed+group_raw==groups`；无 groupraw 标志时 `group_raw==0`；逐块模式 `groups==0` 且 `explicit_tags==full`。

## 4. 基准方法

- **环境**：WSL2 x86-64，Intel Core i9-9900K @ 3.60 GHz（16 逻辑核），Linux 6.18.58.1-microsoft-standard-WSL2，`g++ 16.2.1`，TSC 3.6000 GHz；`perf_event_open`（per-thread cycles / instructions / branch-instructions / branch-misses，`exclude_kernel=1`、`exclude_hv=1`）可用且三轮均未 multiplex。
- **编译与绑核**：`g++ -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter`，SSE2 基线、无 `-march`/`-mavx2`；`taskset -c 2` + 程序内 `sched_setaffinity`（`cpu=2`，`sched_getcpu_start=2`）。
- **轮次与负载**：正式三轮（photo/nv12、photo/i420、noise/nv12），每场景 25 个时序样本、每场景先预热 3 次；1 分钟 loadavg 开始/结束为 3.17→3.16、3.16→3.14、3.14→3.13（与其它第四轮工作流并发，非安静窗口）。补充单轮（ui/nv12、gradient/nv12、real/win_img28/nv12、real/win_img28/i420）loadavg 3.04→3.25；标量参考单轮（photo/nv12，`--with-scalar`）3.25→3.31。绝对 MP/s 仅作同机同条件比较，instr/B、branch-miss/B 与同轮对照更稳定。
- **计时**：每个样本按轮转顺序调用各算子；`CLOCK_MONOTONIC_RAW` 与 `__rdtscp` 夹住被测调用并同时启停 perf 计数器；校验（解码 `memcmp` 原帧，编码 `memcmp` 预编码期望流）在计时区间之外执行；输入、输出、码流缓冲均在构造时分配并跨样本复用。
- **指标**：bpp = 8×码流字节/像素（含 32 B 头）；MP/s = 像素数/中位耗时；P95 为 25 个样本线性插值 95 分位；instr/B、branch-miss/B、cycles/B 按**原始输入帧字节**归一（1024² 4:2:0 = 1,572,864 B，3840×2400 = 13,824,000 B）。
- **同程序对照**：同一二进制同一轮内比较 6 种 hybrid 模式 + `memcpy` + `LZ4`（Frame level 0，`LZ4F_max64KB`/linked/no checksum/compressionLevel=0/autoFlush=0）+ `qoypp`。

## 5. 结果

完整逐轮逐算子表见 [SUMMARY.md](results/SUMMARY.md)、[bench_all.csv](results/bench_all.csv)、原始 `results/bench_round{1,2,3}.json`、`bench_supplementary.json`、`bench_scalar_photo.json`。

### 5.1 码率总览（含 32 B 头，bpp）

| 场景 | base24 | shared24 | base245 | shared245 | shared24raw | shared245raw | 全DIFF4组/总组 |
|---|---:|---:|---:|---:|---:|---:|---:|
| photo/nv12 | 7.1282 | 6.6872 | 6.9324 | **6.4914** | 6.6868 | 6.4914 | 12,365 / 16,384 |
| photo/i420 | 7.1282 | 6.6872 | 6.9324 | **6.4914** | 6.6868 | 6.4914 | 12,365 / 16,384 |
| noise/nv12 | 12.7502 | 12.8752 | 12.7502 | 12.8752 | 12.1252 | 12.1252 | 0 / 16,384 |
| ui/nv12 | 2.3135 | 2.4385 | 2.2191 | 2.3441 | 2.4346 | 2.3441 | 0 / 16,384 |
| gradient/nv12 | 2.9649 | 3.0899 | 2.9619 | 3.0869 | 3.0899 | 3.0869 | 0 / 16,384 |
| real/win_img28/nv12 | 5.4585 | 5.5780 | 5.2580 | 5.3775 | 5.5689 | 5.3765 | 1,043 / 144,000 |
| real/win_img28/i420 | 5.4585 | 5.5780 | 5.2580 | 5.3775 | 5.5689 | 5.3765 | 1,043 / 144,000 |

锁定字节（测试断言，六模式列顺序同表头）：

| 场景（1024² 除注明） | base24 | shared24 | base245 | shared245 | shared24raw | shared245raw |
|---|---:|---:|---:|---:|---:|---:|
| photo/nv12 = photo/i420 | 934,312 | 876,506 | 908,650 | 850,844 | 876,452 | 850,844 |
| ui/nv12 | 303,232 | 319,616 | 290,866 | 307,250 | 319,106 | 307,250 |
| gradient/nv12 | 388,612 | 404,996 | 388,228 | 404,612 | 404,996 | 404,612 |
| noise/nv12 | 1,671,200 | 1,687,584 | 1,671,200 | 1,687,584 | 1,589,280 | 1,589,280 |
| real/win_img28（3840×2400，nv12=i420） | 6,288,156 | 6,425,898 | 6,057,162 | 6,194,904 | 6,415,380 | 6,193,770 |

**photo 组统计与标签：**

| 模式 | 字节 | bpp | RUN | DIFF2 | DIFF4 | DIFF5 | RAW | 显式标签 | 全DIFF4组 | 混合组 | 全RAW组 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| base24 | 934,312 | 7.1282 | 0 | 264 | 91,715 | 0 | 6,325 | 98,304 | 0 | 0 | 0 |
| shared24 | 876,506 | 6.6872 | 0 | 264 | 91,715 | 0 | 6,325 | 24,114 | 12,365 | 4,019 | 0 |
| base245 | 908,650 | 6.9324 | 0 | 264 | 91,715 | 4,277 | 2,048 | 98,304 | 0 | 0 | 0 |
| shared245 | 850,844 | 6.4914 | 0 | 264 | 91,715 | 4,277 | 2,048 | 24,114 | 12,365 | 4,019 | 0 |
| shared24raw | 876,452 | 6.6868 | 0 | 264 | 91,715 | 0 | 6,325 | 24,060 | 12,365 | 4,010 | 9 |
| shared245raw | 850,844 | 6.4914 | 0 | 264 | 91,715 | 4,277 | 2,048 | 24,114 | 12,365 | 4,019 | 0 |

（shared24raw 的显式标签 24,060 = 24,114 − 54；9 个全 RAW 组原本各含 6 个 RAW 标签。）

整组语法精确字节（单完整组 32×2 夹具，六模式顺序同上）：

| 图案 | base24 | shared24 | base245 | shared245 | shared24raw | shared245raw |
|---|---:|---:|---:|---:|---:|---:|
| 全零（RUN） | 38 | 39 | 38 | 39 | 39 | 39 |
| +3 斜坡（全 DIFF4） | 86 | 81 | 86 | 81 | 81 | 81 |
| +10 斜坡（{2,4,5} 全 DIFF5，{2,4} 全 RAW） | 134 | 135 | 98 | 99 | 129 | 99 |
| 均匀随机（全 RAW） | 134 | 135 | 134 | 135 | 129 | 129 |

### 5.2 解码：photo/nv12 与 photo/i420（SIMD，25 样本×3 轮，CPU2）

每格为“中位 MP/s（P95 µs）”。loadavg：R1 3.17→3.16，R2 3.16→3.14，R3 3.14→3.13。

**photo/nv12**

| 策略 | bpp | R1 MP/s（P95） | R2 MP/s（P95） | R3 MP/s（P95） | ≥2000 | instr/B | branch-miss/B |
|---|---:|---|---|---:|---:|---:|---:|
| base24 | 7.1282 | 2612.9（764.8） | 2403.9（699.5） | 2491.3（819.3） | 3/3 | 2.96 | 0.0040 |
| shared24 | 6.6872 | 2771.8（536.0） | 2630.0（611.7） | 2654.6（717.4） | 3/3 | 2.53 | 0.0065 |
| base245 | 6.9324 | 2440.8（561.9） | 2285.5（733.3） | 2444.8（742.7） | 3/3 | 3.29 | 0.0042 |
| **shared245** | **6.4914** | **2633.3（550.1）** | **2473.6（658.9）** | **2644.6（742.0）** | **3/3** | **2.66** | **0.0066** |
| shared24raw | 6.6868 | 2654.6（645.8） | 2586.5（721.4） | 2723.6（623.7） | 3/3 | 2.54 | 0.0065 |
| shared245raw | 6.4914 | 2587.2（715.4） | 2319.3（743.2） | 2573.8（753.6） | 3/3 | 2.72 | 0.0064 |

同轮对照：memcpy 18,526.1 / 13,426.1 / 17,712.4 MP/s；LZ4 解码 5,920.8 / 5,290.5 / 5,900.8；qoypp 632.9 / 593.6 / 651.5。

**photo/i420**

| 策略 | bpp | R1 MP/s（P95） | R2 MP/s（P95） | R3 MP/s（P95） | ≥2000 | instr/B | branch-miss/B |
|---|---:|---|---|---:|---:|---:|---:|
| base24 | 7.1282 | 2511.0（751.8） | 2323.5（656.1） | 2565.0（822.2） | 3/3 | 2.91 | 0.0040 |
| shared24 | 6.6872 | 2580.8（604.1） | 2596.8（524.4） | 2506.8（711.0） | 3/3 | 2.43 | 0.0064 |
| base245 | 6.9324 | 2353.2（932.4） | 2349.0（665.9） | 2411.1（776.9） | 3/3 | 3.24 | 0.0042 |
| **shared245** | **6.4914** | **2394.6（693.8）** | **2516.4（807.8）** | **2413.3（720.4）** | **3/3** | **2.68** | **0.0066** |
| shared24raw | 6.6868 | 2564.4（760.7） | 2600.6（653.6） | 2426.1（757.6） | 3/3 | 2.49 | 0.0064 |
| shared245raw | 6.4914 | 2460.9（784.0） | 2506.8（720.2） | 2618.8（689.0） | 3/3 | 2.68 | 0.0063 |

同轮对照：memcpy 13,600.2 / 15,174.8 / 19,859.4 MP/s；LZ4 解码 3,939.1 / 3,784.1 / 4,322.2；qoypp 524.7 / 563.0 / 588.8。

### 5.3 noise/nv12：整组 RAW

| 策略 | bpp | R1 MP/s（P95） | R2 MP/s（P95） | R3 MP/s（P95） | instr/B | branch-miss/B |
|---|---:|---|---|---:|---:|---:|
| base24 | 12.7502 | 1158.0（2188.4） | 1932.5（905.5） | 2075.6（742.4） | 3.87 | 0.0007 |
| shared24 | 12.8752 | 1121.4（2017.9） | 1886.9（827.8） | 2173.2（630.0） | 3.99 | 0.0008 |
| base245 | 12.7502 | 1075.2（1928.9） | 1865.5（874.9） | 2140.8（638.7） | 4.11 | 0.0009 |
| shared245 | 12.8752 | 1077.0（1901.3） | 2069.8（977.4） | 2211.7（609.9） | 4.15 | 0.0008 |
| shared24raw | 12.1252 | 2070.2（1370.2） | 4325.8（512.6） | 5130.0（534.9） | 1.04 | 0.0004 |
| shared245raw | 12.1252 | 1899.9（870.0） | 4481.1（332.9） | 5031.6（439.2） | 1.04 | 0.0005 |

- 噪声全部 98,304 块为 RAW：逐块 base24 = 1,671,200 B（12.7502）；共享但无 groupraw = 1,687,584 B（12.8752，16,384 个混合组各多 1 B）；groupraw 模式 = 1,589,280 B（12.1252，16,384 个全 RAW 组各 97 B，explicit_tags=0）。
- 整组 RAW 把噪声膨胀从 1.0729× 原始帧降到 1.0104×；解码 instr/B 从 3.87–4.15 降到 1.04，中位吞吐 2.07–5.13 G（R1 的 1900 MP/s 略低于 2 G，R2/R3 4.3–5.1 G）。即使如此，噪声码流仍比 LZ4 的 1,572,971 B（12.0008 bpp）大 1.04%，且编码不敌 LZ4；因此编码验收不含噪声（见 5.5）。
- 该场景的 shared24raw 与 shared245raw 码流相同（全 RAW 时 DIFF5 不出现）。memcpy 对照 4,797 / 17,447 / 20,972 MP/s；LZ4 解码 4,837 / 7,643 / 8,211。

### 5.4 补充场景（单轮，25 样本）与适用范围

| 场景 | 策略 | bpp | 解码 MP/s | P95 µs | instr/B | branch-miss/B |
|---|---|---:|---:|---:|---:|---:|
| ui/nv12 | base24 | 2.3135 | 2473.1 | 752.4 | 3.41 | 0.0011 |
| ui/nv12 | shared24 | 2.4385 | 2373.4 | 786.9 | 3.53 | 0.0013 |
| ui/nv12 | base245 | 2.2191 | 2493.0 | 777.8 | 3.70 | 0.0015 |
| ui/nv12 | shared245 | 2.3441 | 2325.5 | 791.7 | 3.75 | 0.0013 |
| ui/nv12 | shared24raw | 2.4346 | 2421.1 | 767.4 | 3.57 | 0.0012 |
| ui/nv12 | shared245raw | 2.3441 | 2333.3 | 817.7 | 3.75 | 0.0013 |
| gradient/nv12 | base24 | 2.9649 | 2422.8 | 791.3 | 3.83 | 0.0007 |
| gradient/nv12 | shared24 | 3.0899 | 2568.8 | 716.5 | 3.95 | 0.0009 |
| gradient/nv12 | base245 | 2.9619 | 2461.4 | 746.8 | 4.03 | 0.0010 |
| gradient/nv12 | shared245 | 3.0869 | 2198.3 | 925.7 | 4.68 | 0.0009 |
| gradient/nv12 | shared24raw | 3.0899 | 2050.8 | 892.3 | 4.82 | 0.0008 |
| gradient/nv12 | shared245raw | 3.0869 | 1967.3 | 908.0 | 4.84 | 0.0009 |
| real/win_img28/nv12 | base24 | 5.4585 | 1606.9 | 7964.5 | 3.41 | 0.0193 |
| real/win_img28/nv12 | shared24 | 5.5780 | 1580.5 | 7940.1 | 3.50 | 0.0191 |
| real/win_img28/nv12 | base245 | 5.2580 | 1533.8 | 8459.7 | 3.74 | 0.0205 |
| real/win_img28/nv12 | shared245 | 5.3775 | 1485.6 | 8877.6 | 3.97 | 0.0202 |
| real/win_img28/nv12 | shared24raw | 5.5689 | 1531.4 | 9122.9 | 3.86 | 0.0191 |
| real/win_img28/nv12 | shared245raw | 5.3765 | 1383.1 | 8737.8 | 4.09 | 0.0202 |
| real/win_img28/i420 | base24 | 5.4585 | 1611.4 | 7822.8 | 3.35 | 0.0192 |
| real/win_img28/i420 | shared24 | 5.5780 | 1520.2 | 8230.4 | 3.46 | 0.0192 |
| real/win_img28/i420 | base245 | 5.2580 | 1478.4 | 8618.6 | 3.68 | 0.0206 |
| real/win_img28/i420 | shared245 | 5.3775 | 1521.3 | 8904.6 | 3.70 | 0.0204 |
| real/win_img28/i420 | shared24raw | 5.5689 | 1449.8 | 8186.8 | 3.83 | 0.0190 |
| real/win_img28/i420 | shared245raw | 5.3765 | 1447.9 | 9588.9 | 4.08 | 0.0200 |

- UI 83,210 个 RUN、仅 576 DIFF2 / 3,712 DIFF4 块；全 DIFF4 组 0，shared245 比 base245 多 16,384 B（+0.1250 bpp，+5.63%），速度差异在波动内且并不更快。
- gradient 全 DIFF4 组 0，shared245 比 base245 多 16,384 B（+0.1250 bpp，+4.22%），速度更慢（2198.3 对 2461.4 MP/s）。
- 真实 win_img28 全 DIFF4 组仅 1,043/144,000（0.72%），shared245 比 base245 多 137,742 B（+0.1195 bpp，+2.27%），解码 1485.6 对 1533.8 MP/s（无收益）；groupraw 回收 189 个全 RAW 组，仅省 1,134 B（5.3765 bpp，仍高于 base245 的 5.2580）。
- 同轮对照（补充单轮）：UI memcpy 20,971.5 / LZ4 解码 18,995.9 MP/s；gradient memcpy 20,087.7 / LZ4 17,682.6；win_img28/nv12 memcpy 7,721.8 / LZ4 1,761.9；i420 memcpy 7,773.3 / LZ4 1,570.9。qoypp 解码 UI 9,016 / gradient 841 / win_img28 529（nv12）、446（i420）。真实 4K 解码均 <2 G，不应把 photo 的 2.5 G 外推到真实图；UI/gradient 虽 >2 G，但码率与 LZ4 相差 19–38 倍。
- 适用范围：**共享标签（无论 {2,4} 还是 {2,4,5}）只适合全 DIFF4 组占比高的内容**（如生成 photo 的 75.5%）；在 UI/渐变/真实图上应使用逐块 `base245`（本实验不支持帧级自适应开关，见第 6 节）。

### 5.5 编码与 LZ4 Frame level 0（同轮，25 样本）

耗时比 = hybrid 编码中位耗时 / 同轮 LZ4 编码中位耗时；instr 比、字节比同理；<1 为 hybrid 低；三项均低才计该轮达标。

**photo/nv12**（LZ4：1,567,492 B / 11.9590 bpp；7.55 instr/B；编码 MP/s 948 / 989 / 1044；中位 1105.6 / 1060.6 / 1004.0 µs）

| 策略 | 字节 / bpp | 编码 MP/s R1/R2/R3 | instr/B | 耗时比 R1/R2/R3 | instr 比 | 字节比 | 三项均低 |
|---|---:|---|---:|---|---:|---:|---:|
| base24 | 934,312 / 7.1282 | 1662 / 1495 / 1719 | 4.74 | 0.57 / 0.66 / 0.61 | 0.63 | 0.596 | 3/3 |
| shared24 | 876,506 / 6.6872 | 1694 / 1628 / 1693 | 5.11 | 0.56 / 0.61 / 0.62 | 0.68 | 0.559 | 3/3 |
| base245 | 908,650 / 6.9324 | 1434 / 1388 / 1511 | 5.36 | 0.66 / 0.71 / 0.69 | 0.71 | 0.580 | 3/3 |
| **shared245** | **850,844 / 6.4914** | **1490 / 1513 / 1592** | **5.78** | **0.64 / 0.65 / 0.66** | **0.77** | **0.543** | **3/3** |
| shared24raw | 876,452 / 6.6868 | 1434 / 1375 / 1558 | 5.26 | 0.66 / 0.72 / 0.67 | 0.70 | 0.559 | 3/3 |
| shared245raw | 850,844 / 6.4914 | 1357 / 1420 / 1501 | 5.93 | 0.70 / 0.70 / 0.70 | 0.79 | 0.543 | 3/3 |

**photo/i420**（LZ4：1,526,236 B / 11.6443 bpp；10.24 instr/B；编码 MP/s 584 / 565 / 658）

| 策略 | 字节 / bpp | 编码 MP/s R1/R2/R3 | instr/B | 耗时比 R1/R2/R3 | instr 比 | 字节比 | 三项均低 |
|---|---:|---|---:|---|---:|---:|---:|
| base24 | 934,312 / 7.1282 | 1561 / 1611 / 1808 | 4.72 | 0.37 / 0.35 / 0.36 | 0.46 | 0.612 | 3/3 |
| shared24 | 876,506 / 6.6872 | 1268 / 1681 / 1819 | 5.09 | 0.46 / 0.34 / 0.36 | 0.50 | 0.574 | 3/3 |
| base245 | 908,650 / 6.9324 | 1265 / 1477 / 1674 | 5.46 | 0.46 / 0.38 / 0.39 | 0.53 | 0.595 | 3/3 |
| **shared245** | **850,844 / 6.4914** | **983 / 1307 / 1493** | **5.82** | **0.59 / 0.43 / 0.44** | **0.57** | **0.557** | **3/3** |
| shared24raw | 876,452 / 6.6868 | 1127 / 1517 / 1564 | 5.30 | 0.52 / 0.37 / 0.42 | 0.52 | 0.574 | 3/3 |
| shared245raw | 850,844 / 6.4914 | 1002 / 1367 / 1457 | 6.05 | 0.58 / 0.41 / 0.45 | 0.59 | 0.557 | 3/3 |

其余场景（六模式均计入；每格为达标轮数 / 总轮数；范围跨六模式）：

| 场景 | LZ4 字节 / instr/B / 编码 MP/s | 三项均低 | 字节比范围 | instr 比范围 | 耗时比范围 | 结论 |
|---|---|---|---:|---:|---:|---|
| noise/nv12 | 1,572,971 / 1.06 / 1932–2424 | 0/3 ×6 | 1.010–1.073 | 4.29–5.67 | 1.37–2.03 | 未达 |
| ui/nv12 | 8,356 / 1.03 / 9296 | 0/1 ×6 | 34.809–38.250 | 3.44–5.22 | 3.94–5.33 | 未达 |
| gradient/nv12 | 20,417 / 1.20 / 6574 | 0/1 ×6 | 19.015–19.836 | 9.39–10.65 | 9.33–10.77 | 未达 |
| real/win_img28/nv12 | 7,344,026 / 11.00 / 362 | 1/1 ×6 | 0.825–0.875 | 0.70–0.88 | 0.49–0.61 | 达（单轮） |
| real/win_img28/i420 | 7,272,249 / 10.92 / 385 | 1/1 ×6 | 0.833–0.884 | 0.70–0.89 | 0.49–0.70 | 达（单轮） |

编码结论：**photo/nv12、photo/i420 的六模式三轮全部三项低于 LZ4；真实 win_img28 nv12/i420 的单轮补充六模式也全部三项低于 LZ4。噪声、UI、gradient 不达标**（LZ4 对大游程/平滑内容与噪声 literal 有绝对优势，而本候选的结构化逐块/组编码不针对这些内容）。注意我们编码实现仍比 lean-tiers 的编码贵（同一 photo 上 lean 的 {2,4}=3.29、{2,4,5}=3.88 instr/B，本实现为 4.74/5.36 instr/B，源于每组 BlockRec 暂存与通用字段分发）；本实现仍低于 LZ4 的 7.55 instr/B，并满足本轮对 photo 的编码验收，但编码效率仍有可优化空间。

### 5.6 工作内存与状态汇总

| 项 | base24 / shared24 / shared24raw | base245 / shared245 / shared245raw |
|---|---:|---:|
| 解码静态只读表（LUT） | 1,024 B | 3,072 B |
| 解码左状态（标量 / SIMD） | 4 B / 4×16 B 向量 | 4 B / 4×16 B 向量 |
| NV12 解码 U/V 临时量 | 2×16 B | 2×16 B |
| 编码器堆分配 | 0 | 0 |
| 编码器每组暂存 | `BlockRec recs[6]` = 6×18 = 108 B | 同左 |
| 编码器 NV12 deinterleave 临时量 | 2×16 B | 2×16 B |
| `aux_bytes`（基准的额外缓冲） | 0 | 0 |

静态 LUT 只初始化一次（首次使用）；基准同一进程内复用。LZ4 Frame 需要 `LZ4F_compressFrameBound` 输出缓冲（1024² 场景 aux≈1.57 MB），qoypp 需 `encode_bound` 缓冲（1024² 约 1.84 MB）；hybrid 与 memcpy 的 aux 为 0。进程 VmHWM：正式轮 1 开始 4,188 KB，结束 108,736 KB（含全部场景原始帧与预编码码流夹具，不是编解码器状态）。

### 5.7 验收判定

| 判据 | 结果 |
|---|---|
| `photo/nv12`：同一码流 6–7 bpp 且三轮解码中位均 ≥2,000 MP/s | **shared245：6.4914 bpp；2633.3/2473.6/2644.6 → 是**。base245（6.9324；2440.8/2285.5/2444.8）也是；shared24（6.6872；3/3）也是；base24 7.1282 超 7，码率判否。 |
| `photo/i420`：同上 | **shared245：6.4914 bpp；2394.6/2516.4/2413.3 → 是**；其余 5 模式也 3/3 ≥2G；base24 码率超 7。 |
| 相对第三轮 `shared6` 与 `{2,4,5}` 的码率 | **均更优**：6.4914 < 6.6872 < 6.9324（逐字节 850,844 < 876,506 < 908,650）。 |
| photo/nv12 编码：耗时、instr/B、字节三项低于同轮 LZ4 | 六模式均 **3/3** 轮满足；shared245 为 0.64–0.66× 耗时、0.77× instr、0.543× 字节。 |
| photo/i420 编码：同上 | 六模式均 **3/3** 轮满足；shared245 为 0.43–0.59× 耗时、0.57× instr、0.557× 字节。 |
| noise/nv12 编码：同上 | **否：0/3 ×6**（字节 1.010–1.073×、instr 4.29–5.67×、耗时 1.37–2.03×）。 |
| UI / gradient 编码 | **否：0/1 ×6**（LZ4 字节小 19–38 倍，耗时/指令也显著更低）。 |
| 真实 win_img28 nv12/i420 编码 | **达（单轮 1/1 ×6）**；但码率 5.2580–5.5780 bpp 且 shared 无收益，解码 <2G。 |
| 组合机制是否适合作为通用默认 | **否**：在 UI/gradient/真实图上增大 bpp，共享收益仅出现在 DIFF4 密集内容；应保留为内容相关可选路径。 |

## 6. 局限与未解决项

- **共享宿主负载**：正式三轮 loadavg 3.13–3.17（其它第四轮工作流并发），补充/标量轮 3.04–3.31；未做安静窗口复测、未锁频/隔离 CPU。绝对 MP/s 只适合同机同条件比；instr/B、branch-miss/B 与同轮对照更稳定。虽然 shared245 在本轮负载下三轮均 >2.4 G，但不能视为目标 Xeon/AArch64 的绝对性能或低负载保证。
- **覆盖范围**：只实现固定 4:2:0、alpha=0、LEFT、无字典、单 Slice（无 Slice 目录）、16 样本块、无 RGB/变换/2D 预测/长匹配/多档位；不支持 alpha/RGBA、4:4:4/4:2:2、INDEX、多 Slice 随机访问或 CUDA。完整性能只测了 photo/nv12、photo/i420、noise/nv12 三轮；UI/gradient/真实图仅单轮 25 样本；真实图只有 win_img28 NV12/I420（未测 win_img0/win_img50 或 37 项扩展 corpus）；未做这些内容的统计外推。
- **编译器/ISA**：仅 x86-64 GCC 16.2.1 `-O2` SSE2 基线；未测 AVX2、AArch64/NEON、QEMU、不同编译器；SIMD 快路径只覆盖 `W%32==0 && H` 偶数的完整几何，奇数/短尾只有标量正确性（无性能结论）。标量仅有 1 轮参考（photo/nv12 345–487 MP/s、约 20 instr/B），不是性能候选。
- **统计分辨率**：25 个样本的 P95 为线性插值估计；负载波动使同轮对照（memcpy 13–21 G）和绝对 MP/s 有大幅波动；逐轮 P95 全部样本在原始 JSON 中，结论以 instr/B、branch-miss/B 与同轮对照为主。
- **内容相关选择策略未实现**：本实验证明共享分组只在 DIFF4 密集内容上划算，但未设计/实现帧级开关或单遍自适应选择（不能整帧试编取小，违背单遍）；若要入格式需另行定义内容判定与 flags，并测试其对参考实现行数/规范复杂度的影响。
- **编码实现效率**：如上，本实现编码 instr/B 为 4.7–6.1（photo），高于 lean-tiers 的 3.29–3.88；photo 上仍优于 LZ4，但通用场景下编码效率仍可优化；噪声/UI/gradient 的编码不达标是这类内容与 LZ4 的结构性差距（不是测量误差）。
- **码流非定稿**：flags bit17/18/19、标签值、组头值只为本实验；无规范文档、无独立解码器互操作、无 prototype 兼容（prototype 会拒绝本码流，本解码器也拒绝 prototype/lean/shared flags）。`full_blocks` 为几何字段而非显式标签计数；解码器不强制编码的“最小档位”规范性（只做语法/边界/尾随检查），规范性由独立参考编码器测试约束编码端。
- **单遍性证据**：由代码结构（Writer 仅追加、无 seek、每组只保留一个 BlockRec[6]、头先写后不回填）+ 容量/哨兵/截断测试支持；未做形式化证明、未做读写游标 trace（对比 single-pass 工作流的 trace 注入）；未做完整 fuzz。错误码是本实现枚举，不保证与 prototype 数值相同。
- **组 RAW 实现**：GROUP_RAW 仍是逐块 `memcpy` 到 Y/U/V 分散地址（NV12 需 U/V 交织），没有针对 96 B 连续写的 SIMD 优化；noise 的下限仍高于 LZ4 1.04%。N 固定为 6，未实现 N=4/8/16/32 或跨组暂存。
- **Slice**：`slice_rows` 只是偶数对齐字段（payload 与单 Slice 相同），未实现 prototype 的 Slice 目录/随机 Slice 解码/流式分块接口。

## 7. 复现

在 WSL 仓库根 `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`：

```bash
# 一键：构建、两套正确性测试、三轮正式（CPU2，25×3）、补充单轮、标量参考轮、汇总
bash research/qoi-next/shared-hybrid/run_all.sh

# 分步
bash research/qoi-next/shared-hybrid/build.sh -O2 all
taskset -c 2 bin/qoi-next-research/build-shared-hybrid/hybrid_codec_test
QNH_BUILD_DIR="$PWD/bin/qoi-next-research/build-shared-hybrid/varScalar" bash research/qoi-next/shared-hybrid/build.sh "-O2 -DQNH_NO_SIMD" test
taskset -c 2 bin/qoi-next-research/build-shared-hybrid/varScalar/hybrid_codec_test
bash research/qoi-next/shared-hybrid/formal_rounds.sh
for R in 1 2 3; do taskset -c 2 bin/qoi-next-research/build-shared-hybrid/hybrid_bench --cpu 2 --round "$R" --samples 25 --warmup 3 --scenarios photo/nv12,photo/i420,noise/nv12 --out research/qoi-next/shared-hybrid/results/bench_round"$R".json; done
taskset -c 2 bin/qoi-next-research/build-shared-hybrid/hybrid_bench --cpu 2 --round 1 --samples 25 --warmup 3 --scenarios ui/nv12,gradient/nv12,real/win_img28/nv12,real/win_img28/i420 --out research/qoi-next/shared-hybrid/results/bench_supplementary.json
taskset -c 2 bin/qoi-next-research/build-shared-hybrid/hybrid_bench --cpu 2 --round 1 --samples 25 --warmup 3 --with-scalar --scenarios photo/nv12 --out research/qoi-next/shared-hybrid/results/bench_scalar_photo.json
python3 research/qoi-next/shared-hybrid/summarize.py
```

## 8. 文件清单

- [qn_hybrid_decode.hpp](qn_hybrid_decode.hpp)：实验码流解码器（标量参考路径 + SSE2 寄存器快路径；六模式模板；组头/头校验）。
- [qn_hybrid_encode.hpp](qn_hybrid_encode.hpp)：实验码流编码器（{2,4}/{2,4,5} × 逐块/分组/分组+组RAW；单组 `BlockRec recs[6]` 暂存；只追加 Writer；几何上界）。
- [hybrid_codec_test.cpp](hybrid_codec_test.cpp)：53,584 项正确性/边界/错误/页尾保护/独立参考编码器测试。
- [hybrid_bench.cpp](hybrid_bench.cpp)：同一二进制六模式 SIMD 解码 + 编码 + memcpy/LZ4/qoypp 对照的绑核基准，逐样本校验与 JSON 输出（`--with-scalar` 加标量参考）。
- [build.sh](build.sh)、[formal_rounds.sh](formal_rounds.sh)、[run_all.sh](run_all.sh)、[summarize.py](summarize.py)。
- `results/`：`bench_round1.json`、`bench_round2.json`、`bench_round3.json`（正式三轮原始逐样本数据 + log）；`bench_supplementary.json`（UI/gradient/真实单轮）；`bench_scalar_photo.json`（标量参考单轮）；`test_output.txt`、`test_output_scalar.txt`；`bench_all.csv`、`bench_formal.csv`、`bench_supplementary.csv`、`streams.csv`、`summary.json`、`SUMMARY.md`（自动生成）。
- `bin/qoi-next-research/build-shared-hybrid/`：`hybrid_codec_test`、`hybrid_bench`、`varScalar/hybrid_codec_test`（构建产物，ignored）。
