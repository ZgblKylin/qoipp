#!/usr/bin/env python3
"""Generic counted-lines tool using the c99ref15 counting rule.
Rules: strip // and /* */ comments (respecting strings), count non-blank lines.
"""
import importlib.util, sys
sys.dont_write_bytecode = True
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
spec = importlib.util.spec_from_file_location('cnt15', ROOT / 'research/qoi-next/c99ref15/count_lines.py')
cnt = importlib.util.module_from_spec(spec); spec.loader.exec_module(cnt)

def count(path):
    lines, code = cnt.count_file(str(path))
    return sum(code), len(lines), lines, code

def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    funcs = '--functions' in sys.argv
    for a in args:
        p = Path(a); c, ph, lines, code = count(p)
        print(f'{p}: {c} counted lines, {ph} physical lines')
        if funcs:
            for name, n, s, e in cnt.functions(lines, code):
                print(f'  {name:28s} {n:4d}  (lines {s}-{e - 1})')
    return 0

if __name__ == '__main__':
    sys.exit(main())