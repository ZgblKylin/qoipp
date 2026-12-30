#!/usr/bin/env python3
"""exp24 compression analysis: join real_k1/real_k0 per-item bytes with wide22 QP/QOI
per-item bytes, emit per-item CSV, layout/category summaries, exp16 B1 reference and
compression-only Go/No-Go. All bytes include each container header (exp24 14B, QP 12B, QOI
its own full stream)."""
import csv, json, collections
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
E = ROOT / "research/qoi-next/exp24_unified_block"
RES = E / "results"
def load_real(name):
    out = {}
    for r in csv.DictReader((RES / name).open(encoding="utf-8")):
        out[(r["id"].rsplit("__", 1)[0], r["layout"])] = r
    return out
k1 = load_real("real_k1.csv")
k0 = load_real("real_k0.csv")
wide = {}
for lay in ("rgb24", "rgba32"):
    for r in csv.DictReader((ROOT / "research/qoi-next/wide22/results" / ("wide_" + lay + ".csv")).open(encoding="utf-8")):
        wide[(r["id"], r["layout"])] = r
assert len(k1) == 449 and len(k0) == 449 and len(wide) == 449
assert set(k1) == set(k0) == set(wide), (len(set(k1) & set(wide)))
items = []
for key in sorted(k1):
    r = k1[key]; r0 = k0[key]; w = wide[key]
    b1 = int(r["exp24_bytes"]) + 14
    b0 = int(r0["exp24_bytes"]) + 14
    qp = int(w["candidate_stream_bytes"]); qoi = int(w["upstream_stream_bytes"])
    px = int(r["width"]) * int(r["height"])
    items.append({"id": key[0], "layout": key[1], "category": r["category"], "provenance": r["provenance"],
                  "group": r["group"], "width": int(r["width"]), "height": int(r["height"]), "pixels": px,
                  "raw_bytes": int(r["raw_bytes"]), "exp24_k1_bytes": b1, "exp24_k1_core": int(r["exp24_bytes"]),
                  "exp24_k0_bytes": b0, "qp_bytes": qp, "qoi_bytes": qoi,
                  "k1_minus_qp": b1 - qp, "k1_minus_qoi": b1 - qoi,
                  "win_qp": int(b1 < qp), "tie_qp": int(b1 == qp), "loss_qp": int(b1 > qp),
                  "win_qoi": int(b1 < qoi), "tie_qoi": int(b1 == qoi), "loss_qoi": int(b1 > qoi),
                  "k0_minus_qp": b0 - qp, "k0_win_qp": int(b0 < qp), "k0_win_qoi": int(b0 < qoi),
                  "rt_fail": int(r["rt_fail"])})
by_id = {(x["id"], x["layout"]): x for x in items}
with (RES / "compression_items.csv").open("w", encoding="utf-8", newline="") as f:
    w = csv.DictWriter(f, fieldnames=list(items[0].keys())); w.writeheader(); w.writerows(items)
def summarize(rs):
    d = {"items": len(rs), "pixels": sum(x["pixels"] for x in rs), "raw_bytes": sum(x["raw_bytes"] for x in rs)}
    for k in ("exp24_k1_bytes", "exp24_k0_bytes", "qp_bytes", "qoi_bytes"):
        d[k] = sum(x[k] for x in rs)
    d["bpp"] = {k: (8.0 * d[k] / d["pixels"] if d["pixels"] else 0.0)
                for k in ("exp24_k1_bytes", "exp24_k0_bytes", "qp_bytes", "qoi_bytes")}
    d["vs_qp"] = {"wins": sum(x["win_qp"] for x in rs), "ties": sum(x["tie_qp"] for x in rs),
                  "losses": sum(x["loss_qp"] for x in rs),
                  "saving_pct": 100.0 * (d["qp_bytes"] - d["exp24_k1_bytes"]) / d["qp_bytes"] if d["qp_bytes"] else 0}
    d["vs_qoi"] = {"wins": sum(x["win_qoi"] for x in rs), "ties": sum(x["tie_qoi"] for x in rs),
                   "losses": sum(x["loss_qoi"] for x in rs),
                   "saving_pct": 100.0 * (d["qoi_bytes"] - d["exp24_k1_bytes"]) / d["qoi_bytes"] if d["qoi_bytes"] else 0}
    d["k0_vs_k1_saving_pct"] = 100.0 * (d["exp24_k0_bytes"] - d["exp24_k1_bytes"]) / d["exp24_k0_bytes"] if d["exp24_k0_bytes"] else 0
    d["k0_vs_qp"] = {"wins": sum(x["k0_win_qp"] for x in rs), "losses": sum(x["k0_minus_qp"] > 0 for x in rs),
                     "saving_pct": 100.0 * (d["qp_bytes"] - d["exp24_k0_bytes"]) / d["qp_bytes"] if d["qp_bytes"] else 0}
    return d
