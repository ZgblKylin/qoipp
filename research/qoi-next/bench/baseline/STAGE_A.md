# 阶段 A：同机基线（WSL x86-64）

本文件记录 task-4 的阶段 A：在 WSL x86-64 环境建立 qoipp/qoypp/LZ4 Frame 的同机对照与 memcpy 参照。环境、版本、构建方式与计时方法见 [ENVIRONMENT.md](ENVIRONMENT.md)。原始 `codec_compare` 报告、转换后的 CSV、memcpy JSON 与日志都在本目录。

## 复跑命令

```sh
# 构建（见 ENVIRONMENT.md；仓库位于 /mnt/e 时在 WSL 原生 /tmp 中构建后复制）
wsl.exe -- bash research/qoi-next/bench/scripts/run_baseline.sh
wsl.exe -- bash research/qoi-next/bench/scripts/run_readme_repro.sh
wsl.exe -- bash research/qoi-next/bench/scripts/run_memcpy.sh
python3 research/qoi-next/bench/scripts/md_to_csv.py research/qoi-next/bench/baseline/codec_compare_qoy_nv12_yuv420p.md research/qoi-next/bench/baseline/codec_compare_qoy_nv12_yuv420p.csv
python3 research/qoi-next/bench/scripts/md_to_csv.py research/qoi-next/bench/baseline/codec_compare_qoi.md research/qoi-next/bench/baseline/codec_compare_qoi.csv
python3 research/qoi-next/bench/scripts/md_to_csv.py research/qoi-next/bench/baseline/codec_compare_readme_repro.md research/qoi-next/bench/baseline/codec_compare_readme_repro.csv
python3 research/qoi-next/bench/scripts/compare_readme.py research/qoi-next/bench/baseline/codec_compare_readme_repro.csv research/qoi-next/bench/baseline/vs_readme_xeon.csv
```

## 参数

`codec_compare` 的 `--size 1024 --samples 25 --warmup 3 --cpu 0`，其余取默认值（单次全局 200 ms 预热、编码与解码都测）。CPU 0 是物理核 0 的 0 号线程。压缩输入为生成图像的原始像素或同布局平面字节；LZ4 使用 64 KiB 块、block linked、无内容校验、level 0 的 Frame API。

## QOY：qoypp 与 LZ4 Frame（1024×1024 生成图，nv12 与 yuv420p）

完整表（含上游 qoy 与相对百分比）见 [codec_compare_qoy_nv12_yuv420p.md](codec_compare_qoy_nv12_yuv420p.md) 与 [codec_compare_qoy_nv12_yuv420p.csv](codec_compare_qoy_nv12_yuv420p.csv)。

| 场景 | qoypp bps | qoypp 编码 MP/s | qoypp 解码 MP/s | LZ4 bps | LZ4 编码 MP/s | LZ4 解码 MP/s |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| noise/nv12 | 13.938 | 374.05 | 453.01 | 12.001 | 1702.16 | 4885.98 |
| noise/yuv420p | 13.938 | 352.87 | 495.55 | 12.001 | 1618.35 | 4107.05 |
| gradient/nv12 | 2.349 | 615.30 | 423.31 | 0.156 | 2403.23 | 4274.49 |
| gradient/yuv420p | 2.349 | 803.59 | 550.27 | 0.156 | 4045.26 | 6615.33 |
| ui/nv12 | 0.235 | 1066.99 | 4032.80 | 0.064 | 4005.09 | 5427.19 |
| ui/yuv420p | 0.235 | 1022.36 | 3693.30 | 0.065 | 3110.44 | 4606.90 |
| photo/nv12 | 5.900 | 273.69 | 438.64 | 11.959 | 716.45 | 3796.27 |
| photo/yuv420p | 5.900 | 310.45 | 446.24 | 11.644 | 513.86 | 2773.89 |
| alpha/nv12 | 5.900 | 279.98 | 476.24 | 11.959 | 731.75 | 3178.33 |
| alpha/yuv420p | 5.900 | 297.62 | 404.71 | 11.644 | 439.21 | 2574.34 |

要点：qoypp 的 bps 不随 nv12/yuv420p 改变（5.900、2.349、0.235、13.938；alpha 布局按无 alpha 编码时为 5.900），qoypp 解码为 404.71–4032.80 MP/s。LZ4 Frame 只有在 photo、alpha 上显著压缩（11.959/11.644 bpp 对 qoypp 5.900），在 gradient 与 ui 上码率明显低于 qoypp（0.156 对 2.349、0.064 对 0.235）。noise 上 qoypp 比原始 12 bpp 膨胀到 13.938 bpp，LZ4 为 12.001 bpp 且解码 4885.98 MP/s，是 qoypp 的 10.8 倍。

