#!/usr/bin/env python3
"""Write a SHA-256 manifest for tracked RGBA11 deliverables and ignored binaries."""
import hashlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SRC = ROOT / 'research/qoi-next/rgba11'
RES = SRC / 'results'
OUT = ROOT / 'bin/qoi-next-research/build-rgba11'


def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()


def main():
    files = []
    for name in ('FORMAT.md', 'REPORT.md', 'PROGRESS.md', 'qn_rgba11.hpp', 'rgba11_tool.cpp',
                 'rgba11_test.cpp', 'summarize_rgba11.py', 'verify_actual.py', 'build.sh',
                 'run_all.sh', 'sha_manifest.py'):
        files.append(SRC / name)
    for name in sorted(p.name for p in RES.iterdir() if p.is_file() and p.name != 'artifact_sha256.txt'):
        files.append(RES / name)
    for p in (OUT / 'bin/rgba11_tool', OUT / 'bin/rgba11_test'):
        files.append(p)
    files.append(ROOT / 'bin/qoi-next-research/review-rate10/rate.csv')
    lines = []
    missing = []
    for p in files:
        if not p.exists():
            missing.append(str(p)); continue
        lines.append('%s  %s' % (sha(p), p.relative_to(ROOT).as_posix()))
    if missing:
        raise SystemExit('missing manifest files: %s' % missing)
    out = RES / 'artifact_sha256.txt'
    out.write_text('\n'.join(lines) + '\n', encoding='utf-8')
    print('wrote', out.relative_to(ROOT).as_posix(), 'files', len(lines))


if __name__ == '__main__':
    main()