summ = {"all": summarize(items), "rgb24": summarize([x for x in items if x["layout"] == "rgb24"]),
        "rgba32": summarize([x for x in items if x["layout"] == "rgba32"])}
# category x layout
cats = collections.defaultdict(list)
for x in items:
    cats[(x["layout"], x["category"])].append(x)
cat_out = []
for key in sorted(cats):
    d = summarize(cats[key]); d["layout"], d["category"] = key
    cat_out.append(d)
summ["by_category"] = cat_out
# special buckets
def bucket(name, pred):
    rs = [x for x in items if pred(x)]
    d = summarize(rs); d["name"] = name
    return d
summ["buckets"] = [
    bucket("ui_icon_text", lambda x: any(t in x["category"] for t in ("ui_", "icon", "antialias", "software_ui", "new_sysui", "open_source_app", "open_source_traffic", "installed_runtime", "flat_", "text", "sprites"))),
    bucket("screen_window", lambda x: x["category"] in ("screen", "window")),
    bucket("transparent_rgba_all", lambda x: x["layout"] == "rgba32"),
    bucket("transparent_alpha_categories", lambda x: any(t in x["category"] for t in ("alpha_", "transparent", "cutout", "sprite", "icon", "logo", "graphics"))),
    bucket("natural_photo_video_game", lambda x: x["category"] in ("photo", "video_frame", "game", "natural_cutout", "texture_material")),
    bucket("natural_photo", lambda x: x["category"] == "photo"),
]
summ["bearsheet_r13n00"] = {k: x for k, x in by_id[("r13n00", "rgba32")].items()}
# exp16 B1 reference on overlap
def perf14_ids(name):
    return [r["id"] for r in csv.DictReader((ROOT / "research/qoi-next/perf14/manifests" / (name + ".tsv")).open(), delimiter="\t")]
b1ref = {"rgb_full59": {"b1": 350207407, "qoi": 445288855, "raw": 1161307146, "wins": 55, "items": 59},
         "rgba_full148": {"b1": 45384290, "qoi": 54569269, "raw": 318129564, "wins": 91, "items": 148},
         "bear_rgba": {"b1": 377435, "qoi": 287187, "raw": 8388608, "wins": 0, "items": 1},
         "new4_rgba": {"b1": 1413982, "qoi": 2343840, "raw": 4724304, "wins": 4, "items": 4},
         "rgb_strat": {"b1": 53773099, "qoi": 67372146, "raw": 203866488, "wins": 11, "items": 12},
         "rgba_strat": {"b1": 4128171, "qoi": 5891328, "raw": 51220004, "wins": 20, "items": 32}}
exp16 = {}
for name, lay, meta in (("rgb_full59", "rgb24", b1ref["rgb_full59"]), ("rgba_full148", "rgba32", b1ref["rgba_full148"]),
                        ("bear_rgba", "rgba32", b1ref["bear_rgba"]), ("new4_rgba", "rgba32", b1ref["new4_rgba"]),
                        ("rgb_strat", "rgb24", b1ref["rgb_strat"]), ("rgba_strat", "rgba32", b1ref["rgba_strat"])):
    ids = perf14_ids(name)
    rs = [by_id[(i, lay)] for i in ids]
    exp16[name] = {"items": len(rs), "exp24_k1": sum(x["exp24_k1_bytes"] for x in rs),
                   "exp24_k1_wins_qoi": sum(x["win_qoi"] for x in rs),
                   "exp16_b1": meta["b1"], "exp16_b1_wins_qoi": meta["wins"], "qoi": meta["qoi"],
                   "exp16_b1_raw": meta["raw"]}
