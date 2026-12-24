# QOI Next AArch64 交叉编译与 QEMU 功能验证报告

报告快照对应 2026-12-24T15:42:24Z 启动的完整重跑（WSL2 Linux x86-64 主机）。所有“通过”仅表示 AArch64 静态构建与 QEMU user-mode 功能正确性；**QEMU 结果不用于性能、周期、指令数、代码生成质量或 Cortex-A78AE 硬件表现结论**。

## 1. 结论摘要

- 环境可用：`aarch64-linux-gnu-gcc` / `aarch64-linux-gnu-g++` 16.2.0 能带 `-mcpu=cortex-a76 -static` 编译并静态链接 libc / libstdc++；AArch64 ELF 经 WSL `binfmt_misc` 转交 QEMU 10.2.3 执行，`QEMU_CPU=cortex-a76` 被 QEMU 接受并生效。
- 最终完整重跑全部通过：功能驱动 `73081 pass / 0 fail / 0 skip`；错误路径驱动 `1085 pass / 0 fail`；C++14 静态驱动 `16 pass / 0 fail`；原型自带 `test_proto` 交叉编译后在 QEMU 下 `37911 checks / 0 failures`。
- 所有构建、链接均无警告（5 个 `compile-*.log` 均为空）；4 个最终二进制均为 `ELF 64-bit LSB executable, ARM aarch64, statically linked`、`no PT_INTERP`。
- 覆盖 94 种规范合法格式（RGB 60 + YUV 34）的 256 值枚举、全格式默认往返、跨布局互转、代表格式的选项矩阵、字典/预测器/变换/变体、Slice 独立解码、整幅合成图与真实图比对，以及非法输入/容量/截断/损坏码流错误路径。
- 集成期间发现并由原型工作流修复的 3 类问题（保留 alpha+packed 格式校验、SWAR=1 进位错误、非 Slice 尾随字节错码）均已在本报告快照中复测通过；最终运行无失败项。详见第 6 节。
- 未覆盖项与限制见第 7 节；逐项原始证据见 `logs/`（入口 `logs/build.log`、`logs/functional.log`、`logs/errors.log`、`logs/cxx.log`、`logs/proto-selftest.log`）。

## 2. 环境探测结论

由 [probe_env.sh](probe_env.sh) 自动探测并保存至 [logs/env-probe.log](logs/env-probe.log)，关键事实：

| 项目 | 结果 |
|---|---|
| 主机 | WSL2，`Linux ... 6.18.58.1-microsoft-standard-WSL2 ... x86_64`，Arch Linux，16 逻辑 CPU，约 15 GiB 内存 |
| C 交叉编译器 | `aarch64-linux-gnu-gcc (GCC) 16.2.0`，`-dumpmachine = aarch64-linux-gnu` |
| C++ 交叉编译器 | `aarch64-linux-gnu-g++ (GCC) 16.2.0` |
| 静态 libc | `/usr/aarch64-linux-gnu/lib/libc.a`，5,898,004 字节，存在 |
| 静态 libstdc++ | `/usr/aarch64-linux-gnu/lib/libstdc++.a`，54,195,336 字节，存在 |
| binfmt_misc | `/proc/sys/fs/binfmt_misc/status = enabled`；条目 `aarch64` 为 `enabled` |
| binfmt 解释器与标志 | `interpreter /usr/bin/qemu-aarch64`；`flags: POCF`；`offset 0`；magic `7f454c460201010000000000000000000200b700`；mask `ffffffffffffff00fffffffffffffffffeffffff` |
| QEMU 版本 | `qemu-aarch64 version 10.2.3 (v10.2.3)`；解释器文件 12,413,888 字节，x86-64 static-pie ELF，取自运行中转交进程的 `/proc/<pid>/exe` |
| 最小 C99 静态程序 | `-O2 -DNDEBUG -mcpu=cortex-a76 -static -Wall -Wextra -Wpedantic` 编译通过；`QEMU_CPU=cortex-a76` 直接执行（经 binfmt）exit 0，输出 `hello aarch64 c99 long=8 ptr=8 acc=dd24b678` |
| 最小 C++14 静态程序 | 同上风格 `-std=c++14 -static`，exit 0，输出 `hello aarch64 c++14 sum=15 sizeof(std::string)=32`；可执行 10,018,520 字节 |
| `QEMU_CPU` 生效证据 | `QEMU_CPU=no-such-cpu` 时 exit 1，stderr 为 `qemu-aarch64: unable to find CPU model 'no-such-cpu'` |

机制记录：

