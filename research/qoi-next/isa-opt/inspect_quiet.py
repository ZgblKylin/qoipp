import json
for r in [4,5,6]:
    for v in ["base_sse2","opt_avx2","opt_avx2_nt"]:
        j=json.load(open(f"research/qoi-next/isa-opt/results/quiet_round{r}/{v}.json"))
        for s in j["scenarios"]:
            if s["id"]!="real/win_img28/nv12": continue
            for o in s["ops"]:
                d=o["decode"]
                print(f"r{r} {v:14s} {o['name']:13s} mpps={d['mpps']:7.1f} ns={d['median_ns']/1e6:.2f}ms tsc={d['median_tsc']/1e6:.1f}M cyc={d['median_hw_cycles']/1e6:.1f}M instr={d['median_hw_instr']/1e6:.1f}M min_ns={d['min_ns']/1e6:.2f} max_ns={d['max_ns']/1e6:.2f}")
