# qoipp 设计方案

## 1. 目标与范围

qoipp 是 QOI 的 C++14 头文件库，只保留 `qoi.h` 的内存编解码能力：编码器把打包的 3 或 4 通道像素字节转换为 QOI 内存流，解码器执行逆变换。整图、流式和 range 入口共用同一套编码决策与解码状态机。

QOI 内存流由 14 字节 header、若干 chunk 和 8 字节结束标记组成，属于编码格式的一部分。header 与结束标记必须保留，使编码结果可由原版 `qoi_decode` 解码，并可直接比较两者的字节输出。`colorspace` 仅作信息保存与校验，不影响 chunk 的编码与解码。

范围外包括：`qoi_read`、`qoi_write` 及任何文件或 `stdio` 处理；原地编解码；由库分配、扩缩或返回输出容器。range 接口的元素类型是字节，不直接接受像素结构体 range。

设计约束：

- 使用 C++14，以头文件形式交付：`qoipp.hpp` 末尾包含 `qoipp-inl.hpp`，可被多个翻译单元包含。
- 核心接口不进行堆分配，不建立整图或整行中间缓冲区。
- 输入数据直接从调用方内存或输入迭代器读取，输出直接写入调用方缓冲区、Sink 或输出迭代器。
- 对合法输入，编码输出与 `qoi_encode` 逐字节一致，解码像素与 `qoi_decode` 一致。

## 2. 公共接口

接口位于命名空间 `qoipp`，使用 `std::uint8_t` 表示字节。逻辑字节数使用固定宽度 `std::uint64_t`，描述当前进程内连续内存的长度使用 `std::size_t`。库通过返回值报告错误；整图接口、流式对象的 `status`/`end` 与 `append` 的指针加长度重载为 `noexcept`。迭代器异常的处理见 2.3 与 2.4 节。

### 2.1 类型、错误与结果

```cpp
namespace qoipp {

enum colorspace : std::uint8_t {
    srgb = 0,
    linear = 1
};

struct desc {
    std::uint32_t width;
    std::uint32_t height;
    std::uint8_t channels;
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
result decode_size(bytes_view encoded, unsigned channels = 0) noexcept;
error peek_header(bytes_view encoded, desc& image) noexcept;

result encode(const desc& image, bytes_view pixels, byte_buffer out) noexcept;
result decode(bytes_view encoded, desc& image, byte_buffer out,
              unsigned channels = 0) noexcept;

} // namespace qoipp
```

对写出输出的接口，`result::size` 表示写入输出的字节数：编码接口为编码后的字节数，解码接口为解码后的像素字节数，流式 `end` 为整个流累计写出的字节数。成功时 `size` 为完整输出长度；失败时为失败前已经写入输出的字节数，失败前写入的内容保留在输出中，未写入部分的内容未定义。`range_result::size` 含义相同，`range_result::out` 指向已写出字节之后的位置，失败时也指向部分输出之后。

逻辑尺寸（`result::size`、`range_result::size`、`encode_bound`/`decode_size` 的返回值以及流式累计长度）使用固定宽度 `std::uint64_t`。`bytes_view.size`、`byte_buffer.size`、`buffer_sink` 和 `Sink::write` 的长度描述当前进程内连续内存或单次写出长度，使用 `std::size_t`。逻辑尺寸不能被当前平台的 `std::size_t` 容纳时，整图接口无法提供相应缓冲区，容量检查返回 `buffer_too_small`；`encode_bound`、`decode_size` 与流式计数器不因 `size_t` 宽度截断。

`desc.colorspace` 的取值 0 与 1 分别对应 `qoipp::srgb` 与 `qoipp::linear`。`buffer_sink` 包装调用方提供的 `byte_buffer`，作为公开的固定容量流式 Sink 使用。

错误码含义如下，`ok` 表示成功：

| 错误码 | 含义 |
| --- | --- |
| `invalid_argument` | 非法描述符、非法通道设置、空指针配非零长度等参数。 |
| `invalid_state` | 流生命周期错误，包括对已结束或已移动对象的非法调用。 |
| `invalid_header` | header 校验失败。 |
| `truncated` | 解码输入在 header、chunk 载荷、像素数据或结束标记处不足。 |
| `invalid_data` | run 超出剩余像素数、结束标记字节错误或结束标记后的多余数据。 |
| `buffer_too_small` | 整图接口的显式容量检查失败。 |
| `wrong_size` | 编码输入的像素字节数与期望值不一致。 |
| `sink_error` | Sink 写入失败。 |
| `caller_exception` | `append` 的迭代器重载因调用方迭代器抛出异常而中止流；异常已向调用方传播。 |
| `size_overflow` | 逻辑尺寸计算超过 `std::uint64_t`。 |

`encode_bound` 不写输出，校验描述符并返回编码结果容量的上界，即 `22 + width * height * (channels + 1)`；成功时 `result::size` 为该上界，失败时为 0。描述符非法时返回 `invalid_argument`，计算过程超过 `std::uint64_t` 时返回 `size_overflow`。`decode_size` 不写输出，成功时 `result::size` 为所需输出字节数，失败时为 0；它只解析 header，不校验后续 chunk 与结束标记：调用方参数错误返回 `invalid_argument`，输入不足 14 字节返回 `truncated`，header 非法返回 `invalid_header`，输出字节数超过 `std::uint64_t` 时返回 `size_overflow`。`peek_header` 读取并校验 header 字段并在成功时返回描述符；它不接受输出通道参数，不计算输出字节数，也不返回 `size_overflow`。

