import json
from pathlib import Path
R = Path("research/qoi-next/exp23_yuv444/results")
files = [("run1_cpu9_3x", "bench_102.json"), ("run2_cpu11_5x", "bench_102_cpu11_5x.json"), ("run3_cpu9_7x", "bench_102_cpu9_7x.json")]
for tag, fn in files:
    d = json.load(open(R / fn))
    print(f"== {tag} cpu={d['cpu']} samples={d['samples']} loadavg={d['loadavg_before']} hw_ok={d['hw_ok']}")
    for k, v in d["configs"].items():
        e, x = v["encode"], v["decode"]
        print(f"{k:16s} bpp={v['bpp']:.4f} enc={e['mbps_median']:.2f} dec={x['mbps_median']:.2f} "
              f"enc_instr={e['instr_b_median']:.3f} dec_instr={x['instr_b_median']:.3f} "
              f"enc_cyc={e['cycles_b_median']:.3f} dec_cyc={x['cycles_b_median']:.3f}")
    cf = d["configs"]
    print("ratios exp32_i444/qp_i444 enc=%.3f dec=%.3f; exp32_yuva/qp_yuva enc=%.3f dec=%.3f; exp32/exp16 i444 enc=%.3f dec=%.3f" % (
        cf["exp32_i444"]["encode"]["mbps_median"] / cf["qp_i444"]["encode"]["mbps_median"],
        cf["exp32_i444"]["decode"]["mbps_median"] / cf["qp_i444"]["decode"]["mbps_median"],
        cf["exp32_yuva444p"]["encode"]["mbps_median"] / cf["qp_yuva444p"]["encode"]["mbps_median"],
        cf["exp32_yuva444p"]["decode"]["mbps_median"] / cf["qp_yuva444p"]["decode"]["mbps_median"],
        cf["exp32_i444"]["encode"]["mbps_median"] / cf["exp16_i444"]["encode"]["mbps_median"],
        cf["exp32_i444"]["decode"]["mbps_median"] / cf["exp16_i444"]["decode"]["mbps_median"]))
for f in ("timing_420_side_effect.json", "timing_rgb_ablation.json"):
    print("==", f)
    print((R / f).read_text()[:200])
