#!/usr/bin/env python3
import json, sys
from pathlib import Path
RES = Path(__file__).resolve().parent / "results"
kind = sys.argv[1]
tag = sys.argv[2] if len(sys.argv) > 2 else ""
if kind == "verify":
    r = json.load(open(RES / f"verify_{tag}.json"))
    print("failures", r["failures"])
    for k, v in r["labels"].items(): print(k, v["total_stream_bytes"])
    for k in ["ex15", "ex15_nosplit", "ex15_norow", "ex15_nolong", "ex15_plain"]:
        if k not in r["comparisons"]: continue
        v = r["comparisons"][k]
        print(k, "vsQOY delta", v["vs_qoy3_total_delta"], "wins", v["vs_qoy3_strict_smaller"],
              "not_smaller", [(x["item"], x["delta"]) for x in v["vs_qoy3_not_smaller"]],
              "vsQNC delta", v["vs_qn_combined_total_delta"])
elif kind == "counts":
    r = json.load(open(RES / "mode_counts.json"))
    c = r["counters"]
    print("stream", r["stream_bytes"], "raw", r["raw_bytes"])
    keys = ["enc_blocks_left", "enc_blocks_up", "enc_zero_full_blocks", "enc_long_zero_runs",
            "enc_short_zero_nibs", "enc_row_copy", "enc_row_const", "enc_row_normal",
            "enc_kind_zero", "enc_kind_fixed", "enc_kind_split", "enc_sparse_k0_blocks",
            "enc_escape2_blocks", "enc_escape3_blocks", "enc_escape4", "enc_escape5", "enc_escape6",
            "enc_up_long_zero_runs", "enc_up_zero_full_blocks", "enc_outlier_modes",
            "dec_fixed_blocks", "dec_split_blocks", "dec_zero_tag_blocks", "dec_longrun_zero_blocks"]
    for k in keys:
        if k in c: print(k, c[k])
    for k in ["enc_w1","enc_w2","enc_w3","enc_w4","enc_w5","enc_w6","enc_w7","enc_w8"]:
        print(k, c.get(k, 0))
