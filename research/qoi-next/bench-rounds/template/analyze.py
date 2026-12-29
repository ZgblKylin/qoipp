#!/usr/bin/env python3
"""Analyze one bench-rounds result directory.

Reads verify.csv, stream_sizes.csv, raw_samples.csv and env.txt from --result-dir,
requires every verification row to pass, aggregates per plugin x layout x op,
and emits summary.json, summary.csv and REPORT.md (Chinese).
Paired ratios vs upstream use the same round inside this run; 95% CI is a
percentile bootstrap over rounds (fixed seed, 2000 resamples).
"""
import argparse
import csv
import json
import math
import random
import statistics as st
import sys
from datetime import datetime, timezone
from pathlib import Path

FMT_ORDER = ["rgb24", "rgba32", "i420", "yuva420p"]
FMT_DISPLAY = {"rgb24": "RGB24", "rgba32": "RGBA32", "i420": "I420", "yuva420p": "YUVA420P"}
EXPECTED_LAYOUT_ITEMS = {"rgb24": 7, "rgba32": 7, "i420": 8, "yuva420p": 7}
EXPECTED_TOTAL_ITEMS = 29
DEFAULT_UPSTREAM = {
    "rgb24": "upstream_qoi",
    "rgba32": "upstream_qoi",
    "i420": "upstream_qoy",
    "yuva420p": "upstream_qoy",
}
BOOT_SEED = 20261229
BOOT_RESAMPLES = 2000
BOOT_CI = 0.95


class AnalysisError(Exception):
    pass


def read_csv(path, required):
    if not path.is_file():
        raise AnalysisError(f"missing {path}")
    with open(path, encoding="utf-8-sig", newline="") as f:
        reader = csv.DictReader(f)
        fields = reader.fieldnames or []
        missing = [c for c in required if c not in fields]
        if missing:
            raise AnalysisError(f"{path.name}: missing columns {missing}")
        rows = list(reader)
    return rows


def pct(vals, p):
    a = sorted(vals)
    if not a:
        raise ValueError("empty percentile input")
    if len(a) == 1:
        return a[0]
    x = (len(a) - 1) * p
    lo = int(math.floor(x))
    hi = int(math.ceil(x))
    if lo == hi:
        return a[lo]
    return a[lo] + (a[hi] - a[lo]) * (x - lo)


def expected_raw(layout, w, h):
    cw, ch = (w + 1) // 2, (h + 1) // 2
    if layout == "rgb24":
        return w * h * 3
    if layout == "rgba32":
        return w * h * 4
    if layout == "i420":
        return w * h + 2 * cw * ch
    if layout == "yuva420p":
        return 2 * w * h + 2 * cw * ch
    return None


def parse_int(row, key, where):
    try:
        return int(row[key])
    except (KeyError, TypeError, ValueError):
        raise AnalysisError(f"{where}: bad integer column {key}")


def parse_float(row, key, where):
    try:
        v = float(row[key])
    except (KeyError, TypeError, ValueError):
        raise AnalysisError(f"{where}: bad float column {key}")
    if not math.isfinite(v):
        raise AnalysisError(f"{where}: non-finite {key}")
    return v


def load_verify(path):
    required = ["label", "plugin_name", "item", "layout", "width", "height",
                "raw_bytes", "stream_bytes", "encode_ok", "decode_ok", "roundtrip_ok", "status"]
    rows = read_csv(path, required)
    if not rows:
        raise AnalysisError("verify.csv is empty")
    out = []
    failed = []
    seen = set()
    names = {}
    for line, row in enumerate(rows, start=2):
        where = f"verify.csv:{line}"
        label = (row.get("label") or "").strip()
        pname = (row.get("plugin_name") or "").strip()
        item = (row.get("item") or "").strip()
        layout = (row.get("layout") or "").strip()
        status = (row.get("status") or "").strip()
        if not label or not item:
            raise AnalysisError(f"{where}: empty label or item")
        if layout not in FMT_ORDER:
            raise AnalysisError(f"{where}: unknown layout {layout!r}")
        key = (label, layout, item)
        if key in seen:
            raise AnalysisError(f"{where}: duplicate row {key}")
        seen.add(key)
        if label in names and names[label] != pname:
            raise AnalysisError(f"{where}: inconsistent plugin_name for {label}")
        names[label] = pname
        w = parse_int(row, "width", where)
        h = parse_int(row, "height", where)
        raw_bytes = parse_int(row, "raw_bytes", where)
        stream_bytes = parse_int(row, "stream_bytes", where)
        flags = (row.get("encode_ok"), row.get("decode_ok"), row.get("roundtrip_ok"))
        ok = status == "ok" and all(str(x).strip() == "1" for x in flags)
        if not ok:
            failed.append((label, layout, item, status, flags))
        if raw_bytes <= 0 or stream_bytes <= 0 or w <= 0 or h <= 0:
            failed.append((label, layout, item, "bad-sizes", flags))
        exp = expected_raw(layout, w, h)
        if exp is None or raw_bytes != exp:
            failed.append((label, layout, item, f"raw-bytes {raw_bytes} != {exp}", flags))
        out.append({
            "label": label, "plugin_name": pname, "item": item, "layout": layout,
            "width": w, "height": h, "raw_bytes": raw_bytes, "stream_bytes": stream_bytes,
            "status": status,
        })
    if failed:
        details = "; ".join(f"{a}/{b}/{c}: {d}" for a, b, c, d, _ in failed[:5])
        raise AnalysisError(f"verify.csv has {len(failed)} failed row(s): {details}")
    return out, names


