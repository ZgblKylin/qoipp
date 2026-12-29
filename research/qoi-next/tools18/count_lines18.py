#!/usr/bin/env python3
"""count_lines18.py - line/semicolon/width budget and zero-comma-chain audit
for QOI Next C99 reference headers.

Measured definitions
--------------------
counted lines : comment-stripped, any non-whitespace character remains. Preprocessor
                lines, typedefs, tables, declarations and validation all count.
                Same rule as research/qoi-next/c99ref15/count_lines.py.
physical lines: len(text.split('\n')) (the trailing empty element after a final
                newline is counted, matching the c99ref15/16/17 scripts).
bytes         : raw file size on disk.
semicolons    : ';' characters in comment-stripped source, excluding string and
                character literal contents; includes preprocessor macro bodies.
                (For ref16/17 this equals the earlier scripts' count because those
                files have no semicolons in literals.)
line width    : number of characters of each raw physical line (comments included,
                matching the earlier ref17 count_lines.py).
comma chain   : a C expression statement containing a comma operator at top level
                (parenthesis/bracket depth 0) inside a function-body block. Commas
                that are separators of declarations (multiple declarators), enums,
                struct/union fields, brace initializers, function call arguments,
                macro definitions and for(...) headers are not counted. A statement
                with several top-level comma operators is one comma-chain statement.
3+ semis line : physical line with >=3 statement-ending semicolons after excluding
                for(...) header semicolons, literals and preprocessor lines.

Hard gate (exit 0 iff all pass)
-------------------------------
counted <= 800, semicolons <= 800, bytes <= 44*1024, comma-chain statements == 0,
lines > 140 chars == 0, lines > 120 chars <= 10, 3+ semicolon lines == 0.
"""
import argparse
import json
import os
import shlex
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_FILE = os.path.normpath(os.path.join(HERE, '..', 'c99ref17', 'qoi_next.h'))

LIMIT_COUNTED = 800
LIMIT_SEMICOLONS = 800
LIMIT_BYTES = 44 * 1024
LIMIT_OVER120 = 10
LIMIT_OVER140 = 0
MAX_EXCERPTS = 50

# Module boundaries from c99ref17/count_lines.py (also present in c99ref16 and
# stageAB).  The first module starts at line 0; each later marker starts a module
# at the first raw line containing the marker text.
REF17_MARKERS = [
    ('api_declarations', None),
    ('swar_block_codec', '/* ---- shared 64-bit SWAR helpers'),
    ('rgb_rgba', '/* ---- RGB24 / RGBA32'),
    ('yuv_planar', '/* ---- I420 / YUVA420P'),
    ('container_api', '/* ---- QNC3 container and public API'),
]
REF15_MARKERS = [
    ('api_declarations', None),
    ('bit_crc_buffers', 'typedef struct { uint8_t *p;'),
    ('color_rgb_rgba', '/* ---- shared sample transforms and color state'),
    ('planar_flags7_rowrun', '/* ---- I420 / YUVA420P: one flags7 plane codec'),
    ('qnc2_container_api', '/* ---- QNC2 container: header, ULEB128, CRC tail'),
]
MARKER_SETS = [
    ('ref17_five_module', REF17_MARKERS),
    ('ref15_five_module', REF15_MARKERS),
]


# ---------------------------------------------------------------------------
# Lexical helpers
# ---------------------------------------------------------------------------

def strip_comments(text):
    """Replace comments by spaces, preserving length, newlines and literals."""
    out = list(text)
    n = len(text)
    i = 0
    while i < n:
        ch = text[i]
        nx = text[i + 1] if i + 1 < n else ''
        if ch == '/' and nx == '/':
            out[i] = ' '
            out[i + 1] = ' '
            i += 2
            while i < n and text[i] != '\n':
                out[i] = ' '
                i += 1
            continue
        if ch == '/' and nx == '*':
            out[i] = ' '
            out[i + 1] = ' '
            i += 2
            while i < n:
                if text[i] == '*' and i + 1 < n and text[i + 1] == '/':
                    out[i] = ' '
                    out[i + 1] = ' '
                    i += 2
                    break
                if text[i] != '\n':
                    out[i] = ' '
                i += 1
            continue
        if ch in ('"', "'"):
            quote = ch
            i += 1
            while i < n:
                c = text[i]
                if c == '\\' and i + 1 < n:
                    i += 2
                    continue
                i += 1
                if c == quote:
                    break
                if c == '\n':
                    break
            continue
        i += 1
    return ''.join(out)


