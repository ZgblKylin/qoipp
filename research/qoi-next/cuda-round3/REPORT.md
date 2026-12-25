# QOI Next CUDA 第三轮：同构建 CPU hotpath、显存与端到端复测报告

本报告对应共享任务 task-16（timeline `tree-ef590f593fe7e17f`，工作流 `cuda-r3`），按用户 review 更新后的 `docs/qoi-next-validation-2.md` 第 1、2、6 节与 `research/qoi-next/PLAN.md`「第三轮验证」第 4 条执行。写入范围仅 `research/qoi-next/cuda-round3/` 与 `bin/qoi-next-research/cuda-round3/`；未修改其他目录，未执行 git add/commit/stage。

## 0. 结论摘要

- **同构建 Windows 对照已补齐。** 单个 `clang++ 22.1.8` CUDA 模式二进制同时包含 `qnhot`、`qnfast` 与 CUDA 原型；CPU 主线程以 Win32 `SetThreadAffinityMask` 绑定逻辑 CPU 14（进程掩码 `0xffff`，绑定后 `0x4000`）。Windows 没有 `sched_setaffinity`/pthread 绑核接口，本轮不使用 pthread；未提升线程优先级，CUDA 驱动线程与后台进程未绑核。
- **正确性全部通过。** 5 个场景 × 3 轮：CPU 同构建检查 135 次（`qnfast`、`qnhot` × 3 种 unpack × 3 种 dict）、失败 0；GPU 校验项 180 项、字节差异 0、设备错误 0；固定消费者通道比较 368,640 次、失败 0；三轮全部场景 `verify_ok=true`。场景为 `photo/nv12`、`photo/i420`、`win_img28/nv12`、`win_img28/i420`，以及本轮新增的 `win_img0/nv12`。
- **把对照换成同构建 `qnhot` 后，GPU 收益比第二轮报告更小。** `photo/nv12` 的 GPU 紧凑化解析 + CTA-row 端到端为 **333.4 µs**（三轮中位；P95 区间 433.1–791.6 µs），同构建 CPU `qnhot` 解码 + H2D 原图为 **491.5 µs**，加速 **1.47×**；它甚至略慢于 CPU `qnhot` 仅解码的 322.5 µs。`win_img28/nv12` 紧凑化解析 + chains 为 **2062.0 µs**，CPU `qnhot` + H2D 为 **6213.0 µs**，加速 **3.01×**（第二轮相对旧 `qnfast` 报的约 4.4× 偏高）。
- **外部提供行偏移时收益显著且稳定。** 仅上传压缩码流、预计算行偏移与解码并留在显存：`photo/nv12` **146.5 µs**（3.35×）、`photo/i420` **139.1 µs**（3.41×）、`win_img28/nv12` **1043.1 µs**（5.96×）、`win_img28/i420` **1020.8 µs**（6.48×）、`win_img0/nv12` **894.0 µs**（6.37×）。**单 Slice 的解析成本是 GPU 端到端的主要变量**：`win_img28/nv12` 紧凑化解析 1029.5 µs，全位置解析 1483.5 µs，与解码 kernel 的 594.7 µs 同量级或更大；`photo/nv12` 紧凑化解析 213.6 µs 已接近 CPU 整帧解码。
- **D2H 回读只切换拷贝。** 同一解析/解码/页锁定缓冲路径增加 D2H 后：`win_img28/nv12` 的 compact+chains 由 2062.0 增至 3339.0 µs（+1277.0 µs），external+chains 由 1043.1 增至 2409.1 µs（+1366.0 µs）；`photo/nv12` 的 compact+CTA 由 333.4 增至 521.4 µs（+188.0 µs）。独立 `d2h_raw` 事件中位为 129.1 µs（photo）与 1189.3 µs（win_img28）；要求结果留在显存时不应把 D2H 算入，也不能用不同解析路径的两行时间差归因于 D2H。
- **峰值显存可量化。** `win_img28` 的紧凑化路径自有分配 331.02 MiB（=既有跳表/索引 311.83 MiB + 输出 13.18 MiB + 码流 6.00 MiB + 行偏移/计数/错误标志），计时期间同时驻留全部缓冲（含两个 float 消费者缓冲）为 541.96 MiB。**外部行偏移路径只占 19.19 MiB，省去 311.83 MiB 索引**（约 94% 的紧凑化解码路径显存）；加上固定消费者后为 230.12 MiB。`cudaMemGetInfo` 差值一并记录于 `memory.csv`。
- **Windows 没有可用的真实推理栈。** `torch`、`onnxruntime`、`tensorrt` 均不存在（`results/inference_env_windows.txt`），CUDA 目录没有 cuDNN/nvinfer，仓库也没有 ONNX/PT 模型夹具；OpenCV 4.10 虽带 `dnn` 模块，但没有真实模型。因此本轮用固定 GPU 消费者 kernel（NV12/I420→RGB float 归一化，再 3×3 二项卷积 + bias + ReLU）作为**固定后处理代理，不等同真实模型**。`photo/nv12` 上 GPU compact+consumer 421.7 µs 对 CPU hot+consumer 711.4 µs（1.17×）；`win_img28/nv12` 为 2788.4 对 6978.6 µs（2.23×）；external+consumer 为 233.6 / 1734.1 µs（2.10× / 3.58×）。
- **同构建 `qnhot` 相对 `qnfast` 的收益依赖场景、字典模式与编译器。** Windows Clang 下 `win_img28/nv12` 的 none/direct/fifo 分别为 1.64×/1.46×/1.75×，`photo/nv12` direct 为 2.74×，但 `photo/nv12` none≈同速、fifo 反而略慢。WSL GCC 的 hotpath 报告数值（如 photo direct 3499 MP/s、win_img28 none 2146 MP/s）不能直接搬到本轮 Windows 同构建数据；本报告的所有 CPU 结论只取本二进制内的相对值。

