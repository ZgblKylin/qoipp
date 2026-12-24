# QOI Next RGB 路线评估：逐像素 QOI vs 16 样本分量块

**一句话建议**：YUV 继续主攻块（4:2:0 + 多档位 + FIFO/none + SIMD）；RGB/RGBA 以逐像素 QOI 兼容模式为主路径，块模式作为帧级第二模式（帧头 1 个保留位二选一）；若下一阶段只做 YUV，则 RGB 继续用已有 QOI 独立格式、QOI Next 保持纯块。

本报告对应共享任务 `task-11`（tree-97bb1ccc78382107）。只评估 RGB/RGBA 路线，不改动主原型；所有新增脚本、数据和表格都在本目录 `research/qoi-next/rgb-route/`。

依据：`../analysis/REPORT.md`（E1–E6、E8、E2b）、`../bench/REPORT.md`、`../prototype/README.md`、`../../../docs/qoi-next-evaluation.md`、`../notes/literature.md`、`../fastpath/REPORT.md`，以及本目录新增的 3 项小实验/估算（见第 3–5 节）。逐表原始数值见 [results/TABLES.md](results/TABLES.md)。

## 0. 结论（先看这一节）

1. **不要把块编码当作 RGB/RGBA 的唯一路径。** 已测数据清楚分裂：
   - QOI 大胜：`ui_3ch` 0.195 bpp vs 块无字典 3.532、块 b 档实测最优 1.503（QOI 小 87%）；真实 RGB 三图 QOI 5.795/8.295/13.929 vs 块 b 档实测最优 7.988/8.943/16.205（QOI 小 27.5%/7.3%/14.0%）；本次新增的平色透明夹具 3/4 也由 QOI 领先（0.850–1.839 vs 块 2.048–5.467；其中 text_strip 仅 1.1×）。
   - 块大胜：生成 `photo_3ch` 18.010→14.031、`noise_3ch` 31.984→25.500、合成噪声 `alpha_4ch` 22.303→12.053（含模型多档位；b 档为 12.632）、平滑半透明 `alpha_ramp` 33.128→6.876。
   - 所以 RGB/RGBA **必须按内容在“逐像素”与“块”之间选择**；单一模式一定会在一大类内容上显著回退。
2. **推荐：RGB/RGBA 用“帧级双模式”，YUV 只走块模式。** 同一个 32 B 帧头用 1 个保留 flag 位（建议 `flags` bit 11，`codec`：0=块、1=逐像素 QOI 兼容体）在整帧层面二选一；**不做块内/样本级混用**，也不要新增第三套独立的 RGB 容器。逐像素模式直接复用 QOI 的码字（RUN/INDEX/DIFF/LUMA/RGB/RGBA）与 64×4 B 颜色索引，但使用 QOI Next 的 32 B 头（不带 QOI 的 14 B 头/8 B 尾）。
3. **预算代价（估算，未改原型实测）**：QOI 参考实现 `qoi.h` 中 encode 111、decode 90、公共定义 41 code 行（合计 242），加模式分派/校验后净增约 **220–290 code 行**。而 `prototype/README.md` 的块模式裁剪估算本身已达约 700–800 行 `.c`：双模式约 **1000–1100 行**，超 800 行预算约 25–38%。要留在 800 行内，必须删块模式特性（例如 RGB 跨通道变换 −26 行，实拍场景交给像素模式）或下调 YUV 侧目标/上调预算；这一项需要 lead 裁定。
4. **可接受的替代（scope 收窄）**：若下一阶段只做 YUV 相机/视频，则 QOI Next 维持纯块格式，RGB/RGBA 继续使用已有 QOI 独立格式（零新增代码、零新头标志、零模式选择）。**不推荐**“RGB 仅块”或“块内混合”。
5. **不要把组合外推当作已测结论。** 本次在同一字节模型上补算了 `identity/cross × none/direct_fmix/fifo × {2,4}/{2,3,4,5,6}/{2..7}` 的组合，并用既有 stats 做了 99/99 项校验（|Δbpp|<1e-5）。模型显示：若把跨通道变换 + FIFO + 多档位全部实现，真实 RGB 的块 bpp 可到 **6.996/7.587/13.656**，与 QOI 互有胜负（win_img28 块小 8.5%、win_img50 块小 2.0%、win_img0 QOI 小 17.2%；三图几何平均 QOI 8.748 vs 块 8.983，QOI 略小 2.6%）。但**这组组合尚未在同一原型/基准中实现，吞吐完全未测**；当前已测最优（b 档 + 已有变换/字典）仍是 QOI 三图全胜。

## 1. 数据、口径与复现

- 既有统计：19 图（8 张生成 RGB/RGBA、5 张生成 4:2:0、3 张真实 RGB24、3 张真实 I420）；本报告只用其中 11 张 RGB/RGBA：`gen/rgb/{photo_4ch,photo_3ch,ui_4ch,ui_3ch,gradient_3ch,noise_4ch,noise_3ch,alpha_4ch}` 与 `real/{win_img0,win_img28,win_img50}/rgb24`。
- QOI 口径：`third_party/qoi.h` 参考编码器的总字节（含 14 B 头 + 8 B 尾 = 22 B）折 bpp，与 stats E1 相同；本目录消融复用同一逐像素循环并与参考编码器逐字节比对。
- 块口径：与 stats E2/E2b/E3/E4 一致，16 样本分量块、扫描组 16×1、组内 R,G,B(,A) 或 G,R−G,B−G(,A)；**bpp 为载荷字节，不含 32 B 帧头**。帧头影响：1024² 为 0.00024 bpp，280×175 为 0.00522 bpp（QOI 22 B 头尾为 0.00359 bpp），不改变任何结论。
- 吞吐：`bench/results/core.csv` 的同轮 qoipp / proto-default；fastpath 为其主 SSE2 构建的独立一轮（`fastpath/results/bench_o2_sse2.json`），跨轮绝对 MP/s 不混比。bench 报告已提醒并发负载下 ±10–20% 波动，看同轮相对关系。
- 新增文件：`block_model.cpp`（组合字节模型）、`qoi_ablation.cpp`（QOI RUN/INDEX 消融 + 块原型对照）、`synthetic_rgba.hpp`（4 个确定性合成透明夹具）、`summarize.py`、`run_experiments.sh`。
- 复现（WSL，仓库根）：`bash research/qoi-next/rgb-route/run_experiments.sh && python3 -B research/qoi-next/rgb-route/summarize.py`。构建产物只写 `/tmp`，结果只写本目录 `results/`。
- 校验：块模型 99/99 对既有 stats 通过；QOI 消融的 `full` 变体对 15 张图逐字节等于 `qoi.h` 参考编码器；4 个消融变体各 15 张图经 `qoi_decode` 往返逐字节通过；块原型 15 图×3 字典×2 变换往返全通过。

