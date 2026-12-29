# wide16：第16轮宽数据集（bin/data）验收准备与原型抽检

- 工作树：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`），分支 `feat-qoi-next`。
- 任务板：`task-94`（tree `tree-40048afbfdf1b8f5`，tasks `gate16-pre`）。
- 写入范围：仅 `research/qoi-next/wide16/` 与 ignored `bin/qoi-next-research/build-wide16/`。`bin/data`、`perf14`、`third_party`、`exp16_*` 均只读；不做 git add/commit/stage。
- 定位：宽数据集验收准备（verification，不是正式计时）。所有原始数据来自 `bin/data`，清单中的路径均相对工作树根。

## 步骤
1. 从 `bin/data/manifest.csv` 生成 6 个布局清单（i420/rgb24/rgba32/yuva420p/nv12/nv12a），逐条核验文件存在、大小、SHA-256、布局字节公式、item 元数据一致性、重复冲突，并与 perf14 固定集求交/差。
2. 构建独立 runner（perf14 `p14_*` 插件 ABI）与上游 QOI/QOY、EX16 YUV/RGB 插件；对 6 个布局全量做 encode→decode 逐字节回环与流字节对比。NV12/NV12A 在 runner 内做 NV12↔I420、NV12A↔YUVA420P 无损转换后再走 EX16/QOY，并回转校验。
3. 输出 results JSON/CSV 与 REPORT.md；独立重算 exp16 原型报告关键数字（固定集过滤后的新跑结果 + 原型 results 重算）。
4. 可选短筛选计时（CPU5，非最终，仅作参考，不作为验收）。

## 验收口径
- 正确性：每个 item、每个参与编解码器 encode→decode 后输出与输入逐字节相同（转换布局回转后与原 raw 逐字节相同）。
- 字节对比：EX16 终稿变体（YUV=`ex16`，RGB=`ex16rgb_final`）对上游（RGB/RGBA=`qoi_c`，I420/YUVA/转换后的 NV12/NV12A=`qoy_e2e`），逐流严格更小/持平/更差分别统计；同时统计总量差与失败项。
- NV12/NV12A 口径：只做语义等价比较。runner 把 raw 半平面布局无损转为 I420/YUVA420P 后交给双方编解码器，流字节是转换后格式的流；不声明原生 NV12 码流支持。
