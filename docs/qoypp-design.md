# qoypp 设计方案

## 1. 目标与范围

qoypp 是 QOY 的 C++14 头文件实现，入口头文件为 `qoypp.hpp`，只保留纯 YUV 的内存编解码能力：编码器把调用方的 YUV 平面的像素字节转换为 QOY 码流，解码器把码流还原到调用方提供的 YUV 平面。当前阶段只实现 QOY 4:2:0 码流，规范见 [qoy420-spec.md](qoy420-spec.md)；整图、流式与 range 入口共用同一套块编码决策与解码状态机。

支持的存储格式为 `yuv420p`、`yuva420p` 与 `nv12`。`format` 枚举同时登记 `yuv422p`、`yuva422p` 与 `yuyv` 作为占位项；当前阶段把它们作为 `desc.format` 或 `decode_size` 输出格式传入时返回 `invalid_argument`，码流 header 的 `channels` 也只接受 3 与 4，其它值返回 `invalid_header`。4:2:2 的码流规范与接口留到后续设计。

范围外包括：原版 QOY 的 RGBA 与 YCbCr 颜色转换、任何 RGB 格式、`qoy_read`/`qoy_write` 及文件或 `stdio` 处理、原地编解码、由库分配、扩缩或返回输出容器、平面 stride 参数。平面数据按紧密排列的连续内存访问；需要行跨度时，调用方自行切片或复制。range 接口的元素类型是字节，不直接接受像素结构体。

设计约束：

- 使用 C++14，以头文件形式交付：`qoypp.hpp` 保留公共接口与类型声明并在末尾包含 `qoypp-inl.hpp`，可被多个翻译单元包含。
- 核心接口不进行堆分配，不建立整图或整行中间缓冲区。
- 输入数据直接从调用方平面内存或输入迭代器读取，输出直接写入调用方平面缓冲区、输出迭代器或 Sink。
- 对合法输入，4:2:0 编码输出与上游 `qoy.h` 的纯 YCbCr420A 路径逐字节一致，解码的真实图像像素与 `qoy_decode` 一致。

### 1.1 与 qoipp 接口的对应关系

qoypp 沿用 qoipp 的命名空间、`desc`/`error`/`result`/`bytes_view`/`byte_buffer`/`buffer_sink` 形式与三类入口（整图、流式、range），差异来自 YUV 的平面数据与 2×2 块布局：

- 描述符用 `format` 取代 `channels`，取值是布局枚举而不是 3/4 通道数；header 仍只区分是否带 alpha。
- 多平面输入输出通过多个参数传递，不引入平面容器结构体。
- 4:2:0 码流按 2×2 块处理，块行与 YUV 平面行优先顺序不一致：流式编码器的像素 `append` 以完整的块行为切片单位，流式解码器写入调用方的可随机访问平面缓冲区；range 的多平面迭代器也要求随机访问。压缩输入仍然可以按任意字节切分。

## 2. 公共接口

接口位于命名空间 `qoypp`，使用 `std::uint8_t` 表示字节。逻辑字节数使用固定宽度 `std::uint64_t`，描述当前进程内连续内存的长度使用 `std::size_t`。库通过返回值报告错误；整图接口、流式对象的 `status`/`end` 与 `append` 的指针加长度重载为 `noexcept`。迭代器异常的处理见 2.3 与 2.4 节。

### 2.1 类型、错误与结果

```cpp
namespace qoypp {

enum format : std::uint8_t {
    yuv420p = 1,
    yuva420p = 2,
    yuv422p = 3,   // 占位，当前不支持
    yuva422p = 4,  // 占位，当前不支持
    yuyv = 5,      // 占位，当前不支持
    nv12 = 6
};

enum colorspace : std::uint8_t {
    srgb = 0,
    linear = 1
};

struct desc {
    std::uint32_t width;
    std::uint32_t height;
    std::uint8_t format;
    std::uint8_t colorspace;
};

enum class error : std::uint8_t {
    ok = 0,
    invalid_argument,
    invalid_state,
    invalid_header,
    truncated,
    invalid_data,
    buffer_too_small,
    wrong_size,
    sink_error,
    caller_exception,
    size_overflow
};

struct result {
    error ec;
    std::uint64_t size;
};

template <class OutIt>
struct range_result {
    error ec;
    std::uint64_t size;
    OutIt out;
};

template <class... OutIts>
struct decode_range_result {
    error ec;
    std::uint64_t size;
    std::tuple<OutIts...> out;
};

struct bytes_view {
    const std::uint8_t* data;
    std::size_t size;
};

struct byte_buffer {
    std::uint8_t* data;
    std::size_t size;
};

class buffer_sink {
public:
    explicit buffer_sink(byte_buffer target) noexcept;
    bool write(const std::uint8_t* data, std::size_t size) noexcept;
};

result encode_bound(const desc& image) noexcept;
result decode_size(bytes_view encoded, unsigned format = 0) noexcept;
error peek_header(bytes_view encoded, desc& image) noexcept;

// 整图编码；输出格式由 desc.format 决定，平面参数个数必须与之匹配
result encode(const desc& image, bytes_view y, bytes_view u, bytes_view v,
              byte_buffer out) noexcept;
result encode(const desc& image, bytes_view y, bytes_view u, bytes_view v,
              bytes_view a, byte_buffer out) noexcept;
result encode(const desc& image, bytes_view y, bytes_view uv,
              byte_buffer out) noexcept;

// 整图解码；输出格式由输出平面参数个数决定
result decode(bytes_view encoded, desc& image,
              byte_buffer y, byte_buffer u, byte_buffer v) noexcept;
result decode(bytes_view encoded, desc& image,
              byte_buffer y, byte_buffer u, byte_buffer v, byte_buffer a) noexcept;
result decode(bytes_view encoded, desc& image,
              byte_buffer y, byte_buffer uv) noexcept;

} // namespace qoypp
```

`desc.format` 的取值对应三类可编码格式：

| `desc.format` | 输入/输出平面参数 | header `channels` |
| --- | --- | --- |
| `yuv420p` | `y, u, v` | 3 |
| `yuva420p` | `y, u, v, a` | 4 |
| `nv12` | `y, uv` | 3 |
| `yuv422p`、`yuva422p`、`yuyv` | 占位，不接受 | — |

格式枚举值显式固定，后续扩展不得改变；0 不是合法的 `desc.format` 或码流格式，仅在 `decode_size` 的 `format` 参数中表示跟随 header。`nv12` 与 `yuv420p` 描述同一幅 4:2:0 图像，只是内存布局不同，因此码流 header 都为 `channels = 3`；`yuva420p` 写 `channels = 4`。`peek_header`、`decode`、`decode_range` 与 `decoder::image_desc` 返回的 `desc.format` 使用码流对应的规范格式：header `channels = 3` 对应 `yuv420p`，`channels = 4` 对应 `yuva420p`。输出布局与强制输出 alpha 不修改 `desc.format`。

`desc.colorspace` 的取值 0 与 1 分别对应 `qoypp::srgb` 与 `qoypp::linear`；与 qoipp 一样仅保存并校验，不影响编解码。

对写出输出的接口，`result::size` 表示写入输出的字节数：编码接口为编码后的字节数，解码接口为解码后的像素字节数，流式 `end` 为整个流累计写出的字节数。成功时 `size` 为完整输出长度；失败时为失败前已经写入的字节数。整图编码与流式编码的写出是顺序前缀，失败前写入的内容保留；整图与流式解码写入多个平面缓冲区，失败时 `size` 是各平面已写入字节的总数，不代表某个平面的连续前缀。range 接口的 `size` 含义相同。

逻辑尺寸使用固定宽度 `std::uint64_t`；连续内存长度使用 `std::size_t`。逻辑尺寸不能被当前平台的 `std::size_t` 容纳时，整图接口无法提供相应缓冲区，容量检查返回 `buffer_too_small`；`encode_bound`、`decode_size` 与流式计数器不因 `size_t` 宽度截断。

