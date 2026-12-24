# QOI Next CUDA 解码适配原型报告（dict=none / 4:2:0 / 单 Slice）

本报告对应 task-8（时间线 tree-97bb1ccc78382107，工作流 cuda-env 与 cuda-proto）。源码、报告与 JSON 位于 `research/qoi-next/cuda/`，构建产物与生成数据位于 `bin/qoi-next-research/cuda/`。未修改其他目录，未执行 git add/commit/stage。

## 0. 结论摘要

- **Windows native 可用**：GPU 为 NVIDIA GeForce RTX 2080 Ti（sm_75、68 个 SM、11,810,701,312 B 显存），驱动 621.24 / CUDA UMD 13.5，driver API 与 runtime API 均报 13050。CUDA 13.3 的 nvcc 与已安装的 VS 18（MSVC 14.52，cl 19.52）不兼容，编译任意 `.cu` 时 `cudafe++` 以 0xC0000005 崩溃；CUDA 13.1/13.0/11.5 的 nvcc 直接拒绝 VS 18。实际使用的工具链是 LLVM clang++ 22.1.8 的 CUDA 模式加 CUDA 13.3 头文件与 cudart：最小 saxpy kernel 编译、链接、执行并逐元素校验通过（mismatches=0）。
- **WSL 可查询设备并执行预编译 PTX，但不能在本地编译 CUDA 源码**：WSL 没有 nvcc，也没有 `/usr/local/cuda*`，只有 `/dev/dxg` 与 `/usr/lib/wsl/lib/libcuda.so.1`。ctypes 调用 driver API 得到 `cuInit=0`、driver 13050、1 个设备、cc 7.5、68 个 SM。用 Windows 上 clang 生成的 device-only PTX，在 WSL 内 `cuModuleLoadData` + `cuLaunchKernel` 执行 1024 个整数的 kernel，结果 mismatches=0。在 WSL 内编译 CUDA 源码需要安装 CUDA toolkit（需要用户权限），本轮未安装。
- **正确性**：用冻结的 C99 prototype 的 `qn_encode`（dict=NONE、diff2=1、LEFT、slice_rows=0）生成 photo 1024² 与真实 win_img28 3840×2400 的 NV12/I420 码流（flags=4，total_tags 分别为 98,304 与 864,000，bpp 7.1282 与 5.4585），prototype `qn_decode` 往返一致。CUDA 原型的三种解码 kernel、两条 GPU 解析路径与 host 行偏移路径都在四个场景上逐字节等于原始帧（mismatches=0，设备错误标志=0）；两轮 25 样本测量均 verify=PASS。
- **性能（主测量 25 样本中位数；括号内为重复测量）**：photo/nv12 的 CPU fastpath SIMD dict=none 解码为 467 µs（323 µs），即 2.24 G（3.25 G）MP/s；GPU 解码 kernel-only 为 thread-per-row 197 µs、chain 102 µs、CTA-per-row 48.7 µs（21.5 G MP/s）；GPU 解析仅需 247 µs（220 µs）；H2D 上传码流 82.8 µs（76.7 µs）。“上传码流→GPU 解码→结果留在显存”的端到端：外部提供行偏移时为 199 µs（174 µs，5.27 G MP/s），完全 GPU 解析时为 429 µs（370 µs）；对照“CPU 解码→上传原图到显存”为 494 µs（638 µs）。真实 win_img28/nv12 的 CPU fastpath 为 8.92 ms（9.21 ms）；GPU 仅解码 chains 为 447 µs（437 µs，20.6 G MP/s）；仅 GPU 端到端为 2.30 ms（2.17 ms）；外部提供行偏移时 1.34 ms（1.30 ms）；CPU 解码→上传原图为 10.06 ms（10.62 ms）。
- **瓶颈**：dict=none 下 GPU 解码 kernel 可以利用“链内 LEFT 串行、链间独立”加上块级可加性做到 20 G MP/s 量级；决定端到端的是单 Slice 变长标签流的**串行解析**（photo 约 0.25 ms、win_img28 约 1.0–1.1 ms，与解码 kernel 同量级或更大）与小 kernel 的启动开销（约 10 µs/次）、端到端提交/同步开销（约 50–70 µs）。若行起点由 Slice 目录或编码器索引免费给出，GPU 路径相对 CPU 解码→上传快约 2.5–3.7×（photo）与 7.5–8.2×（win_img28）；完全 GPU-only 单 Slice 路径在 photo 上与 CPU 解码→上传大致持平或略快，在 win_img28 上快约 4.4–4.9×。
- **不外推**：以上数字只覆盖 dict=none。direct/FIFO 字典引入帧级共享的读写状态，本轮没有实现相应 GPU 解码器，也没有实测；第 5 节只给出机制分析与下一步建议。

## 1. 环境与工具链

### 1.1 Windows native

机器：Windows 11 10.0.28120，Intel Core i9-9900K（8 核 16 线程），NVIDIA GeForce RTX 2080 Ti（sm_75、68 个 SM、11.0 GiB 显存；nvidia-smi 报 11264 MiB），驱动 621.24，CUDA UMD 13.5。查询时 SM 时钟 1350 MHz（最大 2190 MHz）、显存 7000 MHz、P2、约 75–85 W；过程中有其他桌面进程占用 GPU（Firefox、Steam、Docker Desktop 等）。完整输出见 [results/env_windows.txt](results/env_windows.txt)。

工具链尝试与结果：

