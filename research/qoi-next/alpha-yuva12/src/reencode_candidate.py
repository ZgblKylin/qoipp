#!/usr/bin/env python3
# Re-encode the 14 failure items with the untouched read-only yuva11 reference tool
# into this agent's ignored build dir; verify byte length/SHA against tracked actual results.
import csv, hashlib, json, os, subprocess
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..', '..'))
SRC = os.path.join(ROOT, 'research', 'qoi-next', 'alpha-yuva12')
BUILD = os.path.join(ROOT, 'bin', 'qoi-next-research', 'build-alpha-yuva12')
TOOL = os.path.join(BUILD, 'yuva11_tool')
def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''): h.update(b)
    return h.hexdigest()
def kv(line):
    d = {}
    for tok in line.strip().split():
        if '=' in tok:
            a, b = tok.split('=', 1); d[a] = b
    return d
def main():
    os.makedirs(os.path.join(BUILD, 'streams'), exist_ok=True); os.makedirs(os.path.join(BUILD, 'dec'), exist_ok=True)
    meta = list(csv.DictReader(open(os.path.join(BUILD, 'items14.tsv'), encoding='utf-8', newline=''), delimiter='\t'))
    old = {r['item']: r for r in csv.DictReader(open(os.path.join(ROOT, 'research/qoi-next/yuva11/results/comparison.csv'), encoding='utf-8', newline=''))}
    r11 = {r['id']: r for r in csv.DictReader(open(os.path.join(ROOT, 'research/qoi-next/round11-newdata/results/r11_candidates_actual.csv'), encoding='utf-8', newline=''))}
    out_rows = []; log = []
    for m in meta:
        id = m['id']; w = m['width']; h = m['height']; raw = os.path.join(ROOT, m['yuva'])
        stream = os.path.join(BUILD, 'streams', id + '.qnc2'); dec = os.path.join(BUILD, 'dec', id + '.raw')
        cp = subprocess.run([TOOL, 'encode', '--mode', 'gap8', '--w', w, '--h', h, '--raw', raw, '--stream', stream, '--stats'], capture_output=True, text=True, check=True)
        log.append('ENCODE ' + id + ' ' + cp.stdout.strip()); st = kv(cp.stdout.strip().split('\n')[0])
        assert st.get('status') == 'OK', (id, cp.stdout, cp.stderr)
        cp2 = subprocess.run([TOOL, 'decode', '--stream', stream, '--out', dec], capture_output=True, text=True, check=True)
        log.append('DECODE ' + id + ' ' + cp2.stdout.strip())
        rs = sha(raw); ds = sha(dec); ss = sha(stream); b = os.path.getsize(stream)
        if id in old:
            exp_b = int(old[id]['total_bytes']); exp_s = old[id]['stream_sha256']; exp_src = 'research/qoi-next/yuva11/results/comparison.csv'
        else:
            exp_b = int(r11[id]['yuva11_0x15_bytes']); exp_s = r11[id]['yuva11_0x15_stream_sha256']; exp_src = 'research/qoi-next/round11-newdata/results/r11_candidates_actual.csv'
        row = dict(item=id, width=w, height=h, stream_bytes=b, expected_bytes=exp_b, bytes_match=int(b == exp_b),
                   stream_sha256=ss, expected_stream_sha256=exp_s, sha_match=int(ss == exp_s),
                   raw_sha256=rs, decoded_sha256=ds, decode_equal=int(rs == ds), expected_source=exp_src,
                   header_bytes=st['header'], payload_bits=st['payload_bits'], payload_bytes=st['payload_bytes'], pad_bits=st['pad'],
                   coded_rows=st['coded_rows'], const_rows=st['const_rows'], repeat_rows=st['repeat_rows'],
                   const_runs=st['const_runs'], repeat_runs=st['repeat_runs'], full_blocks=st['full_blocks'], tail_blocks=st['tail_blocks'],
                   zero_run_blocks=st['zero_run_blocks'], legacy_left_blocks=st['left_blocks'], legacy_up_blocks=st['up_blocks'],
                   gap8_blocks=st['gap8_blocks'], gap8_full_blocks=st['gap8_full_blocks'], gap8_tail_blocks=st['gap8_tail_blocks'],
                   gap8_left_blocks=st['gap8_left_blocks'], gap8_up_blocks=st['gap8_up_blocks'], gap8_nonzero_samples=st['gap8_nonzero_samples'])
        out_rows.append(row)
        print(id, 'bytes', b, 'exp', exp_b, 'match', row['bytes_match'], 'sha_match', row['sha_match'], 'decode_equal', row['decode_equal'])
    assert all(r['bytes_match'] == 1 and r['sha_match'] == 1 and r['decode_equal'] == 1 for r in out_rows), 're-encode mismatch'
    with open(os.path.join(SRC, 'results', 'reencode_check.csv'), 'w', encoding='utf-8', newline='') as f:
        wtr = csv.DictWriter(f, fieldnames=list(out_rows[0].keys())); wtr.writeheader(); wtr.writerows(out_rows)
    open(os.path.join(BUILD, 'encode_log.txt'), 'w', encoding='utf-8').write('\n'.join(log) + '\n')
    print('ALL 14: bytes/SHA equal to tracked actual; decode roundtrip equal')
if __name__ == '__main__': main()
