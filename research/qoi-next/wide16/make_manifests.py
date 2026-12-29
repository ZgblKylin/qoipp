#!/usr/bin/env python3
"""Build wide16 layout manifests from bin/data (read-only) and verify every raw file.

Writes:
  research/qoi-next/wide16/manifests/<layout>.tsv
  research/qoi-next/wide16/results/manifest_audit.csv
  research/qoi-next/wide16/results/manifest_summary.json
  research/qoi-next/wide16/results/perf14_overlap.json

Manifest TSV columns are perf14-compatible (id, layout, stratum, category, width,
height, raw_path, raw_bytes, raw_sha256) with extra trailing columns group/provenance.
All raw_path values are relative to the worktree root.
"""
import csv
import hashlib
import json
import sys
import time
from collections import Counter, defaultdict
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
W = ROOT / "research/qoi-next/wide16"
M = W / "manifests"
RES = W / "results"
DATA = ROOT / "bin/data"
PERF14_M = ROOT / "research/qoi-next/perf14/manifests"

LAYOUTS = ["i420", "rgb24", "rgba32", "yuva420p", "nv12", "nv12a"]
EXPECTED_COUNTS = {"i420": 400, "rgb24": 292, "rgba32": 157, "yuva420p": 157, "nv12": 118, "nv12a": 15}
EXPECTED_ITEMS = 474
EXPECTED_RAW_ROWS = 1204
EXPECTED_RAW_TOTAL_BYTES = 7044752082
EXPECTED_ALPHA = 65
MANIFEST_HEADER = ["id", "layout", "stratum", "category", "width", "height",
                   "raw_path", "raw_bytes", "raw_sha256", "group", "provenance"]
CSV_HEADER = ["item_id", "kind", "layout", "category", "group", "width", "height",
              "pixels", "bytes", "sha256", "path", "provenance", "original_path",
              "link", "duplicate_of", "notes"]
