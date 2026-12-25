#!/usr/bin/env bash
# Quick 1-scenario check used only during development (not formal evidence).
set -euo pipefail
ROOT=/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
cd "$ROOT"
B=bin/qoi-next-research/build-isa-opt
OUT=research/qoi-next/isa-opt/results/quick
mkdir -p "$OUT"
for v in ${QN_QUICK_VARIANTS:-base_sse2 opt_sse3 opt_ssse3 opt_avx2}; do
  [ -x "$B/$v/isa_bench" ] || { echo "skip $v"; continue; }
  taskset -c 5 "$B/$v/isa_bench" --cpu 5 --round 0 --samples ${QN_QUICK_SAMPLES:-5} --warmup 2 --scenarios "real/win_img28/nv12,photo/nv12" --out "$OUT/$v.json" > "$OUT/$v.log" 2>&1
  echo "== $v =="; tail -1 "$OUT/$v.log"
done
python3 - "$OUT" <<'PY'
import glob,json,sys,os
for fp in sorted(glob.glob(os.path.join(sys.argv[1],"*.json"))):
    j=json.load(open(fp))
    for s in j["scenarios"]:
        ops={o["name"]:o["decode"] for o in s["ops"]}
        b=ops["sse2-baseline"]; d=ops["isa"]
        print(f"{j['variant']:18s} {s['id']:20s} mpps={d['mpps']:7.1f} base={b['mpps']:7.1f} x{d['mpps']/b['mpps']:.3f} instr/B={d['instr_per_input_byte']:.3f} (base {b['instr_per_input_byte']:.3f}) miss/B={d['branch_misses_per_input_byte']:.4f} (base {b['branch_misses_per_input_byte']:.4f}) cyc/B={d['hw_cycles_per_input_byte']:.3f}")
PY
