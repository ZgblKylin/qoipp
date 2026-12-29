#!/usr/bin/env python3
"""Validate the built QNC3-spec16 PDF against QNC3-spec.md, BUILD_INFO.json and the reference header hash.

Run on Windows (PyMuPDF optional):
  PYTHONPATH=bin/qoi-next-research/build-spec16/winpkgs py -3 research/qoi-next/qnc3-spec16/validate_pdf.py
or in WSL with the spec venv (pypdf only). Writes validation.json next to the spec.
"""
import hashlib, json, os, re, subprocess, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OUT = HERE / 'validation.json'
RENDER = ROOT / 'bin' / 'qoi-next-research' / 'build-spec16' / 'render'

def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()

def norm(s):
    s = s.replace('\\|', '|')
    return re.sub(r'\s+', '', s)

def main():
    md = (HERE / 'QNC3-spec.md').read_text(encoding='utf-8')
    html_p = HERE / 'QNC3-spec.print.html'
    pdf_p = HERE / 'QNC3-spec.pdf'
    info = json.loads((HERE / 'BUILD_INFO.json').read_text(encoding='utf-8'))
    import pypdf
    reader = pypdf.PdfReader(str(pdf_p))
    pages_pypdf = len(reader.pages)
    sizes = []
    for i, page in enumerate(reader.pages):
        box = page.mediabox
        sizes.append({'page': i + 1, 'width_pt': round(float(box.width), 3), 'height_pt': round(float(box.height), 3)})
    pypdf_text = [p.extract_text() or '' for p in reader.pages]
    data = pdf_p.read_bytes()
    counts = [int(m.group(1)) for m in re.finditer(rb'/Type\s*/Pages[^>]{0,400}?/Count\s+(\d+)', data, re.S)]
    count_raw = max(counts) if counts else None
    pages_mupdf = None
    pages_text = pypdf_text
    mupdf_ok = False
    try:
        import pymupdf
        doc = pymupdf.open(str(pdf_p))
        pages_mupdf = doc.page_count
        pages_text = [doc[i].get_text() for i in range(doc.page_count)]
        mupdf_ok = True
        RENDER.mkdir(parents=True, exist_ok=True)
        renders = []
        for i, page in enumerate(doc):
            pix = page.get_pixmap(dpi=150)
            rp = RENDER / ('spec16-page-%d.png' % (i + 1))
            pix.save(str(rp))
            renders.append({'page': i + 1, 'width': pix.width, 'height': pix.height, 'bytes': rp.stat().st_size, 'sha256': sha(rp)})
    except Exception as ex:
        pages_mupdf = None
        renders = []
        mupdf_ok = False
        print('pymupdf unavailable:', repr(ex))
    all_text = ''.join(pages_text)
    all_pypdf = ''.join(pypdf_text)
    all_norm = norm(all_text)
    spans = re.findall(r'`([^`\n]+)`', md)
    span_missing = []
    for sp in spans:
        if norm(sp) not in all_norm:
            span_missing.append(sp)
    formulas = ['QNC3', 'hflags=0', '2WH+2cwch', 'SPARSE-SMALL', 'SPARSE8', 'SPARSE2', 'ESCAPE2/4/3',
                'CONST', 'ceil(n*w/8)', 'bias=2^(k-1)', 'tag=f>>1', 'pred=f&1', 'cw=(W+1)/2',
                'ngy=(H+1)/2', 'A子头', 'am=3', 'popcount(a0&0x3C)', 'h16=b0+b1·256',
                'h24=b1+b2·256+b3·65536', 'h=(3R+5G+7B+11A)&63', 'B2R', '0x13', 'FC/FD',
                'cachenote(prev)', 'done+cnt', 'ERR_TRAILING', 'ERR_GRAMMAR', 'QOI_NEXT_ROW_RUN(1)',
                '724计行', 'count_lines.py',
                'b4ceaba4b61ee0a9597be3b9fbe6c68e636883d757fcb3e546572a56ff01f88f']
    formulas_mupdf = {f: norm(f) in all_norm for f in formulas}
    formulas_pypdf = {f: norm(f) in norm(all_pypdf) for f in formulas}
    hdr = ROOT / 'research' / 'qoi-next' / 'c99ref16' / 'qoi_next.h'
    checks = {
        'pypdf_pages': pages_pypdf, 'mupdf_pages': pages_mupdf, 'pdf_pages_raw_count': count_raw,
        'pages_at_most_two': pages_pypdf <= 2 and pages_pypdf >= 1 and (pages_mupdf is None or pages_mupdf == pages_pypdf) and count_raw == pages_pypdf,
        'a4_pages': all(abs(s['width_pt'] - 594.96) < 0.2 and abs(s['height_pt'] - 841.92) < 0.2 for s in sizes),
        'build_info_hashes_match': info.get('md_sha256') == sha(HERE / 'QNC3-spec.md') and info.get('html_sha256') == sha(html_p) and info.get('pdf_sha256') == sha(pdf_p),
        'build_info_source_header_sha256_match': info.get('source_header_sha256') == sha(hdr),
        'md_header_sha_present': 'b4ceaba4b61ee0a9597be3b9fbe6c68e636883d757fcb3e546572a56ff01f88f' in md,
        'all_formulas_mupdf': all(formulas_mupdf.values()),
        'all_formulas_pypdf': all(formulas_pypdf.values()),
        'code_spans_total': len(spans), 'code_spans_missing': span_missing,
        'code_spans_all_present': not span_missing,
        'final_sentence_present': '以上均以正文D规则为准。' in all_norm,
        'pymupdf_used': mupdf_ok,
        'renders_150dpi': renders,
        'page_char_counts_pypdf': [len(t) for t in pypdf_text],
        'page_char_counts_mupdf': ([len(t) for t in pages_text] if mupdf_ok else None),
    }
    checks['passed'] = bool(checks['pages_at_most_two'] and checks['a4_pages'] and checks['build_info_hashes_match']
        and checks['build_info_source_header_sha256_match'] and checks['md_header_sha_present']
        and checks['all_formulas_mupdf'] and checks['all_formulas_pypdf'] and checks['code_spans_all_present']
        and checks['final_sentence_present'])
    out = {'task': 'qnc3-spec16', 'md_sha256': sha(HERE / 'QNC3-spec.md'), 'html_sha256': sha(html_p),
           'pdf_sha256': sha(pdf_p), 'pdf_bytes': pdf_p.stat().st_size, 'pages': pages_pypdf,
           'page_sizes': sizes, 'formulas_mupdf': formulas_mupdf, 'formulas_pypdf': formulas_pypdf,
           'code_spans_total': len(spans), 'code_spans_missing': span_missing, 'checks': checks,
           'build_info': info}
    OUT.write_text(json.dumps(out, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(checks, ensure_ascii=False, indent=2))
    print('PDF:', sha(pdf_p), 'pages', pages_pypdf, 'bytes', pdf_p.stat().st_size)
    return 0 if checks['passed'] else 1

if __name__ == '__main__':
    sys.exit(main())