def load_sizes(path):
    required = ["label", "plugin_name", "item", "layout", "width", "height",
                "raw_bytes", "stream_bytes", "bits_per_pixel"]
    rows = read_csv(path, required)
    if not rows:
        raise AnalysisError("stream_sizes.csv is empty")
    by_key = {}
    groups = {}
    for line, row in enumerate(rows, start=2):
        where = f"stream_sizes.csv:{line}"
        label = (row.get("label") or "").strip()
        layout = (row.get("layout") or "").strip()
        item = (row.get("item") or "").strip()
        if layout not in FMT_ORDER:
            raise AnalysisError(f"{where}: unknown layout {layout!r}")
        w = parse_int(row, "width", where)
        h = parse_int(row, "height", where)
        raw_bytes = parse_int(row, "raw_bytes", where)
        stream_bytes = parse_int(row, "stream_bytes", where)
        key = (label, layout, item)
        if key in by_key:
            raise AnalysisError(f"{where}: duplicate row {key}")
        by_key[key] = {"raw_bytes": raw_bytes, "stream_bytes": stream_bytes, "width": w, "height": h}
        g = groups.setdefault((label, layout), {"items": 0, "raw_bytes": 0, "stream_bytes": 0, "pixels": 0})
        g["items"] += 1
        g["raw_bytes"] += raw_bytes
        g["stream_bytes"] += stream_bytes
        g["pixels"] += w * h
    return by_key, groups


def load_samples(path):
    required = ["round", "order", "plugin", "layout", "op", "items", "raw_bytes", "passes",
                "elapsed_ns", "mbps", "instructions", "cycles", "hw_ok", "cpu", "seed", "target_ms"]
    rows = read_csv(path, required)
    if not rows:
        raise AnalysisError("raw_samples.csv is empty")
    groups = {}
    for line, row in enumerate(rows, start=2):
        where = f"raw_samples.csv:{line}"
        label = (row.get("plugin") or "").strip()
        layout = (row.get("layout") or "").strip()
        op = (row.get("op") or "").strip()
        if not label:
            raise AnalysisError(f"{where}: empty plugin")
        if layout not in FMT_ORDER:
            raise AnalysisError(f"{where}: unknown layout {layout!r}")
        if op not in ("encode", "decode"):
            raise AnalysisError(f"{where}: unknown op {op!r}")
        rnd = parse_int(row, "round", where)
        items = parse_int(row, "items", where)
        raw_bytes = parse_int(row, "raw_bytes", where)
        passes = parse_int(row, "passes", where)
        elapsed_ns = parse_int(row, "elapsed_ns", where)
        mbps = parse_float(row, "mbps", where)
        instructions = parse_int(row, "instructions", where)
        cycles = parse_int(row, "cycles", where)
        hw_ok = parse_int(row, "hw_ok", where)
        cpu = parse_int(row, "cpu", where)
        seed = parse_int(row, "seed", where)
        target_ms = parse_int(row, "target_ms", where)
        if items <= 0 or raw_bytes <= 0 or passes <= 0 or elapsed_ns <= 0 or mbps <= 0:
            raise AnalysisError(f"{where}: non-positive items/raw_bytes/passes/elapsed/mbps")
        if hw_ok not in (0, 1):
            raise AnalysisError(f"{where}: hw_ok must be 0 or 1")
        calc = raw_bytes * passes * 1000.0 / elapsed_ns
        if abs(calc - mbps) > max(1e-3, abs(mbps) * 1e-6):
            raise AnalysisError(f"{where}: mbps {mbps} inconsistent with raw_bytes*passes/elapsed ({calc:.6f})")
        s = {
            "round": rnd, "order": parse_int(row, "order", where), "plugin": label, "layout": layout,
            "op": op, "items": items, "raw_bytes": raw_bytes, "passes": passes,
            "elapsed_ns": elapsed_ns, "mbps": mbps, "instructions": instructions,
            "cycles": cycles, "hw_ok": hw_ok, "cpu": cpu, "seed": seed, "target_ms": target_ms,
        }
        key = (label, layout, op)
        g = groups.setdefault(key, {"samples": [], "rounds": {}, "items": items, "raw_bytes": raw_bytes})
        if rnd in g["rounds"]:
            raise AnalysisError(f"{where}: duplicate sample round={rnd} for {key}")
        if g["items"] != items or g["raw_bytes"] != raw_bytes:
            raise AnalysisError(f"{where}: items/raw_bytes changed within {key}")
        g["rounds"][rnd] = mbps
        g["samples"].append(s)
    return groups


