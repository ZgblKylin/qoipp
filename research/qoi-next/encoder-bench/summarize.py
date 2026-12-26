#!/usr/bin/env python3
"""Summarize the round-6 encoder-bench results.

Inputs in results/:
  verification.json  -- --mode check output (roundtrips, payload parity, cross decode)
  round1..3.json     -- --mode bench output (25 samples x 3 warmups each)
Outputs in results/:
  encode_rounds.csv, criterion.csv, criterion_summary.csv, summary_by_group.csv,
  parity.csv, verification_scenarios.csv, round_meta.csv, prior_vs_round6.csv,
  summary.json, TABLES.md

The pass criterion is evaluated per input and per round, in the SAME round as the
LZ4 Frame level 0 reference: candidate median_ns < LZ4 median_ns AND candidate
instr/B < LZ4 instr/B AND candidate complete stream bytes < LZ4 stream bytes.
"""
import argparse
import csv
import json
import statistics
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]  # repo root: research/qoi-next/encoder-bench -> root

KEY_IDS = [
    'gen/photo/nv12', 'gen/photo/i420', 'gen/ui/nv12',
    'gen/gradient/nv12', 'gen/noise/nv12',
    'real/win_img28/nv12', 'real/win_img28/i420', 'real/win_img0/nv12',
]


def fnum(v, nd=4):
    if v is None or v == '':
        return ''
    try:
        return format(float(v), f'.{nd}f')
    except (TypeError, ValueError):
        return str(v)


def med(vals):
    vals = [float(v) for v in vals if v is not None]
    return statistics.median(vals) if vals else None


def write_csv(path, rows, fields):
    with open(path, 'w', newline='', encoding='utf-8') as f:
        w = csv.DictWriter(f, fieldnames=fields, extrasaction="ignore")
        w.writeheader()
        for r in rows:
            w.writerow({k: r.get(k, "") for k in fields})


def load_rounds(resdir, round_nums):
    out = []
    for r in round_nums:
        p = resdir / f'round{r}.json'
        if not p.exists():
            raise SystemExit(f'missing round file: {p}')
        d = json.loads(p.read_text(encoding='utf-8'))
        if d.get("schema") != "qoi-next-encoder-bench-v1":
            raise SystemExit(f'unexpected schema in {p}: {d.get("schema")}')
        out.append(d)
    return out


def flatten(rounds):
    rows = []
    for rd in rounds:
        rnum = rd["round"]
        for sc in rd["scenarios"]:
            for op in sc["ops"]:
                e = op.get("encode") or {}
                rows.append(dict(
                    round=rnum, id=sc["id"], set=sc["set"], name=sc["name"], group=sc["group"],
                    category=sc["category"], layout=sc["layout"], width=sc["width"], height=sc["height"],
                    pixels=sc["pixels"], input_bytes=sc["input_bytes"], op=op["name"],
                    encoder=op["encoder"], policy=op["policy"], op_group=op["group"],
                    encoded_bytes=op["encoded_bytes"], bpp=op["bpp"], aux_bytes=op.get("aux_bytes", 0),
                    samples=e.get("samples"), median_ns=e.get("median_ns"), p95_ns=e.get("p95_ns"),
                    min_ns=e.get("min_ns"), max_ns=e.get("max_ns"), enc_mpps=e.get("mpps"),
                    median_hw_instr=e.get("median_hw_instr"),
                    instr_per_input_byte=e.get("instr_per_input_byte"),
                    branches_per_input_byte=e.get("branches_per_input_byte"),
                    branch_misses_per_input_byte=e.get("branch_misses_per_input_byte"),
                    hw_cycles_per_input_byte=e.get("hw_cycles_per_input_byte"),
                    tsc_cycles_per_input_byte=e.get("tsc_cycles_per_input_byte"),
                    loadavg_before=sc["loadavg_before"], loadavg_after=sc["loadavg_after"],
                ))
    return rows


