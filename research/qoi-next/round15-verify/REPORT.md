# round15-verify REPORT（verify15 独立复核）

- 树/任务：`tree-21b19fe07dab03c8` / `verify15` / 共享 `task-88`；工作树 `feat-qoi-next`，基线 HEAD `15b9eee`。
- 写入 scope：`research/qoi-next/round15-verify/` 与 ignored `bin/qoi-next-research/build-verify15/`。仅只读输入；未修改实现者目录、未触碰用户 staged 的 `research/qoi-next/bench-rounds/`、未 `git add`/`commit`/stage。
- 独立原则：不复用实现者测试输出当独立证据；自行编译/编写探针、独立复算。性能数字凡非 gate15 最终静默窗口者一律只作筛选；本报告不启动全量计时，不独立重跑 gate15 计时。
- 状态：**最终版（所有工作流复核完成）**。gate15 最终 GA 静默窗口已完成（04:17:57–04:45:49，39 suites/726 samples）并被独立复算；eng15/fastpath15/exp15/repeat15/ref15 终稿均已审阅。结果摘要见 [summary.json](summary.json)，证据文件在 results/。

## 0. 当前结论摘要

| 工作流 | 复核状态 | 独立证据要点 |
|---|---|---|
| negative14 勘误 | **通过** | 原测试副本 exit=1（UBSan line63: shift exponent 32）独立复现；加 `i<32` 守卫后 4498/0 exit=0；geom13 10592/0、failalloc 346/0 exit=0；c99ref14 REPORT/日志已如实勘误、初始 exit=1 日志保留 |
| c99ref15 | **通过** | 头 SHA `18cbf01b…c295`；800 counted；只读 32 项 CRC 表（常量独立推导一致、zlib 1291/1291、对象 .data/.bss=0）；三套 ASan/UBSan+O2 10592/4498/346 全 exit=0；与 c99ref14 全量 675 项（固定29+旧四646）逐字节一致并双向回放；REPORT 哈希 19/19 |
| gate15 预注册/清单 | **通过** | 冻结先于任何计时；4 overall+30 类+5 holdout，类目分区穷尽互斥；阈值/CI/复跑/逐流/Alpha/800/LZ4 非门槛/参考-工程分列与用户口径一致；manifests 与 prereg 0 差异 |
| gate15 最终计时/验证 | **通过审计（结论 FAIL）** | 独立复算 39 suites/726 samples/156 cells：所有配对中位、CI(10k seed 20261515)、状态、缺失、尺寸、alpha、LZ4 记录与报告 0 差异；verdict=FAIL（预注册两候选都判）且按 lead 政策工程实现为主体亦 FAIL：eng15 整体 0/8（R 0.2802–0.5256）、category 5/60、holdout 2/10；ref15 0/8、2/60、0/10；逐流 649/665 胜/16 败（两候选流相同，+80,101 B）；alpha 285/285；C99 ref 800；LZ4 仅记录；0 RERUN；quiet/GA 已核 |
| repeat15 | **通过（模型/原型边界已核实）** | 16/16 流与 c99ref15 现编逐字节一致；parser 回放 16/16；我独立重算 repeat 上界 16/16 一致；独立重实现 S2b 行向模型 16/16 与报告一致（BearSheet 32,442.625 B）；QNRB 原型 231,257 B / SHA 8cf7f09f… / 16/16 回环；报告明确不满足逐流门槛、不建议改标准 |
| fastpath15 | **通过（终稿已审；筛选非验收）** | 预注册 SHA 匹配且早于测量；我重编扫描器重跑 i420_strat 与发布 CSV 525/525 字段一致；8 集聚合与 totals 一致；mismatch=0；62 行等价全等；从 ignored 原始 CSV 独立重算 §5 全部中位/instr/B 与报告一致；bit I/O 主因、packed 单独无稳定收益；仅 1 处文档把实际 CPU8 写成 CPU6 |
| exp15 | **通过（实验边界诚实；筛选非验收）** | 独立格式非 QNC2；8 文件哈希/verify_final 与报告一致；我独立重跑 192 合成 + 25 实流 O2 与 ASan/UBSan 全 0 失败（29,708,818 B）；24/25<QOY3、hphoto01 失败；仅一处“配对/比值”用中位数之比（0.902/0.905 vs 配对 0.827/0.915），结论不变 |
| eng15 | **通过（冻结头）** | 冻结 `c9612a5a…`；我独立 706/706 字节等价+双向回放（675 old/fixed + 31 holdout/new4）、三套测试 10592/4498/347 O2/SAN exit0、PROVENANCE 13 插件+驱动+变体头哈希、v2→final 仅一行 const 且重编 .so 逐字节同、默认构建 .data/.bss=0；筛选仍远未达上游（且以 gate 最终为准） |

## 1. negative14 修复的独立复核

- 以 `research/qoi-next/c99ref14/qoi_next.h`（SHA-256 `fb08f73331a53f7501de76fbb7b6da90c7cc20dab1a40450253e7e896ba7917f`，未改）与原始测试副本，使用与 `run_all.sh` 相同的 ASan/UBSan 参数与运行环境变量独立编译运行：
  - 原副本 **exit=1**：`tests/negative14.c:63:47: runtime error: shift exponent 32 is too large for 32-bit type 'unsigned int'`（UBSan；ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1）。证据 [results/negative14_before_sanitizer.txt](results/negative14_before_sanitizer.txt)。
  - 仅加 `i < 32` 守卫的独立副本：**4498 checks / 0 failures，exit=0**；几何 **10592/0 exit=0**；failalloc **346/0 exit=0**。证据 [negative14_guarded_sanitizer.txt](results/negative14_guarded_sanitizer.txt)、[geom13_reuse_sanitizer.txt](results/geom13_reuse_sanitizer.txt)、[failalloc_sanitizer.txt](results/failalloc_sanitizer.txt)。
