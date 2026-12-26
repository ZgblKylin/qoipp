#!/usr/bin/env python3
"""Count non-blank, non-comment physical lines of C99 reference source.

Rules (matching the qoi-next-plan budget wording):
  * a line counts if it contains any code after removing // and /* */ comments;
  * preprocessor lines, macros, typedefs, tables, structs and declarations count;
  * blank lines and comment-only lines (including block-comment bodies) do not;
  * string/char literals are respected while stripping comments.
Usage:
  python3 count_lines.py [--functions] [files ...]
Default files: qoi_next.h (the budget deliverable), plus qnref.c reported as
optional CLI/driver separately (never added to the in-header budget)."""
import os
import re
import sys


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
    """Group top-level function bodies (column-0 closing brace) with their signature."""
    starts = []
    depth = 0
    cur = None
    for i, l in enumerate(lines):
        s = l.rstrip()
        if depth == 0:
            # signature at column 0 containing '(' and not a declaration ending ';'
            if cur is None and re.match(r'^[A-Za-z_][\w \t\*]*\b(\w+)\s*\(', l) and not s.endswith(';'):
                cur = (i, re.search(r'\b(\w+)\s*\(', l).group(1))
            # count braces (ignoring nothing: code already stripped of comments)
            opens = l.count('{')
            closes = l.count('}')
            if cur is not None and opens:
                starts.append((cur[0], cur[1], l.count('{') - l.count('}') if depth == 0 else 0))
                # track depth from here
                depth = opens - closes
                cur = None
            elif cur is not None and ';' in l:
                cur = None
        else:
            depth += l.count('{') - l.count('}')
            if depth == 0:
                # find end in starts
                si, name, _ = starts[-1]
                starts[-1] = (si, name, i)
    out = []
    for k, (si, name, _) in enumerate(starts):
        end = starts[k + 1][0] if k + 1 < len(starts) else len(lines)
        c = sum(1 for j in range(si, end) if code[j])
        out.append((name, c, si + 1, end))
    return out


MARKERS = [
    ("shared_core", "/* ---- QNRG v1 RGB24"),
    ("rgb_rgba", "/* ---- QNY9 v2"),
    ("yuv_qny9_yuva", "/* ---- public whole-image API ---- */"),
    ("public_api", None),
]


def section_counts(raw, code):
    starts = []
    for name, marker in MARKERS[:-1]:
        starts.append(next(i for i, l in enumerate(raw) if marker in l))
    bounds = [0] + starts + [len(raw)]
    return [(MARKERS[k][0], sum(1 for j in range(bounds[k], bounds[k + 1]) if code[j]))
            for k in range(len(MARKERS))]


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    show_fn = '--functions' in sys.argv
    if not args:
        here = os.path.dirname(os.path.abspath(__file__))
        args = [os.path.join(here, 'qoi_next.h'), os.path.join(here, 'qnref.c')]
    for path in args:
        lines, code = count_file(path)
        total = sum(code)
        print(f'{os.path.basename(path)}: {total} counted lines (non-blank, non-comment), {len(lines)} physical lines')
        if os.path.basename(path) == 'qoi_next.h':
            raw = open(path, 'r', encoding='utf-8').read().split('\n')
            sc = section_counts(raw, code)
            for name, c in sc:
                print(f'  section {name:<16} {c:5d}')
            print(f'  subtotal RGB/RGBA (shared_core + rgb_rgba): {sc[0][1] + sc[1][1]}')
            print(f'  total header: {sum(c for _, c in sc)}')
        if show_fn:
            for name, c, a, b in functions(lines, code):
                print(f'  {name:<28} {c:5d}  (lines {a}-{b - 1})')
    if len(args) > 1:
        hdr = os.path.basename(args[0])
        cli = sum(count_file(p)[1] and sum(count_file(p)[1]) or 0 for p in args[1:])
        print(f'in-header budget source ({hdr}): {sum(count_file(args[0])[1])}; other files (not counted): {cli}')


if __name__ == '__main__':
    main()