def build_criterion(flat):
    lz4 = {(r["round"], r["id"]): r for r in flat if r["encoder"] == "lz4-frame"}
    crit = []
    for c in flat:
        if c["encoder"] not in ("dict-tiers-none", "lean-hot"):
            continue
        z = lz4.get((c["round"], c["id"]))
        if z is None:
            continue
        ci = c["instr_per_input_byte"]
        zi = z["instr_per_input_byte"]
        instr_ok = ci is not None and zi is not None and ci > 0 and zi > 0
        pass_time = int(c["median_ns"] < z["median_ns"])
        pass_instr = int(instr_ok and ci < zi)
        pass_bytes = int(c["encoded_bytes"] < z["encoded_bytes"])
        crit.append(dict(
            round=c["round"], set=c["set"], id=c["id"], name=c["name"], group=c["group"],
            category=c["category"], layout=c["layout"], width=c["width"], height=c["height"],
            pixels=c["pixels"], input_bytes=c["input_bytes"], encoder=c["encoder"], policy=c["policy"],
            cand_bytes=c["encoded_bytes"], lz4_bytes=z["encoded_bytes"],
            bytes_ratio=c["encoded_bytes"] / z["encoded_bytes"],
            cand_bpp=c["bpp"], lz4_bpp=z["bpp"],
            cand_instr_B=ci, lz4_instr_B=zi,
            instr_ratio=(ci / zi) if instr_ok else None,
            cand_branches_B=c["branches_per_input_byte"], lz4_branches_B=z["branches_per_input_byte"],
            cand_br_miss_B=c["branch_misses_per_input_byte"], lz4_br_miss_B=z["branch_misses_per_input_byte"],
            cand_median_ns=c["median_ns"], lz4_median_ns=z["median_ns"],
            time_ratio=c["median_ns"] / z["median_ns"], speedup=z["median_ns"] / c["median_ns"],
            cand_p95_ns=c["p95_ns"], lz4_p95_ns=z["p95_ns"], p95_ratio=c["p95_ns"] / z["p95_ns"],
            cand_mpps=c["enc_mpps"], lz4_mpps=z["enc_mpps"],
            pass_time=pass_time, pass_instr=pass_instr, pass_bytes=pass_bytes,
            pass_all=int(pass_time and pass_instr and pass_bytes),
            loadavg_before=c["loadavg_before"], loadavg_after=c["loadavg_after"],
        ))
    return crit


CRIT_FIELDS = [
    "round", "set", "id", "name", "group", "category", "layout", "width", "height", "pixels",
    "input_bytes", "encoder", "policy", "cand_bytes", "lz4_bytes", "bytes_ratio", "cand_bpp",
    "lz4_bpp", "cand_instr_B", "lz4_instr_B", "instr_ratio", "cand_branches_B", "lz4_branches_B",
    "cand_br_miss_B", "lz4_br_miss_B", "cand_median_ns", "lz4_median_ns", "time_ratio", "speedup",
    "cand_p95_ns", "lz4_p95_ns", "p95_ratio", "cand_mpps", "lz4_mpps", "pass_time", "pass_instr",
    "pass_bytes", "pass_all", "loadavg_before", "loadavg_after",
]

ROUND_FIELDS = [
    "round", "set", "id", "name", "group", "category", "layout", "width", "height", "pixels",
    "input_bytes", "op", "encoder", "policy", "op_group", "encoded_bytes", "bpp", "aux_bytes",
    "samples", "median_ns", "p95_ns", "min_ns", "max_ns", "enc_mpps", "median_hw_instr",
    "instr_per_input_byte", "branches_per_input_byte", "branch_misses_per_input_byte",
    "hw_cycles_per_input_byte", "tsc_cycles_per_input_byte", "loadavg_before", "loadavg_after",
]