- c99ref14 的修订复核：`tests/negative14.c` SHA `62de4b98d5403eafb72a7c2e65ee1c5dd50c302a6f0544deb732c9ee7905705c`（与 c99ref15 副本相同）；原始失败日志保留为 `results/negative14_sanitizer_initial_exit1.txt`（137 B，SHA `aa107c94…a4cc`）；`results/negative14_sanitizer.txt` 已刷新为 4498/0 + exit=0；`REPORT.md` 在 §0 勘误/§1 表/§4.4/§8 哈希表均如实记录原 exit=1、原因、修复与复跑。未发现掩盖失败；`run_all.sh` 非零即退出的行为与我观察一致。

## 2. c99ref15 800 计行只读 CRC 参考候选

### 2.1 身份、计行、来源

- `research/qoi-next/c99ref15/qoi_next.h`：36,260 B，SHA-256 `18cbf01be6021396558c3ecb756147f65ef03cca50276882e0f1b57c9dbbc295`；与只读候选 `bin/qoi-next-research/review-ablation14/split/qoi_next.h` **逐字节相同**（我独立 sha256 比对）。
- 独立计行（我自写 `tools/census15.py`，C 注释剥离后非空白行）：**800 counted**；模块 35+66+274+305+120=800。`wc -l` = 849；项目 count_lines 用 `split('\n')` 含尾空串计 850 physical；同一口径 c99ref14 为 799/848（`wc -l` 847）。硬预算按 counted=800 满足（余 0）。
- 我独立 diff：仅 `qn_crc32` 替换为 32 项 `static const` nibble 表，`qn_raw` 移除，`qn_leb_put`/固定头/CRC 尾改走 `qn_put`/`qn_grow` 预留空间；解码函数、flags 表、语法/操作码未见变更。

### 2.2 只读表与线程安全

- 头内 static 存储全部为 const（`qn_fmts`、`qn_wtab`、`qn_old_magic`、函数内 `static const uint32_t t[32]`）；无 writable static、无懒初始化标志。
- 我以 `gcc -std=c99 -O2 -c qnref.c` 生成的独立对象检查：`.data=0`、`.bss=0`，无头内可写符号（唯一 `d names.0` 来自 `qnref.c` 的 CLI 名称表，不在头内）。头文件实现下每个 TU 私有只读表，无共享写。
- CRC 表 32 常量与独立推导（反射多项式 0xEDB88320 的 16 项 + 高半字节 16 项）逐项一致；编译共享库调用 `qn_crc32` 对 `zlib.crc32` **1291/1291** 一致（空串、`123456789`、0..1024 全长度、1MiB 随机、单字节 0..255 等；结果 [results/crc15_audit.json](results/crc15_audit.json)）。

### 2.3 测试与负向/分配

- 我用 c99ref15 头与 c99ref15 tests 独立重编：ASan/UBSan 与 O2 下 geom13 **10592/0 exit=0**、negative14 **4498/0 exit=0**、failalloc **346/0 exit=0**（日志 [results/c99ref15_*](results/)）；flags 扫描 8 个接受值与 c99ref14 相同。
- REPORT 哈希表 19 项文件大小/ SHA-256 全部核对一致（0 不符）。REPORT 明确无性能计时、未复跑派生新四布局 646、预算余 0。

### 2.4 与 c99ref14 线格式逐字节一致（独立全量）

- 我编写 ctypes 进程内探针（[tools/wrap_qn15.c](tools/wrap_qn15.c)、[tools/equiv_eng15.py](tools/equiv_eng15.py)）同时加载 c99ref15 与 c99ref14 头编译的公共 API，对 **675 项**（固定 29 = RGB7+RGBA7+I420 8+YUVA7；旧四 646 = RGB59+RGBA148+I420 306+video14+YUVA119）逐项：编码字节相等、两版本解码同一流均逐字节回原 raw、format 正确。结果 **675/675 通过，0 失败**（[results/equiv_ref15_vs_ref14.json](results/equiv_ref15_vs_ref14.json)、[equiv_ref15_vs_ref14.csv](results/equiv_ref15_vs_ref14.csv)）。
- 早先的 subprocess 版独立运行也跑完 675 项进度均 0 失败，但收尾 JSON 序列化 bug 丢失结果（已修复并改用进程内版留证）；以落盘结果为准。
- 备注（非功能缺陷）：c99ref15 头首行注释仍写“c99ref14 candidate”；文件顶注释不计行、不影响线格式，但作为“新参考候选”标识可读性略差。另 physical 口径建议后续明示。

## 3. gate15 预注册、清单与口径（最终计时前审计）

### 3.1 冻结先于测量

- `PREREGISTRATION.json` frozen_at **2026-12-29T03:39:57+08:00**；`PREREGISTRATION.md` 239 行；`frozen_manifest.json` recorded_at **03:46:32**，含 44 个文件哈希（PREREG.md `fdcdd299…`、JSON `0d410190…`、suites/current_gap/prereg_stats、30 类 + 5 holdout + 4 overall manifests）——我独立复算 **44/44 匹配**。截至冻结时无 raw_samples/final_runs/ga_message/quiet 等计时产物。
- 预注册声明 post-hoc 规则：任何类目/条目/阈值/统计/holdout 改动必须重新冻结并重测；候选头变化需重冻结或标 invalid 重测。

### 3.2 类别与 holdout 固定性