def blank_preprocessor(text):
    """Blank preprocessor directive lines (with continuations), keeping offsets."""
    out = list(text)
    in_directive = False
    pos = 0
    for line in text.splitlines(keepends=True):
        content = line.rstrip('\r\n')
        if in_directive or content.lstrip(' \t').startswith('#'):
            for k in range(pos, pos + len(content)):
                out[k] = ' '
            in_directive = content.rstrip(' \t').endswith('\\')
        else:
            in_directive = False
        pos += len(line)
    return ''.join(out)


class Token:
    __slots__ = ('text', 'line', 'start', 'end')

    def __init__(self, text, line, start, end):
        self.text = text
        self.line = line
        self.start = start
        self.end = end


MULTI_PUNCT = (
    '>>=', '<<=', '...', '->', '++', '--', '<<', '>>', '<=', '>=', '==', '!=',
    '&&', '||', '+=', '-=', '*=', '/=', '%=', '&=', '|=', '^=', '##',
)
SINGLE_PUNCT = set('{}()[];,:.?~!+-*/%&|^<>=#')


def tokenize(text):
    """Tokenize comment-stripped C-like text; literals stay single tokens."""
    tokens = []
    i = 0
    n = len(text)
    line = 1
    while i < n:
        ch = text[i]
        if ch == '\n':
            line += 1
            i += 1
            continue
        if ch.isspace():
            i += 1
            continue
        start = i
        start_line = line
        if ch.isalpha() or ch == '_':
            i += 1
            while i < n and (text[i].isalnum() or text[i] == '_'):
                i += 1
            tokens.append(Token(text[start:i], start_line, start, i))
            continue
        if ch.isdigit():
            i += 1
            while i < n and (text[i].isalnum() or text[i] in '_.'):
                i += 1
            tokens.append(Token(text[start:i], start_line, start, i))
            continue
        if ch in ('"', "'"):
            quote = ch
            i += 1
            while i < n:
                c = text[i]
                if c == '\\' and i + 1 < n:
                    if text[i + 1] == '\n':
                        line += 1
                    i += 2
                    continue
                if c == '\n':
                    line += 1
                    i += 1
                    break
                i += 1
                if c == quote:
                    break
            tokens.append(Token(text[start:i], start_line, start, i))
            continue
        matched = None
        for p in MULTI_PUNCT:
            if text.startswith(p, i):
                matched = p
                break
        if matched is not None:
            i += len(matched)
            tokens.append(Token(matched, start_line, start, i))
            continue
        if ch in SINGLE_PUNCT:
            i += 1
            tokens.append(Token(ch, start_line, start, i))
            continue
        # Unknown character: keep it as its own token so structure is not lost.
        i += 1
        tokens.append(Token(ch, start_line, start, i))
    return tokens


def count_semicolons(stripped_text):
    """Count ';' outside string/char literals in comment-stripped source."""
    count = 0
    i = 0
    n = len(stripped_text)
    while i < n:
        ch = stripped_text[i]
        if ch in ('"', "'"):
            quote = ch
            i += 1
            while i < n:
                c = stripped_text[i]
                if c == '\\' and i + 1 < n:
                    i += 2
                    continue
                i += 1
                if c == quote or c == '\n':
                    break
            continue
        if ch == ';':
            count += 1
        i += 1
    return count


# ---------------------------------------------------------------------------
# Statement parser for the comma-chain check
# ---------------------------------------------------------------------------

QUALIFIERS = {
    'const', 'volatile', 'restrict', '_Atomic', 'static', 'extern', 'auto',
    'register', 'inline', '_Thread_local', 'typedef',
}
TYPE_KEYWORDS = {
    'void', 'char', 'short', 'int', 'long', 'float', 'double', 'signed',
    'unsigned', '_Bool', '_Complex', '_Imaginary',
}
CONTROL_KEYWORDS = {
    'if', 'else', 'for', 'while', 'do', 'switch', 'case', 'default', 'return',
    'goto', 'break', 'continue', 'sizeof', '_Alignof', '_Generic',
}