def aggregate_criterion(crit, round_nums):
    by = defaultdict(list)
    for row in crit:
        by[(row["id"], row["encoder"], row["policy"])].append(row)
    out = []
    for (sid, enc, pol) in sorted(by):
        rr = sorted(by[(sid, enc, pol)], key=lambda x: x["round"])
        base = rr[0]
        rounds_seen = [r["round"] for r in rr]
        row = dict(
            id=sid, set=base["set"], name=base["name"], group=base["group"], category=base["category"],
            layout=base["layout"], width=base["width"], height=base["height"], pixels=base["pixels"],
            input_bytes=base["input_bytes"], encoder=enc, policy=pol, n_rounds=len(rr),
            rounds="|".join(str(x) for x in rounds_seen),
            cand_bytes=base["cand_bytes"], lz4_bytes=base["lz4_bytes"], bytes_ratio=base["bytes_ratio"],
            cand_bpp=base["cand_bpp"], lz4_bpp=base["lz4_bpp"],
            pass_time_rounds="|".join(str(r["pass_time"]) for r in rr),
            pass_instr_rounds="|".join(str(r["pass_instr"]) for r in rr),
            pass_bytes_rounds="|".join(str(r["pass_bytes"]) for r in rr),
            pass_all_rounds="|".join(str(r["pass_all"]) for r in rr),
            rounds_time_pass=sum(r["pass_time"] for r in rr),
            rounds_instr_pass=sum(r["pass_instr"] for r in rr),
            rounds_bytes_pass=sum(r["pass_bytes"] for r in rr),
            rounds_all_pass=sum(r["pass_all"] for r in rr),
            all3_pass=int(len(rr) == 3 and all(r["pass_all"] for r in rr)),
            time_ratio_rounds="|".join(fnum(r["time_ratio"], 4) for r in rr),
            time_ratio_median=fnum(med([r["time_ratio"] for r in rr]), 4),
            time_ratio_min=fnum(min(r["time_ratio"] for r in rr), 4),
            time_ratio_max=fnum(max(r["time_ratio"] for r in rr), 4),
            instr_ratio_rounds="|".join(fnum(r["instr_ratio"], 4) for r in rr),
            instr_ratio_median=fnum(med([r["instr_ratio"] for r in rr]), 4),
            instr_ratio_min=fnum(min((r["instr_ratio"] for r in rr if r["instr_ratio"] is not None), default=None), 4),
            instr_ratio_max=fnum(max((r["instr_ratio"] for r in rr if r["instr_ratio"] is not None), default=None), 4),
            cand_instr_B_rounds="|".join(fnum(r["cand_instr_B"], 4) for r in rr),
            lz4_instr_B_rounds="|".join(fnum(r["lz4_instr_B"], 4) for r in rr),
            cand_instr_B_median=fnum(med([r["cand_instr_B"] for r in rr]), 4),
            lz4_instr_B_median=fnum(med([r["lz4_instr_B"] for r in rr]), 4),
            cand_mpps_rounds="|".join(fnum(r["cand_mpps"], 2) for r in rr),
            lz4_mpps_rounds="|".join(fnum(r["lz4_mpps"], 2) for r in rr),
            cand_median_ns_rounds="|".join(fnum(r["cand_median_ns"], 1) for r in rr),
            lz4_median_ns_rounds="|".join(fnum(r["lz4_median_ns"], 1) for r in rr),
            cand_p95_ns_rounds="|".join(fnum(r["cand_p95_ns"], 1) for r in rr),
            lz4_p95_ns_rounds="|".join(fnum(r["lz4_p95_ns"], 1) for r in rr),
            verdict=("all3_pass" if len(rr) == 3 and all(r["pass_all"] for r in rr) else
                     ("partial" if any(r["pass_all"] for r in rr) else "fail")),
        )
        out.append(row)
    return out


