#!/usr/bin/env python3
import sys, hashlib
try:
    import pypdf; print('pypdf file', pypdf.__file__)
except Exception as e: print('pypdf import fail', e); sys.exit(2)
p = 'research/qoi-next/qnc3-spec16/QNC3-spec.pdf'
r = pypdf.PdfReader(p)
print('pdf bytes', __import__('os').path.getsize(p), 'sha256', hashlib.sha256(open(p,'rb').read()).hexdigest())
print('pages', len(r.pages))
for i, pg in enumerate(r.pages):
    t = pg.extract_text() or ''
    print('page', i+1, 'chars', len(t), 'size', pg.mediabox)
    for needle in ['QNC3','hflags=0','SPARSE1','SPARSE2','ESCAPE2','CONST','am=3','0x3C','B2R','FC/FD','ERR_GRAMMAR','A 子头','ngy','cachenote','724']:
        if needle not in t: print('  missing on page', i+1, ':', needle)
open('/tmp/qnc3_spec_pdf_text.txt','w').write('\n'.join((pg.extract_text() or '') for pg in r.pages))
print('text extracted to /tmp/qnc3_spec_pdf_text.txt')