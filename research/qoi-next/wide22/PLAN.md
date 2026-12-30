# wide22 计划与口径（第22轮 QOI Next 全量验证）

- 任务：共享任务板 task-118；Timeline tree=tree-f98d717a2e44818d；agent wide22。
- 写入范围：仅 `research/qoi-next/wide22/` 与 ignored `bin/qoi-next-research/build-wide22/`。
- 冻结实现：
  - 主核 `research/qoi-next/c99ref21_core/qoi_unified.h` + `qoi_unified_core.h`（QP，RGB/RGBA 紧排 + I444/YUVA444P 平面 API）。
  - 扩展核 `research/qoi-next/c99ref21_yuv/qoi_yuv.h`（QNC4 魔数 553f4bb6…，I420/YUVA420P/I422/YUVA422P）。
- 不修改冻结源码；不 git add/commit/stage；不启动正式静默窗口、不做性能验收。

## 验证矩阵

| 段 | 布局 | 项数 | 候选 | 上游基线 | 性质 |
|---|---|---:|---|---|---|
| QP 原生 | rgb24 292 + rgba32 157 | 449 | qpu21（c99ref21_core QP） | qoi_c（third_party/qoi.h） | 原生 |
| QNC4 原生 | i420 400 + yuva420p 157 | 557 | ref21yuv（c99ref21_yuv QNC4） | qoy_e2e（QOY3/QOY4 e2e） | 原生 |
| NV12/NV12A | nv12 118 + nv12a 15 | 133 | ref21yuv（转换后 I420/YUVA420P） | qoy_e2e（同转换输入） | 转换语义，非原生码流 |
| 宽16 合计 | 6 布局 | 1,139 | — | — | 449+557=1,006 原生 + 133 转换 |
| 派生 4:2:2 | i422 449 + yuva422p 449 | 898 | ref21yuv（QNC4） | 无（QOY 无 4:2:2） | RGB 确定性派生，非原生 |
| 444 单调 | 同源 449 | 449 | I420/I422/I444 + YUVA 各三档 | 同源聚合 | I444/YUVA444P 用冻结 c99ref21_core 平面 API |

## 方法

1. `build_wide22.sh`：严格 C99 x86-64 构建 `qpu21.so`（c99ref21_core/qpu_plugin.c）、`ref21yuv.so`（c99ref21_yuv/c99ref21_plugin.c）、上游 `qoi_c.so`/`qoy_e2e.so`；编译 wide16 通用 `wide_runner`（不修改源码）与 wide22 的 `derived_runner`、`monotonic444_ref21`；可选 aarch64 严格编译对象；记录输入 SHA-256。
2. `run_all.sh`：
   - wide16 六布局清单（research/qoi-next/wide16/manifests/）经 wide_runner 调 QP/QNC4 与上游，encode→decode 逐字节回环；nv12/nv12a 由 runner 无损 NV12↔I420 / NV12A↔YUVA420P 转换并校验 conversion_ok 与回转。
   - 派生 i422/yuva422p 经 derived_runner（直接 QNC4 API）全量回环、校验 QNC4 头（magic/flags/W/H）。
   - monotonic444_ref21：449 同源任务由 bin/data rgb24/rgba32 现场派生 I420/I422/I444/YUVA 三档，I420/I422/YUVA420P/YUVA422P 用 QNC4、I444/YUVA444P 用冻结 c99ref21_core 的 qpu_encode_planar444。
3. `analyze.py`：汇总每布局/每段字节、胜负、失败项、bpp、固定集交叉核对（perf14 14 集 vs round21 c99ref21_core bytes_summary / c99ref21_yuv verify_420）、与 wide16 历史对比、round21 422/monotonic 逐项核对；输出 `results/wide_summary.json`、`wide_summary.csv`、`wide_<layout>.json/csv`、`derived_<layout>.json/csv`、`wide22_items.csv`。

## 判据

- 1,139 宽16 项 + 898 派生 422 项全部 encode_rc=0/decode_rc=0/roundtrip_ok=1；NV12/NV12A conversion_ok=1 且回转逐字节一致；失败列表为空。
- QP 449 与 QOI 逐项胜负/总量；QNC4 557 与 QOY e2e 逐项胜负/总量，披露负项。
- 派生 898 总 stream 字节与 bpp（无 QOY422 基线，明示非原生）。
- I420(QNC4)<I422(QNC4)<I444(QP) 与 YUVA 三档聚合严格单调，逐项分数如实记录；与 round21 的 958,362,300 B 对照并解释。
