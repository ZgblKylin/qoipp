#!/usr/bin/env python3
"""Summarize RGBA10 actual-stream results, verify on-disk SHA-256 and CLI logs.

Inputs (all tracked under src unless noted):
  results/comparison.csv      actual candidate vs actual upstream QOI streams
  results/test.json           self-test summary
  results/verify_streams.jsonl independent CLI decode/verify log (from run_all.sh)
  items_rgba10.tsv            manifest incl. review-rate9 estimate column
Outputs:
  results/summary.json, results/summary.md, results/estimate_vs_actual.csv
Actual stream files are in ignored bin/qoi-next-research/build-rgba10/streams/.
"""
import argparse
import csv
import hashlib
import json
import os
import sys


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=".")
    ap.add_argument("--src", default="research/qoi-next/rgba10")
    args = ap.parse_args()
    root = os.path.abspath(args.root)
    src = os.path.abspath(args.src)
    res = os.path.join(src, "results")
    build = os.path.join(root, "bin", "qoi-next-research", "build-rgba10")
    streams = os.path.join(build, "streams")

    with open(os.path.join(src, "items_rgba10.tsv"), newline="", encoding="utf-8") as f:
        items = list(csv.DictReader(f, delimiter="\t"))
    with open(os.path.join(res, "comparison.csv"), newline="", encoding="utf-8") as f:
        comp = {r["id"]: r for r in csv.DictReader(f)}
    if len(items) != 45 or len(comp) != 45:
        raise SystemExit("expected 45 manifest/comparison rows, got %d/%d" % (len(items), len(comp)))
    if [r["id"] for r in items] != list(comp.keys()):
        raise SystemExit("manifest and comparison order/id mismatch")

    problems = []
    verified_sha = {"rgba10_streams": 0, "qoi_streams": 0, "raw_files": 0}
    est_rows = []
    total_cand = total_qoi = total_est = 0
    wins = ties = losses = 0
    est_match = 0
    est_mismatch = 0
    max_abs_est_dev = 0
    legacy_match = qoi_rt = cand_rt = error_free = 0
    refs_total = rgba_lit_total = 0
    by_set = {}
    for it in items:
        iid = it["id"]
        r = comp[iid]
        cand = int(r["rgba10_bytes"])
        qoi = int(r["qoi_rgba_bytes"])
        est = int(it["estimate_rgba_hint17"])
        total_cand += cand
        total_qoi += qoi
        total_est += est
        if cand < qoi:
            wins += 1
        elif cand == qoi:
            ties += 1
        else:
            losses += 1
        dev = cand - est
        max_abs_est_dev = max(max_abs_est_dev, abs(dev))
        if dev == 0:
            est_match += 1
        else:
            est_mismatch += 1
            problems.append("estimate mismatch %s actual=%d est=%d" % (iid, cand, est))
        if int(it["review_qoi4"]) != qoi:
            problems.append("review qoi4 mismatch %s" % iid)
        if int(it["legacy_qoi_rgba_bytes"]) != qoi:
            problems.append("legacy qoi bytes mismatch %s" % iid)
        if r["qoi_legacy_match"] != "1":
            problems.append("qoi legacy flag %s" % iid)
        else:
            legacy_match += 1
        if r["qoi_roundtrip"] == "exact":
            qoi_rt += 1
        else:
            problems.append("qoi roundtrip %s" % iid)
        if r["rgba10_roundtrip"] == "exact":
            cand_rt += 1
        else:
            problems.append("cand roundtrip %s" % iid)
        if r["errors"].strip() == "":
            error_free += 1
        else:
            problems.append("comparison errors %s: %s" % (iid, r["errors"]))
        m = int(r["margin_bytes"])
        if m != qoi - cand:
            problems.append("margin arithmetic %s" % iid)
        if int(r["rgba10_minus_qoi_bytes"]) != cand - qoi:
            problems.append("delta arithmetic %s" % iid)
        # ---- on-disk actual stream SHA/size (ignored build) ----
        cpath = os.path.join(streams, "rgba10", iid + ".qna9v2-rgba")
        qpath = os.path.join(streams, "upstream", iid + ".qoi-rgba")
        if not os.path.isfile(cpath):
            problems.append("missing candidate stream %s" % iid)
        else:
            if os.path.getsize(cpath) != cand or sha256_file(cpath) != r["rgba10_sha256"]:
                problems.append("candidate stream sha/size mismatch %s" % iid)
            else:
                verified_sha["rgba10_streams"] += 1
        if not os.path.isfile(qpath):
            problems.append("missing qoi stream %s" % iid)
        else:
            if os.path.getsize(qpath) != qoi or sha256_file(qpath) != r["qoi_rgba_sha256"]:
                problems.append("qoi stream sha/size mismatch %s" % iid)
            else:
                verified_sha["qoi_streams"] += 1
        rawpath = os.path.join(root, it["rgba32"])
        raw_sha = ""
        if not os.path.isfile(rawpath):
            problems.append("missing raw %s" % iid)
        else:
            with open(rawpath, "rb") as f:
                raw = f.read()
            if len(raw) != int(it["pixels"]) * 4:
                problems.append("raw size mismatch %s" % iid)
            raw_sha = hashlib.sha256(raw).hexdigest()
            verified_sha["raw_files"] += 1
        refs = int(r["qoi_ref17"])
        refs_total += refs
        rgba_lit_total += int(r["qoi_rgba_literals"])
        s = it["set"]
        b = by_set.setdefault(s, {"items": 0, "qoi_rgba_bytes": 0, "rgba10_bytes": 0})
        b["items"] += 1
        b["qoi_rgba_bytes"] += qoi
        b["rgba10_bytes"] += cand
        est_rows.append({
            "id": iid,
            "set": s,
            "width": r["width"],
            "height": r["height"],
            "estimate_rgba_hint17": est,
            "rgba10_actual_bytes": cand,
            "actual_minus_estimate": dev,
            "qoi_rgba_actual_bytes": qoi,
            "rgba10_minus_qoi": cand - qoi,
            "margin_bytes": m,
            "verdict": r["verdict"],
            "estimate_matches_actual": 1 if dev == 0 else 0,
            "qoi_ref17": refs,
            "qoi_rgba_literals": int(r["qoi_rgba_literals"]),
            "rgba10_sha256": r["rgba10_sha256"],
            "qoi_rgba_sha256": r["qoi_rgba_sha256"],
            "raw_sha256": raw_sha,
        })

    # ---- independent CLI decode / verify log ----
    vlog = os.path.join(res, "verify_streams.jsonl")
    decoded_ok = verified_ok = 0
    seen_decode = set()
    seen_verify = set()
    if os.path.isfile(vlog):
        with open(vlog, encoding="utf-8") as f:
            for ln, line in enumerate(f, 1):
                line = line.strip()
                if not line:
                    continue
                try:
                    j = json.loads(line)
                except Exception as ex:
                    problems.append("verify_streams line %d bad JSON: %s" % (ln, ex))
                    continue
                iid = j.get("id", "")
                if iid not in comp:
                    problems.append("verify_streams unknown id %r" % iid)
                    continue
                if j.get("cmd") == "decode":
                    seen_decode.add(iid)
                    if j.get("decode") == "OK" and j.get("expect_match") is True:
                        decoded_ok += 1
                    else:
                        problems.append("CLI decode failed %s" % iid)
                elif j.get("cmd") == "verify":
                    seen_verify.add(iid)
                    ok = (j.get("encode") == "OK" and j.get("decode") == "OK" and j.get("roundtrip") == "exact"
                          and j.get("stream_match") is True and j.get("sha256") == comp[iid]["rgba10_sha256"]
                          and str(j.get("qoi_ref17")) == comp[iid]["qoi_ref17"])
                    if ok:
                        verified_ok += 1
                    else:
                        problems.append("CLI verify failed %s" % iid)
                else:
                    problems.append("verify_streams unknown cmd %r" % j.get("cmd"))
    else:
        problems.append("missing verify_streams.jsonl")
    if len(seen_decode) != 45 or len(seen_verify) != 45:
        problems.append("CLI coverage decode=%d verify=%d" % (len(seen_decode), len(seen_verify)))

    # ---- self-test JSON ----
    test_info = {}
    tj = os.path.join(res, "test.json")
    if os.path.isfile(tj):
        with open(tj, encoding="utf-8") as f:
            test_info = json.load(f)
        if test_info.get("failures") != 0:
            problems.append("self-test failures nonzero: %r" % test_info.get("failures"))
    else:
        problems.append("missing test.json")

    min_row = min(est_rows, key=lambda x: x["margin_bytes"])
    sorted_m = sorted(est_rows, key=lambda x: x["margin_bytes"])
    savings = total_qoi - total_cand
    summary = {
        "schema": "qoi-next-rgba10-actual-summary-v1",
        "candidate": "RGBA10 / QNA9 v2 layout 0 (RGBA32, 17-bit single-probe hint reference)",
        "branch_baseline": "feat-qoi-next ac9996f",
        "corpus": {
            "items": len(items),
            "note": "45 items already read in review-rate9: regression set, not a new holdout",
            "sets": sorted(by_set.keys()),
            "by_set": by_set,
        },
        "actual": {
            "rgba10_total_bytes": total_cand,
            "qoi_rgba_total_bytes": total_qoi,
            "delta_rgba10_minus_qoi_bytes": total_cand - total_qoi,
            "savings_bytes": savings,
            "savings_pct_of_qoi": round(100.0 * savings / total_qoi, 6),
            "qoi_over_rgba10_ratio": round(float(total_qoi) / float(total_cand), 6),
            "wins_strict_smaller": wins,
            "ties": ties,
            "losses": losses,
            "minimum_margin": {
                "id": min_row["id"],
                "margin_bytes": min_row["margin_bytes"],
                "qoi_rgba_bytes": min_row["qoi_rgba_actual_bytes"],
                "rgba10_bytes": min_row["rgba10_actual_bytes"],
            },
            "three_smallest_margins": [
                {"id": x["id"], "margin_bytes": x["margin_bytes"],
                 "qoi_rgba_bytes": x["qoi_rgba_actual_bytes"], "rgba10_bytes": x["rgba10_actual_bytes"]}
                for x in sorted_m[:3]
            ],
        },
        "estimate_cross_check": {
            "source": "review-rate9/alpha.csv column rgba_hint17 (estimate, not measured)",
            "estimated_total_bytes": total_est,
            "actual_minus_estimate_total_bytes": total_cand - total_est,
            "items_actual_equal_estimate": est_match,
            "items_mismatch": est_mismatch,
            "max_abs_per_item_deviation_bytes": max_abs_est_dev,
        },
        "checks": {
            "qoi_roundtrip_exact": qoi_rt,
            "rgba10_roundtrip_exact": cand_rt,
            "qoi_legacy_size_match": legacy_match,
            "comparison_error_free_rows": error_free,
            "stream_sha256_verified": verified_sha,
            "cli_decode_ok": decoded_ok,
            "cli_verify_ok": verified_ok,
            "self_test_checks": test_info.get("checks"),
            "self_test_failures": test_info.get("failures"),
            "self_test_matrix_cases": test_info.get("matrix_cases"),
            "self_test_hint_oracle_checks": test_info.get("matrix_hint_oracle_checks"),
        },
        "diagnostics": {
            "total_qoi_ref17_codes": refs_total,
            "total_qoi_rgba_literals": rgba_lit_total,
        },
        "problems": problems,
        "result": "PASS" if not problems else "FAIL",
    }
    with open(os.path.join(res, "summary.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(summary, f, ensure_ascii=False, indent=2)
        f.write("\n")
    with open(os.path.join(res, "estimate_vs_actual.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(est_rows[0].keys()), lineterminator="\n")
        w.writeheader()
        w.writerows(est_rows)

    # ---- Markdown summary with all per-item actual/Δ/verdict/SHA ----
    md = []
    md.append("# RGBA10（QNA9 v2 RGBA32）实际流结果摘要")
    md.append("")
    md.append("候选：QNA9 magic + version=2 + layout=0 + flags=0x01；17 bit 单次 hint 颜色表引用，仅替换原 40 bit RGBA literal。")
    md.append("")
    md.append("口径：45 项是 review-rate9 已读过的回归集，不是新留出。下表所有字节数均为本工作树实际编码的完整流（含 20 B 头 + 12 B 尾），QOI 为原版 qoi.h channels=4 实际完整流；双方均实际回环逐字节相等。")
    md.append("")
    md.append("| 指标 | 实际值 |")
    md.append("|---|---:|")
    md.append("| 项目数 | %d |" % len(items))
    md.append("| QOI RGBA 实际总字节 | %s |" % format(total_qoi, ","))
    md.append("| RGBA10 实际总字节 | %s |" % format(total_cand, ","))
    md.append("| Δ（RGBA10 − QOI） | %s |" % format(total_cand - total_qoi, ","))
    md.append("| 省下字节（QOI − RGBA10） | %s |" % format(savings, ","))
    md.append("| 胜 / 平 / 负（严格小于） | %d / %d / %d |" % (wins, ties, losses))
    md.append("| 最小余量 | %s：%d B（RGBA10 %d B，QOI %d B） |" % (
        min_row["id"], min_row["margin_bytes"], min_row["rgba10_actual_bytes"], min_row["qoi_rgba_actual_bytes"]))
    md.append("| review 估算总字节（rgba_hint17） | %s |" % format(total_est, ","))
    md.append("| 实际 − 估算 | %s B；逐项相同 %d/45，最大绝对偏差 %d B |" % (
        format(total_cand - total_est, ","), est_match, max_abs_est_dev))
    md.append("| 原版 QOI 回环 exact | %d/45 |" % qoi_rt)
    md.append("| RGBA10 回环 exact | %d/45 |" % cand_rt)
    md.append("| QOI 与清单基线字节一致（legacy15 原清单；其余为 review qoi4） | %d/45 |" % legacy_match)
    md.append("| 自测 checks / failures | %s / %s |" % (test_info.get("checks"), test_info.get("failures")))
    md.append("| 独立 CLI decode 通过 | %d/45 |" % decoded_ok)
    md.append("| 独立 CLI verify（重编码=落盘流、回环、stats）通过 | %d/45 |" % verified_ok)
    md.append("| 落盘流/raw SHA-256 复核 | 候选 %d，QOI %d，raw %d |" % (
        verified_sha["rgba10_streams"], verified_sha["qoi_streams"], verified_sha["raw_files"]))
    md.append("| 诊断：qoi_ref17 码字总数 / RGBA literal 总数 | %s / %s |" % (
        format(refs_total, ","), format(rgba_lit_total, ",")))
    md.append("")
    md.append("结果：**%s**。" % summary["result"])
    md.append("")
    md.append("## 逐项实际比较（完整 SHA-256）")
    md.append("")
    md.append("| id | W×H | QOI RGBA B | RGBA10 B | Δ B | 判定 | qoi_ref17 | RGBA10 SHA-256 | QOI RGBA SHA-256 |")
    md.append("|---|---|---:|---:|---:|---|---:|---|---|")
    for x in est_rows:
        md.append("| %s | %s×%s | %d | %d | %+d | %s | %d | %s | %s |" % (
            x["id"], x["width"], x["height"], x["qoi_rgba_actual_bytes"], x["rgba10_actual_bytes"],
            x["rgba10_minus_qoi"], "胜" if x["verdict"] == "win" else ("平" if x["verdict"] == "tie" else "负"),
            x["qoi_ref17"], x["rgba10_sha256"], x["qoi_rgba_sha256"]))
    md.append("")
    md.append("逐项估算对照见 [estimate_vs_actual.csv](estimate_vs_actual.csv)，完整机器可读摘要见 [summary.json](summary.json)，实际比较见 [comparison.csv](comparison.csv)。")
    md.append("")
    with open(os.path.join(res, "summary.md"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(md))
    print("[summary] result=%s problems=%d candidate=%d qoi=%d wins=%d/%d/%d min=%s:%d" % (
        summary["result"], len(problems), total_cand, total_qoi, wins, ties, losses,
        min_row["id"], min_row["margin_bytes"]))
    for p in problems[:20]:
        print("  PROBLEM:", p)
    if problems:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
