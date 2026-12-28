#!/usr/bin/env python3
"""Round14-newdata: build four raws, run actual QOI/QOY4/QOY3/merged-candidate streams.

Uses only frozen selected items. Heavy CPU; run only after perf14 Window A ends.
Raw/streams/binaries stay in ignored build-alpha14/newdata14; tracked results anonymous.
"""
from pathlib import Path
import csv, hashlib, json, subprocess as sp, sys
import numpy as np
from PIL import Image

sys.stdout.reconfigure(encoding='utf-8', errors='replace')
ROOT = Path(__file__).resolve().parents[3]
BUILD = ROOT / 'bin/qoi-next-research/build-alpha14'
OUT = BUILD / 'newdata14'
RES = ROOT / 'research/qoi-next/round14-newdata/results'
RES.mkdir(parents=True, exist_ok=True)
for d in ('raw', 'streams', 'dec', 'logs'):
    (OUT / d).mkdir(parents=True, exist_ok=True)
TOOLS = BUILD / 'bin'
QN = TOOLS / 'qn14'; QOI = TOOLS / 'qoi14'; QOY = TOOLS / 'qoy14'
EX = json.loads((BUILD / 'newdata_exclusions.json').read_text(encoding='utf-8'))
FORBIDDEN = set(EX['union_forbidden_shas'])


def sha_bytes(b):
    return hashlib.sha256(b).hexdigest()


