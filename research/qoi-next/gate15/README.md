# gate15（第十五轮性能硬门槛验收）— 最终

- 先读 [PREREGISTRATION.md](PREREGISTRATION.md)（测量前冻结）与 [REPORT.md](REPORT.md)（最终结果）。
- **最终判定：FAIL**（ref15 与 eng15 分别均 FAIL；整体吞吐 0/16 通过、类别 7/120 通过、holdout 2/20 通过、逐流尺寸 16 条目×2 候选失败；Alpha 285/285 通过；ref15 800 counted 通过；LZ4 仅记录）。
- GA 窗口：2026-12-29 04:17:57–04:45:49（Asia/Shanghai），39 suites、1,669.1s、726 个计时样本，全部 cpu=6/hw_ok=1/public；无 +5 复跑（0 个 CI 跨阈值）。
- 候选冻结：ref15 `18cbf01b…b295`（800/850）；eng15 `c9612a5a…e721`（1362/1418）；插件/驱动 SHA 见 `results/build_info.json`；预注册 hash 见 `results/frozen_manifest.json`。
- 结果：[results/gate_status.json](results/gate_status.json)、[gate_matrix.csv](results/gate_matrix.csv)、[overall_matrix.csv](results/overall_matrix.csv)、[category_matrix.csv](results/category_matrix.csv)、[results/verify_summary.json](results/verify_summary.json)、[size_failures.csv](results/size_failures.csv)、[alpha_stats.csv](results/alpha_stats.csv)。
- 范围：仅本目录与 ignored `bin/qoi-next-research/build-gate15/`；未修改其他 scope、用户 staged 的 `bench-rounds/`，未 stage/commit。