FULL_SETS = {"i420": "i420_full320", "yuva420p": "yuva_full119",
             "rgb24": "rgb_full59", "rgba32": "rgba_full148"}


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(4 * 1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def layout_bytes(layout, w, h):
    cw, ch = (w + 1) // 2, (h + 1) // 2
    if layout == "rgb24":
        return w * h * 3
    if layout == "rgba32":
        return w * h * 4
    if layout in ("i420", "nv12"):
        return w * h + 2 * cw * ch
    if layout in ("yuva420p", "nv12a"):
        return w * h + 2 * cw * ch + w * h
    if layout == "alpha":
        return w * h
    raise ValueError(layout)


def era_of(prov):
    if prov.startswith("round"):
        return prov.split("-", 1)[0]
    if prov.startswith("alpha9"):
        return "alpha9"
    return prov


def rows_tsv(path):
    with open(path, encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def breakdown(ids, wide_by_id):
    prov, era, cat = Counter(), Counter(), Counter()
    for i in ids:
        r = wide_by_id[i]
        prov[r["_provenance"]] += 1
        era[era_of(r["_provenance"])] += 1
        cat[r["_category"]] += 1
    return {
        "by_provenance": dict(sorted(prov.items())),
        "by_era": dict(sorted(era.items())),
        "by_category": dict(sorted(cat.items())),
    }


def main():
    t0 = time.time()
    M.mkdir(parents=True, exist_ok=True)
    RES.mkdir(parents=True, exist_ok=True)
    errors = []
    warnings = []
    csv_path = DATA / "manifest.csv"
    csv_sha = sha256_file(csv_path)
    with open(csv_path, encoding="utf-8-sig", newline="") as f:
        reader = csv.reader(f)
        header = next(reader)
        if header != CSV_HEADER:
            errors.append(f"manifest.csv header mismatch: {header}")
        raw_rows = []
        all_rows = []
        for rowno, row in enumerate(reader, start=2):
            if len(row) != len(CSV_HEADER):
                errors.append(f"manifest.csv row {rowno}: {len(row)} columns")
                continue
            r = dict(zip(CSV_HEADER, row))
            all_rows.append(r)
            if r["kind"] == "raw":
                raw_rows.append((rowno, r))
    counts = Counter(r["layout"] for _, r in raw_rows)
    layout_ok = {k: counts.get(k, 0) == EXPECTED_COUNTS[k] for k in LAYOUTS}
    for k, ok in layout_ok.items():
        if not ok:
            errors.append(f"layout count {k}: got {counts.get(k, 0)} expected {EXPECTED_COUNTS[k]}")
    if counts.get("alpha", 0) != EXPECTED_ALPHA:
        errors.append(f"alpha count got {counts.get('alpha', 0)} expected {EXPECTED_ALPHA}")
    other_layouts = sorted(set(counts) - set(LAYOUTS) - {"alpha"})
    if other_layouts:
        errors.append(f"unexpected layouts: {other_layouts}")
    if len(raw_rows) != EXPECTED_RAW_ROWS:
        errors.append(f"raw rows {len(raw_rows)} != {EXPECTED_RAW_ROWS}")
    raw_total_all = sum(int(r["bytes"]) for _, r in raw_rows)

    # Cross-layout item metadata consistency (also covers alpha rows).
    item_meta = {}
    meta_mismatches = []
    for rowno, r in raw_rows:
        meta = (r["width"], r["height"], r["category"], r["group"])
        iid = r["item_id"]
        if iid in item_meta and item_meta[iid][0] != meta:
            meta_mismatches.append({"row": rowno, "item": iid, "meta": meta,
                                    "previous": item_meta[iid][0]})
        else:
            item_meta.setdefault(iid, (meta, rowno))
    if meta_mismatches:
        errors.append(f"item metadata mismatches: {len(meta_mismatches)}")
    if len(item_meta) != EXPECTED_ITEMS:
        errors.append(f"unique items {len(item_meta)} != {EXPECTED_ITEMS}")

    seen_pair = {}
    pair_conflicts = []
    included = defaultdict(list)
    audit = []
    file_checks = {"missing": 0, "not_regular": 0, "symlink": 0, "size_mismatch": 0,
                   "formula_mismatch": 0, "sha_mismatch": 0, "path_rule": 0}
    total_included_bytes = 0
    total_included_rows = 0
    for rowno, r in raw_rows:
        layout = r["layout"]
        if layout not in LAYOUTS:
            continue
        iid = r["item_id"]
        key = (iid, layout)
        if key in seen_pair:
            pair_conflicts.append({"item": iid, "layout": layout, "rows": [seen_pair[key], rowno]})
        seen_pair[key] = rowno
        w, h, nbytes = int(r["width"]), int(r["height"]), int(r["pixels"])
        b = int(r["bytes"])
        expected_path = f"raw/{iid}/{layout}.raw"
        path_rule_ok = (r["path"] == expected_path)
        if not path_rule_ok:
            file_checks["path_rule"] += 1
        rel = "bin/data/" + r["path"]
        p = ROOT / rel
        exists = p.exists()
        is_file = p.is_file() if exists else False
        is_symlink = p.is_symlink() if exists else False
        if not exists:
            file_checks["missing"] += 1
        elif not is_file:
            file_checks["not_regular"] += 1
        if is_symlink:
            file_checks["symlink"] += 1
        actual_size = p.stat().st_size if is_file else -1
        size_ok = (actual_size == b)
        if not size_ok:
            file_checks["size_mismatch"] += 1
        # pixels column is width*height for every layout; bytes follows the layout formula.
        formula_ok = (layout_bytes(layout, w, h) == b) and (w * h == nbytes)
        if not formula_ok:
            file_checks["formula_mismatch"] += 1
        computed_sha = sha256_file(p) if is_file else ""
        sha_ok = (computed_sha == r["sha256"])
        if not sha_ok:
            file_checks["sha_mismatch"] += 1
        row = {
            "id": iid, "layout": layout, "category": r["category"], "group": r["group"],
            "width": w, "height": h, "raw_path": rel, "raw_bytes": b,
            "raw_sha256": r["sha256"], "_provenance": r["provenance"],
            "_category": r["category"], "_group": r["group"],
        }
        included[layout].append(row)
        total_included_rows += 1
        total_included_bytes += b
        audit.append({
            "layout": layout, "id": iid, "provenance": r["provenance"],
            "category": r["category"], "group": r["group"], "width": w, "height": h,
            "raw_bytes": b, "actual_bytes": actual_size,
            "manifest_sha256": r["sha256"], "computed_sha256": computed_sha,
            "path_ok": int(path_rule_ok), "size_ok": int(size_ok),
            "formula_ok": int(formula_ok), "sha_ok": int(sha_ok),
            "metadata_ok": int(not any(m["item"] == iid for m in meta_mismatches)),
        })
    if pair_conflicts:
        errors.append(f"duplicate (item,layout) conflicts: {len(pair_conflicts)}")
    for k, v in file_checks.items():
        if v:
            errors.append(f"raw file check {k}: {v}")

    # Duplicate content groups (documented: 7 i420/nv12 pairs for r9a13..r9a19).
    by_sha = defaultdict(list)
    for layout in LAYOUTS:
        for row in included[layout]:
            by_sha[row["raw_sha256"]].append({"id": row["id"], "layout": layout, "raw_bytes": row["raw_bytes"]})
    dup_groups = [{"sha256": sha, "files": v} for sha, v in sorted(by_sha.items()) if len(v) > 1]
    expected_dups = 7
    if len(dup_groups) != expected_dups:
        warnings.append(f"duplicate content groups {len(dup_groups)} != documented {expected_dups}")

    # Write layout manifests (sorted by id for determinism).
    layout_info = {}
    for layout in LAYOUTS:
        rows = sorted(included[layout], key=lambda r: r["id"])
        if len(rows) != EXPECTED_COUNTS[layout]:
            errors.append(f"{layout}: rows {len(rows)} != expected {EXPECTED_COUNTS[layout]}")
        out = M / f"{layout}.tsv"
        with open(out, "w", encoding="utf-8", newline="\n") as f:
            f.write("\t".join(MANIFEST_HEADER) + "\n")
            for r in rows:
                prov_clean = r["_provenance"].replace("\t", " ").replace("\n", " ")
                cat_clean = r["category"].replace("\t", " ").replace("\n", " ")
                grp_clean = r["group"].replace("\t", " ").replace("\n", " ")
                vals = [r["id"], layout, "prov/" + prov_clean, cat_clean, r["width"], r["height"],
                        r["raw_path"], r["raw_bytes"], r["raw_sha256"], grp_clean, prov_clean]
                if any("\t" in str(v) or "\n" in str(v) for v in vals):
                    raise RuntimeError("tab/newline in manifest value")
                f.write("\t".join(str(v) for v in vals) + "\n")
        prov_counts = Counter(r["_provenance"] for r in rows)
        cat_counts = Counter(r["category"] for r in rows)
        era_counts = Counter(era_of(r["_provenance"]) for r in rows)
        layout_info[layout] = {
            "manifest": str(out.relative_to(ROOT)).replace("\\", "/"),
            "items": len(rows),
            "raw_bytes_total": sum(r["raw_bytes"] for r in rows),
            "width_height_min_max": {
                "min_w": min(r["width"] for r in rows), "max_w": max(r["width"] for r in rows),
                "min_h": min(r["height"] for r in rows), "max_h": max(r["height"] for r in rows),
            },
            "by_provenance": dict(sorted(prov_counts.items())),
            "by_era": dict(sorted(era_counts.items())),
            "by_category": dict(sorted(cat_counts.items())),
            "sha256_of_manifest": sha256_file(out),
        }

    # perf14 fixed-set overlap/diff.
    wide_by_layout = {layout: {r["id"]: r for r in included[layout]} for layout in LAYOUTS}
    overlap = {"note": "wide = bin/data; fixed = research/qoi-next/perf14/manifests/*.tsv; all fixed items are checked by id and raw sha256 against bin/data.",
               "layouts": {}}
    for layout in LAYOUTS:
        if layout not in FULL_SETS:
            continue
        wmap = wide_by_layout[layout]
        fixed_sets = {}
        union_ids = set()
        union_names = []
        for p in sorted(PERF14_M.glob("*.tsv")):
            rs = rows_tsv(p)
            if not rs or rs[0]["layout"] != layout:
                continue
            ids = [r["id"] for r in rs]
            if len(ids) != len(set(ids)):
                errors.append(f"fixed manifest {p.name} duplicate ids")
            union_ids.update(ids)
            union_names.append(p.name)
            intersection = sorted(set(ids) & set(wmap))
            fixed_only = sorted(set(ids) - set(wmap))
            sha_mismatches = []
            bytes_mismatches = []
            for r in rs:
                wr = wmap.get(r["id"])
                if wr is None:
                    continue
                if r.get("raw_sha256", "") != wr["raw_sha256"]:
                    sha_mismatches.append({"id": r["id"], "fixed": r.get("raw_sha256", ""), "wide": wr["raw_sha256"]})
                if int(r.get("raw_bytes", "0")) != wr["raw_bytes"]:
                    bytes_mismatches.append({"id": r["id"], "fixed": r.get("raw_bytes", ""), "wide": wr["raw_bytes"]})
            fixed_sets[p.name] = {
                "items": len(ids), "intersection_items": len(intersection),
                "fixed_only_count": len(fixed_only), "fixed_only_ids": fixed_only,
                "wide_only_count": len(set(wmap) - set(ids)),
                "sha_mismatches": sha_mismatches, "bytes_mismatches": bytes_mismatches,
            }
            if sha_mismatches:
                errors.append(f"{layout} {p.name}: {len(sha_mismatches)} raw sha mismatches vs bin/data")
            if bytes_mismatches:
                errors.append(f"{layout} {p.name}: {len(bytes_mismatches)} raw size mismatches vs bin/data")
        full_name = FULL_SETS[layout] + ".tsv"
        full_ids = set()
        for r in rows_tsv(PERF14_M / full_name):
            full_ids.add(r["id"])
        wide_ids = set(wmap)
        wide_only_union = sorted(wide_ids - union_ids)
        wide_only_full = sorted(wide_ids - full_ids)
        overlap["layouts"][layout] = {
            "wide_items": len(wide_ids),
            "wide_raw_bytes": sum(r["raw_bytes"] for r in wmap.values()),
            "baseline_full_set": full_name,
            "baseline_full": {
                "fixed_items": len(full_ids),
                "intersection_items": len(full_ids & wide_ids),
                "fixed_only_ids": sorted(full_ids - wide_ids),
                "wide_only_count": len(wide_only_full),
                "wide_only_ids": wide_only_full,
                **breakdown(wide_only_full, wmap),
            },
            "union_of_all_fixed_sets": {
                "sets": sorted(union_names),
                "fixed_items": len(union_ids),
                "intersection_items": len(union_ids & wide_ids),
                "fixed_only_ids": sorted(union_ids - wide_ids),
                "wide_only_count": len(wide_only_union),
                "wide_only_ids": wide_only_union,
                **breakdown(wide_only_union, wmap),
            },
            "fixed_sets": fixed_sets,
            "all_fixed_items_present": all(v["fixed_only_count"] == 0 for v in fixed_sets.values()),
            "all_shared_raw_sha_match": all(not v["sha_mismatches"] for v in fixed_sets.values()),
        }

    # Write audit CSV.
    with open(RES / "manifest_audit.csv", "w", encoding="utf-8", newline="\n") as f:
        wr = csv.DictWriter(f, fieldnames=list(audit[0].keys()))
        wr.writeheader()
        wr.writerows(audit)
    (RES / "perf14_overlap.json").write_text(json.dumps(overlap, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")

    summary = {
        "generated_at_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "tool": "research/qoi-next/wide16/make_manifests.py",
        "source_manifest": "bin/data/manifest.csv",
        "source_manifest_sha256": csv_sha,
        "source_rows_total": len(all_rows),
        "source_raw_rows": len(raw_rows),
        "source_raw_total_bytes": raw_total_all,
        "included_layouts": LAYOUTS,
        "excluded_layouts": {"alpha": counts.get("alpha", 0)},
        "included_raw_rows": total_included_rows,
        "included_raw_total_bytes": total_included_bytes,
        "items": len(item_meta),
        "layout_info": layout_info,
        "checks": {
            "layout_counts_ok": layout_ok,
            "raw_files_examined": total_included_rows,
            "file_check_counts": file_checks,
            "metadata_mismatches": len(meta_mismatches),
            "duplicate_item_layout_conflicts": len(pair_conflicts),
            "duplicate_content_groups": len(dup_groups),
            "duplicate_content_groups_expected": expected_dups,
            "duplicate_content_groups_detail": dup_groups,
            "all_ok": len(errors) == 0,
        },
        "errors": errors,
        "warnings": warnings,
        "perf14_overlap_file": "research/qoi-next/wide16/results/perf14_overlap.json",
        "elapsed_s": round(time.time() - t0, 2),
    }
    (RES / "manifest_summary.json").write_text(json.dumps(summary, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print(json.dumps({
        "included_raw_rows": total_included_rows,
        "included_raw_total_bytes": total_included_bytes,
        "items": len(item_meta),
        "layouts": {k: v["items"] for k, v in layout_info.items()},
        "file_checks": file_checks,
        "duplicate_item_layout_conflicts": len(pair_conflicts),
        "duplicate_content_groups": len(dup_groups),
        "errors": errors,
        "warnings": warnings,
        "elapsed_s": summary["elapsed_s"],
    }, ensure_ascii=False, indent=1))
    for layout, ov in overlap["layouts"].items():
        b = ov["baseline_full"]
        u = ov["union_of_all_fixed_sets"]
        print(f"{layout}: wide {ov['wide_items']} vs {ov['baseline_full_set']} {b['fixed_items']} "
              f"(intersection {b['intersection_items']}, wide-only {b['wide_only_count']}, fixed-only {len(b['fixed_only_ids'])}); "
              f"union {u['fixed_items']} -> wide-only {u['wide_only_count']}, new_by_era {u['by_era']}")
    if errors:
        print("FAILED:", errors, file=sys.stderr)
        return 1
    print("OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
