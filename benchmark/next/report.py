"""Aggregate per-image medians (total pixels / total ns) and exact stream sizes."""
import csv
from collections import defaultdict
from argparse import ArgumentParser
import math


def bucket(row, field):
    rgb = row["layout"] in ("rgb24", "rgba32")
    family = "rgb" if rgb else "yuv"
    if field == "family":
        return family
    if field == "all":
        return "total"
    if field == "category":
        name = row["category"]
        if name not in ("auto", "photo", "game", "screen", "window", "ui_control", "video_frame"):
            name = "other"
        return family + "/" + name
    if field == "id":
        return row["layout"] + "/" + row["id"]
    return row[field]


def aggregate(rows, group):
    result = defaultdict(lambda: defaultdict(lambda: [0] * 5))
    for r in rows:
        cell = result[bucket(r, group)][r["codec"]]
        cell[0] += 1
        cell[1] += int(r["w"]) * int(r["h"])
        cell[2] += int(r["bytes"])
        cell[3] += float(r["encode_ns"])
        cell[4] += float(r["decode_ns"])
    return result


def summarize(rows, group):
    result = aggregate(rows, group)
    print("group                 count  codec            bytes      bpp   encMP/s   decMP/s")
    for key, codecs in sorted(result.items()):
        for codec, (n, px, size, enc, dec) in codecs.items():
            print(f"{key:22} {n:4}  {codec:9} {size:12} {size*8/px:8.3f}"
                  f" {px*1000/enc:9.1f} {px*1000/dec:9.1f}")


def check(rows, tolerance):
    """Require the same cases and improvement over each reference separately."""
    cases = defaultdict(set)
    for r in rows:
        key = (r["id"], r["layout"], r["w"], r["h"], r["raw"], r["category"])
        seen = cases[r["codec"]]
        if key in seen or any(not 0 < float(r[k]) < math.inf for k in
                              ("w", "h", "bytes", "encode_ns", "decode_ns")):
            raise SystemExit(f"invalid or repeated case {key}")
        seen.add(key)
    if not {"upstream", "next"} <= cases.keys() or any(
            s != cases["next"] for s in cases.values()):
        raise SystemExit("expected matched cases for upstream, next and all other codecs")
    passed = True
    for group in ("all", "family", "layout"):
        for key, codecs in sorted(aggregate(rows, group).items()):
            _, _, size, enc, dec = codecs["next"]
            for ref in ("upstream", "previous"):
                if ref not in codecs:
                    continue
                _, _, b, e, d = codecs[ref]
                gains = (1-size/b, e/enc-1, d/dec-1)
                ok = max(gains) > 0 and min(gains) >= -tolerance
                passed &= ok
                print(f"{key:10} vs {ref:8} saved {gains[0]:+7.2%}"
                      f"  enc {gains[1]:+7.2%}  dec {gains[2]:+7.2%}"
                      f"  {'PASS' if ok else 'FAIL'}")
    if not passed:
        raise SystemExit(1)


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("file")
    parser.add_argument("groups", nargs="*", default=["layout", "family", "all"])
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--csv", help="write exact aggregate counts and times")
    parser.add_argument("--tolerance", type=float, default=0.02)
    args = parser.parse_args()
    with open(args.file, newline="") as fh:
        data = list(csv.DictReader(fh))
    for field in args.groups:
        summarize(data, field)
    if args.check:
        check(data, args.tolerance)
    if args.csv:
        with open(args.csv, "w", newline="") as fh:
            out = csv.writer(fh, lineterminator="\n")
            out.writerow(("group", "key", "codec", "images", "pixels", "bytes",
                          "encode_ns", "decode_ns"))
            for field in args.groups:
                for key, codecs in sorted(aggregate(data, field).items()):
                    for codec, (n, pixels, size, enc, dec) in codecs.items():
                        out.writerow((field, key, codec, n, pixels, size,
                                      f"{enc:.1f}", f"{dec:.1f}"))
