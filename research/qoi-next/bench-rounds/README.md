# qoi-next 逐轮 benchmark 模板（bench-rounds）

本目录为 qoi-next 14 轮实现提供统一的逐轮实测模板：固定 29 项数据集、统一插件 C ABI、单线程随机交错计时、可选 Linux 硬件计数、按 round 配对的 bootstrap 统计与中文报告生成。模板独立于 `perf13`/`perf14` 的代码，只复用二者确定的固定数据集与口径。

## 目录

```
research/qoi-next/bench-rounds/
├── README.md
├── manifests/                  # 固定 29 项清单（rgb_main / rgba_main / i420_main / yuva_main）
└── template/
    ├── bench_plugin.h          # 插件 C ABI
    ├── driver.cpp              # C++14 计时 driver
    ├── plugins/upstream_qoi.c  # third_party/qoi.h 参考插件（RGB24/RGBA32）
    ├── plugins/upstream_qoy.c  # third_party/qoy.h 参考插件（I420/YUVA420P，布局端到端）
    ├── example_plugin_c99ref.c # c99ref12 qoi_next.h 四布局示例适配器
    ├── build_driver.sh
    ├── build_upstream.sh
    ├── build_example.sh
    ├── run_bench.sh            # flock + CPU6 串行运行包装
    ├── check_manifest.py       # manifest 路径/字节数/SHA-256 校验
    ├── analyze.py              # 统计 + REPORT.md / summary.json / summary.csv
    └── REPORT_TEMPLATE.md      # 中文报告固定骨架
```

构建与运行产物只写入 ignored 目录 `bin/qoi-next-research/build-bench-rounds/`。

## 数据集（固定 29 项）

`manifests/*.tsv` 复制自 `research/qoi-next/perf13/manifests/` 的 4 个 `*_main.tsv`，不得逐轮改动：

| 布局 | manifest | items | raw bytes |
|---|---|---:|---:|
| RGB24 | rgb_main.tsv | 7 | 25,176,552 |
| RGBA32 | rgba_main.tsv | 7 | 10,335,248 |
| I420 | i420_main.tsv | 8 | 17,011,956 |
| YUVA420P | yuva_main.tsv | 7 | 11,979,530 |
| **合计** | | **29** | **64,503,286** |

- manifest 的 `raw_path` 相对仓库根目录，raw 文件位于 ignored 的 `bin/qoi-next-research/data/` 与 `bin/qoi-next-research/build-*` 下，不随模板分发；缺失时 driver 与 `check_manifest.py` 都会失败。
- 每个 raw 文件都会校验存在性、字节数（与 manifest 的 `raw_bytes` 及布局/宽高计算值一致）和 SHA-256；每次 run 中每个 item 只计算一次 SHA-256，全部发生在计时之前。
- 校验命令：

```bash
cd <repo-root>
python3 research/qoi-next/bench-rounds/template/check_manifest.py
# 输出：每布局 items/raw_bytes 与 manifest check OK: items=29 raw_bytes=64503286
```

`check_manifest.py` 默认强制总数为 29、各布局为 7/7/8/7；如主动更换数据集可传 `--expect-total 0`。

## 插件 ABI

头文件：[`template/bench_plugin.h`](template/bench_plugin.h)。格式编号：`0=rgb24, 1=rgba32, 2=i420, 3=yuva420p`。

```c
int qnb_mask(void);       // bit0..3 编码支持；bit4..7 解码支持
const char *qnb_name(void);
const char *qnb_info(void);
int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size);
int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size);
void qnb_free(void *p);
```

- encode/decode 成功返回 0，并在 `*out`/`*out_size` 返回插件分配的整图输出；调用方只通过 `qnb_free` 释放。失败返回非 0。
- encode 的 `raw_size` 是对应布局的完整 raw 字节数（含 I420/YUVA420P 的 chroma 平面）；decode 的 `w`/`h`/`fmt` 是调用方期望的布局，插件应校验输出与之匹配。
- 插件必须自包含，不依赖 driver 的全局状态；同一 .so 可同时导出多个布局。
- `qnb_mask` 必须对称：同一布局的 encode/decode 位要么同时置位，要么同时清零；driver 对不对称 mask 直接报错。每个插件至少支持一个布局。
- 插件参数为 `label=/abs/or/relative/plugin.so`，label 在单次 run 内必须唯一，不能包含逗号或空白；driver 也接受 `--plugin label=path`。相对路径以 driver 的 cwd（仓库根）为基准。
- `upstream_qoi` 与 `upstream_qoy` 是默认配对基线 label；自定义插件 label 任意，如 `qn_r14`。

