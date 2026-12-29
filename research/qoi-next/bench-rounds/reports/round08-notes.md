### 本组与 label 归属
- 本报告为**第 7–8 轮同一次 run**（结果目录 `research/qoi-next/bench-rounds/results/rounds07-08/`）的统计输出；全部 6 个插件（含 upstream 两个基线）在同一次 driver 进程中随机交错计时，按 round 配对。
- **第 8 轮主实现 label**：`r08_rgb8`（plugin name `rgb8`，RGB24 only）、`r08_yuv8`（`yuv8`，I420 only），两者为相互独立的 `.so`。
- **同 run 对照**：`r07_w8`（第 7 轮 rate8，RGB24 W8 主口径）、`r07_gw8`（第 7 轮 rate8，RGB24 GW8 变体；I420 路径与 W8 等价）作为对方轮次插件保留在全部表格中；`upstream_qoi`（RGB24/RGBA32）、`upstream_qoy`（I420/YUVA420P）为基线。

### 实测日期、环境、工具链与统一口径
- **实测日期/环境**：2026-12-29（Asia/Shanghai）；driver `timestamp_utc=2026-12-28T18:32:52Z`；run_before（18:32:31Z）loadavg=`2.11 0.97 0.64`；run_after（18:33:10Z）loadavg=`2.06 1.10 0.70`。
- **主机/系统**：WSL2，`Linux 6.18.58.1-microsoft-standard-WSL2 x86_64`，hostname `Desktop-ZgblKylin`，CPU `Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz`，nproc=16；driver 固定 CPU6（`taskset -c 6` + `sched_setaffinity`），`run_bench.sh` 以 `flock` 独占 `bench.lock` 串行计时。
- **工具链**：gcc/g++ `(GCC) 16.2.1 20260810`，Python `3.14.10`；driver 为现成 `bin/qoi-next-research/build-bench-rounds/qnb_driver`（`driver_build_compiler=16.2.1 20260810`，build `Dec 29 2026 02:27:56`），upstream 插件为现成 `plugins/upstream_qoi.so`、`plugins/upstream_qoy.so`，本次未改动 template/manifests/已有源码。
- **统一配置**：`ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229`；固定 29 项数据集（RGB24 7 项/25,176,552 B；RGBA32 7 项/10,335,248 B；I420 8 项/17,011,956 B；YUVA420P 7 项/11,979,530 B；raw 合计 64,503,286 B），manifest 尺寸/SHA-256 校验通过；随机交错 Fisher–Yates(seed) 按 round 配对，`CLOCK_MONOTONIC_RAW`。
- **硬件计数**：`hw_requested=1`、`hw_available=1`；`perf_event_open` PERF_TYPE_HARDWARE instructions/cycles（exclude_kernel=1、exclude_hv=1），100/100 样本 `hw_ok=1`，无硬件计数不可用异常。instr/B、cycles/B 仅作近似参考（包含计时窗口内 free/时钟读取）。
- **校验**：`verify.csv` 共 74 行全部 `status=ok`（encode_ok=decode_ok=roundtrip_ok=1，逐项 encode→decode→memcmp 回环）：upstream_qoi 14（RGB24 7 + RGBA32 7）、upstream_qoy 15（I420 8 + YUVA420P 7）、r07_w8 15（RGB24 7 + I420 8）、r07_gw8 15（RGB24 7 + I420 8）、r08_rgb8 7（RGB24 7）、r08_yuv8 8（I420 8）。`raw_samples.csv` 100 行 = 20 jobs × 5 rounds。
- **上游基线口径**：upstream_qoi = `third_party/qoi.h` public `qoi_encode/qoi_decode`（RGB24/RGBA32，sRGB colorspace=0，每次调用 malloc）；upstream_qoy = `third_party/qoy.h` YCbCrA，I420/YUVA420P 布局端到端（计时调用内含 planar↔原生 2×2 块转换与临时缓冲 malloc/free，colorspace=sRGB）。

