#!/usr/bin/env python3
"""alpha-rgba12 (task-65): read-only cost attribution for r11a10/r11a23.

Inputs (read-only):
  research/qoi-next/round11-newdata/results/r11_items.csv etc. (tracked expectations)
  bin/qoi-next-research/build-round11-newdata/raw/<id>/rgba32.raw (restored by newdata11)
  bin/qoi-next-research/build-alpha-rgba12/streams/<id>/... (actual streams built by unmodified tools)
Outputs: research/qoi-next/alpha-rgba12/results/*.csv, *.json

The Python models in rgba12_model.py are validated byte-for-byte against the
actual upstream/QNC2 streams and C++ stats before any trace is emitted. All
cost figures below are actual bit costs of those streams unless a field is
explicitly marked as a theoretical/diagnostic counterfactual.
"""
from __future__ import annotations

import collections
import csv
import hashlib
import json
import os
import sys
from datetime import datetime, timezone
from fractions import Fraction

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from rgba12_model import (  # noqa: E402
    load_raw, unpack, pack, qoi_slot, rgb_key, bucket_b,
    qoi_encode_trace, qoi_decode, qoi_cost_alloc, rgba11_encode_trace,
)

ROOT = os.path.abspath(os.path.join(HERE, "../../../.."))
WORK = os.path.join(ROOT, "research", "qoi-next", "alpha-rgba12")
RES = os.path.join(WORK, "results")
BUILD = os.path.join(ROOT, "bin/qoi-next-research/build-alpha-rgba12")
RAWROOT = os.path.join(ROOT, "bin/qoi-next-research/build-round11-newdata/raw")
TRACK = os.path.join(ROOT, "research/qoi-next/round11-newdata/results")
ITEMS = {"r11a10": {"w": 80, "h": 80, "bucket": "c256", "source_type": "open_source_app_graphics"},
         "r11a23": {"w": 96, "h": 96, "bucket": "lt64", "source_type": "software_ui_graphics"}}
PROFS = [("base", 0, "0x04"), ("b6", 6, "0x1C"), ("b8", 8, "0x24"), ("b10", 10, "0x2C")]
QOI_KIND_BITS = {"INDEX": 8, "DIFF": 8, "LUMA": 16, "RGB": 32, "RGBA": 40, "RUN": 8}
KIND_ORDER = ["INDEX", "INDEX2", "DIFF", "LUMA", "RGB", "RGBA", "REF17"]


def sha_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def load_csv_dict(path, key="id"):
    with open(path, newline="") as f:
        return {r[key]: r for r in csv.DictReader(f)}