## 1. 环境、数据与测量口径

### 1.1 机器与工具链

Windows 11 专业工作站版 Insider Preview（10.0.28120，x64）；Intel Core i9-9900K，8 核 16 线程，3.60 GHz；约 31.9 GiB 物理内存；NVIDIA GeForce RTX 2080 Ti（sm_75，68 SM，11,810,701,312 B 显存），驱动 621.24，CUDA runtime/driver 均报 13050。环境采集时 `nvidia-smi` 空闲快照为 795 MHz / P5 / 47.23 W（最大 2190 MHz），显存占用约 3499 MiB；采集时 WSL load average 为 0.71，而前几次运行期间曾达到 2.7 左右，同期其他工作流在本机运行。完整输出见 `results/env_windows.txt`。

工具链沿用第二轮已确认可用的 LLVM `clang++ 22.1.8` CUDA 模式 + CUDA 13.3 头文件/库（仅一条 `CUDA version is newer than the latest partially supported version 12.9` 警告），未再尝试已知与 VS 18 不兼容的 CUDA 13.3 `nvcc`。构建命令为：

```powershell
clang++ -std=c++17 -O2 -DNDEBUG -x cuda --cuda-path="C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v13.3" --cuda-gpu-arch=sm_75 -I research\qoi-next\fastpath -I research\qoi-next\hotpath research\qoi-next\cuda-round3\qn_cuda_round3.cu -L "C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v13.3\lib\x64" -lcudart -o bin\qoi-next-research\cuda-round3\windows\qn_cuda_round3.exe
```

主机编译基线为 SSE2（x64 默认，未加 `-march`/`-mssse3`/AVX2）；CPU 解码路径 unpack 使用 `UNPACK_SIMD`。编译与构建日志见 `results/build.log`。

### 1.2 输入与码流

由 WSL 的 `g++ 16.2.1`/`gcc 16.2.1`（Linux 6.18.58.1，16 逻辑 CPU）编译 `gen_data_round3.cpp` 并调用冻结 prototype `qn_encode` 生成；`photo` 来自 `qoypp_bench_image` 生成器，真实图来自只读的 `bin/qoi-next-research/data/real/`。每个场景写一份 raw 与 `none/direct/fifo` 三份 `.qn`，全部经 prototype `qn_decode` 往返与 `data_manifest_round3.py` 扫描校验；清单见 `results/manifest.json`，生成日志见 `results/gen_data.json`。

| 场景 | 尺寸 | raw B | none B | direct B | fifo B | bpp none/direct/fifo | total_tags |
|---|---|---:|---:|---:|---:|---|---:|
| photo/nv12 | 1024×1024 | 1,572,864 | 934,312 | 934,312 | 934,312 | 7.1282 / 7.1282 / 7.1282 | 98,304 |
| photo/i420 | 1024×1024 | 1,572,864 | 934,312 | 934,312 | 934,312 | 7.1282 / 7.1282 / 7.1282 | 98,304 |
| win_img28/nv12 | 3840×2400 | 13,824,000 | 6,288,156 | 6,222,696 | 6,215,640 | 5.4585 / 5.4016 / 5.3955 | 864,000 |
| win_img28/i420 | 3840×2400 | 13,824,000 | 6,288,156 | 6,222,696 | 6,215,640 | 5.4585 / 5.4016 / 5.3955 | 864,000 |
| win_img0/nv12 | 3840×2400 | 13,824,000 | 4,591,800 | 4,499,488 | 4,495,864 | 3.9859 / 3.9058 / 3.9027 | 864,000 |

全部码流固定为 YUV 4:2:0、alpha=0、单 Slice（`slice_rows=0`）、`diff2=1`、LEFT、完整块（`W%32==0` 且 H 为偶数）、无 Tag 分组、无长匹配、无 2D 预测器；头中 flags 为 4（none）/5（direct）/6（fifo），`total_tags` 与 `group_rows × blocks_per_row` 一致。GPU 原型只接受 flags=4 的 none 码流；direct/fifo 仅用于 CPU `qnhot`/`qnfast` 对照。

### 1.3 计时范围与统计

- 程序 `qn_cuda_round3.exe` 一次运行 5 个场景；每个操作先预热 3 次，再取 25 个样本。正式结果跑 3 轮：`main`、`repeat1`、`repeat2`。
- 纯 GPU 操作（解码 kernel、解析子 kernel、纯拷贝、消费者 kernel）用 `cudaEventElapsedTime`；`inner` 对 1024² kernel 为 10，对 3840×2400 为 2，拷贝与多数 e2e 为 1（见 `summary_3round.csv` 的 `inner` 列）。Event 时间不含调用线程的提交延迟。
- CPU 操作、GPU 端到端与同步拆分用 `steady_clock` 墙钟；CPU 仅解码按 1024² `inner=3`、4K `inner=1`；CPU 解码 + H2D 与所有 `gpu_e2e_*` 每次调用都以 `cudaStreamSynchronize(0)` 收尾，包含提交、同步与 WDDM 开销。
- 紧凑化解析路径含有一次读回候选数 M 的主机同步（`gpu_parse_compact_init_with_readback`，38.9 µs / 178.9 µs），因此 `gpu_parse_compact_total` 用墙钟计时；其余解析子项为 event。
- 每个单元格的 P50 为三轮中位的中位（三轮中位的中位数），P95 为三轮各自 P95 的最小–最大值；两者来自不同轮次，P95 范围可能低于三轮中位。逐轮数值与全部 67 个 op 见 `results/summary.csv`、`results/summary_3round.csv`。MP/s 按原始帧像素数除以时间换算。
- 表中 `µs` 均为按调用平均的单次时间。三轮合计每个场景 75 个样本；所有场景、所有轮次 `verify_ok=true`。