def load_env(path):
    env = {}
    if path.is_file():
        for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
            if "=" in line:
                k, v = line.split("=", 1)
                env[k.strip()] = v.strip()
    return env


def load_snapshot(path):
    snap = {}
    if path.is_file():
        for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
            if "=" in line:
                k, v = line.split("=", 1)
                snap[k.strip()] = v.strip()
    return snap


def boot_median_ci(ratios):
    n = len(ratios)
    rng = random.Random(BOOT_SEED)
    meds = []
    for _ in range(BOOT_RESAMPLES):
        sample = [ratios[rng.randrange(n)] for _ in range(n)]
        meds.append(st.median(sample))
    alpha = (1.0 - BOOT_CI) / 2.0
    return pct(meds, alpha), pct(meds, 1.0 - alpha)


def r6(x):
    return None if x is None else round(x, 6)


def fnum(x, nd=2):
    return "—" if x is None else f"{x:.{nd}f}"


def md_cell(s):
    return str(s).replace("|", "\\|").replace("\n", " ").replace("\r", " ")


def parse_args(argv):
    ap = argparse.ArgumentParser(description="Analyze one qoi-next bench-rounds result directory.")
    ap.add_argument("--result-dir", required=True, help="directory with verify.csv, stream_sizes.csv, raw_samples.csv, env.txt")
    ap.add_argument("--round", default="", help="round label for the report title, e.g. 14 or r14")
    ap.add_argument("--title", default="", help="report title")
    ap.add_argument("--notes-file", default="", help="text appended to the report's 备注 section")
    ap.add_argument("--out-report", default="", help="REPORT.md path (default: <result-dir>/REPORT.md)")
    ap.add_argument("--upstream-label", default="",
                    help="override upstream plugin label for all layouts (default: rgb/rgba->upstream_qoi, i420/yuva->upstream_qoy)")
    ap.add_argument("--prev-summary", default="", help="optional previous summary.json (or its directory) for round-over-round comparison")
    ap.add_argument("--allow-other-dataset", action="store_true",
                    help="do not enforce the fixed 29-item (7/7/8/7) dataset counts")
    ap.add_argument("--include-labels", default="",
                    help="comma-separated plugin labels to include in summary/report output rows; validation and upstream pairing still use all data")
    ap.add_argument("--exclude-labels", default="",
                    help="comma-separated plugin labels to exclude from summary/report output rows; upstream labels still participate in pairing if present")
    return ap.parse_args(argv)