`decode` 的输出通道数由 `channels` 指定：0 表示采用 header 的 `channels`，3 或 4 表示强制转换为该通道数。header 合法时，`decode` 立即填充调用方的 `desc`；之后即使因容量、截断、数据或结束标记失败，已解析的描述符仍保留，强制输出 `channels` 不修改 `desc.channels`。所有编码入口在开始处理前检查 `encode_bound` 是否超过 `std::uint64_t`；所有解码入口在 header 解析后检查输出字节数是否超过 `std::uint64_t`；`peek_header` 除外。

`encode` 要求 `out.size` 不小于 `encode_bound(image).size`，并在入口检查容量；`decode` 在解析 header 后检查输出容量。容量不足返回 `buffer_too_small`；检查顺序与优先关系见 2.7 节。需要按实际压缩尺寸紧凑输出而不预留最坏容量时，使用流式或 range 接口。

### 2.2 流式接口

```cpp
template <class Sink>
class encoder {
public:
    error status() const noexcept;
    error append(const std::uint8_t* data, std::size_t size) noexcept;
    template <class InIt>
    error append(InIt first, InIt last);
    result end() noexcept;
};

template <class Sink>
encoder<Sink> encode_begin(const desc& image, Sink sink);

template <class Sink>
class decoder {
public:
    error status() const noexcept;
    error append(const std::uint8_t* data, std::size_t size) noexcept;
    template <class InIt>
    error append(InIt first, InIt last);
    result end() noexcept;
    const desc* image_desc() const noexcept;
};

template <class Sink>
decoder<Sink> decode_begin(Sink pixel_sink, unsigned channels = 0);
```

`encode_begin` 与 `decode_begin` 完成 begin 阶段，返回保存流状态与 Sink 的对象。编码器在 begin 阶段校验描述符并写出 header；解码器在 begin 阶段校验输出通道设置，header 在后续 `append` 中解析。`append` 接受任意切分的输入字节，`end` 完成收尾与校验并返回整个流累计写入的字节数。`status` 返回流当前状态。

`decode_begin` 在 begin 阶段先校验 `channels`；非法值立即使返回对象进入 `failed`，`status()` 返回 `invalid_argument`，不等待输入字节。之后 header 与输出尺寸校验按 2.7 节顺序进行。

`decoder::image_desc` 仅在 header 解析成功后返回非空指针；header 尚未解析、解析失败或对象被移动后返回空指针。header 解析成功后立即提交，流即使进入 `failed`，已解析的描述符仍保留在对象中，`image_desc` 继续返回该指针。

`append` 的指针加长度重载用于连续内存，迭代器对重载用于 range 输入；类型分派与编译期约束见 2.5 节。长度为 0 的指针切片可使用空指针或非空指针；必须在 `active` 状态调用。

Sink 是模板参数，编译期确定具体类型，并由流对象按值保存。库在实例化 `encoder<Sink>` 与 `decoder<Sink>` 时检查 `Sink::write(const std::uint8_t*, std::size_t)` 可调用、返回值严格为 `bool` 且为 `noexcept`；不满足时触发 `static_assert`。Sink 必须提供以下语义：

```cpp
bool write(const std::uint8_t* data, std::size_t size) noexcept;
```

返回 `true` 表示全部字节已被接受；返回 `false` 表示本次写入没有接受任何字节，流以 `sink_error` 失败，后续写入不再调用 Sink。库不会以 `size == 0` 调用 `Sink::write`。最终写入长度不依赖调用方取回 Sink，由 `end()` 返回的 `result::size` 给出。需要访问 Sink 自身状态的调用方可以让 Sink 持有调用方提供的外部句柄或指针。

`buffer_sink` 是唯一提供直接写入特化的 Sink 类型；实现可以针对它绕过通用 `write` 逐段处理的额外开销，在内部按块检查剩余容量并直接写入其 `byte_buffer`，容量不足时仍按通用契约返回 `sink_error`。调用方自定义的 Sink 类型只通过公开的 `Sink::write` 接口写入，不获得任何实现内隐藏的类型特化。

### 2.3 range 接口

```cpp
template <class InIt, class OutIt>
range_result<OutIt> encode_range(const desc& image, InIt first, InIt last, OutIt out);

template <class InIt, class OutIt>
range_result<OutIt> decode_range(InIt first, InIt last, OutIt out,
                                unsigned channels = 0, desc* image = nullptr);
```

range 接口只提供迭代器对重载，不接受容器对象；容器通过 `.begin()` 与 `.end()` 取得迭代器后调用。迭代器区间按字节处理，类型约束见 2.5 节。`encode_range` 要求输入区间恰好包含 `width * height * channels` 个像素字节，不足或多余均返回 `wrong_size`；`decode_range` 要求输入区间包含完整的 QOI 流。

输入长度预检查只对裸字节指针和随机访问输入迭代器执行；其他输入迭代器按实际读取过程中遇到的首次错误处理，失败时可能已经写出部分输出。

库不主动扩容或分配输出存储；输出迭代器自身的扩容行为由调用方与迭代器决定，例如由 `std::back_inserter` 构造的 `std::back_insert_iterator` 会通过底层容器插入字节。若输出迭代器指向固定空间，调用方必须保证空间足够；库不检查输出容量。

`decode_range` 在 header 合法后填充非空的 `image`；之后即使失败，已解析的描述符仍保留。强制输出 `channels` 不修改 `image->channels`。

输入或输出迭代器抛出异常时，异常向调用方传播且不返回 `range_result`；已写入输出迭代器的部分数据不撤回。`decode_range` 的 `image` 可以为空。

### 2.4 流式生命周期、复制与移动

流对象没有公开默认构造函数，只能由 `encode_begin` 或 `decode_begin` 返回。流对象只有 `active`、`finished`、`failed` 和移动后的无效状态。begin 阶段失败时，返回的对象直接处于 `failed`，首次错误由 `status()` 给出。状态转换如下：