summ["exp16_b1_reference"] = exp16
# compression-only go/no-go vs QN24 design §5
rgb = summ["rgb24"]; rgba = summ["rgba32"]
summ["go_nogo_compression"] = {
    "go_rgb_agg_ge_10pct_vs_qp": rgb["vs_qp"]["saving_pct"] >= 10.0,
    "go_rgb_item_wins_qoi_ge_98pct": rgb["vs_qoi"]["wins"] / rgb["items"] >= 0.98,
    "go_rgba_agg_not_worse_than_qp_plus_5pct": rgba["vs_qp"]["saving_pct"] >= -5.0,
    "go_rgba_item_wins_qoi_ge_95pct": rgba["vs_qoi"]["wins"] / rgba["items"] >= 0.95,
    "nogo_rgba_item_losses_qoi_gt_15": rgba["vs_qoi"]["losses"] > 15,
    "nogo_bearsheet_loses_qoi": by_id[("r13n00", "rgba32")]["loss_qoi"] == 1,
    "rgba_item_losses_qoi": rgba["vs_qoi"]["losses"],
    "rgb_item_losses_qoi": rgb["vs_qoi"]["losses"],
}
(RES / "compression_summary.json").write_text(json.dumps(summ, indent=1), encoding="utf-8")
def line(tag, d):
    return (f"{tag:8s} n={d['items']:3d} px={d['pixels']:10d} K1={d['exp24_k1_bytes']:>10d}B/{d['bpp']['exp24_k1_bytes']:.4f}bpp "
            f"K0={d['exp24_k0_bytes']:>10d}B/{d['bpp']['exp24_k0_bytes']:.4f}bpp "
            f"QP={d['qp_bytes']:>10d}B/{d['bpp']['qp_bytes']:.4f} QOI={d['qoi_bytes']:>10d}B/{d['bpp']['qoi_bytes']:.4f} "
            f"vsQP save={d['vs_qp']['saving_pct']:.2f}% W/T/L={d['vs_qp']['wins']}/{d['vs_qp']['ties']}/{d['vs_qp']['losses']} "
            f"vsQOI save={d['vs_qoi']['saving_pct']:.2f}% W/T/L={d['vs_qoi']['wins']}/{d['vs_qoi']['ties']}/{d['vs_qoi']['losses']} "
            f"K0vsK1 save={d['k0_vs_k1_saving_pct']:.2f}%")
lines = [line("ALL", summ["all"]), line("rgb24", rgb), line("rgba32", rgba),
         "BEARSHEET " + json.dumps({k: summ["bearsheet_r13n00"][k] for k in ("id", "exp24_k1_bytes", "exp24_k0_bytes", "qp_bytes", "qoi_bytes", "loss_qoi")}),
         "EXP16_B1 " + json.dumps(exp16),
         "GO_NOGO " + json.dumps(summ["go_nogo_compression"]),
         "--- category x layout ---"]
for d in cat_out:
    lines.append(f"{d['layout']:7s} {d['category']:32s} n={d['items']:3d} K1={d['exp24_k1_bytes']:>9d} QP={d['qp_bytes']:>9d} QOI={d['qoi_bytes']:>9d} "
                 f"WQP={d['vs_qp']['wins']:3d} LQP={d['vs_qp']['losses']:3d} WQOI={d['vs_qoi']['wins']:3d} LQOI={d['vs_qoi']['losses']:3d} saveQP={d['vs_qp']['saving_pct']:.2f}%")
lines.append("--- special buckets ---")
for d in summ["buckets"]:
    lines.append(f"{d['name']:28s} n={d['items']:3d} K1={d['exp24_k1_bytes']:>10d} QP={d['qp_bytes']:>10d} QOI={d['qoi_bytes']:>10d} saveQP={d['vs_qp']['saving_pct']:.2f}% saveQOI={d['vs_qoi']['saving_pct']:.2f}% WQP={d['vs_qp']['wins']} LQP={d['vs_qp']['losses']} WQOI={d['vs_qoi']['wins']} LQOI={d['vs_qoi']['losses']}")
(RES / "compression_summary.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
print("\n".join(lines[:6]))
