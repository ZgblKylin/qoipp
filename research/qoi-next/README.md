# QOI Next 调研与评估证据索引

本目录是 [qoi-next-plan.md](../../qoi-next-plan.md) 方向的调研与方案评估证据。第一轮综合结论见 [docs/qoi-next-evaluation.md](../../docs/qoi-next-evaluation.md)，第二轮验证与 CUDA 适配见 [docs/qoi-next-validation-2.md](../../docs/qoi-next-validation-2.md)。

| 目录/文件 | 内容 |
|---|---|
| [PLAN.md](PLAN.md) | 本轮范围、暂定原型约定、实验矩阵 E1–E13、写入范围与评判标准 |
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

过程草稿、独立复核记录与运行日志已清理；复核结论已并入综合报告与各验证计数。大型原始图像与构建产物位于被 `.gitignore` 的 `/bin/` 下，不纳入版本控制；`analysis/prepare_real.py` 可重建辅助真实图原始数据。
