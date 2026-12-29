# 第 3–4 轮整组实测备注（tree=tree-90b8507697b30dc6 / task g2）

- 结果目录：`research/qoi-next/bench-rounds/results/rounds03-04/`（第 3、4 轮同一次 run）
- 实测时间：2026-12-29 02:39 CST（UTC 2026-12-28T18:39:19Z → 18:39:44Z）
- 本报告由 `template/analyze.py --result-dir research/qoi-next/bench-rounds/results/rounds03-04 --round 03-04` 生成（整组表格）；逐轮报告见 `reports/round03.md`、`reports/round04.md`，逐轮备注见 `reports/round03-notes.md`、`reports/round04-notes.md`。

## label / 轮次 / 实现 / 配置

| label | 轮次 | 实现（源目录） | 角色 | 配置 | 支持布局 |
|---|---|---|---|---|---|
| upstream_qoi | 上游 | third_party/qoi.h | 基线 | RGB24/RGBA32，sRGB(0)，per-call malloc | RGB24/RGBA32 |
| upstream_qoy | 上游 | third_party/qoy.h | 基线 | I420/YUVA420P，QOY_FORMAT_YCBCR420A，layout e2e | I420/YUVA420P |
| r03_lean | 3 | lean-tiers | 主实现（必需） | policy=POLICY_2_4_5，decode unpack=SCALAR | RGB24/I420（RGBA32/YUVA N/A） |
| r03_lean_simd | 3 | lean-tiers | 补充变体 | 同源，decode unpack=SIMD | RGB24/I420 |
| r03_shared | 3 | shared-tag | 主实现（可选优先） | mode=MODE_SHARED，slice_rows=0，decode unpack=SCALAR | I420（其余 N/A） |
| r03_shared_simd | 3 | shared-tag | 补充变体 | 同源，decode unpack=SIMD | I420 |
| r04_leanhot | 4 | lean-hot | 主实现（必需） | policy=POLICY_2_4_5，decode unpack=SCALAR | RGB24/I420（RGBA32/YUVA N/A） |
| r04_leanhot_simd | 4 | lean-hot | 补充变体 | 同源，decode unpack=SIMD | RGB24/I420 |
| r04_hybrid | 4 | shared-hybrid | 主实现（可选） | mode=MODE_SHARED245，slice_rows=0，decode unpack=SCALAR | I420（其余 N/A） |
| r04_hybrid_simd | 4 | shared-hybrid | 补充变体 | 同源，decode unpack=SIMD | I420 |
| r04_dict | 4 | dict-opt | 主实现（可选） | dict=DICT_DIRECT_FAST，fifo_lookup=FIFO_LINEAR，simd=true，decode unpack=SCALAR | I420（其余 N/A） |
| r04_dict_none | 4 | dict-opt | 补充配置 | dict=DICT_NONE，其余同上 | I420 |

- 适配器：`research/qoi-next/bench-rounds/adapters/round03/{adapter_lean_tiers,adapter_shared_tag}.cpp`、`adapters/round04/{adapter_lean_hot,adapter_shared_hybrid,adapter_dict_opt}.cpp`；每个实现独立 TU、独立 .so；构建脚本 `adapters/round03/build.sh`、`adapters/round04/build.sh`，产物在 ignored `bin/qoi-next-research/build-bench-rounds/groups/g2/plugins/`。
- 编译：`g++ -O2 -std=c++14 -fPIC -shared -Wall -Wextra -Wno-unused-parameter -I research/qoi-next/bench-rounds/template -I <实现目录>`；补充变体仅加 `-DQNB_LEAN_UNPACK=1` / `-DQNB_SHARED_UNPACK=1` / `-DQNB_HYBRID_UNPACK=1` / `-DQNB_DICT_NONE=1`。未加 `-march=native`、未加 `-mavx2/-mssse3`、未加 `-DNDEBUG`。C++14 为头文件要求。
- **SIMD 口径**：x86-64 基线 `__SSE2__` 被 gcc 预定义，编码器与 `unpack=SIMD` 解码会编译 SSE2 路径；本 run 不是纯标量构建（无额外 ISA 开关）。主 label 的 decode 按任务要求用 `UNPACK_SCALAR`；`*_simd` 补充 label 用 `UNPACK_SIMD`，用于呈现各轮自身基准的 SIMD 解码路径（尤其 lean-hot 的改动只在 SIMD 路径）。