def is_identifier(text):
    return bool(text) and (text[0].isalpha() or text[0] == '_') and all(
        c.isalnum() or c == '_' for c in text)


def is_declaration(texts):
    """Heuristic: does a statement start as a C declaration?

    Handles storage/type qualifiers, standard type keywords and typedef-style
    declarations such as 'uint64_t a = 1, b = 2;' or 'QnPlan *pl;'. An expression
    statement that begins with two adjacent identifiers (e.g. 'a * b, ...') is
    syntactically indistinguishable from a declaration without a typedef table;
    such forms are rare in the audited code and are noted as a limitation.
    """
    if not texts:
        return False
    k = 0
    while k < len(texts) and texts[k] in QUALIFIERS:
        k += 1
    if k >= len(texts):
        return False
    first = texts[k]
    if first in ('struct', 'union', 'enum'):
        return True
    if first in TYPE_KEYWORDS:
        return True
    if first in CONTROL_KEYWORDS:
        return False
    if not is_identifier(first):
        return False
    j = k + 1
    while j < len(texts) and texts[j] in QUALIFIERS:
        j += 1
    return j < len(texts) and (texts[j] == '*' or is_identifier(texts[j]))


def is_label_colon(texts):
    if not texts:
        return False
    if texts[0] in ('case', 'default'):
        return True
    return len(texts) == 1 and is_identifier(texts[0])


def classify_brace(texts, top_kind, prev_text):
    """Decide whether a '{' opens a statement block, aggregate or initializer."""
    if top_kind in ('aggregate', 'initializer', 'enum'):
        return top_kind
    if not texts:
        return 'block'
    first = texts[0]
    if first in ('if', 'else', 'for', 'while', 'do', 'switch'):
        return 'block'
    has_eq = False
    has_rparen = False
    depth = 0
    for tx in texts:
        if tx == '(':
            depth += 1
        elif tx == ')':
            if depth > 0:
                depth -= 1
            has_rparen = True
        elif tx == '=' and depth == 0:
            has_eq = True
    has_tag = any(tx in ('struct', 'union', 'enum') for tx in texts)
    if has_tag and not has_eq and not has_rparen:
        return 'aggregate'
    if has_eq:
        return 'initializer'
    # Compound literal or return of an initializer-like brace.
    if prev_text == ')' and not is_declaration(texts):
        return 'initializer'
    return 'block'


