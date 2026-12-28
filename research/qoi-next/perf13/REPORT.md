# perf13 REPORT：第十三轮标量性能基线（只测不优化）

- 树 / 任务：`tree-0d5c83f0c4888f01`，`perf13`，共享 `task-73`。
- 分支基线：用户第十二轮提交 `20f0cec`；工作树起始干净。
- 范围：只写 `research/qoi-next/perf13/` 与 ignored `bin/qoi-next-research/build-perf13/`；旧目录只读；未修改正式 C99/C++/规范，未 `git add`/`git commit`/stage。
- 范围限制：只测当前四布局的标量整图参考、stream13 工程原型、原版 QOI/QOY、LZ4 Fast；无 SIMD/CUDA、无 4:4:4/4:2:2、无新解码操作码/压缩机制、无产品替换；Alpha 载荷仍为候选不冻结。**本轮不据性能结果提出编码策略采纳或优化改动建议。**

## 0. 结论摘要

所有最终计时在 **2026-12-28 04:56:01.59–05:06:10.56（Asia/Shanghai）** 的静默窗口内完成：WSL 内无其它重进程，`taskset -c 6` + `sched_setaffinity` 固定 logical CPU 6（sibling 14），单线程，24 runs、1,304 个原始样本；窗口起点/终点 loadavg 0.88/1.15，CPU6/14 利用率 0%。启动前 04:55:04–04:55:45 外部 copy799 ASan/cc1 干扰已中断并通知，**未与计时样本重叠，不计入数据**。

1. **Q1（873 vs 798）**：未发现跨四布局的普遍回退；798 在 I420 编/解和 YUVA 解上中位更快（配对速度比 873/798 = 0.825、0.904、0.946，95% bootstrap 中位 CI 均 <1）。**唯一值得复核的潜在回退是 RGB24 编码**：873 中位 91.91 MB/s vs 798 81.84 MB/s，配对速度比 1.1223（p10–p90 0.951–1.179；CI 0.986–1.166；8/12 轮 873 更快），不能当作已证实的稳定回退，也不能排除约一成的差异。RGBA 解码/RGB 解码等反向差异的 CI 均跨 1。
2. **Q2（RGBA INDEX2/REF17）**：full144 输出上，相对 formal 0x24（38,929,148 B），禁用 REF17 增 179,019 B（+0.46%），移除第二表/INDEX2 增 2,144,352 B（+5.51%）；`noindex2`（维护表但不发 INDEX2）与 `notab2` 输出流逐字节相同。时间上 formal 0x24 比 0x04 RGBA10 中位快约 4.5%（配对速度比 0x04/0x24=0.9568，CI 0.914–0.994；9/12 轮 0x24 更快）且相对 0x04 少 2,144,352 B（为 0x04 字节的 5.22%）；REF17 开关、只禁 INDEX2 选择、只移除第二表维护的配对 CI 均跨 1，**在 7 项主集和本轮精度下没有可分辨的额外编码开销，也未能单独量出显著收益**。
3. **Q3（gap8 估长/发射）**：full119 上 0x0D 比 0x15 大 473,912 B（相对 0x15 +2.1688%；0x15=21,851,087 B，0x0D=22,324,999 B）。编码时间上，仅增加估长（输出不变）即比无估长慢 12.0% 吞吐（配对速度比 0.880，CI 0.843–0.915；12/12 轮变慢）；完整 0x15 比无估长 0x0D 慢 17.5% 吞吐（0.825，CI 0.759–0.845）；相对 est-only 再慢 8.6%（0.914，CI 0.896–0.946），后者还包含发射/选码和码流变化，不能当作纯发射指令成本。
4. **Q4（stream13）**：四布局主集所有 staged/replay/WholeRaw/RowSink/chunk 输出与 798 逐字节相同且交叉解码通过。编码 replay 比 staged 中位快约 3.7%（I420，CI 1.012–1.064）和 11.3%（YUVA，CI 0.995–1.168）；解码 RowSink 相对 WholeRaw 配对中位在 −5.7%…+2.6% 吞吐之间，四项 CI 均跨 1（RowSink 回调包含逐行拷入调用方输出缓冲）；RGB 64B 小块 feed 中位慢约 11.6%（CI 0.850–0.953），YUVA 64B 慢约 3.4%（CI 0.917–1.000），4/64 KiB 与整块无可分辨差异。
5. **Q5（copy799）**：full144 确认 798 base=38,929,148 B → copy=38,796,880 B，省 132,268 B（0.3398%；137 小/7 平/0 大；r11 new25 省 5,796 B）；earlycmp 探针输出与 base 相同。编码配对速度比 copy/798=0.9761（p10–p90 0.949–1.057；CI 0.960–1.004；3/12 轮 copy 更快），早期全组上一行比较探针/798=1.0018（CI 0.979–1.030；6/12 对 6/12），**未检出额外比较的可测代价；copy799 中位约低 2.4% 吞吐但 CI 触及 1，精度不足以排除数个百分点**。
6. **Q6（同 raw 成本对照）**：相对 798，原版 C QOI 在 RGB 上 encode/decode 为 4.59×/4.64×、在 RGBA 上为 3.29×/3.71×（中位速度比）；QOY 在 I420 上为 8.73×/9.22×、在 YUVA 上为 4.37×/2.24×；LZ4 Fast（1.11.1，acceleration=1，raw block）在四布局约 8.47×–13.67× encode、14.52×–51.70× decode；stream13 约 0.64×–0.98× encode、0.94×–1.41× decode。不同格式语义/字节不等，只对照成本，不排名压缩率。

## 1. 环境、计时与统计口径

