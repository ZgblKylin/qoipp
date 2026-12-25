#!/usr/bin/env python3
"""Cross-check lean-tiers stream sizes and tag counts against E2b statistics,
and quantify (model only) what removing tier 6/5/3 costs on alpha and other E2b rows."""
import csv
import glob
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
RESULTS = os.path.join(HERE, "results")
E2B = os.path.join(HERE, "..", "analysis", "results", "e2b_tier_width.csv")
POLICIES = [("2_4", 0x05), ("2_3_4", 0x07), ("2_4_5", 0x0D), ("2_3_4_5", 0x0F), ("full", 0x1F)]
SCENARIO_TO_E2B = {
    "photo/nv12": "gen/yuv420/photo",
    "photo/i420": "gen/yuv420/photo",
    "ui/nv12": "gen/yuv420/ui",
    "gradient/nv12": "gen/yuv420/gradient",
    "noise/nv12": "gen/yuv420/noise",
    "real/win_img28/nv12": "real/win_img28/i420",
    "real/win_img28/i420": "real/win_img28/i420",
}


def expected_for_mask(row, mask):
    nb = [int(row[f"needed_bits_{k}_blocks"]) for k in range(9)]
    full = int(row["full_blocks"])
    run = nb[0]
    t2 = nb[1] + nb[2]
    counts = {3: 0, 4: 0, 5: 0, 6: 0}
    raw = nb[7] + nb[8]
    for k in range(3, 7):
        cnt = nb[k]
        dest = None
        for b in range(k, 7):
            if mask & (1 << (b - 2)):
                dest = b
                break
        if dest is None:
            raw += cnt
        else:
            counts[dest] += cnt
    # Short tails are raw samples without a tag and are part of the payload.
    payload = run + t2 * 5 + sum(counts[b] * (1 + 2 * b) for b in counts) + raw * 17 + int(row["tail_samples"])
    total = run + t2 + sum(counts.values()) + raw
    assert total == full, (total, full)
    return {"payload_bytes": payload, "stream_bytes": payload + 32, "run": run, "t2": t2,
            "t3": counts[3], "t4": counts[4], "t5": counts[5], "t6": counts[6], "raw": raw,
            "full_blocks": full}


def main():
    with open(E2B, "r", encoding="utf-8", newline="") as fh:
        rows = [r for r in csv.DictReader(fh) if r["component"] == "ALL"]
    by_id = {r["id"]: r for r in rows}

    # 1) self-check: E2b's own two columns must equal our histogram formula.
    self_ok = True
    for r in rows:
        e24 = expected_for_mask(r, 0x05)["payload_bytes"]
        efull = expected_for_mask(r, 0x1F)["payload_bytes"]
        if e24 != int(r["two_four_raw_bytes"]) or efull != int(r["tiers_2_3_4_5_6_raw_bytes"]):
            self_ok = False
            print("SELF MISMATCH", r["id"], e24, r["two_four_raw_bytes"], efull, r["tiers_2_3_4_5_6_raw_bytes"])

    # 2) cross-check the actual lean streams of the three formal rounds.
    rounds = []
    for path in sorted(glob.glob(os.path.join(RESULTS, "bench_round*.json"))):
        with open(path, "r", encoding="utf-8") as f:
            rounds.append((os.path.basename(path), json.load(f)))
    records = []
    all_ok = self_ok
    for fname, data in rounds:
        for sc in data["scenarios"]:
            e2b_id = SCENARIO_TO_E2B[sc["id"]]
            row = by_id[e2b_id]
            for st in sc["streams"]:
                policy = st["policy"]
                mask = dict(POLICIES)[policy]
                exp = expected_for_mask(row, mask)
                t = st["tags"]
                got_counts = {k: t[k] for k in ("run", "t2", "t3", "t4", "t5", "t6", "raw")}
                exp_counts = {k: exp[k] for k in got_counts}
                ok = (st["stream_bytes"] == exp["stream_bytes"]
                      and st["payload_bytes"] == exp["payload_bytes"]
                      and got_counts == exp_counts and t["full_blocks"] == exp["full_blocks"])
                if not ok:
                    all_ok = False
                    print("STREAM MISMATCH", fname, sc["id"], policy, st["stream_bytes"], exp["stream_bytes"], got_counts, exp_counts)
                records.append({"round_file": fname, "scenario": sc["id"], "e2b_id": e2b_id,
                                "policy": policy, "mask": mask, "ok": ok,
                                "got_stream_bytes": st["stream_bytes"], "exp_stream_bytes": exp["stream_bytes"],
                                "got_payload_bytes": st["payload_bytes"], "exp_payload_bytes": exp["payload_bytes"],
                                "got_tags": got_counts, "exp_tags": exp_counts})
    # only keep round 1 records in the JSON plus an all_ok over all rounds
    rec_primary = [r for r in records if r["round_file"] == rounds[0][0]]
    with open(os.path.join(RESULTS, "e2b_crosscheck.json"), "w", encoding="utf-8") as fh:
        json.dump({"all_ok": all_ok, "self_ok": self_ok, "rounds_checked": [r[0] for r in rounds],
                   "records": rec_primary}, fh, ensure_ascii=False, indent=1)

    # 3) alpha / non-alpha model impact of dropping tiers (no alpha codec — stats only).
    impact_rows = [r for r in rows if ("4ch" in r["id"] or r["id"] == "gen/yuv420/alpha")]
    impact = []
    full_payload = {r["id"]: expected_for_mask(r, 0x1F)["payload_bytes"] for r in impact_rows}
    for r in impact_rows:
        pixels = int(r["pixels"])
        fb = full_payload[r["id"]]
        for name, mask in POLICIES:
            e = expected_for_mask(r, mask)
            impact.append({"e2b_id": r["id"], "family": r["family"], "pixels": pixels, "policy": name,
                           "mask": mask, "payload_bytes": e["payload_bytes"],
                           "bpp": 8.0 * e["payload_bytes"] / pixels,
                           "delta_bytes_vs_full": e["payload_bytes"] - fb,
                           "delta_bpp_vs_full": 8.0 * (e["payload_bytes"] - fb) / pixels,
                           "t2": e["t2"], "t3": e["t3"], "t4": e["t4"], "t5": e["t5"], "t6": e["t6"],
                           "raw": e["raw"], "run": e["run"]})
    with open(os.path.join(RESULTS, "alpha_tier_impact.json"), "w", encoding="utf-8") as fh:
        json.dump({"note": "E2b byte model only; the lean-tiers codec supports alpha=0 only. bpp is payload bytes (no 32-byte header) over pixels.",
                   "rows": impact}, fh, ensure_ascii=False, indent=1)
    with open(os.path.join(RESULTS, "alpha_tier_impact.csv"), "w", encoding="utf-8", newline="") as fh:
        fields = list(impact[0].keys())
        w = csv.DictWriter(fh, fieldnames=fields)
        w.writeheader()
        w.writerows(impact)
    print(f"e2b self_ok={self_ok} all_ok={all_ok} records_primary={len(rec_primary)} rounds={len(rounds)}")
    for r in impact_rows:
        line = [r["id"], f"pixels={r['pixels']}"]
        for name, mask in POLICIES:
            e = expected_for_mask(r, mask)
            line.append(f"{name}:{e['payload_bytes']}({8.0*e['payload_bytes']/int(r['pixels']):.4f}bpp)")
        print(" | ".join(line))


if __name__ == "__main__":
    main()