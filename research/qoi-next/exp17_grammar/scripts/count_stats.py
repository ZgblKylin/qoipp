#!/usr/bin/env python3
import sys, os, re
from count_lines import count_file
def stats(path):
    lines, code = count_file(path)
    counted = sum(code)
    phys = len(lines)
    semi = sum(l.count(';') for l in lines)
    semi_counted = sum(l.count(';') for l, c in zip(lines, code) if c)
    over120 = sum(1 for l, c in zip(lines, code) if c and len(l) > 120)
    maxw = max((len(l) for l, c in zip(lines, code) if c), default=0)
    return counted, phys, semi, semi_counted, over120, maxw
if __name__ == '__main__':
    for p in sys.argv[1:]:
        c, ph, s, sc, o, m = stats(p)
        print('%s: counted=%d physical=%d semicolons=%d semicolons_counted=%d lines>120=%d maxwidth=%d' % (p, c, ph, s, sc, o, m))
