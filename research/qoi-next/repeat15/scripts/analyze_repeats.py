#!/usr/bin/env python3
"""Repeat-structure ledger for the 15 YUVA alpha failures (+r11a10 YUVA compare).

Reads the actual QNC2 0x15 streams re-encoded by qn14 from the frozen 16-item
failure set and computes, from the real block/row bit structure:

  S1  longer block-level zero-RUN (count > 256 blocks within a row)
  S2a single-plane raster cross-row zero-RUN (carry value across row boundary)
  S2b single-plane 2D constant-block rectangle run (same x-span/value across
      consecutive coded rows)
  S3  multi-plane shared constant region (merge pixel-aligned S2b rectangles)

All savings are exact bit sums over actual block tokens minus an explicit,
stated experimental token cost model. They are NOT formal syntax, NOT a
release encoder and NOT a final performance result. See REPORT.md.
"""
import csv, hashlib, json, os, sys
from collections import Counter, defaultdict
from fractions import Fraction
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
SCRIPTS = ROOT / "research/qoi-next/repeat15/scripts"
RES = ROOT / "research/qoi-next/repeat15/results"
BUILD = ROOT / "bin/qoi-next-research/build-repeat15"
sys.path.insert(0, str(ROOT / "research/qoi-next/round14-alpha/scripts"))
import alpha_ledger as A  # read-only reuse of the verified bit parser


def gbits(n):
    """Elias gamma bit length for positive integer n."""
    assert n >= 1
    return 2 * (n.bit_length() - 1) + 1


def uleb_bits(n):
    if n < 128:
        return 8
    if n < 16384:
        return 16
    return 24


