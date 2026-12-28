#!/usr/bin/env python3
"""Classify round13 alpha-varying candidates by semantic path heuristics; list unknowns for manual review."""
from __future__ import annotations
import json, re, sys
from collections import Counter, defaultdict
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
BUILD = ROOT / 'bin' / 'qoi-next-research' / 'build-round13-newdata'
cands = json.loads((BUILD/'inventory_candidates.json').read_text(encoding='utf-8'))['candidates']
def pn(p): return p.replace('\\','/')
# high-confidence non-eligible path regexes (UI/icon/doc/test-harness/etc.)
EX = [
 ('retroarch_ui', r'RetroArch-Win64/(?:assets|overlays|shaders)/'),
 ('qt_docs', r'(?:/Qt/(?:Docs|Examples|Tools)/|/Src/[^/]+/(?:doc|docs|examples|tests|test)/|/Src/qtdoc/|/site/docs/|/third_party/.*/docs/|/docs/)'),
 ('qt_qml_modules', r'/(?:qml|imports)/Qt[A-Za-z0-9]*/'),
 ('qt_webengine_resources', r'qtwebengine/.*/(?:resources|resources/default_100_percent|theme)/'),
 ('icons_resources', r'(?:/icons?/|/pixmaps/|/share/icons/|/mpl-data/images/|/rdoc/|/1panel/resource/|/resource/icon/|/images/icons/|/icon/)'),
 ('qt3d_pbr_opaque_or_render', r'/qt3d/(?:examples|tests)/.*(?:exampleresources|assets/textures|doc/images)'),
 ('matlab_html_docs', r'MATLAB/R2018b/(?:toolbox|examples)/.*(?:/html/|/doc/|/docs/|/help/|/resources/|/web/|/ui/|/app/)'),
 ('office_ui', r'Microsoft Office/'),
 ('app_ui_icons', r'(?:QtCreator|QtDesignStudio|Xpra/|FileZilla FTP Client/|Gpg4win/|NVIDIA GPU Computing Toolkit/|Microsoft Visual Studio/|Windows Kits/|Microsoft SDKs/|Edge/|Google/|CMake/|Git/|GitHub CLI/|Motrix/|KeePassXC/|Docker/|nodejs/|Firefox Nightly/|ScreenToGif/|Android/|QHYCCD/|Rime/|bilibili/|biliup-app/|7-Zip/|PuTTY/|qBittorrent/|Synergy/|Everything/|dotnet/|Java/|LLVM/|Cppcheck/|bottom/|Typora/|Zed/|Clash for Windows/|ILSpy/|imFile/|Ollama/|WingetUI/|antigravity/|ai.opencode.desktop/|win32com/|networkx/|matplotlib/mpl-data/images/|tcl/|tk8|tix8|user_party)'),
 ('wsl_icons', r'(?:/usr/lib/qt6/qml/|/usr/lib/ruby/gems/|/usr/share/|/opt/1panel/)'),
 ('appdata_python', r'(?:uv/python/|uv/cache/|Programs/Python/)'),
 ('public_repo_docs', r'E:/Git/(?:DeepSearch|Pelican|iperf)/'),
]
rx = [(n, re.compile(r, re.I)) for n, r in EX]
left = []
by_pool = Counter(); by_reason = Counter()
for c in cands:
    p = pn(c['path'])
    reason = None
    for n, r in rx:
        if r.search(p):
            reason = n; break
    if reason:
        by_reason[reason] += 1; by_pool[(c['pool'], reason)] += 1
    else:
        left.append(c)
print('total', len(cands), 'classified', len(cands)-len(left), 'left', len(left))
for (pool, reason), n in sorted(by_pool.items(), key=lambda kv: -kv[1]):
    print(f'{n:6d} {pool:26s} {reason}')
print('=== LEFT by pool')
lp = Counter(c['pool'] for c in left)
print(dict(lp))
# group leftovers by dir
dirs = Counter()
for c in left:
    p = pn(c['path']); dirs['/'.join(p.split('/')[:-1])] += 1
print('=== left dirs top 60')
for d, n in dirs.most_common(60): print(f'{n:5d} {d}')
print('=== left keyword/large list (pixels>=200000 or keyword)')
KW = re.compile(r'(bear|tiger|robot|nima|character|mascot|portrait|photo|flower|leaf|rose|duck|bird|tree|wood|fabric|cloth|paper|stone|rock|grass|land|sky|cloud|earth|planet|saturn|mars|moon|nasa|texture|material|face|person|girl|boy|woman|man|child|baby|animal|dog|cat|dragon|hero|illustration|artwork)', re.I)
for c in sorted(left, key=lambda x: -(x['w']*x['h'])):
    p = pn(c['path'])
    if c['w']*c['h'] >= 200000 or KW.search(p):
        print(f"{c['pool']} {c['w']}x{c['h']} {c['bytes']}B {p}")
(BUILD/'classify_left.json').write_text(json.dumps({'left': left}, ensure_ascii=False), encoding='utf-8')
print('=== end')
