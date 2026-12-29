# QOI Next 对比方法

[第四轮结果](results/r4.md)比较 v2 自适应预测与[第三轮 C99](results/r3.md)，包括跨平台实图、同函数对照和独立的 HIP 验证。两版码流互不兼容。

在仓库根目录运行。需要 C99 编译器、Python 3 和 CMake。合成数据生成器复用仓库的 C++14 测试代码，编解码均由 C 编译器编译。POSIX 使用单调时钟，Windows 使用 QueryPerformanceCounter。WSL 下建议把 CMake 构建目录放在 Linux 文件系统，避免挂载盘不支持更改文件权限。

```sh
b=$(mktemp -d)
cmake -S . -B "$b" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DQOIPP_BUILD_TESTS=ON -DQOIPP_BUILD_BENCHMARKS=ON
cmake --build "$b" --target qoi_next_test qoi_next_compare qoi_next_synthetic
ctest --test-dir "$b" -R qoi_next --output-on-failure
(cd "$b" && benchmark/qoi_next_synthetic > syn.list)
(cd "$b" && taskset -c 6 benchmark/qoi_next_compare 11 < syn.list > syn.csv)
python3 benchmark/next/report.py "$b/syn.csv" id family all --check
```

将 CPU 6 换成可用的逻辑核。合成集含原仓库的 8 个 RGB(A) 场景和 5 个 YUV 场景，每个 YUV 场景各用平面和半平面两种布局。尺寸都是 1024×1024。输入文件不参与计时。

## 本地语料

`bin/data` 在 Git 忽略列表中。脚本只读取清单和原始字节，不构造或修改数据。使用清单中的所有完整图像，独立 alpha 平面不当作全彩图像计分。不同内存布局各测一次，计入总量。按布局与样本类型可查看差异。

```sh
python3 benchmark/next/corpus.py > "$b/all.list"
python3 benchmark/next/corpus.py --split dev > "$b/dev.list"
python3 benchmark/next/corpus.py --split rest > "$b/rest.list"
taskset -c 6 "$b/benchmark/qoi_next_compare" 5 < "$b/all.list" > "$b/all.csv"
python3 benchmark/next/report.py "$b/all.csv" category layout family all --check
```

也可传入自建清单。每行按空白分隔，顺序为图像 ID、类别、布局、宽度、高度和路径。ID、类别和路径均不含空白或逗号。支持 `rgb24`、`rgba32`、`i420`、`nv12`、`yuva420p`、`nv12a`。输入是紧排、无头、8 位的完整图像，单张基准图不超过一亿像素。开发集固定选取各类别与布局组合中的第 1、14、27……份输入，其余用于复核。开发集与复核集可能含同一场景的不同布局。

## 与前一版同场比较

`versions.sh` 从指定提交读取参考头文件，在单独的 C99 翻译单元重命名其外部符号。两份参考实现各自解码本版的码流，和上游同进程轮换测试。开发过程中不要用两轮分开跑出的单项最好值计算提速。

同时编入两个 QOI Next 版本时，每次采样执行两遍。第二遍互换新旧版本的执行位置和编解码缓冲区，下一次采样从互换后的顺序开始。每个版本在两个位置上各执行一次，每次都先编码再解码。上游和可选的 LZ4 也执行两遍。先按实现分别平均这两遍的耗时，再取多次采样的中位数。单版本基准仍每次只执行一遍。

```sh
previous=609a47d
bash benchmark/next/versions.sh "$previous" "$b/pair"
taskset -c 6 "$b/pair" 5 < "$b/all.list" > "$b/pair.csv"
python3 benchmark/next/report.py "$b/pair.csv" family layout all --check --tolerance 0
```

需要同时对照 LZ4 Fast 时，可设置环境变量 `LZ4_DIR` 指向含 `lz4.c` 和 `lz4.h` 的源码目录。`versions.sh` 用相同的编译器和优化级别编译这份源码。对上游的比较始终使用默认 C99 实现，不定义 `QOI_NEXT_SIMD`。

### Windows 单核运行

下面的命令使用 PowerShell 7、Git Bash 和 MinGW Clang。将 `12` 换成空闲物理核上的一个逻辑处理器编号，同时观察同核的另一个硬件线程。清单中的相对路径从运行基准时的工作目录解析。

```powershell
$env:CC = 'clang'
bash benchmark/next/versions.sh 609a47d bin/pair.exe
python benchmark/next/corpus.py > bin/all.list
./benchmark/next/pinned.ps1 -Program bin/pair.exe -List bin/all.list -Cpu 12 -Samples 5 > bin/pair.csv
python benchmark/next/report.py bin/pair.csv family layout all --check --tolerance 0
```

`pinned.ps1` 在传入第一张图之前，将单线程基准进程绑定到指定逻辑处理器，并将该进程的优先级设为 High。脚本会读回两项设置，失败时停止。建议固定核和二进制，重复整批测量并反转一次输入顺序，记录各轮差异。不要同时运行多个基准。

### 汇总重复测量

每轮单独保存一份原始 CSV。以下例子合并三轮，先按图像和编解码器匹配，分别取编码和解码耗时的中位数，再汇总吞吐量。输入顺序可以不同，样本、布局、图像尺寸、原始字节数和码流长度必须一致。各轮应使用同一份可执行程序和相同的采样次数。

```sh
python3 benchmark/next/report.py pass1.csv layout family all \
    --repeat pass2.csv --repeat pass3.csv --check --tolerance 0 --csv summary.csv
```

### 计量与验收

- `compare.c` 编译仓库内未改动的 `third_party/qoi.h` 与 `third_party/qoy.h`，替换分配器以复用内存。QOY 使用原生 YCbCr420A 块序，奇数尺寸先复制边缘。重排在计时外完成，给上游最有利的条件。QOI Next 的布局处理全部计时。两边均不做 RGB/YUV 转换。
- 初始编码、解码、逐字节核对后才开始计时，末尾再次核对。每张图轮换编解码器的执行顺序，分别取指定奇数次采样的编码、解码中位数。小图在每次采样中重复处理至少 256 KiB。各项分配、读盘和比对均不计时。
- 每行记录完整帧字节数和纳秒数。汇总 bpp 为总码流字节数乘 8 除以总像素，MP/s 为总像素除以各图中位耗时之和再换算单位。CMake 找到 liblz4 时额外测 `LZ4_compress_fast` 加速因子 1 与 `LZ4_decompress_safe`。LZ4 是无帧头的原始块，解码需外部提供大小。
- `--check` 核对样本匹配，分别比较总计、RGB/YUV 两组和每个布局。每组至少一项改善，压缩字节增长率及任一吞吐下降率均须在容差内。默认 2% 便于观察计时抖动，传入 `--tolerance 0` 做零回退检查。类别和单图结果作为诊断单列，不对每张图作保证。LZ4 只作速度和大小对照。
- 上游 QOY 参考实现的数组下标问题已在 `tests/CMakeLists.txt` 中说明。只在 Release 中测上游，使用独立的 `qoi_next_test` 进行 ASan/UBSan 和 AArch64 功能验证。QEMU 结果不用于计时。