## 环境、验证与数据

- 主机：Desktop-ZgblKylin，WSL2 `Linux 6.18.58.1-microsoft-standard-WSL2 x86_64`，CPU Intel Core i9-9900K @ 3.60GHz，nproc=16；g++/gcc（GCC）16.2.1 20260810；Python 3.14.10；driver 构建于 2026-12-29 02:27:56（compiler 16.2.1）。
- 计时：标准配置 `ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229`，`run_bench.sh` 的 `flock` 串行 + CPU6（`taskset -c 6` 与 driver `sched_setaffinity`）；`run_before` loadavg `1.31 1.68 1.15`，`run_after` `1.26 1.64 1.15`（共享宿主，其他 agent 同时作业）。
- 数据集：固定 29 项全覆盖（RGB24 7、RGBA32 7、I420 8、YUVA420P 7；raw 共 64,503,286 B），`check_manifest.py` 通过。
- 验证：`verify.csv` 137 行数据全部 `status=ok`（0 失败，encode/decode/memcmp 回环通过）；`stream_sizes.csv` 137 行；`raw_samples.csv` 180 行（36 jobs × 5 rounds）；`hw_requested=1`、`hw_available=1`、180/180 `hw_ok=1`。
- 结果目录还包含 `env.txt`、`run_before.txt`、`run_after.txt`、`driver.log`、`summary.json`、`summary.csv`、`REPORT.md`。

## 整组结果速览（median MB/s、相对同 run upstream 配对倍率、bpp）

| label | 轮次 | 布局 | enc MB/s | enc×upstream | dec MB/s | dec×upstream | bpp |
|---|---|---|---:|---:|---:|---:|---:|
| r03_lean | 3 | RGB24 | 1331.25 | 3.076× | 921.67 | 1.544× | 9.2898 |
| r03_lean_simd | 3 | RGB24 | 1394.97 | 3.189× | 1210.65 | 1.929× | 9.2898 |
| r04_leanhot | 4 | RGB24 | 1318.69 | 3.096× | 924.99 | 1.459× | 9.2898 |
| r04_leanhot_simd | 4 | RGB24 | 1343.56 | 3.116× | 1716.30 | 2.729× | 9.2898 |
| r03_lean | 3 | I420 | 1421.96 | 3.473× | 819.56 | 1.595× | 4.6935 |
| r03_lean_simd | 3 | I420 | 1342.31 | 3.260× | 1431.04 | 2.850× | 4.6935 |
| r03_shared | 3 | I420 | 610.52 | 1.497× | 1185.11 | 2.360× | 5.1367 |
| r03_shared_simd | 3 | I420 | 638.95 | 1.555× | 2469.18 | 4.981× | 5.1367 |
| r04_leanhot | 4 | I420 | 1451.68 | 3.522× | 907.46 | 1.849× | 4.6935 |
| r04_leanhot_simd | 4 | I420 | 1429.86 | 3.455× | 1969.76 | 4.212× | 4.6935 |
| r04_hybrid | 4 | I420 | 467.89 | 1.147× | 800.96 | 1.645× | 4.8074 |
| r04_hybrid_simd | 4 | I420 | 467.30 | 1.152× | 1482.30 | 3.008× | 4.8074 |
| r04_dict | 4 | I420 | 1884.18 | 4.692× | 1230.17 | 2.579× | 4.8275 |
| r04_dict_none | 4 | I420 | 2967.14 | 7.140× | 1505.26 | 3.090× | 5.0227 |

