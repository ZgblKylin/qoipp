# qoipp / qoypp 性能基准与生成代码检查

本目录提供 qoipp 的 `qoipp_bench`、`check_codegen.sh` 与 qoypp 的 `qoypp_bench`、`check_qoypp_codegen.sh`。qoipp 基准以 [third_party/qoi.h](../third_party/qoi.h) 为参照，参数与阈值见 [docs/design.md](../docs/design.md) 5.1–5.3 节；qoypp 基准以 [third_party/qoy.h](../third_party/qoy.h) 的纯 YCbCr420A 路径为参照，参数与阈值见 [docs/qoypp-design.md](../docs/qoypp-design.md) 5.3 节。

## 构建与运行

独立构建：

```sh
cmake -S benchmark -B build-benchmark -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-benchmark -j
```

根 `CMakeLists.txt` 提供 `QOIPP_BUILD_BENCHMARKS` 开关，开启时构建 `qoipp_bench` 与 `qoypp_bench` 两个目标。两个基准目标默认使用 `-O2`，可分别通过 `-DQOIPP_BENCH_OPT_LEVEL=-O3` 与 `-DQOYPP_BENCH_OPT_LEVEL=-O3` 覆盖；参照实现与被测实现使用相同编译器、优化参数与输入。

同时开启 `-DQOIPP_SANITIZE=ON` 时，基准目标自动关闭 `malloc`/`free` 的 `--wrap` 拦截，并仅对上游 `qoy_ref.c`/`qoy_ref_default.c` 关闭 bounds 类 UBSan 检查，使 `qoypp_bench` 可在 ASan+UBSan 下直接运行。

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

## qoypp 基准

### 运行

根构建开启 `QOIPP_BUILD_BENCHMARKS=ON` 后同样可直接运行独立构建：

```sh
cmake -S benchmark -B build-benchmark -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-benchmark -j
./build-benchmark/qoypp_bench \
  --samples 25 --repeats 1 --warmup 3 --prewarm-ms 200 --cpu 0 --size 1024 \
  --bootstrap 10000 --directions both \
  --paths whole,range,single,chunk1m,chunk64k,chunk4k,chunk1to16 \
  --report build-benchmark/qoypp_report.txt --json build-benchmark/qoypp_results.json
```

`--help` 列出全部选项，包括 `--cases`、`--layouts`、`--filter`、`--paths`、`--directions`、`--size`、`--cpu`、`--bootstrap`、`--seed`、`--frame-file`、`--frame-width`、`--frame-height`、`--report`、`--json`、`--no-retest`、`--retest-rounds`、`--retest-scale`、`--retest-samples-mult`、`--retest-repeats-mult`、`--max-retest-dim`、`--list` 与调试用的 `--allow-few-samples`。

### 参照、被测与输入

- 核心参照：`third_party/qoy.h` 的纯 YCbCr420A 路径。`qoy_ref.c` 把 `QOY_MALLOC`/`QOY_FREE` 指向预分配 arena；参照输入输出为块交错布局，计时排除分配、颜色转换与布局转换。三通道块输入在准备阶段额外保留 4 字节可读空间，避免上游在最后一块读取 `qoy_ycbcr420a_t` 时越界，该操作不计时。
- 端到端参照：`qoy_ref_default.c` 使用原版默认 `malloc`/`free`，`whole_e2e` 计时包含平面布局到块交错的转换（编码）或反向转换（解码）以及默认分配成本；其三通道块缓冲同样额外保留 4 字节可读空间（上游 qoy.h 按 10 字节读取最后一个 6 字节块）。
- 被测：`whole`/`range` 使用调用方预分配的平面缓冲区；流式编码输入为连续指针（`single`）或 `std::vector<std::uint8_t>::iterator` 完整块行切片（分块路径），输出使用公开 `qoypp::buffer_sink`；流式解码输入按压缩字节切分（`std::vector` 迭代器），输出直接写入调用方平面缓冲区。
- 用例：`noise`、`gradient`、`ui`（长 RUN/界面）、`photo`（类相机）、`alpha`、`odd_gradient`、`odd_ui` 与外部帧诊断 `frame_file`；每个用例与 `yuv420p`、`yuva420p`、`nv12` 三种布局组合。图像由 `qoypp_bench_image.cpp` 确定性生成；奇数用例取不超过 `--size` 的最大奇数边长；`frame_file` 需通过 `--frame-file` 与 `--frame-width/--frame-height` 提供原始 NV12 帧，不参与默认文件输入。
- 计时前对每个用例、布局、路径与方向逐字节校验：编码输出与原版 `qoy_encode` 一致，解码平面与输入一致，参照解码块缓冲区与 `qoy_decode` 输出一致，流式长度与内容一致。

