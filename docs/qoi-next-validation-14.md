# QOI Next 第十四轮验证：八布局799参考候选、标量工程优化潜力与Alpha联合诊断

本轮按用户 review-rate13 的决定推进：**正式采纳 copy799 的短 RUN→COPY_UP 编码选择（§3.4）**；维持 **800 计行参考预算**，完成八布局 `c99ref14` 与配套两页规范 `qnc2-spec14` 的完整回归、负向和独立复核；将**参考实现**（格式复杂度/第三方实现门槛，≤800计行）与**工程实现**（查表、宽读、展开、精确剪枝、独立 workspace，须保持规定码流一致）正式分开管理。重点转向标量性能可行性、统一缓冲/布局端到端、完整与分层集，以及 BearSheet 和全部 Alpha 失败项的颜色/透明度联合诊断；SIMD/CUDA、产品集成继续暂缓。

子报告：[c99ref14](../research/qoi-next/c99ref14/REPORT.md) · [qnc2-spec14](../research/qoi-next/qnc2-spec14/REPORT.md) · [perf14](../research/qoi-next/perf14/REPORT.md) · [round14-alpha](../research/qoi-next/round14-alpha/REPORT.md) · [round14-newdata](../research/qoi-next/round14-newdata/REPORT.md) · [round14-verify](../research/qoi-next/round14-verify/REPORT.md)

## 0. 结论摘要

- **copy799 正式入规则，八布局 799 行候选通过验收**：`c99ref14/qoi_next.h` **799 counted / 848 physical**（800 预算余1，模块 35/62/274/305/123），SHA-256 `fb08f733…917f`；与 review-rate13/proto 去注释代码行逐行相同，仅头注释不同。旧四布局实际流 **646/646**（RGB59、RGBA148、I420306、video14、YUVA119），实际素材派生的新四布局 **646/646**（非原生采集），合成 10,592/0、扩展负向/策略/API **4,498/0**（含 decode flags775、Rice q/u>255）、分配失败 **346/0**，ASan/UBSan 三套均过；flags 精确接受 8 值、旧四实现拒绝新四值。`c99ref12` 保留为历史四布局基线（798/852）；Alpha 载荷仍未冻结。
- **配套两页规范 `qnc2-spec14` 完成并修正一处真实缺陷**：写入八 profile、采样几何/全分辨率 Alpha、copy799 §3.4 与解码双表示兼容；独立复核发现 §6 表 `RGBA32_1x1_INDEX0` 缺一个 `00`，修正后重建仍 **A4 两页**（PDF 873,194 B，SHA-256 `ce2e0cd9…ae650`；MD 29,398 B `13bb1a9b…98e41`）。11/11 表内完整流独立解码与 `examples.json` 对账、15/15 示例、460/460 code span、三抽取器关键公式、896+12+15 参考交叉全过。**残余取舍**：两页采用正文 6.35pt/表格 5.72pt 小字号，且 `stream13` 工程层本轮未同步八布局/copy799 编码选择。
- **标量工程优化确有 1.1–2.0× 实际提升，但仍未接近上游**：两段静默窗口共 14 套件、1,300 原始样本（全部 pin CPU6、hw_ok=1），按 public 配对中位速度比 `qn_pruned/qn_base`：分层集编码/解码提升 RGB 1.167×/1.654×、RGBA 1.152×/1.394×、I420 1.512×/1.565×、YUVA 1.902×/1.669×；完整集 RGB 1.152×/1.698×、I420 1.710×/1.554×、YUVA 1.966×/1.407×、RGBA 1.090×（CI 跨1）/1.371×。但完整集相对 QOI（RGB/RGBA）仍慢 **2.9–4.3×**、相对 QOY e2e（I420/YUVA）**3.4–5.7×**、相对 LZ4 Fast **6.2–9.7× 编码 / 13.6–22.2× 解码**；I420 完整集 pruned 编码 114.55 instr/B、64.06 cyc/B，而 LZ4 9.78/6.47。**原计划要求的同时胜过 LZ4 Fast 的时间与指令目标未达到**。
- **gap8 下界剪枝价值确认，gap8 本身保留**：分层 YUVA 上再叠加 gap8 下界剪枝相对公共路径优化版编码 **1.409×**（CI 1.286–1.446，7/7）；完整 YUVA119 上剪枝版相对优化无 gap8 编码仅再慢约 8–9%（nogap/pruned=1.089×，CI 0.984–1.151），而 gap8 相对无 gap8 省 **473,912 B＝2.1228%**（完整集；主分层7项为 4.7006%）。计数版完整 YUVA119：checks 8,424,773、skips 6,366,363（75.57%）、emits 454,439。建议工程实现保留 gap8 与下界剪枝；无 gap8 仅作对照。
- **QOY 需按布局端到端口径**：I420 实为 **QOY3**（channels=3），YUVA 为 QOY4；`qoy_core`（布局计时外准备）与 `qoy_e2e`（转换在调用内）在分层集相差 I420 编码 1.162×/解码 1.335×、YUVA 1.406×/1.710×，即布局转换吞吐代价约 14–41%。完整集只测 e2e，不能把 core 当产品数据。
- **BearSheet/Alpha 主因是平坦透明区的信令，不是隐藏颜色**：16 项 Alpha 失败为 15 YUVA + 1 RGBA（r11a10 +37 B）。BearSheet r13n00 YUVA 262,061 vs QOY4 228,958，净差 **33,103 B**；其中 YUV 193,157.25 vs QOY4 colour+RUN 170,524 差 **+22,633.25 B**，A 68,890.25 vs 显式 alpha 58,412 差 **+10,478.25 B**（对 QOY4−QOY3 边际 58,478 为 +10,412.25），头尾/补齐 −8.50 B。**透明区隐藏 RGB 非零为 0**，丢弃隐藏颜色省 0 B；A0 平坦 tile 占局部差额 71.7%，QOY 优势来自 2×2 块级 RUN 与 A 联动。重复/短段乐观上界 38,564.875 B 虽大于 Δ，但需重做块/运行信令且为 THEORETICAL_UPPER_BOUND_NOT_MEASURED；本轮不改语法、保留隐藏 RGB。
- **独立新素材 8 项均实际胜，但角色/材质缺口未解**：按预注册从 Wikimedia Commons 取得 8 项自然摄影透明抠图（free license，2 项二值 alpha，4 张同摄影师需注意族敏感性），实际 QOI 34,642,328→RGBA 0x24 **30,057,193 B（省4,585,135 B，13.2356%，8胜）**；QOY4 14,929,378→YUVA 0x15 **13,168,203 B（省1,761,175 B，11.7967%，8胜）**；QOY3 14,498,448 B。另 1 项合格因预注册 cap 8 截断；下载队列其余 20 项（含 8 个角色候选）因 Wikimedia 429 限流/有界截止未下载，角色/材质/本机新根均为 0（限流缺口，非判定不合格）。独立复核 239/239+13/13 通过。