## 编译

口径：gcc/g++ `-O2`（C99/C++14），无 `-march=native`、无 SIMD 编译开关。三个脚本互不依赖，可并行构建（构建不占计时锁）。

```bash
cd <repo-root>
bash research/qoi-next/bench-rounds/template/build_driver.sh
bash research/qoi-next/bench-rounds/template/build_upstream.sh
bash research/qoi-next/bench-rounds/template/build_example.sh
```

默认输出：

```
bin/qoi-next-research/build-bench-rounds/qnb_driver
bin/qoi-next-research/build-bench-rounds/plugins/upstream_qoi.so
bin/qoi-next-research/build-bench-rounds/plugins/upstream_qoy.so
bin/qoi-next-research/build-bench-rounds/plugins/example_c99ref.so
```

每个脚本可用第一个参数指定输出目录。等价的手动命令：

```bash
g++ -O2 -std=c++14 -Wall -Wextra -o bin/qoi-next-research/build-bench-rounds/qnb_driver \
  research/qoi-next/bench-rounds/template/driver.cpp -ldl
gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra \
  -Iresearch/qoi-next/bench-rounds/template -Ithird_party \
  -o bin/qoi-next-research/build-bench-rounds/plugins/upstream_qoi.so \
  research/qoi-next/bench-rounds/template/plugins/upstream_qoi.c
gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra \
  -Iresearch/qoi-next/bench-rounds/template -Ithird_party \
  -o bin/qoi-next-research/build-bench-rounds/plugins/upstream_qoy.so \
  research/qoi-next/bench-rounds/template/plugins/upstream_qoy.c
gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra \
  -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/c99ref12 \
  -o bin/qoi-next-research/build-bench-rounds/plugins/example_c99ref.so \
  research/qoi-next/bench-rounds/template/example_plugin_c99ref.c
```

参考插件的具体口径：

- `upstream_qoi`：`third_party/qoi.h` 的 public `qoi_encode`/`qoi_decode`，RGB24（channels=3）/RGBA32（channels=4），`colorspace=QOI_SRGB(0)`，每次调用 malloc 输出。
- `upstream_qoy`：`third_party/qoy.h` 的 `qoy_encode`/`qoy_decode`，`I420=3` 通道、`YUVA420P=4` 通道，`QOY_FORMAT_YCBCR420A`，`colorspace=QOY_COLORSPACE_SRGB(0)`。采用**布局端到端**口径（同 perf14 `qoy_e2e`）：encode 计时调用内完成 planar→QOY 原生 2×2 块布局转换（含临时缓冲 malloc/free）再调用 `qoy_encode`；decode 计时调用内完成 `qoy_decode` 后再把原生块布局转回 planar（含临时缓冲）。不调用计时外 prepare/core 模式。标准 manifest 均为偶宽高，插件断言 `qoy_ycbcra_size(w,h,channels)==raw_bytes`（I420/YUVA 下原生布局字节数等于 raw 字节数），否则返回非 0。
- `example_c99ref`：设置 `QOI_NEXT_IMPLEMENTATION` 后包含 `research/qoi-next/c99ref12/qoi_next.h`；`desc.flags` 为 RGB/RGBA `0`、I420 `0`、YUVA420P `QOI_NEXT_ROW_RUN(1)`；`colorspace=0`；四布局 encode/decode 均实现。

## 运行

`run_bench.sh` 的参数为 `<out-dir> <label=so> ...`：

```bash
cd <repo-root>
OUT=bin/qoi-next-research/build-bench-rounds/round14
PLUG=bin/qoi-next-research/build-bench-rounds/plugins
bash research/qoi-next/bench-rounds/template/run_bench.sh "$OUT" \
  "upstream_qoi=$PWD/$PLUG/upstream_qoi.so" \
  "upstream_qoy=$PWD/$PLUG/upstream_qoy.so" \
  "qn_r14=$PWD/bin/qoi-next-research/build-bench-rounds/plugin_r14.so"
```

可选环境变量：

| 变量 | 默认 | 说明 |
|---|---|---|
| `ROUNDS` | 5 | 轮数（每轮 Fisher–Yates 重排所有 job） |
| `TARGET_MS` | 100 | 每个 sample 至少累计到该毫秒数 |
| `WARMUP_MS` | 100 | 每个 job 在计时轮前的 warmup 时长 |
| `SEED` | 20261229 | 洗牌与 CSV 记录的随机种子 |
| `EXTRA_ARGS` | 空 | 空格分隔的额外 driver 参数，如 `--no-hw` |
| `QNB_DRIVER` | `bin/qoi-next-research/build-bench-rounds/qnb_driver` | 可选 driver 路径覆盖，仅用于自检/调试；锁与 CPU6 口径不变 |