## 2. 同构建 CPU hotpath 与 fastpath 对照

下表为三轮中位（µs）；完整 P95 范围见 `results/SUMMARY.md` 第 1 节与 `summary_3round.csv`。每个 CPU 正确性检查与计时调用同一二进制内同一 `qnfast`/`qnhot` 头文件实现；每个字典模式使用其匹配码流（direct/fifo 码流字节数见上表），因此三种字典模式的码率并不全相同。

| 场景 | fast none | hot none | fast direct | hot direct | fast fifo | hot fifo |
|---|---:|---:|---:|---:|---:|---:|
| photo/nv12 | 322.4 | 322.5 | 1090.2 | 397.6 | 350.8 | 398.9 |
| photo/i420 | 362.9 | 366.8 | 1145.2 | 335.0 | 442.9 | 356.6 |
| win_img28/nv12 | 8964.3 | 5450.5 | 16366.4 | 11233.0 | 9335.7 | 5338.7 |
| win_img28/i420 | 9164.9 | 5459.2 | 17777.8 | 10045.8 | 10620.8 | 5355.4 |
| win_img0/nv12 | 13236.7 | 4797.8 | 20867.0 | 11234.4 | 15549.4 | 5412.8 |

口径说明与观察：

- **仅解码，输出在普通主机缓冲。** 同轮同构建 `qnhot` 相比 `qnfast`：`photo/nv12` direct 2.74×，none 1.00×、fifo 0.88×；`photo/i420` direct 3.42×、fifo 1.24×、none 0.99×；`win_img28/nv12` none/direct/fifo 为 1.64×/1.46×/1.75×；`win_img28/i420` 为 1.68×/1.77×/1.98×；`win_img0/nv12` 为 2.76×/1.86×/2.87×。Windows Clang 下 `qnhot` 不是在所有场景/模式都更快，这与 WSL GCC hotpath 报告的结论并不矛盾：编译器、CPU 绑核和外层负载不同，绝对数值不可跨环境比较。
- **CPU hot 解码 + H2D 原图（留显存）。** 即 `cpu_hot_decode_plus_h2d_keep_vram_*`：`qnhot` 解码到页锁定主机缓冲，`cudaMemcpyAsync` 上传 raw 到显存，再 `cudaStreamSynchronize(0)`。三轮中位：

| 场景 | hot none | hot direct | hot fifo | fast none（同构建参照） |
|---|---:|---:|---:|---:|
| photo/nv12 | 491.5 | 503.4 | 548.1 | 505.0 |
| photo/i420 | 474.5 | 459.9 | 680.9 | 579.6 |
| win_img28/nv12 | 6213.0 | 11728.4 | 6412.5 | 10228.3 |
| win_img28/i420 | 6616.9 | 10952.4 | 6608.0 | 10232.8 |
| win_img0/nv12 | 5691.3 | 10288.9 | 6109.1 | 14645.9 |

  `fast none` 使用同一 none 码流，仅作同构建 fast 参照；CPU 对照结论以 `qnhot none` 与 GPU 比较。
- **页锁定解码分离。** `photo/nv12` 上 `cpu_hot_simd_pinned_none`（仅解码到页锁定缓冲）为 321.3 µs，普通缓冲为 322.5 µs；其他场景两者差距约 −15% 到 +7%，受共享桌面与频率波动影响。`cpu_hot_decode_plus_h2d_keep_vram_none` 与它的差值包含 H2D 拷贝、提交与同步。为统一 CPU→GPU 路径口径，解码→上传一律使用页锁定输出缓冲。

## 3. GPU dict=none 端到端与同构建 CPU 对照

GPU 路径从主机页锁定码流开始，`H2D 上传码流 → 解析 → 解码 → 同步`，结果留在显存；`compact` 指全 GPU 紧凑化解析，`external roff` 指外部提供行偏移（上传码流 + 上传行偏移 + 解码 + 同步，解析成本不计入 GPU 时间，但 2.95–4.8 KiB 的行偏移 H2D 计入）。数据为 dict=none 码流。每项为三轮中位 / P95 最小–最大（µs）；`加速` 以同场景同构建 `cpu_hot_decode_plus_h2d_keep_vram_none` 为分母。