### 路径与阈值

| 路径 id | 说明 | 参照路径 | 验收下界 |
| --- | --- | --- | --- |
| `whole` | 整图裸指针（三布局） | 原版纯 YCbCr420A 核心（预分配 arena） | 0.98 |
| `range` | 连续 range（裸指针迭代器对） | qoypp 整图裸指针 | 0.98 |
| `range_vec` | 连续 range（`std::vector` 迭代器，诊断项） | qoypp 整图裸指针 | 不设阈值 |
| `single` | 单次流式 append（指针加长度重载） | 原版核心 | 0.98 |
| `chunk1m` | 1 MiB 分块流式 append（迭代器对） | 原版核心 | 0.98 |
| `chunk64k` | 64 KiB 分块流式 append（迭代器对） | 原版核心 | 0.97 |
| `chunk4k` | 4 KiB 分块流式 append（迭代器对） | 原版核心 | 0.95 |
| `chunk1to16` | 1–16 字节分块流式输入（仅解码方向） | 无 | 不设阈值 |
| `whole_e2e` | 整图端到端（补充项） | 原版默认 `malloc`/`free` 与布局转换 | 不设阈值 |
| `chunk4k_ptr` | 4 KiB 指针分块流式（诊断项） | 原版核心 | 不设阈值 |

编码流式主验收路径按完整块行切片（目标字节数取最接近的完整块行数；4 KiB 目标下若单块行超过目标则按单块行），解码流式路径按压缩字节切片。`chunk1to16` 的解码输入依次按 1、2、…、16 字节循环切分。

### 报告与补充指标

统计判定与 qoipp 相同：固定 CPU、预热、交替顺序配对样本、95% bootstrap 置信区间、`pass`/`fail`/`retest`/`info` 判定与自动复测。报告与 JSON 还记录每项的像素吞吐（MPix/s）、原始平面字节吞吐（MiB/s）、压缩码流吞吐（MB/s）、bits/pixel、每帧 P50/P95、IQR、MAD/median 与 cycles/pixel（按运行时记录的 sysfs 主频换算）。`whole_e2e` 额外记录原版默认分配与被测路径每次操作的分配/释放次数（全局 `operator new`/`delete` 拦截，Linux 下通过 `--wrap` 统计 `malloc`/`calloc`/`realloc`/`free`）。

### 生成代码检查

```sh
bash benchmark/check_qoypp_codegen.sh --compiler g++ --opt -O2 --out build-benchmark/codegen-qoypp
```

`qoypp_codegen_probe.cpp` 强制实例化三种布局的 `encode_range`/`decode_range` 裸指针与 `std::vector` 迭代器形式，以及流式 `encode_begin`/`decode_begin` 的指针重载与迭代器对分块 `append`；`check_qoypp_codegen.sh` 反汇编目标文件并拒绝 `__normal_iterator<...>::`、`iterator_traits<...>::`、`std::distance`、`std::advance`、`__iterator_category` 等逐元素迭代器调用/符号以及间接调用，输出报告、调用列表、汇编与符号表。

脚本同时解析 x86-64（`call`、`R_X86_64_*`）与 AArch64（`bl`/`blr`、`R_AARCH64_*`）反汇编；交叉检查时用 `--objdump` 与 `--nm` 指定目标平台的 binutils，例如：

```sh
bash benchmark/check_qoypp_codegen.sh \
  --compiler /path/to/aarch64-none-linux-gnu-g++ \
  --objdump /path/to/aarch64-none-linux-gnu-objdump \
  --nm /path/to/aarch64-none-linux-gnu-nm --opt -O2 --out build-codegen-arm
```

## 编解码对比基准

`codec_compare` 在同一输入上对比 `qoipp` 与上游 `qoi.h`、`qoypp` 与上游 `qoy.h` 的整图编解码，并以 LZ4 frame API 作为通用压缩参照。该目标在 CMake 找到 `lz4.h`、`lz4frame.h` 与 `liblz4` 时构建；安装开发包后重新配置即可启用：

```sh
sudo apt install liblz4-dev
cmake -S benchmark -B build-benchmark -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-benchmark -j
```