- 4 布局 full 集：RGB 59（4 类：photo24/game16/ui_screen16/window3）、RGBA 148（11 类）、I420 320（7 类）、YUVA 119（8 类）；共 **30 类**，全部按 item ID 列举。
- 我独立核对：每布局类目并集=full manifest 全部条目、两两不交、计数与 raw 字节和与 manifest 精确一致；所有 full manifest SHA 与 prereg 声明一致；5 个 holdout（newdata14 RGBA/YUVA 各 8、BearSheet RGBA/I420/YUVA 各 1）条目与 raw 字节/记录 SHA 一致；gate manifests（40 文件：4 overall+30 cat+5 hold+suites.json）与 prereg **逐项 0 差异**。
- 类别来源：`freeze_prereg.py` 用显式 `CAT_MAP` 把 perf14 manifest 的源类别映射/聚合为 gate 内容类（`round8_alpha` 3 项按 id 分到 window_screenshot/game_screenshot）。RGB24 与 I420（screen→ui_screen）与 manifest category 一致；RGBA/YUVA 是预注册的聚合语义组（如 r10a00..28→character_art、r10a29..58→reaction_small 等），不逐字等同原细分类但映射在测量前固定、可追溯；非按结果挑选。
- 口径提醒（非违规）：类别聚合相对 perf14 细分类更粗；`raw_share` 不等权（如 RGBA reaction_small 0.54%、YUVA 0.57%；RGB/I420 window 1.12%/1.86%），故整体加权与分类结果可能不同，报告必须并列。
- **门槛主体口径（lead 2026-12-29 确认）**：预注册已冻结“两候选（正式参考+工程）都按吞吐/尺寸等门槛计算”，不可事后修改冻结内容；按用户政策解释，**吞吐硬门槛的验收主体是工程实现**，正式 C99 参考只作对比/800 行/码流等价列报，不应因参考自身速度被混同为工程门失败。终版 gate 报告必须逐候选给出结果，并明确上述两点；当前两候选吞吐均远未达且逐流尺寸已 FAIL，故总判定不受影响；下一轮可修订预注册。我的独立复算同样逐候选列报，不把参考速度当工程门结论。

### 3.3 门槛/统计/复跑/分列（与用户口径对照）

- 整体：每布局编码、解码 candidate/upstream 配对吞吐中位 R>1.0；gate 进一步要求 CI lower>1.0（比用户“严格>上游”更严的认证规则）。类/holdout：R≥0.95（耗时 ≤1/0.95），且 CI lower≥0.95。逐流：主 full 集与 holdout 每条完整流 candidate bytes 严格 < 上游（QOI C RGB/RGBA；QOY3 e2e I420；QOY4 e2e YUVA）。Alpha：RGBA/YUVA 全条目逐字节回放、flags 0x24/0x15、全分辨率 A、隐藏颜色保留（记录隐藏统计）。C99 参考 ≤800 counted。LZ4 Fast 独立记录、**非**门槛；不新增操作码；排除 prealloc/SIMD/CUDA/I422/I444。
- 参考/工程/上游分列：ref15、eng15、qoi_c/qoy_e2e 各有独立 label 行；上游按布局配对；LZ4 只在 4 个 overall suite 加测。
- 统计：同 suite 同轮配对 R=MB/s(cand)/MB/s(up)；中位数 + 10000 次 bootstrap 95% CI（seed 20261515）；初测 n=3；点估计已失败侧直接 FAIL 不复跑；CI 跨阈值 +5 再测（最多 13 轮）合并；不剔除样本。
- 测量协议：perf14 driver 只读复用（g++ -O2 -std=c++14；插件 gcc -O2 -std=c99，无 SIMD/march）；public 整图 API；CPU6 单线程；overall target_ms=1/warmup0、类/holdout target_ms=100/warmup100；seeds 1511–1549（suites.json 记录）；最终计时须 lead 确认静默并 GA（run_gate.py 强制 `--go` + 非空 GA 文件 + `check_quiet.sh` 前后快照）。
- 我审阅了 `run_gate.py/verify_gate.py/analyze_gate.py`：run_gate 在启动前核对 candidate header SHA==build_info 与 prereg freeze，否则 REFUSED（防旧 build 计时）；verify_gate 默认 overall+holdout、核对上游 anchors、逐流尺寸、alpha 与 flags、roundtrip（perf_driver own_public_ok 为解码输出==raw 的逐字节比较）；analyze_gate 的 cell_status/verdict 与预注册公式一致。最终结果将用我的 `tools/audit_gate15.py` 从 raw samples 独立复算。

### 3.4 先验与已确立的 stream_size 失败（非计时）

- 既有 perf14/round14 数据（我独立复算）：RGB59 逐流 0 失败（total 373,122,995 < QOI 445,288,855）；RGBA148 **1 项失败** `r11a10` 1,625 vs QOI 1,588（+37）；I420 320 逐流 0 失败（合计 618,922,107 < QOY3 782,840,259）；YUVA119 **13 项失败**（合计 +14,116 B）；newdata14 RGBA/YUVA 各 8/8 胜；BearSheet RGBA 242,357 < QOI 287,187 胜。
- gate holdout verify（ref15+中间 eng15，非最终）实测：BearSheet **I420 203,325 > QOY3 170,480（+32,845）**、**YUVA 262,061 > QOY4 228,958（+33,103）** 均 loss；newdata14 逐流全胜；上游锚点全部精确一致。overall_rgb24 verify（eng v2 99c54813）177 行、59/59 胜、roundtrip 0 失败。
- 结论：按预注册 `stream_size` 准则，**gate15 不可能 PASS**（最终判定至少 FAIL；若最终计时/verify 未完整则为 INCOMPLETE，但已有实测失败项存在时按规则为 FAIL）。不得提前验收；最终仍须完成全部 39 suites 计时与最终冻结头的全量 verify。
- 另外：gate15 在迭代中发现中间 eng15 快照（51e69959/c3bd83fc）在 overall_rgb24 `r8win00` own public decode 失败（编码流相同 1,076,600 B，解码 1,383,654 字节差异；首差 raw offset 5166）；v2 99c54813 修复并通过 overall_rgb24 verify。这证明最终冻结头后必须重编+重跑 verify。

### 3.5 协调风险（已向 gate15/lead 报告）

