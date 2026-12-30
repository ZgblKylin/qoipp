#!/usr/bin/env python3
"""Build print-friendly HTML/PDF from the markdown spec. Needs markdown-it-py; runs on Windows with Chrome."""
import argparse, hashlib, html, json, os, pathlib, re, subprocess, sys
from markdown_it import MarkdownIt

HERE = os.path.dirname(os.path.abspath(__file__))
MD = os.path.join(HERE, 'QP-spec.md')
HTML_OUT = os.path.join(HERE, 'QP-spec.print.html')
PDF_OUT = os.path.join(HERE, 'QP-spec.pdf')
INFO_OUT = os.path.join(HERE, 'BUILD_INFO.json')
ROOT = os.path.normpath(os.path.join(HERE, '..', '..', '..'))
BUILD = os.path.join(ROOT, 'bin', 'qoi-next-research', 'build-spec21')

CSS = r'''
@page { size: A4; margin: 5mm 6mm 5mm 6mm; }
*, *::before, *::after { box-sizing: border-box; }
html { font-size: 8.6pt; }
body { font-family: "Microsoft YaHei", "Segoe UI", Arial, sans-serif; color: #10151b;
       font-size: 8.6pt; line-height: 1.16; margin: 0; text-align: justify; }
h1 { font-size: 14.6pt; line-height: 1.12; margin: 0 0 2pt; color: #123b5c; letter-spacing: .1pt; }
h2 { font-size: 9.5pt; line-height: 1.14; margin: 3.4pt 0 1.1pt; padding: 0 0 0.7pt; color: #123b5c;
     border-bottom: 0.55pt solid #86a3bd; break-after: avoid; }
p { margin: 0.8pt 0; }
ul, ol { margin: 1pt 0; padding-left: 12pt; }
li { margin: 0.45pt 0; }
strong { font-weight: 700; color: #0b1420; }
code { font-family: "Cascadia Mono", "Consolas", "Courier New", monospace;
       font-size: 0.875em; background: #f0f3f6; padding: 0 0.7pt; border-radius: 1.1pt;
       overflow-wrap: anywhere; word-break: break-word; }
pre { font-family: "Cascadia Mono", "Consolas", monospace; font-size: 0.80em;
      line-height: 1.18; background: #f5f7f9; border-left: 1.8pt solid #7d9ab5;
      padding: 1.6pt 3.2pt; margin: 1.7pt 0 2pt; white-space: pre-wrap;
      overflow-wrap: anywhere; break-inside: avoid; }
pre code { background: none; padding: 0; font-size: 1em; }
table { border-collapse: collapse; width: 100%; font-size: 7.4pt; line-height: 1.14;
        margin: 1.5pt 0 2.1pt; table-layout: auto; }
th, td { border: 0.34pt solid #a3b3c2; padding: 0.6pt 1.3pt; vertical-align: top;
         text-align: left; overflow-wrap: anywhere; word-break: break-word; }
th { background: #e8eef4; font-weight: 700; }
tbody tr:nth-child(even) { background: #fafbfd; }
tr { break-inside: avoid; }
@media screen { body { width: 192mm; margin: 9mm auto; padding: 4mm; background: #fff; box-shadow: 0 0 8px #bbb; } }
'''

FORMULAS = ["QP","channels=3/4","model=0 RGB,1 YUV444","0x51","0x50","W·H ≤ 400000000","0xFF000000","0xFF808000","0x45D9F3B","AVG","floor((l+u)/2)","INDEX64","DIFF","LUMA","WIDE_LUMA","UP_RUN","LUMA_A","OP_A","RGBA","0xFD","FE R G B","0xFF","FC xx","F8..FB","F0..F7","cache[h(px)]","h(0xFF000000)=1","h(0xFF808000)=0","12+W·H·(ch+1)","qpu_encode_view","qpu_view","plane[k]","step[k]","offset[k]","strip64","00..3F","40..7F","80..BF","51500300010000000100000001","515003000200000002000000fe0a141efe1e28327f40","515003010100000001000000f3bab4","b4933bdc24a73e71baed0b68a8f722fe75281a287ea9e5399c4c5b74844bcd3f","a46cbe006f32d72173c02282c1fa67a15aef0ee64c5eaa4a3d73a0eb385d231c","model 0","model 1","qpu_decode_planar444","qpu_encode_planar444"]
SOURCE_HEADER = 'research/qoi-next/c99ref21_core/qoi_unified.h'
TITLE = "QP v1 规范：4:4:4 统一 Trait 核心"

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