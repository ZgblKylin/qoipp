# perf13 最终计时环境与窗口记录

## 主机与工具链（实际）

- 操作系统：`Linux Desktop-ZgblKylin 6.18.58.1-microsoft-standard-WSL2 #1 SMP PREEMPT_DYNAMIC Tue Oct 27 00:24:11 UTC 2026 x86_64 GNU/Linux`（WSL2 VM）。
- CPU：`Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz`，8 核 16 逻辑 CPU，在线 0–15；拓扑：0↔8、1↔9、2↔10、3↔11、4↔12、5↔13、6↔14、7↔15。
- 频率：WSL 未提供 `/sys/devices/system/cpu/cpu*/cpufreq`；`/proc/cpuinfo` 起点与终点均报 `cpu MHz: 3600.004`。不能读取/控制真实动态频率或睿频，本轮不声称锁频。
- 内存：约 15 GiB（MemTotal 16,332,668 kB），无大内存压力。
- 编译器：`gcc (GCC) 16.2.1 20260810`、`g++ (GCC) 16.2.1 20260810`。
- 编译选项：`-O2`；C99 插件 `-std=c99 -Wall -Wextra`；C++14 driver/stream 插件 `-std=c++14 -Wall -Wextra`；共享库 `-fPIC -shared`。未用 `-march=native`，未作 -O3 对照。
- LZ4：系统 `liblz4` v1.11.1（`/usr/include/lz4.h`，`/usr/lib/liblz4.so.1.11.1`），使用 C API `LZ4_compress_fast(..., acceleration=1)` / `LZ4_decompress_safe`（raw block，无 frame/checksum）；`/usr/sbin/lz4` v1.11.1 只作版本核对，未用于计时。
- 驱动：单线程 `perf_driver`（dlopen 插件）；`taskset -c 6` + driver 内 `sched_setaffinity(CPU6)` 双重限制；每次样本记录 `sched_getcpu()`。全部 1,304 个原始样本 `cpu=6`。
- 计时时钟：`clock_gettime(CLOCK_MONOTONIC_RAW)`；输出为原始字节/秒换算 MB/s（10^6 B/s）；计时循环内无文件 I/O、无 stdin/stdout、无输出落盘；encode/decode 输出校验在预热前独立完成，计时循环只做编码/解码+释放。

## 最终计时窗口（2026-12-28，Asia/Shanghai）

- 静默检查与 GO：lead 于约 04:54 发 GO；verify13 确认停止全部重 CPU 任务；copy799 报告 ASan oracle 已在 GO 前完成。
- 外部中断事件（**发生在最终计时开始前，不计入数据**）：04:55:04 与 04:55:19 两次 `check_quiet.sh` 观察到短暂 `cc1`（PID 242017/242105），04:55:25 确认 copy799 的 `build-copy799/bin/boundary_asan`（PID 242139，约 98% 单 CPU）；立即通知 lead 与 copy799；04:55:35–04:55:45 连续检查无重进程；04:55:51 再次 `check_quiet`：loadavg 0.88、CPU6/14 0%、无重进程。最终计时在 04:55:59 环境快照/04:56:01 启动后开始。
- 最终计时（`run_final.py --mode final --cpu 6`）：**2026-12-28T04:56:01.59+08:00 至 05:06:10.56+08:00**（UTC `2026-12-27T20:56:01Z`–`21:06:10Z`），driver 计时循环总长 **608.96 s / 609.0 s**，24 runs，1,304 个原始样本。
- 起点环境：loadavg `0.88 2.93 5.30 1/717 242548`；终点 loadavg `1.15 1.33 3.25 1/706 243859`；24 个 run 的起/止 1 分钟 loadavg 首值范围 0.88–1.21。
- 起点 quiet 日志（04:56:00）：无重进程；每 CPU 1s 利用率 CPU6=0%、CPU14=0%，其余 0–5.1%。终点 quiet 日志（05:06:11）：无重进程；CPU6=0%、CPU14=0%，其余 0–1%。
- 计时窗口内：未启动任何并行计时或重 I/O 任务；lead 确认 stream13 重测试已完成、verify13 已停重计算、copy799 已停 ASan/编译。`final_runs.json` 记录每个 run 的命令、seed、环境 loadavg；未记录到外部重进程重叠。WSL/宿主仍出现个别瞬时抖动（见报告离群说明）；未剔除任何样本。

## 源码/Build 身份（SHA-256，实际）

- c99ref12 当前 798 行基线 `research/qoi-next/c99ref12/qoi_next.h`：`d8d2a97724bed62775ba1f0eaef21d774ea16f4607e8b00cb4cd72905bab84f0`
- c99ref11 历史 873 行 `research/qoi-next/c99ref11/qoi_next.h`：`88eca7a0ac320258e31383dc08b931f3893864e5f28b4c51c17881b6b00342b8`
- c99ref10 历史参考 `research/qoi-next/c99ref10/qoi_next.h`：`5842b208bc2fe0aa7f4811f54fcc81ab4c80d478136fa8dd92e81f1e43e673ff`
- copy799 `research/qoi-next/copy799/qoi_next.h`：`5dbf37e764cabbc61ae3daf6fbc4b8bef6e7a7feec2b59ed6e230be3fe61eb94`（与 review-rate12/copy799/qoi_next.h 相同）
- `third_party/qoi.h`：`34e75142624c233469a08a2b30e5549cce07f03c6b44bb0d4b74f06fcacf12ac`
- `third_party/qoy.h`：`be5bd3225fc4670ed5f3436895cc3793b718024932bfd84fd8f3b8b6e1ebdb53`
- stream13 快照 `bin/qoi-next-research/build-perf13/vendor/stream13_codec.hpp` = `research/qoi-next/stream13/stream13_codec.hpp`：`f2687165732d09776fce5476f88b1dc44e7156cf93d60c00b88b90d27863fbe6`（构建与最终计时前均核对）

## 重复与统计口径

- Q1–Q6 主集/消融：12 samples，目标 400 ms/sample，warmup 400 ms/job；Q4 chunk：10 samples、300 ms、300 ms；5 个 frame probe：9 samples、300 ms、300 ms。每 sample 在计时循环内至少完成 1 个整 pass，并持续整 pass 直到 elapsed ≥ target；pass 数写入原始 CSV。
- 24 runs 的 job 列表在每个 sample round 内用 `std::mt19937_64(seed)` + Fisher–Yates 随机交错；每 run 的 seed 在 `final_runs.json`。一个 sample = 该 job 对当前 manifest 全部项的一个或多个完整 pass。
- 统计：median（主值）、p10/p90（线性插值分位）、min/max、mean、sample stdev、CV%、MAD%（median absolute deviation / median）；配对对比按同一 round 的其他实现相除，取中位/p10–p90 与 10,000 次 bootstrap 中位 95% CI（`pairwise_contrasts.csv`）。
- 性能结论仅代表本机本 WSL2 环境、上述数据集与编译选项；不代表生产、其它硬件或跨运行保证；不作 SIMD/CUDA 结论。
