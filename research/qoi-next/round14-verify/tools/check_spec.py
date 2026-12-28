#!/usr/bin/env python3
# Independent spec/PDF verification for round14.
import hashlib, json, re, sys, zlib
from pathlib import Path
import pypdf, fitz

ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 else Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
V = ROOT / 'research/qoi-next/round14-verify'
SPEC = ROOT / 'research/qoi-next/qnc2-spec14'
OUT = ROOT / 'bin/qoi-next-research/build-verify14/render'
OUT.mkdir(parents=True, exist_ok=True)

def sha(p): return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def nows(s): return re.sub(r'\s+', '', s)

res = {'hashes': {}, 'checks': {}, 'renders': []}
c = res['checks']
files = ['QNC2-spec.md', 'QNC2-spec.print.html', 'QNC2-spec.pdf', 'BUILD_INFO.json', 'validation.json', 'examples.json', 'crosscheck_results.json', 'build_print.py', 'check_examples.py', 'crosscheck_ref.py', 'validate_pdf.py']
for f in files: res['hashes'][f] = {'bytes': (SPEC / f).stat().st_size, 'sha256': sha(SPEC / f)}
for f in ['qoi_next.h', 'qnref.c', 'count_lines.py', 'run_all.sh', 'PROVENANCE.json']:
    p = ROOT / 'research/qoi-next/c99ref14' / f
    res['hashes']['c99ref14/' + f] = {'bytes': p.stat().st_size, 'sha256': sha(p)}
md_bytes = (SPEC / 'QNC2-spec.md').read_bytes()
pdf_bytes = (SPEC / 'QNC2-spec.pdf').read_bytes()
build_info = json.loads((SPEC / 'BUILD_INFO.json').read_text(encoding='utf-8'))
c['build_info_hashes'] = (build_info['md_sha256'] == res['hashes']['QNC2-spec.md']['sha256'] and
    build_info['html_sha256'] == res['hashes']['QNC2-spec.print.html']['sha256'] and
    build_info['pdf_sha256'] == res['hashes']['QNC2-spec.pdf']['sha256'] and
    build_info['pdf_bytes'] == res['hashes']['QNC2-spec.pdf']['bytes'])
c['build_info_has_byte_counts'] = (build_info.get('markdown_bytes') == res['hashes']['QNC2-spec.md']['bytes'] and
    build_info.get('pdf_bytes') == res['hashes']['QNC2-spec.pdf']['bytes'] and
    build_info.get('pdf_pages') == 2)
res['observed'] = {'md_bytes': res['hashes']['QNC2-spec.md']['bytes'], 'html_bytes': res['hashes']['QNC2-spec.print.html']['bytes'],
                   'pdf_bytes': res['hashes']['QNC2-spec.pdf']['bytes']}

rdr = pypdf.PdfReader(str(SPEC / 'QNC2-spec.pdf'))
doc = fitz.open(str(SPEC / 'QNC2-spec.pdf'))
raw_count = [int(x) for x in re.findall(rb'/Count\s+(\d+)', pdf_bytes)]
c['pypdf_pages'] = len(rdr.pages); c['mupdf_pages'] = doc.page_count; c['raw_count'] = raw_count
c['pages_all_two'] = len(rdr.pages) == 2 and doc.page_count == 2 and all(x == 2 for x in raw_count)
sizes = []
for i, page in enumerate(rdr.pages):
    box = page.mediabox; sizes.append({'page': i + 1, 'w': float(box.width), 'h': float(box.height)})
res['sizes_pypdf'] = sizes; res['sizes_mupdf'] = [{'page': i + 1, 'w': doc[i].rect.width, 'h': doc[i].rect.height} for i in range(doc.page_count)]
c['a4'] = all(590 <= s['w'] <= 600 and 838 <= s['h'] <= 846 for s in sizes)

mupdf_pages = [p.get_text('text') for p in doc]
pypdf_pages = [p.extract_text() or '' for p in rdr.pages]
pdf_text_mu = '\n'.join(mupdf_pages); pdf_text_pp = '\n'.join(pypdf_pages)
norm_mu = nows(pdf_text_mu); norm_pp = nows(pdf_text_pp)
res['page_char_counts_mupdf'] = [len(x) for x in mupdf_pages]
res['page_char_counts_pypdf'] = [len(x) for x in pypdf_pages]

