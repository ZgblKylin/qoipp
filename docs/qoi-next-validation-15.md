# QOI Next 第十五轮验证：CRC参考修订、性能硬门槛验收与性能驱动标准实验

本轮依据用户 `review-rate14` 与 `review-ablation14`，先修正第十四轮测试/报告错误并正式复核 **800 行只读拆分 CRC 参考候选 `c99ref15`**；随后首次把“追平并超过上游 QOI/QOY C”的硬门槛落成**测量前冻结的 39-suite 验收协议**并完成静默验收。按用户决定，硬门槛的吞吐/场景要求验收**工程实现**，正式参考单列用于 800 行/码流等价/对照；LZ4 Fast 仅独立记录作为远期目标，SIMD/CUDA 与正式操作码变更继续暂缓。本轮另并行完成等价标量工程上限、简单数据快速路径与位 I/O 消融、独立实验格式原型以及 BearSheet 重复结构原型。用户已暂存的 `research/qoi-next/bench-rounds/` 历史消融文件只读引用，本轮未修改。

子报告：[c99ref15](../research/qoi-next/c99ref15/REPORT.md) · [eng15](../research/qoi-next/eng15/REPORT.md) · [gate15](../research/qoi-next/gate15/REPORT.md) · [fastpath15](../research/qoi-next/fastpath15/REPORT.md) · [exp15](../research/qoi-next/exp15/REPORT.md) · [repeat15](../research/qoi-next/repeat15/REPORT.md) · [round15-verify](../research/qoi-next/round15-verify/REPORT.md)

## 0. 结论摘要

