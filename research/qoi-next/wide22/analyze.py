#!/usr/bin/env python3
"""wide22 analysis: wide16 1,139 mapping (QP 449 / QNC4 557 / NV12-NV12A 133 conversion),
derived 4:2:2 898 QNC4 round-trip, and same-source 444 monotonicity with frozen c99ref21_core.

Verification-only: no timing/silent-window claims. Reads the TSVs written by
bin/qoi-next-research/build-wide22/{wide_runner,derived_runner} and
bin/qoi-next-research/build-wide22/monotonic444_ref21.
"""
import argparse
import csv
import hashlib
import json
import re
import sys
from collections import defaultdict
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
W22 = ROOT / "research/qoi-next/wide22"
RES = W22 / "results"
RAW = RES / "raw"
W16 = ROOT / "research/qoi-next/wide16"
W16_RES = W16 / "results"
W16_MAN = W16 / "manifests"
CORE_RES = ROOT / "research/qoi-next/c99ref21_core/results"
YUV_RES = ROOT / "research/qoi-next/c99ref21_yuv/results"
P14_MAN = ROOT / "research/qoi-next/perf14/manifests"
DERIVED_MAN = ROOT / "bin/qoi-next-research/build-c99ref21-yuv/derived/manifests"

LAYOUTS = ["rgb24", "rgba32", "i420", "yuva420p", "nv12", "nv12a"]
EXPECTED = {"rgb24": 292, "rgba32": 157, "i420": 400, "yuva420p": 157, "nv12": 118, "nv12a": 15}
CAND = {"rgb24": "qpu21", "rgba32": "qpu21", "i420": "ref21yuv", "yuva420p": "ref21yuv",
        "nv12": "ref21yuv", "nv12a": "ref21yuv"}
UP = {"rgb24": "qoi_c", "rgba32": "qoi_c", "i420": "qoy_e2e", "yuva420p": "qoy_e2e",
      "nv12": "qoy_e2e", "nv12a": "qoy_e2e"}
SCOPE = {"rgb24": "native_qp", "rgba32": "native_qp", "i420": "native_qnc4",
         "yuva420p": "native_qnc4", "nv12": "conversion_nv12", "nv12a": "conversion_nv12a"}
SEMANTICS = {
    "rgb24": "native QP (c99ref21_core packed RGB24); baseline qoi_c (third_party/qoi.h)",
    "rgba32": "native QP (c99ref21_core packed RGBA32); baseline qoi_c (third_party/qoi.h)",
    "i420": "native QNC4 (c99ref21_yuv QNC4); baseline qoy_e2e (QOY3)",
    "yuva420p": "native QNC4 (c99ref21_yuv QNC4); baseline qoy_e2e (QOY4)",
    "nv12": "conversion semantics: NV12->I420 before encode; decoded I420->NV12 compared with original raw; stream bytes are for converted I420, not a native NV12 bitstream",
    "nv12a": "conversion semantics: NV12A->YUVA420P before encode; decoded YUVA420P->NV12A compared with original raw; stream bytes are for converted YUVA420P, not a native NV12A bitstream",
}
FIXED_SETS = [
    ("rgb_full59", "rgb24"), ("rgb_strat", "rgb24"),
    ("rgba_full148", "rgba32"), ("rgba_strat", "rgba32"),
    ("bear_rgba", "rgba32"), ("new4_rgba", "rgba32"),
    ("i420_full320", "i420"), ("i420_strat", "i420"),
    ("bear_i420", "i420"), ("new4_i420", "i420"),
    ("yuva_full119", "yuva420p"), ("yuva_strat", "yuva420p"),
    ("bear_yuva", "yuva420p"), ("new4_yuva", "yuva420p"),
]
MONO_FIELDS = ["i420", "i422", "i444", "yuva420p", "yuva422p", "yuva444p"]
MONO_COUNT_KEYS = ["i420<i422", "i422<i444", "yuva420p<yuva422p", "yuva422p<yuva444p",
                   "joint", "joint_a"]