class CommaAudit:
    def __init__(self, clean_text):
        self.clean_text = clean_text
        self.tokens = tokenize(blank_preprocessor(clean_text))
        self.violations = []
        self.comma_statements = 0
        self.comma_operators = 0
        self.three_plus_semicolon_lines = []
        self.two_plus_semicolon_lines = []
        self.semicolon_packed_extra_statements = 0
        self._run()

    def _finalize(self, stmt_tokens, violation):
        if violation is None or not stmt_tokens:
            return
        start_line = stmt_tokens[0].line
        end_line = stmt_tokens[-1].line
        start = stmt_tokens[0].start
        end = stmt_tokens[-1].end
        excerpt = ' '.join(self.clean_text[start:end].split())
        if len(excerpt) > 160:
            excerpt = excerpt[:157] + '...'
        self.violations.append({
            'line': violation['first_line'],
            'start_line': start_line,
            'end_line': end_line,
            'commas': violation['commas'],
            'excerpt': excerpt,
        })
        self.comma_statements += 1
        self.comma_operators += violation['commas']

    def _run(self):
        tokens = self.tokens
        context = ['global']
        paren_depth = 0
        bracket_depth = 0
        stmt_tokens = []
        violation = None
        # per-line statement-ending semicolon counts (for the 3+ check)
        line_semis = {}
        paren_stack = []
        for idx, tok in enumerate(tokens):
            prev = tokens[idx - 1] if idx > 0 else None
            text = tok.text
            if text == '(':
                paren_kind = 'for' if (prev is not None and prev.text == 'for') else 'plain'
                paren_stack.append(paren_kind)
                paren_depth += 1
                stmt_tokens.append(tok)
                continue
            if text == ')':
                if paren_stack:
                    paren_stack.pop()
                if paren_depth > 0:
                    paren_depth -= 1
                stmt_tokens.append(tok)
                continue
            if text == '[':
                bracket_depth += 1
                stmt_tokens.append(tok)
                continue
            if text == ']':
                if bracket_depth > 0:
                    bracket_depth -= 1
                stmt_tokens.append(tok)
                continue
            if text == ';':
                if paren_stack and paren_stack[-1] == 'for':
                    # for(...) header semicolon: not a statement end
                    stmt_tokens.append(tok)
                    continue
                if paren_depth == 0 and bracket_depth == 0:
                    # Count statement/declaration semicolons at any scope;
                    # ref17's check did the same, excluding only for headers.
                    line_semis[tok.line] = line_semis.get(tok.line, 0) + 1
                    stmt_tokens.append(tok)
                    self._finalize(stmt_tokens, violation)
                    stmt_tokens = []
                    violation = None
                else:
                    stmt_tokens.append(tok)
                continue
            if text == '{' and paren_depth == 0 and bracket_depth == 0:
                texts = [t.text for t in stmt_tokens]
                kind = classify_brace(texts, context[-1], prev.text if prev else None)
                if kind == 'block':
                    self._finalize(stmt_tokens, violation)
                    stmt_tokens = []
                    violation = None
                else:
                    stmt_tokens.append(tok)
                context.append(kind)
                continue
            if text == '}' and paren_depth == 0 and bracket_depth == 0:
                kind = context.pop() if len(context) > 1 else 'block'
                if kind == 'block':
                    self._finalize(stmt_tokens, violation)
                    stmt_tokens = []
                    violation = None
                else:
                    stmt_tokens.append(tok)
                continue
            if (text == ',' and paren_depth == 0 and bracket_depth == 0
                    and context[-1] == 'block'):
                texts = [t.text for t in stmt_tokens]
                if not is_declaration(texts):
                    if violation is None:
                        violation = {'first_line': tok.line, 'commas': 0}
                    violation['commas'] += 1
                stmt_tokens.append(tok)
                continue
            if (text == ':' and paren_depth == 0 and bracket_depth == 0
                    and context[-1] == 'block'):
                texts = [t.text for t in stmt_tokens]
                if is_label_colon(texts):
                    stmt_tokens = []
                    violation = None
                    continue
                stmt_tokens.append(tok)
                continue
            stmt_tokens.append(tok)
        self._finalize(stmt_tokens, violation)
        self.three_plus_semicolon_lines = sorted(
            ln for ln, cnt in line_semis.items() if cnt >= 3)
        self.two_plus_semicolon_lines = sorted(
            ln for ln, cnt in line_semis.items() if cnt >= 2)
        self.semicolon_packed_extra_statements = sum(
            cnt - 1 for cnt in line_semis.values() if cnt >= 2)


# ---------------------------------------------------------------------------
# File analysis
# ---------------------------------------------------------------------------

def detect_modules(raw_lines, code):
    for set_name, markers in MARKER_SETS:
        offsets = []
        ok = True
        for _, marker in markers:
            if marker is None:
                offsets.append(0)
                continue
            idx = next((i for i, l in enumerate(raw_lines) if marker in l), None)
            if idx is None:
                ok = False
                break
            offsets.append(idx)
        if not ok:
            continue
        offsets.append(len(raw_lines))
        modules = []
        for k, (name, _) in enumerate(markers):
            modules.append((name, sum(code[offsets[k]:offsets[k + 1]])))
        return set_name, modules
    return None, []


