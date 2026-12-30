#!/usr/bin/env python3
"""Independent recomputation/validation of wide22 deliverables from raw TSVs."""
import csv
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
RES = ROOT / "research/qoi-next/wide22/results"
RAW = RES / "raw"
YUV_RES = ROOT / "research/qoi-next/c99ref21_yuv/results"

LAYOUTS = ["rgb24", "rgba32", "i420", "yuva420p", "nv12", "nv12a"]
EXPECTED = {"rgb24": 292, "rgba32": 157, "i420": 400, "yuva420p": 157, "nv12": 118, "nv12a": 15}
CAND = {"rgb24": "qpu21", "rgba32": "qpu21", "i420": "ref21yuv", "yuva420p": "ref21yuv",
        "nv12": "ref21yuv", "nv12a": "ref21yuv"}
UP = {"rgb24": "qoi_c", "rgba32": "qoi_c", "i420": "qoy_e2e", "yuva420p": "qoy_e2e",
      "nv12": "qoy_e2e", "nv12a": "qoy_e2e"}
MONO = ["i420", "i422", "i444", "yuva420p", "yuva422p", "yuva444p"]

fails = []


def check(name, cond, detail=""):
    print(("PASS " if cond else "FAIL ") + name + ((" : " + detail) if detail and not cond else ""))
    if not cond:
        fails.append(name)