- eng15 头在 gate15 build 后多次变化（c4ce→0edce→e469→99c54813→c3bd83fc→c9612a5a…）；gate 的 build_info/verify/line_count/analyze 一度互相不一致；run_gate 的 header 校验会阻止用旧 build 计时，但**最终必须按 eng15 凍结头重编、重跑 count+verify（4 overall+5 holdout，alpha=285）+analyze**，否则 verify_current/build_current 会为 false → INCOMPLETE。
- 结论：预注册/口径/清单/静态门槛审计通过；最终数字待最终计时与最终 build 落盘后复算（见 §6）。

## 4. repeat15（Alpha 重复结构）复核

- 我独立重编（c99ref15）16 条失败集 YUVA 流并与 `build-repeat15/streams/*.yuva.qnc` 逐字节比较：**16/16 一致**，且大小/SHA 与 `build-alpha14/items.tsv` 期望 16/16 一致。
- 用只读 alpha_ledger 解析每条流：raw 回放 **16/16 相等**（说明位级解析与块/行账一致）；我独立从 ledger tokens/blocks 重算 `repeat_upper_bits = zero_bits + tag0_left_bits + tag0_up_bits` 与 `scheme_summary.csv` **16/16 一致**。
- 我按 REPORT §4.2 定义**独立重实现**行向 S2b 常量区域模型（未复制其脚本）：16 项 `s2b_saved_bits` 与报告 **全部一致**；BearSheet = **259,541 bit = 32,442.625 B**（Y 11,579.875 / U 4,239.25 / V 4,251.625 / A 12,371.875 B）；与 33,103 B 差额仍差 660.375 B。
- 算术核对：BearSheet repeat_upper = 308,519 bit = 38,564.875 B；S2a 7,934.5 B；S2b 32,442.625 B；S2b+S3（零协调全共享模型）33,932.25 B（仅比 delta 多 829.25 B）；QNRB 原型 231,257 B（SHA `8cf7f09f47c71606d6b4bd9d3dec211a1359eb957f65b86f54353926bff8a7fd`，magic QNRB）、16/16 回环、实际省 30,804 B（仍 +2,299 B 大于 QOY4）；报告已明示 S2b+S3 的 102.5% 依赖未计入的跨平面零协调假设，显式 Y+A 表净 −121.125 B，不作为可实现结论。
- 报告结论（不改标准/不加正式操作码；本轮 800 行参考仅余 0–1 行不可容纳；仅失败集 16 项、非全量回归；QNRB 不是 QNC2、未经独立第三方解码/全量负向；无吞吐计时）与证据一致。我的复核确认其“模型/原型/正式”分列与边界诚实，未把模型当实测。
- 小问题：repeat15 导入 `research/qoi-next/round14-alpha/scripts/alpha_ledger.py` 产生了未跟踪的 `research/qoi-next/round14-alpha/scripts/__pycache__/`；未 staged，但建议清理/后续用 `python3 -B`（我自己的脚本已用 -B）。

## 5. fastpath15（至本稿已核实部分）

- 预注册：`PREREGISTRATION.md` SHA `b829f3b3…8f47` 与其 `.sha256` 一致；mtime 03:38:58 早于 coverage 结果（03:46+），冻结先于覆盖测量；§条件/分母/平手/优先级定义详细。小缺口：PREREGISTER.md 引用 `prereg_freeze.json` 但当前目录无该文件（仅有 .sha256），建议补或改文字。
- 我独立重编 `tools/scan_fastpath.c` 并重跑 `i420_strat`（25 项）：生成 25 行，与发布 `coverage_by_item.csv` 的 25×21=**525** 个对应字段完全一致（0 mismatch）；我按 set 聚合 `coverage_by_item.csv` 对 `coverage_totals.json` 8 集所有可比字段和为 0 差异；C4/C2-Y/packed 的 mismatch 列合计 0。
- 覆盖要点（报告数字，与已核对 CSV 一致）：RGB full repeat 17.97% 组 + up-only 2.19% → 跳过 20.16% 组；RGBA full repeat 53.30% + up-only 2.72% → 56.02%；I420 full 零块 20.18%、C4 有效计划上界 34.3%、残差迭代省 17.74%；YUVA full 常量行 17.77%、零块 51.81%、C4 有效上界 43.5%、gap 剪枝后估长调用 48.9%、残差迭代省 41.4%。
- 报告 §3 模型上界自述（终稿已更新，含检测成本后的**净上界**）：RGB 为负（−1.03~−0.36%）、RGBA +1.40~4.24%、I420 +3.56~4.66%、YUVA +6.08~9.49%；毛上界分别为 0.95–1.62%、4.14–6.97%、5.96–7.06%、12.28–15.68%。明确不是实测加速、需扣检测成本；仍远不足以单独补齐与上游 2–4× 的差距。终稿 §4/§5/§6 已完成（无 TBD），我在 §8 补审。

## 6. eng15（冻结 c9612a5a…）独立复核

- **冻结头**：`research/qoi-next/eng15/qoi_next.h`，SHA-256 `c9612a5a612ce68060e02a6bb4fe038a0e52eb3f5f05020f6fb4485f9c75e721`，64,554 B；我独立计行 **1362 counted**（`wc -l` 1417；项目 split 换行符口径 1418 physical；`count_lines.py` 与我的 census 一致）；不纳入 800 行参考预算。lead 与 eng15 均已确认冻结。