| 场景 | compact+CTA | compact+chains | external roff+CTA | external roff+chains | 最快 GPU 路径 / CPU hot→H2D 加速 |
|---|---:|---:|---:|---:|---:|
| photo/nv12 | 333.4 / 433.1–791.6 | 388.6 / 436.5–815.5 | 146.5 / 154.3–168.2 | 185.3 / 193.3–376.5 | compact 1.47× / external 3.35× |
| photo/i420 | 411.8 / 483.8–865.4 | 436.7 / 632.3–861.1 | 139.1 / 147.7–292.1 | 175.1 / 331.5–409.2 | compact 1.15× / external 3.41× |
| win_img28/nv12 | 2282.7 / 2783.1–4055.2 | 2062.0 / 2440.1–4010.3 | 1299.8 / 1395.5–1542.4 | 1043.1 / 1129.0–1211.8 | compact 3.01× / external 5.96× |
| win_img28/i420 | 2215.4 / 2730.8–2872.8 | 2018.8 / 2170.6–2378.7 | 1232.8 / 1337.8–1485.1 | 1020.8 / 1227.7–1318.7 | compact 3.28× / external 6.48× |
| win_img0/nv12 | 1998.5 / 2428.2–2679.4 | 1767.9 / 2321.2–2407.0 | 1118.6 / 1234.0–1287.0 | 894.0 / 1015.1–1068.0 | compact 3.22× / external 6.37× |

解读：

- **1024² 上 compact 路径不占优。** `photo/nv12` 的 compact+CTA 为 333.4 µs，CPU `qnhot` 仅解码为 322.5 µs，CPU hot→H2D 为 491.5 µs；单 Slice 的解析成本（紧凑化 213.6 µs）几乎抵消了 GPU 解码 kernel 省下的 CPU 时间。`photo/i420` 同样只有 1.15×。
- **4K 上 compact 路径稳定更快，但旧报告的 4.4–4.9× 偏高。** 以同构建 `qnhot` 为对照，`win_img28/nv12` 的 compact+chains 加速 3.01×（不是相对旧 Windows `qnfast` 的约 4.4×）；`win_img28/i420` 3.28×；`win_img0/nv12` 3.22×。对应 CPU hot→H2D 分别为 6213.0、6616.9、5691.3 µs。
- **外部行偏移是主导杠杆。** 外部行偏移路径相对 CPU hot→H2D 为 3.35–6.48×；`photo/nv12` 146.5 µs 比 CPU 仅解码（322.5 µs）还快 2.20×，`win_img28/nv12` 1043.1 µs 比 CPU 仅解码（5450.5 µs）快 5.23×。容器/编码器提供行偏移时 GPU 路线才稳定胜出。全位置解析端到端没有单列 e2e，但其解析开销 1483.5 µs（win28）已显示出比紧凑化 1029.5 µs 更高；`gpu_parse_levels_total` 与 `gpu_parse_compact_total` 见第 4 节。
- **旧 Windows `qnfast` 不再单独作为 hotpath 对照。** `photo/nv12` 上第二轮的 CPU fastpath 为 494.2 µs，与本轮 fast none→H2D 的 505.0 µs 接近；而本轮同构建 `qnhot` 解码→H2D 为 491.5 µs。加速比判断已改用同一二进制内的 `qnhot`。

## 4. 各项开销拆分

### 4.1 解析、解码、传输、同步总表（三轮中位，µs）

| 场景 | host_row_parse | 全位置解析 total | 紧凑化解析 total | kernel rows | kernel chains | kernel CTA-row | h2d_stream | h2d_raw | d2h_raw | sync empty | noop launch+sync |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| photo/nv12 | 261.5 | 239.4 | 213.6 | 134.8 | 70.7 | 34.8 | 79.9 | 132.9 | 129.1 | 0.2 | 15.4 |
| photo/i420 | 271.9 | 240.2 | 239.4 | 96.0 | 68.4 | 31.1 | 81.8 | 134.6 | 128.3 | 0.3 | 14.8 |
| win_img28/nv12 | 2512.6 | 1483.5 | 1029.5 | 1581.0 | 594.7 | 884.1 | 549.3 | 1159.9 | 1189.3 | 0.2 | 7.2 |
| win_img28/i420 | 2539.5 | 1482.2 | 1027.2 | 2082.8 | 1124.4 | 909.8 | 521.4 | 1153.4 | 1129.2 | 0.2 | 15.2 |
| win_img0/nv12 | 2521.6 | 1168.9 | 915.6 | 957.4 | 622.1 | 934.8 | 389.7 | 1176.5 | 1161.9 | 0.4 | 13.0 |

说明：`host_row_parse` 为 CPU 单线程顺序走 tag 生成行偏移（5 次 inner）；`h2d_stream` 上传 none 码流，`h2d_raw` 上传 1.57–13.82 MB 原始帧，`d2h_raw` 回读同大小解码输出，均为 `cudaEventElapsedTime` 与页锁定主机缓冲。`h2d_roff` 为 2–4.8 KiB 行偏移上传，event 中位约 9.2–37.7 µs，受小传输的启动/事件开销影响明显，仅作量级参考。`sync_empty_stream` 为空流上 `cudaStreamSynchronize(0)` 的墙钟（每次 0.2–0.4 µs）；`noop launch+sync` 为发射 1 线程空 kernel 后同步的墙钟 7.2–15.4 µs；`noop_kernel_event` 为 12.6–20.6 µs。GPU-only kernel 中位数受共享桌面/GPU 频率影响较大（不同轮可相差数十 %），端到端对比以三轮中位为准。

### 4.2 解析子项（三轮中位，µs）