AGG_FIELDS = [
    "id", "set", "name", "group", "category", "layout", "width", "height", "pixels",
    "input_bytes", "encoder", "policy", "n_rounds", "rounds", "cand_bytes", "lz4_bytes",
    "bytes_ratio", "cand_bpp", "lz4_bpp", "pass_time_rounds", "pass_instr_rounds",
    "pass_bytes_rounds", "pass_all_rounds", "rounds_time_pass", "rounds_instr_pass",
    "rounds_bytes_pass", "rounds_all_pass", "all3_pass", "time_ratio_rounds",
    "time_ratio_median", "time_ratio_min", "time_ratio_max", "instr_ratio_rounds",
    "instr_ratio_median", "instr_ratio_min", "instr_ratio_max", "cand_instr_B_rounds",
    "lz4_instr_B_rounds", "cand_instr_B_median", "lz4_instr_B_median", "cand_mpps_rounds",
    "lz4_mpps_rounds", "cand_median_ns_rounds", "lz4_median_ns_rounds", "cand_p95_ns_rounds",
    "lz4_p95_ns_rounds", "verdict",
]


def scope_of(row):
    if row["set"] == "gen":
        return "fixed/gen"
    if row["set"] == "real":
        return "fixed/real"
    return "corpus/" + row["layout"]


def summary_by_group(crit, agg, round_nums):
    groups = defaultdict(list)
    for row in crit:
        groups[(scope_of(row), row["encoder"], row["policy"])].append(row)
    agg_by = {(a["id"], a["encoder"], a["policy"]): a for a in agg}
    out = []
    for (scope, enc, pol) in sorted(groups):
        rows = groups[(scope, enc, pol)]
        ids = sorted(set(r["id"] for r in rows))
        per_round = {r: sum(x["pass_all"] for x in rows if x["round"] == r) for r in round_nums}
        # distinct scenarios passing all three criteria in each round
        total_rounds = len(round_nums)
        all3 = sum(agg_by[(i, enc, pol)]["all3_pass"] for i in ids)
        bytes_ratio_w = (sum(agg_by[(i, enc, pol)]["cand_bytes"] for i in ids) /
                         sum(agg_by[(i, enc, pol)]["lz4_bytes"] for i in ids))
        in_bytes = sum(float(agg_by[(i, enc, pol)]["input_bytes"]) for i in ids)
        instr_c = sum(float(agg_by[(i, enc, pol)]["cand_instr_B_median"]) * float(agg_by[(i, enc, pol)]["input_bytes"]) for i in ids)
        instr_z = sum(float(agg_by[(i, enc, pol)]["lz4_instr_B_median"]) * float(agg_by[(i, enc, pol)]["input_bytes"]) for i in ids)
        row = dict(
            scope=scope, encoder=enc, policy=pol, n=len(ids),
            pass_r1=per_round.get(round_nums[0], 0), pass_r2=per_round.get(round_nums[1], 0) if len(round_nums) > 1 else "",
            pass_r3=per_round.get(round_nums[2], 0) if len(round_nums) > 2 else "",
            all3_pass=all3, all3_rate=fnum(all3 / len(ids), 4) if ids else "",
            round_pass_total=sum(per_round.values()), round_opportunities=len(ids) * total_rounds,
            rounds_fail_time=sum(1 - x["pass_time"] for x in rows),
            rounds_fail_instr=sum(1 - x["pass_instr"] for x in rows),
            rounds_fail_bytes=sum(1 - x["pass_bytes"] for x in rows),
            time_ratio_median=fnum(med([x["time_ratio"] for x in rows]), 4),
            time_ratio_min=fnum(min(x["time_ratio"] for x in rows), 4),
            time_ratio_max=fnum(max(x["time_ratio"] for x in rows), 4),
            instr_ratio_median=fnum(med([x["instr_ratio"] for x in rows if x["instr_ratio"] is not None]), 4),
            instr_ratio_min=fnum(min((x["instr_ratio"] for x in rows if x["instr_ratio"] is not None), default=None), 4),
            instr_ratio_max=fnum(max((x["instr_ratio"] for x in rows if x["instr_ratio"] is not None), default=None), 4),
            bytes_ratio_median=fnum(med([x["bytes_ratio"] for x in rows]), 4),
            bytes_ratio_weighted=fnum(bytes_ratio_w, 4),
            instr_ratio_weighted=fnum(instr_c / instr_z, 4) if instr_z else "",
        )
        out.append(row)
    return out