## 2. 已测数据核对：QOI vs 块，以及吞吐

### 2.1 码率总表（每图，含 b 档实测最优与模型最优）

| 图像 | QOI bpp | 块无字典 b_2_4 | 块 b 档实测最优（组合） | QOI 相对 b 最优 | b 档赢家 | 块模型最优（d 档，组合） | d 档赢家 |
|---|---:|---:|---|---:|---|---:|---|
| gen/rgb/photo_4ch | 18.010 | 15.688 | 15.687 (identity/direct_fmix) | +14.8% | 块 | 14.559 (identity/direct_fmix) | 块 |
| gen/rgb/photo_3ch | 18.010 | 15.157 | 15.157 (identity/none) | +18.8% | 块 | 14.029 (identity/none) | 块 |
| gen/rgb/ui_4ch | 0.195 | 4.064 | 2.003 (cross/fifo) | −90.3% | QOI | 2.002 (cross/fifo) | QOI |
| gen/rgb/ui_3ch | 0.195 | 3.532 | 1.503 (cross/fifo) | −87.0% | QOI | 1.502 (cross/fifo) | QOI |
| gen/rgb/gradient_3ch | 5.022 | 5.710 | 5.428 (identity/direct_fmix) | −7.5% | QOI | 5.407 (identity/direct_fmix) | QOI |
| gen/rgb/noise_4ch | 39.969 | 34.000 | 34.000 (identity/none) | +17.6% | 块 | 34.000 (cross/none) | 块 |
| gen/rgb/noise_3ch | 31.984 | 25.500 | 25.500 (identity/none) | +25.4% | 块 | 25.500 (cross/none) | 块 |
| gen/rgb/alpha_4ch | 22.303 | 12.682 | 12.632 (identity/direct_fmix) | +76.6% | 块 | 12.053 (identity/direct_fmix) | 块 |
| real/win_img0/rgb24 | 5.795 | 9.592 | 7.988 (cross/fifo) | −27.5% | QOI | 6.996 (cross/fifo) | QOI |
| real/win_img28/rgb24 | 8.295 | 14.025 | 8.943 (cross/fifo) | −7.3% | QOI | 7.587 (cross/fifo) | 块 |
| real/win_img50/rgb24 | 13.929 | 19.138 | 16.205 (cross/fifo) | −14.0% | QOI | 13.656 (cross/fifo) | 块 |

说明：
- “b 档实测最优” = identity/cross × {none, direct_fmix, fifo} × b_2_4 的最小值；本次模型逐项复算并通过 99/99 校验，等价于 E3/E4 的实测结果（`cross/fifo` 即 E4 的“变换 + FIFO”）。它不含原型默认 direct 的 FNV 低 6 位实现差异。
- “块模型最优（d 档）” 是字节模型外推（见第 5 节），**不是实测**；尤其 `cross + FIFO + 多档位` 从未在同一原型/基准中出现。
- 与任务文字里引用的数字一致且更完整：真实 RGB 上 QOI 的 5.795/8.295/13.929 对块基线 9.592/14.025/19.138；UI 0.195 对 3.532；生成 photo 18.010 对 15.157；alpha 22.303 对 12.682；跨通道对真实三图有利（9.592→8.086、14.025→9.657、19.138→16.718，无字典），对生成 photo 有害（15.157→20.151）；多档位对真实 RGB 有利但统计未叠加变换/字典（E2b 8.829/11.921/17.290）。

### 2.2 已测文本的三个补充事实

- 真实 RGB 的**已测最优**比“块基线”好看得多，但仍是 QOI 领先：`cross + fifo` 的 b 档为 7.988/8.943/16.205，对应 QOI 小 27.5%/7.3%/14.0%。模型把 c/d 档叠上之后才会出现“块小 8.5%/2.0%”。
- UI 的块最优（1.503）来自 `cross + fifo`；`cross` 在 `fifo` 之上只再省 0.001–0.002 bpp，说明 UI 的主要收益是字典与 RUN，而不是跨通道。
- `alpha_4ch` 的块 b 档最优 12.632（identity/direct_fmix）比无字典 12.682 只省 0.05；它的主因是档位（E2b：12.682→12.426→12.097），不是字典。
- 补充：生成 `noise` 上块 25.5 也优于 QOI 31.984；生成 `photo_3ch` 块 15.157 优于 QOI 18.010；合成 `alpha_4ch` 块 12.682 优于 QOI 22.303 —— 所以“块只在 YUV 有用”的说法不成立，RGB 块在噪声/合成/alpha 变化图上有真实价值。

### 2.3 吞吐量表（MP/s；同轮，不代表不同轮绝对数）

| 图像 | QOI 编 | QOI 解 | 块原型 编 | 块原型 解 | fastpath QOI 解 | fast none 解 | fast fifo 解 | fast direct 解 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| gen/rgb/photo_3ch | 80.8 | 160.0 | 34.3 | 41.0 | 182.6 | 642.6 | 600.5 | 312.4 |
| gen/rgb/ui_3ch | 539.7 | 2587.2 | 51.2 | 77.7 | 3340.5 | 688.2 | 681.9 | 667.7 |
| gen/rgb/gradient_3ch | 323.4 | 365.9 | 35.7 | 49.6 | - | - | - | - |
| gen/rgb/noise_3ch | 184.1 | 298.8 | 40.5 | 61.9 | 351.6 | 653.9 | 601.6 | 321.8 |
| gen/rgb/alpha_4ch | 155.9 | 181.4 | 23.2 | 29.6 | - | - | - | - |
| real/win_img0/rgb24 | 166.0 | 201.2 | 32.7 | 41.5 | - | - | - | - |
| real/win_img28/rgb24 | 145.9 | 163.5 | 33.1 | 42.4 | 182.4 | 457.9 | 429.9 | 263.1 |
| real/win_img50/rgb24 | 123.6 | 165.3 | 42.4 | 59.4 | - | - | - | - |

