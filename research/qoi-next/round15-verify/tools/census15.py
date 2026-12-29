#!/usr/bin/env python3
"""verify15 independent C line counter (comment-stripped non-blank physical lines)."""
import hashlib, json, sys

def strip_comments(text):
    out = []
    i, n = 0, len(text)
    state = None  # None, 'line', 'block', 'str', 'chr'
    while i < n:
        c = text[i]
        if state == 'line':
            if c == '\n':
                state = None
                out.append(c)
            i += 1
            continue
        if state == 'block':
            if c == '*' and i + 1 < n and text[i+1] == '/':
                state = None
                i += 2
                continue
            if c == '\n':
                out.append(c)
            i += 1
            continue
        if state in ('str', 'chr'):
            out.append(c)
            if c == '\\' and i + 1 < n:
                out.append(text[i+1])
                i += 2
                continue
            if (state == 'str' and c == '"') or (state == 'chr' and c == "'"):
                state = None
            i += 1
            continue
        if c == '/' and i + 1 < n and text[i+1] == '/':
            state = 'line'
            i += 2
            continue
        if c == '/' and i + 1 < n and text[i+1] == '*':
            state = 'block'
            i += 2
            continue
        if c == '"':
            state = 'str'
            out.append(c)
            i += 1
            continue
        if c == "'":
            state = 'chr'
            out.append(c)
            i += 1
            continue
        out.append(c)
        i += 1
    return ''.join(out)

def main(path):
    raw = open(path, 'rb').read()
    text = raw.decode('utf-8')
    stripped = strip_comments(text)
    phys = text.splitlines()
    counted = [ln for ln in stripped.splitlines() if ln.strip()]
    # per-category rough module split by function/region markers not attempted; give line numbers
    data = {
        'path': path,
        'bytes': len(raw),
        'sha256': hashlib.sha256(raw).hexdigest(),
        'physical_lines': len(phys),
        'counted_lines': len(counted),
        'blank_physical': sum(1 for ln in phys if not ln.strip()),
        'comment_only_physical': sum(1 for a,b in zip(phys, stripped.splitlines()) if a.strip() and not b.strip()),
    }
    print(json.dumps(data, indent=2))
    return data

if __name__ == '__main__':
    main(sys.argv[1])
