#!/usr/bin/env python3
"""Disassembly audit: x86 loop instruction counts / NEON vector instruction counts."""
import re, sys
mode, path, out = sys.argv[1], sys.argv[2], sys.argv[3]
text = open(path, errors='replace').read().splitlines()
funcs = {}
cur = None
ins_re = re.compile(r'^\s*([0-9a-fA-F]+):\s+(?:[0-9a-fA-F]{2}\s+|[0-9a-fA-F]{8}\s+)+(.*)$')
for line in text:
    m = re.match(r'^([0-9a-fA-F]+) <([^>]+)>:', line)
    if m:
        cur = m.group(2)
        funcs[cur] = []
        continue
    m = ins_re.match(line)
    if m and cur is not None:
        addr = int(m.group(1), 16)
        ins = m.group(2).strip()
        if ins and not ins.startswith('.byte'):
            funcs[cur].append((addr, ins))
outf = open(out, 'w')
summary = []
if mode == 'x86':
    names = sorted(n for n in funcs if n.startswith('qn_bench_'))
    outf.write('AVX2 static instruction audit (objdump -d -M intel bench_kernel)\n')
    outf.write('%-30s %8s %10s\n' % ('symbol', 'total', 'loop_insns'))
    for n in names:
        ins = funcs[n]
        loops = []
        for idx, (addr, txt) in enumerate(ins):
            m = re.match(r'^(j\w+)\s+([0-9a-fA-F]+)\b', txt)
            if m:
                tgt = int(m.group(2), 16)
                if tgt < addr:
                    body = sum(1 for a, _ in ins if tgt <= a <= addr)
                    loops.append((body, txt))
        body = max(loops)[0] if loops else 0
        line = '%-30s %8d %10d' % (n, len(ins), body)
        outf.write(line + '\n'); summary.append(line)
    outf.write('\nSelected loop bodies:\n')
    for n in names:
        ins = funcs[n]
        best = None
        for idx, (addr, txt) in enumerate(ins):
            m = re.match(r'^(j\w+)\s+([0-9a-fA-F]+)\b', txt)
            if m:
                tgt = int(m.group(2), 16)
                if tgt < addr:
                    body = [(a, t) for a, t in ins if tgt <= a <= addr]
                    if best is None or len(body) > len(best):
                        best = body
        if best:
            outf.write('\n-- %s (%d insns) --\n' % (n, len(best)))
            for a, t in best:
                outf.write('  %x: %s\n' % (a, t))
else:
    vec_re = re.compile(r'(\bv\d+\.|\bq\d+\b|\b(ld3|ld4|st3|st4)\b|^v[a-z0-9]+\b|^tbl\b|^ushl\b|^add\s+v|^sub\s+v|^and\s+v|^orr\s+v|^eor\s+v|^mov\s+v|^ext\s+v|^ldr\s+q|^str\s+q|^ld1\b|^st1\b|^dup\b|^ins\b|^umov\b|^pmul\b|^shl\b|^ushr\b|^sshr\b|^ushll\b)')
    names = sorted(n for n in funcs if '_neon' in n)
    outf.write('NEON disassembly audit (aarch64-linux-gnu-objdump -d test_equiv_neon)\n')
    outf.write('%-30s %8s %10s\n' % ('symbol', 'total', 'neon_insns'))
    tot = vec_tot = 0
    for n in names:
        ins = funcs[n]
        vc = sum(1 for _, t in ins if vec_re.search(t))
        tot += len(ins); vec_tot += vc
        line = '%-30s %8d %10d' % (n, len(ins), vc)
        outf.write(line + '\n'); summary.append(line)
    line = 'TOTAL functions=%d insns=%d neon_insns=%d' % (len(names), tot, vec_tot)
    outf.write(line + '\n'); summary.append(line)
    for n in names:
        if n in ('qn_rgb_forward_neon', 'qn_rgb_inverse_neon', 'qn_rgba_forward_neon', 'qn_rgba_inverse_neon', 'qn_left_recon_neon', 'qn_fixed_pack_neon', 'qn_fixed_unpack_neon'):
            outf.write('\n-- %s --\n' % n)
            for a, t in funcs[n]:
                outf.write('  %x: %s\n' % (a, t))
outf.close()
print('\n'.join(summary))