| 解析子项 | photo/nv12 | win_img28/nv12 |
|---|---:|---:|
| 全位置 init | 13.7 | 81.8 |
| 全位置 doubles | 115.5 | 868.4 |
| 全位置 rowjump compose | 23.5 | 238.6 |
| 全位置 walk_rows | 70.6 | 182.8 |
| **全位置 total** | **239.4** | **1483.5** |
| 紧凑化 init kernel（候选数组构建） | 25.6 | 165.8 |
| 紧凑化 init + 读回 M / 同步 | 38.9 | 178.9 |
| 紧凑化 transition（稀疏跳跃表） | 12.2 | 96.0 |
| 紧凑化 doubles | 62.7 | 325.9 |
| 紧凑化 rowjump | 13.2 | 93.2 |
| 紧凑化 walk | 72.0 | 168.2 |
| **紧凑化 total（含主机读回同步）** | **213.6** | **1029.5** |

紧凑化把候选数缩小到 photo 155,352 个、win_img28 2,245,692 个，因此 doubles 从 115.5→62.7 µs、868.4→325.9 µs；但 init kernel（建立 `map`/`list`/候选数）仍要 25.6/165.8 µs，加上一次读回同步（约 13 µs），总量只比全位置解析少约 11%/31%。其余场景明细见 `results/SUMMARY.md` 与 `summary_3round.csv`；全位置 vs 紧凑化在 `photo/i420`（240.2 vs 239.4 µs）上没有明显优势，说明读回同步与额外数组在小码流上抵消了稀疏化收益。

### 4.3 同步拆分（三轮中位，µs）

把同一次 e2e 的宿主提交与等待分开计时（`*_host_issue` 从进入函数到完成所有异步调用提交；`*_syncwait` 为 `cudaStreamSynchronize(0)` 的墙钟等待），并以独立 event 序列测量同一段 GPU 时间跨度：

| 场景/路径 | wall e2e | event span | host_issue | syncwait |
|---|---:|---:|---:|---:|
| photo/nv12 compact+CTA | 333.4 | 344.5 | 232.1 | 116.6 |
| photo/nv12 compact+chains | 388.6 | 407.4 | 254.0 | 157.4 |
| photo/nv12 external+CTA | 146.5 | 151.3 | 17.4 | 130.5 |
| photo/nv12 external+chains | 185.3 | 187.2 | 17.7 | 164.5 |
| win_img28/nv12 compact+CTA | 2282.7 | 2299.1 | 916.1 | 1400.4 |
| win_img28/nv12 compact+chains | 2062.0 | 2041.7 | 868.2 | 1174.2 |
| win_img28/nv12 external+CTA | 1299.8 | 1289.9 | 69.1 | 1245.6 |
| win_img28/nv12 external+chains | 1043.1 | 1069.1 | 59.0 | 972.0 |

`wall — event span` 在多数项约 −25 到 +30 µs，处于共享桌面噪声范围内，不应当作精确的纯同步净开销。`host_issue` 对 compact 路径包含 `gpu_parse_compact_init_with_readback` 的主机同步等待（因此 232–916 µs 不是纯 API 提交时间）；external 路径的 `host_issue`（17–69 µs）才是纯提交量级。`syncwait` 是等待已排队 GPU 工作完成的时间，包含 H2D、kernel 与同步唤醒延迟。`sync_empty_stream`（0.2–0.4 µs）与 `noop launch+sync`（7–15 µs）给出单次调用/往返的开销下界。对 4K 端到端，额外宿主/同步开销约数十 µs，相对 1–2 ms 的解析与拷贝不是主项；对 1024² 则与主路径同一量级，必须单独列出而不能只报 kernel 时间。

## 5. D2H 回读：同一路径只切换 D2H

`gpu_e2e_readback_*` 与 `gpu_e2e_keep_vram_*` 使用相同的解析路径、相同解码 kernel、相同页锁定输入码流、相同输出显存地址与相同同步；唯一差别是在同步前追加 `cudaMemcpyAsync(p_out, d_out, raw_bytes, D2H)`，主机目标为页锁定 `p_out`（不额外做比较/校验）。三轮中位（µs）：

| 场景 | compact+CTA keep / readback | compact+chains keep / readback | external+CTA keep / readback | external+chains keep / readback |
|---|---:|---:|---:|---:|
| photo/nv12 | 333.4 / 521.4 | 388.6 / 589.3 | 146.5 / 315.7 | 185.3 / 349.1 |
| photo/i420 | 411.8 / 492.0 | 436.7 / 537.9 | 139.1 / 288.4 | 175.1 / 349.8 |
| win_img28/nv12 | 2282.7 / 3629.7 | 2062.0 / 3339.0 | 1299.8 / 2687.6 | 1043.1 / 2409.1 |
| win_img28/i420 | 2215.4 / 3483.7 | 2018.8 / 3327.6 | 1232.8 / 2435.8 | 1020.8 / 2298.6 |
| win_img0/nv12 | 1998.5 / 3251.7 | 1767.9 / 3062.4 | 1118.6 / 2299.1 | 894.0 / 2027.9 |

RGB 不在本轮 GPU 原型范围内。对所有 4K 场景，回读增量约 1.2–1.4 ms，与独立 `d2h_raw` 的 1.15–1.19 ms 同一量级；`photo/nv12` 的增量 164–201 µs 也与独立 `d2h_raw` 的 129 µs 量级一致（差异来自排队和噪声）。“含回读”的数字只能作为单独配置，不应与留显存路径混在一起解释。

## 6. 固定后处理/推理流程（代理，不是真实模型）

### 6.1 Windows 推理栈可用性检查