def wcsv(name, header, rows):
    path = os.path.join(RES, name)
    with open(path, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(header)
        for r in rows:
            if isinstance(r, dict):
                w.writerow([r.get(k, "") for k in header])
            else:
                w.writerow(r)
    return path


def fnum(x, nd=6):
    if isinstance(x, Fraction):
        if x.denominator == 1:
            return str(x.numerator)
        return f"{float(x):.{nd}f}"
    if isinstance(x, float):
        return f"{x:.{nd}f}"
    return str(x)


def jnum(x):
    if isinstance(x, Fraction):
        return x.numerator if x.denominator == 1 else float(x)
    return x


def qoi_ops_rows(iid, ops, w):
    rows = []
    for oi, op in enumerate(ops):
        s, n = op["start"], op["n"]
        e = s + n - 1
        rows.append({
            "image": iid, "op_index": oi, "kind": op["kind"], "start_pixel": s, "end_pixel": e,
            "n_pixels": n, "bits": op["bits"],
            "start_y": s // w, "start_x": s % w, "end_y": e // w, "end_x": e % w,
            "crosses_row": int(s // w != e // w),
            "bytes_hex": " ".join(f"{b:02x}" for b in op["bytes"]),
        })
    return rows


def analyze_repeat_runs(iid, w, meta, groups, same, pix_cost, qoi_ops):
    n = len(same)
    assert w % 8 == 0
    runs = []
    i = 0
    while i < n:
        if not same[i]:
            i += 1
            continue
        s = i
        while i < n and same[i]:
            i += 1
        runs.append((s, i - s))
    run_index_of_pixel = {}
    for ri, (s, L) in enumerate(runs):
        for p in range(s, s + L):
            run_index_of_pixel[p] = ri
    rc_by_run = collections.defaultdict(list)
    for rc in meta["run_codes"]:
        s = rc["start_pixel"]
        assert s in run_index_of_pixel
        rc_by_run[run_index_of_pixel[s]].append(rc)
    # per-run QOI RUN code count from the actual QOI op stream
    qoi_run_codes_by_run = collections.Counter()
    for op in qoi_ops:
        if op["kind"] == "RUN":
            qoi_run_codes_by_run[run_index_of_pixel[op["start"]]] += 1
    rows = []
    for ri, (s, L) in enumerate(runs):
        covg = set()
        lost = collections.Counter()
        lost_gw8_residual_bits = 0
        lost_copy_groups = set()
        for p in range(s, s + L):
            g = groups[p // 8]
            assert g["p0"] <= p <= g["p1"]
            if g["mode"] == "RUN":
                covg.add(g["block"])
            else:
                k = p - g["p0"]
                role = g["pix_role"][k]
                lost[role] += 1
                if g["mode"] == "GW8":
                    lost_gw8_residual_bits += g["residual_bits_per_pixel"]
                if g["mode"] == "COPY_UP":
                    lost_copy_groups.add(g["block"])
        rcids = sorted({groups[b]["run_code_id"] for b in covg})
        assert all(rid is not None for rid in rcids)
        cand_codes = len(rcids)
        cand_groups = sum(meta["run_codes"][rid]["n_groups"] for rid in rcids)
        assert cand_groups == len(covg)
        qoi_codes = (L + 61) // 62
        assert qoi_codes == qoi_run_codes_by_run[ri], (iid, ri, qoi_codes, qoi_run_codes_by_run[ri])
        e = s + L - 1
        min_codes_if_cross_row = (len(covg) + 255) // 256
        extra = cand_codes - min_codes_if_cross_row
        assert extra >= 0
        rows.append({
            "image": iid, "run_id": ri, "start_pixel": s, "end_pixel": e,
            "start_y": s // w, "start_x": s % w, "end_y": e // w, "end_x": e % w,
            "rows_spanned": e // w - s // w + 1, "length": L,
            "qoi_run_codes": qoi_codes, "qoi_bits": 8 * qoi_codes,
            "candidate_run_groups": len(covg), "candidate_run_pixels": 8 * len(covg),
            "candidate_run_codes": cand_codes, "candidate_run_bits": 10 * cand_codes,
            "lost_repeats": L - 8 * len(covg),
            "lost_mask0": lost.get("REPEAT_MASK0", 0),
            "lost_gw8": lost.get("REPEAT_IN_GW8", 0),
            "lost_copyup": lost.get("REPEAT_IN_COPY_UP", 0),
            "lost_gw8_residual_bits": lost_gw8_residual_bits,
            "lost_copyup_groups": len(lost_copy_groups),
            "row_split_extra_codes": extra,
            "row_split_extra_bits": 10 * extra,
            "min_codes_if_cross_row_allowed": min_codes_if_cross_row,
            "run_code_ids": " ".join(str(x) for x in rcids),
            "covered_block_first": min(covg) if covg else "",
            "covered_block_last": max(covg) if covg else "",
            "run_only_cand_minus_qoi_bits": 10 * cand_codes - 8 * qoi_codes,
            "fully_covered": int(L == 8 * len(covg)),
        })
    return runs, rows, run_index_of_pixel


def group_pick_bits(g):
    return sum(pk["bits"] for pk in g["picks"])


def group_qoi_share(g, same, pix_cost):
    return sum((pix_cost[p] for p in range(g["p0"], g["p1"] + 1) if same[p]), Fraction(0))


def profile_accounting(meta, same, pix_cost, qwords, qrun):
    groups = meta["groups"]
    picks = [pk for g in groups for pk in g["picks"]]
    emitted = [pk for g in groups for pk in g["emitted_picks"]]
    internal = [pk for g in groups for pk in g["internal_picks"]]
    final_bits = sum(pk["bits"] for pk in picks)
    oldbest_bits = sum(pk["old_bits"] for pk in picks)
    word_savings = qwords - final_bits
    grouping = meta["payload_bits"] - (final_bits + qrun)
    comp = {"RUN": Fraction(0), "MASK_changed_side": Fraction(0), "MASK_repeat_extra": Fraction(0),
            "GW8": Fraction(0), "COPY_UP": Fraction(0)}
    for g in groups:
        pickb = group_pick_bits(g)
        share = group_qoi_share(g, same, pix_cost)
        mode = g["mode"]
        if mode == "RUN":
            comp["RUN"] += g["bits"] - share
        elif mode == "MASK":
            assert pickb == g["word_bits"] == sum(pk["bits"] for pk in g["emitted_picks"])
            comp["MASK_changed_side"] += 3 + g["changes"]
            comp["MASK_repeat_extra"] += (8 - g["changes"]) - share
        elif mode == "GW8":
            comp["GW8"] += g["bits"] - pickb - share
        elif mode == "COPY_UP":
            comp["COPY_UP"] += g["bits"] - pickb - share
        else:
            raise AssertionError(mode)
    assert sum(comp.values()) == grouping, (sum(comp.values()), grouping)
    # savings decomposed by final candidate word vs upstream QOI word
    sav_paths = collections.defaultdict(lambda: {"count": 0, "saving_bits": 0})
    for pk in picks:
        sv = pk["qoi_bits"] - pk["bits"]
        if sv <= 0:
            assert sv == 0, (pk["qoi_bits"], pk["bits"])
            continue
        if pk["kind"] == "REF17":
            path = "REF17_retained"
        elif pk["kind"] == "INDEX2":
            path = "INDEX2_from_" + pk["old_kind"]
        else:
            path = "other_" + pk["kind"]
        sav_paths[path]["count"] += 1
        sav_paths[path]["saving_bits"] += sv
    assert sum(v["saving_bits"] for v in sav_paths.values()) == word_savings
    em_q = sum(pk["qoi_bits"] for pk in emitted)
    em_f = sum(pk["bits"] for pk in emitted)
    it_q = sum(pk["qoi_bits"] for pk in internal)
    it_f = sum(pk["bits"] for pk in internal)
    assert em_q + it_q == qwords and em_f + it_f == final_bits
    # t2 evaluation stats over all changed pixels (including internal picks)
    t2hits = [pk for pk in picks if pk.get("t2_hit")]
    elig = [pk for pk in picks if pk.get("t2_hit_eligible")]
    old8 = [pk for pk in picks if pk.get("t2_hit_but_old8")]
    stats = {
        "final_bits": final_bits, "oldbest_bits": oldbest_bits,
        "word_savings_bits": word_savings, "oldbest_savings_bits": oldbest_bits - final_bits,
        "grouping_bits": grouping, "comp": comp, "sav_paths": dict(sav_paths),
        "emitted_n": len(emitted), "emitted_qoi_word_bits": em_q, "emitted_final_bits": em_f,
        "emitted_saving_bits": em_q - em_f,
        "internal_n": len(internal), "internal_qoi_word_bits": it_q, "internal_final_bits": it_f,
        "internal_saving_bits": it_q - it_f,
        "t2_hits": len(t2hits), "t2_seen_hits": sum(1 for pk in t2hits if pk.get("t2_seen_before")),
        "t2_old8": len(old8), "t2_eligible": len(elig),
        "index2_emitted": meta["stats"]["qoi_index2"],
        "index2_internal_eligible": len(elig) - meta["stats"]["qoi_index2"],
        "hits_oldbest": dict(collections.Counter(pk["old_kind"] for pk in t2hits)),
        "eligible_oldbest": dict(collections.Counter(pk["old_kind"] for pk in elig)),
    }
    return stats


def bridge_rows(iid, item, meta, qstats, prof_stats, qwords, qrun, qoi_total_bits, qoi_payload_bits,
                qoi_bytes, qoi_header_bytes=14, qoi_end_bytes=8):
    total_bits = meta["stats"]["total_bytes"] * 8
    payload_bits = meta["payload_bits"]
    net_gap = total_bits - qoi_total_bits
    payload_gap = payload_bits - qoi_payload_bits
    rows = []

    def add(section, term, classification, bits, note=""):
        bits_f = Fraction(bits)
        rows.append({
            "image": iid, "section": section, "term": term, "classification": classification,
            "bits": fnum(bits_f), "bytes": fnum(bits_f / 8),
            "share_of_net_gap_pct": ("" if classification == "reference" else f"{float(bits_f / net_gap * 100):.4f}"),
            "note": note,
        })

    add("reference", "QOI_total_bits", "reference", qoi_total_bits, "14 B QOI header + QOI payload + 8 B end marker")
    add("reference", "candidate_b8_total_bits", "reference", total_bits, "7 B QNC2 header + ceil(payload/8) + 4 B CRC")
    add("reference", "net_gap_bits", "reference", net_gap, f"net payload gap {payload_gap} bits; fixed/pad delta {net_gap - payload_gap} bits")
    add("payload_reference", "QOI_payload_bits", "reference", qoi_payload_bits,
        f"{qwords} word bits + {qrun} RUN bits ({qrun // 8} RUN codes)")
    add("payload_reference", "candidate_b8_payload_bits", "reference", payload_bits,
        f"{prof_stats['final_bits']} all-pick word bits + {qrun} QOI RUN baseline + {prof_stats['grouping_bits']} grouping")
    # word substitution
    for path in sorted(prof_stats["sav_paths"]):
        v = prof_stats["sav_paths"][path]
        add("word_substitution", path, "offset_saving", -v["saving_bits"],
            f"{v['count']} picks; QOI word -> candidate word; negative = bits saved")
    add("word_substitution", "word_substitution_subtotal", "subtotal", -prof_stats["word_savings_bits"],
        "counterfactual baseline: every changed pixel emits its chosen candidate word, incl. internal picks")
    # grouping
    comp = prof_stats["comp"]
    add("grouping", "RUN_mode_net_vs_QOI_RUN_share", "positive_cost_source" if comp["RUN"] > 0 else "offset_saving",
        comp["RUN"], "candidate RUN codes (10 bits each) minus QOI RUN share (8/n per repeated pixel)")
    add("grouping", "MASK_changed_side_prefix3_plus_mask_on", "positive_cost_source", comp["MASK_changed_side"],
        "3-bit prefix/group plus one 1-bit mask flag per changed pixel; QOI has no group header")
    add("grouping", "MASK_repeat_mask0_minus_QOI_RUN_share", "positive_cost_source" if comp["MASK_repeat_extra"] > 0 else "offset_saving",
        comp["MASK_repeat_extra"], "1 mask bit per repeat pixel inside MASK minus its QOI RUN byte share")
    add("grouping", "GW8_net_vs_picks_plus_QOI_RUN_share", "positive_cost_source" if comp["GW8"] > 0 else "offset_saving",
        comp["GW8"], "actual GW8 group cost minus baseline words for changed pixels and QOI RUN share for repeats")
    add("grouping", "COPY_UP_net_vs_picks_plus_QOI_RUN_share", "positive_cost_source" if comp["COPY_UP"] > 0 else "offset_saving",
        comp["COPY_UP"], "actual 3-bit COPY_UP group cost minus baseline words and QOI RUN share")
    add("grouping", "grouping_subtotal", "subtotal", prof_stats["grouping_bits"],
        "sum of five grouping terms = candidate payload minus all-pick word baseline and QOI RUN bits")
    # fixed overhead
    add("fixed_overhead", "QNC2_header_minus_QOI_header", "offset_saving",
        (meta["stats"]["header_bytes"] - qoi_header_bytes) * 8, f"{meta['stats']['header_bytes']} B - {qoi_header_bytes} B")
    add("fixed_overhead", "QNC2_CRC_minus_QOI_endmarker", "offset_saving",
        4 * 8 - qoi_end_bytes * 8, "4 B CRC32 - 8 B QOI end marker")
    add("fixed_overhead", "payload_zero_padding_bits", "positive_cost_source",
        meta["stats"]["pad_bits"], "QOI opcodes are byte aligned; QNC2 payload rounds up to a byte")
    add("fixed_overhead", "fixed_and_padding_subtotal", "subtotal", net_gap - payload_gap,
        "sum of header/CRC/pad terms")
    add("check", "sum_of_subtotals_equals_net_gap", "check",
        net_gap, "word substitution + grouping + fixed overhead = candidate total - QOI total")
    return rows


def main():
    os.makedirs(RES, exist_ok=True)
    items_csv = load_csv_dict(os.path.join(TRACK, "r11_items.csv"))
    cand_csv = load_csv_dict(os.path.join(TRACK, "r11_candidates_actual.csv"))
    up_csv = load_csv_dict(os.path.join(TRACK, "r11_upstream_actual.csv"))
    enc_prof_col = {"base": None, "b6": "rgba11_0x1c", "b8": "rgba11_0x24", "b10": "rgba11_0x2c"}

    verification = {"ok": True, "items": {}}
    summary = {
        "task": "task-65 / alpha-rgba12", "timeline_tree": "tree-12baf26830d48f66",
        "generated_utc": datetime.now(timezone.utc).isoformat(),
        "scope": "P0 read-only cost analysis of two RGBA11 negative items; no codec/syntax change, no performance claim, no extrapolation to the 25-item set",
        "items": {},
    }
    all_data = {}
    all_prof_rows = []
    all_t2_rows = []

    for iid, info in ITEMS.items():
        w, h = info["w"], info["h"]
        rawpath = os.path.join(RAWROOT, iid, "rgba32.raw")
        raw, pix = load_raw(rawpath, w, h)
        rawsha = sha_file(rawpath)
        exp_items = items_csv[iid]
        assert rawsha == exp_items["rgba32_sha256"] and len(raw) == int(exp_items["rgba32_bytes"])
        # QOI actual vs independent model
        qs_model, qops = qoi_encode_trace(pix, w, h)
        qpath = os.path.join(BUILD, "streams", iid, iid + ".qoi")
        qactual = open(qpath, "rb").read()
        assert qs_model == qactual and qoi_decode(qactual, w, h) == pix
        qsha = sha_file(qpath)
        assert len(qactual) == int(up_csv[iid]["qoi_bytes"]) == int(cand_csv[iid]["qoi_bytes"])
        assert qsha == up_csv[iid]["qoi_stream_sha256"] == cand_csv[iid]["qoi_stream_sha256"]
        qcnt = collections.Counter(o["kind"] for o in qops)
        qbits = collections.Counter()
        for o in qops:
            qbits[o["kind"]] += o["bits"]
        qwords = sum(o["bits"] for o in qops if o["kind"] != "RUN")
        qrun = sum(o["bits"] for o in qops if o["kind"] == "RUN")
        qpayload = sum(o["bits"] for o in qops)
        qtotal = len(qactual) * 8
        assert qpayload == (len(qactual) - 22) * 8 and qtotal == qpayload + 176
        qstart, qprop, pix_cost, pix_kind, pix_opidx = qoi_cost_alloc(qops, w)
        assert sum(qprop) == qpayload and sum(qstart) == qpayload
        assert sum(qbits.values()) == qpayload
        # same-to-prev pixels
        same = []
        prev = 0x000000FF
        for v in pix:
            same.append(v == prev)
            prev = v
        assert all((pix_kind[i] == "RUN") == same[i] for i in range(w * h))
        same_count = sum(same)
        changed_count = w * h - same_count
        # QOI ops CSVs
        qrows = qoi_ops_rows(iid, qops, w)
        runops = [r for r in qrows if r["kind"] == "RUN"]
        for j, r in enumerate(runops):
            r["run_op_index"] = j
        wcsv("qoi_ops_" + iid + ".csv", list(qrows[0].keys()), qrows)
        wcsv("qoi_run_ops_" + iid + ".csv",
             ["image", "run_op_index", "op_index", "start_pixel", "end_pixel", "n_pixels", "bits",
              "start_y", "start_x", "end_y", "end_x", "crosses_row"],
             [{k: r[k] for k in ["image", "run_op_index", "op_index", "start_pixel", "end_pixel", "n_pixels", "bits",
                                  "start_y", "start_x", "end_y", "end_x", "crosses_row"]} for r in runops])

        # RGBA11 actual vs model, C++ stats check, tracked expectation check
        data = {"iid": iid, "w": w, "h": h, "raw": raw, "pix": pix, "rawsha": rawsha,
                "qops": qops, "qpath": qpath, "qsha": qsha, "qwords": qwords, "qrun": qrun,
                "qpayload": qpayload, "qtotal": qtotal, "same": same, "pix_cost": pix_cost,
                "qstart": qstart, "qprop": qprop, "profiles": {}, "qcnt": qcnt, "qbits": qbits,
                "same_count": same_count, "changed_count": changed_count}
        iv = {"bucket": info["bucket"], "source_type": info["source_type"], "width": w, "height": h,
              "pixels": w * h, "raw_bytes": len(raw), "raw_sha256": rawsha,
              "raw_matches_r11_items_csv": True,
              "qoi": {"bytes": len(qactual), "sha256": qsha, "matches_tracked_bytes": True,
                      "matches_tracked_sha": True, "roundtrip_exact_python": True,
                      "ops": dict(qcnt), "bits": dict(qbits), "payload_bits": qpayload,
                      "word_bits": qwords, "run_bits": qrun}, "profiles": {}}
        for name, b, flags in PROFS:
            model_stream, meta = rgba11_encode_trace(pix, w, h, b)
            spath = os.path.join(BUILD, "streams", iid, iid + "." + name + ".qnc2")
            actual = open(spath, "rb").read()
            assert model_stream == actual, (iid, name)
            enc = json.load(open(os.path.join(BUILD, "logs", iid + "." + name + ".encode.json")))
            dec = json.load(open(os.path.join(BUILD, "logs", iid + "." + name + ".decode.json")))
            assert enc["ok"] and enc["stats"] == meta["stats"] and enc["stream_bytes"] == len(actual)
            assert dec["ok"]
            decraw = open(os.path.join(BUILD, "tmp", iid, iid + "." + name + ".dec.raw"), "rb").read()
            assert decraw == raw
            stream_sha = sha_file(spath)
            exp_ok = True
            if enc_prof_col[name] is not None:
                col = enc_prof_col[name]
                assert int(cand_csv[iid][col + "_bytes"]) == len(actual)
                assert cand_csv[iid][col + "_stream_sha256"] == stream_sha
                assert int(cand_csv[iid][col + "_delta_bytes_vs_qoi"]) == len(actual) - len(qactual)
            stats = meta["stats"]
            data["profiles"][name] = {"meta": meta, "stream": actual, "sha": stream_sha, "stats": stats}
            iv["profiles"][name] = {
                "bytes": len(actual), "sha256": stream_sha, "matches_tracked": exp_ok,
                "model_byte_exact": True, "cpp_stats_equal_model": True, "roundtrip_exact": True,
                "header_bytes": stats["header_bytes"], "payload_bits": stats["payload_bits"],
                "payload_bytes": stats["payload_bytes"], "pad_bits": stats["pad_bits"],
                "total_bytes": stats["total_bytes"], "delta_bytes_vs_qoi": len(actual) - len(qactual),
            }
        # b8 analyses
        meta8 = data["profiles"]["b8"]["meta"]
        groups = meta8["groups"]
        blocks = {g["block"]: g for g in groups}
        assert len(groups) == w * h // 8 and all(g["block"] == i for i, g in enumerate(groups))
        runs, run_rows, run_index = analyze_repeat_runs(iid, w, meta8, groups, same, pix_cost, qops)
        data["runs"] = runs
        data["run_rows"] = run_rows
        # global linear pure group equality (W%8=0 -> row boundary does not lose coverage)
        pureglob = set()
        for s, L in runs:
            for blk in range((s + 7) // 8, (s + L) // 8):
                pureglob.add(blk)
        actualpure = {g["block"] for g in groups if g["mode"] == "RUN"}
        assert pureglob == actualpure
        # candidate RUN code CSV + hist
        rcrows = []
        for rc in meta8["run_codes"]:
            s = rc["start_pixel"]
            e = s + rc["n_groups"] * 8 - 1
            bi0, bi1 = rc["start_block"], rc["start_block"] + rc["n_groups"] - 1
            rcrows.append({
                "image": iid, "run_code_id": rc["id"], "start_block": bi0, "end_block": bi1,
                "n_groups": rc["n_groups"], "bits": rc["bits"], "start_pixel": s, "end_pixel": e,
                "start_y": s // w, "start_x": s % w, "end_y": e // w, "end_x": e % w,
                "rows_spanned": e // w - s // w + 1,
            })
        assert all(r["rows_spanned"] == 1 for r in rcrows)
        wcsv("candidate_run_codes_" + iid + ".csv", list(rcrows[0].keys()), rcrows)
        # profile accounting all profiles
        accs = {}
        prof_rows = []
        for name, b, flags in PROFS:
            meta = data["profiles"][name]["meta"]
            stats = meta["stats"]
            acc = profile_accounting(meta, same, pix_cost, qwords, qrun)
            accs[name] = acc
            c = acc["comp"]
            sp = acc["sav_paths"]
            def pathcnt(p):
                return sp.get(p, {}).get("count", 0)
            def pathsave(p):
                return sp.get(p, {}).get("saving_bits", 0)
            prof_rows.append({
                "image": iid, "profile": name, "b": b, "flags": flags,
                "total_bytes": stats["total_bytes"], "header_bytes": stats["header_bytes"],
                "payload_bits": stats["payload_bits"], "payload_bytes": stats["payload_bytes"],
                "pad_bits": stats["pad_bits"],
                "delta_bytes_vs_qoi": stats["total_bytes"] - len(qactual),
                "payload_delta_bits_vs_qoi": stats["payload_bits"] - qpayload,
                "qoi_word_bits": qwords, "qoi_run_bits": qrun,
                "final_pick_bits_all_changed": acc["final_bits"],
                "oldbest_bits_all_changed": acc["oldbest_bits"],
                "word_savings_bits_vs_qoi": acc["word_savings_bits"],
                "oldbest_savings_bits": acc["oldbest_savings_bits"],
                "REF17_retained_count": pathcnt("REF17_retained"),
                "REF17_retained_saving_bits": pathsave("REF17_retained"),
                "INDEX2_count": sum(v["count"] for k, v in sp.items() if k.startswith("INDEX2_")),
                "INDEX2_saving_bits": sum(v["saving_bits"] for k, v in sp.items() if k.startswith("INDEX2_")),
                "INDEX2_from_REF17_count": pathcnt("INDEX2_from_REF17"),
                "INDEX2_from_REF17_saving_bits": pathsave("INDEX2_from_REF17"),
                "INDEX2_from_RGBA_count": pathcnt("INDEX2_from_RGBA"),
                "INDEX2_from_RGBA_saving_bits": pathsave("INDEX2_from_RGBA"),
                "INDEX2_from_RGB_count": pathcnt("INDEX2_from_RGB"),
                "INDEX2_from_RGB_saving_bits": pathsave("INDEX2_from_RGB"),
                "INDEX2_from_LUMA_count": pathcnt("INDEX2_from_LUMA"),
                "INDEX2_from_LUMA_saving_bits": pathsave("INDEX2_from_LUMA"),
                "emitted_picks_n": acc["emitted_n"],
                "emitted_qoi_word_bits": acc["emitted_qoi_word_bits"],
                "emitted_final_bits": acc["emitted_final_bits"],
                "emitted_savings_bits": acc["emitted_saving_bits"],
                "internal_picks_n": acc["internal_n"],
                "internal_qoi_word_bits": acc["internal_qoi_word_bits"],
                "internal_final_bits": acc["internal_final_bits"],
                "internal_savings_bits": acc["internal_saving_bits"],
                "grouping_contribution_bits": acc["grouping_bits"],
                "grouping_RUN_bits": fnum(c["RUN"]),
                "grouping_MASK_changed_side_bits": fnum(c["MASK_changed_side"]),
                "grouping_MASK_repeat_extra_bits": fnum(c["MASK_repeat_extra"]),
                "grouping_GW8_bits": fnum(c["GW8"]),
                "grouping_COPY_UP_bits": fnum(c["COPY_UP"]),
                "t2_hits_total": acc["t2_hits"], "t2_hits_seen_before": acc["t2_seen_hits"],
                "t2_hits_old8": acc["t2_old8"], "t2_eligible": acc["t2_eligible"],
                "INDEX2_emitted": acc["index2_emitted"],
                "INDEX2_internal_eligible": acc["index2_internal_eligible"],
            })
        all_prof_rows.extend(prof_rows)
        data["accs"] = accs
        # t2 hits CSV
        t2rows = []
        cnt = collections.Counter(pix)
        for name, b, flags in PROFS:
            acc = accs[name]
            bucketmap = collections.defaultdict(list)
            if b > 0:
                for v, c in cnt.items():
                    bucketmap[bucket_b(v, b)].append((v, c))
            multi = sum(1 for x in bucketmap.values() if len(x) > 1)
            t2rows.append({
                "image": iid, "profile": name, "b": b, "flags": flags,
                "hits_total": acc["t2_hits"], "hits_seen_before": acc["t2_seen_hits"],
                "hits_old8": acc["t2_old8"], "hits_eligible": acc["t2_eligible"],
                "INDEX2_emitted": acc["index2_emitted"], "INDEX2_internal_eligible": acc["index2_internal_eligible"],
                "hits_oldbest_INDEX": acc["hits_oldbest"].get("INDEX", 0),
                "hits_oldbest_DIFF": acc["hits_oldbest"].get("DIFF", 0),
                "hits_oldbest_REF17": acc["hits_oldbest"].get("REF17", 0),
                "hits_oldbest_RGBA": acc["hits_oldbest"].get("RGBA", 0),
                "hits_oldbest_RGB": acc["hits_oldbest"].get("RGB", 0),
                "hits_oldbest_LUMA": acc["hits_oldbest"].get("LUMA", 0),
                "eligible_oldbest_REF17": acc["eligible_oldbest"].get("REF17", 0),
                "eligible_oldbest_RGBA": acc["eligible_oldbest"].get("RGBA", 0),
                "eligible_oldbest_RGB": acc["eligible_oldbest"].get("RGB", 0),
                "eligible_oldbest_LUMA": acc["eligible_oldbest"].get("LUMA", 0),
                "t2_slots": (1 << b) if b > 0 else 0,
                "distinct_rgba_values": len(cnt),
                "occupied_buckets": len(bucketmap),
                "multi_color_buckets": multi,
                "colors_in_multi_color_buckets": sum(len(x) for x in bucketmap.values() if len(x) > 1),
                "max_colors_per_bucket": max((len(x) for x in bucketmap.values()), default=0),
            })
        all_t2_rows.extend(t2rows)
        # format ledger all profiles
        for name, b, flags in PROFS:
            meta = data["profiles"][name]["meta"]; stats = meta["stats"]
            grow = []
            def add(section, item, count, bits, note=""):
                grow.append({"image": iid, "profile": name, "flags": flags, "section": section, "item": item,
                             "count": count, "bits": fnum(Fraction(bits)), "bytes": fnum(Fraction(bits) / 8), "note": note})
            add("container", "QNC2 header", 1, stats["header_bytes"] * 8, f"{stats['header_bytes']} B")
            add("container", "CRC32 trailer", 1, 32, "4 B")
            add("container", "payload zero padding", 1, stats["pad_bits"], f"ceil(payload_bits/8)*8-payload_bits")
            add("RUN", "2-bit prefix", stats["run_codes"], 2 * stats["run_codes"], f"{stats['run_codes']} codes")
            add("RUN", "8-bit count-minus-1", stats["run_codes"], 8 * stats["run_codes"], f"{stats['run_codes']} codes")
            add("COPY_UP", "3-bit prefix", stats["copy_up_groups"], 3 * stats["copy_up_groups"], "whole group")
            add("GW8", "1-bit prefix", stats["gw8_groups"], stats["gw8_groups"], "")
            add("GW8", "4 x 3-bit widths", stats["gw8_groups"], 12 * stats["gw8_groups"], "")
            resbits = sum(g["residual_bits"] for g in meta["groups"] if g["mode"] == "GW8")
            assert resbits == stats["gw8_bits"] - 13 * stats["gw8_groups"]
            add("GW8", "pixel-interleaved residuals", stats["gw8_groups"], resbits, "8 pixels x sum widths")
            maskg = [g for g in meta["groups"] if g["mode"] == "MASK"]
            add("MASK", "3-bit prefix", len(maskg), 3 * len(maskg), "")
            add("MASK", "mask=1 bits (changed pixels)", sum(g["changes"] for g in maskg), sum(g["changes"] for g in maskg), "")
            add("MASK", "mask=0 bits (repeat pixels)", sum(8 - g["changes"] for g in maskg), sum(8 - g["changes"] for g in maskg), "")
            kb = {"INDEX": 8, "DIFF": 8, "LUMA": 16, "RGB": 32, "RGBA": 40, "REF17": 17, "INDEX2": 4 + b}
            for k in KIND_ORDER:
                c = meta["emitted_counts"].get(k, 0)
                if c:
                    add("MASK", "word:" + k, c, c * kb[k], f"{kb[k]} bits/word; emitted in MASK groups")
            add("TAIL", "raw tail pixels", stats["raw_tail_pixels"], stats["tail_bits"], "W%8=0 -> none")
            assert sum(0 for _ in []) == 0
            ledger_sum_bits = stats["total_bytes"] * 8
            comp_sum = sum(Fraction(r["bits"]) for r in grow)
            assert comp_sum == ledger_sum_bits, (iid, name, comp_sum, ledger_sum_bits)
            data.setdefault("format_rows", []).extend(grow)
        # QOI format ledger rows
        qled = []
        def addq(section, item, count, bits, note=""):
            qled.append({"image": iid, "profile": "qoi", "flags": "", "section": section, "item": item,
                         "count": count, "bits": fnum(Fraction(bits)), "bytes": fnum(Fraction(bits) / 8), "note": note})
        addq("container", "QOI header (qoif,width,height,channels,colorspace)", 1, 112, "14 B")
        for k in ["INDEX", "DIFF", "LUMA", "RGB", "RGBA", "RUN"]:
            c = qcnt.get(k, 0)
            if c:
                addq("payload", "op:" + k, c, c * QOI_KIND_BITS[k], f"{QOI_KIND_BITS[k]} bits/op")
        addq("container", "QOI end marker", 1, 64, "8 B")
        assert sum(Fraction(r["bits"]) for r in qled) == len(qactual) * 8
        data["format_rows"].extend(qled)
        # block-level rows (b8)
        brows = []
        qops_start_by_block = collections.defaultdict(collections.Counter)
        for op in qops:
            qops_start_by_block[op["start"] // 8][op["kind"]] += 1
        for g in groups:
            pickb = group_pick_bits(g)
            share = group_qoi_share(g, same, pix_cost)
            baseline = pickb + share
            kinds = collections.Counter(pk["kind"] for pk in g["picks"])
            mask_on = g["changes"]
            mask_off = 8 - mask_on
            qstr = ";".join(f"{k}:{v}" for k, v in sorted(qops_start_by_block.get(g["block"], {}).items()))
            brows.append({
                "image": iid, "block": g["block"], "y": g["y"], "g": g["g"], "x0": g["x0"], "x1": g["x1"],
                "p0": g["p0"], "p1": g["p1"], "mode": g["mode"], "changes": g["changes"], "repeats": mask_off,
                "mask_hex": f"0x{g['mask']:02x}",
                "width_r": g["widths"][0], "width_g": g["widths"][1], "width_b": g["widths"][2], "width_a": g["widths"][3],
                "prefix_bits": g["prefix_bits"], "width_bits": g["width_bits"], "residual_bits": g["residual_bits"],
                "mask_on_bits": g["changes"] if g["mode"] == "MASK" else 0,
                "mask_off_bits": mask_off if g["mode"] == "MASK" else 0,
                "word_bits": g["word_bits"], "run_code_id": g["run_code_id"] if g["run_code_id"] is not None else "",
                "candidate_bits_amortized": fnum(g["bits"]), "candidate_bits_start": fnum(g["bits_start"]),
                "picks_final_bits": pickb, "qoi_word_bits_changed": sum(pk["qoi_bits"] for pk in g["picks"]),
                "qoi_run_share_repeats": fnum(share), "baseline_bits": fnum(baseline),
                "qoi_bits_amortized": fnum(qprop[g["block"]]), "qoi_bits_start": qstart[g["block"]],
                "grouping_delta_bits": fnum(g["bits"] - baseline),
                "delta_vs_qoi_amortized_bits": fnum(g["bits"] - qprop[g["block"]]),
                "delta_vs_qoi_start_bits": g["bits_start"] - qstart[g["block"]],
                "qoi_ops_starting_here": qstr,
                "candidate_pick_kinds": ";".join(f"{k}:{v}" for k, v in sorted(kinds.items())),
            })
        wcsv("blocks_" + iid + "_b8.csv", list(brows[0].keys()), brows)
        # closure assertions for block table
        assert sum((g["bits"] for g in groups), Fraction(0)) == data["profiles"]["b8"]["stats"]["payload_bits"]
        assert sum((qprop[g["block"]] for g in groups), Fraction(0)) == qpayload
        assert sum(g["bits_start"] for g in groups) == data["profiles"]["b8"]["stats"]["payload_bits"]
        assert sum(qstart) == qpayload
        assert sum((group_pick_bits(g) + group_qoi_share(g, same, pix_cost) for g in groups), Fraction(0)) == accs["b8"]["final_bits"] + qrun
        # aggregate by mode and signature
        modemap = collections.defaultdict(lambda: {"blocks": 0, "changed": 0, "repeats": 0,
                                                  "cand": Fraction(0), "qoi_prop": Fraction(0), "baseline": Fraction(0),
                                                  "qoi_start": 0, "cand_start": 0})
        sigmap = collections.defaultdict(lambda: {"blocks": 0, "cand": Fraction(0), "qoi_prop": Fraction(0), "baseline": Fraction(0)})
        for g in groups:
            pickb = group_pick_bits(g); share = group_qoi_share(g, same, pix_cost); baseline = pickb + share
            m = modemap[g["mode"]]
            m["blocks"] += 1; m["changed"] += g["changes"]; m["repeats"] += 8 - g["changes"]
            m["cand"] += g["bits"]; m["qoi_prop"] += qprop[g["block"]]; m["baseline"] += baseline
            m["qoi_start"] += qstart[g["block"]]; m["cand_start"] += g["bits_start"]
            sg = sigmap[(g["mode"], g["changes"], 8 - g["changes"])]
            sg["blocks"] += 1; sg["cand"] += g["bits"]; sg["qoi_prop"] += qprop[g["block"]]; sg["baseline"] += baseline
        mode_rows = []
        for mode in ["RUN", "COPY_UP", "GW8", "MASK"]:
            m = modemap[mode]
            mode_rows.append({
                "image": iid, "mode": mode, "blocks": m["blocks"], "changed_pixels": m["changed"],
                "repeat_pixels": m["repeats"], "candidate_bits": fnum(m["cand"]),
                "qoi_bits_amortized": fnum(m["qoi_prop"]), "qoi_bits_start": m["qoi_start"],
                "candidate_bits_start": m["cand_start"],
                "pick_bits_changed": fnum(m["baseline"] - sum((group_qoi_share(g, same, pix_cost) for g in groups if g["mode"] == mode), Fraction(0))),
                "qoi_run_share_repeats": fnum(sum((group_qoi_share(g, same, pix_cost) for g in groups if g["mode"] == mode), Fraction(0))),
                "baseline_bits": fnum(m["baseline"]), "grouping_delta_bits": fnum(m["cand"] - m["baseline"]),
                "delta_vs_qoi_amortized_bits": fnum(m["cand"] - m["qoi_prop"]),
            })
        tot = {k: sum(m[k] for m in modemap.values()) for k in ["blocks", "changed", "repeats", "cand", "qoi_prop", "baseline", "qoi_start", "cand_start"]}
        mode_rows.append({"image": iid, "mode": "TOTAL", "blocks": tot["blocks"], "changed_pixels": tot["changed"],
                          "repeat_pixels": tot["repeats"], "candidate_bits": fnum(tot["cand"]),
                          "qoi_bits_amortized": fnum(tot["qoi_prop"]), "qoi_bits_start": tot["qoi_start"],
                          "candidate_bits_start": tot["cand_start"],
                          "pick_bits_changed": fnum(sum(group_pick_bits(g) for g in groups)),
                          "qoi_run_share_repeats": fnum(sum(group_qoi_share(g, same, pix_cost) for g in groups)),
                          "baseline_bits": fnum(tot["baseline"]), "grouping_delta_bits": fnum(tot["cand"] - tot["baseline"]),
                          "delta_vs_qoi_amortized_bits": fnum(tot["cand"] - tot["qoi_prop"])})
        wcsv("block_sums_by_mode_" + iid + "_b8.csv", list(mode_rows[0].keys()), mode_rows)
        payload_delta = data["profiles"]["b8"]["stats"]["payload_bits"] - qpayload
        sig_rows = []
        for (mode, changes, repeats), v in sorted(sigmap.items(), key=lambda kv: -kv[1]["cand"] + kv[1]["qoi_prop"]):
            sig_rows.append({
                "image": iid, "mode": mode, "changes": changes, "repeats": repeats, "blocks": v["blocks"],
                "candidate_bits": fnum(v["cand"]), "qoi_bits_amortized": fnum(v["qoi_prop"]),
                "delta_vs_qoi_bits": fnum(v["cand"] - v["qoi_prop"]),
                "pct_of_payload_delta": f"{float((v['cand'] - v['qoi_prop']) / payload_delta * 100):.4f}",
                "grouping_delta_bits": fnum(v["cand"] - v["baseline"]),
                "pct_of_grouping_effect": f"{float((v['cand'] - v['baseline']) / accs['b8']['grouping_bits'] * 100):.4f}",
            })
        wcsv("block_signature_summary_" + iid + "_b8.csv", list(sig_rows[0].keys()), sig_rows)
        # top blocks
        toprows = []
        for listname, keyfn, reverse in [
            ("top_positive_vs_qoi_amortized", lambda r: float(Fraction(r["delta_vs_qoi_amortized_bits"])), True),
            ("top_negative_savings_vs_qoi_amortized", lambda r: float(Fraction(r["delta_vs_qoi_amortized_bits"])), False),
            ("top_positive_grouping_delta", lambda r: float(Fraction(r["grouping_delta_bits"])), True),
        ]:
            chosen = sorted(brows, key=keyfn, reverse=reverse)[:15]
            for rank, r in enumerate(chosen, 1):
                q = dict(r); q["list"] = listname; q["rank"] = rank
                toprows.append(q)
        wcsv("top_blocks_" + iid + "_b8.csv", ["list", "rank"] + list(brows[0].keys()), toprows)
        # blocks across profiles bits
        block_comp_rows = []
        mode_consistent = True
        for g in groups:
            row = {"image": iid, "block": g["block"], "y": g["y"], "g": g["g"], "x0": g["x0"], "x1": g["x1"],
                   "p0": g["p0"], "p1": g["p1"], "mode_b8": g["mode"]}
            ms = set()
            for name, b, flags in PROFS:
                gg = data["profiles"][name]["meta"]["groups"][g["block"]]
                row[name + "_bits"] = fnum(gg["bits"])
                row[name + "_mode"] = gg["mode"]
                ms.add(gg["mode"])
            row["mode_consistent_all_profiles"] = int(len(ms) == 1)
            if len(ms) != 1:
                mode_consistent = False
            block_comp_rows.append(row)
        data["mode_consistent_all_profiles"] = mode_consistent
        wcsv("block_profile_bits_" + iid + ".csv", list(block_comp_rows[0].keys()), block_comp_rows)
        # bridge b8
        bridge = bridge_rows(iid, info, meta8, None, accs["b8"], qwords, qrun, qtotal, qpayload, len(qactual))
        wcsv("cost_bridge_tmp.csv", list(bridge[0].keys()), bridge) if False else None
        data["bridge"] = bridge
        # grouping breakdown rows
        gr_rows = []
        comp = accs["b8"]["comp"]
        for mode in ["RUN", "COPY_UP", "GW8", "MASK"]:
            m = modemap[mode]
            gr_rows.append({
                "image": iid, "mode": mode, "blocks": m["blocks"], "changed_pixels": m["changed"],
                "repeat_pixels": m["repeats"], "actual_bits": fnum(m["cand"]),
                "pick_bits_changed": fnum(m["baseline"] - sum((group_qoi_share(g, same, pix_cost) for g in groups if g["mode"] == mode), Fraction(0))),
                "qoi_run_share_repeats": fnum(sum((group_qoi_share(g, same, pix_cost) for g in groups if g["mode"] == mode), Fraction(0))),
                "baseline_bits": fnum(m["baseline"]), "grouping_contribution_bits": fnum(m["cand"] - m["baseline"]),
                "share_of_net_gap_pct": f"{float((m['cand'] - m['baseline']) / (meta8['stats']['total_bytes'] * 8 - qtotal) * 100):.4f}",
            })
        data["grouping_rows"] = gr_rows
        # pixel status b8 (old color table status; identical state for all profiles)
        picks8 = [pk for g in groups for pk in g["picks"]]
        statusRows = []
        for status, pred in [("INDEX8_color_hit", lambda pk: pk["old_kind"] == "INDEX"),
                             ("collision_miss_overwrite", lambda pk: pk["old_kind"] != "INDEX" and pk["color_collision"]),
                             ("cold_miss_unseen_slot", lambda pk: pk["old_kind"] != "INDEX" and not pk["color_collision"])]:
            ps = [pk for pk in picks8 if pred(pk)]
            statusRows.append({
                "image": iid, "status": status, "changed_pixels": len(ps),
                "qoi_word_bits": sum(pk["qoi_bits"] for pk in ps),
                "final_pick_bits": sum(pk["bits"] for pk in ps),
                "savings_bits": sum(pk["qoi_bits"] - pk["bits"] for pk in ps),
                "t2_hit": sum(1 for pk in ps if pk["t2_hit"]),
                "t2_eligible": sum(1 for pk in ps if pk["t2_hit_eligible"]),
                "INDEX2_final_count": sum(1 for pk in ps if pk["kind"] == "INDEX2"),
                "old_kinds": ";".join(f"{k}:{v}" for k, v in sorted(collections.Counter(pk["old_kind"] for pk in ps).items())),
                "final_kinds": ";".join(f"{k}:{v}" for k, v in sorted(collections.Counter(pk["kind"] for pk in ps).items())),
            })
        # verify partition
        assert sum(r["changed_pixels"] for r in statusRows) == len(picks8) == changed_count
        wcsv("pixel_status_" + iid + "_b8.csv", list(statusRows[0].keys()), statusRows)
        data["status_rows"] = statusRows
        # hash collision summary and color frequency
        rgbcnt = collections.Counter((v >> 8) for v in pix)
        slots = collections.defaultdict(list)
        for v, c in cnt.items():
            slots[qoi_slot(v)].append((v, c))
        hkeys = collections.defaultdict(list)
        for rgb, c in rgbcnt.items():
            hkeys[rgb_key((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255)].append((rgb, c))
        coll_rows = []
        def addcoll(space, values, buckets, slots_total):
            multi = [x for x in buckets.values() if len(x) > 1]
            coll_rows.append({"image": iid, "space": space, "distinct_values": len(values), "slots_total": slots_total,
                              "occupied_slots": len(buckets), "multi_value_slots": len(multi),
                              "values_in_multi_value_slots": sum(len(x) for x in multi),
                              "max_values_per_slot": max((len(x) for x in buckets.values()), default=0)})
        addcoll("color64_RGBA", cnt, slots, 64)
        addcoll("hint64_RGB", rgbcnt, hkeys, 64)
        t2buckets = {}
        for b in (6, 8, 10):
            bm = collections.defaultdict(list)
            for v, c in cnt.items():
                bm[bucket_b(v, b)].append((v, c))
            t2buckets[b] = bm
            addcoll("t2_%d" % b, cnt, bm, 1 << b)
        # color stats from b8 trace
        cstats = collections.defaultdict(collections.Counter)
        for pk in picks8:
            v = pix[pk["pixel_index"]]
            s = cstats[v]
            s["changed"] += 1; s["qoi_bits"] += pk["qoi_bits"]; s["final_bits"] += pk["bits"]
            s["final_" + pk["kind"]] += 1; s["old_" + pk["old_kind"]] += 1
            if pk.get("t2_hit"): s["t2_hit"] += 1
            if pk.get("t2_hit_eligible"): s["eligible"] += 1
            if pk["old_kind"] == "INDEX":
                s["index_hit"] += 1
            elif pk["color_collision"]:
                s["collision"] += 1
            else:
                s["cold"] += 1
        emitted_index2_by_color = collections.Counter(pix[pk["pixel_index"]] for pk in picks8
                                                       if pk["kind"] == "INDEX2" and pk["emitted"])
        cf_rows = []
        for rank, (v, c) in enumerate(sorted(cnt.items(), key=lambda kv: (-kv[1], kv[0])), 1):
            r, g, bl, a = unpack(v)
            sl = qoi_slot(v)
            s = cstats[v]
            slot_others = [(x, cx) for x, cx in slots[sl] if x != v]
            topother = max(slot_others, key=lambda x: x[1])[0] if slot_others else None
            key = rgb_key(r, g, bl)
            row = {
                "image": iid, "rank": rank, "value_hex": f"{v:08x}", "R": r, "G": g, "B": bl, "A": a,
                "pixel_count": c, "pixel_pct": f"{100.0 * c / len(pix):.4f}",
                "changed_count": s["changed"], "repeat_count": c - s["changed"],
                "qoi_slot": sl, "slot_distinct_colors": len(slots[sl]),
                "slot_pixel_total": sum(cx for _, cx in slots[sl]),
                "slot_other_distinct": len(slot_others),
                "top_slot_other_hex": f"{topother:08x}" if topother is not None else "",
                "rgb_key": key, "hint_key_distinct_rgb": len(hkeys[key]),
                "hint_key_pixel_total": sum(cx for _, cx in hkeys[key]),
                "qoi_word_bits_changed": s["qoi_bits"], "final_pick_bits_changed": s["final_bits"],
                "saving_bits_changed": s["qoi_bits"] - s["final_bits"],
                "INDEX8_count": s["old_INDEX"], "INDEX2_count": s["final_INDEX2"],
                "REF17_final_count": s["final_REF17"], "REF17_oldbest_count": s["old_REF17"],
                "RGBA_final_count": s["final_RGBA"], "RGB_final_count": s["final_RGB"],
                "LUMA_final_count": s["final_LUMA"], "DIFF_final_count": s["final_DIFF"],
                "t2_hit_b8": s["t2_hit"], "t2_eligible_b8": s["eligible"],
                "INDEX2_emitted_b8": emitted_index2_by_color[v],
                "collision_miss_count": s["collision"], "cold_miss_count": s["cold"],
            }
            for b in (6, 8, 10):
                row["t2_%d_bucket" % b] = bucket_b(v, b)
                row["t2_%d_bucket_distinct_colors" % b] = len(t2buckets[b][bucket_b(v, b)])
            cf_rows.append(row)
        assert sum(r["changed_count"] for r in cf_rows) == changed_count
        data["cf_rows"] = cf_rows
        data["coll_rows"] = coll_rows
        # summary per item
        net_gap = data["profiles"]["b8"]["stats"]["total_bytes"] * 8 - qtotal
        assert net_gap == accs["b8"]["grouping_bits"] - accs["b8"]["word_savings_bits"] + (meta8["stats"]["header_bytes"] + 4) * 8 + meta8["stats"]["pad_bits"] - 176
        maxpos = max(brows, key=lambda r: float(Fraction(r["delta_vs_qoi_amortized_bits"])))
        top_pos_rows = sorted(brows, key=lambda r: float(Fraction(r["delta_vs_qoi_amortized_bits"])), reverse=True)
        top10_pos_sum = sum(Fraction(r["delta_vs_qoi_amortized_bits"]) for r in top_pos_rows[:10])
        summary["items"][iid] = {
            "width": w, "height": h, "pixels": w * h, "bucket": info["bucket"], "source_type": info["source_type"],
            "raw_sha256": rawsha, "same_repeat_pixels": same_count, "changed_pixels": changed_count,
            "qoi": {"bytes": len(qactual), "sha256": qsha, "total_bits": qtotal, "payload_bits": qpayload,
                    "word_bits": qwords, "run_bits": qrun, "run_codes": qcnt["RUN"],
                    "op_counts": dict(qcnt), "op_bits": dict(qbits)},
            "profiles": {name: {"bytes": data["profiles"][name]["stats"]["total_bytes"],
                                "delta_bytes_vs_qoi": data["profiles"][name]["stats"]["total_bytes"] - len(qactual),
                                "payload_bits": data["profiles"][name]["stats"]["payload_bits"],
                                "pad_bits": data["profiles"][name]["stats"]["pad_bits"],
                                "mode_counts": data["profiles"][name]["meta"]["mode_counts"],
                                "run_codes": data["profiles"][name]["stats"]["run_codes"],
                                "emitted_counts": data["profiles"][name]["meta"]["emitted_counts"]}
                          for name, b, flags in PROFS},
            "b8": {
                "total_bytes": data["profiles"]["b8"]["stats"]["total_bytes"],
                "total_bits": data["profiles"]["b8"]["stats"]["total_bytes"] * 8,
                "header_bytes": data["profiles"]["b8"]["stats"]["header_bytes"],
                "payload_bits": data["profiles"]["b8"]["stats"]["payload_bits"],
                "payload_bytes": data["profiles"]["b8"]["stats"]["payload_bytes"],
                "pad_bits": data["profiles"]["b8"]["stats"]["pad_bits"],
                "net_gap_bits": net_gap, "net_gap_bytes": net_gap // 8,
                "payload_gap_bits": accs["b8"]["grouping_bits"] - accs["b8"]["word_savings_bits"],
                "word_savings_bits": accs["b8"]["word_savings_bits"],
                "grouping_bits": jnum(accs["b8"]["grouping_bits"]),
                "grouping_components": {k: jnum(v) for k, v in accs["b8"]["comp"].items()},
                "savings_by_path": accs["b8"]["sav_paths"],
                "emitted_savings_bits": accs["b8"]["emitted_saving_bits"],
                "internal_savings_bits": accs["b8"]["internal_saving_bits"],
                "fixed_pad_delta_bits": net_gap - (accs["b8"]["grouping_bits"] - accs["b8"]["word_savings_bits"]),
                "multiplier_vs_net_gap_pct": {
                    "MASK_changed_side": float(accs["b8"]["comp"]["MASK_changed_side"] / net_gap * 100),
                    "RUN": float(accs["b8"]["comp"]["RUN"] / net_gap * 100),
                    "MASK_repeat_extra": float(accs["b8"]["comp"]["MASK_repeat_extra"] / net_gap * 100),
                    "word_savings": float(-accs["b8"]["word_savings_bits"] / net_gap * 100),
                    "GW8": float(accs["b8"]["comp"]["GW8"] / net_gap * 100),
                    "COPY_UP": float(accs["b8"]["comp"]["COPY_UP"] / net_gap * 100),
                    "fixed_pad": float((net_gap - (accs["b8"]["grouping_bits"] - accs["b8"]["word_savings_bits"])) / net_gap * 100),
                },
                "run_stats": None, "t2": None, "top_blocks": None,
            },
        }
        # run aggregates
        def agg_runs(pred):
            rr = [r for r in run_rows if pred(r)]
            return {"runs": len(rr), "pixels": sum(r["length"] for r in rr),
                    "qoi_codes": sum(r["qoi_run_codes"] for r in rr), "qoi_bits": sum(r["qoi_bits"] for r in rr),
                    "candidate_groups": sum(r["candidate_run_groups"] for r in rr),
                    "candidate_pixels": sum(r["candidate_run_pixels"] for r in rr),
                    "candidate_codes": sum(r["candidate_run_codes"] for r in rr),
                    "candidate_bits": sum(r["candidate_run_bits"] for r in rr),
                    "lost": sum(r["lost_repeats"] for r in rr),
                    "extra_row_split_codes": sum(r["row_split_extra_codes"] for r in rr)}
        rs = {
            "total_repeat_pixels": same_count, "maximal_repeat_runs": len(runs),
            "qoi_run_codes": qcnt["RUN"], "qoi_run_bits": qrun,
            "candidate_run_groups": data["profiles"]["b8"]["stats"]["run_groups"],
            "candidate_run_codes": data["profiles"]["b8"]["stats"]["run_codes"],
            "candidate_run_bits": data["profiles"]["b8"]["stats"]["run_bits"],
            "candidate_run_pixels": 8 * data["profiles"]["b8"]["stats"]["run_groups"],
            "lost_repeats": same_count - 8 * data["profiles"]["b8"]["stats"]["run_groups"],
            "lost_roles": {
                "mask0": sum(r["lost_mask0"] for r in run_rows),
                "gw8": sum(r["lost_gw8"] for r in run_rows),
                "copyup": sum(r["lost_copyup"] for r in run_rows),
            },
            "all": agg_runs(lambda r: True), "covered": agg_runs(lambda r: r["candidate_run_pixels"] > 0),
            "uncovered": agg_runs(lambda r: r["candidate_run_pixels"] == 0),
            "lost_zero": agg_runs(lambda r: r["lost_repeats"] == 0),
            "lost_positive": agg_runs(lambda r: r["lost_repeats"] > 0),
            "single_row": agg_runs(lambda r: r["rows_spanned"] == 1),
            "multi_row": agg_runs(lambda r: r["rows_spanned"] > 1),
            "length_lt8": agg_runs(lambda r: r["length"] < 8),
            "length_ge8": agg_runs(lambda r: r["length"] >= 8),
            "row_split_extra_codes": sum(r["row_split_extra_codes"] for r in run_rows),
            "row_split_extra_bits": 10 * sum(r["row_split_extra_codes"] for r in run_rows),
            "coverage_equals_global_linear_groups": True,
            "coverage_zero_from_row_boundary": True,
            "max_candidate_groups_per_code": max(rc["n_groups"] for rc in meta8["run_codes"]),
            "candidate_cheaper_runs": sum(1 for r in run_rows if r["candidate_run_bits"] < r["qoi_bits"]),
            "candidate_equal_runs": sum(1 for r in run_rows if r["candidate_run_bits"] == r["qoi_bits"]),
            "candidate_more_expensive_runs": sum(1 for r in run_rows if r["candidate_run_bits"] > r["qoi_bits"]),
            "run_only_cand_minus_qoi_bits_total": sum(r["run_only_cand_minus_qoi_bits"] for r in run_rows),
        }
        summary["items"][iid]["b8"]["run_stats"] = rs
        # lost residual bits etc
        lost_gw8_res_bits = sum(r["lost_gw8_residual_bits"] for r in run_rows)
        lost_copyup_groups = sum(r["lost_copyup_groups"] for r in run_rows)
        tt = t2rows
        b8t = next(r for r in tt if r["profile"] == "b8")
        summary["items"][iid]["b8"]["t2"] = {
            "b8": {k: b8t[k] for k in ["hits_total", "hits_seen_before", "hits_old8", "hits_eligible",
                                        "INDEX2_emitted", "INDEX2_internal_eligible", "occupied_buckets",
                                        "multi_color_buckets", "colors_in_multi_color_buckets", "max_colors_per_bucket"]},
            "by_profile": {r["profile"]: {k: r[k] for k in ["hits_total", "hits_seen_before", "hits_old8", "hits_eligible", "INDEX2_emitted", "INDEX2_internal_eligible"]} for r in tt},
        }
        summary["items"][iid]["b8"]["lost_repeat_billing"] = {
            "mask0_pixels": sum(r["lost_mask0"] for r in run_rows),
            "mask0_bits": sum(r["lost_mask0"] for r in run_rows),
            "gw8_pixels": sum(r["lost_gw8"] for r in run_rows),
            "gw8_residual_bits": lost_gw8_res_bits,
            "copyup_pixels": sum(r["lost_copyup"] for r in run_rows),
            "copyup_groups": lost_copyup_groups,
        }
        summary["items"][iid]["b8"]["top_blocks"] = {
            "max_positive_delta_vs_qoi_amortized_bits": float(Fraction(maxpos["delta_vs_qoi_amortized_bits"])),
            "max_positive_block": maxpos["block"], "max_positive_block_y": maxpos["y"], "max_positive_block_x0": maxpos["x0"],
            "max_positive_block_mode": maxpos["mode"],
            "top10_positive_sum_delta_bits": jnum(top10_pos_sum),
            "top10_positive_share_of_net_gap_pct": float(top10_pos_sum / net_gap * 100),
        }
        summary["items"][iid]["b8"]["modes"] = {
            "counts": data["profiles"]["b8"]["meta"]["mode_counts"],
            "bits": {"RUN": data["profiles"]["b8"]["stats"]["run_bits"], "GW8": data["profiles"]["b8"]["stats"]["gw8_bits"],
                     "MASK": data["profiles"]["b8"]["stats"]["mask_bits"], "COPY_UP": data["profiles"]["b8"]["stats"]["copy_up_bits"],
                     "TAIL": data["profiles"]["b8"]["stats"]["tail_bits"]},
        }
        summary["items"][iid]["mode_consistent_all_profiles"] = mode_consistent
        verification["items"][iid] = iv
        all_data[iid] = data

    # global CSV outputs
    hist_rows = []
    for iid in ITEMS:
        d = all_data[iid]
        hq = collections.Counter(op["n"] for op in d["qops"] if op["kind"] == "RUN")
        for length in sorted(hq):
            hist_rows.append({"image": iid, "system": "QOI_RUN_b8", "unit": "pixels_repeated", "length": length,
                              "codes": hq[length], "coverage_pixels": length * hq[length],
                              "bits": 8 * hq[length]})
        hc = collections.Counter(rc["n_groups"] for rc in d["profiles"]["b8"]["meta"]["run_codes"])
        for length in sorted(hc):
            hist_rows.append({"image": iid, "system": "QNC2_RUN_b8", "unit": "groups_of_8_pixels", "length": length,
                              "codes": hc[length], "coverage_pixels": length * 8 * hc[length],
                              "bits": 10 * hc[length]})
    wcsv("run_length_hist.csv", ["image", "system", "unit", "length", "codes", "coverage_pixels", "bits"], hist_rows)
    wcsv("profile_t2_savings.csv", list(all_prof_rows[0].keys()), all_prof_rows)
    wcsv("t2_hits.csv", list(all_t2_rows[0].keys()), all_t2_rows)
    fmt_rows = []
    for iid in ITEMS:
        fmt_rows.extend(all_data[iid]["format_rows"])
    wcsv("format_ledger.csv", list(fmt_rows[0].keys()), fmt_rows)
    summary_rows = []
    for iid in ITEMS:
        for name, b, flags in PROFS:
            s = all_data[iid]["profiles"][name]["stats"]
            m = all_data[iid]["profiles"][name]["meta"]
            summary_rows.append({
                "image": iid, "profile": name, "flags": flags, "b": b,
                "total_bytes": s["total_bytes"], "header_bytes": s["header_bytes"], "payload_bits": s["payload_bits"],
                "payload_bytes": s["payload_bytes"], "pad_bits": s["pad_bits"], "groups": s["groups"],
                "run_groups": s["run_groups"], "run_codes": s["run_codes"], "run_bits": s["run_bits"],
                "copy_up_groups": s["copy_up_groups"], "copy_up_bits": s["copy_up_bits"],
                "gw8_groups": s["gw8_groups"], "gw8_bits": s["gw8_bits"],
                "mask_groups": s["mask_groups"], "mask_bits": s["mask_bits"], "tail_bits": s["tail_bits"],
                "raw_tail_pixels": s["raw_tail_pixels"], "changed_pixels": s["changed_pixels"],
                "delta_bytes_vs_qoi": s["total_bytes"] - len(open(all_data[iid]["qpath"], "rb").read()),
            })
    wcsv("profile_summary.csv", list(summary_rows[0].keys()), summary_rows)
    # QOI summary CSV
    qsrows = []
    for iid in ITEMS:
        d = all_data[iid]
        qsrows.append({"image": iid, "qoi_bytes": len(open(d["qpath"], "rb").read()), "sha256": d["qsha"],
                       "width": d["w"], "height": d["h"], "pixels": d["w"] * d["h"],
                       "payload_bytes": d["qpayload"] // 8, "payload_bits": d["qpayload"],
                       "word_bits": d["qwords"], "run_bits": d["qrun"], "run_ops": d["qcnt"]["RUN"],
                       **{"ops_" + k: d["qcnt"].get(k, 0) for k in ["INDEX", "DIFF", "LUMA", "RGB", "RGBA", "RUN"]},
                       **{"bits_" + k: d["qcnt"].get(k, 0) * {"INDEX": 8, "DIFF": 8, "LUMA": 16, "RGB": 32, "RGBA": 40, "RUN": 8}[k]
                          for k in ["INDEX", "DIFF", "LUMA", "RGB", "RGBA", "RUN"]}})
    wcsv("qoi_summary.csv", list(qsrows[0].keys()), qsrows)
    # combined bridge, grouping, pixel status, color collisions/freq, run rows
    allbridge = []; allgroup = []; allstatus = []; allcoll = []; allcf = []; allruns = []
    for iid in ITEMS:
        d = all_data[iid]
        allbridge.extend(d["bridge"])
        allgroup.extend(d["grouping_rows"])
        st = []
        for r in d["status_rows"]:
            rr = dict(r); st.append(rr)
        allstatus.extend(st)
        allcoll.extend(d["coll_rows"])
        allcf.extend(d["cf_rows"])
        allruns.extend(d["run_rows"])
    wcsv("run_attribution_b8.csv", list(allruns[0].keys()), allruns)
    wcsv("cost_bridge_b8.csv", list(allbridge[0].keys()), allbridge)
    wcsv("grouping_breakdown_b8.csv", list(allgroup[0].keys()), allgroup)
    wcsv("pixel_status_b8.csv", list(allstatus[0].keys()), allstatus)
    wcsv("hash_collision_summary.csv", list(allcoll[0].keys()), allcoll)
    wcsv("color_frequency.csv", list(allcf[0].keys()), allcf)
    # verification artefact hashes
    artifacts = {
        "research/qoi-next/rgba11/rgba11_tool.cpp": sha_file(os.path.join(ROOT, "research/qoi-next/rgba11/rgba11_tool.cpp")),
        "research/qoi-next/rgba11/qn_rgba11.hpp": sha_file(os.path.join(ROOT, "research/qoi-next/rgba11/qn_rgba11.hpp")),
        "research/qoi-next/rgba11/FORMAT.md": sha_file(os.path.join(ROOT, "research/qoi-next/rgba11/FORMAT.md")),
        "bin/qoi-next-research/build-alpha-rgba12/bin/rgba11_tool": sha_file(os.path.join(BUILD, "bin/rgba11_tool")),
        "bin/qoi-next-research/build-alpha-rgba12/bin/qoi_upstream_tool": sha_file(os.path.join(BUILD, "bin/qoi_upstream_tool")),
        "research/qoi-next/alpha-rgba12/scripts/rgba12_model.py": sha_file(os.path.join(HERE, "rgba12_model.py")),
        "research/qoi-next/alpha-rgba12/scripts/qoi_upstream_tool.cpp": sha_file(os.path.join(HERE, "qoi_upstream_tool.cpp")),
    }
    verification["artifact_sha256"] = artifacts
    verification["all_models_byte_exact"] = True
    verification["all_cpp_stats_equal_model"] = True
    verification["all_roundtrips_exact"] = True
    verification["no_codec_or_syntax_changes"] = True
    with open(os.path.join(RES, "verification.json"), "w") as f:
        json.dump(verification, f, indent=2, ensure_ascii=False)
    with open(os.path.join(RES, "summary.json"), "w") as f:
        json.dump(summary, f, indent=2, ensure_ascii=False)
    print("WROTE", RES)
    for iid in ITEMS:
        s = summary["items"][iid]
        print(iid, "QOI", s["qoi"]["bytes"], "b8", s["b8"]["total_bytes"], "gap", s["b8"]["net_gap_bytes"],
              "payload gap", s["b8"]["payload_gap_bits"], "word save", s["b8"]["word_savings_bits"],
              "grouping", s["b8"]["grouping_bits"], "fixed", s["b8"]["fixed_pad_delta_bits"])
    print("verification ok (all assertions passed)")


if __name__ == "__main__":
    main()
