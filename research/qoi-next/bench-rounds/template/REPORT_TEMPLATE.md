# {{TITLE}}

> 轮次：{{ROUND}}；生成时间（UTC）：{{GENERATED_AT_UTC}}；结果目录：`{{RESULT_DIR}}`

## 1. 口径与环境

- 数据集：固定 29 项（RGB24 7、RGBA32 7、I420 8、YUVA420P 7），raw 共 {{RAW_BYTES}} 字节；4 个 manifest；路径/字节数/SHA-256 校验：{{MANIFEST_CHECK}}。
- 编译：gcc/g++ `-O2`（C99/C++14），无 `-march=native`、无 SIMD 编译开关。
- 接口与计时：public 整图 API（输出由插件分配、调用方 `qnb_free`；不测预分配模式）；单线程 pin CPU{{CPU}}；同一进程内随机交错插件×布局×操作，每轮 Fisher–Yates 重排，按 round 配对；`CLOCK_MONOTONIC_RAW`；warmup {{WARMUP_MS}} ms，每个 sample 至少 1 个完整 pass 直到 elapsed ≥ {{TARGET_MS}} ms；`MB/s = raw_bytes × passes / elapsed`；rounds={{ROUNDS}}，seed={{SEED}}。
- 串行：`run_bench.sh` 用 `flock` 独占 `bench.lock` 后运行 driver；计时固定 CPU{{CPU}}，构建可并行。
- 硬件计数：`perf_event_open` instructions/cycles（exclude_kernel=1、exclude_hv=1）；hw_available={{HW_AVAILABLE}}；仅 `hw_ok=1` 样本计入 instr/B、cycles/B（分母 raw_bytes × passes，含 free/计时等 harness 开销）。
- 环境：{{ENV_TABLE}}
- 插件：

{{PLUGIN_TABLE}}

- 运行前后快照（loadavg/时间）：{{LOADAVG_BEFORE}} → {{LOADAVG_AFTER}}

## 2. 验证

- `verify.csv`：{{VERIFY_ROWS}} 行全部通过（encode_ok=1、decode_ok=1、roundtrip_ok=1、status=ok）；每项执行 encode → decode → 与 raw 字节 memcmp 回环。
- `stream_sizes.csv`：{{STREAM_ROWS}} 行，逐 plugin×item 记录 raw/stream 字节。
- driver 在计时前校验 raw 存在性、字节数与 SHA-256；任何校验失败 driver 以非 0 退出，analyze 仅在 `verify.csv` 全通过时生成报告。

### 数据集覆盖

{{DATASET_TABLE}}

### 码流大小（按布局汇总）

{{STREAM_TABLE}}

## 3. 结果主表

说明：每个布局/操作列出全部插件；相对 upstream 为同一 run 内按 round 配对的 MB/s 比值中位数，95% CI 为按 round 的 percentile bootstrap（seed={{BOOT_SEED}}，{{BOOT_RESAMPLES}} 次重采样）；bpp 为该插件×布局码流总字节×8/总像素数；instr/B、cycles/B 只在 `hw_ok=1` 时计算。

{{RESULT_TABLES}}

## 4. 与上游差距

{{UPSTREAM_GAP}}

## 5. 结论与限制

- 结论：{{CONCLUSIONS}}
- 限制：{{LIMITATIONS}}
- 与上一轮对比（可选）：{{PREV_ROUND_COMPARISON}}

## 备注

{{NOTES}}