**来源与等价性证据（我实际执行）**
- 来源=review-rate14/combined（SHA `78ae9926…`，我的哈希与 PROVENANCE 一致）+ c99ref15 容器写入 + 本轮等价优化；CRC 保留 combined 的 256 项 `static const` 表（非 c99ref15 的 32 项表）。我核对 PROVENANCE：13 个插件 `.so` SHA、driver SHA `b55ec789…`、combined/pruned/packed/bitio/exact/color 变体头 7/7 全部与磁盘一致。
- 我独立用 ctypes 公共 API 对 **ref15 vs eng15** 逐项比较：旧四+固定集 **675/675**（fixed29 29 + old646 646）与 holdouts/new4 **31/31**（newdata14 RGBA/YUVA 8+8、BearSheet RGBA/I420/YUVA 1+1+1、new4 RGBA/I420/YUVA 4+4+4）——**706/706** 编码字节与 ref15 完全相同、两版本解码同一流均逐字节回原 raw、format 正确；结果 [results/equiv_eng15_snapshot.json](results/equiv_eng15_snapshot.json)、[equiv_eng15_holdouts.json](results/equiv_eng15_holdouts.json)。另 eng15 自验 strat 101×9 label/new4/bear/full 646（2892 verify rows，0 流差异）与我的结果方向一致。
- `eng_v2` 快照（99c54813）与冻结 c961 的 diff 仅 1 行：`qn_gw_put` 形参去掉 `const`；我用两版头分别重编 perf_qn_plugin 得 **逐字节相同的 .so**（我编的 SHA `b1c27779…`，两版相等；官方 eng.so `6e93f790…` 亦与 v2 同），因此 gate15 早先 v2 的 9-suite verify 在代码生成上等价于冻结头；最终 gate verify 已按 c961 重跑（见 §3.5/§9）。
- 我以最终头独立重编并运行三套 C 测试（O2 与 ASan/UBSan，`-Wpedantic -Werror`）：geom13 **10592/0**、negative14 **4498/0**、failalloc **347/0**（多 1 项来自工程路径额外分配点），全部 exit=0；证据 [results/eng15_snapshot_*](results/)。
- 默认构建静态存储检查（我编 TU + nm/size）：`.data=0`、`.bss=0`、无 writable 符号；头内唯一可写 `qn_pstat[8]` 仅在 `#ifdef QN_PROBE_COUNTERS` 下（计数构建，不用于 gate 计时）；CRC 256 表、`qn_cost[256]` 等均 `static const`；参考的 32 表并发只读诉求不被工程头破坏（工程另用 256 只读表）。
- 工程候选**未**采用 c99ref15 的 32 项表；也未跑素材派生新四布局 646 条（仅合成/负向覆盖），未对实流跑 sanitizer，未做 SIMD/CUDA/新操作码 — 与报告 §6 限制一致。

**筛选计时（CPU10、非独占、短轮）**
- eng15 REPORT 明确标注筛选：main 5 samples（target 90/warmup 40/seed 1495）、strat 3 samples；CPU10；loadavg 2.8–3.5，期间他 agent driver 占用 CPU6/8/9。我核对了 `bench_<layout>_<main|strat>.csv` 原始行（cpu=10、hw_ok=1、rounds 与 seed 一致）与 `bench_summary_all.json/.txt`，报告表格数值与 CSV/JSON 一致（eng/pruned/upstream 比值均用逐轮配对中位，如 main RGB 编 1.679、解 1.528）。
- 关键数字（筛选，非门槛）：eng 相对上游 main 编/解 = RGB **0.398/0.546**、RGBA **0.745/0.735**、I420 **0.337/0.432**、YUVA **0.625/1.548**；strat = **0.413/0.531、0.483/0.528、0.306/0.384、0.306/0.577**。YUVA main 解码 1.548 与 strat 0.577 方向相反，报告已披露、不据此宣称过门；所有策略均未达“整体 >1 / 场景 ≥0.95”。
- 相对 pruned 的筛选提升：main 1.204–2.494×、strat 1.272–1.975×（编/解四布局）；eng/combined：strat I420/YUVA 编码 0.980/0.960（3 轮非独占，非显著），解码 1.118–1.199。报告如实说明不能判定回退。
- 消融归因引用 fastpath15 I420 2×2（CPU8，非独占；strat 3 轮/full 单轮）：bit I/O 是主增益（strat 编 1.58–1.71×、解 1.64–1.80×）、packed 单独约 1.04× 编/0.94× 解（full 单轮编 1.10×），与 review-rate14 小集 0.906× 一样不支持单独采用 packed。我核对了 `fastpath15/results/ablation_summary.csv` 数值（见 §8）。
- 结论：eng15 输出字节与 c99ref15/ref14 一致（706/706 独立）、测试通过、报告诚实区分筛选与验收；**工程候选仍远未达用户吞吐硬门槛**（最终 gate 为准），其价值是相对 pruned 的 1.2–2.5× 等价优化，不是达门。

## 7. exp15（独立实验格式 EX15，I420-only）审阅

