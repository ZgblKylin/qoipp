# 第 4 轮实测备注（lean-hot；同 run 含 shared-hybrid / dict-opt 与第 3 轮对照）

- 结果目录：`research/qoi-next/bench-rounds/results/rounds03-04/`（第 3–4 轮共用同一次 run）
- 实测时间：2026-12-29 02:39 CST（UTC 2026-12-28T18:39:19Z → 18:39:44Z）
- 本报告由 `research/qoi-next/bench-rounds/template/analyze.py --result-dir research/qoi-next/bench-rounds/results/rounds03-04 --round 04` 生成；表格包含同 run 全部 12 个 label，其中 r03_* 是第 3 轮实现作为同 run 对照。

## label / 轮次 / 实现映射

| label | 轮次 | 实现 | 角色 | 配置 |
|---|---|---|---|---|
| upstream_qoi | 上游 | third_party/qoi.h | 基线 | RGB24/RGBA32，sRGB(0)，per-call malloc |
| upstream_qoy | 上游 | third_party/qoy.h | 基线 | I420/YUVA420P，QOY_FORMAT_YCBCR420A，layout e2e |
| r03_lean | 3 | lean-tiers | 同 run 对照 | policy=POLICY_2_4_5，decode unpack=SCALAR |
| r03_lean_simd | 3 | lean-tiers | 同 run 对照 | 同源，decode unpack=SIMD |
| r03_shared | 3 | shared-tag | 同 run 对照 | mode=MODE_SHARED，decode unpack=SCALAR |
| r03_shared_simd | 3 | shared-tag | 同 run 对照 | 同源，decode unpack=SIMD |
| r04_leanhot | 4 | lean-hot | 主实现（必需） | policy=POLICY_2_4_5，decode unpack=SCALAR，RGB24/I420 |
| r04_leanhot_simd | 4 | lean-hot | 补充变体 | 同源，decode unpack=SIMD（hot-loop 路径） |
| r04_hybrid | 4 | shared-hybrid | 主实现（可选） | mode=MODE_SHARED245，slice_rows=0，decode unpack=SCALAR，I420 |
| r04_hybrid_simd | 4 | shared-hybrid | 补充变体 | 同源，decode unpack=SIMD |
| r04_dict | 4 | dict-opt | 主实现（可选） | dict=DICT_DIRECT_FAST，fifo_lookup=FIFO_LINEAR，simd=true，unpack=SCALAR，I420 |
| r04_dict_none | 4 | dict-opt | 补充配置 | dict=DICT_NONE，其余同上 |

## 实测环境与工具链

- 主机：hostname=Desktop-ZgblKylin；WSL2 `Linux 6.18.58.1-microsoft-standard-WSL2 x86_64`；CPU `Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz`；nproc=16。
- 工具链：g++/gcc（GCC）**16.2.1 20260810**；Python 3.14.10；共享 driver `bin/qoi-next-research/build-bench-rounds/qnb_driver` 构建于 2026-12-29 02:27:56（compiler 16.2.1）。
- 计时：`rounds=5`、`target_ms=100`、`warmup_ms=100`、`seed=20261229`、`cpu_pinned=6`、`CLOCK_MONOTONIC_RAW`；每轮 Fisher–Yates 重排 36 个 job；`run_bench.sh` 用 `flock -x bin/qoi-next-research/build-bench-rounds/bench.lock` 串行化计时，`taskset -c 6` + driver `sched_setaffinity` 固定 CPU6。
- 负载：`run_before.txt` loadavg `1.31 1.68 1.15`；`run_after.txt` loadavg `1.26 1.64 1.15`；共享宿主上其他 agent 的作业同时存在（不是独占机器）。
- 数据集：固定 29 项全覆盖（RGB24 7 项/25,176,552 B；RGBA32 7 项/10,335,248 B；I420 8 项/17,011,956 B；YUVA420P 7 项/11,979,530 B；合计 64,503,286 B）；运行前 `check_manifest.py` 输出 `manifest check OK: items=29 raw_bytes=64503286`。
- 硬件计数：`hw_requested=1`、`hw_available=1`，180/180 个 sample `hw_ok=1`；instr/B、cycles/B 可用（分母为 raw_bytes×passes，含 free 与计时循环开销，只作参考）。

## 适配器、源文件与编译命令