## 1. 八布局 799 参考候选与两页规范

### 1.1 `c99ref14` 参考候选

| 项目 | 实测 |
|---|---|
| 候选文件 | [c99ref14/qoi_next.h](../research/qoi-next/c99ref14/qoi_next.h) 35,892 B，SHA-256 `fb08f73331a53f7501de76fbb7b6da90c7cc20dab1a40450253e7e896ba7917f` |
| 预算/模块 | **799 counted / 848 physical**，预算 800 余1；模块 api 35、位/CRC/缓冲 62、RGB/RGBA 274、YUV/YUVA 305、容器/API 123 |
| 来源 | review-rate13/proto（SHA `c514d01a…92f5`，799/847）与 geom13/copy799 合并后的 `qn_get` 精简；与 proto 去注释代码行完全一致，仅头注释不同；`c99ref14` 用作八布局正式参考候选，`c99ref12` 为历史四布局基线（798/852），copy799 为 799/854 |
| 编译/自测 | 严格 C99（-O2 -Wall -Wextra -Wpedantic -Wshadow -Werror）零告警；geom13 复用 **10,592/0**；negative14 **4,498/0**（含 decode 入口 256 flags：8 接受→TRUNCATED、248→FLAGS、从不返回 ERR_UNSUPPORTED；Rice q/u>255；95 crafted）；failalloc **346/0**（8 格式×3 尺寸×malloc/realloc 注入）；ASan/UBSan 三套 exit0 无报告 |
| 旧四布局实际流 | **646/646**：RGB59、RGBA148、I420306、video14、YUVA119；逐项编码/双向解码/字节/SHA/旧流迁移零失败 |
| 新四布局 | 合成覆盖复用 10,592；实际素材派生 **646/646**（I422 59、YUVA422P 119、I444 59、YUVA444P 119），**不是原生新布局采集/实拍流**，原生新布局实流仍为 0 |
| flags 跨版本 | 候选精确接受 `0x00/0x01/0x15/0x24/0x41/0x55/0x81/0x95` 8 个；c99ref12/copy799 各仅旧4并拒绝新4；历史 `0x04/0x05/0x0D/0x1C/0x2C` 全拒 |