| 尝试 | 结果 |
| --- | --- |
| CUDA 13.3.73 的 `nvcc` + VS 18 Community 的 MSVC 14.52.37025（cl 19.52.37032） | 失败：`nvcc error : 'cudafe++' died with status 0xC0000005 (ACCESS_VIOLATION)`；命令行带 `--microsoft_version=1952 --msvc_target_version=1952`。对仅含两行代码的 kernel 也复现，去掉 `-std` 也复现 |
| CUDA 13.1.115、13.0.88、11.5.119 的 `nvcc` + MSVC 14.52 | 失败：`host_config.h` 报 unsupported Microsoft Visual Studio version（只支持 2019–2022 / 2017–2019） |
| CUDA 13.3 的 `nvcc -ccbin clang-cl.exe` | 失败：`nvcc fatal : Host compiler targets unsupported OS.` |
| LLVM clang++ 22.1.8，`-x cuda --cuda-path=<CUDA 13.3> --cuda-gpu-arch=sm_75 -lcudart` | **成功**：仅有 `CUDA version is newer than the latest partially supported version 12.9` 警告；编译、链接、执行与校验均通过 |

最小实际 kernel 为 [smoke_kernel.cu](smoke_kernel.cu)：1,048,576 个 float 的 saxpy，grid 4096 × block 256，预热 10 次后以 cudaEvent 计 100 次平均 0.0250 ms（另一次运行 0.0302 ms），mismatches=0，`SMOKE_RESULT: PASS`；输出记录见 [results/env_windows.txt](results/env_windows.txt)。`cudaDriverGetVersion` 与 `cudaRuntimeGetVersion` 均为 13050，设备名为 `NVIDIA GeForce RTX 2080 Ti`、`sm_75`、SMs=68、global_mem=11810701312、free=10614734848。

### 1.2 WSL

WSL 为 Arch Linux（内核 6.18.58.1-microsoft-standard-WSL2），Python 3.14.10，gcc/g++ 16.2.1。`command -v nvcc` 为空，`/usr/local/cuda*` 不存在；`/dev/dxg` 存在（`crw-rw-rw- 10, 258`），`/usr/lib/wsl/lib/libcuda.so.1` 存在。

[wsl_cuda_probe.py](wsl_cuda_probe.py) 只用 ctypes 调用 `libcuda.so.1`，输出见 [results/env_wsl.txt](results/env_wsl.txt)：`cuInit=0 driver_version=13050`、`device_count=1`、`device 0: name=NVIDIA GeForce RTX 2080 Ti cc=7.5 SMs=68 total_mem=11810701312`，`cuDevicePrimaryCtxRetain` 后 `free_mem=10595860480`。

执行验证：用 Windows 的 clang++ 以 `--cuda-device-only -S` 编译 [wsl_smoke_kernel.cu](wsl_smoke_kernel.cu) 生成 `wsl_smoke.ptx`（972 B），复制到 WSL 后由同一个 `wsl_cuda_probe.py` 调用 `cuModuleLoadData`、`cuModuleGetFunction`、`cuMemAlloc_v2`、`cuMemcpyHtoD_v2`、`cuLaunchKernel`、`cuCtxSynchronize`、`cuMemcpyDtoH_v2`：`PTX kernel wsl_smoke_kernel(n=1024): mismatches=0 -> PASS`。即在 WSL 内可以运行 Windows 上生成的 PTX/cubin，但无法在 WSL 内编译 `.cu`；补装 CUDA toolkit 需要 sudo 权限与密码，属用户操作，本轮未执行。所有 QOI Next 基准都在 Windows native 上测量。

### 1.3 构建入口

- Windows 原生（smoke、benchmark、WSL 用 PTX）：[build_windows.ps1](build_windows.ps1)，产出 `bin/qoi-next-research/cuda/windows/{smoke_kernel.exe,qn_cuda_bench.exe}` 与 `bin/qoi-next-research/cuda/linux/wsl_smoke.ptx`。
- WSL 探测：[wsl_cuda_probe.py](wsl_cuda_probe.py)；数据生成：[build_data.sh](build_data.sh)（gcc/g++ 编译 [gen_data.cpp](gen_data.cpp) 并链接 prototype 与图像生成器）。
- 环境证据收集：[collect_env.ps1](collect_env.ps1) → `results/env_windows.txt`、`results/env_wsl.txt`。
- 一键重建与重测：[run_all.ps1](run_all.ps1)。

## 2. 输入数据与码流

[gen_data.cpp](gen_data.cpp) 按 fastpath 微基准相同的生成方式得到 photo 1024² 的 NV12/I420（`qoypp_bench::generate_planar` + `make_layout_image`），并读取 `bin/qoi-next-research/data/real/win_img28_{nv12,i420}.raw`。编码使用冻结的 `research/qoi-next/prototype/qoi_next_proto.c` 的 `qn_encode`，选项为 `qn_options_default` 后设 `dict = QN_DICT_NONE`、`diff2 = 1`，其余开关为 0：头中 flags=4、slice_rows=0、alpha=0、model=1（YUV）、sampling=2（4:2:0）。生成器对每个场景再调用 prototype `qn_decode` 往返并与原始帧逐字节比较。

[data_manifest.py](data_manifest.py) 用 prototype 的组优先顺序（每个 32×2 组内 Y 上左、上右、下左、下右、U、V）完整扫描码流、核对 total_tags 与流长度并计算 sha256；输出存于 [results/manifest.json](results/manifest.json)。扫描恰好到达流尾且 total_tags 与块数一致，说明输入码流的块顺序即 prototype 的组优先顺序。

