#!/usr/bin/env python3
"""Build print-friendly HTML/PDF from the markdown spec. Needs markdown-it-py; runs on Windows with Chrome."""
import argparse, hashlib, html, json, os, pathlib, re, subprocess, sys
from markdown_it import MarkdownIt

HERE = os.path.dirname(os.path.abspath(__file__))
MD = os.path.join(HERE, 'QNC4-spec.md')
HTML_OUT = os.path.join(HERE, 'QNC4-spec.print.html')
PDF_OUT = os.path.join(HERE, 'QNC4-spec.pdf')
INFO_OUT = os.path.join(HERE, 'BUILD_INFO.json')
ROOT = os.path.normpath(os.path.join(HERE, '..', '..', '..'))
BUILD = os.path.join(ROOT, 'bin', 'qoi-next-research', 'build-qnc4')

CSS = r'''
@page { size: A4; margin: 4.5mm 5.5mm 4.5mm 5.5mm; }
*, *::before, *::after { box-sizing: border-box; }
html { font-size: 7.6pt; }
body { font-family: "Microsoft YaHei", "Segoe UI", Arial, sans-serif; color: #10151b;
       font-size: 7.6pt; line-height: 1.12; margin: 0; text-align: justify; }
h1 { font-size: 13.6pt; line-height: 1.10; margin: 0 0 1.6pt; color: #123b5c; letter-spacing: .1pt; }
h2 { font-size: 9.1pt; line-height: 1.12; margin: 2.9pt 0 0.9pt; padding: 0 0 0.7pt; color: #123b5c;
     border-bottom: 0.55pt solid #86a3bd; break-after: avoid; }
p { margin: 0.55pt 0; }
ul, ol { margin: 1pt 0; padding-left: 12pt; }
li { margin: 0.3pt 0; }
strong { font-weight: 700; color: #0b1420; }
code { font-family: "Cascadia Mono", "Consolas", "Courier New", monospace;
       font-size: 0.875em; background: #f0f3f6; padding: 0 0.7pt; border-radius: 1.1pt;
       overflow-wrap: anywhere; word-break: break-word; }
pre { font-family: "Cascadia Mono", "Consolas", monospace; font-size: 0.80em;
      line-height: 1.18; background: #f5f7f9; border-left: 1.8pt solid #7d9ab5;
      padding: 1.6pt 3.2pt; margin: 1.7pt 0 2pt; white-space: pre-wrap;
      overflow-wrap: anywhere; break-inside: avoid; }
pre code { background: none; padding: 0; font-size: 1em; }
table { border-collapse: collapse; width: 100%; font-size: 6.9pt; line-height: 1.10;
        margin: 1.2pt 0 1.6pt; table-layout: auto; }
th, td { border: 0.34pt solid #a3b3c2; padding: 0.45pt 1.05pt; vertical-align: top;
         text-align: left; overflow-wrap: anywhere; word-break: break-word; }
th { background: #e8eef4; font-weight: 700; }
tbody tr:nth-child(even) { background: #fafbfd; }
tr { break-inside: avoid; }
@media screen { body { width: 192mm; margin: 9mm auto; padding: 4mm; background: #fff; box-shadow: 0 0 8px #bbb; } }
'''

FORMULAS = ["QNC4","0x01","0x15","0x41","0x55","hflags=0","2WH+2cwch","WH+2cwH","cw=ceil(W/2)","HALF_FIXED","SPARSE1","SPARSE-SMALL","SPARSE8","SPARSE2","ESCAPE2","ESCAPE4","ceil(n·w/8)","ceil(n·k/8)","w0=0","w1=0","pred=f&1","tag=f>>1","bits22..23","bits12..15","bits11..15","popcount(mask)","am=3","am=2","pa0","pa1","QOI_NEXT_ROW_RUN","rowzero","strip64","GRAMMAR","TRAILING","514e43340100010000000100000000000000","514e4334010010000000010000001000000000000000","514e4334410019000000010000000001000000","514e433415000100000001000000030000000107","514e43340100100000000100000078000000110000","514e4334550001000000010000000300000200","553f4bb6d868e0b4013e16e4effb256e24ff257289cf1784df06066c5cf250b3","0xE4","kind 3"]
SOURCE_HEADER = 'research/qoi-next/c99ref21_yuv/qoi_yuv.h'
TITLE = "QNC4 v1 扩展规范：4:2:0/4:2:2 采样 Trait 块核（第22轮终版）"