md = md_bytes.decode('utf-8')
spans = [s.replace('\\|', '|') for s in re.findall(r'`([^`\n]+)`', md)]
missing_mu = [s for s in spans if nows(s) not in norm_mu]
missing_pp = [s for s in spans if nows(s) not in norm_pp]
res['code_spans'] = {'total': len(spans), 'missing_mupdf': missing_mu[:20], 'missing_pypdf': missing_pp[:20], 'all_mupdf': not missing_mu, 'all_pypdf': not missing_pp}
validation = json.loads((SPEC / 'validation.json').read_text(encoding='utf-8'))
c['code_spans_count_matches_validation'] = validation['checks']['code_spans_total'] == len(spans)
c['code_spans_all_mupdf'] = not missing_mu; c['code_spans_all_pypdf'] = not missing_pp

keys = ['u=(q<<k)|low', 'u>255', 'slot=(b0&31)|(hi<<5)', 'v=(color[slot].RGB,A)', 'idx=(b0&15)|(hi<<4)', 'idx==bucket(v)', 'all_up', 'COPY_UP', 'cw=ceil(W/sx)', '2WH+2cwH', 'WH+2cwH', '799计行', 'L+P+4', 'flags7', '0x41', '0x55', '0x81', '0x95', 'ERR_PADDING', 'ERR_CRC', 'ERR_TRAILING', 'ERR_FLAGS']
res['keys'] = {k: {'mupdf': nows(k) in norm_mu, 'pypdf': nows(k) in norm_pp} for k in keys}
c['all_keys_mupdf'] = all(v['mupdf'] for v in res['keys'].values())
c['all_keys_pypdf'] = all(v['pypdf'] for v in res['keys'].values())

last_sentence = '解码器只执行上述语法与结构检查。'
c['last_sentence_present'] = nows(last_sentence) in norm_mu and nows(last_sentence) in norm_pp
c['last_sentence_on_page2'] = nows(last_sentence) in nows(mupdf_pages[-1])
res['last_page_tail'] = mupdf_pages[-1][-200:]
c['no_replacement_char'] = ('\ufffd' not in pdf_text_mu) and ('\ufffd' not in pdf_text_pp)

ex = json.loads((SPEC / 'examples.json').read_text(encoding='utf-8'))['examples']
ex_by_name = {e['name']: e for e in ex}
table_rows = []
for line in md.splitlines():
    if line.startswith('|') and '`' in line:
        cells = [c.strip() for c in line.strip('|').split('|')]
        if len(cells) >= 6 and re.match(r'^`?[0-9A-Fa-f ]+`?$', cells[5]):
            table_rows.append({'name': cells[0], 'json': ex_by_name.get(cells[0]), 'hex_md': re.sub(r'[^0-9A-Fa-f]', '', cells[5]).upper()})
res['md_example_rows'] = []
for row in table_rows:
    e = row['json']
    hx = re.sub(r'[^0-9A-Fa-f]', '', e['hex']).upper() if e else ''
    res['md_example_rows'].append({'name': row['name'], 'json_found': bool(e), 'bytes_md': len(row['hex_md']) // 2,
        'bytes_json': len(hx) // 2, 'equal': (hx == row['hex_md']),
        'in_mupdf': nows(row['hex_md']).upper() in nows(pdf_text_mu).upper(),
        'in_pypdf': nows(row['hex_md']).upper() in nows(pdf_text_pp).upper()})
c['md_example_rows_11'] = (len(table_rows) == 11 and
    all(x['json_found'] and x['equal'] and x['in_mupdf'] and x['in_pypdf'] for x in res['md_example_rows']))
c['examples_json_15'] = len(ex) == 15
c['extra_4_examples_only_in_json'] = sorted(set(ex_by_name) - {r['name'] for r in table_rows}) == sorted(['RGBA32_1x1_literal_0xFF', 'RGBA32_3x1_REF17_REF17_INDEX2', 'YUVA420P_16x1_gap8_CONST', 'YUVA420P_15x1_shorttail_gap8'])

