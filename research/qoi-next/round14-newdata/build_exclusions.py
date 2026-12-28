#!/usr/bin/env python3
"""Build round14-newdata exclusion manifest (old 148 + round12/13 + their same-family).

Output only in ignored build-alpha14. Does not read any new candidate pixels.
"""
from pathlib import Path
import csv, json, os, re
ROOT = Path(__file__).resolve().parents[3]
BIN = ROOT / "bin/qoi-next-research"
OUT = BIN / "build-alpha14/newdata_exclusions.json"
HEX64 = re.compile(r"^[0-9a-f]{64}$")


def norm(p):
    return os.path.normcase(os.path.normpath(p))


def main():
    source_shas = set(); all_shas = set(); source_paths = set(); source_parents = set()
    csvs = [
        "research/qoi-next/round10-newdata/results/newdata_items.csv",
        "research/qoi-next/round11-newdata/results/r11_items.csv",
        "research/qoi-next/round12-newdata/results/r12_items.csv",
        "research/qoi-next/round12-newdata/results/r12_same_family_excluded.csv",
        "research/qoi-next/round13-newdata/results/r13_items.csv",
        "research/qoi-next/round13-newdata/results/r13_selection_anonymous.csv",
        "research/qoi-next/round13-newdata/results/r13_same_family_excluded.csv",
        "research/qoi-next/round11-newdata/results/r11_upstream_actual.csv",
    ]
    counts = {}
    for rel in csvs:
        p = ROOT / rel
        if not p.exists():
            counts[rel] = "missing"
            continue
        rows = list(csv.DictReader(p.open(encoding="utf-8", newline="")))
        counts[rel] = len(rows)
        for r in rows:
            for k, v in r.items():
                if isinstance(v, str) and k.lower().endswith("sha256") and HEX64.match(v.lower()):
                    all_shas.add(v.lower())
                    if k.lower() in ("source_sha256", "source_sha"):
                        source_shas.add(v.lower())
    # alpha9 TSV (tab separated)
    p = ROOT / "research/qoi-next/alpha9/items_alpha9.tsv"
    if p.exists():
        rows = list(csv.DictReader(p.open(encoding="utf-8", newline=""), delimiter="\t"))
        counts["alpha9_items_alpha9.tsv"] = len(rows)
        for r in rows:
            for k, v in r.items():
                if isinstance(v, str) and k.lower().endswith("sha256") and HEX64.match(v.lower()):
                    all_shas.add(v.lower())
                    if k.lower() == "source_sha256":
                        source_shas.add(v.lower())
    # ignored previous manifests (if present) for paths/parents and extra hashes
    ignored_files = [
        "data/round6/manifest.json", "data/round7/manifest.json", "data/round8/manifest.json",
        "data/round9/alpha_manifest.json", "data/round9/video_manifest.json",
        "build-alpha9/round3_alpha_rebuild/manifest.json",
        "build-round11-newdata/selection_frozen.json", "build-round12-newdata/selection_frozen.json",
    ]
    for rel in ignored_files:
        p = BIN / rel
        if not p.exists():
            counts["ignored:" + rel] = "missing"
            continue
        j = json.loads(p.read_text(encoding="utf-8"))
        items = j.get("items", []) if isinstance(j, dict) else j
        counts["ignored:" + rel] = len(items) if isinstance(items, list) else 1
        stack = [j]
        while stack:
            x = stack.pop()
            if isinstance(x, dict):
                stack.extend(x.values())
            elif isinstance(x, list):
                stack.extend(x)
            elif isinstance(x, str):
                if HEX64.match(x.lower()):
                    all_shas.add(x.lower())
                if ("\\" in x or ":" in x or x.startswith("/")) and len(x) < 400:
                    source_paths.add(norm(x)); source_parents.add(norm(os.path.dirname(x)))
    # round13 BearSheet family and old family path regexes (defence in depth)
    family_regex = [
        r"[\\/]examples[\\/]quick[\\/]particles[\\/](?:images|affectors[\\/]images)[\\/]",
        r"[\\/]skia[\\/]resources[\\/]images[\\/]",
        r"[\\/]planets-qml[\\/]images[\\/](?:solarsystemscope|nasa)[\\/]",
        r"[\\/]chattutorial[\\/]",
        r"[\\/]einstein\.png$",
        r"[\\/]imageelements[\\/]content[\\/](?:Bear|bear|title)",
    ]
    out = dict(schema="qoi-next-round14-newdata-exclusions-v1", counts=counts,
               source_shas=sorted(source_shas), union_forbidden_shas=sorted(all_shas),
               source_paths=sorted(source_paths), source_parents=sorted(source_parents),
               family_path_regexes=family_regex,
               note="union_forbidden_shas includes every 64-hex sha256 value found in listed historical tracked CSV/ignored manifests")
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(json.dumps(out, indent=1), encoding="utf-8")
    print(json.dumps({k: v for k, v in out.items() if not isinstance(v, list)}, indent=1))
    print("source_shas", len(source_shas), "union_forbidden", len(all_shas), "paths", len(source_paths), "parents", len(source_parents))


if __name__ == "__main__":
    main()