- **硬门槛首次验收判定 FAIL，且逐流尺寸硬约束也 FAIL**。39 suites（4 overall + 30 预固定内容类别 + 5 holdout）静默窗口 04:17:57–04:45:49（27.82 min、726 样本、CPU6、hw counters可用、n=3、0 CI 跨阈值无需复跑）全部测得。工程实现 `eng15` 整体吞吐 **0/8 通过**（R＝候选/上游：RGB 编/解0.3699/0.4959、RGBA 0.4108/0.4405、I420 0.3032/0.3450、YUVA 0.2802/0.5256），需再削减 **47.4–72.0%** 耗时；固定类别仅 **5/60**、holdout仅 **2/10** 达标；四个布局的 window/window_screenshot **16/16 FAIL**。正式参考 `ref15` 单列整体0/8（R 0.121–0.285）。两候选逐流尺寸各 **649/665 胜、16 败（+80,101 B/候选）**：RGBA r11a10 +37 B、YUVA full119 13项 +14,116 B、BearSheet I420 +32,845 B、BearSheet YUVA +33,103 B。Alpha全分辨率/隐藏颜色285/285、flags、参考800计行通过。
- **negative14 测试误报已修正并如实追溯**：用户指出的 `negative14.c:63` 对 `uint32_t` 右移超过位宽导致 UBSan exit=1 已独立复现。仅将测试辅助函数改为 `i<32` 守卫（正式799行头完全不变），原 exit=1 日志保留为 `negative14_sanitizer_initial_exit1.txt`；fresh 复跑 geom13 10,592/0、negative14 4,498/0、failalloc 346/0 **均实际 exit=0**，REPORT 已勘误；`run_all.sh` 遇非零即停，不会伪造全绿。
- **只读拆分 CRC 参考候选 `c99ref15` 通过复核**：`research/qoi-next/c99ref15/qoi_next.h` SHA-256 `18cbf01b…b295`，36,260 B，**800 counted / 850 physical**（项目 split 尾空串口径；wc -l 849），模块35/66/274/305/120，预算余0。由 c99ref14+review-ablation14/split.patch 生成，仅把按位 CRC 换为32项 `static const` 只读半字节表并简化容器写入（无 writable static/共享懒初始化）；wire/flags/语法与 spec14 完全相同。严格C99零告警、CRC对zlib 1,288/1,288（独立复核1,291/1,291）、固定29项29/29、YUVA119 119/119、旧四实际流 **646/646 逐字节相同并回放**、三套自测O2+SAN全部exit0、flags8与独立规范交叉896+12+15全过。`c99ref14` 保留为历史799基线，被 c99ref15 替代。
- **等价标量工程上限仍不够**：`eng15` 冻结头 SHA `c9612a5a…e721`（1362 counted/1418 physical，纯工程不纳800），对参考输出 **极全量逐字节等价**（strat101×9标签、old646、new4、bear、全部回环+交叉解码）。筛选计时相对当前 pruned 在 main 上编/解提升 RGB1.679/1.528×、RGBA2.219/2.494×、I4201.897/2.078×、YUVA1.204/1.382×；但相对上游仍仅约0.28–0.53×（gate最终），指令/B仍为上游约1.2–3.7×。**在不改语法的前提下，等价标量优化无法达到硬门槛。**
- **批量位 I/O 是主要工程杠杆，packed Rice 表单独无效**：独立2×2消融显示 I420 full 编码 `bitio` 1.738×（115.94→89.37 instr/B）、`exact`1.730×；解码 `bitio`1.792×（67.88→45.38 instr/B）、`exact`1.819×；`packed`单独编码1.098×但**指令不变**、解码同代码同指令的0.906×异常未复现（应属噪声），exact≈bitio。简单数据快速路径覆盖率真实但净收益仅数个百分点（RGB净为负、RGBA +1.4–4.2%、I420 +3.6–4.7%、YUVA +6.1–9.5%），不能单独弥补数倍差距；RGB/GW8重复组提前判定等已在 combined/eng15中产生收益，仍需改写块/位流设计。
- **独立实验格式 EX15 证明标准级重构有实质潜力**：独立 I420-only EX15（非QNC2）以16样本块+固定宽+escape/sparse+行复制/长零+SWAR批量位I/O，实际 i420_strat 25项流 **29,708,818 B**，比 QOY3 33,749,197 B 小11.97%、但仅24/25逐流严格小（hphoto01 +3,870 B），比 QNC2 combined 27,244,649 B 大9.04%。筛选吞吐约上游0.90倍（逐轮配对中位编/解0.827/0.915），但 **编码25.48、解码14.86 instr/B**，解码指令已低于 QOY3的17.00，cycles/B编码14.51 vs12.63、解码9.94 vs8.96；nosplit 编码吞吐可超过QOY3但字节仅14/25、解码仍0.947–0.974×。方向是减少模式估选成本、保留/加强小值熵编码，尚非最终标准。
- **BearSheet 重复结构仍不足以直接改标准**：单平面>256块长RUN真实集0命中（放宽计数反增15,141 B）；跨行零RUN模型省7,934.5 B（Δ的23.97%）；2D常量矩形模型省32,442.625 B（Δ的98.00%）但仍差660.375 B且需≤16.07 bit/region；实验QNRB实际流231,257 B（省30,804 B，Δ的93.06%）但仍比QOY4多2,299 B、需新flag/表且仅翻盘9/15失败项；多平面共享在零协调成本模型才可达33,932.25 B，计入Y+A表/单遍历史成本后U+V仅+324.875 B仍差335.5 B。0x15 tag空间已满、参考800余0，**不建议本轮加操作码/改规范**；保留全分辨率A与隐藏RGB。
- **工程判断**：用户设定的硬门槛仍未通过，且不是普通循环优化可弥合：I420/YUVA编码R仅0.28–0.35，需削减近半到七成耗时；逐流尺寸缺口也需语法层处理。等价标量优化已做到当前语法的高水平，下一步应把“批量位流+块表达/模式估选”的标准级重设计作为主方向，SIMD/CUDA仍暂缓以免掩盖格式与实现差异；LZ4 Fast仅远期。

