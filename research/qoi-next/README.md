# QOI Next 调研与评估证据索引

本目录是 [qoi-next-plan.md](../../qoi-next-plan.md) 方向的调研与方案评估证据。第一轮综合结论见 [docs/qoi-next-evaluation.md](../../docs/qoi-next-evaluation.md)，第二轮验证与 CUDA 适配见 [docs/qoi-next-validation-2.md](../../docs/qoi-next-validation-2.md)，第三轮验证见 [docs/qoi-next-validation-3.md](../../docs/qoi-next-validation-3.md)，第四轮验证见 [docs/qoi-next-validation-4.md](../../docs/qoi-next-validation-4.md)，第五轮验证见 [docs/qoi-next-validation-5.md](../../docs/qoi-next-validation-5.md)，第六轮验证见 [docs/qoi-next-validation-6.md](../../docs/qoi-next-validation-6.md)，第七轮压缩率专项见 [docs/qoi-next-validation-7.md](../../docs/qoi-next-validation-7.md)，第八轮四模式/LEFT-UP 实测见 [docs/qoi-next-validation-8.md](../../docs/qoi-next-validation-8.md)，第九轮 I420 三开关/alpha/复杂度收敛见 [docs/qoi-next-validation-9.md](../../docs/qoi-next-validation-9.md)，第十轮统一flags7/RGBA17bit/QNC2/固定内存见 [docs/qoi-next-validation-10.md](../../docs/qoi-next-validation-10.md)，第十一轮第二颜色表/四平面gap8/相等前缀暂存见 [docs/qoi-next-validation-11.md](../../docs/qoi-next-validation-11.md)，第十二轮798行C99吸收/Alpha失败诊断/C++14固定历史见 [docs/qoi-next-validation-12.md](../../docs/qoi-next-validation-12.md)。第十三轮规范与flags修复/799行短RUN策略/标量性能基线见 [docs/qoi-next-validation-13.md](../../docs/qoi-next-validation-13.md)。第十四轮八布局799参考候选/标量工程优化与Alpha联合诊断见 [docs/qoi-next-validation-14.md](../../docs/qoi-next-validation-14.md)。第十五轮CRC参考修订/性能硬门槛验收与标准级实验见 [docs/qoi-next-validation-15.md](../../docs/qoi-next-validation-15.md)。

