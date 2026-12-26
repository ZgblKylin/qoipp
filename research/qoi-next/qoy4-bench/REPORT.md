# QOI Next 第六轮：QOY 四通道 / qoypp / 候选 YUVA420P 与 RGBA32 基准（qoy4-bench）

- 共享任务：**task-31**（tree-e50939474661d410，工作流 qoy4-bench）。
- 工作目录：Windows E:\Git\qoipp\.agents\worktrees\feat-qoi-next；WSL /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next。
- 写入范围仅 research/qoi-next/qoy4-bench/ 与 ignored 的 bin/qoi-next-research/build-qoy4-bench/；data/round3 只读。未改动用户第五轮后未提交的 docs/qoi-next-validation-5.md、qoi-next-plan.md、research/qoi-next/PLAN.md、research/qoi-next/alpha/ 等文件；未执行 git add / git commit / git stage。
- 机器可读汇总：[results/summary.json](results/summary.json)；校验计数：[results/checks.json](results/checks.json)；自动生成的完整表格：[results/summary.md](results/summary.md)；逐项 CSV：[results/per_item.csv](results/per_item.csv)、[results/per_item_aggregated.csv](results/per_item_aggregated.csv)、[results/per_item_round.csv](results/per_item_round.csv)、[results/weighted_by_round.csv](results/weighted_by_round.csv)。

## 0. 结论摘要

- **输入完全对齐**：15 个 alpha 项（8 个 real_system_asset + 7 个 synthetic，共 6,839,496 px）的 Y/U/V 取自 data/round3/<item>/i420.raw 的完整 I420 字节，A 平面取自同一项 rgba32.raw 的 alpha 字节；QOY 原版与 qoypp 的输入是同一这些平面，候选 YUVA420P 的输入是同一份 Y/U/V/A 连续缓冲，RGBA32 组的输入是同一份 rgba32.raw。
- **码率：原版 QOY channels=4 明显小于候选 YUVA420P 的两种策略。** pixel-weighted（含各自头尾）：QOY4 = qoypp = **1.5103 bpp**（1,291,191 B）；候选 YUVA420P {2,4} = **3.5340 bpp**（3,021,316 B）、{2,4,5} = **3.5022 bpp**（2,994,178 B）。候选/QOY4 比值 = **2.3399× / 2.3189×**（比值 >1 表示候选码流更大）。**15/15 项都是 QOY4 更小**：最小为 syn_alpha_radial 1.115×、syn_alpha_ramp 1.222×、real_ui_card_paused 1.992×；最大为两个平坦 alpha 合成项 543×/664×（QOY4 仅 34 B，候选 18,464/22,560 B）。真实资产组 3.676×、合成组 1.720×。
- **alpha 纯成本**：QOY3 I420 既有基线 817,402 B / 0.9561 bpp → QOY4 1,291,191 B / 1.5103 bpp，增加 **+473,789 B / +0.5542 bpp（+58.0%）**；候选 YUVA420P {2,4,5} 相对同 YUV 的候选 I420（2.357 bpp，第五轮报告值）为 +1.145 bpp。QOY 的 A 平面编码增量约为候选的 1/2（0.554 vs 1.145 bpp，约 2.07× 更省）；QOY3/I420 两个基线都是既有轮次值，本轮未重测。
- **速度：候选 YUVA420P 在两种策略下都比原版 QOY4 核心快。** 三轮加权中位（MP/s，比值=分子/分母）：编码 QOY4 core **367.7**、QOY4 e2e（含布局转换）**233.7**、qoypp **473.6**、候选 {2,4}/{2,4,5} **768.8 / 758.0**；解码 QOY4 core **454.9**、QOY4 e2e **220.2**、qoypp **931.5**、候选 **1067.0 / 1078.8**。
  - 候选 {2,4}/{2,4,5} 相对 QOY4 core 的加权比：编码 **2.082 / 2.175×**，解码 **2.346 / 2.311×**；相对 QOY4 e2e：编码 **3.308 / 3.367×**，解码 **5.323 / 5.157×**。解码两种策略均为 15/15 项 >1（最小 1.132×）；编码对 QOY4 core 为 14/15 项 >1，仅 syn_alpha_ramp 为 0.891/0.924×；对 QOY4 e2e 则 15/15 项 >1（最小 1.240/1.286×）。
  - qoypp 相对 QOY4 core：加权编码 1.295×、解码 2.055×；但逐项不全是 >1（编码 syn_alpha_radial 0.888×、ramp 0.944×，解码 ramp 0.864×）。候选 {2,4,5} 比 qoypp：加权编码快约 1.67×、解码快约 1.05×（qoypp/候选 0.599 / 0.953×），qoypp 在平坦 alpha 合成项上解码极快。
- **RGBA32 候选 vs 原版 QOI RGBA**：候选 bpp 5.3082 / 5.2134 vs QOI **3.2668**（候选是 QOI 的 1.6249× / 1.5959×；13/15 项 QOI 更小，仅 syn_alpha_ramp、syn_alpha_radial 候选更小）。速度候选明显更快：编码 **2.793× / 2.654×**（加权比中位）、解码 **2.959× / 3.247×**，逐项全部 >1。
- **校验**：三轮共 **20,250/20,250** 个计时样本、**4,050/4,050** 个指令计数样本逐字节校验通过，**0 失败**；15/15 项 QOY4 码流与 qoypp 码流逐字节相同（setup 检查，失败即中止）；QOY/qoypp 往返、候选 SIMD+标量往返、QOI 往返全部通过；15/15 项 QOI 编码字节数与 round3 items_alpha.tsv 的 qoi_rgba_bytes 一致。
- **主要适用条件**：QOY4 的码率优势在真实系统资产和含大量 A=0 的合成项上最大；在连续 alpha 的 ramp/radial 上只有 1.12–1.22×。速度结论来自同轮同机 CPU4 配对，但宿主 loadavg 约 4.0–4.4，并非安静独占；详见 §6。

## 1. 输入、口径与方法

### 1.1 语料与帧构造

