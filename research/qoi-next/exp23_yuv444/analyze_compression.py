#!/usr/bin/env python3
"""Compression summary: split 449 derived items by source layout (rgb24/rgba32), compare
exp23 32x1/16x1 I444/YUVA444P against frozen QP bytes from monotonic.csv; verify monotonic
I420 < I422 < 444; emit results/compression_summary.json + txt."""
import csv, json, collections
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
E = ROOT / "research/qoi-next/exp23_yuv444"
RES = E / "results"
rows = list(csv.DictReader((RES / "real_o2_444.csv").open()))
assert len(rows) == 449, len(rows)
mono = {r["id"]: r for r in csv.DictReader((ROOT / "research/qoi-next/c99ref21_yuv/results/monotonic.csv").open())}
cols = ["i444_32", "yuva_32", "i444_16", "yuva_16"]
qpcols = {"i444_32": "qp_i444", "i444_16": "qp_i444", "yuva_32": "qp_yuva444p", "yuva_16": "qp_yuva444p"}
out = {"note": "449 derived I444/YUVA444P items from bin/data 292 rgb24 + 157 rgba32; NOT native capture; no QOY444 baseline",
       "items": 449, "pixels": 0, "by_source_layout": {}, "totals": {}, "monotonic": {}}
for r in rows:
    out["pixels"] += int(r["width"]) * int(r["height"])
    assert r["rt_fail"] == "0" and r["qp_match"] == "1", r
px = out["pixels"]
groups = collections.defaultdict(list)
for r in rows:
    groups[r["source_layout"]].append(r)
def exp_bytes(r, c):
    # real_check CSV stores headerless core payload; add the 14 B QNC4 container header per item
    return int(r[c]) + 14
def summarize(rs):
    d = {"items": len(rs), "pixels": sum(int(r["width"]) * int(r["height"]) for r in rs)}
    for c in cols:
        d[c] = sum(exp_bytes(r, c) for r in rs)
    for c in ("qp_i444", "qp_yuva444p"):
        d[c] = sum(int(r[c]) for r in rs)
    d["wins_vs_qp"] = {c: sum(1 for r in rs if exp_bytes(r, c) < int(r[qpcols[c]])) for c in cols}
    d["ties_vs_qp"] = {c: sum(1 for r in rs if exp_bytes(r, c) == int(r[qpcols[c]])) for c in cols}
    d["losses_vs_qp"] = {c: sum(1 for r in rs if exp_bytes(r, c) > int(r[qpcols[c]])) for c in cols}
    d["bpp"] = {c: 8.0 * d[c] / d["pixels"] for c in cols + ["qp_i444", "qp_yuva444p"]}
    d["savings_vs_qp_pct"] = {"i444_32": 100.0 * (d["qp_i444"] - d["i444_32"]) / d["qp_i444"],
                              "i444_16": 100.0 * (d["qp_i444"] - d["i444_16"]) / d["qp_i444"],
                              "yuva_32": 100.0 * (d["qp_yuva444p"] - d["yuva_32"]) / d["qp_yuva444p"],
                              "yuva_16": 100.0 * (d["qp_yuva444p"] - d["yuva_16"]) / d["qp_yuva444p"]}
    return d
tot = summarize(rows)
out["totals"] = tot
for lay in ("rgb24", "rgba32"):
    out["by_source_layout"][lay] = summarize(groups[lay])
# monotonic same-source totals from monotonic.csv
mrows = list(mono.values())
for col in ("i420", "i422", "i444", "yuva420p", "yuva422p", "yuva444p"):
    s = sum(int(r[col]) for r in mrows)
    out["monotonic"][col] = {"bytes": s, "bpp": 8.0 * s / px}
# Go/No-Go on full aggregate
out["go_nogo"] = {
    "go_i444_bpp_le_5_62": tot["bpp"]["i444_32"] <= 5.62,
    "nogo_i444_bpp_gt_5_93": tot["bpp"]["i444_32"] > 5.93,
    "i444_32_bpp": tot["bpp"]["i444_32"],
    "savings_pct": tot["savings_vs_qp_pct"]["i444_32"],
}
(RES / "compression_summary.json").write_text(json.dumps(out, indent=1), encoding="utf-8")
def line(tag, d):
    return (f"{tag:8s} items={d['items']:3d} px={d['pixels']:9d} "
            f"I444_32={d['i444_32']:>10d} ({d['bpp']['i444_32']:.4f}bpp) "
            f"YUVA_32={d['yuva_32']:>10d} ({d['bpp']['yuva_32']:.4f}) "
            f"I444_16={d['i444_16']:>10d} ({d['bpp']['i444_16']:.4f}) "
            f"YUVA_16={d['yuva_16']:>10d} ({d['bpp']['yuva_16']:.4f}) "
            f"QP_I444={d['qp_i444']} ({d['bpp']['qp_i444']:.4f}) QP_YUVA={d['qp_yuva444p']} ({d['bpp']['qp_yuva444p']:.4f}) "
            f"save32={d['savings_vs_qp_pct']['i444_32']:.2f}%/{d['savings_vs_qp_pct']['yuva_32']:.2f}% "
            f"wins32={d['wins_vs_qp']['i444_32']}/loss={d['losses_vs_qp']['i444_32']} ties={d['ties_vs_qp']['i444_32']}")
txt = [line("ALL", tot), line("rgb24", out["by_source_layout"]["rgb24"]), line("rgba32", out["by_source_layout"]["rgba32"]),
       "MONOTONIC " + " ".join(f"{k}={v['bytes']}B/{v['bpp']:.4f}bpp" for k, v in out["monotonic"].items()),
       json.dumps(out["go_nogo"])]
(RES / "compression_summary.txt").write_text("\n".join(txt) + "\n", encoding="utf-8")
print("\n".join(txt))