- 性质：私有位流（magic `EX15`+w/h+CRC32，16 样本块+1 位预测器+4 位标签+固定宽度/escape/sparse/行 fast/长零 run），**不是 QNC2、未改正式语法/规范/操作码**；代码哈希 8 项与 REPORT §8 全部一致（ex15.h `bb4d6d2a…`，732 行等）。
- 我独立重编重跑（最终头/测试）：`tests_ex15.c` **192 synthetic cases / 0 failures**，`real_check` i420_strat 25 项 **25/0，stream_bytes=29,708,818**；O2 与 ASan/UBSan（detect_leaks=1、halt_on_error=1）均 exit=0（[build-verify15/exptests]）。`results/verify_final.json`：25 项、0 failures；8 label 总字节与报告 §3 逐项一致：ex15 29,708,818（vs QOY3 −4,040,379/−11.97%，**24/25 逐流严格小**；vs QNC2 combined +2,464,169/+9.04%）、nosplit 31,036,278（14/25）、norow 29,725,827（24/25）、nolang 30,124,901（20/25）、plain 31,666,515（10/25）；唯一 QOY3 失败 hphoto01 78,012 vs 74,142（+3,870 B）。
- 计时为 **CPU9 非独占短筛选**（报告明确）：我核对原始 `build-exp15/run_time_v9clean/raw_samples.csv` 24 行（cpu=9、hw_ok=1、seed 1595、target 60/warmup 20）、v9screen 32 行（cpu=9、target 40/warmup 15）；JSON 中位 MB/s、instr/B、cycles/B 与报告 §5 表一致（ex15 289.20/423.35 MB/s、25.48/14.86 instr/B；QOY3 320.77/467.77、19.33/17.00；qn_combined 107.58/148.37、84.46/43.66；nosplit 356.48/442.88）。
- **发现一处口径 nit（不改变结论）**：REPORT §5.2 的“配对/比值”写 ex15/QOY3 **0.902× 编、0.905× 解**，这是“中位数之比”（289.20/320.77 等）；同 JSON 的逐轮配对比值中位实际为 **0.8273 编 / 0.9150 解**（nosplit 报告 1.111/0.947 vs 配对 1.118/0.974；ex15/qn_combined 报告 2.69/2.85 vs 配对 2.733/2.885）。方向与“未达严格>上游”的结论不变（配对下编码更差），但建议报告改用配对中位或明确标注，以免与 gate 的配对口径混淆。
- 边界诚实：仅 i420_strat 25 项（非 full 320、无 RGB/RGBA/YUVA）；非独占 loadavg≈3.2–3.9；无 CI；CRC 未与 zlib 对拍；CRC 表懒初始化非线程安全（报告声明）；无全量 fuzz/截断矩阵；未做单变量“仅批量位 I/O”计时（归因限制已写明）。结论是“新块语法+批量位流把指令差距消掉大半，但字节/吞吐不能同时过门槛；是否标准级重构由 lead/用户决定”，未宣称达标。

## 8. fastpath15 终稿审阅

- 终稿 34,075 B（04:18:30），无 TBD；预注册 SHA `b829f3b3…8f47` 与 .sha256 一致且 mtime 03:38:58 早于全部覆盖/计时；小缺口：`PREREGISTRATION.md` 正文引用的 `prereg_freeze.json` 不存在（仅 .sha256），不影响冻结事实。
- 我已核实：扫描器重编重跑 i420_strat 与发布 CSV 525/525 字段一致；聚合与 totals 8 集一致；mismatch 列总 0；`equivalence_summary.csv` **62 行 all_equal=True（0 失败）**，含 i420_full320 320/320（6 变体）、各 strat/full、以及 fpyuv/fpyuv_c4 在 i420_strat 25/25、yuva_strat 32/32 和 synth i420/yuva 各 105/105；流总字节与 perf14/yuva11 记录一致（i420 full 618,922,107；yuva full 21,851,087）。
- 我从 ignored 原始 `screening_*.csv` 独立重算：i420_full encode（单轮 CPU8 seed1518）pruned 57.86、bitio 100.57、exact 100.10、packed 63.50 MB/s；full decode pruned 83.25、bitio 149.18、exact 151.46；i420_strat seed1515（3 轮 CPU8 target60/warmup50）pruned 66.53/88.25、packed 68.96/82.65（1.04×/0.94×）、bitio 105.23/150.79（1.58×/1.71×）、exact 109.17/145.05、combined 113.86/158.56；seed1525：pruned 71.22/92.23、bitio 127.32/164.85、packed 72.43/90.64、exact 122.65/160.52、fpyuv 129.23/163.76、fpyuv_c4 137.82/164.58；yuva_strat 3 轮 CPU8：pruned 175.92/348.59、bitio 242.75/426.93、packed 180.45/352.24、exact 234.93/431.21、fpyuv 270.86/453.12、fpyuv_c4 317.36/454.21、qoy 742.45/793.03。**与报告 §5.1/§5.2/§5.3 表格逐项一致**；所有原始行 cpu=8、hw_ok=1、seed/rounds/target 与报告一致。
- 结论支持：bit I/O 是唯一可复现的实质指令削减（I420 full encode 115.94→89.37 instr/B、1.738×；decode 67.88→45.38、1.792×；strat exact≈bitio）；packed 单独指令不变（115.97/109.39/64.33），full 单轮 1.098×、strat 1.053×/1.008×、decode 0.936×/0.995×（decode 同代码同指令）→ review-rate14 的 0.906× 未复现，属噪声/代码布局量级；exact≈bitio（packed 叠加无净收益证据）；fpyuv/fpyuv_c4（A 原型）在 strat 上分别再 +5.4%/+6.7%（I420 enc）、+15.3%/+17.2%（YUVA enc），full 未计时，模型净上界 I420 +3.56~4.66%、YUVA +6.08~9.49%；即使叠加 I420/YUVA 仍仅上游约 0.32–0.36×。**全部为筛选（CPU8 非独占、3 轮/单轮、无 CI），非 gate 验收**；报告已逐处标注并说明 full YUVA/qoy_full/RGB-RGBA 计时按时间盒跳过。
- 检测微基准（我读 CSV）：YUV 检测≈10.57 ns/块（full）、loop 2.36 → net 8.20 ns/44.70 instr 每块；RGB 检测 10.75 ns/66.27 instr 每 ~8 像素组（net 7.56 ns/46.25 instr）；plan_ul：ref 97.1 ns/1070 instr、base 40.7/377、packed 36.2/387、C4-only 13.1/115、hybrid 37.7/366（i420_strat；C4 命中 1.55M/4.44M≈35%）；YUVA strat C4 命中 0.61M/0.98M≈63% 且 hybrid 27.3 ns vs base 40.6。报告据此得出 packed 孤立 plan 不慢、C4 高命中时有正收益、full 净上界有限（I420 ~2%、YUVA ~4.5% C4 分项）——与 CSV 一致。
- **小瑕疵（非结论）**：REPORT 中 CPU 描述不一致——实际筛选为 **CPU8**（run_screening.sh `FP_CPU=8`、原始 CSV cpu=8、§4/§5 标题亦写 CPU8），但 §0 口径、§3.2、§6.3、§7 命令注释、§8 多处仍写 “CPU6 pin/空窗”（应为 CPU8；CPU6 留给 gate）。建议作者统一为 CPU8，避免方法学误读。其余边界（只旧四布局、无 full YUVA/qoy、无 CI、无 SIMD、未改正式实现）如实。

