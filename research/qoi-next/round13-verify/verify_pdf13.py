import hashlib, json, re, sys
from pathlib import Path
from pypdf import PdfReader
ROOT=Path.cwd(); D=ROOT/'research/qoi-next/qnc2-spec12'
OUT=ROOT/'bin/qoi-next-research/round13-verify/spec13'; OUT.mkdir(parents=True,exist_ok=True)
pdf=D/'QNC2-spec.pdf'; md=D/'QNC2-spec.md'; html=D/'QNC2-spec.print.html'; bi=D/'BUILD_INFO.json'
sha=lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
r=PdfReader(str(pdf)); texts=[p.extract_text() or '' for p in r.pages]
full='\n'.join(texts)
norm=lambda s: re.sub(r'\s+','',s)
nf=norm(full); mdtext=md.read_text(encoding='utf-8'); htext=html.read_text(encoding='utf-8')
checks={}
req={
 'rice_formula': r'u=\(q<<k\)\|low',
 'rice_bound': r'u>255',
 'rice_err_bits': r'ERR_BITS',
 'ref17_slot': r'slot=\(b0&31\)\|\(hi<<5\)',
 'ref17_value': r'v=\(color\[slot\]\.RGB,A\)',
 'index2_idx': r'idx=\(b0&15\)\|\(hi<<4\)',
 'index2_bucket_check': r'idx==bucket\(v\)',
 'index2_bucket_def': r'bucket\(v\)=\(\(uint32_t\)\(v\*2654435761u\)\)>>24',
 'header_L': r'头长L=5\+len\(LEBW\)\+len\(LEBH\)',
 'header_order': r'ULEB128W\|ULEB128H',
 'run_left': r'组末照常更新left',
 'row_limit': r'49152',
 'copy_up': r'COPY_UP',
 'index2_unwritten': r'bucket\(0\)=0≠idx',
 'two_pages': None,
}
for k,pat in req.items():
    if k=='two_pages': checks[k]=len(r.pages)==2; continue
    checks[k]=bool(re.search(pat,nf))
mb=bi.exists() and json.loads(bi.read_text(encoding='utf-8'))
checks['build_info_sha_pdf']= bool(mb and mb.get('pdf_sha256')==sha(pdf))
checks['build_info_sha_md']= bool(mb and mb.get('md_sha256')==sha(md))
checks['build_info_sha_html']= bool(mb and mb.get('html_sha256')==sha(html))
checks['build_info_pages']= bool(mb and int(mb.get('pdf_pages'))==len(r.pages))
checks['a4_pages']= all(abs(float(p.mediabox.width)-595.28)<1.5 and abs(float(p.mediabox.height)-841.89)<1.5 for p in r.pages)
checks['html_rice']= ('u=(q&lt;&lt;k)|low' in htext) or ('u=(q&lt;&lt;k)' in htext)
checks['html_ref17']= 'slot=(b0&amp;31)|(hi&lt;&lt;5)' in htext
checks['html_index2']= 'idx=(b0&amp;15)|(hi&lt;&lt;4)' in htext
checks['pdf_no_replacement_char']= '\ufffd' not in full
# headings from markdown
heads=[re.sub(r'^#+\s*','',l).strip().replace('`','') for l in mdtext.splitlines() if l.startswith('#')]
missing_heads=[h for h in heads if norm(h.split('（')[0]) not in nf]
checks['headings_present']= len(missing_heads)==0
# inline code spans from single non-fence markdown lines (>=6 chars) should survive into PDF text
spans=set()
fence=False
for line in mdtext.splitlines():
    if line.strip().startswith('```'): fence=not fence; continue
    if fence: continue
    parts=line.split('`')
    for i in range(1,len(parts),2):
        s=parts[i].strip()
        if len(s)>=6 and not s.startswith('http') and '\n' not in s: spans.add(s)
missing_spans=[]
for s in sorted(spans):
    if norm(s).replace('\\|','|') not in nf: missing_spans.append(s)
checks['inline_code_spans_total']=len(spans)
checks['inline_code_spans_present']= len(missing_spans)==0
# fonts embedded/listed
fonts=set()
for p in r.pages:
    res=p.get('/Resources') or {}
    fo=res.get('/Font') or {}
    for _,ref in fo.items():
        o=ref.get_object(); fonts.add(str(o.get('/BaseFont')))
checks['fonts_listed']= sorted(fonts)
out={'pdf_sha256':sha(pdf),'md_sha256':sha(md),'html_sha256':sha(html),'bytes':pdf.stat().st_size,
 'pages':len(r.pages),'page_sizes':[[float(p.mediabox.width),float(p.mediabox.height)] for p in r.pages],
 'text_chars':[len(t) for t in texts],'checks':checks,'missing_headings':missing_heads,'missing_code_spans':missing_spans}
(OUT/'pdf_checks.json').write_text(json.dumps(out,ensure_ascii=False,indent=2),encoding='utf-8')
print(json.dumps(out,ensure_ascii=False,indent=2))