`run_bench.sh` 的步骤：`mkdir -p` 锁目录与输出目录 → `check_manifest.py` 校验（不占锁）→ 记录 loadavg/时间到 `run_before.txt` → 在仓库根获取 `bin/qoi-next-research/build-bench-rounds/bench.lock` 的 `flock -x` 排他锁 → `taskset -c 6` 启动 driver（driver 内部再用 `sched_setaffinity` 固定 CPU6）→ stderr/stdout 写入 `driver.log` → 释放锁 → 记录 `run_after.txt`。**flock 只包住 driver 运行**；构建可并行，但同一时刻只有一份计时任务运行在 CPU6。

一次 run 的输出目录包含：

- `verify.csv`：`label,plugin_name,item,layout,width,height,raw_bytes,stream_bytes,encode_ok,decode_ok,roundtrip_ok,status`；每个插件支持的布局逐 item 做 encode→decode→memcmp 回环，全部必须通过，否则 driver 非 0 退出。
- `stream_sizes.csv`：`label,plugin_name,item,layout,width,height,raw_bytes,stream_bytes,bits_per_pixel`，逐 plugin×item 的 raw/stream 字节。
- `raw_samples.csv`：`round,order,plugin,layout,op,items,raw_bytes,passes,elapsed_ns,mbps,instructions,cycles,hw_ok,cpu,seed,target_ms`。`raw_bytes` 是该布局每个完整 pass 的 raw 字节数（该布局全部 item 之和），`items` 是该布局的 item 数，`mbps = raw_bytes * passes * 1000 / elapsed_ns`（十进制 MB/s），`order` 是该 sample 在本轮随机顺序中的位置。
- `env.txt`：driver 构建信息、内核/CPU/主机名、pin CPU、seed、rounds/target/warmup、硬件计数可用性、manifest 与插件清单（label/path/name/mask/info）。
- `run_before.txt` / `run_after.txt`：运行前后的 UTC/本地时间与 `/proc/loadavg`。
- `driver.log`：driver 的 stderr/stdout 日志（含逐布局 manifest 检查、插件信息、验证与计时完成信息）。

计时实现要点（`driver.cpp`）：

- 所有插件×布局×操作生成 job；每个 job 先按 `--warmup-ms` warmup；每轮用 `std::mt19937_64(seed)` 驱动的 Fisher–Yates 洗牌 job 顺序，按轮记录。
- 每个 sample：`hw.arm()` → `now_ns()`（`CLOCK_MONOTONIC_RAW`）→ 至少执行 1 个完整 pass，之后每 pass 检查一次时钟，直到 `elapsed >= target_ms` → 读取硬件计数。
- 计时区间内（`do_pass`）只调用插件 `qnb_encode`/`qnb_decode` 与 `qnb_free` 释放返回内存；正常路径无 I/O、无分配（插件自身输出分配除外）、无校验、无日志。错误路径立即静默返回，由计时循环外报错退出。
- `--cpu` 默认 6；`--no-hw` 关闭硬件计数（此时 `hw_ok=0`，不报错）。

调试时可直接运行 driver（最终计时仍应走 `run_bench.sh` 以取得 flock 与 CPU6 保障）：

```bash
cd <repo-root>
bin/qoi-next-research/build-bench-rounds/qnb_driver \
  --manifests research/qoi-next/bench-rounds/manifests \
  --out-dir bin/qoi-next-research/build-bench-rounds/debug-run \
  --rounds 5 --target-ms 100 --warmup-ms 100 --seed 20261229 --cpu 6 \
  --plugin upstream_qoi=bin/qoi-next-research/build-bench-rounds/plugins/upstream_qoi.so \
  --plugin upstream_qoy=bin/qoi-next-research/build-bench-rounds/plugins/upstream_qoy.so
```

## 分析

```bash
python3 research/qoi-next/bench-rounds/template/analyze.py \
  --result-dir bin/qoi-next-research/build-bench-rounds/round14 \
  --round 14 \
  --title "qoi-next 第 14 轮 benchmark 实测报告" \
  --notes-file research/qoi-next/bench-rounds/round14-notes.md \
  --prev-summary bin/qoi-next-research/build-bench-rounds/round13
```