错误码含义与 qoipp 一致：

| 错误码 | 含义 |
| --- | --- |
| `invalid_argument` | 非法描述符、占位或不支持的 `format`、`format` 与平面参数个数不匹配、空指针配非零长度等参数。 |
| `invalid_state` | 流生命周期错误，包括对已结束或已移动对象的非法调用。 |
| `invalid_header` | header 校验失败。 |
| `truncated` | 解码输入在 header、chunk 载荷或结束标记处不足。 |
| `invalid_data` | 块数据区 chunk 起始位置出现结束标记字节、无 alpha 码流出现 alpha chunk、alpha chunk 位置非法、RUN 超出剩余块数、结束标记字节错误或结束标记后的多余数据。 |
| `buffer_too_small` | 整图接口与流式解码平面缓冲区的显式容量检查失败。 |
| `wrong_size` | 编码输入的平面字节数与期望值不一致，或流式编码的切片不是合法的块行切片。 |
| `sink_error` | Sink 写入失败。 |
| `caller_exception` | 迭代器重载因调用方迭代器抛出异常而中止流；异常已向调用方传播。 |
| `size_overflow` | 逻辑尺寸计算超过 `std::uint64_t`。 |

`encode_bound` 不写输出，校验描述符并返回编码结果容量的上界。对 `bw = (width + 1) / 2`、`bh = (height + 1) / 2`，上界为 `14 + bw * bh * (带 alpha ? 12 : 7) + 8`；`yuv420p` 与 `nv12` 按无 alpha 计算，`yuva420p` 按带 alpha 计算。描述符非法或 `format` 为占位值时返回 `invalid_argument`；块数或上界计算超过 `uint64_t` 时返回 `size_overflow`；失败时 `size = 0`。`bw`、`bh`、`cw`、`ch` 的加法与乘法在 `uint64_t` 中完成，`width + 1` 不得按 `uint32_t` 回绕。

`encode` 要求 `out.size >= encode_bound(image).size`，并在输入平面长度检查之前执行该输出容量检查；不足返回 `buffer_too_small`。需要按实际压缩长度紧凑输出时使用流式或 range 接口。

`decode_size` 不写输出，成功时返回目标输出格式所需的像素字节总数：`yuv420p` 与 `nv12` 为 `width * height + 2 * cw * ch`，`yuva420p` 为 `2 * width * height + 2 * cw * ch`，其中 `cw = (width + 1) / 2`、`ch = (height + 1) / 2`。`format` 为 0 表示采用 header 的规范格式；非零值必须是 `yuv420p`、`yuva420p` 或 `nv12`，占位值返回 `invalid_argument`。`decode_size` 只解析 header，不校验后续 chunk 与结束标记；参数错误返回 `invalid_argument`，输入不足 14 字节返回 `truncated`，header 非法返回 `invalid_header`，输出字节数超过 `uint64_t` 返回 `size_overflow`；失败时 `size = 0`。`format` 参数按 `unsigned` 完整范围校验后再映射到内部格式码，禁止先截断为 8 位（例如 257 不得被视为 `yuv420p`）；`decode_size` 只返回总字节数，按平面分配时调用方需根据 header 宽高和目标格式按规范第 4 节公式分别计算各平面容量。

`peek_header` 读取并校验 header，成功时把规范格式写入 `desc.format`；不接受输出格式参数，不计算输出字节数，也不返回 `size_overflow`。

整图 `decode` 的输出格式由平面参数个数决定：当前阶段 header 只允许 4:2:0，三个平面为 `yuv420p`，四个平面为 `yuva420p`，两个平面为 `nv12`。header 校验失败时不修改调用方的 `desc`；header 合法后立即填充规范描述符，之后即使因 `size_overflow`、容量、截断、数据或结束标记失败仍保留。header `channels = 4` 而目标为无 alpha 格式时丢弃 alpha 输出；header `channels = 3` 而目标为 `yuva420p` 时输出 alpha 255。强制输出不修改 `desc.format`。

### 2.2 流式接口

```cpp
template <class Sink>
class encoder {
public:
    error status() const noexcept;

    error append(const std::uint8_t* y, std::size_t y_size,
                 const std::uint8_t* u, std::size_t u_size,
                 const std::uint8_t* v, std::size_t v_size) noexcept; // yuv420p
    error append(const std::uint8_t* y, std::size_t y_size,
                 const std::uint8_t* u, std::size_t u_size,
                 const std::uint8_t* v, std::size_t v_size,
                 const std::uint8_t* a, std::size_t a_size) noexcept; // yuva420p
    error append(const std::uint8_t* y, std::size_t y_size,
                 const std::uint8_t* uv, std::size_t uv_size) noexcept; // nv12

    template <class YIt, class UIt, class VIt>
    error append(YIt y_first, YIt y_last, UIt u_first, UIt u_last,
                 VIt v_first, VIt v_last);
    template <class YIt, class UIt, class VIt, class AIt>
    error append(YIt y_first, YIt y_last, UIt u_first, UIt u_last,
                 VIt v_first, VIt v_last, AIt a_first, AIt a_last);
    template <class YIt, class UVIt>
    error append(YIt y_first, YIt y_last, UVIt uv_first, UVIt uv_last);

    result end() noexcept;
};

template <class Sink>
encoder<Sink> encode_begin(const desc& image, Sink sink);

class decoder {
public:
    error status() const noexcept;
    error append(const std::uint8_t* data, std::size_t size) noexcept;
    template <class InIt>
    error append(InIt first, InIt last);
    result end() noexcept;
    const desc* image_desc() const noexcept;
};

decoder decode_begin(byte_buffer y, byte_buffer u, byte_buffer v) noexcept;
decoder decode_begin(byte_buffer y, byte_buffer u, byte_buffer v, byte_buffer a) noexcept;
decoder decode_begin(byte_buffer y, byte_buffer uv) noexcept;
```

`encode_begin` 在 begin 阶段校验描述符（`format` 受支持、宽高非零、colorspace）以及 `encode_bound` 是否溢出，然后写出 14 字节 header；若 Sink 拒绝 header 写入，返回对象直接进入 `failed` 并保存 `sink_error`。平面个数不在 begin 阶段确定，`format` 与 `append` 重载的匹配检查在 `append` 入口完成；输入在后续 `append`/`end` 中按块行切片检查。`decode_begin` 的三个重载分别选择 `yuv420p`、`yuva420p` 与 `nv12` 输出布局，在 begin 阶段检查缓冲区参数的空指针与长度组合，header 在后续 `append` 中解析；header 合法后检查输出字节数是否溢出以及每个输出平面的容量。header 的 `channels` 决定是否解析 alpha chunk，输出重载是否包含 alpha 平面决定是否写出 alpha。

流式编码器的三个 `append` 重载分别对应三种布局：三平面重载仅用于 `desc.format = yuv420p`，四平面重载仅用于 `yuva420p`，两平面重载仅用于 `nv12`。`append` 入口先检查重载与 `desc.format` 是否匹配；不匹配返回 `invalid_argument`、使流进入 `failed`，且不为该次调用写出数据。匹配后，像素 `append` 以**完整块行切片**为单位。420 的块是 2×2，同一块行的 Y 与 A 覆盖两行图像（高度为奇数时最后一个块行只覆盖一行），色度覆盖一行。一次 `append` 必须为所有输入平面提供相同数量的连续块行 `k`（`1 <= k <= 剩余块行数`）：

- `yuv420p`：`y_size` 等于这 `k` 个块行对应的图像行数乘以 `width`，`u_size` 与 `v_size` 都等于 `k * cw`；
- `yuva420p`：在前者基础上 `a_size` 等于 `y_size`；
- `nv12`：`y_size` 等于对应图像行数乘以 `width`，`uv_size` 等于 `k * 2 * cw`。