## QOI：qoipp 与 LZ4 Frame（RGB 代表子集）

完整表见 [codec_compare_qoi.md](codec_compare_qoi.md) 与 [codec_compare_qoi.csv](codec_compare_qoi.csv)。子集为 4 个 3 通道 RGB 用例加 `alpha_4ch`。

| 场景 | qoipp bps | qoipp 编码 MP/s | qoipp 解码 MP/s | LZ4 bps | LZ4 编码 MP/s | LZ4 解码 MP/s |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| photo_3ch | 18.010 | 63.91 | 150.47 | 24.002 | 795.00 | 2620.02 |
| ui_3ch | 0.195 | 567.66 | 1854.82 | 0.113 | 2281.40 | 2667.35 |
| gradient_3ch | 5.022 | 307.49 | 318.10 | 7.794 | 231.73 | 592.02 |
| noise_3ch | 31.984 | 146.83 | 258.90 | 24.002 | 831.97 | 2389.55 |
| alpha_4ch | 22.303 | 141.88 | 146.70 | 29.751 | 155.10 | 820.90 |

要点：photo_3ch 上 qoipp 比 LZ4 小 25%（18.010 对 24.002 bpp）但解码只有 LZ4 的约 5.7%（150.47 对 2620.02 MP/s）；noise_3ch 上 qoipp 超过原始 24 bpp，达到 31.984 bpp；ui_3ch 上两者都很小，qoipp 解码 1854.82 MP/s。

## README 参考用例复现

[codec_compare_readme_repro.md](codec_compare_readme_repro.md) 用 README 的 `--cases` 与 `--qoy-pairs` 在本机复现同一组用例；与 README 的 Xeon 表逐项对比见 [vs_readme_xeon.csv](vs_readme_xeon.csv)。要点：

- qoipp/qoypp 的 bps 全部与 README 相同；LZ4 的 bps 有 5 项明显不同（见 [ENVIRONMENT.md](ENVIRONMENT.md)），由 liblz4 1.11.1 与 1.9.3 的差异造成，不可混用。
- 吞吐量绝对值大多低于 Xeon 参考机，编码中位比值为 0.77、解码中位比值为 0.75（33 个实现-用例组合）；单个项目跨度 0.30–1.24 倍。
- 因为相对值也不同机，本报告之后的所有对比都只用本机同一批测量。

## memcpy 参照

[memcpy_1024.json](memcpy_1024.json) 与 [ENVIRONMENT.md](ENVIRONMENT.md) 记录方法与结果：1 MiB 复制 32.2 µs（32,564 MB/s、32,564 MP/s）、1.5 MiB 46.3 µs（22,647 MP/s）、3 MiB 138.1 µs（7,593 MP/s）、4 MiB 205.7 µs（5,098 MP/s）。这些是理想连续复制上界；候选编解码器的 MP/s 应与同机 LZ4 及 memcpy 一并看。

## 噪声与复测条件

- 阶段 A 的运行期间同机有其它工作流：/proc/loadavg 约 1.0–1.13（1 分钟平均）。同一用例集两次运行的结果就有可见差异：`photo/nv12` 的 qoypp 解码在 QOY 子集运行中为 438.64 MP/s，在 README 复现运行中为 509.96 MP/s；LZ4 解码分别为 3796.27 与 4729.49 MP/s。
- memcpy 同配置运行两次，1 MiB 中位耗时为 36.5 µs（loadavg 约 1.1）与 32.2 µs（loadavg 0.58）；磁盘上保存的是后一次。
- 因此阶段 A 的表只作为基线量级与正确性、码率的证据，不作为最终精确的吞吐结论。计划在所有工作流基本空闲时重跑最终关键基准（再次记录 loadavg、时间、绑核），并用重跑结果生成最终报告。

## 未解决项

- 原型 `research/qoi-next/prototype/` 在阶段 A 完成时仍为空，候选人实验（E2–E11）等原型接口可用后再做。
- WSL 中读不到实际核心频率与 governor，`perf_event_open` 的 cycles 与 TSC 之比在不同次探针中不稳定（0.87 与 1.14，受并发负载影响）；B 阶段同时记录硬件 cycles 与 TSC 换算值并说明局限。
- 本机不是 Xeon 参考机，绝对吞吐不能与 README 混用。