### 1.2 `qnc2-spec14` 两页规范

规范写入八个正式 profile、bits6..7 采样码（0=4:2:0、1=4:2:2、2=4:4:4、3=保留）、`cw=ceil(W/sx), ch=ceil(H/sy)`、Alpha 始终全分辨率最后平面（straight）、copy799 §3.4（RGBA 1–3 个完整组且全部与上一行逐字节相等时改发 3/6/9 bit COPY_UP；≥4 组/不匹配/首行/row>49152 保持 RUN；256 组先 flush；解码器同时接受 RUN 与 COPY_UP），并保留 `ERR_UNSUPPORTED` 仅用于已知正式集合的部分实现；完整参考任何输入均不返回它。

| 成品 | 实测 |
|---|---|
| Markdown / HTML | [QNC2-spec.md](../research/qoi-next/qnc2-spec14/QNC2-spec.md) 29,398 B SHA `13bb1a9b…98e41`；HTML 41,801 B SHA `8894b3d7…a0df` |
| PDF | [QNC2-spec.pdf](../research/qoi-next/qnc2-spec14/QNC2-spec.pdf) 873,194 B，SHA-256 `ce2e0cd9ab247dbeb8a6bcbe98b55da91fe961e8e5c09306d0cd65c80adae650`；**A4 两页**（pypdf/PyMuPDF/Count 三路） |
| 修正与验证 | verify14 发现 §6 表 RGBA32_1x1_INDEX0 缺 `00`，修复为 13 B `51 4E 43 32 24 01 01 00 00 90 DC 59 0E` 并重建；11/11 表内流与 examples.json 独立解码对账、15/15 示例、460/460 行内 code span、13 项关键公式三抽取器、896+12+15 参考交叉 errors=[]；逐页渲染无截断/缺字 |
| 残余风险 | 两页字号 6.35pt/表格 5.72pt、页边距 4/5mm，比 spec12(7.2pt) 明显偏小；独立渲染仅 MuPDF 150dpi，未做 LibreOffice 二次渲染/字形级比对；Alpha 载荷未产品冻结；stream13 工程层未同步八布局/copy799 E 与黄金 SHA |

**独立复核**（[round14-verify/REPORT.md](../research/qoi-next/round14-verify/REPORT.md)）：独立确认 799 计行/代码行来源、旧646全量、八布局合成 1088/1088 独立 Python 解码、派生新四 21/21 + I444/I422 额外 4/4、flags 精确集合、myneg 3675/0、myorder 91/0、myalloc 11/0，并发现上述规范表缺陷后复核修正。旧四实现对新四 flags 的 `ERR_FLAGS` 是历史表行为；spec14 允许部分实现返回 `ERR_UNSUPPORTED`，正式八布局参考不返回。

## 2. 标量工程性能：公共路径、gap8、完整/分层、QOY 布局与指令周期

### 2.1 方法、变体与窗口

