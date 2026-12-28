#!/usr/bin/env python3
"""Round14-alpha: full actual ledger + explicit theoretical upper bounds for all failures.

Actual outputs are exact stream facts (bits/bytes parsed from real streams).
Theoretical outputs live only in bounds_summary.csv / bear_summary['theory'] and are
optimistic upper bounds, not measured savings and not claimed to be achievable.
"""
from pathlib import Path
from fractions import Fraction
import csv, json, os, sys, time
from collections import defaultdict

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from alpha_ledger import analyze_stream_detailed
from qoy_blocks import parse_qoy
from analysis_common import (alpha_stats, y_region_map, chroma_region_map, plane_cost_map,
                             zero_left_up, hidden_rgb_stats, sparse_floor_bits)

ROOT = Path(__file__).resolve().parents[4]
BUILD = ROOT / "bin/qoi-next-research/build-alpha14"
RES = ROOT / "research/qoi-next/round14-alpha/results"
RES.mkdir(parents=True, exist_ok=True)


def sha_file(p):
    import hashlib
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def fnum(v, nd=6):
    if isinstance(v, Fraction):
        if v.denominator == 1:
            return str(v.numerator)
        return ("%." + str(nd) + "f") % float(v)
    return v


def wcsv(name, rows, cols=None, outdir=None):
    if not rows:
        return
    if cols is None:
        cols = []
        for r in rows:
            for k in r:
                if k not in cols:
                    cols.append(k)
    outdir = outdir or RES
    outdir.mkdir(parents=True, exist_ok=True)
    with (outdir / name).open("w", encoding="utf-8", newline="") as f:
        wr = csv.DictWriter(f, fieldnames=cols, extrasaction="ignore")
        wr.writeheader()
        for r in rows:
            wr.writerow({k: fnum(r.get(k, "")) for k in cols})


def kbucket(k):
    return str(k)