GROUP_FIELDS = [
    "scope", "encoder", "policy", "n", "pass_r1", "pass_r2", "pass_r3", "all3_pass",
    "all3_rate", "round_pass_total", "round_opportunities", "rounds_fail_time",
    "rounds_fail_instr", "rounds_fail_bytes", "time_ratio_median", "time_ratio_min",
    "time_ratio_max", "instr_ratio_median", "instr_ratio_min", "instr_ratio_max",
    "bytes_ratio_median", "bytes_ratio_weighted", "instr_ratio_weighted",
]


def round_meta(rounds):
    out = []
    for rd in rounds:
        la_b, la_a = [], []
        for sc in rd["scenarios"]:
            try:
                la_b.append(float(sc["loadavg_before"].split()[0]))
                la_a.append(float(sc["loadavg_after"].split()[0]))
            except Exception:
                pass
        pc = rd.get("preencode_checks", {})
        out.append(dict(
            round=rd["round"], generated_utc=rd.get("generated_utc"), cpu_pinned=rd.get("cpu_pinned"),
            tsc_ghz=rd.get("tsc_ghz"), samples=rd.get("samples"), warmup=rd.get("warmup"),
            with_memcpy=rd.get("with_memcpy"), set_filter=rd.get("set_filter"), filters=rd.get("filters"),
            loadavg_at_start=rd.get("loadavg_at_start"), loadavg_at_end=rd.get("loadavg_at_end"),
            loadavg_before_min=min(la_b) if la_b else "", loadavg_before_max=max(la_b) if la_b else "",
            loadavg_after_min=min(la_a) if la_a else "", loadavg_after_max=max(la_a) if la_a else "",
            perf_available=rd.get("perf_available"), perf_multiplexed=rd.get("perf_multiplexed"),
            perf_multiplexed_any=rd.get("perf_multiplexed_any"),
            lz4_runtime=rd.get("lz4_runtime"), compiler=rd.get("compiler"), build_flags=rd.get("build_flags"),
            preencode_checks_total=pc.get("checks_total"), preencode_checks_failed=pc.get("checks_failed"),
            preencode_parity_pairs=pc.get("parity_pairs"), preencode_payload_equal_pairs=pc.get("payload_equal_pairs"),
        ))
    return out


META_FIELDS = [
    "round", "generated_utc", "cpu_pinned", "tsc_ghz", "samples", "warmup", "with_memcpy",
    "set_filter", "filters", "loadavg_at_start", "loadavg_at_end", "loadavg_before_min",
    "loadavg_before_max", "loadavg_after_min", "loadavg_after_max", "perf_available",
    "perf_multiplexed", "perf_multiplexed_any", "lz4_runtime", "compiler", "build_flags",
    "preencode_checks_total", "preencode_checks_failed", "preencode_parity_pairs",
    "preencode_payload_equal_pairs",
]


def summarize_verification(resdir):
    p = resdir / "verification.json"
    if not p.exists():
        return None, None, None
    v = json.loads(p.read_text(encoding="utf-8"))
    parity_rows = []
    check_rows = []
    for sc in v.get("scenarios", []):
        check_rows.append(dict(id=sc["id"], set=sc["set"], layout=sc["layout"], checks_total=sc["checks_total"],
                               checks_failed=sc["checks_failed"]))
        for pa in sc.get("parity", []):
            parity_rows.append(dict(
                id=sc["id"], set=sc["set"], name=sc["name"], layout=sc["layout"], policy=pa["policy"],
                dt_flags=pa["dt_flags"], lean_flags=pa["lean_flags"], dt_bytes=pa["dt_bytes"],
                lean_bytes=pa["lean_bytes"], total_bytes_equal=pa["total_bytes_equal"],
                payload_equal=pa["payload_equal"], payload_diff_bytes=pa["payload_diff_bytes"],
                first_payload_diff=pa["first_payload_diff"],
                header_except_flags_equal=pa["header_except_flags_equal"],
                header_diff_count=pa["header_diff_count"],
                header_diff_offsets=";".join(str(x) for x in pa["header_diff_offsets"]),
                dt_total_tags=pa["dt_total_tags"], lean_total_tags=pa["lean_total_tags"],
            ))
    return v, parity_rows, check_rows