- 实际环境：Intel i9-9900K（8 核 16 逻辑，拓扑 0↔8…7↔15）的 WSL2 VM，15 GiB RAM；GCC/G++ 16.2.1；系统 liblz4 1.11.1；WSL 无 cpufreq sysfs，`/proc/cpuinfo` 仅报 3600.004 MHz，未锁频/未读真实动态频率。完整记录见 [results/environment.md](results/environment.md)。
- 编译：`-O2`；C99 插件 `-std=c99`，driver/stream13 `-std=c++14`；未加 `-march=native`，未作 -O3 对照。源码 SHA-256：c99ref12=`d8d2a977…`、c99ref11=`88eca7a0…`、c99ref10=`5842b208…`、copy799=`5dbf37e7…`、qoi.h=`34e75142…`、qoy.h=`be5bd322…`、stream13=`f2687165…`（完整见 [results/environment.md](results/environment.md)）。
- 计时：`CLOCK_MONOTONIC_RAW`；输入、流、校验全部在计时外准备/验证；计时循环内只有 codec 调用及返回内存释放，无文件/终端 I/O、无输出落盘。每个 sample 在计时循环内至少 1 个完整 pass，持续整 pass 直到 elapsed ≥ target。raw 输入按字节数计 MB/s（10^6 B/s）。
- 重复与交错：Q1–Q6 主集/消融 12 samples、400 ms/sample、warmup 400 ms/job；Q4 chunk 10 samples、300 ms/sample、warmup 300 ms；5 个 frame probe 9 samples、300 ms/sample、warmup 300 ms。每个 sample round 用固定 seed 的 Fisher–Yates 随机交错该 run 的全部 job；一个 sample 是当前 manifest 所有项的一次或多次整 pass。seed、命令、每 run 起止 loadavg 见 [results/final_runs.json](results/final_runs.json)。
- 统计：报告 median、p10/p90（线性插值）、min/max、mean、stdev、CV%、MAD%（中位绝对偏差/中位）；配对对比按同一 round 相除，给中位、p10–p90 和 10,000 次 bootstrap 的中位 95% CI（[pair_analysis.py](pair_analysis.py) → [results/pairwise_contrasts.csv](results/pairwise_contrasts.csv)）。统计脚本见 [summarize.py](summarize.py)。
- 离群/噪声：全部 1,304 个样本保留，未剔除 min/max。WSL/宿主偶发瞬态使部分 round 的多个实现同时变慢（如 `q6_rgb24` round 9 的四个实现、`frame_*` 个别 round）；多数组 CV 约 2%–13%，个别短 frame/极快操作最高约 21%–27%（最大为 `frame_rgb_photo` LZ4 encode 26.67%）。随机交错与按 round 配对使共同漂移在对比中部分抵消；CI 仍偏宽。完整离群扫描见 [results/outlier_scan.csv](results/outlier_scan.csv) / [results/pairwise_contrasts.md](results/pairwise_contrasts.md)。
- 分配口径：Q1/Q2/Q3/Q5 各 QOI Next 变体均经公开整图 API（含 `malloc/realloc` 输出与调用方 `free`）；QOI、QOY 公开 API 同样含输出分配；Q6 的 LZ4 插件用 `malloc(LZ4_compressBound)`/`malloc(raw)` 包裹后再 free；stream13 为调用方预分配 workspace/输出缓冲，codec 调用期间无 per-call 分配。Q6 中 stream13 与其它实现的分配口径因此**并不相同**，报告中明确区分，不与其它实现合并为同一分配口径。
- 最终窗口与静默检查：见 [results/environment.md](results/environment.md)。`check_quiet.sh` 记录起终点 `/proc/loadavg`、top 进程与 1 s 每 CPU 利用率；起终点 top 无重进程，CPU6/14 为 0%。所有 1,304 个样本 `cpu=6`。

## 2. 数据集（旧设计/回归集，全部非新留出）

本轮只使用既有旧设计/回归语料，不声明新留出；选择在计时前固定于 [manifests/](manifests/)（逐项 id、维度、raw 路径、字节数、SHA-256）。主集均取偶数宽高，使 QOY 的 2×2 块原生输入字节数等于平面 raw 字节数；所有 raw 大小与 SHA-256 经 [results/manifest_audit.csv](results/manifest_audit.csv) 逐项核对。

| 主集 | 项数 / raw 字节 | 分层/类别（项数） | raw 大小范围 | 成员 id |
|---|---:|---|---|---|
| RGB24 | 7 / 25,176,552 | photo 2、window 2、game 1、ui_screen 1、ui_control 1 | 1.32–6.91 MB | photo06, hphoto01, win02, win08, hgame11, r8screen07, uic000 |
| RGBA32 | 7 / 10,335,248 | old45 3、new74 3、new25 1（ui_icon/tiny_alpha/r9_alpha/char_expr/reaction_small/sysui_1080/app_graphics） | 3.6 KB–4.67 MB | real_icon_answer, r9a04, r9a13, r10a00, r10a29, r10u00, r11a03 |
| I420 | 8 / 17,011,956 | 上述 RGB 七项的 I420 版 + auto 1（photo 2/window 2/game 1/ui_screen 1/ui_control 1/auto 1） | 0.66–4.42 MB | photo06, hphoto01, win02, win08, hgame11, r8screen07, uic000, auto_cam02_f00 |
| YUVA420P | 7 / 11,979,530 | old45 3、new74 4（ui_icon/tiny_alpha/r9_alpha/char_expr/reaction_small/sysui_1080/sysui_2480） | 2.25 KB–7.44 MB | real_icon_answer, r9a04, r9a13, r10a00, r10a29, r10u00, r10u05 |

注：RGB 无 auto（该组只有 I420/nv12），RGBA/YUVA 的既有 alpha 语料类别为 ui/icon/char/system-ui，不与 RGB/I420 的照片/窗口/游戏/auto 混合；不同布局的 MB/s 不互相比较。

- 输出审计全量集：`rgba_full144`（144 项 / 313,405,260 B，old45 45 + new74 74 + new25 25）；`yuva_full119`（119 项 / 187,906,340 B，old45 45 + new74 74）。它们用于 Q2/Q3/Q5 输出字节/SHA 全量审计，不用于主时间数值。
- 单帧探针（最终实际跑 5 个）：`hphoto01` RGB 1920×1200 / 6,912,000 B；`uic000` RGB 1280×800 / 3,072,000 B；`r10u00` RGBA 1080×1080 / 4,665,600 B；`auto_cam00_f00` I420 3840×2160 / 12,441,600 B；`r10u05` YUVA 2480×1200 / 7,440,000 B。其余 3 个预声明 frame manifest 保留但未计时。
- 补充验证：`r12n00`（round12 新 4 张之一）仅用作 QOI/QOY/798 输出哈希对账，**不属于任何计时集**。

## 3. Harness、bench-only 变体与功能验证

### 3.1 Harness

- [perf_driver.cpp](perf_driver.cpp)：dlopen 统一插件；读取 manifest 与 raw；逐插件编码/自解码/可选交叉解码 + memcmp；dump 编码流用于 SHA 审计；然后按 run 的 job 列表随机交错计时。原始样本列：`round,order,label,op,format,passes,items,raw_bytes_per_pass,total_bytes,elapsed_ns,mbps,cpu,seed,target_ms`。
- 插件 ABI：[plugins/perf_plugin.h](plugins/perf_plugin.h)；QOI Next 通用包装 [plugins/perf_qn_plugin.c](plugins/perf_qn_plugin.c)（可分别 include c99ref10/11/12、copy799 或 bench-only 变体头）；上游 [plugins/perf_qoi_plugin.c](plugins/perf_qoi_plugin.c)、[plugins/perf_qoy_plugin.c](plugins/perf_qoy_plugin.c)、[plugins/perf_lz4_plugin.c](plugins/perf_lz4_plugin.c)；stream13 [plugins/perf_stream_plugin.cpp](plugins/perf_stream_plugin.cpp)。
- QOY：`QOY_FORMAT_YCBCR420A` 纯 YCbCr(A) 路径，不经过 RGB 转换；平面 raw→其原生 2×2 块布局（Y 四角 TL/BL/TR/BR，随后 Cb、Cr、A）在计时外一次性准备；I420=channels 3、YUVA=channels 4。全部主集偶宽高下 prepared 字节数==平面 raw 字节数（driver 强制检查）。
- LZ4：系统 liblz4 1.11.1 C API；raw block `LZ4_compress_fast(..., acceleration=1)`、`LZ4_decompress_safe`；encode 每次 `malloc(LZ4_compressBound)`，decode `malloc(raw_size)`，计时内 free；无 frame/checksum。LZ4 CLI 未用于计时。
- 构建脚本 [build.sh](build.sh)（全部产物在 ignored `bin/qoi-next-research/build-perf13/`）；最终计时编排 [run_final.py](run_final.py) / [run_final_measurement.sh](run_final_measurement.sh)；验证 [run_verification.sh](run_verification.sh) / [verify_outputs.py](verify_outputs.py)；manifest/变体生成 [make_manifests.py](make_manifests.py) / [make_variants.py](make_variants.py)。