重载与 `desc.format` 匹配时，所有平面长度全为 0 的切片是合法的空操作，返回 `ok` 且不调用 Sink；只要部分平面长度为 0 或长度不符合任何合法的连续块行切片，就返回 `wrong_size` 并使流进入 `failed`。`end` 在写出待处理 run 与结束标记之前确认所有块行都已收到，不足时返回 `wrong_size` 且不写出收尾数据。

`decoder` 的压缩输入 `append` 接受任意字节切分，包括 header、chunk、alpha chunk、run 与结束标记的任意位置切分；输出直接写入 `decode_begin` 传入的可随机访问平面缓冲区，不使用顺序 Sink。这是 4:2:0 块顺序与平面行优先顺序不一致的必要选择：对顺序 Sink 输出，块行内的两行 Y 会被交错写出，需要整行暂存才能还原平面顺序；直接写平面缓冲区可以在不建立行缓冲区的前提下按块写入两个行位置。`decoder` 因此不是模板类，输出目标固定为调用方提供的 `byte_buffer`。

`encoder<Sink>` 在实例化时检查 `Sink::write(const std::uint8_t*, std::size_t)` 可调用、返回值严格为 `bool` 且为 `noexcept`；不满足时触发 `static_assert`。Sink 语义与 qoipp 相同：返回 `true` 表示全部字节已被接受；返回 `false` 表示本次没有接受任何字节，流以 `sink_error` 失败且后续不再调用 Sink；库不会以 `size == 0` 调用 `write`。`buffer_sink` 是唯一获得直接写入特化的 Sink。

`encoder` 与 `decoder` 没有公开默认构造函数，只能由 `encode_begin` 或 `decode_begin` 返回。`decoder` 只保存固定状态与 `byte_buffer` 句柄，三个 `decode_begin` 重载及 `decoder` 的移动操作声明为 `noexcept`。`decoder::image_desc()` 在 header 尚未解析、header 校验失败或对象被移动后返回 `nullptr`；header 解析成功后立即返回指向对象内描述符的指针，之后即使流因 `size_overflow`、`buffer_too_small`、`truncated`、`invalid_data` 或 `caller_exception` 进入 `failed` 仍返回该指针。

流式编码输出与整图编码逐字节一致；实现不能在 Sink 上回改已经写出的字节，因此编码器保存待定 run 计数。写出顺序满足：当前块需要 alpha chunk 时，先 flush 前一块遗留的待定 run chunk 再写 alpha chunk；当前块 YCbCr 差分非零时先 flush 待定 run 再写 YCbCr chunk；差分全零时递增待定 run，达到单 chunk 上限 32769 时先写出再开始新 run；`end` 写出待定 run 与结束标记。

### 2.3 range 接口

```cpp
template <class YIt, class UIt, class VIt, class OutIt>
range_result<OutIt> encode_range(const desc& image,
    YIt y_first, YIt y_last, UIt u_first, UIt u_last,
    VIt v_first, VIt v_last, OutIt out);

template <class YIt, class UIt, class VIt, class AIt, class OutIt>
range_result<OutIt> encode_range(const desc& image,
    YIt y_first, YIt y_last, UIt u_first, UIt u_last,
    VIt v_first, VIt v_last, AIt a_first, AIt a_last, OutIt out);

template <class YIt, class UVIt, class OutIt>
range_result<OutIt> encode_range(const desc& image,
    YIt y_first, YIt y_last, UVIt uv_first, UVIt uv_last, OutIt out);

template <class InIt, class YOut, class UOut, class VOut>
decode_range_result<YOut, UOut, VOut> decode_range(
    InIt first, InIt last, YOut y, UOut u, VOut v, desc* image);

template <class InIt, class YOut, class UOut, class VOut, class AOut>
decode_range_result<YOut, UOut, VOut, AOut> decode_range(
    InIt first, InIt last, YOut y, UOut u, VOut v, AOut a, desc* image);

template <class InIt, class YOut, class UVOut>
decode_range_result<YOut, UVOut> decode_range(
    InIt first, InIt last, YOut y, UVOut uv, desc* image);
```

range 接口只提供迭代器重载，不接受容器对象；容器通过 `.begin()` 与 `.end()` 取得迭代器后调用。`encode_range` 的 `desc.format` 必须与平面参数个数匹配，占位格式返回 `invalid_argument`；当前阶段 header 只允许 4:2:0，`decode_range` 的输出布局由输出迭代器个数决定，三个为 `yuv420p`、四个为 `yuva420p`、两个为 `nv12`，与整图 `decode` 相同。压缩输入与压缩输出按字节迭代器处理：`encode_range` 的输入平面迭代器与 `decode_range` 的各输出平面迭代器必须是随机访问字节迭代器，因为 2×2 块读写需要同时对两行位置寻址；`encode_range` 的压缩输出迭代器可以是普通输出迭代器或 `std::back_insert_iterator`，`decode_range` 的压缩输入迭代器可以是单遍输入迭代器，与 qoipp 相同。

`encode_range` 要求每个输入平面区间恰好包含对应平面尺寸的字节数，不足或多余均返回 `wrong_size`；长度可从随机访问迭代器一次性取得，长度校验在写出任何编码字节之前完成。`decode_range` 要求压缩输入区间包含完整的 QOY 码流。range 接口不检查输出容量，调用方必须保证输出迭代器指向足够的空间。`encode_range` 成功时 `range_result::out` 指向最后写出的编码字节之后；失败时已写出的输出不撤回，`out` 指向失败前已顺序写出的字节之后；调用方迭代器抛出异常时不返回 `range_result`。

`decode_range` 的 `image` 参数必须显式传入（可为 `nullptr`），不带默认值：放在输出迭代器之后时，默认实参会与多平面输出重载在 `nullptr` 或 `0` 实参下发生重载歧义。header 校验失败时不修改 `*image`；header 合法后立即填充非空的 `image`，之后即使因 `size_overflow`、截断、数据或结束标记失败仍保留。成功时 `decode_range_result::out` 的每个元素等于对应输出起始迭代器加上该平面写入的字节数；失败时等于对应起始迭代器加上失败前写入该平面的字节数。这个计数不代表连续前缀，因为 420 输出是按块随机位置写入的。输入或输出迭代器抛出异常时，异常向调用方传播且不返回结果，已写入输出迭代器的部分数据不撤回。

### 2.4 流式生命周期、复制与移动

流对象只有 `active`、`finished`、`failed` 和移动后的无效状态。begin 阶段失败时，返回的对象直接处于 `failed`，首次错误由 `status()` 给出。状态转换如下：

| 当前状态 | 操作 | 行为 |
| --- | --- | --- |
| `active` | 格式匹配的空切片 `append`（所有平面长度为 0，指针可为空或非空；解码为 `append(data, 0)` 或空迭代器区间） | 返回 `ok`，状态不变，不调用 Sink、不写输出。 |
| `active` | 编码 `append` 合法块行切片 | 返回 `ok`，保持 `active`；即使已接收完整图像，也要等 `end` 成功才转为 `finished`。 |
| `active` | 编码 `append` 重载与 `desc.format` 不匹配 | 返回 `invalid_argument`，转为 `failed`，不写出编码数据。 |
| `active` | 编码 `append` 切片长度非法或超过剩余块行 | 返回 `wrong_size`，转为 `failed`，不为该切片写出编码数据。 |
| `active` | 解码 `append` 出现非法块数据、RUN 超出剩余块数、结束标记字节错误或结束标记后的多余数据 | 返回 `invalid_data`，转为 `failed`。 |
| `active` | `end` 时输入不足 | 编码返回 `wrong_size`，解码返回 `truncated`；转为 `failed`。 |
| `active` | `append` 或 `end` 中 Sink 拒绝写入 | 返回 `sink_error`，转为 `failed`。 |
| `active` | 解码输出平面容量不足 | 返回 `buffer_too_small`，转为 `failed`。 |
| `active` | `append` 的调用方迭代器操作抛出异常 | 异常向调用方传播；流转为 `failed`，首个错误记为 `caller_exception`，已写入输出保留。 |
| `active` | `end` 成功完成 | 写出收尾数据，转为 `finished`，返回 `result{ok, 累计写出字节数}`。 |
| `finished` | `append` | 返回 `invalid_state`，保持 `finished`。 |
| `finished` | `end` | 幂等，返回首次成功结束时的 `result`，不再写 Sink 或输出。 |
| `failed` | `append` 或 `end` | `append` 返回首次错误，`end` 返回 `result{首次错误, 失败前已写出的字节数}`；不处理输入，也不写出数据。 |
| 移动后的对象 | 任意操作 | 有错误码返回值的操作返回 `invalid_state`；`image_desc()` 返回 `nullptr`；`end` 返回 `result{invalid_state, 0}`。 |