参数：`--result-dir`（必需）、`--round`、`--title`、`--notes-file`、`--out-report`（默认 `<result-dir>/REPORT.md`）、`--upstream-label`（覆盖所有布局的 upstream label；默认 rgb24/rgba32 → `upstream_qoi`，i420/yuva420p → `upstream_qoy`）、`--prev-summary`（可选，上一轮 `summary.json` 或其目录）、`--allow-other-dataset`（可选，关闭固定 29 项计数检查）、`--include-labels`（可选，逗号分隔）、`--exclude-labels`（可选，逗号分隔）。

`--include-labels` / `--exclude-labels` 只过滤输出中的插件行（`summary.json` 的 `rows`/`plugins`、`summary.csv`、`REPORT.md` 的主表/码流表/结论/与上一轮对比），不影响校验和统计上下文：`verify.csv`、`stream_sizes.csv`、`raw_samples.csv` 仍对完整数据校验；统计和 upstream 配对仍基于完整 `raw_samples.csv`。因此即使 upstream label 被排除，其他插件的相对 upstream 比值/CI 仍用其原始数据计算，只是 upstream 行本身不出现在输出表中（报告“与上游差距”的文字仍会引用其 median 作对照）。同时给出 include 与 exclude 时先取 include 再剔除 exclude；任一参数中出现未知 label 时以非 0 退出并列出可用 labels；过滤后无剩余 label 也会报错。示例：

```bash
# 只输出指定插件行（upstream 等未列出的插件仍可用于配对）
python3 research/qoi-next/bench-rounds/template/analyze.py \
  --result-dir bin/qoi-next-research/build-bench-rounds/round14 \
  --include-labels qn_r14,upstream_qoi,upstream_qoy
# 排除某个插件行，但保留其他插件的完整配对结果
python3 research/qoi-next/bench-rounds/template/analyze.py \
  --result-dir bin/qoi-next-research/build-bench-rounds/round14 \
  --exclude-labels example_c99ref
```

`analyze.py` 先校验 `verify.csv` 每一行必须通过（`status=ok`、`encode_ok=decode_ok=roundtrip_ok=1`、raw/stream 字节为正且与尺寸匹配），并交叉校验 `verify.csv`、`stream_sizes.csv`、`raw_samples.csv` 的 plugin×layout 集合、item 数、raw/stream 字节与 `mbps = raw_bytes*passes*1000/elapsed_ns`。任何失败都拒绝生成报告并返回非 0。输出：

- `summary.json`：标题、轮次、生成时间、bootstrap 设置、`label_filter`（include/exclude/selected）、verify 汇总、dataset 汇总、env、过滤后的插件列表与 plugin×layout×op 统计/相对 upstream 结果。`environment` 仍保留完整 env.txt。
- `summary.csv`：上述行展平（字段见文件头）。
- `REPORT.md`：中文章节：标题、结论摘要、环境与口径、验证结果、结果主表、码流大小（按布局汇总）、与上游差距、与上一轮对比（可选）、备注（`--notes-file` 内容）。主要表格列：插件、median MB/s、相对 upstream、95% bootstrap CI、更快轮数、instr/B、cycles/B、bpp、CV%。

统计定义：

- `items`：该布局的 item 数；`samples`：该 plugin×layout×op 的 sample 数（= rounds）；`raw_bytes_per_pass`：该布局每个完整 pass 的 raw 字节之和；`total_raw_bytes = Σ(raw_bytes × passes)`。
- `median_mbps`：sample MB/s 中位数；`p10_mbps`/`p90_mbps` 用线性插值分位数（与 numpy 默认一致）；`cv_pct = 样本标准差 / 均值 × 100`（样本数 <2 时为 0）。
- `instr/B`、`cycles/B`：仅取 `hw_ok=1` 的 sample，逐 sample 计算 `instructions/(raw_bytes*passes)`、`cycles/(raw_bytes*passes)`，再取中位数；无可用硬件计数时为空（报告中为 `—`）。
- `stream_bytes`：该 plugin×layout 所有 item 的 `stream_sizes.csv` 码流字节之和；`bpp = stream_bytes × 8 / 该布局全部 item 的像素总数`（bits per pixel，按插件×布局汇总）。
- 相对 upstream：同一 run 内按 round 配对 plugin 与 upstream 的 `mbps`，逐 round 得比值 `mbps_plugin / mbps_upstream`；`ratio_median` 是这些比值的中位数；95% CI 为对 round 比值做 2000 次有放回重采样的 percentile bootstrap（固定 seed 20261229）；`faster_rounds` 是比值 > 1.0 的 round 数。upstream 自身行标记为基线（比值 1.000）。
- `--prev-summary` 只做点估计对比（上一轮/本轮 median MB/s 倍率与变化百分比），不做跨 run 配对 bootstrap。

