#!/usr/bin/env bash
# Snapshot timestamp, loadavg, heaviest processes and 1-second per-CPU idle deltas.
set -euo pipefail
date -Iseconds
cat /proc/loadavg
ps -eo pid,comm,pcpu --sort=-pcpu | head -12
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