### 3.2 bench-only 消融头（只在 ignored build 生成，不改正式 C99，不新增正式语法）

- RGBA 因子：`0x24` 下开/关 REF17、开/关 INDEX2（保留第二表维护）、移除第二表（保留 0x24 头且不发 INDEX2）；历史 `0x04` RGBA10（有 REF17、无第二表）及其禁 REF17；全部自编码后可被对应参考解码（0x24→正式 798，0x04→历史 c99ref10）。
- YUVA：`0x0D` 无 gap8 无估长；`0x0D` + est-only（按正式相同遍历调用 `qn_gap(NULL,…)`，结果写入 volatile sink 以保证观测、不改变输出/分支选择）；正式 `0x15`。输出经历史 c99ref10（0x0D）或正式 798（0x15）交叉解码。
- Q5：`earlycmp` 探针 = 798 + 对所有满组无条件执行上一行 memcmp（仅 y>0、hist 时；结果只在未变化 RUN 组写入 volatile sink，不改变选择/码流）；用于把“额外上一行比较”与 copy799 其余策略改动分开。
- 具体输出与 SHA 见下节；完整逐项 SHA 见 [results/output_sha256/](results/output_sha256/)。

### 3.3 功能验证（全部实际通过，0 failures）

- raw manifest 的逐项大小/SHA-256 全通过：[results/manifest_audit.csv](results/manifest_audit.csv)。
- Q1 主集四布局：873/798 编码流逐项逐字节相同，聚合 SHA-256 相同：RGB `b96ea4de…`、RGBA `0b26cd29…`、I420 `53f6fa81…`、YUVA `f85f4b43…`；两条流均经 798 交叉解码回 raw。完整值见 [results/q1_873_vs_798_outputs.csv](results/q1_873_vs_798_outputs.csv)。
- Q2 full144 输出审计：全部变体 own-decode 回环、按系列 798/c99ref10 交叉解码通过；输出字节表：[results/q2_rgba_ablation_outputs.csv](results/q2_rgba_ablation_outputs.csv)。v11_formal 与 qn798 144/144 逐项同流；v10_rgba10 与 qn10ref 144/144 同流；v11_noindex2 与 v11_notab2 逐项同流（同为 0x24）；v11_notab2 与 v10_rgba10 等长但 header/CRC 不同（0x24 vs 0x04）。
- Q3 full119：v15 与 qn798 逐项同流，且 119/119 字节与 SHA-256 对 `research/qoi-next/c99ref12/results/yuva11_actual.csv` 记录值；v0d_noest=v0d_est=qn10ref（逐项同流、交叉解码通过）。见 [results/q3_yuva_gap8_outputs.csv](results/q3_yuva_gap8_outputs.csv)。
- Q4：四布局主集 qn798 与 stream13 的 staged/replay/WholeRaw/RowSink/chunk64/4096/65536 编码流逐项相同且均经 798 交叉解码；表见 [results/q4_stream_outputs.csv](results/q4_stream_outputs.csv)。stream13 头 SHA-256 在构建与最终计时前均为 `f2687165…`。
- Q5 full144：qn798 每项字节匹配 review `actual.csv` 的 base（144/144）；earlycmp 与 base 同流；copy799 每项字节与 SHA-256 均匹配 `actual.csv`（144/144）；总字节与节省对账通过。见 [results/q5_copy799_outputs.csv](results/q5_copy799_outputs.csv)。
- Q6：四布局主集 QOI/QOY/LZ4/stream13/798 全部 own-decode memcmp 回环通过；最终 24 runs 的 verify CSV 共 480 行，`own_decode_ok` 全 1、无失败（无交叉解码的 Q6 除外）。补充 r12n00 记录核对：QOI 27,386 B / `af318a61…`、QOY4 11,849 B / `459e0b60…`、qn798 0x24 21,686 B / `7e9cb8de…`、qn798 0x15 11,399 B / `36b82348…` 全部与 round12 记录一致（[results/supp_r12n00_upstream_check.csv](results/supp_r12n00_upstream_check.csv)）；这验证了 QOI/QOY 上游插件、QOY 块布局准备及 798 输出口径。
- 所有流 dump 与验证 CSV 留在 ignored `bin/qoi-next-research/build-perf13/verification/`；审计汇总 [results/output_audit_summary.json](results/output_audit_summary.json)。

## 4. Q1：c99ref12 798 行 vs c99ref11 873 行

同输入、同公开 API、同编译选项；每布局 main 集（见 §2）；配对速度比 `873/798` 按同一 round 相除，>1 表示 873 更快。

| 布局 | 操作 | raw B | 798 中位 MB/s（p10–p90；CV%） | 873 中位 MB/s（p10–p90；CV%） | 873/798 配对中位（p10–p90） | bootstrap 95% CI | 873 更快轮数/12 |
|---|---|---:|---|---|---|---|---|
| rgb24 | encode | 25,176,552 | 81.84（74.22–95.58；10.19） | 91.91（75.06–97.34；10.62） | 1.1223（0.951–1.179） | 0.986–1.166 | 8/12 |
| rgb24 | decode | 25,176,552 | 121.66（106.86–138.96；10.64） | 118.55（101.26–124.44；11.22） | 0.9586（0.841–1.041） | 0.888–1.003 | 3/12 |
| rgba32 | encode | 10,335,248 | 312.88（299.77–319.14；2.28） | 309.96（288.45–316.43；3.65） | 0.9771（0.924–1.037） | 0.948–1.006 | 3/12 |
| rgba32 | decode | 10,335,248 | 575.42（515.32–594.44；5.98） | 592.14（553.03–625.92；6.31） | 1.0514（0.974–1.120） | 0.984–1.093 | 8/12 |
| i420 | encode | 17,011,956 | 53.97（42.83–60.23；13.88） | 43.11（38.62–49.66；11.93） | 0.8249（0.710–0.927） | 0.761–0.856 | 1/12 |
| i420 | decode | 17,011,956 | 66.70（59.88–73.93；8.83） | 58.53（52.04–66.37；11.03） | 0.9040（0.813–0.961） | 0.858–0.938 | 1/12 |
| yuva420p | encode | 11,979,530 | 254.00（206.63–265.06；11.24） | 252.85（226.61–260.73；7.75） | 0.9798（0.879–1.148） | 0.937–1.074 | 5/12 |
| yuva420p | decode | 11,979,530 | 579.24（537.31–598.02；5.90） | 533.98（498.78–578.21；10.81） | 0.9460（0.818–0.982） | 0.863–0.975 | 1/12 |

