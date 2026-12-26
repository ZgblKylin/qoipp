#!/usr/bin/env python3
"""Fairness audit for the W8/GW8 estimate versus the upstream QOI/QOY references."""
import csv, json
from pathlib import Path
from collections import Counter, defaultdict
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]

def load(p):
    return list(csv.DictReader(open(p, encoding="utf-8")))

def main():
    sizes = {(r["item"], r["layout"]): r for r in load(ROOT/"bin/qoi-next-research/review-rate6/sizes.csv")}
    alls = load(ROOT/"research/qoi-next/realset/results/all_streams.csv")
    ups = {(r["item"], r["layout"]): r for r in load(HERE/"upstream_ref.csv")}
    rec = {(r["item"], r["layout"]): r for r in load(HERE/"recount_streams.csv")}
    screen = json.load(open(ROOT/"research/qoi-next/realset/results/screen.json", encoding="utf-8"))
    scr = {}
    for r in screen["rows"]:
        if r.get("op") in ("qoi-enc", "qoy-enc"):
            scr[(r["item"], r["layout"])] = int(r["stream_bytes"])
    mism_ref_upstream = []; mism_ref_screen = []; rt_bad = []; alt_bad = []
    fair = []
    for r in alls:
        k = (r["item"], r["layout"]); s = sizes[k]; u = ups[k]; rc = rec[k]
        ref = int(s["ref"])
        if int(u["upstream_bytes"]) != ref: mism_ref_upstream.append((k, ref, u["upstream_bytes"]))
        if scr.get(k) != ref: mism_ref_screen.append((k, ref, scr.get(k)))
        if int(u["roundtrip_ok"]) != 1: rt_bad.append(k)
        alt_bytes = float(r["alt_bpp"]) * int(r["pixels"]) / 8.0
        if abs(alt_bytes - ref) > 1.0: alt_bad.append((k, alt_bytes, ref))
        fair.append({"item": r["item"], "layout": r["layout"], "group": rc["group"], "bucket": r["bucket"],
                     "width": int(r["width"]), "height": int(r["height"]), "ref": ref,
                     "upstream_ref_codec": "QOI" if r["layout"] == "rgb24" else "QOY",
                     "oddw": int(u["oddw"]), "oddh": int(u["oddh"]),
                     "cw": int(u["cw"]), "ch": int(u["ch"]), "padded_pixels": int(u["padded_pixels"]), "orig_pixels": int(u["orig_pixels"]),
                     "W8_bytes": int(rc["W8_bytes"]), "GW8_bytes": int(rc["GW8_bytes"]),
                     "W8_win": rc["W8_win"], "GW8_win": rc["GW8_win"],
                     "W8_delta": int(rc["W8_delta_bytes"]), "GW8_delta": int(rc["GW8_delta_bytes"]),
                     "W8_ratio": float(rc["W8_ratio_to_ref"]), "GW8_ratio": float(rc["GW8_ratio_to_ref"])})
    with (HERE/"fairness_streams.csv").open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=list(fair[0].keys())); w.writeheader(); w.writerows(fair)

    # odd-geometry YUV subset (QOY encodes padded even W/H samples via edge replication)
    yuv = [x for x in fair if x["layout"] != "rgb24"]
    odd = [x for x in yuv if x["oddw"] or x["oddh"]]
    even = [x for x in yuv if not (x["oddw"] or x["oddh"])]
    def wins(sel, tag):
        return {"n": len(sel), "lt": sum(x[tag+"_win"] == "lt" for x in sel), "eq": sum(x[tag+"_win"] == "eq" for x in sel),
                "gt": sum(x[tag+"_win"] == "gt" for x in sel), "sum_ref": sum(x["ref"] for x in sel),
                "sum_cand": sum(x[tag+"_bytes"] for x in sel)}
    odd_detail = [{k: x[k] for k in ("item","layout","group","width","height","ref","W8_bytes","GW8_bytes","W8_delta","GW8_delta","W8_win","GW8_win")} for x in odd]
    # sensitivity: how many streams would switch if header were 22 B rather than 32 B?
    sens = {}
    for tag in ("W8","GW8"):
        sw = [x["item"]+"/"+x["layout"] for x in fair if x[tag+"_win"] == "gt" and 0 < -x[tag+"_delta"] <= 10]
        adds = [x["item"]+"/"+x["layout"] for x in fair if x[tag+"_win"] == "lt" and x[tag+"_delta"] > -10]
        sens[tag] = {"gt_would_win_with_22B_header": sw, "lt_margin_le_10B": adds}
    # RGB transform invertibility sanity: algebra check + counts of W8/GW8 wins split rgb/yuv
    out = {
        "n": len(fair),
        "ref_mismatch_vs_upstream": mism_ref_upstream,
        "ref_mismatch_vs_screen_json": mism_ref_screen,
        "upstream_roundtrip_failures": rt_bad,
        "all_streams_alt_bpp_mismatch_gt1byte": alt_bad,
        "yuv_odd_geometry_count": len(odd), "yuv_even_geometry_count": len(even),
        "odd_dimension_shapes": sorted({"%dx%d" % (x["width"], x["height"]) for x in odd}),
        "odd_W8": wins(odd, "W8"), "odd_GW8": wins(odd, "GW8"),
        "even_W8": wins(even, "W8"), "even_GW8": wins(even, "GW8"),
        "odd_detail": odd_detail,
        "header_sensitivity_22B": sens,
        "upstream_ref_format": "QOI header 14 B + 8 B end marker = 22 B fixed; QOY header 14 B + 8 B EOF = 22 B fixed; both stream_bytes include complete stream.",
        "candidate_fixed_header_bytes": 32,
        "max_padding_bits": 7,
    }
    (HERE/"fairness.json").write_text(json.dumps(out, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")
    print(json.dumps({k:v for k,v in out.items() if k != "odd_detail"}, ensure_ascii=False, indent=2))
    print("odd detail:")
    for x in odd_detail: print(x)

if __name__ == "__main__":
    main()