| 场景 | 尺寸 | raw 字节 | 码流字节 | bpp | total_tags | RUN | DIFF2 | DIFF4 | RAW | INDEX |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| photo/nv12 | 1024×1024 | 1,572,864 | 934,312 | 7.1282 | 98,304 | 0 | 264 | 91,715 | 6,325 | 0 |
| photo/i420 | 1024×1024 | 1,572,864 | 934,312 | 7.1282 | 98,304 | 0 | 264 | 91,715 | 6,325 | 0 |
| win_img28/nv12 | 3840×2400 | 13,824,000 | 6,288,156 | 5.4585 | 864,000 | 141,100 | 261,337 | 375,779 | 85,784 | 0 |
| win_img28/i420 | 3840×2400 | 13,824,000 | 6,288,156 | 5.4585 | 864,000 | 141,100 | 261,337 | 375,779 | 85,784 | 0 |

photo 的标签占比为 DIFF4 93.30%、RAW 6.43%、DIFF2 0.27%；win_img28 为 RUN 16.33%、DIFF2 30.25%、DIFF4 43.49%、RAW 9.93%。两者 INDEX 都是 0，码流与 dict=none 语义一致。几何参数：photo 的 group_rows=512、blocks_per_row=192；win_img28 的 group_rows=1200、blocks_per_row=720。

## 3. CUDA 原型实现

实现位于 [qn_cuda_bench.cu](qn_cuda_bench.cu)（设备 kernel 加 host 基准程序）。它只接受固定布局的基线语法：YUV 4:2:0、alpha=0、单 Slice、dict=none、diff2=1、LEFT、无长匹配与 Tag 分组；要求 W%32==0 且 H 为偶数（两个数据场景都满足），因此所有块都是 16 样本完整块，没有短尾和 INDEX。头字段在 host 逐一校验（magic、version、model、sampling、alpha、宽高、flags==4、slice_rows==0、保留位、total_tags==group_rows×blocks_per_row）。

### 3.1 三种解码 kernel

所有 kernel 都利用同一事实：LEFT 预测在每行内按链累计，4:2:0 的一个扫描组行有 4 条互相独立的链（Y 上行、Y 下行、U、V），左值在行首为 0。流顺序是每个 32 列组内的 Y 上左、上右、下左、下右、U、V 六个块，因此 tag 读取是串行的。

- `decode_rows_kernel<NV12>`：一个线程处理一个扫描组行，线程内顺序解析该行全部块并维护 4 个左值，直接写到 Y/U/V 平面（NV12 的 UV 交错写）。CTA 使用 32 线程；每块解码函数内联展开 16 样本。
- `decode_chains_kernel<NV12>`：每个扫描组行 4 个线程，各负责一条链；每个线程都顺序读取该行 192/720 个 tag 以推进位置，但只解码属于自己链的块。warp 按链同质映射（`warp & 3` 决定链，32 个 lane 对应 32 个组行），同一 warp 内的跳过/解码分支与 tag 路径一致，避免链间分化。
- `decode_cta_row_kernel<NV12>`：一个 CTA 处理一个扫描组行。阶段 1 把该行码流载荷协作拷入共享内存；阶段 2 由线程 0 在共享内存中串行解析所有块偏移并记录 `soff[]`；阶段 3 全 CTA 并行对每个块做“左值=0”的局部解码，得到 16 B 基础向量和 `sinfo`（ADD/RESET 与末字节）；阶段 4 由 4 个线程沿 4 条链做标量进位扫描（RAW 重置进位，DIFF/RUN 的末字节为 base_last，RUN 的基础向量为 0 且为 ADD）；阶段 5 把进位加到基础向量上并按布局写到全局平面。只对完整块成立的“基础值 + 左值”可加性是阶段 3–5 的前提。

### 3.2 GPU 侧行偏移解析

单 Slice 码流没有目录，group row 的起点必须从流头顺序推导。实现了两条只依赖 GPU 的路径：

1. **全位置指针跳跃**：对载荷的每个字节位置 `i`（候选块起点）定义一跳 `jump[i] = i + 1 + payload(tag[i])`，tag 不在 0..3 或越界为 −1，流尾为哨兵 `n_payload`。`jump_init_kernel` 建一跳表，`jump_double_kernel` 以倍增得到 2、4、…、2^k 个块后的位置（k 取 blocks_per_row 的最高位，photo 到 128、win_img28 到 512），`rowjump_from_levels_kernel` 把各层组合成“一个组行”的跳跃 `rowjump[i]`，`walk_rows_kernel` 用 1 个线程从位置 0 走 group_rows 步得到 `roff[0..group_rows]`（字节偏移）。
2. **候选紧凑化**：只保留“tag ∈ 0..3 且 payload 不越界”的位置（photo 155,352 个，占 16.6%；win_img28 2,245,692 个，占 35.7%）。`compact_init_kernel` 用 warp 聚合的 atomicAdd 建立 `map[i]`（位置到紧凑索引）与 `list[idx]`，一次 D2H 同步读回候选数 M；随后 `compact_jump_kernel`、对 M 大小的倍增、`rowjump_compact_kernel` 与 `walk_compact_kernel` 得到 `roff`。

此外 host 侧也可以顺序走 tag 得到行偏移（`host_row_parse`，与 `gpu_e2e_keep_vram_host_offsets_*` 的“行偏移免费”口径区分）。`gpu_parse_compact_plus_*` 与 `gpu_e2e_keep_vram_compact_parse_*` 包含第 2 条的完整代价（含读回 M 的一次 host 同步）。

### 3.3 正确性验证

