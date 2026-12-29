#!/usr/bin/env python3
"""Independently recompute exp16 prototype report key numbers.

Two sources of truth are compared for each perf14 fixed manifest:
  (a) numbers recorded in exp16_yuv/exp16_rgb results JSON (and, for YUV, totals
      recomputed from the recorded per_item dict);
  (b) fresh wide16 wide_runner results filtered to the fixed manifest's ids.
Input raw identity is checked via raw_sha256 against bin/data manifests.
"""
import csv
import hashlib
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
W = ROOT / "research/qoi-next/wide16"
RES = W / "results"
EY = ROOT / "research/qoi-next/exp16_yuv/results"
ER = ROOT / "research/qoi-next/exp16_rgb/results"
PM = ROOT / "research/qoi-next/perf14/manifests"

SETS = [
    # name, layout, recorded_kind, recorded_file, labels
    ("i420_full320", "i420", "yuv", "verify_i420_full320.json", ("ex16", "qoy_e2e")),
    ("i420_strat", "i420", "yuv", "verify_i420_strat.json", ("ex16", "qoy_e2e")),
    ("bear_i420", "i420", "yuv", "verify_bear_i420.json", ("ex16", "qoy_e2e")),
    ("new4_i420", "i420", "yuv", "verify_new4_i420.json", ("ex16", "qoy_e2e")),
    ("yuva_full119", "yuva420p", "yuv", "verify_yuva_full119.json", ("ex16", "qoy_e2e")),
    ("yuva_strat", "yuva420p", "yuv", "verify_yuva_strat.json", ("ex16", "qoy_e2e")),
    ("bear_yuva", "yuva420p", "yuv", "verify_bear_yuva.json", ("ex16", "qoy_e2e")),
    ("new4_yuva", "yuva420p", "yuv", "verify_new4_yuva.json", ("ex16", "qoy_e2e")),
    ("rgb_full59", "rgb24", "rgb", "bytes_final2.json", ("ex16rgb_final", "qoi_c")),
    ("rgb_strat", "rgb24", "rgb", "bytes_final2.json", ("ex16rgb_final", "qoi_c")),
    ("rgba_full148", "rgba32", "rgb", "bytes_final2.json", ("ex16rgb_final", "qoi_c")),
    ("rgba_strat", "rgba32", "rgb", "bytes_final2.json", ("ex16rgb_final", "qoi_c")),
    ("bear_rgba", "rgba32", "rgb", "bytes_final2.json", ("ex16rgb_final", "qoi_c")),
    ("new4_rgba", "rgba32", "rgb", "bytes_final2.json", ("ex16rgb_final", "qoi_c")),
]


