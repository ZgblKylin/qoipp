#!/usr/bin/env python3
"""exp19-yuv manifest verification: 14 perf14 manifests / 762 items, bytes vs exp18_yuv/ref16/upstream.
YUV items run through exp19yuv (encode+decode), exp18yuv (cross decoder on exp19 streams), ref16, QOY3/4;
RGB/RGBA items run through ref16 + QOI (unchanged by Track 2). Output under research/qoi-next/exp19_yuv/results/.
"""
import csv, json, subprocess as sp, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
B = ROOT / "bin/qoi-next-research/build-exp19-yuv"
P = ROOT / "research/qoi-next/perf14"
E = ROOT / "research/qoi-next/exp19_yuv"
RES = E / "results"
MANIFESTS = [
    ("i420_full320", "i420", "yuv"),
    ("i420_strat", "i420", "yuv"),
    ("yuva_full119", "yuva", "yuv"),
    ("yuva_strat", "yuva", "yuv"),
    ("new4_i420", "i420", "yuv"),
    ("new4_yuva", "yuva", "yuv"),
    ("bear_i420", "i420", "yuv"),
    ("bear_yuva", "yuva", "yuv"),
    ("rgb_full59", "rgb", "rgb"),
    ("rgb_strat", "rgb", "rgb"),
    ("rgba_full148", "rgba", "rgb"),
    ("rgba_strat", "rgba", "rgb"),
    ("new4_rgba", "rgba", "rgb"),
    ("bear_rgba", "rgba", "rgb"),
]
def rel(p):
    return str(Path(p).resolve().relative_to(ROOT))
def run_manifest(name, fmt, kind):
    outdir = B / "verify" / name
    outdir.mkdir(parents=True, exist_ok=True)
    ver = outdir / "verify.csv"
    raw = outdir / "raw_samples.csv"
    if kind == "yuv":
        plugins = [("exp19yuv", "exp19yuv.so"), ("exp18yuv", "exp18yuv.so"), ("ref16", "ref16.so"), ("qoy_e2e", "qoy_e2e.so")]
    else:
        plugins = [("ref16", "ref16.so"), ("qoi_c", "qoi_c.so")]
    args = [str(B / "perf_driver"), "--manifest", f"{P}/manifests/{name}.tsv", "--format", fmt,
            "--cpu", "9", "--modes", "public", "--ops", "encode,decode", "--samples", "0",
            "--target-ms", "80", "--warmup-ms", "20", "--seed", "1607",
            "--out", rel(raw), "--verify-out", rel(ver)]
    for label, so in plugins:
        args += ["--plugin", rel(B / "plugins" / so) + ":" + label]
    if kind == "yuv":
        args += ["--cross-decoder", "exp18yuv", "--cross-labels", "exp19yuv"]
    log = outdir / "driver.log"
    t0 = time.time()
    with log.open("w") as f:
        r = sp.run(args, cwd=ROOT, stdout=f, stderr=f)
    print(f"[{name}] rc={r.returncode} {time.time()-t0:.1f}s", flush=True)
    if r.returncode != 0:
        print(log.read_text(errors="replace")[-1500:])
        raise SystemExit(1)
    return list(csv.DictReader(ver.open()))
