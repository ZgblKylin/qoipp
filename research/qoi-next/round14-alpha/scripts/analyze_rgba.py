#!/usr/bin/env python3
"""RGBA 0x24 failure (r11a10) actual stream ledger, QOI bridge and theoretical bounds."""
from pathlib import Path
from fractions import Fraction
import csv, json, math, sys
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from rgba_ledger import parse_rgba24, parse_qoi, group_alloc_qoi

ROOT = Path(__file__).resolve().parents[4]
BUILD = ROOT / "bin/qoi-next-research/build-alpha14"
RES = ROOT / "research/qoi-next/round14-alpha/results"
WTAB = (0, 2, 3, 4, 5, 6, 7, 8)


def s8(u):
    u &= 255
    return u - 256 if u >= 128 else u


def zz(d):
    return ((d * 2) if d >= 0 else ((-d) * 2 - 1)) & 255


def floor_bits(n, k):
    if k <= 0:
        return 0
    return (math.comb(n, k) - 1).bit_length() + k


def fnum(v):
    if isinstance(v, Fraction):
        return str(v.numerator) if v.denominator == 1 else "%.6f" % float(v)
    return v


def main():
    ident = "r11a10"
    it = next(r for r in csv.DictReader((BUILD / "items.tsv").open(), delimiter="\t") if r["id"] == ident)
    w, h = int(it["width"]), int(it["height"])
    raw = (ROOT / it["rgba_raw"]).read_bytes()
    assert len(raw) == w * h * 4
    cand = parse_rgba24((BUILD / "streams" / (ident + ".rgba.qnc")).read_bytes())
    qoi = parse_qoi((BUILD / "qoi" / (ident + ".qoi")).read_bytes())
    assert cand["w"] == w and cand["h"] == h and qoi["w"] == w and qoi["h"] == h
    # validate candidate decode roundtrip was already done by qn14 in encode_failures.py
    # candidate group accounting
    rows = []
    mode_acc = {}
    word_acc = {}
    ctrl_bits = 0
    data_bits = 0
    floor_total = 0
    # raw-driven residual counts for GW floor and per-group raw info
    for g in cand["groups"]:
        y = g["y"]
        gi = g["gi"]
        x0 = gi * 8
        mode = g["mode"]
        rec = dict(id=ident, y=y, gi=gi, x=x0, mode=mode, n=g["n"], bits=g["bits"],
                   control_bits=g["control"], payload_bits=g["payload"],
                   widths=" ".join(str(v) for v in g["widths"]),
                   words=";".join("%s:%d" % kv for kv in sorted(g["words"].items())))
        rows.append(rec)
        ctrl_bits += g["control"]
        data_bits += g["payload"]
        for k, v in g["words"].items():
            word_acc[k] = word_acc.get(k, 0) + v
        e = mode_acc.setdefault(mode, dict(records=0, groups=0, bits=0, control=0, payload=0, floor=0))
        e["records"] += 1
        e["groups"] += (g["n"] // 8) if mode == "RUN" else 1
        e["bits"] += g["bits"]
        e["control"] += g["control"]
        e["payload"] += g["payload"]
        # raw residual floor
        gb = 0
        if mode == "GW":
            prev = [0, 0, 0, 0]
            nz = [0, 0, 0, 0]
            for k in range(8):
                p = y * w + x0 + k
                r, gg, b, a = raw[4 * p], raw[4 * p + 1], raw[4 * p + 2], raw[4 * p + 3]
                vv = [(r - gg) & 255, gg, (b - gg) & 255, a]
                for j in range(4):
                    if zz(s8(vv[j] - prev[j])) != 0:
                        nz[j] += 1
                    prev[j] = vv[j]
            gb = sum(floor_bits(8, k) for k in nz)
        elif mode == "MASK":
            c = sum(g["words"].values())
            gb = floor_bits(8, c)
        elif mode in ("TAIL", "TAIL_REPEAT"):
            gb = 0
        e["floor"] += gb
        floor_total += gb
    assert ctrl_bits + data_bits == cand["payload_bits"]
    # QOI group allocation and bridge
    prop, start, kinds_start = group_alloc_qoi(qoi)
    bpr = w // 8
    ngroups = bpr * h
    # candidate per-group cost (RUN spread over covered groups)
    cand_cost = [Fraction(0)] * ngroups
    cand_mode = [None] * ngroups
    for g in cand["groups"]:
        idx = g["y"] * bpr + g["gi"]
        if g["mode"] == "RUN":
            ng = g["n"] // 8
            share = Fraction(g["bits"], ng)
            for j in range(ng):
                assert cand_mode[idx + j] is None
                cand_mode[idx + j] = "RUN"
                cand_cost[idx + j] = share
        else:
            assert cand_mode[idx] is None
            cand_mode[idx] = g["mode"]
            cand_cost[idx] += g["bits"]
    assert all(m is not None for m in cand_mode)
    assert sum(cand_cost) == cand["payload_bits"]
    assert sum(prop) == qoi["payload_bits"]
    bridge = []
    for mode in ("GW", "RUN", "MASK", "COPY", "TAIL", "TAIL_REPEAT"):
        cs = sum(cand_cost[i] for i in range(ngroups) if cand_mode[i] == mode)
        qp = sum(prop[i] for i in range(ngroups) if cand_mode[i] == mode)
        cnt = sum(1 for i in range(ngroups) if cand_mode[i] == mode)
        bridge.append(dict(id=ident, mode=mode, groups=cnt, cand_bits=cs, qoi_prop_bits=qp,
                           delta_bits=cs - qp))
    # QOI op ledger
    op_acc = {}
    for o in qoi["ops"]:
        e = op_acc.setdefault(o["kind"], dict(ops=0, pixels=0, bits=0))
        e["ops"] += 1
        e["pixels"] += o["n"]
        e["bits"] += o["bits"]
    # summary
    cand_total = cand["total_bytes"]
    qoi_total = qoi["total_bytes"]
    delta = cand_total - qoi_total
    fixed = cand["header_bytes"] + 4 - (qoi["header_bytes"] + qoi["eof_bytes"])
    pad = Fraction(cand["pad_bits"], 8)
    payload_delta = Fraction(cand["payload_bits"] - qoi["payload_bits"], 8)
    assert fixed + payload_delta + pad == delta, (fixed, payload_delta, pad, delta)
    control_upper_bits = cand["header_bytes"] * 8 + 32 + ctrl_bits
    sparse_upper_bits = cand["header_bytes"] * 8 + 32 + ctrl_bits + (data_bits - floor_total)
    summary = dict(
        id=ident, w=w, h=h, qoi_bytes=qoi_total, rgba24_bytes=cand_total, delta_bytes=delta,
        candidate_header_bytes=cand["header_bytes"], candidate_payload_bits=cand["payload_bits"],
        candidate_pad_bits=cand["pad_bits"], qoi_header_bytes=14, qoi_eof_bytes=8,
        qoi_payload_bits=qoi["payload_bits"], fixed_gap_bytes=fixed, payload_gap_bytes=payload_delta,
        pad_gap_bytes=pad, candidate_control_bits=ctrl_bits, candidate_data_bits=data_bits,
        optimistic_sparse_floor_bits=floor_total,
        label="THEORETICAL_UPPER_BOUND_NOT_MEASURED",
        control_only_upper_bytes=Fraction(control_upper_bits, 8),
        sparse_result_opt_upper_bytes=Fraction(sparse_upper_bits, 8),
        control_upper_minus_delta_bytes=Fraction(control_upper_bits, 8) - delta,
        sparse_upper_minus_delta_bytes=Fraction(sparse_upper_bits, 8) - delta)
    # write outputs
    for name, dicts, cols in [
        ("rgba24_summary.json", [summary], None),
        ("rgba24_group_ledger.csv", rows, ["id", "y", "gi", "x", "mode", "n", "bits", "control_bits", "payload_bits", "widths", "words"]),
        ("rgba24_mode_ledger.csv", [dict(id=ident, mode=k, **v) for k, v in sorted(mode_acc.items())], ["id", "mode", "records", "groups", "bits", "control", "payload", "floor"]),
        ("rgba24_word_ledger.csv", [dict(id=ident, word=k, count=v) for k, v in sorted(word_acc.items())], ["id", "word", "count"]),
        ("rgba24_qoi_bridge.csv", bridge, ["id", "mode", "groups", "cand_bits", "qoi_prop_bits", "delta_bits"]),
        ("rgba24_qoi_ops.csv", [dict(id=ident, kind=k, **v) for k, v in sorted(op_acc.items())], ["id", "kind", "ops", "pixels", "bits"]),
    ]:
        if name.endswith(".json"):
            (RES / name).write_text(json.dumps([{k: fnum(v) for k, v in s.items()} for s in dicts], indent=1), encoding="utf-8")
        else:
            with (RES / name).open("w", encoding="utf-8", newline="") as f:
                wr = csv.DictWriter(f, fieldnames=cols, extrasaction="ignore")
                wr.writeheader()
                for r in dicts:
                    wr.writerow({k: fnum(r.get(k, "")) for k in cols})
    print(json.dumps({k: fnum(v) for k, v in summary.items()}, indent=1))
    print("modes", {k: {kk: fnum(vv) for kk, vv in v.items()} for k, v in mode_acc.items()})
    print("words", word_acc)
    print("bridge", [(b["mode"], fnum(b["cand_bits"]), fnum(b["qoi_prop_bits"]), fnum(b["delta_bits"])) for b in bridge])
    print("qoi ops", op_acc)


if __name__ == "__main__":
    main()