**下一轮入口**　[第三至第五轮审阅意见](../../docs/qoi-next-validation-5.md#6-第三至第五轮审阅意见)汇总已验证的结果和待验证的假设。[第六轮验证计划](PLAN.md#第六轮验证)要求保留全分辨率 alpha，统一码流标志，集成编解码路径，并用原版 QOY 的四通道路径对照 YUVA420P。

**硬性约束（2026-12-26）**　用户明确：候选完整码流尺寸必须严格小于上游 QOI/QOY；否则引入新块格式只为性能不成立，不如继续在上游方案上深挖（如 SIMD）。第六轮真实集 **0/196** 条流更小（**196/196 全部更大**），当前未通过；后续从[第七轮重点：码流尺寸硬约束](PLAN.md#第七轮重点码流尺寸硬约束)开始，先回到压缩率验证，暂停纯性能扩张。 **第七轮 W8/GW8 完整码流实测**：W8 133/196、GW8 157/196 严格更小（总字节 −1.56%/−8.25%）；车载 I420 70/70、照片 RGB24 GW8 16/16 全胜，但全局硬约束仍未通过（留出集 GW8 74/130）。详见[第七轮报告](../../docs/qoi-next-validation-7.md)。详见[第六轮报告 §0/§7](../../docs/qoi-next-validation-6.md#0-用户复核后的硬性约束2026-12-26)。 **第八轮实测**：RGB 四模式 `maskUp` 完整码流 **105/105** 严格小于 QOI（−14.9355%），新留出 **59/59**（−16.2063%）；YUV LEFT/UP 完整码流主集 **169/175**（−20.5032%，仍 6 条失败）、新留出 **59/59**（−18.6675%）。两套均恢复严格单遍、20B头+12B尾32B固定开销，实际字节与估算逐项一致（YUV使用随宽度有界行缓冲；固定内存限制见第九轮修正）。**已测 RGB24 全部流通过；I420 全局全流硬约束仍未完全通过**，详见[第八轮报告](../../docs/qoi-next-validation-8.md)。 **第九轮实测**：I420 三项开关（短尾GH、标签14截断Rice、整行COPY）全部实际码流 **306/306** 严格小于 QOY，最终600,720,356 vs759,204,270 B（−20.8750%），相对旧候选26条略大仍全胜QOY；RGBA32实际30,924,155 vs QOI41,229,854 B（−25.00%，38/45胜），YUVA14,958,975 vs QOY4 19,733,097 B（−24.19%，仅16/45胜）。**I420已测306/306与补充14/14视频过尺寸门；alpha逐流未过，C99 923行超800预算123行、YUV仍非固定内存**，性能工程暂缓。详见[第九轮报告](../../docs/qoi-next-validation-9.md)。 **第十轮实测**：I420正式收口flags7，主集306/306与视频14/14保持全胜，按实际载荷长度与QNC2头尾换算600,714,542 B（−20.8758%，C99实编抽样31/306+视频14/14）。RGBA17bit旧45回归实际30,727,781 B、45/45胜QOI；YUVA四平面flags7旧45实际14,344,293 B、34/45胜，QNC2 ROW RUN14,340,714 B、38/45胜并把两纯色样本降到26 B过≤33B门。但全新74项透明素材上RGBA主组仅36/61胜，YUVA ROW RUN主组10/61胜且总增2.95%，**旧45全胜不外推为alpha泛化通过**。固定64KiB历史原型可行但严格单遍另有67,584B排序暂存；C99正式整图核心795计行（含QNC2/ROW RUN）≤800，未集成流式/固定历史。详见[第十轮报告](../../docs/qoi-next-validation-10.md)。 **第十一轮实测**：QNC2外壳稳定、I420保持flags7；RGBA新增第二颜色表实际64/256/1024槽三配置均**119/119胜QOI**，推荐256槽/12bit总38,428,022 B、主组7,640,489 B（对QOI省21.10%），取消17bit消融118/119证互补。YUVA四平面gap8实际 **106/119胜**、总21,851,087 B（−20.72%），主组由+2.95%转为省150,878 B；13失败保留。相等前缀延迟提交encoder实测stage峰值4,607 B（容量4,608），含当前组/位状态4,635 B≈4.526KiB，总内存仍需另列历史/输出/对象。完整正式C99候选**873行>800超73**（第二表+17、gap8+62；正确减法只−1），固定历史接口未集成未计。新增25项颜色基数诊断样本均软件/开源图形，RGBA23/25、YUVA24/25正向但非自然/随机留出，不外推普遍胜。详见[第十一轮报告](../../docs/qoi-next-validation-11.md)。 **第十二轮实测**：用户798行C99简化版经独立差分/负向/全量实际流验证与873语义等价且798/800；全量RGB59、RGBA119、YUVA119、新25×2、I420306、视频14通过。Alpha逐块诊断：RGBA两失败中词替换反而省1,508/158bit，但RUN/MASK分组超2,261/1,015bit；YUVA r11a12为A平面对QOY alpha chunk超出404.75B（净差86.1%），不足以支持二值A专码。新找到4项Qt随附真实自然抠图/天文透明贴图小样本，RGBA4/4省37.88%、YUVA4/4省21.21%，样本小不可外推。C++14工程原型stream12有界暂存encoder/单行原位decoder/显式workspace/流式tentative-commit已实跑（unit2594/0；YUVA119全、I420320编码与整块解码、全chunk子集30；核心new0）。QNC2两页规范A4两页并修正旧FORMAT三处文字勘误；仍缺独立立绘和4:4:4/4:2:2。详见[第十二轮报告](../../docs/qoi-next-validation-12.md)。 **第十三轮实测**：采用798为当前四布局正式C99基线，QNC2外壳稳定、Alpha载荷仍候选不冻结。两页规范吸收审阅修正，成品PDF SHA 5833859e…6bec、A4两页，三处截断公式/头长L/RUN组末left/完整最小流均成品验证。stream13正式flags 256枚举差异0（0x01/0x15解析、0x00/0x24 UNSUPPORTED、其余252 FLAGS），旧0x05/0x0D仅独立对照二进制；补齐独立RGB/RGBA流式与I420全量320（9chunk×2+负向7363/0）。copy799只改编码策略/无新opcode、799/800行：144项省132,268B（137小7平0大，对QOI 143/144胜），新4单列省995B；原798解码148/148回raw，25,023边界/1,519负向/ASan与独立oracle通过；§3.4仅草案未入正式规范。perf13静默标量基线（CPU6，24runs/1304样本，本机WSL2 i9-9900K -O2）：798无普遍回退，仅RGB编码潜在约10%差异待复核；gap8完整0x15比无估长0x0D编码慢17.5%（仅估长−12.0%）；第二表/REF17主集无可分辨额外成本；copy799整策略点中位−2.4%吞吐但CI跨1、额外比较探针无可测代价；798约为QOI3.3–4.6×、QOY2.2–9.2×、LZ4 Fast8.5–51.7×更慢（同raw吞吐，非压缩率/生产保证）。新增1项角色多姿势图集BearSheet（character_sheet，非单幅立绘）：RGBA14.5971%胜、YUVA14.4581%负；单幅立绘/自然人物场景/一般材质仍0。4:2:2/4:4:4原型自然803超800、表驱动799余1，未改预算/未合入规范；建议用户决定是否未来给8-profile小幅预算余量。详见[第十三轮报告](../../docs/qoi-next-validation-13.md)。 **第十四轮实测**：用户决定正式采纳copy799 E、维持800行参考预算，参考/工程实现分开管理。`c99ref14`为八布局正式参考候选（799 counted/848 physical，模块35/62/274/305/123，SHA fb08f733…；与review13 proto去注释代码行相同）：旧四布局实际流646/646（RGB59/RGBA148/I420306/video14/YUVA119）、素材派生新四646/646（非原生实拍，原生0）、geom10592/0、负向/策略/API4498/0（decode flags775/Rice q,u>255/95 crafted）、failalloc346/0，ASan/UBSan三套过；flags精确接受8值，旧四拒绝新四；Alpha未冻结。`qnc2-spec14`两页规范写入八profile/copy799 §3.4，修正verify14发现的§6例流缺00后重建，PDF ce2e0cd9…(873194B,A4两页)，11/11表内hex+15/15示例+460/460 code span+三抽取器公式过；小字号6.35/5.72pt为两页取舍。`perf14`两静默窗口14套件1300样本全CPU6/hw_ok1：工程qn_pruned/qn_base public配对提升分层enc/dec RGB1.167/1.654、RGBA1.152/1.394、I4201.512/1.565、YUVA1.902/1.669×；完整集RGB1.152/1.698、I4201.710/1.554、YUVA1.966/1.407、RGBA1.090(CI跨1)/1.371×；gap8下界剪枝对分层YUVA编码1.409×（CI1.286–1.446,7/7），完整集YUVA nogap/pruned=1.089×（CI含1）而gap8相对nogap省473912B=2.122786%（main7=4.700617%）、skips75.567%；copy799 RGBA full144省132268B(0.339766%)、full148 133263B、main7 4078B；full RGBA copy/798 enc1.002×、merged/798 enc1.016/dec1.030×；merged/798 decode I420strat1.282×、YUVAstrat1.325×、YUVAfull1.344×，但I420strat enc0.973×、YUVAfull enc0.937×点估计风险。QOY I420=QOY3/YUVA=QOY4已核实；core/e2e布局转换代价I420 enc1.162/dec1.335×、YUVA1.406/1.710×；完整集e2e/qn_pruned I420 5.705/5.245×、YUVA4.497/3.409×；完整集仍较QOI RGB/RGBA2.924–4.341×、LZ4 6.181–9.729×enc/13.573–22.218×dec，未达LZ4时间/指令目标（I420full pruned enc114.55instr/B vs LZ4 9.78）。预分配/public无一致速度收益。`round14-alpha`：16失败=15YUVA+1RGBA；BearSheet Δ33103B=YUV+22633.25+A+10478.25−8.50，隐藏RGB为0/残差0，A0平坦区信令占tile差额71.7%，QOY 2×2 RUN覆盖94.11%；repeat乐观上界38564.875B>Δ但NOT_MEASURED，本轮不改语法/保留隐藏RGB并修正hidden_rgb与大明细。`round14-newdata`：8项Commons自然摄影抠图（cap8、CC BY-SA/CC BY/PD、2二值alpha、4同摄影师披露）：RGBA8/8省13.2356%、YUVA8/8省11.7967%、QOY3仅字节；角色0（429限流20项含8角色未下载）、材质/本机新根0；独立239/239+13/13过。`round14-verify`独立确认参考/规范/flags/负向/派生覆盖与newdata，并审计perf14数据89/89/claims74/74（非独立计时）；stream13工程层未同步八布局/copy799，新四无原生采集流，SIMD/CUDA/产品集成暂缓。详见[第十四轮报告](../../docs/qoi-next-validation-14.md)。 **第十五轮实测**：先修正negative14测试bp移位bug（原SAN exit=1日志保留，修后geom10592/negative4498/failalloc346均真实exit0）并勘误报告；只读拆分CRC参考候选c99ref15（800 counted/850 physical，SHA18cbf01b…，CRC表32项const只读/无共享写）通过CRC1288、固定29/YUVA119/旧四646流逐字节、O2+SAN三套与独立复核；c99ref14历史基线被替代，wire与spec14不变。CPU硬门槛首次冻结验收（gate15：39 suites=4 overall+30固定类别+5 holdout，measurement-before-registration PREREG md fdcdd299…/json0d410190…；GA静默窗口04:17:57–04:45:49、27.82min、726样本CPU6/hw_ok1/n=3、0复跑）：**FAIL**。工程eng15（c9612a5a…，1362/1418计行，超800仅工程；输出与ref/旧646/strat101等全量逐字节等价）整体吞吐0/8：R编/解RGB0.3699/0.4959、RGBA0.4108/0.4405、I4200.3032/0.3450、YUVA0.2802/0.5256，需再削47.4–72.0%耗时；类别5/60、holdout2/10，window/window_screenshot 16/16 FAIL；ref15整体0/8(R0.121–0.285)单列。逐流尺寸两候选各649/665胜、16败(+80,101B/候选)：RGBA r11a10+37、YUVA13项+14,116、BearSheet I420+32,845/YUVA+33,103；Alpha285/285与参考800通过；LZ4仅远期记录(LZ4/eng15 3.57–18.30×)。等价工程上限：筛选相对pruned提升RGB/RGBA/I420/YUVA main编/解1.679/1.528、2.219/2.494、1.897/2.078、1.204/1.382×但仍不足；独立消融I420 full批量位I/O 1.738/1.792×且instr/B−22.9/−33.1%，packed Rice表单独无指令削减且不稳（review0.906未复现）；简单数据净上界RGB负、RGBA/I420/YUVA仅+1.4–9.5%，不能补数倍差。EX15独立I420实验格式（非QNC2）i420_strat 25项流29,708,818B（比QOY3小11.97%，24/25逐流胜；比combined大9.04%），筛选吞吐约0.90×QOY3、编码25.48/解码14.86 instr/B（解码指令低于QOY3 17.00但cycles略高），证明批量位流/固定宽/异常分离值得标准级重构。BearSheet：>256长RUN0收益；跨行零RUN+7,934.5B；2D矩形模型+32,442.625B仍差660.375B；QNRB原型231,257B省30,804仍多2,299且需新flag，多平面共享零协调模型+1,489.625B但显式Y+A表/单遍成本抵消，0x15 tag满/参考余0，暂不加操作码。verify15独立复算gate39raw/156cells 0问题/verdict FAIL/0 rerun并完成各工作流审计；LZ4远期、SIMD/CUDA暂缓，下一步以标准级块/位流重构与模式估选成本为主。详见[第十五轮报告](../../docs/qoi-next-validation-15.md)。

**继续调研**请从[第三轮验证](PLAN.md#第三轮验证)开始。先在同一套 YUV 基准中对比 6 块共享标签、精简位宽和完整多档位。候选表区分了字节估算与编解码实测。

| 目录/文件 | 内容 |
|---|---|
| [PLAN.md](PLAN.md) | 第一轮实验矩阵 E1–E13、第三轮候选、码率复算与验收建议 |
| [notes/literature.md](notes/literature.md) | 内部源码与外部规范/工程经验调研（PNG、JPEG-LS、WebP、JPEG XL、LZ4、GPU 并行解码）与 E1–E11 映射 |
| [analysis/REPORT.md](analysis/REPORT.md) | 统计报告：残差、块分布、字典、跨通道、预测器、块大小、位宽档位、组级重复；脚本 `stats_tool.cpp`/`summarize.py`/`run_stats.sh`，结果 `analysis/results/` |
| [prototype/README.md](prototype/README.md) | 纯 C99 原型 API、码流、各实验开关语义、覆盖与行数/裁剪估计；实现 `qoi_next_proto.h/.c`、测试 `test_proto.c`、`build.sh`、`count_lines.py` |
| [bench/REPORT.md](bench/REPORT.md) | WSL x86-64 基准：环境/基线、QOI/QOY/LZ4/memcpy 对照、E2–E11 变体、Slice 多线程；原始数据 `bench/results/`、`baseline/`、`tables/`，脚本 `bench/scripts/`、源码 `bench/src/` |
| [arm64/REPORT.md](arm64/REPORT.md) | AArch64 交叉编译与 QEMU (QEMU_CPU=cortex-a76) 正确性验证、覆盖、日志与限制；仅功能验证，不用于性能结论 |
| [fastpath/REPORT.md](fastpath/REPORT.md) | C++14 固定布局专用解码微基准：原型通用实现与专用实现的差距、与 2000–4000 MP/s 目标的关系、热点分析 |
| [cuda/REPORT.md](cuda/REPORT.md) | Windows/WSL CUDA 环境验证（clang++ CUDA 路径、WSL 驱动 API PTX 执行）与 QOI Next dict=none 固定 4:2:0 解码原型；kernel/传输/端到端结果与 GPU 适配瓶颈 |
| [hotpath/REPORT.md](hotpath/REPORT.md) | 非 DIFF4 热路径优化解码器（RUN/RAW/INDEX/DIFF2 内联、乐观字典省略）：真实 4K、UI、noise、photo 的修复结果与瓶颈 |
| [tiers-fast/REPORT.md](tiers-fast/REPORT.md) | 多档位 {2,3,4,5,6}+RAW 同实现验证：6.5078 bpp 达成、解码速度与多档位代价、E2b 交叉校验 |
| [rgb-route/REPORT.md](rgb-route/REPORT.md) | RGB 块编码 vs 逐像素 QOI 路线评估：RUN/INDEX 消融、透明夹具、组合模型与双模式预算建议 |
| [shared-tag/REPORT.md](shared-tag/REPORT.md) | 第三轮：同模式共享标签 N=6（6.6872 bpp、3018 MP/s）与整组 RAW 的实现/三轮验收/噪声与适用范围 |
| [lean-tiers/REPORT.md](lean-tiers/REPORT.md) | 第三轮：精简位宽 {2,4}/{2,3,4}/{2,4,5}/{2,3,4,5}/full；{2,4,5} 安静条件达标与并发记录 |
| [single-pass/REPORT.md](single-pass/REPORT.md) | 第三轮：严格单遍字典路径、旧 hot 乐观省略对照、首 INDEX 位置代价 |
| [tag-sep/REPORT.md](tag-sep/REPORT.md) | 第三轮：E10 隐式批长/前缀和局部标签（零字节但有 CPU 开销） |
| [cuda-round3/REPORT.md](cuda-round3/REPORT.md) | 第三轮：同构建 CPU hotpath 对照、外部行偏移、D2H 隔离、峰值显存与固定消费者代理 |
| [corpus/REPORT.md](corpus/REPORT.md) | 第三轮：37 项扩充验证素材（17 壁纸+1 截图+8 透明系统资产+11 合成夹具）与基线统计 |
| [lean-hot/REPORT.md](lean-hot/REPORT.md) | 第四轮：hotpath 合并进 {2,4,5}；photo/UI/gradient/noise 3/3≥2G，真实4K仍0–2/3 |
| [shared-hybrid/REPORT.md](shared-hybrid/REPORT.md) | 第四轮：共享标签 N=6 + {2,4,5} → shared245 6.4914 bpp、3/3≥2G，仅 DIFF4 密集内容可选 |
| [corpus-bench/REPORT.md](corpus-bench/REPORT.md) | 第四轮：22 不透明项×3布局复测 {2,4,5}；63/66流省字节、与QOI/QOY差距、奇尺寸/alpha缺口 |
| [dict-opt/REPORT.md](dict-opt/REPORT.md) | 第四轮：FIFO 哈希桶编码查找、QND-H1 低成本 direct、命中损失与按内容字典选择 |
| [corpus-hot/REPORT.md](corpus-hot/REPORT.md) | 第五轮：lean-hot {2,4,5} 37 项语料复测；quiet 热路径较 cold 1.14×、真实4K仍边缘 |
| [geometry/REPORT.md](geometry/REPORT.md) | 第五轮：任意宽高 420 SIMD；奇尺寸 2.54–5.63×、645,627 checks/0 |
| [alpha/REPORT.md](alpha/REPORT.md) | 第五轮：RGBA32/YUVA420P/NV12A alpha 支持、93,954 checks/0、透明语料 bpp/成本 |
| [dict-tiers/REPORT.md](dict-tiers/REPORT.md) | 第五轮：严格单遍 FIFO/direct-fast 与 {2,4,5} 集成；按内容字典选择 |
| [isa-opt/REPORT.md](isa-opt/REPORT.md) | 第五轮：constexpr LUT/pshufb/AVX2 专用解码；低负载真实4K 3/3≥2G；AArch64 QEMU 正确性 |
| [integrate-core/REPORT.md](integrate-core/REPORT.md) | 第六轮：QNXC canonical flags、geometry+AVX2 集成；1,254,636 checks/0；奇数3.3–7×，偶数快路径回退 |
| [integrate-alpha/REPORT.md](integrate-alpha/REPORT.md) | 第六轮：alpha+任意几何+canonical 集成；283,134 checks/0；420 旧头开销待重跑 |
| [headerless/REPORT.md](headerless/REPORT.md) | 第六轮：headerless 共享标签；photo 6.4608bpp、UI/gradient 回 base；速度有内容差异 |
| [encoder-bench/REPORT.md](encoder-bench/REPORT.md) | 第六轮：dt-none vs lean-hot vs LZ4 同轮；win_img0 三轮全过；语料/真实集统计 |
| [qoy4-bench/REPORT.md](qoy4-bench/REPORT.md) | 第六轮：QOY4/qoypp/YUVA420P 同 Y/U/V/A 对照；候选 bpp 2.32×QOY4、速度更快 |
| [realset/REPORT.md](realset/REPORT.md) | 第六轮：118项真实测试集（auto/window/game/photo）码率、解码、编码对照；数据在 ignored bin |
| [rate8/REPORT.md](rate8/REPORT.md) | 第七轮：W8/GW8 完整码流（QNR8）实测；196/196 与估算对账、392/392 往返；总字节 −1.56%/−8.25%，133/157 胜出 |
| [rate8-verify/REPORT.md](rate8-verify/REPORT.md) | 第七轮：独立估算/独立解码复核；392/392 实际流逐字节一致；用户估算表全确认 |
| [qoi-analysis/REPORT.md](qoi-analysis/REPORT.md) | 第七轮：失败窗口/游戏样本的 QOI/QOY 字节贡献；失败集更正为39行/35唯一对；MED 预估 |
| [rate8-holdout/REPORT.md](rate8-holdout/REPORT.md) | 第七轮：57项/130流独立留出集；GW8 74/130 −3.81%；photo RGB 22/24、screen 失败；无独立 auto |
| [rate8-rice/REPORT.md](rate8-rice/REPORT.md) | 第七轮：GH16/GH16+run 独立估算+标量原型；174/180胜出、−17% 字节、复杂度/误码风险 |
| [rgb8/REPORT.md](rgb8/REPORT.md) | 第八轮：RGB24 四模式 QNRG 完整单遍码流；主集 105/105、新留出 59/59 全胜；−14.94%/−16.21%；实际=估算 |
| [yuv8/REPORT.md](yuv8/REPORT.md) | 第八轮：I420 GH16+LEFT/UP 完整单遍码流；主集 169/175 −20.50%，留出 59/59 −18.67%；6 条失败 |
| [round8-verify/REPORT.md](round8-verify/REPORT.md) | 第八轮：独立估算/解码/重编码与单遍固定内存审计；280/280 主集实际流逐字节一致 |
| [round8-holdout/REPORT.md](round8-holdout/REPORT.md) | 第八轮：59项/134流新留出；RGB 59/59、I420 59/59 实际=估算全胜；无独立auto、52/59同文件夹 |
| [ui-control/REPORT.md](ui-control/REPORT.md) | 第八轮：3合成UI×72项效果开关；GW8 0/72，maskUp估算 72/72 −22.17%；near非唯一因果 |
| [yuv9/REPORT.md](yuv9/REPORT.md) | 第九轮：YUV9三开关 QNY9 v2；306×8=2448实际往返；最终306/306胜QOY、−20.875%；行COPY净增益小待取舍 |
| [alpha9/REPORT.md](alpha9/REPORT.md) | 第九轮：QNA9真RGBA32/YUVA420P 45项；RGBA38/45 −25%，YUVA16/45 −24.19%；逐流硬约束未过 |
| [container9/REPORT.md](container9/REPORT.md) | 第九轮：QNC1统一容器/分片流式/工作区实测；留出59×3逐字节一致；固定内存未恢复，建议调用方workspace |
| [c99ref/REPORT.md](c99ref/REPORT.md) | 第九轮：纯C99单头参考；timebox互操作通过，923计行>800超123行；未纳统一容器 |
| [round9-verify/REPORT.md](round9-verify/REPORT.md) | 第九轮：独立估算306全列一致；最终flags7 306/306从零解析/解码/重编码；独立负向1740/1740 |
| [round9-newdata/REPORT.md](round9-newdata/REPORT.md) | 第九轮：27项全新真实透明+14条新视频帧；无新auto；透明供alpha9，视频YUV9 14/14胜 |
| [rgba10/REPORT.md](rgba10/REPORT.md) | 第十轮：RGBA17bit单次hint；旧45实际30,727,781B、45/45胜；新74主组仅36/61；GW8文档位序勘误 |
| [yuva10/REPORT.md](yuva10/REPORT.md) | 第十轮：四平面统一flags7；旧45实际14,344,293B、34/45胜、11失败分解；无项大于旧版 |
| [container10/REPORT.md](container10/REPORT.md) | 第十轮：QNC2紧凑容器+通用ROW RUN；纯色26B、45项38/45胜；流式tentative/CRC后commit |
| [mem10/REPORT.md](mem10/REPORT.md) | 第十轮：固定64KiB历史原型可行；严格单遍另需67,584B排序暂存/65536B输出bit暂存，非总内存恒定 |
| [c99ref10/REPORT.md](c99ref10/REPORT.md) | 第十轮：正式C99整图核心795/837计行≤800，含QNC2与ROW RUN；未流式/未集成固定历史 |
| [round10-verify/REPORT.md](round10-verify/REPORT.md) | 第十轮独立复核：alpha估算720格0mismatch；RGBA/YUVA实际流从零解码/重编码、负向133/0；I420独立重试未完成不采用 |
| [round10-newdata/REPORT.md](round10-newdata/REPORT.md) | 第十轮全新74透明素材（61软件角色主组+13新系统包补充）实际222流；暴露alpha泛化不足 |
| [rgba11/REPORT.md](rgba11/REPORT.md) | 第十一轮：RGBA第二颜色表64/256/1024槽；实际各119/119胜；256槽总38,428,022B、主组−21.10%；no17实际118/119 |
| [yuva11/REPORT.md](yuva11/REPORT.md) | 第十一轮：四平面gap8 QNC2 0x15；实际106/119胜、21,851,087B；主组53/61省150,878B；13失败保留 |
| [prefix11/REPORT.md](prefix11/REPORT.md) | 第十一轮：相等前缀延迟提交/ROW RUN两变体全字节等价；stage峰值4,607B+状态=4,635B/4.526KiB；总内存另列 |
| [c99ref11/REPORT.md](c99ref11/REPORT.md) | 第十一轮：正式四profile；完整候选873/923计行超800达73行（第二表+17、gap8+62、正确减法−1）；固定历史未集成 |
| [round11-verify/REPORT.md](round11-verify/REPORT.md) | 第十一轮独立复核：rate10 27列×119零mismatch；RGBA357+base119与YUVA119双向外，146 crafted负向/实际流sweep通过 |
| [round11-newdata/REPORT.md](round11-newdata/REPORT.md) | 第十一轮颜色基数分层25项软件/开源小样本；RGBA23/2、YUVA24/1正向前景；非自然/随机留出不外推 |
| [c99ref12/REPORT.md](c99ref12/REPORT.md) | 第十二轮：吸收798行C99简化版（798/800、−75行），四项简化与全量I420306/RGB59/RGBA/YUVA/新25对拍全过 |
| [round12-verify/REPORT.md](round12-verify/REPORT.md) | 第十二轮独立复核：873 vs798 fuzz2525/crafted2432/负向14597/ASanUBSan全过；实际全量互操作及CLI stats键名误配澄清 |
| [alpha-rgba12/REPORT.md](alpha-rgba12/REPORT.md) | 第十二轮：r11a10/r11a23逐块成本；词替换省1508/158bit，RUN+MASK分组超2261/1015bit；扩表无益 |
| [alpha-yuva12/REPORT.md](alpha-yuva12/REPORT.md) | 第十二轮：14 YUVA失败项平面/块成本；r11a12 A超出404.75B占净差86.1%，二值A证据不足；不建议新码 |
| [round12-newdata/REPORT.md](round12-newdata/REPORT.md) | 第十二轮：4项Qt随附真实自然抠图/天文贴图小样本；RGBA4/4省37.88%、YUVA4/4省21.21%；无独立立绘/自然场景 |
| [stream12/REPORT.md](stream12/REPORT.md) | 第十二轮：C++14有界暂存encoder+原位decoder、显式workspace、任意chunk、tentative仅CRC后commit；new0；仅I420/YUVA |
| [qnc2-spec12/REPORT.md](qnc2-spec12/REPORT.md) | 第十三轮成品规范：吸收审阅修正（三公式/头长L/RUN组末left/完整示例/构建器检查），PDF A4两页，成品与独立抽取/渲染复核 |
| [stream13/REPORT.md](stream13/REPORT.md) | 第十三轮：正式flags分类修复+独立对照隔离；RGB/RGBA流式新入口；RGB59/RGBA119/25/4、YUVA119与I420320全量实际流 |
| [copy799/REPORT.md](copy799/REPORT.md) | 第十三轮：799/800行短RUN→COPY_UP仅改编码；144项省132,268B（对QOI143/144）、新4省995B；148原798回环/25,023边界/1,519负向/ASan；§3.4草案 |
| [perf13/REPORT.md](perf13/REPORT.md) | 第十三轮：本机WSL2标量性能基线（只测不优化）；873vs798、第二表/REF17、gap8估长/发射、staged/replay、copy799与QOI/QOY/LZ4对照 |
| [round13-newdata/REPORT.md](round13-newdata/REPORT.md) | 第十三轮：1项Qt角色多姿势图集（character_sheet，非单幅立绘）实际RGBA胜14.60%、YUVA负14.46%；单幅立绘/自然人物/一般材质仍0 |
| [geom13/REPORT.md](geom13/REPORT.md) | 第十三轮：4:2:2/4:4:4及alpha全分辨率几何预算原型；自然803>800、表驱动799余1；旧4布局等字节、新4回环/旧拒；提案未合入 |
| [round13-verify/REPORT.md](round13-verify/REPORT.md) | 第十三轮独立复核：规范PDF公式、flags256、copy799全量/边界/负向、RGBA148全量与I42089/320、RGB18/59部分、perf方法与输出审计 |
| [c99ref14/REPORT.md](c99ref14/REPORT.md) | 第十四轮：八布局799参考候选（799/848，SHA fb08f733…）；旧四646全量/派生新四646/geom10592/负向4498/分配失败346/ASan；copy799 E已正式采纳 |
| [qnc2-spec14/REPORT.md](qnc2-spec14/REPORT.md) | 第十四轮：八profile+copy799 §3.4两页规范；修正§6缺00后PDF ce2e0cd9…实测A4两页；11/11表内流/15示例/460 code span过；小字号取舍 |
| [perf14/REPORT.md](perf14/REPORT.md) | 第十四轮：标量工程优化/ gap8剪枝/无gap8/统一缓冲/完整与分层集/QOY3-4 e2e布局/指令周期；完整集仍较上游2.9–22×，未达LZ4目标 |
| [round14-alpha/REPORT.md](round14-alpha/REPORT.md) | 第十四轮：16 Alpha失败项颜色/透明度联合分析；BearSheet Δ33,103B=YUV22,633.25+A10,478.25−8.50；隐藏RGB残差0，A0信令主导；上界NOT_MEASURED，不改语法 |
| [round14-newdata/REPORT.md](round14-newdata/REPORT.md) | 第十四轮：8项Commons自然摄影抠图实际RGBA 8/8省13.2356%、YUVA 8/8省11.7967%；角色0（429限流）/材质0/本机新根0；cap8与族敏感性披露 |
| [round14-verify/REPORT.md](round14-verify/REPORT.md) | 第十四轮独立复核：八布局799/规范缺陷/旧646/flags/负向/分配/newdata8项；perf14两窗口1300样本数据89/89与claims74/74审计（非独立计时） |
| [bench-rounds/SUMMARY.md](bench-rounds/SUMMARY.md) | 用户随审阅提供的R1–R14历史基准与CRC/gap8消融总表（只读引用，已由用户staged；本轮未改） |
| [c99ref15/REPORT.md](c99ref15/REPORT.md) | 第十五轮：negative14测试勘误与800行只读拆分CRC参考候选（800/850，SHA18cbf01b…；CRC1288/固定29/YUVA119/旧四646等价/O2+SAN/独立复核） |
| [eng15/REPORT.md](eng15/REPORT.md) | 第十五轮：等价标量工程上限（c9612a5a…，1362/1418；strat/full全量流等价；相对pruned显著提速但仍不足上游；bit I/O vs packed归因） |
| [gate15/REPORT.md](gate15/REPORT.md) | 第十五轮：冻结性能硬门槛39-suite静默验收（FAIL；eng整体0/8、类别5/60、holdout2/10、window全FAIL、逐流16失败+80,101B；Alpha/参考预算通过；LZ4远期记录） |
| [fastpath15/REPORT.md](fastpath15/REPORT.md) | 第十五轮：简单数据覆盖率/检测成本/净预算（仅数百分点）、bit I/O主因与packed Rice单独无效消融、fpyuv原型 |
| [exp15/REPORT.md](exp15/REPORT.md) | 第十五轮：独立EX15 I420实验格式（非QNC2）；25项流29,708,818B、24/25逐流胜、解码指令低于QOY3但筛选吞吐约0.90×；标准级重构证据 |
| [repeat15/REPORT.md](repeat15/REPORT.md) | 第十五轮：BearSheet重复结构（>256 RUN无收益；跨行+7,934.5B；2D模型+32,442.625B仍差660.375；QNRB实际+30,804仍多2,299；多平面共享成本抵消；不建议加opcode） |
| [round15-verify/REPORT.md](round15-verify/REPORT.md) | 第十五轮独立复核：negative14/c99ref15只读CRC/eng15 706等价/gate156cells 0问题 FAIL/fastpath/exp/repeat全部审计；gate3处文字已修 |

过程草稿、独立复核记录与运行日志已清理；复核结论已并入综合报告与各验证计数。大型原始图像与构建产物位于被 `.gitignore` 的 `/bin/` 下，不纳入版本控制；`analysis/prepare_real.py` 可重建辅助真实图原始数据。第六轮真实测试集（auto/窗口/游戏/照片的 raw 与 CUA 截图）保留在 ignored 的 `bin/qoi-next-research/data/round6/`，第七轮独立留出集（photo/game/window/screen）保留在 ignored 的 `bin/qoi-next-research/data/round7/`，供后续复用；来源路径映射只在 ignored manifest，报告仅用匿名 ID。第十四轮新素材源文件/许可清单/关键原始证据保留在 ignored `bin/qoi-next-research/build-alpha14/`，便于后续独立复核。