- 环境：WSL2 Intel i9-9900K（8核16逻辑）、GCC/G++ 16.2.1、liblz4 1.11.1，标量 `-O2`（C99插件/C++14 driver），无 `-march=native`/SIMD；`perf_event_open` 用户态 instructions/cycles 可用，全部样本 `hw_ok=1`、`cpu=6`。
- 变体（均工程探针，仅 ignored；不纳入 800 行参考）：`qn_base`＝copy799+bench-only `*_into` API（919物理）；`qn_common`＝+1 KiB CRC 表、小端8B宽读（尾端精确）、Rice 6项长度手动展开（965）；`qn_pruned`＝+gap8 下界剪枝（`10+9·nz ≥ 当前最优 GH` 时跳过该方向精确估长；982物理，计时关计数，输出与 base 同流）；`qn_nogap`＝common 关闭 gap8 发射（966，仅 YUVA 输出变大）；`qn_count` 仅计数不参与计时。参考：`qn798`、`qn_copy799_orig`、`qn_merged`=c99ref14；上游 `qoi_c`、`qoy_core`（布局计时外准备）、`qoy_e2e`（布局转换在调用内）、`lz4_fast`（raw block，acceleration=1）。
- 窗口：**Window A（strat）** 00:39:25–00:55:00，8套件、7 samples/120ms、924样本，suite elapsed 合计 927.65s；**Window B（full_refs_alpha）** 01:01:37–01:45:35，6套件（RGBA/YUVA/RGB/I420 full 主 + ref_rgba_full/ref_yuva_full），RGB/I420 3 samples、RGBA/YUVA 5 samples、target 1ms、每 job 1 warmup pass，376样本，suite elapsed 合计 2637.32s（约43m57s，wall 约44m04s）。两窗口合计 14 套件、1,300 样本；开始/结束 check_quiet 记录 WSL无其他重任务、CPU6 0%（其余个别1–4%空闲噪声）；loadavg 约 0.59–1.13（A）、0.98–1.18（B）。Window B 因真实速率超预估，经 lead 确认完整跑完，未裁剪关键对照。
- 统计：每轮固定 seed Fisher–Yates 随机交错 job；同一轮配对计算速度比及 10,000 次 bootstrap 中位95% CI；报告保留全部样本/离群；硬件计数器每 sample arm/read（排除内核/虚拟化），未记录 time_enabled/time_running，计数包含 driver 开销；instr/B、cycles/B 按 layout 字节归一。
- 验证：`run_verify --reuse` 10组失败0（`verify_items.csv` 5,288行；expected 798/copy799 646/646；raw audit 906行0失败）；所有 qn_common/pruned/count 与 qn_base 同流（全布局），qn_merged/copy799 与记录流匹配；qn798 交叉解码优化流全过；分层计时集每插件 public+prealloc own verify 全过；QOY 通道/布局口径 25/25、32/32，上游已知流 11/11。QOY I420 为 **QOY3**（6B/2×2块）、YUVA 为 **QOY4**（10B/2×2块）；i420_strat 5/25 奇尺寸有原生填充最大2,058B，按 raw/layout 两口径披露。

### 2.2 Window A（分层小集）主要结果

public raw MB/s 中位与配对速度比（A/B，CI 与轮数见 perf14 报告/CSV）：

| 布局 | qn_base enc/dec | qn_pruned enc/dec | qn_pruned/qn_base enc；dec | 备注 |
|---|---:|---:|---|---|
| RGB | 68.9 / 103.5 | 82.5 / 163.5 | 1.167×（CI1.028–1.382）；1.654×（CI1.606–1.714） | 6/7、7/7 轮 |
| RGBA | 172.3 / 215.1 | 198.4 / 324.9 | 1.152×（CI1.011–1.204）；1.394×（CI1.186–1.746） | 6/7、6/7 |
| I420 | 44.7 / 54.7 | 64.2 / 83.8 | 1.512×（CI1.436–1.648）；1.565×（CI1.549–1.626） | 7/7、7/7 |
| YUVA | 89.7 / 192.9 | 170.2 / 325.5 | 1.902×（CI1.836–1.950）；1.669×（CI1.505–1.723） | 7/7、7/7 |

- 首步公共路径 `qn_common/qn_base` 四布局 enc/dec 1.197/1.599（RGB）、1.147/1.547（RGBA）、1.508/1.562（I420）、1.353/1.732（YUVA），均显著；后续加上剪枝构成 pruned 的收益主要集中在 YUVA。
- **gap8 下界剪枝**：`qn_pruned/qn_common` 仅 YUVA 编码显著 **1.409×**（CI1.286–1.446，7/7，且输出同 qn_base）；RGB/RGBA/I420 的 enc/dec CI 均跨1。无 gap8 对照 `qn_nogap/qn_pruned` YUVA 编码 1.076×（CI1.013–1.167，6/7；输出不同流）、解码 0.937×（CI0.875–1.003，2/7）。
- **参考比较**：`qn_pruned/qn798` 四布局 enc/dec：RGB 1.155/1.547、RGBA 1.138/1.276、I420 1.543/1.576、YUVA 1.731/1.533（6–7/7）；`qn_merged/qn798` enc RGB1.016/RGBA1.039/I4200.973(CI0.928–0.993)/YUVA1.050，dec RGB1.005/RGBA1.012/I4201.282(7/7)/YUVA1.325(6/7)；`qn_merged/qn_copy799_orig` I420/YUVA dec 1.419×/1.515×（7/7）。`qn_copy799_orig/qn798` RGBA enc 1.040×（CI0.913–1.179，4/7）、dec0.987×；I420/YUVA decode 0.884×/0.903× 异常与源码只改编码器矛盾，归因于独立编译布局或n限制，不作策略结论。
- **指令/周期**（qn_base→qn_pruned）：YUVA enc 89.88→49.71 instr/B、45.39→24.38 cyc/B；I420 enc 194.59→108.12、92.10→62.61；RGBA enc 35.50→31.14、21.77→19.76；解码亦明显下降；QOY e2e I420/YUVA enc 19.33/12.25 instr/B，LZ4 I420/YUVA enc 9.47/3.24 instr/B。

