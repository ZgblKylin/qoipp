# qoipp 性能基准与生成代码检查

本目录提供 `qoipp_bench` 与 `check_codegen.sh`。基准以 [third_party/qoi.h](../third_party/qoi.h) 为参照，采用配对样本、交替测量顺序与非劣效区间判定，参数与阈值见 [docs/design.md](../docs/design.md) 5.1–5.3 节。

## 构建与运行

独立构建：

```sh
cmake -S benchmark -B build-benchmark -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-benchmark -j
```

根 `CMakeLists.txt` 提供 `QOIPP_BUILD_BENCHMARKS` 开关，开启时构建同一目标。基准目标使用 `-O2`，可通过 `-DQOIPP_BENCH_OPT_LEVEL=-O3` 覆盖；参照实现与被测实现使用相同编译器、优化参数与输入。

运行核心验收路径：

```sh
./build-benchmark/qoipp_bench \
  --samples 25 --repeats 1 --warmup 3 --prewarm-ms 200 --cpu 0 --size 1024 \
  --bootstrap 10000 --directions both \
  --paths whole,range,single,chunk1m,chunk64k,chunk4k,chunk1to16 \
  --report build-benchmark/report.txt --json build-benchmark/results.json
```

`--help` 列出全部选项，包括 `--cases`、`--filter`、`--paths`、`--directions`、`--size`、`--cpu`、`--bootstrap`、`--seed`、`--report`、`--json`、`--no-retest`、`--retest-rounds`、`--retest-scale`、`--retest-samples-mult`、`--retest-repeats-mult`、`--max-retest-dim` 与 `--list`。`--samples` 默认 25，非劣效检验要求至少 15 组；`--allow-few-samples` 仅用于调试。默认运行全部路径（包括诊断项 `range_vec` 与 `whole_e2e`）。

## 参照实现与输入

- 参照：`third_party/qoi.h` 定义 `QOI_NO_STDIO`，并把 `QOI_MALLOC` 与 `QOI_FREE` 替换为使用预分配 arena 的实现（`qoi_ref.cpp`），使参照的核心编解码循环不发生堆分配。
- 被测：整图与 range 接口使用调用方缓冲区；流式编解码输出使用公开的 `qoipp::buffer_sink`；流式输入为连续指针（单次 append）或 `std::vector<std::uint8_t>::iterator` 迭代器对（分块 append）。
- 端到端参照：`qoi_ref_default.cpp` 使用原版 `qoi.h` 的默认 `malloc` 与 `free`，仅用于 `whole_e2e` 的时间与分配次数记录。
- 用例：`photo_4ch`、`photo_3ch`、`ui_4ch`、`ui_3ch`、`gradient_3ch`、`noise_4ch`、`noise_3ch`、`alpha_4ch`，覆盖照片、含长 run 的界面图、渐变、噪声、带 alpha 图像以及 3 通道与 4 通道输入；图像由 `bench_image.cpp` 确定性生成，默认尺寸 1024×1024。
- 计时前对每个用例、路径与方向做逐字节校验：编码输出与参照 `qoi_encode` 一致，解码像素与输入像素一致，流式输出长度与内容一致。

## 路径与阈值

| 路径 id | 说明 | 参照路径 | 验收下界 |
| --- | --- | --- | --- |
| `whole` | 整图裸指针 | 原版核心（预分配 arena） | 0.98 |
| `range` | 连续 range（裸指针迭代器对：`const uint8_t*` 输入、`uint8_t*` 输出） | qoipp 整图裸指针 | 0.98 |
| `range_vec` | 连续 range（`std::vector` 迭代器，诊断项） | qoipp 整图裸指针 | 不设阈值 |
| `single` | 单次流式 append（指针加长度重载） | 原版核心 | 0.98 |
| `chunk1m` | 1 MiB 分块流式 append（迭代器对） | 原版核心 | 0.98 |
| `chunk64k` | 64 KiB 分块流式 append | 原版核心 | 0.97 |
| `chunk4k` | 4 KiB 分块流式 append | 原版核心 | 0.95 |
| `chunk1to16` | 1–16 字节分块流式 append（依次循环 1 到 16 字节） | 无 | 不设阈值 |
| `whole_e2e` | 整图端到端（补充项） | 原版默认 `malloc`/`free` | 不设阈值 |

编码与解码方向运行同一组路径。设计 5.3 允许 range 输入使用裸字节指针或随机访问的连续容器迭代器，并规定只有裸指针被视为连续存储；因此验收路径 `range` 使用裸指针迭代器对调用 `qoipp::encode_range` 与 `qoipp::decode_range`，参照路径为 qoipp 整图裸指针。`range_vec` 使用 `std::vector` 迭代器形式，不设阈值，仅记录通用连续容器迭代器的逐元素访问开销，不参与非劣效判定。