- `research/qoi-next/bench-rounds/adapters/round04/adapter_lean_hot.cpp`：包含 `lean-hot/qn_lean_encode.hpp` + `qn_lean_decode.hpp`（namespace qnlean，与 lean-tiers 同名头但**独立目录、独立 TU、独立 .so**），调用 `qnlean::encode_frame` / `decode_frame`（同 lean-tiers 签名），encode cap 用 `qnlean::encode_bound(layout,W,H)`，decode 按 raw 字节数分配。
- `research/qoi-next/bench-rounds/adapters/round04/adapter_shared_hybrid.cpp`：包含 `shared-hybrid/qn_hybrid_encode.hpp` + `qn_hybrid_decode.hpp`，调用 `qnhybrid::encode_i420(src,W,H,dst,cap,&n,mode,slice_rows)`（`cap=qnhybrid::encode_bound(W,H,mode)`）与 `qnhybrid::decode_i420(src,src_size,dst,dst_size,W,H,unpack,mode)`。
- `research/qoi-next/bench-rounds/adapters/round04/adapter_dict_opt.cpp`：包含 `dict-opt/qn_do_encode.hpp` + `qn_do_decode.hpp`（含 `qn_do_hash.hpp`），调用 `qndo::encode_i420(src,W,H,dst,cap,&n,dict,fifo_lookup,stats,simd)`（`cap=qndo::detail::enc_bound_420(W,H)`）与 `qndo::decode_i420(src,src_size,dst,dst_size,W,H,unpack,dict)`。
- 构建脚本：`research/qoi-next/bench-rounds/adapters/round04/build.sh`；输出目录（ignored）：`bin/qoi-next-research/build-bench-rounds/groups/g2/plugins/`。

实际编译命令（`-I` 为仓库绝对路径）：

```bash
g++ -O2 -std=c++14 -fPIC -shared -Wall -Wextra -Wno-unused-parameter \
  -I <repo>/research/qoi-next/bench-rounds/template -I <repo>/research/qoi-next/lean-hot \
  -o <out>/r04_leanhot.so <repo>/research/qoi-next/bench-rounds/adapters/round04/adapter_lean_hot.cpp
g++ -O2 -std=c++14 -fPIC -shared -Wall -Wextra -Wno-unused-parameter -DQNB_LEAN_UNPACK=1 \
  -I <repo>/research/qoi-next/bench-rounds/template -I <repo>/research/qoi-next/lean-hot \
  -o <out>/r04_leanhot_simd.so <repo>/research/qoi-next/bench-rounds/adapters/round04/adapter_lean_hot.cpp
g++ -O2 -std=c++14 -fPIC -shared -Wall -Wextra -Wno-unused-parameter \
  -I <repo>/research/qoi-next/bench-rounds/template -I <repo>/research/qoi-next/shared-hybrid \
  -o <out>/r04_hybrid.so <repo>/research/qoi-next/bench-rounds/adapters/round04/adapter_shared_hybrid.cpp
g++ -O2 -std=c++14 -fPIC -shared -Wall -Wextra -Wno-unused-parameter -DQNB_HYBRID_UNPACK=1 \
  -I <repo>/research/qoi-next/bench-rounds/template -I <repo>/research/qoi-next/shared-hybrid \
  -o <out>/r04_hybrid_simd.so <repo>/research/qoi-next/bench-rounds/adapters/round04/adapter_shared_hybrid.cpp
g++ -O2 -std=c++14 -fPIC -shared -Wall -Wextra -Wno-unused-parameter \
  -I <repo>/research/qoi-next/bench-rounds/template -I <repo>/research/qoi-next/dict-opt \
  -o <out>/r04_dict.so <repo>/research/qoi-next/bench-rounds/adapters/round04/adapter_dict_opt.cpp
g++ -O2 -std=c++14 -fPIC -shared -Wall -Wextra -Wno-unused-parameter -DQNB_DICT_NONE=1 \
  -I <repo>/research/qoi-next/bench-rounds/template -I <repo>/research/qoi-next/dict-opt \
  -o <out>/r04_dict_none.so <repo>/research/qoi-next/bench-rounds/adapters/round04/adapter_dict_opt.cpp
```