`active` 状态下任何未列出的非 `ok` 返回同样使流进入 `failed` 并保存首次错误，例如空指针配非零长度返回 `invalid_argument`。`status` 在 `active` 与 `finished` 返回 `ok`，在 `failed` 返回首次错误，在移动后的对象返回 `invalid_state`。`append` 与 `end` 首先处理流状态：移动后的对象返回 `invalid_state`，`finished` 的 `append` 返回 `invalid_state`、`end` 幂等返回首次成功结果，`failed` 返回首次错误且不处理输入；只有 `active` 状态才检查重载与 `desc.format` 匹配、空指针参数、切片长度和输入内容。

`append` 的迭代器重载在入口安装 RAII 状态守卫。解码 header 解析成功后立即提交到流对象，不参与后续回滚；同一 `append` 先解析 header、随后读取 chunk 时迭代器抛出异常，`image_desc` 仍返回已提交的描述符。守卫在异常展开期间把流标记为 `failed`、记录 `caller_exception`，并保留已经写完的输出字节计数；其余半更新的热循环局部状态不写回对象。异常继续向调用方传播，此后 `status`、`append` 和 `end` 按 `failed` 行返回 `caller_exception`。进入函数体后的迭代器复制、比较、解引用、自增以及随机访问平面迭代器的 `-`、`+`、`[]` 运算异常均按上述规则处理；实参进入 `append` 之前的复制构造异常不属于此保证。

编码器与解码器禁止复制构造和复制赋值，允许移动构造与移动赋值。移动转移流状态与 Sink 或平面缓冲区，被移动后的源对象进入无效状态；移动赋值覆盖目标原有流状态，目标中未完成的数据不会收尾。自移动赋值是无操作；从移动后的无效对象移动得到的目标也处于无效状态。编码器的 `Sink` 必须可移动构造，使用移动赋值时还必须可移动赋值；`encode_begin` 与 `decode_begin` 按值返回流对象，因此 C++14 下不要求 `Sink` 可复制。`decode_begin` 的 `byte_buffer` 按值保存，移动流对象转移缓冲区句柄。

### 2.5 类型约束与编译期诊断

整图接口使用字节视图与平面参数，不做迭代器类型分派。流式与 range 的迭代器路径使用库内的 C++14 类型特征检查输入、输出迭代器，并用 `static_assert` 给出诊断；不得直接对未知类型实例化 `std::iterator_traits`。检测方式与 qoipp 相同：先确认迭代器成员与操作存在，再检查元素类型与迭代器类别。

| 类型或表达式 | 分派 | 说明 |
| --- | --- | --- |
| `const std::uint8_t*` | 输入指针核心 | 只读输入。 |
| `std::uint8_t*` | 输入或输出指针核心 | 作为输入按只读处理，作为输出写入。 |
| `std::vector<std::uint8_t>::iterator` | 随机访问迭代器路径 | 批量长度检查与直接索引访问，依靠编译器内联优化。 |
| `std::deque<std::uint8_t>::iterator` | 随机访问迭代器路径 | 非连续存储，按迭代器算术与索引访问，不跨元素使用 `memcpy`。 |
| `std::back_insert_iterator<std::vector<std::uint8_t>>` | 仅压缩输出迭代器可用 | 由底层容器负责扩容；不能作为 YUV 平面输出迭代器。 |
| 单遍输入迭代器 | 仅压缩解码输入可用 | 顺序读取码流；不能作为 `encode_range` 的平面输入迭代器。 |
| `std::uint32_t*` | 编译期拒绝 | 元素不是字节。 |
| `volatile std::uint8_t*`、`const volatile std::uint8_t*` | 编译期拒绝 | 带 volatile 的指针不能进入字节指针核心。 |
| `const std::uint8_t*` 用作输出 | 编译期拒绝 | 输出目标不可写。 |
| 容器对象（如 `std::vector<std::uint8_t>`） | 编译期拒绝 | 不是迭代器。 |

类输入迭代器必须直接提供标准迭代器成员与操作：`iterator_category` 派生自 `std::random_access_iterator_tag`，`value_type` 去掉 cv 限定后为 `std::uint8_t`，解引用可得到字节，支持自增、比较、`-` 与 `it + n` 索引访问。平面输出迭代器同样要求 `iterator_category` 派生自 `std::random_access_iterator_tag`，支持 `*it = std::uint8_t`、自增、`-` 与 `it + n` 定位；`value_type` 存在且非 `void` 时去掉 cv 必须为 `std::uint8_t`，存在 `container_type` 时其 `value_type` 去掉 cv 也必须为字节类型。压缩输入迭代器满足字节输入迭代器约束（`iterator_category` 派生自 `std::input_iterator_tag`、字节 `value_type`、可按字节读取、可自增并比较）；压缩输出迭代器支持 `*it = std::uint8_t` 与自增，并执行相同的 `value_type`/`container_type::value_type` 字节检查。所有迭代器约束通过函数体内的 `static_assert` 执行，不参与重载决议；检测先确认成员与表达式存在再检查类别与元素类型，避免对非迭代器实例化 `std::iterator_traits` 产生硬错误。裸字节指针是唯一的连续存储特例，通用迭代器路径不跨元素使用 `memcpy`。`append` 的指针重载与迭代器重载按参数形式区分；指针切片必须写成 `append(nullptr, 0, ...)`，库不兼容整数 `0` 或 `NULL` 作为空指针。

### 2.6 失败与兼容行为

合法输入的编码输出与解码像素以 [qoy420-spec.md](qoy420-spec.md) 和上游 `qoy.h` 的纯 YCbCr420A 行为为准。qoypp 接受所有符合 420 规范的 chunk 序列，不要求编码器最短形式；解码器强制校验 header、chunk 完整性、块总数与 8 字节结束标记，拒绝截断、在块数据区 chunk 起始位置提前出现的 0xFF、无 alpha 码流中的 alpha chunk、非法 alpha chunk 位置、RUN 越界以及结束标记后的多余数据。

header 的 `channels` 决定是否解析 alpha chunk：`channels = 4` 时允许每个块的块数据 chunk（YCbCr 差分/字面 chunk 或 run chunk）前出现一个 alpha chunk，缺失时按规范重复 alpha；`channels = 3` 时 alpha 状态保持 255，alpha chunk 起始字节判为 `invalid_data`。输出目标是否为带 alpha 的 `yuva420p` 只决定是否写出 alpha 数值；从 `channels = 3` 码流解码到 `yuva420p` 写出 255，从 `channels = 4` 码流解码到 `yuv420p` 或 `nv12` 丢弃 alpha。header `channels` 不是 3 或 4 时返回 `invalid_header`，因此当前阶段 4:2:2 占位格式不会从码流中产生。