## 口径与限制

- **固定数据集**：最终计时必须覆盖 4 个 manifest 的全部 29 项；`run_bench.sh` 在运行前调用 `check_manifest.py` 强制 29 项与 7/7/8/7 计数；`analyze.py` 亦检查每个出现的布局 item 数；覆盖全部 4 布局时检查总数为 29。
- **编译**：gcc/g++ `-O2`，C99/C++14，无 `-march=native`、无显式 SIMD 编译开关；脚本不添加其他优化或目标架构参数。
- **API 口径**：只测插件 public 整图 API；encode/decode 在计时调用内自行分配整图输出，调用方在计时区间内用 `qnb_free` 释放；不测预分配/复用输出缓冲区模式。
- **计时边界**：每个 timed pass 按布局处理全部 item；计时循环内仅 codec 调用与返回内存 free，无 I/O。插件内部的临时/输出分配、布局转换（QOY e2e）与 free 计入口径，与 public API 的实际成本一致；driver 的时钟读取与循环控制也计入 elapsed 和硬件计数。
- **布局端到端**：`upstream_qoy` 明确包含 planar↔原生 QOY 2×2 块布局的转换与临时缓冲，不测预转换的 core 模式。其他插件必须按 raw 平面布局直接接受/返回整图。
- **单线程与串行**：driver 单线程；`run_bench.sh` 用 `flock` 串行化计时任务，`taskset -c 6` + `sched_setaffinity` 固定 CPU6。构建可并行。若环境没有 CPU6，`sched_setaffinity`/`taskset` 会失败并非 0 退出。
- **硬件计数**：`perf_event_open` 可能因 `perf_event_paranoid` 或容器权限被拒绝；此时 driver 不报错，样本 `hw_ok=0`，instr/B、cycles/B 为空。计数使用线程级 `PERF_TYPE_HARDWARE` 的 instructions/cycles，`exclude_kernel=1`、`exclude_hv=1`；不含内核/虚拟化，但包含计时窗口内 free、时钟读取等 harness 开销；未记录 `time_enabled`/`time_running` 的缩放（与 perf13/14 相同的限制），cycles/B 只作近似参考。
- **环境噪声**：随机交错与按轮配对用于分散漂移，但不能消除负载、频率/温控与内核调度影响；建议每轮单独运行一次、保留 `env.txt` 与 `run_before/after.txt`，跨轮对比时注意机器/编译器/负载差异。
- **数据可用性**：raw 文件位于 ignored 目录，clone 或清理后需先准备数据；manifest 中 raw 路径为仓库根相对路径，driver 必须从仓库根运行（`run_bench.sh` 已处理）。
- **统计解释**：bootstrap CI 仅反映本次 run 内按 round 的抽样波动；rounds 较少时 CI 不稳定。bpp 是码流字节/像素的汇总值，受各 item 尺寸组成影响；不同布局的 MB/s 不能直接横向比较（raw 字节定义不同），应比较同布局同操作。
- **模板范围**：不包含 qoi-next 实现本身；每轮把新实现编译为符合 ABI 的 `.so` 并以 `label=path` 加入即可。prepared/core 等特殊模式不在本模板内。

## 自检（smoke）

```bash
cd <repo-root>
S=$PWD/bin/qoi-next-research/build-bench-rounds/template-smoke
bash research/qoi-next/bench-rounds/template/build_driver.sh "$S"
bash research/qoi-next/bench-rounds/template/build_upstream.sh "$S/plugins"
bash research/qoi-next/bench-rounds/template/build_example.sh "$S/plugins"
QNB_DRIVER="$S/qnb_driver" ROUNDS=1 TARGET_MS=20 WARMUP_MS=20 \
  bash research/qoi-next/bench-rounds/template/run_bench.sh "$S/result" \
  "upstream_qoi=$S/plugins/upstream_qoi.so" \
  "upstream_qoy=$S/plugins/upstream_qoy.so" \
  "example_c99ref=$S/plugins/example_c99ref.so"
python3 research/qoi-next/bench-rounds/template/analyze.py --result-dir "$S/result" --round smoke
```

预期：`verify.csv` 覆盖 3 个插件支持的 8 个 plugin×layout 组合（upstream_qoi 2 布局、upstream_qoy 2 布局、example_c99ref 4 布局）共 29 项全部通过；16 个 job × 1 round 生成 16 行 `raw_samples.csv`；`analysis` 生成 `summary.json`、`summary.csv`、`REPORT.md`。
