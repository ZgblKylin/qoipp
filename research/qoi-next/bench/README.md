# QOI Next 基准工作区（bench）

本目录是 task-4（WSL x86-64 基准、对照与候选实验）的交付目录。完整报告见 [REPORT.md](REPORT.md)，阶段 A 基线见 [baseline/STAGE_A.md](baseline/STAGE_A.md)，环境与构建见 [baseline/ENVIRONMENT.md](baseline/ENVIRONMENT.md)。

- `src/qoi_next_bench.cpp`：B 阶段 C++14 候选基准（core + MT），JSON 输出带逐样本时间、硬件计数与校验数。
- `src/bw_memcpy.cpp`：独立 memcpy 参照。
- `scripts/`：构建（`build_bench.sh`）、复跑（`run_core_gen.sh`、`run_real_and_mt.sh`、`run_bench_all.sh`）、转换与制表（`bench_json_to_csv.py`、`make_tables.py`）、阶段 A 脚本（`run_baseline.sh`、`run_readme_repro.sh`、`run_memcpy.sh`、`compare_readme.py`、`md_to_csv.py`、`collect_env.sh`）。
- `results/`：原始 JSON（`core_gen.json`、`core_real_small.json`、`core_real_big.json`、`mt_all.json`）、扁平化 CSV（`core.csv`、`mt.csv`）、运行日志与 loadavg 元数据、原型与基准二进制哈希。
- `tables/`：由 `make_tables.py` 从 CSV 生成的 Markdown 表，REPORT.md 中的表原样引用它们。
- `baseline/`：阶段 A 的 `codec_compare` 报告、CSV、memcpy JSON、环境记录、TSC 同步探针与 Xeon 对比。
- `tools/`：perf_event_open/TSC 探针源码。

复跑：在仓库工作树根目录（WSL）执行 `bash research/qoi-next/bench/scripts/run_bench_all.sh`。