def analyze_bytes(data, display_path, clang_info=None):
    text = data.decode('utf-8')
    raw_lines = text.split('\n')
    clean = strip_comments(text)
    stripped_lines = clean.split('\n')
    code = [bool(l.strip()) for l in stripped_lines]
    counted = sum(code)
    physical = len(raw_lines)
    bytes_len = len(data)
    lengths = [len(l) for l in raw_lines]
    over120 = [i + 1 for i, n in enumerate(lengths) if n > 120]
    over140 = [i + 1 for i, n in enumerate(lengths) if n > 140]
    max_line = max(lengths) if lengths else 0
    semicolons = count_semicolons(clean)
    audit = CommaAudit(clean)
    module_set, modules = detect_modules(raw_lines, code)
    violations = audit.violations
    shown = violations[:MAX_EXCERPTS]
    checks = {
        'counted_lines_le_800': {
            'label': 'counted lines <= 800',
            'value': counted, 'limit': LIMIT_COUNTED,
            'pass': counted <= LIMIT_COUNTED,
        },
        'semicolons_le_800': {
            'label': 'semicolons <= 800',
            'value': semicolons, 'limit': LIMIT_SEMICOLONS,
            'pass': semicolons <= LIMIT_SEMICOLONS,
        },
        'bytes_le_44kib': {
            'label': 'file bytes <= 44*1024',
            'value': bytes_len, 'limit': LIMIT_BYTES,
            'pass': bytes_len <= LIMIT_BYTES,
        },
        'comma_chain_statements_eq_0': {
            'label': 'zero comma-chained statements',
            'value': audit.comma_statements, 'limit': 0,
            'pass': audit.comma_statements == 0,
        },
        'lines_over_140_eq_0': {
            'label': 'lines > 140 chars == 0',
            'value': len(over140), 'limit': LIMIT_OVER140,
            'pass': len(over140) <= LIMIT_OVER140,
        },
        'lines_over_120_le_10': {
            'label': 'lines > 120 chars <= 10',
            'value': len(over120), 'limit': LIMIT_OVER120,
            'pass': len(over120) <= LIMIT_OVER120,
        },
        'three_plus_semicolon_lines_eq_0': {
            'label': 'lines with >=3 statements/semicolons == 0',
            'value': len(audit.three_plus_semicolon_lines), 'limit': 0,
            'pass': len(audit.three_plus_semicolon_lines) == 0,
        },
    }
    hard_pass = all(c['pass'] for c in checks.values())
    report = {
        'file': display_path,
        'bytes': bytes_len,
        'physical_lines': physical,
        'counted_lines': counted,
        'blank_or_comment_lines': physical - counted,
        'modules': {name: value for name, value in modules},
        'module_set': module_set,
        'semicolons': semicolons,
        'max_line_chars': max_line,
        'lines_over_120': len(over120),
        'lines_over_140': len(over140),
        'over120_line_numbers': over120,
        'over140_line_numbers': over140,
    'comma_chain_statements': audit.comma_statements,
    'comma_chain_commas': audit.comma_operators,
        'lines_with_2plus_semicolon_statements': len(audit.two_plus_semicolon_lines),
        'semicolon_packed_extra_statements': audit.semicolon_packed_extra_statements,
        'hidden_extra_statements_if_one_per_line': (
            audit.comma_operators + audit.semicolon_packed_extra_statements),
        'comma_violations': shown,
        'comma_violations_total': len(violations),
        'comma_violations_truncated': len(violations) > len(shown),
        'lines_with_3plus_semicolons': audit.three_plus_semicolon_lines,
        'checks': checks,
        'hard_pass': hard_pass,
    }
    if clang_info is not None:
        report['clang_format'] = clang_info
    return report


def analyze_file(path):
    with open(path, 'rb') as f:
        data = f.read()
    return analyze_bytes(data, path)


# ---------------------------------------------------------------------------
# clang-format probing / temp-area formatting
# ---------------------------------------------------------------------------

def probe_clang_format():
    info = {
        'requested': True,
        'available': False,
        'runner': None,
        'path': None,
        'version': None,
        'note': '',
    }
    if os.name == 'nt':
        try:
            p = subprocess.run(
                ['wsl.exe', 'bash', '-lc',
                 'which clang-format 2>/dev/null || command -v clang-format 2>/dev/null'],
                stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30)
        except (OSError, subprocess.TimeoutExpired) as exc:
            info['note'] = 'WSL probe failed: %s; static checks used' % exc
            return info
        found = p.stdout.decode('utf-8', 'replace').strip().splitlines()
        if p.returncode == 0 and found:
            version = ''
            try:
                v = subprocess.run(['wsl.exe', 'bash', '-lc', 'clang-format --version'],
                                   stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                   timeout=30)
                version = v.stdout.decode('utf-8', 'replace').strip()
            except (OSError, subprocess.TimeoutExpired) as exc:
                version = 'version probe failed: %s' % exc
            info.update(available=True, runner='wsl', path=found[0],
                        version=version,
                        note='WSL clang-format found; --clang-format formats a temp copy')
        else:
            err = p.stderr.decode('utf-8', 'replace').strip()
            detail = 'WSL: clang-format not found (which/command -v exit %d%s)' % (
                p.returncode, ': ' + err if err else '')
            info['note'] = detail + '; static checks used'
        return info
    exe = shutil.which('clang-format')
    if exe:
        version = ''
        try:
            v = subprocess.run([exe, '--version'], stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE, timeout=30)
            version = v.stdout.decode('utf-8', 'replace').strip()
        except (OSError, subprocess.TimeoutExpired) as exc:
            version = 'version probe failed: %s' % exc
        info.update(available=True, runner='local', path=exe, version=version,
                    note='local clang-format found; --clang-format formats a temp copy')
    else:
        info['note'] = 'which clang-format: not found; static checks used'
    return info


