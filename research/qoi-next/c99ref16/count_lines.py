#!/usr/bin/env python3
"""Count non-blank, non-comment physical lines of research/qoi-next/c99ref16/qoi_next.h.
Same rules as research/qoi-next/c99ref15/count_lines.py (strip comments respecting strings,
count every remaining non-whitespace line, including preprocessor/typedefs/tables).
"""
import os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__))

def strip_comments(text):
    out = []; i = 0; n = len(text); in_block = False; quote = None
    while i < n:
        ch = text[i]; nx = text[i + 1] if i + 1 < n else ''
        if in_block:
            if ch == '*' and nx == '/': in_block = False; i += 2; continue
            if ch == '\n': out.append('\n')
            i += 1; continue
        if quote:
            out.append(ch)
            if ch == '\\' and i + 1 < n: out.append(text[i + 1]); i += 2; continue
            if ch == quote: quote = None
            i += 1; continue
        if ch == '/' and nx == '/':
            while i < n and text[i] != '\n': i += 1
            continue
        if ch == '/' and nx == '*': in_block = True; i += 2; continue
        if ch in ('"', "'"): quote = ch; out.append(ch); i += 1; continue
        out.append(ch); i += 1
    return ''.join(out)

def count_file(path):
    text = open(path, 'r', encoding='utf-8').read()
    lines = strip_comments(text).split('\n')
    return lines, [bool(l.strip()) for l in lines]

def functions(lines, code):
    starts = []; depth = 0; cur = None
    for i, l in enumerate(lines):
        s = l.rstrip()
        if depth == 0:
            if cur is None and re.match(r'^[A-Za-z_][\w \t\*]*\b(\w+)\s*\(', l) and not s.endswith(';'):
                cur = (i, re.search(r'\b(\w+)\s*\(', l).group(1))
            opens = l.count('{'); closes = l.count('}')
            if cur is not None and opens:
                starts.append((cur[0], cur[1], l.count('{') - l.count('}'))); depth = opens - closes; cur = None
            elif cur is not None and ';' in l: cur = None
        else:
            depth += l.count('{') - l.count('}')
    out = []
    for k, (si, name, _) in enumerate(starts):
        end = starts[k + 1][0] if k + 1 < len(starts) else len(lines)
        out.append((name, sum(1 for j in range(si, end) if code[j]), si + 1, end))
    return out

MARKERS = [
    ("api_declarations", 0),
    ("swar_block_codec", "/* ---- shared 64-bit SWAR helpers"),
    ("rgb_rgba", "/* ---- RGB24 / RGBA32"),
    ("yuv_planar", "/* ---- I420 / YUVA420P"),
    ("container_api", "/* ---- QNC3 container and public API"),
]

def main():
    show_fn = '--functions' in sys.argv
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    core = args[0] if args else os.path.join(HERE, 'qoi_next.h')
    raw = open(core, 'r', encoding='utf-8').read().split('\n')
    lines, code = count_file(core)
    total = sum(code)
    bounds = []
    for name, marker in MARKERS:
        if marker == 0: bounds.append(0)
        else: bounds.append(next(i for i, l in enumerate(raw) if marker in l))
    bounds.append(len(raw))
    print('qoi_next.h: %d counted lines (non-blank, non-comment), %d physical lines' % (total, len(lines)))
    for k, (name, _) in enumerate(MARKERS):
        print('  module %-22s %4d' % (name, sum(code[bounds[k]:bounds[k + 1]])))
    print('  total counted %d; physical minus counted = %d blank/comment lines' % (total, len(lines) - total))
    if show_fn:
        print('  functions:')
        for name, c, a, b in functions(lines, code):
            print('    %-26s %4d  (lines %d-%d)' % (name, c, a, b - 1))
    return 0

if __name__ == '__main__':
    sys.exit(main())
