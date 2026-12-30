from pathlib import Path
ROOT = '/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next'
for f, tag in [('research/qoi-next/round21-verify/spec21_qp/crosscheck_qp.py', 'qp'), ('research/qoi-next/round21-verify/spec21_qnc3/crosscheck_qnc3.py', 'qnc3')]:
    p = Path(ROOT) / f
    s = p.read_text()
    s = s.replace('ROOT = HERE.parents[2]', 'ROOT = Path("/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next")')
    s = s.replace("BUILD = ROOT / 'bin/qoi-next-research/build-spec21'", "BUILD = ROOT / 'bin/qoi-next-research/build-verify21/spec21'")
    s = s.replace("(HERE / 'crosscheck_results.json')", "(Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round21-verify/spec21_%s_results.json'))" % tag)
    p.write_text(s)
    print('patched', f, 'ROOT=', 'ROOT = Path(' in s, 'BUILD=', 'build-verify21/spec21' in s, 'out=', ('spec21_%s_results.json' % tag) in s)