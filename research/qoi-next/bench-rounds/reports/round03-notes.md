# 第 3 轮实测备注（lean-tiers / shared-tag；同 run 含第 4 轮对照）

- 结果目录：`research/qoi-next/bench-rounds/results/rounds03-04/`（第 3–4 轮共用同一次 run）
- 实测时间：2026-12-29 02:39 CST（UTC 2026-12-28T18:39:19Z → 18:39:44Z）
- 本报告由 `research/qoi-next/bench-rounds/template/analyze.py --result-dir research/qoi-next/bench-rounds/results/rounds03-04 --round 03` 生成；表格包含同 run 全部 12 个 label，其中 r04_* 是第 4 轮实现作为同 run 对照，保留在表中。

## label / 轮次 / 实现映射

| label | 轮次 | 实现 | 角色 | 配置 |
|---|---|---|---|---|
| upstream_qoi | 上游 | third_party/qoi.h | 基线 | RGB24/RGBA32，sRGB(0)，per-call malloc |
| upstream_qoy | 上游 | third_party/qoy.h | 基线 | I420/YUVA420P，QOY_FORMAT_YCBCR420A，layout e2e |
| r03_lean | 3 | lean-tiers | 主实现（必需） | policy=POLICY_2_4_5，decode unpack=SCALAR，RGB24/I420 |
| r03_lean_simd | 3 | lean-tiers | 补充变体 | 同源，仅 decode unpack=SIMD |
| r03_shared | 3 | shared-tag | 主实现（可选优先） | mode=MODE_SHARED，slice_rows=0，decode unpack=SCALAR，I420 |
| r03_shared_simd | 3 | shared-tag | 补充变体 | 同源，仅 decode unpack=SIMD |
| r04_leanhot | 4 | lean-hot | 同 run 对照 | policy=POLICY_2_4_5，decode unpack=SCALAR |
| r04_leanhot_simd | 4 | lean-hot | 同 run 对照 | 同源，decode unpack=SIMD |
| r04_hybrid | 4 | shared-hybrid | 同 run 对照 | mode=MODE_SHARED245，decode unpack=SCALAR |
| r04_hybrid_simd | 4 | shared-hybrid | 同 run 对照 | 同源，decode unpack=SIMD |
| r04_dict | 4 | dict-opt | 同 run 对照 | dict=DICT_DIRECT_FAST，decode unpack=SCALAR |
| r04_dict_none | 4 | dict-opt | 同 run 对照 | dict=DICT_NONE，decode unpack=SCALAR |

## 实测环境与工具链

- 主机：hostname=Desktop-ZgblKylin；WSL2 `Linux 6.18.58.1-microsoft-standard-WSL2 x86_64`；CPU `Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz`；nproc=16。
- 工具链：g++/gcc（GCC）**16.2.1 20260810**；Python 3.14.10；共享 driver `bin/qoi-next-research/build-bench-rounds/qnb_driver` 构建于 2026-12-29 02:27:56（compiler 16.2.1）。
- 计时：`rounds=5`、`target_ms=100`、`warmup_ms=100`、`seed=20261229`、`cpu_pinned=6`、`CLOCK_MONOTONIC_RAW`；每轮 Fisher–Yates 重排 36 个 job；`run_bench.sh` 用 `flock -x bin/qoi-next-research/build-bench-rounds/bench.lock` 串行化计时，`taskset -c 6` + driver `sched_setaffinity` 固定 CPU6。
- 负载：`run_before.txt` loadavg `1.31 1.68 1.15`；`run_after.txt` loadavg `1.26 1.64 1.15`；共享宿主上其他 agent 的作业同时存在（不是独占机器）。
- 数据集：固定 29 项全覆盖（RGB24 7 项/25,176,552 B；RGBA32 7 项/10,335,248 B；I420 8 项/17,011,956 B；YUVA420P 7 项/11,979,530 B；合计 64,503,286 B）；运行前 `check_manifest.py` 输出 `manifest check OK: items=29 raw_bytes=64503286`。
- 硬件计数：`hw_requested=1`、`hw_available=1`，180/180 个 sample `hw_ok=1`；instr/B、cycles/B 可用（分母为 raw_bytes×passes，含 free 与计时循环开销，只作参考）。