PARITY_FIELDS = [
    "id", "set", "name", "layout", "policy", "dt_flags", "lean_flags", "dt_bytes", "lean_bytes",
    "total_bytes_equal", "payload_equal", "payload_diff_bytes", "first_payload_diff",
    "header_except_flags_equal", "header_diff_count", "header_diff_offsets", "dt_total_tags",
    "lean_total_tags",
]


def prior_comparison(resdir, agg):
    lean_p = ROOT / "research/qoi-next/lean-hot/results/encode_summary.csv"
    dict_p = ROOT / "research/qoi-next/dict-tiers/results/key_compare_quiet.csv"
    if not lean_p.exists():
        return []
    lean = {}
    for r in csv.DictReader(open(lean_p, encoding="utf-8")):
        lean[(r["scenario"], r["policy"])] = r
    dq = {}
    if dict_p.exists():
        for r in csv.DictReader(open(dict_p, encoding="utf-8")):
            dq[(r["scenario"], r["policy"], r["stream"])] = r
    agg_by = {(a["id"], a["encoder"], a["policy"]): a for a in agg}
    out = []
    ids = sorted(set(a["id"] for a in agg if a["set"] in ("gen", "real")))
    for sid in ids:
        key = sid[4:] if sid.startswith("gen/") else sid
        for enc in ("dict-tiers-none", "lean-hot"):
            for pol in ("2_4_5", "2_4"):
                a = agg_by.get((sid, enc, pol))
                if a is None:
                    continue
                lt = lean.get((key, pol))
                d5 = dq.get((sid, pol, "none"))
                out.append(dict(
                    id=sid, encoder=enc, policy=pol,
                    round4_lean_instr_B=(lt or {}).get("enc_instr_per_B", ""),
                    round4_lz4_instr_B=(lt or {}).get("lz4_enc_instr_per_B", ""),
                    round4_instr_ratio=(lt or {}).get("instr_ratio_vs_LZ4_rounds", ""),
                    round4_all3_rounds=(lt or {}).get("all3_rounds", ""),
                    round4_lean_bytes=(lt or {}).get("bytes", ""),
                    round4_lz4_bytes=(lt or {}).get("lz4_bytes", ""),
                    round4_lean_mpps=(lt or {}).get("enc_mpps_rounds", ""),
                    round4_lz4_mpps=(lt or {}).get("lz4_enc_mpps_rounds", ""),
                    round5_dt_none_instr_B=(d5 or {}).get("enc_instr_B", ""),
                    round5_dt_none_mpps=(d5 or {}).get("enc_mpps", ""),
                    round5_dt_none_bytes=(d5 or {}).get("encoded_bytes", ""),
                    round6_cand_instr_B_rounds=a["cand_instr_B_rounds"],
                    round6_lz4_instr_B_rounds=a["lz4_instr_B_rounds"],
                    round6_cand_instr_B_median=a["cand_instr_B_median"],
                    round6_lz4_instr_B_median=a["lz4_instr_B_median"],
                    round6_instr_ratio_rounds=a["instr_ratio_rounds"],
                    round6_time_ratio_rounds=a["time_ratio_rounds"],
                    round6_cand_mpps_rounds=a["cand_mpps_rounds"],
                    round6_lz4_mpps_rounds=a["lz4_mpps_rounds"],
                    round6_pass_time_rounds=a["pass_time_rounds"],
                    round6_pass_instr_rounds=a["pass_instr_rounds"],
                    round6_pass_bytes_rounds=a["pass_bytes_rounds"],
                    round6_pass_all_rounds=a["pass_all_rounds"],
                    round6_bytes_ratio=a["bytes_ratio"],
                    round6_all3_pass=a["all3_pass"],
                ))
    return out