`results/inference_env_windows.txt` 记录了 Windows Python 3.10.11 的检查结果：`torch: absent`、`onnxruntime: absent`、`tensorrt: absent`；`cv2 4.10.0` 与 `numpy` 存在，`cv2.dnn` 模块存在，但仓库及可见目录中没有任何 `.onnx/.pt/.pth/.engine/.pb/.tflite` 模型夹具；CUDA `bin` 下没有 `cudnn*`/`nvinfer*`，也没有 `trtexec.exe`。因此按任务约定改用固定 GPU 消费者 kernel，并明确它只代表固定后处理/推理代理：

- 阶段 1 `consumer_rgb_float_kernel`：NV12/I420→RGB float（BT.601 limited range，`(Y−16)/219`、`(U−128)/224`、`(V−128)/224`，系数 1.402、0.344136、0.714136、1.772，通道限幅到 [0,1]），`W×H×3` 个 float 写入显存。
- 阶段 2 `consumer_conv3x3_relu_kernel`：固定 3×3 二项卷积核 [1,2,1; 2,4,2; 1,2,1]/16，每通道 bias 0.05，ReLU；边界零填充；输出同样留在显存。
- 消费者 input 为显存里的解码输出；GPU 流程不再做任何额外 D2H。CPU 流程为 `qnhot none 解码 → H2D 原图 → 两阶段消费者 → 同步`。

消费者正确性用 CPU 公式对 4096 个均匀采样像素逐通道比较（转换 3 通道 + 卷积 3 通道，容差 2e-4）：每个场景每轮 24,576 次检查，三轮 368,640 次，失败 0。它只验证固定公式实现正确，不代表真实模型或精度。

### 6.2 消费者 kernel 与端到端 P50/P95

消费者 kernel 三轮中位（µs）：`photo/nv12` convert 32.1、conv 50.5、chain 81.6；`photo/i420` 32.1/50.1/81.5；`win_img28/nv12` 270.3/416.1/683.9；`win_img28/i420` 274.4/415.6/686.1；`win_img0/nv12` 269.4/416.5/682.8。完整 P95 范围见 `SUMMARY.md` 第 4 节与 `summary_3round.csv`。

端到端（三轮中位 / P95 最小–最大，µs；`GPU compact+consumer` 与 `GPU external+consumer` 选用最快解码器：photo 用 CTA，4K 用 chains）：

| 场景 | GPU compact+consumer | GPU external+consumer | CPU hot→H2D+consumer | 加速 compact / external |
|---|---:|---:|---:|---:|
| photo/nv12 | 421.7 / 519.1–633.0 | 233.6 / 302.9–462.0 | 711.4 / 798.7–1999.4 | 1.17× / 2.10× |
| photo/i420 | 434.5 / 804.4–881.6 | 223.1 / 226.1–454.5 | 602.9 / 765.6–1043.0 | 1.09× / 2.13× |
| win_img28/nv12 | 2788.4 / 3133.6–6197.8 | 1734.1 / 2151.2–2253.6 | 6978.6 / 8006.3–9869.7 | 2.23× / 3.58× |
| win_img28/i420 | 2727.1 / 3093.5–5926.4 | 1718.7 / 2137.5–2534.7 | 7157.5 / 7652.2–9965.0 | 2.43× / 3.85× |
| win_img0/nv12 | 2502.8 / 2954.0–3298.7 | 1557.2 / 1987.2–2208.4 | 6412.5 / 8356.9–9423.2 | 2.27× / 3.66× |

（完整 median 与 P95 可由 `summary_3round.csv` 按名称复核；`comparison.csv` 的 `speedup_*_consumer` 即上表最后两列。）消费者使 GPU 与 CPU 的绝对时间都增加；4K 上消费者自身约 0.68–0.69 ms（约同于解码 chains 的一半以上），但相对 CPU 热路径的加速比仍保持在约 2.2–3.9×（external）。

## 7. 峰值显存

测量方法：在本场景计时结束后先 `cudaDeviceSynchronize`，用 `cudaMemGetInfo` 记录空闲量，再按该路径的最小缓冲集合逐个 `cudaMalloc` 并 `cudaMemset` 实际提交，读取空闲量差值，随后全部释放；自有分配按请求字节求和（`own_alloc_bytes`），`cudaMemGetInfo` 差值包含驱动分配器粒度。另记录计时期间同时驻留的全部缓冲之和（`timed_resident_own_bytes`，含两个 float 消费者缓冲）以及当时 `cudaMemGetInfo` 的空闲量。所有内存探针在三轮中一致。

`win_img28`（nv12 与 i420 数值相同）三轮一致的内存探针结果：

| 路径 | 自有分配 B | MiB | cudaMemGetInfo 差值 B | 差值 MiB |
|---|---:|---:|---:|---:|
| cpu_h2d_raw_only（仅输出） | 13,824,000 | 13.18 | 14,680,064 | 14.00 |
| external_roff_decode（码流+偏移+输出+err） | 20,116,964 | 19.19 | 23,068,672 | 22.00 |
| full_parse_decode（全位置解析） | 296,794,464 | 283.05 | 299,892,736 | 286.00 |
| compact_parse_decode（紧凑化解析） | 347,099,468 | 331.02 | 350,224,384 | 334.00 |
| external_roff_decode_consumer（含消费者两缓冲） | 241,300,964 | 230.12 | 245,366,784 | 234.00 |
| compact_parse_decode_consumer | 568,283,468 | 541.96 | 572,522,496 | 546.00 |

