"""Dynamic coverage / I420 gap8-isolation evidence using the instrumented copy."""
import json, os, random, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import verifylib as V
import test_diff as TD
import test_crafted as TC

NAMES = {
 0:"qn_put_nonzero", 1:"qn_put_zero_fill", 2:"qn_put_zero_len_gt64",
 3:"code_INDEX", 4:"code_DIFF", 5:"code_LUMA", 6:"code_REF17", 7:"code_RGBA_REST", 8:"code_RGB_REST", 9:"code_INDEX2_override",
 10:"gpix_INDEX", 11:"gpix_DIFF", 12:"gpix_LUMA", 13:"gpix_0xFE_RGB", 14:"gpix_0xFF_RGBA", 15:"gpix_REF17", 16:"gpix_INDEX2", 17:"gpix_GRAMMAR_reject",
 18:"rgb_put_GW", 19:"rgb_put_MASK", 20:"rgb_put_COPY_UP", 21:"rgb_put_RUN_flush", 22:"rgb_put_all_same_group", 23:"rgb_put_TAIL_RGB", 24:"rgb_put_TAIL_RGBA_same", 25:"rgb_put_TAIL_RGBA_changed",
 26:"rgb_get_GW", 27:"rgb_get_RUN", 28:"rgb_get_MASK", 29:"rgb_get_COPY_UP", 30:"rgb_get_TAIL_RGB", 31:"rgb_get_TAIL_RGBA_same", 32:"rgb_get_TAIL_RGBA_changed",
 34:"gh_put_tag0_7", 35:"gh_put_tag8_13", 36:"gh_put_tag14", 37:"gh_get_tag0_7", 38:"gh_get_tag8_13", 39:"gh_get_tag14",
 41:"block_gap8_selected", 42:"block_gap8_pred_up", 43:"block_gap8_pred_left", 44:"block_up_selected", 45:"block_left_selected",
 46:"gap_get_called", 47:"gap_get_pred_up", 48:"gap_get_nonzero_residual",
 49:"zero_run_tag15_ext0_ge4", 50:"zero_run_extended_ge256", 51:"zero_run_small_1_3", 52:"row_put_allzero_fullblock_pending",
 53:"row_get_tag15_ext0", 54:"row_get_tag15_ext1_inner15_gap8", 55:"gh_get_with_up", 56:"gh_get_left",
 57:"yuv_put_rowrun_repeat_row", 58:"yuv_put_rowrun_const_row", 59:"yuv_put_coded_row", 60:"yuv_put_copy_row",
 61:"yuv_get_repeat_run", 62:"yuv_get_const_run", 63:"yuv_get_copy_row", 64:"gamma_put_k_ge16", 65:"gamma_get_k_ge16",
 66:"gap_measure_or_emit_with_writer", 67:"gap_measure_writer_null", 68:"yuv_get_coded_row",
}
N = 96
def main():
    t0 = time.time()
    o = V.Client(os.path.join(V.BUILD, "cli798_old"))
    n = V.Client(os.path.join(V.BUILD, "cli798_instr"))
    per = {fmt: [0] * N for fmt in V.FMT}
    def pull(fmt):
        st = n.stats(); n.reset_stats()
        dst = per[fmt]
        for i in range(N): dst[i] += st[i]
    # differential fuzz + rowrun boundary through the instrumented client
    for (fmt, w, h, pat, seed) in TD.build_cases():
        raw = V.gen(fmt, w, h, pat, seed)
        n.reset_stats()
        TD.check_case(o, n, "cov_%s_%dx%d_%s_%d" % (fmt, w, h, pat, seed), fmt, w, h, raw, "keep", False)
        pull(fmt)
    for (label, fmt, w, h, raw) in TD.rowrun_boundary_cases():
        n.reset_stats()
        TD.check_case(o, n, "cov_" + label, fmt, w, h, raw, "keep", False)
        pull(fmt)
    print("fuzz coverage collected", round(time.time() - t0, 1), "s fails", len(TD.FAILS), flush=True)
    # crafted decoder corpus: wrap TC.check to accumulate instrumented decoder counters
    orig_check = TC.check
    def cov_check(oo, nn, label, fmt, w, h, stream, expected):
        n.reset_stats()
        orig_check(oo, nn, label, fmt, w, h, stream, expected)
        pull(fmt)
    TC.check = cov_check
    TC.rgb_targeted(o, n)
    TC.yuv_targeted(o, n)
    TC.check = orig_check
    print("crafted coverage collected", round(time.time() - t0, 1), "s fails", len(TC.FAILS), "total", TC.COUNT, flush=True)
    # explicit I420 gap8 isolation: aggregate I420 counts across fuzz+crafted must have zero gap counters
    gap_ids = [41, 42, 43, 46, 47, 48, 54, 66, 67]
    i420_gap = {NAMES[i]: per["i420"][i] for i in gap_ids}
    yuva_gap = {NAMES[i]: per["yuva"][i] for i in gap_ids}
    i420_zero = all(per["i420"][i] == 0 for i in gap_ids)
    # merged totals
    total = [sum(per[f][i] for f in per) for i in range(N)]
    zero_ids = [i for i in range(N) if total[i] == 0 and i in NAMES]
    st = {
      "elapsed_s": round(time.time() - t0, 2),
      "by_format": {fmt: {NAMES[i]: per[fmt][i] for i in range(N) if i in NAMES and per[fmt][i]} for fmt in per},
      "total": {NAMES[i]: total[i] for i in range(N) if i in NAMES},
      "unhit_named_counters": [NAMES[i] for i in zero_ids],
      "i420_gap_related_counters_zero": i420_zero,
      "i420_gap_related": i420_gap,
      "yuva_gap_related": yuva_gap,
      "fuzz_failures": len(TD.FAILS), "crafted_failures": len(TC.FAILS), "crafted_cases": TC.COUNT,
      "note": "instrumented copy only adds counters to 798 header; tracked header untouched; counts include encode+decode fuzz and both KEEP/native decodes in crafted (so some values are 2x).",
    }
    with open(os.path.join(V.RESULTS, "coverage.json"), "w", encoding="utf-8") as f:
        json.dump(st, f, indent=2, ensure_ascii=False)
    print(json.dumps({"unhit": st["unhit_named_counters"], "i420_zero": i420_zero, "i420_gap": i420_gap, "yuva_gap": yuva_gap, "total": {k:v for k,v in st["total"].items() if v}}, indent=2))
    return 0 if (i420_zero and not TD.FAILS and not TC.FAILS) else 1

if __name__ == "__main__":
    sys.exit(main())
