#!/usr/bin/env bash
# Read-only perf14 environment snapshot (no host names/user paths).
set -euo pipefail
echo "captured_local=$(date -Iseconds)"
echo "kernel=$(uname -r) machine=$(uname -m)"
echo "gcc=$(gcc --version | head -1)"
echo "g++=$(g++ --version | head -1)"
echo "python=$(python3 --version 2>&1)"
echo "liblz4_version=$(pkg-config --modversion liblz4 2>/dev/null || true)"
echo "loadavg=$(cat /proc/loadavg)"
echo '--- memory ---'
free -b | head -2
echo '--- lscpu ---'
lscpu | grep -E 'Architecture|Model name|CPU\(s\)|Thread|Core|Socket|L1d|L2|L3|Virtualization' || true
echo "online_cpus=$(nproc)"
echo "perf_event_paranoid=$(cat /proc/sys/kernel/perf_event_paranoid 2>/dev/null || true)"
echo "cpu6_cur_freq_khz=$(cat /sys/devices/system/cpu/cpu6/cpufreq/scaling_cur_freq 2>/dev/null || true)"