- 15 项来自 [items_alpha.tsv](../alpha/items_alpha.tsv)，8 个 real_system_asset：real_icon_answer(96×96)、real_icon_ignore(96×96)、real_icon_ribbon(256×256)、real_icon_family(256×256)、real_icon_tinytile(284×284)、real_icon_splash(2480×1200)、real_icon_icecream(1080×1080)、real_ui_card_paused(414×260)；7 个 synthetic：syn_text_strip_aa(1536×384)、syn_alpha_ramp(1024×512)、syn_alpha_radial(768×768)、syn_sprite_flat(512×512)、syn_icon_antialiased(512×512)、syn_flat_transparent(256×256)、syn_flat_semitransparent(256×256)。
- 全部项宽高为偶数，I420 大小 = W×H + 2×(W/2)×(H/2)。YUVA420P 连续缓冲 = i420.raw 后接 rgba32.raw 每像素第 4 字节（straight alpha）。planar_image 的 y/u/v 直接复制 i420.raw，a 由 rgba32.raw 提取；因此 QOY、qoypp、候选 YUVA 三者的样本完全一致。RGBA32 = rgba32.raw。
- 数据只读，未写入 data/round3；原始文件、构建对象、二进制与日志仅位于 ignored 的 bin/qoi-next-research/build-qoy4-bench/。

### 1.2 比较对象、头尾与布局转换

| 对象 | 输入/输出缓冲 | 编解码接口 | 头尾（bpp 计入） | 计时是否含布局转换 |
|---|---|---|---|---|
| QOY4 core | 块交错 YCbCrA（每 2×2 块 10 B；由 qoypp_bench::make_reference_blocks(planar, true) 构造） | third_party/qoy.h，经 benchmark/qoy_ref.c：qoy_ref_encode_blocks(..., channels=4, colorspace=0)；qoy_ref_decode_blocks(..., 4)，arena 预分配 | 14 B 头 + 8 B 结束标记（QOY） | 否（核心；仓库 core 口径） |
| QOY4 e2e | 同上（从 planar_image 现做 layout_to_blocks；解码后 blocks_to_layout 回平面） | 同 QOY4 core，外部加 qoypp_bench::layout_to_blocks / blocks_to_layout | 同 QOY4 | 是（只含布局转换；不含 malloc） |
| qoypp::yuva420p | planar Y/U/V/A（yuva420p） | include/qoypp.hpp 整图 qoypp::encode / qoypp::decode，调用方预分配缓冲 | 与 QOY4 完全相同的 22 B（码流逐字节相同） | 否（接口直接吃平面） |
| 候选 qnalpha YUVA420P {2,4} / {2,4,5} | 连续 Y|U|V|A（与同一份 YUV+A 相同） | research/qoi-next/alpha/qn_alpha_encode.hpp 的 encode_yuva420p / qn_alpha_decode.hpp 的 decode_yuva420p（UNPACK_SIMD；另做标量校验） | 32 B QNXT 头，无尾（严格尾字节检查） | 否 |
| 原版 QOI RGBA（基线） | rgba32.raw 交错 R,G,B,A | third_party/qoi.h，经 benchmark/qoi_ref.cpp arena；qoi_encode / qoi_decode，channels=4，colorspace=0 | 14 B 头 + 8 B 结束标记（QOI） | 否 |
| 候选 qnalpha RGBA32 {2,4} / {2,4,5} | rgba32.raw 同一缓冲 | encode_rgba32 / decode_rgba32（UNPACK_SIMD；另做标量校验） | 32 B QNXT 头，无尾 | 否 |

- QOY4 的 channels=4 同时用于输入块通道数与 desc.channels；colorspace=0（sRGB）。QOY 原版核心被仓库基准定义为块交错输入/输出，布局转换按仓库基准单列。
- QOY4 与 qoypp 的编码输出在每个项 setup 时逐字节比较（memcmp）；15/15 项完全相同。因码流相同，两者的 bpp 完全相同（下表 QOY4 = qoypp）。
- QOY4 e2e 使用 layout_to_blocks / blocks_to_layout 的实测耗时（不是把 core 与 conversion 中位数简单相加）。这里的 e2e 不包含 qoy.h 默认堆分配，因此与仓库 whole_e2e 口径不同；后者未在本轮测。
- 所有被测实现均使用调用方预分配缓冲；QOY/QOI 参照的 malloc 被路由到预分配 arena，计时区内没有分配；候选与 qoypp 的容量用 encode_bound 预分配。

### 1.3 计时、硬件计数与统计口径

- 主机/工具链：WSL2 x86-64，Intel Core i9-9900K @ 3.60GHz，GCC/G++ 16.2.1 20260810；编译选项 -O2 -std=c++14 -DNDEBUG（QOY 参照 C 源为 -O2 -std=c99）；未加 -mavx2/-mssse3。
- 绑核：taskset -c 4 + 程序内 sched_setaffinity 到 CPU4（JSON cpu_requested=4, cpu_pinned=4）。单线程。
- 每轮：15 项 × (9 个编码 op + 9 个解码 op) × 25 个计时样本；warmup 3；每项每方向内按 (样本序号 + op 序号) mod 9 轮换 op 顺序；每轮 6,750 个计时样本。正式三轮共 20,250 个。
- 计时区间仅包住一次 run_op；随后在计时区外做 verify_op。时间源 CLOCK_MONOTONIC_RAW。每项每 op 报告 median（25 个原始纳秒样本）和线性插值 P95。MP/s = W×H / median_ns × 10^3；加权 MP/s = Σpixels / Σ每项中位耗时 × 10^3。
- 硬件事件在独立 pass 中采集：每项每 op 5 个样本（另 1 次 warmup），perf_event_open per-thread（exclude_kernel=1, exclude_hv=1）读取 cycles / instructions / branch-instructions / branch-misses。三轮所有 op 均 available，multiplexed 均为 false。perf CLI 不在环境中，故不用 perf stat，而用与第五轮 isa_bench 相同的进程内 perf_event_open；指令数是硬件计数，不是模拟器确定性计数。
- instr/B 的分母是原始表示字节：YUVA420P 组 = W×H×2.5（Y 1 + U 0.25 + V 0.25 + A 1）；RGBA32 组 = W×H×4。weighted instr/B = Σ每项 median_instr / Σ每项 input_bytes；另给逐项 instr/B 的中位数。cycles/B、branches/B、misses/B 同分母。
- 计时中的每个样本都校验：编码 op 的输出与 setup 得到的规范码流逐字节比较；解码 op 的输出与该表示的规范原始缓冲逐字节比较（QOY4 core 比 ref_blocks；QOY4 e2e、qoypp、候选、QOI 均比各自平面/交错 raw）。任一失败会记入 verify_failures，并最终以非零退出；本次三轮全部 0。
- setup 时还做：QOY4 编解码往返（块缓冲相等）；qoypp 编码与 QOY4 码流逐字节相等、qoypp 解码平面相等；qnalpha YUVA/RGBA 的 SIMD 与标量解码均等于输入；QOI 编解码往返回显原始 rgba32.raw 且描述符正确；layout_to_blocks 与 make_reference_blocks 输出相等、blocks_to_layout 逆转换相等；QOI RGBA 编码长度与 items_alpha.tsv qoi_rgba_bytes 相等。任一失败 setup 返回错误、进程中止。
- 正式三轮的命令均带：--samples 25 --warmup 3 --instr-samples 5 --cpu 4 --round 1/2/3；每轮 JSON 自包含 samples_ns 原始样本，可重算 median/P95。