## 1. 测试勘误与只读拆分 CRC 参考候选

| 项目 | 实测 |
|---|---|
| 原测试错误 | `c99ref14/results/negative14_sanitizer.txt` 原为 exit=1（运行时 shift exponent 32），与旧报告“均exit0”不符；原日志保留 [negative14_sanitizer_initial_exit1.txt](../research/qoi-next/c99ref14/results/negative14_sanitizer_initial_exit1.txt) |
| 修正 | c99ref14 tests/negative14.c 的 `bp` 增加 `i < 32 &&`；正式799行头SHA fb08f733…不变；c99ref14 REPORT 已勘误并说明被c99ref15替代 |
| 复核证据 | fresh O2+ASan/UBSan：geom13 **10,592/0**、negative14 **4,498/0**、failalloc **346/0**，三日志全部真实exit=0；c99ref15同三套亦exit=0 |
| c99ref15候选 | [qoi_next.h](../research/qoi-next/c99ref15/qoi_next.h) 36,260 B，SHA `18cbf01be6021396558c3ecb756147f65ef03cca50276882e0f1b57c9dbbc295`；**800 counted / 850 physical**（wc -l 849），模块35/66/274/305/120；预算800余0 |
| 差异 | 只读32项CRC半字节表（静态存储全const、ELF `.rodata` 128B、无共享写/懒初始化）；`qn_raw`移除、ULEB/头/CRC尾走 `qn_put/qn_grow` 预留；解码器/语法/flags/编码选择未改 |
| 正确性/回归 | 严格C99零警告（含额外-Wcast-qual）；CRC对zlib 1288/1288（verify15独立1,291/1,291）；固定29项与c99ref14逐字节29/29；YUVA119 119/119；旧四实际流646/646逐字节相同并双向回放；flags8相同；规范独立解码交叉896/896+12/12+15/15 errors=[] |
| 独立复核 | verify15独立确认只读表、CRC、675/675模式（固定29+旧四646）编码逐字节+回放、三套O2/SAN、报告19/19哈希；c99ref15 REPORT记录；历史c99ref14仍保留 |

**口径**：physical 850沿用项目现行 `split('\n')` 含尾空串口径（wc -l 849、Python splitlines 849）；counted 800 是硬预算口径，不因physical/WC差异改变。wire与 `qnc2-spec14` 完全一致，本轮未改规范/PDF（无新增语义），只读CRC为参考实现性能修复。

## 2. 等价标量工程上限（eng15）与主要成本归因

`eng15/qoi_next.h` 是独立工程候选（不纳800预算）：以 review-rate14/combined 1207计行为起点，加入 c99ref15 容器写入、256项只读CRC表（工程侧而非32项参考表）、YUV定宽块内批量位解包、up==cur零块快速路径、RGB/GW8下界判定跳过qn_code（保留状态更新与平手规则）、GW8一次位写/批量读、常量行8B扫描等。**冻结头 SHA `c9612a5a612ce68060e02a6bb4fe038a0e52eb3f5f05020f6fb4485f9c75e721`，64,554 B，1362 counted / 1418 physical**（wc -l 1417）；冻结后不再改。