def read_tsv(path):
    with open(path, encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def sha_sizes(d):
    return hashlib.sha256(",".join(f"{i}:{d[i]}" for i in sorted(d)).encode()).hexdigest()


def main():
    fresh = {}
    fresh_sha = {}
    for layout in ["i420", "yuva420p", "rgb24", "rgba32"]:
        rows = read_tsv(RES / "raw" / f"verify_{layout}.tsv")
        per = {}
        for r in rows:
            iid = r["id"]
            per.setdefault(iid, {})[r["plugin_label"]] = int(r["stream_bytes"])
        fresh[layout] = per
        fresh_sha[layout] = {r["id"]: r["raw_sha256"] for r in read_tsv(W / "manifests" / f"{layout}.tsv")}

    out = {"note": "fresh = wide_runner rerun over bin/data on the fixed manifest ids; recorded = exp16 results JSON; raw identity = raw_sha256 equality.",
           "sets": {}, "all_match": True}
    for name, layout, kind, recfile, labels in SETS:
        ex_lab, up_lab = labels
        mf = read_tsv(PM / f"{name}.tsv")
        ids = [r["id"] for r in mf]
        missing = [i for i in ids if i not in fresh[layout]]
        sha_mismatch = [r["id"] for r in mf
                        if fresh_sha[layout].get(r["id"]) != r.get("raw_sha256", "")]
        ex = {i: fresh[layout][i][ex_lab] for i in ids if i in fresh[layout]}
        up = {i: fresh[layout][i][up_lab] for i in ids if i in fresh[layout]}
        raw_bytes = sum(int(r["raw_bytes"]) for r in mf)
        f_total_ex, f_total_up = sum(ex.values()), sum(up.values())
        f_wins = sum(1 for i in ex if ex[i] < up[i])
        f_ties = sum(1 for i in ex if ex[i] == up[i])
        f_losses = len(ex) - f_wins - f_ties
        f_sha_ex, f_sha_up = sha_sizes(ex), sha_sizes(up)
        rec = {"recorded_file": str((EY if kind == "yuv" else ER) / recfile).replace("\\", "/")}
        comparisons = {}
        if kind == "yuv":
            j = json.loads((EY / recfile).read_text(encoding="utf-8"))
            rec["recorded_json_items"] = j["items"]
            rec["recorded_labels"] = {
                "ex16_total": j["labels"]["ex16"]["total_stream_bytes"],
                "qoy_total": j["labels"]["qoy_e2e"]["total_stream_bytes"],
                "ex16_sha256_of_sizes": j["labels"]["ex16"]["sha256_of_sizes"],
                "qoy_sha256_of_sizes": j["labels"]["qoy_e2e"]["sha256_of_sizes"],
            }
            comp = j["comparisons"]["ex16"]
            rec["recorded_comparison"] = {
                "wins": comp["vs_qoy_strict_smaller"], "ties": comp["vs_qoy_ties"],
                "losses": len(comp["vs_qoy_not_smaller"]),
                "delta": comp["vs_qoy_total_delta"], "pct": comp["vs_qoy_pct"],
                "loss_items": comp["vs_qoy_not_smaller"],
            }
            rec["recorded_failures"] = j["failures"]
            pi = j["per_item"]
            rec["recomputed_from_recorded_per_item"] = {
                "items": len(pi),
                "ex16_total": sum(pi[i]["ex16"] for i in pi),
                "qoy_total": sum(pi[i]["qoy_e2e"] for i in pi),
                "wins": sum(1 for i in pi if pi[i]["ex16"] < pi[i]["qoy_e2e"]),
                "ties": sum(1 for i in pi if pi[i]["ex16"] == pi[i]["qoy_e2e"]),
                "losses": sum(1 for i in pi if pi[i]["ex16"] > pi[i]["qoy_e2e"]),
                "ex16_sha256_of_sizes": sha_sizes({i: pi[i]["ex16"] for i in pi}),
                "qoy_sha256_of_sizes": sha_sizes({i: pi[i]["qoy_e2e"] for i in pi}),
            }
            rp = rec["recomputed_from_recorded_per_item"]
            comparisons["recorded_per_item_vs_recorded_labels"] = (
                rp["ex16_total"] == rec["recorded_labels"]["ex16_total"]
                and rp["qoy_total"] == rec["recorded_labels"]["qoy_total"]
                and rp["wins"] == rec["recorded_comparison"]["wins"]
                and rp["ties"] == rec["recorded_comparison"]["ties"]
                and rp["ex16_sha256_of_sizes"] == rec["recorded_labels"]["ex16_sha256_of_sizes"])
            comparisons["fresh_ex16_total_vs_recorded"] = f_total_ex == rec["recorded_labels"]["ex16_total"]
            comparisons["fresh_qoy_total_vs_recorded"] = f_total_up == rec["recorded_labels"]["qoy_total"]
            comparisons["fresh_wins_vs_recorded"] = f_wins == rec["recorded_comparison"]["wins"]
            comparisons["fresh_ties_vs_recorded"] = f_ties == rec["recorded_comparison"]["ties"]
            comparisons["fresh_ex16_sha_vs_recorded"] = f_sha_ex == rec["recorded_labels"]["ex16_sha256_of_sizes"]
            comparisons["fresh_qoy_sha_vs_recorded"] = f_sha_up == rec["recorded_labels"]["qoy_sha256_of_sizes"]
            rec["recorded_reported"] = {
                "items": j["items"], "raw_bytes": raw_bytes,
                "ex16_total": rec["recorded_labels"]["ex16_total"],
                "qoy_total": rec["recorded_labels"]["qoy_total"],
                "wins": rec["recorded_comparison"]["wins"],
                "ties": rec["recorded_comparison"]["ties"],
                "losses": rec["recorded_comparison"]["losses"],
                "pct": rec["recorded_comparison"]["pct"],
                "failures": len(j["failures"]),
            }
        else:
            j = json.loads((ER / recfile).read_text(encoding="utf-8"))
            m = j["manifests"][name]
            la = m["labels"][ex_lab]
            lb = m["labels"][up_lab]
            rec["recorded_json_items"] = m["items"]
            rec["recorded_raw_bytes"] = m["raw_bytes"]
            rec["recorded_labels"] = {
                "ex16_total": la["total"], "qoy_total": lb["total"],
                "ex16_sha256_of_sizes": la["sha256_sizes"],
                "qoy_sha256_of_sizes": lb["sha256_sizes"],
            }
            rec["recorded_comparison"] = {
                "wins": la["wins"], "ties": la["ties"], "losses": la["worse_count"],
                "delta": la["vs_qoi_delta"], "pct": la["vs_qoi_pct"],
            }
            rec["recorded_failures"] = m["failures"]
            rec["per_item_available_in_recorded_json"] = False
            rec["recorded_reported"] = {
                "items": m["items"], "raw_bytes": m["raw_bytes"],
                "ex16_total": la["total"], "qoi_total": lb["total"],
                "wins": la["wins"], "ties": la["ties"], "losses": la["worse_count"],
                "pct": la["vs_qoi_pct"], "failures": len(m["failures"]),
            }
            comparisons["fresh_ex16_total_vs_recorded"] = f_total_ex == la["total"]
            comparisons["fresh_qoy_total_vs_recorded"] = f_total_up == lb["total"]
            comparisons["fresh_wins_vs_recorded"] = f_wins == la["wins"]
            comparisons["fresh_ties_vs_recorded"] = f_ties == la["ties"]
            comparisons["fresh_ex16_sha_vs_recorded"] = f_sha_ex == la["sha256_sizes"]
            comparisons["fresh_qoy_sha_vs_recorded"] = f_sha_up == lb["sha256_sizes"]
        set_ok = all(comparisons.values()) and not missing and not sha_mismatch
        out["all_match"] = out["all_match"] and set_ok
        out["sets"][name] = {
            "layout": layout, "items": len(ids), "raw_bytes": raw_bytes,
            "fixed_manifest": str((PM / f"{name}.tsv").relative_to(ROOT)).replace("\\", "/"),
            "missing_in_fresh": missing, "input_raw_sha_mismatches": sha_mismatch,
            "fresh": {
                "ex16_total": f_total_ex, "upstream_total": f_total_up,
                "delta": f_total_ex - f_total_up,
                "pct_vs_upstream": round(100.0 * (f_total_ex - f_total_up) / f_total_up, 6) if f_total_up else None,
                "wins": f_wins, "ties": f_ties, "losses": f_losses,
                "ex16_sha256_of_sizes": f_sha_ex, "upstream_sha256_of_sizes": f_sha_up,
            },
            "recorded": rec,
            "comparisons": comparisons,
            "all_match": set_ok,
        }
        print(f"{name:14s} items={len(ids):3d} fresh ex16={f_total_ex:>11,d} up={f_total_up:>11,d} "
              f"wins={f_wins}/{len(ids)} match={set_ok} {comparisons}")
    (RES / "recompute_exp16.json").write_text(
        json.dumps(out, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print("ALL_MATCH" if out["all_match"] else "MISMATCH")
    return 0 if out["all_match"] else 1


if __name__ == "__main__":
    sys.exit(main())