解读：
- 对**通用 C99 原型**（全格式、全开关、无 SIMD），QOI 的编码快约 2.4–10.5×（photo 80.8 vs 34.3；UI 539.7 vs 51.2），解码快约 2.8–33×。但原型绝对吞吐不是块算法的上限。
- 对**专用 fastpath 块解码**（固定布局、16 B SIMD、无 transform/多档位），生成的 photo/noise 与真实 `win_img28` 上块解码反超 qoipp：photo 642.6 vs 182.6（3.5×）、noise 653.9 vs 351.6（1.9×）、win_img28 457.9 vs 182.4（2.5×）。但注意 **fastpath 这些数字对应的是原 b 档码流**：photo 15.157、noise 25.500、win_img28 13.988（none 时 14.025），**不是**模型最优的 14.031/7.587。
- UI 相反：qoipp 3340.5 解 vs fastpath 块 ~688 解，QOI 快约 4.9×，且码率比块 none/fifo 小约 18×/7.7×（0.195 vs none 3.533 / fifo 1.504）。
- **低 bpp 的块组合（cross + FIFO + 多档位）没有 fastpath 实现，吞吐未知**；不能把 fastpath 的 457.9 MP/s 与模型的 7.587 bpp 拼成“同时达到”。
- 模式选择若采用“两模式都试编码取小”：QOI 编码耗时相对块原型编码是 9.5%–42.4%（block/qoi 编码 MP/s 比：photo 0.424、ui 0.095、gradient 0.110、noise 0.220、alpha 0.149、win_img0 0.197、win_img28 0.227、win_img50 0.343）；对 fastpath photo 块编码 580.6 MP/s，qoipp 90.3 → 追加约 15.5%。即**试编码两模式在多数场景只增加约 10–42% 编码时间**（相对通用块原型），可以作为无启发式时的 oracle 选择器，但仍建议先提供显式模式选项。

### 2.4 吞吐结论的两条禁止推论

- 不能因“fastpath 在 photo/win28 上比 qoipp 快”就得出“RGB 应只用块”：那组配置的 bpp 是 photo 15.157 / win_img28 13.988；photo 上块确实小 15.8%（QOI 18.010），但 win_img28 上块 13.988 比 QOI 8.295 大 68.6%，不能只看速度。
- 不能因“QOI 在真实 RGB 上 bpp 更小”就得出“QOI 吞吐全面占优”：对专用块解码，photo/noise/win28 上 qoipp 反而慢 1.9–3.5×。

## 3. 补充实验 A：QOI 的 RUN/INDEX 消融（验证像素粒度）

方法（`qoi_ablation.cpp`）：把 `third_party/qoi.h` 的 `qoi_encode` 逐像素循环原样写成带开关的版本，4 个变体：
- `full`：RUN+INDEX 全开；与 `qoi.h` 输出逐字节一致（15/15 通过）。
- `no_run`：不发射 RUN（整段输出里没有 0xC0–0xFD 字节）；相邻相同像素仍按参考规则走 INDEX / DIFF / LUMA / RGB(A)。
- `no_index`：不发射 INDEX；哈希槽仍按参考规则更新。
- `bare`：两者都关（只剩逐像素 DIFF/LUMA/RGB/RGBA）。

全部变体经 `qoi_decode` 往返逐字节通过（15×4=60 次）。bpp 为含 22 B 头尾的总字节折 bpp。

### 3.1 QOI 字节组成（既有 E1 统计，证明“起作用的机制”）

| 图像 | QOI bpp | RUN 字节% | INDEX 字节% | DIFF% | LUMA% | RGB% | RGBA% | RUN 像素% | INDEX 命中率（非 RUN） |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| gen/rgb/ui_3ch | 0.195 | 78.1 | 21.6 | 0.0 | 0.1 | 0.2 | 0.0 | 99.5 | 99.7 |
| gen/rgb/gradient_3ch | 5.022 | 44.8 | 0.0 | 54.6 | 0.0 | 0.6 | 0.0 | 65.6 | 0.0 |
| gen/rgb/photo_3ch | 18.010 | 0.1 | 0.2 | 3.4 | 66.8 | 29.6 | 0.0 | 0.2 | 0.4 |
| gen/rgb/alpha_4ch | 22.303 | 1.7 | 0.0 | 16.7 | 3.4 | 0.0 | 78.1 | 5.0 | 0.0 |
| gen/rgb/noise_4ch | 39.969 | 0.0 | 0.0 | 0.0 | 0.0 | 0.3 | 99.7 | 0.0 | 0.0 |
| real/win_img0/rgb24 | 5.795 | 24.1 | 18.6 | 19.3 | 28.5 | 9.5 | 0.0 | 60.5 | 34.2 |
| real/win_img28/rgb24 | 8.295 | 16.8 | 43.8 | 4.5 | 25.7 | 9.3 | 0.0 | 34.2 | 69.0 |
| real/win_img50/rgb24 | 13.929 | 5.6 | 3.9 | 10.4 | 51.3 | 28.7 | 0.0 | 17.9 | 8.3 |

（完整 11 图见 `results/qoi_chunks.csv` / TABLES 表 4。）

### 3.2 消融结果（bpp）