## 9. gate15 最终验收（GA 静默窗口）独立审计

- **窗口与产物**：lead GA（GA 文件 04:17:55；quiet BEFORE 04:17:56）→ `run_gate.py --window all` 39 suites 串行，最终计时窗口 **04:17:57–04:45:49**（suite elapsed 合计 1,669.1 s = 27.82 min；raw file 写入 04:21:47…04:45:46 + 2.67 s）。`results/raw_samples/` 39 个 CSV、**726 行**（overall 4×24=96；category 30×18=540；holdout 5×18=90；rounds 0/1/2 各 242），全部 `cpu=6`、`hw_ok=1`、`mode=public`，每 suite labels 精确为 ref15/eng15/上游（overall 另加 lz4_fast），seed/target/warmup 与 suites.json 一致、每轮 order 为 0..jobs-1 置换、mbps=passes×raw_bytes×1000/elapsed_ns 逐行成立。
- **冻结/hash**：PREREG.md `fdcdd299…`、JSON `0d410190…`、frozen_manifest（mtime 03:46:33，44 文件）哈希全匹配且未变；build_info（04:11:29，真实路径）ref15 `18cbf01b…`/eng15 `c9612a5a…` 与当前头一致；插件 SHA（ref15.so `30eb3924…`、eng15.so `b1c27779…`、qoi_c `7f67becf…`、qoy `979012cc…`、lz4 `fd85f82a…`）、driver 源 `07044314…` 与报告相符。run_gate 启动时做候选头/frozen 校验。verify_summary（04:15:56，eng c961）9 suites/1,995 行/0 失败、alpha 285/285、ref/eng 665 条流逐字节相同、anchors 9/9 精确+perf14 逐项 0 mismatch、strict_size 32 行（16 条目×2 候选）。
- **独立复算**（我的 `tools/audit_gate15.py`，从 raw_samples/stream_sizes/verify_summary 重算；[results/gate15_audit.json](results/gate15_audit.json)）：**156 cells 全部重算，0 problems**——逐 cell 配对 R（同 suite 同轮 MB/s 比）、中位数、bootstrap 95% CI（10,000 次、seed 20261515、百分位线性插值）、n、状态与 `gate_matrix.csv` **逐项一致**；无缺失 cell；`0 RERUN_REQUIRED`（点估计失败侧直接 FAIL；9 个点估计通过单元 CI 下界均达标；无点估计失败但 CI 跨阈值的单元）；点估计通过单元=9（7 category + 2 holdout）。`strict_size` 我由 stream_sizes 独立重算的 32 行与 verify_summary/size_failures 完全一致；ref15 与 eng15 在全部 39 suites 的每条流字节均相同（0 差异）。
- **终局**：`gate_status.verdict=FAIL`（我按预注册规则重算亦 FAIL）；measured=39 suites；build_current/verify_current/alpha_pass/reference_line_pass 均 true；strict_size_pass=false（32 失败行）。
  - **整体（8 布局×操作/候选）**：ref15 0/8 通过，R=0.1214–0.2849；eng15 0/8 通过，R=0.2802–0.5256（最高 YUVA 解码 0.5256，CI [0.4436,0.5416]）；全部 CI 上界<1。R 与 CI 逐项见 gate 报告 §1 / 我的 json。
  - **固定类别（30×2×2=120 单元）**：ref15 2/60 PASS（仅 YUVA ui_system 解码 R=2.849、YUVA icon_illustration 解码 R=1.064）；eng15 5/60 PASS（RGBA ui_system 编/解 1.579/1.787、YUVA ui_system 编/解 1.196/4.495、YUVA icon_illustration 解码 1.645）；全部 4 布局 window/window_screenshot 16/16 FAIL；其余 110+ 单元 FAIL（最接近阈值：eng15 RGBA icon_illustration 编 0.870 CI[0.7917,0.9359]、解 0.785；ref15 最大失败 0.671）。
  - **holdout（5 块×2 操作×2 候选=20 单元）**：ref15 0/10 PASS（R 0.119–0.692）；eng15 2/10 PASS（仅 BearSheet I420 解码 1.1292、BearSheet YUVA 解码 1.0893；BearSheet RGBA 解码 0.9378<0.95 FAIL；newdata14 RGBA/YUVA 8 个单元 0.352–0.577 全 FAIL）。
  - **逐流尺寸**：两候选各 649/665 胜、16 败（+80,101 B）：RGBA r11a10 +37；YUVA 13 项 +14,116；BearSheet I420 +32,845；BearSheet YUVA +33,103。失败为 QNC2 比特流本身相对 QOI/QOY 的缺口，非 ref/eng 实现差异。
  - **Alpha**：285/285（RGBA 157、YUVA 128）raw 结构+逐字节回放+flags 0x24/0x15 通过；alpha-zero 119,900,456、隐藏非零 RGB/Y 96,335,486、隐藏 chroma 14,775,532 与 alpha_stats.csv 一致。**C99 参考** 800 counted（我独立 census=800；eng 1362 不纳预算）。
  - **LZ4 非门槛**：只出现在 4 个 overall suite（24 条记录），仅独立记录、未进入任何 pass/fail；LZ4/候选约 3.6–18.3× 更快（编/解），LZ4/上游 1.5–6.8×；与报告 §6 表 24 个数值逐项一致。
