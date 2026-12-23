# qoipp

qoipp 是 QOI 图像格式的 C++14 头文件库，提供纯内存的编码与解码接口，不包含文件读写或 `stdio` 支持。整图、流式与 range 三种入口共享同一套编码决策与解码状态机。

对合法输入，编码输出与 `qoi_encode` 逐字节一致，解码像素与 `qoi_decode` 一致。核心接口不进行堆分配，也不建立整图或整行中间缓冲区；输入直接读取自调用方缓冲区或迭代器，输出直接写入调用方缓冲区、`Sink` 或输出迭代器。

完整接口、错误码、校验顺序、状态机与性能验收规则见 [docs/design.md](docs/design.md)。

仓库同时提供 QOY 4:2:0 纯 YUV 头文件库 `qoypp`（`include/qoypp.hpp`），支持 `yuv420p`、`yuva420p` 与 `nv12` 平面布局，接口、行为与性能验收见 [docs/qoypp-design.md](docs/qoypp-design.md)，码流语法与校验规则见 [docs/qoy420-spec.md](docs/qoy420-spec.md)。

## 环境要求

- 库本身只需要支持 C++14 的标准 C++ 编译器与标准库头文件，不依赖第三方库；头文件可被多个翻译单元包含，无需实现宏。
- 测试、基准与代码生成检查在 Linux 下使用 CMake 3.16 及更高版本、GCC 或 Clang 验证；qoypp 测试与基准另需 C 编译器编译参照 `third_party/qoy.h`，编译失败测试与 sanitizer 脚本使用 bash。
- 测试与基准需要 CMake、Ninja 或 Make；生成代码检查还需要 GNU `objdump` 与 `nm`。

## 快速使用

入口头文件为 `include/qoipp.hpp`，它在末尾包含 `include/qoipp-inl.hpp`；将 `include` 目录加入包含路径即可使用，两个头文件需放在同一目录。

### 整图编码

```cpp
#include "qoipp.hpp"

#include <cstdint>
#include <vector>

qoipp::desc image{320, 240, 4, qoipp::srgb};
std::vector<std::uint8_t> pixels(static_cast<std::size_t>(image.width) * image.height * image.channels);
// 填入调用方像素数据，像素按 R、G、B、A 顺序存放。

const qoipp::result bound = qoipp::encode_bound(image);
if (bound.ec != qoipp::error::ok) {
    // 处理 invalid_argument 或 size_overflow。
}

std::vector<std::uint8_t> encoded(static_cast<std::size_t>(bound.size));
const qoipp::result r = qoipp::encode(
    image,
    qoipp::bytes_view{pixels.data(), pixels.size()},
    qoipp::byte_buffer{encoded.data(), encoded.size()});
if (r.ec != qoipp::error::ok) {
    // 处理错误；r.size 为失败前已写入 encoded 的字节数。
}
encoded.resize(static_cast<std::size_t>(r.size));
```

`encode` 要求输出容量不小于 `encode_bound` 的返回值。需要按实际压缩长度紧凑输出时，使用流式或 range 接口。

### 整图解码

```cpp
qoipp::desc decoded{0, 0, 0, 0};
const qoipp::result size = qoipp::decode_size(qoipp::bytes_view{encoded.data(), encoded.size()}, 0);
if (size.ec != qoipp::error::ok) {
    // 处理参数、截断、header 或尺寸溢出错误。
}

std::vector<std::uint8_t> output(static_cast<std::size_t>(size.size));
const qoipp::result r = qoipp::decode(
    qoipp::bytes_view{encoded.data(), encoded.size()},
    decoded,
    qoipp::byte_buffer{output.data(), output.size()},
    0);
if (r.ec != qoipp::error::ok) {
    // 处理错误；r.size 为失败前已写入 output 的字节数。
}
output.resize(static_cast<std::size_t>(r.size));
```

`decode`、`decode_range` 与 `decode_size` 的 `channels` 参数为 `0` 时使用 header 声明的通道数，为 `3` 或 `4` 时强制输出到该通道数；强制输出不改变描述符中的 `channels`。`desc` 与 `decoded` 保留 header 中的原始通道数。

### 流式编解码

`encode_begin` 与 `decode_begin` 返回可移动、不可复制的流对象。`append` 接受任意切分的输入，`end` 完成收尾并返回累计写出的字节数。以下示例使用公开的 `buffer_sink` 作为固定容量输出：

```cpp
std::vector<std::uint8_t> buffer(static_cast<std::size_t>(bound.size));
qoipp::encoder<qoipp::buffer_sink> enc = qoipp::encode_begin(
    image,
    qoipp::buffer_sink{qoipp::byte_buffer{buffer.data(), buffer.size()}});

qoipp::error ec = enc.append(pixels.data(), pixels.size());
if (ec == qoipp::error::ok) {
    const qoipp::result r = enc.end();
    if (r.ec == qoipp::error::ok) {
        buffer.resize(static_cast<std::size_t>(r.size));
    }
}
```

自定义 `Sink` 需要提供 `bool write(const std::uint8_t*, std::size_t) noexcept`，按值保存；库不会以长度为 0 调用 `write`。流对象的最终输出长度由 `end().size` 给出，不要求取回 `Sink`。

### range 接口

`encode_range` 与 `decode_range` 接受输入、输出迭代器对，不提供容器重载：

```cpp
std::vector<std::uint8_t> range_output(static_cast<std::size_t>(bound.size));
const qoipp::range_result<std::uint8_t*> r = qoipp::encode_range(
    image, pixels.data(), pixels.data() + pixels.size(), range_output.data());
```

输入迭代器必须满足字节输入迭代器要求，输出迭代器必须支持 `*it = std::uint8_t` 与自增。库不主动扩容或分配输出容器；使用 `std::back_inserter` 时，扩容由底层容器负责。

