#!/usr/bin/env python3
"""Build print-friendly HTML (and optionally PDF) from QNC2-spec.md. Needs markdown-it-py."""
import argparse, hashlib, html, json, os, re, shutil, subprocess, sys
from markdown_it import MarkdownIt

HERE = os.path.dirname(os.path.abspath(__file__))
MD = os.path.join(HERE, 'QNC2-spec.md')
HTML_OUT = os.path.join(HERE, 'QNC2-spec.print.html')
PDF_OUT = os.path.join(HERE, 'QNC2-spec.pdf')
INFO_OUT = os.path.join(HERE, 'BUILD_INFO.json')

CSS = r'''
@page { size: A4; margin: 6mm 7mm 6mm 7mm; }
*, *::before, *::after { box-sizing: border-box; }
html { font-size: 7.2pt; }
body { font-family: "Microsoft YaHei", "Segoe UI", Arial, sans-serif; color: #10151b;
       font-size: 7.2pt; line-height: 1.10; margin: 0; text-align: justify; }
h1 { font-size: 13.2pt; line-height: 1.1; margin: 0 0 2pt; color: #123b5c; letter-spacing: .1pt; }
h2 { font-size: 8.7pt; line-height: 1.13; margin: 3.4pt 0 1.1pt; padding: 0 0 0.8pt; color: #123b5c;
     border-bottom: 0.55pt solid #86a3bd; break-after: avoid; }
h3 { font-size: 7.75pt; line-height: 1.13; margin: 2.2pt 0 0.8pt; color: #17476d; break-after: avoid; }
p { margin: 0.85pt 0; }
ul, ol { margin: 1.1pt 0; padding-left: 12.5pt; }
li { margin: 0.5pt 0; }
strong { font-weight: 700; color: #0b1420; }
code { font-family: "Cascadia Mono", "Consolas", "Courier New", monospace;
       font-size: 0.885em; background: #f0f3f6; padding: 0 0.8pt; border-radius: 1.2pt;
       overflow-wrap: anywhere; word-break: break-word; }
pre { font-family: "Cascadia Mono", "Consolas", monospace; font-size: 0.815em;
      line-height: 1.18; background: #f5f7f9; border-left: 1.8pt solid #7d9ab5;
      padding: 1.8pt 3.5pt; margin: 1.8pt 0 2.2pt; white-space: pre-wrap;
      overflow-wrap: anywhere; break-inside: avoid; }
pre code { background: none; padding: 0; font-size: 1em; }
table { border-collapse: collapse; width: 100%; font-size: 6.55pt; line-height: 1.12;
        margin: 1.6pt 0 2.4pt; table-layout: auto; }
th, td { border: 0.35pt solid #a3b3c2; padding: 0.65pt 1.45pt; vertical-align: top;
         text-align: left; overflow-wrap: anywhere; word-break: break-word; }
th { background: #e8eef4; font-weight: 700; }
tbody tr:nth-child(even) { background: #fafbfd; }
tr { break-inside: avoid; }
a { color: #1b4e7a; text-decoration: none; }
hr { border: 0; border-top: 0.5pt solid #9db1c4; margin: 3pt 0; }
@media screen { body { width: 192mm; margin: 9mm auto; padding: 4mm; background: #fff; box-shadow: 0 0 8px #bbb; } }
'''

def visible_stats(md_text):
    md = MarkdownIt('commonmark').enable('table')
    rendered = md.render(md_text)
    # Unescaped pipes can silently drop the last half of a code span in a table.
    for row in re.findall(r'<tr>(.*?)</tr>', rendered, re.S):
        if chr(96) in row:
            raise ValueError('Broken table code span: ' + row)
    plain = html.unescape(re.sub(r'<[^>]+>', '', rendered))
    for formula in ('u=(q<<k)|low', 'slot=(b0&31)|(hi<<5)', 'idx=(b0&15)|(hi<<4)', 'idx==bucket(v)'):
        if formula not in plain:
            raise ValueError('Missing formula: ' + formula)
    text = re.sub(r'<[^>]+>', '', rendered)
    text = html.unescape(text)
    nonspace = re.sub(r'\s+', '', text)
    cjk = len(re.findall(r'[\u3400-\u9fff]', text))
    ascii_words = len(re.findall(r'[A-Za-z0-9_][A-Za-z0-9_.+*\-]*', text))
    return rendered, {'markdown_bytes': len(md_text.encode('utf-8')), 'visible_nonspace_chars': len(nonspace),
                      'cjk_chars': cjk, 'ascii_tokens': ascii_words, 'word_equiv_cjk_plus_ascii_tokens': cjk + ascii_words}

def pdf_page_count(pdf_path):
    data = open(pdf_path, 'rb').read()
    counts = [int(m.group(1)) for m in re.finditer(rb'/Type\s*/Pages[^>]{0,400}?/Count\s+(\d+)', data, re.S)]
    if counts: return max(counts), 'Pages /Count'
    n = len(re.findall(rb'/Type\s*/Page\b', data))
    return n, 'Page object count'

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--pdf', action='store_true')
    ap.add_argument('--chrome', default=r'C:\Program Files\Google\Chrome\Application\chrome.exe')
    args = ap.parse_args()
    md_text = open(MD, encoding='utf-8').read()
    body, stats = visible_stats(md_text)
    doc = '\n'.join(['<!doctype html>', '<html lang="zh-CN"><head><meta charset="utf-8">',
                      '<meta name="viewport" content="width=device-width, initial-scale=1">',
                      '<title>QNC2 v1 规范：四个正式 profile</title>',
                      '<style>' + CSS + '</style></head><body>', body, '</body></html>'])
    open(HTML_OUT, 'w', encoding='utf-8', newline='\n').write(doc)
    info = dict(stats)
    info['html_sha256'] = hashlib.sha256(open(HTML_OUT, 'rb').read()).hexdigest()
    info['md_sha256'] = hashlib.sha256(open(MD, 'rb').read()).hexdigest()
    if args.pdf:
        if not os.path.exists(args.chrome): raise SystemExit('chrome not found: ' + args.chrome)
        cmd = [args.chrome, '--headless=new', '--disable-gpu', '--no-sandbox', '--hide-scrollbars',
               '--no-pdf-header-footer', '--run-all-compositor-stages-before-draw',
               '--print-to-pdf=' + PDF_OUT, 'file:///' + HTML_OUT.replace('\\', '/')]
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=120)
        if p.returncode != 0 or not os.path.exists(PDF_OUT):
            print(p.stdout[-2000:]); print(p.stderr[-2000:]); raise SystemExit('chrome print failed')
        pages, method = pdf_page_count(PDF_OUT)
        info['pdf_pages'] = pages; info['pdf_page_count_method'] = method
        info['pdf_bytes'] = os.path.getsize(PDF_OUT)
        info['pdf_sha256'] = hashlib.sha256(open(PDF_OUT, 'rb').read()).hexdigest()
    open(INFO_OUT, 'w', encoding='utf-8').write(json.dumps(info, ensure_ascii=False, indent=2) + '\n')
    print(json.dumps(info, ensure_ascii=False, indent=2))

if __name__ == '__main__': main()
