# perf14 environment

- captured: 2026-12-29T01:45:36+08:00
- kernel: 6.18.58.1-microsoft-standard-WSL2
- machine: x86_64
- gcc: gcc (GCC) 16.2.1 20260810
- g++: g++ (GCC) 16.2.1 20260810
- python: 3.14.10
- liblz4_version: 1.11.1
- loadavg: 1.10 1.10 1.03 2/710 386822
- memory: total        used        free      shared  buff/cache   available
Mem:     16724652032  2157219840 13538066432   375443456  1618567168 14567432192
- perf_event_paranoid: 2
- lscpu: Architecture:                            x86_64
CPU(s):                                  16
On-line CPU(s) list:                     0-15
Model name:                              Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz
Thread(s) per core:                      2
Core(s) per socket:                      8
Socket(s):                               1
Virtualization:                          VT-x
Virtualization type:                     full
L1d cache:                               256 KiB (8 instances)
L2 cache:                                2 MiB (8 instances)
L3 cache:                                16 MiB (1 instance)
NUMA node0 CPU(s):                       0-15
- online_cpus: 16
- cpu6_freq_khz:
- cflags: driver: g++ -O2 -std=c++14; plugins: gcc -O2 -std=c99; no -march=native, no SIMD flags
- pinning: sched_setaffinity logical CPU 6 (taskset -c 6 wrapper not required)