## 适配器、源文件与编译命令

- `research/qoi-next/bench-rounds/adapters/round03/adapter_lean_tiers.cpp`：包含 `lean-tiers/qn_lean_encode.hpp` + `qn_lean_decode.hpp`，调用 `qnlean::encode_frame(layout, src, W, H, dst, cap, &n, policy)` 与 `qnlean::decode_frame(layout, src, src_size, dst, dst_size, W, H, unpack, policy)`；encode 按 `qnlean::encode_bound(layout,W,H)` 分配 malloc 输出，decode 按 raw 字节数分配，`qnb_free=std::free`。
- `research/qoi-next/bench-rounds/adapters/round03/adapter_shared_tag.cpp`：包含 `shared-tag/qn_shared_encode.hpp` + `qn_shared_decode.hpp`，调用 `qnshared::encode_i420(src,W,H,dst,cap,&n,mode,slice_rows)`（`cap=qnshared::encode_bound_420(W,H,mode)`）与 `qnshared::decode_i420(src,src_size,dst,dst_size,W,H,unpack)`。
- 只包含本实现的头；lean-tiers 与 lean-hot 虽同名头但分别在不同轮目录、独立 TU、独立 .so 中编译，不混用。
- 构建脚本：`research/qoi-next/bench-rounds/adapters/round03/build.sh`；输出目录（ignored）：`bin/qoi-next-research/build-bench-rounds/groups/g2/plugins/`。

实际编译命令（`-I` 为仓库绝对路径）：

```bash
g++ -O2 -std=c++14 -fPIC -shared -Wall -Wextra -Wno-unused-parameter \
  -I <repo>/research/qoi-next/bench-rounds/template \
  -I <repo>/research/qoi-next/lean-tiers \
  -o <out>/r03_lean.so <repo>/research/qoi-next/bench-rounds/adapters/round03/adapter_lean_tiers.cpp
g++ -O2 -std=c++14 -fPIC -shared -Wall -Wextra -Wno-unused-parameter -DQNB_LEAN_UNPACK=1 \
  -I <repo>/research/qoi-next/bench-rounds/template -I <repo>/research/qoi-next/lean-tiers \
  -o <out>/r03_lean_simd.so <repo>/research/qoi-next/bench-rounds/adapters/round03/adapter_lean_tiers.cpp
g++ -O2 -std=c++14 -fPIC -shared -Wall -Wextra -Wno-unused-parameter \
  -I <repo>/research/qoi-next/bench-rounds/template -I <repo>/research/qoi-next/shared-tag \
  -o <out>/r03_shared.so <repo>/research/qoi-next/bench-rounds/adapters/round03/adapter_shared_tag.cpp
g++ -O2 -std=c++14 -fPIC -shared -Wall -Wextra -Wno-unused-parameter -DQNB_SHARED_UNPACK=1 \
  -I <repo>/research/qoi-next/bench-rounds/template -I <repo>/research/qoi-next/shared-tag \
  -o <out>/r03_shared_simd.so <repo>/research/qoi-next/bench-rounds/adapters/round03/adapter_shared_tag.cpp
```

- 未加 `-march=native`，未加 `-mavx2/-mssse3/-msse2`，未加 `-DNDEBUG`（这些头文件不使用 assert 或 NDEBUG 条件）。C++14 是头文件自身要求（`-std=c++14`）。
- **SIMD 口径**：x86-64 上 gcc 预定义 `__SSE2__`，lean/shared/hybrid 编码器会编译 SSE2 分类路径，dict 编码器 `simd=true` 也启用 SSE2 路径；所以本 run 不是纯标量构建，而是各实现自身 `-O2` SSE2 基线主构建（无额外 ISA 开关）。
- **decode unpack**：主 label 按要求统一 `UNPACK_SCALAR`（lean=0、shared=0、hybrid=0、dict=0）。lean/shared/hybrid 在 `unpack==UNPACK_SIMD` 时才走 SSE2 解码热路径，因此主 label 的 decode 是标量块解码；补充 label（r03_lean_simd、r03_shared_simd、r04_leanhot_simd、r04_hybrid_simd）用 `UNPACK_SIMD`（lean=1、shared=2、hybrid=1），对应各轮基准自身的 SIMD 解码路径。

