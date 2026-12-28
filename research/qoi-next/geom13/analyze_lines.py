#!/usr/bin/env python3
"""Line census and patches for geom13: c99ref12 baseline vs prototypes."""
import csv
import difflib
import importlib.util
import json
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
BASELINE = ROOT / "research" / "qoi-next" / "c99ref12" / "qoi_next.h"
FINAL = HERE / "proto" / "qoi_next.h"
NATURAL = HERE / "proto" / "qoi_next_natural803.h"
RESULTS = HERE / "results"


def load_counter(path, name):
    spec = importlib.util.spec_from_file_location(name, str(path))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def run_count(counter, target):
    p = subprocess.run([sys.executable, str(counter), str(target)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
    lines = p.stdout.splitlines()
    out = {"output": p.stdout}
    for line in lines:
        if line.startswith("qoi_next.h:"):
            parts = line.replace(",", "").split()
            out["counted"] = int(parts[1])
            out["physical"] = int(parts[6])
        elif line.strip().startswith("module "):
            parts = line.split()
            out[parts[1]] = int(parts[2])
    return out


def main():
    RESULTS.mkdir(parents=True, exist_ok=True)
    local = load_counter(HERE / "count_lines.py", "geom_counter")
    base_counter = ROOT / "research" / "qoi-next" / "c99ref12" / "count_lines.py"
    data = {
        "baseline_c99ref12": run_count(base_counter, BASELINE),
        "prototype_final": run_count(HERE / "count_lines.py", FINAL),
        "prototype_natural803": run_count(HERE / "count_lines.py", NATURAL),
    }
    (RESULTS / "line_census.json").write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")

    def fn_map(path):
        lines, code = local.count_file(str(path))
        return {name: (c, a + 1, b) for (name, c, a, b) in local.functions(lines, code)}

    bm, fm = fn_map(BASELINE), fn_map(FINAL)
    order = [n for n in bm] + [n for n in fm if n not in bm]
    with open(RESULTS / "line_census.csv", "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["function", "baseline_lines", "final_lines", "delta"])
        for n in order:
            b = bm.get(n, (0, 0, 0))[0]
            g = fm.get(n, (0, 0, 0))[0]
            w.writerow([n, b, g, g - b])

    for label, other, outname in [
        ("baseline_to_final", FINAL, "geom13.patch"),
        ("baseline_to_natural803", NATURAL, "geom13_natural803.patch"),
    ]:
        a = BASELINE.read_text(encoding="utf-8").splitlines(keepends=True)
        b = other.read_text(encoding="utf-8").splitlines(keepends=True)
        diff = difflib.unified_diff(a, b, fromfile="research/qoi-next/c99ref12/qoi_next.h",
                                    tofile="research/qoi-next/geom13/proto/" + other.name, n=3)
        (HERE / "proto" / outname).write_text("".join(diff), encoding="utf-8")
    print(json.dumps(data, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
