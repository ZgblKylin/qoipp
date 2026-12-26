#!/usr/bin/env python3
"""Legacy 0x05/0x0D regression: rebuild old actual streams from unmodified
container10 source, compare with the new implementation bit-for-bit, and check
mutual rejection between old decoder and new 0x15 streams.
"""
import csv
import json
import os
import re
import shutil
import subprocess
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
BUILD = os.path.join(ROOT, 'bin/qoi-next-research/build-yuva11')
OLD_TOOL = os.path.join(BUILD, 'legacy/qnc2_tool_old')
NEW_TOOL = os.path.join(BUILD, 'yuva11_tool')
LEGACY_CMP = os.path.join(BUILD, 'yuva11_legacy_compare')
RESULTS = os.path.join(ROOT, 'research/qoi-next/yuva11/results')


def run(args):
    return subprocess.run(args, capture_output=True, text=True)


def main():
    for tool in (OLD_TOOL, NEW_TOOL, LEGACY_CMP):
        if not os.path.exists(tool):
            raise SystemExit('missing executable: ' + tool)
    with open(os.path.join(ROOT, 'bin/qoi-next-research/review-rate10/rate.csv'), newline='', encoding='utf-8') as f:
        rate = list(csv.DictReader(f))
    with open(os.path.join(ROOT, 'research/qoi-next/alpha9/items_alpha9.tsv'), newline='', encoding='utf-8') as f:
        alpha = {r['id']: r for r in csv.DictReader(f, delimiter='\t')}
    with open(os.path.join(ROOT, 'research/qoi-next/container10/results/comparison.csv'), newline='', encoding='utf-8') as f:
        old_actual = {r['item']: r for r in csv.DictReader(f)}
    with open(os.path.join(ROOT, 'research/qoi-next/round10-newdata/results/formal_qnc2_comparison.csv'), newline='', encoding='utf-8') as f:
        new_actual = {r['id']: r for r in csv.DictReader(f)}
    with open(os.path.join(RESULTS, 'comparison.csv'), newline='', encoding='utf-8') as f:
        actual = {r['item']: r for r in csv.DictReader(f)}
    for d in ('streams_rowrun', 'streams_base', 'relabel_tmp'):
        os.makedirs(os.path.join(BUILD, 'legacy', d), exist_ok=True)

    # Phase 1: unmodified container10 sources compiled into our ignored build dir
    # regenerate the actual 0x0D / 0x05 streams and verify them against round-10 CSV.
    generated = 0
    for r in rate:
        item = r['item']; w = r['w']; h = r['h']; grp = r['group']
        if grp == 'old45':
            raw = os.path.join(ROOT, alpha[item]['yuva420p'])
            exp = {'rowrun': (int(old_actual[item]['qnc2_rowrun_bytes']), int(old_actual[item]['rowrun_payload_bits'])),
                   'base': (int(old_actual[item]['qnc2_base_bytes']), int(old_actual[item]['base_payload_bits']))}
        else:
            raw = os.path.join(ROOT, 'bin/qoi-next-research/build-round10-newdata/raw', item, 'yuva420p.raw')
            row = new_actual[item]
            exp = {'rowrun': (int(row['qnc2_yuvar_bytes']), int(row['qnc2_yuvar_payload_bits'])),
                   'base': (int(row['qnc2_yuva_base_bytes']), int(row['qnc2_yuva_base_payload_bits']))}
        for mode in ('rowrun', 'base'):
            out = os.path.join(BUILD, 'legacy', 'streams_rowrun' if mode == 'rowrun' else 'streams_base', item + '.qnc2')
            p = run([OLD_TOOL, 'encode', '--mode', mode, '--w', w, '--h', h, '--raw', raw, '--stream', out, '--stats'])
            if p.returncode != 0:
                raise SystemExit('old encode failed %s %s: %s %s' % (item, mode, p.stdout, p.stderr))
            m = re.search(r'payload_bits=(\d+)', p.stdout)
            mb = re.search(r'(?:^| )bytes=(\d+)', p.stdout)
            if not m or not mb:
                raise SystemExit('cannot parse old stats %s %s: %s' % (item, mode, p.stdout))
            got_bits = int(m.group(1)); got_bytes = int(mb.group(1))
            file_bytes = os.path.getsize(out)
            if (file_bytes, got_bits) != exp[mode]:
                raise SystemExit('old actual mismatch %s %s got=(%d,%d) want=%r' % (item, mode, file_bytes, got_bits, exp[mode]))
            with open(out, 'rb') as f:
                flag = f.read(5)[4]
            want_flag = 0x0D if mode == 'rowrun' else 0x05
            if flag != want_flag:
                raise SystemExit('old flag mismatch %s %s got=%02X' % (item, mode, flag))
            generated += 1
    print('old actual streams regenerated and matched to round10 CSV: %d' % generated, flush=True)

    # Phase 2: new implementation must reproduce old streams byte-for-byte and decode them.
    p = subprocess.run([LEGACY_CMP, ROOT], capture_output=True, text=True)
    print(p.stdout.strip())
    if p.returncode != 0:
        print(p.stderr)
        raise SystemExit('legacy comparator failed')
    with open(os.path.join(RESULTS, 'legacy_summary.json'), encoding='utf-8') as f:
        legacy = json.load(f)

    # Phase 3a: the old decoder rejects every actual 0x15 stream with ERR_FLAGS.
    reject_flags = 0; distinct = {}
    tmpout = os.path.join(BUILD, 'legacy', 'relabel_tmp', '_out.raw')
    for r in rate:
        item = r['item']
        stream = os.path.join(ROOT, actual[item]['stream_path'])
        p = run([OLD_TOOL, 'decode', '--stream', stream, '--out', tmpout])
        err = p.stderr.strip().splitlines()[-1] if p.stderr.strip() else p.stdout.strip()
        if p.returncode != 0 and 'ERR_FLAGS' in err:
            reject_flags += 1
        distinct[err] = distinct.get(err, 0) + 1
    legacy['old_decoder_on_0x15'] = {'tested': len(rate), 'rejected_with_ERR_FLAGS': reject_flags, 'distinct_messages': distinct}
    print('old decoder on actual 0x15: rejected_with_ERR_FLAGS=%d/%d' % (reject_flags, len(rate)), flush=True)

    # Phase 3b: relabel actual 0x15 flags byte to 0x0D and fix full-stream CRC.
    # Streams containing gap8 must be rejected by both old and new 0x0D decoders.
    gap_ids = [r['item'] for r in rate if int(actual[r['item']]['gap8_blocks']) > 0]
    nogap_ids = [r['item'] for r in rate if int(actual[r['item']]['gap8_blocks']) == 0]
    old_err = {}; new_err = {}; old_rej = 0; new_rej = 0
    for item in gap_ids:
        stream_path = os.path.join(ROOT, actual[item]['stream_path'])
        with open(stream_path, 'rb') as f:
            t = bytearray(f.read())
        t[4] = 0x0D
        t[-4:] = (zlib.crc32(t[:-4]) & 0xFFFFFFFF).to_bytes(4, 'little')
        rp = os.path.join(BUILD, 'legacy', 'relabel_tmp', item + '.qnc2')
        with open(rp, 'wb') as f:
            f.write(t)
        po = run([OLD_TOOL, 'decode', '--stream', rp, '--out', tmpout])
        pn = run([NEW_TOOL, 'decode', '--stream', rp, '--out', tmpout])
        eo = po.stderr.strip().splitlines()[-1] if po.stderr.strip() else '<no stderr>'
        en = pn.stderr.strip().splitlines()[-1] if pn.stderr.strip() else '<no stderr>'
        if po.returncode != 0: old_rej += 1
        if pn.returncode != 0: new_rej += 1
        old_err[eo] = old_err.get(eo, 0) + 1; new_err[en] = new_err.get(en, 0) + 1
    compatible = 0; compatible_byte_equal = 0; compatible_decode = 0
    for item in nogap_ids:
        stream_path = os.path.join(ROOT, actual[item]['stream_path'])
        with open(stream_path, 'rb') as f:
            t = bytearray(f.read())
        t[4] = 0x0D
        t[-4:] = (zlib.crc32(t[:-4]) & 0xFFFFFFFF).to_bytes(4, 'little')
        rp = os.path.join(BUILD, 'legacy', 'relabel_tmp', item + '.qnc2')
        with open(rp, 'wb') as f:
            f.write(t)
        old_stream = os.path.join(BUILD, 'legacy', 'streams_rowrun', item + '.qnc2')
        with open(old_stream, 'rb') as f:
            compatible_byte_equal += int(f.read() == t)
        po = run([OLD_TOOL, 'decode', '--stream', rp, '--out', tmpout])
        if po.returncode == 0:
            with open(tmpout, 'rb') as f:
                deco = f.read()
        else:
            deco = b''
        rawp = (os.path.join(ROOT, alpha[item]['yuva420p']) if actual[item]['subset'] == 'old45'
                else os.path.join(ROOT, 'bin/qoi-next-research/build-round10-newdata/raw', item, 'yuva420p.raw'))
        with open(rawp, 'rb') as f:
            raw = f.read()
        pn = run([NEW_TOOL, 'decode', '--stream', rp, '--out', tmpout])
        if pn.returncode == 0:
            with open(tmpout, 'rb') as f:
                decn = f.read()
        else:
            decn = b''
        compatible += 1
        compatible_decode += int(po.returncode == 0 and deco == raw and pn.returncode == 0 and decn == raw)
    legacy['relabel_0x15_flags_to_0x0D'] = {
        'gap8_streams': len(gap_ids), 'old_rejected': old_rej, 'old_error_messages': old_err,
        'new_0x0D_rejected': new_rej, 'new_error_messages': new_err,
        'no_gap8_streams': len(nogap_ids), 'no_gap8_ids': nogap_ids,
        'no_gap8_old_decoded_ok': compatible, 'no_gap8_both_decoded_equal_raw': compatible_decode,
        'no_gap8_relabel_byte_equal_to_old_0x0D_actual': compatible_byte_equal,
    }
    print('relabel 0x15->0x0D: gap8 items old_rejected=%d/%d new_rejected=%d/%d; no_gap8=%d byte_equal_old=%d both_decode_raw=%d' % (
        old_rej, len(gap_ids), new_rej, len(gap_ids), compatible, compatible_byte_equal, compatible_decode), flush=True)
    legacy['pass'] = bool(legacy.get('pass') and reject_flags == len(rate) and old_rej == len(gap_ids) and new_rej == len(gap_ids)
                          and compatible == len(nogap_ids) and compatible_decode == compatible and compatible_byte_equal == compatible)
    with open(os.path.join(RESULTS, 'legacy_summary.json'), 'w', encoding='utf-8') as f:
        json.dump(legacy, f, ensure_ascii=False, indent=2); f.write('\n')
    # Keep the ignored relabel temp small; only a few sample bytes are needed for debugging.
    shutil.rmtree(os.path.join(BUILD, 'legacy', 'relabel_tmp'), ignore_errors=True)
    print('legacy_summary pass=%s' % legacy['pass'])
    return 0 if legacy['pass'] else 1


if __name__ == '__main__':
    sys.exit(main())
