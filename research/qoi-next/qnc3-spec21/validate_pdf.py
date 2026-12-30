#!/usr/bin/env python3
"""Validate the built spec PDF against its markdown, BUILD_INFO.json, reference header hash and crosscheck results.

Run on Windows (PyMuPDF/pypdf from the ignored spec16 winpkgs):
  $env:PYTHONPATH='bin/qoi-next-research/build-spec16/winpkgs'; py -3 research/qoi-next/qnc3-spec21/validate_pdf.py
"""
import hashlib, json, os, re, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OUT = HERE / 'validation.json'
RENDER = ROOT / 'bin' / 'qoi-next-research' / 'build-spec21' / 'render'
sys.path.insert(0, str(HERE))
import build_print as bp

ANCHORS = ["tag16/t2","tag9/t1","a420/am1","run/left-2groups","short/left-i420","tag16/t15","a422/am2-valid","min/i420-1x1-tag0","min/i422-25x1-y1-tag1-anchor"]
ANCHOR_HEXES = ["514e43330100010000000100000000000000","514e4333010010000000010000001000000000000000","514e4333410019000000010000000001000000","514e433315000100000001000000030000000107","514e43330100100000000100000078000000110000","514e4333550001000000010000000300000200","514e43330100400000000100000011","514e43330100200000000100000002"]
FINAL_SENTENCE = "handcraft_valid 列出用例名。"

def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()

def norm(s):
    s = s.replace('\\|', '|')
    return re.sub(r'\s+', '', s)

def main():
    md_p = Path(bp.MD)
    html_p = Path(bp.HTML_OUT)
    pdf_p = Path(bp.PDF_OUT)
    md = md_p.read_text(encoding='utf-8')
    info = json.loads((HERE / 'BUILD_INFO.json').read_text(encoding='utf-8'))
    cross = json.loads((HERE / 'crosscheck_results.json').read_text(encoding='utf-8'))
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
    renders = []
    try:
        import pymupdf
        doc = pymupdf.open(str(pdf_p))
        pages_mupdf = doc.page_count
        pages_text = [doc[i].get_text() for i in range(doc.page_count)]
        mupdf_ok = True
        RENDER.mkdir(parents=True, exist_ok=True)
        for i, page in enumerate(doc):
            pix = page.get_pixmap(dpi=150)
            rp = RENDER / ('qnc3-spec21-page-%d.png' % (i + 1))
            pix.save(str(rp))
            renders.append({'page': i + 1, 'width': pix.width, 'height': pix.height, 'bytes': rp.stat().st_size, 'sha256': sha(rp)})
    except Exception as ex:
        print('pymupdf unavailable:', repr(ex))
        pages_mupdf = None
    all_norm = norm(''.join(pages_text))
    all_pypdf = norm(''.join(pypdf_text))
    spans = re.findall(r'`([^`\n]+)`', md)
    span_missing = [sp for sp in spans if norm(sp) not in all_norm]
    formulas = list(bp.FORMULAS)
    formulas_mupdf = {f: norm(f) in all_norm for f in formulas}
    formulas_pypdf = {f: norm(f) in all_pypdf for f in formulas}
    hdr = ROOT.joinpath(*bp.SOURCE_HEADER.split('/'))
    cross_ok = bool(cross.get('ok')) and not cross.get('errors')
    hand_valid = cross.get('handcraft_valid', [])
    anchors_in_md = all(h.lower() in md.lower() for h in ANCHOR_HEXES)
    anchors_in_pdf = all(norm(h) in all_norm for h in ANCHOR_HEXES)
    anchors_verified = all(a in hand_valid for a in ANCHORS)
    cross_hdr_ok = cross.get('reference', {}).get('header_sha256') == sha(hdr)
    checks = {
        'pypdf_pages': pages_pypdf, 'mupdf_pages': pages_mupdf, 'pdf_pages_raw_count': count_raw,
        'pages_exactly_two': pages_pypdf == 2 and (pages_mupdf is None or pages_mupdf == 2) and count_raw == 2,
        'a4_pages': all(abs(s['width_pt'] - 594.96) < 0.2 and abs(s['height_pt'] - 841.92) < 0.2 for s in sizes),
        'build_info_hashes_match': info.get('md_sha256') == sha(md_p) and info.get('html_sha256') == sha(html_p) and info.get('pdf_sha256') == sha(pdf_p),
        'build_info_source_header_sha256_match': info.get('source_header_sha256') == sha(hdr),
        'md_header_sha_present': info.get('source_header_sha256', '') in md,
        'all_formulas_mupdf': all(formulas_mupdf.values()),
        'all_formulas_pypdf': all(formulas_pypdf.values()),
        'code_spans_total': len(spans), 'code_spans_missing': span_missing,
        'code_spans_all_present': not span_missing,
        'final_sentence_present': norm(FINAL_SENTENCE) in all_norm,
        'anchors_in_md': anchors_in_md,
        'anchors_in_pdf': anchors_in_pdf,
        'anchor_cases_verified_in_crosscheck': anchors_verified,
        'crosscheck_ok': cross_ok,
        'crosscheck_header_sha256_match': cross_hdr_ok,
        'pymupdf_used': mupdf_ok,
        'renders_150dpi': renders,
        'page_char_counts_pypdf': [len(t) for t in pypdf_text],
        'page_char_counts_mupdf': ([len(t) for t in pages_text] if mupdf_ok else None),
    }
    checks['passed'] = bool(checks['pages_exactly_two'] and checks['a4_pages'] and checks['build_info_hashes_match']
        and checks['build_info_source_header_sha256_match'] and checks['md_header_sha_present']
        and checks['all_formulas_mupdf'] and checks['all_formulas_pypdf'] and checks['code_spans_all_present']
        and checks['final_sentence_present'] and checks['anchors_in_md'] and checks['anchors_in_pdf']
        and checks['anchor_cases_verified_in_crosscheck'] and checks['crosscheck_ok'] and checks['crosscheck_header_sha256_match'])
    out = {'task': 'qnc3-spec21', 'md_sha256': sha(md_p), 'html_sha256': sha(html_p),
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