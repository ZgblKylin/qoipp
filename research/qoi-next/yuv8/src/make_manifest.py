#!/usr/bin/env python3
"""Generate SHA-256 manifests for dumped YUV8 bitstreams and verify their sizes."""
import csv
import hashlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
B = ROOT / "bin/qoi-next-research/build-yuv8"
OUT = ROOT / "research/qoi-next/yuv8/results"


def read_csv(path):
    with open(path, newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


def build(label, result_csv, stream_dir, manifest_csv, sha_path, copy_manifest_to_results=False):
    rows = read_csv(result_csv)
    files = sorted(stream_dir.glob("*.yuv8"))
    assert len(files) == len(rows), (label, len(files), len(rows))
    expected_ids = {r["id"] for r in rows}
    assert {p.stem for p in files} == expected_ids, label
    out = []
    sha_lines = []
    for r in rows:
        p = stream_dir / (r["id"] + ".yuv8")
        data = p.read_bytes()
        digest = hashlib.sha256(data).hexdigest()
        assert len(data) == int(r["encoded_bytes"]), (label, r["id"], len(data), r["encoded_bytes"])
        rel = p.relative_to(ROOT).as_posix()
        out.append({"id": r["id"], "width": r["width"], "height": r["height"], "bytes": len(data),
                    "payload_bits": r["payload_bits"], "sha256": digest, "relative_path": rel})
        sha_lines.append(digest + "  " + rel)
    manifest_csv.parent.mkdir(parents=True, exist_ok=True)
    with open(manifest_csv, "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=["id", "width", "height", "bytes", "payload_bits", "sha256", "relative_path"])
        w.writeheader(); w.writerows(out)
    with open(sha_path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(sha_lines) + "\n")
    if copy_manifest_to_results:
        import shutil
        shutil.copyfile(manifest_csv, OUT / manifest_csv.name)
        shutil.copyfile(sha_path, OUT / sha_path.name)
    print(f"{label}: streams={len(out)} bytes={sum(x['bytes'] for x in out)} manifest={manifest_csv.relative_to(ROOT)}")
    return out


build("main", B / "results/verify.csv", B / "streams/main",
      B / "results/main_streams_manifest.csv", B / "results/main_streams.sha256")
build("round8", OUT / "round8_holdout.csv", B / "streams/round8",
      B / "results/round8_streams_manifest.csv", B / "results/round8_streams.sha256",
      copy_manifest_to_results=True)