host 端对每条路径都做逐字节比较：`memcmp`/逐字节统计 mismatches，并读取 kernel 的原子错误标志 `d_err`（非法 tag、块数与行长度不一致等都会累加）。验证过的路径包括：GPU 全位置解析 + `decode_rows_kernel`；host 行偏移 + rows kernel；chains kernel（用 GPU 解析的 `roff`）；CTA-row kernel（用 GPU 解析的 `roff`）；紧凑化 GPU 解析后核对 `roff` 与 host 行偏移完全一致，再经 CTA-row 解码逐字节比较。最后再对测量结束后的显存输出做一次比较。两轮 `cuda_bench.json` 与 `cuda_bench_repeat.json` 的四个场景 `verify_ok` 都是 true，`mismatches=0`，设备错误标志 0。

### 3.4 测量方法

- GPU-only 操作（三个解码 kernel、解析、H2D/D2H 拷贝、解析+解码组合）用 `cudaEventRecord`/`cudaEventElapsedTime` 计时：每次采样在一个事件对之间连续 launch `inner` 次（1024² 的 kernel 级操作 inner=10，3840×2400 的为 2；内存拷贝 inner=1），取每次调用的平均值作为一个样本。
- 端到端与 CPU 操作（`cpu_fastpath_*`、`host_row_parse`、`gpu_e2e_*`、`cpu_decode_plus_h2d_raw_keep_vram`）用 `steady_clock` 的墙钟时间，在 `cudaStreamSynchronize(0)` 后停止。端到端包含 host 提交、同步与 WDDM 开销；GPU-only 的 event 时间不含这些。
- 每场景预热 3 次、取 25 个样本，报告 median、min、p95、max 与按原始帧像素数换算的 MP/s。全部数字为 `results/cuda_bench.json`（主）与 `results/cuda_bench_repeat.json`（重复），完整表见 [results/SUMMARY.md](results/SUMMARY.md)。
- 拷贝使用 `cudaHostAlloc` 的 pinned host 缓冲；`h2d_stream` 传压缩码流，`h2d_raw` 传原始帧（1,572,864 B 或 13,824,000 B），`d2h_raw` 读回解码结果。
- CPU 参考是 `research/qoi-next/fastpath/qn_fast_decode.hpp` 的 `decode_nv12/decode_i420`，`UNPACK_SIMD + DICT_NONE`（主参考）与 `UNPACK_SCALAR + DICT_NONE`（诊断），由 Windows 的 clang++ 22.1.8 编译；本机未做绑核。
- 端到端口径：`gpu_e2e_keep_vram_host_offsets_cta` = H2D 码流 + H2D `roff` + CTA-row kernel + 同步，结果留在显存；`gpu_e2e_keep_vram_compact_parse_plus_cta/chains` = H2D 码流 + 紧凑化 GPU 解析 + 对应解码 + 同步；`gpu_e2e_keep_vram_host_parse_plus_cta` = host 顺序解析 + H2D 码流 + H2D `roff` + CTA-row + 同步；`cpu_decode_plus_h2d_raw_keep_vram` = CPU fastpath SIMD 解码到 pinned 缓冲 + H2D 原始帧 + 同步；`gpu_e2e_with_d2h_readback` = H2D 码流 + 全位置 GPU 解析 + rows kernel + D2H 读回 + 同步（包含校验回读）。

## 4. 性能结果

以下为 25 样本中位数（µs）；“重复”为第二轮 `cuda_bench_repeat.json` 的同项中位数。主测量 MP/s 按原始帧像素数换算。

### 4.1 photo/nv12（1024×1024，7.128 bpp）

| 操作 | 主测量 µs | 重复 µs | 主测量 MP/s | 主测量 p95 µs |
| --- | ---: | ---: | ---: | ---: |
| cpu_fastpath_simd_none | 467.10 | 322.80 | 2244.9 | 558.50 |
| cpu_fastpath_scalar_none | 917.30 | 932.00 | 1143.1 | 1290.66 |
| host_row_parse | 271.32 | 287.18 | 3864.7 | 313.91 |
| kernel_decode_rows | 196.81 | 197.94 | 5327.8 | 330.18 |
| kernel_decode_chains | 102.43 | 103.21 | 10236.8 | 188.89 |
| kernel_decode_cta_row | 48.72 | 48.74 | 21521.1 | 86.39 |
| gpu_parse_levels_rows（全位置） | 337.93 | 279.35 | 3103.0 | 486.81 |
| gpu_parse_compact_total | 246.58 | 219.75 | 4252.5 | 401.46 |
| h2d_stream（934,312 B） | 82.78 | 76.74 | 12666.4 | 94.65 |
| h2d_raw（1,572,864 B） | 128.03 | 126.08 | 8190.0 | 142.39 |
| d2h_raw（1,572,864 B） | 130.91 | 163.39 | 8009.8 | 136.82 |
| gpu_e2e_keep_vram_host_offsets_cta | 198.80 | 174.30 | 5274.5 | 286.92 |
| gpu_e2e_keep_vram_compact_parse_plus_cta | 429.30 | 369.50 | 2442.5 | 947.64 |
| gpu_e2e_keep_vram_compact_parse_plus_chains | 461.10 | 470.70 | 2274.1 | 995.20 |
| gpu_e2e_keep_vram_host_parse_plus_cta | 459.50 | 466.00 | 2282.0 | 631.10 |
| cpu_decode_plus_h2d_raw_keep_vram | 494.20 | 637.90 | 2121.8 | 793.34 |
| gpu_e2e_with_d2h_readback | 1010.60 | 1011.10 | 1037.6 | 1378.46 |

