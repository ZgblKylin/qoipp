#!/usr/bin/env python3
"""Auxiliary fairness sensitivity: candidate also encodes QOY's even-geometry edge padding."""
import csv, json
from pathlib import Path
HERE = Path(__file__).resolve().parent
def load(p): return list(csv.DictReader(open(p, encoding="utf-8-sig")))
rec = {(r["item"], r["layout"]): r for r in load(HERE/"recount_streams.csv")}
pad = {(r["item"], r["layout"]): r for r in load(HERE/"padded_candidate.csv")}
ROOT = HERE.parents[2]
alls = {(r["item"], r["layout"]): r for r in load(ROOT/"research/qoi-next/realset/results/all_streams.csv")}
out = {"yuv": {}, "rgb_unchanged": True, "flips": []}
for tag in ("W8","GW8"):
    stats = {"n_yuv":0,"odd_n":0,"odd_orig_lt":0,"odd_padded_lt":0,"even_n":0,"even_lt":0,
             "all_orig_lt":0,"all_padded_lt":0,"sum_ref":0,"sum_orig":0,"sum_padded":0}
    for k, r in rec.items():
        p = pad[k]; w, h = int(r["width"]), int(r["height"]); layout = r["layout"]
        if layout == "rgb24":
            if p[tag+"_padded"] != r[tag+"_bytes"]: out["rgb_unchanged"] = False
            continue
        orig = int(r[tag+"_bytes"]); padded = int(p[tag+"_padded"]); ref = int(r["ref"])
        stats["n_yuv"] += 1; stats["sum_ref"] += ref; stats["sum_orig"] += orig; stats["sum_padded"] += padded
        stats["all_orig_lt"] += orig < ref; stats["all_padded_lt"] += padded < ref
        if w & 1 or h & 1:
            stats["odd_n"] += 1; stats["odd_orig_lt"] += orig < ref; stats["odd_padded_lt"] += padded < ref
            if (orig < ref) != (padded < ref):
                out["flips"].append({"item":r["item"],"layout":layout,"model":tag,"width":w,"height":h,"padded_width":int(p["padded_width"]),"padded_height":int(p["padded_height"]),"ref":ref,"orig_bytes":orig,"padded_bytes":padded,"orig_win":r[tag+"_win"],"padded_win":"lt" if padded<ref else ("eq" if padded==ref else "gt")})
        else:
            stats["even_n"] += 1; stats["even_lt"] += orig < ref
    # all-196 counts use unchanged RGB streams and padded YUV streams
    rgb_lt = sum(int(r[tag+"_bytes"]) < int(r["ref"]) for r in rec.values() if r["layout"] == "rgb24")
    rgb_gt = sum(int(r[tag+"_bytes"]) > int(r["ref"]) for r in rec.values() if r["layout"] == "rgb24")
    yuv_gt = sum(int(pad[k][tag+"_padded"]) > int(r["ref"]) for k,r in rec.items() if r["layout"] != "rgb24")
    yuv_eq = sum(int(pad[k][tag+"_padded"]) == int(r["ref"]) for k,r in rec.items() if r["layout"] != "rgb24")
    stats["rgb_lt"] = rgb_lt; stats["rgb_gt"] = rgb_gt
    stats["all196_padded_lt"] = rgb_lt + stats["all_padded_lt"]
    stats["all196_padded_eq"] = yuv_eq; stats["all196_padded_gt"] = rgb_gt + yuv_gt
    out["yuv"][tag] = stats
(HERE/"fairness_padded.json").write_text(json.dumps(out, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")
print(json.dumps(out, ensure_ascii=False, indent=2))
