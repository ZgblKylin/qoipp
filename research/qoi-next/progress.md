# QOI Next 调研进度

## 2026-12-24 启动

- 读取 `qoi-next-plan.md`、`docs/qoi-next-spec.md`、README 与基准说明，确认本轮交付为调研/方案评估而非定稿规范。
- 确认 WSL 环境：Linux x86-64，GCC 16.2.1，G++ 16.2.1，16 个逻辑 CPU，约 15 GiB 内存；aarch64-linux-gnu-gcc 16.2.0 与静态 libc 可用，`-static -mcpu=cortex-a76` 的测试程序可在 `QEMU_CPU=cortex-a76` 下直接运行。
- 导出辅助真实图像 RGB24/I420/NV12 原始数据到 `bin/qoi-next-research/data/real/`，共 3 张，来源与哈希见目录内 `manifest.json`。
- 已建立时间线与任务分工：资料调研（notes）、统计分析（analysis）、纯 C 原型（prototype）、x86 基准（bench）、AArch64 验证（arm64）、综合报告与独立复核。
- 待办：资料调研与统计先并行启动；原型按 PLAN 的暂定约定实现后，bench/arm64 再消费原型接口。

## 2026-12-24 阶段 A 基线（bench）

- bench 完成 WSL 环境与 codec_compare 对照：qoypp/LZ4/qoipp 复现，环境、原始报告与复跑脚本位于 `research/qoi-next/bench/baseline/` 与 `scripts/`。
- 关键事实：本机 qoypp photo/nv12 5.900 bpp、解码约 439–510 MP/s（并发噪声下两轮差异明显）；LZ4 11.959 bpp、解码约 3,796–4,729 MP/s。qoipp photo_3ch 18.010 bpp、解码约 150 MP/s。LZ4 1.11.1 与 README 的 1.9.3 有 5 项码率不同，绝对吞吐不可与 Xeon 参考数混用。
- 可用硬件事件：perf_event_open 的 cycles/instructions/branches/branch-misses/cache 可读；无 perf CLI 与 cpufreq。后续 B 阶段可用自写计数器，但需注意 memcpy 的 `rep movsb` 指令计数不代表真实工作。
- 原型头文件 `research/qoi-next/prototype/qoi_next_proto.h` 已出现（API 初稿），待 proto 完成基线测试并通知冻结后，bench/arm64 接入。

## 2026-12-24 原型 baseline 与统计首轮完成

- proto：`research/qoi-next/prototype/qoi_next_proto.h/.c` 已可编译，公共 API v1 冻结，支持草案目标格式矩阵与全部实验开关；当前自动测试 2666 checks / 0 failures（94 合法格式往返与跨布局一致、变体选项）。正在补错误路径/非法码流/手工测试、README 与变体密度测试。ARM64 探测发现 packed 4:2:2/4:2:0+alpha 保留格式误接受，已修复。
- stats：19 张图（生成 RGB/RGBA、4:2:0 与真实 RGB/I420）核心统计核对通过，`analysis/results/` 产出 JSON/CSV 与 `TABLES.md`。关键初见：16 样本无字典基线在生成 420 photo 为 7.128 bpp（DIFF4 93.30%/RAW 6.43%，复现计划值），但在真实 I420 为 3.986/5.458/9.011 bpp，均差于 QOY 的 3.321/4.468/6.620；真实 RGB 16 样本块也差于 QOI（如 9.592 vs 5.795、14.025 vs 8.295、19.138 vs 13.929）。
- 字典：真实图命中率仅约 0.1–3%，bpp 改善很小；UI 类收益大但依赖哈希，直接映射 sum 哈希明显差，FIFO 约 1.50 vs none 3.53（ui_3ch）；哈希选择必须计入设计。
- RGB 跨通道：真实图显著降低 bpp（win_img28 14.025→9.657 无字典；+FIFO 8.943），生成 photo 因通道独立而变差，说明生成集不代表自然 RGB。2D 预测器（仅下行 Y）：真实图 Paeth 小幅最佳（约 -0.08 至 -0.14 bpp），生成 photo Average 最佳；收益有限。E8 组级重复：UI 约 68–91%，真实图 <0.9%，只对 UI/屏幕内容有价值。
- 已请 stats 补 E2b：3/5/6 bit 位宽档位对 6–7 bpp 目标的潜在贡献。

## 2026-12-24 中段决策：位宽档位与专用路径