- 本环境的 `qemu-aarch64` 不在 `PATH`，可见文件系统中 `/usr/bin/qemu-aarch64` 也不存在；但 binfmt 的 `F` 标志让内核保留了已打开的解释器。直接执行 AArch64 ELF 时，运行中的子进程 `/proc/<pid>/exe` 指向 `/usr/bin/qemu-aarch64`，`cmdline` 显示 `/usr/bin/qemu-aarch64 <guest> <guest>`。`probe_env.sh` 从该 `/proc/<pid>/exe` 复制解释器到 `/tmp/qoi-next-arm64-probe/qemu-aarch64-from-proc` 并用 `--version` 确认版本。
- 因为 `binfmt_misc` 已注册，所有测试驱动都通过**直接执行 AArch64 ELF** 的方式运行（未显式调用 QEMU），仅用 `env QEMU_CPU=cortex-a76` 指定 CPU 模型；脚本未依赖 `qemu-aarch64` 位于 `PATH`。
- 本环境只验证 QEMU user-mode；没有运行中的 `qemu-system-aarch64`，没有进行全系统仿真、NEON intrinsics 专门检查或硬件板级运行。

## 3. 可复跑方法与产物位置

在 WSL 中从 worktree 根目录执行（bash 命令）：

```bash
wsl.exe -- bash -lc "cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next && bash research/qoi-next/arm64/run_all.sh"
```

也可以分开执行环境探测与构建测试：

```bash
wsl.exe -- bash -lc "cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next && bash research/qoi-next/arm64/probe_env.sh"
wsl.exe -- bash -lc "cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next && bash research/qoi-next/arm64/build_and_test.sh"
```

- 默认构建目录：`bin/qoi-next-research/build-arm64`（位于被 `.gitignore` 忽略的 `/bin/` 下；可用 `ARM64_BUILD_DIR=/tmp/...` 覆盖）。测试只写该目录与 `research/qoi-next/arm64/`，不修改 `research/qoi-next/prototype/` 等其他目录，不执行 `git add/commit`。
- 运行参数：`ARM64_CPU`（默认 `cortex-a76`）、`ARM64_RUN_TIMEOUT`（默认 180 秒）、`ARM64_CC` / `ARM64_CXX` 可覆盖；`build_and_test.sh` 对每个测试使用 `timeout --foreground` 包装并以 `QEMU_CPU=$ARM64_CPU` 运行。
- 真实图像为可选只读输入：`bin/qoi-next-research/data/real/`（来自既有 PLAN 数据，仅用于整图比对，不是编解码器行为）；目录缺失时功能驱动把 3 个真实图像用例记为 SKIP，合成整幅比对仍执行。本次完整重跑中该目录存在，`skip=0`。
- 脚本清单：

| 文件 | 作用 |
|---|---|
| [common.sh](common.sh) | 公共函数：编译器/静态标志、二进制元数据记录（file/sha256/size/ELF）、带 `QEMU_CPU` 的运行与日志捕获 |
| [probe_env.sh](probe_env.sh) | 环境探测：工具链、static libc/libstdc++、binfmt_misc、QEMU 版本、最小 C99/C++14 运行、`QEMU_CPU` 验证 |
| [build_and_test.sh](build_and_test.sh) | 交叉编译原型/测试、链接、记录二进制信息、运行功能/错误/C++/原型自测、汇总退出码 |
| [run_all.sh](run_all.sh) | 一键复跑 `probe_env.sh` + `build_and_test.sh` |
| [run_under_qemu.sh](run_under_qemu.sh) | 手工在 `QEMU_CPU=cortex-a76` 下运行任意 AArch64 ELF 并保存日志 |
| [tests/arm64_layout.h](tests/arm64_layout.h)、[tests/arm64_layout.c](tests/arm64_layout.c) | 独立于原型的 format→布局几何、规范化逻辑图像与带 padding 的序列化 oracle |
| [tests/arm64_test.c](tests/arm64_test.c) | 功能驱动：格式枚举、全格式往返、跨布局、选项矩阵、字典、Slice、整幅/真实图像 |
| [tests/arm64_error_test.c](tests/arm64_error_test.c) | 错误路径驱动：NULL/参数/选项/容量/stride/头部/载荷/标签/INDEX/尾随/Slice 目录 |
| [tests/arm64_cxx_test.cpp](tests/arm64_cxx_test.cpp) | C++14 驱动：C 头 `extern "C"` + gcc 编译的 C 对象 + g++ 静态链接 + 整图往返 |

编译命令（完整路径版本见 [logs/build.log](logs/build.log)）：

```text
aarch64-linux-gnu-gcc -std=c99 -O2 -DNDEBUG -mcpu=cortex-a76 -static -Wall -Wextra -Wpedantic -I research/qoi-next/prototype -I research/qoi-next/arm64/tests -c ...
aarch64-linux-gnu-g++ -std=c++14 -O2 -DNDEBUG -mcpu=cortex-a76 -static -Wall -Wextra -Wpedantic -I research/qoi-next/prototype -I research/qoi-next/arm64/tests -c ...
```

原型按单翻译单元纯 C99 编译为 `qoi_next_proto.o`；C 功能/错误驱动与 `arm64_layout.o` 由 gcc 链接；C++ 驱动由 g++ 链接同一份 C 对象。原型自带 `test_proto.c` 也用相同的 AArch64 静态标志交叉编译并运行。

