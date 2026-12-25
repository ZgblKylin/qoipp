import json
s=json.load(open("research/qoi-next/isa-opt/results/summary.json"))
for sid in ["photo/nv12","real/win_img28/nv12","real/win_img28/i420","real/win_img0/nv12"]:
    for v in ["opt_avx2","opt_avx2_nt","opt_avx2_nt_all"]:
        a=s["scenarios"][sid]["variants"][v]
        print(sid, v, "cyc_ratio", a["cycles_ratio_per_round"], "med", round(a["cycles_ratio_median"],3), "instr_ratio", a["instr_ratio_per_round"])