对照与复算：`win_img28` 的 `stride = 6,288,156 − 32 + 1 = 6,288,125`，`n_levels=10`，`levels`、`rowjump`、`map`、`list` 四个 `int32` 数组合计 `(10+3) × 6,288,125 × 4 = 326,982,500 B = 311.83 MiB`，与上一轮报告的 311.8 MiB 一致；加 `d_stream` 6,288,156 B、`d_out` 13,824,000 B、`d_roff` 4,804 B、`d_count`/`d_err` 8 B 后为 347,099,468 B（331.02 MiB）。外部行偏移路径不分配这些数组，完整解码缓冲为 20,116,964 B（19.19 MiB），**少 326,982,504 B = 311.83 MiB**；消费者另加 `d_rgb`/`d_conv` 各 110,592,000 B（105.47 MiB），合计 221,184,000 B（210.94 MiB）。

其他场景的自有分配（完整表见 `results/SUMMARY.md` 第 7 节与 `memory.csv`）：`photo/nv12` 与 `photo/i420` 的 compact_parse_decode 为 41.60 MiB、external_roff_decode 为 2.39 MiB、compact_parse_decode_consumer 为 65.60 MiB；`win_img0/nv12` 分别为 245.28 MiB、17.57 MiB、456.22 MiB。计时阶段全部缓冲同时驻留（`timed_resident_own_bytes`，含消费者）为 photo 65.60 MiB、win_img28 541.96 MiB、win_img0 456.22 MiB。`cudaMemGetInfo` 在 `win_img28/nv12` 上记录的空闲量：开始 10,612,637,696 B，计时全部驻留时 10,040,115,200 B（下降 572,522,496 B，即请求自有 541.96 MiB 加驱动分配粒度/对齐约 4 MiB 的差），总显存 11,810,701,312 B。`cudaMemGetInfo` 是点采样的单进程视角，不是全局连续峰值监测；此机桌面进程始终占用约 3.5 GiB，未计入自有分配。

## 8. 正确性与覆盖

### 8.1 同构建 CPU

每场景每轮对 3 个 dict 码流 × 3 个 unpack（`SCALAR`、`SWAR`、`SIMD`）分别调用 `qnfast` 与 `qnhot`：要求两者返回 0、输出逐字节等于 raw，且两者互为逐字节一致。每场景 9 次检查（每次覆盖两个实现），三轮 5 场景共 135 次、失败 0；`results/correctness.csv` 给出分轮计数。另 `gen_data_round3.cpp` 对 15 条码流全部通过 prototype `qn_decode` 自检。

### 8.2 GPU 路径逐字节

每场景每轮 12 个校验项（60 项/轮，×3 轮 = 180 项）：

1. `gpu_full_parse_roff`：全位置解析得到的 `roff` 与 host 行偏移数组逐项相等（含 `group_rows+1` 个值）。
2. `gpu_rows_after_full_parse`、`gpu_chains_after_full_parse`、`gpu_cta_after_full_parse`：全位置解析后三种解码 kernel 的输出逐字节等于 raw，`d_err` 原子错误标志为 0。
3. `gpu_compact_parse_roff`：紧凑化解析得到的 `roff` 与 host 行偏移逐项相等；随后 `gpu_rows_after_compact_parse`、`gpu_chains_after_compact_parse`、`gpu_cta_after_compact_parse` 三个 kernel 逐字节等于 raw。
4. `gpu_rows_after_host_roff`、`gpu_chains_after_host_roff`、`gpu_cta_after_host_roff`：直接把 host 行偏移上传到 `d_roff`，三种 kernel 逐字节等于 raw。
5. `final_gpu_output_after_timing`：计时与消费者跑完后的物理显存输出再次逐字节等于 raw。

合计三轮 180 项、字节差异 0、设备错误 0；全部 `verify_ok=true`。`verify` 明细在每个 JSON 场景的 `verify` 数组。

### 8.3 固定消费者

每场景每轮 4096 个均匀采样像素，对 RGB 转换（3 通道）和 3×3 卷积+ReLU（3 通道）共 24,576 次通道比较；三轮 5 场景 368,640 次、失败 0（容差 2e-4）。常量、边界、归一化实现见 `qn_cuda_round3.cu` 的 `consumer_*` kernel；它不是规范/真实模型正确性验证。

### 8.4 覆盖范围与局限声明

本轮只覆盖固定 **YUV 4:2:0、alpha=0、单 Slice、dict=none（GPU 路径）、LEFT、完整块** 的基线语法，且几何满足 `W%32==0`、H 为偶数；新增了真实 `win_img28/nv12`、`win_img28/i420` 与 `win_img0/nv12`，但没有覆盖 UI/noise 等生成场景的 GPU，也没有覆盖 RGB24、alpha、多档位 `{2,3,4,5,6}`/共享标签、短尾、奇数尺寸、2D 预测器、跨通道变换、长匹配、Tag 分组、局部 Tag 分离、Slice 多段、容器规范互操作。GPU 未实现 direct/FIFO（其语义为帧级共享状态，只有 CPU 同构建对照）。因此本报告的数字只说明该固定基线的同构建相对关系，不能外推到 QOI Next 的其余候选组合。

## 9. 结论、优先级与未解决项