def main():
    items = []
    failures = []
    cross_failures = []
    for name, fmt, kind in MANIFESTS:
        rows = run_manifest(name, fmt, kind)
        by_item = {}
        for r in rows:
            if int(r["own_public_ok"]) != 1:
                failures.append({"manifest": name, "label": r["label"], "item": r["item"], "own_public_ok": r["own_public_ok"]})
            if r["label"] == "exp19yuv" and int(r["cross_decode_ok"]) != 1:
                cross_failures.append({"manifest": name, "item": r["item"]})
            by_item.setdefault(r["item"], {"layout": r["fmt"]})[r["label"]] = int(r["stream_bytes"])
        for iid, d in by_item.items():
            rec = {"manifest": name, "item": iid, "layout": d["layout"]}
            for k, v in d.items():
                if k != "layout":
                    rec[k + "_bytes"] = v
            items.append(rec)
    summary = {"manifests": {}, "failures": failures, "cross_decode_failures": cross_failures,
               "note": "YUV via exp19yuv; exp19 streams cross-decoded by exp18yuv; RGB/RGBA via ref16 (Track 1 out of scope); bytes from perf14 public encode"}
    tot = {"exp19yuv_bytes": 0, "exp18yuv_bytes": 0, "ref16_bytes": 0, "qoy_e2e_bytes": 0, "qoi_c_bytes": 0}
    for name, fmt, kind in MANIFESTS:
        recs = [r for r in items if r["manifest"] == name]
        base = "qoy_e2e_bytes" if kind == "yuv" else "qoi_c_bytes"
        m = {"items": len(recs), "kind": kind, "layout": fmt}
        for lab in ["exp19yuv_bytes", "exp18yuv_bytes", "ref16_bytes", "qoy_e2e_bytes", "qoi_c_bytes"]:
            s = sum(r.get(lab, 0) for r in recs)
            m[lab] = s
            if lab in tot:
                tot[lab] += s
        mine = "exp19yuv_bytes" if kind == "yuv" else "ref16_bytes"
        w = t = l = 0
        worse = []
        for r in recs:
            a = r[mine]
            b = r[base]
            if a < b:
                w += 1
            elif a == b:
                t += 1
            else:
                l += 1
                worse.append({"item": r["item"], "mine": a, "base": b, "delta": a - b})
        m["vs_base"] = {"base": base, "wins": w, "ties": t, "losses": l, "not_smaller": sorted(worse, key=lambda d: -d["delta"])}
        if kind == "yuv":
            m["vs_exp18_delta"] = m["exp19yuv_bytes"] - m["exp18yuv_bytes"]
            m["vs_exp18_pct"] = round(100.0 * m["vs_exp18_delta"] / m["exp18yuv_bytes"], 4) if m["exp18yuv_bytes"] else 0.0
            m["vs_ref16_delta"] = m["exp19yuv_bytes"] - m["ref16_bytes"]
        summary["manifests"][name] = m
    summary["totals"] = tot
    summary["items_total"] = len(items)
    yuv_items = [r for r in items if "exp19yuv_bytes" in r]
    summary["yuv_items"] = len(yuv_items)
    i420_manifests = ["i420_full320", "i420_strat", "new4_i420", "bear_i420"]
    i420_recs = [r for r in items if r["manifest"] in i420_manifests]
    summary["i420_items"] = len(i420_recs)
    summary["i420_exp19_bytes"] = sum(r["exp19yuv_bytes"] for r in i420_recs)
    summary["i420_exp18_bytes"] = sum(r["exp18yuv_bytes"] for r in i420_recs)
    summary["i420_vs_exp18_delta"] = summary["i420_exp19_bytes"] - summary["i420_exp18_bytes"]
    summary["i420_vs_exp18_pct"] = round(100.0 * summary["i420_vs_exp18_delta"] / summary["i420_exp18_bytes"], 4)
    summary["i420_wins_vs_qoy3"] = sum(1 for r in i420_recs if r["exp19yuv_bytes"] < r["qoy_e2e_bytes"])
    summary["i420_losses_vs_qoy3"] = sum(1 for r in i420_recs if r["exp19yuv_bytes"] >= r["qoy_e2e_bytes"])
    summary["yuva_exp19_bytes"] = sum(r["exp19yuv_bytes"] for r in items if r["manifest"] in ["yuva_full119", "yuva_strat", "new4_yuva", "bear_yuva"])
    summary["yuva_exp18_bytes"] = sum(r["exp18yuv_bytes"] for r in items if r["manifest"] in ["yuva_full119", "yuva_strat", "new4_yuva", "bear_yuva"])
    summary["yuva_vs_exp18_delta"] = summary["yuva_exp19_bytes"] - summary["yuva_exp18_bytes"]
    summary["yuva_vs_exp18_pct"] = round(100.0 * summary["yuva_vs_exp18_delta"] / summary["yuva_exp18_bytes"], 4)
    summary["accept_i420_bytes_le_plus_0_5pct_vs_exp18"] = summary["i420_vs_exp18_pct"] <= 0.5
    summary["accept_i420_350_of_350_wins"] = summary["i420_wins_vs_qoy3"] == 350 and summary["i420_losses_vs_qoy3"] == 0
    summary["accept_bear_i420"] = summary["manifests"]["bear_i420"]["vs_exp18_delta"]
    summary["yuv_vs_ref16_delta"] = tot["exp19yuv_bytes"] - sum(r["ref16_bytes"] for r in yuv_items)
    summary["yuv_vs_ref16_pct"] = round(100.0 * summary["yuv_vs_ref16_delta"] / sum(r["ref16_bytes"] for r in yuv_items), 4)
    summary["all762_vs_ref16_delta"] = (tot["exp19yuv_bytes"] + sum(r["ref16_bytes"] for r in items if "exp19yuv_bytes" not in r)) - tot["ref16_bytes"]
    summary["all762_vs_ref16_pct"] = round(100.0 * summary["all762_vs_ref16_delta"] / tot["ref16_bytes"], 4)
    summary["all762_vs_upstream_pct"] = round(100.0 * ((tot["exp19yuv_bytes"] + sum(r["ref16_bytes"] for r in items if "exp19yuv_bytes" not in r)) - (tot["qoy_e2e_bytes"] + tot["qoi_c_bytes"])) / (tot["qoy_e2e_bytes"] + tot["qoi_c_bytes"]), 4)
    RES.mkdir(exist_ok=True)
    (RES / "bytes_summary_exp19yuv.json").write_text(json.dumps(summary, indent=1))
    cols = ["manifest", "item", "layout", "exp19yuv_bytes", "exp18yuv_bytes", "ref16_bytes", "qoy_e2e_bytes", "qoi_c_bytes"]
    with (RES / "verify_all_items.csv").open("w", newline="") as f:
        wr = csv.DictWriter(f, fieldnames=cols)
        wr.writeheader()
        for r in items:
            wr.writerow({c: r.get(c, "") for c in cols})
    print(json.dumps({k: summary[k] for k in ["items_total", "yuv_items", "i420_items", "failures", "cross_decode_failures",
        "i420_exp19_bytes", "i420_exp18_bytes", "i420_vs_exp18_delta", "i420_vs_exp18_pct",
        "i420_wins_vs_qoy3", "i420_losses_vs_qoy3", "yuva_exp19_bytes", "yuva_exp18_bytes", "yuva_vs_exp18_delta", "yuva_vs_exp18_pct",
        "accept_i420_bytes_le_plus_0_5pct_vs_exp18", "accept_i420_350_of_350_wins", "accept_bear_i420",
        "yuv_vs_ref16_delta", "yuv_vs_ref16_pct", "all762_vs_ref16_pct", "all762_vs_upstream_pct"]}, indent=1))
    for name, fmt, kind in MANIFESTS:
        m = summary["manifests"][name]
        print(f"{name:14s} items={m['items']:3d} exp19={m.get('exp19yuv_bytes',0):12d} exp18={m.get('exp18yuv_bytes',0):12d} ref16={m['ref16_bytes']:12d} base={m['qoy_e2e_bytes'] if kind=='yuv' else m['qoi_c_bytes']:12d} wins={m['vs_base']['wins']} ties={m['vs_base']['ties']} losses={m['vs_base']['losses']}")
main()