| 当前状态 | 操作 | 行为 |
| --- | --- | --- |
| `active` | `append(data, 0)`（`data` 可为空或非空）或空迭代器区间 | 返回 `ok`，状态不变，不调用 Sink |
| `active` | `append` 正常数据 | 返回 `ok`，保持 `active`；即使已接收完整图像数据，也要等 `end` 成功才转为 `finished` |
| `active` | 编码输入超过预期像素字节数 | 返回 `wrong_size`，转为 `failed` |
| `active` | 解码输入出现 run 超出剩余像素数、结束标记字节错误或结束标记后的多余数据 | 返回 `invalid_data`，转为 `failed` |
| `active` | `end` 时输入不足 | 编码返回 `wrong_size`，解码返回 `truncated`；转为 `failed` |
| `active` | `append` 或 `end` 中 Sink 拒绝写入 | 返回 `sink_error`，转为 `failed` |
| `active` | `append` 的调用方迭代器操作抛出异常 | 异常向调用方传播；流转为 `failed`，首个错误记为 `caller_exception`，已写入 Sink 的数据保留 |
| `active` | `end` 成功完成 | 写出收尾数据，转为 `finished`，返回 `result{ok, 累计写出字节数}` |
| `finished` | `append` | 返回 `invalid_state`，保持 `finished` |
| `finished` | `end` | 幂等，返回首次成功结束时的 `result`，不再写入 Sink |
| `failed` | `append` 或 `end` | `append` 返回首次错误，`end` 返回 `result{首次错误, 失败前已写出的字节数}`；不处理输入，也不写出数据 |
| 移动后的对象 | 任意操作 | 有错误码返回值的操作返回 `invalid_state`；`image_desc()` 返回 `nullptr`；`end` 返回 `result{invalid_state, 0}` |

`active` 状态下任何未列出的非 `ok` 返回同样使流进入 `failed` 并保存首次错误，例如非法参数返回 `invalid_argument`。`status` 在 `active` 与 `finished` 返回 `ok`，在 `failed` 返回首次错误，在移动后的对象返回 `invalid_state`。

`append` 的迭代器重载在入口安装 RAII 状态守卫。header 解析成功后立即提交到流对象，不参与后续回滚；同一 `append` 先解析 header、随后读取 chunk 时迭代器抛出异常时，`image_desc` 仍返回已提交的描述符。守卫在异常展开期间把流标记为 `failed`、记录 `caller_exception`，并保留已经写入 Sink 的字节计数；其余半更新的热循环局部状态不写回对象。异常继续向调用方传播，此后 `status`、`append` 和 `end` 按 `failed` 行返回 `caller_exception`，`end` 的 `result::size` 为失败前已写出字节数。实参在进入 `append` 之前的复制构造异常不属于此保证；进入函数体后的迭代器复制、比较、解引用与自增异常均按上述规则处理。

编码器与解码器禁止复制构造和复制赋值，允许移动构造与移动赋值。移动转移流状态和 Sink，被移动后的源对象进入无效状态；移动赋值覆盖目标原有流状态，目标中未完成的数据不会收尾。自移动赋值是无操作，对象保持原状态；从移动后的无效对象进行移动构造或移动赋值时，目标也处于移动后的无效状态。Sink 必须可移动构造，使用流对象的移动赋值时还必须可移动赋值。`encode_begin` 与 `decode_begin` 按值返回流对象，因此 C++14 下也不要求 Sink 可复制。

### 2.5 类型约束与编译期诊断

整图与 range 接口使用不同的函数名（`encode` 与 `encode_range`、`decode` 与 `decode_range`），参数形式分别为整块视图与迭代器对；流式的指针加长度重载与迭代器对重载按参数类型区分。`append` 的空指针切片必须写作 `append(nullptr, 0)`；`append(0, 0)` 等整数实参不会被视为空指针，而是选中迭代器重载并在类型约束处编译失败。库不专门兼容整数 `0` 或 `NULL` 作为空指针。

range 接口与 `append` 的迭代器重载使用库内的 C++14 类型特征进行输入、输出迭代器检查，并用 `static_assert` 给出诊断；这些约束不参与重载决议。不得直接对未知类型实例化 `std::iterator_traits`：C++14 下该模板对非迭代器可能直接产生硬错误，而且容器自身也可能定义 `value_type`。实现使用自有的 `void_t`、指针偏特化与成员/表达式检测，先确认迭代器接口再检查约束。

| 类型或表达式 | 分派 | 说明 |
| --- | --- | --- |
| `const std::uint8_t*` | 输入指针核心 | 只读输入。 |
| `std::uint8_t*` | 输入或输出指针核心 | 作为输入时按只读处理，作为输出时写入。 |
| `std::vector<std::uint8_t>::iterator` | 通用迭代器 | 随机访问，批量剩余长度检查，依靠编译器内联优化。 |
| `std::deque<std::uint8_t>::iterator` | 通用迭代器 | 随机访问但非连续存储，使用迭代器访问。 |
| `std::back_insert_iterator<std::vector<std::uint8_t>>` | 通用输出迭代器 | 扩容由底层容器与迭代器决定。 |
| `std::uint32_t*` | 编译期拒绝 | 元素不是字节，触发 `static_assert`。 |
| `volatile std::uint8_t*`、`const volatile std::uint8_t*` | 编译期拒绝 | 带 volatile 的指针不能传入字节指针核心。 |
| `const std::uint8_t*` 用作输出 | 编译期拒绝 | 输出目标不可写。 |
| 容器对象（如 `std::vector<std::uint8_t>`） | 编译期拒绝 | 不是迭代器。 |