## 4. 测试覆盖与结果

### 4.1 独立 oracle 与覆盖边界

[tests/arm64_layout.c](tests/arm64_layout.c) 依据 `docs/qoi-next-spec.md` 独立实现 format 位域解析、各布局逐平面行字节数/行数、带 padding sentinel 的缓冲分配，以及从规范化逻辑样本（RGB/RGBA 或 YUV+alpha）到各内存格式的序列化。测试比较解码结果时与这套独立序列化逐字节比对（含行末 padding sentinel 未被改写），而不是复用原型内部布局代码。

- 规范合法格式：RGB 60 个（30 种排列 × packed/planar）；YUV 34 个（planar 12、semi-planar 12、packed 4:4:4 4、packed 4:2:2 4、packed 4:2:0 2）。总数 **94**。
- 奇数尺寸策略：平面/半平面/RGB 使用 31×17（宽高均为奇数）；packed 4:2:2 使用 32×17（宽偶、高奇）；packed 4:2:0 使用 32×16（宽高均偶）。选项矩阵与全幅图另用 64×24/25、129×75、257×129 等尺寸。
- 规范化样本生成器（`arm64_layout.c`）提供：`PAT_FLAT`（RUN/常量）、`PAT_GRADIENT`（小残差/DIFF2）、`PAT_DIFF4`、`PAT_NOISE`（RAW）、`PAT_DICT`（16 字节周期块，触发 INDEX）、`PAT_WRAP`（80 个唯一块循环，FIFO 淘汰回绕）、`PAT_MIXED`（整幅由平、渐变、周期、噪声区域混合）。
- 每个往返用例核对：`qn_encode` 成功且 `out_size > 0`、`out_size <= qn_encode_bound`，并在 `dst_cap == bound` 时 `bound` 之后 16 字节保护带不被写；`qn_encode_bound` 非零；`qn_decode_info` 的宽高/model/sampling/alpha/语义 options；`raw_skip`/`swar` 在流头中为 0；然后做 **三次解码**：目标布局 `swar=0, fill_dims=0`，目标布局 `swar=1, fill_dims=0`，源布局 `swar=0, fill_dims=1`，全部与独立 oracle 整平面（含 stride padding）逐字节比较；同时校验编码器未改写源输入平面。

### 4.2 功能驱动（`arm64_test`）

最终：`SUMMARY pass=73081 fail=0 skip=0`，进程 exit 0（见 [logs/functional.log](logs/functional.log) 末行）。分组与代表性证据：

| 分组 | 规模 | 结果 / 说明 |
|---|---:|---|
| API 默认与格式枚举 | 256 个 format 值 + 默认 options + 未知错误名 | 格式枚举与独立 spec 完全一致：94 合法、162 非法、0 mismatch；`qn_format_check(0x100)` / `0xFFFFFFFF` / `0` / `31` 均 `QN_ERR_FORMAT` |
| 全格式同布局往返 | **94 格式 × 5 模式 = 470 用例**（`PAT_FLAT/GRADIENT/NOISE/DICT/MIXED`） | 0 失败；覆盖 RGB 全部 packed/planar 排列、YUV 各 sampling × planar/semi/packed × alpha 组合、奇数尺寸边界、空/短尾块、RUN/INDEX/DIFF2/DIFF4/RAW 路径 |
| 跨布局互转 | **244 用例** | 所有 94 格式 ↔ 同 model/sampling/alpha 的规范平面基准布局（RGB 用 RGB24/RGBA32；YUV 用 I444/I422/I420 及其 alpha 变体）；所有允许奇数尺寸的 YUV 格式再做一组 31×17 奇尺寸双向转换 |
| 选项矩阵 | **27 个代表格式 × 1015 用例** | 覆盖每个布局族：dict NONE/DIRECT/FIFO；`diff2=0`；RGB `rgb_transform=1`；YUV420 六种 `pred420`（LEFT 为基线 + UP、UP_LEFT、GRADIENT、AVERAGE、PAETH）；`raw_skip=1/2/4/8`；`long_match=1`；`tag_group=16/32`；`slice_rows=8/16/32/64`；以及组合（FIFO + raw_skip=2 + long_match + tag_group=16 + slice_rows=8 + RGB transform 或 420 PAETH）|
| 字典模式 | 8 个格式 × NONE/DIRECT/FIFO 尺寸对照 + 5 个格式 × DIRECT/FIFO 1280 宽回绕 | `PAT_DICT` 64×16 下 DIRECT/FIFO 均严格小于 NONE（如 RGB24 3296→272；I420/NV12/packed420 1664→176；YUYV 2208→208）；`PAT_WRAP` 1280×3（packed420 为 1280×4）验证 80 个唯一块循环下的 FIFO 淘汰与 DIRECT 路径，全部往返成功 |
| Slice 独立解码 | 所有 `slice_rows` 选项用例 + 全幅组合图 | 除整幅 `qn_decode` 外，逐 `slice_index` 调用 `qn_decode_slice`：先把所有片按序解码到同一输出缓冲并整幅比对；再对每一片重新清空为哨兵 `0x6B`、独立解码该片，断言片内行与 oracle 一致、片外所有行仍为哨兵、padding 仍为哨兵；并核对越界索引/空指针返回 `QN_ERR_ARGUMENT` |
| 整幅图像比对 | 4 个合成整幅 + 3 个真实图像 | 见下表；全部为整平面逐字节 memcmp |