- **CUDA 提交 `dict=none` 数据时仍应先实现容器/Slice 行偏移入口。** external roff 路径在全部场景为 3.35–6.48×（相对同构建 CPU hot→H2D），且显存从 331.02 MiB 降到 19.19 MiB；compact 全 GPU 解析路径在 1024² 上仅 1.15–1.47×，在 4K 上 3.01–3.28×。若把当前单 Slice GPU 紧凑化路径直接当作通用加速结论，会高估 1024² 与 4K 的收益。
- **解析仍是 compact 路径的主开销。** `win_img28/nv12` 的紧凑化解析 1029.5 µs（其中 doubles 325.9、init kernel 165.8、读回同步 13.1、walk 168.2）大于 chains 594.7 µs；`photo/nv12` 解析 213.6 µs 大于解码 kernel 34.8–70.7 µs。优化方向仍是减少解析层数、批级标签/前缀和、cooperative launch 合并小 kernel，或由容器/编码器直接给出行偏移/Slice 目录。
- **端到端必须把 H2D、同步和 D2H 分开报告。** 以 `photo/nv12` 为例：CPU hot→H2D 491.5 µs、GPU external+CTA 146.5 µs；增加 D2H 后外部路径 315.7 µs，逼近 CPU 路径，4K 增加约 1.2–1.4 ms。输出留显存与读回是两种不同口径。
- **Windows 同构建 CPU hot 对照显示不能沿用旧 qnfast 单基线。** 新对照下 photo compact 路径几乎没有净收益；同时 Windows Clang 上 qnhot 相对 qnfast 的收益在 photo none/fifo 上甚至为负，与 WSL GCC hotpath 的旧结论有差异。后续若以 Windows 为目标平台，应在目标编译器上重测 hot 微优化；若以 WSL/Linux 为目标，则应注明编译器差异。
- **未解决的推理缺口。** Windows 无 PyTorch/ONNX Runtime/TensorRT，本轮消费者仅验证固定公式与流水线时间；未测真实模型、真实层/张量布局、预处理成本、精度或端到端分类/检测指标。下一轮需安装/授权真实推理运行时并提供固定小模型后，再按“预处理 → H2D → 解析 → 解码 → 模型 → 同步/回读”各项重测。
- **其他未解决项。** (a) 未实现 GPU direct/FIFO 与多档位/共享标签的 CUDA 解码，无法判断这些格式的 GPU 收益；(b) 未实现 Slice 多段 GPU 目录与 tag_group/局部 Tag 分离的 GPU 路径；(c) 未在安静机器/锁频/独占 GPU 条件下复测，跨轮 P95 仍有数倍抖动；(d) 内存只记录自有分配与点采样 `cudaMemGetInfo`，未分析驱动/上下文占用；(e) 未做跨 GPU 架构（仅 sm_75）、ARM/CPU 多核、最终规范互操作验证；(f) CPU 只测单线程 SIMD SSE2，无 AVX2/多线程；(g) `win_img0` 只补了 nv12，其余真实图/生成场景未测。

## 10. 复跑与文件

一键复跑（Windows 仓库根目录，需 WSL 的 gcc/g++ 可读取仓库、Windows clang++/CUDA 13.3 可用、RTX 2080 Ti 在位）：

```powershell
pwsh -NoProfile -File research/qoi-next/cuda-round3/run_all.ps1
```

脚本按序执行：WSL `build_data.sh` 重建 raw 与 15 条码流并生成 manifest → 复制 manifest 到 `results/` → `build_windows.ps1` 编译单一可执行文件 → `collect_env.ps1` 与 `inference_probe.py` 写环境证据 → 3 轮 `qn_cuda_round3.exe --samples 25 --warmup 3 --cpu 14` → `make_tables.py` 生成 CSV 与 `SUMMARY.md`。单次运行命令：

```powershell
.\bin\qoi-next-research\cuda-round3\windows\qn_cuda_round3.exe --samples 25 --warmup 3 --cpu 14 --out research\qoi-next\cuda-round3\results\cuda_round3_main.json
```

文件清单（相对 `research/qoi-next/cuda-round3/`）：

- `qn_cuda_round3.cu`：单一 Windows 二进制源码（原 CUDA 解析/解码 kernel + 固定消费者 kernel + CPU `qnhot`/`qnfast` 对照 + 内存探针 + JSON 输出）。
- `gen_data_round3.cpp`、`build_data.sh`、`data_manifest_round3.py`：WSL 数据生成与 15 条码流哈希/标签扫描校验。
- `build_windows.ps1`、`run_all.ps1`、`collect_env.ps1`、`inference_probe.py`、`make_tables.py`：构建、环境、推理栈探测、三轮复跑与汇总。
- `results/cuda_round3_main.json`、`cuda_round3_repeat1.json`、`cuda_round3_repeat2.json`：三轮原始结果（每轮 5 场景 × 67 op，含 P50/P95/min/max、verify 明细、memory 探针）。
- `results/summary.csv`（逐轮长表）、`summary_3round.csv`（三轮聚合）、`comparison.csv`（对照/加速比）、`memory.csv`、`memory_summary.csv`、`correctness.csv`、`SUMMARY.md`（自动生成的完整表）。
- `results/manifest.json`、`gen_data.json`、`build.log`、`env_windows.txt`、`inference_env_windows.txt`、`run_all.log`、`cuda_round3_*.log`。
- 构建产物与数据位于 `bin/qoi-next-research/cuda-round3/`（`windows/qn_cuda_round3.exe`、`data/`、`linux/`）；`bin/` 被 `.gitignore` 忽略，不纳入版本控制。