## 配置 / 码流（源码正式或主配置）

- **r03_lean（lean-tiers）**：`policy=POLICY_2_4_5`（枚举值 2，档位掩码 0x0D = DIFF2+DIFF4+DIFF5）；32 B 头 flags=`(1<<2)|(1<<10)|(1<<11)|(0x0D<<12)`=`0xDC04`（56324）；LEFT 预测、无字典、alpha=0、单 slice、16 样本块；支持 RGB24/I420（头文件还支持 NV12，但 NV12 不是 ABI 布局）；RGBA32/YUVA420P **N/A**。选 {2,4,5} 依据该轮源码报告的建议（6–7 bpp 精简组合候选；不引用历史性能数字）。
- **r03_shared（shared-tag）**：`mode=MODE_SHARED`（枚举值 1，shared6 分组语法；未用 MODE_SHARED_RAW），`slice_rows=0`；32 B 头 flags=`kFlagDiff2|kFlagShared|kFlagGrouped`=`0x1804`（6148），`group_n=6`、无 groupraw；仅 I420（头文件支持 NV12；RGB24/RGBA32/YUVA420P **N/A**）。该轮报告将 shared6 与 shared6+groupraw 都列为达标，这里取主配置 shared6。
- **r04_leanhot**：`policy=POLICY_2_4_5`（mask 0x0D，flags 0xDC04），decode unpack=SCALAR；RGB24/I420；RGBA32/YUVA420P N/A。编码器与 lean-tiers 逐字节相同（`diff -q` 无差异），解码器把 RUN/RAW/DIFF2–6 合并进 SIMD 块循环（只影响 unpack=SIMD 路径）。
- **r04_hybrid**：`mode=MODE_SHARED245`（枚举值 3，mask 0x0D + grouped N=6，无 groupraw），`slice_rows=0`；flags=`(1<<2)|(1<<17)|(0x0D<<12)|(1<<18)`=`0x6D004`（446468），`group_n=6`；仅 I420（NV12 头文件支持；其余 N/A）。
- **r04_dict**：`dict=DICT_DIRECT_FAST`（=3，flags=`0x805`=2053）；**r04_dict_none**：`dict=DICT_NONE`（=0，flags 4）；两者均 `fifo_lookup=FIFO_LINEAR`（direct/none 不使用）、`stats=nullptr`、`simd=true`、decode unpack=SCALAR；仅 I420（编码仅 I420/NV12，解码另有 RGB24，但 ABI mask 必须对称，故只暴露 I420；RGBA32/YUVA420P N/A）。

## 验证

- `verify.csv`：137 行数据（另有 1 行表头），全部 `status=ok`（`encode_ok=decode_ok=roundtrip_ok=1`），0 失败；每项执行 encode → decode → 与 raw 字节 memcmp 回环。
- 行数拆分：upstream_qoi 14（RGB24 7 + RGBA32 7）、upstream_qoy 15（I420 8 + YUVA420P 7）、每个 lean label 15（RGB24 7 + I420 8；4 个 label 共 60）、每个 shared/hybrid/dict label 8（I420 8；6 个 label 共 48）→ 14+15+60+48=137。
- `stream_sizes.csv` 137 行；`raw_samples.csv` 180 行（36 jobs × 5 rounds）；`env.txt`、`run_before.txt`、`run_after.txt`、`driver.log`、`summary.json/csv`、`REPORT.md` 均在结果目录。
- 无 encode/decode/回环失败；raw/stream 字节正且在合理范围；硬件计数 180/180 可用。