裸字节指针是唯一的连续存储特例：`const std::uint8_t*` 用于输入，`std::uint8_t*` 可用于输入或输出，带 volatile 的指针被拒绝。其他类型不被当作连续内存访问。

类输入迭代器必须直接提供标准迭代器成员与操作：`iterator_category` 派生自 `std::input_iterator_tag`，`value_type` 去掉 cv 限定后为 `std::uint8_t`，可解引用得到字节，可自增并与末端比较。容器对象虽然可能提供 `value_type`，但不具备迭代器类别与所需操作，因此被拒绝而不会触发 `std::iterator_traits` 硬错误。

类输出迭代器必须支持 `*it = std::uint8_t` 以及自增；其 `value_type` 存在且非 `void` 时去掉 cv 必须为 `std::uint8_t`。对插入迭代器额外检测 `container_type::value_type`，要求为字节类型，因此 `std::back_insert_iterator<std::vector<std::uint32_t>>` 编译失败。输出迭代器不要求具备输入迭代器的类别与解引用读取能力。

模板实参推导与类型检查的失败点不同：`decode_range(encoded, out, 4)` 只有在 `encoded` 与 `out` 退化类型相同等能够完成推导的情况下才会进入函数体并触发输入/输出类型 `static_assert`；容器类型不匹配会在实参推导阶段失败，`encode_range(desc, vec, out)` 会因参数个数不匹配在重载解析阶段失败。验证计划对这些非法调用只要求编译失败，只对确实进入函数体实例化的用例要求特定诊断。

通用迭代器路径按迭代器能力分层：

```text
裸字节指针        ──> 连续指针核心
随机访问迭代器    ──> 批量剩余长度检查 + 迭代器访问
其他输入迭代器    ──> 逐次检查 + 迭代器访问
```

只有裸字节指针被当作连续存储，不跨越迭代器元素使用 `memcpy`；随机访问迭代器（例如 `std::deque`）即使可跳转也不能作为连续数组访问。需要把一段固定字节序列写到输出迭代器时，使用迭代器赋值或 `std::copy`。

随机访问输入迭代器可一次用 `last - first` 或 `std::distance` 取得 O(1) 的剩余长度，并在块级别检查可用字节数后继续通过迭代器访问；该优化只对 `std::random_access_iterator_tag` 使用，不得对单遍输入迭代器调用 `std::distance`，以免消耗迭代器。其他输入迭代器逐元素推进并按需维护分片状态。输出迭代器通过赋值推进，库不检查固定空间容量，也不读取其剩余长度。

### 2.6 失败与兼容行为

合法输入以 QOI 规范和原版 `qoi.h` 的行为为准。编码器的输出与 `qoi_encode` 逐字节一致；解码器接受全部合法 QOI chunk 序列，不要求输入使用编码器的最短编码形式。解码后的像素值与 `qoi_decode` 一致。

header 中的 `channels` 与 `colorspace` 是信息字段。`channels` 在输出通道参数为 0 时决定默认输出步长，但不限制 chunk 可以携带 alpha。解码器内部始终维护 RGBA 状态：即使 header 声明 3 通道，RGBA chunk 提供的 alpha 也必须保留，并在强制输出 4 通道时写出。例如 header 声明 3 通道的 1×1 图像包含 chunk `FF 01 02 03 04` 时，强制输出 4 通道必须得到 `{1, 2, 3, 4}`。原版编码器生成的 3 通道流中 alpha 为 255，是该编码器的输出特性，不是解码规则。

QOI 的 chunk 首字节 256 个取值全部有合法解释：`0x00`–`0x3F` 为 INDEX，`0x40`–`0x7F` 为 DIFF，`0x80`–`0xBF` 为 LUMA，`0xC0`–`0xFD` 为 RUN，`0xFE` 为 RGB，`0xFF` 为 RGBA；载荷字节也没有保留值。不存在“非法 chunk”这一类错误：载荷不足属于 `truncated`，RUN 产出超过剩余像素数、结束标记字节错误或结束标记后的多余数据属于 `invalid_data`。

原版解码器不校验结束标记，在流被截断时可能重复上一个像素并返回成功；qoipp 不复制这些宽松行为。解码器必须校验 header、chunk 载荷完整性、像素总数与结束标记，并拒绝截断和多余数据。这些差异只影响畸形或截断输入。

像素计数、字节计数和尺寸乘法使用固定宽度 `std::uint64_t` 并检查溢出，不沿用原版固定的约 4 亿像素上限。连续内存长度使用 `std::size_t`，将逻辑尺寸映射到整图缓冲区时检查容量；缓冲区无法容纳逻辑尺寸时返回 `buffer_too_small`。header 中的 `width` 与 `height` 必须非零，`channels` 必须为 3 或 4，`colorspace` 必须为 0 或 1。

### 2.7 校验顺序与错误优先级

入口先校验调用方参数，再校验逻辑尺寸与容量，之后处理输入内容；处理过程中遇到首个错误即终止，后续检查不再执行。所有编码入口在入口处统一检查 `encode_bound` 是否溢出 `std::uint64_t`；即使 `width * height * channels` 本身可表示，只要 `22 + width * height * (channels + 1)` 溢出，仍以 `size_overflow` 拒绝。所有解码入口在 header 解析后统一检查输出字节数；`peek_header` 不计算输出字节数。

