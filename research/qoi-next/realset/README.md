# QOI Next 第六轮：真实测试集与基线（realset）

本目录只保存脚本、匿名化汇总 CSV/JSON 与报告。**原始素材与逐项 raw 只在被 .gitignore 忽略的 `bin/qoi-next-research/data/round6/`，不进入项目文件或提交。**
来源文件名/路径、游戏与照片目录映射、窗口标题等只在 ignored `bin/qoi-next-research/data/round6/manifest.json` 中；research 报告和 CSV 只使用匿名 ID（auto_camXX_fYY / winXX / gameXX / photoXX）与匿名 bucket。

## 文件

| 路径 | 内容 |
|---|---|
| `build_dataset.py` | 读取 `source_inventory.json` 与 `raw/auto` 已解码帧，抽样并导出 RGB24/I420/NV12 raw；写 ignored `manifest.json` 与匿名 `results/dataset_stats.json`、`results/dataset_items.csv` |
| `inventory_sources.py` | 只读枚举图片与 CUA 窗口（读取 ignored `source_roots.json` 的匿名→本机目录映射），写 ignored `source_inventory.json`（含本机名，不复制到 research） |
| `prepare_bench_items.py` | 从 manifest 导出 `bin/qoi-next-research/build-realset/items.tsv`（匿名 ID + 相对 raw 路径） |
| `realset_bench.cpp` | 同进程基准：几何/lean-hot 解码、几何编码、LZ4 Frame、原版 QOI/QOY 对照；每样本验证 |
| `build.sh` | WSL g++ `-O2 -std=c++14 -DNDEBUG` 构建到 `bin/qoi-next-research/build-realset/realset_bench` |
| `run_rounds.sh` | 代表性 39 items ×（25 样本 + 3 warmup）× 3 轮，绑 CPU5；日志在 `results/logs/` |
| `summarize.py` | 生成 `results/*.csv`、`results/SUMMARY.md`、`results/checks.json` |
| `scripts/decode_auto.sh` | 7 路 H.265 解码为每帧 I420 raw（ffmpeg rawvideo yuvj420p，与 yuv420p md5 相同），核对帧数/尺寸 |
| `scripts/link_sources.sh` | 在 ignored `round6/sources/` 建匿名符号链接（auto/windows/game0-3/photo_*） |

## 运行顺序（WSL，工作目录=worktree 根）

```bash
wsl -- bash research/qoi-next/realset/scripts/decode_auto.sh
# Windows 侧（带 numpy+Pillow 的 Python；uv 环境亦可）：
python research/qoi-next/realset/inventory_sources.py
python research/qoi-next/realset/build_dataset.py
wsl -- bash research/qoi-next/realset/scripts/link_sources.sh
python research/qoi-next/realset/prepare_bench_items.py
wsl -- bash research/qoi-next/realset/build.sh
wsl -- bash -c 'cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next && bin/qoi-next-research/build-realset/realset_bench --out research/qoi-next/realset/results/screen.json --samples 1 --warmup 0 --cpu 5 --round 1'
wsl -- bash research/qoi-next/realset/run_rounds.sh
python research/qoi-next/realset/summarize.py
```

## 口径

- 帧头：几何/lean-hot 流含 32 B 头；bpp = 8 × 完整流字节 / 像素。LZ4/QOI/QOY 为各自完整字节（含各自头尾）。
- 解码候选：`geom` = geometry 解码（任意宽高 SIMD），`hot` = 未改动 lean-hot 解码；流由 geometry 编码器生成（与 lean-hot 编码器逐字节相同，1960 行筛查与每轮预检均核对）。
- 档位 {2,4} 与 {2,4,5}；无字典、alpha=0、单 Slice、16 样本块、LEFT、SIMD unpack。
- LZ4：Frame API，level 0，64 KB linked block，无 content checksum，同 lean-hot 基准设置。
- QOI：`third_party/qoi.h` 原版参考，经 `benchmark/qoi_ref.cpp` arena；仅 RGB24。QOY：`third_party/qoy.h` 原版参考，经 `benchmark/qoy_ref.c` arena；仅 I420/NV12，3 通道 YCbCr420A 块交错。QOY 的编码/解码耗时含 `layout_to_blocks`/`blocks_to_layout` 平面↔块转换；QOI 原生 RGB24 无转换。二者是参照实现，不是优化基线。
- MP/s 由每轮 25 个样本的 CLOCK_MONOTONIC_RAW 中位数折算（pixels/median_ns）；P95 为每项 P95 的项中位数；instr/B 用 `perf_event_open` 的 instructions 中位数 / raw 输入字节（分母是布局输入字节，不是码流字节）。
- 类别 bucket：auto 按 3840×2160 / 1920×1536 拆；window/game 的 alpha_varying 项单独为 `*_alpha_diag`；photo 为全不透明 16 张。alpha_varying 项的 RGB24/I420/NV12 是“扁平化到 RGB(32,36,43)”诊断输入，不是 alpha 无损结果。

## 本机映射（ignored）

- `bin/qoi-next-research/data/round6/source_roots.json`：匿名键（game0..game3、p_root..p_cats、windows_dir、auto_dir）到本机源目录的映射；`inventory_sources.py` 与 `build_dataset.py` 读取它。
- `bin/qoi-next-research/data/round6/source_links.tsv`：anonymous link name → 源目录（WSL 路径）；`scripts/link_sources.sh` 读取它创建 `round6/sources/`。
- 这两个文件与 `manifest.json`、`source_inventory.json` 一起只存在于 ignored bin/；research 内脚本只用匿名键，不含个人目录/文件名。

## 结果入口

- `results/SUMMARY.md`：自动生成的全部主表。
- `results/all_streams.csv` + `all_streams_summary.csv`：全部 118 items / 196 layout-pairs 的码率（来自 1-sample screen）。
- `results/rep_summary.csv`：代表性 39 items 分 bucket×layout×codec×policy×direction 的三轮汇总。
- `results/rep_items.csv`：逐项×布局×op 的三轮中位/各轮 MP/s、P95、instr/B。
- `results/rep_vs_baseline.csv`：逐项候选 vs hot/LZ4/QOI或QOY 的码率、速度、指令比值。
- `results/rep_encode_vs_lz4.csv` + `rep_encode_vs_lz4_summary.csv`：编码对 LZ4 的逐轮三指标通过。
- `results/dataset_stats.json`、`dataset_items.csv`：匿名化数据集清单与 alpha 统计。
- `results/checks.json`：轮次元数据、行数、校验计数。
- `REPORT.md`：中文结论、限制与缺口。