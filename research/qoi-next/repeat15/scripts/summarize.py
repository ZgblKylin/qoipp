#!/usr/bin/env python3
"""Summarize repeat15 scheme coverage and prototype roundtrip results."""
import ast, csv, json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
RES = ROOT / "research/qoi-next/repeat15/results"


def main():
    schemes = list(csv.DictReader((RES / "scheme_summary.csv").open()))
    proto = {r["id"]: r for r in csv.DictReader((RES / "proto_roundtrip.csv").open())}
    out = []
    for r in schemes:
        ident = r["id"]
        delta = int(r["delta_bytes"])
        p = proto[ident]
        s2a = float(r["s2a_saved_bytes"])
        s2b = float(r["s2b_saved_bytes"])
        s2b_lean = float(r["s2b_lean_bytes"])
        s2b_nohdr = float(r["s2b_nohdr_bytes"])
        s23 = float(r["s2b_s3_saved_bytes"])
        s3 = float(r["s3_saved_bytes"])
        s3_feasible = float(r["s3_saved_bits"]) - float(r["s3_ya_bits"])
        s3_feasible /= 8.0
        proto_save = int(p["saved_bytes"])
        row = dict(
            id=ident, width=int(r["width"]), height=int(r["height"]),
            bytes=int(r["bytes"]), qoy4_bytes=int(r["qoy4_bytes"]), delta_bytes=delta,
            repeat_upper_bytes=float(r["repeat_upper_bytes"]),
            s1_saved_bytes=0.0,
            s2a_saved_bytes=round(s2a, 3), s2a_coverage=round(s2a / delta, 4) if delta > 0 else "",
            s2b_model_saved_bytes=round(s2b, 3),
            s2b_model_coverage=round(s2b / delta, 4) if delta > 0 else "",
            s2b_model_share_of_repeat_upper=round(s2b / float(r["repeat_upper_bytes"]), 4) if float(r["repeat_upper_bytes"]) else "",
            s2b_lean_saved_bytes=round(s2b_lean, 3),
            s2b_lean_coverage=round(s2b_lean / delta, 4) if delta > 0 else "",
            s2b_lean_share_of_repeat_upper=round(s2b_lean / float(r["repeat_upper_bytes"]), 4) if float(r["repeat_upper_bytes"]) else "",
            s2b_nohdr_saved_bytes=round(s2b_nohdr, 3),
            s2b_proto_saved_bytes=proto_save,
            s2b_proto_coverage=round(proto_save / delta, 4) if delta > 0 else "",
            s2b_proto_residual_bytes=delta - proto_save if delta > 0 else "",
            s2b_proto_share_of_repeat_upper=round(proto_save / float(r["repeat_upper_bytes"]), 4) if float(r["repeat_upper_bytes"]) else "",
            s3_all_model_saved_bytes=round(s3, 3),
            s3_feasible_no_YA_saved_bytes=round(s3_feasible, 3),
            s2b_s3_all_model_saved_bytes=round(s23, 3),
            s2b_s3_all_model_coverage=round(s23 / delta, 4) if delta > 0 else "",
            s2b_s3_all_model_residual_bytes=delta - s23 if delta > 0 else "",
            s2b_plus_feasible_s3_saved_bytes=round(s2b + s3_feasible, 3),
            s2b_plus_feasible_s3_residual_bytes=delta - (s2b + s3_feasible) if delta > 0 else "",
            fixed_by_s2b_model=int(delta > 0 and s2b > delta),
            fixed_by_proto=int(delta > 0 and proto_save > delta),
            fixed_by_s2b_s3_all_model=int(delta > 0 and s23 > delta),
        )
        out.append(row)
    with open(RES / "coverage_summary.csv", "w", encoding="utf-8", newline="") as f:
        wr = csv.DictWriter(f, fieldnames=list(out[0].keys()))
        wr.writeheader()
        wr.writerows(out)

    yuva = [x for x in out if x["delta_bytes"] > 0]
    bear = next(x for x in out if x["id"] == "r13n00")
    # R3 subset breakdown for BearSheet
    bear_raw = next(r for r in schemes if r["id"] == "r13n00")
    bear_proto = proto["r13n00"]
    bear_used_bits = int(bear_proto["old_bits"]) - int(bear_proto["copied_bits"])
    bear_model_token_bits = bear_used_bits - float(bear_raw["s2b_saved_bits"])
    subsets = ast.literal_eval(bear_raw["s3_subset"])
    r3rows = []
    for k, v in sorted(subsets.items()):
        r3rows.append(dict(planes=k, rects=v["count"], saved_bits=v["saved"], saved_bytes=v["saved"] / 8))
    with open(RES / "r3_breakdown.csv", "w", newline="") as f:
        wr = csv.DictWriter(f, fieldnames=["planes", "rects", "saved_bits", "saved_bytes"])
        wr.writeheader()
        wr.writerows(r3rows)

    summary = dict(
        items_total=len(out),
        failure_items_delta_positive=len(yuva),
        failure_total_delta_bytes=sum(x["delta_bytes"] for x in yuva),
        failure_total_s2b_model_bytes=round(sum(x["s2b_model_saved_bytes"] for x in yuva), 3),
        failure_total_proto_bytes=sum(x["s2b_proto_saved_bytes"] for x in yuva),
        failure_fixed_by_s2b_model=sum(x["fixed_by_s2b_model"] for x in yuva),
        failure_fixed_by_proto=sum(x["fixed_by_proto"] for x in yuva),
        failure_fixed_by_s2b_s3_all_model=sum(x["fixed_by_s2b_s3_all_model"] for x in yuva),
        failure_ids_still_over_proto=[x["id"] for x in yuva if not x["fixed_by_proto"]],
        failure_ids_still_over_s2b_s3_all_model=[x["id"] for x in yuva if not x["fixed_by_s2b_s3_all_model"]],
        bear=bear,
        bear_ledger=dict(
            used_group_bits=bear_used_bits,
            model_token_bits=bear_model_token_bits,
            model_token_bits_per_region=round(bear_model_token_bits / int(bear_raw["s2b_used"]), 3),
            proto_table_bits=int(bear_proto["table_bits"]),
            proto_table_bits_per_region=round(int(bear_proto["table_bits"]) / int(bear_proto["regions"]), 3),
            proto_used_bits=bear_used_bits,
            required_savings_bits=int(bear["delta_bytes"]) * 8,
            model_shortfall_bits=int(bear["delta_bytes"]) * 8 - float(bear_raw["s2b_saved_bits"]),
            proto_shortfall_bits=int(bear["delta_bytes"]) * 8 - (int(bear_proto["old_bits"]) - int(bear_proto["new_payload_bits"]) - 0),
        ),
        r3_subsets=subsets,
        proto_roundtrip_all_16=int(len(proto) == 16 and all(int(v["roundtrip_ok"]) == 1 for v in proto.values())),
        notes="S2b model and S3 are structural estimates under stated experimental token costs; S2b proto is a verified QNRB experimental stream (new magic/table), not formal QNC2 syntax. No final performance claims.",
    )
    with open(RES / "summary.json", "w", encoding="utf-8") as f:
        json.dump(summary, f, indent=2, sort_keys=True)
    audit = json.loads((RES / "audit.json").read_text())
    audit["checks"]["proto_roundtrip_16"] = summary["proto_roundtrip_all_16"]
    audit["checks"]["proto_bear_saved_bytes"] = proto["r13n00"]["saved_bytes"]
    audit["checks"]["proto_table_bits_bear"] = proto["r13n00"]["table_bits"]
    audit["checks"]["proto_bear_new_bytes"] = proto["r13n00"]["new_bytes"]
    audit["checks"]["failure_fixed_by_s2b_model"] = summary["failure_fixed_by_s2b_model"]
    audit["checks"]["failure_fixed_by_proto"] = summary["failure_fixed_by_proto"]
    with open(RES / "audit.json", "w", encoding="utf-8") as f:
        json.dump(audit, f, indent=2, sort_keys=True)
    print(json.dumps(summary, indent=2, sort_keys=True))


if __name__ == "__main__":
    main()
