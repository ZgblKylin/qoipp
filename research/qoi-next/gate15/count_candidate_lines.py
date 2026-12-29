#!/usr/bin/env python3
"""Count reference/engineering header lines with the c99ref14 counting rule."""
import json, sys, importlib.util
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
G = ROOT / 'research/qoi-next/gate15'
spec = importlib.util.spec_from_file_location('c99ref14_count', ROOT / 'research/qoi-next/c99ref14/count_lines.py')
mod = importlib.util.module_from_spec(spec); spec.loader.exec_module(mod)

def main():
    info = json.load(open(G / 'results/build_info.json', encoding='utf-8'))
    out = {'schema': 'qoi-next-gate15-line-count-v1', 'rule': 'c99ref14/count_lines.py strip_comments + count non-blank non-comment physical lines', 'headers': {}}
    for role in ('reference', 'engineering'):
        c = info[role]
        p = ROOT / c['dir'] / 'qoi_next.h'
        lines, code = mod.count_file(str(p))
        out['headers'][role] = {'label': c['label'], 'path': str(p.relative_to(ROOT)).replace('\\', '/'), 'sha256': info[role]['sha256'], 'counted_lines': sum(code), 'physical_lines': len(lines), 'budget': 800 if role == 'reference' else None, 'within_budget': (sum(code) <= 800) if role == 'reference' else None}
        print(role, c['label'], 'counted', sum(code), 'physical', len(lines), 'budget', 800 if role == 'reference' else 'none')
    (G / 'results/line_count.json').write_text(json.dumps(out, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    return 0

if __name__ == '__main__':
    sys.exit(main())
