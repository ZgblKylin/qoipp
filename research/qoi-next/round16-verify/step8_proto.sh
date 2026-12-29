#!/bin/bash
set -uo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
B=bin/qoi-next-research/build-verify16; P=research/qoi-next/perf14; M=$P/manifests
mkdir -p "$B/plugins" "$B/proto_runs"
echo '== build exp16_yuv ex16 plugin =='
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -I research/qoi-next/exp16_yuv -I "$P/plugins" -DEX16_NAME='"ex16"' research/qoi-next/exp16_yuv/ex16_plugin.c -o "$B/plugins/ex16_verify16.so"; echo "yuv_plugin_exit=$?"
echo '== build exp16_rgb final plugin =='
gcc -std=c99 -O2 -Wall -Wextra -fPIC -shared -I research/qoi-next/exp16_rgb -I "$P/plugins" -DEX16RGB_NAME='"ex16rgb_final"' -DEX16RGB_B2R=1 -DEX16RGB_PALETTE=0 -DEX16RGB_ESCAPE=0 -DEX16RGB_CACHE_KIND0=0 -DEX16RGB_CACHE_PAL=0 research/qoi-next/exp16_rgb/ex16_rgb_plugin.c -o "$B/plugins/ex16rgb_final_verify16.so"; echo "rgb_plugin_exit=$?"
run_p() {
  name=$1; fmt=$2; plug=$3; lab=$4; up=$5; upso=$6
  mkdir -p "$B/proto_runs/$name"
  timeout 600 "$B/perf_driver_own" --manifest "$M/$name.tsv" --format "$fmt" --cpu 10 --modes public --ops encode,decode --hw-counters --samples 0 --seed 1607 --out "$B/proto_runs/$name/raw.csv" --verify-out "$B/proto_runs/$name/verify.csv" --plugin "$plug:$lab" --plugin "$B/plugins/$upso:$up" > "$B/proto_runs/$name/log.txt" 2>&1
  echo "$name exit=$? $(tail -1 "$B/proto_runs/$name/log.txt")"
}
run_p i420_strat i420 "$B/plugins/ex16_verify16.so" ex16 qoy_e2e qoy_e2e.so
run_p yuva_strat yuva "$B/plugins/ex16_verify16.so" ex16 qoy_e2e qoy_e2e.so
run_p rgb_strat rgb "$B/plugins/ex16rgb_final_verify16.so" ex16rgb_final qoi_c qoi_c.so
run_p rgba_strat rgba "$B/plugins/ex16rgb_final_verify16.so" ex16rgb_final qoi_c qoi_c.so
python3 - <<'PY'
import csv
B='bin/qoi-next-research/build-verify16/proto_runs'
for m,lab,up in [('i420_strat','ex16','qoy_e2e'),('yuva_strat','ex16','qoy_e2e'),('rgb_strat','ex16rgb_final','qoi_c'),('rgba_strat','ex16rgb_final','qoi_c')]:
    rows=list(csv.DictReader(open(B+'/'+m+'/verify.csv'))); by={}
    for r in rows: by.setdefault(r['label'],{})[r['item']]=int(r['stream_bytes'])
    a=by[lab]; b=by[up]; wins=sum(1 for k in a if a[k]<b[k])
    print(m, lab, 'items',len(a),'bytes',sum(a.values()),'base',sum(b.values()),'wins',wins,'ok',all(r['own_public_ok']=='1' for r in rows))
PY
sha256sum research/qoi-next/exp16_yuv/results/verify_i420_strat.json research/qoi-next/exp16_yuv/results/verify_i420_full320.json research/qoi-next/exp16_yuv/results/verify_yuva_full119.json research/qoi-next/exp16_rgb/results/bytes_final2.json research/qoi-next/wide16/results/wide_summary.json research/qoi-next/exp16_port/results/crc_ablation_summary.json research/qoi-next/qnc3-spec16/QNC3-spec.md research/qoi-next/qnc3-spec16/QNC3-spec.pdf