- 未加 `-march=native`，未加 `-mavx2/-mssse3/-msse2`，未加 `-DNDEBUG`（这些头文件不使用 assert 或 NDEBUG 条件）。C++14 是头文件自身要求（`-std=c++14`）。
- **SIMD 口径**：x86-64 上 gcc 预定义 `__SSE2__`，lean-hot/shared-hybrid 编码器编译 SSE2 分类路径，dict 编码器 `simd=true` 启用 SSE2；所以不是纯标量构建，而是自身 `-O2` SSE2 基线主构建（无额外 ISA 开关）。
- **decode unpack**：主 label 统一 `UNPACK_SCALAR`（lean=0、hybrid=0、dict=0）；补充 label 用 `UNPACK_SIMD`（lean=1、hybrid=1）。lean-hot 的第 4 轮改动全部在 SIMD 解码热循环（RUN/RAW/DIFF2–6 内联 + 4:2:0 组级边界检查）；用 `unpack=SCALAR` 时走未改动的标量块解码路径，因此主 label 的 lean-hot 对比不能反映 hot-loop 收益，需同时看 `r04_leanhot_simd`。

## 配置 / 码流（源码正式或主配置）

- **r04_leanhot（lean-hot）**：`policy=POLICY_2_4_5`（枚举值 2，mask 0x0D = DIFF2+DIFF4+DIFF5）；32 B 头 flags=`(1<<2)|(1<<10)|(1<<11)|(0x0D<<12)`=`0xDC04`（56324）；LEFT 预测、无字典、alpha=0、单 slice、16 样本块；支持 RGB24/I420（头文件另有 NV12，不在 ABI 中）；RGBA32/YUVA420P **N/A**。编码器与 lean-tiers 编码器逐字节相同（`diff -q` 无差异，文件 sha256 相同）；解码器只改 SIMD 热路径（diff 仅 5 个 hunk：注释、`decode_block_simd` 内联 RUN/RAW/DIFF2–6、新增 `decode_group_simd`、4:2:0 SIMD 组级边界检查）。
- **r04_hybrid（shared-hybrid）**：`mode=MODE_SHARED245`（枚举值 3，mask 0x0D + grouped N=6，无 groupraw），`slice_rows=0`；flags=`(1<<2)|(1<<17)|(0x0D<<12)|(1<<18)`=`0x6D004`（446468），`group_n=6`；仅 I420（头文件支持 NV12；RGB24/RGBA32/YUVA420P **N/A**）。该轮源码报告说明分组共享只应在 DIFF4 密集内容上启用、默认应为 base245 或内容自适应；本 run 按任务取主实验配置 shared245 并记录。
- **r04_dict（dict-opt）**：`dict=DICT_DIRECT_FAST`（=3，flags=`0x805`=2053）为主配置；`dict=DICT_NONE`（=0，flags 4）为正式对照配置（r04_dict_none）；两者均 `fifo_lookup=FIFO_LINEAR`（direct/none 不使用）、`stats=nullptr`、`simd=true`、decode unpack=SCALAR；编码仅 I420/NV12、解码另有 RGB24，但 ABI mask 必须对称，故只暴露 I420；RGBA32/YUVA420P **N/A**。dict-opt 源码报告按内容建议字典（photo/noise→none、真实图→FIFO+哈希、UI→FIFO+h256x2）；DIRECT_FAST 是该轮新的低成本直接映射（替代 FNV direct），这里测 DIRECT_FAST 与 NONE 两个正式配置。

## 验证

- `verify.csv`：137 行数据（另有 1 行表头），全部 `status=ok`（`encode_ok=decode_ok=roundtrip_ok=1`），0 失败；每项执行 encode → decode → 与 raw 字节 memcmp 回环。
- 行数拆分同 round03：upstream_qoi 14、upstream_qoy 15、r03_lean 15、r03_lean_simd 15、r03_shared 8、r03_shared_simd 8、r04_leanhot 15、r04_leanhot_simd 15、r04_hybrid 8、r04_hybrid_simd 8、r04_dict 8、r04_dict_none 8；合计 137。
- `stream_sizes.csv` 137 行；`raw_samples.csv` 180 行（36 jobs × 5 rounds）；`env.txt`、`run_before.txt`、`run_after.txt`、`driver.log`、`summary.json/csv`、`REPORT.md` 均在结果目录。

## 第 4 轮主实现实测结果（median MB/s；5 rounds；相对 upstream 为同 run 按 round 配对倍率中位与 95% bootstrap CI）

