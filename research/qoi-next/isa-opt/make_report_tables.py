#!/usr/bin/env python3
"""Render Markdown tables from isa-opt summary JSON(s) for REPORT.md."""
import argparse, json, os, sys

SCEN = ["photo/nv12","photo/i420","ui/nv12","gradient/nv12","noise/nv12","real/win_img28/nv12","real/win_img28/i420","real/win_img0/nv12"]
VAR_ORDER = ["base_sse2","mssse3_flags","mavx2_flags","opt_sse2","opt_ssse3","opt_avx2","opt_avx2_d1","opt_avx2_d2","opt_avx2_nt","opt_avx2_nt_all","opt_avx2_d1_nt","opt_avx2_d2_nt"]

def load(p):
    with open(p) as f: return json.load(f)

def vs(s, v):
    return s["variants"].get(v)

def mpp(a): return "/".join(f"{x:.0f}" for x in a["mpps_per_round"])
def rat(a): return "/".join(f"{x:.2f}" for x in a["speedup_per_round"])
def p95(a): return "/".join(f"{x:.0f}" for x in a["p95_us_per_round"])

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--summary", default="research/qoi-next/isa-opt/results/summary.json")
    ap.add_argument("--tag", default="")
    args = ap.parse_args()
    s = load(args.summary)
    variants = [v for v in VAR_ORDER if v in s["variants"]] + [v for v in s["variants"] if v not in VAR_ORDER]
    print(f"### {args.tag}稳定计数（每场景跨轮平均；负载无关；按原始帧字节）")
    print()
    print("| 场景 | bpp | base instr/B | mavx2_flags | opt_sse2 | opt_ssse3 | opt_avx2 | avx2/base | base miss/B | opt_avx2 miss/B | base cyc/B | opt_avx2 cyc/B | base IPC | opt_avx2 IPC |")
    print("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for sid in SCEN:
        if sid not in s["scenarios"]: continue
        sc = s["scenarios"][sid]
        b = vs(sc, "base_sse2")
        def g(v, k):
            a = vs(sc, v)
            return a[k] if a else float("nan")
        av = vs(sc, "opt_avx2")
        print(f"| {sid} | {sc['bpp']:.4f} | {g('base_sse2','instr_per_input_byte'):.3f} | {g('mavx2_flags','instr_per_input_byte'):.3f} | {g('opt_sse2','instr_per_input_byte'):.3f} | {g('opt_ssse3','instr_per_input_byte'):.3f} | {g('opt_avx2','instr_per_input_byte'):.3f} | {g('opt_avx2','instr_ratio_vs_baseline'):.3f} | {g('base_sse2','branch_misses_per_input_byte'):.4f} | {g('opt_avx2','branch_misses_per_input_byte'):.4f} | {g('base_sse2','hw_cycles_per_input_byte'):.3f} | {g('opt_avx2','hw_cycles_per_input_byte'):.3f} | {g('base_sse2','ipc'):.2f} | {g('opt_avx2','ipc'):.2f} |")
    print()
    print("### " + (args.tag or "") + "核心场景速度（每轮 25 样本中位；R1/R2/R3 为各轮 MP/s；speedup 为同轮配对 SSE2 基线比；P95 µs）")
    print()
    for sid in ["photo/nv12","photo/i420","real/win_img28/nv12","real/win_img28/i420","real/win_img0/nv12","ui/nv12","noise/nv12","gradient/nv12"]:
        if sid not in s["scenarios"]: continue
        sc = s["scenarios"][sid]
        print(f"**{sid}**（bpp {sc['bpp']:.4f}，码流 {sc['encoded_bytes']} B）")
        print()
        print("| 变体 | MP/s R1/R2/R3 | ≥2G | speedup R1/R2/R3（中位） | 硬件 cycles 加速 R1/R2/R3（中位） | P95 µs R1/R2/R3 |")
        print("|---|---|---:|---|---|---|")
        for v in variants:
            a = vs(sc, v)
            if not a: continue
            cr = "/".join(f"{x:.2f}" for x in a.get("cycles_ratio_per_round", []))
            cm = a.get("cycles_ratio_median", 0)
            print(f"| {v} | {mpp(a)} | **{a['ge2g_rounds']}/{a['rounds_n']}** | {rat(a)}（{a['speedup_median']:.2f}×） | {cr}（{cm:.2f}×） | {p95(a)} |")
        print()
    print("### " + (args.tag or "") + "真实 4K 验收汇总")
    print()
    print("| 变体 | win28/nv12 ≥2G | MP/s 中位 | win28/i420 ≥2G | win0/nv12 ≥2G | 三轮全 ≥2G 的场景数（3 真实 4K） |")
    print("|---|---:|---:|---:|---:|---:|")
    for v in variants:
        row = [v]
        allfull = 0
        for sid in ["real/win_img28/nv12","real/win_img28/i420","real/win_img0/nv12"]:
            a = vs(s["scenarios"][sid], v)
            if not a: row.append("-"); continue
            if a["ge2g_rounds"] == a["rounds_n"]: allfull += 1
            row.append(f"{a['ge2g_rounds']}/{a['rounds_n']} ({a['mpps_median_of_rounds']:.0f})" if sid == "real/win_img28/nv12" else f"{a['ge2g_rounds']}/{a['rounds_n']}")
        print("| " + " | ".join(row) + f" | {allfull}/3 |")
    print()
    print("### " + (args.tag or "") + "同轮配对基线 MP/s（每轮中位）")
    print()
    print("| 场景 | " + " | ".join(variants) + " |")
    print("|---|" + "---:|" * len(variants))
    for sid in SCEN:
        if sid not in s["scenarios"]: continue
        sc = s["scenarios"][sid]
        row = [sid]
        for v in variants:
            a = vs(sc, v)
            row.append("/".join(f"{x:.0f}" for x in a["baseline_mpps_per_round"]) if a else "-")
        print("| " + " | ".join(row) + " |")
    print()

if __name__ == "__main__":
    main()