| 入口 | 校验顺序 |
| --- | --- |
| `encode` | 参数（描述符、空指针配非零长度）→ `encode_bound` 溢出 → 输出容量 → 输入像素字节数 → 编码 |
| `encode_range` | 参数（描述符）→ `encode_bound` 溢出 → 输入像素字节数 → 编码；不检查输出容量 |
| `encode_begin` | 参数（描述符）→ `encode_bound` 溢出 → header 写入 Sink；输入长度在 `append`/`end` 中检查 |
| `decode` | 参数（`channels`、空指针配非零长度）→ header 不足或非法 → 输出字节数溢出 → 输出容量 → 解码内容 |
| `decode_range` | 参数（`channels`）→ header 不足或非法 → 输出字节数溢出 → 解码内容；不检查输出容量 |
| `decode_size` | 参数（`channels`、空指针配非零长度）→ 输入不足 14 字节 → header 非法 → 输出字节数溢出 |
| `decode_begin` | 参数（`channels`）→ 后续 `append` 解析 header 时按 `decode` 的 header 与尺寸顺序 |
| `peek_header` | 参数（空指针配非零长度）→ 输入不足 14 字节 → header 非法；不计算输出字节数，不返回 `size_overflow` |

`encode` 的输出容量检查先于输入像素字节数检查。在 `SIZE_MAX < UINT64_MAX` 的目标上，若逻辑容量超过 `SIZE_MAX`，`out.size` 必然小于上界，因此返回 `buffer_too_small` 而不是 `wrong_size`。所有解码入口先校验 `channels` 与指针参数，再检查输入 header 数据；`decode_begin` 的非法 `channels` 在 begin 阶段直接失败。

长度为 0 的输入、输出视图或 `append` 切片是合法空切片，`data` 可以为 `nullptr`；长度非零且 `data` 为空返回 `invalid_argument`。`byte_buffer{nullptr, 0}` 不因空指针返回 `invalid_argument`：在描述符或 header 有效且所需输出非零时，由容量检查返回 `buffer_too_small`。`bytes_view{nullptr, 0}` 作为空输入不再额外报参数错误，其结果由后续长度、header 或容量检查决定。`append(data, 0)`（`data` 为空或非空）在 `active` 状态返回 `ok`，且不调用 Sink。

流式编码器对裸字节指针和随机访问输入迭代器在 `append` 开始处理前检查累计输入是否会使期望像素字节数超出上界，超过则返回 `wrong_size` 且不为该切片写出数据；对单遍及其他非随机访问输入迭代器，实现不预知完整长度，按实际读取过程中遇到的首次错误结束，检测到超出时返回 `wrong_size` 并保留此前已写出的数据，Sink 拒绝写入等更早错误仍可先返回。`end` 在写出收尾数据前检查输入是否完整，不足时返回 `wrong_size` 且不写出收尾数据。结束标记在所有入口都按字节顺序比较：遇到首个不匹配的字节立即返回 `invalid_data`；若已收到的前缀全部匹配但不足 8 字节，流式接口在 `end` 时、整图与 range 接口在输入结束时返回 `truncated`；8 字节匹配后若还有字节则返回 `invalid_data`。整图与流式解码不因剩余长度不足 8 字节而跳过前缀校验。

## 3. 编解码状态机

### 3.1 共用状态

编码器与解码器都维护 64 项的像素索引表、一个 4 字节 RGBA 像素值、run 计数，以及各自的流状态。索引表初始化为全零；当前像素初始化为 `{0, 0, 0, 255}`。索引位置按 `(r * 3 + g * 5 + b * 7 + a * 11) & 63` 计算，始终包含 alpha。

QOI 的像素字节按 R、G、B、A 顺序排列。3 通道像素编码时 alpha 固定为 255；解码时内部像素状态始终保留 RGBA，输出为 3 通道时只写出 R、G、B。哈希与像素比较均基于 RGBA 状态。chunk 差分按 8 位无符号回绕计算，不得依赖有符号溢出。

### 3.2 编码

编码器在 begin 阶段校验描述符并写出 14 字节 header，维护已接收的像素字节数和未组成完整像素的尾部字节。`append` 只处理完整像素，最多保留 3 字节作为跨调用残片；对裸指针与随机访问迭代器，超出允许总字节数的切片在处理前返回 `wrong_size`；其他输入迭代器按 2.7 节的首次错误规则处理。

每个像素的处理顺序与原版一致：当前像素等于前一个像素时递增 run，达到 62 或图像最后一个像素时写出 `QOI_OP_RUN`；否则先写出已有的 run，再查询索引表，命中时写出 `QOI_OP_INDEX`，未命中时更新索引并按 alpha 与差分选择 `QOI_OP_DIFF`、`QOI_OP_LUMA`、`QOI_OP_RGB` 或 `QOI_OP_RGBA`，最后更新前一个像素。

run 不得仅因 `append` 边界而写出；除遇到不同像素时按原算法先写出已有 run 外，run 只在达到 62 或图像结束时写出。最后一个像素触发的 run 可以在 `end` 中写出，只要输出顺序仍位于结束标记之前。`end` 必须确认接收到的像素字节数恰好等于 `width * height * channels`、没有未完成像素，写出待处理的 run 和 `{0, 0, 0, 0, 0, 0, 0, 1}` 结束标记。

### 3.3 解码

解码器在 begin 阶段保存输出通道设置，header 在 `append` 中按字节累积并解析。header 完成时校验魔数、尺寸、通道、色彩空间与逻辑尺寸；随后检查输出字节数是否溢出并确定输出通道数。流式输出的容量由 Sink 管理，Sink 拒绝写入返回 `sink_error`；整图接口在 header 解析后按输出容量检查，不足返回 `buffer_too_small`。

解码按 chunk 标签解析：RGB chunk 需要 4 字节，RGBA chunk 需要 5 字节，LUMA chunk 需要 2 字节，INDEX、DIFF、RUN 各需要 1 字节。跨 `append` 的不完整 chunk 用至多 5 字节的残片缓冲保存。RUN chunk 在写出当前像素之前先校验本 chunk 要产生的 `run + 1` 个像素不超过剩余像素数；超出时立即返回 `invalid_data`，不为该 chunk 写出任何像素。