整幅图像证据（取自 `logs/functional.log`）：

| 用例 | 布局 / 尺寸 | 选项 | 原始字节 | 压缩字节 | 结果 |
|---|---|---|---:|---:|---|
| 合成 RGBA `PAT_MIXED` | RGBA32 257×129；跨布局 RGBA32 / planar 0x44；swar 0/1 | 默认 | 132,612 | 48,852 | 通过（y-fnv `6db5ecec2f96993c`） |
| 合成 I420 `PAT_MIXED` | I420 257×129；跨布局 I420 / NV12 / YV12；swar 0/1 | 默认 | 49,923 | 19,051 | 通过（y-fnv `658f3514eb3d0246`） |
| 合成高选项密度 RGBA | RGBA32 129×75 | FIFO + raw_skip=2 + long_match + tag_group=16 + slice_rows=16 + transform | 38,700 | 13,430 | 通过（含逐片独立校验） |
| 合成高选项密度 I420 | I420 129×75（奇数尺寸） | FIFO + raw_skip=2 + long_match + tag_group=16 + slice_rows=16 + PAETH | 14,615 | 6,301 | 通过（含逐片独立校验） |
| 真实 `win_img50` RGB24 | RGB24 280×175 | 默认 | 147,000 | 117,045 | 整文件字节 memcmp 通过（fnv `9f9afc60356afa29`） |
| 真实 `win_img50` I420 | I420 280×175 | 默认 | 73,640 | 54,991 | 整文件字节 memcmp 通过（fnv `607940981bc597fd`） |
| 真实 `win_img50` NV12 | NV12 280×175 | 默认 | 73,640 | 54,991 | 整文件字节 memcmp 通过（fnv `455029fce12da7cc`） |

注：原始字节由布局几何独立计算（RGB/RGBA=`w*h*通道数`；I420=`w*h+2*ceil(w/2)*ceil(h/2)`）；合成图逐字节判定由独立序列化 oracle 的整平面 memcmp 完成，真实图像三行来自驱动实际 `raw_bytes`/`compressed`/`bound` 输出。

### 4.3 错误路径驱动（`arm64_error_test`）

最终：`ERROR-SUMMARY pass=1085 fail=0`，进程 exit 0（[logs/errors.log](logs/errors.log)）。主要断言类别：

- **NULL/参数**：`qn_encode_bound(NULL)=0`；`qn_encode` / `qn_decode_info` / `qn_decode` / `qn_decode_slice` 的空指针返回 `QN_ERR_ARGUMENT`；`qn_options_default(NULL)` 不崩溃；`qn_error_str` 0..13 均非 `unknown`，未知值返回 `unknown`。
- **编码描述符**：宽高 0 / 65536 → `QN_ERR_DIMENSION`；非法/高位 format → `QN_ERR_FORMAT`；YUYV 奇宽、packed420 奇宽/奇高 → `QN_ERR_DIMENSION`；data=NULL → `ARGUMENT`；stride 小于行字节数 → `STRIDE`；capacity < 需要字节 → `CAPACITY`；覆盖 10 个格式（RGB24、planar RGBA 0x44、I420、NV12、packed420 0x90、YUYV、YUVA420、semi-planar alpha 0xB4、NV16、AYUV）逐平面验证。
- **编码选项**：reserved[0..6] 非零、dict=3、diff2=2、rgb_transform=2、pred420=6、long_match=2、swar=2、tag_group∈{1,8,24,33,255} → `OPTION`；YUV 上 rgb_transform=1、RGB 上 pred420=UP、I420 上 slice_rows=1/3（奇）→ `OPTION`；对应 `qn_encode_bound=0`；同时确认合法组合（RGB transform=1、I420 pred420=UP）不会被误拒。
- **编码容量**：`dst_cap=0/31/len-1` → `CAPACITY`；`len-1` 失败后超出 cap 的 16 字节保护带保持 `0xCC`；`dst_cap=len`（恰好）成功且 `out_size==len`；`bound` / `bound-1` 视与 `len` 的关系成功（bound 非紧界）；`out_size=NULL` 成功。
- **解码头部**：`src_size<32` → `TRUNCATED`；magic 错误 → `MAGIC`；version→`VERSION`；7 个保留字节非零、model=2、sampling=3、alpha=2、RGB sampling=1、flags 保留位、tag-group code=3、RGB pred420 非法、I420 rgb_transform/奇 slice_rows 非法 → `CORRUPT`；宽高 0/65536 → `DIMENSION`；仅传 32 字节头时 `qn_decode_info` 成功（不读取载荷）。
- **截断/尾随/标签**：对默认 RGB24 32×16 码流（len=848）**逐个前缀 0..847 全部返回 `QN_ERR_TRUNCATED`**（848 个前缀，0 mismatch）；追加 1 或 8 个尾字节 → `TRAILING`；首个载荷字节改为 0x06、0x3F、0x80、0xFF → `CORRUPT`；首个标签改为 0x40（slot 0 未初始化）→ `INDEX`。
- **解码目标**：dst 宽/高单个不一致/部分零 → `DIMENSION`；format=0/0x8C → `FORMAT`；RGB→I420、I420→RGB24、I420→I444/NV16、RGB24→RGBA32、I420→YUVA420、YUVA420→I420、NV12→I444 均 `FORMAT`；I420→NV12 成功。
- **解码平面错误**：RGB24 与 I420 目标逐平面 data=NULL → `ARGUMENT`，stride 短 → `STRIDE`，capacity 少 1 → `CAPACITY`。
- **Slice 目录**：切片数 3 ≠ 头算出的 2 → `CORRUPT`；条目 0 offset=0、条目 0 length+1 重叠 → `CORRUPT`；末条目 length+1、整体截断 1 字节 → `TRUNCATED`；末尾多 1 字节 → `TRAILING`；`qn_decode_slice(index=2)` → `ARGUMENT`；合法片 0 返回 OK；截断码流调用 → `TRUNCATED`；单 Slice 码流用 `qn_decode_slice(...,0,...)` 返回 OK。
- **README 契约补充**：编码 `options.swar=1` 与基线码流逐字节一致且 `info.swar=0`；解码 `dst->options` 除 `swar` 外全部忽略；`capacity=0` 跳过可访问字节检查（encode/decode）；`total_tags+1` / `-1` → `CORRUPT`；`tag_group` 批次计数 0 或 17（N=16）→ `CORRUPT`；`qn_decode_info` 对损坏的 Slice 目录仍只解析头并返回 OK。

