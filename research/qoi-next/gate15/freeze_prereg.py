#!/usr/bin/env python3
"""Freeze the gate15 pre-registration (before any new timing).

Reads only pre-existing manifests/metadata; writes PREREGISTRATION.json and
results/prereg_stats.json. No timing, no candidate code is read here.
"""
import csv, hashlib, json, os, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
G = ROOT / 'research/qoi-next/gate15'
P14 = ROOT / 'research/qoi-next/perf14'
RES = G / 'results'
RES.mkdir(parents=True, exist_ok=True)

LAYOUTS = [
    ('rgb24', 'rgb_full59.tsv', 'rgb', 'qoi_c', 'third_party/qoi.h C (QOI RGB, channels=3)', (lambda w, h: 3 * w * h)),
    ('rgba32', 'rgba_full148.tsv', 'rgba', 'qoi_c', 'third_party/qoi.h C (QOI RGBA, channels=4)', (lambda w, h: 4 * w * h)),
    ('i420', 'i420_full320.tsv', 'i420', 'qoy_e2e', 'third_party/qoy.h C, channels=3, planar<->native 2x2 conversion inside timed call (e2e)', (lambda w, h: w * h + 2 * ((w + 1) // 2) * ((h + 1) // 2))),
    ('yuva420p', 'yuva_full119.tsv', 'yuva', 'qoy_e2e', 'third_party/qoy.h C, channels=4, planar<->native 2x2 conversion inside timed call (e2e)', (lambda w, h: 2 * w * h + 2 * ((w + 1) // 2) * ((h + 1) // 2))),
]

# Fixed source-category -> gate content category map. Declared before timing.
CAT_MAP = {
    'photo': 'photo', 'game': 'game', 'ui_screen': 'ui_screen', 'screen': 'ui_screen',
    'window': 'window', 'auto': 'auto', 'ui_control': 'ui_control', 'video': 'video',
    'qt_leaf_photo_cutouts': 'photo_cutout', 'qt_photographic_object_cutouts': 'photo_cutout',
    'qt3d_solarsystemscope_texture_maps': 'texture_material', 'qt3d_nasa_uranus_ring': 'texture_material',
    'new_char_expressions': 'character_art', 'new_char_card': 'character_art',
    'new_reaction_small': 'reaction_small',
    'new_sysui_fresh': 'ui_system', 'new_ui_logo': 'ui_system', 'ui_card_alpha': 'ui_system',
    'ui_icon_line': 'icon_illustration', 'ui_icon_ribbon': 'icon_illustration',
    'ui_icon_color': 'icon_illustration', 'ui_icon_sparse': 'icon_illustration',
    'illustration_alpha': 'icon_illustration',
    'c256': 'software_ui_graphics', 'thousands': 'software_ui_graphics',
    'lt64': 'software_ui_graphics', 'continuous': 'software_ui_graphics',
    'r9_alpha': 'r9_alpha_holdout',
    'antialias_text_transparent': 'synthetic_fixtures', 'alpha_ramp': 'synthetic_fixtures',
    'alpha_radial': 'synthetic_fixtures', 'flat_color_sprites': 'synthetic_fixtures',
    'antialiased_icon': 'synthetic_fixtures', 'flat_transparent': 'synthetic_fixtures',
    'flat_semitransparent': 'synthetic_fixtures', 'round8_alpha': 'UNUSED',
}
CAT_ORDER = {
    'rgb24': ['photo', 'game', 'ui_screen', 'window'],
    'i420': ['photo', 'auto', 'game', 'ui_screen', 'ui_control', 'video', 'window'],
    'rgba32': ['photo_cutout', 'texture_material', 'character_art', 'reaction_small', 'ui_system',
               'icon_illustration', 'software_ui_graphics', 'window_screenshot', 'game_screenshot',
               'r9_alpha_holdout', 'synthetic_fixtures'],
    'yuva420p': ['character_art', 'reaction_small', 'ui_system', 'icon_illustration', 'window_screenshot',
                 'game_screenshot', 'r9_alpha_holdout', 'synthetic_fixtures'],
}

def sha256_file(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()

def read_tsv(p):
    with open(p, encoding='utf-8', newline='') as f:
        return list(csv.DictReader(f, delimiter='\t'))

def gate_category(layout, row):
    c = row['category']
    i = row['id']
    if c == 'round8_alpha':
        if i == 'r8win00': return 'window_screenshot'
        if i in ('r8game09', 'r8game11'): return 'game_screenshot'
        raise SystemExit('unmapped round8_alpha id ' + i)
    if c not in CAT_MAP or CAT_MAP[c] == 'UNUSED':
        raise SystemExit('unmapped category ' + c + ' layout ' + layout + ' id ' + i)
    return CAT_MAP[c]

def main():
    out = {
        'schema': 'qoi-next-gate15-preregistration-v1',
        'round': 15,
        'frozen_by': 'gate15',
        'frozen_before_new_measurement': True,
        'note': 'Frozen before any gate15 timing. Category membership is fixed by item id in this file. Do not edit after measurement; any change requires a new preregistration and re-measurement.',
    }
    layouts = {}
    category_stats = {}
    for layout, manifest, fmt, upstream, upstream_desc, rawfn in LAYOUTS:
        rows = read_tsv(P14 / 'manifests' / manifest)
        total = sum(int(r['raw_bytes']) for r in rows)
        cats = {}
        for r in rows:
            gc = gate_category(layout, r)
            cats.setdefault(gc, []).append(r)
        expected = CAT_ORDER[layout]
        if sorted(cats) != sorted(expected):
            raise SystemExit(f'category set mismatch {layout}: {sorted(cats)} vs {sorted(expected)}')
        cat_out = {}
        for c in expected:
            items = cats[c]
            raw = sum(int(r['raw_bytes']) for r in items)
            cat_out[c] = {
                'count': len(items),
                'raw_bytes': raw,
                'raw_share_pct': round(100.0 * raw / total, 4),
                'items': [r['id'] for r in items],
            }
        for c, v in cat_out.items():
            if v['count'] == 0: raise SystemExit('empty category ' + c)
        # every full-set item appears exactly once
        all_ids = [i for c in expected for i in cat_out[c]['items']]
        if len(all_ids) != len(set(all_ids)) or set(all_ids) != {r['id'] for r in rows}:
            raise SystemExit('category partition mismatch ' + layout)
        if sum(v['raw_bytes'] for v in cat_out.values()) != total:
            raise SystemExit('category raw bytes mismatch ' + layout)
        layouts[layout] = {
            'format': fmt,
            'full_manifest': f'research/qoi-next/perf14/manifests/{manifest}',
            'full_manifest_sha256': sha256_file(P14 / 'manifests' / manifest),
            'items': len(rows),
            'raw_bytes': total,
            'upstream_label': upstream,
            'upstream_impl': upstream_desc,
            'raw_formula': {
                'rgb24': '3*W*H', 'rgba32': '4*W*H',
                'i420': 'W*H + 2*ceil(W/2)*ceil(H/2)',
                'yuva420p': '2*W*H + 2*ceil(W/2)*ceil(H/2)',
            }[layout],
            'categories': cat_out,
            'category_count': len(expected),
            'category_order': expected,
        }
        category_stats[layout] = cat_out
        print(f'=== {layout}: {len(rows)} items raw={total} categories={len(expected)}')
        for c in expected:
            v = cat_out[c]
            print(f'  {c:24s} n={v["count"]:3d} raw={v["raw_bytes"]:12d} share={v["raw_share_pct"]:6.2f}%')
    out['layouts'] = layouts

    # Fixed holdout blocks (not merged into primary full-set totals).
    holdouts = {}
    # newdata14 (r14n00..r14n07): recorded sizes/SHAs from round14-newdata.
    nd = list(csv.DictReader(open(ROOT / 'research/qoi-next/round14-newdata/results/r14n_items.csv', encoding='utf-8')))
    nd_raw = {
        'rgba32': sum(int(r['rgba32_bytes']) for r in nd),
        'yuva420p': sum(int(r['yuva420p_bytes']) for r in nd),
    }
    holdouts['newdata14_rgba'] = {
        'layout': 'rgba32', 'format': 'rgba', 'upstream_label': 'qoi_c',
        'category': 'natural_cutout_holdout',
        'items': [r['id'] for r in nd], 'count': len(nd), 'raw_bytes': nd_raw['rgba32'],
        'recorded_raw_sha256': {r['id']: r['rgba32_sha256'] for r in nd},
        'raw_generation': 'regenerated deterministically from ignored round14 source PNGs by make_newdata14_raw.py; SHA checked against r14n_items.csv',
    }
    holdouts['newdata14_yuva'] = {
        'layout': 'yuva420p', 'format': 'yuva', 'upstream_label': 'qoy_e2e',
        'category': 'natural_cutout_holdout',
        'items': [r['id'] for r in nd], 'count': len(nd), 'raw_bytes': nd_raw['yuva420p'],
        'recorded_raw_sha256': {r['id']: r['yuva420p_sha256'] for r in nd},
        'raw_generation': 'regenerated deterministically from ignored round14 source PNGs by make_newdata14_raw.py; SHA checked against r14n_items.csv',
    }
    for layout, fmt in [('rgba32', 'rgba'), ('i420', 'i420'), ('yuva420p', 'yuva')]:
        rows = read_tsv(P14 / 'manifests' / f'bear_{fmt}.tsv')
        holdouts[f'bear_{fmt}'] = {
            'layout': layout, 'format': fmt,
            'upstream_label': 'qoi_c' if fmt == 'rgba' else 'qoy_e2e',
            'category': 'character_sheet_holdout',
            'items': [r['id'] for r in rows], 'count': len(rows),
            'raw_bytes': sum(int(r['raw_bytes']) for r in rows),
            'recorded_raw_sha256': {r['id']: r['raw_sha256'] for r in rows},
        }
    out['holdouts'] = holdouts
    print('=== holdouts')
    for k, v in holdouts.items():
        print(f'  {k:18s} n={v["count"]} raw={v["raw_bytes"]}')

    out['gate'] = {
        'applies_to': ['formal_reference_candidate', 'engineering_candidate'],
        'criteria': {
            'overall_throughput': 'For each layout and each of encode/decode: candidate/upstream paired throughput ratio median > 1.0 (strictly faster than upstream).',
            'category_throughput': 'For each layout, each fixed content category and each of encode/decode: paired throughput ratio median >= 0.95 (equivalent time ratio <= 1/0.95 = 1.0526315789...).',
            'holdout_throughput': 'Same >= 0.95 rule for each fixed holdout block, reported separately from primary full sets; failure blocks acceptance.',
            'stream_size': 'For every complete stream of every item (primary full sets and holdouts): candidate stream bytes strictly less than upstream stream bytes (QOI C for RGB24/RGBA32; QOY3 e2e for I420; QOY4 e2e for YUVA420P). Equality or larger is a failure.',
            'alpha': 'For every RGBA32/YUVA420P item (including holdouts): decoded raw must equal input raw byte-for-byte (round-trip), so alpha stays full-resolution W*H and hidden color (RGB at A==0 for RGBA; Y/U/V at A==0 for YUVA) is unchanged; full-res alpha flags 0x24/0x15 required for the measured candidates; hidden-pixel counts recorded.',
            'reference_budget': 'Formal C99 reference header counted lines <= 800 using the c99ref14 counting rule (non-blank, non-comment physical lines); engineering header is not subject to the 800-line budget.',
            'lz4': 'LZ4 Fast is recorded independently in the same run when available; it is NOT part of pass/fail.',
        },
        'verdict_rule': 'PASS only if every criterion above holds for every candidate (formal reference and engineering) and every layout; otherwise FAIL. Any unmeasured required cell makes the verdict INCOMPLETE, not PASS.',
    }
    out['candidates'] = {
        'formal_reference': {
            'label_rule': 'ref15 if research/qoi-next/c99ref15/qoi_next.h exists, else ref14 (c99ref14 fallback, explicitly labelled).',
            'paths': ['research/qoi-next/c99ref15/qoi_next.h', 'research/qoi-next/c99ref14/qoi_next.h (fallback only)'],
            'line_budget': 800,
        },
        'engineering': {
            'label': 'eng15',
            'path': 'research/qoi-next/eng15/qoi_next.h',
            'line_budget': None,
            'note': 'engineering optimizations (lookup tables, unrolled Rice, wide reads, pruning, workspaces) are allowed; output bytes must still satisfy the per-stream size rule.',
        },
        'upstream': {
            'qoi_c': 'third_party/qoi.h C, public API; channels=3 for RGB24, 4 for RGBA32.',
            'qoy_e2e': 'third_party/qoy.h C, channels=3 for I420 and 4 for YUVA420P; planar<->native 2x2 block conversion is inside the timed call and stream conversion; QOY3/QOY4 chosen by layout.',
        },
        'lz4_fast': 'system liblz4 1.11.1 raw block acceleration=1; independent record only, not pass/fail.',
        'reporting': 'Reference and engineering are always reported as separate rows; never substitute one for the other. c99ref14 full-set numbers may be cited as historical baseline only.',
    }
    out['statistics'] = {
        'throughput': 'MB/s = raw_bytes * passes / elapsed_ns * 1000 (decimal MB, perf14 driver definition). Pairing is within the same suite, same round, same operation: R = MB/s(candidate)/MB/s(upstream).',
        'point_estimate': 'median of per-round paired ratios R (and median of per-round time ratios 1/R). Also report median MB/s for each label.',
        'ci': '95% percentile bootstrap CI of the median paired ratio: 10000 resamples with replacement of the n per-round ratios, fixed seed 20261515 (gate15). p10/p90 and A-faster/B-faster round counts also reported.',
        'rounds': 'Initial n=3 per job (perf14 full-set precedent). If a gate cell point estimate is on the pass side but its 95% CI includes the threshold (1.0 for overall, 0.95 for category/holdout), rerun the affected suite with +5 samples in a separate quiet window and combine all rounds (maximum 13 rounds). If the combined CI still includes the threshold, the cell is NOT certified (FAIL). If the point estimate is already on the fail side, the cell is FAIL and no rerun is used to hide it. No samples are dropped.',
        'strictness': 'overall requires R median > 1.0 and CI lower bound > 1.0; category/holdout requires R median >= 0.95 and CI lower bound >= 0.95. Time equivalent: overall candidate time < upstream time; category time <= upstream time / 0.95.',
        'all_samples_kept': True,
    }
    out['measurement'] = {
        'driver': 'research/qoi-next/perf14/perf_driver.cpp (read-only reuse; SHA recorded at build), g++ -O2 -std=c++14, single-threaded, sched_setaffinity CPU6.',
        'plugins': 'research/qoi-next/perf14/plugins/{perf_qn_plugin.c,perf_qoi_plugin.c,perf_qoy_plugin.c,perf_lz4_plugin.c}; built into ignored bin/qoi-next-research/build-gate15/plugins with gcc -O2 -std=c99; no -march=native, no SIMD flags.',
        'api_mode': 'public whole-image API only (per-call output allocation), so reference, engineering and upstream are measured with the same public-call convention; prealloc/into results are not part of the gate.',
        'suites': 'overall (4 full sets) + fixed category suites (30) + holdout suites (5: newdata14 RGBA/YUVA, BearSheet RGBA/I420/YUVA). All suites include reference, engineering and the layout-matched upstream in the SAME driver invocation and SAME round; LZ4 is additionally included in the 4 overall suites only.',
        'samples_and_duration': 'Overall suites: target_ms=1 (at least one complete pass per sample), warmup_ms=0 (one warmup pass per job), n=3. Category/holdout suites: target_ms=100, warmup_ms=100, n=3. Seeds fixed per suite, recorded before run. Rerun rule adds +5 samples if a CI crosses a threshold.',
        'quiet_window': 'Final timing runs only after lead confirms a quiet window and gives GO. check_quiet snapshots before and after each window; no other CPU-heavy workflow may run on CPU6 concurrently. No frequency locking available; environment recorded.',
        'raw_io': 'raw files are read from ignored data/build directories; raw size and SHA-256 audited before timing; manifests include size+sha256.',
        'windows_fallback': 'If the quiet window cannot cover all suites, split only by suite groups (W1: overall + small-share/window categories + holdouts; W2: remaining categories), each window still containing reference, engineering and upstream for every suite measured in it. Never drop overall sets or window categories to fit time; unmeasured cells are INCOMPLETE.',
    }
    out['byte_rules'] = {
        'stream_bytes': 'complete encoded stream size as returned by the public API: QOI full file (14-byte header + chunks + 8-byte end marker), QOY full stream, QNC2 full stream (header + payload + CRC + padding).',
        'upstream_pairing': {'rgb24': 'qoi_c', 'rgba32': 'qoi_c', 'i420': 'qoy_e2e (QOY3, channels=3)', 'yuva420p': 'qoy_e2e (QOY4, channels=4)'},
        'qoy_layout': 'QOY3/QOY4 native 2x2 block layout is produced inside the timed e2e call; timing denominator uses raw layout bytes for both candidate and QOY so the paired ratio is like-for-like. Full stream bytes are compared; any native layout padding is already inside the QOY stream.',
        'qoy_known_anchors': 'Verify upstream plugin against recorded bytes before timing: QOI RGB total 445,288,855 B; QOI RGBA total 54,569,269 B; QOY3 I420 total 782,840,259 B; QOY4 YUVA total 27,562,904 B (perf14 full sets); newdata14 QOI 34,642,328 B, QOY3 14,498,448 B, QOY4 14,929,378 B; BearSheet QOI RGBA 287,187 B, QOY4 YUVA 228,958 B.',
        'raw_vs_layout': 'Throughput uses raw bytes (same source layout); layout bytes (QOY native 2x2 padded) are recorded separately for diagnostics only.',
    }
    out['excluded_from_gate'] = {
        'lz4_fast': 'separate long-term target only; recorded, not pass/fail.',
        'prealloc_into_mode': 'not measured in gate; public API only.',
        'new_opcodes': 'no new QNC2 opcodes/bitstream changes are introduced by gate15; experimental branches are exploratory only.',
        'simd_cuda': 'deferred; no SIMD/CUDA in this round.',
        'new_derived_422_444': 'I422/I444 are not part of the fixed gate datasets (no native streams); not measured as gate criteria.',
    }
    out['alpha_rules'] = {
        'full_resolution_alpha': 'RGBA32 A is 1 byte/pixel; YUVA420P A is a full-resolution W*H plane after V. Gate asserts raw size and byte-exact round-trip; candidate stream flags must be 0x24 (RGBA) / 0x15 (YUVA ROW_RUN) for the measured candidates.',
        'hidden_color': 'RGBA: RGB bytes at pixels with A==0 must round-trip unchanged. YUVA: Y/U/V at pixels/chroma with A==0 must round-trip unchanged. Hidden pixel counts and alpha min/max/unique are recorded from raw; byte-exact decoded raw is required.',
        'where': 'full 148 RGBA / 119 YUVA + newdata14 8 RGBA / 8 YUVA + BearSheet RGBA/I420/YUVA.',
    }
    out['preregistration_sha_rules'] = {
        'freeze': 'This JSON and PREREGISTRATION.md are frozen before any gate15 timing; results/frozen_manifest.json records their SHA-256 and timestamp.',
        'post_hoc': 'No category, item, threshold, statistic or holdout changes after timing. If a candidate header changes after freeze, re-freeze or mark the run invalid and re-measure.',
    }
    out['current_state_from_existing_data'] = {
        'note': 'Filled by current_gap.py from existing perf14/review-rate14/round14 data; no new timing was done for the preregistration.',
        'files': ['results/current_gap.json', 'results/current_gap.csv'],
    }
    out['deliverables'] = ['PREREGISTRATION.md', 'PREREGISTRATION.json', 'manifests/*.tsv', 'results/*', 'REPORT.md'],
    ts = __import__('datetime').datetime.now().astimezone().isoformat(timespec='seconds')
    out['frozen_at'] = ts
    (G / 'PREREGISTRATION.json').write_text(json.dumps(out, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    (RES / 'prereg_stats.json').write_text(json.dumps({'schema': 'qoi-next-gate15-prereg-stats-v1', 'frozen_at': ts, 'category_stats': category_stats}, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    print('wrote PREREGISTRATION.json at', ts)
    return 0

if __name__ == '__main__':
    sys.exit(main())
