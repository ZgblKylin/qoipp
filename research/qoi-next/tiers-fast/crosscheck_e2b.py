#!/usr/bin/env python3
"""Cross-check the tiers-fast encoder (dict=none) against the E2b byte model.

E2b's "bytes" field is the payload only (no 32-byte header); our streams
include the header, so compare (stream_bytes - 32) against E2b bytes.
Run from the repository root:
    python3 research/qoi-next/tiers-fast/crosscheck_e2b.py
Writes results/e2b_crosscheck.json and prints a summary.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
BENCH = os.path.join(HERE, "results", "bench_tiers.json")
E2B = os.path.join(ROOT, "research", "qoi-next", "analysis", "results", "e2b_tier_width.json")
OUT = os.path.join(HERE, "results", "e2b_crosscheck.json")

MAP = {
    "photo/nv12": "gen/yuv420/photo",
    "photo/i420": "gen/yuv420/photo",
    "ui/nv12": "gen/yuv420/ui",
    "noise/nv12": "gen/yuv420/noise",
    "real/win_img28/nv12": "real/win_img28/i420",
    "real/win_img28/i420": "real/win_img28/i420",
    "photo/rgb24": "gen/rgb/photo_3ch",
    "ui/rgb24": "gen/rgb/ui_3ch",
    "real/win_img28/rgb24": "real/win_img28/rgb24",
}

TAGMAP = {"RUN": "run", "T2": "t2", "T3": "t3", "T4": "t4", "T5": "t5", "T6": "t6", "RAW": "raw"}


def main():
    bench = json.load(open(BENCH, encoding="utf-8"))
    e2b = json.load(open(E2B, encoding="utf-8"))
    images = {im["id"]: im for im in e2b["images"]}
    out = {"bench": BENCH, "e2b": E2B, "header_bytes": 32, "entries": []}
    all_ok = True
    for sc in bench["scenarios"]:
        eid = MAP.get(sc["id"])
        if eid is None or eid not in images:
            out["entries"].append({"scenario": sc["id"], "e2b": eid, "skipped": True})
            continue
        totals = images[eid]["totals"]
        for label, variant in (("tiers-full/none", "tiers_2_3_4_5_6_raw"), ("tiers-2_4/none", "two_four_raw")):
            st = next((s for s in sc["streams"] if s["label"] == label), None)
            if st is None:
                continue
            v = totals["variants"][variant]
            tags = st["tags"]
            e = {
                "scenario": sc["id"], "e2b": eid, "stream": label, "variant": variant,
                "our_stream_bytes": st["bytes"], "our_payload_bytes": st["bytes"] - 32,
                "e2b_payload_bytes": v["bytes"],
                "our_header_bpp": 8.0 * st["bytes"] / sc["pixels"],
                "e2b_payload_bpp": v["bpp"],
                "bytes_match": (st["bytes"] - 32) == v["bytes"],
                "tier_checks": {},
            }
            ok = e["bytes_match"]
            for k, ourk in TAGMAP.items():
                eb = v["tier_blocks"].get(k, 0)
                eb += v["tier_blocks"].get("T7", 0) if k == "RAW" else 0
                ours = tags.get(ourk, 0)
                match = (eb == ours)
                e["tier_checks"][k] = {"ours": ours, "e2b": eb, "match": match}
                ok = ok and match
            # T7 should be zero in these variants; record it.
            t7 = v["tier_blocks"].get("T7", 0)
            if t7:
                e["tier_checks"]["T7_note"] = t7
            e["ok"] = ok
            all_ok = all_ok and ok
            out["entries"].append(e)
    out["all_ok"] = all_ok
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    json.dump(out, open(OUT, "w", encoding="utf-8"), ensure_ascii=False, indent=2)
    for e in out["entries"]:
        if e.get("skipped"):
            print("SKIP", e["scenario"])
            continue
        print(("OK  " if e["ok"] else "FAIL"), f"{e['scenario']:24s} {e['stream']:16s} our_payload={e['our_payload_bytes']:>9} e2b={e['e2b_payload_bytes']:>9} "
              f"tiers ours(t2,t3,t4,t5,t6,raw,run)={[e['tier_checks'][k]['ours'] for k in ['T2','T3','T4','T5','T6','RAW','RUN']]}")
    print("[crosscheck] all_ok =", all_ok, "->", OUT)
    return 0 if all_ok else 1


if __name__ == "__main__":
    sys.exit(main())