## 行为要点

- 编码与解码接口通过返回值报告错误，不抛出异常；调用方迭代器抛出的异常会继续向调用方传播。
- 编码输入长度与描述符不符返回 `wrong_size`；输出容量不足返回 `buffer_too_small`；流式 `Sink` 拒绝写入返回 `sink_error`。
- 解码器校验 header、chunk 载荷完整性、像素总数与 8 字节结束标记；截断输入返回 `truncated`，RUN 超出剩余像素数、结束标记字节错误或结束标记后的多余数据返回 `invalid_data`。
- 流对象只有 `active`、`finished`、`failed` 与移动后的无效状态；`finished` 后重复 `end` 是幂等的，且不会再次写 `Sink`。
- 只有原始 `const std::uint8_t*` 与 `std::uint8_t*` 被视为连续存储；`std::vector`、`std::deque` 等容器迭代器走通用迭代器路径，不跨元素使用 `memcpy`。
- 单遍及其他非随机访问输入迭代器无法在不消耗输入的情况下预知区间长度；流式编码器与 `encode_range` 长度不符时在读取过程中或输入结束后以 `wrong_size` 失败，此前已经写出的输出保留在目标中，若 `Sink` 更早拒绝写入则先返回 `sink_error`。指针与随机访问迭代器在写出前完成长度检查，长度不符的输入不会写出数据。
- 逻辑字节数使用 `std::uint64_t`，连续缓冲区长度使用 `std::size_t`；在 `SIZE_MAX` 小于 `UINT64_MAX` 的平台上，无法在连续缓冲区中容纳的逻辑尺寸由容量检查返回 `buffer_too_small`。

## 构建与测试

默认构建只编译测试：

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
(cd build && ctest --output-on-failure)
```

测试覆盖原版 `qoi.h` 差分、手工构造的合法非典型流、错误与优先级、流式切分与生命周期、迭代器约束、编译失败诊断、分配拦截、多翻译单元 ODR、随机输入与随机切分 fuzz。qoypp 测试另外覆盖原版 `qoy.h` 差分与参考实现 ASan 检查、结束标记错误优先级与写入计数、混合类型平面迭代器以及畸形码流 fuzz。

可选检查：

```sh
bash tests/run_sanitizers.sh
bash tests/compile_matrix.sh
QOIPP_FUZZ_ITERATIONS=1000 QOIPP_FUZZ_SEED=0x20261222 ./build/tests/qoipp_test_fuzz
```

运行前确保 `g++` 与 `clang++` 在 PATH 中；可通过 `QOIPP_GXX` 与 `QOIPP_CLANGXX` 指定编译器路径。

## 性能基准

通过 `QOIPP_BUILD_BENCHMARKS=ON` 构建基准程序：

```sh
cmake -S . -B build-benchmark -G Ninja -DCMAKE_BUILD_TYPE=Release -DQOIPP_BUILD_TESTS=OFF -DQOIPP_BUILD_BENCHMARKS=ON
cmake --build build-benchmark -j
./build-benchmark/benchmark/qoipp_bench --samples 25 --size 1024 --cpu 0 \
  --paths whole,range,single,chunk1m,chunk64k,chunk4k,chunk1to16 \
  --report build-benchmark/report.txt --json build-benchmark/results.json
```

基准以 `third_party/qoi.h` 为参照，采用配对样本、交替测量顺序、95% 置信区间与自动复测。验收路径 `range` 使用设计 5.3 节允许的裸指针迭代器对；`range_vec` 使用 `std::vector` 迭代器作为无阈值诊断项；`whole_e2e` 记录与原版默认分配实现的端到端对比。完整方法、阈值与生成代码检查见 [benchmark/README.md](benchmark/README.md)。

同一构建同时产出 qoypp 基准 `qoypp_bench`：

```sh
./build-benchmark/benchmark/qoypp_bench --samples 25 --size 1024 --cpu 0 \
  --paths whole,range,single,chunk1m,chunk64k,chunk4k,chunk1to16 \
  --report build-benchmark/qoypp_report.txt --json build-benchmark/qoypp_results.json
```

`qoypp_bench` 以 `third_party/qoy.h` 纯 YCbCr420A 预分配路径为参照，覆盖三种布局、噪声/渐变/长 RUN/照片/alpha/奇数尺寸用例、整图/range/流式分块路径以及端到端分配与布局转换开销；方法与阈值见 [benchmark/README.md](benchmark/README.md) 的 qoypp 章节。

生成代码检查：

```sh
bash benchmark/check_codegen.sh --compiler g++ --opt -O2 --out build-benchmark/codegen
bash benchmark/check_qoypp_codegen.sh --compiler g++ --opt -O2 --out build-benchmark/codegen-qoypp
```

## 目录结构

- `include/qoipp.hpp`：公共接口与类型的声明。
- `include/qoipp-inl.hpp`：具体实现，由 `qoipp.hpp` 在末尾包含。
- `include/qoypp.hpp`、`include/qoypp-inl.hpp`：QOY 4:2:0 纯 YUV 库的声明与实现。
- `tests/`：正确性、约束、内存、fuzz 与多翻译单元测试。
- `benchmark/`：性能基准与生成代码检查。
- `third_party/qoi.h`：原版 QOI 参考实现，仅用于测试与基准。
- `third_party/qoy.h`：原版 QOY 参考实现，仅用于测试与基准。
- `docs/design.md`：接口、状态机、错误语义与验证方案。
- `docs/qoypp-design.md`、`docs/qoy420-spec.md`：qoypp 设计与 QOY 4:2:0 码流规范。

## 许可

项目按根目录 [LICENSE](LICENSE) 授权。`third_party/qoi.h` 保留其文件内的 MIT 许可声明。
