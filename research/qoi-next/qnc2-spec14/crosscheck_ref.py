#!/usr/bin/env python3
"""Cross-check the independent eight-profile spec decoder against c99ref14's C99 CLI.

Run in WSL from the worktree root after building bin/qoi-next-research/build-ref14/qnref:
  python3 research/qoi-next/qnc2-spec14/crosscheck_ref.py
Scratch raw/streams go to /tmp/spec14/xcheck; only crosscheck_results.json is written here.
"""
import json, os, random, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import check_examples as ce

BIN = os.environ.get("QN_REF14_BIN", os.path.join(ROOT, "bin/qoi-next-research/build-ref14/qnref"))
TMP = "/tmp/spec14/xcheck"
os.makedirs(TMP, exist_ok=True)
rng = random.Random(12014)

GEOM = {
    "rgb": (0, 3, 1, 1, False), "rgba": (1, 4, 1, 1, False),
    "i420": (2, 3, 2, 2, False), "yuva": (3, 4, 2, 2, True),
    "i422": (4, 3, 2, 1, False), "yuva422p": (5, 4, 2, 1, True),
    "i444": (6, 3, 1, 1, False), "yuva444p": (7, 4, 1, 1, True),
}
FLAG_TO_NAME = {0x00: "rgb", 0x24: "rgba", 0x01: "i420", 0x15: "yuva",
                0x41: "i422", 0x55: "yuva422p", 0x81: "i444", 0x95: "yuva444p"}

def raw_size(fmt, w, h):
    _, np, sx, sy, alpha = GEOM[fmt]
    if fmt == "rgb": return 3 * w * h
    if fmt == "rgba": return 4 * w * h
    cw, ch = (w + sx - 1) // sx, (h + sy - 1) // sy
    return w * h + 2 * cw * ch + (w * h if alpha else 0)