每解析完一个 chunk，解码器按其结果更新当前像素，再以当前像素更新索引表；INDEX 与 RUN chunk 同样更新一次索引表，由 run 产生的后续重复像素不重复更新。输出达到 `width * height` 个像素后停止解析 chunk，后续字节全部进入结束标记阶段。

结束标记按 2.7 节的逐字节规则校验。像素尚未完成、chunk 载荷不足、RUN 超出剩余像素数、结束标记字节错误、结束标记不完整或结束标记后还有字节，均必须返回相应错误。

### 3.4 核心复用与容量策略

三个入口保留各自的输入循环，共享逐像素编码决策和完整 chunk 的解码逻辑。

```text
encode()            容量预检查 ──┐
encode_range()      迭代器适配 ──┼──> encode_one<Channels>
encoder::append()   流状态管理 ──┘

decode()            容量预检查 ──┐
decode_range()      迭代器适配 ──┼──> decode_chunk<Channels> ──> emit_chunk<Channels>
decoder::append()   跨片拼接   ──┘
```

通道数 `Channels`、输入访问方式和输出策略在编译期确定。核心不进行运行时类型分派，也不做堆分配。批量读取的像素和跨片拼成的像素都交给 `encode_one` 处理 run、索引和 chunk 选择。

解码时，能确认至少有 5 字节可读的循环直接调用 `decode_chunk`。其余情况先按标签长度收齐当前 chunk，再用指向残片缓冲区的游标调用同一函数。`emit_chunk` 负责在输出前检查 RUN 的长度，写入成功后扣减剩余像素数并更新一次索引表。

容量策略由核心外的适配器独立决定：`encode()` 在入口按 `encode_bound` 检查一次容量，`decode()` 在 header 解析后按 `decode_size` 检查一次容量，两者失败返回 `buffer_too_small`；range 接口不检查输出容量，由调用方保证输出迭代器的空间；流式接口通过 Sink 处理容量，`buffer_sink` 获得公开的直接写入特化，其他 Sink 只通过 `write` 写入，拒绝时返回 `sink_error`。核心函数不检查缓冲区容量，也不主动扩容。

流式适配器维护 header、跨调用残片和状态机阶段；`append` 在调用核心前把热状态提升到局部变量，正常结束时写回，异常时由 2.4 节的 RAII 守卫标记失败。整图与 range 适配器提供覆盖整段输入的输入策略。三个入口因此共享 chunk 决策和像素处理逻辑，差异只在适配层，不维护三套编解码实现。

## 4. 内存与拷贝

每个编码器或解码器对象只包含固定大小的状态：64 项索引表、当前像素、run、计数、header 或 chunk 残片、流阶段和 Sink。对象大小与图像尺寸无关，不随图片像素数或流长度增长。

整图编码和整图解码使用调用方提供的输入、输出缓冲区；流式编码和流式解码使用调用方提供的 Sink；range 使用调用方提供的输入、输出迭代器。库不创建 `std::vector`、不调用 `malloc` 或 `new`，也不隐式扩大输出容器。

“不产生额外的拷贝”指不建立整图或整行临时副本，不在输入、输出与编解码状态之间搬移整段数据。编码器直接消费像素字节并生成 chunk 字节，解码器直接把像素写入目标；跨 `append` 只保存组成下一个像素或 chunk 所需的少量边界字节。调用方 Sink 或输出迭代器接收字节时发生的写入属于输出本身。`buffer_sink` 路径直接写入目标内存；通用 Sink 若自行复制到其存储中，复制由 Sink 承担。

输入与输出缓冲区不得重叠。实现可以在裸指针快路径上使用编译器扩展 `restrict` 帮助别名分析，但该限定以不重叠契约为前提。

## 5. 性能设计与验收

### 5.1 热路径

编解码核心按通道数在编译期特化，编码的输入通道数和解码的输出通道数都必须作为模板参数消去运行时分支。4 通道路径通过 `memcpy` 在 4 字节像素与 `std::uint32_t` 之间复制，32 位字仅作为不透明位模式用于像素相等比较、索引表存取与整像素写出；哈希、差分和颜色分量操作使用 r、g、b、a 字节字段。该用法不解释整数字节的数值顺序，不依赖 `std::endian`（C++14 无此设施）或非标准字节序宏，也不设字节序回退路径。3 通道路径保持紧凑的字节访问，不引入 4 字节越界读取。

数据访问按 2.5 节的分层处理：裸字节指针进入连续指针核心；随机访问迭代器使用批量剩余长度检查后通过迭代器访问；其他输入迭代器逐次推进。只有裸指针被视为连续存储，通用路径不跨元素使用 `memcpy`，`std::deque` 等非连续容器不会被当作数组。

整图接口在入口检查一次容量和长度，容量不足返回 `buffer_too_small`，热循环不检查输出边界。流式输出通过 Sink 写入，Sink 拒绝写入时返回 `sink_error`。公开的 `buffer_sink` 获得直接写入特化，可在内部按块处理容量检查，使编解码热循环不做逐字节检查；其他 Sink 类型只通过公开 `write` 写入。

流式实现的 `append` 在进入逐字节或逐像素循环前，把索引表依赖的标量状态、计数与残余字节状态提升到局部变量，循环结束后写回对象，避免 Sink 写入或通用指针访问造成别名保守而反复重载成员。迭代器抛出异常时由 RAII 守卫标记流失败，保留已写出字节计数，不写回其余半更新状态。禁止在热路径使用 `std::function`、虚函数或其他运行时分派；Sink 与迭代器都必须是模板参数。