def main(argv=None):
    args = parse_args(argv)
    result_dir = Path(args.result_dir)
    if not result_dir.is_dir():
        print(f"error: result dir not found: {result_dir}", file=sys.stderr)
        return 2

    try:
        verify_rows, plugin_names = load_verify(result_dir / "verify.csv")
        sizes_by_item, size_groups = load_sizes(result_dir / "stream_sizes.csv")
        groups = load_samples(result_dir / "raw_samples.csv")

        # Cross-file consistency checks.
        verify_keys = {(r["label"], r["layout"]) for r in verify_rows}
        size_keys = set(size_groups.keys())
        sample_keys = {(label, layout) for (label, layout, op) in groups.keys()}
        if verify_keys != size_keys:
            raise AnalysisError("verify.csv and stream_sizes.csv cover different plugin x layout sets")
        if verify_keys != sample_keys:
            raise AnalysisError("verify.csv and raw_samples.csv cover different plugin x layout sets")
        verify_by_key = {}
        for r in verify_rows:
            verify_by_key.setdefault((r["label"], r["layout"]), []).append(r)
        for (label, layout, op), g in groups.items():
            vr = verify_by_key[(label, layout)]
            if len(vr) != g["items"]:
                raise AnalysisError(f"item count mismatch for {label}/{layout}: verify {len(vr)} vs samples {g['items']}")
            sg = size_groups[(label, layout)]
            if sg["items"] != g["items"] or sg["raw_bytes"] != g["raw_bytes"]:
                raise AnalysisError(f"item/raw byte mismatch for {label}/{layout}")
        for key in verify_keys:
            ops = {op for (label, layout, op) in groups.keys() if (label, layout) == key}
            if ops != {"encode", "decode"}:
                raise AnalysisError(f"missing encode/decode samples for {key}: {sorted(ops)}")
        verify_item_set = {(r["label"], r["layout"], r["item"]): (r["raw_bytes"], r["stream_bytes"]) for r in verify_rows}
        size_item_set = {k: (v["raw_bytes"], v["stream_bytes"]) for k, v in sizes_by_item.items()}
        if verify_item_set != size_item_set:
            raise AnalysisError("verify.csv and stream_sizes.csv byte records differ")
        round_sets = {frozenset(g["rounds"].keys()) for g in groups.values()}
        if len(round_sets) != 1:
            raise AnalysisError("inconsistent round coverage across jobs")
        all_rounds = sorted(next(iter(round_sets)))
        if len(all_rounds) < 1:
            raise AnalysisError("no timing rounds in raw_samples.csv")

        # Dataset inventory + fixed-count checks.
        layout_items = {}
        for r in verify_rows:
            key = (r["layout"], r["item"])
            spec = (r["raw_bytes"], r["width"], r["height"])
            prev = layout_items.setdefault(r["layout"], {}).get(r["item"])
            if prev is not None and prev != spec:
                raise AnalysisError(f"inconsistent dataset record for {key}")
            layout_items[r["layout"]][r["item"]] = spec
            if expected_raw(r["layout"], r["width"], r["height"]) != r["raw_bytes"]:
                raise AnalysisError(f"bad raw_bytes for {key}")
            manifest_key = (r["label"], r["layout"], r["item"])
            if manifest_key not in sizes_by_item:
                raise AnalysisError(f"missing stream_sizes row for {manifest_key}")
        for layout, items in layout_items.items():
            if args.allow_other_dataset:
                continue
            exp = EXPECTED_LAYOUT_ITEMS.get(layout)
            if exp is None or len(items) != exp:
                raise AnalysisError(f"layout {layout}: {len(items)} items, expected {exp} (fixed dataset; use --allow-other-dataset to override)")
        dataset_complete = all(layout in layout_items for layout in FMT_ORDER)
        if not args.allow_other_dataset and dataset_complete:
            total = sum(len(v) for v in layout_items.values())
            if total != EXPECTED_TOTAL_ITEMS:
                raise AnalysisError(f"dataset has {total} items, expected {EXPECTED_TOTAL_ITEMS}")

        plugin_order = []
        for r in verify_rows:
            if r["label"] not in plugin_order:
                plugin_order.append(r["label"])
        include_labels = [x.strip() for x in args.include_labels.split(",") if x.strip()]
        exclude_labels = [x.strip() for x in args.exclude_labels.split(",") if x.strip()]
        known_labels = set(plugin_order)
        unknown_labels = [x for x in include_labels + exclude_labels if x not in known_labels]
        if unknown_labels:
            raise AnalysisError("unknown label(s) in --include-labels/--exclude-labels: "
                                + ", ".join(unknown_labels) + "; available: " + ", ".join(plugin_order))
        include_set = set(include_labels)
        exclude_set = set(exclude_labels)
        selected_labels = [p for p in plugin_order
                           if (not include_set or p in include_set) and p not in exclude_set]
        if not selected_labels:
            raise AnalysisError("no plugin labels remain after --include-labels/--exclude-labels filtering")
        selected_set = set(selected_labels)
        env = load_env(result_dir / "env.txt")
        snap_before = load_snapshot(result_dir / "run_before.txt")
        snap_after = load_snapshot(result_dir / "run_after.txt")
        plugin_env = {}
        for k, v in env.items():
            if k.startswith("plugin.") and k.endswith(".label"):
                idx = k.split(".")[1]
                entry = {
                    "label": v,
                    "path": env.get(f"plugin.{idx}.path", ""),
                    "name": env.get(f"plugin.{idx}.name", ""),
                    "mask": env.get(f"plugin.{idx}.mask", ""),
                    "info": env.get(f"plugin.{idx}.info", ""),
                }
                plugin_env[v] = entry

        def upstream_for(layout):
            if args.upstream_label:
                return args.upstream_label
            return DEFAULT_UPSTREAM.get(layout, "")

        # Aggregate rows.
        all_summary_rows = []
        for layout in FMT_ORDER:
            if layout not in layout_items:
                continue
            labels = [p for p in plugin_order if (p, layout) in sample_keys]
            up = upstream_for(layout)
            labels.sort(key=lambda x: (0 if x == up else 1, plugin_order.index(x)))
            for op in ("encode", "decode"):
                for label in labels:
                    g = groups[(label, layout, op)]
                    ss = g["samples"]
                    mbps = [s["mbps"] for s in ss]
                    total_raw = sum(s["raw_bytes"] * s["passes"] for s in ss)
                    mean = st.mean(mbps)
                    cv = (st.stdev(mbps) / mean * 100.0) if len(mbps) > 1 and mean else 0.0
                    hw = [s for s in ss if s["hw_ok"] == 1]
                    ib = [s["instructions"] / (s["raw_bytes"] * s["passes"]) for s in hw]
                    cb = [s["cycles"] / (s["raw_bytes"] * s["passes"]) for s in hw]
                    sg = size_groups[(label, layout)]
                    bpp = (sg["stream_bytes"] * 8.0 / sg["pixels"]) if sg["pixels"] else None
                    row = {
                        "plugin": label,
                        "plugin_name": plugin_names.get(label, ""),
                        "layout": layout,
                        "op": op,
                        "items": g["items"],
                        "samples": len(ss),
                        "rounds": len(all_rounds),
                        "raw_bytes_per_pass": g["raw_bytes"],
                        "total_raw_bytes": total_raw,
                        "median_mbps": r6(st.median(mbps)),
                        "p10_mbps": r6(pct(mbps, 0.10)),
                        "p90_mbps": r6(pct(mbps, 0.90)),
                        "cv_pct": r6(cv),
                        "median_instr_per_byte": r6(st.median(ib)) if ib else None,
                        "median_cycles_per_byte": r6(st.median(cb)) if cb else None,
                        "hw_ok_samples": len(hw),
                        "hw_ok_ratio": r6(len(hw) / len(ss)) if ss else None,
                        "median_passes": r6(st.median([s["passes"] for s in ss])),
                        "stream_bytes": sg["stream_bytes"],
                        "bpp": r6(bpp),
                        "upstream_label": up,
                        "baseline": label == up,
                        "paired_rounds": 0,
                        "ratio_median": None,
                        "ratio_ci_low": None,
                        "ratio_ci_high": None,
                        "faster_rounds": None,
                    }
                    up_key = (up, layout, op)
                    if label == up:
                        row["paired_rounds"] = len(all_rounds)
                        row["ratio_median"] = 1.0
                        row["ratio_ci_low"] = 1.0
                        row["ratio_ci_high"] = 1.0
                    elif up_key in groups:
                        ug = groups[up_key]
                        common = sorted(set(g["rounds"]) & set(ug["rounds"]))
                        if common:
                            ratios = [g["rounds"][r] / ug["rounds"][r] for r in common]
                            lo, hi = boot_median_ci(ratios)
                            row["paired_rounds"] = len(common)
                            row["ratio_median"] = r6(st.median(ratios))
                            row["ratio_ci_low"] = r6(lo)
                            row["ratio_ci_high"] = r6(hi)
                            row["faster_rounds"] = sum(1 for x in ratios if x > 1.0)
                    all_summary_rows.append(row)
        # Filter only the output rows; statistics and upstream pairing above use all labels/data.
        summary_rows = [row for row in all_summary_rows if row["plugin"] in selected_set]

        # Plugins listed in the report.
        plugins = []
        for label in selected_labels:
            pe = plugin_env.get(label, {})
            plugins.append({
                "label": label,
                "plugin_name": plugin_names.get(label, pe.get("name", "")),
                "path": pe.get("path", ""),
                "mask": pe.get("mask", ""),
                "info": pe.get("info", ""),
            })

        # Dataset summary.
        dataset_layouts = {}
        for layout in FMT_ORDER:
            items = layout_items.get(layout, {})
            if not items:
                continue
            dataset_layouts[layout] = {
                "items": len(items),
                "raw_bytes": sum(v[0] for v in items.values()),
                "pixels": sum(v[1] * v[2] for v in items.values()),
            }
        dataset = {
            "items": sum(v["items"] for v in dataset_layouts.values()),
            "raw_bytes": sum(v["raw_bytes"] for v in dataset_layouts.values()),
            "expected_items": EXPECTED_TOTAL_ITEMS,
            "complete": dataset_complete,
            "layouts": dataset_layouts,
        }

        title = args.title.strip()
        if not title:
            title = f"qoi-next benchmark 第 {args.round} 轮实测报告" if args.round.strip() else "qoi-next benchmark 实测报告"

        prev_doc = None
        if args.prev_summary:
            pp = Path(args.prev_summary)
            if pp.is_dir():
                pp = pp / "summary.json"
            if not pp.is_file():
                raise AnalysisError(f"previous summary not found: {pp}")
            prev_doc = json.loads(pp.read_text(encoding="utf-8"))
            if not isinstance(prev_doc.get("rows"), list):
                raise AnalysisError(f"previous summary has no rows: {pp}")

        doc = {
            "schema": "qnb-summary-v1",
            "title": title,
            "round": args.round,
            "generated_at": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
            "result_dir": str(result_dir.resolve()),
            "upstream_label_override": args.upstream_label,
            "upstream_map": {layout: upstream_for(layout) for layout in dataset_layouts},
            "label_filter": {
                "include": include_labels,
                "exclude": exclude_labels,
                "selected": selected_labels,
            },
            "bootstrap": {
                "statistic": "median of paired mbps ratios",
                "seed": BOOT_SEED,
                "resamples": BOOT_RESAMPLES,
                "ci": BOOT_CI,
                "method": "percentile",
            },
            "verify": {"rows": len(verify_rows), "all_passed": True},
            "dataset": dataset,
            "environment": env,
            "plugins": plugins,
            "rows": summary_rows,
        }

        # summary.json
        (result_dir / "summary.json").write_text(
            json.dumps(doc, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

        # summary.csv
        csv_fields = [
            "plugin", "plugin_name", "layout", "op", "items", "samples", "rounds",
            "raw_bytes_per_pass", "total_raw_bytes", "median_mbps", "p10_mbps", "p90_mbps",
            "cv_pct", "median_instr_per_byte", "median_cycles_per_byte", "hw_ok_samples",
            "hw_ok_ratio", "median_passes", "stream_bytes", "bpp", "upstream_label",
            "baseline", "paired_rounds", "ratio_median", "ratio_ci_low", "ratio_ci_high",
            "faster_rounds",
        ]
        with open(result_dir / "summary.csv", "w", encoding="utf-8", newline="") as f:
            w = csv.DictWriter(f, fieldnames=csv_fields, extrasaction="ignore", lineterminator="\n")
            w.writeheader()
            for row in summary_rows:
                out = {}
                for k in csv_fields:
                    v = row.get(k)
                    if v is None:
                        out[k] = ""
                    elif isinstance(v, bool):
                        out[k] = "1" if v else "0"
                    else:
                        out[k] = v
                w.writerow(out)

        # Report (Chinese).
        notes = ""
        if args.notes_file:
            np = Path(args.notes_file)
            if not np.is_file():
                raise AnalysisError(f"notes file not found: {np}")
            notes = np.read_text(encoding="utf-8")

        rows_by_layout_op = {}
        for row in summary_rows:
            rows_by_layout_op.setdefault((row["layout"], row["op"]), []).append(row)
        # Keep excluded upstream rows available for prose medians, but never in output tables.
        row_index = {(row["plugin"], row["layout"], row["op"]): row for row in all_summary_rows}

        L = []
        L.append(f"# {title}")

        L.append("")
        L.append(f"- 生成时间（UTC）：{doc['generated_at']}")
        L.append(f"- 结果目录：`{result_dir.resolve()}`")
        L.append(f"- 轮次：{args.round.strip() or '—'}")
        L.append("")
        L.append("## 结论摘要")
        L.append("")
        any_ratio = False
        for layout in FMT_ORDER:
            if layout not in dataset_layouts:
                continue
            if not rows_by_layout_op.get((layout, "encode"), []) and not rows_by_layout_op.get((layout, "decode"), []):
                continue
            parts = []
            for op in ("encode", "decode"):
                for row in rows_by_layout_op.get((layout, op), []):
                    if row["baseline"]:
                        continue
                    if row["ratio_median"] is not None:
                        any_ratio = True
                        parts.append(
                            f"{row['plugin']} {op} {row['ratio_median']:.3f}×"
                            f"（95% CI {row['ratio_ci_low']:.3f}–{row['ratio_ci_high']:.3f}，"
                            f"{row['faster_rounds']}/{row['paired_rounds']} 轮更快）")
            if parts:
                L.append(f"- **{FMT_DISPLAY[layout]}**：" + "；".join(parts) + "。")
            else:
                L.append(f"- **{FMT_DISPLAY[layout]}**：无可用 upstream 配对结果。")
        if not any_ratio:
            L.append("")
            L.append("本次结果中未找到可与 upstream 配对的非基线插件结果（检查插件 label 与 `--upstream-label` / `upstream_*` 约定）。")
        if prev_doc is not None:
            L.append("")
            L.append("- 与上一轮对比：见下文「与上一轮对比」。")
        L.append("")
        L.append("## 环境与口径")
        L.append("")
        cpu_pinned = env.get("cpu_pinned", "6")
        seed_txt = env.get("seed", "—")
        target_txt = env.get("target_ms", "—")
        warm_txt = env.get("warmup_ms", "—")
        rounds_txt = env.get("rounds", str(len(all_rounds)))
        hw_requested = env.get("hw_requested", "—")
        hw_available = env.get("hw_available", "—")
        L.append(f"- 数据集：固定 29 项（RGB24 7、RGBA32 7、I420 8、YUVA420P 7，4 个 manifest）；"
                 f"本结果覆盖 {dataset['items']} 项，raw 共 {dataset['raw_bytes']} 字节。"
                 + ("覆盖全部 4 种布局。" if dataset_complete else "注意：本结果未覆盖全部 4 种布局。"))
        L.append("- 编译：gcc/g++ `-O2`（C99/C++14）；无 `-march=native`、无 SIMD 编译开关。")
        L.append("- 接口：插件 public 整图 API；encode/decode 在计时调用内自行分配输出，调用方以 `qnb_free` 释放；不测预分配模式。")
        L.append(f"- 计时：单线程；pin CPU {cpu_pinned}；同一进程内随机交错所有插件×布局×操作，每轮 Fisher–Yates 重排（seed={seed_txt}），按 round 配对；`CLOCK_MONOTONIC_RAW`；每个 job 先 warmup（{warm_txt} ms），每个 sample 至少完成 1 个完整 pass 直到 elapsed ≥ {target_txt} ms（rounds={rounds_txt}）。")
        L.append("- 吞吐：`MB/s = raw_bytes_per_pass × passes / elapsed`（10^6 字节/秒，按各布局全部 item 的 raw 字节计）；本报告的 median/p10/p90/CV% 均按 sample 的 MB/s 计算，CV% = 样本标准差/均值×100。")
        L.append(f"- 硬件计数：`perf_event_open`（PERF_TYPE_HARDWARE，instructions/cycles，exclude_kernel=1，exclude_hv=1）；hw_requested={hw_requested}，hw_available={hw_available}；仅 `hw_ok=1` 的 sample 计入 instr/B、cycles/B（分母为 raw_bytes × passes）。计数包含计时循环内输出 free 与计时调用，不含内核/虚拟化。")
        L.append("- 串行：`run_bench.sh` 用 `flock` 独占 `bin/qoi-next-research/build-bench-rounds/bench.lock` 后运行 driver，计时任务固定 CPU6。")
        env_bits = []
        for key, label in [("hostname", "hostname"), ("kernel", "kernel"), ("cpu_model", "CPU"),
                           ("nproc", "nproc"), ("driver_build_compiler", "driver compiler"),
                           ("driver_build_date", "driver build"), ("timestamp_utc", "driver time")]:
            if env.get(key):
                env_bits.append(f"{label}={env[key]}")
        if env_bits:
            L.append("- 环境：" + "；".join(env_bits) + "。")
        if include_labels or exclude_labels:
            L.append(f"- 输出插件行过滤：include={','.join(include_labels) or '全部'}；"
                     f"exclude={','.join(exclude_labels) or '无'}；selected={','.join(selected_labels)}。"
                     "校验、统计与 upstream 配对仍使用完整 verify/stream/raw 数据；被排除的 upstream 仍参与比值计算，但不出现在输出行中。")
        for tag, snap in (("运行前", snap_before), ("运行后", snap_after)):
            if snap:
                L.append(f"- {tag}快照：time_utc={snap.get('time_utc', '—')}，loadavg={snap.get('loadavg', '—')}（见对应快照文件）。")
        L.append("")
        if plugins:
            L.append("| 插件 label | 插件名 | mask | 说明 |")
            L.append("|---|---|---|---|")
            for p in plugins:
                L.append(f"| {md_cell(p['label'])} | {md_cell(p['plugin_name'])} | {md_cell(p['mask'] or '—')} | {md_cell(p['info'] or '—')} |")
            L.append("")
        L.append("## 验证结果")
        L.append("")
        L.append(f"- `verify.csv`：{len(verify_rows)} 行，全部通过（encode_ok=1、decode_ok=1、roundtrip_ok=1、status=ok）；每项均执行 encode → decode → 与 raw 字节 memcmp 回环。")
        L.append(f"- `stream_sizes.csv`：{len(sizes_by_item)} 行，逐 plugin×item 记录 raw/stream 字节与 bpp。")
        L.append("- driver 在计时前校验每个 raw 文件存在、大小匹配与 SHA-256。任何校验失败 driver 以非 0 退出；analyze 也会拒绝 verify.csv 中存在失败行的结果。")
        L.append("")
        L.append("| 布局 | items | raw bytes |")
        L.append("|---|---:|---:|")
        for layout in FMT_ORDER:
            ds = dataset_layouts.get(layout)
            if ds:
                L.append(f"| {FMT_DISPLAY[layout]} | {ds['items']} | {ds['raw_bytes']} |")
        L.append(f"| **合计** | **{dataset['items']}** | **{dataset['raw_bytes']}** |")
        L.append("")
        L.append("## 结果主表")
        L.append("")
        L.append("每个布局/操作列出全部插件。bpp 为该插件×布局的码流总字节×8 / 总像素数（bits per pixel）；相对 upstream 为同一 run 内按 round 配对的 MB/s 比值中位数，95% CI 为按 round 的 percentile bootstrap。")
        L.append("")
        for layout in FMT_ORDER:
            if layout not in dataset_layouts:
                continue
            for op in ("encode", "decode"):
                rows_here = rows_by_layout_op.get((layout, op), [])
                if not rows_here:
                    continue
                L.append(f"### {FMT_DISPLAY[layout]} — {op}")
                L.append("")
                L.append("| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |")
                L.append("|---|---:|---|---:|---:|---:|---:|---:|---:|")
                for row in rows_here:
                    if row["baseline"]:
                        rel, ci, faster = "基线", "—", "—"
                    elif row["ratio_median"] is not None:
                        rel = f"{row['ratio_median']:.3f}×"
                        ci = f"[{row['ratio_ci_low']:.3f}, {row['ratio_ci_high']:.3f}]"
                        faster = f"{row['faster_rounds']}/{row['paired_rounds']}"
                    else:
                        rel, ci, faster = "—", "—", "—"
                    L.append("| {} | {} | {} | {} | {} | {} | {} | {} | {} |".format(
                        md_cell(row["plugin"]), fnum(row["median_mbps"]), rel, ci, faster,
                        fnum(row["median_instr_per_byte"]), fnum(row["median_cycles_per_byte"]),
                        fnum(row["bpp"], 3), fnum(row["cv_pct"])))
                L.append("")
        L.append("### 码流大小（按布局汇总）")
        L.append("")
        L.append("| 布局 | 插件 | 项数 | raw bytes | stream bytes | bpp |")
        L.append("|---|---|---:|---:|---:|---:|")
        for layout in FMT_ORDER:
            if layout not in dataset_layouts:
                continue
            up = upstream_for(layout)
            labels = sorted([p for p in plugin_order if (p, layout) in size_keys and p in selected_set],
                            key=lambda x: (0 if x == up else 1, plugin_order.index(x)))
            for label in labels:
                sg = size_groups[(label, layout)]
                bpp = sg["stream_bytes"] * 8.0 / sg["pixels"] if sg["pixels"] else None
                L.append(f"| {FMT_DISPLAY[layout]} | {md_cell(label)} | {sg['items']} | {sg['raw_bytes']} | {sg['stream_bytes']} | {fnum(bpp, 3)} |")
        L.append("")
        L.append("## 与上游差距")
        L.append("")
        gap_any = False
        for layout in FMT_ORDER:
            if layout not in dataset_layouts:
                continue
            for op in ("encode", "decode"):
                for row in rows_by_layout_op.get((layout, op), []):
                    if row["baseline"]:
                        continue
                    up = row["upstream_label"]
                    if row["ratio_median"] is not None:
                        gap_any = True
                        up_row = row_index.get((up, layout, op))
                        up_txt = f"，upstream median {up_row['median_mbps']:.2f} MB/s" if up_row else ""
                        trend = "更快" if row["ratio_median"] > 1.0 else ("更慢" if row["ratio_median"] < 1.0 else "持平")
                        L.append(f"- {FMT_DISPLAY[layout]} {op}：{row['plugin']} 相对 {up} 中位倍率 "
                                 f"{row['ratio_median']:.3f}×（95% CI {row['ratio_ci_low']:.3f}–{row['ratio_ci_high']:.3f}；"
                                 f"{row['faster_rounds']}/{row['paired_rounds']} 轮中插件更快，整体{trend}）"
                                 f"；插件 median {row['median_mbps']:.2f} MB/s{up_txt}。")
                    else:
                        L.append(f"- {FMT_DISPLAY[layout]} {op}：{row['plugin']} 无法配对 upstream（结果中缺少 {up} 的对应布局/操作）。")
        if not gap_any and not any(r["ratio_median"] is not None and not r["baseline"] for r in summary_rows):
            L.append("（无可用配对的非基线插件结果。）")
        L.append("")
        L.append("## 与上一轮对比")
        L.append("")
        if prev_doc is not None:
            prev_rows = prev_doc.get("rows", [])
            prev_index = {(r.get("plugin"), r.get("layout"), r.get("op")): r for r in prev_rows if isinstance(r, dict)}
            prev_title = prev_doc.get("title", "")
            prev_round = prev_doc.get("round", "")
            L.append(f"上一轮：{prev_title or '—'}" + (f"（round {prev_round}）" if prev_round else "") + "。")
            L.append("")
            L.append("| 布局 | 操作 | 插件 | 上一轮 median MB/s | 本轮 median MB/s | 倍率 | 变化 |")
            L.append("|---|---|---|---:|---:|---:|---:|")
            matched = 0
            for row in summary_rows:
                prev = prev_index.get((row["plugin"], row["layout"], row["op"]))
                if not prev or prev.get("median_mbps") in (None, 0):
                    continue
                pm = float(prev["median_mbps"])
                cm = float(row["median_mbps"])
                ratio = cm / pm
                matched += 1
                L.append(f"| {FMT_DISPLAY[row['layout']]} | {row['op']} | {md_cell(row['plugin'])} | {pm:.2f} | {cm:.2f} | {ratio:.3f}× | {(ratio - 1.0) * 100.0:+.1f}% |")
            if matched == 0:
                L.append("（无可配对的上一轮记录。）")
        else:
            L.append("（未提供 `--prev-summary`；如需对比上一轮，传入上一轮结果目录的 `summary.json`。）")
        L.append("")
        L.append("## 备注")
        L.append("")
        L.append(notes.rstrip() if notes.strip() else "（无）")
        L.append("")

        report_path = Path(args.out_report) if args.out_report else (result_dir / "REPORT.md")
        report_path.parent.mkdir(parents=True, exist_ok=True)
        report_path.write_text("\n".join(L), encoding="utf-8")
        print(f"verify OK: rows={len(verify_rows)}; labels={len(selected_labels)}/{len(plugin_order)}; "
              f"summary rows={len(summary_rows)}; report={report_path}")
    except AnalysisError as e:
        print(f"error: {e}", file=sys.stderr)
        return 3
    return 0


if __name__ == "__main__":
    sys.exit(main())