- **等价性**：strat 101项×9个QN标签（ref/ref15/pruned/packed/bitio/exact/color/combined/eng）、old四full646/646、new4 3布局×4、Bear 3布局×1，编码流全部与 c99ref14/ref15 **逐字节相同**，own+cross解码回环全部通过；`r8win00` 单独通过；C测试10,592/4,498/347 O2+ASan/UBSan全exit0。**中间快照曾检出r8win00解码状态错位**（GW8批量解码漏逐像素qn_note，gate15拦截；最终头修复并全量复验，旧快照51e69959/c3bd83fc已废弃）。
- **筛选计时（非静默/非验收，CPU10、main5轮/strat3轮、public）**：相对当前 pruned main 编/解：RGB1.679/1.528×、RGBA2.219/2.494×、I4201.897/2.078×、YUVA1.204/1.382×；相对上游 main R：RGB0.398/0.546、RGBA0.745/0.735、I4200.337/0.432、YUVA0.625/1.548（YUVA解码与strat 0.577方向不一致，非验收）。指令/B仍为上游约1.2–3.7×：RGB 46.4/24.9 vs16.8/10.8、RGBA9.56/4.60 vs8.19/4.08、I42067.5/28.7 vs18.3/15.8、YUVA20.5/5.48 vs11.4/8.12。最终吞吐以 gate15 静默窗口为准。
- **位 I/O vs packed Rice 表**（fastpath15独立筛选）：I420 full编码 `bitio` 57.9→100.6 MB/s（1.738×）、instr/B115.94→89.37；`exact`1.730×、`packed`1.098×但instr仍115.97；full解码 `bitio`1.792×（67.88→45.38 instr/B）、`exact`1.819×。strat中packed仅~1.05×、review小集0.906×未复现（同代码同指令的解码0.936×应属噪声）。**结论：块内批量位I/O是唯一实质指令削减；packed Rice表单独不削减指令、收益不稳，不单独采用；exact≈bitio。**
- **逻辑删除机制的诊断**（review-rate14，非本轮重测）：固定宽LEFT/UP去Rice/tag14后I420分层25项仍只有上游0.450/0.418×且逐流严格胜由25降13；只保留LEFT仅0.765/0.477×且3/25，hphoto01由73,747B对上游74,142B变为100,295/129,943B。**全局删除现有压缩机制不能达性能门且破坏尺寸门，不建议。**

## 3. 性能硬门槛最终验收（gate15）

**协议（测量前冻结）**：[PREREGISTRATION.md](../research/qoi-next/gate15/PREREGISTRATION.md) SHA `fdcdd299…89bf`，JSON `0d410190…f9b`（冻结03:39:57，早于计时；frozen_manifest 44文件）。39 suites＝4 overall + 30固定内容类别 + 5 holdout；类别按条目ID完全划分，window等小占比类别单独判定（RGB window 3/59=1.12%、I420 window 20/320=1.86%、RGBA/YUVA window_screenshot各1/1.16–1.23%）。同suite同轮配对，R＝候选/上游raw MB/s中位数、10,000次bootstrap 95% CI；n=3，CI跨阈值+5复跑（本轮无）。RGB/RGBA对照原版QOI C；I420对照QOY3 C e2e、YUVA对照QOY4 C e2e（布局转换在计时调用内）；public整图API，CPU6单线程，`-O2`无SIMD；LZ4仅4个overall同轮附记、不参与pass/fail。吞吐/单场景门槛主体为工程实现；预注册因历史冻结同时计算两候选，报告保留ref15单列并注明政策口径。

**A. 整体吞吐（GA静默窗口，726样本，全部cpu6/hw_ok1，0跨阈值复跑）**：

| 候选 | 布局 | 编码 R / MB/s（候选/上游） | 解码 R / MB/s | 追平所需耗时削减（编/解） | 判定 |
|---|---|---|---|---|---|
| eng15 | RGB24 | 0.3699 /130.13 vs351.79 | 0.4959 /221.24 vs446.10 | 63.01% /50.41% | FAIL |
| eng15 | RGBA32 | 0.4108 /267.14 vs650.28 | 0.4405 /426.14 vs962.37 | 58.92% /55.95% | FAIL |
| eng15 | I420 | 0.3032 /121.76 vs396.36 | 0.3450 /169.63 vs496.39 | 69.68% /65.50% | FAIL |
| eng15 | YUVA420P | 0.2802 /195.47 vs681.38 | 0.5256 /382.80 vs742.45 | 71.98% /47.44% | FAIL |
| ref15 | RGB24 | 0.2133 /75.05 vs351.79 | 0.2542 /107.10 vs446.10 | 78.67% /74.58% | FAIL |
| ref15 | RGBA32 | 0.2529 /164.44 vs650.28 | 0.2699 /248.51 vs962.37 | 74.71% /73.01% | FAIL |
| ref15 | I420 | 0.1306 /51.47 vs396.36 | 0.1645 /81.43 vs496.39 | 86.94% /83.55% | FAIL |
| ref15 | YUVA420P | 0.1214 /82.23 vs681.38 | 0.2849 /201.34 vs742.45 | 87.86% /71.51% | FAIL |