# section headings present
heads = [re.sub(r'`', '', l.strip('# ').strip()) for l in md.splitlines() if l.startswith('#')]
res['headings'] = {h: {'mupdf': nows(h) in norm_mu, 'pypdf': nows(h) in norm_pp} for h in heads}
c['all_headings_mupdf'] = all(v['mupdf'] for v in res['headings'].values())
c['all_headings_pypdf'] = all(v['pypdf'] for v in res['headings'].values())

# block bounds sanity: all extracted blocks inside page rect (with small tolerance)
bounds_ok = True; min_bottom_margin = 9999.0; max_text_y = 0.0
for i, page in enumerate(doc):
    for b in page.get_text('blocks'):
        x0, y0, x1, y1 = b[:4]
        if x0 < -0.5 or y0 < -0.5 or x1 > page.rect.width + 0.5 or y1 > page.rect.height + 0.5: bounds_ok = False
        max_text_y = max(max_text_y, y1)
        min_bottom_margin = min(min_bottom_margin, page.rect.height - y1)
c['all_blocks_inside_page'] = bounds_ok
res['max_text_y'] = max_text_y; res['min_bottom_margin_pt'] = min_bottom_margin

for i, page in enumerate(doc):
    pix = page.get_pixmap(dpi=150, alpha=False)
    png = OUT / ('verify_page%d.png' % (i + 1))
    pix.save(str(png))
    res['renders'].append({'page': i + 1, 'width': pix.width, 'height': pix.height, 'bytes': png.stat().st_size, 'sha256': sha(png)})
c['renders_1240x1754'] = all(r['width'] == 1240 and r['height'] == 1754 for r in res['renders'])

# editorial counts: detect alpha-YUV count wording
res['alpha_yuv_mentions'] = [m.start() for m in re.finditer('四个 alpha YUV profile', md)]
c['wording_four_alpha_yuv_present'] = bool(res['alpha_yuv_mentions'])

# Cross references: every section mention must resolve to a heading number.
head_nums = set()
for l in md.splitlines():
    if l.startswith('#'):
        m = re.match(r'^#+\s*(\d+(?:\.\d+)?)(?:\.|\s)', l.strip())
        if m: head_nums.add(m.group(1))
refs = sorted(set(re.findall(r'§(\d+(?:\.\d+)?)', md)), key=lambda s: (len(s), s))
res['section_refs'] = {'headings': sorted(head_nums), 'refs': refs, 'missing': [r for r in refs if r not in head_nums]}
c['section_refs_resolve'] = not res['section_refs']['missing']

# §1 profile table must have exactly the eight formal flags.
prof_rows = []
in_sec1 = False
for line in md.splitlines():
    if line.startswith('## 1.'): in_sec1 = True; continue
    if in_sec1 and line.startswith('## '): break
    if not in_sec1: continue
    m = re.match(r'^\|\s*`?(0x[0-9A-Fa-f]{2})`?\s*\|', line)
    if m: prof_rows.append(m.group(1).upper())
res['profile_table_flags'] = prof_rows
c['profile_table_8'] = sorted(prof_rows) == sorted(['0X00','0X24','0X01','0X15','0X41','0X55','0X81','0X95'])

# Alpha payload status wording (must not imply frozen product alpha payload).
res['alpha_status_snippets'] = [s for s in re.findall(r'[^。\n]*Alpha[^。\n]*[。\n]?', md) if '冻结' in s or 'formal' in s.lower()]
c['alpha_unfrozen_wording'] = any(('未冻结' in s or '尚未' in s) for s in res['alpha_status_snippets'])

res['proof_font_sizes'] = []
try:
    for i, page in enumerate(doc):
        dd = page.get_text('dict')
        sizes = {}
        for bl in dd['blocks']:
            for ln in bl.get('lines', []):
                for sp in ln.get('spans', []):
                    k = round(sp['size'], 2); sizes[k] = sizes.get(k, 0) + len(sp['text'])
        res['proof_font_sizes'].append({'page': i + 1, 'sizes': sorted(sizes.items(), key=lambda kv: -kv[1])[:8]})
except Exception as exn: res['font_error'] = repr(exn)

res['passed'] = all(v for k, v in c.items() if isinstance(v, bool))
(V / 'results/spec_validation.json').write_text(json.dumps(res, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
print(json.dumps(res, ensure_ascii=False, indent=2))