def format_with_clang_format(data, clang_info, style):
    """Return formatted bytes, or None when formatting is unavailable/fails."""
    if not clang_info.get('available'):
        return None
    if clang_info['runner'] == 'wsl':
        cmd = ['wsl.exe', 'bash', '-lc',
               'clang-format --style=' + shlex.quote(style)]
    else:
        cmd = [clang_info['path'], '--style=' + style]
    try:
        p = subprocess.run(cmd, input=data, stdout=subprocess.PIPE,
                           stderr=subprocess.PIPE, timeout=60)
    except (OSError, subprocess.TimeoutExpired) as exc:
        clang_info['note'] += '; format invocation failed: %s' % exc
        return None
    if p.returncode != 0 or not p.stdout:
        err = p.stderr.decode('utf-8', 'replace').strip()
        clang_info['note'] += '; clang-format failed (exit %d%s); static checks used on original' % (
            p.returncode, ': ' + err if err else '')
        return None
    return p.stdout


def analyze_with_optional_format(path, clang_info, style):
    """Format into a temp dir and audit the formatted copy; fallback to original."""
    with open(path, 'rb') as f:
        data = f.read()
    info = dict(clang_info) if clang_info is not None else None
    if clang_info is not None and clang_info.get('requested'):
        formatted = format_with_clang_format(data, info, style)
        if formatted is not None:
            tmpdir = tempfile.mkdtemp(prefix='count_lines18_')
            try:
                tmp_path = os.path.join(tmpdir, os.path.basename(path))
                with open(tmp_path, 'wb') as f:
                    f.write(formatted)
                info['formatted_in_temp'] = True
                info['temp_dir_removed'] = True
                info['style'] = style
                report = analyze_bytes(formatted, path, info)
                report['audited'] = 'clang-format temp copy (%s)' % style
                return report
            finally:
                shutil.rmtree(tmpdir, ignore_errors=True)
        info['formatted_in_temp'] = False
        report = analyze_bytes(data, path, info)
        report['audited'] = 'original source (clang-format unavailable/failed)'
        return report
    return analyze_bytes(data, path, None)


# ---------------------------------------------------------------------------
# Reporting / CLI
# ---------------------------------------------------------------------------

