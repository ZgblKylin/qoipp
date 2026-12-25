import glob, json, os, re, statistics
rd = "research/qoi-next/isa-opt/results"
for pat in ["round*/*.json", "quiet_round*/*.json"]:
    fs = sorted(glob.glob(os.path.join(rd, pat)))
    if not fs: continue
    la = []
    for fp in fs:
        j = json.load(open(fp))
        la.append(j.get("loadavg_at_start", "").split()[0])
        if j.get("perf_multiplexed_any"): print("MULTIPLEXED", fp)
    print(pat, "files", len(fs), "load_start min/max", min(la), max(la))
print("--- tests ---")
for fp in sorted(glob.glob("research/qoi-next/isa-opt/results/test_logs/*.log")):
    t = open(fp).read().strip().splitlines()
    print(os.path.basename(fp), "|", t[-1][-160:] if t else "EMPTY")
