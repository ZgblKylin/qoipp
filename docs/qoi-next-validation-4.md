# QOI Next 第四轮验证：候选整合、扩展语料与字典优化

本报告承接用户 review 后的 [qoi-next-validation-3.md](qoi-next-validation-3.md) 与 [PLAN.md](../research/qoi-next/PLAN.md)，验证四条整合路径：hotpath 合并进 `{2,4,5}`、共享标签 N=6 与 `{2,4,5}` 组合、37 项扩展语料复测、严格单遍 FIFO/低成本直接哈希优化。详细报告见 [lean-hot/REPORT.md](../research/qoi-next/lean-hot/REPORT.md)、[shared-hybrid/REPORT.md](../research/qoi-next/shared-hybrid/REPORT.md)、[corpus-bench/REPORT.md](../research/qoi-next/corpus-bench/REPORT.md)、[dict-opt/REPORT.md](../research/qoi-next/dict-opt/REPORT.md)。

## 结论摘要

- **hotpath 合并让 `{2,4,5}` 在更多内容上达到 ≥2 G，并保持固定目标 6.9324 bpp**：`photo/nv12` 热解码 3060.6 / 3136.6 / 3097.7 MP/s（并发 loadavg 2.4–3.1，三轮 3/3≥2G），比原 lean 实现快 1.19×，`instr/B` 3.01→2.59；`photo/i420` 2590.4 / 3063.3 / 3068.7（3/3）；`ui/nv12` 6730 MP/s（3.77×）、`gradient/nv12` 3333（1.39×）、`noise/nv12` 3921（2.25×），均 3/3≥2G。第二组复测 photo/nv12 与 i420 仍各 3/3≥2G，但该复测期间 loadavg 从 0.66 升到 2.35，仍非严格安静独占。
- **真实 4K 仍未稳定进入 2–4 G**：`{2,4,5}` 在 `win_img28/nv12` 1763.5 / 1945.1 / 1979.7（0/3，最佳差 1.2G 阈值约 1%）、i420 2271.9 / 2107.7 / 1912.5（2/3）、`win_img0/nv12` 2083.2 / 2108.3 / 1991.9（2/3）；第二组复测 win_img28/nv12 0/3、i420 1/3、win_img0 0/3。分支失败（0.0126–0.0204 miss/B，是 photo 的 3–5 倍）与 4K 工作集超 L2 是主瓶颈，SSE2 内联已难以再推。
- **新出现的次选 `{2,3,4}`（6.7036 bpp）**：合并热路径后 `photo/nv12` 2225.3 / 2320.9 / 2370.2（3/3≥2G），`photo/i420` 2251.6 / 2497.2 / 2467.2（3/3）；第二组复测 nv12 3/3、i420 2/3，速度余量较薄（instr/B 3.34/3.28）。是否把它作为比 `{2,4,5}` 更小的并列候选需独立安静复测与实现成本权衡；本报告仍以 `{2,4,5}` 为主候选、`{2,3,4}` 为次选观察。
- **`shared245` 达到本轮最低固定目标码率 6.4914 bpp，并三轮 3/3≥2G**：共享标签 N=6 + `{2,4,5}` 在 photo/nv12 为 850,844 B = **6.4914 bpp**（比 shared24 6.6872 少 25,662 B，比 base245 6.9324 少 57,806 B），解码 2633.3 / 2473.6 / 2644.6 MP/s（loadavg 3.13–3.17）；i420 2394.6 / 2516.4 / 2413.3（3/3）。但它是**内容相关**的：UI/gradient/win_img28 的 `shared245` 比 `base245` 多 0.1195–0.1250 bpp，且无速度收益；全 DIFF4 组仅 0/0/1,043 of 144,000。不能默认启用，需帧级选择策略；`shared245raw` 在 photo 上无全 RAW 组，码流与 `shared245` 相同。校验 53,584 checks / 0。
- **37 项扩展语料：`{2,4,5}` 省字节但未解决速度与 QOI/QOY 差距**：22 个不透明项 × 三种布局共 66 流中 63 流省字节、0 流回退（3 流 `real_flat_blue` 无 T5），共省 12,367,464 B = 2,061,244 T5 块 × 6 B。全不透明加权 bpp：RGB24 9.0768→8.7025（−4.12%），I420/NV12 3.6940→3.5596（−3.64%）；最大单流 RGB24 −9.55%。但真实壁纸 I420 `{2,4,5}` 仍为 QOY 的 1.32×（3.593 对 2.722）、RGB24 为 QOI 的 1.81×（8.843 对 4.890）；合成 UI I420 为 QOY 的 3.35×、RGB24 为 QOI 的 5.67×。
- **语料速度取自 lean-tiers 原版（未合并 hotpath）且并发负载高**：`{2,4,5}` 相对 `{2,4}` 有 57/66 流三轮均更慢、仅 1 流三轮均快、8 混合，中位速度比 0.905；加权 MP/s 比 RGB24 0.951–0.959、I420 0.848–0.866、NV12 0.913–0.922。判据（6–7 bpp 且三轮均 ≥2G）`{2,4,5}` 与 `{2,4}` 均 0/66 达标；但 22/22 I420/NV12 的 bpp 都低于 6（是比目标带更小，不是回退），且语料实测尚未用 lean-hot 重跑。**不能把语料 0 达标直接判为候选失败**：下一轮应使用 lean-hot `{2,4,5}` 在扩展语料上复测。
- **扩展语料暴露几何路径与 alpha 缺口**：6 个奇宽/奇高不透明项不满足 420 快路径 `W%32==0 && H偶`，整帧慢 2–4×（4K P95 约 14–30 ms；`real_ribbon_oddh` 即使没有短尾也因奇高走慢路径）；15 个 alpha 项当前 lean 编解码不支持，只做了扁平化 RGB24/I420/NV12 的 diagnostic 附录，不能当 alpha 无损结果。真实桌面 UI 截图/视频帧/人像仍缺。
- **严格单遍字典优化成功：FIFO 编码器查找提速 2.0–8.6×，低成本 direct 哈希可替代 FNV**：FIFO 线性 64 槽扫描在 photo/nv12 仅 171.4 MP/s；改为哈希桶槽号提示+内容校验后 h128 **1454.5**、h256 1344.8、h256x2 1205.8（真实 win_img28/nv12 207.8→1160/1143/1012；UI 3196→6958/6249/7167），instr/B 55.79→6.22；优化后 FIFO 编码约为 direct-fast 的 0.90–1.10×、FNV 的 1.54–2.28×。QND-H1 低成本 mixed hash（显式小端 uint64 规则）取代 16 轮 FNV：direct-fast 解码比 FNV 快 1.61–2.23×（photo 2104.7 对 944.9，真实 1611–1701 对 969–978），编码快 1.40–2.31×，码率几乎不变（UI 少 1.63%）；可替代 FNV direct。
- **字典选择有清晰按内容规则**：`h256x2` 双路哈希桶命中损失仅 0%/0.42%/0.06%（UI/win28/win0），bpp 与线性扫描基本一致（UI 0.7543），代价是编码再慢约 10–12%；`h256/h128` 1-way 在 UI 少 3.68% 命中（bpp 0.7543→0.8096），适合自然图。photo/noise 所有字典命中为 0，`none` 解码 3227/3602 MP/s（direct-fast 2105/2382），应关字典；真实 4K FIFO 相对 none 省 1.15%/2.09% 字节且解码 1884–1990 对 none 2109–2317 接近；UI 用 `h256x2` 最好（0.7543 bpp、7.17 G 编码、7.38 G 解码）。**direct+FNV 不再推荐，FIFO+哈希桶是要字典时的首选，direct-fast 仅在必须无状态直接映射时使用。**