### 1.4 环境与轮次

| round | generated_utc（开始） | loadavg 开始 | loadavg 结束 | 计时样本 | 校验通过 | 失败 | instr 样本 | instr 校验通过 | perf |
|---:|---|---|---|---:|---:|---:|---:|---:|---|
| 1 | 2026-12-25T19:08:26Z | 4.44 2.98 1.59 4/763 30692 | 4.44 3.03 1.62 4/762 30741 | 6,750 | 6,750 | 0 | 1,350 | 1,350 | available，无 multiplexing |
| 2 | 2026-12-25T19:09:14Z | 4.05 3.09 1.69 4/764 30981 | 4.19 3.16 1.74 4/763 31012 | 6,750 | 6,750 | 0 | 1,350 | 1,350 | available，无 multiplexing |
| 3 | 2026-12-25T19:09:32Z | 4.09 3.16 1.75 3/759 31063 | 3.99 3.20 1.79 3/755 31115 | 6,750 | 6,750 | 0 | 1,350 | 1,350 | available，无 multiplexing |

说明：每项 JSON 还记录该项运行前后的 loadavg（summary.json 未展开）；正式轮期间同机其它第六轮工作流可能并发，loadavg 4.0–4.4，不能当安静独占。

## 2. 码率与 alpha 成本

### 2.1 Pixel-weighted 码率（15 项，6,839,496 px；含头尾）

| 码流 | 总字节 | weighted bpp | 逐项中位 bpp | min | max | 相对 QOY4 的 bpp 比 |
|---|---:|---:|---:|---:|---:|---:|
| QOY4（channels=4；= qoypp 码流） | 1,291,191 | **1.5103** | 1.9425 | 0.0042 | 5.0257 | 1.0000 |
| 候选 YUVA420P {2,4} | 3,021,316 | **3.5340** | 6.0250 | 1.6546 | 11.9306 | **2.3399×** |
| 候选 YUVA420P {2,4,5} | 2,994,178 | **3.5022** | 6.0113 | 1.6534 | 11.9253 | **2.3189×** |
| 原版 QOI RGBA32（基线） | 2,792,912 | 3.2668 | 1.4097 | 0.1320 | 13.6035 | 0.4623×（QOY4 是 QOI 的） |
| 候选 RGBA32 {2,4} | 4,538,140 | 5.3082 | 6.9167 | 2.0039 | 15.3662 | 相对 QOI 1.6249× |
| 候选 RGBA32 {2,4,5} | 4,457,152 | 5.2134 | 6.8750 | 2.0039 | 14.6478 | 相对 QOI 1.5959× |

- QOY4 的 1.5103 bpp 低于 QOI RGBA32 的 3.2668 bpp（0.4623×）；两者都是四通道流，但颜色模型/转换不同，这里只作为同语料四通道数量级参照，不改变主对照是同一份 Y/U/V/A 上的 QOY4。
- 候选 {2,4,5} 相对 {2,4} 省 27,138 B（−0.898%），与第五轮 alpha 报告的数值一致；QOY4 与 qoypp 码流逐字节相同，故 bpp 相同。

### 2.2 逐项 bpp

| item | 尺寸 | QOY4 bpp | YUVA {2,4} bpp | YUVA {2,4,5} bpp | YUVA245/QOY4 | QOI RGBA bpp | RGBA {2,4} bpp | RGBA {2,4,5} bpp | RGBA245/QOI |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| real_icon_answer | 96×96 | 4.0903 | 11.9306 | 11.9253 | 2.916 | 2.5990 | 7.0868 | 7.0868 | 2.727 |
| real_icon_ignore | 96×96 | 4.0859 | 11.7639 | 11.6493 | 2.851 | 2.5200 | 6.9167 | 6.8750 | 2.728 |
| real_icon_ribbon | 256×256 | 1.7395 | 7.8457 | 7.8340 | 4.504 | 1.0217 | 6.0249 | 6.0212 | 5.893 |
| real_icon_family | 256×256 | 1.9425 | 9.0269 | 8.9177 | 4.591 | 1.0909 | 9.4658 | 9.4204 | 8.635 |
| real_icon_tinytile | 284×284 | 2.3146 | 6.0250 | 6.0113 | 2.597 | 3.9067 | 8.3725 | 8.3505 | 2.138 |
| real_icon_splash | 2480×1200 | 0.2156 | 1.6546 | 1.6534 | 7.670 | 0.4861 | 2.5187 | 2.5164 | 5.177 |
| real_icon_icecream | 1080×1080 | 1.3597 | 3.5333 | 3.4692 | 2.552 | 2.6054 | 5.8976 | 5.7307 | 2.200 |
| real_ui_card_paused | 414×260 | 4.0264 | 8.4876 | 8.0202 | 1.992 | 9.7252 | 15.3662 | 14.6478 | 1.506 |
| syn_text_strip_aa | 1536×384 | 2.0034 | 4.6131 | 4.5781 | 2.285 | 1.4097 | 6.6719 | 6.3417 | 4.498 |
| syn_alpha_ramp | 1024×512 | 5.0257 | 6.1612 | 6.1428 | 1.222 | 13.6035 | 9.9941 | 9.9632 | 0.732 |
| syn_alpha_radial | 768×768 | 4.6042 | 5.1350 | 5.1350 | 1.115 | 13.2742 | 7.5804 | 7.5575 | 0.569 |
| syn_sprite_flat | 512×512 | 1.5085 | 7.1661 | 7.0359 | 4.664 | 0.6470 | 10.4122 | 10.0017 | 15.459 |
| syn_icon_antialiased | 512×512 | 0.9045 | 4.6346 | 4.5810 | 5.065 | 1.2599 | 6.4376 | 6.3168 | 5.014 |
| syn_flat_transparent | 256×256 | 0.0042 | 2.2539 | 2.2539 | 543.110 | 0.1320 | 2.0039 | 2.0039 | 15.186 |
| syn_flat_semitransparent | 256×256 | 0.0042 | 2.7539 | 2.7539 | 663.592 | 0.1324 | 4.0039 | 4.0039 | 30.230 |

