#!/usr/bin/env python3
"""Re-encode the frozen 16-item YUVA failure set with qn14 (merged c514d01a)."""
import csv, hashlib, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
BUILD = ROOT / "bin/qoi-next-research/build-repeat15"
QN = ROOT / "bin/qoi-next-research/build-alpha14/bin/qn14"


def sha256(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def main():
    (BUILD / "streams").mkdir(parents=True, exist_ok=True)
    (BUILD / "dec").mkdir(parents=True, exist_ok=True)
    items = list(csv.DictReader((ROOT / "bin/qoi-next-research/build-alpha14/items.tsv").open(), delimiter="\t"))
    rows = []
    for it in items:
        ident, w, h = it["id"], int(it["width"]), int(it["height"])
        raw = ROOT / it["yuva_raw"]
        assert sha256(raw) == it["yuva_sha256"], ident
        out = BUILD / "streams" / (ident + ".yuva.qnc")
        dec = BUILD / "dec" / (ident + ".yuva.raw")
        cp = subprocess.run([str(QN), "encode", "yuva", str(w), str(h), str(raw), str(out)],
                            capture_output=True, text=True)
        if cp.returncode != 0:
            raise SystemExit("encode failed %s: %s %s" % (ident, cp.stdout, cp.stderr))
        cp = subprocess.run([str(QN), "decode", str(out), str(dec), "yuva"],
                            capture_output=True, text=True)
        if cp.returncode != 0:
            raise SystemExit("decode failed %s: %s %s" % (ident, cp.stdout, cp.stderr))
        assert sha256(dec) == it["yuva_sha256"], ident
        assert out.stat().st_size == int(it["yuva_expected_bytes"]), ident
        assert sha256(out) == it["yuva_expected_sha256"], ident
        rows.append(dict(id=ident, width=w, height=h, bytes=out.stat().st_size,
                         sha256=sha256(out), roundtrip=1, expected=1))
        print(ident, out.stat().st_size, "ok")
    with open(BUILD / "streams_encoded.csv", "w", newline="") as f:
        wr = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
        wr.writeheader()
        wr.writerows(rows)
    print("ALL_16_MATCH_EXPECTED")


if __name__ == "__main__":
    main()