- 所有整体单元R与95% CI均<1（eng15最高0.5256）；相对perf14的qn_pruned有提升（如I420编码0.175→0.303、RGBA编码0.246→0.411），但距严格>1还差1.9–3.6倍吞吐。**整体 0/8（eng15）与0/8（ref15）PASS，硬件门槛 FAIL。**

**B. 固定内容类别（30类×2操作×2候选=120单元）**：eng15 **5 PASS /55 FAIL**；ref15 **2 PASS/58 FAIL**。全部4布局的window/window_screenshot共 **16/16 FAIL**：eng15 RGB window编/解0.400/0.574、I420 window0.405/0.532、RGBA window_screenshot0.323/0.411、YUVA window_screenshot0.311/0.353；ref15更低（0.113–0.276）。eng15达标的仅5个单元：RGBA ui_system编1.579/解1.787、YUVA ui_system编1.196/解4.495、YUVA icon_illustration解1.645；ref15仅YUVA ui_system解2.849、YUVA icon_illustration解1.064。靠近阈值但未过：eng15 RGBA icon_illustration编0.870/解0.785；无CI跨0.95。**预固定小类未掩盖回退，window类均FAIL。**

**C. 固定holdout（newdata14两布局+3布局BearSheet；10单元/候选）**：eng15 **2 PASS/8 FAIL**（仅BearSheet I420解1.129、YUVA解1.089）；ref15 **0 PASS/10 FAIL**。newdata14自然抠图两候选全部FAIL（eng15 R 0.352–0.577，ref15 0.119–0.270）；BearSheet RGBA eng15解码0.938仍低于0.95，I420/YUVA编码也FAIL。

**D. 逐流尺寸硬约束（verify实测）**：两候选各665条目审计（含newdata14/BearSheet holdout），**649严格小、16失败**，流逐字节相同（ref=eng），每候选合计+80,101 B：RGBA r11a10 +37 B；YUVA full119 13项 +14,116 B（r10a31/33/37/41/42/44/52/54、r10u07、real_icon_family/ignore/ribbon、syn_icon_antialiased）；BearSheet I420 +32,845 B；BearSheet YUVA +33,103 B。通过部分：RGB59/59、I420320/320、RGBA147/148+newdata14 8/8+Bear RGBA胜、YUVA106/119+newdata14 8/8。另披露r11a12 YUVA +470 B（不属固定gate集）。**逐流尺寸硬门槛 FAIL**，与实现无关，属当前比特流缺口。

**E. 其他约束/记录**：Alpha **285/285通过**（RGBA157、YUVA128；raw结构/完整回环/隐藏像素统计，alpha-zero119,900,456、隐藏非零RGB/Y96,335,486、chroma14,775,532；flags0x24/0x15）；ref15 800 counted通过、eng15 1362不纳预算；verify rows1,995、ref/eng own roundtrip各665/665、ref=eng流665条0差异、上游anchors精确、raw audit 665/1311行0失败。**LZ4 Fast仅远期记录**：LZ4/eng15编/解倍率 RGB5.943/12.906、RGBA3.573/11.009、I4205.889/18.301、YUVA6.206/12.094；LZ4/上游1.478–6.773×；不参与pass/fail。

