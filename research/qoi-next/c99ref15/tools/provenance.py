#!/usr/bin/env python3
"""Record c99ref15 candidate provenance: split.patch applied to c99ref14/qoi_next.h."""
import difflib, hashlib, importlib.util, json, shutil, subprocess, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
CORE = HERE.parent
ROOT = CORE.parents[2]
RESULTS = CORE / "results"
RESULTS.mkdir(parents=True, exist_ok=True)

def sha(p): return hashlib.sha256(Path(p).read_bytes()).hexdigest()

def load_count():
    spec = importlib.util.spec_from_file_location("qn_count15", CORE / "count_lines.py")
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
    src = ROOT / "research/qoi-next/c99ref14/qoi_next.h"
    split_patch = ROOT / "bin/qoi-next-research/review-ablation14/split.patch"
    split_header = ROOT / "bin/qoi-next-research/review-ablation14/split/qoi_next.h"
    cand = CORE / "qoi_next.h"
    diff = "".join(difflib.unified_diff(src.read_text(encoding="utf-8").splitlines(True),
                                        cand.read_text(encoding="utf-8").splitlines(True),
                                        "a/research/qoi-next/c99ref14/qoi_next.h",
                                        "b/research/qoi-next/c99ref15/qoi_next.h"))
    dp = RESULTS / "diff_c99ref14_to_c99ref15.patch"
    dp.write_text(diff, encoding="utf-8", newline="\n")
    applied_ok = False
    with tempfile.TemporaryDirectory() as td:
        target = Path(td) / "research/qoi-next/c99ref14/qoi_next.h"
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, target)
        exe = shutil.which("patch")
        if exe:
            p = subprocess.run([exe, "-p1", "--batch", "-i", str(split_patch)], cwd=td, capture_output=True, text=True)
            applied_ok = p.returncode == 0 and target.read_bytes() == cand.read_bytes()
    qnref = CORE / "qnref.c"
    out = {
        "task": "c99ref15",
        "sources": {
            "c99ref14_qoi_next_h": {"sha256": sha(src), "bytes": src.stat().st_size},
            "review_ablation14_split_patch": {"path": "bin/qoi-next-research/review-ablation14/split.patch",
                                              "sha256": sha(split_patch), "bytes": split_patch.stat().st_size},
            "review_ablation14_split_header": {"path": "bin/qoi-next-research/review-ablation14/split/qoi_next.h",
                                               "sha256": sha(split_header), "bytes": split_header.stat().st_size},
        },
        "candidate": {"sha256": sha(cand), "bytes": cand.stat().st_size,
                      "source_relative": "research/qoi-next/c99ref14/qoi_next.h",
                      "patch": "bin/qoi-next-research/review-ablation14/split.patch",
                      "patch_sha256": sha(split_patch), "patch_apply_verified": applied_ok,
                      "equals_review_split_header": cand.read_bytes() == split_header.read_bytes(),
                      "diff": "results/diff_c99ref14_to_c99ref15.patch",
                      "diff_sha256": sha(dp)},
        "candidate_census": census(mod, cand),
        "source_census": census(mod, src),
        "change_summary": "qn_crc32 replaced by a compile-time 32-entry static const lookup table (read-only, no shared lazy init); qn_raw removed; qn_leb_put/header/CRC tail write through qn_put/qn_grow with reserved space; wire format, flags, grammar, codec decisions unchanged",
        "qnref": {"sha256": sha(qnref), "bytes": qnref.stat().st_size, "counted_in_budget": False},
        "build": {"strict_flags": "gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror",
                  "compile_log": "results/compile_qnref15.txt"},
    }
    (CORE / "PROVENANCE.json").write_text(json.dumps(out, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(out, ensure_ascii=False, indent=2))

if __name__ == "__main__":
    main()