**判断**：798 相对 873 没有普遍回退。I420 编码/解码、YUVA 解码在配对轮次上均 11/12 轮 798 更快，CI 上界 <1；RGB 解码、RGBA 编码中位也偏向 798（分别 9/12、9/12 轮），YUVA 编码无可分辨差异。

**潜在回退（需保留结论不确定性）**：RGB24 编码 873 中位 91.91 vs 798 81.84 MB/s，873/798 配对中位 1.1223（p10–p90 0.951–1.179；bootstrap CI 0.986–1.166；8/12 轮 873 更快，多数轮次 +8%–18%）。CI 下限略低于 1 且含少量 qn873 慢轮（如 round 11），因此不能写“已证实回退”，但也不能排除约 10% 的 RGB 编码劣势。RGBA 解码 873/798=1.0514（CI 0.984–1.093，8/12 轮 873 更快）存在方向相反的中位差，同样未越过 1。以上仅为 7 张 RGB 主集、WSL 噪声环境下的结果；如后续单独复核 Q1，应作为新的预声明测量，不在本轮改动代码或替换基线。

## 5. Q2：RGBA 第二颜色表（INDEX2）与 REF17 的编码成本

### 5.1 输出字节与 SHA（full144，全部实际）

下表 delta 以 formal 0x24（38,929,148 B）为基准；聚合 SHA-256 为 manifest 顺序拼接流哈希，逐项 SHA 见 [results/output_sha256/q2_rgba_full144_outputs.csv](results/output_sha256/q2_rgba_full144_outputs.csv)。

| 变体 | flags | tab2 | REF17 | INDEX2 | full144 字节 | Δ字节 vs formal | Δ% vs formal | 聚合 SHA-256（前16位） |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| v11_formal | 0x24 | 开 | 开 | 开 | 38,929,148 | 0 | 0 | `80dc81a4cb5f8759…` |
| v11_noref | 0x24 | 开 | 关 | 开 | 39,108,167 | +179,019 | +0.4599% | `058863010d491d67…` |
| v11_noindex2 | 0x24 | 开（仅维护） | 开 | 关 | 41,073,500 | +2,144,352 | +5.5083% | `7646e009283cce75…` |
| v11_notab2 | 0x24 | 移除 | 开 | 关 | 41,073,500 | +2,144,352 | +5.5083% | `7646e009283cce75…` |
| v10_rgba10 | 0x04 | 移除 | 开 | — | 41,073,500 | +2,144,352 | +5.5083% | `50cc33a2582270c8…` |
| v10_noref | 0x04 | 移除 | 关 | — | 41,316,621 | +2,387,473 | +6.1329% | `dd6101e2e6cbaa79…` |

关键关系：v11_formal 与 qn798 同流；`v11_noindex2` 与 `v11_notab2` 逐项相同（同为 0x24 且不发 INDEX2）；`v10_rgba10` 与 qn10ref 同流，与 `v11_notab2` 仅布局字节/CRC 不同故**等长但 SHA 不同**。完整 64 位聚合 SHA 在 [results/q2_rgba_ablation_outputs.csv](results/q2_rgba_ablation_outputs.csv)。

### 5.2 编码时间（rgba_main，10,335,248 B，encode only，12 samples）

| 变体 | 中位 MB/s | p10–p90 | CV% | MAD% |
|---|---:|---|---:|---:|
| v11_formal | 307.31 | 279.25–312.32 | 5.18 | 1.61 |
| v11_noref | 305.89 | 249.44–313.13 | 8.68 | 1.85 |
| v11_noindex2 | 298.03 | 280.49–308.15 | 4.54 | 3.31 |
| v11_notab2 | 291.04 | 275.67–302.25 | 5.70 | 3.00 |
| v10_rgba10 | 293.22 | 272.40–302.95 | 4.12 | 1.79 |
| v10_noref | 296.97 | 282.40–308.50 | 6.49 | 2.60 |

直接配对对比（b/a 速度比；按同一 round；[results/pairwise_contrasts.csv](results/pairwise_contrasts.csv)）：

| 对比（a→b，n=12） | 对比含义 | b/a 速度中位 | p10–p90 | bootstrap CI | b 更快轮数/a 更快轮数 | 输出字节影响 |
|---|---|---:|---|---|---|---|
| formal→noref | 禁 REF17（0x24） | 0.9885 | 0.825–1.121 | 0.973–1.033 | 5/7 | 关闭 REF17：+179,019 B |
| formal→noindex2 | 保留第二表维护、禁 INDEX2 选择 | 0.9809 | 0.895–1.084 | 0.920–1.012 | 5/7 | 关闭 INDEX2：+2,144,352 B |
| noindex2→notab2 | 移除第二表维护（输出相同） | 0.9912 | 0.928–1.035 | 0.953–1.016 | 5/7 | 0 B（同流） |
| formal→notab2 | 移除第二表+INDEX2 | 0.9467 | 0.904–1.076 | 0.913–0.987 | 2/10 | +2,144,352 B |
| v10_rgba10→v10_noref | 禁 REF17（0x04） | 1.0230 | 0.935–1.088 | 0.986–1.043 | 9/3 | 关闭 REF17：+243,121 B（较 0x04） |
| formal→v10_rgba10 | 0x24（两表+REF17）vs 0x04（无第二表） | 0.9568 | 0.892–1.042 | 0.914–0.994 | 3/9 | 0x04 比 formal 大 2,144,352 B（+5.51% vs formal；formal 少 5.22% vs 0x04） |
| notab2→v10_rgba10 | 同载荷长度、只差 header/CRC | 0.9999 | 0.949–1.063 | 0.970–1.037 | 6/6 | 等长；SHA 不同 |

