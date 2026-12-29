#!/usr/bin/env python3
import sys
from count_lines import count_file, functions
a = sys.argv[1]; b = sys.argv[2]
la, ca = count_file(a); lb, cb = count_file(b)
fa = {n: c for n, c, _, _ in functions(la, ca)}
fb = {n: c for n, c, _, _ in functions(lb, cb)}
names = list(dict.fromkeys(list(fa.keys()) + list(fb.keys())))
tot = 0
for n in names:
    x = fa.get(n, 0); y = fb.get(n, 0)
    if x != y:
        print('%-24s %4d -> %4d (%+d)' % (n, x, y, y - x)); tot += y - x
print('sum of function deltas: %+d' % tot)