| 图像 | full | no_run | no_index | bare | Δ no_run | Δ no_index |
|---|---:|---:|---:|---:|---:|---:|
| gen/rgb/ui_3ch | 0.195 | 8.000 | 0.292 | 8.097 | +3998% | +49.6% |
| gen/rgb/ui_4ch | 0.195 | 8.000 | 0.292 | 8.097 | +3998% | +49.6% |
| gen/rgb/gradient_3ch | 5.022 | 8.024 | 5.022 | 8.024 | +59.8% | 0.0% |
| gen/rgb/photo_3ch | 18.010 | 18.010 | 18.049 | 18.049 | 0.0% | +0.2% |
| gen/rgb/alpha_4ch | 22.303 | 22.320 | 22.303 | 22.320 | +0.1% | 0.0% |
| gen/rgb/noise_3ch | 31.984 | 31.984 | 31.984 | 31.984 | 0.0% | 0.0% |
| real/win_img0/rgb24 | 5.795 | 9.237 | 5.834 | 9.276 | +59.4% | +0.7% |
| real/win_img28/rgb24 | 8.295 | 9.644 | 9.410 | 10.758 | +16.3% | +13.4% |
| real/win_img50/rgb24 | 13.929 | 14.575 | 14.096 | 14.741 | +4.6% | +1.2% |

（合成透明夹具的消融见第 4 节；完整 15 图见 `results/qoi_ablation_summary.csv` / TABLES 表 5。）

### 3.3 结论：优势确实主要来自像素粒度，但要分场景

1. **UI / 少色平色图：RUN 是绝对主因。** `ui_3ch` 的 RUN 块 19,981 个字节覆盖 1,043,031 个像素（RUN 像素 99.47%），**平均每个 RUN 字节覆盖 52.2 个像素**（QOI 上限 62）；RUN 只占 0.152 bpp，INDEX 占 0.042 bpp。关掉 RUN 后 bpp 从 0.195 崩到 8.000（约 41×），即使 INDEX 还在；关掉 INDEX 只到 0.292（+49.6%）。
   对比块：RGB 扫描组 16 像素有 R/G/B 三个分量块，**即使全部 RUN 也要 3 B / 16 px = 1.5 bpp 的标签底**（16 样本/块、1 B 标签、逐分量）；`ui_3ch` 还有 8.40% RAW 块（跨块边界的非均匀区域），b 档无字典 3.532 bpp。`ui_3ch` 的 QOI 0.195 比块的 1.5 bpp RUN 底线还小 7.7×，原因就是**逐像素可变长 RUN（任意起点、1 B 覆盖最多 62 px）**，不是逐像素 DIFF/LUMA。
2. **真实 `win_img0`：主要是 RUN。** 关 RUN 5.795→9.237（+59.4%），关 INDEX 只 +0.7%；块 b 档最优 7.988 仍高于 QOI，但低于关 RUN 的 QOI。说明 QOI 在此图胜过块的部分基本就是像素级 RUN。
3. **真实 `win_img28`：RUN 与 INDEX 都需要。** 关 RUN +16.3%、关 INDEX +13.4%、两个都关 10.758；块 b 档最优 8.943 落在两个单消融（9.644、9.410）之下、双消融之上 → QOI 的胜势来自逐像素 RUN 和逐像素 4 B 颜色索引的叠加。
4. **真实 `win_img50`：不是 RUN/INDEX 单项。** full 13.929；关 RUN 14.575、关 INDEX 14.096、bare 14.741，全都仍低于块 b 档最优 16.205 → QOI 的逐像素 DIFF/LUMA（LUMA 占字节 51.3%）本身也赢 b 档块；但块一旦叠加 cross+FIFO+多档位（模型 13.656）就能反超。
5. **生成 photo / noise / alpha_4ch：逐像素粒度没有贡献。** `photo_3ch` 关 RUN 0.0%、关 INDEX +0.2%；`noise` 全 0；`alpha_4ch` 0.1%/0.0%。QOI 在这几类落后不是 RUN/INDEX 粒度不够，而是**逐像素的标签/载荷摊薄差**（每像素至少 1 B 操作码，RGBA 变 alpha 时 5 B/像素的 RGBA 操作占 78.1%）。

**回答“是否由 RUN/INDEX 像素粒度导致”**：是，但有边界——**UI/少色平色图由逐像素 RUN 主导，其次是逐像素 INDEX；真实照片是逐像素 RUN + INDEX（win_img0 偏 RUN）与逐像素 DIFF/LUMA 的组合；生成 photo/noise/alpha 变化图上不是，块胜**。

## 4. 补充实验 B：透明/少色合成夹具（QOI vs 块）

既有生成集没有真正“透明 UI/图标/文字”样本（`alpha_4ch` 是平滑且逐像素变化的 alpha，QOI 必输）。因此新增 4 个**确定性合成夹具**（`synthetic_rgba.hpp`，仅探索性、不代表真实屏幕分布）：
- `syn/sprite_256`：256² RGBA，透明背景上的 8×8 平色图块（部分整块 alpha=128），中心有小块换色；
- `syn/icon_aa_128`：128² RGBA，透明背景 + 带 2 px 抗锯齿边缘的实心圆图标 + 白色内块；
- `syn/text_strip_512`：512×96 RGBA，透明背景上的 3 行伪文字笔画（多色/半透明白灰）；
- `syn/alpha_ramp_256`：256² RGBA，RGB 平滑渐变 + 连续的半透明 alpha 斜坡（反例）。

结果（bpp；QOI 含 22 B 头尾；块原型为 payload bpp，不含 32 B 头；块模型最优含跨通道+字典+多档位）：

| 图像 | QOI full | QOI no_run | QOI no_index | 块 none | 块 direct(FNV) | 块 fifo(FNV) | 块模型最优 | 赢家 |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| syn/sprite_256 | 1.219 | 8.016 | 3.425 | 25.359 | 7.178 | 2.375 | 2.354 | QOI（1.9×） |
| syn/icon_aa_128 | 0.850 | 8.266 | 2.159 | 9.387 | 6.273 | 5.711 | 5.467 | QOI（6.4×） |
| syn/text_strip_512 | 1.839 | 8.005 | 5.399 | 15.833 | 2.657 | 2.073 | 2.048 | QOI（1.1×） |
| syn/alpha_ramp_256 | 33.128 | 33.128 | 33.128 | 9.214 | 7.141 | 7.027 | 6.876 | 块（4.8×） |

