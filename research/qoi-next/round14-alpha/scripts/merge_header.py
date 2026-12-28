#!/usr/bin/env python3
"""Rebuild the copy799 + geom13 merged header into this agent's ignored build dir.

Reads only the two tracked candidate headers (read-only); never writes to other agents'
directories. Fails unless the reconstructed header is byte-identical to the
review-rate13 merged candidate (SHA-256 c514d01a...).
"""
from pathlib import Path
import hashlib
import sys

ROOT = Path(__file__).resolve().parents[4]
GEOM = ROOT / "research/qoi-next/geom13/proto/qoi_next.h"
COPY = ROOT / "research/qoi-next/copy799/qoi_next.h"
OUT = ROOT / "bin/qoi-next-research/build-alpha14/include/qoi_next.h"
EXPECT_HEADER = "c514d01a12b5ee269de2ab052b164ffe2bb46aa13ba9c403ba757b740a6692f5"
EXPECT_GEOM = "865ce9547e0f3b318c4252536ae83674a49c2b30afecc78db43f3a906555fab9"
EXPECT_COPY = "5dbf37e764cabbc61ae3daf6fbc4b8bef6e7a7feec2b59ed6e230be3fe61eb94"


def sha(b):
    return hashlib.sha256(b).hexdigest()


def rgb(s):
    return s[s.index("/* ---- RGB24 / RGBA32:"):s.index("static int qn_rgb_get(")]


def main():
    gb = GEOM.read_bytes()
    cb = COPY.read_bytes()
    assert sha(gb) == EXPECT_GEOM, "geom13 header SHA differs"
    assert sha(cb) == EXPECT_COPY, "copy799 header SHA differs"
    geo = gb.decode("utf-8")
    copy = cb.decode("utf-8")
    both = (geo.replace(rgb(geo), rgb(copy))
                .replace("Only chroma geometry and the", "Includes copy799 E for RGBA, geometry and")
                .replace("layoutflags table change; payload syntax and the four old profiles are",
                         "a minimal bit reader. Existing payload syntax remains"))
    assert both != geo and rgb(geo) != rgb(copy)
    get = """static int qn_get(QnBR *r, int n, uint32_t *out) {
    if (n < 0 || n > 32) return 0;
    if (n == 0) { *out = 0; return 1; }
    if (r->pos > r->bits || (uint64_t)n > r->bits - r->pos) {
        if (!r->code) r->code = QOI_NEXT_ERR_TRUNCATED;
        return 0;
    }
    int shift = (int)(r->pos & 7u);
    uint64_t v = 0;
    for (int i = 0; i < (n + shift + 7) / 8; i++)
        v |= (uint64_t)r->d[(r->pos >> 3) + i] << (8 * i);
    *out = (uint32_t)((v >> shift) & ((1ull << n) - 1ull));
    r->pos += (uint64_t)n;
    return 1;
}

"""
    new = both[:both.index("static int qn_get(")] + get + both[both.index("/* ---- shared sample transforms"):]
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(new, encoding="utf-8")
    got = sha(OUT.read_bytes())
    print("geom13", EXPECT_GEOM)
    print("copy799", EXPECT_COPY)
    print("merged", got, "expected", EXPECT_HEADER, "match", got == EXPECT_HEADER)
    if got != EXPECT_HEADER:
        sys.exit(1)


if __name__ == "__main__":
    main()
