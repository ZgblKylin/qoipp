#!/usr/bin/env python3
"""Count non-blank non-comment physical lines (// and /* */ stripped, strings kept)."""
import re, sys, pathlib

def count(path):
    s = pathlib.Path(path).read_text(encoding='utf-8')
    out = []
    i = 0
    n = len(s)
    state = 'code'
    buf = ''
    while i < n:
        c = s[i]
        if state == 'code':
            if c == '/' and i + 1 < n and s[i+1] == '/':
                state = 'line'; i += 2; continue
            if c == '/' and i + 1 < n and s[i+1] == '*':
                state = 'block'; i += 2; continue
            if c == '"':
                state = 'str'; buf += c; i += 1; continue
            if c == "'":
                state = 'char'; buf += c; i += 1; continue
            buf += c; i += 1; continue
        if state == 'line':
            if c == '\n':
                state = 'code'; buf += c
            i += 1; continue
        if state == 'block':
            if c == '*' and i + 1 < n and s[i+1] == '/':
                state = 'code'; i += 2
            else:
                if c == '\n': buf += '\n'
                i += 1
            continue
        if state == 'str':
            buf += c
            if c == '\\' and i + 1 < n:
                buf += s[i+1]; i += 2; continue
            if c == '"': state = 'code'
            i += 1; continue
        if state == 'char':
            buf += c
            if c == '\\' and i + 1 < n:
                buf += s[i+1]; i += 2; continue
            if c == "'": state = 'code'
            i += 1; continue
    return sum(1 for line in buf.splitlines() if line.strip())

for p in sys.argv[1:]:
    print(f"{count(p)}\t{p}")