| 布局 | 操作 | label | median MB/s | 相对 upstream（95% CI） | 更快轮数 | bpp | CV% |
|---|---|---|---:|---|---:|---:|---:|
| RGB24 | encode | r04_leanhot | 1318.69 | 3.096×（2.934–3.335） | 5/5 | 9.2898 | 8.65 |
| RGB24 | decode | r04_leanhot | 924.99 | 1.459×（1.355–1.614） | 5/5 | 9.2898 | 3.81 |
| I420 | encode | r04_leanhot | 1451.68 | 3.522×（2.963–3.775） | 5/5 | 4.6935 | 8.02 |
| I420 | decode | r04_leanhot | 907.46 | 1.849×（1.631–2.134） | 5/5 | 4.6935 | 7.06 |
| I420 | encode | r04_hybrid | 467.89 | 1.147×（1.111–1.278） | 5/5 | 4.8074 | 3.42 |
| I420 | decode | r04_hybrid | 800.96 | 1.645×（1.477–1.721） | 5/5 | 4.8074 | 3.94 |
| I420 | encode | r04_dict | 1884.18 | 4.692×（3.738–5.137） | 5/5 | 4.8275 | 10.91 |
| I420 | decode | r04_dict | 1230.17 | 2.579×（2.220–2.859） | 5/5 | 4.8275 | 6.82 |
| I420 | encode | r04_dict_none | 2967.14 | 7.140×（6.855–7.358） | 5/5 | 5.0227 | 4.72 |
| I420 | decode | r04_dict_none | 1505.26 | 3.090×（2.817–3.374） | 5/5 | 5.0227 | 8.68 |

- 同 run 上游基线：RGB24 encode/decode upstream_qoi 425.90/629.96 MB/s（bpp 6.1396）；I420 encode/decode upstream_qoy 407.96/495.77 MB/s（bpp 3.2986）；RGBA32 upstream_qoi 985.23/1841.51 MB/s；YUVA420P upstream_qoy 762.93/804.25 MB/s（这些布局本组实现 N/A，只保留基线行）。
- 补充 SIMD unpack 变体：r04_leanhot_simd RGB24 encode/decode 1343.56/1716.30 MB/s（3.116×/2.729×，CI 2.694–2.838），I420 encode/decode 1429.86/1969.76 MB/s（3.455×/4.212×，CI 3.731–4.363）；r04_hybrid_simd I420 encode/decode 467.30/1482.30 MB/s（1.152×/3.008×）。

## 与第 3 轮同 run 对照（按 round 配对的 5 轮 MB/s 倍率中位与范围；>1 表示第 4 轮更快）

| 对比 | 布局/操作 | 配对倍率中位（范围） | 说明 |
|---|---|---|---|
| r04_leanhot / r03_lean | RGB24 encode | 1.034×（0.874–1.080） | 编码器逐字节相同（diff -q 无差异）；差异为噪声 |
| r04_leanhot / r03_lean | RGB24 decode | 1.006×（0.878–1.024） | 两者 SCALAR 解码源码相同；差异为噪声 |
| r04_leanhot / r03_lean | I420 encode | 1.014×（0.889–1.024） | 编码器相同；噪声 |
| r04_leanhot / r03_lean | I420 decode | 1.068×（1.027–1.211） | 5/5 轮略快；SCALAR 解码路径源码相同（diff 只改 SIMD 函数），instr/B 11.49→10.27，疑为编译器代码布局/内联差异与测量因素；幅度小，不能当作 hot-loop 收益 |
| r04_leanhot_simd / r03_lean_simd | RGB24 decode | 1.397×（1.315–1.510） | 第 4 轮 hot-loop 内联的正式 SIMD 解码路径，5/5 轮更快 |
| r04_leanhot_simd / r03_lean_simd | I420 decode | 1.390×（1.223–1.655） | 5/5 轮更快 |
| r04_leanhot_simd / r03_lean_simd | RGB24/I420 encode | 0.987× / 1.060×（0.890–1.084 / 0.876–1.149） | 编码器相同；噪声 |
| r04_hybrid / r03_shared | I420 encode | 0.786×（0.746–0.821） | SCALAR 对照；hybrid 编码更慢（instr/B 10.48→12.32），但码流更小（bpp 5.1367→4.8074，−6.41%） |
| r04_hybrid / r03_shared | I420 decode | 0.658×（0.625–0.746） | SCALAR 对照；hybrid 解码更慢（instr/B 8.57→11.67） |
| r04_hybrid_simd / r03_shared_simd | I420 encode/decode | 0.731× / 0.618×（0.719–0.814 / 0.515–0.632） | SIMD 对照；hybrid 仍更慢（decode instr/B 3.32→5.92），码流 −6.41% |
| r04_dict / r04_dict_none | I420 encode | 0.659×（0.523–0.702） | DIRECT_FAST 比 NONE 慢；码流 5.0227→4.8275 bpp（−3.89%）；instr/B 2.07→3.80 |
| r04_dict / r04_dict_none | I420 decode | 0.796×（0.761–1.015） | DIRECT_FAST decode 比 NONE 慢；instr/B 6.60→7.09 |
| r04_dict / r03_shared | I420 encode/decode | 3.088× / 0.997×（2.653–3.433 / 0.968–1.240） | dict-opt DIRECT_FAST 编码显著更快；解码与 shared-tag 标量 decode 相当 |
| r04_dict_none / r03_shared | I420 encode/decode | 4.917× / 1.271×（4.402–5.067 / 1.184–1.361） | dict-opt NONE 在混合数据集上编码/解码均更快，码流 5.0227 vs 5.1367 bpp |

