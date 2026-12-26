#!/usr/bin/env python3
"""Aggregate YUV8 main/round8 verification, benchmark and validation results."""
import csv
import hashlib
import json
import shutil
import statistics
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
B = ROOT / "bin/qoi-next-research/build-yuv8"
R = ROOT / "research/qoi-next"
OUT = R / "yuv8/results"
OUT.mkdir(parents=True, exist_ok=True)


def read_csv(path):
    with open(path, newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


def write_csv(path, rows, fields=None):
    if fields is None:
        fields = list(rows[0].keys()) if rows else []
    with open(path, "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        w.writerows(rows)


def totals(rows, ref_key, enc_key):
    ref = sum(int(r[ref_key]) for r in rows)
    enc = sum(int(r[enc_key]) for r in rows)
    return {
        "items": len(rows),
        "ref_qoy": ref,
        "encoded_bytes": enc,
        "delta_bytes": enc - ref,
        "saving_bytes": ref - enc,
        "ratio": enc / ref,
        "saving_pct": (ref - enc) / ref * 100.0,
    }


def pct(x):
    return round(x, 6)


# ----------------------------- main 175 -----------------------------
main = read_csv(B / "results/verify.csv")
i420 = read_csv(ROOT / "bin/qoi-next-research/review-rate7/i420.csv")
assert len(main) == 175, len(main)
assert len(i420) == 175, len(i420)
up_map = {r["id"]: r for r in i420}
for r in main:
    src = up_map[r["id"]]
    assert int(r["up_expected_bytes"]) == int(src["up"])
    assert int(r["ref_qoy"]) == int(src["ref"])
    assert r["roundtrip_exact"] == "1" and r["byte_match"] == "1" and r["bits_match"] == "1"
    assert r["oracle_columns_match"] == "1" and r["single_pass_ok"] == "1"

main_checks = {
    "cases": len(main),
    "roundtrip_exact": sum(r["roundtrip_exact"] == "1" for r in main),
    "decoded_len": sum(int(r["decoded_bytes"]) == int(r["raw_bytes"]) for r in main),
    "byte_parity_up": sum(r["byte_match"] == "1" for r in main),
    "bits_parity_oracle": sum(r["bits_match"] == "1" for r in main),
    "oracle_all_columns": sum(r["oracle_columns_match"] == "1" for r in main),
    "single_pass": sum(r["single_pass_ok"] == "1" for r in main),
}
assert all(v == 175 for v in main_checks.values()), main_checks

MAIN_GROUP_ORDER = ["auto", "win", "hscreen", "game", "hgame", "photo", "hphoto", "hwin"]
main_groups = []
for g in MAIN_GROUP_ORDER:
    rows = [r for r in main if r["group"] == g]
    t = totals(rows, "ref_qoy", "encoded_bytes")
    t["group"] = g
    t["wins"] = sum(r["strictly_smaller"] == "1" for r in rows)
    t["saving_pct"] = round(t["saving_pct"], 6)
    t["ratio"] = round(t["ratio"], 8)
    main_groups.append(t)
write_csv(OUT / "main_groups.csv", main_groups,
          ["group", "items", "wins", "ref_qoy", "encoded_bytes", "delta_bytes", "saving_bytes", "saving_pct", "ratio"])

main_rounds = []
for rd in ["round6", "round7"]:
    rows = [r for r in main if r["round"] == rd]
    t = totals(rows, "ref_qoy", "encoded_bytes")
    t["round"] = rd
    t["wins"] = sum(r["strictly_smaller"] == "1" for r in rows)
    t["saving_pct"] = round(t["saving_pct"], 6)
    t["ratio"] = round(t["ratio"], 8)
    main_rounds.append(t)
write_csv(OUT / "main_rounds.csv", main_rounds,
          ["round", "items", "wins", "ref_qoy", "encoded_bytes", "delta_bytes", "saving_bytes", "saving_pct", "ratio"])

losers = [r for r in main if r["strictly_smaller"] != "1"]
losers_out = []
for r in sorted(losers, key=lambda x: int(x["encoded_bytes"]) - int(x["ref_qoy"])):
    ref = int(r["ref_qoy"])
    enc = int(r["encoded_bytes"])
    losers_out.append({
        "id": r["id"], "group": r["group"], "ref_qoy": ref, "encoded_bytes": enc,
        "delta_bytes": enc - ref, "ratio": round(enc / ref, 8),
        "saving_pct": round((ref - enc) / ref * 100.0, 6),
    })
write_csv(OUT / "main_losers.csv", losers_out,
          ["id", "group", "ref_qoy", "encoded_bytes", "delta_bytes", "ratio", "saving_pct"])
assert {r["id"] for r in losers} == {"win07", "win08", "win09", "win10", "win12", "hphoto01"}

main_tot = totals(main, "ref_qoy", "encoded_bytes")
wins_rows = [r for r in main if r["strictly_smaller"] == "1"]
margin_rows = []
for r in main:
    ref = int(r["ref_qoy"]); enc = int(r["encoded_bytes"])
    margin_rows.append((ref - enc, (ref - enc) / ref * 100.0, r["id"]))
min_win = min([m for m in margin_rows if m[0] > 0], key=lambda x: x[0])
min_win_pct = min([m for m in margin_rows if m[0] > 0], key=lambda x: x[1])
max_save = max(margin_rows, key=lambda x: x[1])
closest_loss = min([m for m in margin_rows if m[0] <= 0], key=lambda x: x[1])
main_margin = {
    "min_winner_saving_bytes": {"id": min_win[2], "saving_bytes": min_win[0], "saving_pct": round(min_win[1], 6)},
    "min_winner_saving_pct": {"id": min_win_pct[2], "saving_bytes": min_win_pct[0], "saving_pct": round(min_win_pct[1], 6)},
    "max_winner_saving_pct": {"id": max_save[2], "saving_bytes": max_save[0], "saving_pct": round(max_save[1], 6)},
    "closest_loser": {"id": closest_loss[2], "delta_bytes": -closest_loss[0], "saving_pct": round(closest_loss[1], 6)},
}

mode_fields = ["full_blocks", "left_blocks", "up_blocks", "zero_run_blocks", "run_short_tags",
               "run_long_tokens", "run_tokens_256", "run_segments", "max_run_blocks", "tail_blocks",
               "tail_raw_bytes", "up_ties_left", "left_fixed_total", "left_rice_total",
               "up_fixed_total", "up_rice_total"]
main_modes = {k: sum(int(r[k]) for r in main) for k in mode_fields}
main_modes["max_run_blocks"] = max(int(r["max_run_blocks"]) for r in main)
mode_rows = read_csv(B / "results/mode_stats.csv")
mode_out = []
for side in ("left", "up"):
    fixed = [sum(int(r[f"{side}_fixed_tag{i}"]) for r in mode_rows) for i in range(8)]
    rice = [sum(int(r[f"{side}_rice_k{k}"]) for r in mode_rows) for k in range(7)]
    total = sum(fixed) + sum(rice)
    for i, c in enumerate(fixed):
        mode_out.append({"side": side, "kind": "fixed", "index": i, "param": [0, 2, 3, 4, 5, 6, 7, 8][i],
                         "count": c, "share": round(c / total, 8) if total else 0.0})
    for k, c in enumerate(rice):
        mode_out.append({"side": side, "kind": "rice", "index": 8 + k, "param": k,
                         "count": c, "share": round(c / total, 8) if total else 0.0})
write_csv(OUT / "main_mode_summary.csv", mode_out, ["side", "kind", "index", "param", "count", "share"])

# ----------------------------- benchmark summary -----------------------------
bench = read_csv(B / "results/bench.csv")
assert len(bench) == 175
raw_total = sum(int(r["raw_bytes"]) for r in bench)
enc_sum = sum(int(r["encode_ns_min"]) for r in bench)
dec_sum = sum(int(r["decode_ns_min"]) for r in bench)
assert all(r["roundtrip"] == "1" for r in bench)
bench_summary = {
    "items": len(bench), "reps": int(bench[0]["reps"]), "raw_bytes": raw_total,
    "encode_ns_sum": enc_sum, "decode_ns_sum": dec_sum,
    "encode_MBps": raw_total * 1e3 / enc_sum, "decode_MBps": raw_total * 1e3 / dec_sum,
    "encode_median_MBps": statistics.median(float(r["encode_MBps"]) for r in bench),
    "decode_median_MBps": statistics.median(float(r["decode_MBps"]) for r in bench),
    "note": "scalar g++ -O2; taskset -c 2; min of 2 measured reps after one warm-up; includes harness allocations and memory copies",
}
with open(OUT / "bench_summary.json", "w", encoding="utf-8") as f:
    json.dump(bench_summary, f, ensure_ascii=False, indent=2)
with open(OUT / "bench_summary.csv", "w", newline="", encoding="utf-8") as f:
    w = csv.DictWriter(f, fieldnames=list(bench_summary.keys()))
    w.writeheader(); w.writerow(bench_summary)

# ----------------------------- validation summaries -----------------------------
boundary = read_csv(B / "results/boundary_summary.csv")
errors = read_csv(B / "results/errors_summary.csv")
trace = read_csv(B / "results/trace.csv")
trace_ok = sum(r["single_pass_ok"] == "1" for r in trace)
assert trace_ok == 175
validation_summary = {
    "boundary": {"checks": sum(int(r["checks"]) for r in boundary), "passed": sum(int(r["passed"]) for r in boundary),
                 "suites": {r["suite"]: {"checks": int(r["checks"]), "passed": int(r["passed"])} for r in boundary}},
    "errors": {"cases": sum(int(r["cases"]) for r in errors), "passed": sum(int(r["passed"]) for r in errors),
               "by_scope_test": {r["scope"] + "/" + r["test"]: {"cases": int(r["cases"]), "passed": int(r["passed"])} for r in errors}},
    "trace": {"cases": len(trace), "single_pass_ok": trace_ok,
              "all_rows_read_equals_encoded": sum(r["rows_read"] == r["rows_encoded"] for r in trace),
              "all_bytes_read_once": sum(r["bytes_read"] == r["raw_bytes"] for r in trace),
              "all_header_first_tail_last": sum(r["header_first"] == "1" and r["tail_after_rows"] == "1" for r in trace)},
}
with open(OUT / "validation_summary.json", "w", encoding="utf-8") as f:
    json.dump(validation_summary, f, ensure_ascii=False, indent=2)
for fn in ["boundary_summary.csv", "errors_summary.csv"]:
    shutil.copyfile(B / "results" / fn, OUT / fn)

# ----------------------------- round8 holdout -----------------------------
r8 = read_csv(OUT / "round8_holdout.csv")
items = read_csv(R / "round8-holdout/results/dataset_items.csv")
base = read_csv(R / "round8-holdout/results/upstream_baseline.csv")
qoy = {r["id"]: int(r["bytes"]) for r in base if r["layout"] == "i420"}
assert len(r8) == 59 == len(items) == len(qoy)
for r in r8:
    assert int(r["qoy_ref"]) == qoy[r["id"]]
    assert r["roundtrip_exact"] == "1" and r["bits_match"] == "1" and r["single_pass_ok"] == "1" and r["decode_stats_match"] == "1"

r8_checks = {
    "cases": len(r8), "roundtrip_exact": sum(r["roundtrip_exact"] == "1" for r in r8),
    "bits_parity_oracle": sum(r["bits_match"] == "1" for r in r8),
    "single_pass": sum(r["single_pass_ok"] == "1" for r in r8),
    "decode_stats": sum(r["decode_stats_match"] == "1" for r in r8),
}
assert all(v == 59 for v in r8_checks.values()), r8_checks
r8_tot = totals(r8, "qoy_ref", "encoded_bytes")
r8_tot["wins"] = sum(r["strictly_smaller"] == "1" for r in r8)

r8_categories = []
for cat in ["window", "screen", "game", "photo"]:
    rows = [r for r in r8 if r["category"] == cat]
    t = totals(rows, "qoy_ref", "encoded_bytes")
    t["category"] = cat; t["wins"] = sum(r["strictly_smaller"] == "1" for r in rows)
    t["saving_pct"] = round(t["saving_pct"], 6); t["ratio"] = round(t["ratio"], 8)
    r8_categories.append(t)
write_csv(OUT / "round8_categories.csv", r8_categories,
          ["category", "items", "wins", "ref_qoy", "encoded_bytes", "delta_bytes", "saving_bytes", "saving_pct", "ratio"])

r8_groups = []
for g in sorted({r["group"] for r in r8}):
    rows = [r for r in r8 if r["group"] == g]
    t = totals(rows, "qoy_ref", "encoded_bytes")
    t["group"] = g; t["category"] = rows[0]["category"]
    t["wins"] = sum(r["strictly_smaller"] == "1" for r in rows)
    t["saving_pct"] = round(t["saving_pct"], 6); t["ratio"] = round(t["ratio"], 8)
    r8_groups.append(t)
write_csv(OUT / "round8_groups.csv", r8_groups,
          ["group", "category", "items", "wins", "ref_qoy", "encoded_bytes", "delta_bytes", "saving_bytes", "saving_pct", "ratio"])

r8_margins = []
for r in r8:
    ref = int(r["qoy_ref"]); enc = int(r["encoded_bytes"])
    r8_margins.append((ref - enc, (ref - enc) / ref * 100.0, r["id"]))
r8_min = min(r8_margins, key=lambda x: x[1])
r8_max = max(r8_margins, key=lambda x: x[1])
r8_margin = {
    "min_saving": {"id": r8_min[2], "saving_bytes": r8_min[0], "saving_pct": round(r8_min[1], 6)},
    "max_saving": {"id": r8_max[2], "saving_bytes": r8_max[0], "saving_pct": round(r8_max[1], 6)},
}

# Raw SHA-256 check against dataset_items.csv.
raw_files = {p.name[:-len("_i420.raw")]: p for p in (B.parent / "data/round8/raw").rglob("*_i420.raw")}
sha_rows = []
for it in items:
    p = raw_files[it["id"]]
    h = hashlib.sha256(p.read_bytes()).hexdigest()
    ok = (h == it["i420_sha256"] and p.stat().st_size == int(it["i420_bytes"]))
    sha_rows.append({"id": it["id"], "raw_bytes": p.stat().st_size, "sha_match": int(ok),
                     "expected_sha256": it["i420_sha256"], "actual_sha256": h})
write_csv(OUT / "round8_raw_sha_check.csv", sha_rows,
          ["id", "raw_bytes", "sha_match", "expected_sha256", "actual_sha256"])
assert all(r["sha_match"] == 1 for r in sha_rows)

round8_summary = {
    "checks": r8_checks,
    "totals": {"raw_bytes": sum(int(r["raw_bytes"]) for r in r8), **{k: (round(v, 8) if isinstance(v, float) else v) for k, v in r8_tot.items()}},
    "categories": r8_categories,
    "groups": r8_groups,
    "margin": r8_margin,
    "raw_sha256_match": len(sha_rows),
}
with open(OUT / "round8_summary.json", "w", encoding="utf-8") as f:
    json.dump(round8_summary, f, ensure_ascii=False, indent=2)

# ----------------------------- combined main summary -----------------------------
main_summary = {
    "format": "YUV8 I420 research codec (scalar, single-pass)",
    "checks": main_checks,
    "totals": {"raw_bytes": sum(int(r["raw_bytes"]) for r in main), "wins": len(wins_rows),
               **{k: (round(v, 8) if isinstance(v, float) else v) for k, v in main_tot.items()}},
    "groups": main_groups,
    "rounds": main_rounds,
    "losers": losers_out,
    "margin": main_margin,
    "modes": main_modes,
    "bench": bench_summary,
    "validation": validation_summary,
}
with open(OUT / "main_summary.json", "w", encoding="utf-8") as f:
    json.dump(main_summary, f, ensure_ascii=False, indent=2)

print("main:", json.dumps({"checks": main_checks, "totals": main_tot, "losers": [r["id"] for r in losers_out]}, ensure_ascii=False))
print("groups:", json.dumps(main_groups, ensure_ascii=False))
print("rounds:", json.dumps(main_rounds, ensure_ascii=False))
print("modes:", json.dumps(main_modes, ensure_ascii=False))
print("bench:", json.dumps(bench_summary, ensure_ascii=False))
print("validation:", json.dumps({"boundary": [validation_summary["boundary"]["checks"], validation_summary["boundary"]["passed"]], "errors": [validation_summary["errors"]["cases"], validation_summary["errors"]["passed"]], "trace": trace_ok}, ensure_ascii=False))
print("round8:", json.dumps({"checks": r8_checks, "totals": r8_tot, "categories": r8_categories, "margin": r8_margin}, ensure_ascii=False))
print("round8 groups:", json.dumps(r8_groups, ensure_ascii=False))
