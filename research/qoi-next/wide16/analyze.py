#!/usr/bin/env python3
"""Aggregate wide_runner TSV results into per-layout CSV/JSON and a summary JSON.

Defaults: reads research/qoi-next/wide16/results/raw/verify_<layout>.tsv written by
bin/qoi-next-research/build-wide16/wide_runner. For later c99ref16 runs, override
--ex16-label/--upstream-label/--raw-prefix/--tag so outputs stay separate.
"""
import argparse
import csv
import hashlib
import json
import sys
from collections import defaultdict
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
W = ROOT / "research/qoi-next/wide16"
RES = W / "results"
LAYOUTS = ["i420", "rgb24", "rgba32", "yuva420p", "nv12", "nv12a"]
EXPECTED_COUNTS = {"i420": 400, "rgb24": 292, "rgba32": 157, "yuva420p": 157, "nv12": 118, "nv12a": 15}
DEFAULT_LABELS = {
    "rgb24": ("ex16rgb_final", "qoi_c"),
    "rgba32": ("ex16rgb_final", "qoi_c"),
    "i420": ("ex16", "qoy_e2e"),
    "yuva420p": ("ex16", "qoy_e2e"),
    "nv12": ("ex16", "qoy_e2e"),
    "nv12a": ("ex16", "qoy_e2e"),
}
NV12_NOTE = ("nv12/nv12a semantic-roundtrip caveat: raw NV12/NV12A is losslessly converted to "
             "I420/YUVA420P before encode; decoded I420/YUVA420P is converted back and compared "
             "byte-for-byte with the original NV12/NV12A raw. Stream bytes are for the converted "
             "planar input and both EX16 and QOY see the same converted input; this is not a claim "
             "of native NV12/NV12A stream support.")


def sha256_of_sizes(sizes):
    s = ",".join(f"{it}:{sizes[it]}" for it in sorted(sizes))
    return hashlib.sha256(s.encode()).hexdigest()