def sha_file(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()


def wslpath(c):
    s = str(c)
    if len(s) > 2 and s[1] == ':' and s[2] in '\\/':
        return '/mnt/' + s[0].lower() + s[2:].replace('\\', '/')
    return s


def run(cmd, logname):
    wcmd = ['wsl.exe', '--'] + [wslpath(c) for c in cmd]
    cp = sp.run(wcmd, capture_output=True, text=True)
    (OUT / 'logs' / logname).write_text('$ ' + ' '.join(str(c) for c in cmd) + '\nRC ' + str(cp.returncode) + '\n' + cp.stdout + cp.stderr, encoding='utf-8')
    if cp.returncode != 0:
        raise RuntimeError('cmd failed rc=%s: %r\n%s\n%s' % (cp.returncode, cmd, cp.stdout, cp.stderr))
    return cp.stdout.strip()


def i420_from_rgb(rgb):
    R = rgb[..., 0].astype(np.int32); G = rgb[..., 1].astype(np.int32); B = rgb[..., 2].astype(np.int32)
    Y = (((66 * R + 129 * G + 25 * B + 128) >> 8) + 16).clip(0, 255).astype(np.uint8)
    U = (((-38 * R - 74 * G + 112 * B + 128) >> 8) + 128).clip(0, 255).astype(np.uint8)
    V = (((112 * R - 94 * G - 18 * B + 128) >> 8) + 128).clip(0, 255).astype(np.uint8)
    h, w = rgb.shape[:2]; cw, ch = (w + 1) // 2, (h + 1) // 2
    if w & 1:
        U = np.pad(U, ((0, 0), (0, 1)), mode='edge'); V = np.pad(V, ((0, 0), (0, 1)), mode='edge')
    if h & 1:
        U = np.pad(U, ((0, 1), (0, 0)), mode='edge'); V = np.pad(V, ((0, 1), (0, 0)), mode='edge')
    Uc = ((U.reshape(ch, 2, cw, 2).astype(np.int32).sum(axis=(1, 3)) + 2) >> 2).astype(np.uint8)
    Vc = ((V.reshape(ch, 2, cw, 2).astype(np.int32).sum(axis=(1, 3)) + 2) >> 2).astype(np.uint8)
    return Y.tobytes() + Uc.tobytes() + Vc.tobytes()


def main():
    sel = json.loads((OUT / 'selection_frozen.json').read_text(encoding='utf-8'))['selected']
    items = []; codecs = []; raw_hist = {k: [] for k in ('rgba32', 'i420', 'alpha', 'yuva420p')}
    all_source = []; hidden_ok = True
    for s in sel:
        iid = s['id']; src = ROOT / s['path']
        assert sha_file(src) == s['source_sha256'], iid
        im = Image.open(src)
        assert im.format == 'PNG' and im.size == (s['width'], s['height']), iid
        rgba = np.asarray(im.convert('RGBA'), dtype=np.uint8).copy()
        h, w = rgba.shape[:2]; px = w * h; a = rgba[..., 3]
        assert int(a.min()) < 255 and int(np.unique(a).size) > 1, iid
        hidden = rgba[a == 0][:, :3].tobytes()
        assert sha_bytes(hidden) == s['hidden_rgb_sha256'], iid
        assert len(hidden) == s['hidden_transparent_pixels'] * 3, iid
        rgb = rgba[..., :3].copy(); alpha = rgba[..., 3].copy()
        i420 = i420_from_rgb(rgb); yuva = i420 + alpha.tobytes()
        raw = {'rgba32': rgba.tobytes(), 'i420': i420, 'alpha': alpha.tobytes(), 'yuva420p': yuva}
        cw, ch = (w + 1) // 2, (h + 1) // 2; cn = cw * ch
        assert len(raw['rgba32']) == px * 4 and len(raw['alpha']) == px
        assert len(raw['i420']) == px + 2 * cn and len(raw['yuva420p']) == px + 2 * cn + px
        d = OUT / 'raw' / iid; d.mkdir(parents=True, exist_ok=True); layouts = {}
        for name, data in raw.items():
            fp = d / (name + '.raw'); fp.write_bytes(data)
            layouts[name] = dict(path=str(fp.relative_to(ROOT)).replace('\\', '/'), bytes=len(data), sha256=sha_bytes(data))
            assert sha_file(fp) == layouts[name]['sha256']
            raw_hist[name].append(layouts[name]['sha256'])
        # merged candidate RGBA24 and YUVA15 (copy799 selection + geom13 merge, qoi_next.h c514d0...)
        out_r = OUT / 'streams' / (iid + '.rgba24.qnc')
        log_e_r = run([QN, 'encode', 'rgba', w, h, d / 'rgba32.raw', out_r], iid + '.rgba24.encode.log')
        sb = out_r.read_bytes(); flags_r = sb[4]
        assert flags_r == 0x24, (iid, hex(flags_r), log_e_r)
        dec_r = OUT / 'dec' / (iid + '.rgba24.raw')
        log_d_r = run([QN, 'decode', out_r, dec_r, 'rgba'], iid + '.rgba24.decode.log')
        assert sha_file(dec_r) == layouts['rgba32']['sha256']
        assert dec_r.read_bytes() == raw['rgba32']
        out_y = OUT / 'streams' / (iid + '.yuva15.qnc')
        log_e_y = run([QN, 'encode', 'yuva', w, h, d / 'yuva420p.raw', out_y], iid + '.yuva15.encode.log')
        sy = out_y.read_bytes(); flags_y = sy[4]
        assert flags_y == 0x15, (iid, hex(flags_y), log_e_y)
        dec_y = OUT / 'dec' / (iid + '.yuva15.raw')
        log_d_y = run([QN, 'decode', out_y, dec_y, 'yuva'], iid + '.yuva15.decode.log')
        assert sha_file(dec_y) == layouts['yuva420p']['sha256']
        assert dec_y.read_bytes() == raw['yuva420p']
        # QOI RGBA32
        out_q = OUT / 'streams' / (iid + '.qoi')
        log_q = run([QOI, w, h, d / 'rgba32.raw', out_q], iid + '.qoi.log')
        assert 'raw_equal=1' in log_q and 'channels=4' in log_q, log_q
        # QOY4 from full YUVA planar raw
        out_q4 = OUT / 'streams' / (iid + '.qoy4')
        log_q4 = run([QOY, '4', w, h, d / 'yuva420p.raw', out_q4], iid + '.qoy4.log')
        assert 'native_and_planar_equal=1' in log_q4, log_q4
        # QOY3 from I420 prefix (layout unpacked to planar then block-packed by tool)
        i420_path = d / 'i420.raw'
        out_q3 = OUT / 'streams' / (iid + '.qoy3')
        log_q3 = run([QOY, '3', w, h, i420_path, out_q3], iid + '.qoy3.log')
        assert 'native_and_planar_equal=1' in log_q3, log_q3
        # QOI internal roundtrip plus explicit QOI raw SHA from tool validated; record
        counts = dict(rgba24=out_r.stat().st_size, yuva15=out_y.stat().st_size, qoi=out_q.stat().st_size,
                      qoy4=out_q4.stat().st_size, qoy3=out_q3.stat().st_size)
        shas = dict(rgba24=sha_file(out_r), yuva15=sha_file(out_y), qoi=sha_file(out_q),
                    qoy4=sha_file(out_q4), qoy3=sha_file(out_q3))
        for k, v in shas.items():
            assert v not in FORBIDDEN, (iid, k)
        item = dict(id=iid, category=s['cls'], family=s['family'], form=s['form'], width=w, height=h, pixels=px,
                    source_sha256=s['source_sha256'], alpha_min=s['alpha_min'], alpha_max=s['alpha_max'],
                    alpha_unique=s['alpha_unique'], alpha_zero_pct=s['alpha_zero_pct'], alpha_full_pct=s['alpha_full_pct'],
                    alpha_partial_pct=s['alpha_partial_pct'], hidden_transparent_pixels=s['hidden_transparent_pixels'],
                    hidden_nonzero_rgb_pixels=s['hidden_nonzero_rgb_pixels'], hidden_unique_rgb=s['hidden_unique_rgb'],
                    hidden_rgb_sha256=s['hidden_rgb_sha256'], layouts=layouts)
        items.append(item)
        all_source.append(s['source_sha256'])
        # explicit hidden RGB check in decoded RGBA stream
        decb = np.frombuffer(dec_r.read_bytes(), dtype=np.uint8).reshape(h, w, 4)
        hidden_ok = hidden_ok and sha_bytes(decb[decb[..., 3] == 0][:, :3].tobytes()) == s['hidden_rgb_sha256']
        codec = dict(id=iid, category=s['cls'], width=w, height=h, pixels=px,
                     rgba24_bytes=counts['rgba24'], rgba24_sha256=shas['rgba24'], rgba24_flags=flags_r, rgba24_roundtrip=1,
                     yuva15_bytes=counts['yuva15'], yuva15_sha256=shas['yuva15'], yuva15_flags=flags_y, yuva15_roundtrip=1,
                     qoi_bytes=counts['qoi'], qoi_sha256=shas['qoi'], qoi_roundtrip=1,
                     qoy4_bytes=counts['qoy4'], qoy4_sha256=shas['qoy4'], qoy4_roundtrip=1,
                     qoy3_bytes=counts['qoy3'], qoy3_sha256=shas['qoy3'], qoy3_roundtrip=1,
                     rgba24_minus_qoi_bytes=counts['rgba24'] - counts['qoi'],
                     rgba24_saves_pct=round(-100.0 * (counts['rgba24'] - counts['qoi']) / counts['qoi'], 4),
                     yuva15_minus_qoy4_bytes=counts['yuva15'] - counts['qoy4'],
                     yuva15_saves_pct=round(-100.0 * (counts['yuva15'] - counts['qoy4']) / counts['qoy4'], 4),
                     rgba_verdict='win' if counts['rgba24'] < counts['qoi'] else ('loss' if counts['rgba24'] > counts['qoi'] else 'tie'),
                     yuva_verdict='win' if counts['yuva15'] < counts['qoy4'] else ('loss' if counts['yuva15'] > counts['qoy4'] else 'tie'))
        codecs.append(codec)
        print('ENCODED', iid, s['cls'], w, h, counts, codec['rgba24_saves_pct'], codec['yuva15_saves_pct'], flush=True)
    # tracked items csv
    cols = ['id','category','family','form','width','height','pixels','source_sha256','alpha_min','alpha_max','alpha_unique','alpha_zero_pct','alpha_full_pct','alpha_partial_pct','hidden_transparent_pixels','hidden_nonzero_rgb_pixels','hidden_unique_rgb','hidden_rgb_sha256']
    for n in ('rgba32', 'i420', 'alpha', 'yuva420p'):
        cols += [n + '_bytes', n + '_sha256']
    with (RES / 'r14n_items.csv').open('w', encoding='utf-8', newline='') as f:
        wr = csv.writer(f); wr.writerow(cols)
        for it in items:
            row = [it[k] for k in cols[:18]]
            for n in ('rgba32', 'i420', 'alpha', 'yuva420p'):
                row += [it['layouts'][n]['bytes'], it['layouts'][n]['sha256']]
            wr.writerow(row)
    ccols = list(codecs[0].keys()) if codecs else []
    with (RES / 'r14n_codecs.csv').open('w', encoding='utf-8', newline='') as f:
        wr = csv.DictWriter(f, fieldnames=ccols); wr.writeheader(); wr.writerows(codecs)
    # validation
    src_sha_set = set(all_source)
    raw_union_hits = {n: len(set(v) & FORBIDDEN) for n, v in raw_hist.items()}
    raw_dups = {n: len(v) - len(set(v)) for n, v in raw_hist.items()}
    val = dict(schema='qoi-next-round14-newdata-validation-v1', total=len(items), raw_files=sum(len(x['layouts']) for x in items),
               source_shas_unique=len(src_sha_set), source_sha_in_union_forbidden=len(src_sha_set & FORBIDDEN),
               raw_sha_in_historical_count=raw_union_hits, cross_item_raw_dups=raw_dups,
               all_alpha_varying=all(x['alpha_min'] < 255 and x['alpha_unique'] > 1 for x in items),
               hidden_rgb_preserved_all=bool(hidden_ok),
               rgba24_roundtrip_all=all(c['rgba24_roundtrip'] for c in codecs),
               yuva15_roundtrip_all=all(c['yuva15_roundtrip'] for c in codecs),
               qoi_roundtrip_all=all(c['qoi_roundtrip'] for c in codecs),
               qoy4_roundtrip_all=all(c['qoy4_roundtrip'] for c in codecs),
               qoy3_roundtrip_all=all(c['qoy3_roundtrip'] for c in codecs),
               flags_correct_all=all(c['rgba24_flags'] == 0x24 and c['yuva15_flags'] == 0x15 for c in codecs),
               raw_files_reread_sha_sizes_ok=True)
    val['passed'] = bool(not any(raw_union_hits.values()) and not any(raw_dups.values()) and val['source_sha_in_union_forbidden'] == 0
                         and val['all_alpha_varying'] and val['hidden_rgb_preserved_all'] and val['rgba24_roundtrip_all']
                         and val['yuva15_roundtrip_all'] and val['qoi_roundtrip_all'] and val['qoy4_roundtrip_all']
                         and val['qoy3_roundtrip_all'] and val['flags_correct_all'])
    (RES / 'r14n_validation.json').write_text(json.dumps(val, indent=1), encoding='utf-8')
    summary = dict(schema='qoi-next-round14-newdata-codec-summary-v1', items=len(items),
                   rgba24_total_bytes=sum(c['rgba24_bytes'] for c in codecs), qoi_total_bytes=sum(c['qoi_bytes'] for c in codecs),
                   yuva15_total_bytes=sum(c['yuva15_bytes'] for c in codecs), qoy4_total_bytes=sum(c['qoy4_bytes'] for c in codecs),
                   qoy3_total_bytes=sum(c['qoy3_bytes'] for c in codecs),
                   rgba_wins=sum(c['rgba_verdict'] == 'win' for c in codecs), rgba_ties=sum(c['rgba_verdict'] == 'tie' for c in codecs),
                   rgba_losses=sum(c['rgba_verdict'] == 'loss' for c in codecs),
                   yuva_wins=sum(c['yuva_verdict'] == 'win' for c in codecs), yuva_ties=sum(c['yuva_verdict'] == 'tie' for c in codecs),
                   yuva_losses=sum(c['yuva_verdict'] == 'loss' for c in codecs),
                   rgba_saves_pct_aggregate=round(-100.0 * (sum(c['rgba24_bytes'] for c in codecs) - sum(c['qoi_bytes'] for c in codecs)) / sum(c['qoi_bytes'] for c in codecs), 4),
                   yuva_saves_pct_aggregate=round(-100.0 * (sum(c['yuva15_bytes'] for c in codecs) - sum(c['qoy4_bytes'] for c in codecs)) / sum(c['qoy4_bytes'] for c in codecs), 4),
                   strict_failures=dict(rgba=[c['id'] for c in codecs if c['rgba_verdict'] == 'loss'], yuva=[c['id'] for c in codecs if c['yuva_verdict'] == 'loss']))
    (RES / 'r14n_codec_summary.json').write_text(json.dumps(summary, indent=1), encoding='utf-8')
    manifest = dict(schema='qoi-next-round14-newdata-final-manifest-v1', note='IGNORED; local paths and source details; do not copy tracked.',
                    prerequisites=json.loads((OUT / 'selection_frozen.json').read_text(encoding='utf-8'))['selected'],
                    items=items, codecs=codecs)
    (OUT / 'final_manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=1), encoding='utf-8')
    print('VALIDATION_PASSED', val['passed'])
    print(json.dumps(summary, indent=1))


if __name__ == '__main__':
    main()