## 1. hotpath 合并进 `{2,4,5}`（lean-hot）

实现见 [lean-hot/REPORT.md](../research/qoi-next/lean-hot/REPORT.md)。在 lean-tiers 解码器上内联 RUN（向量写回）、RAW（16B 装载/存储 + 420 UV 交错）、DIFF2/DIFF4/DIFF5 解包与前缀和；增加 4:2:0 组级边界检查（一组最坏 102 B）。无字典/alpha/单 Slice/LEFT/16 样本/32 B 头，严格单遍；编码器与 lean-tiers 逐字节相同。`lean_hot_test` **33,250 checks / 0 failures**（其中 4,920 项与 lean-tiers 原版逐字节/状态对照），标量-only 33,245/0；新增 102,376 严格前缀全拒且 parity 0、50,515 变异 parity 0。

主候选 `{2,4,5}`（25 样本×3 轮，CPU1，并发正式 loadavg 2.41–3.10；instr/B；原版同轮加速中位）：

| 场景 | bpp | 热解码 R1/R2/R3 MP/s | ≥2G | instr/B | 原版速度 | 加速 |
|---|---:|---|---:|---:|---|---:|
| photo/nv12 | 6.9324 | 3060.6 / 3136.6 / 3097.7 | 3/3 | 2.59 | 2630.6 | 1.19× |
| photo/i420 | 6.9324 | 2590.4 / 3063.3 / 3068.7 | 3/3 | 2.53 | 2827.1 | 1.08× |
| ui/nv12 | 2.2191 | 5988.4 / 6849.0 / 6730.3 | 3/3 | 1.21 | 1786.9 | 3.77× |
| gradient/nv12 | 2.9619 | 3337.3 / 3333.0 / 3075.9 | 3/3 | 2.87 | 2412.7 | 1.39× |
| noise/nv12 | 12.7502 | 2995.9 / 3921.4 / 4133.1 | 3/3 | 1.60 | 1665.5 | 2.25× |
| real win_img28/nv12 | 5.2580 | 1763.5 / 1945.1 / 1979.7 | 0/3 | 2.74 | 1546.1 | 1.22× |
| real win_img28/i420 | 5.2580 | 2271.9 / 2107.7 / 1912.5 | 2/3 | 2.65 | 1577.1 | 1.34× |
| real win_img0/nv12 | 3.8684 | 2083.2 / 2108.3 / 1991.9 | 2/3 | 3.02 | 1705.4 | 1.24× |

