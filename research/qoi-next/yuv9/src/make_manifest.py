#!/usr/bin/env python3
"""Generate SHA-256 manifests for the 306 final tailTagRow YUV9 bitstreams."""
import csv
import hashlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
B = ROOT / "bin/qoi-next-research/build-yuv9"
RES = B / "results"

with open(RES / "matrix_flags_7.csv", newline="", encoding="utf-8") as f:
    rows = list(csv.DictReader(f))
assert len(rows) == 306, len(rows)
stream_dir = B / "streams/tailTagRow"
files = sorted(stream_dir.glob("*.yuv8"))
assert len(files) == 306, len(files)
assert {p.stem for p in files} == {r["id"] for r in rows}

out = []
sha_lines = []
for r in rows:
    p = stream_dir / (r["id"] + ".yuv8")
    data = p.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    assert len(data) == int(r["encoded_bytes"]), (r["id"], len(data), r["encoded_bytes"])
    assert r["byte_match"] == "1" and r["roundtrip_exact"] == "1" and r["single_pass_ok"] == "1"
    rel = p.relative_to(ROOT).as_posix()
    out.append({"id": r["id"], "dataset": r["dataset"], "width": r["width"], "height": r["height"],
                "bytes": len(data), "payload_bits": r["payload_bits"], "sha256": digest,
                "relative_path": rel})
    sha_lines.append(digest + "  " + rel)

manifest_csv = RES / "tailTagRow_streams_manifest.csv"
sha_path = RES / "tailTagRow_streams.sha256"
with open(manifest_csv, "w", newline="", encoding="utf-8") as f:
    w = csv.DictWriter(f, fieldnames=["id", "dataset", "width", "height", "bytes", "payload_bits", "sha256", "relative_path"])
    w.writeheader(); w.writerows(out)
with open(sha_path, "w", encoding="utf-8", newline="\n") as f:
    f.write("\n".join(sha_lines) + "\n")
print(f"tailTagRow manifest: streams={len(out)} bytes={sum(x['bytes'] for x in out)} "
      f"manifest={manifest_csv.relative_to(ROOT)}")

# Supplemental round9-newdata 14 video I420 streams (outside the 306 total).
OUT = ROOT / "research/qoi-next/yuv9/results"
with open(OUT / "round9_newdata_flags7.csv", newline="", encoding="utf-8") as f:
    supp_rows = list(csv.DictReader(f))
assert len(supp_rows) == 14
supp_dir = B / "streams/round9_newdata_flags7"
supp_files = sorted(supp_dir.glob("*.yuv8"))
assert len(supp_files) == 14 and {p.stem for p in supp_files} == {r["id"] for r in supp_rows}
sout = []
sha_lines = []
for r in supp_rows:
    p = supp_dir / (r["id"] + ".yuv8")
    data = p.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    assert len(data) == int(r["encoded_bytes"]), (r["id"], len(data), r["encoded_bytes"])
    rel = p.relative_to(ROOT).as_posix()
    sout.append({"id": r["id"], "category": r["source_kind"], "width": r["width"], "height": r["height"],
                 "bytes": len(data), "payload_bits": r["payload_bits"], "sha256": digest, "relative_path": rel})
    sha_lines.append(digest + "  " + rel)
sm = RES / "round9_newdata_streams_manifest.csv"
ss = RES / "round9_newdata_streams.sha256"
with open(sm, "w", newline="", encoding="utf-8") as f:
    w = csv.DictWriter(f, fieldnames=["id", "category", "width", "height", "bytes", "payload_bits", "sha256", "relative_path"])
    w.writeheader(); w.writerows(sout)
with open(ss, "w", encoding="utf-8", newline="\n") as f:
    f.write("\n".join(sha_lines) + "\n")
print(f"round9-newdata manifest: streams={len(sout)} bytes={sum(x['bytes'] for x in sout)} manifest={sm.relative_to(ROOT)}")