### 2.3 Window B（完整集）主要结果

public raw MB/s 中位（full：RGB59项1.16GB、RGBA148项318MB、I420320项2.08GB、YUVA119项188MB）：

| 集合 | op | qn_base | qn_pruned | qn_nogap | qoy_e2e | qoi_c | lz4_fast |
|---|---|---:|---:|---:|---:|---:|---:|
| rgba_full | encode | 131.4 | 140.2 | — | — | 557.1 | 867.3 |
| rgba_full | decode | 184.7 | 259.0 | — | — | 816.2 | 3764.2 |
| yuva_full | encode | 63.4 | 124.8 | 140.5 | 549.1 | — | 861.6 |
| yuva_full | decode | 126.9 | 187.8 | 200.2 | 532.1 | — | 2622.3 |
| rgb_full | encode | 65.0 | 76.0 | — | — | 333.8 | 627.7 |
| rgb_full | decode | 86.4 | 146.6 | — | — | 404.7 | 2961.2 |
| i420_full | encode | 37.0 | 63.2 | — | 360.7 | — | 606.2 |
| i420_full | decode | 50.5 | 76.6 | — | 412.0 | — | 1521.6 |

- **工程优化完整集配对**（qn_pruned/qn_base，public）：RGB enc/dec **1.152×/1.698×**（3/3）、I420 **1.710×/1.554×**（3/3）、YUVA **1.966×**（CI1.868–2.285，5/5）/ **1.407×**（CI0.964–2.253，4/5，CI跨1）、RGBA **1.090×**（CI0.968–1.282，4/5，不显著）/ **1.371×**（CI1.144–1.718，5/5）。strat的 YUVA/RGBA绝对速度不可外推：qn_pruned public strat→full RGBA enc 198.4→140.2、dec 324.9→259.0；YUVA 170.2→124.8、325.5→187.8；I420 64.2→63.2、83.8→76.6；RGB 82.5→76.0、163.5→146.6 MB/s。
- **gap8**：完整集未保留 qn_common，无法再分拆剪枝/公共路径；`qn_nogap/qn_pruned` YUVA enc 1.089×（CI0.984–1.151，4/5）、dec1.142×（CI0.771–1.426，3/5），`qn_nogap/qn_base` enc2.241×（CI1.869–2.351，5/5）。完整集 YUVA 字节：qn_nogap 22,324,999 → gap8 版 21,851,087，省 473,912 B＝**2.122786%**（分母=nogap）；主分层7项省18,108 B＝4.700617%；计数版 skips 75.567%（left 73.936%、up 77.199%）。
- **完整集 copy799/合并参考**：RGBA full144 38,929,148→38,796,880 省132,268 B（**0.339766%**；full148 省133,263 B＝0.329980%；main7省4,078 B＝1.238554%；bear省2,909 B＝1.186059%）。速度 public：`qn_copy799_orig/qn798` RGBA enc **1.002×**（CI0.950–1.135）；`qn_merged/qn798` enc1.016×（CI0.990–1.178）、dec1.030×（CI0.990–1.056）；merged/copy799 dec1.054×（CI1.011–1.102）；RGBA `qn_pruned/qn798` 1.130×/1.401×。YUVA `qn_merged/qn798` enc0.937×（CI0.931–1.045，2/5）、dec **1.344×**（CI1.265–1.360，5/5）；I420 strat merged/798 enc0.973×（CI0.928–0.993，1/7）。结论：**copy799未检出回退、合并读路径解码收益明确，但I420/YUVA编码存在约3–6%点估计变慢风险，需按布局区分，不应据此回退合并。**
- **QOY 布局端到端**：strat `qoy_core/qoy_e2e` I420 enc1.162×（CI1.031–1.587）、dec1.335×（CI1.262–1.469）；YUVA enc1.406×（CI1.356–1.612）、dec1.710×（CI1.548–1.981）。完整集只有 e2e：`qoy_e2e/qn_pruned` I420 **5.705×/5.245×**、YUVA **4.497×/3.409×**（enc/dec，仅成本对照，格式/输出布局不同）。
- **预分配/公开 API**：整体无一致速度收益，多数CI跨1且方向不稳定（如RGBA qn_pruned enc prealloc/public 0.896×，YUVA qoy_e2e dec1.183×）；public与prealloc采用不同写入/分配/库入口，不是纯 allocator 对照。预分配API可能避免malloc/free，但本轮未单独量化。

