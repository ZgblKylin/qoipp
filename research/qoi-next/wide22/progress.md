# wide22 progress

- 2026-12-30 17:53: 领取 task-118；读完 pre_round22_response.md §4/§5、wide16 REPORT/runner/analyze、c99ref21_core 两头与 REPORT、c99ref21_yuv 头与 REPORT、derive_422.py、monotonic444.c、round21 结果。
- 17:57: 写入 wide22 脚本/源码；build_wide22.sh 通过冻结头 SHA 校验、严格 C99 x86-64 构建（transcript 0 字节）、aarch64 可选对象编译；冒烟通过。
- 17:58–18:05: run_all.sh 全量运行：
  - wide16 6 布局 1,139 项 × 2 codec 回环 0 失败；1,139 转换中 133 项 conversion_ok=1；
  - 派生 i422/yuva422p 898 项 QNC4 回环 0 失败，逐项流字节与 round21 一致；
  - monotonic444_ref21（I444 用冻结 c99ref21_core）449 项 bad=0，I444=958,362,300 B 与 round21 逐项 diffs=0；
  - analyze.py ALL_OK，固定集 14/14 吻合。
- 18:06: validate_outputs.py 全 PASS（从 raw TSV 独立复算行数/总量/胜负/magic/单调）。
- 18:07: 写 REPORT.md，修正历史对比句；生成 results/sha256_deliverables.txt（58 文件）。
- 最终结果：wide16 1,139 项候选 2,016,990,320 B vs 上游 2,350,355,613 B（−14.184%），1,111 胜 / 28 负 / 0 正确性失败；原生 1,006 = QP 449（−12.168%，447 胜）+ QNC4 557（−15.888%，541 胜）；转换 133（−19.202%，123 胜）；派生 898 项 1,258,944,777 B（4.1039 bpp）；444 单调 522,141,951 < 627,084,216 < 958,362,300，YUVA 526,627,097 < 631,860,561 < 965,086,381。
- 未改冻结源码；未 git add/commit/stage；未启动静默窗口/计时。待向 lead 报告并 complete task-118。