**窗口与独立复核**：04:17:57–04:45:49，39 suites串行、elapsed合计1,669.1s（27.82min），726样本；quiet BEFORE 04:17:56 loadavg1.07、AFTER04:45:46 1.00；suite边界loadavg1.00–1.25、CPU无外来重任务；exp15短筛04:17:31–04:17:46在GA before前10秒结束，无重叠。verify15独立复算39 CSV/156吞吐cells、bootstrap CI、size/alpha/行数/LZ4，**0问题、missing=0、RERUN=0、recomputed FAIL**；仅3处报告文字计数被gate15修正（44文件、category PASS计数、loadavg范围），数据/预注册/manifest未动。

## 4. 简单数据快速路径与位流粒度分析

**fastpath15 覆盖率/成本（旧四布局 full/strat，规则核对0不一致）**：

- RGB：repeat组17.97%/30.68%，only-up2.19%/4.47%，qn_code上界仅省1.09%/2.47%；RGBA：repeat53.30%/72.79%，up-only2.72%/3.48%，qn_code省2.71%/7.64%；I420：完整零残差块20.18%/21.26%、uu0 7.32%/10.24%、C4低宽可确定34.3%/31.9% plan调用；YUVA：常量行17.77%/25.01%、零块51.81%/56.82%、uu0 9.77%/16.56%、C4 43.5%/58.5%。规则核对覆盖204.5M+ plan调用，0不一致；含8192宽/256边界合成边界与sanitizer全过。
- **预算（perf14 pruned full总指令为分母，扣除实测检测成本后净上界）**：RGB **−1.03～−0.36%（为负，glibc memcmp检测开销过大）**；RGBA +1.40～+4.24%；I420 +3.56～+4.66%；YUVA +6.08～+9.49%。**简单路径只能贡献几个百分点，远不足以补2–4×缺口；RGB需先改字比较/检测方式。**
- 原型 fpyuv/fpyuv_c4 叠加 exact：I420 strat编码 +5.4%/+6.7%（合计+12.4%）、YUVA +15.3%/+17.2%（合计+35.1%），解码不变，流逐字节等价+ASan通过；仅保留为可复用原型，未并入冻结eng15。
- **位流粒度结论**：按组批量位 I/O 已在 I420 full带来1.738/1.792×（编/解）且instr/B降22.9%/33.1%；packed Rice表无指令削减且不稳定（不单独采用）。普通残差/异常分离在EX15中显示字节收益但编码额外+5.13 instr/B（+25%），需精简模式估选；更大块/更强小值熵编码是下一步，而非继续堆小优化。

## 5. 独立实验格式 EX15（I420-only，非QNC2）

[exp15/REPORT.md](../research/qoi-next/exp15/REPORT.md) 的EX15是独立I420-only私有格式（magic/头/CRC、16样本块、固定宽1..8、escape k=2..6、sparse16位、零run/长零、行copy-up/常量行；SWAR ZigZag/前缀和/gather/unpack批量位I/O、256项CRC表；编译开关EX15_SPLIT/ROWFAST/LONGZERO）。合成192例+实流i420_strat 25项 O2与ASan/UBSan全回环通过（verify_final 8label×25项failures=[]）。

| 版本（i420_strat 25项，raw95,595,682 B） | 完整流字节 | 逐流严格<QOY3 | 相对QOY3 |
|---|---:|---:|---:|
| QOY3 e2e | 33,749,197 | — | — |
| QNC2 eng/combined（参考） | 27,244,649 | 25/25 | −19.27% |
| **EX15** | **29,708,818** | **24/25** | **−11.97%** |
| EX15 nosplit | 31,036,278 | 14/25 | −8.04% |
| EX15 norow | 29,725,827 | 24/25 | −11.92% |
| EX15 nolong | 30,124,901 | 20/25 | −10.74% |
| EX15 plain | 31,666,515 | 10/25 | −6.17% |

