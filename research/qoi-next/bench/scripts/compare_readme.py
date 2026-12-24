#!/usr/bin/env python3
"""Compare local codec_compare CSV rows against the README x86-64 Xeon reference table."""
import csv
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[4]

def parse_triple(text: str):
    vals = [v.strip() for v in text.split("/")]
    if len(vals) != 3:
        raise ValueError("expected 3 values: " + text)
    return vals

def parse_readme():
    lines = (REPO / "README.md").read_text(encoding="utf-8").splitlines()
    start = next(i for i, l in enumerate(lines) if l.startswith("### x86-64"))
    end = next(i for i, l in enumerate(lines) if l.startswith("### AArch64"))
    out = {}
    codec = ""
    for line in lines[start:end]:
        if line.startswith("#### "):
            codec = "qoy" if "QOY" in line else "qoi"
            continue
        if not line.startswith("| 场景"):
            continue
        header = [c.strip() for c in line.strip().strip("|").split("|")]
        # bps / encode / decode triple columns are indexes 1,2,3 in the README table.
        bps_i = next(i for i, h in enumerate(header) if h.startswith("bps"))
        enc_i = next(i for i, h in enumerate(header) if h.startswith("编码"))
        dec_i = next(i for i, h in enumerate(header) if h.startswith("解码"))
        continue
    # second pass: read the data rows under each codec table
    codec = ""
    for line in lines[start:end]:
        if line.startswith("#### "):
            codec = "qoy" if "QOY" in line else "qoi"
            continue
        if not line.startswith("| ") or line.startswith("| 场景") or line.startswith("| ---"):
            continue
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if len(cells) != 6:
            continue
        scenario = cells[0]
        impls = ["qoipp" if codec == "qoi" else "qoypp", codec, "LZ4"]
        for impl, bps, enc, dec in zip(impls, parse_triple(cells[1]), parse_triple(cells[2]), parse_triple(cells[3])):
            out[(codec, scenario, impl)] = (float(bps), float(enc), float(dec))
    return out

def main():
    ref = parse_readme()
    local = {}
    for name in sys.argv[1:-1]:
        with open(name, newline="", encoding="utf-8") as f:
            for row in csv.DictReader(f):
                codec = row["codec"].lower()
                local[(codec, row["场景"], row["实现"])] = (
                    float(row["bps"]), float(row["编码 MP/s"]), float(row["解码 MP/s"]))
    out_path = Path(sys.argv[-1])
    out_path.parent.mkdir(parents=True, exist_ok=True)
    missing = []
    with out_path.open("w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["codec", "scenario", "impl", "bps_xeon", "bps_local", "bps_ratio_local_over_xeon",
                    "enc_mpps_xeon", "enc_mpps_local", "enc_ratio", "dec_mpps_xeon", "dec_mpps_local", "dec_ratio"])
        for key in sorted(ref, key=lambda k: (k[0], k[1], k[2])):
            if key not in local:
                missing.append(key)
                continue
            rb, re_, rd = ref[key]
            lb, le, ld = local[key]
            w.writerow([key[0], key[1], key[2], f"{rb:.3f}", f"{lb:.3f}", f"{lb / rb:.4f}" if rb else "-",
                        f"{re_:.2f}", f"{le:.2f}", f"{le / re_:.4f}" if re_ else "-",
                        f"{rd:.2f}", f"{ld:.2f}", f"{ld / rd:.4f}" if rd else "-"])
    print(f"wrote {out_path}; missing={missing}")

if __name__ == "__main__":
    main()
