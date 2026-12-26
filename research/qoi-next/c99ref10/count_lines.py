#!/usr/bin/env python3
"""Count non-blank, non-comment physical lines of the formal c99ref10 core.

Rules: strip // and /* */ comments (respecting strings), then count a line if
any non-whitespace character remains. Preprocessor lines, typedefs, tables,
declarations and validation all count. Blank / comment-only lines do not.
The optional CLI qnref.c is reported separately and never added to the budget.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))

def strip_comments(text):
    out = []
    i, n = 0, len(text)
    in_block = False
    quote = None
    while i < n:
        ch = text[i]
        nx = text[i + 1] if i + 1 < n else ''
        if in_block:
            if ch == '*' and nx == '/':
                in_block = False
                i += 2
                continue
            if ch == '\n':
                out.append('\n')
            i += 1
            continue
        if quote:
            out.append(ch)
            if ch == '\\' and i + 1 < n:
                out.append(text[i + 1])
                i += 2
                continue
            if ch == quote:
                quote = None
            i += 1
            continue
        if ch == '/' and nx == '/':
            while i < n and text[i] != '\n':
                i += 1
            continue
        if ch == '/' and nx == '*':
            in_block = True
            i += 2
            continue
        if ch in ('"', "'"):
            quote = ch
            out.append(ch)
            i += 1
            continue
        out.append(ch)
        i += 1
    return ''.join(out)

def count_file(path):
    text = open(path, 'r', encoding='utf-8').read()
    stripped = strip_comments(text)
    lines = stripped.split('\n')
    code = [bool(l.strip()) for l in lines]
    return lines, code

def functions(lines, code):
    starts = []
    depth = 0
    cur = None
    for i, l in enumerate(lines):
        s = l.rstrip()
        if depth == 0:
            if cur is None and re.match(r'^[A-Za-z_][\w \t\*]*\b(\w+)\s*\(', l) and not s.endswith(';'):
                cur = (i, re.search(r'\b(\w+)\s*\(', l).group(1))
            opens = l.count('{')
            closes = l.count('}')
            if cur is not None and opens:
                starts.append((cur[0], cur[1], l.count('{') - l.count('}')))
                depth = opens - closes
                cur = None
            elif cur is not None and ';' in l:
                cur = None
        else:
            depth += l.count('{') - l.count('}')
            if depth == 0:
                si, name, _ = starts[-1]
                starts[-1] = (si, name, i)
    out = []
    for k, (si, name, _) in enumerate(starts):
        end = starts[k + 1][0] if k + 1 < len(starts) else len(lines)
        c = sum(1 for j in range(si, end) if code[j])
        out.append((name, c, si + 1, end))
    return out

MARKERS = [
    ("api_declarations", 0),
    ("bit_crc_buffers", "typedef struct { uint8_t *p;"),
    ("color_rgb_rgba", "/* ---- shared sample transforms and color state"),
    ("planar_flags7_rowrun", "/* ---- I420 / YUVA420P: one flags7 plane codec"),
    ("qnc2_container_api", "/* ---- QNC2 container: header, ULEB128, CRC tail"),
]

def main():
    show_fn = '--functions' in sys.argv
    core = os.path.join(HERE, 'qoi_next.h')
    cli = os.path.join(HERE, 'qnref.c')
    raw = open(core, 'r', encoding='utf-8').read().split('\n')
    lines, code = count_file(core)
    total = sum(code)
    bounds = []
    for name, marker in MARKERS:
        if marker == 0:
            bounds.append(0)
        else:
            idx = next(i for i, l in enumerate(raw) if marker in l)
            bounds.append(idx)
    bounds.append(len(raw))
    print('qoi_next.h: %d counted lines (non-blank, non-comment), %d physical lines' % (total, len(lines)))
    for k, (name, _) in enumerate(MARKERS):
        c = sum(code[bounds[k]:bounds[k + 1]])
        print('  module %-22s %4d' % (name, c))
    print('  total counted %d; physical minus counted = %d blank/comment lines' % (total, len(lines) - total))
    lines_cli, code_cli = count_file(cli)
    print('qnref.c: %d counted lines, %d physical lines (optional CLI, NOT counted in the core budget)' % (sum(code_cli), len(lines_cli)))
    if show_fn:
        print('  functions of qoi_next.h:')
        for name, c, a, b in functions(lines, code):
            print('    %-26s %4d  (lines %d-%d)' % (name, c, a, b - 1))
    return 0

if __name__ == '__main__':
    sys.exit(main())
