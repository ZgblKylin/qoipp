#!/usr/bin/env python3
"""stream12: aggregate actual CSVs / unit results / reference checks into results/summary.json."""
import csv, json, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
RES = os.path.join(HERE, "results")

def read_csv(path):
    with open(path, newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))

def ints(rows, key):
    return [int(r[key]) for r in rows if r.get(key, "") != ""]

def summarize_actual(name, path):
    rows = read_csv(path)
    out = {"rows": len(rows), "raw_bytes_total": sum(ints(rows, "raw_bytes")),
           "ref_bytes_total": sum(ints(rows, "ref_bytes"))}
    bool_cols = ["enc_equal_staged", "enc_equal_replay", "dec_whole_patterns_ok", "dec_rowsink_patterns_ok",
                 "neg_crc_flips_ok", "neg_trailing_ok", "neg_truncated_ok", "neg_padding_ok",
                 "cap_whole_ok", "cap_row_ok", "cap_history_ok", "cap_scratch_ok"]
    for c in bool_cols:
        if c.startswith("enc_"):
            tested = rows
        elif c.startswith("dec_"):
            tested = [r for r in rows if r.get("decode_tested", "0") == "1"]
        elif c.startswith("cap_"):
            tested = [r for r in rows if r.get("neg_tested", "0") == "1"]
        else:
            tested = [r for r in rows if r.get("neg_tested", "0") == "1"]
        vals = [int(r[c]) for r in tested if r.get(c, "") != ""]
        out[c + "_tested_rows"] = len(vals)
        out[c + "_passed_rows"] = sum(1 for v in vals if v == 1)
    for c in ["enc_new_calls_staged", "enc_new_calls_replay", "dec_new_calls_max"]:
        vals = ints(rows, c)
        out[c + "_max"] = max(vals) if vals else None
        out[c + "_sum"] = sum(vals)
    out["external_reads_equal_raw_all"] = all(int(r["enc_external_reads"]) == int(r["raw_bytes"]) for r in rows)
    out["stage_bytes_peak_max"] = max(ints(rows, "stage_bytes_peak") or [0])
    out["stage_data_peak_max"] = max(ints(rows, "stage_data_peak") or [0])
    out["group_bytes_peak_max"] = max(ints(rows, "group_bytes_peak") or [0])
    out["held_peak_max"] = max(ints(rows, "held_peak") or [0])
    out["padding_eligible"] = sum(1 for r in rows if r.get("neg_padding_eligible") == "1")
    out["relabel_0d_rejected"] = sum(ints(rows, "relabel_0d_rejected"))
    out["relabel_0d_ok"] = sum(ints(rows, "relabel_0d_ok"))
    out["patterns_per_mode_max"] = max(ints(rows, "patterns_per_mode") or [0])
    out["crc_flips_tested_max"] = max(ints(rows, "crc_flips_tested") or [0])
    out["trailing_variants_max"] = max(ints(rows, "trailing_variants_tested") or [0])
    out["truncations_max"] = max(ints(rows, "truncations_tested") or [0])
    out["decode_tested_rows"] = sum(ints(rows, "decode_tested"))
    out["neg_tested_rows"] = sum(ints(rows, "neg_tested"))
    return out

def summarize_tally(path):
    if not os.path.exists(path):
        return None
    rows = read_csv(path)
    return {"checks": sum(int(r["checks"]) for r in rows), "failed": sum(int(r["failed"]) for r in rows),
            "categories": {r["category"]: {"checks": int(r["checks"]), "failed": int(r["failed"])} for r in rows}}

def main():
    out = {"task": "stream12 / task-68", "tree": "tree-12baf26830d48f66", "branch": "feat-qoi-next"}
    for name in ["actual_yuva", "actual_i420", "actual_i420_encode_all", "actual_i420_single", "actual_i420_full", "actual_yuva_0d"]:
        p = os.path.join(RES, name + ".csv")
        if os.path.exists(p):
            out[name] = summarize_actual(name, p)
            out[name]["tally"] = summarize_tally(p + ".summary.csv")
    up = os.path.join(RES, "unit_results.csv")
    if os.path.exists(up):
        out["unit"] = summarize_tally(up)
    rp = os.path.join(RES, "ref_generation_summary.json")
    if os.path.exists(rp):
        with open(rp) as f: out["reference_generation"] = json.load(f)
    wp = os.path.join(RES, "workspace.csv")
    if os.path.exists(wp):
        out["workspace_csv_rows"] = len(read_csv(wp))
    with open(os.path.join(RES, "summary.json"), "w") as f:
        json.dump(out, f, indent=2)
    print(json.dumps(out, indent=2))

if __name__ == "__main__":
    main()