尺寸与溢出规则沿用 qoipp：不沿用上游约 6 亿像素的实现上限；块计数、输出平面字节数与上界使用 `uint64_t` 并检查溢出；整图接口的容量检查无法容纳逻辑尺寸时返回 `buffer_too_small`；header 宽高为 0、`channels` 非 3/4、`colorspace` 大于 1、magic 不符均为 `invalid_header`。

### 2.7 校验顺序与错误优先级

入口先校验调用方参数，再校验逻辑尺寸与容量，之后处理输入内容；处理过程中遇到首个错误即终止。

| 入口 | 校验顺序 |
| --- | --- |
| `encode` | 描述符（`format` 支持、平面参数个数匹配、宽高非零、colorspace）与各输入视图及输出缓冲区空指针配非零长度 → `encode_bound` 溢出 → 输出缓冲区容量 → 各输入平面字节数恰好匹配 → 编码 |
| `encode_range` | 描述符与平面参数个数匹配 → `encode_bound` 溢出 → 各平面区间长度恰好匹配 → 编码；不检查输出容量 |
| `encode_begin` | 描述符（`format` 受支持、宽高非零、colorspace）→ `encode_bound` 溢出 → 写出 header 到 Sink；`append` 重载匹配与输入切片在 `append`/`end` 校验 |
| `decode` | 输入视图与各输出缓冲区空指针配非零长度 → header 不足或非法（合法即填充 `desc`，非法不修改）→ 输出字节数溢出 → 各输出平面容量 → 解码内容 |
| `decode_range` | header 不足或非法（合法即填充 `image`，非法不修改）→ 输出字节数溢出 → 解码内容；不检查输出容量 |
| `decode_size` | 输出 `format` 合法性与输入视图空指针配非零长度 → 输入不足 14 字节 → header 非法 → 输出字节数溢出 |
| `decode_begin` | 输出缓冲区空指针配非零长度（立即进入 `failed`）→ `append` 解析 header 后按 `decode` 的尺寸与容量顺序 |
| `peek_header` | 输入视图空指针配非零长度 → 输入不足 14 字节 → header 非法；不计算输出字节数 |

`encode` 的输出容量检查先于输入平面尺寸检查。`byte_buffer{nullptr, 0}` 不因空指针返回 `invalid_argument`：在描述符或 header 有效且所需输出非零时，由容量检查返回 `buffer_too_small`。`bytes_view{nullptr, 0}` 作为空输入不额外报参数错误，其结果由后续长度、header 或容量检查决定。长度为 0 的平面视图必须对应合法的 0 长度切片场景；非零期望长度的输入平面给 0 长度返回 `wrong_size`。参数检查中空指针配非零长度返回 `invalid_argument`，它先于输出容量或输入长度检查。

流式 `append` 与 `end` 先按 2.4 节检查流状态，只有 `active` 状态才继续；`active` 下编码器 `append` 先检查重载与 `desc.format` 匹配，不匹配返回 `invalid_argument` 且不写出数据，随后对指针切片与随机访问迭代器切片检查该切片是否构成合法的下一段连续块行，不合法或超出剩余块行时返回 `wrong_size` 且不为该切片写出数据。`end` 在写出收尾数据前检查所有块行完整，不足时返回 `wrong_size` 且不写出收尾数据。结束标记在所有入口按字节顺序比较：遇到首个不匹配字节立即返回 `invalid_data`；已收到的前缀全部匹配但不足 8 字节，流式接口在 `end` 时、整图与 range 接口在输入结束时返回 `truncated`；8 字节匹配后若还有字节返回 `invalid_data`。在应读取块数据 chunk 起始字节的位置读到非法起始字节立即返回 `invalid_data`，不等待载荷：包括提前出现的 0xFF、无 alpha 码流中的 alpha tag、alpha chunk 之后再次出现 alpha tag；chunk 载荷中的 0xFF 合法。合法 chunk 载荷不足为 `truncated`；`RUN_X` 先收齐短形式 2 字节或长形式 3 字节，收齐前输入结束为 `truncated`，收齐后总块数超过剩余块数才返回 `invalid_data`。`channels = 4` 时整图与 range 在输入结束时、流式在 `end` 时 alpha chunk 之后没有后续字节为 `truncated`；后继起始字节为 alpha tag 或 0xFF 为 `invalid_data`。

## 3. 编解码状态机

### 3.1 共用块状态

编码器与解码器都维护前一 2×2 块状态 `{y0, y1, y2, y3, cb, cr, a0, a1, a2, a3}`：初始 Y、Cb、Cr 为 0，alpha 为 255；块内按列优先顺序，`y0`、`y1` 为左列上下，`y2`、`y3` 为右列上下，alpha 同理；块按块行优先、行内从左到右更新，行末不重置。编码器另外保存待定 run 块数与已接收的块行数；解码器另外保存 `run_remaining`（当前 RUN_X 剩余重复块数）、`pending_alpha`（已消费当前块 alpha chunk、等待其块数据 chunk 的跨切片标志）、已解码块数、header 缓冲与已收字节数、跨 `append` chunk 残片及长度、结束标记已匹配字节数（`end_marker_pos`）。

在块坐标系中，`bw = (width + 1) / 2`、`bh = (height + 1) / 2`。奇数宽高时编码器按规范对块读取做最近边缘裁剪；解码器写回时跳过图像外位置。色度与 Y/A 的平面索引按规范第 4 节确定。

### 3.2 编码

编码器在 `append` 入口检查重载与 `desc.format` 匹配后，把描述符与调用方平面适配成按块读取的输入：`yuv420p`/`yuva420p` 通过行跨度和块坐标直接取 Y/U/V/A 字节，`nv12` 从 Y 平面与交错 UV 平面取 Cb/Cr；占位格式在描述符校验阶段已被拒绝。每个块的读取、差分、alpha chunk 选择、YCbCr chunk 选择与 run 判定共用同一个 `encode_block` 核心，仅块来源适配器按格式在编译期特化。

每个块的写出顺序与上游一致，并在延迟 run 模型下按以下顺序执行：

1. 当前块需要 alpha chunk（`channels = 4`）时，先 flush 前一块遗留的待定 run chunk（若有），再写当前 alpha chunk；不需要 alpha chunk 时保持待定 run 不变。
2. 计算 YCbCr 差分。六个差分全零时，若待定 run 已达到 32769 块则先 flush 并清零；随后递增待定 run（当前块为新的 run 块）。
3. 差分非零时，先 flush 待定 run（若有），再按 [qoy420-spec.md](qoy420-spec.md) 的位宽规则选择并写出 YCbCr 差分/字面 chunk。

run 块数跨越 1、2、130、32769 阈值时对应 RUN_1、短 RUN_X、长 RUN_X 以及 32769 块后的新 run chunk。

流式编码器不直接复用整图编码器的“回写上一字节”实现：整图编码可以在调用方缓冲区中回改 RUN_1 占位字节，流式 Sink 只能追加写入。编码器保存待定 run 的块数，在 run 结束、被当前块的 alpha chunk 打断或达到 32769 块时一次写出最终 RUN_1/RUN_X 字节；flush 必须发生在当前块 alpha chunk 或非零 YCbCr chunk 之前。该延迟只改变写出时机，不改变字节序列。`end` 在确认所有块行完整后写出待定 run 与 8 字节结束标记。

整图编码入口在写出前检查 `encode_bound` 与 `buffer_too_small`；`encode_range` 不检查输出容量；`encoder::append` 在块行切片处理前检查切片长度，Sink 拒绝写入时立即以 `sink_error` 失败。

### 3.3 解码

解码器在 `append` 中按字节累积 14 字节 header，解析并校验后立即提交 `desc`（规范格式由 `channels` 映射），随后按目标输出格式计算输出字节数与各平面容量。`decode` 与 range 入口在 header 完成后执行相同检查；`buffer_too_small` 或 `size_overflow` 发生在任何块输出之前。

