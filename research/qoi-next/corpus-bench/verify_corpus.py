#!/usr/bin/env python3
"""Verify that the round-3 corpus was rebuilt bit-identically and summarize its counts.

Checks: locked SHA-256 of manifest.json / dataset.tsv; 37 items; 22 opaque + 15 alpha;
126 raw files; every manifest file exists with matching size and SHA-256; dataset.tsv row count.
Writes only the requested JSON report (default under research/qoi-next/corpus-bench/results/).
"""
import argparse
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
EXPECT_MANIFEST = 'b562c0e517924d4a995de1765c54becbf3417657cdaf9a4f09d35671e09f1cff'
EXPECT_DATASET = '22169bd3a9e6845329d3d86ce92899a558a1cb6b3c054f026a80333a405e187f'


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--data', default=str(ROOT / 'bin/qoi-next-research/data/round3'))
    ap.add_argument('--out', default=str(ROOT / 'research/qoi-next/corpus-bench/results/corpus_rebuild_check.json'))
    args = ap.parse_args()
    data = Path(args.data)
    checks = []

    def check(name, cond, detail=None):
        checks.append({'name': name, 'ok': bool(cond), 'detail': detail})
        if not cond:
            print(f'[verify-corpus] FAIL {name}: {detail}')

    manifest_path = data / 'manifest.json'
    dataset_path = data / 'dataset.tsv'
    manifest_sha = sha256_file(manifest_path)
    dataset_sha = sha256_file(dataset_path)
    check('manifest_sha256 == locked', manifest_sha == EXPECT_MANIFEST, manifest_sha)
    check('dataset_tsv_sha256 == locked', dataset_sha == EXPECT_DATASET, dataset_sha)
    manifest = json.loads(manifest_path.read_text(encoding='utf-8'))
    items = manifest['items']
    opaque = [it for it in items if not it['has_alpha']]
    alpha = [it for it in items if it['has_alpha']]
    check('37 manifest items', len(items) == 37, len(items))
    check('22 opaque items', len(opaque) == 22, len(opaque))
    check('15 alpha items', len(alpha) == 15, len(alpha))
    pixels = sum(int(it['width']) * int(it['height']) for it in items)
    check('total pixels 160,719,944', pixels == 160719944, pixels)
    file_entries = [(it['name'], layout, f) for it in items for layout, f in it['files'].items()]
    raw_entries = [e for e in file_entries if e[2]['path'].endswith('.raw')]
    check('126 raw entries in manifest', len(raw_entries) == 126, len(raw_entries))
    actual_raw = sorted(data.glob('*/*.raw'))
    check('126 raw files on disk', len(actual_raw) == 126, len(actual_raw))
    check('raw bytes == 991,692,560', sum(f['bytes'] for _, _, f in raw_entries) == 991692560,
          sum(f['bytes'] for _, _, f in raw_entries))
    # Every raw file: existence, size, sha256.
    bad = []
    n_hashed = 0
    for name, layout, f in raw_entries:
        p = ROOT / f['path']
        if not p.is_file():
            bad.append({'path': f['path'], 'why': 'missing'})
            continue
        if p.stat().st_size != f['bytes']:
            bad.append({'path': f['path'], 'why': f'size {p.stat().st_size} != {f["bytes"]}'})
            continue
        digest = sha256_file(p)
        n_hashed += 1
        if digest != f['sha256']:
            bad.append({'path': f['path'], 'why': 'sha256 mismatch'})
    check('all 126 raw files sha256 match manifest', not bad and n_hashed == 126,
          {'hashed': n_hashed, 'bad': bad[:5]})
    # dataset.tsv: header + 89 rows = 37*(rgb24,i420) + 15*rgba32.
    dlines = dataset_path.read_text(encoding='utf-8').splitlines()
    data_rows = [ln for ln in dlines[1:] if ln.strip()]
    check('dataset.tsv 89 data rows', len(data_rows) == 89, len(data_rows))
    expected_rows = sum(2 + (1 if it['has_alpha'] else 0) for it in items)
    check('dataset.tsv row count == 37*2 + 15 rgba32', expected_rows == 89 and len(data_rows) == expected_rows, expected_rows)
    odd = [{'name': it['name'], 'width': it['width'], 'height': it['height']}
           for it in items if (it['width'] % 2) or (it['height'] % 2)]
    res = {
        'tool': 'verify_corpus.py',
        'data_dir': str(data),
        'manifest_sha256': manifest_sha,
        'dataset_tsv_sha256': dataset_sha,
        'items_total': len(items),
        'opaque': len(opaque),
        'alpha': len(alpha),
        'pixels': pixels,
        'raw_files': len(raw_entries),
        'raw_bytes': sum(f['bytes'] for _, _, f in raw_entries),
        'raw_files_sha256_verified': n_hashed,
        'dataset_rows': len(data_rows),
        'odd_width_or_height_items': odd,
        'alpha_items': [it['name'] for it in alpha],
        'checks': checks,
        'checks_total': len(checks),
        'failures': sum(0 if c['ok'] else 1 for c in checks),
        'all_ok': all(c['ok'] for c in checks),
    }
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(res, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(f'[verify-corpus] checks={res["checks_total"]} failures={res["failures"]} '
          f'manifest={manifest_sha[:12]} dataset={dataset_sha[:12]} items={len(items)} '
          f'opaque={len(opaque)} alpha={len(alpha)} raw={len(raw_entries)} bytes={res["raw_bytes"]}')
    return 0 if res['all_ok'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
