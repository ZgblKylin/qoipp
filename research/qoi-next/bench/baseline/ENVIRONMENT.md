# WSL x86-64 基准环境

## 主机与软件

所有基准在 WSL2 Linux 中运行。原始环境输出见 [environment.txt](environment.txt) 与 [probe_perf_tsc.txt](probe_perf_tsc.txt)（采集时间 2026-12-24T15:24:07Z）。

- 内核：`Linux 6.18.58.1-microsoft-standard-WSL2 x86_64`；发行版 Arch Linux rolling；`systemd-detect-virt` 报告 `wsl`，`/proc/cpuinfo` 报告 Hypervisor vendor 为 Microsoft、Virtualization type 为 full。
- CPU：Intel Core i9-9900K @ 3.60 GHz，8 物理核、16 逻辑 CPU，每核 2 个 SMT 线程，1 socket。L1d 32 KiB/核，L1i 32 KiB/核，L2 256 KiB/核，L3 16 MiB。CPU 0–7 是各物理核的 0 号线程，CPU 8–15 是对应物理核的兄弟线程；CPU 0 与 8 同核。单线程基准绑定 CPU 0，多线程基准绑定 0 起连续的前 N 个物理核线程（0–7）。
- 内存：15 GiB RAM，4 GiB swap；cgroup `cpu.max` 为 `max 100000`，`cpuset.cpus.effective` 为 0–15，`nproc` 为 16。
- 编译器与构建工具：GCC/G++ 16.2.1 20260810，GNU ld 2.47，CMake 4.5.0，GNU Make 4.4.1。
- LZ4：系统 liblz4 1.11.1（`pkg-config --modversion liblz4` 与 Arch 包 `lz4 1:1.11.1-1` 一致）。头文件为 `/usr/include/lz4.h`、`/usr/include/lz4frame.h`，库为 `/usr/lib/liblz4.so` → `liblz4.so.1`；`codec_compare` 动态链接该库。

## 构建

`codec_compare` 由仓库 `benchmark/` 的目标直接构建，未修改其源码：

```sh
cmake -S benchmark -B /tmp/qn-bench-a -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=g++ -DCMAKE_C_COMPILER=gcc
cmake --build /tmp/qn-bench-a --target codec_compare -j 8
cp /tmp/qn-bench-a/codec_compare bin/qoi-next-research/build/bench-a/
```

构建目录放在 WSL 原生 `/tmp`，是因为仓库位于 `/mnt/e`（9p）时 CMake 在 `configure_file` 处报告 `Operation not permitted`，无法在该挂载上完成配置；这是挂载行为，与源码无关。`bin/qoi-next-research/build/bench-a/` 保存可执行文件（sha256 `37323ff1fbea70b19958f3868c9692c68ae1d25892304c635cfcf7da2c01c3ca`）、`CMake` 配置与构建日志。实际编译选项为 `-O3 -DNDEBUG -O2 -DNDEBUG -Wall -Wextra -Wpedantic`，后出现的 `-O2` 生效；C++14 与 C11；链接 `/usr/lib/liblz4.so`。

## 计时、绑核与频率

- `codec_compare` 用 `sched_setaffinity` 绑定 `--cpu 0`。每个方向先对全部实现做 3 次预热（另有 200 ms 的全局 CPU/缓存预热），再按 `(sample + k) % n` 轮转顺序取 25 组单次耗时，报告各实现耗时的中位数。bps 为 `encoded_bytes × 8 / (W × H)`，MP/s 为 `W × H / 耗时 / 10^6`。
- `codec_compare` 的 qoipp、qoypp 使用预分配输出缓冲区，计时不含内存分配；上游 qoi/qoy 每次调用自行分配返回缓冲区，分配计入其耗时；LZ4 的 context 与压缩、解压缓冲区在构造阶段建立并跨样本复用。
- WSL 内没有 `cpufreq` sysfs 与 governor（`/sys/devices/system/cpu/cpu0/cpufreq` 不存在），无法设置或读取实际频率；`/proc/cpuinfo` 的 `cpu MHz` 恒为 3599.999，标志包含 `tsc`、`rdtscp`、`tsc_known_freq`，不含 `constant_tsc`。用 `CLOCK_MONOTONIC_RAW` 标定 `__rdtscp` 得到 3.6000–3.6023 GHz（不同次运行）。虚拟机中的核心频率、Turbo 与宿主机负载不可控，TSC 换算的 cycles 只作为相对参考，不能当作目标 Xeon 的周期数。
- `perf_event_paranoid` 为 2，`kptr_restrict` 为 0，镜像内未安装 `perf` CLI。自写探针经 `perf_event_open` 成功打开当前线程（`exclude_kernel=1`、`exclude_hv=1`）的硬件事件 `cycles`、`instructions`、`branch-instructions`、`branch-misses`、`cache-references`、`cache-misses` 以及 `task-clock` 等软件事件，探针输出见 [probe_perf_tsc.txt](probe_perf_tsc.txt)。后续基准通过该接口读取每线程硬件计数；打不开时回退到 `__rdtscp` 与 `CLOCK_MONOTONIC_RAW` 换算。
- 同机还有其它工作流并发运行，`/proc/loadavg` 在阶段 A 期间约 0.6–1.1。重复测量的绝对值有可见波动，见 [STAGE_A.md](STAGE_A.md) 的“噪声与复测条件”。跨平台的绝对值不能混用。

