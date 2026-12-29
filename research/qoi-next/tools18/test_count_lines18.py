#!/usr/bin/env python3
"""Unit and regression tests for count_lines18.py.

Run: python -m unittest -v research/qoi-next/tools18/test_count_lines18.py
(or: python research/qoi-next/tools18/test_count_lines18.py)
"""
import contextlib
import io
import json
import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import count_lines18 as cl

ROOT = os.path.normpath(os.path.join(HERE, '..'))
REF16 = os.path.join(ROOT, 'c99ref16', 'qoi_next.h')
REF17 = os.path.join(ROOT, 'c99ref17', 'qoi_next.h')
STAGEAB = os.path.join(ROOT, 'c99ref17', 'results', 'qoi_next_stageAB.h')


def audit(text):
    return cl.CommaAudit(cl.strip_comments(text))


def analyze_text(text):
    return cl.analyze_bytes(text.encode('utf-8'), '<fixture>')


class CommentAndCountTests(unittest.TestCase):
    def test_strip_comments_preserves_length_and_lines(self):
        src = (
            '/* block\n'
            '   comment with , and ; */\n'
            '// line comment, ;\n'
            'int a = 1; /* tail, */\n'
            'const char *s = "http://a/*b*/"; // real\n'
        )
        stripped = cl.strip_comments(src)
        self.assertEqual(len(stripped), len(src))
        self.assertEqual(stripped.count('\n'), src.count('\n'))
        self.assertIn('"http://a/*b*/"', stripped)
        self.assertNotIn('tail,', stripped)
        self.assertNotIn('real', stripped)

    def test_counted_lines_rule(self):
        src = (
            '/* block\n'
            ' comment */\n'
            '// line comment\n'
            '\n'
            '#define M 1\n'
            'int a = 1; /* tail */\n'
            '   \n'
            '}\n'
        )
        code = [bool(l.strip()) for l in cl.strip_comments(src).split('\n')]
        self.assertEqual(sum(code), 3)  # #define, int a, closing brace
        self.assertEqual(len(src.split('\n')), 9)  # trailing empty element

    def test_semicolons_ignore_literals(self):
        text = 'const char *s = ";;;"; int x;'
        stripped = cl.strip_comments(text)
        # string literal contents ignored; the declaration semicolons remain
        self.assertEqual(cl.count_semicolons(stripped), 2)
        self.assertEqual(cl.count_semicolons(cl.strip_comments("char c = ';';")), 1)

    def test_comment_removal_does_not_merge_tokens(self):
        a = audit('void f(void) { x = 1/*,*/; }')
        self.assertEqual(a.comma_statements, 0)
        self.assertEqual(a.comma_operators, 0)