同时，SIMD 相对 SCALAR 的同源倍率（同 run）：r03_lean 解码 SIMD/SCALAR RGB24 1.330×、I420 1.738×；r04_leanhot 解码 SIMD/SCALAR RGB24 1.847×、I420 2.278×；r03_shared 解码 2.149×；r04_hybrid 解码 1.827×。

## 第 4 轮码流大小 / 码率

- r04_leanhot：RGB24 9,745,306 B（9.2899 bpp）；I420 6,653,804 B（4.6935 bpp）——与 r03_lean 完全相同（编码器逐字节相同）。
- r04_hybrid：I420 6,815,340 B（4.8074 bpp）——比 r03_shared 7,282,146 B（5.1367 bpp）小 466,806 B（−6.41%），比 r03_lean 6,653,804 B（4.6935 bpp）大 161,536 B（+2.43%）。即分组在 r03_shared 的 {2,4} 基础上加 DIFF5 省了字节，但相对 lean 的逐块 {2,4,5} 在本 29 项混合数据集上反而多字节（与 hybrid 源码报告“内容相关、默认应 base245”的说明一致）。
- r04_dict（DIRECT_FAST）：I420 6,843,822 B（4.8275 bpp）；r04_dict_none：I420 7,120,610 B（5.0228 bpp）；direct-fast 少 276,788 B（−3.89%）。两者都比 r03_shared 小（−6.02% / −2.22%）。

## 异常、限制与说明

- **r04_hybrid 在本数据集上 encode 与 decode 都比 r03_shared 慢**（SCALAR 0.79×/0.66×，SIMD 0.73×/0.62×），但码流小 6.41%；这是实测记录，不是适配器失败；hybrid 本身是不同码流（DIFF5 + 分组），且该轮报告已说明分组共享只适合 DIFF4 密集内容。
- **r04_leanhot 的 SCALAR unpack 主 label 与 r03_lean 解码几乎相同**（源码标量路径未变；I420 实测 +6.8%，RGB24 +0.6%，属小幅代码布局/噪声层面差异）；第 4 轮真实解码优化只体现在 `unpack=SIMD` 的补充 label（对 r03 SIMD 1.397×/1.390×）。审计若只看主 label 的 unpack=SCALAR 口径，会漏掉该收益；已在 report 与 notes 同时保留两种口径。
- 共享宿主噪声：loadavg 约 1.3、其他 agent 同时作业；本报告第 4 轮 label 的 CV% 为 3.4–10.9%（r04_dict encode 10.9% 最高，对应 CI 3.738–5.137 较宽）；跨轮比较以同 run 按 round 配对倍率为准。
- 支持布局：r04_leanhot=RGB24/I420；r04_hybrid=I420；r04_dict/r04_dict_none=I420；RGBA32 与 YUVA420P 未实现（N/A），不能外推到四布局。
- 本组只写 `adapters/round03`、`adapters/round04`、`reports/` 下的报告/notes、`results/rounds03-04` 与 ignored `groups/g2`；未修改 template/manifests/其他轮文件/已有源码；未执行 git add/commit。
