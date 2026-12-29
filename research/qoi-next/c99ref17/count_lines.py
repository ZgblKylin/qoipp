#!/usr/bin/env python3
"""Count and audit research/qoi-next/c99ref17/qoi_next.h normal-formatted C."""
import os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__))

def strip_comments(text):
    out = []
    i = 0
    n = len(text)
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

MARKERS = [
    ('api_declarations', 0),
    ('swar_block_codec', '/* ---- shared 64-bit SWAR helpers'),
    ('rgb_rgba', '/* ---- RGB24 / RGBA32'),
    ('yuv_planar', '/* ---- I420 / YUVA420P'),
    ('container_api', '/* ---- QNC3 container and public API'),
]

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
    out = []
    for k, (si, name, _) in enumerate(starts):
        end = starts[k + 1][0] if k + 1 < len(starts) else len(lines)
        out.append((name, sum(1 for j in range(si, end) if code[j]), si + 1, end))
    return out

def main():
    show_fn = '--functions' in sys.argv
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    core = args[0] if args else os.path.join(HERE, 'qoi_next.h')
    raw_text = open(core, 'r', encoding='utf-8').read()
    raw = raw_text.split('\n')
    stripped = strip_comments(raw_text).split('\n')
    code = [bool(l.strip()) for l in stripped]
    total = sum(code)
    bounds = []
    for name, marker in MARKERS:
        if marker == 0:
            bounds.append(0)
        else:
            bounds.append(next(i for i, l in enumerate(raw) if marker in l))
    bounds.append(len(raw))
    print('qoi_next.h: %d counted lines (non-blank, non-comment), %d physical lines' % (total, len(raw)))
    for k, (name, _) in enumerate(MARKERS):
        print('  module %-22s %4d' % (name, sum(code[bounds[k]:bounds[k + 1]])))
    print('  total counted %d; physical minus counted = %d blank/comment lines' % (total, len(raw) - total))
    lengths = [len(l) for l in raw]
    over120 = [i + 1 for i, l in enumerate(raw) if len(l) > 120]
    over140 = [i + 1 for i, l in enumerate(raw) if len(l) > 140]
    semis = [l.count(';') for l in stripped]
    total_semis = sum(semis)
    def stmt_semis(s):
        out = []
        i = 0
        while i < len(s):
            if s.startswith('for', i) and (i == 0 or not (s[i-1].isalnum() or s[i-1] == '_')) and i + 3 < len(s) and s[i+3] == ' ':
                k = s.find('(', i)
                if k >= 0:
                    depth = 0
                    j = k
                    while j < len(s):
                        if s[j] == '(':
                            depth += 1
                        elif s[j] == ')':
                            depth -= 1
                            if depth == 0:
                                break
                        j += 1
                    out.append(' ' * (j - k + 1))
                    i = j + 1
                    continue
            out.append(s[i])
            i += 1
        return ''.join(out).count(';')
    triple = [i + 1 for i, l in enumerate(stripped) if stmt_semis(l) >= 3 and not l.rstrip().endswith('\\')]
    print('  line width: max=%d, >120=%d, >140=%d' % (max(lengths), len(over120), len(over140)))
    print('  semicolons: total=%d; lines with >=3 semicolons=%d' % (total_semis, len(triple)))
    if over120:
        print('  >120 line numbers: ' + ','.join(str(x) for x in over120[:30]))
    if triple:
        print('  >=3 semicolon line numbers: ' + ','.join(str(x) for x in triple[:30]))
    checks = [
        ('counted <= 800', total <= 800),
        ('counted <= 755 (target)', total <= 755),
        ('>120ch lines <= 10', len(over120) <= 10),
        ('max line <= 140', max(lengths) <= 140),
        ('semicolons <= 850', total_semis <= 850),
        ('no line with >=3 statements/semicolons', len(triple) == 0),
    ]
    for name, ok in checks:
        print('  check %-42s %s' % (name, 'PASS' if ok else 'FAIL'))
    if show_fn:
        print('  functions:')
        for name, c, a, b in functions(stripped, code):
            print('    %-26s %4d  (lines %d-%d)' % (name, c, a, b - 1))
    hard = total <= 800 and len(over120) <= 10 and max(lengths) <= 140 and total_semis <= 850 and len(triple) == 0
    return 0 if hard else 1

if __name__ == '__main__':
    sys.exit(main())