### 2.3 分组与分布

| 分组 | 项数 | 像素 | QOY4 bpp | YUVA {2,4} | YUVA {2,4,5} | YUVA245/QOY4 | QOI RGBA | RGBA {2,4,5} | RGBA245/QOI |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| real_system_asset | 8 | 4,480,200 | 0.7063 | 2.6269 | 2.5959 | 3.676 | 1.3466 | 3.9204 | 2.911 |
| synthetic | 7 | 2,359,296 | 3.0371 | 5.2565 | 5.2232 | 1.720 | 6.9132 | 7.6689 | 1.109 |

- QOY4 在 15/15 项全部小于候选；优势最小的是连续 alpha 合成项 syn_alpha_radial（候选 5.135 vs QOY4 4.604 → 1.115×）与 syn_alpha_ramp（1.222×）；在 A 全 0/全 128 的 syn_flat_* 上 QOY4 只有 34 B（22 B 头尾 + 12 B 数据）而候选仍按块写，比值为 543×/664×；真实大图 real_icon_splash 为 7.670×。
- 与 RGBA32 候选 vs QOI 的分布一致：候选 RGBA {2,4,5} 只在 syn_alpha_ramp（0.732×）与 syn_alpha_radial（0.569×）小于 QOI，其余 13/15 项 QOI 更小；最差 syn_flat_semitransparent 30.23×、syn_sprite_flat 15.46×、syn_flat_transparent 15.19×。
- 加权值偏向大像素项（real_icon_splash 占 2.976M px）：真实资产组 QOY4 0.7063 bpp，合成组 3.0371 bpp。逐项中位与加权值同时保留，避免只看总数。

### 2.4 alpha 增量

- 同语料 QOY3 I420 基线（round3 items_alpha.tsv 的 qoy_i420_bytes，合计 817,402 B，0.9561 bpp）→ QOY4 1,291,191 B / 1.5103 bpp：**+473,789 B / +0.5542 bpp / +58.0%**。这里的 QOY3 是既有基线，不是本轮重测；QOY3 与 QOY4 的差别只在 A 通道编码。
- 候选第五轮报告同 YUV 的 I420（alpha=0）为 2.357 bpp，YUVA420P {2,4,5} 为 3.5022 bpp → +1.145 bpp（+48.6%）；本轮未重测候选 I420，只复现了 YUVA/RGBA 的码流长度与 bpp。因此 QOY 原版为 alpha 样本增加的比特约是候选的 0.554/1.145 ≈ 0.484（候选约为其 2.07 倍）。

## 3. 速度：QOY4 vs qoypp vs 候选 YUVA420P

### 3.1 Pixel-weighted 吞吐（MP/s；每轮值 + 三轮中位）

| 方向 | op | R1 | R2 | R3 | 三轮中位 | 逐项中位 MP/s（中位） |
|---|---|---:|---:|---:|---:|---:|
| 编码 | qoy4_core | 369.2 | 367.7 | 318.1 | **367.7** | 367.1 |
| 编码 | qoy4_e2e（含转换） | 233.7 | 237.6 | 169.6 | **233.7** | 233.2 |
| 编码 | conv_planar_to_blocks（仅转换） | 665.5 | 640.3 | 589.3 | **640.3** | 644.5 |
| 编码 | qoypp_yuva420p | 473.6 | 479.0 | 411.8 | **473.6** | 485.2 |
| 编码 | qnalpha_yuva420p_2_4 | 768.8 | 786.0 | 662.5 | **768.8** | 972.3 |
| 编码 | qnalpha_yuva420p_2_4_5 | 758.0 | 800.0 | 702.4 | **758.0** | 895.3 |
| 编码 | qoi_rgba32 | 204.2 | 209.9 | 148.2 | **204.2** | 230.1 |
| 编码 | qnalpha_rgba32_2_4 | 556.1 | 586.5 | 484.0 | **556.1** | 720.0 |
| 编码 | qnalpha_rgba32_2_4_5 | 542.0 | 516.0 | 447.5 | **516.0** | 640.0 |
| 解码 | qoy4_core | 454.9 | 493.3 | 425.6 | **454.9** | 488.5 |
| 解码 | qoy4_e2e（含转换） | 220.2 | 221.1 | 173.1 | **220.2** | 218.7 |
| 解码 | conv_blocks_to_planar（仅转换） | 404.9 | 442.1 | 333.5 | **404.9** | 394.6 |
| 解码 | qoypp_yuva420p | 931.5 | 1086.4 | 874.5 | **931.5** | 1181.5 |
| 解码 | qnalpha_yuva420p_2_4 | 1067.0 | 1177.1 | 930.1 | **1067.0** | 1549.3 |
| 解码 | qnalpha_yuva420p_2_4_5 | 1078.8 | 1140.4 | 905.7 | **1078.8** | 1442.7 |
| 解码 | qoi_rgba32 | 332.0 | 373.8 | 276.1 | **332.0** | 452.3 |
| 解码 | qnalpha_rgba32_2_4 | 1029.1 | 1073.8 | 816.9 | **1029.1** | 1005.2 |
| 解码 | qnalpha_rgba32_2_4_5 | 1078.2 | 1227.1 | 888.1 | **1078.2** | 1137.8 |