第二组复测（`quiet_round*`，起始 loadavg 0.66 → 结束 2.35，有 corpus_bench/编译并发，不是严格安静）：photo/nv12 `{2,4,5}` 2999.4/2966.3/2977.2（3/3）、i420 2952.1/2454.5/2984.0（3/3）；UI/gradient/noise 3/3；win_img28/nv12 0/3、i420 1/3、win_img0 0/3。**结论一致：photo/i420 组合 6 轮全 ≥2 G、UI/gradient/noise 3/3；真实 4K 未稳定。**

次选 `{2,3,4}`（6.7036 bpp）：正式 photo/nv12 2225.3/2320.9/2370.2（3/3）、i420 2251.6/2497.2/2467.2（3/3），复测 photo 3/3、i420 2/3；instr 3.34/3.28，余量较小。`{2,3,4,5}` 与 full 未稳定（2/3、1/3）。

编码器未改（与 lean-tiers 字节一致）：`{2,4,5}` 对同轮 LZ4 三项（耗时、instr/B、字节）均在 photo/nv12、photo/i420、win_img28 nv12/i420 3/3 更低；UI/gradient/noise 0/3；win_img0/nv12 0/3（耗时/字节低但 instr/B 9.69 对 8.92 高 9%）。qoypp/memcpy 对照见 `results/SUMMARY.md` §5。

## 2. 共享标签 N=6 + `{2,4,5}`（shared-hybrid）

实现见 [shared-hybrid/REPORT.md](../research/qoi-next/shared-hybrid/REPORT.md)。每完整 6 块扫描组 1 B 组头；全 DIFF4 组共享组头+6×8B（省 6 标签），混合组保留逐块 `{2,4,5}/RUN/RAW` 标签+载荷。严格单遍（只暂存一组 6×18=108 B），append-only；`hybrid_codec_test` **53,584 checks / 0 failures**，53,764 严格截断前缀/页尾保护/参考编码器逐字节验证。

| 策略（photo/nv12） | 字节 | bpp | 解码 R1/R2/R3 MP/s | ≥2G | instr/B |
|---|---:|---:|---|---:|---:|
| base24 | 934,312 | 7.1282 | 2511.0 / 2323.5 / 2565.0 | 3/3 | 2.91 |
| shared24 | 876,506 | 6.6872 | 2580.8 / 2596.8 / 2506.8 | 3/3 | 2.43 |
| base245 | 908,650 | 6.9324 | 2353.2 / 2349.0 / 2411.1 | 3/3 | 3.24 |
| **shared245** | **850,844** | **6.4914** | **2633.3 / 2473.6 / 2644.6** | 3/3 | 2.66 |
| shared245raw | 850,844 | 6.4914 | 2460.9 / 2506.8 / 2618.8 | 3/3 | 2.68 |

（loadavg 3.13–3.17 并发；photo/i420 shared245 2394.6 / 2516.4 / 2413.3，3/3≥2G；base24 等所有变体 i420 也 3/3≥2G，但只有 shared24/shared245/shared245raw 的 bpp 进入 6–7。）组统计：16,384 组中全 DIFF4 12,365、混合 4,019、全 RAW 0；显式标签 98,304→24,114；T2=264/T4=91,715/T5=4,277/RAW=2,048；908,650+16,384−6×12,365=850,844 B。

