#!/usr/bin/env bash
# Record perf13 environment facts and a short per-CPU activity snapshot. Output file passed as $1.
set -u
out=${1:?usage: env_snapshot.sh OUTFILE}
mkdir -p "$(dirname "$out")"
{
  echo "time=$(date -Iseconds)"
  echo "uname=$(uname -a)"
  echo "nproc=$(nproc)"
  echo "online_cpus=$(cat /sys/devices/system/cpu/online 2>/dev/null || true)"
  echo "loadavg=$(cat /proc/loadavg)"
  echo "meminfo:"; head -3 /proc/meminfo
  echo "gcc=$(gcc --version | head -1)"
  echo "g++=$(g++ --version | head -1)"
  echo "lz4_cli=$(/usr/sbin/lz4 --version 2>&1 | head -1)"
  echo "lz4_headers_libs:"; ls -l /usr/include/lz4.h /usr/lib/liblz4.so* 2>&1 || true
  echo "lscpu:"; lscpu | sed -n '1,32p'
  echo "topology:"; for c in $(seq 0 15); do printf 'cpu%s core=%s siblings=%s\n' "$c" "$(cat /sys/devices/system/cpu/cpu$c/topology/core_id 2>/dev/null)" "$(cat /sys/devices/system/cpu/cpu$c/topology/thread_siblings_list 2>/dev/null)"; done
  echo "cpu_mhz:"; grep -m1 'cpu MHz' /proc/cpuinfo || true
  echo "cpufreq_available=$([ -d /sys/devices/system/cpu/cpu0/cpufreq ] && echo yes || echo no)"
  echo "processes_top:"; ps -eo pid,psr,pcpu,pmem,comm --sort=-pcpu | head -15
  echo "per_cpu_util_1s:"
  python3 - <<'PY'
import time
def snap():
 d={}
 for line in open('/proc/stat'):
  if line.startswith('cpu') and line[3:4].isdigit():
   p=line.split(); d[int(p[0][3:])]=list(map(int,p[1:]))
 return d
a=snap(); time.sleep(1.0); b=snap()
for c in sorted(a):
 da=[y-x for x,y in zip(a[c],b[c])]; tot=sum(da); idle=da[3]+da[4] if len(da)>4 else da[3]
 print(c, round(100*(tot-idle)/tot,1) if tot else 0)
PY
} > "$out" 2>&1
echo "wrote $out"