### 4.2 photo/i420（1024×1024，7.128 bpp）

| 操作 | 主测量 µs | 重复 µs | 主测量 MP/s | 主测量 p95 µs |
| --- | ---: | ---: | ---: | ---: |
| cpu_fastpath_simd_none | 353.20 | 354.97 | 2968.8 | 540.61 |
| cpu_fastpath_scalar_none | 896.50 | 897.80 | 1169.6 | 1228.22 |
| host_row_parse | 270.34 | 274.72 | 3878.7 | 323.38 |
| kernel_decode_rows | 97.81 | 97.84 | 10720.1 | 180.50 |
| kernel_decode_chains | 69.51 | 69.86 | 15085.2 | 118.55 |
| kernel_decode_cta_row | 30.69 | 30.70 | 34161.8 | 35.06 |
| gpu_parse_levels_rows（全位置） | 273.41 | 269.31 | 3835.2 | 382.13 |
| gpu_parse_compact_total | 273.00 | 227.59 | 3841.0 | 478.60 |
| h2d_stream（934,312 B） | 76.13 | 76.86 | 13773.9 | 77.55 |
| h2d_raw（1,572,864 B） | 128.38 | 126.53 | 8167.5 | 141.53 |
| d2h_raw（1,572,864 B） | 128.99 | 157.70 | 8129.0 | 132.57 |
| gpu_e2e_keep_vram_host_offsets_cta | 171.30 | 185.50 | 6121.3 | 484.22 |
| gpu_e2e_keep_vram_compact_parse_plus_cta | 368.60 | 371.60 | 2844.8 | 574.00 |
| gpu_e2e_keep_vram_compact_parse_plus_chains | 433.20 | 416.00 | 2420.5 | 1067.56 |
| gpu_e2e_keep_vram_host_parse_plus_cta | 508.00 | 439.70 | 2064.1 | 675.32 |
| cpu_decode_plus_h2d_raw_keep_vram | 528.10 | 540.50 | 1985.6 | 707.74 |
| gpu_e2e_with_d2h_readback | 1004.30 | 924.30 | 1044.1 | 1487.58 |

### 4.3 win_img28/nv12（3840×2400，5.458 bpp）

| 操作 | 主测量 µs | 重复 µs | 主测量 MP/s | 主测量 p95 µs |
| --- | ---: | ---: | ---: | ---: |
| cpu_fastpath_simd_none | 8921.33 | 9213.70 | 1033.0 | 10082.02 |
| cpu_fastpath_scalar_none | 11273.60 | 11406.60 | 817.5 | 13643.94 |
| host_row_parse | 2549.86 | 2392.68 | 3614.3 | 2668.01 |
| kernel_decode_rows | 795.52 | 805.87 | 11584.9 | 1329.51 |
| kernel_decode_chains | 447.30 | 437.20 | 20603.8 | 767.47 |
| kernel_decode_cta_row | 691.82 | 687.06 | 13321.3 | 1230.54 |
| gpu_parse_levels_rows（全位置） | 1814.16 | 1673.14 | 5080.0 | 2047.74 |
| gpu_parse_compact_total | 1033.62 | 1108.99 | 8916.3 | 1651.10 |
| h2d_stream（6,288,156 B） | 511.46 | 531.46 | 18019.1 | 543.71 |
| h2d_raw（13,824,000 B） | 1154.59 | 1144.74 | 7982.0 | 1284.50 |
| d2h_raw（13,824,000 B） | 1175.46 | 1226.69 | 7840.4 | 1326.90 |
| gpu_e2e_keep_vram_host_offsets_cta | 1339.80 | 1297.40 | 6878.6 | 1791.98 |
| gpu_e2e_keep_vram_compact_parse_plus_cta | 2507.40 | 2449.90 | 3675.5 | 3620.30 |
| gpu_e2e_keep_vram_compact_parse_plus_chains | 2299.00 | 2165.90 | 4008.7 | 3146.52 |
| gpu_e2e_keep_vram_host_parse_plus_cta | 4021.30 | 4175.60 | 2291.8 | 4937.78 |
| cpu_decode_plus_h2d_raw_keep_vram | 10060.20 | 10620.70 | 916.1 | 11467.14 |
| gpu_e2e_with_d2h_readback | 5519.60 | 5290.20 | 1669.7 | 5776.22 |

### 4.4 win_img28/i420（3840×2400，5.458 bpp）

| 操作 | 主测量 µs | 重复 µs | 主测量 MP/s | 主测量 p95 µs |
| --- | ---: | ---: | ---: | ---: |
| cpu_fastpath_simd_none | 8996.90 | 9407.73 | 1024.4 | 10000.12 |
| cpu_fastpath_scalar_none | 11728.00 | 12351.90 | 785.8 | 13135.60 |
| host_row_parse | 2426.22 | 2458.20 | 3798.5 | 2547.52 |
| kernel_decode_rows | 628.43 | 629.76 | 14665.1 | 1025.27 |
| kernel_decode_chains | 455.36 | 455.68 | 20238.9 | 820.43 |
| kernel_decode_cta_row | 636.94 | 638.05 | 14469.1 | 1024.80 |
| gpu_parse_levels_rows（全位置） | 1727.57 | 1714.98 | 5334.7 | 2159.91 |
| gpu_parse_compact_total | 1129.07 | 1211.92 | 8162.5 | 1629.86 |
| h2d_stream（6,288,156 B） | 509.60 | 529.79 | 18084.8 | 561.49 |
| h2d_raw（13,824,000 B） | 1156.77 | 1146.30 | 7967.0 | 1303.82 |
| d2h_raw（13,824,000 B） | 1255.62 | 1195.26 | 7339.8 | 1415.07 |
| gpu_e2e_keep_vram_host_offsets_cta | 1324.90 | 1252.90 | 6956.0 | 1853.32 |
| gpu_e2e_keep_vram_compact_parse_plus_cta | 2528.30 | 2538.90 | 3645.1 | 3620.30 |
| gpu_e2e_keep_vram_compact_parse_plus_chains | 2153.20 | 2220.40 | 4280.1 | 3037.84 |
| gpu_e2e_keep_vram_host_parse_plus_cta | 3864.30 | 4098.80 | 2384.9 | 4997.56 |
| cpu_decode_plus_h2d_raw_keep_vram | 9853.70 | 10236.20 | 935.3 | 12380.98 |
| gpu_e2e_with_d2h_readback | 5622.50 | 6355.80 | 1639.1 | 6572.34 |

