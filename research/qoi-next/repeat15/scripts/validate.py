#!/usr/bin/env python3
"""Validate repeat15 result invariants and record artifact hashes."""
import csv, hashlib, json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
RES = ROOT / "research/qoi-next/repeat15/results"
REP = ROOT / "research/qoi-next/repeat15"


def main():
    checks = []
    def check(name, cond):
        checks.append(dict(name=name, ok=bool(cond)))
        if not cond:
            raise SystemExit("validation failed: " + name)

    schemes = list(csv.DictReader((RES / "scheme_summary.csv").open()))
    coverage = list(csv.DictReader((RES / "coverage_summary.csv").open()))
    proto = list(csv.DictReader((RES / "proto_roundtrip.csv").open()))
    check("scheme_rows_16", len(schemes) == 16)
    check("coverage_rows_16", len(coverage) == 16)
    check("proto_rows_16", len(proto) == 16)
    check("proto_roundtrip_all", all(int(r["roundtrip_ok"]) == 1 for r in proto))
    check("proto_size_identity", all(int(r["old_bytes"]) == int(r["new_bytes"]) + int(r["saved_bytes"]) for r in proto))
    for r in proto:
        check("proto_payload_identity_" + r["id"],
              int(r["new_payload_bits"]) == int(r["table_bits"]) + int(r["copied_bits"]))
    bear_s = next(r for r in schemes if r["id"] == "r13n00")
    bear_c = next(r for r in coverage if r["id"] == "r13n00")
    bear_p = next(r for r in proto if r["id"] == "r13n00")
    check("bear_delta", int(bear_s["delta_bytes"]) == 33103)
    check("bear_zero_over256", sum(int(r["zero_over256"]) for r in schemes) == 0)
    check("max_bpr_155", max(int(r["max_bpr"]) for r in schemes) == 155)
    check("max_zero_count_67", max(int(r["zero_max_count"]) for r in schemes) == 67)
    check("bear_s2a", abs(float(bear_s["s2a_saved_bytes"]) - 7934.5) < 1e-9)
    check("bear_s2b_model", abs(float(bear_s["s2b_saved_bytes"]) - 32442.625) < 1e-9)
    check("bear_s2b_lean", abs(float(bear_s["s2b_lean_bytes"]) - 33060.125) < 1e-9)
    check("bear_s2b_s3_model", abs(float(bear_s["s2b_s3_saved_bytes"]) - 33932.25) < 1e-9)
    check("bear_s3_all", abs(float(bear_s["s3_saved_bytes"]) - 1489.625) < 1e-9)
    check("bear_repeat_upper", abs(float(bear_s["repeat_upper_bytes"]) - 38564.875) < 1e-9)
    check("bear_required_share", abs(33103 / 38564.875 - 0.8583717696) < 1e-9)
    check("bear_model_share_below_required", float(bear_s["s2b_saved_bits"]) / (38564.875 * 8) < 33103 / 38564.875)
    check("bear_proto_saved", int(bear_p["saved_bytes"]) == 30804)
    check("bear_proto_new", int(bear_p["new_bytes"]) == 231257)
    check("bear_proto_table", int(bear_p["table_bits"]) == 56750)
    check("bear_proto_regions", int(bear_p["regions"]) == 2386)
    check("failure_fixed_proto_9", sum(int(r["fixed_by_proto"]) for r in coverage if int(r["delta_bytes"]) > 0) == 9)
    check("failure_fixed_model_9", sum(int(r["fixed_by_s2b_model"]) for r in coverage if int(r["delta_bytes"]) > 0) == 9)
    check("failure_fixed_model_s3_10", sum(int(r["fixed_by_s2b_s3_all_model"]) for r in coverage if int(r["delta_bytes"]) > 0) == 10)
    still = sorted(r["id"] for r in coverage if int(r["delta_bytes"]) > 0 and not int(r["fixed_by_proto"]))
    check("still_over_proto", still == ["r10a37", "r10a41", "r10a44", "r10a52", "r13n00", "real_icon_family"])
    still2 = sorted(r["id"] for r in coverage if int(r["delta_bytes"]) > 0 and not int(r["fixed_by_s2b_s3_all_model"]))
    check("still_over_model_s3", still2 == ["r10a37", "r10a41", "r10a44", "r10a52", "real_icon_family"])
    # artifact hashes
    files = sorted(list((REP / "scripts").glob("*.py"))
                   + [p for p in (REP / "results").glob("*") if p.name != "validation.json"]
                   + [REP / "REPORT.md"])
    artifacts = {}
    for p in files:
        h = hashlib.sha256(p.read_bytes()).hexdigest()
        artifacts[str(p.relative_to(REP)).replace("\\", "/")] = dict(bytes=p.stat().st_size, sha256=h)
    out = dict(passed=True, checks=checks, artifacts=artifacts)
    (RES / "validation.json").write_text(json.dumps(out, indent=2, sort_keys=True))
    print("validated", len(checks), "checks;", len(artifacts), "artifacts")


if __name__ == "__main__":
    main()