### 4.4 C++14 驱动（`arm64_cxx_test`）

最终 `CXX-SUMMARY pass=16 fail=0`，exit 0（[logs/cxx.log](logs/cxx.log)）：

- `qoi_next_proto.h` 在 `g++ -std=c++14 -static` 下包含成功，C 对象由 gcc 编译后由 g++ 链接（验证 `extern "C"` 与静态 libstdc++ 链接）。
- 从 C++ 调 `qn_format_check` 统计恰好 94 个合法格式；`qn_error_str` 可调用。
- RGB24 37×21：编码成功、`qn_decode_info` 字段、整幅 memcmp、解码到 BGR24 整幅 memcmp；日志输出 `cxx/rgb24 37x21 compressed=1961 bound=2497`（来自 `logs/cxx.log`）。
- I420 35×23（奇数尺寸）：编码/解码整平面 memcmp；再解码到 NV12 并逐字节验证 Y 与 UV 交织的整幅结果；`cxx/i420 35x23 compressed=1339 bound=1347`。

### 4.5 原型自带测试的 AArch64 交叉运行

`prototype/test_proto.c` 与 `qoi_next_proto.o` 用相同的 `-std=c99 -O2 -DNDEBUG -mcpu=cortex-a76 -static -Wall -Wextra -Wpedantic` 交叉链接为 `proto_selftest`，在 QEMU 下 exit 0：`37911 checks, 0 failures`。其自身输出包括：`format table: 94 valid formats`、`basic roundtrips: 94 formats`、`layout matrix: 8 groups x 2 option sets, all formats compared`、`variants: 3792 roundtrip cases (24 option sets)`、`dict: none=644 direct=324 fifo=164 bytes (96x2 periodic)`（见 [logs/proto-selftest.log](logs/proto-selftest.log)）。

### 4.6 对 prototype/README.md 声明的核对

`research/qoi-next/prototype/README.md` 已在最终快照前落盘；逐条核对如下（README 中“覆盖/未覆盖”声明与我们的测试矩阵对照）：

