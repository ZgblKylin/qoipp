#!/usr/bin/env python3
"""统计 QOI Next 纯 C 原型的非空非注释行数（PLAN 的复杂度预算口径）。"""

from pathlib import Path
import sys


def strip_comments(text: str) -> str:
    out = []
    i = 0
    n = len(text)
    state = "code"
    while i < n:
        c = text[i]
        if state == "code":
            if c == "/" and i + 1 < n and text[i + 1] == "*":
                state = "block"
                out.append("  ")
                i += 2
                continue
            if c == "/" and i + 1 < n and text[i + 1] == "/":
                state = "line"
                out.append("  ")
                i += 2
                continue
            if c == '"':
                state = "str"
            elif c == "'":
                state = "char"
            out.append(c)
            i += 1
            continue
        if state == "block":
            if c == "*" and i + 1 < n and text[i + 1] == "/":
                state = "code"
                out.append("  ")
                i += 2
                continue
            out.append("\n" if c == "\n" else " ")
            i += 1
            continue
        if state == "line":
            if c == "\n":
                state = "code"
                out.append("\n")
            else:
                out.append(" ")
            i += 1
            continue
        out.append(c)
        if c == "\\" and i + 1 < n:
            out.append(text[i + 1])
            i += 2
            continue
        if (state == "str" and c == '"') or (state == "char" and c == "'"):
            state = "code"
        i += 1
    return "".join(out)


def stats(path: Path):
    raw = path.read_text(encoding="utf-8")
    stripped = strip_comments(raw)
    raw_lines = raw.splitlines()
    code_lines = stripped.splitlines()
    total = len(raw_lines)
    blank = 0
    comment_only = 0
    code = 0
    braces_only = 0
    for orig, cur in zip(raw_lines, code_lines):
        s = cur.strip()
        if not s:
            if orig.strip():
                comment_only += 1
            else:
                blank += 1
            continue
        code += 1
        if s in ("{", "}", "};"):
            braces_only += 1
    return {
        "total": total,
        "blank": blank,
        "comment_only": comment_only,
        "code": code,
        "braces_only": braces_only,
    }


def main() -> int:
    root = Path(__file__).resolve().parent
    names = sys.argv[1:] or ["qoi_next_proto.c", "qoi_next_proto.h"]
    total_code = 0
    for name in names:
        s = stats(root / name)
        total_code += s["code"]
        print(
            f"{name}: total={s['total']} blank={s['blank']} comment_only={s['comment_only']} "
            f"code={s['code']} (brace_only={s['braces_only']})"
        )
    if len(names) > 1:
        print(f"combined code lines: {total_code}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
