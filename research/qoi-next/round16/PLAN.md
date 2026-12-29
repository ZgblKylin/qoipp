# QOI Next 第 16 轮执行计划（性能-压缩率双优的新参考架构）

- 工作树：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`，分支 `feat-qoi-next`，基线 HEAD `4c15dd0`（已提交第 15 轮材料与任务约束）。
- 用户约束见 [qoi-next-plan.md](../../../qoi-next-plan.md) 顶部：以纯 C99 参考实现为开发核心，性能与压缩率均优于上游 QOI/QOY；每轮相对上游与上一轮保持帕累托改进；核心 ≤800 行、spec ≤2 页 PDF、KISS、兼容 SIMD/SIMT；QEMU 仅验证 aarch64 编译运行不作性能参考。
- 迭代前讨论：已通过 `/agy-headless` 调用 `gemini-4-neon-xhigh`（conversation `dd145109-6f2b-4d71-88be-d2df95fc1a00`），提示词与响应保存于 [agy/pre_round16_prompt.md](agy/pre_round16_prompt.md)、[agy/pre_round16_response.md](agy/pre_round16_response.md)。

## 方向（来自迭代前讨论与第 15 轮实测）

- 放弃 QNC2 线格式（仅保留 `c99ref15` 作历史对照）：第 15 轮硬门槛 FAIL，等价标量工程上限只有上游 0.28–0.53×；逐流尺寸 16 项失败（+80,101 B）。
- 采用 EX16/QNC3 架构：16 样本块 + 字节对齐载荷 + 宏组打包标签 + Offset-Binary（无 ZigZag）+ 跨行联合 LEFT/UP Zero-Run + SPARSE1/SPARSE-SMALL/SPARSE8/ESCAPE2/ESCAPE4；4:2:0/4:2:2/4:4:4 统一宏组；RGB24/RGBA32 采用 16×1 宏组 + (R-G,G,B-G)+A，B1 局部调色板（必要时 B2 字节对齐 SPARSE_INDEX）。
- 去掉 `unsigned __int128` 位流滑窗、串行 CRC32（默认无 CRC，与 QOI/QOY 同口径）、多次 realloc（单次紧上界 malloc）；保留全分辨率直通 Alpha 与隐藏 RGB。

## 并行工作流（Timeline `tree-40048afbfdf1b8f5`）

| 任务 | 负责人 | 写入范围 | 最小验收 |
|---|---|---|---|
| exp-yuv（P0，task-90） | exp16-yuv | `research/qoi-next/exp16_yuv/`、ignored `bin/qoi-next-research/build-exp16-yuv/` | I420 `i420_full320`/`i420_strat` 与 YUVA `yuva_full119`/BearSheet/newdata14 全部逐流严格小于 QOY3/QOY4；ASan/UBSan 回环；i420_strat 编 <16.5、解 <12.0 instr/B 目标 |
| exp-rgb（P1/P2，task-91） | exp16-rgb | `research/qoi-next/exp16_rgb/`、ignored `build-exp16-rgb/` | RGB `rgb_full59` 59/59、RGBA `rgba_full148`+Bear+newdata14 148/148 逐流小于 QOI；B1/B2 对照；短筛选 instr/B 目标 RGB <16.5/<12.0、RGBA <9.7/<6.2 |
| exp-port（task-92） | exp16-port | `research/qoi-next/exp16_port/`、ignored `build-exp16-port/` | CRC 三方案实测成本；aarch64 交叉编译（QEMU 可用则回环，否则说明限制）；纯 C99/行数建议 |
| ref16 | 待定 | `research/qoi-next/c99ref16/`、`research/qoi-next/qnc3-spec16/` | ≤800 counted 纯 C99 参考，八布局+NV12，独立 Python 解码交叉，2 页 PDF |
| gate16 | 待定 | `research/qoi-next/gate16/` | 上游同台、宽数据集（`bin/data`）抽检、Alpha 285/285、QEMU 仿真；报告 |
| verify16 | 待定 | `research/qoi-next/round16-verify/` | 独立重算与审计 |
| post-consult | lead | `research/qoi-next/round16/agy/` | `/agy-headless` + `gemini-4-neon-xhigh` 交叉验收 |
| finalize | lead | `docs/qoi-next-validation-16.md` | 报告、提交、清理 |

## 评测数据与口径

- 固定旧集：`research/qoi-next/perf14/manifests/` 的 `i420_strat`、`i420_full320`、`yuva_full119`、`rgb_full59`、`rgba_full148`、`bear_*`、`new4_*` 等；上游锚点与 `gate15` 相同（RGB/RGBA=`third_party/qoi.h`；I420=QOY3 e2e；YUVA420P=QOY4 e2e）。
- 新统一数据集：`bin/data/`（474 items、1,204 raw；布局计数 alpha 65、i420 400、nv12 118、nv12a 15、rgb24 292、rgba32 157、yuva420p 157），用于第 16 轮宽覆盖抽检/泛化与 NV12/NV12A 布局适配检查。
- 性能数字：原型阶段仅短筛选（标注非最终）；正式验收使用静默窗口、CPU 绑定与上游同台配对，按 `gate15` 口径计算 R 与 CI。
- 每个新语法模式必须记账 `(Δbytes, Δinstr/B, Δlines)`（KISS 准入）。