解读：
- **平色/少色透明**（sprite、icon、伪文字）QOI 大胜：1.219/0.850/1.839 vs 块最优 2.354/5.467/2.048；关 RUN 后分别到 8.016/8.266/8.005，关 INDEX 到 3.425/2.159/5.399——再次证明是像素级 RUN（+INDEX）在起作用。
- **连续变化 alpha**（alpha_ramp、alpha_4ch）块大胜：QOI 的 RGBA 操作 5 B/像素且无 RUN/INDEX 可用（消融全无变化），33.128 vs 6.876；alpha_4ch 22.303 vs 12.053。
- 所以“透明图”不是一个整体结论：**平色/少色透明 → 像素 QOI；逐像素变化的半透明 → 块**。这块必须写进决策树，不能把 alpha_4ch 当作所有透明图。
- 局限：sprite 图块太小（32²）、icon 是合成几何、伪文字不是真实字体；只能证明机制，不能代替真实截图/图标/PSD 图层测试。

## 5. 补充实验 C：跨通道 + 字典 + 多档位的组合估算

方法（`block_model.cpp`）：沿用 stats_tool 的字节模型，对所有 11 张既有 RGB/RGBA（另加 4 张合成夹具）枚举：
`domain ∈ {identity, cross(G,R−G,B−G)}` × `dict ∈ {none, direct_fmix, fifo}` × `tiers ∈ {b={2,4}, c={2,3,4,5,6}, d={2,3,4,5,6,7}}`。
其中 RUN→INDEX→最小可用档→RAW，非 RUN 的 DIFF/RAW miss 才写 64 槽 16 B 字典；`direct_fmix` 为 FNV-1a 32 后接 Murmur3 fmix32 取低 6 位，FIFO 为精确扫描 64 槽；跨通道在变换域求残差与字典。
**校验：** 与既有 stats 的 E2、E2b(c/d)、E3(fmix/fifo)、E4(identity/cross、none/fmix/fifo) 逐项对照 **99/99 通过（|Δbpp|<1e-5）**，明细见 `results/validation.csv`。所以“b 档”列等于已经测过的结果，只有 c/d 档叠加是外推。

### 5.1 真实 RGB 的逐级收益（bpp）

| 步骤 | win_img0 | win_img28 | win_img50 |
|---|---:|---:|---:|
| identity / none / b（E2 基线） | 9.592 | 14.025 | 19.138 |
| identity / none / c（+3,5,6 bit 档，E2b） | 8.829 | 11.921 | 17.290 |
| cross / none / c（+跨通道） | 7.130 | 8.238 | 14.261 |
| cross / fifo / c（+FIFO 字典） | 7.047 | 7.628 | 13.836 |
| cross / fifo / d（+7 bit 档） | 6.996 | 7.587 | 13.656 |
| **QOI（参考，实测）** | **5.795** | **8.295** | **13.929** |

读数：真实 RGB 上**跨通道是最大单项**（win_img28 −3.68 bpp；win_img0 −1.70；win_img50 −3.03，均为 c 档下），其次是**多档位**（−0.76/−2.10/−1.85 bpp，均为原始域 none 对照），FIFO 只有 −0.08 ~ −0.61，7 bit 档只有 −0.04 ~ −0.18。

### 5.2 真实 RGB：QOI vs 模型最优

| 图像 | QOI | 块模型最优（cross/fifo/d） | 差值（QOI/块−1） | 赢家 |
|---|---:|---:|---:|---|
| real/win_img0/rgb24 | 5.795 | 6.996 | −17.2% | QOI |
| real/win_img28/rgb24 | 8.295 | 7.587 | +9.3% | 块 |
| real/win_img50/rgb24 | 13.929 | 13.656 | +2.0% | 块 |
| 三图几何平均 | 8.748 | 8.983 | −2.6% | QOI（微弱） |

（对照：只到 b 档实测，块 7.988/8.943/16.205，几何平均 10.50，QOI 小约 17%。）

**这张表是本评估最重要的“未知数”**：它说明块路径不是注定输给 QOI——如果把 E2b 多档位、E4 跨通道、E3 的 FIFO 三个统计结论真正合到同一实现里，块在 2/3 真实图上可能略胜。但：
- 三者从未在同一实现/基准中组合；本表只是字节模型；
- 该组合的吞吐未测（fastpath 只支持 b 档、无 transform、无多档位）；
- 跨通道 + FIFO 的编码代价（哈希/查找、每块写入）与多档位分支可能明显拖慢；E4 原型显示变换让解码约 1.2×、编码约 0.86×；FIFO 编码慢约 19%（E3）；
- 合成生成 photo 的跨通道是 +33%（E4），若开启需要编码器按内容选择；
- 因此下一阶段必须在同一原型/基准中复测该组合，才能决定“实拍 RGB 到底用像素还是块”。**在当前已测证据下，实拍 RGB 仍推荐像素 QOI。**

### 5.3 生成图与其他

- 生成 `photo_3ch/4ch`：块最优 14.029/14.559（identity + 多档位，无字典）；跨通道有害，字典无益。QOI 18.010。
- `ui_3ch/4ch`：块最优 1.502/2.002（cross+fifo+多档位）；相对无字典 3.532/4.064 大幅下降，但 QOI 0.195 仍小 7.7–10.3×。
- `gradient_3ch`：块最优 5.407（identity/direct_fmix/d，比 b 档 5.428 小）；仍不及 QOI 5.022（−7.1%）。
- `noise`：块 25.5/34.0 任何档位/字典/变换均不变；QOI 31.984/39.969。
- `alpha_4ch`：块最优 12.053（identity/direct_fmix/d）；E2b 的 7 bit 档把 A 通道的 8.20% need7 块从 RAW17 降到 T7(15 B)；QOI 22.303。
- 合成：`sprite` 块模型 2.354（cross/fifo/d）、`icon` 5.467、`text_strip` 2.048（均不敌 QOI）；`alpha_ramp` 6.876 胜 QOI 33.128。

## 6. 路线设计：帧级像素/块模式 vs 独立格式

### 6.1 四种候选形态与否决/保留