注：逐项中位 MP/s = 先对每项取三轮 mpps 的中位，再对 15 项取中位；加权 MP/s 与逐项中位的口径不同，前者受大图主导。R3 的绝对 MP/s 普遍低于 R1/R2（例如 qoy4_core 编码 318.1），但同轮比值稳定；见 §6。

### 3.2 关键速度比（分子/分母；>1 表示分子更快）

| 方向 | 比值 | R1 | R2 | R3 | 加权比中位 | 逐项中位比（中位） | 逐项比 median | min | max | 全部 >1 |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| 编码 | YUVA {2,4} / QOY4 core | 2.082 | 2.137 | 2.082 | **2.082** | 2.648 | 2.970 | 0.891 | 5.284 | 否（14/15） |
| 编码 | YUVA {2,4,5} / QOY4 core | 2.053 | 2.175 | 2.208 | **2.175** | 2.520 | 2.885 | 0.924 | 6.336 | 否（14/15） |
| 编码 | YUVA {2,4} / QOY4 e2e | 3.290 | 3.308 | 3.906 | **3.308** | 4.169 | 4.278 | 1.240 | 8.225 | 是（15/15） |
| 编码 | YUVA {2,4,5} / QOY4 e2e | 3.243 | 3.367 | 4.142 | **3.367** | 3.945 | 4.087 | 1.286 | 9.945 | 是（15/15） |
| 编码 | qoypp / QOY4 core | 1.283 | 1.303 | 1.295 | **1.295** | 1.366 | 1.298 | 0.888 | 1.876 | 否（13/15） |
| 编码 | qoypp / QOY4 e2e | 2.026 | 2.016 | 2.428 | **2.026** | 2.138 | 2.032 | 1.282 | 2.920 | 是（15/15） |
| 编码 | RGBA {2,4} / QOI RGBA32 | 2.723 | 2.793 | 3.266 | **2.793** | 2.966 | 3.337 | 1.549 | 4.875 | 是（15/15） |
| 编码 | RGBA {2,4,5} / QOI RGBA32 | 2.654 | 2.458 | 3.020 | **2.654** | 2.823 | 2.960 | 1.336 | 5.522 | 是（15/15） |
| 解码 | YUVA {2,4} / QOY4 core | 2.346 | 2.386 | 2.185 | **2.346** | 3.108 | 3.319 | 1.188 | 4.597 | 是（15/15） |
| 解码 | YUVA {2,4,5} / QOY4 core | 2.372 | 2.311 | 2.128 | **2.311** | 2.871 | 3.092 | 1.132 | 4.811 | 是（15/15） |
| 解码 | YUVA {2,4} / QOY4 e2e | 4.847 | 5.323 | 5.374 | **5.323** | 7.034 | 7.271 | 2.386 | 10.326 | 是（15/15） |
| 解码 | YUVA {2,4,5} / QOY4 e2e | 4.900 | 5.157 | 5.233 | **5.157** | 6.496 | 6.826 | 1.770 | 10.947 | 是（15/15） |
| 解码 | qoypp / QOY4 core | 2.048 | 2.202 | 2.055 | **2.055** | 2.401 | 2.414 | 0.864 | 8.744 | 否（14/15） |
| 解码 | qoypp / QOY4 e2e | 4.231 | 4.913 | 5.053 | **4.913** | 5.435 | 5.082 | 1.483 | 21.000 | 是（15/15） |
| 解码 | RGBA {2,4} / QOI RGBA32 | 3.100 | 2.872 | 2.959 | **2.959** | 2.166 | 2.400 | 1.722 | 4.563 | 是（15/15） |
| 解码 | RGBA {2,4,5} / QOI RGBA32 | 3.247 | 3.283 | 3.217 | **3.247** | 2.451 | 2.650 | 2.155 | 4.086 | 是（15/15） |

- 候选 YUVA 对 QOY4 core 的编码：只有 syn_alpha_ramp 两项策略都略慢（{2,4} 0.891×、{2,4,5} 0.924×）；解码则两种策略 15/15 项全部更快。相对 QOY4 e2e，候选在两方向、两策略全部 15 项 >1。
- qoypp 对 QOY4 core：加权值 >1，但编码在 syn_alpha_radial（0.888×）与 syn_alpha_ramp（0.944×）变慢，解码在 syn_alpha_ramp（0.864×）变慢；加权解码 2.055× 主要来自 qoypp 在若干 RUN 富集项上的高速。
- 候选 {2,4,5} 与 qoypp 直接比：加权编码候选快约 1.67×（qoypp/候选 = 0.625/0.599/0.586，中位 0.599）；加权解码候选仅快约 1.05×（qoypp/候选 = 0.863/0.953/0.966，中位 0.953）；按逐项比中位 qoypp/候选 = 0.830（即典型项 qoypp 解码更慢），但 qoypp 在 syn_flat_* 上解码极快（见 §4 逐项表）。
- 所有比值均按分子/分母，>1 表示分子速度快或码率大（码率表单独注明）。

### 3.3 耗时中位数与 P95（代表性项；完整 15 项见 results/summary.md §4/§5/§6）

单位 ms；三轮中位。列顺序：QOY4 core | QOY4 e2e | qoypp | 候选 YUVA {2,4,5} | QOI RGBA | 候选 RGBA {2,4,5}。