LZ4 的搜索缓存变量为 `QOIPP_LZ4_INCLUDE_DIR` 与 `QOIPP_LZ4_LIBRARY`，可通过 `-DQOIPP_LZ4_INCLUDE_DIR=... -DQOIPP_LZ4_LIBRARY=...` 或 `CMAKE_PREFIX_PATH` 指定安装前缀。未找到头文件或库时，CMake 输出 STATUS 信息并跳过 `codec_compare`，`qoipp_bench` 与 `qoypp_bench` 照常构建。

运行：

```sh
./build-benchmark/codec_compare \
  --size 1024 --samples 25 --warmup 3 --prewarm-ms 200 --cpu 0 \
  --cases photo_4ch,ui_4ch --qoy-pairs photo:nv12,ui:nv12 \
  --report build-benchmark/compare.md
```

`--cases` 按用例 id 精确匹配（QOI 用例 id 带通道后缀，QOY 用例 id 不带后缀）；`--layouts` 仅作用于 QOY 部分；`--qoy-pairs` 用 `case:layout` 列表精确选择 QOY 场景，与 `--layouts` 二选一；`--list` 列出用例、布局与实现；`--help` 列出全部选项。未指定 `--report` 时 Markdown 报告输出到标准输出。

报告头部给出生成时间、主机、平台与架构、CPU 型号、编译器版本、`LZ4_versionString()` 与运行配置参数；随后按 QOI 与 QOY 分节输出表格，列为场景、实现、bps、编码 MP/s、解码 MP/s，以及相对基准的 bps、编码、解码百分比。QOI 场景为用例 id，QOY 场景为 `用例/布局`；QOI 基准为 `qoipp`，QOY 基准为 `qoypp`。

指标定义：

- bps = 编码字节数 × 8 / (width × height)。QOI 为 QOI 码流长度，QOY 为 QOY 码流长度，LZ4 为 LZ4 frame 压缩输出长度。
- 编码/解码 MP/s = width × height / 时间（秒）/ 1 000 000，时间取每个（用例、实现、方向）`--samples` 个独立计时样本的中位数。
- 相对百分比 = 该实现数值 / 同节基准实现数值 × 100，保留一位小数；基准实现行写 `100.0%`。bps 百分比越高表示码流越大，MP/s 百分比越高表示越快。

测量在单线程下进行，Linux 使用 `sched_setaffinity` 绑定到 `--cpu` 指定的 CPU（`-1` 选择允许掩码中的首个 CPU）。计时前对首个用例执行 `--prewarm-ms` 毫秒预热，每个测量项再执行 `--warmup` 次预热；每个样本内按轮换顺序依次测量各实现。计时调用使用调用方预分配缓冲和预创建的 LZ4F 上下文；QOI/QOY 参照通过 `qoi_ref_set_arena`/`qoy_ref_set_arena` 使用预分配 arena；LZ4F 的内部缓冲分配计入计时。

对比实现与输入：

- QOI：`qoipp::encode`/`qoipp::decode` 整图裸指针接口，上游 `qoi.h`（`qoi_ref.cpp` 与预分配 arena），LZ4 frame API。LZ4 输入为像素字节。
- QOY：`qoypp::encode`/`qoypp::decode` 整图接口，上游 `qoy.h` 纯 YCbCr420A 路径（`qoy_ref.c` 与预分配 arena），LZ4 frame API。LZ4 输入为所选布局的连续平面字节：`nv12` 为 Y 后接 UV，`yuv420p` 为 Y、U、V，`yuva420p` 为 Y、U、V、A。
- LZ4 使用 frame API 整帧编码/解码，预创建 `LZ4F_cctx` 与 `LZ4F_dctx`；参数为 `frameInfo.blockSizeID=LZ4F_max64KB`、`frameInfo.blockMode=LZ4F_blockLinked`、`frameInfo.contentChecksumFlag=LZ4F_noContentChecksum`、`compressionLevel=0`、`autoFlush=0`。
- QOI 用例来自 `qoipp_bench::image_specs()`；QOY 用例来自 `qoypp_bench::image_specs()` 并排除 `external_nv12`，默认布局为 `yuv420p`、`nv12`、`yuva420p`。

计时前逐字节校验：`qoipp` 与 `qoi_ref` 的编码输出一致，`qoypp` 与 `qoy_ref` 的编码输出一致；两者解码输出均与输入一致（QOY 比较布局平面，上游参照比较块缓冲）；LZ4 压缩输出经 `LZ4F` 解压后与原输入一致。校验失败时程序以非零状态退出。