### 2.4 与上游距离与项目级判断

完整集（qn_pruned public 为基准）：

| 上游 | 对比布局 | 速度倍率 enc/dec |
|---|---|---|
| QOI C | RGB | 4.341× / 2.924× |
| QOI C | RGBA | 4.067× / 3.106× |
| QOY e2e（QOY3/QOY4） | I420 / YUVA | 5.705× / 5.245×；4.497× / 3.409× |
| LZ4 Fast | RGBA / YUVA / RGB / I420 | 6.181×/13.573×；6.724×/21.769×；8.385×/22.218×；9.729×/19.883× |

- 完整集硬件指令/周期（public，qn_base→qn_pruned）：I420 enc 205.98→114.55 instr/B、103.09→64.06 cyc/B，dec 162.56→67.87、79.69→50.95；YUVA enc 111.30→60.17、61.61→32.40；RGBA enc 51.06→43.09、30.37→26.96；RGB enc 117.44→97.19、62.57→53.43。LZ4 I420 enc 9.78 instr/B、6.47 cyc/B（对应 qn_pruned 114.55/64.06），差距在指令数上同样成立。
- **结论**：宽读、CRC 表、Rice 展开、gap8 剪枝是真实有效的工程优化，完整集编码仍提升约 1.09–1.97×、解码 1.37–1.70×；但即使叠加后，四布局相对 QOI/QOY e2e/LZ4 仍有约 **2.9–22×** 差距，**未达到原计划“编码时间/指令数同时胜过 LZ4 Fast”的目标**。按用户第十四轮计划，若性能是硬门槛，下一阶段需要重新审视预测器竞争、组内选码与位打包的整体设计，而不是仅在当前结构上继续加 SIMD/CUDA；本轮按决定未做 SIMD/CUDA 或正式算法改动。建议工程实现保留 gap8 下界剪枝、统一缓冲与 QOY e2e 口径；完整集作为签收依据、分层集作为配对消融。

## 3. 全部 Alpha 失败项联合分析（BearSheet 与颜色/透明度）

### 3.1 失败集与总账

按实际完整流（合并候选 c514d01a… / 未改 third_party QOI/QOY）重算失败集 **16 项**：15 个 YUVA 0x15 失败项 + 1 个 RGBA 0x24 失败（r11a10）。15 YUVA 合计 438,203 B vs QOY4 390,514 B＝**+47,689 B**，其中 BearSheet r13n00 **33,103 B 占69.4%**，其余14项合计 +14,586 B；r11a10 的 RGBA 仅 **+37 B**（同项 YUVA 路径反而 −294 B 胜出）。16/16 实际字节/SHA/回环/QOY/QOI期望全部匹配。

### 3.2 BearSheet r13n00 精确对账（单位 B）

| 组成 | QNC2 实际/当量 | QOY 实际 | 差额 |
|---|---:|---:|---:|
| YUV（颜色块+RUN） | 193,157.25 | QOY4 colour+RUN 170,524；QOY3 有效载荷 170,458 | **+22,633.25**（对QOY3 +22,699.25） |
| A（显式 Alpha） | 68,890.25 | alpha chunk 58,412；QOY4−QOY3 边际 58,478 | **+10,478.25**（对边际 +10,412.25） |
| 头尾+补齐 | 13.50 | 22 | **−8.50** |
| **合计** | **262,061** | **228,958** | **+33,103** |

QOY4−QOY3＝58,478＝显式 alpha 58,412 + joint RUN 66；按 QOY3 有效载荷与 QOY4 colour/RUN 均可闭合。

### 3.3 机制与结论

