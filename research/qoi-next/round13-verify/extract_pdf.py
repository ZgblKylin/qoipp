import sys, json, hashlib
from pathlib import Path
from pypdf import PdfReader
p = Path(sys.argv[1])
r = PdfReader(str(p))
pages = []
for i, pg in enumerate(r.pages):
    box = pg.mediabox
    pages.append({'page': i+1, 'width_pt': float(box.width), 'height_pt': float(box.height), 'text': pg.extract_text() or ''})
out = {'file': str(p), 'sha256': hashlib.sha256(p.read_bytes()).hexdigest(), 'bytes': p.stat().st_size, 'pages': len(r.pages), 'page_data': pages}
outp = Path(sys.argv[2]); outp.write_text(json.dumps(out, ensure_ascii=False, indent=2), encoding='utf-8')
print('pages', len(r.pages))
for x in pages: print('page', x['page'], 'size', round(x['width_pt'],2), round(x['height_pt'],2), 'chars', len(x['text']))