- **口径（按 lead 04:06/后续说明）**：预注册把门槛同时施加给 ref15 与 eng15（已冻结，不可事后改）；按用户政策解释，**吞吐/场景硬门槛验收主体是工程实现**，正式参考只作对比/800 行/线格式等价列报。工程实现 eng15 的硬门槛结论：整体 0/8、类别 5/60、holdout 2/10、逐流 16 败、alpha 通过、C99 预算不适用——**FAIL**；参考 ref15 单列（整体 0/8、类别 2/60、holdout 0/10、同 16 逐流败、800 行通过）不当作工程失败。当前两候选吞吐均远未达且尺寸均 FAIL，故无论按预注册还是按政策解释，总判定均为 **FAIL**；下一轮可修订预注册 applies_to=engineering-only。
- **quiet/无污染**：quiet BEFORE 04:17:56 loadavg 1.07/2.33/2.95、CPU6 4%（runner 启动）；AFTER 04:45:46 loadavg 1.00/1.03/1.35、各 CPU 0–4%；39 suite 边界的 1-min loadavg 1.00–1.25（5-min 值起点 2.33 为窗口前残留）；无外来 perf_driver/重进程记录。**exp15 v9quiet**（04:17:31–04:17:46，14.93 s，CPU6）在 gate BEFORE 前 10 s 结束，无重叠，报告已披露；我核对其 run_info 与时间一致。所有其他工作流在窗口内停止重 CPU（我在窗口内只做文件读取/轻量推导，未跑计时）。**限制**：WSL 无锁频、n=3、窗口前后存在前序活动残留 loadavg，不能声称绝对零背景噪声；但所有失败单元距阈值远（eng 最高 0.526），结论不受影响。
- **报告声明核对**：gate REPORT 的 §0/§1/§2/§3/§4/§5/§6/§7 关键数字（整体/类别/holdout 表、通过单元值、极值 0.870/0.785/0.671/1.064、+80,101 B、649/665、alpha 统计、1,995 verify rows、726 samples、1,669.1 s、LZ4 表、候选/插件 SHA、0 RERUN）经我逐项复算/哈希核对**一致**；判定 FAIL、用户口径说明（§0 line 22 与 §9）均已写入。**我发现 3 处不影响数据/判定的文字计数瑕疵并告知 gate15，gate15 已仅修改 REPORT 文字并修正**（我复核：数据/gate_status/gate_matrix/frozen_manifest 未变，mtime 仍 04:45:56/03:46:33，frozen 44 项 0 mismatch）：①§7 frozen_manifest “46 个文件”→ 实际 files=44（record_freeze.py 打印 len(files)+2 重复计 PREREG md/json）；②§2 “全部 PASS 单元（9 个）”→ 改为 category PASS 7 个（非 FAIL 合计 9 = 7 category + 2 holdout，holdout 2 个见 §3）；③§7 loadavg “1.06–1.25”→ 1-min 实际范围 1.00–1.25（5-min 起点 2.33 为窗口前残留）。

## 10. 最终结论与剩余限制

- 本轮可交付结论：**gate15 未达用户“追平并超过上游”硬门槛，verdict=FAIL**。工程实现 eng15（冻结 c9612a5a）整体编/解吞吐仅上游的 0.28–0.53×（需再削减 47–72% 耗时），55/60 类别单元与 8/10 holdout 单元 <0.95（仅特定 UI/图标与 BearSheet 解码例外），16 条流大于上游（+80,101 B）；alpha 与 C99 800 行通过；LZ4 仅记录。参考 ref15 以 800 行/线格式逐字节等价列报。
- 各支撑工作流已独立复核：negative14 勘误如实；c99ref15 800 行只读 CRC 与 675 项线格式等价；eng15 706 项等价+测试+静态只读；fastpath15 覆盖/消融/检测数据与重跑一致（bit I/O 主因、packed 单独无稳定收益、简单数据快路径净上界有限）；exp15 独立实验未达门槛且边界诚实（配对口径小 nit）；repeat15 模型/原型 S2b 独立重实现一致且不建议改标准。
- 未做/限制：我未独立重跑任何正式计时（仅复算 gate raw samples）；未做跨平台/ARM/Clang；未做完整集 ASan/UBSan（实现者/各报告已列；我仅对 C 合成/负向套件与 exp15 25 项做了独立 sanitizer）；未独立复跑 fastpath15 全 8 集扫描器（仅 i420_strat 25 项字段完全一致+聚合核对）；未独立实现 QNRB 解码器（仅核 SHA/回放 CSV/算术）；未验证 s3 模型（报告本身不采用其为可实现结论）；未审 I422/I444 实流（非本轮固定门槛）；未对 gate 类别做“未见数据”泛化判断（类别为既有完整集固定分组）。
- 推荐：按 gate 报告建议进入下一阶段——优先解决 I420/YUVA 编码吞吐（0.30–0.35）与 I420/YUVA/RGBA 逐流尺寸缺口（BearSheet I420/YUVA 占 65,948 B），保留 window/小占比类别；下一轮预注册可修订 applies_to=engineering-only；任何改动须重新冻结并重测。

## 11. 证据索引（本 scope）

- 结果文件：`results/gate15_audit.json`（156 cells 全量独立复算）、`results/gate15_verify_audit.json`、`results/equiv_ref15_vs_ref14.{json,csv}`（675/675）、`results/equiv_eng15_snapshot.{json,csv}`、`results/equiv_eng15_holdouts.json`、`results/repeat15_audit.json`、`results/repeat15_s2b_recheck.json`、`results/crc15_audit.json`、`results/negative14_before_sanitizer.txt`、`results/c99ref15_*_sanitizer.txt`、`results/eng15_snapshot_*`。
- 工具：`tools/{census15.py,ref15_equiv.py,wrap_qn15.c,equiv_eng15.py,equiv_eng15_holdouts.py,crc15_audit.py,repeat15_audit.py,repeat15_s2b_recheck.py,gate_manifests.py,gate15_verify_audit.py,audit_gate15.py,gate15_final_checks.py}`。构建/日志在 ignored `bin/qoi-next-research/build-verify15/`。
- 未改实现者目录/未 stage/commit；用户 staged 的 bench-rounds 未触碰。旧有用户改动未回退。