- **隐藏 RGB 不是原因**：BearSheet 1,850,961 个 alpha=0 像素的隐藏 RGB 全为0、Y=16、459,952 个全透明色度样本 U=V=128，隐藏残差 0；丢弃隐藏颜色对 BearSheet 省 **0 B**。只有 r11a12 等少数项有少量隐藏颜色影响；r10u07 虽有 2,844,445 个白色隐藏像素但 Y 常量/色度中性，代价极小；legacy15 4 项为背景压平语料，round10/11/BearSheet 为 straight 直通，报告已修正分类。**保留透明隐藏 RGB**。
- **A0 平坦区信令主导局部差额**：按 32×2 tile 对齐 QOY4，A0 tile 增量 23,724.75 B（占 tile 差 33,111.50 的 **71.7%**）、A255 +3,240.07、MIXED +6,146.68；轮廓 tile 仅 6,544.67 B（19.8%），非轮廓 26,566.83（80.2%）。QOY4 RUN 覆盖 493,396/524,288＝**94.11%** 2×2 块（仅 30,892 colour chunks）；A0 区 QOY alpha 仅 102 B vs QNC2 A 8,654.48 B；MIXED 轮廓区 QNC2 A 57,231.91 vs QOY 58,160（QNC2 少 928.09 B）。QNC2 在 2,425/32,768 tile 更小（最好−53.73 B，最差+18.00 B）。
- **轮廓相关明显但 QOY 同样付费**：仅 9–15% 边界块贡献 Y/U/V/A 60–81% bits（YUV 边界块占11.13%却占63.82% bits；A 边界占9.08%却占80.58% bits），但 tile 总差额 80.2% 在非轮廓 tile。
- **上界是乐观预算，不是可回收实测**：BearSheet repeat(zero-RUN+tag0短重复)=38,564.875 B（24,604.125+13,960.75；zero-RUN 15,141 tokens、1–3块与65–256块 token 为0）>33,103 B；gap8 nz≤2 上界 35,990.625 B；control-only 79,507.375 B、sparse-result 202,671.625 B。均标 `THEORETICAL_UPPER_BOUND_NOT_MEASURED`，需要把信令降到近零才可能兑现。
- **决定**：本轮不改语法（不新增操作码，不动 §3.4/§5、RUN/COPY_UP/GH/gap8/容器），维持 800 行参考与工程分离。后续若要压 BearSheet，应在独立工程原型先验证更长跨块/跨行 RUN 或整块复制，再决定是否进入参考语法；不通过丢弃隐藏 RGB 或扩表解决。数据修正：原 `hidden_rgb.csv` 误写 boundary 字节图（22.5MB）已改为1,927B，大明细移 ignored（含哈希）；原 r10a*/r10u07 被标 old119 已纠正为 round10 straight。

## 4. 独立自然透明/角色素材补充（round14-newdata）

按预注册（上限 natural_cutout 8、角色4、材质4、每族≤1，按类别优先级与源 SHA 排序，冻结前不运行编码器），从 Wikimedia Commons 自由许可 PNG 获得 9 张落盘；按预注册 cap 选择源 SHA 前 8 项 **r14n00..r14n07**，全部为真实摄影透明抠图（水果/食物/植物/物件）。另 1 项合格因 cap 截断；Commons 上传端 429（Retry-After 600）导致 20 项下载未完成（含 8 个角色候选）；OpenGameArt 未直连；纹理类别命中均为数字插画/渲染/logo等不符合；本机新根 0。角色立绘/材质/本机新根均为 **0**（限流缺口，非判定不合格）。

| 实际完整码流（8项合计） | 上游 | 候选 | 节省 | 结果 |
|---|---:|---:|---:|---|
| QOI RGBA32 → RGBA 0x24 | 34,642,328 B | **30,057,193 B** | **4,585,135 B＝13.2356%** | 8胜/0平/0负 |
| QOY4 → YUVA 0x15 | 14,929,378 B | **13,168,203 B** | **1,761,175 B＝11.7967%** | 8胜/0平/0负 |
| QOY3（channels=3） | 14,498,448 B | — | — | 仅记录实际字节 |