| 方案 | 内容 | 评价 | 结论 |
|---|---|---|---|
| A. RGB 仅块 | QOI Next 对 RGB/RGBA 只保留 16 样本块 | UI 0.195→1.502/2.003（7.7–10.3×）；真实 RGB b 档 5.795→7.988 等；合成透明 3/4 大败。**不可接受**（若 RGB 屏幕内容在范围内） | 否决 |
| B. 块内/样本级混用 | 每个块/样本带 mode 位或在块中嵌 QOI 码字 | 无任何内容混合数据；会破坏 16 样本几何/标签空间，增加双状态（块字典 + 像素索引）与码率开销；参考实现行数和测试组合翻倍 | 否决 |
| C. 帧级双模式（推荐） | 32 B 头 1 个保留 flag 位选整帧“块”或“逐像素 QOI 兼容”；YUV 仅块 | 零码流字节开销；解码每帧一次分支；能覆盖 UI/透明/实拍与噪声/alpha 两端；代价是约 220–290 行与规格约 +0.5–0.8 页（估算） | **主推荐（若 RGB/RGBA 留在 QOI Next 范围内）** |
| D. 独立格式/收窄 scope | QOI Next 只做块；RGB/RGBA 用已存在的 QOI 格式（或本目录的 QOI 兼容体） | 零新增参考实现行数、零头标志、零模式选择；代价是用户掌握两个格式/两个库入口，QOI Next 不再“RGB+YUV 统一” | **可行替代（若下一阶段只做 YUV 相机/视频）** |

### 6.2 帧级双模式的设计草案（供下一轮冻结，不在本轮改原型）

**头与标志**（不改变 32 B 头大小）：
- `flags` 的 bit 11（当前保留、必须 0）定义为 `codec`：0 = 块（默认，与现在完全兼容），1 = 逐像素 QOI 兼容。保留其它位为 0。
- `codec=1` 时要求：`model=0`（RGB）、`sampling=0`、`alpha ∈ {0,1}` 与 width/height 照旧；`dict=0`、`diff2=0`、`rgb_transform=0`、`pred420=0`、`long_match=0`、`tag_group=0`、`slice_rows=0`、`total_tags=0`；否则 `QN_ERR_CORRUPT/OPTION`。YUV + `codec=1` 非法。
- 头尾大小：仍是 32 B；**没有额外每帧字节**（QOI 自己的 14 B 头 + 8 B 尾不写入）。

**码字与状态（逐像素模式）**：直接采用 `third_party/qoi.h` 的语义：初值 `prev=(0,0,0,255)`；`index[64]` 全零；`hash=(3R+5G+7B+11A)&63`；每个像素：若等于 prev 则 RUN 计数（1..62，末像素/满 62 发射），否则先 flush RUN，再尝试 INDEX（4 B 索引，命中 1 B），否则写索引并选 DIFF（各 2 bit，±2）、LUMA（G 6 bit + R−G/B−G 4 bit）、RGB（4 B）或 RGBA（5 B）；3 通道时无 A。`codec=1` 的 `alpha=0/1` 决定 3/4 通道输出。规范化时以 `qoi.h` 的编码/解码循环为唯一参考，逐字节测试；不采用 QOI 文件头与尾部 `0,0,0,0,0,0,0,1`。
- 允许的 `format`：建议第一版只支持 packed RGB24 / RGBA32（其余 RGB 排列用现有装载器也能做，但会增加校验/测试面；规范阶段决定）。

**API 影响**：
- `qn_options` 增加 `uint8_t mode`（或复用 `reserved[0]`）：0=块、1=pixel QOI；可选 2=AUTO（仅编码器，编码器试/判后写 0/1）。
- `qn_info` 增加 `mode`（由 `qn_decode_info` 回填）。
- `qn_decode` / `qn_encode` 签名不变；`qn_encode_bound` 取 `max(block_bound, 32 + w*h*(ch+1))`（QOI 上界 = 每像素至多 4 通道 + 1 操作码 B，再加头；实际再加少量余量）。
- `qn_decode_slice` 对 `codec=1` 返回 `QN_ERR_OPTION`（首版不支持像素模式切片；块模式 Slice 不变）。`qn_decode` 对 pixel 模式仍校验 `dst.format` 的 model/sampling/alpha 与头一致。
- 不新增对外函数名；调用方按内容来源设置 `mode`，或让编码器 `AUTO`。

**模式选择/切换成本**：
- 码流：0 字节/帧（flag 位在现有保留位内）；解码器一次帧级分支；逐像素模式状态仅多 `64×4 B index + prev`（约 260 B 栈），比块字典 1 KiB 还小。
- 编码器：① 显式 `mode`（零成本，调用方按内容来源选，推荐先做）；② `AUTO` 试编码：两模式各编一次取小，按第 2.3 节同轮数字增加约 10–42% 编码时间（原型；fastpath photo 约 +15.5%）；③ 单遍启发式（如数 RUN 像素/唯一色）没有测量，不建议作为第一版必需。
- 解码器不允许按块切换；混合内容（截图里嵌照片）整帧只能一种模式，由编码器按整帧试编码取小或按主要面积决定。

### 6.3 复杂度/行数代价

按 `prototype/count_lines.py` 的“非空非注释 code 行”口径，`third_party/qoi.h`：

| 区段 | 原始行 | code 行 |
|---|---:|---:|
| 文件头/注释（header/docs） | 300 | 23 |
| 公共定义+小工具（defs+helpers） | 55 | 41 |
| `qoi_encode` | 131 | 111 |
| `qoi_decode` | 103 | 90 |
| stdio 读写 | 59 | 47 |
| 整个 qoi.h | 649 | 312 |

集成到 QOI Next 的估算（**估算，不是已实现**）：
- 复用 QOI 的编码循环 111 + 解码循环 90 + 公共定义 41 = 242 code 行；
- 去掉 QOI 自己的 14 B 头/8 B 尾读写、stdio（47 行不进入）与头校验约 20–35 行；
- 新增 `mode` 分派、选项一致性校验、`qn_encode_bound` 最大值、`qn_info` 回填、pixel 模式的短流程校验约 20–30 行；
- **净增约 220–290 code 行**（不含测试与 `test_proto.c` 增量；仅解码器约 100–140 行）。