- E2b 结果：增加 3/5/6 bit 档位（保留 2/4，6 档封顶，7/8 收益极小）可把生成 `photo` 4:2:0 从 7.128 降到 6.508 bpp；真实 `win_img28` I420 从 5.458 降到 4.704，真实 RGB 也有明显收益。把 16 样本块的固定 2/4 bit 视为不足，须把 3/5/6 档位列为下一版首要候选；该结果目前是成本模型，尚未进入原型实测。
- bench 接入原型后发现 SWAR 进位 bug，proto 已修并补回归；arm64 也发现并修复 SWAR 回绕、保留格式误接受、非 Slice 尾随字节错码。arm64 功能套件已通过：functional 72539、errors 1072、C++ 16、prototype 自测 37911 checks 全 0 fail。
- 观察到纯 C99 通用原型吞吐仅约 25–100 MP/s（包含完整格式矩阵/变体/布局通用路径），不能代表 C++14 专用优化上限，也不能直接回答计划 2,000–4,000 MP/s 目标。新增 fastpath 工作流（task-6，独立目录）实现固定 RGB24/NV12 的专用标量解码微基准，与原型、qoipp/qoypp、LZ4、memcpy 同机对照，解释差距与瓶颈。
- 资料调研完成：`notes/literature.md` 覆盖 E1–E11 映射、外部来源与 GPU 机制分析；E3 建议补『所有完整块写入字典』诊断，留待统计/报告评估。
- arm64 完成并通过最终快照：functional 73081 pass/0 fail、errors 1085 pass/0 fail、cxx 16 pass/0 fail、原型自测 37911 checks/0 failures；`research/qoi-next/arm64/REPORT.md` 记录环境（binfmt→QEMU 10.2.3）、覆盖矩阵、修复问题与限制。仅作正确性/可构建性证据，严禁用于性能结论。
- proto 完成：37911 checks（ASan+UBSan+LSan）0 失败；行数 .c 1507 + .h 118 = 1625（非空非注释），超 800 预算；README 给出裁剪到约 700–800 行的估算（仍不含 .h 且需舍弃多数实验特征），规范/参考实现预算存在实质风险。
- stats 完成：`analysis/REPORT.md` 与 results（10 JSON、12 CSV、TABLES），14/14 核对、重跑确定性通过；E3b 显示全写字典不划算（FIFO UI 明显回退），保持仅 DIFF/RAW miss 写入。E6 边界与 proto README 核对一致。
- bench 生成集 16 场景全变体完成（core_gen.json/CSV/表）；正在跑真实图（大图 3840×2400 缓存较慢）与 MT 套件。
- bench 全部完成：`bench/REPORT.md`（497 行）、19 张表、core_gen/core_real_small/core_real_big/mt_all JSON、36,800 次样本级校验通过。关键相对结果：DIFF2 必须保留；字典只在 UI/gradient 明显省码率（无字典编 1.133×/解 1.069×）；FIFO UI 最优但编码慢 19.3%、解码快 8%；RGB 变换真实图 -16%～-36% 但生成 photo +33%，不能普适默认；2D 预测器收益≤1.5% 或变差；RAW 跳步只对 noise 编码快 1.09–1.21×；长匹配 UI 码率减半但解码 0.69–0.77×，其余无效；Slice 单线程开销可忽略，8 线程中位加速 4.50–4.74×（最高 5.5×）；Tag 分组 +0.36–0.71% bps 无 CPU 收益；SWAR 中位 1.026× 不稳定；E5 8/32 块大小原型未实现，仅统计模型。测量受并发 loadavg 1.0–3.7 影响，相对值优先，绝对吞吐仅作量级。
- fastpath 完成：专用 C++14 基线解码/编码 + 4887 checks/0 failures。生成 photo/nv12（bpp 7.128，三字典模式码流相同）：通用 proto 106.5 → 专用 SIMD direct+FNV 1035、FIFO 2852、none 3547 MP/s（SSE2 主构建）；I420 none 3660；RGB24 none 642.6（SSSE3 1089/AVX2 1240），不达 2000–4000。FNV 每块约 73.6 instr 是 direct 瓶颈。真实 win_img28/nv12 最高约 1060 MP/s，UI fast-simd 2.37–2.55G 慢于标量/SWAR，因热路径只特化 DIFF4。编码 photo/nv12 none 3023 MP/s、2.65 instr/B、7.128 bpp，对 LZ4 1051 MP/s、7.55 instr/B、11.959 bpp；direct 944 MP/s；RGB 慢于 LZ4。fastpath 不含 3/5/6 bit/tiers/变换等，故与 E2b 的 6.508 bpp 不能直接拼成已达标。
- 已写最终报告草稿 `docs/qoi-next-evaluation.md`；启动独立复核（verify/task-7）。

## 2026-12-25 独立复核与定稿

- verify（task-7）完成：`research/qoi-next/verify/REVIEW.md` 记录关键数字与 `analysis/results/`、bench/fastpath JSON/CSV 逐项复核一致；在隔离 `/tmp` 构建复跑原型 test/san（37911/0）、fastpath_test（4887/0）、arm64（73081/1085/16 pass、自测37911/0）全部通过；41 个 Markdown 相对链接无断链，工作树无构建残留。
- lead 按复核意见修订最终报告：修正 UI 比较方向、限定 E6 默认字典口径、删除与 fastpath SIMD 矛盾的“未测 x86 intrinsics”、区分原型 FNV 与优化 FIFO 编码器状态、更正 7bit 收益范围与 Gradient alpha 比例、标明 4:4:4/4:2:2 仅正确性覆盖、ISA 数字标明 NV12、补充 Tag16 4K 代价、区分两种 FNV 哈希与笔误。
- 最终交付：`docs/qoi-next-evaluation.md` 与 `research/qoi-next/` 全部证据；大型构建/原始导出数据位于忽略的 `bin/qoi-next-research/`。尚未 `git add`/commit。