def breakdown(items, keyfn, ex16, upstream):
    groups = defaultdict(list)
    for iid in items:
        groups[keyfn(iid)].append(iid)
    out = {}
    for k in sorted(groups):
        ids = groups[k]
        a = sum(ex16[i] for i in ids)
        b = sum(upstream[i] for i in ids)
        w = sum(1 for i in ids if ex16[i] < upstream[i])
        t = sum(1 for i in ids if ex16[i] == upstream[i])
        l = len(ids) - w - t
        out[k] = {"items": len(ids), "ex16_bytes": a, "upstream_bytes": b,
                  "delta": a - b, "wins": w, "ties": t, "losses": l}
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--raw-dir", default=str(RES / "raw"))
    ap.add_argument("--raw-prefix", default="verify_")
    ap.add_argument("--out-dir", default=str(RES))
    ap.add_argument("--tag", default="wide")
    ap.add_argument("--ex16-label", default=None)
    ap.add_argument("--upstream-label", default=None)
    args = ap.parse_args()
    raw_dir = Path(args.raw_dir)
    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    summary = {
        "generated_at_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "tool": "research/qoi-next/wide16/analyze.py",
        "tag": args.tag,
        "note": "Verification from bin/data raw; byte comparison EX16 final prototypes vs upstream QOI/QOY (public API). Timing is not part of this summary.",
        "layouts": {},
        "total_failures": 0,
    }
    all_ok = True
    for layout in LAYOUTS:
        ex16_lab, up_lab = DEFAULT_LABELS[layout]
        if args.ex16_label:
            ex16_lab = args.ex16_label
        if args.upstream_label:
            up_lab = args.upstream_label
        src = raw_dir / f"{args.raw_prefix}{layout}.tsv"
        if not src.is_file():
            print(f"MISSING raw result {src}", file=sys.stderr)
            all_ok = False
            summary["layouts"][layout] = {"error": "missing raw result", "raw_result": str(src)}
            continue
        by_label = defaultdict(dict)
        rowmeta = {}
        bad_rows = []
        with open(src, encoding="utf-8", newline="") as f:
            for r in csv.DictReader(f, delimiter="\t"):
                try:
                    meta = {k: r[k] for k in ("id", "category", "group", "provenance")}
                    meta["width"] = int(r["width"]); meta["height"] = int(r["height"])
                    meta["raw_bytes"] = int(r["raw_bytes"])
                    sbytes = int(r["stream_bytes"])
                    ok = (r["roundtrip_ok"] == "1" and r["codec_roundtrip_ok"] == "1"
                          and r["conversion_ok"] == "1" and r["encode_rc"] == "0"
                          and r["decode_rc"] == "0")
                    if meta["id"] in rowmeta and rowmeta[meta["id"]] != meta:
                        bad_rows.append({"id": meta["id"], "reason": "metadata differs across labels"})
                    rowmeta[meta["id"]] = meta
                    by_label[r["plugin_label"]][meta["id"]] = {
                        "stream_bytes": sbytes, "roundtrip_ok": ok, "error": r.get("error", ""),
                        "codec_format": r["codec_format"],
                    }
                except Exception as e:
                    bad_rows.append({"row": r, "reason": str(e)})
        items = sorted(set(by_label.get(ex16_lab, {})) & set(by_label.get(up_lab, {})))
        missing_ex16 = sorted(set(by_label.get(up_lab, {})) - set(by_label.get(ex16_lab, {})))
        missing_up = sorted(set(by_label.get(ex16_lab, {})) - set(by_label.get(up_lab, {})))
        expected = EXPECTED_COUNTS[layout] if args.tag == "wide" else None
        count_ok = True
        if expected is not None and (len(items) != expected or len(rowmeta) != expected):
            count_ok = False
        failures = []
        for label, m in by_label.items():
            for iid, rec in sorted(m.items()):
                if not rec["roundtrip_ok"]:
                    failures.append({"id": iid, "label": label, "error": rec["error"], "roundtrip_ok": False})
        for iid in missing_ex16:
            failures.append({"id": iid, "label": ex16_lab, "error": "missing row"})
        for iid in missing_up:
            failures.append({"id": iid, "label": up_lab, "error": "missing row"})
        failures.extend(bad_rows)
        ex16 = {i: by_label[ex16_lab][i]["stream_bytes"] for i in items}
        upstream = {i: by_label[up_lab][i]["stream_bytes"] for i in items}
        raw_total = sum(rowmeta[i]["raw_bytes"] for i in items)
        a_total = sum(ex16.values())
        b_total = sum(upstream.values())
        wins = sum(1 for i in items if ex16[i] < upstream[i])
        ties = sum(1 for i in items if ex16[i] == upstream[i])
        losses = len(items) - wins - ties
        loss_items = sorted(
            [{"id": i, "ex16": ex16[i], "upstream": upstream[i], "delta": ex16[i] - upstream[i]}
             for i in items if ex16[i] > upstream[i]],
            key=lambda d: (-d["delta"], d["id"]))
        ties_items = sorted([i for i in items if ex16[i] == upstream[i]])
        item_info = {}
        for i in items:
            meta = rowmeta[i]
            res = "win" if ex16[i] < upstream[i] else ("tie" if ex16[i] == upstream[i] else "loss")
            item_info[i] = {
                "category": meta["category"], "group": meta["group"], "provenance": meta["provenance"],
                "width": meta["width"], "height": meta["height"], "raw_bytes": meta["raw_bytes"],
                "ex16_stream_bytes": ex16[i], "upstream_stream_bytes": upstream[i],
                "delta": ex16[i] - upstream[i], "result": res,
            }
        rep = {
            "layout": layout,
            "manifest": f"research/qoi-next/wide16/manifests/{layout}.tsv",
            "raw_result": str(src.relative_to(ROOT)).replace("\\", "/") if src.is_relative_to(ROOT) else str(src),
            "ex16_label": ex16_lab, "upstream_label": up_lab,
            "expected_items": expected, "items": len(items), "count_ok": count_ok,
            "items_with_both_labels": len(items),
            "raw_bytes_total": raw_total,
            "ex16_total_stream_bytes": a_total,
            "upstream_total_stream_bytes": b_total,
            "delta": a_total - b_total,
            "pct_vs_upstream": (round(100.0 * (a_total - b_total) / b_total, 6) if b_total else None),
            "wins": wins, "ties": ties, "losses": losses,
            "win_rate": (round(wins / len(items), 6) if items else None),
            "loss_items": loss_items,
            "tie_items": ties_items,
            "failures": failures,
            "correctness": {"items_checked": len(items), "all_roundtrip_ok": len(failures) == 0,
                            "ex16_roundtrip_ok": all(by_label[ex16_lab][i]["roundtrip_ok"] for i in items) if items else False,
                            "upstream_roundtrip_ok": all(by_label[up_lab][i]["roundtrip_ok"] for i in items) if items else False},
            "sha256_of_sizes": {"ex16": sha256_of_sizes(ex16), "upstream": sha256_of_sizes(upstream)},
            "by_category": breakdown(items, lambda i: rowmeta[i]["category"], ex16, upstream),
            "by_provenance": breakdown(items, lambda i: rowmeta[i]["provenance"], ex16, upstream),
            "per_item": item_info,
        }
        if layout in ("nv12", "nv12a"):
            rep["layout_conversion_note"] = NV12_NOTE
        (out_dir / f"{args.tag}_{layout}.json").write_text(
            json.dumps(rep, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
        csv_path = out_dir / f"{args.tag}_{layout}.csv"
        with open(csv_path, "w", encoding="utf-8", newline="\n") as f:
            wr = csv.writer(f)
            wr.writerow(["id", "layout", "category", "group", "provenance", "width", "height",
                         "raw_bytes", "ex16_label", "ex16_stream_bytes", "upstream_label",
                         "upstream_stream_bytes", "delta", "result",
                         "ex16_roundtrip_ok", "upstream_roundtrip_ok", "conversion_ok"])
            for i in items:
                rec = by_label[ex16_lab][i]
                up = by_label[up_lab][i]
                info = item_info[i]
                wr.writerow([i, layout, info["category"], info["group"], info["provenance"],
                             info["width"], info["height"], info["raw_bytes"],
                             ex16_lab, ex16[i], up_lab, upstream[i], info["delta"], info["result"],
                             int(rec["roundtrip_ok"]), int(up["roundtrip_ok"]), 1])
        summary["layouts"][layout] = {k: rep[k] for k in (
            "layout", "manifest", "raw_result", "ex16_label", "upstream_label", "expected_items",
            "items", "count_ok", "raw_bytes_total", "ex16_total_stream_bytes",
            "upstream_total_stream_bytes", "delta", "pct_vs_upstream", "wins", "ties", "losses",
            "win_rate", "failures", "correctness", "sha256_of_sizes")}
        summary["layouts"][layout]["loss_items"] = loss_items
        summary["layouts"][layout]["by_category"] = rep["by_category"]
        summary["layouts"][layout]["by_provenance"] = rep["by_provenance"]
        if layout in ("nv12", "nv12a"):
            summary["layouts"][layout]["layout_conversion_note"] = NV12_NOTE
        summary["total_failures"] += len(failures)
        if not count_ok or failures:
            all_ok = False
        n_ex = len(by_label.get(ex16_lab, {}))
        n_up = len(by_label.get(up_lab, {}))
        print(f"{layout:9s} items={len(items):3d} raw={raw_total:>12,d} {ex16_lab}={a_total:>12,d} {up_lab}={b_total:>12,d} "
              f"delta={a_total-b_total:>+12,d} ({rep['pct_vs_upstream']:+.3f}%) wins={wins} ties={ties} losses={losses} "
              f"failures={len(failures)} labels_rows=({n_ex},{n_up})")
    (out_dir / f"{args.tag}_summary.json").write_text(
        json.dumps(summary, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print("wrote", (out_dir / f"{args.tag}_summary.json").relative_to(ROOT).as_posix())
    print("ALL_OK" if all_ok else "HAS_FAILURES_OR_MISSING")
    return 0 if all_ok else 1


if __name__ == "__main__":
    sys.exit(main())