def main():
    t0 = time.time()
    items = list(csv.DictReader((BUILD / "items.tsv").open(), delimiter="\t"))
    codecs = {r["id"]: r for r in csv.DictReader((RES / "failure_codecs.csv").open())}
    breakdown_rows = []
    qoy_rows = []
    plane_rows = []
    k_rows = []
    tag_rows = []
    gamma_rows = []
    zrun_rows = []
    region_rows = []
    joint_rows = []
    hidden_rows = []
    tile_rows = []
    bound_rows = []
    bear_top = []
    audit = dict(items=[], checks=[])
    for it in items:
        ident = it["id"]
        w = int(it["width"]); h = int(it["height"])
        cw, ch = (w + 1) // 2, (h + 1) // 2
        ys = w * h; cs = cw * ch
        raw_rgba_path = ROOT / it["rgba_raw"]
        raw_yuva_path = ROOT / it["yuva_raw"]
        if not raw_rgba_path.exists():
            continue
        if not raw_yuva_path.exists():
            continue
        raw_rgba = raw_rgba_path.read_bytes()
        raw_yuva = raw_yuva_path.read_bytes()
        assert len(raw_yuva) == 2 * ys + 2 * cs
        Y = raw_yuva[:ys]; U = raw_yuva[ys:ys + cs]; V = raw_yuva[ys + cs:ys + 2 * cs]; A = raw_yuva[ys + 2 * cs:]
        alpha = A
        stream = (BUILD / "streams" / (ident + ".yuva.qnc")).read_bytes()
        led = analyze_stream_detailed(stream, raw_yuva)
        assert led["raw"] == raw_yuva
        q4 = parse_qoy((BUILD / "qoy" / (ident + ".qoy4")).read_bytes())
        q3 = parse_qoy((BUILD / "qoy" / (ident + ".qoy3")).read_bytes())
        assert q4["channels"] == 4 and q3["channels"] == 3
        assert sum(b["total_bytes"] for b in q4["blocks"]) == q4["chunk_bytes"]
        assert sum(b["total_bytes"] for b in q3["blocks"]) == q3["chunk_bytes"]
        planes = {p["plane"]: p for p in led["planes"]}
        yuv_bits = planes["Y"]["bits"] + planes["U"]["bits"] + planes["V"]["bits"]
        a_bits = planes["A"]["bits"]
        total = led["total_bytes"]
        q4b, q3b = q4["total_bytes"], q3["total_bytes"]
        marginal = q4b - q3b
        joint = (q4["colour_bytes"] + q4["run_bytes"]) - (q3["colour_bytes"] + q3["run_bytes"])
        assert marginal == q4["alpha_bytes"] + joint
        yuv_gap_a = Fraction(yuv_bits, 8) - (q3b - 22)
        yuv_gap_b = Fraction(yuv_bits, 8) - (q4["colour_bytes"] + q4["run_bytes"])
        a_gap_marg = Fraction(a_bits, 8) - marginal
        a_gap_alpha = Fraction(a_bits, 8) - q4["alpha_bytes"]
        fixed = led["header_bytes"] + 4 - 22
        pad = Fraction(led["pad_bits"], 8)
        delta = total - q4b
        recons = yuv_gap_a + a_gap_marg + fixed + pad
        assert recons == delta, (ident, recons, delta)
        codec = codecs[ident]
        breakdown_rows.append(dict(
            id=ident, dataset=it["dataset"], group=it["group"], kinds=it["kinds"], width=w, height=h,
            yuva15_bytes=total, qoy4_bytes=q4b, qoy3_bytes=q3b, delta_bytes=delta,
            qoy4_alpha_chunk_bytes=q4["alpha_bytes"], qoy4_colour_chunk_bytes=q4["colour_bytes"],
            qoy4_run_chunk_bytes=q4["run_bytes"], qoy3_colour_chunk_bytes=q3["colour_bytes"],
            qoy3_run_chunk_bytes=q3["run_bytes"], marginal_bytes=marginal, joint_bytes=joint,
            candidate_header_bytes=led["header_bytes"], payload_bits=led["payload_bits"],
            payload_bytes=led["payload_bytes"], pad_bits=led["pad_bits"],
            yuv_bits=yuv_bits, a_bits=a_bits,
            yuv_gap_vs_qoy3_bytes=yuv_gap_a, yuv_gap_vs_qoy4_colour_run_bytes=yuv_gap_b,
            a_gap_vs_marginal_bytes=a_gap_marg, a_gap_vs_alpha_chunk_bytes=a_gap_alpha,
            fixed_gap_bytes=fixed, pad_gap_bytes=pad, reconstruct_delta_bytes=recons,
            reconstruct_error=delta - recons,
            rgba24_bytes=codec.get("rgba24_bytes", ""), qoi_bytes=codec.get("qoi_bytes", ""),
            rgba24_minus_qoi=(-1 if False else "")))
        qoy_rows.append(dict(id=ident, qoy4_bytes=q4b, qoy3_bytes=q3b, marginal_bytes=marginal,
                             alpha_bytes=q4["alpha_bytes"], colour_bytes=q4["colour_bytes"], run_bytes=q4["run_bytes"],
                             alpha_chunks=q4["alpha_chunks"], colour_chunks=q4["colour_chunks"], run_chunks=q4["run_chunks"],
                             run_blocks=q4["run_blocks"], qoy3_colour_bytes=q3["colour_bytes"], qoy3_run_bytes=q3["run_bytes"],
                             qoy3_colour_chunks=q3["colour_chunks"], qoy3_run_chunks=q3["run_chunks"], qoy3_run_blocks=q3["run_blocks"],
                             joint_bytes=joint, counts_json=json.dumps(q4["counts"], sort_keys=True)))
        # ---------- plane ledger, k hist, tags, gamma, zero-run ----------
        item_mech = dict(id=ident, dataset=it["dataset"], width=w, height=h,
                         bits=led["payload_bits"], header_bytes=led["header_bytes"], pad_bits=led["pad_bits"])
        mech = defaultdict(int)
        for p in led["planes"]:
            name = p["plane"]
            row = dict(id=ident, plane=name, width=p["width"], height=p["height"], samples=p["samples"],
                       bits=p["bits"], bits_div8=Fraction(p["bits"], 8), row_coded=p["row_coded"],
                       row_coded_prefix_bits=p["row_coded_prefix_bits"], const_runs=p["const_runs"],
                       const_rows=p["const_rows"], const_bits=p["const_bits"], repeat_runs=p["repeat_runs"],
                       repeat_rows=p["repeat_rows"], repeat_bits=p["repeat_bits"], row_envelope_bits=p["row_coded_prefix_bits"] + p["const_bits"] + p["repeat_bits"],
                       gap8_blocks=p["gap8_blocks"], gap8_full_blocks=p["gap8_full_blocks"],
                       gap8_tail_blocks=p["gap8_tail_blocks"], gap8_left_blocks=p["gap8_left_blocks"],
                       gap8_up_blocks=p["gap8_up_blocks"], gap8_header_bits=p["gap8_header_bits"],
                       gap8_gamma_bits=p["gap8_gamma_bits"], gap8_value_bits=p["gap8_value_bits"],
                       gap8_nonzero_samples=p["gap8_nonzero_samples"],
                       legacy_left_blocks=p["legacy_left_blocks"], legacy_left_bits=p["legacy_left_bits"],
                       legacy_up_blocks=p["legacy_up_blocks"], legacy_up_bits=p["legacy_up_bits"],
                       legacy_tag0_blocks=p["legacy_left_zero_tag0_blocks"], zero_run_tokens=p["zero_run_tokens"],
                       zero_run_blocks=p["zero_run_blocks"], zero_run_bits=p["zero_run_bits"])
            # block-level aggregates
            bplane = [b for b in led["blocks"] if b["plane"] == name]
            legacy = [b for b in bplane if b["kind"].startswith("legacy")]
            gap8 = [b for b in bplane if b["kind"] == "gap8"]
            row["legacy_blocks"] = len(legacy)
            row["legacy_control_bits"] = sum(b["control_bits"] for b in legacy)
            row["legacy_payload_bits"] = sum(b["payload_bits"] for b in legacy)
            row["legacy_tag0_bits"] = sum(b["bits"] for b in legacy if b["tag"] == 0)
            row["legacy_gh_fixed_blocks"] = sum(1 for b in legacy if b["tag"] < 8)
            row["legacy_rice_blocks"] = sum(1 for b in legacy if 8 <= b["tag"] < 14)
            row["legacy_tag14_blocks"] = sum(1 for b in legacy if b["tag"] == 14)
            row["sparse_floor_bits"] = sum(sparse_floor_bits(b["n"], b["nz"]) for b in gap8 + legacy + [x for x in bplane if x["kind"] == "zero_run"])
            row["control_only_upper_bits"] = row["row_envelope_bits"] + p["zero_run_bits"] + p["gap8_header_bits"] + row["legacy_control_bits"]
            row["sparse_opt_upper_bits"] = row["row_envelope_bits"] + p["zero_run_bits"] + sum(b["bits"] - sparse_floor_bits(b["n"], b["nz"]) for b in gap8 + legacy)
            zr_plane = [t for t in led["tokens"] if t["plane"] == name]
            row["zero_run_short_tokens_le3"] = sum(1 for t in zr_plane if t["count"] <= 3)
            row["zero_run_short_bits_le3"] = sum(t["bits"] for t in zr_plane if t["count"] <= 3)
            plane_rows.append(row)
            for k, v in row.items():
                if isinstance(v, (int, Fraction)) and k not in ("width", "height", "samples"):
                    mech[k] += v
            # k histogram
            kh = defaultdict(lambda: [0, Fraction(0), Fraction(0), Fraction(0)])
            for b in bplane:
                k = b["nz"]
                e = kh[(b["kind"], k)]
                e[0] += 1; e[1] += b["bits"]; e[2] += b["control_bits"]; e[3] += b["payload_bits"]
            for (kind, k), (bn, bits, ctl, dat) in sorted(kh.items()):
                k_rows.append(dict(id=ident, plane=name, kind=kind, k=k, blocks=bn, bits=bits,
                                   bits_div8=Fraction(bits, 8), control_bits=ctl, payload_bits=dat))
            # legacy tags
            th = defaultdict(lambda: [0, 0, 0, 0])
            for b in legacy:
                e = th[(b["kind"], b["tag"])]
                e[0] += 1; e[1] += b["bits"]; e[2] += b["control_bits"]; e[3] += b["nz"]
            for (kind, tag), (bn, bits, ctl, nz) in sorted(th.items()):
                tag_rows.append(dict(id=ident, plane=name, kind=kind, tag=tag, blocks=bn, bits=bits,
                                     control_bits=ctl, payload_bits=bits - ctl, nz_sum=nz))
            # gap8 gamma hist
            gh = defaultdict(lambda: [0, 0])
            for b in gap8:
                for g in b["gaps"]:
                    kk = (g + 1).bit_length() - 1
                    gb = 2 * kk + 1
                    e = gh[g]
                    e[0] += 1; e[1] += gb
            if sum(v[1] for v in gh.values()) != p["gap8_gamma_bits"]:
                raise AssertionError((ident, name, "gamma hist", sum(v[1] for v in gh.values()), p["gap8_gamma_bits"]))
            for g, (cnt, gb) in sorted(gh.items()):
                gamma_rows.append(dict(id=ident, plane=name, gap=g, gap_bucket=str(g), count=cnt, gamma_bits=gb))
            # zero-run length hist
            zh = defaultdict(lambda: [0, 0])
            for t in zr_plane:
                c = t["count"]
                bucket = "1" if c == 1 else "2" if c == 2 else "3" if c == 3 else "4-8" if c <= 8 else "9-16" if c <= 16 else "17-64" if c <= 64 else "65-256"
                e = zh[bucket]
                e[0] += 1; e[1] += t["bits"]
            for bucket, (cnt, bits) in sorted(zh.items()):
                zrun_rows.append(dict(id=ident, plane=name, bucket=bucket, tokens=cnt, bits=bits,
                                      blocks_covered=sum(t["count"] for t in zr_plane if (
                                          ("1" if t["count"] == 1 else "2" if t["count"] == 2 else "3" if t["count"] == 3 else "4-8" if t["count"] <= 8 else "9-16" if t["count"] <= 16 else "17-64" if t["count"] <= 64 else "65-256") == bucket))))
        # ---------- raw/alpha maps, cost maps ----------
        ast = alpha_stats(alpha, w, h)
        yreg = y_region_map(alpha, w, h)
        creg = chroma_region_map(alpha, w, h)
        cmap = {}
        for plane, pw, ph, reg in [("Y", w, h, yreg), ("U", cw, ch, creg), ("V", cw, ch, creg), ("A", w, h, yreg)]:
            cm, bpr = plane_cost_map(led, plane, pw, ph)
            cmap[plane] = (cm, bpr)
            acc = defaultdict(lambda: defaultdict(int))
            for key, c in cm.items():
                r = reg[key]
                for ctype, cls in (("alpha_class", r["cat"]), ("boundary", str(r["boundary"]))):
                    a = acc[(ctype, cls)]
                    a["blocks"] += 1
                    a["bits"] += c["total"]
                    a["control_bits"] += c["control"]
                    a["data_bits"] += c["data"]
                    a["kinds_" + c["kind"]] += 1
                    if c["k"] is not None:
                        a["nz_sum"] += c["k"]
                        a["encoded_blocks"] += 1
                    a["kind_control_" + c["kind"]] += c["control"]
            for (ctype, cls), a in sorted(acc.items()):
                region_rows.append(dict(id=ident, plane=plane, class_type=ctype, cls=cls, blocks=a["blocks"],
                                        bits=a["bits"], bits_div8=Fraction(a["bits"], 8),
                                        control_bits=a["control_bits"], data_bits=a["data_bits"],
                                        gap8_blocks=a["kinds_gap8"], legacy_left_blocks=a["kinds_legacy_left"],
                                        legacy_up_blocks=a["kinds_legacy_up"], zero_run_blocks=a["kinds_zero_run"],
                                        row_coded_blocks=a["kinds_row_coded"], row_const_blocks=a["kinds_row_const"],
                                        row_repeat_blocks=a["kinds_row_repeat"], encoded_blocks=a["encoded_blocks"],
                                        nz_sum=a["nz_sum"]))
        hid = hidden_rgb_stats(raw_rgba, Y, U, V, alpha, w, h)
        # The per-pixel boundary bytearray is analysis input, not a CSV field:
        # keeping it wrote ~22 MB and broke default CSV field limits (round14-alpha audit).
        ast_out = {k: v for k, v in ast.items() if k != "boundary"}
        hidden_rows.append(dict(id=ident, width=w, height=h, **ast_out, **{k: v for k, v in hid.items()}))
        # ---------- joint Y/A, U/V repeat alignment (raw-based) ----------
        ya = defaultdict(lambda: [0, Fraction(0), Fraction(0)])
        for y in range(h):
            for bi in range(cmap["A"][1]):
                zl_y, zu_y = zero_left_up(Y, w, h, y, bi)
                zl_a, zu_a = zero_left_up(A, w, h, y, bi)
                key = "Yzl%d_Azl%d_Yzu%d_Azu%d" % (int(zl_y), int(zl_a), int(zu_y), int(zu_a))
                e = ya[key]
                e[0] += 1
                e[1] += cmap["Y"][0][(y, bi)]["total"] + cmap["A"][0][(y, bi)]["total"]
                e[2] += cmap["Y"][0][(y, bi)]["control"] + cmap["A"][0][(y, bi)]["control"]
        for key, (cnt, bits, ctl) in sorted(ya.items()):
            joint_rows.append(dict(id=ident, scope="Y_A_same16", pattern=key, units=cnt, bits=bits,
                                   control_bits=ctl, avg_bits_per_unit=Fraction(bits, cnt)))
        uv = defaultdict(lambda: [0, Fraction(0), Fraction(0)])
        for y in range(ch):
            for bi in range(cmap["U"][1]):
                zl_u, zu_u = zero_left_up(U, cw, ch, y, bi)
                zl_v, zu_v = zero_left_up(V, cw, ch, y, bi)
                key = "Uzl%d_Vzl%d_Uzu%d_Vzu%d" % (int(zl_u), int(zl_v), int(zu_u), int(zu_v))
                e = uv[key]
                e[0] += 1
                e[1] += cmap["U"][0][(y, bi)]["total"] + cmap["V"][0][(y, bi)]["total"]
                e[2] += cmap["U"][0][(y, bi)]["control"] + cmap["V"][0][(y, bi)]["control"]
        for key, (cnt, bits, ctl) in sorted(uv.items()):
            joint_rows.append(dict(id=ident, scope="U_V_same16", pattern=key, units=cnt, bits=bits,
                                   control_bits=ctl, avg_bits_per_unit=Fraction(bits, cnt)))
        # ---------- 32x2 tiles + QOY blocks ----------
        bprY = cmap["Y"][1]; bprA = cmap["A"][1]; bprU = cmap["U"][1]
        cwq = cw; chq = ch
        tiles_x = (w + 31) // 32; tiles_y = (h + 1) // 2
        assert tiles_x * 32 >= w and tiles_y * 2 >= h
        tacc = defaultdict(lambda: defaultdict(int))
        sum_tile_cand = Fraction(0)
        sum_tile_qoy = Fraction(0)
        for ty in range(tiles_y):
            for tx in range(tiles_x):
                cb = Fraction(0); cc = Fraction(0); ca = Fraction(0); cctl = Fraction(0)
                comp = defaultdict(Fraction); comp_c = defaultdict(Fraction); comp_a = defaultdict(Fraction)
                y_zl = True; y_zu = True; a_zl = True; a_zu = True
                contour = 0
                def addcost(c, is_a=False):
                    nonlocal cb, cc, ca, cctl
                    cb += c["total"]; cctl += c["control"]
                    if is_a: ca += c["total"]
                    else: cc += c["total"]
                    for kk in ("row_envelope", "zero_run", "gap8_header", "gap8_gamma", "gap8_value", "legacy_control", "legacy_payload"):
                        comp[kk] += c[kk]
                        (comp_a if is_a else comp_c)[kk] += c[kk]
                for yy in (2 * ty, 2 * ty + 1):
                    if yy >= h:
                        continue
                    for bx in (2 * tx, 2 * tx + 1):
                        if bx >= bprY:
                            continue
                        c = cmap["Y"][0][(yy, bx)]
                        addcost(c)
                        zl, zu = zero_left_up(Y, w, h, yy, bx)
                        y_zl &= zl; y_zu &= zu
                        if yreg[(yy, bx)]["boundary"]:
                            contour = 1
                        c = cmap["A"][0][(yy, bx)]
                        addcost(c, True)
                        zl, zu = zero_left_up(A, w, h, yy, bx)
                        a_zl &= zl; a_zu &= zu
                if ty < ch and tx < bprU:
                    for plane in ("U", "V"):
                        data = U if plane == "U" else V
                        c = cmap[plane][0][(ty, tx)]
                        addcost(c)
                        zl, zu = zero_left_up(data, cw, ch, ty, tx)
                        if plane == "U":
                            u_zl, u_zu = zl, zu
                        else:
                            v_zl, v_zu = zl, zu
                        if creg[(ty, tx)]["boundary"]:
                            contour = 1
                else:
                    u_zl = u_zu = v_zl = v_zu = False
                # default if U/V absent
                if not (ty < ch and tx < bprU):
                    u_zl = u_zu = v_zl = v_zu = False
                yuv_zl = y_zl and u_zl and v_zl
                yuv_zu = y_zu and u_zu and v_zu
                # tile alpha composition
                x0 = 32 * tx; x1 = min(x0 + 32, w)
                n0 = n255 = npart = tot = 0
                for yy in range(2 * ty, min(2 * ty + 2, h)):
                    seg = alpha[yy * w + x0:yy * w + x1]
                    tot += len(seg); n0 += seg.count(0); n255 += seg.count(255)
                    npart += len(seg) - seg.count(0) - seg.count(255)
                aclass = "A0" if n0 == tot else "A255" if n255 == tot else "PARTIAL" if npart == tot else "MIXED"
                # QOY blocks in tile (one 2x2-block row ty, 16 columns)
                q4b = Fraction(0); q4a = Fraction(0); q4c = Fraction(0); q3b = Fraction(0)
                tags = defaultdict(int)
                if ty < chq:
                    for kk in range(16):
                        bx = 16 * tx + kk
                        if bx >= cwq:
                            break
                        b4 = q4["blocks"][ty * cwq + bx]
                        b3 = q3["blocks"][ty * cwq + bx]
                        q4b += b4["total_bytes"]; q4a += b4["alpha_bytes"]; q4c += b4["colour_bytes"]
                        q3b += b3["total_bytes"]
                        tags[b4["colour_tag"]] += 1
                        for at in b4["alpha_tags"].split(";"):
                            if at:
                                tags[at] += 1
                key = (aclass, int(yuv_zl), int(a_zl), contour, int(yuv_zu), int(a_zu))
                e = tacc[key]
                e["tiles"] += 1; e["cand_bits"] += cb; e["cand_color_bits"] += cc; e["cand_a_bits"] += ca
                e["control_bits"] += cctl; e["qoy4_bytes"] += q4b; e["qoy4_alpha_bytes"] += q4a
                e["qoy4_colour_bytes"] += q4c; e["qoy3_bytes"] += q3b
                for kk, vv in comp.items():
                    e[kk] += vv
                for kk, vv in comp_c.items():
                    e["color_" + kk] += vv
                for kk, vv in comp_a.items():
                    e["a_" + kk] += vv
                sum_tile_cand += cb; sum_tile_qoy += q4b
                if ident == "r13n00":
                    bear_top.append(dict(tx=tx, ty=ty, alpha_class=aclass, yuv_left_zero=int(yuv_zl),
                                         a_left_zero=int(a_zl), yuv_up_zero=int(yuv_zu), a_up_zero=int(a_zu),
                                         contour=contour, tiles=1, cand_bits=cb, cand_color_bits=cc,
                                         cand_a_bits=ca, qoy4_bytes=q4b, qoy4_alpha_bytes=q4a,
                                         qoy4_colour_bytes=q4c, qoy3_bytes=q3b,
                                         delta_bytes=Fraction(cb, 8) - q4b,
                                         qoy_tags=json.dumps(dict(sorted(tags.items())), sort_keys=True)))
        assert sum_tile_cand == led["payload_bits"], (ident, sum_tile_cand, led["payload_bits"])
        assert sum_tile_qoy == q4["chunk_bytes"], (ident, sum_tile_qoy, q4["chunk_bytes"])
        for key, e in tacc.items():
            aclass, ylz, alz, contour, yuz, auz = key
            row = dict(id=ident, alpha_class=aclass, yuv_left_zero=ylz, a_left_zero=alz,
                       contour_tile=contour, yuv_up_zero=yuz, a_up_zero=auz,
                       cand_color_bits=e["cand_color_bits"], cand_a_bits=e["cand_a_bits"],
                       cand_bits=e["cand_bits"], control_bits=e["control_bits"],
                       qoy4_colour_bytes=e["qoy4_colour_bytes"], qoy4_alpha_bytes=e["qoy4_alpha_bytes"],
                       qoy4_bytes=e["qoy4_bytes"], qoy3_bytes=e["qoy3_bytes"],
                       delta_bytes=Fraction(e["cand_bits"], 8) - e["qoy4_bytes"],
                       row_envelope_bits=e["row_envelope"], zero_run_bits=e["zero_run"],
                       gap8_header_bits=e["gap8_header"], gap8_gamma_bits=e["gap8_gamma"],
                       gap8_value_bits=e["gap8_value"], legacy_control_bits=e["legacy_control"],
                       legacy_payload_bits=e["legacy_payload"],
                       color_row_envelope_bits=e["color_row_envelope"], color_zero_run_bits=e["color_zero_run"],
                       color_gap8_header_bits=e["color_gap8_header"], color_gap8_gamma_bits=e["color_gap8_gamma"],
                       color_gap8_value_bits=e["color_gap8_value"], color_legacy_control_bits=e["color_legacy_control"],
                       color_legacy_payload_bits=e["color_legacy_payload"],
                       a_row_envelope_bits=e["a_row_envelope"], a_zero_run_bits=e["a_zero_run"],
                       a_gap8_header_bits=e["a_gap8_header"], a_gap8_gamma_bits=e["a_gap8_gamma"],
                       a_gap8_value_bits=e["a_gap8_value"], a_legacy_control_bits=e["a_legacy_control"],
                       a_legacy_payload_bits=e["a_legacy_payload"])
            for f in ("tiles",):
                row[f] = e[f]
            tile_rows.append(row)
        # ---------- bounds summary ----------
        # mech now has sums over planes; add header/pad treated separately
        row_bits = mech["row_envelope_bits"]; zr_bits = mech["zero_run_bits"]
        gap8_h = mech["gap8_header_bits"]; gap8_g = mech["gap8_gamma_bits"]; gap8_v = mech["gap8_value_bits"]
        legacy_ctl = mech["legacy_control_bits"]
        sparse_floor = mech["sparse_floor_bits"]
        control_upper_bits = row_bits + zr_bits + gap8_h + legacy_ctl
        sparse_upper_bits = row_bits + zr_bits + sum(b["bits"] - sparse_floor_bits(b["n"], b["nz"])
                                                      for b in led["blocks"] if b["kind"] in ("gap8", "legacy_left", "legacy_up"))
        assert sparse_upper_bits >= control_upper_bits
        sparse_upper_bits = sparse_upper_bits
        # per-mechanism optimistic upper bounds (bytes)
        gap8_le2_bits = 0
        for b in led["blocks"]:
            if b["kind"] == "gap8" and b["nz"] <= 2:
                gap8_le2_bits += b["bits"] - sparse_floor_bits(b["n"], b["nz"])
        bound_rows.append(dict(
            id=ident, label="THEORETICAL_UPPER_BOUND_NOT_MEASURED",
            delta_bytes=delta, yuv_gap_vs_qoy3_bytes=yuv_gap_a, yuv_gap_vs_qoy4_colourrun_bytes=yuv_gap_b,
            a_gap_vs_marginal_bytes=a_gap_marg, a_gap_vs_alpha_chunk_bytes=a_gap_alpha,
            fixed_gap_bytes=fixed, pad_gap_bytes=pad,
            row_envelope_upper_bytes=Fraction(row_bits, 8),
            zero_run_all_upper_bytes=Fraction(zr_bits, 8),
            zero_run_short_le3_upper_bytes=Fraction(mech["zero_run_short_bits_le3"], 8),
            gap8_header_gamma_upper_bytes=Fraction(gap8_h + gap8_g, 8),
            gap8_k_le2_upper_bytes=Fraction(gap8_le2_bits, 8),
            legacy_control_upper_bytes=Fraction(legacy_ctl, 8),
            control_only_upper_bytes=Fraction(control_upper_bits, 8),
            sparse_result_opt_upper_bytes=Fraction(sparse_upper_bits, 8),
            control_upper_minus_delta_bytes=Fraction(control_upper_bits, 8) - delta,
            sparse_upper_minus_delta_bytes=Fraction(sparse_upper_bits, 8) - delta,
            control_upper_minus_yuvgap_bytes=Fraction(control_upper_bits, 8) - yuv_gap_a,
            sparse_upper_minus_yuvgap_bytes=Fraction(sparse_upper_bits, 8) - yuv_gap_a))
        # accumulate audit
        audit["items"].append(ident)
        audit["checks"].append(dict(id=ident, stream_sha_ok=codec.get("yuva15_sha_match", ""),
                                    yuva_roundtrip=codec.get("yuva15_roundtrip", ""),
                                    tile_cand_bits_equal=1, tile_qoy_bytes_equal=1,
                                    blocks=len(led["blocks"]), tokens=len(led["tokens"]), rows=len(led["rows"])))
        print(ident, "done", round(time.time() - t0, 1), "s", flush=True)
    wcsv("failure_breakdown.csv", breakdown_rows)
    wcsv("qoy_summary.csv", qoy_rows)
    wcsv("plane_ledger.csv", plane_rows)
    wcsv("k_hist.csv", k_rows)
    wcsv("legacy_tags.csv", tag_rows)
    wcsv("gap_gamma_hist.csv", gamma_rows)
    wcsv("zero_run_hist.csv", zrun_rows)
    wcsv("region_ledger.csv", region_rows)
    wcsv("joint_repeat.csv", joint_rows)
    wcsv("hidden_rgb.csv", hidden_rows)
    wcsv("tile_patterns.csv", tile_rows)
    wcsv("bounds_summary.csv", bound_rows)
    if bear_top:
        bear_top.sort(key=lambda r: r["delta_bytes"], reverse=True)
        wcsv("bear_tile_top_positive.csv", bear_top[:30])
        wcsv("bear_tile_top_negative.csv", list(reversed(bear_top[-30:])))
        # Full per-tile detail is large raw detail: keep it in the ignored build dir only.
        wcsv("bear_tiles_all.csv", [{k: v for k, v in r.items() if k != "qoy_tags"} for r in bear_top], outdir=BUILD / "detail")
    (RES / "audit.json").write_text(json.dumps(audit, indent=1), encoding="utf-8")
    print("DONE", len(audit["items"]), round(time.time() - t0, 1), "s")


if __name__ == "__main__":
    main()