## README 参考机差异

README 的 x86-64 参考机为 Intel Xeon Platinum 8580，GCC 12.2，liblz4 1.9.3。本机为 Intel Core i9-9900K，GCC 16.2.1，liblz4 1.11.1。按 README 命令的用例集测得的逐项比较见 [vs_readme_xeon.csv](vs_readme_xeon.csv)：

- qoipp 与 qoypp 的 bps 在全部 11 个对应用例上与 README 一致（差异不超过 0.001 bpp，来自四舍五入）。
- LZ4 Frame 的 bps 有 5 项明显不同：`ui_4ch` 0.169 对 0.289，`gradient_3ch` 7.794 对 7.601，`alpha_4ch` 29.751 对 29.766，`gradient/nv12` 0.156 对 0.188，`ui/nv12` 0.064 对 0.094；`photo/yuv420p` 与 `alpha/yuva420p` 只差 0.001，可视为舍入。liblz4 版本不同时 LZ4 码流与码率不能与 README 的绝对值混用。
- 吞吐量：全部 33 个实现-用例组合的编码中位比值为参考机的 0.30–1.12 倍（中位数 0.77），解码中位比值为 0.33–1.24 倍（中位数 0.75）。`qoipp`/`qoypp` 的编码比值为 0.30–1.12 倍（中位数 0.75），解码比值为 0.46–1.24 倍（中位数 0.77）。例如 `photo/nv12` 的 qoypp 解码为 509.96 对 720.67 MP/s，LZ4 解码为 4729.49 对 8000.18 MP/s；`ui_4ch` 的 qoipp 编码为 539.78 对 1819.97 MP/s。也有个别项本地更快，例如 `gradient_3ch` 的 LZ4 解码 615.95 对 546.49 MP/s、`photo/nv12` 的 qoy 上游解码 447.75 对 401.19 MP/s。相对比值同样不能从参考机移植，本报告只用本机同次对照计算相对值。

## memcpy 参考方法

`memcpy` 参照是独立程序 [../src/bw_memcpy.cpp](../src/bw_memcpy.cpp)，由 [../scripts/run_memcpy.sh](../scripts/run_memcpy.sh) 编译运行，结果见 [memcpy_1024.json](memcpy_1024.json) 与 [memcpy_1024.txt](memcpy_1024.txt)。方法如下：

- `posix_memalign` 分配 64 B 对齐的源、目标缓冲，两者字节数相同且与对应 1024×1024 帧的原始载荷一致（Y 1 MiB、NV12/I420 1.5 MiB、YUVA420 2 MiB、RGB24 3 MiB、RGBA32 4 MiB）。源缓冲先写入字节图案，目标缓冲先清零；每个缓冲只分配一次并跨全部样本复用。
- 线程绑定 CPU 0。预热 3 次 `memcpy`；随后取 25 组单次 `memcpy`。每组在 `__rdtscp` 与 `CLOCK_MONOTONIC_RAW` 的包围下只执行一次 `memcpy`；每次计时结束后在计时区间外对整个目标缓冲做 `memcmp` 校验。
- 报告 25 组的中位数耗时、MB/s（10^6 字节每秒）、按每帧 1024×1024 像素换算的 MP/s、TSC cycles/字节，以及经 `perf_event_open` 读取的硬件 cycles/字节（基于 task 级 excluded-kernel 计数）。TSC 频率在程序启动时用 `CLOCK_MONOTONIC_RAW` 标定。
- 同次运行中 `perf_event_open` 的 `instructions` 计数对 `memcpy` 过低（约 0.0001–0.0004 条/字节），与 glibc 以 `rep movsb` 完成大块复制时该指令按一条计数一致，因此不把指令计数用于 memcpy 以外推。

### 结果（loadavg 0.58 的保存轮次）

| 用例 | 字节 | 中位耗时 µs | MB/s | MP/s | TSC cycles/B | perf cycles/B | 校验 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| y_planar_1bpp | 1,048,576 | 32.2 | 32,564 | 32,564 | 0.110 | 0.136 | 通过 |
| nv12_i420_1p5bpp | 1,572,864 | 46.3 | 33,971 | 22,647 | 0.106 | 0.130 | 通过 |
| yuva420_2bpp | 2,097,152 | 87.1 | 24,078 | 12,039 | 0.149 | 0.168 | 通过 |
| rgb24_3bpp | 3,145,728 | 138.1 | 22,779 | 7,593 | 0.158 | 0.195 | 通过 |
| rgba32_4bpp | 4,194,304 | 205.7 | 20,390 | 5,098 | 0.176 | 0.206 | 通过 |

这些数值只用于本机同条件的大致上界（理想连续内存复制），不是 Xeon 上的复制吞吐。
