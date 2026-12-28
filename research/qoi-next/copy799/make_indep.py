"""Derive an independent implementation of the copy799 encoder policy from c99ref12.

Verification-only variant: policy-only change, baseline container helpers kept.
The reviewed candidate under test is research/qoi-next/copy799/qoi_next.h.
"""
from pathlib import Path
import difflib

root = Path(__file__).resolve().parents[3]
base = root / 'research/qoi-next/c99ref12/qoi_next.h'
dst = Path(__file__).resolve().parent / 'indep/qoi_next.h'
src = base.read_text()

old_run = """static void qn_run_put(QnBW *w, int *run) {
    if (*run) { qn_put(w, 1, 2); qn_put(w, (uint32_t)(*run - 1), 8); *run = 0; }
}
"""
new_run = """/* Experimental encoder policy only: short runs whose groups all equal the
   row above become COPY_UP groups; decoder and wire format are unchanged. */
static void qn_run_put(QnBW *w, int *run, int copyUp) {
    if (!*run) return;
    if (copyUp && *run <= 3) qn_put(w, 0x1FFu, 3 * *run);
    else { qn_put(w, 1, 2); qn_put(w, (uint32_t)(*run - 1), 8); }
    *run = 0;
}
"""
assert src.count(old_run) == 1
src = src.replace(old_run, new_run)
assert src.count('        int run = 0;\n') == 1
src = src.replace('        int run = 0;\n', '        int run = 0, copyUp = 0;\n')
old_loop = '            if (changes == 0) { if (run == 256) qn_run_put(w, &run); run++; continue; }\n            qn_run_put(w, &run);\n'
new_loop = """            if (changes == 0) {
                int up = ch == 4 && y > 0 && hist && memcmp(r + (size_t)x * (size_t)ch,
                    px + (size_t)(y - 1) * row + (size_t)x * (size_t)ch, (size_t)8 * (size_t)ch) == 0;
                if (run == 256) { qn_run_put(w, &run, copyUp); copyUp = 0; }
                if (run == 0) copyUp = up;
                else if (!up) copyUp = 0;
                run++;
                continue;
            }
            qn_run_put(w, &run, copyUp);
"""
assert src.count(old_loop) == 1
src = src.replace(old_loop, new_loop)
assert src.count('        qn_run_put(w, &run);\n') == 1
src = src.replace('        qn_run_put(w, &run);\n', '        qn_run_put(w, &run, copyUp);\n')
dst.write_text(src)
diff = ''.join(difflib.unified_diff(base.read_text().splitlines(True), src.splitlines(True),
                                    fromfile='a/research/qoi-next/c99ref12/qoi_next.h',
                                    tofile='b/research/qoi-next/copy799/indep/qoi_next.h'))
(Path(__file__).resolve().parent / 'indep/indep.patch').write_text(diff)
print('wrote', dst, 'bytes', dst.stat().st_size)