编码对 LZ4：photo/nv12 与 i420 六模式三轮三项均低（3/3）；win_img28 单轮六模式 1/1；noise/UI/gradient 0/3（噪声字节 1.010–1.073×、instr 4.29–5.67×）。**内容适用范围**：UI/gradient/win_img28 nv12 的 shared245 相对 base245 为 +0.1250/+0.1250/+0.1195 bpp，速度无一致收益；全 DIFF4 组 0/0/1,043 of 144,000。仅 DIFF4 密集内容可选；需帧级模式标志/单遍选择策略，且会增加规则/预算复杂度。

## 3. 37 项扩展语料复测（corpus-bench）

见 [corpus-bench/REPORT.md](../research/qoi-next/corpus-bench/REPORT.md)。使用 lean-tiers 原版（非 lean-hot）的 `{2,4}`/`{2,4,5}`，22 个不透明项×RGB24/I420/NV12×2=132 流；15 个 alpha 项不在支持范围（附录只做扁平化诊断，非 alpha 无损）。验证 **4,136 checks/0 failures**、1,584 模型/尾块核对一致、9,900 计时样本逐字节 memcmp。

- 码率收益：63/66 流减少、0 回退、3 无收益；总省 12,367,464 B = 2,061,244 T5 块×6 B。全不透明加权 bpp：RGB24 9.0768→8.7025（−4.12%），I420/NV12 3.6940→3.5596（−3.64%）；真实壁纸 RGB24 −4.15%、I420 −3.65%；合成不透明 RGB24 −2.35%、I420 −2.81%；最大 `real_silk_dark/rgb24` −9.55%。
- 与 QOI/QOY：真实壁纸 I420 `{2,4,5}` 3.593 对 QOY 2.722（1.32×，逐项中位 3.277 对 2.660）；RGB24 8.843 对 QOI 4.890（1.81×）；合成 UI I420 2.594 对 0.774（3.35×）；RGB24 4.875 对 0.859（5.67×）。块路线在真实/UI 上仍明显大于 QOI/QOY。
- 速度：57/66 流三轮均更慢、1 更快、8 混合；中位速度比 0.905，最差 `syn_chart_vector/i420` 0.669；加权 MP/s 比 RGB24 0.951–0.959、I420 0.848–0.866、NV12 0.913–0.922。正式 loadavg 2.99–3.25；低负载复测（0.69 起、回升 2.2）`{2,4,5}` 仍 0 流任一轮≥2G、`{2,4}` 仅 1 流三轮≥2G（2.346 bpp <6）；4K 真实壁纸约 1.4–1.55 G。**注意这是旧 cold-run lean 实现；hotpath 尚未合并到语料测量。**
- 判据：`{2,4,5}` 与 `{2,4}` 均 0/66 达标（6–7 bpp 且三轮≥2G）；但 44 条 I420/NV12 全部 <6 bpp（压缩优于目标带，不是回退），没有流达 2G；仅 2 条 RGB24 在 6–7 带内且约 0.5G。因此应报告为“语料上 bpp 更小是正收益，但速度实现尚不足，需用 lean-hot 重测”，而非候选不省字节。
- 几何/alpha 缺口：6 个奇宽/奇高不透明项因 `W%32==0 && H偶` 不满足走 420 通用路径，慢 2–4×（4K P95 约 14–30ms）；15 个 alpha 项未测无损编码。仍无真实桌面 UI 截图/视频帧/实拍人像。

## 4. 严格单遍字典优化（dict-opt）

见 [dict-opt/REPORT.md](../research/qoi-next/dict-opt/REPORT.md)。基于 single-pass strict 解码器与编码器，固定 baseline `{2,4}` 4:2:0、无 alpha/单 Slice/LEFT/16 样本/32 B 头。`dict_opt_test` **13,582 checks / 0 failures**（15 尺寸×NV12/I420×3 图案×4 模式×4 FIFO 查找；prototype/qnsp strict 互操作；direct 碰撞/内容校验、FIFO 回绕陈旧索引、20 种错误变异、804 单字节 fuzz）。trace：photo/nv12 各模式 tags=98,304、输出 1,572,864 B、重叠 0；编码 append-only、头 total_tags 预写无回填；无乐观省略/回退。