- 唯一逐流失败hphoto01：EX15 78,012 vs QOY3 74,142（+3,870 B，+5.22%）；QNC2 combined为73,747。相对QNC2 combined，EX15仍大9.04%，但接近QOY吞吐与码流。
- 筛选计时（非独占/非最终，CPU9短窗，3轮×60ms；verify15注明中位数之比与逐轮配对中位两种口径）：EX15吞吐289.20/423.35 MB/s vs QOY3 320.77/467.77（中位比0.902/0.905；配对中位0.827/0.915）；nosplit356.48/442.88 vs QOY（1.111/0.947；配对1.118/0.974；仅编码过上游、解码未过且字节14/25）；相对qn_pruned约2.7–2.9×（中位比）/4.5–5.1×（小集pruned历史）。**均未达严格>上游；非gate验收**。
- 指令/周期（v9clean筛选，hw_ok）：EX15编/解 **25.48/14.86 instr/B、14.51/9.94 cyc/B**；nosplit20.35/14.27、11.73/9.40；qn_combined84.46/43.66、38.52/27.87；QOY3 **19.33/17.00、12.63/8.96**。解码指令已少于QOY3，但cycles/B仍高、吞吐略低；编码尚差约32%。结构收益：批量位I/O+SWAR+固定宽使指令降约3.3/2.9×；escape/sparse省1,327,460 B、逐流14→24但编码+5.13 instr/B（+25%）；rowfast节省17,009 B；长零省416,083 B。**独立格式证明“批量位流+固定宽/异常分离+简单模式”能把I420从QNC2当前约3×指令差压到接近/局部低于上游指令，但字节逐流与编码估选成本仍需标准级改进。**

## 6. BearSheet 与 Alpha 重复结构验证（repeat15）

接续round14-alpha（BearSheet Δ33,103 B；repeat乐观上界38,564.875 B需兑现约85.8%）：

| 方案 | 实际/模型结果 | 判断 |
|---|---|---|
| S1 单平面更长块级RUN（>256块） | 真实集最大zero count 56（BearSheet）/67（任意项），16失败项**0 token >256、0 B节省**；16-bit计数放宽反增15,141 B | 无效 |
| S2a 单平面跨行零RUN carry | 模型省 **7,934.5 B**（Δ23.97%；15失败项合计11,548.875 B）；需新carry/行首语法 | 有收益但不足 |
| S2b 2D常量矩形RUN（行向token模型） | 省 **32,442.625 B**（Δ98.00%、上界84.12%），仍多660.375 B；需≤16.07 bit/region vs模型18.29；lean 3-bit escape省33,060.125 B仍差42.875 B | 接近但仍失败、需新结构 |
| 实际QNRB原型（新magic+显式区域表，非QNC2） | 16/16回环；BearSheet **231,257 B**，省30,804 B（Δ93.06%），仍比QOY4多2,299 B；表7,093.75 B（23.79 bit/region） | 原型不足以过尺寸门 |
| S3 多平面共享区域描述 | 全共享模型+1,489.625 B（Y+A1,127.375、U+V324.875、其余37.375）；总33,932.25 B=Δ102.51%仅在零协调成本模型；Y+A显式表净−121.125 B；U+V-only +324.875仍差335.5 B；无Y+A组合后约差298–329 B | 单遍/固定历史/表成本抵消，不建议 |

- 对15个YUVA失败项泛化：S2b模型与QNRB各自翻盘9/15，剩6项（real_icon_family、r10a37/41/44/52、BearSheet）；聚合QNRB省46,681 B仍小于总Δ47,689 B，逐流严格仍失败。S2b+全S3模型翻盘10/15仍5项失败。
- 所有实验保留全分辨率A与隐藏RGB（16/16实际流回环，无默认透明假设）；0x15的tag=15码空间已满，新方案需新profile/flag与规范，且参考800行已无余量（c99ref15 800 counted），**本轮无依据增加正式操作码/语法**。

## 7. 独立复核、限制与项目判断