块数据区按规范解析 chunk：先读取一个 chunk 起始字节；在 `channels = 4` 时，若为 alpha chunk 则解析一个完整 alpha chunk 后再读取块数据 chunk（YCbCr 差分/字面 chunk 或 run chunk），否则按规范执行 alpha 重复；`channels = 3` 时 alpha 起始字节非法。读到非法起始字节时立即返回 `invalid_data`，不等待载荷。每个不在 run 重复中的块必须解析一个完整块数据 chunk；合法 chunk 载荷不足为 `truncated`，`RUN_X` 先收齐短形式 2 字节或长形式 3 字节，收齐后若声明的总块数超过剩余块数立即返回 `invalid_data`，不为该 chunk 写出任何块。跨 `append` 的不完整 chunk 用至多 7 字节残片保存，完整解析并通过检查后才更新块状态与输出。

块输出由 `emit_block` 适配器写入目标平面：

- `yuv420p` 写 4 个 Y 位置（越界跳过）、1 个 Cb 与 1 个 Cr 到各自平面；
- `yuva420p` 在 `yuv420p` 基础上写 4 个 A 位置；`channels = 3` 时写 255；
- `nv12` 写 4 个 Y 位置，并把 Cb、Cr 依次写入 UV 平面中对应的色度样本位置；目标无 alpha 时丢弃 alpha。

目标平面在 header 解析后已确认容量，解码热循环不逐字节检查边界。每个块无论是否包含越界位置都按完整块状态更新 `{y0, y1, y2, y3, cb, cr, a0, a1, a2, a3}`，越界样本参与后续块预测；`emit_block` 只跳过真实宽高之外的像素写入，这些越界像素不计入输出字节数与输出迭代器计数。全部 `bw * bh` 个块完成后停止块解析，后续字节进入结束标记校验阶段，按 2.7 节规则处理截断、字节错误与结束标记后的多余数据。

### 3.4 核心复用与容量策略

整图、range 与流式三个入口保留各自的输入输出循环与状态适配，共享逐块编码决策、chunk 解析和块输出逻辑：

```text
encode()             容量预检查 ──┐
encode_range()       迭代器适配 ──┼──> encode_block<Format>
encoder::append()    块行切片与待定 run 状态 ──┘

decode()             容量预检查 ──┐
decode_range()       迭代器适配 ──┼──> decode_chunk ──> emit_block<OutFormat>
decoder::append()    跨片拼接与状态恢复 ──┘
```

格式、是否带 alpha、输入/输出访问方式在编译期确定；入口只做一次按 `format` 的分派，之后进入对应的编译期特化路径，热循环没有运行时分派。

容量策略由核心外的适配器决定：`encode()` 在入口检查输出容量不小于 `encode_bound`，`decode()`、`decoder::append()` 在 header 后检查各输出平面容量，失败返回 `buffer_too_small`；range 接口不检查输出容量；流式编码通过 Sink 处理容量，`buffer_sink` 使用直接写入特化，其他 Sink 只通过公开的 `write` 写入，拒绝时返回 `sink_error`。核心函数不检查输出容量，也不主动扩容。

## 4. 内存与拷贝

每个编码器或解码器对象只包含固定大小的状态：编码器为描述符、前一 2×2 块、待定 run 块数、已接收块行数、错误状态与 Sink（header 在 `encode_begin` 中一次写出，不跨 `append` 保存写出状态）；解码器为描述符、header 缓冲与已收字节数、前一 2×2 块、chunk 残片（至多 7 字节）及长度、已解码块数、`run_remaining`、`pending_alpha`、`end_marker_pos`、错误状态以及至多 4 个平面缓冲区句柄。对象大小与图像尺寸无关，不随像素数或码流长度增长。

整图编码与解码使用调用方提供的输入平面与输出平面缓冲区；流式编码使用调用方提供的输入平面切片与 Sink；流式解码使用调用方提供的输出平面缓冲区；range 使用调用方提供的输入、输出迭代器。库不创建 `std::vector`，不调用 `malloc`/`new`，也不隐式扩容输出容器。

“不产生额外的拷贝”指不建立整图或整行临时副本，也不在输入、输出与编解码状态之间搬移整段数据。编码器直接从各平面读取块样本并生成 chunk 字节，解码器直接把块样本写入目标平面位置；跨 `append` 只保存组成下一个 chunk 所需的至多 7 字节残片。流式编码的块行切片由调用方提供连续内存或随机访问迭代器，库不复制切片；流式解码直接写入调用方平面缓冲区。调用方迭代器接收字节时发生的写入属于输出本身；`buffer_sink` 路径直接写入目标内存，通用 Sink 的复制由 Sink 承担。

输入与输出缓冲区不得重叠。实现可以在裸指针快路径上使用编译器扩展 `restrict` 帮助别名分析，但该限定以不重叠契约为前提。

## 5. 性能设计与验收

### 5.1 热路径

编码与解码核心按支持的格式和 alpha 情况在编译期特化；入口一次 `switch` 分派到 `yuv420p`、`yuva420p` 或 `nv12` 的模板实例。块读取和写回适配器直接访问调用方平面指针或平面缓冲区：`yuv420p`/`yuva420p` 用行跨度寻址上下两行，`nv12` 按 Y 平面与 UV 平面寻址，不构造 QOY 上游使用的块交错临时缓冲区。

裸字节指针进入连续指针核心；range 的随机访问迭代器路径用 `last - first` 预先验证各平面长度后按索引访问；压缩解码输入按 qoipp 的分层处理（裸指针、随机访问批量检查、其他输入迭代器逐次推进）。只有裸指针被当作连续存储，不跨越通用迭代器元素使用 `memcpy`。

整图接口在入口检查一次各平面长度与输出容量，热循环不做逐字节或逐块容量检查；流式解码在 header 后检查一次各平面容量，之后直接写平面缓冲区。流式编码器的 `append` 在处理一个块行切片前完成该切片长度合法性检查；Sink 容量按两条路径处理：`buffer_sink` 在本次调用开始前若剩余容量足以覆盖切片编码上界 `3 + k * bw * (带 alpha ? 12 : 7)` 字节（`k` 为本次块行数，3 字节为开始前待定 run 最多 flush 出的字节），进入无容量检查的直接写入快路径；否则回退到每个 run/alpha/YCbCr chunk 写出前检查剩余容量的写入路径，容量不足返回 `sink_error`。`end` 写出待定 run（至多 3 字节）与 8 字节结束标记时使用同一容量检查规则。通用 Sink 始终通过公开 `write` 写出完整 chunk，返回 `false` 时转为 `sink_error`。

奇数宽高时，块读取与写回按内部完整块和边缘尾块拆分循环（边缘剥离）：不触及右边界或下边界的块走无越界检查的内循环；仅最后一列块（`width` 为奇数时）与最后一个块行（`height` 为奇数时）进入带裁剪或跳过逻辑的尾路径，尾路径仍更新完整块状态。

流式编码器把待定 run 的块数、已处理块行和前一状态保存在对象中；每次 `append` 只提升热循环需要修改的局部状态，正常结束时写回对象。流式解码器的 `append` 把块状态与计数器提升到局部变量，循环结束后写回；迭代器抛出异常时由 RAII 守卫标记 `caller_exception` 并保留已输出字节计数，不写回其余半更新状态。禁止在热路径使用 `std::function`、虚函数或其他运行时分派；Sink 与迭代器都是模板参数。

### 5.2 内联

实现以头文件形式交付：`qoypp.hpp` 只保留公开接口与类型声明，具体定义位于 `qoypp-inl.hpp`，由 `qoypp.hpp` 在末尾包含。非模板自由函数使用 `inline` 定义以满足单一定义规则（ODR）；函数模板的多重定义由模板规则允许，类内定义的成员函数是隐式内联函数。头文件不依赖 `QOY_IMPLEMENTATION` 式实现宏，不定义 C++14 没有的 inline 变量；函数内常量表使用函数静态局部数组或按值返回。