| 项/方向 | QOY4 core | QOY4 e2e | qoypp | YUVA245 | QOI RGBA | RGBA245 |
|---|---:|---:|---:|---:|---:|---:|
| real_icon_splash 编码 median ms | 7.593 | 12.439 | 5.090 | 2.236 | 11.994 | 3.123 |
| real_icon_splash 解码 median ms | 5.837 | 14.470 | 1.115 | 2.567 | 5.419 | 2.199 |
| real_icon_splash 编码 P95 ms | 13.971 | 18.058 | 7.669 | 3.792 | 16.896 | 5.550 |
| real_icon_splash 解码 P95 ms | 9.817 | 19.153 | 1.494 | 3.738 | 9.558 | 3.883 |
| real_icon_icecream 编码 median ms | 3.157 | 5.148 | 2.533 | 1.596 | 6.599 | 2.272 |
| real_icon_icecream 解码 median ms | 2.493 | 5.340 | 1.213 | 2.011 | 4.802 | 1.309 |
| real_icon_icecream 编码 P95 ms | 4.571 | 9.195 | 5.220 | 2.835 | 10.347 | 3.018 |
| real_icon_icecream 解码 P95 ms | 5.643 | 9.782 | 1.541 | 5.587 | 8.381 | 1.689 |
| real_icon_answer 编码 median ms | 0.030 | 0.043 | 0.025 | 0.010 | 0.046 | 0.016 |
| real_icon_answer 解码 median ms | 0.022 | 0.047 | 0.016 | 0.007 | 0.025 | 0.008 |
| syn_alpha_ramp 编码 median ms | 2.151 | 2.994 | 2.278 | 2.327 | 4.936 | 3.696 |
| syn_alpha_ramp 解码 median ms | 1.885 | 3.235 | 2.181 | 0.617 | 3.899 | 0.966 |

- 逐项 P95 的三轮中位（15 项中位）：编码 QOY4 core 0.5575 ms、QOY4 e2e 1.4197、qoypp 0.4361、YUVA245 0.2177、QOI 1.5299、RGBA245 0.3203；解码分别为 0.3535、1.1082、0.2169、0.2460、0.6317、0.2022 ms。完整逐项 P95/instr/B 见 summary.md §5。
- P95 只由 25 个样本线性插值，受调度/宿主抖动影响较大，不能用来断言尾延迟保证；例如 syn_alpha_ramp 的 QOY4 core 编码 P95 10.447 ms 反而高于其 e2e P95 4.505 ms（离群/抖动），而中位数 core 2.151 < e2e 2.994 ms 符合预期。

### 3.4 布局转换单列

- 仅转换的 pixel-weighted 吞吐（同轮，三轮值 → 中位）：planar→块交错 **665.5 / 640.3 / 589.3 → 640.3 MP/s**；块交错→planar **404.9 / 442.1 / 333.5 → 404.9 MP/s**。转换的 instr/B（加权中位）分别 5.204 / 6.605，cycles/B 2.512 / 3.947。
- QOY4 e2e 相对 core 的加权吞吐比：编码 0.633 / 0.646 / 0.533 → **0.633×**（core 不含转换时约快 1.58×）；解码 0.484 / 0.448 / 0.407 → **0.448×**（约快 2.23×）。
- 代表性项（三轮中位 ms，来自 summary.md §6）：real_icon_splash 编码转换 5.027 / core 7.593 / e2e 12.439；解码转换 7.983 / core 5.837 / e2e 14.470。real_icon_icecream 编码转换 1.864 / core 3.157 / e2e 5.148；解码转换 2.921 / core 2.493 / e2e 5.341。转换占 core+conv 的比例：splash 编码 39.8%、解码 57.8%；icecream 编码 37.1%、解码 54.0%；小图 real_icon_answer 编码 31.0%、解码 52.3%。
- e2e 为直接实测（转换 + core），不保证等于两个独立中位数之和；个别项 P95/中位受噪声影响。核心结论：原版 QOY 的块交错接口在小图上转换也占相当比重，用仓库 core 口径或 e2e 口径都已分别报告。

### 3.5 instr/B 与硬件事件（perf_event_open，三轮中位；加权按 raw 字节）

| 方向 | op | instr/B | cycles/B | branches/B | misses/B | 逐项 instr/B 中位 |
|---|---|---:|---:|---:|---:|---:|
| 编码 | qoy4_core | 7.874 | 4.758 | 1.219 | 0.0201 | 7.810 |
| 编码 | qoy4_e2e | 13.078 | 7.245 | 1.519 | 0.0205 | 13.013 |
| 编码 | qoypp_yuva420p | 6.612 | 3.641 | 0.979 | 0.0209 | 6.393 |
| 编码 | qnalpha_yuva420p_2_4_5 | 3.585 | 2.078 | 0.542 | 0.0058 | 2.734 |
| 编码 | qoi_rgba32 | 9.318 | 4.983 | 1.354 | 0.0243 | 8.091 |
| 编码 | qnalpha_rgba32_2_4_5 | 3.938 | 2.049 | 0.391 | 0.0035 | 3.473 |
| 解码 | qoy4_core | 4.643 | 3.588 | 0.918 | 0.0138 | 4.479 |
| 解码 | qoy4_e2e | 11.248 | 7.767 | 2.518 | 0.0140 | 11.099 |
| 解码 | qoypp_yuva420p | 2.603 | 1.603 | 0.448 | 0.0144 | 2.073 |
| 解码 | qnalpha_yuva420p_2_4_5 | 2.927 | 1.563 | 0.482 | 0.0031 | 1.510 |
| 解码 | qoi_rgba32 | 5.175 | 2.955 | 1.087 | 0.0233 | 3.848 |
| 解码 | qnalpha_rgba32_2_4_5 | 2.099 | 0.986 | 0.284 | 0.0019 | 2.019 |

- 其他操作的加权值见 summary.md §2：编码 conv_planar_to_blocks instr/B 5.204，YUVA {2,4} 3.508，RGBA {2,4} 3.701；解码 conv_blocks_to_planar 6.605，YUVA {2,4} 2.707，RGBA {2,4} 1.857。
- 机制线索：候选 YUVA {2,4,5} 相对 QOY4 core 的加权 instr/B 为 2.927 vs 4.643（0.630×），cycles/B 为 1.563 vs 3.588（0.436×），branch misses/B 为 0.0031 vs 0.0138；解码速度加权比中位 2.311×，与指令/周期数下降方向一致。编码侧 instr/B 3.585 vs 7.874、cycles/B 2.078 vs 4.758，对应候选编码约 2.05–2.18× 速度。QOY4 core 的 branch miss 率也明显高于候选；qoypp instr/B 更低（解码 2.603）但速度与分支行为不完全成正比，说明微架构因素（依赖链、缓存等）仍重要。
- per-item instr/B 波动大（如候选 YUVA245 编码 1.086–12.294，解码 0.966–7.807），加权值与逐项中位一并报告；instr/B 是稳定计数，但只测用户态事件，不含内核。