def visible_stats(md_text):
    md = MarkdownIt('commonmark').enable('table')
    rendered = md.render(md_text)
    for row in re.findall(r'<tr>(.*?)</tr>', rendered, re.S):
        if chr(96) in row:
            raise ValueError('Broken table code span: ' + row)
    plain = html.unescape(re.sub(r'<[^>]+>', '', rendered))
    missing = [f for f in FORMULAS if f not in plain]
    if missing:
        raise ValueError('Missing formulas: ' + repr(missing))
    text = html.unescape(re.sub(r'<[^>]+>', '', rendered))
    nonspace = re.sub(r'\s+', '', text)
    cjk = len(re.findall(r'[\u3400-\u9fff]', text))
    ascii_words = len(re.findall(r'[A-Za-z0-9_][A-Za-z0-9_.+*\-]*', text))
    return rendered, {'markdown_bytes': len(md_text.encode('utf-8')), 'visible_nonspace_chars': len(nonspace),
                      'cjk_chars': cjk, 'ascii_tokens': ascii_words,
                      'word_equiv_cjk_plus_ascii_tokens': cjk + ascii_words}

def sha(path):
    return hashlib.sha256(open(path, 'rb').read()).hexdigest()

def pdf_page_count(pdf_path):
    data = open(pdf_path, 'rb').read()
    counts = [int(m.group(1)) for m in re.finditer(rb'/Type\s*/Pages[^>]{0,400}?/Count\s+(\d+)', data, re.S)]
    if counts: return max(counts), 'Pages /Count'
    return len(re.findall(rb'/Type\s*/Page\b', data)), 'Page object count'

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--pdf', action='store_true')
    win_chrome = r'C:\Program Files\Google\Chrome\Application\chrome.exe'
    ap.add_argument('--chrome', default=win_chrome if os.path.exists(win_chrome) else '/usr/sbin/chromium')
    args = ap.parse_args()
    md_text = open(MD, encoding='utf-8').read()
    body, stats = visible_stats(md_text)
    doc = '\n'.join(['<!doctype html>', '<html lang="zh-CN"><head><meta charset="utf-8">',
                      '<meta name="viewport" content="width=device-width, initial-scale=1">',
                      '<title>' + TITLE + '</title>',
                      '<style>' + CSS + '</style></head><body>', body, '</body></html>'])
    open(HTML_OUT, 'w', encoding='utf-8', newline='\n').write(doc)
    info = dict(stats)
    info['html_sha256'] = sha(HTML_OUT)
    info['md_sha256'] = sha(MD)
    info['source_header'] = SOURCE_HEADER
    hdr = os.path.join(ROOT, *SOURCE_HEADER.split('/'))
    if os.path.exists(hdr): info['source_header_sha256'] = sha(hdr)
    if args.pdf:
        if not os.path.exists(args.chrome): raise SystemExit('chrome not found: ' + args.chrome)
        chrome_profile = os.path.join(BUILD, 'chrome-profile')
        os.makedirs(chrome_profile, exist_ok=True)
        cmd = [args.chrome, '--headless=new', '--disable-gpu', '--no-sandbox', '--hide-scrollbars',
               '--disable-dev-shm-usage', '--user-data-dir=' + chrome_profile,
               '--no-pdf-header-footer', '--run-all-compositor-stages-before-draw',
               '--print-to-pdf=' + PDF_OUT, pathlib.Path(HTML_OUT).resolve().as_uri()]
        p = subprocess.run(cmd, capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=180)
        if p.returncode != 0 or not os.path.exists(PDF_OUT):
            print((p.stdout or '')[-2000:]); print((p.stderr or '')[-2000:]); raise SystemExit('chromium print failed')
        pages, method = pdf_page_count(PDF_OUT)
        info['pdf_pages'] = pages; info['pdf_page_count_method'] = method
        info['pdf_bytes'] = os.path.getsize(PDF_OUT)
        info['pdf_sha256'] = sha(PDF_OUT)
    open(INFO_OUT, 'w', encoding='utf-8').write(json.dumps(info, ensure_ascii=False, indent=2) + '\n')
    print(json.dumps(info, ensure_ascii=False, indent=2))

if __name__ == '__main__': main()