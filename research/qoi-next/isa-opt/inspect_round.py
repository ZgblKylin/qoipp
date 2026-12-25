import json
variants = ["base_sse2","mavx2_flags","opt_ssse3","opt_avx2","opt_avx2_nt","opt_avx2_nt_all"]
for r in [1,2,3]:
    print("=== round", r, "===")
    for v in variants:
        fp=f"research/qoi-next/isa-opt/results/round{r}/{v}.json"
        j=json.load(open(fp))
        for s in j["scenarios"]:
            if s["id"]!="real/win_img28/nv12": continue
            ops={o["name"]:o["decode"] for o in s["ops"]}
            b=ops["sse2-baseline"]; d=ops["isa"]
            print("%-16s base: ns=%.2fms cyc=%.1fM instr=%.1fM miss=%.0fk | isa: ns=%.2fms cyc=%.1fM instr=%.1fM miss=%.0fk | ns_ratio=%.3f cyc_ratio=%.3f" % (v, b["median_ns"]/1e6, b["median_hw_cycles"]/1e6, b["median_hw_instr"]/1e6, b["median_branch_misses"]/1e3, d["median_ns"]/1e6, d["median_hw_cycles"]/1e6, d["median_hw_instr"]/1e6, d["median_branch_misses"]/1e3, b["median_ns"]/d["median_ns"], b["median_hw_cycles"]/d["median_hw_cycles"]))
