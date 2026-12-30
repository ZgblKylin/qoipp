你是 QOI Next 项目技术评审/交叉验收顾问。第22轮E+封板执行结果如下，请给最终裁决建议。简体中文约1000–1500字。

已完成：QNC3→QNC4（c99ref21_yuv SHA553f4bb6…，1382行不变，420载荷stream[4:] diffs=0，422 898回环，QEMU/ASan/AVX2NEON过；qnc4-spec22 2页PDF+独立Python 504流/108手工/10500 fuzz errors=[]）；wide22：wide16 1139项全回环0失败（449 QP+557 QNC4+133 NV12转换），2,016,990,320B vs 上游2,350,355,613B=−14.184%、1111胜/28负（小图标微差）；422 898全回环；444单调449 bad=0（c99ref21_core）；固定集14/14吻合。
**gate22 正式独占静默（预注册冻结18:16，首窗口18:19–18:36 loadavg0.17–0.26 CPU6<5%，补跑18:36–18:46）判定 FAIL**：36 gated单元 PASS 22/FAIL_POINT 6/FAIL_CI 8/UNMEASURED0。关键（静默CPU6，95%CI）：
- rgb_strat vs QOI 1.133/1.194 PASS，vs exp19 1.078/1.022 PASS；rgb_full59 vs QOI 1.069/1.188 PASS，vs exp19 1.034/1.017 PASS；
- rgba_strat vs QOI 1.855/1.510 PASS，vs exp19 编0.990 (CI下界0.964<0.97) FAIL_CI；rgba_full148 vs QOI **编1.446(<1.70)、解1.263(<1.45) FAIL_POINT**（均>1.0），vs exp19 PASS；
- i420_strat vs QOY3 编1.128 PASS/解1.431 (CI下界1.346<1.35) FAIL_CI，vs exp19 1.010/1.027 但CI下界<0.98 FAIL_CI；i420_full320 vs QOY3 编1.066 (CI下界1.046<1.05) FAIL_CI/解1.382 PASS，vs exp19 编0.995 FAIL_CI、**解0.957<0.98 FAIL_POINT**；
- yuva_strat vs QOY4 1.259/1.956 PASS，vs exp19 编0.986 FAIL_CI、**解0.964 FAIL_POINT**；yuva_full119 vs QOY4 **编1.069<1.10、解1.678<1.75 FAIL_POINT**，vs exp19 编1.013 PASS/解1.025 FAIL_CI；422子集 vs I420/YUVA420P 1.050/1.012与0.991/0.956（≥0.85 PASS）；444参考I444 407/559MB/s、YUVA444P 585/862MB/s（无阈值）。
失败根因：RGBA full 集内容分布使QPU相对QOI指令优势收窄（与exp19 instr/B持平）；ref21yuv相对exp19指令+0.6~0.9%、full解码cycles/B+3.2%放大为0.957；YUVA full对QOY收益从strat1.259/1.956降到1.069/1.678。全部36单元 in-group 相对上游（QOI/QOY）方向点估计均>1.0×（RGBA full 1.446/1.263等）；失败均为预注册stretch阈值（1.70/1.45/1.10/1.75/1.05 CI）与相对上一轮exp19的Pareto门槛（0.97/0.98 CI/点）。预注册/阈值/成员/统计未因结果改动，未改实现。

请回答：
1) 在用户7约束（性能与压缩率在C99参考均优于上游；相对上游与上一轮帕累托；≤800核心行;2页规范；KISS；SIMD/SIMT；QEMU）下，如何诚实定性gate22 FAIL与E+封板？是否满足“均优于上游”（静默 vs 上游全8方向>1.0）但未满足我们自设stretch与相对exp19的Pareto？
2) 下一步最优：A) 接受gate22 FAIL结果如实封板并列出未达项（不再改代码）；B) 做1轮小修（零/低风险）恢复i420/yuva对exp19 2–4%回退、YUVA full对QOY阈值，再新预注册+quiet gate23重跑（需改冻结头SHA/重验spec/wide？）；C) 重新预注册更贴近用户约束的gate23（阈值改为vs上游>1.0+压缩率，保留预注册公平性说明），诚实报告gate22原FAIL与gate23结果；D) 其他。请给明确推荐与理由/成本/风险。
3) 若做B/C，最小改动/验收清单与时间盒；若A，E+最终报告应如何表述、goal是否可标完成？
4) 还需要哪些最终交付（release22/verify22/最终报告/README）与用户需要知道的关键限制（4:2:2派生无QOY基线、QRNG?、strip64延后、扩展核1382行超800等）。

可读 research/qoi-next/gate22/REPORT.md、wide22/REPORT.md、qnc4-spec22/REPORT.md、round22/agy/pre_round22_response.md、docs/qoi-next-validation-21.md。