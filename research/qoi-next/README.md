# QOI Next 调研与评估证据索引

本目录是 [qoi-next-plan.md](../../qoi-next-plan.md) 方向的调研与方案评估证据。第一轮综合结论见 [docs/qoi-next-evaluation.md](../../docs/qoi-next-evaluation.md)，第二轮验证与 CUDA 适配见 [docs/qoi-next-validation-2.md](../../docs/qoi-next-validation-2.md)，第三轮验证见 [docs/qoi-next-validation-3.md](../../docs/qoi-next-validation-3.md)，第四轮验证见 [docs/qoi-next-validation-4.md](../../docs/qoi-next-validation-4.md)，第五轮验证见 [docs/qoi-next-validation-5.md](../../docs/qoi-next-validation-5.md)。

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

过程草稿、独立复核记录与运行日志已清理；复核结论已并入综合报告与各验证计数。大型原始图像与构建产物位于被 `.gitignore` 的 `/bin/` 下，不纳入版本控制；`analysis/prepare_real.py` 可重建辅助真实图原始数据。