`inline` 只提供内联机会，不能保证性能。实现只对体积小、调用频繁且在基准测试中确认有收益的辅助函数使用编译器强制内联属性；错误处理路径、大型核心与迭代器适配层交给优化器决定。

### 5.3 基准与验收

性能基线是原版 `qoy.h` 的纯 YCbCr420A 路径（`QOY_FORMAT_YCBCR420A` 输入输出，不经过 RGBA 颜色转换），被测实现使用调用方缓冲区与平面数据。基线与被测实现使用相同的编译器版本、优化选项、输入数据和单线程执行环境。基准同时记录核心对比与端到端对比：核心对比把原版 `QOY_MALLOC` 替换为预分配缓冲区且输入输出采用纯 YCbCr420A 块布局，使原版不进行堆分配和颜色转换；端到端对比记录原版默认分配实现与 qoypp 预分配/复用缓冲区的差异。

性能验收路径的输入使用裸字节指针或随机访问连续容器迭代器（如 `std::vector` 迭代器）；连续 range 主验收与 qoipp 一致使用裸指针迭代器对，`std::vector` 迭代器作为连续随机访问诊断项；流式单次 `append` 使用指针重载一次输入，1 MiB、64 KiB、4 KiB 分块流式主验收使用随机访问连续容器迭代器重载，编码按完整块行切片、解码按压缩字节切片，指针分块路径另行记录为诊断项；流式解码输出使用调用方平面缓冲区，编码输出使用公开 `buffer_sink`；range 输出使用连续随机访问迭代器。验收前检查生成代码不包含逐元素迭代器函数调用；非连续迭代器（如 `std::deque`）与 `std::back_insert_iterator` 只用于正确性或独立开销记录，不参与下表中的下界判定。

| 路径 | 优化目标 | 参照路径 | 验收下界 |
| --- | --- | --- | --- |
| 整图裸指针（各支持的 420 格式） | 不低于原版 | 原版纯 YCbCr420A 核心 | 0.98 |
| 连续 range（裸指针迭代器对） | 与整图等效 | 整图裸指针 | 0.98 |
| 单次流式 `append` | 不低于原版 | 原版核心 | 0.98 |
| 1 MiB 分块流式 `append` | 接近整图 | 原版核心 | 0.98 |
| 64 KiB 分块流式 `append` | 接近整图 | 原版核心 | 0.97 |
| 4 KiB 分块流式 `append` | 控制分块开销 | 原版核心 | 0.95 |
| 1–16 字节分块流式解码输入 | 分析调用开销 | 无 | 不设阈值 |

流式编码器的像素 `append` 以完整块行为最小切片，主验收使用随机访问迭代器重载按块行切分：每块行切片的各平面字节总量取最接近目标分块大小的连续块行数，并记录实际切片字节数；4 KiB 目标在单块行超过目标时取单块行。流式解码的压缩 `append` 主验收使用随机访问迭代器重载，1 MiB、64 KiB、4 KiB 与 1–16 字节测试直接按压缩字节分块；指针重载分块路径作为诊断记录。分块调用边界上的状态保存与恢复开销计入结果。

整图裸指针与流式各路径按 `yuv420p`、`yuva420p`、`nv12` 分别记录并与上游核心对比，验收下界对三种布局统一适用，不预先按布局降低。上游参照是单流块交错 `YCbCr420A`，qoypp 平面布局需要多条行指针 gather/scatter；若实测显示该访存差异使某布局未达下界，先通过边缘剥离、指针提升与布局专用块适配优化定位并复核，再依据测量数据决定是否调整验收口径。

基准判定采用非劣效检验：每项先预热并固定执行 CPU，采集至少 15 组配对样本，交替参照路径与被测路径的执行顺序；报告中位数、离散度以及吞吐比 `R = 被测路径 / 参照路径` 的 95% 置信区间 `[L, U]`。`L` 不低于表中验收下界判为通过；`U` 低于下界判为不通过；区间跨过下界标记为待复测，增加采样和输入规模后复测，仍无法给出结论的不得记为通过。

基准用例覆盖照片、含长 run 的界面图、渐变、噪声、带 alpha 图像、奇数宽高图像，以及 `yuv420p`、`yuva420p`、`nv12` 三种布局；4:2:2 占位格式不参与性能验收。

## 6. 实现与验证

### 6.1 文件结构

- `include/qoypp.hpp`：公共接口与类型的声明，末尾包含 `qoypp-inl.hpp`。
- `include/qoypp-inl.hpp`：流对象、420 编解码核心、状态机与内部实现。
- `docs/qoy420-spec.md`：QOY 4:2:0 纯 YUV 码流规范。
- `docs/qoypp-design.md`：本设计文档。
- `third_party/qoy.h`：上游 QOY 参考实现，仅用于测试与基准的纯 YCbCr420A 路径。
- `tests/`：与上游 `qoy.h` 的差分测试、布局与边界测试、流式切分与生命周期测试、range 与非法输入测试、编译失败测试。
- `benchmark/`：与上游纯 YCbCr420A 核心的性能基准、分配统计与生成代码检查脚本。

内部实现放入 `qoypp::detail`，对外只暴露 `qoypp` 命名空间中的类型与函数。头文件只依赖 C++14 标准库头文件，不依赖第三方库。

### 6.2 实施顺序

1. 搭建 `qoypp.hpp` 声明入口与 `qoypp-inl.hpp` 实现结构；定义类型、常量、错误码、`result`/`range_result`/`decode_range_result`、`desc` 与 `buffer_sink`；实现 `peek_header`、`encode_bound`、`decode_size` 与 `yuv420p` 整图裸指针编解码；按 [qoy420-spec.md](qoy420-spec.md) 实现 header、chunk、alpha、run 与结束标记规则，并建立与 `qoy.h` 纯 YCbCr420A 路径的差分测试和性能基线。
2. 加入 `yuva420p` 与 `nv12` 布局适配、奇数宽高边缘处理、强制输出 alpha 与丢弃 alpha，以及各平面容量检查。
3. 实现流式编码器与解码器：编码器的块行切片校验、待定 run 延迟写出、Sink 编译期检查与生命周期；解码器的 header 解析提交、平面缓冲区容量与随机写入、跨 `append` chunk 残片、异常守卫与复制/移动语义。
4. 加入 range 多平面迭代器接口、随机访问平面迭代器类型约束与静态断言、压缩输入输出迭代器路径、`decode_range_result`，验证指针快速路径与通用随机访问路径一致。
5. 建立完整性能基准矩阵、非劣效统计判定、sanitizer、多翻译单元链接测试、编译失败测试与编译矩阵；补齐 4:2:2 占位枚举的拒绝测试。

### 6.3 验证计划

正确性以 [qoy420-spec.md](qoy420-spec.md) 和上游 `qoy.h` 的纯 YCbCr420A 路径为差分基准：构造上游 YCbCr420A 块缓冲区时按规范第 4 节的列优先顺序填入 `y0/y1/y2/y3` 与 `a0/a1/a2/a3`；对合法 420 图像验证编码字节与 `qoy_encode(..., QOY_FORMAT_YCBCR420A)` 一致（偶数宽高直接比较；奇数宽高用规范最近边缘补齐后的块样本比较），解码真实宽高像素与 `qoy_decode(..., QOY_FORMAT_YCBCR420A)` 一致。覆盖 `yuv420p`、`yuva420p`、`nv12` 三种布局以及同一图像的跨布局等价：相同像素/alpha 从三种布局编码得到同一码流，同一码流解码到三种布局得到等价样本；覆盖 1×1、奇数宽高、单行/单列、长 run、差分范围边界、alpha 统一变化与非统一变化、跨块行状态延续与随机图像。