| README 声明 | 本工作流核对证据 |
|---|---|
| 纯 C99 单 TU、API v1、`qn_options_default`、`qn_format_check`、`qn_encode_bound`、`qn_encode`、`qn_decode_info`、`qn_decode`、`qn_decode_slice`、`qn_error_str` | `arm64_test` 默认/枚举/往返；`arm64_error_test` 全 API 参数/错误路径；`arm64_cxx_test` C++ 链接调用 |
| 全部 94 个合法 format、packed/planar/semi、全部 RGB 排列、YUV sampling×alpha、奇数宽高、非紧排 stride、短尾、alpha | 94×5 全格式同布局往返 470 例；244 例跨布局；行末 padding sentinel 逐字节核对 |
| 码流头 32 字节字段与 magic/version/保留位/宽高/选项组合错误 | `arm64_error_test` 头部定向篡改与 `qn_decode_info` 仅头用例；`qn_decode` 截断前缀 848 个全 `TRUNCATED`、尾随 `TRAILING`、非法标签/INDEX `CORRUPT`/`INDEX` |
| 完整块标签 RUN/INDEX/DIFF2/DIFF4/RAW、短尾、TAIL、LM、`total_tags` | `PAT_FLAT/GRADIENT/DIFF4/NOISE/DICT/MIXED` 覆盖各码字路径；`tag_group` 短尾 TAIL 往返；`total_tags±1` → `CORRUPT`；LM 触发由 `PAT_DICT`/`long_match` 往返与原型自测覆盖 |
| 字典 none/direct/FIFO 64、碰撞覆盖、FIFO 淘汰、短尾/RUN/INDEX 不写字典 | 8 格式 × 3 模式尺寸对照；5 格式 × DIRECT/FIFO 1280 宽 80 唯一块回绕；全部往返通过 |
| `rgb_transform` 仅 RGB；G、R−G、B−G 与 A 独立 | RGB 代表格式（含 RGBA 平面/排列）`rgb_transform=1` 三模式往返；YUV 设置该选项 → `OPTION`，头部该位 → `CORRUPT` |
| `pred420` 六种固定 2D 预测器仅 YUV 4:2:0 下行 Y | 六种预测器（LEFT 基线 + UP/UP_LEFT/GRADIENT/AVERAGE/PAETH）覆盖 8 个 420 代表格式（含 alpha、packed420、semi-planar）与奇偶尺寸；非 420 设置或头部篡改被拒绝 |
| `raw_skip` 仅编码器、不进入码流 | 1/2/4/8 阈值 × NOISE/MIXED 往返；`qn_decode_info.options.raw_skip` 恒为 0；`swar=1` 编码不改变码流（与基线字节相同）、`info.swar=0` |
| `long_match` 完整组、限组首/非末组/同行/Slice 边界 | `long_match=1` 的 64×25/24 `PAT_DICT`/`PAT_MIXED` 往返（周期完整组会触发）；`PAT_DICT` 下与不启用时同码流解码均正确 |
| `tag_group=16/32` 的批次标签/载荷重排、短尾 TAIL、批次不跨 Slice | 64×25/24 NOISE/MIXED 往返（足够跨多批）；批次计数 0/17 → `CORRUPT`；全幅组合带 tag_group=16 往返 |
| Slice 目录、`slice_rows`（420 必须偶数）、独立 `qn_decode_slice`、越界 index | `slice_rows=8/16/32/64` 往返；逐片独立解码片内/片外哨兵校验（覆盖 RGB、YUV 各布局族及奇数尺寸）；目录 count/offset/length/截断/尾随错误；index=slice_count → `ARGUMENT` |
| `swar=1` 仅对 LEFT 的 DIFF2/DIFF4、码流与 `swar=0` 相同且两条路径逐字节一致 | 所有往返/选项/全幅用例均分别执行 `swar=0` 与 `swar=1` 解码并逐平面比较；`swar>1` → `OPTION`；最小进位回归已在第 6 节记录 |
| `qn_decode_info` 只解析头、不校验 Slice 目录或载荷 | 仅 32 字节头仍返回 `OK`；篡改 Slice 目录计数后 `qn_decode_info` 仍 `OK`（`qn_decode` 则 `CORRUPT`） |
| 解码 `dst->options` 只用 `swar`，其余字段忽略；编码 options 全参与（swar 除外） | 解码目标设置一堆非法/无意义非 swar 字段仍 `OK`；编码 `swar=1` 码流与基线完全相同；`qn_encode_bound` 与流头语义字段核对 |
| `capacity=0` 表示跳过可访问字节检查；`qn_encode_bound` 非紧界 | encode/decode `capacity=0` 成功；`dst_cap=len-1` 失败而 `len`/`bound`/`bound-1` 视与 len 关系成功 |
| README “未覆盖/有意省略”：块大小固定 16、无流式/重叠、无并行编码入口、无校验和/加密、无 10/12bit/P010/v210/GPU、无 ARM/x86 内联、无 C++ 工程实现、宽度上限 65535 | 与本报告第 7 节限制一致；本工作流未超出该范围做额外声明 |
| README 构建/测试：gcc `-std=c99 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror`，`test_proto` 37911 checks/0 failures；ASan+UBSan 主机测试 | 本工作流以同源 `test_proto` + 交叉编译 `qoi_next_proto.o` 在 QEMU 下运行得到 `37911 checks / 0 failures`；ASan/UBSan 仅由原型主机工作流报告，未在 ARM64 QEMU 下运行（列为限制） |

README 声称的 `build.sh` 目标（test/san/lib/all/count）由原型工作流维护；本工作流只编译/运行其中的 ARM64 等价物（`qoi_next_proto.c`、`test_proto.c` 的静态交叉构建，不调用主机 `build.sh` 的 gcc/sanitizer）。

## 5. 二进制信息（本次快照）