- **独立复核**：verify15确认negative14复现与修正、c99ref15 800/只读CRC/675模式等价/三套sanitizer/报告哈希；eng15 706/706字节回环、三套C测试、PROVENANCE13插件+变体哈希、v2→final仅const一行且.so相同；gate15 39 raw CSV/156 cells/CI独立复算0问题、verdict FAIL、0 RERUN；fastpath15预注册/扫描器复跑525/525字段、62等价行、消融数字复算；exp15 192+25实际流独立重跑与字节/SHA/限制；repeat15 16流重建/parser/独立S2b重实现/QNRB回放。gate文档3处文字计数已修；exp15/fastpath15口径小注已由owner修正。
- **正式代码/规范边界**：c99ref15为只读CRC 800行参考候选（线格式与spec14相同，零余量）；eng15超800仅工程；EX15/QNRB为私有实验格式，不是QNC2、无正式操作码；未改正式规范/PDF、未改stream13工程层（仍需同步八布局/copy799/CRC/流式）。用户已staged bench-rounds保持未动。
- **限制**：仅WSL2 i9-9900K标量-O2、public整图API、CPU6、单线程、n=3（gate），无锁频/无SIMD/CUDA/无跨平台；类别/holdout小样本仅本轮结论；完整集sanitizer未跑；EX15仅I420 strat25项，筛选吞吐非最终，hphoto01字节失败；repeat模型/QNRB非完整标准实现；fastpath部分开销模型基于实测检测微基准；gate预注册两候选都判而政策吞吐门槛主体为工程实现（已分列，整体FAIL不受影响）；下一轮可把applies_to修订为engineering-only。
- **建议/项目判断**：当前语法在等价标量优化下的上限仍只有上游整体约0.28–0.53×，需再削减47–72%耗时且逐流尺寸有16失败（+80,101 B）；简单路径/位I/O单独不足。硬门槛明确否决了“维持现有块表达、继续微优化即可达标”的路径。建议下一轮以标准级重构为主：以EX15证明的批量位I/O+SWAR+固定宽/escape-sparse为线索，重点降低I420/YUVA模式估选成本、探索更大块/更强小值熵编码，同时保持逐流尺寸与Alpha约束；保留QNC2/c99ref15作为稳定对照；LZ4远期、SIMD/CUDA暂缓，待格式结构确定后再评估。

## 8. 交付物、清理与暂存

主要交付：本报告、[c99ref15/REPORT.md](../research/qoi-next/c99ref15/REPORT.md)、[gate15/REPORT.md](../research/qoi-next/gate15/REPORT.md)、[eng15/REPORT.md](../research/qoi-next/eng15/REPORT.md)、[fastpath15/REPORT.md](../research/qoi-next/fastpath15/REPORT.md)、[exp15/REPORT.md](../research/qoi-next/exp15/REPORT.md)、[repeat15/REPORT.md](../research/qoi-next/repeat15/REPORT.md)、[round15-verify/REPORT.md](../research/qoi-next/round15-verify/REPORT.md)。

清理本轮临时构建/验证流/缓存；保留 review-rate14、review-ablation14、旧raw/data、本轮实验关键小结果与必要ignored证据。大型原始流/构建物仅在 ignored `bin/`，不纳入版本控制。

**Git 状态**：未执行 `git commit`；暂存区共 **578 个文件、90,658 insertions / 9 deletions**（含用户预先暂存、本轮未修改的 `bench-rounds` 200 个文件），`unstaged=0`、`untracked=0`、`git diff --cached --check` 通过（exit 0）。建议手动提交：
```text
docs: add fifteenth-round CRC reference, hard performance gate and standard-design experiments
```

**口径提醒**：所有通过数/字节/SHA/吞吐/指令/周期/页数来自实际运行或读取；gate 为预注册静默窗口最终验收，其余筛选计时明确标注非验收；理论/模型上界与实测严格分开；性能仅本机 WSL2 标量 -O2 public API，不是生产/跨平台保证。