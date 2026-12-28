# perf14 复跑说明

第十四轮标量性能工作流；结论与数字见 [REPORT.md](REPORT.md)。
所有命令在 worktree 根目录的 WSL 中执行。探针头只在 ignored `bin/qoi-next-research/build-perf14/probes/` 生成，不纳入正式参考行数。

```sh
set -euo pipefail
python3 -B research/qoi-next/perf14/make_variants.py
python3 -B research/qoi-next/perf14/make_manifests.py
bash research/qoi-next/perf14/build.sh
# 全量正确性/输出 SHA/计数版统计。也可加 --only new4_rgba,... 先做小规模检查。
python3 -B research/qoi-next/perf14/run_verify.py --reuse
python3 -B research/qoi-next/perf14/cross_ref_check.py
python3 -B research/qoi-next/perf14/verify_timing_sets.py
python3 -B research/qoi-next/perf14/check_qoy_semantics.py
python3 -B research/qoi-next/perf14/check_upstream_known.py
# 只有 lead 发出“开始最终计时”并确认静默窗口后：
python3 -B research/qoi-next/perf14/run_final.py --suites strat
python3 -B research/qoi-next/perf14/run_final.py --suites full_refs_alpha
python3 -B research/qoi-next/perf14/analyze.py
```

 - `run_verify.py --reuse` 复用已完整产出的验证目录；原始驱动日志/verify CSV/流 dump 在 ignored `bin/qoi-next-research/build-perf14/verify/`；tracked 结果只含相对路径、口径字节和 SHA-256。
- `run_final.py` 的原始计时样本在 `results/raw_samples/*.csv`，每行是一个随机交错轮中的完整计时样本；`stream_sizes/*.csv` 是按标签汇总流字节的来源。
 - `run_final.py --suites strat` 包含四个主分层套件和四个 `ref_*_strat` 参考套件。参考套件只含 `qn_base/qn798/qn_copy799_orig/qn_merged/qn_pruned` 且只跑 `public` 模式（`qn798`、`qn_copy799_orig`、`qn_merged` 无预分配 API）；`full` 套件只含主套件（含 qn_nogap、QOY e2e、QOI/LZ4、public+prealloc）。
 - `run_final.py --suites strat` 包含四个主分层套件和四个 `ref_*_strat` 参考套件。参考套件只含 `qn_base/qn798/qn_copy799_orig/qn_merged/qn_pruned` 且只跑 `public` 模式（`qn798`、`qn_copy799_orig`、`qn_merged` 无预分配 API）；`full` 主套件去掉中间变体 `qn_common`（其 vs base/pruned 由 strat 配对给出），保留 qn_base/qn_pruned、YUVA qn_nogap、QOY e2e、QOI/LZ4、public+prealloc；`full_refs_alpha` = 四个 full 主套件 + `ref_rgba_full` + `ref_yuva_full`（public 参考）。`reffull` 可单独跑四布局 full 参考，本轮未跑 RGB/I420 的 full 参考速度。
 - `run_final.py` 在每次调用前后运行 `check_quiet.sh`，快照写入 `results/quiet_<tag>_{before,after}.txt`；`environment.json/md` 记录起止环境。
- `analyze.py` 输出 `timing_summary.csv/json`、`pairwise.csv/json`、`byte_summary.csv/json`、`gap8_summary.csv/json`、`derived_tables.md` 和 `metrics.json`。`median` 为 raw 字节口径 MB/s；`layout_mbps` 为实际 codec I/O 布局字节口径（仅 `qoy_core` 的奇数尺寸原生块填充会与 raw 不同）；`instr_per_byte`/`cycles_per_byte` 按 layout 字节计。
 - 百分比分母：`byte_summary.csv/json` 的 `saved_pct = (baseline - variant) / baseline`；copy799 以 qn798 为 baseline，gap8 以 qn_nogap 为 baseline。`verification_summary.json` 同时保留 `gap8_saved_vs_nogap_pct`（同 analyze 口径）与 `nogap_excess_vs_base_pct`（分母 base），两者不可混用。
- 硬件计数器通过 `perf_event_open` 打开用户态 instructions/cycles（exclude_kernel=1, exclude_hv=1）；原始列 `instructions,cycles,hw_ok` 保留。
- 没有 `perf` CLI 不影响计数器探测；本机 WSL 的 PMU 事件可打开。若重跑环境拒绝事件，`hw_ok=0`，分析和报告必须按不可测处理。
 - QOY 的 `qoy_core` 只在固定分层小集上计时（输入原生块布局在计时外准备、解码返回原生块）；`qoy_e2e` 在完整集和分层集上都计时，平面↔原生块转换在调用内。I420=3 通道，YUVA=4 通道；偶宽高时原生块字节数等于平面 raw，奇宽高时按 2×2 块对齐有填充。`check_qoy_semantics.py` 输出 `results/qoy_channel_check.json`。
 - `qn_merged` 现在从 `research/qoi-next/c99ref14/qoi_next.h`（799 计行八布局候选）编译；与 `review-rate13/proto` 仅头注释不同，重编译产物二进制逐字节相同。
 - `check_upstream_known.py` 对 r12n00 核对 QOI/QOY/qn_merged 记录 SHA，并核对 QOY core/e2e 流一致、qn_merged=qn_base；结果在 `results/upstream_known_check.*`。