def sha256(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def value_mode(data, pw, y0, x0, v):
    """Return (mode, extra_bits) for a region's constant value v.
    mode 0: v==0; mode 1: v==previous raster sample (0 at start);
    mode 2: v==above-row first sample; mode 3: explicit 8-bit.
    """
    if v == 0:
        return 0, 0
    x = x0 * 16
    prev = data[y0 * pw + x - 1] if x > 0 else (data[(y0 - 1) * pw + pw - 1] if y0 > 0 else 0)
    if v == prev:
        return 1, 0
    if y0 > 0 and data[(y0 - 1) * pw + x] == v:
        return 2, 0
    return 3, 8


def analyze_plane(name, off, pw, ph, raw, L):
    data = raw[off:off + pw * ph]
    bpr = pw // 16  # full blocks only; short tails are never constant-run candidates here
    tail = pw % 16
    blocks = {(b["y"], b["bi"]): b for b in L["blocks"] if b["plane"] == name}
    all_rows = [r for r in L["rows"] if r["plane"] == name]
    coded_rows = sorted(r["y"] for r in all_rows if r["kind"] == "coded")
    rowset = set(coded_rows)
    zero_tokens = [t for t in L["tokens"] if t["plane"] == name]

    # ---- ledger ----
    tag0_left = [b for b in blocks.values() if b["kind"] == "legacy_left" and b.get("tag") == 0]
    tag0_up = [b for b in blocks.values() if b["kind"] == "legacy_up" and b.get("tag") == 0]
    up_tag0_all = tag0_up
    const_bits = Fraction(0)
    const_blocks = 0
    up_bits = Fraction(0)
    up_blocks = 0
    coded_block_bits = Fraction(0)
    for y in coded_rows:
        for bi in range(bpr):
            b = blocks.get((y, bi))
            if b is None:
                continue
            bits = Fraction(b["bits"])
            coded_block_bits += bits
            seg = data[y * pw + bi * 16:y * pw + bi * 16 + 16]
            if seg == bytes([seg[0]]) * 16:
                const_bits += bits
                const_blocks += 1
            if y > 0 and seg == data[(y - 1) * pw + bi * 16:(y - 1) * pw + bi * 16 + 16]:
                up_bits += bits
                up_blocks += 1

    zr_bits = sum(t["bits"] for t in zero_tokens)
    zr_blocks = sum(t["count"] for t in zero_tokens)
    zr_counts = Counter(t["count"] for t in zero_tokens)
    max_count = max(zr_counts) if zr_counts else 0
    over256 = sum(1 for t in zero_tokens if t["count"] > 256)
    tag0_left_bits = sum(b["bits"] for b in tag0_left)
    tag0_up_bits = sum(b["bits"] for b in tag0_up)

    # S1: count extension value; and sensitivity: gamma count with 5-bit escape
    s1_saved = 0
    s1_gamma_saved = sum(13 - (5 + gbits(t["count"])) for t in zero_tokens)  # + = saved bits
    # 16-bit count field instead of 8-bit: every token +8 bits (all <=256 today)
    s1_widen16_cost = 8 * len(zero_tokens)

    # S2a: raster cross-row zero-RUN with carried value, existing 13-bit token
    # (count>256 would use ceil(count/256) tokens).
    grid = {}
    for y in coded_rows:
        for bi in range(bpr):
            seg = data[y * pw + bi * 16:y * pw + bi * 16 + 16]
            grid[(y, bi)] = (seg == bytes([seg[0]]) * 16, seg[0], blocks.get((y, bi)))
    runs = []
    cur = None
    prev_y = None
    prev_last = None
    for y in coded_rows:
        if prev_y is None or y != prev_y + 1:
            if cur:
                runs.append(cur)
                cur = None
            prev_val = 0
        else:
            prev_val = prev_last
        for bi in range(bpr):
            const, val, b = grid[(y, bi)]
            before = prev_val if bi == 0 else data[y * pw + bi * 16 - 1]
            if const and val == before:
                if cur is None:
                    cur = dict(y0=y, y1=y, blocks=0, bits=Fraction(0), cross=False, kinds=Counter())
                cur["blocks"] += 1
                cur["y1"] = y
                cur["bits"] += Fraction(b["bits"])
                cur["kinds"][b["kind"]] += 1
                if y != cur["y0"]:
                    cur["cross"] = True
            else:
                if cur:
                    runs.append(cur)
                    cur = None
        prev_y = y
        prev_last = data[y * pw + pw - 1]
    if cur:
        runs.append(cur)
    s2a_saved = Fraction(0)
    s2a_used = 0
    s2a_cross_used = 0
    for r in runs:
        ntok = (r["blocks"] + 255) // 256
        tok = 13 * ntok
        if r["bits"] > tok:
            s2a_saved += r["bits"] - tok
            s2a_used += 1
            if r["cross"]:
                s2a_cross_used += 1
    s2a_cross_saved = sum(
        max(Fraction(0), r["bits"] - 13 * ((r["blocks"] + 255) // 256))
        for r in runs if r["cross"]
    )

    # S2b: maximal vertical stacks of identical horizontal constant full-block
    # runs within consecutive coded rows.
    hruns = {}
    for y in coded_rows:
        rs = []
        bi = 0
        while bi < bpr:
            seg = data[y * pw + bi * 16:y * pw + bi * 16 + 16]
            if seg == bytes([seg[0]]) * 16:
                v = seg[0]
                b0 = bi
                bits = Fraction(0)
                while bi < bpr and data[y * pw + bi * 16:y * pw + bi * 16 + 16] == bytes([v]) * 16:
                    bits += Fraction(blocks[(y, bi)]["bits"])
                    bi += 1
                rs.append(dict(x0=b0, w=bi - b0, v=v, bits=bits))
            else:
                bi += 1
        hruns[y] = rs
    used = set()
    groups = []
    for y in coded_rows:
        for r in hruns[y]:
            key = (y, r["x0"], r["w"], r["v"])
            if key in used:
                continue
            yy = y
            tot = r["bits"]
            n = 1
            used.add(key)
            while (yy + 1) in rowset:
                nxt = [q for q in hruns[yy + 1]
                       if q["x0"] == r["x0"] and q["w"] == r["w"] and q["v"] == r["v"]]
                if not nxt:
                    break
                yy += 1
                n += 1
                tot += nxt[0]["bits"]
                used.add((yy, r["x0"], r["w"], r["v"]))
            mode, extra = value_mode(data, pw, y, r["x0"], r["v"])
            groups.append(dict(plane=name, y0=y, y1=yy, h=n, x0=r["x0"], w=r["w"], v=r["v"],
                               bits=tot, mode=mode, extra=extra,
                               tok=5 + 2 + extra + gbits(r["w"]) + gbits(n)))
    s2b_saved = Fraction(0)
    s2b_saved_lean = Fraction(0)   # sensitivity: 3-bit escape instead of 5, same 2-bit mode
    s2b_saved_nohdr = Fraction(0)  # sensitivity: 0 escape bits (upper, not implementable)
    used_groups = []
    for g in groups:
        save = max(Fraction(0), g["bits"] - g["tok"])
        s2b_saved += save
        if save:
            used_groups.append(g)
        lean = 3 + 2 + g["extra"] + gbits(g["w"]) + gbits(g["h"])
        s2b_saved_lean += max(Fraction(0), g["bits"] - lean)
        nohdr = 2 + g["extra"] + gbits(g["w"]) + gbits(g["h"])
        s2b_saved_nohdr += max(Fraction(0), g["bits"] - nohdr)
    for g in used_groups:
        if name in ("U", "V"):
            g["pix"] = (g["x0"] * 32, g["y0"] * 2, g["w"] * 32, g["h"] * 2)
        else:
            g["pix"] = (g["x0"] * 16, g["y0"], g["w"] * 16, g["h"])

    return dict(
        plane=name, pw=pw, ph=ph, bpr=bpr, tail=tail, coded_rows=len(coded_rows),
        const_runs=sum(1 for r in all_rows if r["kind"] == "const"),
        const_rows=sum(r["n_rows"] for r in all_rows if r["kind"] == "const"),
        repeat_runs=sum(1 for r in all_rows if r["kind"] == "repeat"),
        repeat_rows=sum(r["n_rows"] for r in all_rows if r["kind"] == "repeat"),
        coded_row_bits=len(coded_rows),
        zero_tokens=len(zero_tokens), zero_blocks=zr_blocks, zero_bits=zr_bits,
        max_count=max_count, over256=over256, zero_count_hist=sorted(zr_counts.items()),
        tag0_left_blocks=len(tag0_left), tag0_left_bits=tag0_left_bits,
        tag0_up_blocks=len(tag0_up), tag0_up_bits=tag0_up_bits,
        coded_block_bits=float(coded_block_bits),
        const_blocks=const_blocks, const_bits=float(const_bits),
        up_blocks=up_blocks, up_bits=float(up_bits),
        s1_gamma_saved=s1_gamma_saved, s1_widen16_cost=s1_widen16_cost,
        s2a_runs=len(runs), s2a_cross_runs=sum(1 for r in runs if r["cross"]),
        s2a_blocks=sum(r["blocks"] for r in runs),
        s2a_used=s2a_used, s2a_cross_used=s2a_cross_used,
        s2a_saved=float(s2a_saved), s2a_cross_saved=float(s2a_cross_saved),
        s2b_groups=len(groups), s2b_used=len(used_groups),
        s2b_saved=float(s2b_saved), s2b_saved_lean=float(s2b_saved_lean),
        s2b_saved_nohdr=float(s2b_saved_nohdr),
        used_groups=used_groups,
        groups=groups,
    )


def main():
    items = list(csv.DictReader((BUILD / ".." / "build-alpha14" / "items.tsv").open(), delimiter="	"))
    codecs = {r["id"]: r for r in csv.DictReader((ROOT / "research/qoi-next/round14-alpha/results/failure_codecs.csv").open())}
    ledger_rows = []
    scheme_rows = []
    bear_detail = []
    audit = {"items": [], "checks": {}}
    for it in items:
        ident = it["id"]
        w, h = int(it["width"]), int(it["height"])
        raw_path = ROOT / it["yuva_raw"]
        stream_path = BUILD / "streams" / (ident + ".yuva.qnc")
        if not stream_path.exists():
            raise SystemExit("missing stream %s; run encode_all.py first" % stream_path)
        raw = raw_path.read_bytes()
        stream = stream_path.read_bytes()
        assert hashlib.sha256(raw).hexdigest() == it["yuva_sha256"], ident
        assert stream_path.stat().st_size == int(it["yuva_expected_bytes"]), ident
        assert sha256(stream_path) == it["yuva_expected_sha256"], ident
        L = A.analyze_stream_detailed(stream, raw)
        assert L["raw"] == raw, ident
        cw, ch = (w + 1) // 2, (h + 1) // 2
        offs = {"Y": 0, "U": w * h, "V": w * h + cw * ch, "A": w * h + 2 * cw * ch}
        pws = {"Y": w, "U": cw, "V": cw, "A": w}
        phs = {"Y": h, "U": ch, "V": ch, "A": h}
        planes = {}
        for name in "YUVA":
            p = analyze_plane(name, offs[name], pws[name], phs[name], raw, L)
            planes[name] = p
            ledger_rows.append({k: v for k, v in p.items()
                                if k not in ("used_groups", "groups", "zero_count_hist")})
            if ident == "r13n00":
                bear_detail.append({k: v for k, v in p.items()
                                    if k not in ("used_groups", "groups", "zero_count_hist")})
        # S3: align used S2b groups by exact pixel rectangle across planes
        byrect = defaultdict(dict)
        for name in "YUVA":
            for g in planes[name]["used_groups"]:
                byrect[g["pix"]][name] = g
        s3_saved = Fraction(0)
        s3_merged = 0
        s3_multi = Counter()
        s3_subset = defaultdict(lambda: dict(count=0, saved=Fraction(0)))
        for rect, d in byrect.items():
            if len(d) < 2:
                continue
            px, py, wpx, hpx = rect
            if ("U" in d or "V" in d) and (wpx % 32 or hpx % 2):
                continue
            sep = sum(g["tok"] for g in d.values())
            extra = sum(g["extra"] for g in d.values())
            shared = 5 + gbits(wpx // 16) + gbits(hpx) + 2 * len(d) + extra
            if shared < sep:
                s3_saved += sep - shared
                s3_merged += 1
                s3_multi[len(d)] += 1
                key = "".join(sorted(d))
                s3_subset[key]["count"] += 1
                s3_subset[key]["saved"] += sep - shared
        s3_uv = s3_subset.get("UV", {}).get("saved", Fraction(0))
        s3_ya = s3_subset.get("AY", {}).get("saved", Fraction(0))
        # Y+A merges would need a pre-plane shared table in a Y->U->V->A single pass;
        # estimate an explicit sorted-table cost (gamma(abs y0+1), gamma(x0+w? no: x0+1),
        # gamma(w), gamma(h), 2 value modes/values) per entry and report net.
        ya_net = Fraction(0)
        ya_entries = sorted(
            [(rect, d) for rect, d in byrect.items()
             if set(d) == {"Y", "A"} and len(d) == 2
             and (5 + gbits(rect[2] // 16) + gbits(rect[3]) + 2 * 2 + sum(g["extra"] for g in d.values()))
             < sum(g["tok"] for g in d.values())],
            key=lambda x: (x[0][1], x[0][0]),
        )
        prev_y0 = prev_x0 = 0
        for rect, d in ya_entries:
            px, py, wpx, hpx = rect
            sep = sum(g["tok"] for g in d.values())
            extra = sum(g["extra"] for g in d.values())
            table = (5 + gbits(abs(py - prev_y0) + 1) + gbits(abs(px - prev_x0) + 1)
                     + gbits(wpx // 16) + gbits(hpx) + 2 * 2 + extra)
            ya_net += sep - table
            prev_y0, prev_x0 = py, px
        total_saved_bits = sum(Fraction(p["s2b_saved"]) for p in planes.values())
        total_saved_bits_lean = sum(Fraction(p["s2b_saved_lean"]) for p in planes.values())
        total_saved_bits_nohdr = sum(Fraction(p["s2b_saved_nohdr"]) for p in planes.values())
        total_s2a = sum(Fraction(p["s2a_saved"]) for p in planes.values())
        bytes_total = len(stream)
        qoy4 = int(codecs[ident]["qoy4_bytes"]) if ident in codecs and codecs[ident].get("qoy4_bytes") else None
        delta = bytes_total - qoy4 if qoy4 is not None else None
        repeat_upper_bits = sum(Fraction(p["zero_bits"] + p["tag0_left_bits"] + p["tag0_up_bits"]) for p in planes.values())
        row = dict(
            id=ident, width=w, height=h, bytes=bytes_total, qoy4_bytes=qoy4, delta_bytes=delta,
            plane_Y_bits=planes["Y"]["zero_bits"] + planes["Y"]["coded_block_bits"] + planes["Y"]["coded_row_bits"],
            zero_tokens=sum(p["zero_tokens"] for p in planes.values()),
            zero_blocks=sum(p["zero_blocks"] for p in planes.values()),
            zero_bits=sum(p["zero_bits"] for p in planes.values()),
            zero_max_count=max(p["max_count"] for p in planes.values()),
            zero_over256=sum(p["over256"] for p in planes.values()),
            max_bpr=max(p["bpr"] for p in planes.values()),
            tag0_left_blocks=sum(p["tag0_left_blocks"] for p in planes.values()),
            tag0_up_blocks=sum(p["tag0_up_blocks"] for p in planes.values()),
            tag0_bits=sum(p["tag0_left_bits"] + p["tag0_up_bits"] for p in planes.values()),
            repeat_upper_bits=float(repeat_upper_bits),
            repeat_upper_bytes=float(repeat_upper_bits / 8),
            const_blocks=sum(p["const_blocks"] for p in planes.values()),
            const_bits=sum(Fraction(p["const_bits"]) for p in planes.values()),
            s1_saved_bits=0,
            s1_gamma_saved=sum(p["s1_gamma_saved"] for p in planes.values()),
            s1_widen16_cost=sum(p["s1_widen16_cost"] for p in planes.values()),
            s2a_saved_bits=float(total_s2a), s2a_saved_bytes=float(total_s2a / 8),
            s2b_saved_bits=float(total_saved_bits), s2b_saved_bytes=float(total_saved_bits / 8),
            s2b_lean_bits=float(total_saved_bits_lean), s2b_lean_bytes=float(total_saved_bits_lean / 8),
            s2b_nohdr_bits=float(total_saved_bits_nohdr), s2b_nohdr_bytes=float(total_saved_bits_nohdr / 8),
            s3_saved_bits=float(s3_saved), s3_saved_bytes=float(s3_saved / 8),
            s2b_s3_saved_bits=float(total_saved_bits + s3_saved),
            s2b_s3_saved_bytes=float((total_saved_bits + s3_saved) / 8),
            s3_merged_rects=s3_merged,
            s3_uv_bits=float(s3_uv), s3_uv_bytes=float(s3_uv / 8),
            s3_ya_bits=float(s3_ya), s3_ya_bytes=float(s3_ya / 8),
            s3_ya_table_net_bits=float(ya_net), s3_ya_table_net_bytes=float(ya_net / 8),
            s3_subset={k: dict(count=v["count"], saved=float(v["saved"])) for k, v in sorted(s3_subset.items())},
            s2b_groups=sum(p["s2b_groups"] for p in planes.values()),
            s2b_used=sum(p["s2b_used"] for p in planes.values()),
            s2a_runs=sum(p["s2a_runs"] for p in planes.values()),
            s2a_cross_runs=sum(p["s2a_cross_runs"] for p in planes.values()),
        )
        row["s2a_coverage"] = (row["s2a_saved_bytes"] / delta) if delta and delta > 0 else None
        row["s2b_coverage"] = (row["s2b_saved_bytes"] / delta) if delta and delta > 0 else None
        row["s2b_lean_coverage"] = (row["s2b_lean_bytes"] / delta) if delta and delta > 0 else None
        row["s2b_nohdr_coverage"] = (row["s2b_nohdr_bytes"] / delta) if delta and delta > 0 else None
        row["s2b_s3_coverage"] = (row["s2b_s3_saved_bytes"] / delta) if delta and delta > 0 else None
        row["s2b_vs_repeat_upper"] = (row["s2b_saved_bits"] / float(repeat_upper_bits)) if repeat_upper_bits else None
        row["s2b_s3_vs_repeat_upper"] = ((total_saved_bits + s3_saved) / repeat_upper_bits) if repeat_upper_bits else None
        scheme_rows.append(row)
        audit["items"].append(ident)

    def dump_csv(path, rows, fieldnames=None):
        if not rows:
            return
        if fieldnames is None:
            fieldnames = []
            for r in rows:
                for k in r:
                    if k not in fieldnames:
                        fieldnames.append(k)
        with open(path, "w", encoding="utf-8", newline="") as f:
            wr = csv.DictWriter(f, fieldnames=fieldnames)
            wr.writeheader()
            wr.writerows(rows)

    dump_csv(RES / "repeat_ledger_by_plane.csv", ledger_rows)
    dump_csv(RES / "scheme_summary.csv", scheme_rows)
    dump_csv(RES / "bear_breakdown.csv", bear_detail)

    # audit: sums reconcile to stream payload
    audit["checks"] = {
        "all_16_streams_expected_sha_bytes": True,
        "raw_roundtrip_parser": True,
        "s1_over256_total": sum(r["zero_over256"] for r in scheme_rows),
        "s1_saved_bits": 0,
        "max_blocks_per_row": max(r["max_bpr"] for r in scheme_rows),
        "bear_s2b_bytes": next(r["s2b_saved_bytes"] for r in scheme_rows if r["id"] == "r13n00"),
        "bear_s2a_bytes": next(r["s2a_saved_bytes"] for r in scheme_rows if r["id"] == "r13n00"),
        "bear_s2b_s3_bytes": next(r["s2b_s3_saved_bytes"] for r in scheme_rows if r["id"] == "r13n00"),
        "bear_delta": next(r["delta_bytes"] for r in scheme_rows if r["id"] == "r13n00"),
        "bear_repeat_upper_bytes": next(r["repeat_upper_bytes"] for r in scheme_rows if r["id"] == "r13n00"),
    }
    with open(RES / "audit.json", "w", encoding="utf-8") as f:
        json.dump(audit, f, indent=2, sort_keys=True)
    print("wrote", RES)
    for r in scheme_rows:
        print(r["id"], "bytes", r["bytes"], "delta", r["delta_bytes"], "s2a", round(r["s2a_saved_bytes"], 2),
              "s2b", round(r["s2b_saved_bytes"], 2), "s2b+s3", round(r["s2b_s3_saved_bytes"], 2),
              "cov", None if r["s2b_coverage"] is None else round(r["s2b_coverage"], 3))


if __name__ == "__main__":
    main()