基线：upstream_qoi RGB24 enc/dec 425.90/629.96 MB/s（bpp 6.1396），RGBA32 985.23/1841.51 MB/s；upstream_qoy I420 enc/dec 407.96/495.77 MB/s（bpp 3.2986），YUVA420P 762.93/804.25 MB/s。所有本组 label 在其支持布局的 enc/dec 均 5/5 轮快于对应 upstream（详见报告主表 CI）；但码流 bpp 均大于 upstream（lean RGB +3.15 bpp、I420 +1.39 bpp；shared I420 +1.84 bpp；hybrid I420 +1.51 bpp；dict DIRECT_FAST +1.53 bpp、NONE +1.72 bpp）。

## 组内轮次对比点（同 run 按 round 配对，5 轮 MB/s 倍率中位/范围）

| 对比 | 布局/操作 | 配对倍率 | 结论 |
|---|---|---|---|
| r04_leanhot / r03_lean（SCALAR 主口径） | RGB24 enc / dec | 1.034×（0.874–1.080）/ 1.006×（0.878–1.024） | 编码器逐字节相同；SCALAR 解码源码相同；噪声范围，无回退 |
| r04_leanhot / r03_lean（SCALAR 主口径） | I420 enc / dec | 1.014×（0.889–1.024）/ 1.068×（1.027–1.211） | 编码器相同；SCALAR 解码 5/5 略快、幅度小（源码路径未变，instr/B 11.49→10.27），归因于代码布局/噪声层面，不当作 hot-loop 收益 |
| r04_leanhot_simd / r03_lean_simd | RGB24 dec / I420 dec | 1.397×（1.315–1.510）/ 1.390×（1.223–1.655） | 第 4 轮 lean-hot 的 SIMD 热循环内联/RUN/RAW 内联真实收益，5/5 轮更快；编码器相同（0.987×/1.060×，噪声） |
| r04_hybrid / r03_shared | I420 enc / dec（SCALAR） | 0.786×（0.746–0.821）/ 0.658×（0.625–0.746） | hybrid 更慢；instr/B enc 10.48→12.32、dec 8.57→11.67；码流 5.1367→4.8074 bpp（−6.41%） |
| r04_hybrid_simd / r03_shared_simd | I420 enc / dec（SIMD） | 0.731×（0.719–0.814）/ 0.618×（0.515–0.632） | SIMD 对照同样更慢；dec instr/B 3.32→5.92；码流 −6.41% |
| r04_dict / r04_dict_none | I420 enc / dec | 0.659×（0.523–0.702）/ 0.796×（0.761–1.015） | DIRECT_FAST 比 NONE 慢；码流 5.0227→4.8275 bpp（−3.89%） |
| r04_dict / r03_shared | I420 enc / dec | 3.088×（2.653–3.433）/ 0.997×（0.968–1.240） | dict-opt DIRECT_FAST 编码明显更快；decode 与 shared-tag SCALAR 相当 |
| r04_dict_none / r03_shared | I420 enc / dec | 4.917×（4.402–5.067）/ 1.271×（1.184–1.361） | dict-opt NONE 编码/解码都更快；码流 5.0227 vs 5.1367 bpp |
| r04_hybrid / r03_lean | I420 enc / dec | 0.333×（0.318–0.352）/ 0.976×（0.923–1.058） | hybrid 编码约为 lean 的 1/3（instr/B 5.50→12.32），解码相当；码流 hybrid 比 lean 大 161,536 B（+2.43%） |
| r04_dict / r03_lean | I420 enc / dec | 1.325×（1.122–1.572）/ 1.475×（1.398–1.706） | dict-opt DIRECT_FAST 相对 lean 编码/解码更快，码流 4.8275 vs 4.6935 bpp（+2.86%） |
| r04_dict_none / r03_lean | I420 enc / dec | 2.049×（1.889–2.251）/ 1.837×（1.598–2.144） | dict-opt NONE 相对 lean 编码/解码更快，码流 5.0227 vs 4.6935 bpp（+7.02%） |
| r04_hybrid_simd / r03_lean_simd | I420 enc / dec | 0.353×（0.314–0.368）/ 0.971×（0.944–1.208） | SIMD 对照；hybrid 编码慢约 2.8×、解码持平 |

