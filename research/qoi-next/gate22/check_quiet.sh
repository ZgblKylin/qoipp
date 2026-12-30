#!/usr/bin/env bash
# gate22 quiet-window snapshot (based on perf14/check_quiet.sh; adds foreign-process check).
set -euo pipefail
date -Iseconds
cat /proc/loadavg
ps -eo pid,comm,pcpu --sort=-pcpu | head -12
echo "foreign_processes:"
pgrep -af 'perf_driver|bench_gate422|bench_yuv|yuvbench|gcc|cc1' | grep -v pgrep || true
python3 - <<'PY'
import time
def snap():
    d={}
    for line in open('/proc/stat'):
        if line.startswith('cpu') and line[3:4].isdigit():
            p=line.split(); d[p[0]]=list(map(int,p[1:]));
    return d
a=snap(); time.sleep(1.0); b=snap()
for k in sorted(a, key=lambda s:int(s[3:])):
    t=sum(b[k])-sum(a[k]); idle=b[k][3]-a[k][3]
    print(f'{k} busy_pct={(100*(t-idle)/t if t else 0):.1f}')
PY