### 4.5 解析子项拆分（主测量，µs）

| 子项（photo/nv12） | 全位置 | 紧凑化 |
| --- | ---: | ---: |
| init（紧凑化含读回 M 的一次 host 同步） | 13.89 | 51.70 |
| 稀疏跳跃表（transition；全位置无对应项） | — | 10.16 |
| 倍增（到 2^k 个块） | 157.27 | 54.57 |
| rowjump 组合 | 23.78 | 8.77 |
| walk_rows（单线程 512 步） | 73.91 | 73.93 |
| 合计 | 337.93 | 246.58 |

win_img28/nv12 的合计为 1814.16（全位置）与 1033.62（紧凑化）；其中展开项为：init 64.61/177.09、transition —/91.33、倍增 1005.68/322.32、rowjump 232.42/101.31、walk 161.76/175.86。

### 4.6 解读

- **解码 kernel**：photo/nv12 上 thread-per-row 为 197 µs，chain 为 102 µs，CTA-row 为 49 µs（21.5 G MP/s）；i420 对应 98/70/31 µs（34.2 G MP/s）。win_img28 上 chains 最快（447 µs，20.6 G MP/s），略快于 rows（796 µs）与 CTA-row（692 µs），i420 的 chains 为 455 µs。相对 CPU fastpath SIMD none，kernel-only 提升约 6.6–9.6×（photo/nv12，主/重复比对）与约 20–21×（win_img28）。
- **“行偏移免费”端到端**（`gpu_e2e_keep_vram_host_offsets_cta`）：photo/nv12 199/174 µs，photo/i420 171/186 µs，win_img28/nv12 1340/1297 µs，win_img28/i420 1325/1253 µs。相对 CPU 解码→上传原图（494/638、528/541、10060/10621、9854/10236 µs）分别快约 2.5/3.7×、3.1/2.9×、7.5/8.2×、7.4/8.2×。
- **完全 GPU 解析的单 Slice 端到端**：photo/nv12 用紧凑解析 + CTA 为 429/370 µs（2.44/2.84 G MP/s）；对照 CPU 解码→上传 494/638 µs，略快或持平；相对 CPU fastpath 解码本身（467/323 µs）大致持平。win_img28/nv12 用紧凑解析 + chains 为 2299/2166 µs，相对 CPU 解码→上传 10060/10621 µs 快约 4.4/4.9×。
- **传输**：pinned H2D/D2H 的有效带宽约 11–12.5 GB/s（`h2d_stream` photo 82.8 µs 对 934 KB，win_img28 511 µs 对 6.29 MB；`h2d_raw` photo 128 µs 对 1.57 MB，win_img28 1155 µs 对 13.82 MB），与 PCIe 3.0 x16 的实际 DMA 量级一致。带 D2H 回读的端到端仅用于参考（它包含校验回读，不应与“留在显存”的端到端对比）。

## 5. 带字典码流的 GPU 适配障碍（定性分析）

以下均针对 prototype 的语义，本轮没有实现带字典码流的 GPU 解码器，也没有相应实测；不能把第 4 节的 dict=none 数字外推到 direct/FIFO。

### 5.1 direct 与 FIFO 的全局顺序依赖

- direct：每个完整 DIFF2/DIFF4/RAW 块解码后，对其 16 字节原值做 16 轮 FNV-1a（64 位乘法链）得到 0..63 的槽号，写入 16 字节并置有效位；INDEX（0x40..0x7F）读取该槽当前内容。64 个槽（1 KB 数据 + 64 B 有效位）由所有分量、所有行、所有扫描组共享；写槽会覆盖旧内容，影响之后的 INDEX。因此**一个块能否解码（或写到哪个槽）取决于此前所有块按流顺序产生的写入历史**；按扫描组行、按链并行的前提（链间独立）被破坏。即使把字典放进共享内存，每行一份副本也无法与帧级共享状态等价：行 r 开始时需要的槽内容来自此前所有行的写入。
- FIFO：省掉哈希，但每个完整 DIFF/RAW 块推进写指针 `wptr`（模 64）并写入该槽；INDEX 读取槽历史。写槽序列只由“前面发生过多少次 DIFF/RAW 写入”决定（仍要顺序区分 RUN/INDEX/短尾不写），而读槽得到的内容依赖前 64 次写入的具体字节 → 仍是一个跨块、跨行、帧级的状态机。
- 这两个模式的“串行历史”是**语义层面**的，不能在不改码流语义的前提下让各行独立解码。可考虑的 GPU 化路径都需要格式/容器层配合（第 6 节）：(a) Slice 内重置字典与写指针，使状态按 Slice 局部化，然后一个 CTA 顺序解一个 Slice（Slice 小到可以并行多个 CTA）；(b) 若必须保持帧级字典，则改写字典规则（例如 FIFO 改为按块内容寻址、去重/版本化索引），这属于格式设计变化而不是 GPU 适配实现。

