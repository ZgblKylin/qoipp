#!/usr/bin/env bash
# Print current load and non-idle processes; used before requesting/starting the GO window.
echo "time=$(date -Iseconds)"
echo "loadavg=$(cat /proc/loadavg)"
ps -eo pid,psr,pcpu,pmem,etime,comm --sort=-pcpu | head -20
echo 'per_cpu_util_1s:'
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