def format_report(report, max_excerpts):
    out = []
    out.append('== %s ==' % report['file'])
    if 'audited' in report:
        out.append('  audited        : %s' % report['audited'])
    out.append('  physical lines : %d' % report['physical_lines'])
    out.append('  counted lines  : %d  (non-blank, non-comment; limit %d)'
               % (report['counted_lines'], LIMIT_COUNTED))
    out.append('  bytes          : %d  (limit %d = 44*1024)'
               % (report['bytes'], LIMIT_BYTES))
    out.append('  semicolons     : %d  (limit %d)' % (report['semicolons'], LIMIT_SEMICOLONS))
    out.append('  line width     : max=%d, >120=%d (limit %d), >140=%d (limit %d)'
               % (report['max_line_chars'], report['lines_over_120'], LIMIT_OVER120,
                  report['lines_over_140'], LIMIT_OVER140))
    out.append('  comma chains   : %d statement(s), %d top-level comma operator(s)'
               % (report['comma_chain_statements'], report['comma_chain_commas']))
    out.append('  packing audit  : %d line(s) with 2+ statement semicolons, %d with 3+; '
               'hidden extra statements if one per line = %d (comma clauses %d + extra semicolon-packed %d)'
               % (report['lines_with_2plus_semicolon_statements'],
                  len(report['lines_with_3plus_semicolons']),
                  report['hidden_extra_statements_if_one_per_line'],
                  report['comma_chain_commas'],
                  report['semicolon_packed_extra_statements']))
    if report.get('module_set'):
        out.append('  module set     : %s' % report['module_set'])
        for name, value in report['modules'].items():
            out.append('    module %-22s %4d' % (name, value))
    if report['lines_with_3plus_semicolons']:
        out.append('  >=3 semicolon lines: ' + ','.join(
            str(x) for x in report['lines_with_3plus_semicolons'][:30]))
    if report['lines_over_120']:
        out.append('  >120 line numbers (first 30): ' + ','.join(
            str(x) for x in report['over120_line_numbers'][:30]))
    if report['lines_over_140']:
        out.append('  >140 line numbers (first 30): ' + ','.join(
            str(x) for x in report['over140_line_numbers'][:30]))
    violations = report['comma_violations']
    if violations:
        out.append('  comma-chain violations (showing %d of %d):'
                   % (len(violations), report['comma_violations_total']))
        for v in violations[:max_excerpts]:
            if v['start_line'] == v['end_line']:
                span = 'line %d' % v['start_line']
            else:
                span = 'lines %d-%d' % (v['start_line'], v['end_line'])
            out.append('    line %-4d [%s, %d comma(s)]: %s'
                       % (v['line'], span, v['commas'], v['excerpt']))
        if report['comma_violations_total'] > len(violations):
            out.append('    ... %d more (see --json for the capped list)'
                       % (report['comma_violations_total'] - len(violations)))
    cf = report.get('clang_format')
    if cf is not None:
        if cf.get('available'):
            out.append('  clang-format   : %s (%s)' % (
                cf.get('version') or 'version unknown', cf.get('path') or cf.get('runner')))
        else:
            out.append('  clang-format   : unavailable (%s)' % cf.get('note'))
    out.append('  hard checks:')
    failed = 0
    for c in report['checks'].values():
        status = 'PASS' if c['pass'] else 'FAIL'
        if not c['pass']:
            failed += 1
        out.append('    [%s] %-42s %d (limit %d)'
                   % (status, c['label'], c['value'], c['limit']))
    out.append('  RESULT: %s (%d/%d checks failed)'
               % ('PASS' if report['hard_pass'] else 'FAIL',
                  failed, len(report['checks'])))
    return '\n'.join(out)


def main(argv=None):
    parser = argparse.ArgumentParser(
        description='Audit QOI Next C99 headers: counted lines, semicolons, bytes, '
                    'line width and comma-chained statements (hard gate exit 0/1).')
    parser.add_argument('files', nargs='*', default=[DEFAULT_FILE],
                        help='C header/source file(s); default: ../c99ref17/qoi_next.h')
    parser.add_argument('--json', action='store_true', help='emit JSON instead of text')
    parser.add_argument('--clang-format', action='store_true',
                        help='probe clang-format (WSL on Windows) and re-audit a formatted '
                             'temp copy; fall back to static checks when unavailable')
    parser.add_argument('--clang-format-style', default='LLVM',
                        help='style passed to clang-format (default: LLVM)')
    parser.add_argument('--max-excerpts', type=int, default=MAX_EXCERPTS,
                        help='max comma violations printed in text/JSON (0-%d, default %d)'
                             % (MAX_EXCERPTS, MAX_EXCERPTS))
    args = parser.parse_args(argv)
    files = args.files or [DEFAULT_FILE]
    max_excerpts = max(0, min(args.max_excerpts, MAX_EXCERPTS))

    clang_info = None
    if args.clang_format:
        clang_info = probe_clang_format()
    reports = []
    for path in files:
        if not os.path.isfile(path):
            print('error: file not found: %s' % path, file=sys.stderr)
            return 2
        report = analyze_with_optional_format(path, clang_info, args.clang_format_style)
        if max_excerpts < MAX_EXCERPTS:
            report['comma_violations'] = report['comma_violations'][:max_excerpts]
        reports.append(report)

    if args.json:
        payload = reports[0] if len(reports) == 1 else reports
        print(json.dumps(payload, ensure_ascii=False, indent=2))
    else:
        for i, report in enumerate(reports):
            if i:
                print()
            print(format_report(report, max_excerpts))
    return 0 if all(r['hard_pass'] for r in reports) else 1


if __name__ == '__main__':
    sys.exit(main())