### 4.1 FIFO 编码查找优化（三轮聚合 MP/s，CPU4，loadavg 0.97–0.99）

| 场景 | enc 线性64槽 | enc h128 | enc h256 | enc h256x2 | dec none | dec FIFO linear/h256/h256x2 | dec direct-FNV | dec direct-fast |
|---|---:|---:|---:|---:|---:|---|---:|---:|
| photo/nv12 | 171.4 | **1454.5** | 1344.8 | 1205.8 | 3227.4 | 2634.6 / 3014.0 / 3126.3 | 944.9 | **2104.7** |
| photo/i420 | 191.9 | 1522.8 | 1571.1 | 1286.1 | 3449.3 | 3242.3 / 3295.3 / 3277.8 | 1034.0 | 2245.8 |
| ui/nv12 | 3195.9 | 6958.0 | 6249.0 | **7167.3** | 7042.1 | 7302.1 / 7312.2 / 7384.3 | 8122.2 | 7479.1 |
| noise/nv12 | 186.9 | 1595.0 | 1581.6 | 1419.3 | 3602.1 | 3096.8 / 3143.2 / 3281.9 | 1301.3 | 2382.0 |
| real win_img28/nv12 | 207.8 | 1160.1 | 1142.8 | 1012.2 | 2109.6 | 1935.3 / 1954.3 / 1990.3 | 978.0 | 1611.3 |
| real win_img28/i420 | 210.5 | 1193.0 | 1146.1 | 1012.6 | 2317.0 | 1967.3 / 1937.8 / 1971.4 | 968.9 | 1701.1 |
| real win_img0/nv12 | 225.2 | 1156.5 | 1119.4 | 1082.3 | 2307.6 | 2029.6 / 1962.6 / 1884.2 | 1050.7 | 1695.8 |

- **FIFO 编码提升 2.0–8.6×**，编码 instr/B photo/nv12 55.79→6.22；优化后 h128/h256 编码为 direct-fast 的 0.90–1.10×、FNV 的 1.54–2.28×，即 FIFO 不再以编码慢一个量级为代价。
- **QND-H1 低成本 direct**（`h=(w0*C1)^rotl(w1*C2,31); h^=h>>33; h*=C3; h^=h>>29; slot=h&63`，显式小端 uint64，实验 flags=0x805）：direct-fast 解码比 FNV 快 **1.61–2.23×**（photo 2104.7 对 944.9，真实 1611–1701 对 969–978），编码快 1.40–2.31×；bpp 几乎不变（photo/noise 相同，UI 124,236 对 126,300 B −1.63%，win28/w0 少 500/288 B）。可替代 FNV direct。
- **命中损失**：h256 1-way 相对线性少 3.68%/5.77%/1.02% 命中（ui/win28/win0），UI bpp 0.7543→0.8096（+7.3%）；h256x2 仅少 0%/0.42%/0.06%，UI 0.7543、win28 6,215,944 对 6,215,640、win0 4,495,960 对 4,495,864 B（编码再慢约 10–12%）。
- **按内容选字典**：photo/noise INDEX=0，三种字典码流与 none 相同；none 解码 3227/3602 MP/s，比 direct-fast 2105/2382 快约 1.5×，应关字典。UI h256x2 bpp 0.7543、编码 7167、解码7384；真实图 FIFO 相对 none 省 1.15%/2.09% 字节，解码 1884–1990 对 none 2109–2317 接近。FIFO+哈希桶是要字典时的首选；direct-fast 只在必须无状态直接映射时用；FNV direct 不再推荐。

## 5. 下一版候选栈与后续验证