预算对照：
- 块模式按 `prototype/README.md` 的裁剪估算：`.c` 约 **700–800 行**（尚未计入 E2b 多档位的额外打包/分支代码，也尚未计头文件 118 行）；当前原型实测 1507 行 `.c` + 118 行 `.h`。
- 加上像素模式 → `.c` 约 **1000–1100 行**；相对 PLAN 的 800 行（RGB 600 + YUV 200）超 **25–38%**。
- 可能的闭合方式（需 lead 决定）：① 放宽预算到约 1000 行；② 删块模式特性——最顺理成章的是删 RGB 跨通道变换（约 −26 行，实拍改由像素模式承担；E4 的跨通道收益恰好只在实拍/UI 上，而这两类由像素模式覆盖；生成 photo/alpha 跨通道反而变差）；③ 收窄为 YUV-only + 已有 QOI（方案 D，新增 0 行）。
- 规范页数：两页预算内，块模式语法已经占满；像素模式要再加 QOI 的 6 种码字表 + 索引/prev 状态规则（估计 +0.5–0.8 页，未排版），必然需要删块模式文字或扩页。**规范复杂度也是独立于行数的硬约束**。

### 6.4 与“独立格式”方案的比较

| 维度 | C 帧级双模式 | D 独立格式（QOI classic + QOI Next 块） |
|---|---|---|
| 头开销 | 0 B（复用保留位） | 各自头；QOI 原有 22 B |
| 参考实现新增 | 约 220–290 行 | QOI Next 0 行（复用现有 QOI 实现） |
| 规范 | QOI Next 两页再加约 0.5–0.8 页 | QOI Next 保持两页，QOI 规范另行已有 |
| API | 一个 `qn_encode/decode`；加 `mode` 字段 | 两个格式/库入口（或薄分派层） |
| 内容自适应 | 编码器同一入口内选模式；可试编码 | 调用方/薄分派层按格式选择；同样灵活 |
| 适用条件 | RGB/RGBA 必须作为 QOI Next 的一部分被统一支持 | 下一阶段只做 YUV 相机/视频；RGB 继续由 QOI 服务 |

## 7. 目标场景决策树与推荐

```text
输入颜色模型？
├─ YUV（I420/NV12/YUVA420P/YUV 4:4:4/4:2:2）
│    └─ 块模式（唯一路径）：16 样本块 + 多档位 + FIFO/none + 可选 Slice/SIMD；不做逐像素
│       （YUV 的 QOY 对照在真实 I420 上 bpp 也更好，但 QOY 不属于 QOI Next 码流，仅作诊断）
└─ RGB/RGBA
     ├─ 屏幕/UI/文字/图标/少色平色/平色透明 → 逐像素 QOI 模式
     │     证据：ui_3ch 0.195 vs 1.502；合成 icon 0.850 vs 5.467、sprite 1.219 vs 2.354、text_strip 1.839 vs 2.048
     ├─ 实拍/自然 RGB 照片
     │     ├─ 当前已测口径（b 档 + 已有跨通道/FIFO）→ 逐像素 QOI（三图 5.795/8.295/13.929 vs 7.988/8.943/16.205）
     │     └─ 若 cross+FIFO+多档位同实现复测成功 → 逐图二选一/试编码（模型：win0 QOI 小 17.2%；win28/50 块小 8.5%/2.0%）
     ├─ 高熵/噪声/随机（noise）→ 块模式（25.5 vs 31.984；34.0 vs 39.969；fastpath 解也更快）
     ├─ alpha 逐像素变化/平滑半透明渐变 → 块模式（alpha_4ch 12.053 vs 22.303；alpha_ramp 6.876 vs 33.128）
     ├─ 合成/逐通道独立 photo-like → 块模式（photo 14.029 vs 18.010；跨通道不要开）
     ├─ 低色数平滑渐变（gradient）→ 逐像素 QOI（5.022 vs 块 5.407）
     └─ 不确定/混合内容 → 试编码两模式取小（QOI 编码耗时约为块原型的 10–42%），或按面积/内容来源选主路径
```

| 目标场景 | 推荐模式 | 关键依据（bpp） | 吞吐依据/备注 |
|---|---|---|---|
| 桌面/移动 UI 截图、HUD、地图平涂、图表 | 逐像素 QOI | 0.195 vs 1.502；透明图标 0.850 vs 5.467 | qoipp 解 2587–3340 MP/s vs 块 fastpath ~688；QOI 也小 7–10× |
| 文字条/透明平色图层（少色） | 逐像素 QOI | 1.839 vs 2.048（合成条）；sprite 1.219 vs 2.354 | 合成夹具，非真实字体；需再拿真实图标/文字验证 |
| 实拍/自然 RGB 照片 | 逐像素 QOI（现阶段） | 5.795/8.295/13.929 vs b 档 7.988/8.943/16.205 | 若块组合复测成功，win28/50 可转块；当前不能假设 |
| 相机/YUV 4:2:0（主目标） | 块 | photo 7.128（E2b c 6.508）；真实 I420 3.986/5.458/9.011 | fastpath 2–4 G 仅在 FIFO/none+SIMD 成立；不要和像素混比 |
| 噪声/随机纹理 | 块 | 25.500 vs 31.984；34.000 vs 39.969 | 块 RAW 8.5 bit/样本（RGB 25.5 bpp）vs QOI 最坏 32 bit/像素（RGB）/40 bit/像素（RGBA） |
| 半透明渐变/逐像素 alpha 变化 | 块 | alpha_4ch 12.053 vs 22.303；alpha_ramp 6.876 vs 33.128 | QOI 的 RGBA 操作 5 B/像素，最坏 |
| 生成/逐通道独立的平滑照片 | 块 | 14.029 vs 18.010 | 跨通道开关对这种内容有害（+33%），不要默认开 |
| 平滑渐变色带（少色） | 逐像素 QOI | 5.022 vs 5.407 | QOI 解 365.9 vs 原型 49.6；块也无 fastpath 数据 |
| 低延迟/最高吞吐优先且可接受码率 | 视内容；photo/noise 可块 fastpath | 块 photo 642.6 vs QOI 182.6 解 | 但块 bpp 15.157 vs 18.010；要看是码率优先还是吞吐优先 |