### 5.2 变长标签与扫描组交错

- 4:2:0 的流顺序在每个 32 列组内为 Y 上左、上右、下左、下右、U、V 交错；Y 上行/下行与 U、V 的 LEFT 链彼此独立，但 tag 字节的位置依赖前面所有块的载荷长度（1/5/9/17 字节，短尾另有规则），所以**至少需要一次按流顺序的标签解析**才能知道每块的字节偏移。本轮 GPU 指针跳跃正是为这一步付出的代价：工作量 O(字节数 × log 每行块数)，在 photo 上约 0.22–0.34 ms，在 win_img28 上约 1.0–1.8 ms；host 串行解析也不便宜（0.27 ms 与 2.5 ms）。
- 解析出的标签类型本身并行可读：一旦块偏移已知，块内解码（我们的 CTA-row 阶段 3）与进位扫描（阶段 4）都可以并行。因此单 Slice 的瓶颈是“偏移发现”，而不是样本重建。
- 本轮实测的 kernel 级数字（例如 photo 的 21.5 G MP/s 仅 kernel-only）不能被当成端到端吞吐；第 4 节同时列出了解析、传输、e2e 与 CPU 对照。

### 5.3 Slice 重置的潜在作用

prototype 约定 `slice_rows>0` 时每个 Slice 独立重置左值、`upper_last`、字典有效位与 FIFO 写指针，且 Slice 边界按组行对齐（4:2:0 要求 slice_rows 为偶数）。每个 Slice 的载荷是独立字节区间，目录给出偏移与长度。对 GPU，这意味着：(a) Slice 的 block 位置可以由目录直接得到，**消除全局指针跳跃解析**；(b) 字典状态在 Slice 内局部化，可以放进 CTA/共享内存；(c) 各 Slice 可以映射到不同 CTA 并行。代价是 Slice 目录与可能的码率变化（bench 报告已有 CPU 结果）；建议在下一阶段实测 GPU 上的 slice_rows 折中（例如 8/16/32 行）并把 Slice 目录放在容器层而不是码流核心。本轮只测单 Slice（slice_rows=0），未实现 Slice 码流的 CUDA 解码。

### 5.4 局部 Tag 分离（tag_group）的潜在作用

`tag_group=16/32` 把每批的标签集中写在一起（批头 n 个标签字节，随后按标签顺序的载荷）。对 GPU 的意义：标签流变成定长条目、每批可先整体读取标签（无需先解长度就能知道块类型），将“每块一次的串行依赖”放宽到“每批一次”；批内块可并行取偏移（从批头与各标签载荷长度做前缀和，16/32 个元素）。代价是每批多 1 个 n 字节、短尾需要 TAIL 标签，之前的 CPU 统计显示无稳定收益且略增码率。GPU 上它可能把解析成本降一个量级，但这需要实际用 tag_group 码流做 CUDA 解码实验（本轮未做），不能仅凭 CPU 结果判定。

### 5.5 其他

- 2D 预测器（pred420）会引入上行依赖（Y 下行依赖同列上行样本），超出本轮 LEFT 范围；长匹配（LM）让一组复制左邻组，削弱按行并行；RGB 跨通道变换/多档位位宽/短尾/alpha 都会增加分支和边界情况。本轮原型只覆盖固定 4:2:0、完整块、LEFT、dict=none 的最小集合。
- direct 的 FNV 在 GPU 线程上同样是 16 轮 64 位乘法依赖链；即使忽略全局状态，其逐块指令成本也不低。若格式保留 direct，应同时考虑更便宜的哈希并重测命中率/码率；FIFO 的哈希成本为零但仍受状态机串行限制。

## 6. 下一步建议

1. **把 Slice（或容器层行组目录）作为 GPU 路径的一等入口**：本轮“行偏移免费”的端到端已经显示 GPU 解码的潜力（photo/nv12 199/174 µs，win_img28/nv12 1340/1297 µs）。下一阶段应在 GPU 上实测 slice_rows 的多档（8/16/32/64）与 bpp/延迟折中，并确认目录在容器层时 CPU 与 GPU 共用同一索引。
2. **若保持单 Slice**：GPU 解析可继续优化——用 cooperative launch/grid sync 把 9–20 次小 kernel 合成一次（当前每次 kernel 约 10 µs 启动开销），或用块级/批级解析降低 log 因子；目前 photo 上紧凑化解析 247/220 µs 仍与整个 CPU fastpath 解码（467/323 µs）同量级。不要把解析成本留在 host 后当作 GPU-only 结果报告。
3. **字典**：在 Slice 化之后把 64 槽字典（1 KB + 64 B valid + wptr）放进共享内存、每 Slice 一份；Slice 内部仍按流顺序由 CTA 串行解码（或按链分线程，但写/读历史要顺序化）。若坚持帧级字典，考虑改变规则（FIFO、便宜哈希、去重表、或编码器输出显式索引）而不是在 GPU 上复现串行历史；任何规则变化都要重测码率与命中率。
4. **tag_group 在 GPU 上实测**：它是把变长串行解析变成“批级定长标签 + 载荷前缀和”的最直接格式杠杆；即使 CPU 无收益，也值得用 GPU 原型验证。
5. **工程化**：把 `gpu_e2e_*` 的 host 同步/提交开销摊销（多帧批量提交、多 stream、避免逐帧 `cudaStreamSynchronize`）；H2D 本身在 photo 上 83 µs、win_img28 上 511 µs，不能忽略。GPU 解码若只到 20 G MP/s（约 50 µs/帧），e2e 将主要由上传、解析与提交开销决定。
6. **范围**：近期只建议把 dict=none（或每 Slice 无字典命中）的固定布局 4:2:0 路径保留为 GPU 研究原型；不要据本报告对 direct/FIFO、短尾、奇数尺寸、RGB、alpha 的 GPU 性能作结论。

