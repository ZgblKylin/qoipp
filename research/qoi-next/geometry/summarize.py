#!/usr/bin/env python3
"""Summarise geometry before/after benchmark round JSONs into CSV/JSON/Markdown."""
import argparse, csv, glob, json, os, statistics, sys
from collections import defaultdict

MATCH = {
    "real_shot_game_character": "ctrl_shot_890x800",
    "real_ribbon_oddh": "ctrl_ribbon_oddh_3840x2400",
    "real_ribbon_oddw": "ctrl_ribbon_oddw_3838x2400",
    "real_paper_grey_oddw": "ctrl_paper_oddw_3840x2400",
    "real_silk_dark": "ctrl_silk_dark_2736x1538",
    "real_silk_light": "ctrl_silk_light_2736x1538",
}

def med(xs):
    xs = [x for x in xs if x is not None]
    return statistics.median(xs) if xs else None

def percentile(xs, p):
    xs = sorted(xs)
    if not xs: return None
    idx = p * (len(xs) - 1)
    lo = int(idx); hi = min(lo + 1, len(xs) - 1); f = idx - lo
    return xs[lo] * (1 - f) + xs[hi] * f

def fmt(x, nd=4):
    if x is None: return ""
    if isinstance(x, float): return ("%%.%df" % nd) % x
    return str(x)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("files", nargs="*")
    ap.add_argument("--out-dir", default=None)
    ap.add_argument("--prefix", default="summary")
    a = ap.parse_args()
    files = a.files or sorted(glob.glob(os.path.join(os.path.dirname(os.path.abspath(__file__)), "results", "round*.json")))
    if not files: sys.exit("no round JSON files")
    out_dir = a.out_dir or os.path.dirname(os.path.abspath(files[0]))
    os.makedirs(out_dir, exist_ok=True)
    docs = []
    for p in files:
        with open(p) as f: d = json.load(f)
        d["_path"] = p; docs.append(d)
    docs.sort(key=lambda d: d.get("round", 0))
    rounds = [d.get("round", i + 1) for i, d in enumerate(docs)]
    loadavgs = []
    for d in docs:
        loadavgs.append((d.get("round"), d.get("loadavg_at_start", "?"), d.get("loadavg_at_end", "?")))
    variant = docs[0].get("variant", "default")
    # detail rows and per-key per-round records
    detail = []
    key_meta = {}
    key_round = defaultdict(dict)
    for d in docs:
        r = d.get("round", 0)
        for it in d.get("items", []):
            base = dict(id=it["id"], group=it["group"], source=it.get("source", it["id"]),
                        layout=it["layout"], width=it["width"], height=it["height"],
                        pixels=it["pixels"], input_bytes=it["input_bytes"], policy=it["policy"],
                        stream_bytes=it["stream_bytes"], bpp=it["bpp"])
            key = (it["id"], it["layout"], it["policy"])
            key_meta[key] = base
            for op in it["ops"]:
                dec = op["decode"]
                ns = dec.get("samples_ns", [])
                rec = dict(round=r, op=op["name"], loadavg_before=it.get("loadavg_before", "?"), loadavg_after=it.get("loadavg_after", "?"),
                           median_ns=dec["median_ns"], p95_ns=dec["p95_ns"], p5_ns=dec["p5_ns"], min_ns=dec["min_ns"], max_ns=dec["max_ns"],
                           mpps=dec["mpps"], median_hw_instr=dec.get("median_hw_instr", -1),
                           instr_per_input_byte=dec.get("instr_per_input_byte", -1),
                           branches_per_input_byte=dec.get("branches_per_input_byte", -1),
                           branch_misses_per_input_byte=dec.get("branch_misses_per_input_byte", -1),
                           hw_cycles_per_input_byte=dec.get("hw_cycles_per_input_byte", -1),
                           tsc_cycles_per_input_byte=dec.get("tsc_cycles_per_input_byte", -1),
                           median_branches=dec.get("median_branches", -1), median_branch_misses=dec.get("median_branch_misses", -1),
                           samples_ns=ns)
                detail.append(dict(base, round=r, op=op["name"], **{k: v for k, v in rec.items() if k not in ("round", "op")}))
                key_round[key].setdefault(r, {})[op["name"]] = rec
    # detail.csv
    detail_cols = ["id", "group", "source", "layout", "width", "height", "pixels", "policy", "bpp", "stream_bytes", "round", "op",
                   "median_ns", "p5_ns", "p95_ns", "min_ns", "max_ns", "mpps", "median_hw_instr", "instr_per_input_byte",
                   "median_branches", "branches_per_input_byte", "median_branch_misses", "branch_misses_per_input_byte",
                   "hw_cycles_per_input_byte", "tsc_cycles_per_input_byte", "loadavg_before", "loadavg_after"]
    with open(os.path.join(out_dir, a.prefix + "_detail.csv"), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=detail_cols, extrasaction="ignore")
        w.writeheader()
        for row in detail: w.writerow(row)
    # compare rows
    compare = []
    for key in sorted(key_meta, key=lambda k: (key_meta[k]["group"], key_meta[k]["id"], k[1], k[2])):
        meta = key_meta[key]
        rr = key_round[key]
        rs = sorted(rr.keys())
        def metric(op, m): return [rr[r].get(op, {}).get(m) for r in rs]
        def rlist(op, m): return [rr[r].get(op, {}).get(m) for r in rs]
        b_mpps = rlist("before", "mpps"); a_mpps = rlist("after", "mpps")
        b_p95 = [v / 1e6 if v is not None else None for v in rlist("before", "p95_ns")]
        a_p95 = [v / 1e6 if v is not None else None for v in rlist("after", "p95_ns")]
        b_ns_all = [x for r in rs for x in rr[r].get("before", {}).get("samples_ns", [])]
        a_ns_all = [x for r in rs for x in rr[r].get("after", {}).get("samples_ns", [])]
        bm = med([x for x in b_ns_all]); am = med([x for x in a_ns_all])
        bp95p = percentile(b_ns_all, 0.95); ap95p = percentile(a_ns_all, 0.95)
        def med_metric(op, m): return med([x for x in metric(op, m) if x is not None and x >= 0])
        b_instr = med_metric("before", "instr_per_input_byte"); a_instr = med_metric("after", "instr_per_input_byte")
        b_br = med_metric("before", "branches_per_input_byte"); a_br = med_metric("after", "branches_per_input_byte")
        b_miss = med_metric("before", "branch_misses_per_input_byte"); a_miss = med_metric("after", "branch_misses_per_input_byte")
        b_cyc = med_metric("before", "hw_cycles_per_input_byte"); a_cyc = med_metric("after", "hw_cycles_per_input_byte")
        b_tsc = med_metric("before", "tsc_cycles_per_input_byte"); a_tsc = med_metric("after", "tsc_cycles_per_input_byte")
        b_mpps_med = med(b_mpps); a_mpps_med = med(a_mpps)
        speedups = [a / b if b else None for b, a in zip(b_mpps, a_mpps)]
        speed_med = med(speedups)
        row = dict(meta)
        row.update(dict(
            rounds=len(rs),
            **{"before_mpps_r%d" % r: v for r, v in zip(rs, b_mpps)},
            **{"after_mpps_r%d" % r: v for r, v in zip(rs, a_mpps)},
            before_mpps_med=b_mpps_med, after_mpps_med=a_mpps_med, speedup_med=speed_med,
            **{"speedup_r%d" % r: v for r, v in zip(rs, speedups)},
            before_pooled_median_ms=(bm / 1e6 if bm else None), after_pooled_median_ms=(am / 1e6 if am else None),
            before_pooled_mpps=(meta["pixels"] / (bm * 1e-9) / 1e6 if bm else None), after_pooled_mpps=(meta["pixels"] / (am * 1e-9) / 1e6 if am else None),
            before_pooled_p95_ms=(bp95p / 1e6 if bp95p else None), after_pooled_p95_ms=(ap95p / 1e6 if ap95p else None),
            pooled_speedup=((meta["pixels"] / (am * 1e-9)) / (meta["pixels"] / (bm * 1e-9)) if bm and am else None),
            **{"before_p95_ms_r%d" % r: v for r, v in zip(rs, b_p95)},
            **{"after_p95_ms_r%d" % r: v for r, v in zip(rs, a_p95)},
            before_p95_ms_med=med(b_p95), after_p95_ms_med=med(a_p95),
            p95_ratio=(med(a_p95) / med(b_p95) if med(a_p95) is not None and med(b_p95) else None),
            before_instr_per_byte=b_instr, after_instr_per_byte=a_instr, instr_ratio=(a_instr / b_instr if a_instr and b_instr else None),
            before_branches_per_byte=b_br, after_branches_per_byte=a_br, branches_ratio=(a_br / b_br if a_br and b_br else None),
            before_branch_misses_per_byte=b_miss, after_branch_misses_per_byte=a_miss, misses_ratio=(a_miss / b_miss if a_miss and b_miss else None),
            before_hw_cycles_per_byte=b_cyc, after_hw_cycles_per_byte=a_cyc, cycles_ratio=(a_cyc / b_cyc if a_cyc and b_cyc else None),
            before_tsc_per_byte=b_tsc, after_tsc_per_byte=a_tsc,
            before_median_hw_instr=med_metric("before", "median_hw_instr"), after_median_hw_instr=med_metric("after", "median_hw_instr"),
            before_median_branch_misses=med_metric("before", "median_branch_misses"), after_median_branch_misses=med_metric("after", "median_branch_misses"),
            before_ge_after_rounds=sum(1 for x in speedups if x is not None and x > 1.0),
            loadavg_before="; ".join(str(next((d.get("loadavg_at_start", "?") for d in docs if d.get("round") == r), "?")) for r in rs),
        ))
        compare.append(row)
    with open(os.path.join(out_dir, a.prefix + "_compare.csv"), "w", newline="") as f:
        keys = []
        for row in compare:
            for k in row.keys():
                if k not in keys: keys.append(k)
        w = csv.DictWriter(f, fieldnames=keys)
        w.writeheader()
        for row in compare: w.writerow({k: fmt(v) if isinstance(v, float) else v for k, v in row.items()})
    cmap = {(r["id"], r["layout"], r["policy"]): r for r in compare}
    # group summary
    groups = defaultdict(list)
    for row in compare: groups[(row["group"], row["layout"], row["policy"])].append(row)
    group_rows = []
    for (g, lay, pol), rows in sorted(groups.items()):
        pix = sum(r["pixels"] for r in rows)
        b_s = sum((r["pixels"] / (r["before_mpps_med"] * 1e6)) for r in rows if r["before_mpps_med"])
        a_s = sum((r["pixels"] / (r["after_mpps_med"] * 1e6)) for r in rows if r["after_mpps_med"])
        sp = [r["speedup_med"] for r in rows if r["speedup_med"] is not None]
        group_rows.append(dict(group=g, layout=lay, policy=pol, items=len(rows), pixels=pix,
                               before_mpps_weighted=(pix / b_s / 1e6 if b_s else None),
                               after_mpps_weighted=(pix / a_s / 1e6 if a_s else None),
                               weighted_speedup=((pix / a_s) / (pix / b_s) if a_s and b_s else None),
                               item_speedup_median=med(sp), item_speedup_min=(min(sp) if sp else None), item_speedup_max=(max(sp) if sp else None),
                               before_instr_med=med([r["before_instr_per_byte"] for r in rows if r["before_instr_per_byte"]]),
                               after_instr_med=med([r["after_instr_per_byte"] for r in rows if r["after_instr_per_byte"]]),
                               before_p95_ms_med=med([r["before_p95_ms_med"] for r in rows if r["before_p95_ms_med"] is not None]),
                               after_p95_ms_med=med([r["after_p95_ms_med"] for r in rows if r["after_p95_ms_med"] is not None])))
    with open(os.path.join(out_dir, a.prefix + "_groups.csv"), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(group_rows[0].keys())) if group_rows else None
        if w: w.writeheader(); [w.writerow({k: fmt(v) if isinstance(v, float) else v for k, v in r.items()}) for r in group_rows]
    # odd acceptance vs matched controls
    acc = []
    for key, r in sorted(cmap.items()):
        if r["group"] != "odd": continue
        ctrl_id = MATCH.get(r["id"], "")
        ctrl = cmap.get((ctrl_id, r["layout"], r["policy"]))
        acc.append(dict(odd_id=r["id"], matched_ctrl=ctrl_id, layout=r["layout"], width=r["width"], height=r["height"], policy=r["policy"],
                        before_mpps=r["before_mpps_med"], after_mpps=r["after_mpps_med"], speedup=r["speedup_med"],
                        before_p95_ms=r["before_p95_ms_med"], after_p95_ms=r["after_p95_ms_med"],
                        before_instr=r["before_instr_per_byte"], after_instr=r["after_instr_per_byte"],
                        before_branches=r["before_branches_per_byte"], after_branches=r["after_branches_per_byte"],
                        before_misses=r["before_branch_misses_per_byte"], after_misses=r["after_branch_misses_per_byte"],
                        ctrl_after_mpps=(ctrl["after_mpps_med"] if ctrl else None),
                        ctrl_before_mpps=(ctrl["before_mpps_med"] if ctrl else None),
                        after_vs_ctrl=(r["after_mpps_med"] / ctrl["after_mpps_med"] if ctrl and ctrl["after_mpps_med"] else None),
                        before_vs_ctrl=(r["before_mpps_med"] / ctrl["before_mpps_med"] if ctrl and ctrl["before_mpps_med"] else None),
                        ctrl_instr=(ctrl["after_instr_per_byte"] if ctrl else None),
                        speedup_ge_2x=(r["speedup_med"] is not None and r["speedup_med"] >= 2.0),
                        after_within_20pct_of_ctrl=(ctrl is not None and ctrl["after_mpps_med"] and r["after_mpps_med"] / ctrl["after_mpps_med"] >= 0.8)))
    with open(os.path.join(out_dir, a.prefix + "_acceptance.csv"), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(acc[0].keys())) if acc else None
        if w: w.writeheader(); [w.writerow({k: fmt(v) if isinstance(v, float) else v for k, v in r.items()}) for r in acc]
    summary = dict(variant=variant, rounds=rounds, loadavgs=loadavgs, compare=compare, groups=group_rows, acceptance=acc)
    with open(os.path.join(out_dir, a.prefix + "_summary.json"), "w") as f:
        json.dump(summary, f, indent=1, ensure_ascii=False)
    # markdown tables
    md = []
    md.append("# Geometry benchmark auto-summary (%s)" % a.prefix)
    md.append("")
    md.append("variant=%s; rounds=%s; loadavg: %s" % (variant, rounds, "; ".join("R%s %s→%s" % x for x in loadavgs)))
    md.append("")
    md.append("## Odd corpus items vs matched even crop controls")
    md.append("")
    md.append("| item | layout | policy | before G | after G | speedup | before P95 ms | after P95 ms | instr/B b→a | branches/B b→a | misses/B b→a | matched ctrl G | after/ctrl |")
    md.append("|---|---|---|---:|---:|---:|---:|---:|---|---|---|---:|---:|")
    g = lambda v, d=3: ("%%.%df" % d) % v if isinstance(v, (int, float)) else "-"
    for r in acc:
        md.append("| %s | %s | %s | %s | %s | %s× | %s | %s | %s→%s | %s→%s | %s→%s | %s | %s |" % (
            r["odd_id"], r["layout"], r["policy"], g(r["before_mpps"] / 1000.0), g(r["after_mpps"] / 1000.0), g(r["speedup"], 2),
            g(r["before_p95_ms"], 2), g(r["after_p95_ms"], 2), g(r["before_instr"], 2), g(r["after_instr"], 2),
            g(r["before_branches"], 2), g(r["after_branches"], 2), g(r["before_misses"], 3), g(r["after_misses"], 3),
            g((r["ctrl_after_mpps"] or 0) / 1000.0), g(r["after_vs_ctrl"], 2)))
    md.append("")
    md.append("## Group summary (pixel-weighted MP/s over median-of-rounds item medians)")
    md.append("")
    md.append("| group | layout | policy | items | before G | after G | weighted speedup | item speedup median [min,max] | instr/B b→a | P95 ms median b→a |")
    md.append("|---|---|---|---:|---:|---:|---:|---|---|---|")
    for r in group_rows:
        md.append("| %s | %s | %s | %d | %s | %s | %s× | %s [%s,%s] | %s→%s | %s→%s |" % (r["group"], r["layout"], r["policy"], r["items"],
            g((r["before_mpps_weighted"] or 0) / 1000.0), g((r["after_mpps_weighted"] or 0) / 1000.0), g(r["weighted_speedup"], 2),
            g(r["item_speedup_median"], 2), g(r["item_speedup_min"], 2), g(r["item_speedup_max"], 2),
            g(r["before_instr_med"], 2), g(r["after_instr_med"], 2), g(r["before_p95_ms_med"], 2), g(r["after_p95_ms_med"], 2)))
    md.append("")
    with open(os.path.join(out_dir, a.prefix + "_SUMMARY.md"), "w") as f: f.write("\n".join(md) + "\n")
    print("[summarize] wrote %s_{detail,compare,groups,acceptance}.csv, _summary.json, _SUMMARY.md in %s" % (a.prefix, out_dir))
    print("\n".join(md[:40]))

if __name__ == "__main__":
    main()