- 来源与隔离：8个源SHA互异且不在历史禁配并集（1,690）及旧source集（125）；32个派生 raw（rgba32/i420/alpha/yuva420p）由源独立重算SHA/尺寸一致、跨项重复0；许可 CC BY-SA 4.0×3、CC BY-SA 3.0×2、CC BY-SA 3.0 it×1、CC BY 4.0×1、Public domain×1；2项二值/tRNS alpha，4张同摄影师不同食物照片（族敏感性已披露）。
- 隐藏RGB：8项合计20,720,861个alpha=0像素中20,685,573个RGB非零；源→rgba32.raw→解码RGBA24逐项SHA保持一致。
- 独立复核：verify14 239/239源/raw/隔离/码流/回环 + 13/13报告/汇总/哈希；用 c99ref14 独立重编 RGBA 8/8、YUVA 8/8 与CSV字节/SHA一致并回环；flags 36/21正确；QOI/QOY已落盘流仅核对大小/SHA完整性（未独立重编码）。小样本为预注册目的性样本，不是随机/总体留出，**不得外推自然透明总体或角色立绘**；8项实际全胜与BearSheet负项不矛盾，类别/来源不同。

## 5. 独立复核、未完成项与风险

- **独立复核**：c99ref14/规范/flags/负向/分配与旧646全量、八布局合成1088、派生新四覆盖均独立确认；spec缺陷由 verify14 发现、ref14 修正并复核；newdata 8项独立通过；perf14 最终审计：14套件/1300样本全 cpu6/hw_ok1、数据审计89/89、REPORT/claims 74/74（修正3处文本四舍五入/CI笔误，数据未变），**不冒充独立计时**。
- **残余缺口**：新四布局实际覆盖为素材派生646（非原生采集流，原生0）；八布局/两页规范的“小字号”为可打印性取舍；预分配/public对比混合了不同写入与分配路径，不能归因allocator；完整集Window B样本数低（RGB/I420 3、RGBA/YUVA 5），CI偏宽；按lead决定Window B未测full qn_common、未跑ref_rgb_full/ref_i420_full（Window C未做）、full qoy_core仅strat；硬件计数器未记time_enabled/time_running、未收branches/cache；无-O3/-march=native/-SIMD/CUDA/锁频；qn_copy799_orig在I420/YUVA decode偏低异常已披露，不作策略结论；本轮无独立重测计时。
- **工程/规范同步**：`stream13` 仍为第十三轮四布局/flags与旧RUN-only编码，未同步copy799 E、八布局或黄金SHA；C++14流式工程层集成留待下一轮。Alpha载荷未产品冻结；4:2:2/4:4:4无原生QOY同采样对照，仅按八布局自身验证；未做SIMD/CUDA/产品替换。
- **项目判断**：尺寸硬约束与copy799/八布局验证继续支持新格式价值；但标量工程优化后完整集仍较上游慢数倍，未达原计划LZ4 Fast时间/指令目标。按用户下一轮方向，应先评估现有语法整体设计（预测器竞争、组内选码、位打包），再决定是否投入SIMD/CUDA；本轮按决定仅测量与验证，不做算法改造。

## 6. 交付物、清理与暂存

主要交付：本报告、[c99ref14/REPORT.md](../research/qoi-next/c99ref14/REPORT.md)、[qnc2-spec14/QNC2-spec.pdf](../research/qoi-next/qnc2-spec14/QNC2-spec.pdf)、[perf14/REPORT.md](../research/qoi-next/perf14/REPORT.md)及结果、[round14-alpha/REPORT.md](../research/qoi-next/round14-alpha/REPORT.md)、[round14-newdata/REPORT.md](../research/qoi-next/round14-newdata/REPORT.md)、[round14-verify/REPORT.md](../research/qoi-next/round14-verify/REPORT.md)。

本轮临时构建/验证流/进度草稿/缓存清理；旧 review-rate13、旧 raw、既有 data 保留，新素材源文件/ignored清单与关键工具证据保留在 ignored build-alpha14 中以便复现与许可核对。大型原始图像、下载与编译物仅在 ignored `bin/`，不纳入版本控制。

**Git 状态**：未执行 `git commit`；本轮变更共 **315 个文件、100,696 insertions / 3 deletions** 已暂存，`unstaged=0`、`untracked=0`、`git diff --cached --check` 通过（exit 0）。建议手动提交：
```text
docs: add fourteenth-round eight-layout reference, scalar optimization baseline and alpha analysis
```

**口径提醒**：所有通过数/字节/SHA/吞吐/指令/周期/页数来自实际运行或读取；理论回收上界均明确标为上界而非实测；性能仅本机 WSL2 标量 -O2、单线程 pin CPU6，两静默窗口记录如上，不是生产/跨硬件保证；分层与完整集不可互相替代，不据此自动修改参考/工程/规范。