### 第 8 轮源文件、配置与编译
- **rgb8**：源文件 `research/qoi-next/rgb8/qn_rgb8.hpp`（命名空间 `qnrgb8`，C++17 scalar）；适配器 `research/qoi-next/bench-rounds/adapters/round08/r08_rgb8.cpp`。
  - **配置/flags**：仅 RGB24（layout 0）；唯一正式 v1 profile `FLAG_GROUP8=0x01`（8 像素组：GW8 / 长 RUN / MASK+QOI / COPY_UP，内部常量 `kCopyUpBudget=49152`、`kRunMaxGroups=256`）；无 policy/dict/unpack/options 开关。码流 = **20 B header + 12 B tail**（payload_bits + payload CRC32；header 带 CRC32）。decode 为整图 `qnrgb8::decode`（fast path 尾校验 + fallback）。
  - **流式编码接法**：按任务要求 adapter 内部把整图 raw 拆行：`Encoder::begin(Sink,w,h)` → 逐行 `push_row(raw + y*w*3, w*3)`（h 次）→ `finish()`，整图编码的全部 push_row+finish 均在一个计时 `qnb_encode` 调用内。输出经 `Sink::write` 回调写入 adapter 的 `malloc/realloc` 增长缓冲：初始容量 `raw_size + raw_size/8 + 4096`，不足时按 `1.5x+4096` 增长，容量不收缩。decode：按 `raw_size=w*h*3` 精确 `malloc`，调用 `qnrgb8::decode` 后校验 `raw_len` 及 header 中 width/height 与请求一致。`qnb_free=free`。
  - **是否 SIMD**：**否**（源码无 intrinsics/向量 pragma；无 `-march=native`、无 ISA/SIMD 开关）。
  - **编译**：`g++ -O2 -fPIC -shared -Wall -Wextra -DNDEBUG -std=c++17 -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/rgb8 -o bin/qoi-next-research/build-bench-rounds/groups/g4/plugins/r08_rgb8.so research/qoi-next/bench-rounds/adapters/round08/r08_rgb8.cpp`（`-std=c++17 -DNDEBUG` 与 `rgb8/build.sh` 官方口径一致；C++17 原因：该头按 C++17 编写/构建）。
  - **支持布局/mask**：`mask=0x11` → 仅 RGB24 encode+decode；**RGBA32/I420/YUVA420P N/A**。
- **yuv8**：源文件 `research/qoi-next/yuv8/src/yuv8_codec.hpp`（命名空间 `yuv8`，scalar）；适配器 `research/qoi-next/bench-rounds/adapters/round08/r08_yuv8.cpp`。
  - **配置/flags/limits**：仅 I420（layout 0）；`encodeI420(w,h,RowSource&,ByteSink&,CodecLimits{},nullptr)` 与 `decodeI420(stream,size,ByteSink&,CodecLimits{},nullptr)`，使用默认 `CodecLimits{max_dimension=65536, max_raw_bytes=256MiB}`；码流 flags=0，**20 B header + 12 B tail + CRC32**（header 含 raw_bytes）。无 policy/dict/unpack 开关。
  - **整图适配**：`RowSource::read` 按实现顺序从整图 planar I420 逐行供给（Y 行，再 U 行，再 V 行，共 w*h + 2*ceil(w/2)*ceil(h/2) 字节，与 `encodeI420` 读取顺序严格一致），读完校验剩余为 0；编码 `ByteSink` 为 `malloc/realloc` 增长缓冲（初始 `raw_size + raw_size/16 + 4096`，按 `1.5x+4096` 增长）。解码 `ByteSink` 直接写入预分配精确 raw 大小的缓冲区（带越界检查），decode 成功后校验 header width/height 与请求一致。**`CodecError` 及 `std::exception` 均被捕获并转为非 0 返回**；`qnb_free=free`。
  - **是否 SIMD**：**否**（纯标量源码；无 `-march=native`、无 ISA/SIMD 开关）。
  - **编译**：`g++ -O2 -fPIC -shared -Wall -Wextra -DNDEBUG -std=c++20 -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/yuv8/src -o bin/qoi-next-research/build-bench-rounds/groups/g4/plugins/r08_yuv8.so research/qoi-next/bench-rounds/adapters/round08/r08_yuv8.cpp`（**C++20** 原因：`yuv8/src/run_all.sh` 官方正式构建使用 `g++ -std=c++20 -O2`；另外加 `-DNDEBUG`，三个头文件均未使用 `assert`）。
  - **支持布局/mask**：`mask=0x44` → 仅 I420 encode+decode；**RGB24/RGBA32/YUVA420P N/A**。
- 构建脚本：`bin/qoi-next-research/build-bench-rounds/groups/g4/build.sh`（ignored，四插件统一 `-O2 -fPIC -shared -Wall -Wextra -DNDEBUG`，构建全程无警告）。

### 校验与码流
- 本次 run 中 `r08_rgb8` 7 行（RGB24 7 项）、`r08_yuv8` 8 行（I420 8 项）verify 全部 `ok`；全 run 74 行全部 `ok`。`CodecError` 路径未在正常数据上触发。
- 码流总量：RGB24：`r08_rgb8` 5,636,865 B（bpp **5.373**）；对照 `r07_w8` 7,380,918 B（7.036）、`r07_gw8` 6,727,676 B（6.413）；upstream_qoi 6,440,631 B（6.140）。相对 upstream −12.5%；比 W8 bpp 小 23.6%、比 GW8 小 16.2%。I420：`r08_yuv8` 3,903,106 B（bpp **2.753**）；对照 rate8 5,048,781 B（3.561）；upstream_qoy 4,676,288 B（3.299）。相对 upstream −16.5%，比 rate8 bpp 小 22.7%。
- 配置交叉核对（仅比对流字节，不引用历史性能数字）：`rgb8/results/rgb8_streams.csv` 中与本次数据集同名项 5/5 的 `actual_bytes` 与 adapter 输出完全一致；`rate8/results/streams.csv` 中同名项亦一致；yuv8 为单一配置且历史流文件按 round8/holdout id 命名，无同 id 行可对，仅以驱动 verify/memcmp 与 header/CRC 校验为准。