class CommaChainTests(unittest.TestCase):
    TRUE_CASES = [
        'void f(void) { a = b, c = d; }',
        'void f(void) { x, y = 1; }',
        'void f(void) { f(a, b), g(c, d); }',
        'void f(void) { (a = 1), b = 2; }',
        'void f(void) { return a, b; }',
        'void f(void) { if (x) a = 1, b = 2; }',
        'void f(void) { if (x) { a = 1, b = 2; } }',
        'void f(void) { for (i = 0; i < n; i++) a = i, b = i; }',
        'void f(int x) { switch (x) { case 1: a = 1, b = 2; break; } }',
        'void f(void) { label: a = 1, b = 2; }',
        'void f(void) { if (w <= 4u) best = cs, tag = 10; }',
    ]
    FALSE_CASES = [
        'void f(void) { int a = 1, b = 2; }',
        'void f(void) { for (i = 0, j = 0; i < 3; i++, j++) s += i; }',
        'struct S { int a, b; };',
        'enum E { A, B, C };',
        'typedef struct { int a, b; } T;',
        'static const int t[] = {1, 2, 3};',
        'void f(void) { int a[] = {1, 2}, b[] = {3, 4}; }',
        'void f(void) { foo(a, b); }',
        'void f(void) { int (*fp)(int, int) = g; }',
        'void f(void) { s = "a,b"; }',
        'void f(void) { x = foo(a, b) + bar(c, d); }',
        'void f(void) { x = c ? a : b; }',
        'void f(void) { int a = (b, c); }',
        'struct S s = { .a = 1, .b = 2 };',
        'void f(void) { S s = {1, 2}; }',
        'static struct S make(void) { struct S s = {1, 2}; return s; }',
        'void f(void) { x = (S){1, 2}; }',
        'void f(void) { return (S){1, 2}; }',
        '#define M(a, b) ((a), (b))\n',
        '#define CHAIN(a, b) do { a = 1, b = 2; } while (0)\n',
        '#define CONTINUED(a, b) \\\n    ((a) + (b))\n',
    ]

    def test_true_cases(self):
        for src in self.TRUE_CASES:
            with self.subTest(src=src):
                a = audit(src)
                self.assertGreaterEqual(a.comma_statements, 1, src)

    def test_false_cases(self):
        for src in self.FALSE_CASES:
            with self.subTest(src=src):
                a = audit(src)
                self.assertEqual(a.comma_statements, 0, src)
                self.assertEqual(a.comma_operators, 0, src)

    def test_statement_and_comma_counts(self):
        a = audit('void f(void) { a = 1, b = 2, c = 3; d = 4, e = 5; }')
        self.assertEqual(a.comma_statements, 2)
        self.assertEqual(a.comma_operators, 3)
        self.assertEqual([v['line'] for v in a.violations], [1, 1])
        self.assertEqual([v['commas'] for v in a.violations], [2, 1])

    def test_multiline_statement(self):
        a = audit('void f(void) {\n    a = 1,\n        b = 2;\n}\n')
        self.assertEqual(a.comma_statements, 1)
        self.assertEqual(a.comma_operators, 1)
        v = a.violations[0]
        self.assertEqual(v['line'], 2)
        self.assertEqual(v['start_line'], 2)
        self.assertEqual(v['end_line'], 3)
        self.assertEqual(v['excerpt'], 'a = 1, b = 2;')

    def test_braces_in_statements(self):
        a = audit(
            'void f(void) {\n'
            '    if (n == 16u) { qn_st64(p, x), qn_st64(p + 8, y); return; }\n'
            '    { uint8_t t[4]; qn_st64(t, x), memcpy(p, t, 2); }\n'
            '}\n')
        self.assertEqual(a.comma_statements, 2)
        self.assertEqual([v['line'] for v in a.violations], [2, 3])

    def test_parenthesized_comma_operator_is_documented_limitation(self):
        # Grouping parentheses and subscripts are treated as separators, not as
        # comma-operator context. This is recorded as a known limitation.
        self.assertEqual(audit('void f(void) { x = (a, b); }').comma_statements, 0)
        self.assertEqual(audit('void f(void) { a[i, j] = 1; }').comma_statements, 0)


class SemicolonLineTests(unittest.TestCase):
    def test_for_header_semicolons_are_not_statements(self):
        a = audit('void f(void) { for (i = 0; i < 2; i++) { a(); b(); } }')
        # 2 header semicolons + 2 body semicolons; only the body two count
        self.assertEqual(a.three_plus_semicolon_lines, [])
        self.assertEqual(a.two_plus_semicolon_lines, [1])
        self.assertEqual(a.semicolon_packed_extra_statements, 1)
        a = audit('void f(void) { for (i = 0; i < 2; i++) { a(); b(); c(); } }')
        self.assertEqual(a.three_plus_semicolon_lines, [1])

    def test_three_statements_on_one_line(self):
        a = audit('void f(void) {\n    a(); b(); c();\n    x = 1;\n}\n')
        self.assertEqual(a.three_plus_semicolon_lines, [2])
        self.assertEqual(a.two_plus_semicolon_lines, [2])
        self.assertEqual(a.semicolon_packed_extra_statements, 2)

    def test_two_statements_on_one_line_allowed_but_counted(self):
        a = audit('void f(void) { a(); b(); }')
        self.assertEqual(a.three_plus_semicolon_lines, [])
        self.assertEqual(a.two_plus_semicolon_lines, [1])
        self.assertEqual(a.semicolon_packed_extra_statements, 1)

    def test_globals_count_for_semicolon_lines(self):
        a = audit('int a; int b; int c;\nint d;\n')
        self.assertEqual(a.three_plus_semicolon_lines, [1])
        self.assertEqual(a.two_plus_semicolon_lines, [1])