**解释**：
- **REF17**：关掉 REF17 使输出大 0.46%（0x24 下 +179,019 B）但在 0x24 下没有更快的可分辨证据（b/a 0.9885，CI 0.973–1.033；formal 7/12 轮更快）；0x04 下方向相反为 b/a 1.0230、CI 0.986–1.043，亦跨 1。即 REF17 的编码时间代价在本轮精度下不可分辨（若存在也小于数个百分点），且它换来了更小码流。
- **第二表+INDEX2**：0x24 formal 相对 0x04 RGBA10 多出第二表维护/INDEX2 查找，但正式 0x24 反而中位约 4.5% 更快（0x04/0x24 配对中位 0.9568，CI 0.914–0.994；formal 9/12 轮更快）并相对 0x04 少 2,144,352 B（−5.22%）；因此不能把“多了查表”直接等同于净时间代价。只禁 INDEX2 选择时（0x24→noindex2）中位约 1.9% 变慢但 CI 0.920–1.012 跨 1；只移除表维护时（noindex2→notab2，输出相同）配对中位 0.9912、CI 0.953–1.016，亦无可分辨的额外维护代价。输出字节的节省与选码/发射位数变化混杂在一起，不能把上述总差拆成互不作用的纯指令/内存增量。

## 6. Q3：YUVA gap8 估长 vs 实际发射

### 6.1 输出（full119，实际）

| 变体 | flags | gap8 | est-only | 字节 | Δ vs 0x15 | 聚合 SHA-256 |
|---|---:|---:|---:|---:|---:|---|
| v15/formal | 0x15 | 开（估长+发射） | 否 | 21,851,087 | 0 | `bb83c7ec95ee3ce87c71912282c374eda2c89265299270edea5d0db7dc3bccfa` |
| v0d_noest | 0x0D | 关 | 否 | 22,324,999 | +473,912（+2.1688%） | `6a13976f65e971c5185495ab2edc4d932c735ae55f43d8a98076da100a39dc9a` |
| v0d_est | 0x0D | 关 | 是（可观测 sink，不发射） | 22,324,999 | +473,912（+2.1688%） | `6a13976f65e971c5185495ab2edc4d932c735ae55f43d8a98076da100a39dc9a` |

v15/formal 与 qn798 相同，119/119 逐项 SHA 对 yuva11_actual.csv；0x0D 与 qn10ref 相同。v0d_est 与 v0d_noest 输出逐字节相同：估长未改变选码/发射。逐项 SHA 见 [results/output_sha256/q3_yuva_full119_outputs.csv](results/output_sha256/q3_yuva_full119_outputs.csv)。

### 6.2 编码时间（yuva_main，11,979,530 B，encode only，12 samples）

| 变体 | 中位 MB/s | p10–p90 | CV% | MAD% | 配对速度比（a→b） | p10–p90 | bootstrap CI | b 更快/a 更快（n=12） |
|---|---:|---|---:|---:|---|---|---|---|
| v0d_noest | 312.50 | 297.86–329.85 | 4.36 | 4.51 | — | — | — | — |
| v0d_est | 274.85 | 259.19–289.37 | 4.71 | 2.59 | 0.8800 vs noest | 0.829–0.927 | 0.843–0.915 | 0/12 |
| v15_formal | 256.99 | 223.67–274.25 | 8.48 | 4.67 | 0.8251 vs noest | 0.730–0.850 | 0.759–0.845 | 0/12 |
| v15_formal vs v0d_est | — | — | — | — | 0.9143 | 0.810–1.003 | 0.896–0.946 | 2/10 |

**解读**：在输出字节完全不变（v0d_noest→v0d_est）的前提下，只做正式 gap8 估长就让编码吞吐中位下降 12.0%（12/12 轮均更慢；est-only 含每块写 volatile sink 的观测成本，但 sink 只为阻止优化，估计遍历本身是正式逻辑）。完整 0x15 相对无估长 0x0D 中位慢 17.5%（12/12 轮更慢）并省 473,912 B；相对 est-only 再慢约 8.6%（10/12 轮更慢），这一段同时包含 gap8 发射、其选码对 GH/Rice/zero-RUN 的替换以及码流长度变化，**不是纯发射指令成本**。因此能下结论的是“估长两遍遍历本身在 YUVA 编码中占据可观成本（约 12% 吞吐量级，本实现含 sink 观测）”；发射的独立成本不能从本组变体精确分离。

## 7. Q4：stream13 staged/replay、WholeRaw/RowSink 与 chunk

stream13 正式平面 codec（0x01 I420、0x15 YUVA420P）只用其公开入口，未定义对照宏；RGB24/RGBA32 使用其独立 `RgbRowEncoder/RgbStreamDecoder`。四布局主集所有 stream 输出与 798 逐项逐字节相同并交叉解码通过。`RgbRowEncoder` 没有 staged/replay 双模式（仅平面 encoder 有），所以下表 staged/replay 只给 I420/YUVA；WholeRaw/RowSink 覆盖四布局。

### 7.1 编码：staged vs replay（main，encode，12 samples）

| 布局 | 模式 | 中位 MB/s | p10–p90 | CV% | MAD% | replay/staged 配对中位（p10–p90） | bootstrap CI | replay 更快轮数/12 |
|---|---|---:|---|---:|---:|---|---|---|
| i420 | staged | 57.41 | 53.49–58.15 | 3.54 | 1.17 | — | — | — |
| i420 | replay | 59.16 | 57.57–61.15 | 2.89 | 2.31 | 1.0365（0.995–1.090） | 1.012–1.064 | 9/12 |
| yuva420p | staged | 171.52 | 161.67–177.75 | 5.36 | 3.31 | — | — | — |
| yuva420p | replay | 188.77 | 168.71–197.00 | 9.09 | 5.09 | 1.1129（0.970–1.174） | 0.995–1.168 | 8/12 |

replay（不暂存前缀、重放历史）在 I420 上中位快约 3.7%、在 YUVA 上约 11.3%；I420 的 CI 下界 >1，YUVA 的 CI 略跨 1。两模式输出完全相同。本轮只测时间，不测 workspace/内存占用。

### 7.2 解码：WholeRaw vs RowSink（main，decode，12 samples）

| 布局 | 模式 | 中位 MB/s | p10–p90 | CV% | MAD% | RowSink/WholeRaw 配对中位（p10–p90） | bootstrap CI | RowSink 更快轮数/12 |
|---|---|---:|---|---:|---:|---|---|---|
| rgb24 | WholeRaw | 125.29 | 117.30–133.37 | 5.55 | 3.98 | — | — | — |
| rgb24 | RowSink | 122.81 | 114.97–129.82 | 5.52 | 2.63 | 0.9820（0.909–1.062） | 0.947–1.031 | 5/12 |
| rgba32 | WholeRaw | 642.56 | 538.31–670.45 | 10.10 | 4.39 | — | — | — |
| rgba32 | RowSink | 603.43 | 564.58–636.88 | 6.25 | 5.07 | 0.9426（0.885–1.042） | 0.918–1.023 | 4/12 |
| i420 | WholeRaw | 97.83 | 84.03–103.29 | 8.41 | 3.85 | — | — | — |
| i420 | RowSink | 101.04 | 91.88–103.51 | 9.37 | 0.58 | 1.0257（0.941–1.070） | 0.978–1.065 | 8/12 |
| yuva420p | WholeRaw | 743.98 | 705.39–810.05 | 5.78 | 3.73 | — | — | — |
| yuva420p | RowSink | 725.80 | 702.65–756.95 | 3.57 | 3.01 | 0.9738（0.924–1.056） | 0.927–1.020 | 4/12 |