def load_tsv(path):
    with open(path, encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def rel(path):
    try:
        return Path(path).resolve().relative_to(ROOT).as_posix()
    except ValueError:
        return str(path)


def sha256_of_sizes(sizes):
    s = ",".join(f"{it}:{sizes[it]}" for it in sorted(sizes))
    return hashlib.sha256(s.encode()).hexdigest()


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def write_json(path, obj):
    path.write_text(json.dumps(obj, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")


def breakdown(items, keyfn, cand, up):
    groups = defaultdict(list)
    for iid in items:
        groups[keyfn(iid)].append(iid)
    out = {}
    for k in sorted(groups):
        ids = groups[k]
        a = sum(cand[i] for i in ids)
        b = sum(up[i] for i in ids)
        w = sum(1 for i in ids if cand[i] < up[i])
        t = sum(1 for i in ids if cand[i] == up[i])
        out[k] = {"items": len(ids), "candidate_bytes": a, "upstream_bytes": b,
                  "delta": a - b, "wins": w, "ties": t, "losses": len(ids) - w - t}
    return out


def analyze_wide_layout(layout):
    src = RAW / f"verify_{layout}.tsv"
    cand_lab, up_lab = CAND[layout], UP[layout]
    rep = {
        "layout": layout,
        "scope": SCOPE[layout],
        "semantics": SEMANTICS[layout],
        "manifest": rel(W16_MAN / f"{layout}.tsv"),
        "raw_result": rel(src),
        "candidate_label": cand_lab,
        "upstream_label": up_lab,
        "expected_items": EXPECTED[layout],
    }
    if not src.is_file():
        rep.update({"items": 0, "count_ok": False,
                    "failures": [{"error": "missing raw result", "raw_result": rel(src)}]})
        return rep
    rows = load_tsv(src)
    by_label = defaultdict(dict)
    rowmeta = {}
    dup = []
    bad_rows = []
    for r in rows:
        try:
            iid = r["id"]
            meta = {k: r[k] for k in ("category", "group", "provenance")}
            meta["width"] = int(r["width"])
            meta["height"] = int(r["height"])
            meta["raw_bytes"] = int(r["raw_bytes"])
            ok = (r["roundtrip_ok"] == "1" and r["codec_roundtrip_ok"] == "1"
                  and r["conversion_ok"] == "1" and r["encode_rc"] == "0"
                  and r["decode_rc"] == "0")
            if iid in rowmeta and rowmeta[iid] != meta:
                bad_rows.append({"id": iid, "reason": "metadata differs across labels"})
            rowmeta[iid] = meta
            lab = r["plugin_label"]
            if iid in by_label[lab]:
                dup.append({"id": iid, "label": lab, "reason": "duplicate row"})
            by_label[lab][iid] = {
                "stream_bytes": int(r["stream_bytes"]),
                "roundtrip_ok": ok,
                "encode_rc": r["encode_rc"],
                "decode_rc": r["decode_rc"],
                "conversion_ok": r["conversion_ok"] == "1",
                "codec_roundtrip_ok": r["codec_roundtrip_ok"] == "1",
                "codec_format": r["codec_format"],
                "raw_bytes": int(r["raw_bytes"]),
                "error": r.get("error", ""),
            }
        except Exception as e:
            bad_rows.append({"row": r, "reason": str(e)})
    cand = by_label.get(cand_lab, {})
    up = by_label.get(up_lab, {})
    items = sorted(set(cand) & set(up))
    missing_cand = sorted(set(up) - set(cand))
    missing_up = sorted(set(cand) - set(up))
    failures = []
    for label, m in by_label.items():
        for iid, rec in sorted(m.items()):
            if not rec["roundtrip_ok"]:
                failures.append({"id": iid, "label": label, "error": rec["error"],
                                 "roundtrip_ok": False})
    for iid in missing_cand:
        failures.append({"id": iid, "label": cand_lab, "error": "missing row"})
    for iid in missing_up:
        failures.append({"id": iid, "label": up_lab, "error": "missing row"})
    failures.extend(bad_rows)
    failures.extend(dup)
    count_ok = (len(items) == EXPECTED[layout] and len(rowmeta) == EXPECTED[layout])
    if not count_ok:
        failures.append({"error": f"item count mismatch: items={len(items)} "
                                  f"rowmeta={len(rowmeta)} expected={EXPECTED[layout]}"})
    cand_sizes = {i: cand[i]["stream_bytes"] for i in items}
    up_sizes = {i: up[i]["stream_bytes"] for i in items}
    raw_total = sum(rowmeta[i]["raw_bytes"] for i in items)
    pixels_total = sum(rowmeta[i]["width"] * rowmeta[i]["height"] for i in items)
    a_total = sum(cand_sizes.values())
    b_total = sum(up_sizes.values())
    wins = sum(1 for i in items if cand_sizes[i] < up_sizes[i])
    ties = sum(1 for i in items if cand_sizes[i] == up_sizes[i])
    losses = len(items) - wins - ties
    loss_items = sorted(
        [{"id": i, "candidate": cand_sizes[i], "upstream": up_sizes[i],
          "delta": cand_sizes[i] - up_sizes[i]} for i in items if cand_sizes[i] > up_sizes[i]],
        key=lambda d: (-d["delta"], d["id"]))
    tie_items = sorted(i for i in items if cand_sizes[i] == up_sizes[i])
    item_info = {}
    for i in items:
        meta = rowmeta[i]
        res = "win" if cand_sizes[i] < up_sizes[i] else ("tie" if cand_sizes[i] == up_sizes[i] else "loss")
        item_info[i] = {
            "category": meta["category"], "group": meta["group"], "provenance": meta["provenance"],
            "width": meta["width"], "height": meta["height"], "raw_bytes": meta["raw_bytes"],
            "candidate_stream_bytes": cand_sizes[i], "upstream_stream_bytes": up_sizes[i],
            "delta": cand_sizes[i] - up_sizes[i], "result": res,
            "candidate_roundtrip_ok": cand[i]["roundtrip_ok"],
            "upstream_roundtrip_ok": up[i]["roundtrip_ok"],
            "conversion_ok": cand[i]["conversion_ok"],
        }
    rep.update({
        "items": len(items),
        "count_ok": count_ok,
        "pixels_total": pixels_total,
        "raw_bytes_total": raw_total,
        "candidate_stream_bytes_total": a_total,
        "upstream_stream_bytes_total": b_total,
        "delta": a_total - b_total,
        "pct_vs_upstream": (round(100.0 * (a_total - b_total) / b_total, 6) if b_total else None),
        "bpp_candidate": (round(8.0 * a_total / pixels_total, 4) if pixels_total else None),
        "wins": wins, "ties": ties, "losses": losses,
        "win_rate": (round(wins / len(items), 6) if items else None),
        "loss_items": loss_items,
        "tie_items": tie_items,
        "failures": failures,
        "correctness": {
            "items_checked": len(items),
            "codec_roundtrips_checked": 2 * len(items),
            "all_roundtrip_ok": len(failures) == 0,
            "candidate_roundtrip_ok": all(cand[i]["roundtrip_ok"] for i in items) if items else False,
            "upstream_roundtrip_ok": all(up[i]["roundtrip_ok"] for i in items) if items else False,
            "conversion_ok_all": all(rec["conversion_ok"] for m in by_label.values()
                                     for rec in m.values()),
        },
        "sha256_of_sizes": {
            "candidate": sha256_of_sizes(cand_sizes),
            "upstream": sha256_of_sizes(up_sizes),
        },
        "by_category": breakdown(items, lambda i: rowmeta[i]["category"], cand_sizes, up_sizes),
        "by_provenance": breakdown(items, lambda i: rowmeta[i]["provenance"], cand_sizes, up_sizes),
        "per_item": item_info,
    })
    write_json(RES / f"wide_{layout}.json", rep)
    with open(RES / f"wide_{layout}.csv", "w", encoding="utf-8", newline="\n") as f:
        wr = csv.writer(f)
        wr.writerow(["id", "layout", "scope", "category", "group", "provenance", "width", "height",
                     "raw_bytes", "candidate_label", "candidate_stream_bytes", "upstream_label",
                     "upstream_stream_bytes", "delta", "result", "candidate_roundtrip_ok",
                     "upstream_roundtrip_ok", "conversion_ok"])
        for i in items:
            info = item_info[i]
            wr.writerow([i, layout, SCOPE[layout], info["category"], info["group"],
                         info["provenance"], info["width"], info["height"], info["raw_bytes"],
                         cand_lab, cand_sizes[i], up_lab, up_sizes[i], info["delta"], info["result"],
                         int(cand[i]["roundtrip_ok"]), int(up[i]["roundtrip_ok"]),
                         int(cand[i]["conversion_ok"])])
    return rep


def fixed_set_crosscheck(reps):
    core_bs = json.loads((CORE_RES / "bytes_summary.json").read_text(encoding="utf-8"))
    v420 = json.loads((YUV_RES / "verify_420.json").read_text(encoding="utf-8"))
    w16_man_sha = {}
    for layout in ("rgb24", "rgba32", "i420", "yuva420p"):
        for r in load_tsv(W16_MAN / f"{layout}.tsv"):
            w16_man_sha[(layout, r["id"])] = r["raw_sha256"]
    out = {}
    all_match = True
    for set_name, layout in FIXED_SETS:
        man = P14_MAN / f"{set_name}.tsv"
        rep = reps.get(layout, {})
        if not man.is_file() or "per_item" not in rep:
            out[set_name] = {"layout": layout, "ok": False, "error": "missing manifest or wide result"}
            all_match = False
            continue
        rows = load_tsv(man)
        ids = [r["id"] for r in rows]
        per = rep["per_item"]
        missing = [i for i in ids if i not in per]
        cand = {i: per[i]["candidate_stream_bytes"] for i in ids if i in per}
        up = {i: per[i]["upstream_stream_bytes"] for i in ids if i in per}
        checks = {
            "items": len(ids),
            "all_ids_in_wide_result": not missing,
            "raw_bytes_match_per_item": all(
                i in per and per[i]["raw_bytes"] == int(r["raw_bytes"])
                for r, i in zip(rows, ids)),
            "raw_sha256_match_wide16_manifest": all(
                w16_man_sha.get((layout, i)) == r["raw_sha256"] for r, i in zip(rows, ids)),
            "same_item_count_all_views": len(ids) == len(cand) == len(up),
        }
        if set_name in core_bs["manifests"]:
            m = core_bs["manifests"][set_name]
            checks["candidate_total_vs_core21"] = sum(cand.values()) == m["labels"]["qpu21"]["total"]
            checks["candidate_sha_vs_core21"] = (
                sha256_of_sizes(cand) == m["labels"]["qpu21"]["sha256_sizes"])
            checks["upstream_total_vs_core21"] = sum(up.values()) == m["labels"]["qoi_c"]["total"]
            checks["upstream_sha_vs_core21"] = (
                sha256_of_sizes(up) == m["labels"]["qoi_c"]["sha256_sizes"])
            checks["candidate_wins_vs_qoi_core21"] = (
                sum(1 for i in cand if cand[i] < up[i]) == m["labels"]["qpu21"]["wins"])
        if set_name in v420["manifests"]:
            m = v420["manifests"][set_name]
            checks["candidate_total_vs_verify420"] = sum(cand.values()) == m["ref21yuv"]
            checks["upstream_total_vs_verify420"] = sum(up.values()) == m["qoy_e2e"]
            if "wins_qoy3" in m:
                checks["candidate_wins_vs_qoy3"] = (
                    sum(1 for i in cand if cand[i] < up[i]) == m["wins_qoy3"])
        ok = all(v for k, v in checks.items() if k != "items") and not missing
        all_match = all_match and ok
        out[set_name] = {
            "layout": layout,
            "items": len(ids),
            "candidate_total": sum(cand.values()),
            "upstream_total": sum(up.values()),
            "candidate_wins": sum(1 for i in cand if cand[i] < up[i]),
            "upstream_wins": sum(1 for i in up if up[i] < cand[i]),
            "checks": checks,
            "ok": ok,
        }
    return {"all_match": all_match, "sets": out}


def analyze_derived():
    b422 = json.loads((YUV_RES / "bytes_422.json").read_text(encoding="utf-8"))
    r21 = {}
    with open(YUV_RES / "real_o2_422.txt", encoding="utf-8") as f:
        for line in f:
            if line.startswith("ROW,"):
                p = line.rstrip("\n").split(",")
                r21[(p[3], p[2])] = (int(p[6]), int(p[7]))
    sha_map = {}
    for line in (YUV_RES / "derived_422_sha256.txt").read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        h, p = line.split("  ", 1)
        sha_map[p.strip()] = h
    out = {}
    for layout in ("i422", "yuva422p"):
        src = RAW / f"verify_derived_{layout}.tsv"
        rep = {
            "layout": layout,
            "scope": "derived_422",
            "semantics": ("RGB->YUV BT.601 deterministic derivation (horizontal 2x1 chroma box); "
                          "non-native 4:2:2; QNC4 bitstream; no QOY 4:2:2 baseline"),
            "candidate_label": "ref21yuv",
            "baseline_label": None,
            "manifest": rel(ROOT / "bin/qoi-next-research/build-c99ref21-yuv/derived/manifests" /
                            f"{layout}.tsv"),
            "raw_result": rel(src),
            "expected_items": 449,
        }
        rows = load_tsv(src) if src.is_file() else []
        expected_flags = "0x41" if layout == "i422" else "0x55"
        failures = []
        total_raw = total_stream = total_pixels = 0
        per_item = {}
        ids = []
        for r in rows:
            iid = r["id"]
            ids.append(iid)
            w, h = int(r["width"]), int(r["height"])
            raw_b, sn = int(r["raw_bytes"]), int(r["stream_bytes"])
            rt = r["roundtrip_ok"] == "1"
            hd = r["header_ok"] == "1"
            magic = r.get("magic", "")
            flags = r.get("flags", "")
            ok = (rt and hd and r["encode_rc"] == "0" and r["decode_rc"] == "0"
                  and r["decoded_bytes"] == r["raw_bytes"] and r["layout"] == layout
                  and magic == "QNC4" and flags == expected_flags)
            if not ok:
                failures.append({"id": iid, "roundtrip_ok": rt, "header_ok": hd,
                                 "magic": magic, "flags": flags, "error": r.get("error", "")})
            total_raw += raw_b
            total_stream += sn
            total_pixels += w * h
            per_item[iid] = {
                "category": r["category"], "width": w, "height": h, "raw_bytes": raw_b,
                "stream_bytes": sn, "roundtrip_ok": rt, "header_ok": hd,
                "magic": magic, "flags": flags, "ok": ok,
            }
        man_rows = load_tsv(DERIVED_MAN / f"{layout}.tsv") if (DERIVED_MAN / f"{layout}.tsv").is_file() else []
        man_ids = [r["id"] for r in man_rows]
        sha_match = sum(1 for r in man_rows
                        if sha_map.get(r["raw_path"]) == r["raw_sha256"])
        size_exist = sum(1 for r in man_rows
                         if (ROOT / r["raw_path"]).is_file()
                         and (ROOT / r["raw_path"]).stat().st_size == int(r["raw_bytes"]))
        cmp_missing = []
        cmp_mismatch = []
        for i in ids:
            key = (layout, i)
            if key not in r21:
                cmp_missing.append(i)
                continue
            if r21[key] != (per_item[i]["raw_bytes"], per_item[i]["stream_bytes"]):
                cmp_mismatch.append({"id": i, "round21": list(r21[key]),
                                     "wide22": [per_item[i]["raw_bytes"], per_item[i]["stream_bytes"]]})
        checks = {
            "expected_449": len(rows) == 449,
            "manifest_ids_equal": sorted(ids) == sorted(man_ids) and len(man_ids) == 449,
            "raw_bytes_vs_round21": total_raw == b422[layout]["raw_bytes"],
            "stream_bytes_vs_round21": total_stream == b422[layout]["stream_bytes"],
            "pixels_vs_round21": total_pixels == b422[layout]["pixels"],
            "items_vs_round21": len(rows) == b422[layout]["items"],
            "per_item_roundtrip_vs_round21": not cmp_missing and not cmp_mismatch,
            "manifest_sha_consistent_with_derived_422_sha256": sha_match == len(man_rows),
            "raw_files_exist_with_manifest_size": size_exist == len(man_rows),
            "manifest_count_449": len(man_rows) == 449,
        }
        rep.update({
            "items": len(rows),
            "pixels_total": total_pixels,
            "raw_bytes_total": total_raw,
            "candidate_stream_bytes_total": total_stream,
            "baseline_stream_bytes_total": None,
            "delta": None,
            "pct_vs_upstream": None,
            "wins": None, "ties": None, "losses": None,
            "bpp": (round(8.0 * total_stream / total_pixels, 4) if total_pixels else None),
            "raw_bpp": (round(8.0 * total_raw / total_pixels, 4) if total_pixels else None),
            "failures": failures,
            "correctness": {
                "items_checked": len(rows),
                "all_roundtrip_ok": len(failures) == 0,
                "magic_ok_all": all(p["magic"] == "QNC4" for p in per_item.values()),
                "flags_ok_all": all(p["flags"] == expected_flags for p in per_item.values()),
                "expected_magic": "QNC4", "expected_flags": expected_flags,
            },
            "round21_crosscheck": {
                "items_missing_in_round21": cmp_missing,
                "items_mismatched_vs_round21": cmp_mismatch,
                "manifest_sha_match": f"{sha_match}/{len(man_rows)}",
                "raw_size_ok": f"{size_exist}/{len(man_rows)}",
                "checks": checks,
                "all_match": all(checks.values()),
            },
            "checks": checks,
            "per_item": per_item,
        })
        out[layout] = rep
        write_json(RES / f"derived_{layout}.json", rep)
        with open(RES / f"derived_{layout}.csv", "w", encoding="utf-8", newline="\n") as f:
            wr = csv.writer(f)
            wr.writerow(["id", "layout", "category", "width", "height", "raw_bytes",
                         "stream_bytes", "roundtrip_ok", "header_ok", "magic", "flags", "ok"])
            for i in sorted(ids):
                p = per_item[i]
                wr.writerow([i, layout, p["category"], p["width"], p["height"], p["raw_bytes"],
                             p["stream_bytes"], int(p["roundtrip_ok"]), int(p["header_ok"]),
                             p["magic"], p["flags"], int(p["ok"])])
    return out


def parse_mono_stdout(text):
    sums = {}
    counts = {}
    for line in text.splitlines():
        if line.startswith("MONO items="):
            for tok in line.split()[1:]:
                k, v = tok.split("=")
                sums[k] = int(v)
        elif line.startswith("MONO_COUNTS"):
            for tok in line.split()[1:]:
                k, v = tok.split("=")
                counts[k] = int(v)
    return sums, counts


def analyze_monotonic():
    rows = list(csv.DictReader(open(RES / "monotonic444.csv", encoding="utf-8", newline="")))
    stdout = (RES / "monotonic444_stdout.txt").read_text(encoding="utf-8")
    sums_meta, counts_meta = parse_mono_stdout(stdout)
    sums = {f: sum(int(r[f]) for r in rows) for f in MONO_FIELDS}
    pixels = sum(int(r["width"]) * int(r["height"]) for r in rows)
    counts = {k: sum(int(r[c]) for r in rows) for k, c in [
        ("i420<i422", "mono_420_422"), ("i422<i444", "mono_422_444"),
        ("yuva420p<yuva422p", "mono_a420_422"), ("yuva422p<yuva444p", "mono_a422_444"),
        ("joint", "mono_joint"), ("joint_a", "mono_joint_a")]}
    r21_sums, r21_counts = parse_mono_stdout(
        (YUV_RES / "monotonic_stdout.txt").read_text(encoding="utf-8"))
    r21_rows = {}
    with open(YUV_RES / "monotonic.csv", encoding="utf-8", newline="") as f:
        for r in csv.DictReader(f):
            r21_rows[r["id"]] = r
    diffs = {f: 0 for f in MONO_FIELDS}
    missing_r21 = []
    for r in rows:
        rr = r21_rows.get(r["id"])
        if rr is None:
            missing_r21.append(r["id"])
            continue
        for f in MONO_FIELDS:
            if int(r[f]) != int(rr[f]):
                diffs[f] += 1
    strict = {
        "i420_lt_i422": sums["i420"] < sums["i422"],
        "i422_lt_i444": sums["i422"] < sums["i444"],
        "i420_lt_i444": sums["i420"] < sums["i444"],
        "yuva420p_lt_yuva422p": sums["yuva420p"] < sums["yuva422p"],
        "yuva422p_lt_yuva444p": sums["yuva422p"] < sums["yuva444p"],
        "yuva420p_lt_yuva444p": sums["yuva420p"] < sums["yuva444p"],
    }
    strict["i420_i422_i444"] = (strict["i420_lt_i422"] and strict["i422_lt_i444"])
    strict["yuva420p_yuva422p_yuva444p"] = (
        strict["yuva420p_lt_yuva422p"] and strict["yuva422p_lt_yuva444p"])
    return {
        "items": len(rows),
        "bad": sums_meta.get("bad"),
        "pixels_total": pixels,
        "source": "same-source 449 rgb24/rgba32 items derived in memory (BT.601); "
                  "I420/I422/YUVA420P/YUVA422P via c99ref21_yuv QNC4; "
                  "I444/YUVA444P via frozen c99ref21_core qpu_encode_planar444 "
                  "(round21 used exp20_unified for the 444 path)",
        "aggregate_stream_bytes": {**sums, **{f"{f}_bpp": round(8.0 * sums[f] / pixels, 4)
                                              for f in MONO_FIELDS}},
        "aggregate_strict": strict,
        "aggregate_strict_all": all(strict.values()),
        "item_counts": {**counts, **{f"{k}_fraction": round(v / len(rows), 6)
                                     for k, v in counts.items()}},
        "stdout_counts": counts_meta,
        "stdout_sums": sums_meta,
        "round21_comparison": {
            "sums": r21_sums,
            "counts": r21_counts,
            "per_item_diffs": diffs,
            "items_missing_in_round21": missing_r21,
            "i444_delta_vs_round21": sums["i444"] - r21_sums.get("i444", 0),
            "yuva444p_delta_vs_round21": sums["yuva444p"] - r21_sums.get("yuva444p", 0),
            "qnc4_fields_equal_to_round21": all(diffs[f] == 0 for f in
                                                ("i420", "i422", "yuva420p", "yuva422p")),
            "i444_fields_equal_to_round21": diffs["i444"] == 0 and diffs["yuva444p"] == 0,
            "note": "round21 monotonic444 encoded I444/YUVA444P with exp20_unified; "
                    "wide22 uses frozen c99ref21_core. QNC4 fields must match round21 exactly.",
            "sums_match_stdout": all(sums[f] == sums_meta[f] for f in MONO_FIELDS),
            "counts_match_stdout": all(counts[k] == counts_meta[k] for k in MONO_COUNT_KEYS),
        },
    }


def group_summary(reps, layouts):
    items = sum(reps[l]["items"] for l in layouts)
    raw = sum(reps[l]["raw_bytes_total"] for l in layouts)
    pixels = sum(reps[l]["pixels_total"] for l in layouts)
    cand = sum(reps[l]["candidate_stream_bytes_total"] for l in layouts)
    up = sum(reps[l]["upstream_stream_bytes_total"] for l in layouts)
    wins = sum(reps[l]["wins"] for l in layouts)
    ties = sum(reps[l]["ties"] for l in layouts)
    losses = sum(reps[l]["losses"] for l in layouts)
    fails = sum(len(reps[l]["failures"]) for l in layouts)
    return {
        "layouts": layouts, "items": items, "raw_bytes": raw, "pixels": pixels,
        "candidate_stream_bytes": cand, "upstream_stream_bytes": up, "delta": cand - up,
        "pct_vs_upstream": (round(100.0 * (cand - up) / up, 6) if up else None),
        "wins": wins, "ties": ties, "losses": losses,
        "bpp_candidate": (round(8.0 * cand / pixels, 4) if pixels else None),
        "failures": fails,
        "candidate_labels": sorted({CAND[l] for l in layouts}),
        "upstream_labels": sorted({UP[l] for l in layouts}),
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--no-exit-nonzero", action="store_true")
    args = ap.parse_args()
    reps = {}
    for layout in LAYOUTS:
        reps[layout] = analyze_wide_layout(layout)
        r = reps[layout]
        if r.get("items"):
            print(f"{layout:9s} items={r['items']:3d} raw={r['raw_bytes_total']:>12,d} "
                  f"{r['candidate_label']}={r['candidate_stream_bytes_total']:>12,d} "
                  f"{r['upstream_label']}={r['upstream_stream_bytes_total']:>12,d} "
                  f"delta={r['delta']:>+12,d} ({r['pct_vs_upstream']:+.3f}%) "
                  f"wins={r['wins']} ties={r['ties']} losses={r['losses']} "
                  f"failures={len(r['failures'])}")
        else:
            print(f"{layout:9s} MISSING/EMPTY")
    derived = analyze_derived()
    for lay, d in derived.items():
        print(f"derived {lay:8s} items={d['items']:3d} raw={d['raw_bytes_total']:>12,d} "
              f"ref21yuv={d['candidate_stream_bytes_total']:>12,d} bpp={d['bpp']} "
              f"failures={len(d['failures'])} round21_match={all(d['checks'].values())}")
    mono = analyze_monotonic()
    print("monotonic444", mono["aggregate_stream_bytes"], "strict_all=", mono["aggregate_strict_all"])
    fixed = fixed_set_crosscheck(reps)
    print("fixed_set_crosscheck all_match=", fixed["all_match"],
          f"({sum(1 for s in fixed['sets'].values() if s['ok'])}/{len(fixed['sets'])})")

    w16 = json.loads((W16_RES / "wide_summary.json").read_text(encoding="utf-8"))
    history = {}
    for layout in LAYOUTS:
        h = w16["layouts"].get(layout, {})
        history[layout] = {
            "wide16_candidate_label": h.get("ex16_label"),
            "wide16_candidate_total": h.get("ex16_total_stream_bytes"),
            "wide16_upstream_label": h.get("upstream_label"),
            "wide16_upstream_total": h.get("upstream_total_stream_bytes"),
            "upstream_total_matches": h.get("upstream_total_stream_bytes") ==
                                      reps[layout]["upstream_stream_bytes_total"],
            "candidate_delta_vs_wide16": (reps[layout]["candidate_stream_bytes_total"] -
                                          h.get("ex16_total_stream_bytes", 0)),
            "wide16_wins_ties_losses": [h.get("wins"), h.get("ties"), h.get("losses")],
            "wide16_failures": len(h.get("failures", [])),
        }
    core_bs = json.loads((CORE_RES / "bytes_summary.json").read_text(encoding="utf-8"))
    v420 = json.loads((YUV_RES / "verify_420.json").read_text(encoding="utf-8"))
    core_256 = sum(m["labels"]["qpu21"]["total"] for m in core_bs["manifests"].values())
    core_256_sets = sum(m["items"] for m in core_bs["manifests"].values())
    round21 = {
        "core_256_items": core_256_sets,
        "core_256_qpu21_total": core_256,
        "core_256_note": "sum of the 6 RGB/RGBA perf14 sets reported in "
                         "c99ref21_core/results/bytes_summary.json; equal to round21 qpu21=exp19",
        "yuv_420_506_items_ref21yuv_total": v420["total"]["ref21yuv"],
        "yuv_420_506_items_payload_sha": v420.get("payload_sha_ref21yuv"),
        "derived_422": {
            "i422": {"items": 449, "stream_bytes": 627084216, "bpp": 4.0884},
            "yuva422p": {"items": 449, "stream_bytes": 631860561, "bpp": 4.1195},
        },
        "monotonic": {
            **{f: mono["round21_comparison"]["sums"].get(f) for f in MONO_FIELDS},
            "counts": mono["round21_comparison"]["counts"],
        },
    }

    groups = {
        "native_qp_449": group_summary(reps, ["rgb24", "rgba32"]),
        "native_qnc4_557": group_summary(reps, ["i420", "yuva420p"]),
        "native_total_1006": group_summary(reps, ["rgb24", "rgba32", "i420", "yuva420p"]),
        "conversion_133": group_summary(reps, ["nv12", "nv12a"]),
        "wide16_total_1139": group_summary(reps, LAYOUTS),
    }
    derived_total = {
        "items": sum(d["items"] for d in derived.values()),
        "raw_bytes": sum(d["raw_bytes_total"] for d in derived.values()),
        "pixels": sum(d["pixels_total"] for d in derived.values()),
        "candidate_stream_bytes": sum(d["candidate_stream_bytes_total"] for d in derived.values()),
        "failures": sum(len(d["failures"]) for d in derived.values()),
        "bpp": round(8.0 * sum(d["candidate_stream_bytes_total"] for d in derived.values()) /
                     sum(d["pixels_total"] for d in derived.values()), 4),
    }
    all_failures = []
    for layout in LAYOUTS:
        for f in reps[layout].get("failures", []):
            all_failures.append({"scope": SCOPE[layout], "layout": layout, **f})
    for lay, d in derived.items():
        for f in d["failures"]:
            all_failures.append({"scope": "derived_422", "layout": lay, **f})
    if mono["bad"]:
        all_failures.append({"scope": "monotonic444", "error": f"bad={mono['bad']}"})

    frozen = {
        "c99ref21_core/qoi_unified.h": sha256_file(ROOT / "research/qoi-next/c99ref21_core/qoi_unified.h"),
        "c99ref21_core/qoi_unified_core.h": sha256_file(ROOT / "research/qoi-next/c99ref21_core/qoi_unified_core.h"),
        "c99ref21_yuv/qoi_yuv.h": sha256_file(ROOT / "research/qoi-next/c99ref21_yuv/qoi_yuv.h"),
        "wide16/wide_runner.c": sha256_file(ROOT / "research/qoi-next/wide16/wide_runner.c"),
        "wide22/derived_runner.c": sha256_file(ROOT / "research/qoi-next/wide22/derived_runner.c"),
        "wide22/monotonic444_ref21.c": sha256_file(ROOT / "research/qoi-next/wide22/monotonic444_ref21.c"),
        "qnc4_magic": "QNC4",
    }
    checks = {
        "wide16_items_1139": groups["wide16_total_1139"]["items"] == 1139,
        "native_qp_items_449": groups["native_qp_449"]["items"] == 449,
        "native_qnc4_items_557": groups["native_qnc4_557"]["items"] == 557,
        "native_total_items_1006": groups["native_total_1006"]["items"] == 1006,
        "conversion_items_133": groups["conversion_133"]["items"] == 133,
        "all_wide_roundtrip_ok": all(len(reps[l].get("failures", [])) == 0 for l in LAYOUTS),
        "derived_items_898": derived_total["items"] == 898,
        "derived_roundtrip_ok": derived_total["failures"] == 0,
        "derived_round21_per_item_match": all(d["checks"]["per_item_roundtrip_vs_round21"]
                                              for d in derived.values()),
        "derived_round21_totals_match": all(
            d["checks"]["stream_bytes_vs_round21"] and d["checks"]["raw_bytes_vs_round21"]
            and d["checks"]["pixels_vs_round21"] for d in derived.values()),
        "monotonic_items_449_bad_0": mono["items"] == 449 and mono["bad"] == 0,
        "monotonic_aggregate_strict": mono["aggregate_strict_all"],
        "monotonic_qnc4_fields_match_round21": mono["round21_comparison"]["qnc4_fields_equal_to_round21"],
        "fixed_set_crosscheck_all_match": fixed["all_match"],
        "wide16_upstream_totals_match": all(history[l]["upstream_total_matches"] for l in LAYOUTS),
        "qnc4_magic_present_in_derived": all(
            d["correctness"]["magic_ok_all"] for d in derived.values()),
    }
    checks["all_ok"] = all(checks.values()) and not all_failures

    summary = {
        "schema": "wide22-wide16-full-validation-v1",
        "generated_at_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "task": "task-118",
        "agent": "wide22",
        "note": "Verification-only (round-trip + stream bytes); no timing/silent-window evidence. "
                "NV12/NV12A are conversion-semantics (converted I420/YUVA420P) and derived 422 "
                "is RGB-derived, not native capture; QOY has no 4:2:2 mode.",
        "frozen_inputs": frozen,
        "mapping": {
            "native_qp_items": 449,
            "native_qp_layouts": {"rgb24": 292, "rgba32": 157},
            "native_qp_candidate": "qpu21 (c99ref21_core QP packed RGB/RGBA)",
            "native_qp_baseline": "qoi_c (third_party/qoi.h)",
            "native_qnc4_items": 557,
            "native_qnc4_layouts": {"i420": 400, "yuva420p": 157},
            "native_qnc4_candidate": "ref21yuv (c99ref21_yuv QNC4)",
            "native_qnc4_baseline": "qoy_e2e (QOY3 for I420, QOY4 for YUVA420P)",
            "native_total_items": 1006,
            "conversion_items": 133,
            "conversion_layouts": {"nv12": 118, "nv12a": 15},
            "conversion_semantics": "NV12<->I420, NV12A<->YUVA420P lossless conversion before "
                                    "encode / after decode; conversion_ok must be 1; stream "
                                    "bytes are for the converted planar input (not native NV12/NV12A)",
            "wide16_total_items": 1139,
            "derived_422_items": 898,
            "derived_422_layouts": {"i422": 449, "yuva422p": 449},
            "derived_422_note": "non-native RGB-derived 4:2:2; no QOY 4:2:2 baseline",
            "monotonic444_items": 449,
        },
        "groups": groups,
        "derived_total": derived_total,
        "layouts": {l: {k: v for k, v in reps[l].items() if k != "per_item"} for l in LAYOUTS},
        "derived": {l: {k: v for k, v in derived[l].items() if k != "per_item"} for l in derived},
        "monotonic444": mono,
        "fixed_set_crosscheck": fixed,
        "history": {"wide16": history, "round21": round21},
        "failures": all_failures,
        "checks": checks,
        "all_roundtrip_ok": len(all_failures) == 0,
        "evidence": {
            "raw_results": [rel(RAW / f"verify_{l}.tsv") for l in LAYOUTS] +
                           [rel(RAW / f"verify_derived_{l}.tsv") for l in derived],
            "per_item_csv": [rel(RES / f"wide_{l}.csv") for l in LAYOUTS] +
                            [rel(RES / f"derived_{l}.csv") for l in derived],
            "monotonic_csv": rel(RES / "monotonic444.csv"),
            "monotonic_stdout": rel(RES / "monotonic444_stdout.txt"),
            "build_log": "bin/qoi-next-research/build-wide22/logs/build.log",
            "run_logs": "bin/qoi-next-research/build-wide22/logs/run_*.log",
        },
    }
    write_json(RES / "wide_summary.json", summary)

    with open(RES / "wide22_items.csv", "w", encoding="utf-8", newline="\n") as f:
        wr = csv.writer(f)
        wr.writerow(["scope", "layout", "id", "category", "width", "height", "raw_bytes",
                     "candidate_label", "candidate_stream_bytes", "baseline_label",
                     "baseline_stream_bytes", "delta", "result", "roundtrip_ok",
                     "conversion_or_header_ok", "semantics"])
        for layout in LAYOUTS:
            r = reps[layout]
            for i in sorted(r.get("per_item", {})):
                info = r["per_item"][i]
                wr.writerow([r["scope"], layout, i, info["category"], info["width"],
                             info["height"], info["raw_bytes"], r["candidate_label"],
                             info["candidate_stream_bytes"], r["upstream_label"],
                             info["upstream_stream_bytes"], info["delta"], info["result"],
                             int(info["candidate_roundtrip_ok"] and info["upstream_roundtrip_ok"]),
                             int(info["conversion_ok"]), r["semantics"]])
        for lay, d in derived.items():
            for i in sorted(d["per_item"]):
                p = d["per_item"][i]
                wr.writerow(["derived_422", lay, i, p["category"], p["width"], p["height"],
                             p["raw_bytes"], "ref21yuv", p["stream_bytes"], "", "", "",
                             "win" if p["ok"] else "fail", int(p["roundtrip_ok"]),
                             int(p["header_ok"]), d["semantics"]])

    with open(RES / "wide_summary.csv", "w", encoding="utf-8", newline="\n") as f:
        wr = csv.writer(f)
        wr.writerow(["scope", "layout", "items", "raw_bytes", "pixels", "candidate_label",
                     "candidate_stream_bytes", "baseline_label", "baseline_stream_bytes",
                     "delta", "pct_vs_baseline", "wins", "ties", "losses", "bpp", "failures",
                     "semantics", "note"])
        for layout in LAYOUTS:
            r = reps[layout]
            wr.writerow([r["scope"], layout, r["items"], r["raw_bytes_total"],
                         r["pixels_total"], r["candidate_label"],
                         r["candidate_stream_bytes_total"], r["upstream_label"],
                         r["upstream_stream_bytes_total"], r["delta"], r["pct_vs_upstream"],
                         r["wins"], r["ties"], r["losses"], r["bpp_candidate"],
                         len(r["failures"]), r["semantics"], ""])
        for name, key in [("native_qp_449", "native_qp_449"),
                          ("native_qnc4_557", "native_qnc4_557"),
                          ("native_total_1006", "native_total_1006"),
                          ("conversion_133", "conversion_133"),
                          ("wide16_total_1139", "wide16_total_1139")]:
            g = groups[key]
            wr.writerow([name, "TOTAL", g["items"], g["raw_bytes"], g["pixels"],
                         "+".join(g["candidate_labels"]), g["candidate_stream_bytes"],
                         "+".join(g["upstream_labels"]), g["upstream_stream_bytes"],
                         g["delta"], g["pct_vs_upstream"], g["wins"], g["ties"], g["losses"],
                         g["bpp_candidate"], g["failures"], "", "sum of layouts"])
        for lay in ("i422", "yuva422p"):
            d = derived[lay]
            wr.writerow(["derived_422", lay, d["items"], d["raw_bytes_total"],
                         d["pixels_total"], "ref21yuv", d["candidate_stream_bytes_total"],
                         "", "", "", "", "", "", "", d["bpp"], len(d["failures"]),
                         d["semantics"], "non-native; no QOY 4:2:2 baseline"])
        wr.writerow(["derived_422", "TOTAL", derived_total["items"], derived_total["raw_bytes"],
                     derived_total["pixels"], "ref21yuv", derived_total["candidate_stream_bytes"],
                     "", "", "", "", "", "", "", derived_total["bpp"],
                     derived_total["failures"],
                     "RGB-derived i422+yuva422p; non-native; no QOY 4:2:2 baseline",
                     "sum of layouts"])

    print("checks:", json.dumps(checks, indent=1))
    print("wrote", rel(RES / "wide_summary.json"), rel(RES / "wide_summary.csv"),
          rel(RES / "wide22_items.csv"))
    if not checks["all_ok"] and not args.no_exit_nonzero:
        print("HAS_FAILURES_OR_MISMATCH", file=sys.stderr)
        return 1
    print("ALL_OK" if checks["all_ok"] else "HAS_FAILURES_OR_MISMATCH")
    return 0


if __name__ == "__main__":
    sys.exit(main())