完整输出见 [logs/binaries.txt](logs/binaries.txt)（构建目录 `bin/qoi-next-research/build-arm64`）：

| 二进制 | 字节数 | SHA-256 | file / ELF |
|---|---:|---|---|
| `arm64_test` | 883,696 | `8dc2359838e79c4f73f9eea82353637057e170a5d45bb341376b283573029080` | ELF 64-bit LSB executable, ARM aarch64, statically linked, no PT_INTERP |
| `arm64_error_test` | 882,992 | `a8df7e59e71ef206628e0764e1e1930387fe713d18b1dc17f3b9d5d7e382e75a` | 同上 |
| `arm64_cxx_test` | 2,280,128 | `d6a1043760633573ac78e908e4a5dca42d8104710c56091b2bcefff4ed9cb09e` | 同上 |
| `proto_selftest` | 948,520 | `cff7c5e1d818e975c72d8bdffe7368cf8cf7627209e52c463984b36501bf4fcd` | 同上 |

说明：这些哈希对应上述报告快照的源码与编译选项；若原型源码或测试驱动更新，需重新执行 `build_and_test.sh`，`logs/binaries.txt` 和 `logs/build.log` 会刷新为新的哈希。链接后的二进制位于被 `.gitignore` 忽略的 `bin/` 下，不纳入版本控制；日志中保留了对应的 `file`、SHA-256、大小与 ELF 静态链接证据。

## 6. 集成期间发现并修复的问题

以下问题均由 arm64 测试驱动在接入最新原型时发现，已写入对应工作流并由原型工作流修复；最终快照中对应回归全部通过，不再有失败项。

| 发现 | 初始表现 | 处置与最终验证 |
|---|---|---|
| 保留的 packed 4:2:2 / 4:2:0 + alpha 格式被接受 | `qn_format_check` 接受了 0x8C、0x8D、0x94、0x95（有效数 98，而非 spec 的 94） | 已报告 proto；原型修正 `qn_fmt_parse`（alpha+packed 只允许 4:4:4）后，256 值枚举 94/94、0 mismatch |
| `swar=1` 解码进位错误 | 首轮 65437 pass / 977 fail；失败全部来自 `swar=1`（922 个像素差异 + 55 个 `QN_ERR_INDEX`），`swar=0` 标量路径零失败。最小复现：RGBA32 16×1，RGB=(10,20,30)，A=(249+x)&255（DIFF4 首残差 −7 后 +1 回绕 255→0）；swar=1 解出 `249 250 250 252 250 252 252 0 1 2 2 4 2 4 4 8`，swar=0 正确 | proto 确认与 bench 定位同根因：`qn_prefix8` 的 16/32 位整 lane 加法存在字节间进位污染；修正后重跑，功能/错误/C++/自测全部通过 |
| 非 Slice 码流尾随字节错码 | 追加 1 或 8 个尾字节时 `qn_decode` 返回 `QN_ERR_CORRUPT(9)` 而非 `QN_ERR_TRAILING(13)`（Slice 目录码流已能报 TRAILING） | 已报告并确认；原型修正后，错误驱动尾随用例通过（`TRAILING`），当前 `errors` 1085 pass/0 fail |
| 测试驱动自身的容量假设 | 曾期待 `dst_cap=bound-1` 必失败；实际 bound 非紧界，`bound-1 >= len` 时成功是正确行为 | 修正测试：按 `len-1` 必失败、`len` 恰好成功、`bound`/`bound-1` 视与 `len` 关系成功；不涉及原型改动 |

## 7. 未覆盖项、限制与失败项

### 失败项

最终快照：功能 `fail=0`、错误路径 `fail=0`、C++ `fail=0`、原型自测 `0 failures`；无未解决的测试失败。此前失败均已修复并包含在最终重跑中（第 6 节）。

### 未覆盖项 / 限制