RowSink 回调每次把整行拷到调用方输出缓冲（用于验证与保留输出）后计入；WholeRaw 直接写整幅输出。四布局的配对中位在 −5.7%…+2.6%，所有 bootstrap CI 跨 1；本轮未检出稳定的大幅 RowSink 额外代价，也不能排除几个百分点的差异。

### 7.3 可选：feed chunk 开销（decode，WholeRaw；RGB 与 YUVA 各 10 samples）

| 布局 | feed | 中位 MB/s | p10–p90 | CV% | MAD% | 相对整块配对中位（p10–p90） | bootstrap CI | 该 chunk 更快/base 更快（n=10） |
|---|---|---:|---|---:|---:|---|---|---|
| rgb24 | whole | 129.88 | 114.63–135.82 | 7.40 | 4.40 | — | — | — |
| rgb24 | 64 B | 112.50 | 110.03–121.30 | 5.63 | 2.89 | 0.8843（0.830–1.016） | 0.850–0.953 | 2/8 |
| rgb24 | 4 KiB | 127.25 | 122.37–134.36 | 3.87 | 2.45 | 0.9968（0.902–1.148） | 0.942–1.090 | 5/5 |
| rgb24 | 64 KiB | 134.90 | 121.54–136.85 | 6.25 | 1.56 | 1.0207（0.902–1.190） | 0.948–1.107 | 6/4 |
| yuva420p | whole | 749.63 | 688.56–800.80 | 6.68 | 6.07 | — | — | — |
| yuva420p | 64 B | 735.76 | 692.14–781.70 | 5.91 | 3.42 | 0.9657（0.900–1.029） | 0.917–1.000 | 2/8 |
| yuva420p | 4 KiB | 768.52 | 721.19–798.69 | 6.11 | 2.81 | 1.0023（0.960–1.078） | 0.968–1.048 | 5/5 |
| yuva420p | 64 KiB | 770.63 | 702.51–803.26 | 6.23 | 4.13 | 1.0004（0.944–1.101） | 0.968–1.081 | 5/5 |

chunk 测试只解码（WholeRaw）。RGB 在 64B feed 时配对中位吞吐低约 11.6%（CI 0.850–0.953；仅 2/10 轮快于整块）；YUVA 在 64B 时低约 3.4%（CI 上界 1.000）。4KiB/64KiB 对两布局均无可分辨差异。该开销包含每轮 feed 的调用/临时缓冲边界处理，对整块 feed 应理解为 stream13 内部仍按 input scratch 1024B 分段推进。

## 8. Q5：copy799 短 RUN→COPY_UP 策略 vs 798

### 8.1 输出与节省（full144，实际）

qn798 base：38,929,148 B；earlycmp：38,929,148 B（与 base 逐项同流同 SHA）；copy799：38,796,880 B（−132,268 B，占 base 的 −0.3398%）。copy799 输出 144/144 逐项字节和 SHA-256 匹配 review/copy799 actual.csv（已由 copy799 独立确认）；按组节省（review actual.csv 复算）：old45 42,895 B、primary61 80,307 B、supplement13 3,270 B、r11 new25 5,796 B；合计 137 项变小、7 项持平、0 项变大。聚合 SHA 与逐项明细见 [results/q5_copy799_outputs.csv](results/q5_copy799_outputs.csv)、[results/output_sha256/q5_copy799_full144_outputs.csv](results/output_sha256/q5_copy799_full144_outputs.csv)。

### 8.2 编码时间（rgba_main，10,335,248 B，encode only，12 samples）

| 实现 | 中位 MB/s | p10–p90 | CV% | MAD% | 配对速度比 vs 798（p10–p90） | bootstrap CI | 该实现更快轮数/12 |
|---|---:|---|---:|---:|---|---|---|
| qn798 base | 293.01 | 282.44–305.92 | 3.41 | 2.44 | 1.0000 | — | — |
| earlycmp 探针 | 294.58 | 289.91–301.82 | 1.63 | 1.21 | 1.0018（0.964–1.031） | 0.979–1.030 | 6/12 |
| copy799 | 292.62 | 273.31–300.03 | 4.09 | 2.28 | 0.9761（0.949–1.057） | 0.960–1.004 | 3/12 |

其他配对：copy799/earlycmp=0.9818（p10–p90 0.928–1.018；CI 0.952–1.015；copy 更快 4/12）。

**权衡**：
- 额外上一行比较：earlycmp 探针对所有满组（仅 y>0、row≤49152）执行上一行 memcmp，而 base798 仅在有变化组里做；该探针输出与 base 相同，配对速度比 1.0018（CI 0.979–1.030，6/12 对 6/12），**在本数据集/精度下未检出额外访存导致的可测成本**。
- copy799 总策略：相对 798 中位吞吐 0.9761（约 −2.4%，CI 0.960–1.004，9/12 轮 base 更快，CI 上界仅略高于 1），相对于 earlycmp 0.9818（CI 0.952–1.015）。点估计略偏慢，但 CI 不能排除零差或约 −4% 的差异；因此更准确的说法是“未检出明确额外上一行比较代价，copy799 总策略的编码时间差落在噪声/数个百分点范围内，未获统计上稳固的加速或减速结论”。
- 字节收益明确：132,268 B（0.3398%）；旧 45/61/13/新 25 各组具体节省见上。是否值得采纳属于策略决定；本轮不据性能数据提出采纳或改码建议。

## 9. Q6：当前标量实现 vs 原版 QOI/QOY 与 LZ4 Fast（同 raw）

所有 codec 在各自布局的同一 main 集、同一 raw 字节上计时；括注比例为相对 qn798 的同轮配对中位速度比（>1 更快）；MB/s 均为输入 raw 字节/总时间（10^6 B/s）。码流字节仅作成本上下文，不同格式语义不同，**不排名压缩率**。QOI/QOY 为 third_party `qoi.h`/`qoy.h` 的 C 实现（§3.1），QOY 为纯 YCbCrA 原生块布局；LZ4 为 1.11.1 raw block accel=1。

### 9.1 主集结果