## 4. RGBA32 候选 vs 原版 QOI RGBA

### 4.1 码率

- 同 rgba32.raw：QOI RGBA32 = 2,792,912 B / **3.2668 bpp**；候选 {2,4} = 4,538,140 B / 5.3082 bpp（1.6249×）；{2,4,5} = 4,457,152 B / 5.2134 bpp（1.5959×）。候选 {2,4,5} 相对 {2,4} 省 80,988 B（−1.785%）。
- 逐项：候选 {2,4,5} 仅 syn_alpha_ramp（9.9632 vs 13.6035，0.732×）与 syn_alpha_radial（7.5575 vs 13.2742，0.569×）小于 QOI；其余 13/15 项 QOI 更小。最差 syn_flat_semitransparent 30.23×、syn_sprite_flat 15.46×、syn_flat_transparent 15.19×。QOI 逐项中位 1.4097 bpp，候选 {2,4,5} 6.8750 bpp（中位数比值 4.88×）；加权值 1.596× 被大图 real_icon_splash（5.177×）等拉低。
- 头尾：QOI 14 B 头 + 8 B 结束标记计入；候选 32 B QNXT 头计入，无尾；同输入同输出，无布局转换。

### 4.2 编码/解码速度（pixel-weighted，MP/s）

| 方向 | 实现 | R1 | R2 | R3 | 三轮中位 | 对 QOI 的加权比中位 | 逐项比 median | 最小逐项比 |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| 编码 | qoi_rgba32 | 204.2 | 209.9 | 148.2 | **204.2** | 1.000 | — | — |
| 编码 | qnalpha_rgba32_2_4 | 556.1 | 586.5 | 484.0 | **556.1** | **2.793×** | 3.337 | 1.549 |
| 编码 | qnalpha_rgba32_2_4_5 | 542.0 | 516.0 | 447.5 | **516.0** | **2.654×** | 2.960 | 1.336 |
| 解码 | qoi_rgba32 | 332.0 | 373.8 | 276.1 | **332.0** | 1.000 | — | — |
| 解码 | qnalpha_rgba32_2_4 | 1029.1 | 1073.8 | 816.9 | **1029.1** | **2.959×** | 2.400 | 1.722 |
| 解码 | qnalpha_rgba32_2_4_5 | 1078.2 | 1227.1 | 888.1 | **1078.2** | **3.247×** | 2.650 | 2.155 |

- 编码逐项比（RGBA245/QOI）：最小 syn_alpha_ramp 1.336×，最大 syn_flat_transparent 5.522×；解码逐项比：最小 real_icon_ribbon 2.155×，最大 syn_alpha_radial 4.086×。两方向、两策略 15/15 项均快于 QOI。
- 耗时与 P95：由 3.3 的数例可见，real_icon_splash 编码中位 QOI 11.994 ms vs 候选 RGBA245 3.123 ms，解码 5.419 vs 2.199 ms；P95 编码 16.896 vs 5.550 ms，解码 9.558 vs 3.883 ms。

### 4.3 instr/B 与硬件事件（RGBA raw 字节 = 4 B/px）

- 加权中位 instr/B：编码 QOI 9.318 vs 候选 RGBA245 3.938（0.423×）；解码 QOI 5.175 vs 候选 RGBA245 2.099（0.406×）。cycles/B：编码 4.983 vs 2.049；解码 2.955 vs 0.986。branches/B：编码 1.354 vs 0.391；解码 1.087 vs 0.284。branch misses/B：编码 0.0243 vs 0.0035；解码 0.0233 vs 0.0019。
- 逐项 instr/B 中位：编码 QOI 8.091 vs RGBA245 3.473；解码 QOI 3.848 vs RGBA245 2.019。方向与速度比一致：候选在更少指令、更少分支误预测下快约 2.65–3.25×；但码率仍大 1.596×（{2,4,5}）。

## 5. 正确性与校验

- **计数**：三轮 timed 20,250 / 20,250 通过（每轮 6,750）；perf pass 4,050 / 4,050 通过（每轮 1,350）；verify_failures = 0（timed 与 instr pass 均 0）。全部 810 个 op 记录（3 轮 × 15 项 × 18 op）逐项 verified_samples == samples（25）、perf_verified_samples == instr_samples（5）；详见 results/checks.json。
- **QOY/qoypp**：15/15 项 setup 中 QOY4 编码输出与 qoypp 编码输出逐字节相等；QOY4 decode 回块缓冲等于 ref_blocks；qoypp decode 回平面等于输入 image；每个 timed/perf 样本重复相应检查。编码每样本还比较 arena 输出与 QOY4 码流；R1/R2/R3 的每项码流长度一致（跨轮码流大小稳定）。
- **候选**：YUVA420P/RGBA32 {2,4} 与 {2,4,5} 的 SIMD 解码等于输入，另做一次标量解码等于输入（setup）；编码输出逐样本与 canonical 码流相同；解码每样本等于 packed raw/rgba。
- **QOI**：setup 编码/解码往返等于 rgba32.raw，描述符宽高/通道/颜色空间正确；每样本 encode 输出与 canonical 相同、decode 输出等于 rgba32.raw；15/15 项 QOI 编码字节数等于 round3 items_alpha.tsv 的 qoi_rgba_bytes。
- **布局转换**：setup 中 layout_to_blocks 输出等于 make_reference_blocks(planar,true)，blocks_to_layout 逆转换等于 image；每个样本转换输出再次逐字节比对。QOY4 core 与 qoy4_e2e 的码流输出均与 QOY4 canonical 逐字节相等。
- **硬件计数**：三轮全部 op 的 perf.available = true，multiplexed = false（810/810 op 记录）；cycles/instructions/branch-instructions/branch-misses 均有值（个别 0 为真实计数，例如小图 misses 可能为 0）。

