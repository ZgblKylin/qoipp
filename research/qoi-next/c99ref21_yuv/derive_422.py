#!/usr/bin/env python3
"""Derive deterministic I420/YUVA420P/I422/YUVA422P raws from bin/data rgb24+rgba32 items.

Source: 292 rgb24 + 157 rgba32 raw rows in bin/data/manifest.csv (449 items; 45 ids have both).
Frozen BT.601 limited-range integer formula; 2x2 box for 4:2:0, pure horizontal 2x1 box for 4:2:2
(odd width replicates the last column); rgb24 alpha = 255. Derived data is NOT native capture.
Outputs go under ignored bin/qoi-next-research/build-c99ref21-yuv/derived/ and manifests/results
under research/qoi-next/c99ref21_yuv/results/."""
import csv, hashlib, json, subprocess, time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
E = ROOT / "research/qoi-next/c99ref21_yuv"
B = ROOT / "bin/qoi-next-research/build-c99ref21-yuv"
RES = E / "results"
OUT = B / "derived"
LAYOUTS = ["i420", "yuva420p", "i422", "yuva422p"]

def sha_file(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for b in iter(lambda: f.read(8 << 20), b""):
            h.update(b)
    return h.hexdigest()

def rel(p):
    return Path(p).resolve().relative_to(ROOT).as_posix()

def main():
    RES.mkdir(parents=True, exist_ok=True)
    for lay in LAYOUTS:
        (OUT / lay).mkdir(parents=True, exist_ok=True)
        (OUT / "manifests").mkdir(parents=True, exist_ok=True)
    rows = []
    with open(ROOT / "bin/data/manifest.csv", encoding="utf-8-sig", newline="") as f:
        for r in csv.DictReader(f):
            if r["kind"] == "raw" and r["layout"] in ("rgb24", "rgba32"):
                rows.append(r)
    assert len(rows) == 449, len(rows)
    task = B / "derive_tasks.tsv"
    with task.open("w", encoding="utf-8", newline="\n") as f:
        f.write("id\tsrc_path\tlayout\tw\th\n")
        for r in rows:
            did = r["item_id"] + "__" + r["layout"]
            src = (ROOT / "bin/data" / r["path"]).resolve().relative_to(ROOT).as_posix()
            f.write(f"{did}\t{src}\t{r['layout']}\t{r['width']}\t{r['height']}\n")
    tool = B / "derive422"
    subprocess.run(["gcc", "-std=c99", "-O2", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
                    str(E / "derive422.c"), "-o", str(tool)], check=True)
    t0 = time.time()
    subprocess.run([str(tool), str(task), str(OUT)], check=True, cwd=ROOT)
    print(f"derive tool done in {time.time()-t0:.1f}s", flush=True)
    items = {}
    sha_lines = []
    for r in rows:
        did = r["item_id"] + "__" + r["layout"]
        W, H = int(r["width"]), int(r["height"])
        cw = (W + 1) // 2
        ch420 = (H + 1) // 2
        px = W * H
        sizes = {"i420": px + 2 * cw * ch420, "yuva420p": 2 * px + 2 * cw * ch420,
                 "i422": px + 2 * cw * H, "yuva422p": 2 * px + 2 * cw * H}
        for lay in LAYOUTS:
            p = OUT / lay / (did + ".raw")
            n = p.stat().st_size
            assert n == sizes[lay], (did, lay, n, sizes[lay])
            h = sha_file(p)
            sha_lines.append(f"{h}  {rel(p)}")
            items.setdefault(lay, []).append({
                "id": did, "layout": lay, "stratum": "derived/" + r["category"],
                "category": r["category"], "width": W, "height": H,
                "raw_path": rel(p), "raw_bytes": n, "raw_sha256": h,
                "source_layout": r["layout"], "source_id": r["item_id"],
            })
    header = ["id", "layout", "stratum", "category", "width", "height", "raw_path", "raw_bytes", "raw_sha256"]
    totals = {}
    for lay in LAYOUTS:
        mp = OUT / "manifests" / (lay + ".tsv")
        with mp.open("w", encoding="utf-8", newline="\n") as f:
            f.write("\t".join(header) + "\n")
            for it in items[lay]:
                f.write("\t".join(str(it[k]) for k in header) + "\n")
        totals[lay] = sum(it["raw_bytes"] for it in items[lay])
    (RES / "derived_422_sha256.txt").write_text("\n".join(sha_lines) + "\n", encoding="utf-8")
    # deterministic QEMU/ASan subsets: smallest items plus fixed strides across the list
    qrows = []
    for lay in ("i422", "yuva422p"):
        s = sorted(items[lay], key=lambda it: (it["raw_bytes"], it["id"]))[:12]
        qrows.extend(s)
    subheader = header
    def write_subset(name, subset):
        with (RES / name).open("w", encoding="utf-8", newline="\n") as f:
            f.write("\t".join(subheader) + "\n")
            for it in subset:
                f.write("\t".join(str(it[k]) for k in subheader) + "\n")
    write_subset("qemu_422_sample.tsv", qrows)
    srows = []
    for lay in ("i422", "yuva422p"):
        lst = items[lay]
        for k in range(0, len(lst), 17):
            srows.append(lst[k])
    write_subset("san_422_sample.tsv", srows)
    summary = {
        "schema": "c99ref21-yuv-derived-422-v1",
        "source": "bin/data/manifest.csv raw rows rgb24(292)+rgba32(157)=449; deterministic derivation, not native capture",
        "formula": "Y=((66R+129G+25B+128)>>8)+16; U=((-38R-74G+112B+128)>>8)+128; V=((112R-94G-18B+128)>>8)+128; clip 0..255; 4:2:0=2x2 box ((sum+2)>>2), 4:2:2=horizontal 2x1 box ((sum+1)>>1), odd width replicates last column; rgb24 alpha=255",
        "source_rows": len(rows), "unique_ids": len({r['item_id'] for r in rows}),
        "derived_items_per_layout": len(items["i422"]),
        "derived_total_bytes": totals,
        "derived_total_all_layouts": sum(totals.values()),
        "qemu_sample_items": len(qrows), "san_sample_items": len(srows),
        "elapsed_s": round(time.time() - t0, 1),
    }
    (RES / "derive_422_summary.json").write_text(json.dumps(summary, indent=1), encoding="utf-8")
    print(json.dumps(summary, indent=1))

if __name__ == "__main__":
    main()