## 第 3 轮主实现实测结果（median MB/s；5 rounds；相对 upstream 为同 run 按 round 配对倍率中位与 95% bootstrap CI）

| 布局 | 操作 | label | median MB/s | 相对 upstream（95% CI） | 更快轮数 | bpp | CV% |
|---|---|---|---:|---|---:|---:|---:|
| RGB24 | encode | r03_lean | 1331.25 | 3.076×（2.912–3.357） | 5/5 | 9.2898 | 4.85 |
| RGB24 | decode | r03_lean | 921.67 | 1.544×（1.418–1.581） | 5/5 | 9.2898 | 3.33 |
| I420 | encode | r03_lean | 1421.96 | 3.473×（3.269–3.687） | 5/5 | 4.6935 | 4.01 |
| I420 | decode | r03_lean | 819.56 | 1.595×（1.574–1.782） | 5/5 | 4.6935 | 3.18 |
| I420 | encode | r03_shared | 610.52 | 1.497×（1.409–1.573） | 5/5 | 5.1367 | 2.17 |
| I420 | decode | r03_shared | 1185.11 | 2.360×（2.295–2.634） | 5/5 | 5.1367 | 5.90 |

- 同 run 上游基线：RGB24 encode/decode upstream_qoi 425.90/629.96 MB/s（bpp 6.1396）；I420 encode/decode upstream_qoy 407.96/495.77 MB/s（bpp 3.2986）；RGBA32 upstream_qoi 985.23/1841.51 MB/s；YUVA420P upstream_qoy 762.93/804.25 MB/s（这些布局本组实现 N/A，只保留基线行）。
- 补充 SIMD unpack 变体（同源同 run，仅解码路径不同）：r03_lean_simd RGB24 encode/decode 1394.97/1210.65 MB/s（3.189×/1.929×），I420 encode/decode 1342.31/1431.04 MB/s（3.260×/2.850×）；r03_shared_simd I420 encode/decode 638.95/2469.18 MB/s（1.555×/4.981×）。相对同轮主 label（SCALAR）的按 round 配对中位倍率：lean SIMD/SCALAR 解码 RGB24 1.330×、I420 1.738×；shared-tag SIMD/SCALAR 解码 2.149×；encode 同源（配对 0.94–1.05×，属噪声）。

## 第 3 轮码流大小 / 码率

- r03_lean：RGB24 9,745,306 B（9.2899 bpp）；I420 6,653,804 B（4.6935 bpp）。
- r03_shared：I420 7,282,146 B（5.1367 bpp）。
- 基线：upstream_qoi RGB24 6,440,631 B（6.1396 bpp）；upstream_qoy I420 4,676,288 B（3.2986 bpp）。
- 因此本数据集上第 3 轮实现的码流大于上游（lean RGB24 +3.15 bpp、I420 +1.39 bpp；shared I420 +1.84 bpp）。这是固定 16 样本块、无字典、无 RGB 变换等格式选择的结果；性能结论应与码率一起看，不要把 bpp 差异当成速度回退。

## 异常、限制与说明

- 支持布局：r03_lean=RGB24/I420；r03_shared=I420；RGBA32 与 YUVA420P 未实现（N/A），不能外推到四布局。
- 主 label decode=SCALAR（任务口径）；lean/shared 的 SIMD 解码收益只在补充 label 中体现。
- 共享宿主噪声：loadavg 约 1.3、其他 agent 同时作业；CV% 大多 2–6%（本报告第 3 轮 label），跨轮/跨插件比较以同 run 按 round 配对倍率与 CI 为准。
- 第 3 轮未纳入 tag-sep（lead 清单未要求；优先保证 lean-tiers 与 shared-tag 主实现）。
- 本组只写 `adapters/round03`、`adapters/round04`、`reports/` 下的报告/notes、`results/rounds03-04` 与 ignored `groups/g2`；未修改 template/manifests/其他轮文件/已有源码；未执行 git add/commit。