| 布局（raw B） | 实现 | 码流总字节 | encode 中位 MB/s（p10–p90；CV%） | encode/798 | decode 中位 MB/s（p10–p90；CV%） | decode/798 |
|---|---|---:|---|---:|---|---:|
| rgb24（25,176,552） | qn798 | 5,636,732 | 91.71（83.71–98.70；7.67） | 1.000 | 137.07（107.90–143.26；12.98） | 1.000 |
| rgb24 | stream13 | 5,636,732 | 88.53（76.03–95.18；9.88） | 0.977 | 130.47（115.42–136.05；10.53） | 0.943 |
| rgb24 | qoi_c | 6,440,631 | 431.32（382.53–471.27；11.52） | 4.592 | 632.39（546.61–659.14；7.81） | 4.636 |
| rgb24 | lz4_fast | 10,257,503 | 1,161.26（961.65–1,245.54；11.71） | 12.228 | 3,863.90（3,229.88–4,085.62；9.73） | 28.767 |
| rgba32（10,335,248） | qn798 | 329,255 | 309.40（294.57–317.31；2.93） | 1.000 | 512.20（481.77–572.38；7.10） | 1.000 |
| rgba32 | stream13 | 329,255 | 229.40（194.14–243.06；8.97） | 0.748 | 654.48（562.85–697.20；7.90） | 1.283 |
| rgba32 | qoi_c | 515,474 | 989.36（914.83–1,099.26；7.32） | 3.291 | 1,918.64（1,642.89–1,958.26；6.91） | 3.714 |
| rgba32 | lz4_fast | 490,367 | 2,615.17（2,385.17–2,684.19；5.67） | 8.474 | 8,218.38（6,875.31–9,230.67；12.52） | 15.499 |
| i420（17,011,956） | qn798 | 3,803,167 | 58.37（53.23–61.01；5.31） | 1.000 | 70.63（63.21–74.06；6.97） | 1.000 |
| i420 | stream13 | 3,803,167 | 53.41（48.89–58.87；7.11） | 0.928 | 98.89（90.40–102.46；5.35） | 1.406 |
| i420 | qoy_c | 4,676,288 | 517.10（481.56–538.67；6.79） | 8.730 | 626.55（573.64–688.79；8.04） | 9.222 |
| i420 | lz4_fast | 6,984,193 | 771.59（716.13–823.66；8.54） | 13.668 | 3,585.34（3,255.25–3,817.02；7.31） | 51.703 |
| yuva420p（11,979,530） | qn798 | 367,118 | 245.65（215.83–277.30；10.78） | 1.000 | 565.34（497.44–616.58；12.77） | 1.000 |
| yuva420p | stream13 | 367,118 | 157.82（140.02–178.44；11.38） | 0.639 | 718.97（621.86–795.74；11.16） | 1.283 |
| yuva420p | qoy_c | 416,389 | 1,085.57（928.86–1,272.98；12.50） | 4.371 | 1,260.49（1,149.61–1,375.36；7.72） | 2.244 |
| yuva420p | lz4_fast | 477,602 | 2,964.33（2,583.18–3,290.65；11.06） | 11.941 | 8,607.65（5,752.60–9,764.14；21.16） | 14.522 |

配对比值 p10–p90（相对 798）补充：RGB QOI 4.10–5.31 / 4.32–5.44，LZ4 10.80–14.03 / 26.62–33.00，stream13 0.83–1.06 / 0.87–1.13；RGBA QOI 2.95–3.50 / 3.20–3.95，LZ4 7.63–9.01 / 13.32–18.35，stream13 0.66–0.80 / 1.15–1.34；I420 QOY 8.23–9.26 / 8.05–10.00，LZ4 12.18–14.15 / 45.66–58.42，stream13 0.86–1.01 / 1.36–1.55；YUVA QOY 3.89–5.28 / 2.09–2.55，LZ4 10.64–13.04 / 12.55–16.21，stream13 0.57–0.71 / 1.24–1.36。

**解读与边界**：
- 同 raw 输入下，原版 QOI/QOY/LZ4 的吞吐均远高于这些标量 QOI Next 实现（上表倍率）；stream13 是逐 token 的工程原型，编码在 RGBA/YUVA 明显慢于整图 798（0.75×/0.64×），解码在 RGBA/I420/YUVA 较快（1.28×/1.41×/1.28×），RGB 编/解与 798 接近（0.98×/0.94×）。这些是标量原型的成本数据，不作 SIMD/CUDA 或产品建议。
- QOY 在其原生块布局输入上与 798 的平面 raw 字节数相同（主集全偶宽高）；QOY 不做 RGB 转换。QOI 与 QOY 的输出码流格式不同，不能与 QN 的码流字节直接比较压缩率；LZ4 是 raw block，无图像语义。
- 分配口径差异（见 §1）：stream13 无 per-call 分配；C99 QOI Next、QOI、QOY 的公开 API 每次返回 malloc 输出并释放；LZ4 插件包含 per-call malloc/free。故 Q6 倍率是“各自惯用 API 下的成本对照”，并非完全同分配器/同格式语义的排名。
- stream 输入输出验证：QN798/stream13/QOI/QOY/LZ4 均通过整图/单帧 own-decode memcmp；所有码流大小来自实际 dump/验证 CSV，不是码率估算。

### 9.2 单帧探针：us/frame（实际，9 samples/300 ms；每帧 median）

| 帧（布局，raw B） | 实现 | 码流 B | encode µs/frame | encode MB/s | decode µs/frame | decode MB/s |
|---|---|---:|---:|---:|---:|---:|
| hphoto01 1920×1200 RGB，6,912,000 | qn798 | 138,043 | 23,806.8 | 290.34 | 12,597.3 | 548.69 |
| 同上 | qoi_c | 179,328 | 8,154.0 | 847.68 | 4,709.1 | 1,467.79 |
| 同上 | lz4_fast | 201,892 | 2,371.9 | 2,914.12 | 2,186.8 | 3,160.78 |
| 同上 | stream13 | 138,043 | 32,244.9 | 214.36 | 6,717.0 | 1,029.03 |
| uic000 1280×800 RGB，3,072,000 | qn798 | 32,262 | 9,036.3 | 339.96 | 4,757.7 | 645.69 |
| 同上 | qoi_c | 52,551 | 3,204.1 | 958.77 | 1,912.6 | 1,606.23 |
| 同上 | lz4_fast | 55,475 | 712.2 | 4,313.36 | 401.7 | 7,647.47 |
| 同上 | stream13 | 32,262 | 13,559.2 | 226.56 | 3,323.4 | 924.36 |
| r10u00 1080×1080 RGBA，4,665,600 | qn798 | 24,545 | 11,059.9 | 421.85 | 5,473.1 | 852.46 |
| 同上 | qoi_c | 40,106 | 3,687.1 | 1,265.39 | 1,679.0 | 2,778.81 |
| 同上 | lz4_fast | 46,859 | 766.2 | 6,089.04 | 315.2 | 14,801.42 |
| 同上 | stream13 | 24,545 | 15,900.6 | 293.42 | 2,474.3 | 1,885.64 |
| auto_cam00_f00 3840×2160 I420，12,441,600 | qn798 | 3,685,157 | 266,476.6 | 46.69 | 210,748.3 | 59.04 |
| 同上 | qoy_c | 4,860,526 | 27,538.6 | 451.79 | 20,614.3 | 603.54 |
| 同上 | lz4_fast | 6,565,863 | 18,299.9 | 679.87 | 3,958.6 | 3,142.96 |
| 同上 | stream13 | 3,685,157 | 275,790.5 | 45.11 | 152,543.5 | 81.56 |
| r10u05 2480×1200 YUVA，7,440,000 | qn798 | 56,047 | 12,455.3 | 597.33 | 3,832.4 | 1,941.36 |
| 同上 | qoy_c | 95,557 | 5,468.8 | 1,360.44 | 5,261.8 | 1,413.97 |
| 同上 | lz4_fast | 93,325 | 1,434.0 | 5,188.32 | 699.9 | 10,629.63 |
| 同上 | stream13 | 56,047 | 29,943.6 | 248.47 | 3,077.0 | 2,417.91 |

