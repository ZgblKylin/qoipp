#!/usr/bin/env python3
"""Build the ignored manifest for every current Alpha failure item plus provenance.

Failure definitions (baseline c339740, merged c514d0... candidate):
  * RGBA 0x24 strictly larger than QOI RGBA32: r11a10 (copy799/actual_148.csv).
  * YUVA 0x15 strictly larger than QOY4: 13 items in yuva11/comparison.csv,
    r11a12 (round11-newdata) and r13n00 BearSheet (round13-newdata).
No item is dropped based on the eventual analysis.
"""
from pathlib import Path
import csv, hashlib, json

ROOT = Path(__file__).resolve().parents[4]
BUILD = ROOT / "bin/qoi-next-research/build-alpha14"
RES = ROOT / "research/qoi-next/round14-alpha/results"
meta = list(csv.DictReader((ROOT / "research/qoi-next/alpha-yuva12/results/items14_meta.csv").open()))
old = {r["item"]: r for r in csv.DictReader((ROOT / "research/qoi-next/yuva11/results/comparison.csv").open())}
r11 = {r["id"]: r for r in csv.DictReader((ROOT / "research/qoi-next/round11-newdata/results/r11_candidates_actual.csv").open())}
r13 = {r["id"]: r for r in csv.DictReader((ROOT / "research/qoi-next/round13-newdata/results/r13_candidates_actual.csv").open())}
copy = {r["item"]: r for r in csv.DictReader((ROOT / "research/qoi-next/copy799/actual_148.csv").open())}
qoy = {r["item"]: r for r in csv.DictReader((ROOT / "research/qoi-next/alpha-yuva12/results/qoy_chunk_breakdown.csv").open())}
r13items = {r["id"]: r for r in csv.DictReader((ROOT / "research/qoi-next/round13-newdata/results/r13_items.csv").open())}
r11items = {r["id"]: r for r in csv.DictReader((ROOT / "research/qoi-next/round11-newdata/results/r11_items.csv").open())}


def sha_file(p):
    h = hashlib.sha256()
    with open(ROOT / p, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def add(rows, id, kinds, dataset, group, w, h, rgba, yuva, rgba_sha, yuva_sha):
    r = dict(id=id, kinds=kinds, dataset=dataset, group=group, width=w, height=h,
             rgba_raw=rgba, yuva_raw=yuva, rgba_sha256=rgba_sha, yuva_sha256=yuva_sha)
    if id in old:
        r.update(yuva_expected_bytes=old[id]["total_bytes"], yuva_expected_sha256=old[id]["stream_sha256"],
                 qoi_expected_bytes=copy[id]["qoi"], rgba24_expected_bytes=copy[id]["copy"], rgba24_expected_sha256=copy[id]["copy_sha256"],
                 qoy4_expected_bytes=old[id]["qoy4_bytes"], qoy4_expected_sha256="")
    elif id in r11:
        r.update(yuva_expected_bytes=r11[id]["yuva11_0x15_bytes"], yuva_expected_sha256=r11[id]["yuva11_0x15_stream_sha256"],
                 qoi_expected_bytes=r11[id]["qoi_bytes"], qoi_expected_sha256=r11[id]["qoi_stream_sha256"],
                 rgba24_expected_bytes=copy[id]["copy"], rgba24_expected_sha256=copy[id]["copy_sha256"],
                 qoy4_expected_bytes=r11[id]["qoy4_bytes"], qoy4_expected_sha256=r11[id]["qoy4_stream_sha256"])
    elif id in r13:
        r.update(yuva_expected_bytes=r13[id]["yuva11_0x15_bytes"], yuva_expected_sha256=r13[id]["yuva11_0x15_stream_sha256"],
                 qoi_expected_bytes=r13[id]["qoi_bytes"], qoi_expected_sha256=r13[id]["qoi_stream_sha256"],
                 rgba24_expected_bytes="242357", rgba24_expected_sha256="7bac0aa045c85c544c0d72ff22f0052abd8c4dfe01b6d6cbb8b51968a273164e",
                 qoy4_expected_bytes=r13[id]["qoy4_bytes"], qoy4_expected_sha256=r13[id]["qoy4_stream_sha256"])
    else:
        raise AssertionError(id)
    if id in qoy:
        r["qoy3_expected_bytes"] = qoy[id]["qoy3_bytes"]
    elif id in r13:
        r["qoy3_expected_bytes"] = "170480"  # review-rate13/bear.json prior QOY3 result
    else:
        r["qoy3_expected_bytes"] = ""
    rows.append(r)


rows = []
for m in meta:
    ident = m["item"]
    kinds = "yuva_fail+rgba_fail" if ident == "r11a10" else "yuva_fail"
    dataset = "old119" if ident in old else ("round11-newdata25" if ident in r11 else "?")
    add(rows, ident, kinds, dataset, m["group"], int(m["width"]), int(m["height"]),
        m["rgba_path"], m["yuva_path"], m["rgba_sha256"], m["yuva_sha256"])
# RGBA-only failure r11a10 (not in alpha-yuva12's 14)
m = r11["r11a10"]
mi = r11items["r11a10"]
add(rows, "r11a10", "rgba_fail", "round11-newdata25", "round11:c256", int(m["width"]), int(m["height"]),
    "bin/qoi-next-research/build-round11-newdata/raw/r11a10/rgba32.raw",
    "bin/qoi-next-research/build-round11-newdata/raw/r11a10/yuva420p.raw",
    mi["rgba32_sha256"], mi["yuva420p_sha256"])
# BearSheet YUVA failure (r13n00), raw restored from the installed Qt example in build-alpha14
m = r13items["r13n00"]
add(rows, "r13n00", "yuva_fail", "round13-newdata", "original_character_artwork/character_sheet", int(m["width"]), int(m["height"]),
    "bin/qoi-next-research/build-alpha14/raw/r13n00/rgba32.raw",
    "bin/qoi-next-research/build-alpha14/raw/r13n00/yuva420p.raw",
    m["rgba32_sha256"], m["yuva420p_sha256"])
out_path = BUILD / "items.tsv"
BUILD.mkdir(parents=True, exist_ok=True)
cols = ["id", "kinds", "dataset", "group", "width", "height", "rgba_raw", "yuva_raw", "rgba_sha256", "yuva_sha256",
        "yuva_expected_bytes", "yuva_expected_sha256", "qoi_expected_bytes", "qoi_expected_sha256",
        "rgba24_expected_bytes", "rgba24_expected_sha256", "qoy4_expected_bytes", "qoy4_expected_sha256",
        "qoy3_expected_bytes"]
with out_path.open("w", encoding="utf-8", newline="") as f:
    wr = csv.DictWriter(f, fieldnames=cols, delimiter="\t")
    wr.writeheader()
    for r in rows:
        wr.writerow(r)
# verify every raw that exists
bad = []
for r in rows:
    if r["yuva_raw"] and not r["yuva_raw"].startswith("yuva raw"):
        if sha_file(r["yuva_raw"]) != r["yuva_sha256"]:
            bad.append((r["id"], "yuva"))
    if r["rgba_raw"] and sha_file(r["rgba_raw"]) != r["rgba_sha256"]:
        bad.append((r["id"], "rgba"))
print("items", len(rows), "yuva_fail", sum("yuva_fail" in r["kinds"] for r in rows),
      "rgba_fail", sum("rgba_fail" in r["kinds"] for r in rows), "raw_bad", bad)
assert not bad