手工构造合法非典型码流测试覆盖全部 chunk 类型、非最短等价 chunk、不完整前缀、跨块行的 run、带 alpha chunk 的 run、`RUN_X` 两种长度形式与最大计数、`channels = 3/4` 的 header、`colorspace` 0/1，并通过整图、分段 `append` 与 range 入口解码，验证结果一致。测试强制输出 alpha：`channels = 3` 码流解码到 `yuva420p` 必须输出 255，`channels = 4` 码流解码到 `yuv420p`/`nv12` 必须丢弃 alpha；header 合法后即使后续失败，`decode`、`decode_range` 与 `decoder::image_desc` 仍保留原始描述符，强制输出不修改 `desc.format`。

错误与优先级测试覆盖：`desc.format` 为占位值 `yuv422p`/`yuva422p`/`yuyv` 时编码与尺寸入口返回 `invalid_argument`，`decode_size` 输出格式为占位值时返回 `invalid_argument`；`format` 与平面参数个数不匹配返回 `invalid_argument`，流式编码器 `append` 重载与 `desc.format` 不匹配返回 `invalid_argument` 且不写 Sink；header magic、宽高 0、`channels` 非 3/4（包括 0、1、2、5、6、7）、`colorspace` 非 0/1；header 截断、chunk 载荷截断；在块数据区 chunk 起始位置提前出现 0xFF、无 alpha 码流中的 alpha 起始字节、alpha chunk 后缺少块数据 chunk、直接结束或出现第二个 alpha chunk、载荷字节为 0xFF 的合法 chunk；`RUN_X` 声明的块数超过剩余块数且不写出该 chunk 的任何块；结束标记字节错误、前缀正确但不足 8 字节、结束标记后的多余数据；输入平面尺寸不足或多余；输出容量差一字节及每个平面分别不足；`encode_bound` 与 `decode_size` 溢出；`encode`、`encode_begin`、`encode_range` 在 `encode_bound` 溢出时返回 `size_overflow` 且不写输出；`peek_header` 不返回 `size_overflow`；`byte_buffer{nullptr, 0}` 返回 `buffer_too_small`；`bytes_view{nullptr, 0}` 的空输入行为；空指针配非零长度在参数阶段返回 `invalid_argument`；失败后的 `result::size` 与流状态。

流式测试对压缩输入在 header、每个 chunk、alpha chunk、run 与结束标记位置做穷举切分，验证任意切分下结果与整图一致；覆盖跨切片的 `pending_alpha`（已消费 alpha chunk 后下一片段首字节非法起始、载荷不足或合法块数据 chunk）、RUN 首块带 alpha chunk 的重复规则，以及 `decoder::image_desc` 在 header 未解析、非法 header、合法 header 后失败与移动后的状态。测试编码器按 1 个到全部块行切分、最后奇数行块行切片、全零空切片、部分平面为零、长度与块行不匹配、切片超过剩余块行、`end` 时块行不足、跨切片的待定 run、alpha chunk 打断 run 时先 flush 上一 run 再写 alpha chunk 的字节顺序、超过 32769 块的 run 分块，以及输出与整图编码逐字节一致。`buffer_sink` 容量恰好覆盖切片上界、少一个字节触发容量不足、直接快路径与回退路径输出一致也纳入测试。Sink 同时使用公开 `buffer_sink` 与自定义 Sink，验证首写拒绝、中途拒绝、`sink_error`、不调用零长度 `write`、最终长度与写入次数；测试状态机覆盖 finished 后 `append`、重复 `end` 幂等且不产生额外写入、failed 后继续调用、移动后源对象、`image_desc`、默认构造不可用、自移动赋值、移动赋值与从 moved-from 对象移动。

异常测试使用在中途抛出异常的迭代器：流式编码器在随机访问平面输入迭代器的复制、比较、解引用、自增或 `-`/`+`/`[]` 运算中抛出异常时，`encoder::append` 必须传播异常、把流置为 `failed` 并保存 `caller_exception`，后续调用返回首次错误，`end().size` 与已写出字节数一致且不再有新的写入；流式解码器在压缩输入迭代器（含 header 读取）中抛出异常时同样处理，若同一次 `append` 已解析 header 后再抛出，`image_desc` 仍保留已提交的 header。range 接口的输入、输出迭代器异常继续传播且保留已写出数据；流式接口没有输出迭代器。

补充优先级与边界测试：非法 chunk 起始字节（无 alpha 码流中的 alpha tag、alpha chunk 后再次出现 alpha tag 或 0xFF）在读到起始字节时立即返回 `invalid_data`，不等待载荷；`0xFD` 单独出现或长形式缺第 3 字节时返回 `truncated`，收齐后连续块数超过剩余块数返回 `invalid_data`；`RUN_X` 长形式计数到 32897 与编码器 32769 分块边界；chunk 载荷为 `0xFF` 的合法流；header 非法时不修改 `desc`/`image`，header 合法后发生 `size_overflow`、容量不足或后续数据错误时保留描述符；`decode_size` 传入 `257` 等超出枚举范围的 `unsigned` 返回 `invalid_argument`；越界补齐位置参与预测但输出计数只统计真实像素。

range 测试覆盖裸指针、`std::vector` 与 `std::deque` 的迭代器、自定义随机访问迭代器；压缩输出使用 `std::back_insert_iterator<std::vector<std::uint8_t>>` 与单遍输入迭代器覆盖 qoipp 同类路径；平面输入输出必须为随机访问，验证指针快速路径与通用随机访问路径结果一致，并通过生成代码确认连续路径没有逐元素迭代器调用。`decode_range(first, last, y, uv, nullptr)` 与 `decode_range(first, last, y, u, v, nullptr)`、`decode_range(first, last, y, u, v, a, nullptr)` 必须分别选中两平面、三平面、四平面重载；`decode_range` header 非法时不修改传入的描述符。编译失败用例覆盖：非随机访问平面输入/输出、平面输出使用 `std::back_insert_iterator<std::vector<std::uint8_t>>`、`std::uint32_t*`、`volatile std::uint8_t*`、`const std::uint8_t*` 输出、容器对象直接传入、`std::back_insert_iterator<std::vector<std::uint32_t>>` 压缩输出、Sink 签名不符或非 `noexcept`、以及所有平面都是裸 `0` 的 `append(0, 0, ...)`；`append(nullptr, 0, ...)` 必须可用。只有推导成功并进入函数体实例化的用例要求特定 `static_assert` 诊断，其他非法调用只要求编译失败。

内存测试拦截 `malloc` 与 `operator new`，确认所有核心 API 调用期间不发生库内分配；使用 AddressSanitizer 与 UndefinedBehaviorSanitizer 运行差分测试、随机输入测试、随机切分 fuzz 与流式状态机；编译检查覆盖 GCC 与 Clang 的 `-std=c++14` 和 `-O2`、`-O3`，并检查生成代码中连续路径不存在逐元素迭代器调用。增加两个以上翻译单元同时包含头文件并调用各接口的链接测试，确认内联函数、模板实例与函数内常量表不产生重复符号或 ODR 违规。

### 6.4 4:2:2 占位与后续扩展

`yuv422p`、`yuva422p`、`yuyv` 的枚举值稳定保留，当前阶段不允许出现在 `desc.format`、`decode_size` 输出格式或任何码流 header 中；相关入口统一返回 `invalid_argument` 或 `invalid_header`。后续 4:2:2 设计可以在不改变 4:2:0 码流与函数名的前提下扩展：三平面与四平面重载按码流 header 的采样类型输出 `yuv422p`/`yuva422p`，单平面打包布局另行增加对应重载，header 需要区分 4:2:2 编码类的扩展规范。若未来需要支持与现有格式平面数相同的其他布局（例如二平面 nv21 或单平面 uyvy），仅靠输出参数个数无法区分，必须由后续规范增加显式输出格式参数或独立入口，当前 4:2:0 布局的含义保持不变。