`whole_e2e` 中，参照 `qoi.h` 每次编解码都使用默认堆分配并在调用返回后释放，被测 qoipp 复用调用方预分配缓冲区；报告额外记录每次操作的分配与释放次数（拦截全局 `operator new` 与 `delete`，Linux 下同时用 `--wrap` 拦截 `malloc`、`calloc`、`realloc` 与 `free`）。该路径不参与七条核心路径的非劣效判定。

分块流式路径对像素输入（编码）或 QOI 流（解码）按块大小切分，通过迭代器对重载 `append(first, last)` 提交；报告记录块大小与 append 调用次数。1–16 字节路径依次按 1、2、…、16 字节切分，并逐步处理末块。

## 统计与判定

1. 启动时用 `sched_setaffinity` 将基准进程绑定到单个 CPU（默认 CPU 0，`--cpu -1` 选择第一个允许的 CPU），单线程运行。报告记录 CPU 型号、绑核、governor、运行前后频率、在线 CPU 列表与运行前后系统 loadavg。
2. 开始计时前，首个用例先进行 `--prewarm-ms` 毫秒（默认 200）的参照编解码预热，使 CPU 频率与缓存进入稳定状态；每个用例、路径与方向再预热 `--warmup` 次（默认 3），随后采集 `--samples` 组配对样本（默认 25）。
3. 每组配对样本内交替顺序：偶数样本先测参照再测被测，奇数样本先测被测再测参照。每次测量可执行 `--repeats` 次并取平均（默认 1）。
4. 单组吞吐比 `R_s = 被测吞吐 / 参照吞吐 = t_ref / t_test`；两项处理的像素字节数相同。
5. 报告给出参照、被测与比值的中位数、IQR、MAD 与中位数之比、吞吐中位数（MiB/s = pixel bytes / time），以及 `R` 的 95% 置信区间。
6. 置信区间采用配对样本比值中位数的百分位 bootstrap：每个项目使用固定随机种子（由 `--seed` 与项目标签导出），重采样 `--bootstrap` 次（默认 10000），取排序后中位数的 2.5% 与 97.5% 分位数。
7. 判定规则：置信区间下界不小于阈值判为 `pass`；上界小于阈值判为 `fail`；区间跨过阈值判为 `retest`，不得记为通过；无阈值路径标记为 `info`，仅报告数值。

自动复测规则（默认开启，`--no-retest` 关闭）：

- 初始 `retest` 项最多复测 `--retest-rounds` 轮；第 r 轮样本数乘以 `--retest-samples-mult` 的 r 次方，内层重复次数乘以 `--retest-repeats-mult` 的 r 次方，图像宽高乘以 `--retest-scale` 的 r 次方，受 `--max-retest-dim` 限制。复测仍为 `retest` 时最终保持 `retest`，不得记为通过。
- 初始 `fail` 项额外进行一轮确认复测，参数同上（r=1）。确认复测为 `fail` 或仍无法给出结论时最终保持 `fail`；复测转为 `pass` 时报告注明初始规模失败与复测通过，并保留所有轮次数据。
- 初始 `pass` 项不复测，避免对已通过项反复抽样。
- 人类可读报告与 JSON 保留所有轮次的样本数、重复次数、图像尺寸、统计量与状态。

## 生成代码检查

```sh
bash benchmark/check_codegen.sh --compiler g++ --opt -O2 --out build-benchmark/codegen
```

1. `codegen_probe.cpp` 以 `-std=c++14 -O2 -DNDEBUG` 编译，包含 `qoipp.hpp`，用 `noinline` 包装强制发射 `encode_range` 与 `decode_range` 的裸指针形式、`std::vector<std::uint8_t>::iterator` 形式、流式 `encode_begin` 与 `decode_begin` 的迭代器对分块 `append`（输出为 `qoipp::buffer_sink`），以及流式 `append` 的指针加长度重载。
2. `check_codegen.sh` 用 `objdump -drC` 反汇编目标文件，把每条 `call` 指令与 `R_X86_64_*` 重定位符号配对，并保留 `-S` 汇编、`nm -C` 符号表与反汇编文本。
3. 禁止模式包括 `__normal_iterator<...>::`、`iterator_traits<...>::`、`std::distance`、`std::advance` 与 `__iterator_category`，覆盖逐元素迭代器成员与工具函数调用；同时检查目标文件符号表中不存在这些符号，并检查探针路径中不存在间接调用。
4. 允许调用 `qoipp` 内部辅助函数、`memcpy`、`memset` 与异常运行时；完整调用列表写入报告，供人工复核。
5. 输出目录包含 `codegen_report_<tag>.txt`、`.calls.txt`、`.disasm.txt`、`.symbols.txt`、`.o`、`.s`，以及命中时的 `forbidden_calls`、`forbidden_symbols`、`indirect_calls` 文件；检查通过时退出码为 0。

`--compiler` 可指向 PATH 中的编译器或本机 Clang 包装器，`--opt` 可切换为 `-O3`。