单帧 us/frame 随内容差异很大（如 qn798 在 hphoto01 上的 23.8 ms 与 uic000 上的 9.0 ms 不代表同一像素成本的线性缩放；hphoto01 码流仅 138 KB）。逐帧 p10–p90、CV 与相对 798 的配对比值在 [results/timing_summary.csv](results/timing_summary.csv) / [results/derived_metrics.json](results/derived_metrics.json) 中；frame probe 的 us/frame 取该 frame 单 pass 的 median。

## 10. 局限、未做与诚实边界

- 仅本 WSL2 VM / Intel i9-9900K / GCC 16.2.1 的标量 `-O2` 结果；不声称其它硬件、生产环境、固定频率或跨运行保证。WSL 无 cpufreq，无法验证睿频；未做 -O3、LTO、PGO、-march=native 或 SIMD/CUDA。
- 主集是预先固定的小型分层设计集（7–8 项，10.3–25.2 MB/布局），全部来自旧设计/回归语料，**不是新留出**，不能外推统计泛化。Q1/Q2/Q3 的时间主值只对应这些 main 集；full144/full119 只用于输出字节/SHA 审计。
- Q1 的潜在 RGB 编码差异与 Q5 的微小差都落在或接近本轮置信区间内，不能据单个中位点下强结论；Q1 也未重复 873/798 的完整 1,153 用例行为（行为等价由 c99ref12 独立验证，本轮只测 main 集）。
- 消融变体只存在 ignored build、只作测量，不改变正式 C99/C++ 或规范；0x04/0x0D 是历史语法对照，不是提议的新操作码。est-only、earlycmp 探针含为阻止编译器优化而加的 volatile sink 小开销，语义/输出已逐字节核对；它们不能当作无任何观测成本的纯函数计时。
- Q4 只测时间，不测 workspace/内存；RowSink 回调包含拷入调用方输出缓冲的 copy，chunk 测试仅 WholeRaw 解码。stream13 的 RGB/RGBA 编码为单向行流式（无 staged/replay 开关），故该对比只在 I420/YUVA 上做。
- Q6 的 stream13 使用预分配 workspace/输出缓冲，与 QOI Next/QOI/QOY/LZ4 的 per-call 分配口径不同；倍率只作成本对照，不作产品/压缩率排名。QOY 解码输出是原生块布局（与 prepared 输入 memcmp），其字节顺序不是平面 raw；主集始终同输入字节数，QOY4 在 r12n00 上的实测流与记录 SHA 一致，QOY3 共用同一块布局路径。
- 未新增解码操作码/压缩机制，未实现 4:4:4/4:2:2，未做产品替换、SIMD/CUDA；未修改或冻结 Alpha 载荷；未把设计集当新留出。

## 11. 交付物与复现

主要可跟踪文件（均在 [research/qoi-next/perf13/](.)）：

- 报告：[REPORT.md](REPORT.md)（过程草稿已清理，结论与证据以报告/results为准）。
- 源码：`perf_driver.cpp`、`plugins/*`、`make_manifests.py`、`make_variants.py`、`build.sh`、`run_verification.sh`、`verify_outputs.py`、`run_final.py`、`run_final_measurement.sh`、`summarize.py`、`derive_metrics.py`、`pair_analysis.py`、`env_snapshot.sh`、`check_quiet.sh`。
- 清单：[manifests/](manifests/) 17 个 TSV（含主集、full144、full119、5 个已计时 frame、3 个保留 frame、3 个 r12n00 补充）。
- 最终计时：[results/timing_summary.csv](results/timing_summary.csv)（120 行统计）、[results/timing_summary.json](results/timing_summary.json)、[results/raw_samples/](results/raw_samples/)（24 个原始重复 CSV，1,304 个样本）、[results/final_runs.json](results/final_runs.json)（命令/seed/每 run 环境）、[results/environment.md](results/environment.md)。
- 输出/消融审计：[results/output_audit_summary.json](results/output_audit_summary.json)、[results/q1_873_vs_798_outputs.csv](results/q1_873_vs_798_outputs.csv)、[results/q2_rgba_ablation_outputs.csv](results/q2_rgba_ablation_outputs.csv)、[results/q3_yuva_gap8_outputs.csv](results/q3_yuva_gap8_outputs.csv)、[results/q4_stream_outputs.csv](results/q4_stream_outputs.csv)、[results/q5_copy799_outputs.csv](results/q5_copy799_outputs.csv)、[results/supp_r12n00_upstream_check.csv](results/supp_r12n00_upstream_check.csv)、逐项 SHA 在 [results/output_sha256/](results/output_sha256/)、manifest raw 审计 [results/manifest_audit.csv](results/manifest_audit.csv)。
- 派生分析：[results/derived_tables.md](results/derived_tables.md)、[results/derived_metrics.json](results/derived_metrics.json)、[results/pairwise_contrasts.csv](results/pairwise_contrasts.csv)、[results/pairwise_contrasts.md](results/pairwise_contrasts.md)、[results/outlier_scan.csv](results/outlier_scan.csv)。
- ignored 构建/验证物：`bin/qoi-next-research/build-perf13/`（driver、插件、bench-only 变体头、最终 verify CSV/流 dump、构建日志、原始流环境快照）；旧目录与正式源码未改。

复现命令（worktree 根）：
```sh
python3 research/qoi-next/perf13/make_manifests.py
python3 research/qoi-next/perf13/make_variants.py
bash research/qoi-next/perf13/build.sh
bash research/qoi-next/perf13/run_verification.sh
python3 research/qoi-next/perf13/verify_outputs.py
# 只有 lead 确认静默窗口与 GO 后：
bash research/qoi-next/perf13/run_final_measurement.sh 6
python3 research/qoi-next/perf13/derive_metrics.py
python3 research/qoi-next/perf13/pair_analysis.py
```

注：本轮最终实际运行的 24 个 run/命令/seed 见 [results/final_runs.json](results/final_runs.json)；Pilot 的 3 samples/120 ms 数据只在 ignored `build-perf13/pilot/` 作校准，不混入上述最终统计。未 stage/commit。
