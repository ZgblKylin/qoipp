#!/usr/bin/env python3
"""Tool-layer variants of the formal c99ref11 core for RGBA b6/b10 actual-stream checks.

The formal header only implements the final QOI_NEXT profile 0x24 (b=8). This
script mechanically substitutes the second-table width constants into ignored
build copies (not into the formal core) so that actual 0x1C/0x2C streams can
also be decoded/re-encoded. These copies are experiment adapters, not counted
toward the formal core budget and not a second formal implementation.
"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
CORE = os.path.dirname(HERE)
ROOT = os.path.abspath(os.path.join(CORE, "../../.."))
BUILD = os.environ.get("QN_C99REF11_BUILD", os.path.join(ROOT, "bin/qoi-next-research/build-c99ref11"))

def main():
    os.makedirs(BUILD, exist_ok=True)
    src = open(os.path.join(CORE, "qoi_next.h"), encoding="utf-8").read()
    cli = open(os.path.join(CORE, "qnref.c"), encoding="utf-8").read()
    for tag, bits, flag, shift, hi in (("b6", 6, "0x1C", 26, 2), ("b10", 10, "0x2C", 22, 6)):
        s = src
        assert s.count("(v * 2654435761u) >> 24") == 4
        s = s.replace("(v * 2654435761u) >> 24", "(v * 2654435761u) >> %d" % shift)
        assert s.count("bits > 12u") == 1 and s.count("bits = 12;") == 1
        s = s.replace("bits > 12u", "bits > %du" % (4 + bits)).replace("bits = 12;", "bits = %d;" % (4 + bits))
        old_hi = "                if (!qn_get(br, 4, &hi)) return 0;\n                idx = (b & 15u) | (hi << 4);"
        new_hi = "                if (!qn_get(br, %d, &hi)) return 0;\n                idx = (b & 15u) | (hi << 4);" % hi
        assert s.count(old_hi) == 1, "INDEX2 hi-read context"
        s = s.replace(old_hi, new_hi)
        assert s.count("0x24") >= 2
        s = s.replace("0x24", flag)
        open(os.path.join(BUILD, "qoi_next_%s.h" % tag), "w", encoding="utf-8", newline="").write(s)
        c = cli.replace('#include "qoi_next.h"', '#include "qoi_next_%s.h"' % tag)
        assert c != cli
        open(os.path.join(BUILD, "qnref_%s.c" % tag), "w", encoding="utf-8", newline="").write(c)
        print("variant %s: flags=%s b=%d shift=%d hi_bits=%d" % (tag, flag, bits, shift, hi))
    return 0

if __name__ == "__main__":
    sys.exit(main())