## 7. 局限

- 只覆盖 YUV 4:2:0、alpha=0、单 Slice、dict=none、diff2=1、LEFT、无长匹配/Tag 分组/2D 预测器，且要求 W%32==0 与 H 为偶数、无短尾；不支持 INDEX（dict=none 下 INDEX 非法）。GPU 解码器不是完整实现，也不是规范草案的参考实现。
- 带字典（direct/FIFO）、Slice、tag_group 的影响只有机制分析，没有 GPU 实测；相关数量不能从 dict=none 外推。
- 测量在共享桌面上进行，GPU 同时被其他桌面进程使用，CPU 未绑核；两轮中位数存在差异（例如 photo/nv12 的 CPU fastpath 467 对 323 µs；p95 可达中位数的 2 倍）。表中同时给出两轮与 min/p95，结论只应看作相对量级。时钟在探测时为 1350 MHz（最大 2190 MHz）。
- 计时不含首次 CUDA context 创建、模块加载与显存分配（都在 warmup 之前完成）；GPU-only 的 event 时间不含 host 提交延迟，端到端墙钟含 WDDM 提交与 `cudaStreamSynchronize` 开销（photo 上约 50–70 µs，win_img28 上约 140 µs）。
- Windows 上 CPU fastpath 由 clang++ 22.1.8 编译；WSL/GCC 报告的历史参考为 photo/nv12 3,547 MP/s、i420 3,660、win_img28/nv12 1,060。本机 clang 测得 2.24–3.25 G（photo/nv12）与 1.03 G（win_img28/nv12），量级一致但不用于跨编译器比较。
- GPU 解析的紧凑化路径需要一次 D2H 同步读回候选数 M，已计入 `gpu_parse_compact_*` 与对应端到端；host 行解析与“行偏移免费”的端到端分别列出，避免混淆。

## 8. 复跑

在 Windows 仓库根目录 `E:\Git\qoipp\.agents\worktrees\feat-qoi-next` 执行：

```powershell
pwsh -NoProfile -File research/qoi-next/cuda/build_windows.ps1
pwsh -NoProfile -File research/qoi-next/cuda/collect_env.ps1
wsl.exe -- bash -lc 'cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next && python3 research/qoi-next/cuda/wsl_cuda_probe.py bin/qoi-next-research/cuda/linux/wsl_smoke.ptx'
wsl.exe -- bash -lc 'cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next && bash research/qoi-next/cuda/build_data.sh'
.\bin\qoi-next-research\cuda\windows\smoke_kernel.exe
.\bin\qoi-next-research\cuda\windows\qn_cuda_bench.exe --samples 25 --warmup 3 --out research\qoi-next\cuda\results\cuda_bench.json
wsl.exe -- bash -lc 'cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next && python3 research/qoi-next/cuda/make_tables.py'
```

或直接执行 `pwsh -NoProfile -File research/qoi-next/cuda/run_all.ps1`。`build_data.sh` 会把 raw 与 `.qn` 写到 `bin/qoi-next-research/cuda/data/` 并生成 manifest；`qn_cuda_bench.exe` 的 `--only` 可过滤场景（如 `--only photo/nv12`），`--data-dir` 可指定数据目录。

## 9. 文件清单

源码与脚本（`research/qoi-next/cuda/`）：

- [qn_cuda_bench.cu](qn_cuda_bench.cu)：CUDA 解码 kernel、指针跳跃/紧凑化解析、host 基准与 JSON 输出。
- [smoke_kernel.cu](smoke_kernel.cu)、[nvcc_minimal.cu](nvcc_minimal.cu)、[wsl_smoke_kernel.cu](wsl_smoke_kernel.cu)、[wsl_cuda_probe.py](wsl_cuda_probe.py)：环境可行性最小验证。
- [gen_data.cpp](gen_data.cpp)、[data_manifest.py](data_manifest.py)、[build_data.sh](build_data.sh)：输入生成与扫描/哈希清单。
- [build_windows.ps1](build_windows.ps1)、[collect_env.ps1](collect_env.ps1)、[run_all.ps1](run_all.ps1)、[make_tables.py](make_tables.py)。
- [results/cuda_bench.json](results/cuda_bench.json)、[results/cuda_bench_repeat.json](results/cuda_bench_repeat.json)、[results/SUMMARY.md](results/SUMMARY.md)、[results/manifest.json](results/manifest.json)、[results/env_windows.txt](results/env_windows.txt)、[results/env_wsl.txt](results/env_wsl.txt)、`results/cuda_bench_run.log`、`results/cuda_bench_repeat_run.log`。

构建产物与数据（`bin/qoi-next-research/cuda/`，被 `.gitignore` 忽略）：`windows/smoke_kernel.exe`、`windows/qn_cuda_bench.exe`、`linux/wsl_smoke.ptx`、`data/{photo,win_img28}_{nv12,i420}.{raw,qn}`、`data/manifest.json`，以及各次构建日志。