- **不用于性能结论**：QEMU user-mode 的耗时、代码块大小、指令生成和缓存行为均不代表目标 AArch64 硬件（Cortex-A78AE）或 Cortex-A76 实机；本工作流不做吞吐、周期、指令数、NEON 优化收益结论。
- **仅 QEMU user-mode**：未运行 `qemu-system-aarch64`，未进行裸机/内核/驱动、内存序、多核并行或硬件板级验证；不涉及 pKVM/Android。
- **并行 Slice 仅功能顺序验证**：对 `qn_decode_slice` 做了逐片独立写入/只写本片行的校验，但没有用 pthread 并发调用同一码流/共享输出缓冲区，也未做 ThreadSanitizer 或数据竞争测试。原型若用于多线程并行解码，仍需多线程验证。
- **真实图像范围**：只运行了既有 `bin/qoi-next-research/data/real/win_img50` 的 280×175 RGB24/I420/NV12；未运行 3840×2400 的 `win_img0`、`win_img28`（大规模真实图/内存边界不在本次 QEMU 功能耗时预算内）。真实数据不是编解码器行为，仅作整图比对。
- **模糊测试/全面损坏覆盖有限**：对单个默认码流做了全部 848 个截断前缀，并对头字段、标签、INDEX、尾随、Slice 目录做定向篡改；没有做随机字节模糊测试、Sanitizer（ASan/UBSan）在 QEMU/AArch64 下的运行、或所有选项组合下的截断穷举。
- **格式和组合范围**：枚举了全部 94 个合法 format 值并验证非法值；选项矩阵覆盖 27 个代表格式（所有布局族都有代表），并非 94 格式 × 全选项的全笛卡尔积；`raw_skip` 只测 1/2/4/8，`slice_rows` 测 8/16/32/64，`tag_group` 测 16/32。未测试超出 `docs/qoi-next-spec.md` 研究范围的 10/12-bit、P010、v210、GPU 等。
- **工具链与环境单一**：仅测试 WSL Arch 的 `aarch64-linux-gnu-gcc/g++ 16.2.0`、glibc 静态库、`QEMU_CPU=cortex-a76`；未测 Clang、musl、其他编译器版本、其他 CPU 模型（如 max/neoverse）或 Windows 本机构建。
- **原型 README 对照**：`research/qoi-next/prototype/README.md` 已在最终快照前落盘并逐条核对（见 4.6 节）；README 明确列出的“未覆盖/有意省略”与第 7 节一致。仍有 README 提及但本 AArch64 驱动未单独覆盖的项：`QN_ERR_OVERFLOW` 实际触发（65535 上限与 64 位 size_t 下需要非实际可分配的超大缓冲）、`qn_encode/qn_decode` 的无堆分配/栈使用断言（只在原型主机测试或实现审阅中体现）、LM 非法 count/手写补码载荷等 crafted 回归（由原型 `test_proto` 在 AArch64 上运行覆盖，本驱动不重复手写这些字节）。
- **二进制可复现性**：不同编译路径/时间可能产生不同 BuildID/SHA-256；报告哈希仅对应快照源码、工具链与上述命令行，脚本可复跑但不能承诺跨环境 byte-for-byte 可复现。

## 8. 产物与日志索引

| 产物 | 说明 |
|---|---|
| [probe_env.log](logs/env-probe.log) | 环境探测完整输出（工具链/static 库/binfmt/QEMU 版本/最小程序） |
| [build.log](logs/build.log) | 构建与运行总日志：时间、源码 SHA-256、编译/链接命令与结果、汇总、结论标记 |
| [binaries.txt](logs/binaries.txt) | 4 个二进制的 file、SHA-256、字节数、ELF 头与静态链接证据 |
| [functional.log](logs/functional.log) | 功能驱动完整逐用例日志（73081 pass 断言、0 fail、0 skip；含每例格式/尺寸/模式/选项/压缩字节/bound/FNV） |
| [errors.log](logs/errors.log) | 错误路径驱动结果（1085 pass/0 fail；含 848 截断前缀摘要） |
| [cxx.log](logs/cxx.log) | C++14 驱动结果（16 pass/0 fail） |
| [proto-selftest.log](logs/proto-selftest.log) | 原型自带 `test_proto` 的 AArch64 运行输出（37911 checks/0 failures） |
| `logs/compile-*.log`、`logs/link-*.log` | 各目标编译/链接输出（本快照全部为空，表示无警告/错误） |
| `logs/exit-codes.txt` | 四个运行程序的退出码与耗时摘要 |
| `logs/*.stderr.log` | 各运行 stderr（本快照全部为空） |

源码快照 SHA-256（本次构建日志 `build.log` 节选）：

- `prototype/qoi_next_proto.h`: `88d45e503bc4848b5ab6b31e3e6a306a116c8920e633d12a890ed04c69023862`
- `prototype/qoi_next_proto.c`: `9dcd57d468d17241d293242a1d4abaf872ae6c85c80e944d756f9ca21d4db934`
- `arm64/tests/arm64_layout.h`: `50c6d62b413bf935a4dfb10371df670cb7a533024adf764ad8c7cb926bceddac`
- `arm64/tests/arm64_layout.c`: `a9f36999e77f8207266de777f03c3e0944d4926289110386aa7bb2d532d072cd`
- `arm64/tests/arm64_test.c`: `ee6124e3399fb5ccefa7307a635d61a242bc96ad066a41e7a4276e791aaf229c`
- `arm64/tests/arm64_error_test.c`: `6f26bfdced9066891b9b337525df7bdb99cebdc2e75a0b1bb3ee0272ca3ed951`
- `arm64/tests/arm64_cxx_test.cpp`: `c97586c1a8652ef233c47d16842d2a87be97787b2bb6091f9dc5a1e88bb140b2`

（`prototype/test_proto.c` 与 `prototype/build.sh` 由原型工作流维护；`test_proto.c` 的运行结果以 `logs/proto-selftest.log` 为准。若原型随后更新，请重新执行 `build_and_test.sh` 并同步本报告中的时间、哈希与计数。）