class FormatModeTests(unittest.TestCase):
    def _clang_info(self, available=True):
        return {
            'requested': True, 'available': available,
            'runner': 'local' if available else None,
            'path': 'clang-format' if available else None,
            'version': 'fake clang-format 0.0' if available else None,
            'note': '',
        }

    def test_available_formatter_audits_temp_copy(self):
        from types import SimpleNamespace
        from unittest import mock
        orig = 'void f(void) { x = 1, y = 2; }\n'
        fmt = 'void f(void)\n{\n    x = 1;\n    y = 2;\n}\n'
        fake = SimpleNamespace(returncode=0, stdout=fmt.encode(), stderr=b'')
        with tempfile.TemporaryDirectory() as td:
            path = os.path.join(td, 'fmt.h')
            with open(path, 'w', encoding='utf-8', newline='\n') as f:
                f.write(orig)
            with mock.patch.object(cl.subprocess, 'run', return_value=fake) as m:
                rep = cl.analyze_with_optional_format(path, self._clang_info(), 'LLVM')
            with open(path, 'r', encoding='utf-8') as f:
                self.assertEqual(f.read(), orig)  # source file not modified
        self.assertTrue(rep['audited'].startswith('clang-format temp copy'))
        self.assertTrue(rep['clang_format']['formatted_in_temp'])
        self.assertEqual(rep['bytes'], len(fmt.encode()))
        self.assertEqual(rep['physical_lines'], 6)
        self.assertEqual(rep['comma_chain_statements'], 0)
        self.assertEqual(m.call_args[0][0], ['clang-format', '--style=LLVM'])

    def test_formatter_failure_falls_back_to_original(self):
        from types import SimpleNamespace
        from unittest import mock
        src = 'void f(void) { x = 1, y = 2; }\n'
        fake = SimpleNamespace(returncode=127, stdout=b'', stderr=b'not found')
        with tempfile.TemporaryDirectory() as td:
            path = os.path.join(td, 'fmt.h')
            with open(path, 'w', encoding='utf-8', newline='\n') as f:
                f.write(src)
            with mock.patch.object(cl.subprocess, 'run', return_value=fake):
                rep = cl.analyze_with_optional_format(path, self._clang_info(), 'LLVM')
        self.assertIn('original source', rep['audited'])
        self.assertFalse(rep['clang_format']['formatted_in_temp'])
        self.assertIn('clang-format failed', rep['clang_format']['note'])
        self.assertEqual(rep['comma_chain_statements'], 1)


class ModuleAndGateTests(unittest.TestCase):
    def test_module_markers(self):
        lines = [
            'int api;',
            '/* ---- shared 64-bit SWAR helpers */',
            'int a;',
            '/* ---- RGB24 / RGBA32 */',
            'int b;',
            '/* ---- I420 / YUVA420P */',
            'int c;',
            '/* ---- QNC3 container and public API */',
            'int d;',
        ]
        code = [True] * len(lines)
        name, modules = cl.detect_modules(lines, code)
        self.assertEqual(name, 'ref17_five_module')
        self.assertEqual(modules, [
            ('api_declarations', 1), ('swar_block_codec', 2),
            ('rgb_rgba', 2), ('yuv_planar', 2), ('container_api', 2),
        ])

    def test_passing_fixture_hits_every_gate(self):
        src = (
            'static int f(int a, int b) {\n'
            '    int x = a + b;\n'
            '    return x;\n'
            '}\n'
        )
        rep = analyze_text(src)
        self.assertTrue(rep['hard_pass'], rep['checks'])
        self.assertEqual(rep['comma_chain_statements'], 0)

    def test_comma_chain_fails_gate(self):
        src = 'void f(void) { int a = 1, b = 2; x = a, y = b; }\n'
        rep = analyze_text(src)
        self.assertFalse(rep['hard_pass'])
        self.assertFalse(rep['checks']['comma_chain_statements_eq_0']['pass'])
        self.assertEqual(rep['comma_chain_statements'], 1)

    def test_json_caps_excerpts_at_50(self):
        body = 'void f(void) {\n' + ''.join(
            '    x%d = 1, y%d = 2;\n' % (i, i) for i in range(55)) + '}\n'
        with tempfile.TemporaryDirectory() as td:
            path = os.path.join(td, 'many.h')
            with open(path, 'w', encoding='utf-8', newline='\n') as f:
                f.write(body)
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                rc = cl.main([path, '--json'])
            data = json.loads(out.getvalue())
        self.assertEqual(rc, 1)
        self.assertEqual(data['comma_chain_statements'], 55)
        self.assertEqual(data['comma_chain_commas'], 55)
        self.assertEqual(data['comma_violations_total'], 55)
        self.assertEqual(len(data['comma_violations']), 50)
        self.assertTrue(data['comma_violations_truncated'])

    def test_unavailable_clang_format_falls_back_to_static(self):
        info = {
            'requested': True, 'available': False, 'runner': None, 'path': None,
            'version': None, 'note': 'test: not found',
        }
        with tempfile.TemporaryDirectory() as td:
            path = os.path.join(td, 'ok.h')
            with open(path, 'w', encoding='utf-8', newline='\n') as f:
                f.write('int f(void) { return 1; }\n')
            rep = cl.analyze_with_optional_format(path, info, 'LLVM')
        self.assertTrue(rep['hard_pass'])
        self.assertIn('original source', rep['audited'])
        self.assertFalse(rep['clang_format']['available'])