## 8. 给 lead 的可执行建议

1. **先在下一阶段计划里做一个显式决策**：RGB/RGBA 是否仍属于 QOI Next 的范围？
   - 是 → 采纳 **帧级双模式**（第 6.2 节）：`flags` bit 11 = codec，0 块/1 逐像素 QOI 兼容；YUV 只块；pixel 模式复用 QOI 码字。预算需上调或删块特性（首选删 RGB 跨通道变换；也可考虑 RGB 块不承载 UI/实拍，交给像素模式）。
   - 否（下一阶段只做 YUV 相机/视频）→ 采纳 **方案 D**：QOI Next 维持纯块，RGB/RGBA 继续用 QOI（已有独立格式）。**不要**为了“统一”而把 RGB 块当唯一 RGB 路径。
2. **下一步最小实验/验证**（按优先级）：
   1) 在下一版原型中实现 `{2,3,4,5,6}` 多档位 + 跨通道 + FIFO 的组合（与 task-9 的档位实现、task-10 的热路径对齐），在同一轮基准中同时量 bpp、编/解码 MP/s；这是决定“实拍 RGB 用块还是像素”的唯一办法。
   2) 为像素模式做一个 QOI Next 头版的 QOI 编码/解码模块（可直接从 `qoi.h` 的循环改起）并验证：与 `qoi.h` 逐字节一致、截断/非法码字、`codec=1` 下的 YUV/选项拒绝。
   3) 吞吐对照补一个**优化过的 QOI 解码**（当前 qoipp 是标量参考；拿它和 SIMD 块比不公平）；或至少报告同实现/同编译条件下两者。
   4) 收集真实的 UI 截图、透明图标、文字 PNG、alpha 渐变素材（现在真实集只有 3 张壁纸，透明只有合成夹具）。
3. **不要做的事**：不要加块内/样本级模式混用；不要把 `alpha_4ch` 的块优势外推到所有透明图（平色透明是 QOI 强项）；不要把模型 d 档的 6.996/7.587/13.656 当作已测；不要把 fastpath 的 457.9 MP/s 与 7.587 bpp 拼成一个已达成事实。

## 9. 限制与未知

- 真实图只有 3 张（win_img0/win_img28 为 4K 壁纸、win_img50 仅 280×175）；不足以代表实拍、屏幕内容、透明图标。合成的 4 个透明夹具只用于机制验证，不是分布样本。
- 组合估算（c/d 档 + 跨通道 + 字典）仅字节模型：未在同一原型/基准实现；没有解码/编码周期、指令数、内存访问数据；`direct_fmix` 与 FIFO 的具体哈希/替换规则沿用 stats 约定；7 bit 档贡献很小（≤0.18 bpp 真实图、0.328 bpp alpha）且 8 bit 仍回退 RAW。
- 既有 bench 是在并发负载下跑（loadavg 1–3.7），绝对 MP/s 跨轮 ±10–20%；fastpath 是另一轮、固定布局、仅 b 档；本文所有吞吐比较只用于量级判断。
- QOI 的 `no_run`/`no_index` 消融只改发射策略，不改其他码字选择；`no_run` 时相邻重复像素在 INDEX 命中时会用 1 B INDEX 而不是 RUN，所以“关 RUN”同时移除了“任意起点、最长 62 px”的字节摊薄，这正是要验证的像素粒度的一部分。
- QOI 参考实现（`qoipp`）解码是标量实现；没有测过 SIMD/并行 QOI 解码，因此“QOI 解码比 fastpath 块慢”不代表 QOI 的上限。
- 未分析 4:4:4/4:2:2 的 RGB 之外模型；未分析混合内容（截图内嵌照片）；未分析帧级模式在 Slice/并行下的语义（本报告建议 pixel 模式暂不支持 Slice）。
- 头开销差异：QOI 总 bpp 含 22 B 头尾，块 bpp 不含 32 B 头；在 1024² 上差 0.0002 bpp、在 280×175 上差约 0.0016 bpp，不影响结论。

## 10. 文件与复现

| 路径 | 作用 |
|---|---|
| `block_model.cpp` | 组合字节模型：domain × dict × tiers（含 4 个合成夹具） |
| `qoi_ablation.cpp` | QOI RUN/INDEX 消融；QOI 参考逐字节校验；块原型 qn_encode 对照（含往返） |
| `synthetic_rgba.hpp` | 4 个确定性 RGBA 合成夹具（sprite/icon/text/alpha_ramp） |
| `run_experiments.sh` | WSL 编译/运行两个程序（构建只写 /tmp，结果写 results/） |
| `summarize.py` | 汇总既有 stats/bench/fastpath + 新结果，生成 `results/TABLES.md` 与校验清单 |
| `results/block_model.csv` | 15 图 × 2 域 × 3 字典 × 3 档位 = 270 行（含 mode 计数） |
| `results/qoi_ablation.csv` | 15 图 × 4 变体 = 60 行（含 chunk 计数、参考匹配、往返） |
| `results/qoi_vs_block_proto.csv` | 15 图 × 3 字典 × 2 变换 = 90 行（payload/总 bpp、往返） |
| `results/validation.csv` | 99 项块模型 vs 既有 stats 校验 |
| `results/master_rgb_table.csv` | 11 张既有图的 QOI/块 b 档/模型最优与赢家 |
| `results/qoi_chunks.csv`、`qoi_ablation_summary.csv`、`throughput.csv`、`qoi_linecount.csv` | 上述表格的机读版 |
| `results/TABLES.md` | 本报告所有表的汇总（含完整 11 图矩阵） |

复现：
```sh
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
bash research/qoi-next/rgb-route/run_experiments.sh
python3 -B research/qoi-next/rgb-route/summarize.py
```

复跑后三个 CSV 的 SHA-256（本次最终值）：`block_model.csv d5495f4c…`、`qoi_ablation.csv 2a3f3bbb…`、`qoi_vs_block_proto.csv 02cd0873…`。