PRIOR_FIELDS = [
    "id", "encoder", "policy", "round4_lean_instr_B", "round4_lz4_instr_B", "round4_instr_ratio",
    "round4_all3_rounds", "round4_lean_bytes", "round4_lz4_bytes", "round4_lean_mpps",
    "round4_lz4_mpps", "round5_dt_none_instr_B", "round5_dt_none_mpps", "round5_dt_none_bytes",
    "round6_cand_instr_B_rounds", "round6_lz4_instr_B_rounds", "round6_cand_instr_B_median",
    "round6_lz4_instr_B_median", "round6_instr_ratio_rounds", "round6_time_ratio_rounds",
    "round6_cand_mpps_rounds", "round6_lz4_mpps_rounds", "round6_pass_time_rounds",
    "round6_pass_instr_rounds", "round6_pass_bytes_rounds", "round6_pass_all_rounds",
    "round6_bytes_ratio", "round6_all3_pass",
]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--results-dir", default=str(HERE / "results"))
    ap.add_argument("--rounds", default="1,2,3")
    args = ap.parse_args()
    resdir = Path(args.results_dir)
    round_nums = [int(x) for x in args.rounds.split(",") if x.strip()]
    rounds = load_rounds(resdir, round_nums)
    flat = flatten(rounds)
    crit = build_criterion(flat)
    agg = aggregate_criterion(crit, round_nums)
    groups = summary_by_group(crit, agg, round_nums)
    metas = round_meta(rounds)
    write_csv(resdir / "encode_rounds.csv", flat, ROUND_FIELDS)
    write_csv(resdir / "criterion.csv", crit, CRIT_FIELDS)
    write_csv(resdir / "criterion_summary.csv", agg, AGG_FIELDS)
    write_csv(resdir / "summary_by_group.csv", groups, GROUP_FIELDS)
    write_csv(resdir / "round_meta.csv", metas, META_FIELDS)
    ver, parity_rows, check_rows = summarize_verification(resdir)
    if ver is not None:
        write_csv(resdir / "parity.csv", parity_rows, PARITY_FIELDS)
        write_csv(resdir / "verification_scenarios.csv", check_rows,
                  ["id", "set", "layout", "checks_total", "checks_failed"])
    prior = prior_comparison(resdir, agg)
    write_csv(resdir / "prior_vs_round6.csv", prior, PRIOR_FIELDS)

    out = dict(
        rounds=len(rounds), round_nums=round_nums,
        meta=metas, groups=groups,
        verification=(ver.get("totals") if ver is not None else None),
        fixed=agg, prior=prior,
    )
    (resdir / "summary.json").write_text(json.dumps(out, indent=2, ensure_ascii=False), encoding="utf-8")

    # ---- console summary -------------------------------------------------
    print("rounds:", round_nums)
    for m in metas:
        print("  round {round}: utc={generated_utc} load {loadavg_at_start} -> {loadavg_at_end} perf={perf_available} multiplexed={perf_multiplexed_any} checks={preencode_checks_total}/{preencode_checks_failed} failed".format(**m))
    if ver is not None:
        print("verification totals:", json.dumps(ver.get("totals"), ensure_ascii=False))
    print("per-scope pass summary:")
    for g in groups:
        print("  {scope:14s} {encoder:16s} {policy:6s} n={n:2d} pass r1/r2/r3={pass_r1}/{pass_r2}/{pass_r3} all3={all3_pass}/{n} time_med={time_ratio_median} instr_med={instr_ratio_median} bytes_med={bytes_ratio_median} bytes_w={bytes_ratio_weighted}".format(**g))
    print("key fixed scenarios (primary {2,4,5}):")
    for a in agg:
        if a["id"] in KEY_IDS and a["policy"] == "2_4_5":
            print("  {:28s} {:16s} pass={} instr={} time={} bytes={} all3={}".format(
                a["id"], a["encoder"], a["pass_all_rounds"], a["cand_instr_B_rounds"],
                a["time_ratio_rounds"], a["bytes_ratio"], a["all3_pass"]))


if __name__ == "__main__":
    main()