@unittest.skipUnless(os.path.isfile(REF16), 'c99ref16/qoi_next.h not present')
class Ref16RegressionTests(unittest.TestCase):
    def test_ref16(self):
        rep = cl.analyze_file(REF16)
        self.assertEqual(rep['physical_lines'], 772)
        self.assertEqual(rep['counted_lines'], 724)
        self.assertEqual(rep['bytes'], 65726)
        self.assertEqual(rep['semicolons'], 1306)
        self.assertEqual(rep['comma_chain_statements'], 0)
        self.assertEqual(rep['comma_chain_commas'], 0)
        self.assertEqual(rep['lines_over_120'], 181)
        self.assertEqual(rep['lines_over_140'], 125)
        self.assertEqual(rep['checks']['three_plus_semicolon_lines_eq_0']['value'], 172)
        self.assertEqual(rep['module_set'], 'ref17_five_module')
        self.assertEqual(rep['modules'], {
            'api_declarations': 33, 'swar_block_codec': 162, 'rgb_rgba': 265,
            'yuv_planar': 213, 'container_api': 51,
        })
        self.assertFalse(rep['hard_pass'])


@unittest.skipUnless(os.path.isfile(REF17), 'c99ref17/qoi_next.h not present')
class Ref17RegressionTests(unittest.TestCase):
    def test_ref17(self):
        rep = cl.analyze_file(REF17)
        self.assertEqual(rep['physical_lines'], 1189)
        self.assertEqual(rep['counted_lines'], 1172)
        self.assertEqual(rep['bytes'], 66502)
        self.assertEqual(rep['semicolons'], 945)
        self.assertEqual(rep['comma_chain_statements'], 169)
        self.assertEqual(rep['comma_chain_commas'], 281)
        self.assertGreater(rep['comma_chain_statements'], 0)
        self.assertEqual(rep['lines_over_120'], 1)
        self.assertEqual(rep['lines_over_140'], 0)
        self.assertEqual(rep['checks']['three_plus_semicolon_lines_eq_0']['value'], 0)
        self.assertEqual(rep['lines_with_2plus_semicolon_statements'], 85)
        self.assertEqual(rep['hidden_extra_statements_if_one_per_line'], 366)
        self.assertFalse(rep['hard_pass'])
        self.assertFalse(rep['checks']['comma_chain_statements_eq_0']['pass'])


@unittest.skipUnless(os.path.isfile(STAGEAB), 'stageAB snapshot not present')
class StageABRegressionTests(unittest.TestCase):
    def test_stageab(self):
        rep = cl.analyze_file(STAGEAB)
        self.assertEqual(rep['physical_lines'], 1665)
        self.assertEqual(rep['counted_lines'], 1648)
        self.assertEqual(rep['bytes'], 73220)
        self.assertEqual(rep['semicolons'], 1019)
        self.assertEqual(rep['comma_chain_statements'], 183)
        self.assertEqual(rep['comma_chain_commas'], 305)
        self.assertEqual(rep['lines_over_120'], 40)
        self.assertEqual(rep['lines_over_140'], 11)
        self.assertEqual(rep['checks']['three_plus_semicolon_lines_eq_0']['value'], 0)
        self.assertFalse(rep['hard_pass'])


if __name__ == '__main__':
    unittest.main(verbosity=2)
