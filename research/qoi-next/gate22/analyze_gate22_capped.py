#!/usr/bin/env python3
"""Post-measurement addendum: apply the pre-registered rerun cap (+5 rounds, merged total <=12).
Deviation: the frozen runner reused the initial samples count for reruns (strat 7 instead of +5), so strat
rerun CSVs contain 7 rerun rounds (14 merged > 12 cap). Primary analysis deterministically keeps the first 5
rerun rounds (round 0..4) for strat rerun suites; full suites already have 5 rerun rounds (total 10).
Uncapped 14-round outputs are preserved as *_uncapped14 for sensitivity. Thresholds/statistics unchanged."""
import csv, importlib.util, json, shutil, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
G = ROOT / "research/qoi-next/gate22"
B = ROOT / "bin/qoi-next-research/build-gate22"
RAW = G / "raw_samples"
RES = G / "results"
CAPPED = B / "capped_raw"
STRAT_RERUN_SUITES = ["rgba_strat", "i420_strat", "yuva_strat"]

# 1) preserve uncapped outputs
copies = [
    ("analysis_final.json", "analysis_final_uncapped14.json"),
    ("summary_final.json", "summary_final_uncapped14.json"),
    ("summary_final.csv", "summary_final_uncapped14.csv"),
    ("pairs_final.json", "pairs_final_uncapped14.json"),
    ("pairs_final.csv", "pairs_final_uncapped14.csv"),
    ("gate_status_final.json", "gate_status_final_uncapped14.json"),
]
for src, dst in copies:
    p = RES / src
    if p.exists() and not (RES / dst).exists():
        shutil.copyfile(p, RES / dst)

# 2) build capped raw dir
if CAPPED.exists():
    shutil.rmtree(CAPPED)
CAPPED.mkdir(parents=True)
kept = {}
for p in sorted(RAW.glob("*.csv")):
    name = p.name
    is_strat_rerun = name.endswith("__rerun.csv") and any(name.startswith(s + "__rerun") for s in STRAT_RERUN_SUITES)
    if is_strat_rerun:
        with p.open(newline="", encoding="utf-8") as f:
            rd = csv.DictReader(f)
            fields = rd.fieldnames
            rows = list(rd)
        keep = [r for r in rows if int(r["round"]) < 5]
        with (CAPPED / name).open("w", newline="", encoding="utf-8") as f:
            w = csv.DictWriter(f, fieldnames=fields)
            w.writeheader()
            w.writerows(keep)
        kept[name] = {"total_rerun_rows": len(rows), "kept_rows": len(keep),
                      "total_rounds_in_file": len({int(r["round"]) for r in rows}),
                      "kept_rounds": len({int(r["round"]) for r in keep})}
    else:
        shutil.copyfile(p, CAPPED / name)

# 3) run frozen analyzer against capped raw dir
spec = importlib.util.spec_from_file_location("gate22_analyze", G / "analyze_gate22.py")
az = importlib.util.module_from_spec(spec)
spec.loader.exec_module(az)
az.RAW = CAPPED
az.RES = RES
report = az.analyze("final")
az.write_outputs(report, "final")
(RES / "analysis_final_capped12.json").write_text(json.dumps(report, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")

# 4) annotate gate_status with primary variant
note = {
    "analysis_variant": "primary: pre-registered rerun cap applied (strat rerun first 5 rounds -> merged 12; full merged 10)",
    "rerun_deviation": "runner reused initial samples count for rerun (strat 7 not +5); see results/rerun_deviation.json; uncapped 14-round sensitivity in *_final_uncapped14.*",
    "kept_rows": kept,
}
for fn in ("gate_status_final.json", "gate_status.json"):
    p = RES / fn
    g = json.loads(p.read_text(encoding="utf-8"))
    g.update(note)
    p.write_text(json.dumps(g, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
shutil.copyfile(RES / "gate_status_final.json", RES / "gate_status_final_capped12.json")

dev = {
    "recorded_at": "2026-12-30T18:50:00+08:00",
    "issue": "frozen run_gate22.py rerun used the suite's initial sample count (strat 7, full 5) instead of the pre-registered +5 rounds; strat rerun suites (rgba_strat, i420_strat, yuva_strat) therefore produced 7 rerun rounds (14 merged), exceeding the frozen merged-round cap 12. Full rerun suites produced 5 rerun rounds (10 merged, within cap). 422 not rerun.",
    "resolution": "Primary analysis applies the frozen rule deterministically: merged total capped at 12 by keeping rerun rounds 0..4 (first 5) for the three strat suites. Full suites keep all 5 rerun rounds (total 10). No thresholds, seeds, statistics, members changed. All raw samples remain in raw_samples/ (uncapped); uncapped 14-round merge preserved in *_final_uncapped14.* as sensitivity.",
    "kept_rows": kept,
}
(RES / "rerun_deviation.json").write_text(json.dumps(dev, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")

print(f"[capped] phase=final overall={report['overall_status']} gated={report['gated_counts']}")
for p in report["pairs"]:
    if p["gated"]:
        print(f"  {p['suite']:24s} {p['candidate']}/{p['baseline']:10s} {p['op']:6s} rounds={p['rounds']:2d} "
              f"med={p['ratio_median']:.4f} CI=[{p['ci_lo']:.4f},{p['ci_hi']:.4f}] "
              f"thr={p['cmp']}{p['threshold']} -> {p['status']}")
print("kept:", json.dumps(kept))
