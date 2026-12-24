#!/usr/bin/env bash
# Collect the Stage A benchmark environment record (WSL x86-64).
set -uo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
echo "=== generated_utc ==="; date -u +%Y-%m-%dT%H:%M:%SZ
echo "=== uname ==="; uname -a
echo "=== os-release ==="; cat /etc/os-release
echo "=== lscpu ==="; lscpu
echo "=== topology ==="; lscpu -e=CPU,CORE,SOCKET,NODE,ONLINE | head -20
echo "=== online ==="; cat /sys/devices/system/cpu/online
echo "=== memory ==="; free -h; grep -E "^(MemTotal|MemAvailable|SwapTotal)" /proc/meminfo
echo "=== compilers ==="; gcc --version | head -1; g++ --version | head -1; ld --version | head -1; cmake --version | head -1; make --version | head -1
echo "=== liblz4 ==="
pkg-config --modversion liblz4 2>/dev/null || echo "pkg-config: none"
pacman -Q lz4 2>/dev/null || true
ls -l /usr/include/lz4.h /usr/include/lz4frame.h /usr/include/lz4hc.h /usr/lib/liblz4.so 2>/dev/null
sha256sum /usr/include/lz4.h /usr/include/lz4frame.h /usr/lib/liblz4.so 2>/dev/null
echo "=== cgroup ==="; cat /sys/fs/cgroup/cpu.max; cat /sys/fs/cgroup/cpuset.cpus.effective; nproc
echo "=== affinity ==="; taskset -pc $$
echo "=== perf ==="; cat /proc/sys/kernel/perf_event_paranoid; cat /proc/sys/kernel/kptr_restrict; ls /sys/bus/event_source/devices; command -v perf || echo "perf CLI: not installed"
echo "=== virtualization ==="; systemd-detect-virt 2>/dev/null || true; grep -m1 "Hypervisor vendor" /proc/cpuinfo || true; cat /proc/version
echo "=== frequency ==="; cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null || echo "no cpufreq sysfs in WSL"; grep -m1 "cpu MHz" /proc/cpuinfo; grep -m1 flags /proc/cpuinfo | tr " " "\n" | grep -E "^(tsc|rdtscp|tsc_known_freq|constant_tsc|nonstop_tsc|avx2|avx512f|bmi2|erms|movdir64b|fsrm)$" | tr "\n" " "; echo
echo "=== load ==="; cat /proc/loadavg; uptime
echo "=== git ==="; git rev-parse HEAD 2>&1; git status --short 2>&1 | head -20
echo "=== codec_compare binary ==="; sha256sum bin/qoi-next-research/build/bench-a/codec_compare; ls -l bin/qoi-next-research/build/bench-a/codec_compare
echo "=== compile flags ==="; sed -n "8,22p" /tmp/qn-bench-a/CMakeFiles/codec_compare.dir/flags.make 2>/dev/null || true