### 结果（本次 run 实测；median MB/s；相对 upstream 为同 run 按 round 配对倍率中位数）
| 布局/操作 | upstream median | `r08_rgb8` / `r08_yuv8` | 同 run 对照 `r07_w8` / `r07_gw8` |
|---|---:|---|---|
| RGB24 encode | upstream_qoi 396.79 | **r08_rgb8 111.51**（0.291×，CI 0.262–0.334，0/5 轮更快） | r07_w8 126.26（0.351×）；r07_gw8 152.18（0.410×） |
| RGB24 decode | upstream_qoi 544.34 | **r08_rgb8 186.89**（0.323×，CI 0.285–0.400，0/5） | r07_w8 136.10（0.243×）；r07_gw8 139.45（0.257×） |
| I420 encode | upstream_qoy 391.97 | **r08_yuv8 52.24**（0.138×，CI 0.099–0.151，0/5） | r07_w8 135.86（0.344×）；r07_gw8 138.75（0.338×） |
| I420 decode | upstream_qoy 465.18 | **r08_yuv8 88.48**（0.201×，CI 0.165–0.235，0/5） | r07_w8 133.00（0.278×）；r07_gw8 138.50（0.270×） |

- **第 8 轮内部（两个独立 .so）**：`r08_rgb8` 仅 RGB24、`r08_yuv8` 仅 I420，二者不同布局不可横向比较 MB/s；码流 bpp 上 rgb8 5.373、yuv8 2.753（各自布局内均小于第 7 轮与上游，见上）。
- **与第 7 轮（同 run 对照）**：RGB24 上 `r08_rgb8` decode 比 `r07_w8` 快 37.3%（186.89 vs 136.10）、比 `r07_gw8` 快 34.0%（186.89 vs 139.45）；encode 比 `r07_w8` 慢 11.7%（111.51 vs 126.26）、比 `r07_gw8` 慢 26.7%。I420 上 `r08_yuv8` 比 `r07_w8` encode 慢 61.6%（52.24 vs 135.86，0.384×）、decode 慢 33.5%（88.48 vs 133.00，0.665×）。
- **与上游**：第 8 轮两个插件均慢于对应 upstream（0.138×–0.323×，0/5 轮更快）：RGB24 encode 0.291×、decode 0.323×；I420 encode 0.138×、decode 0.201×。指令密度：rgb8 RGB24 encode/decode instr/B 62.34/48.05（upstream_qoi 16.76/10.70）；yuv8 I420 encode/decode 136.96/56.71（upstream_qoy 19.72/15.75），encode 指令数显著偏高与其最低吞吐一致。
- **不可比项**：RGBA32、YUVA420P 仅存在 upstream 基线行（upstream_qoi RGBA32 encode/decode 1001.72/1736.24 MB/s；upstream_qoy YUVA420P 718.39/829.05 MB/s），第 8 轮无四布局实现，不做比较。

### 异常与限制
- **性能异常/显著点**：`r08_yuv8` 的 I420 吞吐为全组最低（encode 52.24 MB/s、decode 88.48 MB/s），相对 upstream_qoy 仅 0.138×/0.201×，encode instr/B 136.96 明显高于同组其他实现；verify 全通过、码流大小合理、adapter 仅做整图 RowSource/ByteSink 顺序适配，属该实现标量编译下的真实表现而非 adapter 失败。`r08_rgb8` encode 是同组 RGB24 最慢（111.51 MB/s，0.291× upstream），decode 是同组 RGB24 最快（186.89 MB/s）；其 encode 计时包含行拆分、h 次 push_row+finish 与增长缓冲 memcpy，这是 rgb8 唯一公开编码接口（无整图 encode 包装）的固有成本。
- **噪声**：运行窗口 loadavg ≈2（同机其他 agent 构建/排队）；CV%：r08_rgb8 encode 7.93%、decode 8.80%；r08_yuv8 encode 13.99%、decode 16.52%；对照 r07_gw8 I420 encode 15.72%、upstream_qoy I420 decode 13.21%、upstream_qoi RGB24 encode 13.96%。小于约 10% 的差距不具判别力。
- **布局覆盖限制**：rgb8 仅 RGB24、yuv8 仅 I420；本组四实现均不支持 RGBA32/YUVA420P，未硬造；NV12 等模板外布局不在测试范围。
- **统计限制**：rounds=5，95% bootstrap CI 仅反映本次 run 内按 round 抽样波动，不稳定；跨 run、跨布局 MB/s 不可直接比较；cycles/B 未做 time_enabled/time_running 缩放、仅近似参考。
- **口径限制**：只测 public 整图 API 与 adapter 内部输出 malloc/free（计入计时）；未测预分配缓冲复用、多线程、硬件加速或 `--no-hw` 口径。unpack/dict/policy 等配置：rgb8 与 yuv8 源码无这些开关，按唯一正式配置测量（yuv8 默认 CodecLimits）；rate8 无 unpack/dict/policy，W8/GW8 双 label 已覆盖其正式变体。