### 5.2 内联

实现以头文件形式交付：`qoipp.hpp` 只保留公开接口与类型的声明，具体定义位于 `qoipp-inl.hpp`，由 `qoipp.hpp` 在末尾包含。非模板自由函数使用 `inline` 定义以满足单一定义规则（ODR）；函数模板在头文件中的多重定义由模板实体的 ODR 规则允许，但函数模板不因此成为内联函数；类内定义的成员函数是隐式内联函数。不需要 `QOI_IMPLEMENTATION` 式的单翻译单元实现宏。

C++14 没有 inline 变量。头文件内的常量表不得通过命名空间作用域的 `constexpr` 数组在 inline 函数中被 odr-use，否则多翻译单元可能违反 ODR；结束标记等常量表使用函数内静态局部数组或按值返回。

`inline` 只是允许编译器内联，不能强制内联或保证性能。实现只对体积小、调用频繁的辅助函数在基准测试确认有收益后使用编译器强制内联属性；大型函数、错误处理路径和模板适配层交给优化器决定，避免代码体积增长与指令缓存压力。热路径的设计目标是让连续路径在编译后只包含有效的数据访问与编解码状态更新，再通过基准测试和生成代码检查验证。

### 5.3 基准与验收

性能基线是原版 `qoi.h`。基线与被测实现使用相同的编译器版本、优化选项、输入数据和单线程执行环境；基准同时记录核心对比与端到端对比两套结果：

- 核心对比：把原版 `qoi.h` 的 `QOI_MALLOC` 替换为预分配缓冲区，使原版不进行堆分配；qoipp 使用调用方缓冲区。两者测量相同的编解码循环。
- 端到端对比：原版使用默认分配，qoipp 使用调用方预分配或复用缓冲区，记录端到端时间与分配次数。

性能基准的 range 与流式输入使用裸字节指针或随机访问的连续容器迭代器（如 `std::vector` 迭代器）；流式输出使用公开的 `qoipp::buffer_sink`，range 输出使用连续输出迭代器。验收前检查生成代码不包含逐元素的迭代器函数调用；随机访问迭代器使用 2.5 节的批量剩余长度路径。非连续迭代器（如 `std::deque`、`std::list`、`std::back_insert_iterator`）只用于正确性与独立开销记录，不参与下表判定。

| 路径 | 优化目标 | 参照路径 | 验收下界 |
| --- | --- | --- | --- |
| 整图裸指针 | 不低于原版 | 原版核心 | 0.98 |
| 连续 range | 与整图等效 | 整图裸指针 | 0.98 |
| 单次流式 `append` | 不低于原版 | 原版核心 | 0.98 |
| 1 MiB 分块流式 `append` | 接近整图 | 原版核心 | 0.98 |
| 64 KiB 分块流式 `append` | 接近整图 | 原版核心 | 0.97 |
| 4 KiB 分块流式 `append` | 控制分块开销 | 原版核心 | 0.95 |
| 1–16 字节分块流式 `append` | 分析调用开销 | 无 | 不设阈值 |

表中的分块流式测试通过迭代器对重载接收连续迭代器，记录块大小和调用次数，块边界上的调用、状态保存与恢复开销计入结果。优化目标表示实现应当争取的方向；验收下界是允许的非劣效裕量，不是目标值。

基准判定采用非劣效检验。每项测量先预热并固定执行 CPU，至少采集 15 组配对样本，交替参照路径与被测路径的执行顺序；报告中位数、离散度以及吞吐比 `R = 被测路径 / 参照路径` 的 95% 置信区间 `[L, U]`。若 `L` 不低于表中验收下界，判为通过；若 `U` 低于验收下界，判为不通过；若区间跨过验收下界，标记为待复测。待复测项增加采样和输入规模后复测，复测仍无法给出结论的不得记为通过。

基准用例覆盖照片、含长 run 的界面图、渐变、噪声、带 alpha 图像以及 3 通道和 4 通道输入。

## 6. 实现与验证

### 6.1 文件结构

- `include/qoipp.hpp`：公共接口与类型的声明，末尾包含 `qoipp-inl.hpp`。
- `include/qoipp-inl.hpp`：流对象、编解码核心、状态机与内部实现。
- `tests/`：与原版 `qoi.h` 的差分测试、流切分测试、range 与非法输入测试、编译失败测试。
- `benchmark/`：原版与 qoipp 的性能基准及生成代码检查脚本。

内部实现放入 `qoipp::detail`，核心模板、类型检测特征与输入、输出、容量适配器也在该命名空间中。对外只暴露 `qoipp` 命名空间中的类型与函数。头文件只依赖 C++14 标准库头文件，不依赖第三方库。

### 6.2 实施顺序

1. 定义类型、常量、错误码、`result`/`range_result` 与 `buffer_sink`，完成 `encode_bound`、`decode_size`、`peek_header` 与整图裸指针接口；实现 2.7 节校验顺序，并用原版 `qoi.h` 做差分测试和性能基线。
2. 实现流式编码器与解码器，加入 Sink 编译期检查、生命周期状态、异常守卫与 header 提交、复制与移动语义，以及 `append` 的指针加长度/迭代器路径；覆盖所有字节切分、错误状态、异常路径和零分配检查。
3. 加入 range 迭代器对接口、`range_result` 返回值、C++14 类型检测与静态断言、裸指针分派和随机访问迭代器批量检查；验证指针、通用与非连续迭代器路径的一致性。
4. 建立完整性能基准矩阵、非劣效统计判定、sanitizer、多翻译单元链接测试、编译失败测试与编译矩阵，补充使用说明。