1. **固定 photo/YUV 目标**：首选仍在 `{2,4,5}` 与共享标签组合之间收敛。`{2,4,5}` 逐块通用、hot 合并后在 photo/UI/gradient/noise 均 3/3≥2G，是稳健基线；`shared245` 在 photo 6.4914 bpp 且 3/3≥2G，但内容相关且需帧级模式开关，下一阶段需设计与验证单遍内容选择策略并重算规范/参考实现预算。若接受只在 DIFF4 密集帧启用，shared245 可作可选档；否则保持 `{2,4,5}`。`{2,3,4}` 作为 6.7036 bpp 次选，需独立安静复测。
2. **在扩展 37 项语料上用 lean-hot `{2,4,5}` 重测**：当前 corpus 数据用的是旧 cold lean，速度 0.85–0.96×且 0 流≥2G；合并热路径后 photo/nv12 提升 1.19×、UI 3.77×、noise 2.25×，需要确认真实壁纸/合成 UI/奇尺寸/4K 的收益。修复 420 通用几何快路径（奇宽/奇高）或至少记录；补 alpha/RGBA 支持与真实桌面/视频素材。
3. **真实 4K 性能仍不达标**：`{2,4,5}` 合并 hot 后 win_img28/nv12 0/3（最佳 1979.7）、i420 2/3、win_img0 2/3，第二组复测更弱；branch miss 与 L2 是瓶颈。下一步可试 AVX2/SSSE3、真实 AArch64 NEON/实机、更大/自适应 Slice 或降低分支；不要用生成 photo 的成绩外推真实 4K。
4. **字典定稿建议**：默认 photo/noise `none`；要字典时 `FIFO + h256x2`（UI 重复密集）或 h128/h256（自然图）；FNV direct 废弃；QND-H1 direct-fast 是可替代实现，但若规范只需要一个字典模式，FIFO 更优（码率+解码，编码优化后已接近 direct-fast）。把该字典规则与 `{2,4,5}` 组合后需同实现复测（dict-opt 只测 baseline {2,4}）。帧级关闭字典在 GPU/Slice 路径仍优先。
5. **E10/共享标签/GPU 后续**：E10 当前不进入 CPU；共享标签仅内容相关；CUDA 上仍只有 baseline `{2,4}` dict=none 原型，下一步需要把 `{2,4,5}`/共享标签/外部 Slice 行偏移与显存约束结合，并安装真实推理栈后再测固定推理 P50/P95。本轮没有新的 CUDA 数据。
6. **预算**：`{2,4,5}` 只增 DIFF5；shared245 另加组头/组规则；FIFO 桶索引仅编码器不必进规范，但哈希/写指针规则需规范固定；模式/帧级选择增加头标志。继续写最小参考实现与 2 页规范前需按选定特性更新行数估算（尚未重算）。

## 6. 局限

- 全部 CPU 数值为单机 WSL2 i9-9900K、GCC 16.2.1 -O2 SSE2；并发负载（正式 lean-hot loadavg 2.4–3.1；shared-hybrid 3.1–3.3；corpus 2.99–3.25）；lean-hot 第二组 loadavg 0.66→2.35 也非严格独占。绝对吞吐跨轮/跨实现不可直接比较；同一配置的严格安静独立复测仍未完成。
- lean-hot 仅 4:2:0 无 alpha/字典/单 Slice/LEFT；真实图只测 win_img28 nv12/i420、win_img0 nv12；未测 AVX2/SSSE3/ARM/GPU；`{2,3,4}` 次选与真实 4K 余量小。shared-hybrid 是实验 flags/tag 的独立实现，未纳入 prototype/lean 格式，且内容相关，不能默认启用。
- corpus 仅 22 不透明项测无损编码；15 alpha 项未覆盖；旧 lean 实现，缺少 hotpath；奇宽/奇高走慢路径；没有真实桌面 UI 截图、视频帧、人像/实物。dict-opt 仅 baseline `{2,4}`，未与 `{2,4,5}`/共享标签组合；FIFO h256/h128 有命中损失；QND-H1 仅实验 flag。
- 第四轮没有更新参考实现行数或规范；此前 review 指出的预算/独立互操作/ARM 真实性能/GPU 字典未解决。

## 7. 证据与复跑

- [PLAN.md](../research/qoi-next/PLAN.md)、[research/qoi-next/README.md](../research/qoi-next/README.md)
- lean-hot：[REPORT.md](../research/qoi-next/lean-hot/REPORT.md)、`run_all.sh`、`results/`（round/quiet JSON、SUMMARY*.md）
- shared-hybrid：[REPORT.md](../research/qoi-next/shared-hybrid/REPORT.md)、`run_all.sh`、`results/`
- corpus-bench：[REPORT.md](../research/qoi-next/corpus-bench/REPORT.md)、`run_all.sh`、`quiet_retest.sh`、`results/`
- dict-opt：[REPORT.md](../research/qoi-next/dict-opt/REPORT.md)、`run_all.sh`、`results/`
- 前三轮：[qoi-next-evaluation.md](qoi-next-evaluation.md)、[qoi-next-validation-2.md](qoi-next-validation-2.md)、[qoi-next-validation-3.md](qoi-next-validation-3.md)
