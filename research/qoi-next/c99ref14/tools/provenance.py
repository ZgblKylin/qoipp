#!/usr/bin/env python3
"""Record c99ref14 candidate provenance, comment-only diff and line census data."""
import difflib, hashlib, importlib.util, json, shutil, subprocess, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
CORE = HERE.parent
ROOT = CORE.parents[2]
RESULTS = CORE / "results"
RESULTS.mkdir(parents=True, exist_ok=True)

def sha(p): return hashlib.sha256(Path(p).read_bytes()).hexdigest()

def load_count():
    spec = importlib.util.spec_from_file_location("qn_count14", CORE / "count_lines.py")
    mod = importlib.util.module_from_spec(spec); spec.loader.exec_module(mod)
    return mod

def census(mod, path):
    lines, code = mod.count_file(str(path))
    raw = Path(path).read_text(encoding="utf-8").split("\n")
    bounds = []
    for name, marker in mod.MARKERS:
        bounds.append(0 if marker == 0 else next(i for i, l in enumerate(raw) if marker in l))
    bounds.append(len(raw))
    modules = {name: sum(code[bounds[k]:bounds[k + 1]]) for k, (name, _) in enumerate(mod.MARKERS)}
    return {"file": str(path.relative_to(ROOT)).replace("\\", "/"), "counted": sum(code), "physical": len(lines),
            "modules": modules, "budget": 800, "margin": 800 - sum(code)}

def main():
    mod = load_count()
    src = ROOT / "bin/qoi-next-research/review-rate13/proto/qoi_next.h"
    cand = CORE / "qoi_next.h"
    patch_rel = "bin/qoi-next-research/review-rate13/proto/qoi_next.h"
    diff = "".join(difflib.unified_diff(src.read_text(encoding="utf-8").splitlines(True),
                                        cand.read_text(encoding="utf-8").splitlines(True),
                                        "a/" + patch_rel, "b/" + patch_rel))
    pp = RESULTS / "candidate_from_review13_proto.patch"
    pp.write_text(diff, encoding="utf-8", newline="\n")
    applied_ok = False
    patch_cmd = None
    with tempfile.TemporaryDirectory() as td:
        target = Path(td) / patch_rel
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, target)
        exe = shutil.which("patch")
        if exe:
            p = subprocess.run([exe, "-p1", "--batch", "-i", str(pp)], cwd=td, capture_output=True, text=True)
            applied_ok = p.returncode == 0 and target.read_bytes() == cand.read_bytes()
            patch_cmd = "patch -p1 --batch < candidate_from_review13_proto.patch"
    src_code = [l for l in mod.strip_comments(src.read_text(encoding="utf-8")).split("\n") if l.strip()]
    cand_code = [l for l in mod.strip_comments(cand.read_text(encoding="utf-8")).split("\n") if l.strip()]
    code_hash = hashlib.sha256("\n".join(src_code).encode()).hexdigest()
    qnref = CORE / "qnref.c"
    out = {
        "task": "c99ref14",
        "sources": {
            "review_rate13_proto_qoi_next_h": {"sha256": sha(src), "bytes": src.stat().st_size},
            "copy799_qoi_next_h": {"sha256": sha(ROOT / "research/qoi-next/copy799/qoi_next.h")},
            "geom13_proto_qoi_next_h": {"sha256": sha(ROOT / "research/qoi-next/geom13/proto/qoi_next.h")},
            "c99ref12_qoi_next_h": {"sha256": sha(ROOT / "research/qoi-next/c99ref12/qoi_next.h")},
        },
        "candidate": {"sha256": sha(cand), "bytes": cand.stat().st_size,
                      "source_relative": "bin/qoi-next-research/review-rate13/proto/qoi_next.h",
                      "patch": "results/candidate_from_review13_proto.patch",
                      "patch_sha256": sha(pp), "patch_apply_verified": applied_ok,
                      "patch_command": patch_cmd},
        "candidate_census": census(mod, cand),
        "source_census": census(mod, src),
        "comment_stripped_code_identical": src_code == cand_code,
        "comment_stripped_code_sha256": code_hash,
        "candidate_change": "header comment only; no code-line change (counted 799 in both)",
        "qnref": {"sha256": sha(qnref), "bytes": qnref.stat().st_size, "counted_in_budget": False},
        "build": {"compiler_flags": "gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror",
                  "compile_log": "results/compile_candidate_qnref.txt"},
    }
    (CORE / "PROVENANCE.json").write_text(json.dumps(out, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(out, ensure_ascii=False, indent=2))

if __name__ == "__main__":
    main()