def gen(fmt, w, h, pat):
    n = raw_size(fmt, w, h)
    if pat == "zero": return bytes(n)
    if pat == "fill": return bytes([rng.randrange(256)]) * n
    if pat == "rand": return bytes(rng.randrange(256) for _ in range(n))
    if pat == "smallrand": return bytes(rng.randrange(4) for _ in range(n))
    _, np, sx, sy, alpha = GEOM[fmt]
    if fmt in ("rgb", "rgba"):
        ch = 3 if fmt == "rgb" else 4
        out = bytearray()
        rows = []
        for y in range(h):
            row = bytearray()
            for x in range(w):
                if pat == "rows": p = (x * 5 + y * 3) % 256
                elif pat == "grad": p = (x * 3 + y * 7) % 256
                elif pat == "few": p = ((x // 3 + y // 2) % 5) * 40
                elif pat == "rowrep": p = (x * 9 + (y // 2) * 17) % 256
                else: p = 0
                vals = (p, (p * 2 + x) % 256, (p * 3 + y) % 256, ((x + y) % 4) * 80 if pat == "few" else (p * 7 + x) % 256)
                row += bytes(vals[:ch])
            rows.append(bytes(row))
        if pat == "rowrep":
            return b"".join(rows[y - (y % 2)] for y in range(h))
        return b"".join(rows)
    cw, chh = (w + sx - 1) // sx, (h + sy - 1) // sy
    planes = [(w, h), (cw, chh), (cw, chh)] + ([(w, h)] if alpha else [])
    out = bytearray()
    for pi, (pw, ph) in enumerate(planes):
        rows = []
        for y in range(ph):
            if pat == "rowrep":
                yy = y // 2 * 2
                row = bytes(((x * 11 + yy * 7 + pi * 29) % 256) for x in range(pw))
            elif pat == "rows": row = bytes(((x * 5 + y * 3 + pi * 7) % 256) for x in range(pw))
            elif pat == "grad": row = bytes(((x * 3 + y * 7 + pi * 13) % 256) for x in range(pw))
            elif pat == "few": row = bytes(((((x // 3 + y // 2 + pi) % 5) * 40) % 256) for x in range(pw))
            else: row = bytes(pw)
            rows.append(row)
        if pat == "rowrep":
            out += b"".join(rows[y - (y % 2)] for y in range(ph))
        else:
            out += b"".join(rows)
    return bytes(out)

def encode_and_check(fmt, w, h, raw, label):
    rp = TMP + "/r.raw"; sp = TMP + "/s.qnc2"
    open(rp, "wb").write(raw)
    p = subprocess.run([BIN, "encode", fmt, str(w), str(h), rp, sp], capture_output=True, text=True)
    if p.returncode != 0:
        return False, {"label": label, "error": "encode failed: " + p.stderr.strip()}
    s = open(sp, "rb").read()
    try:
        got, bits, H = ce.decode(s)
        ok = got == raw
        return ok, {"label": label, "format": fmt, "width": w, "height": h, "ok": ok,
                    "bytes": len(s), "payload_bits": bits}
    except Exception as ex:
        return False, {"label": label, "error": repr(ex)}

def main():
    sizes = [(1, 1), (2, 3), (3, 1), (7, 5), (8, 1), (9, 2), (15, 3), (16, 1), (17, 4), (23, 7),
             (24, 3), (31, 2), (32, 5), (33, 3)]
    pats = ("zero", "fill", "rows", "grad", "few", "rand", "smallrand", "rowrep")
    cases = [(fmt, w, h, pat) for fmt in GEOM for (w, h) in sizes for pat in pats]
    rng.shuffle(cases)
    ok = 0; errs = []; by_fmt = {}
    for fmt, w, h, pat in cases:
        raw = gen(fmt, w, h, pat)
        good, item = encode_and_check(fmt, w, h, raw, pat)
        if good:
            ok += 1; by_fmt[fmt] = by_fmt.get(fmt, 0) + 1
        else:
            errs.append(["case", fmt, w, h, pat, item])
    print("crosscheck cases", len(cases), "ok", ok, "errors", len(errs), by_fmt)

    targeted = []
    # Repeated rows exercise COPY_UP for packed profiles and row shortcuts for planar profiles.
    for fmt in ("rgb", "rgba"):
        ch = 3 if fmt == "rgb" else 4
        r = bytearray()
        for x in range(16):
            p = [((x * 11 + 7) & 255), ((x * 23 + 3) & 255), ((x * 37 + 5) & 255), ((x * 13 + 9) & 255)]
            r += bytes(p[:ch])
        good, item = encode_and_check(fmt, 16, 3, bytes(r) * 3, "COPY_UP_" + fmt)
        targeted.append(item)
        if not good: errs.append(["targeted", item])
    # RGBA black 2 rows: new short-run COPY_UP selection (1..3 groups) and RUN >=4 groups.
    for groups in (1, 2, 3, 4):
        raw = bytes([0, 0, 0, 255]) * (8 * groups * 2)
        good, item = encode_and_check("rgba", 8 * groups, 2, raw, "RGBA_SHORT_COPY_UP_%d" % groups)
        targeted.append(item)
        if not good: errs.append(["targeted", item])
    for fmt in ("i420", "i422", "i444", "yuva", "yuva422p", "yuva444p"):
        w, h = 32, 4
        _, np, sx, sy, alpha = GEOM[fmt]
        cw, chh = (w + sx - 1) // sx, (h + sy - 1) // sy
        planes = [(w, h), (cw, chh), (cw, chh)] + ([(w, h)] if alpha else [])
        raw = bytearray()
        for pi, (pw, ph) in enumerate(planes):
            nonconst = pi in (0, 3) if alpha else pi == 0
            if nonconst:
                row = bytes((x * (7 + pi) + pi * 31) & 255 for x in range(pw))
                raw += row * ph
            else:
                # two-row periodic distinct rows for chroma planes
                rows = [bytes((x * (5 + pi) + yy * 13 + pi * 9) & 255 for x in range(pw)) for yy in range(2)]
                raw += b"".join(rows[y % 2] for y in range(ph))
        label = ("REPEAT_RUN_" if alpha else "COPY_ROW_") + fmt
        good, item = encode_and_check(fmt, w, h, bytes(raw), label)
        targeted.append(item)
        if not good: errs.append(["targeted", item])
    print("targeted row cases", sum(1 for x in targeted if x.get("ok")), "/", len(targeted))

    # Compare candidate C99 output byte-for-byte with every independently built example stream.
    r = subprocess.run([sys.executable, "-B", os.path.join(HERE, "check_examples.py")], capture_output=True, text=True)
    if r.returncode != 0:
        errs.append(["check_examples", r.stdout[-500:], r.stderr[-500:]])
    ex = json.load(open(os.path.join(HERE, "examples.json"), encoding="utf-8"))["examples"]
    ex_rows = []
    for e in ex:
        s = bytes.fromhex(e["hex"]); raw = bytes.fromhex(e["raw_hex"])
        fl = s[4]
        w, h, _ = None, None, None
        # parse W,H from the QNC2 header
        pos = 5; vals = []
        for _ in range(2):
            v = 0
            for i in range(3):
                b = s[pos]; pos += 1; v |= (b & 127) << (7 * i)
                if not (b & 128): break
            vals.append(v)
        w, h = vals
        fmt = FLAG_TO_NAME[fl]
        rp = TMP + "/ex.raw"; sp = TMP + "/ex.qnc2"
        open(rp, "wb").write(raw)
        p = subprocess.run([BIN, "encode", fmt, str(w), str(h), rp, sp], capture_output=True, text=True)
        okex = p.returncode == 0 and open(sp, "rb").read() == s
        ex_rows.append({"name": e["name"], "format": fmt, "ok": okex})
        if not okex:
            errs.append(["example", e["name"], p.stderr.strip()])
    print("examples", sum(1 for x in ex_rows if x["ok"]), "/", len(ex_rows))

    out = {"reference": "bin/qoi-next-research/build-ref14/qnref (c99ref14 candidate whole-image C99 API)",
           "seed": 12014, "sizes": sizes, "patterns": list(pats), "cases": len(cases), "ok": ok,
           "by_format_ok": by_fmt, "targeted_count": len(targeted),
           "targeted_ok": sum(1 for x in targeted if x.get("ok")), "targeted": targeted,
           "examples_count": len(ex_rows), "examples_ok": sum(1 for x in ex_rows if x["ok"]), "examples": ex_rows,
           "total_checked": len(cases) + len(targeted), "total_ok": ok + sum(1 for x in targeted if x.get("ok")),
           "errors": errs,
           "note": "Independent Python decoder written from QNC2-spec.md; qnref only used as encoder; raw/stream scratch in /tmp/spec14/xcheck."}
    open(os.path.join(HERE, "crosscheck_results.json"), "w", encoding="utf-8").write(json.dumps(out, ensure_ascii=False, indent=2) + "\n")
    if errs: sys.exit(1)

if __name__ == "__main__":
    main()