## 6. 局限与未解决项

- **YUVA420P 是构造帧**：Y/U/V 来自 corpus 的 i420.raw（由扁平化 RGB 转换而来），A 来自 rgba32.raw 的原始 alpha；它是「扁平化 YUV + 原始 alpha」的有效合成，不是真实 YUVA420P 采集/透明视频，也不是把 rgba32 的 RGB 直接转 YUV。15 项 alpha 语料只有 8 个真实系统资产 + 7 个合成项，未覆盖真实透明视频、真实 UI 截图/文字/视频 alpha。因此结论不能外推到一般透明自然视频；尤其两个平坦 alpha 合成项放大了 QOY4 的加权与极值。
- **负载**：CPU4 绑定，但三轮 loadavg 起点 4.44 / 4.05 / 4.09，并非安静独占（同机第六轮其它工作流可能并发）；绝对 MP/s 轮间波动（R3 的候选/参照绝对吞吐明显低于 R1/R2）。应优先采信同轮配对比值、instr/B 与每轮稳定方向；本报告没有做多轮安静复测。
- **口径差异**：QOY4 core 是块交错输入/输出且不含转换（仓库 core 口径）；QOY4 e2e 含 layout_to_blocks/blocks_to_layout 但不含 malloc/free；仓库的 whole_e2e 还包含原版默认分配，未在本轮测。qoypp 与候选直接使用平面输入/输出，故「qoypp/候选 vs QOY4 core」是核心对核心、布局不同；「vs QOY4 e2e」才含 QOY 侧布局成本。本报告两者都列，未混用。
- **耗时统计**：P95 是 25 个样本的线性插值，只是描述性量级；小图（96×96、256×256）计时受 WSL 时钟粒度（观测约 100 ns 步进）与调度噪声影响；逐项结果及中位数比加权值更敏感。未锁频、未 cgroup 隔离、未测能耗。
- **硬件计数**：perf_event_open 在 WSL2 虚拟化下计数，只有用户态（exclude_kernel/hv），不等同于裸机/模拟器指令计数；本轮全部可用且无 multiplexing，但未用 perf CLI（环境中不存在）。未测 AVX2/SSSE3 专用路径或 AArch64；候选为默认 SSE2 的 -O2 构建，QOY/qoypp 同为 GCC 16.2.1 -O2。
- **基线对照**：QOY3 I420 的 817,402 B / 0.9561 bpp 来自 round3 items_alpha.tsv 的既有 qoy_i420_bytes；候选 I420 2.357 bpp 来自第五轮 alpha/REPORT.md。两者本轮均未重测（本轮只对同一 YUV+A 做 QOY4/qoypp/候选 YUVA，以及同一 rgba32 做候选/QOI RGBA）。所以 alpha 增量比较是「各自既有基线 vs 本轮实测」的上下文，不是同轮对照。
- **RGBA32 与 QOI**：QOI 参照用预分配 arena 排除 malloc；仓库默认分配版本未测。候选 RGBA32 编码器是标量实现、解码用 SSE2 UNPACK_SIMD；QOI 用原始第三方实现。两者都是同输入 rgba32.raw 同输出，无布局转换；QOI 头 14 B + 尾 8 B，候选头 32 B。
- **未覆盖**：编码端 AVX2/NEON/GPU、多线程/并行、流式分块接口、内存带宽/缓存层次分析；真实透明视频、UI 截图与更多分辨率；QOY4 与候选在不同颜色转换/色度抽样链上的比较；QOY4 编码器在其它内容（无 alpha/照片）上的行为；QOY4 与 qoypp 的流式/整图之外的路径。

## 7. 复现与产物

在工作树根目录（WSL 下为 /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next）：

    # 一键：构建（bin/）→ 正式三轮 CPU4 → summarize.py
    bash research/qoi-next/qoy4-bench/run_all.sh

    # 分步（与本次正式运行等价的参数；--out 的 roundN 与 --round N 对应）
    bash research/qoi-next/qoy4-bench/build.sh
    taskset -c 4 bin/qoi-next-research/build-qoy4-bench/bench_qoy4 --root . --items research/qoi-next/alpha/items_alpha.tsv --out research/qoi-next/qoy4-bench/results/round1.json --round 1 --samples 25 --warmup 3 --instr-samples 5 --cpu 4
    python3 research/qoi-next/qoy4-bench/summarize.py

- 说明：本次正式数据是先 build.sh，再按上面单轮命令分别运行 round1/2/3（round 参数分别为 1/2/3，输出对应 roundN.json），最后运行 summarize.py；run_all.sh 封装了同样的命令。没有覆盖任何原始数据；原始构建/日志/临时脚本在 bin/qoi-next-research/build-qoy4-bench/（ignored）。
- 产物清单：
  - [bench_qoy4.cpp](bench_qoy4.cpp)：15 项、9 编码 op + 9 解码 op、逐样本校验、perf_event_open、JSON 输出。
  - [build.sh](build.sh)、[run_all.sh](run_all.sh)：构建/一键运行（输出到 ignored bin 与 results/）。
  - [summarize.py](summarize.py)：读取 results/roundN.json 生成 summary.json、checks.json、summary.md、各 CSV。
  - [results/round1.json](results/round1.json)、[results/round2.json](results/round2.json)、[results/round3.json](results/round3.json)：每项含 25 个 samples_ns、instr/misses 原始样本、perf 字段、流大小。
  - [results/summary.json](results/summary.json)、[results/checks.json](results/checks.json)、[results/summary.md](results/summary.md)。
  - [results/per_item.csv](results/per_item.csv)（bpp、MP/s、P95、instr/B、关键比值宽表）、[results/per_item_aggregated.csv](results/per_item_aggregated.csv)（逐项逐 op 跨轮聚合）、[results/per_item_round.csv](results/per_item_round.csv)（逐项逐 op 逐轮明细）、[results/weighted_by_round.csv](results/weighted_by_round.csv)（加权每轮表）。
  - ignored 日志：`../../../bin/qoi-next-research/build-qoy4-bench/logs/round1.log`、round2.log、round3.log；二进制 bin/qoi-next-research/build-qoy4-bench/bench_qoy4。
