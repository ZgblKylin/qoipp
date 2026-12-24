# tiers-fast 进度记录（task-9 / tree-97bb1ccc78382107）

- 00:37 接手 task-9，读取 fastpath REPORT、qn_fast_decode/encode、prototype README、analysis E2b、evaluation 文档；确认写范围。
- 00:38–00:48 设计并实现独立 `qn_tier_decode.hpp`（scalar/SWAR/SSE2 档位解包、实验 flags bit10、标签 DIFF3/5/6）与 `qn_tier_encode.hpp`（none/direct/FIFO，full 与 2_4 策略）；写 `tier_codec_test.cpp`。
- 00:48–00:56 修正 4 个实现 bug：SWAR 误用累加后残差（改用 `unpack_scalar_residuals`）、expand3 误用偏置减 4（改二补码 `(raw^4)-4`）、expand5 的 g3 32-bit 边界位移（改用 64 位 `lo>>30`）、测试中 4:2:0 扫描组顺序与 need=0 判定；全部 9925 checks 通过。E2b 核对（payload+计数）全部一致（E2b bytes 不含 32B 头）。
- 00:57–01:00 写 `tier_bench.cpp`（25 样本、CPU1、TSC/perf、逐样本校验、scenario streams + ops JSON）与 `summarize.py`；烟测 photo/nv12。
- 01:00–01:05 发现全内联 dispatch 代码膨胀（约 11k 指令/实例、spill 严重）；加 `QNT_SIMD_DISPATCH` 0/1/2/3 四种布局并做 12 样本消融；默认选 1（DIFF4+DIFF3 内联）并与 fastpath 基线同进程对照。
- 01:05–01:09 修 noinline edge wrapper、验证各布局；01:10 主构建（默认 dispatch=1）重建并通过 9925 checks。
- 01:10–01:11 正式 25 样本 7 场景主运行 → `results/bench_tiers.json`（loadavg 0.88→0.94）；`summarize.py` → CSV/SUMMARY；`crosscheck_e2b.py` 14 条全部 OK。
- 01:11–01:13 追加 photo 25 样本 repeat（0.59→0.65）与 51 样本 long51（0.32→0.42）稳定性运行；据此给出速度区间与三轮均值。
- 01:13–01:16 清理临时探针脚本；写 `run_all.sh`、`REPORT.md`、本记录；准备把 task-9 置 completed 并向 lead 汇报。
