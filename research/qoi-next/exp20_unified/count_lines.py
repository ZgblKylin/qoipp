#!/usr/bin/env python3
"""Combined line budget audit for the exp20_unified headers (tools18/count_lines18.py)."""
import json, subprocess, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
E = ROOT / "research/qoi-next/exp20_unified"
TOOL = ROOT / "research/qoi-next/tools18/count_lines18.py"
FILES = [E / "qoi_unified.h", E / "qoi_unified_core.h", E / "qoi_unified_reset.h", E / "qpu_dec_packed.h", E / "qpu_dec_pos.h"]
def main():
    p = subprocess.run([sys.executable, "-B", str(TOOL), "--json"] + [str(f) for f in FILES],
                       capture_output=True, text=True)
    reports = json.loads(p.stdout)
    if not isinstance(reports, list):
        reports = [reports]
    keys = ["counted_lines", "semicolons", "bytes", "comma_chain_statements", "lines_over_140",
            "lines_over_120", "lines_with_3plus_semicolons"]
    total = {k: 0 for k in keys}
    for r in reports:
        print("%-28s counted=%4d semicolons=%4d bytes=%6d >120=%d >140=%d comma=%d 3plus=%d hard_pass=%s" %
              (Path(r["file"]).name, r["counted_lines"], r["semicolons"], r["bytes"],
               r["lines_over_120"], r["lines_over_140"], r["comma_chain_statements"],
               len(r["lines_with_3plus_semicolons"]), r["hard_pass"]))
        for k in keys:
            total[k] += len(r[k]) if isinstance(r[k], list) else r[k]
    checks = {
        "counted_lines_le_800": total["counted_lines"] <= 800,
        "semicolons_le_800": total["semicolons"] <= 800,
        "bytes_le_44KiB": total["bytes"] <= 44 * 1024,
        "comma_chain_statements_eq_0": total["comma_chain_statements"] == 0,
        "lines_over_140_eq_0": total["lines_over_140"] == 0,
        "lines_over_120_le_10": total["lines_over_120"] <= 10,
        "three_plus_semicolon_lines_eq_0": total["lines_with_3plus_semicolons"] == 0,
    }
    print("TOTAL counted=%d (limit 800, target <=750) semicolons=%d bytes=%d (limit 45056) >120=%d >140=%d "
          "comma_chain=%d 3plus_semi_lines=%d" % (total["counted_lines"], total["semicolons"], total["bytes"],
                                                    total["lines_over_120"], total["lines_over_140"],
                                                    total["comma_chain_statements"],
                                                    total["lines_with_3plus_semicolons"]))
    failed = [k for k, v in checks.items() if not v]
    for k, v in checks.items():
        print("  [%s] %s" % ("PASS" if v else "FAIL", k))
    print("COMBINED RESULT: %s (%d checks failed)" % ("PASS" if not failed else "FAIL", len(failed)))
    return 0 if not failed else 1

if __name__ == "__main__":
    raise SystemExit(main())