（组内结论以同 run 配对数据与 `results/rounds03-04/raw_samples.csv` 为准。）

## 关键结论

1. **第 3→4 轮 lean 实现无回退**：lean-hot 编码器与 lean-tiers 字节相同（码流字节完全一致）；编码配对数在噪声内（0.99–1.06×）；SCALAR decode 配对 1.006×/1.068×。hot-loop 收益只在 `unpack=SIMD` 路径可见：对 r03 SIMD 解码 1.397×（RGB24）/1.390×（I420），5/5 轮更快。
2. **shared-hybrid（第 4 轮）相对 shared-tag（第 3 轮）是码率/速度权衡**：本 29 项混合数据集上 bpp −6.41%（5.1367→4.8074），但编码约 0.73–0.79×、解码约 0.62–0.66×（对应 SCALAR/SIMD 对照均如此）；同时 hybrid 比 lean 的逐块 {2,4,5} 码流还大 2.43%（说明分组在非 DIFF4 密集内容上会增加开销，与源码报告的内容相关说明一致）。不能把它当成纯提速轮。
3. **dict-opt（第 4 轮）**：DIRECT_FAST 相对 NONE 码流 −3.89% 但编码 0.659×、解码 0.796×（配对中位）；NONE 是混合数据集上最快的编码配置（encoding 2967 MB/s，7.14× upstream）与最快的 dict 解码（1505 MB/s，3.09× upstream）；DIRECT_FAST 编码 1884 MB/s（4.69×）、解码 1230 MB/s（2.58×）。
4. **所有主实现编码/解码相对 upstream 均 5/5 轮更快（支持布局内），但码流更大**：这是 16 样本块、无字典/无 alpha/无 RGB 变换等设计取舍；不同 bpp 对应不同的码流格式，不应拿当前 bpp 下的 MB/s 直接当作同码率质量对比。
5. 本组未发现适配器/验证失败；137/137 verify 行通过，36 jobs × 5 rounds 完成，硬件计数全部可用。

## 异常与限制

- 共享宿主（loadavg ~1.3，其他 agent 同时作业）：CV% 最高 10.9%（r04_dict encode），r04_leanhot 编码 8.0–8.7%；跨轮/跨实现比较用同 run 按 round 配对倍率与 bootstrap CI（2000 次，seed 20261229）。
- 主 label 用 `unpack=SCALAR`；`*_simd` 为补充变体（round 自身基准的 SIMD 解码路径），不是主口径。不能把 `*_simd` 行与主 label 混为一谈。
- 本 run 没有纯标量构建（x86-64 SSE2 基线始终启用编码器/部分解码路径）；与历史数字不可直接比较，只做同 run 对比。
- 仅支持各实现声明的布局子集（lean/lean-hot：RGB24+I420；shared-tag/shared-hybrid/dict-opt：I420）；RGBA32/YUVA420P 为 N/A。
- 第 3 轮未纳入 tag-sep（不在 lead 指定主/可选清单中）；shared-hybrid 的口径为 MODE_SHARED245（主实验配置），dict-opt 同时给出 DIRECT_FAST 与 NONE 两个正式配置；如需其它模式（如 shared-tag MODE_SHARED_RAW、shared-hybrid BASE245、dict FIFO+h256x2）需另行构建测量，本报告未覆盖。
- 未修改 template/manifests/其他轮文件/已有源码；未执行 git add/commit。