### 6.3 验证计划

正确性以原版 `qoi.h` 为差分基准：合法图像验证编码字节与解码像素一致；分别覆盖 3 通道、4 通道输入及 0、3、4 输出通道；覆盖 1×1、宽度或高度为 1、长 run、索引冲突、alpha 变化、差分边界和随机图像。`colorspace` 常量 `qoipp::srgb` 与 `qoipp::linear` 需产生合法 header。

增加手工构造的合法非典型 QOI 流测试，包括 header 声明 3 通道但 chunk 为 `FF 01 02 03 04` 的 1×1 图像、使用非最短 chunk 形式的合法流，并分别通过整图、分段 `append` 与 range 入口解码；解码结果必须与原版一致，强制输出 4 通道时上述例子必须得到 `{1, 2, 3, 4}`。header 合法后即使后续失败，`decode` 与 `decode_range` 的 `desc` 仍保留 header 原始通道；强制输出通道不得修改 `desc.channels`。

流式测试对压缩输入、像素输入和编码输出切分点做穷举，包括 header、单个 chunk、run 与结束标记的跨 `append` 切分，验证任意切分下结果与整图一致。状态机测试覆盖 `append(data, 0)`（含空指针）、空迭代器区间、输入超出、finished 后 `append`、重复 `end` 的幂等性与不产生额外 Sink 写入、失败后继续调用、移动后源对象与 `image_desc`、默认构造不可用、自移动赋值保持原状态、从 moved-from 源移动后目标同样无效，以及 `status`、部分输出长度和最终输出迭代器的返回值；流式输出同时使用公开的 `buffer_sink` 与自定义 Sink，验证最终长度、容量不足的 `sink_error` 与写入次数；通过类型特征测试确认流对象不可复制。

异常测试使用在中途抛出异常的输入/输出迭代器：流式 `append` 必须把流置为 `failed` 并保存 `caller_exception`，异常继续传播，后续调用返回首次错误，`end().size` 与已写入 Sink 的数据长度一致且不再有新写入；若同一次 `append` 已解析 header 后再抛出，`image_desc` 仍保留已提交的 header。range 接口必须继续传播异常且保留部分输出。

错误与优先级测试覆盖：非法 header、截断输入、多余数据、RUN 超出剩余像素数且不写出该 chunk 的任何像素、结束标记字节错误与位数不足（先比较已有前缀；错误前缀为 `invalid_data`，完整正确前缀但不足 8 字节为 `truncated`）、输入像素数错误、缓冲区差一字节、`encode_bound`/`decode_size` 的非法参数与超过 `uint64_t` 的溢出、`encode`、`encode_begin` 与 `encode_range` 在 3 通道且 `22 + width * height * 4` 溢出时返回 `size_overflow`、`peek_header` 不返回 `size_overflow`、Sink 在 header 或中途写入失败、`byte_buffer{nullptr, 0}` 返回 `buffer_too_small` 而非 `invalid_argument`、`bytes_view{nullptr, 0}` 的空输入行为，以及失败后输出长度与状态。在 `SIZE_MAX` 小于 `uint64_t` 的平台上，验证逻辑尺寸超过 `SIZE_MAX` 时 `encode_bound` 与 `decode_size` 仍能返回完整结果，`encode` 因输出容量检查先于像素长度检查返回 `buffer_too_small`，`decode` 因输出容量检查返回 `buffer_too_small`；`decode_begin(sink, 5)` 在 begin 后立即进入 `failed` 且 `status()` 返回 `invalid_argument`；`decode`、`decode_range` 与 `decode_size` 在 `channels` 非法且输入同时截断时返回 `invalid_argument`；编码器 `end` 在输入不足时返回 `wrong_size` 且不写出收尾数据。

QOI 首字节 0x00–0xFF 的标签解析测试全部按合法标签处理，确认实现不存在不可达的“非法 chunk”分支；错误路径测试只覆盖载荷不足、RUN 越界与结束标记规则。

range 测试覆盖裸指针、`std::vector` 与 `std::deque` 的迭代器、`std::back_insert_iterator<std::vector<std::uint8_t>>`、单遍输入迭代器、非连续迭代器和自定义输出迭代器；指针迭代器必须命中指针核心，`std::vector` 迭代器通过生成代码确认批量检查生效且无逐元素迭代器调用，`std::deque`、单遍输入迭代器与非连续迭代器必须得到与整图一致的结果，且不得对单遍输入迭代器调用 `std::distance`。

类型约束测试使用编译失败用例验证 `std::uint32_t*` 输入/输出、`volatile std::uint8_t*`、`const std::uint8_t*` 输出、容器对象直接传给 range 接口、`std::back_insert_iterator<std::vector<std::uint32_t>>` 和 `append(0, 0)` 被拒绝；`append(nullptr, 0)` 必须可用。只有推导成功并进入函数体实例化的用例要求指定的 `static_assert` 诊断，其余非法调用只要求编译失败。Sink 写入非 `noexcept` 或签名不符的用例也必须触发编译期诊断；库调用 Sink 的次数测试确认从不以零长度调用 `write`。

内存测试拦截 `malloc` 与 `operator new`，确认所有核心 API 调用期间不发生库内分配；使用 AddressSanitizer 与 UndefinedBehaviorSanitizer 运行差分测试、随机输入测试和随机切分 fuzz。编译检查覆盖 GCC 与 Clang 的 `-std=c++14` 和 `-O2`、`-O3`，并检查连续路径生成代码中不存在逐元素迭代器调用。增加两个以上翻译单元同时包含头文件并调用各接口的链接测试，确认内联函数、模板实例与函数内常量表不会产生重复符号或 ODR 违规。