def load_tsv(path):
    with open(path, encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def main():
    summary = json.loads((RES / "wide_summary.json").read_text(encoding="utf-8"))
    check("summary checks.all_ok", summary["checks"]["all_ok"] is True)
    check("summary failures empty", summary["failures"] == [])
    check("mapping wide16 total 1139", summary["groups"]["wide16_total_1139"]["items"] == 1139)
    total_cand = total_up = 0
    total_wins = total_losses = 0
    for layout in LAYOUTS:
        rows = load_tsv(RAW / f"verify_{layout}.tsv")
        cand = {r["id"]: r for r in rows if r["plugin_label"] == CAND[layout]}
        up = {r["id"]: r for r in rows if r["plugin_label"] == UP[layout]}
        check(f"{layout} row count 2x{EXPECTED[layout]}", len(rows) == 2 * EXPECTED[layout],
              f"{len(rows)}")
        check(f"{layout} candidate/upstream ids {EXPECTED[layout]}",
              len(cand) == EXPECTED[layout] and len(up) == EXPECTED[layout] and
              set(cand) == set(up), f"{len(cand)}/{len(up)}")
        ok = all(r["roundtrip_ok"] == "1" and r["codec_roundtrip_ok"] == "1"
                 and r["conversion_ok"] == "1" and r["encode_rc"] == "0"
                 and r["decode_rc"] == "0" for r in rows)
        check(f"{layout} all roundtrip/conversion ok", ok)
        tc = sum(int(cand[i]["stream_bytes"]) for i in cand)
        tu = sum(int(up[i]["stream_bytes"]) for i in up)
        reps = summary["layouts"][layout]
        check(f"{layout} candidate total matches summary", tc == reps["candidate_stream_bytes_total"],
              f"{tc} vs {reps['candidate_stream_bytes_total']}")
        check(f"{layout} upstream total matches summary", tu == reps["upstream_stream_bytes_total"],
              f"{tu} vs {reps['upstream_stream_bytes_total']}")
        wins = sum(1 for i in cand if int(cand[i]["stream_bytes"]) < int(up[i]["stream_bytes"]))
        losses = sum(1 for i in cand if int(cand[i]["stream_bytes"]) > int(up[i]["stream_bytes"]))
        check(f"{layout} wins/losses match summary",
              wins == reps["wins"] and losses == reps["losses"] and wins + losses == EXPECTED[layout],
              f"{wins}/{losses}")
        rowcsv = list(csv.DictReader(open(RES / f"wide_{layout}.csv", encoding="utf-8")))
        check(f"{layout} per-item CSV rows", len(rowcsv) == EXPECTED[layout], f"{len(rowcsv)}")
        total_cand += tc
        total_up += tu
        total_wins += wins
        total_losses += losses
    check("wide total candidate matches", total_cand == 2016990320, f"{total_cand}")
    check("wide total upstream matches", total_up == 2350355613, f"{total_up}")
    check("wide total wins/losses", (total_wins, total_losses) == (1111, 28),
          f"{total_wins}/{total_losses}")

    derived_stream = 0
    derived_raw = 0
    for layout in ("i422", "yuva422p"):
        rows = load_tsv(RAW / f"verify_derived_{layout}.tsv")
        check(f"derived {layout} rows 449", len(rows) == 449, f"{len(rows)}")
        ok = all(r["roundtrip_ok"] == "1" and r["header_ok"] == "1"
                 and r["encode_rc"] == "0" and r["decode_rc"] == "0"
                 and r["decoded_bytes"] == r["raw_bytes"] and r["magic"] == "QNC4"
                 for r in rows)
        check(f"derived {layout} roundtrip/header/magic ok", ok)
        flags = {"i422": "0x41", "yuva422p": "0x55"}[layout]
        check(f"derived {layout} flags {flags}", all(r["flags"] == flags for r in rows))
        ts = sum(int(r["stream_bytes"]) for r in rows)
        tr = sum(int(r["raw_bytes"]) for r in rows)
        reps = summary["derived"][layout]
        check(f"derived {layout} stream total matches summary",
              ts == reps["candidate_stream_bytes_total"], f"{ts}")
        check(f"derived {layout} raw total matches summary", tr == reps["raw_bytes_total"], f"{tr}")
        b422 = json.loads((YUV_RES / "bytes_422.json").read_text(encoding="utf-8"))
        check(f"derived {layout} matches round21 bytes",
              ts == b422[layout]["stream_bytes"] and tr == b422[layout]["raw_bytes"],
              f"{ts} vs {b422[layout]['stream_bytes']}")
        rowcsv = list(csv.DictReader(open(RES / f"derived_{layout}.csv", encoding="utf-8")))
        check(f"derived {layout} per-item CSV rows", len(rowcsv) == 449, f"{len(rowcsv)}")
        derived_stream += ts
        derived_raw += tr
    check("derived total stream 1258944777", derived_stream == 1258944777, f"{derived_stream}")
    check("derived total raw 6135384563", derived_raw == 6135384563, f"{derived_raw}")
    check("derived total failures 0", summary["derived_total"]["failures"] == 0)

    rows = list(csv.DictReader(open(RES / "monotonic444.csv", encoding="utf-8")))
    check("monotonic rows 449", len(rows) == 449, f"{len(rows)}")
    sums = {f: sum(int(r[f]) for r in rows) for f in MONO}
    check("monotonic sums match summary",
          all(sums[f] == summary["monotonic444"]["aggregate_stream_bytes"][f] for f in MONO))
    check("monotonic i444 958362300", sums["i444"] == 958362300, f"{sums['i444']}")
    check("monotonic yuva444p 965086381", sums["yuva444p"] == 965086381, f"{sums['yuva444p']}")
    check("monotonic aggregate strict",
          sums["i420"] < sums["i422"] < sums["i444"] and
          sums["yuva420p"] < sums["yuva422p"] < sums["yuva444p"])
    counts = {"i420<i422": sum(int(r["mono_420_422"]) for r in rows),
              "i422<i444": sum(int(r["mono_422_444"]) for r in rows),
              "yuva420p<yuva422p": sum(int(r["mono_a420_422"]) for r in rows),
              "yuva422p<yuva444p": sum(int(r["mono_a422_444"]) for r in rows),
              "joint": sum(int(r["mono_joint"]) for r in rows),
              "joint_a": sum(int(r["mono_joint_a"]) for r in rows)}
    check("monotonic counts match round21",
          counts == {"i420<i422": 436, "i422<i444": 333, "yuva420p<yuva422p": 442,
                     "yuva422p<yuva444p": 326, "joint": 323, "joint_a": 321}, str(counts))

    items = list(csv.DictReader(open(RES / "wide22_items.csv", encoding="utf-8")))
    check("wide22_items rows 1139+898", len(items) == 2037, f"{len(items)}")
    scsv = list(csv.DictReader(open(RES / "wide_summary.csv", encoding="utf-8")))
    check("wide_summary.csv rows 14", len(scsv) == 14, f"{len(scsv)}")
    check("fixed_set_crosscheck all_match", summary["fixed_set_crosscheck"]["all_match"] is True)
    check("no loss item counted as failure", summary["layouts"]["rgb24"]["losses"] == 1)
    print("VALIDATION", "PASS" if not fails else f"FAIL ({len(fails)})")
    return 0 if not fails else 1


if __name__ == "__main__":
    sys.exit(main())
