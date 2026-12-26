#!/usr/bin/env python3
"""Independently re-encode all 196 raw streams with untouched third_party QOI/QOY."""
import csv, os, subprocess, tempfile
from pathlib import Path
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
RAW = ROOT / "bin/qoi-next-research/data/round6/raw"
TOOL = Path(os.environ.get("RATE8_VERIFY_UPSTREAM_TOOL", "/tmp/rate8-verify-bin/upstream_ref"))

def main():
    rows = list(csv.DictReader(open(ROOT/"research/qoi-next/realset/results/all_streams.csv", encoding="utf-8")))
    idx = {p.stem: p for p in RAW.rglob("*.raw")}
    lines = []
    for r in rows:
        key = (r["item"][5:] if r["item"].startswith("auto_") else r["item"]) + "_" + r["layout"]
        lines.append("\t".join([r["item"], r["layout"], r["width"], r["height"], str(idx[key].resolve())]))
    tmp = Path(tempfile.mkdtemp(prefix="rate8-upstream-ref-"))
    mf = tmp / "manifest.tsv"; mf.write_text("\n".join(lines) + "\n", encoding="utf-8")
    out = HERE / "upstream_ref.csv"
    subprocess.run([str(TOOL), str(mf), str(out)], check=True)
    got = list(csv.DictReader(open(out, encoding="utf-8")))
    assert len(got) == 196
    assert all(r["roundtrip_ok"] == "1" for r in got)
    print("upstream reference re-encoded 196 streams, roundtrip_ok 196/196")

if __name__ == "__main__":
    main()
