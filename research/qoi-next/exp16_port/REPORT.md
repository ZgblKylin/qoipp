# exp16_port REPORT：第16轮 CRC 消融、可移植性审查与代码行数预算（EX15/EX16 风格）

- 任务：共享任务板 `task-92`（exp-port）；Timeline `tree=tree-40048afbfdf1b8f5`；agent `exp16-port`。
- 工作树：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`），分支 `feat-qoi-next`。
- 写入范围：仅新增 `research/qoi-next/exp16_port/`（未跟踪新目录）与 ignored `bin/qoi-next-research/build-exp16-port/`。**未修改** `exp15/`、`c99ref15/`、`perf14/`、`third_party/`、`bin/data/`、`qoi-next-plan.md` 或任何用户文件；**未 `git add`/`commit`/`stage`**。
- 性质：**第16轮预研的独立实验与审查**，不是正式参考实现/规范，不替代 Task A/B（EX16 YUV/RGB 原型）或 final gate。所有计时为 **CPU13 短筛选（非最终、非独占）**；QEMU 仅用于功能正确性验证，不作性能/代码生成质量参考。
- 输入基线：`research/qoi-next/exp15/ex15.h`（SHA-256 `bb4d6d2aac12e1d3291c048a752be3d28b2dbbb8c44516fb5a870bf169622db2`，732 行/wc，707 counted）、`research/qoi-next/c99ref15/qoi_next.h`（800 counted / 850 physical）；预研建议 `research/qoi-next/round16/agy/pre_round16_response.md`（只读）。

## 0 结论摘要

1. **串行 CRC32 确实是 EX15 的重大成本，约 20% 解码耗时说法基本真实且略被低估**：在 `i420_strat` 25 项（raw 95,595,682 B，EX15 总码流 29,708,818 B，压缩率 0.310776）的 CPU13 短筛选中，原 EX15（串行 256 表 CRC）相对“无 CRC（尾 4 B 置 0、解码检查尾为 0）”的实测差为：**解码 +2.486 instr/raw B（+16.7% instr）、+2.251 cyc/raw B（占原解码 cycles 的 25.1%）、吞吐 460.68→593.92 MB/s（+28.9%）**；编码 +2.797 instr/raw B、+2.468 cyc/raw B（+18.5% cycles）、吞吐 297.11→368.85 MB/s（+24.1%）。内核微基准给出串行 CRC 成本 **8.000 instr/压缩 B、8.308 cyc/压缩 B = 2.486 instr/raw B、2.582 cyc/raw B**。
2. **三种方案成本**（沿压缩流测，内核微基准 CPU13、300 ms；端到端见 §1.3）：串行 CRC32 8.31 cyc/压缩 B；**slicing-by-4** 2.72 cyc/压缩 B、4.00 instr/压缩 B；**slicing-by-8** 1.83 cyc/压缩 B、3.375 instr/压缩 B；**4-lane 64-bit SWAR 校验和** 0.41 cyc/压缩 B、0.688 instr/压缩 B（按压缩率折算 0.126 cyc/raw B、0.214 instr/raw B）。CRC 三条路径输出完全相同并与 zlib 独立对拍 25/25；SWAR 为 32-bit 自定义校验和，**不是 CRC 等价**（见 §1.4 检测能力说明）。
3. **建议：默认无 CRC；如产品需要完整性校验，用头 flag 可选且默认关**。QOI/QOY 均无 CRC，EX15 每流额外 4 B 尾与解码前整段串行扫描在公平口径下不占优；默认关可同时省 ~25% 解码 cycles、~17% 解码指令与 4 B/流的尾。若需要 CRC 语义，选 **slicing-by-8 精确 CRC32**（+1.049 instr/raw B 指令、内核 0.568 cyc/raw B；端到端 3 轮短筛 cycles 落在噪声内，见 §1.3 限制）；4-lane SWAR 只有在“接受非 CRC 概率性检测”时才考虑。
4. **可移植性**：`aarch64-linux-gnu-gcc 16.2.0` 对 EX15 用 `-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 失败（x86-64 与 aarch64 各 **6 处 `unsigned __int128` pedantic 错误**）；用 `-std=gnu99` 可交叉编译且目标文件**无 libgcc 调用**（仅 libc）。自写纯 ISO C99 **EX16 风格原型**（无 u128/无 builtin/无 CRC）在 x86-64 与 aarch64 均以 `-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` **零告警编译**。x86-64 与 QEMU aarch64 均跑通 160 个合成平面 + 2 个真实 Y 平面回环（0 failures），ASan/UBSan x86-64 0 错误。
5. **QEMU 可用（不是通过安装）**：本机无 `qemu-aarch64` 可执行文件（PATH/文件系统均不可见），`pacman -Q qemu-user qemu-user-static` 无此包且 `sudo` 需要密码；但 WSL 的 `binfmt_misc` 已注册 `aarch64`（解释器 `/usr/bin/qemu-aarch64`，flags `POCF`，内核持有打开的解释器）。通过被测进程 `/proc/<pid>/exe` 复制并 `--version` 确认 **QEMU 10.2.3**。因此做了实际 QEMU 运行验证：EX15 合成 192 例 0 失败、3 项真实流回环 0 失败；原型 160 合成 + 2 真实 0 失败。仅作功能正确性。
6. **代码行数（c99ref15 计数口径）**：`ex15.h` **707 counted / 733 physical**；去掉 CRC 的生成版 **687 counted / 714 physical**（**−20 counted / −19 physical**）。EX15 中 `unsigned __int128` 位流相关（2 个结构体字段 + 5 个位函数 + 2 个位打包函数）共 **102 counted**，原型用“rd64/wr64 + put16/get16” **21 counted** 替代（**净省约 81 counted**）。`c99ref15` 当前 800/800，无余量；对只读头生成 CRC-free 副本实测 **800→773 counted（−27 counted / −29 physical）**（`qn_crc32` 18 + 仅 CRC 使用的 `qn_rd32` 3 + `qn_wr32` 3 + 尾写入/校验/长度调整 3 行，见 `results/ref15_nocrc_lines.json`），去掉即得约 3.4% 行数余量。
7. **预算实测建议**：原型（单平面、固定宽度+零块、1 字节 tag 的私有 demo 格式，不是完整 EX16）共 **210 counted**，其中共享块原语 **77 counted**（含 16 项宽度表与 9 项 bias 表）、16 样本块编+解 **44 counted**、容器/整图 API **76 counted**。据此，`c99ref16`（无 CRC、无 u128、纯 ISO C99）建议分配：容器/API ~100、共享 SWAR/offset-binary 原语 ~80–100、块编解码（含 escape/sparse）~180–220、平面/宏组调度与零 RUN ~180–220、RGB/RGBA ~170–200，目标 **740–790 counted** 并保留 ≥10 行余量；最终必须以 `count_lines.py` 为准。

## 1 CRC/校验消融（Task C.1）

### 1.1 方法与变体

- 变体由 `make_crc_variants.py` 从只读 `exp15/ex15.h` 文本生成到 ignored `bin/qoi-next-research/build-exp16-port/inc/crc_*`，**只替换 CRC 实现/调用**，其余语法、压缩决策、行/块格式、tail 4 B 均不变（`crc_none` 尾写 0，解码检查尾为 0，保持 4 B 尾以隔离 CRC 成本）。
- 变体：`crc_orig`（未改动 EX15 原头，256 项运行时表）、`crc_none`（无 CRC）、`crc_serial`（本实验内核的 256 表串行）、`crc_slice4`、`crc_slice8`、`crc_swar`（4-lane 64-bit SWAR 32-bit 校验和）；后四者通过 `crc_kernels.h` 的实现接入（8×256 表运行时一次初始化，用于实验；**懒初始化非线程安全**，正式参考若启用需改 const 表或每调用表）。
- 正确性：`perf_driver` 25/25 项 `own_public_ok=1`（6 变体全部）；`tests_ex15.c` 对每个变体 **192 合成例 0 失败**（含 CRC/尾破坏拒绝、截断拒绝），见 `results/crc_variant_tests.txt`；`check_variants.py` 确认 25/25 项所有变体前缀逐字节相同、仅尾 4 B 不同，`crc_orig/serial/slice4/slice8` 尾等于 `zlib.crc32(prefix)`，`crc_none` 尾为 0，见 `results/crc_stream_equivalence.json`；`crc_tests.c` 对 known vector `123456789→cbf43926` 与 27 个长度对拍通过，见 `results/crc_detection.txt`。
- 证据：`results/variants.json`、`results/verify_crc.csv`、`results/verify_crc.log`、`results/crc_variant_tests.txt`、`results/crc_stream_equivalence.json`、`results/crc_detection.txt`。

### 1.2 内核微基准（CPU13，非最终）

命令：`bin/qoi-next-research/build-exp16-port/crc_micro bin/qoi-next-research/build-exp16-port/streams/streams.tsv 300`（`crc_micro.c`：对 25 条真实 EX15 码流逐条调用校验内核，循环至 300 ms，`perf_event_open` 同时取 instructions/cycles；CPU13 亲和；loadavg≈0.4）。

| 方案 | instr/压缩 B | cycles/压缩 B | instr/raw B | cycles/raw B | MB/s（压缩流） |
|---|---:|---:|---:|---:|---:|
| 串行 256 表 CRC32（`crc_serial`） | 8.000 | 8.308 | 2.486 | 2.582 | 476.6 |
| slicing-by-4 CRC32（`crc_slice4`） | 4.000 | 2.718 | 1.243 | 0.845 | 1,421.8 |
| slicing-by-8 CRC32（`crc_slice8`） | 3.375 | 1.828 | 1.049 | 0.568 | 2,176.1 |
| 4-lane SWAR 校验和（`swar4`） | 0.688 | 0.406 | 0.214 | 0.126 | 9,671.3 |

- 压缩率 = 29,708,818 / 95,595,682 = 0.310776；表中 per raw B = per 压缩 B × 压缩率。
- 三条 CRC 路径的 known vector/27 长度对拍一致；25 条流的 zlib CRC32 异或摘要 = `4f9ce2f1`，与微基准 `crc_serial/crc_slice4` 打印的 digest 一致（`results/crc_streams_check.json`、`results/crc_micro.log`）。
- 说明：微基准对整条流（含 4 B 尾）计算；实际编解码器 CRC 覆盖 n−4 字节，差 4 B/流，可忽略。

### 1.3 端到端 perf_driver 短筛选（CPU13，非最终）

命令：`python3 -B research/qoi-next/exp16_port/bench_crc.py crc 3 40 15`（`perf14/perf_driver.cpp` 原样编译，`--modes public --ops encode,decode --hw-counters --cpu 13 --samples 3 --target-ms 40 --warmup-ms 15 --seed 1605`，`i420_strat` 25 项；公共 API 计时含 malloc/free；计时前 `pgrep perf_driver` 为空、`bench.lock` 可用；loadavg 0.41→1.01；elapsed 15.06 s）。**这些计时只是短筛选，不是正式静默窗口/门槛证据。**

| label | op | MB/s | instr/B | cyc/B | Δinstr vs none | Δcyc vs none | Δcycles 占 orig cycles |
|---|---|---:|---:|---:|---:|---:|---:|
| crc_orig（EX15 原 CRC） | encode | 297.11 | 25.478 | 13.347 | 2.797 | 2.468 | 18.49% |
| crc_orig | decode | 460.68 | 14.859 | 8.972 | 2.486 | 2.251 | 25.09% |
| crc_none | encode | 368.85 | 22.681 | 10.879 | 0 | 0 | — |
| crc_none | decode | 593.92 | 12.373 | 6.721 | 0 | 0 | — |
| crc_serial（内核 256 表） | encode | 287.24 | 25.167 | 13.874 | 2.486 | 2.995 | 22.44% |
| crc_serial | decode | 458.55 | 14.859 | 9.055 | 2.486 | 2.334 | 26.02% |
| crc_slice4 | encode | 350.72 | 24.002 | 11.460 | 1.321 | 0.581 | 4.35% |
| crc_slice4 | decode | 578.88 | 13.616 | 7.098 | 1.243 | 0.378 | 4.21% |
| crc_slice8 | encode | 353.51 | 23.730 | 11.317 | 1.049 | 0.438 | 3.28% |
| crc_slice8 | decode | 596.73 | 13.422 | 6.770 | 1.049 | 0.049 | 0.55% |
| crc_swar | encode | 383.84 | 22.875 | 10.481 | 0.194 | −0.398 | −2.98% |
| crc_swar | decode | 626.18 | 12.567 | 6.419 | 0.194 | −0.301 | −3.36% |

关键读数：
- **指令数精确可复现**：每轮 instr/B 完全一致（3 轮相同）。`crc_serial` 端到端 Δinstr = 2.486/raw B = 8.000 instr/压缩 B × 0.310776，与内核算术完全吻合；`crc_slice4` = 4.000×0.310776 = 1.243；`crc_slice8` = 3.375×0.310776 = 1.049；`crc_swar` 端到端 0.194 vs 内核预期 0.214（差 0.02 instr/B，约 9%，见限制）。原 EX15 CRC 端到端编码 Δinstr 2.797 ≈ 9.0 instr/压缩 B，说明原实现每字节比内核多 1 条地址/加载开销（解码 Δinstr 2.486 = 8.0）。
- **串行 CRC 的 cycles 代价稳定显著**：`crc_orig` 3 轮解码 cycles/B 8.560/8.972/9.083，`crc_none` 6.844/6.689/6.721；`crc_orig` 相对 none 解码 +2.251 cyc/B（25.1%），编码 +2.468 cyc/B（18.5%）；吞吐 none/orig 解码 +28.9%（593.92/460.68）、编码 +24.1%（368.85/297.11）。**“约 20% 解码耗时”在本次短筛选上成立（cycles 口径 ~25%，instr 口径 ~16.7%）**。
- **快速校验 schemes 的端到端 cycles 被代码布局/对齐噪声掩盖**：`crc_slice8` 解码 Δcyc 仅 +0.049 cyc/B（内核预期 0.568），`crc_swar` 甚至 −0.301 cyc/B（应为 +0.126）；这是 3 轮、每轮 1 pass（~0.25 s）短筛选下不同 `.so` 代码对齐对解码循环的影响，**不能据此说 fast CRC 零成本**。指令差是确定性的；cycles 请用内核微基准（slice4 0.845、slice8 0.568、swar 0.126 cyc/raw B）或正式静默窗口复测。
- 编码端 CRC 在流末尾一次扫描，本身无并发重叠；解码端 CRC 在解析前对整段流扫描（EX15 `ex15_decode` 先校验再解析），故串行依赖链几乎完全暴露。
- 3 轮原始数据与 run_info 见 `results/raw_samples_crc.csv`、`results/run_info_crc.json`；完整派生见 `results/crc_ablation_summary.json`、`results/crc_summary.txt`。

### 1.4 SWAR 校验和检测能力（是否 CRC 等价）

- 实现（`crc_kernels.h::kc_swar_sum`）：四个 64-bit 累加器 `a,b,c,d`，每 32 B 迭代各吸收一个 8 B 小端字，再做跨 lane 的 rotate+XOR 混合；尾 8 B 字与尾字节并入；最后以 32-bit 乘/移位终结后取低 32 位。**输出 32 bit**（与 EX15 CRC 尾等长）；若用 64-bit 尾可提高随机碰撞界，但会 +4 B/流。
- **不是 CRC 等价**。CRC-32/IEEE 是 GF(2) 上的多项式除法： CRC 保证检测所有单比特错误、所有二进制位长 < 2^31−1 bits 下的双比特错误、所有 ≤32-bit 突发错误与所有奇数个比特错误（后者来自多项式含 x+1 因子）。SWAR 校验和混合了模 2^64 加法、旋转、XOR 与 64-bit 乘法，**没有上述最小距离/突发保证**；对随机错误其 32-bit 输出碰撞概率约 2^-32（与 CRC 随机错误量级相同，但无 CRC 的结构化保证）。
- 我们的经验检测测试（`results/crc_detection.txt`）：单比特错误（512 B 全 4096 位）、双比特错误（256 B 全部 2,096,128 对）、突发错误（1024 B 上长度 2..24 bits 共 188,140 例）、随机 2..8 比特错误（4096 B 20,000 例）——**四种方案（serial/slice4/slice8/swar4）miss 均为 0**。这只说明在测试规模内未发现碰撞，**不能**升级为 CRC 等价或安全保证；若要 CRC 契约，请用 slicing-by-4/8 的精确 CRC32。
- 代价：SWAR4 内核 0.406 cyc/压缩 B = 0.126 cyc/raw B（0.688 instr/压缩 B = 0.214 instr/raw B），端到端指令 +0.194 instr/raw B（解码 instr 的 ~1.6%），是“极低成本的完整性提示”，而非“CRC 级校验”。

### 1.5 建议：默认无 CRC，头 flag 可选（默认关）

- **公平口径**：上游 `third_party/qoi.h` 与 `third_party/qoy.h` 都**没有**校验和；EX15 的 4 B 尾 + 解码前串行整段 CRC 是在 EX15 每流字节已加 4 B 且解码额外付 ~25% cycles 的情况下与上游比较，天然吃亏。Task C 的目标是让 C99 参考在性能/压缩率上双超上游；默认 CRC 关闭可与上游同口径，并省 4 B/流（若直接去掉尾）与解码 ~25% cycles。
- **推荐结构**：头 `flags` 保留 1 bit 表示“尾部有 4 B CRC32”（默认 0、默认不写尾）；解码器仅在 bit=1 时读取并校验 CRC；bit=0 时依赖精确长度/字节消耗校验与规范 padding 检查（截断/尾随已在解析层拒绝；CRC 只多防 payload 位翻转）。这样默认路径零 CRC 指令、零表、零行数成本；需要校验的产品/场景显式开启。
- **若默认关且保留可选 CRC**：可直接复用 `c99ref15::qn_crc32`（32 项 nibble 只读表，18 counted 行 + `qn_rd32` 3 counted + ~3 行调用/尾）= 约 **24 counted**；它是精确 CRC32（已验证 1288 项 zlib 对拍），默认关时不影响性能。若连可选 CRC 都不要（默认无 CRC 参考），对 `c99ref15` 生成 CRC-free 副本实测 **800→773 counted（−27 / −29 physical）**（`results/ref15_nocrc_lines.json`）。若可选开启时也要求速度，工程实现可用 slicing-by-8（8×256 表 8 KB、本实验 1.049 instr/raw B / 内核 0.568 cyc/raw B）；但表占行数/rodata，且运行时生成有线程安全代价，建议留在工程优化层，不进 ≤800 行参考的默认路径。
- **若只需要概率性完整性提示且想极限省**：4-lane SWAR 32-bit 可作为可选 flag 下的次级选择（+0.194 instr/raw B 端到端、0.126 cyc/raw B 内核），但必须在规范/API 文档中明确 **不是 CRC、无突发/双比特保证**，不能用于需要 CRC 契约的互操作场景。
- **EX15 消融的口径**：本实验所有变体保留 4 B 尾（none 尾为 0、解码检查为零），故字节总量相同（29,708,818 B）；真实 EX16 默认无 CRC 时建议连 4 B 尾一起省略（每流 −4 B；25 项共 −100 B），本实验未把 4 B 字节差计入对比。

## 2 可移植性审查（Task C.2）

### 2.1 环境与 QEMU 事实

- WSL2 Arch Linux，x86-64；`gcc 16.2.1`、`aarch64-linux-gnu-gcc 16.2.0`、`g++ 16.2.1`；`/usr/bin/qemu-aarch64` 不在文件系统、`which qemu-aarch64 qemu-aarch64-static` 均失败；`pacman -Q qemu-user qemu-user-static` 返回 package not found；`sudo -n true` 需要密码（无法系统安装）。
- 但 `/proc/sys/fs/binfmt_misc/aarch64` 已存在（`flags: POCF`，`interpreter /usr/bin/qemu-aarch64`，`status enabled`）：内核持有解释器文件并转交执行 AArch64 ELF。用 4 秒 sleep 的静态 AArch64 程序验证：`/proc/<pid>/exe -> /usr/bin/qemu-aarch64`，复制该文件并 `--version` 得 **qemu-aarch64 version 10.2.3 (v10.2.3)**；`QEMU_CPU=cortex-a76` 生效，`QEMU_CPU=no-such-cpu` 被拒绝。记录：`results/qemu_version.txt`、`results/qemu_binfmt.txt`。
- **QEMU 仅用于功能正确性**，不等于 ARM 硬件性能；本报告不给出 QEMU 性能/代码生成质量结论。

### 2.2 严格 ISO C99 编译

命令与完整输出：`bash research/qoi-next/exp16_port/portability.sh`（日志 `results/portability.log`，关键摘要 `results/portability_key_disasm.txt`）。

| 代码 | 编译器/架构 | 命令要点 | 结果 |
|---|---|---|---|
| EX15 `ex15.h` | gcc 16.2.1 x86-64 | `-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -x c -c` | **FAIL**：6 处 `ISO C does not support '__int128' types`（`unsigned __int128` in ExBW/ExBR、`ex_bw_bits`×2、`ex_br_more`×2） |
| EX15 `ex15.h` | aarch64-linux-gnu-gcc 16.2.0 | 同上 | **FAIL**：同样 6 处 `__int128` pedantic 错误 |
| EX15 + `tests_ex15.c` | gcc 16.2.1 x86-64 | `-std=gnu99 -O2 -Wall -Wextra` | 通过；目标文件未定义符号仅 `free/malloc/memcmp/memcpy/memset/printf`（+栈保护） |
| EX15 + `tests_ex15.c` | aarch64-linux-gnu-gcc 16.2.0 | `-std=gnu99 -O2 -Wall -Wextra` | 通过；未定义符号仅 libc（`free/malloc/memcmp/memcpy/memset/printf`），**无 libgcc** |
| EX16 风格原型 `ex16_port_proto.h` + `proto_test.c` | gcc 16.2.1 x86-64 | `-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` | **PASS**，stderr 0 B |
| 同上 | aarch64-linux-gnu-gcc 16.2.0 | `-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -static` | **PASS**，stderr 0 B |

说明：
- EX15 的失败**只来自 `__int128`**；`__builtin_clz/ctz/ctzll` 在 GCC `-Wpedantic` 下不报警，但它们不是 ISO C99 标准（Bison 之外的编译器不保证存在）。EX15 还依赖 GCC 扩展；**EX16 原型已完全去掉 builtins 与 u128**。
- 原型对象未定义符号：x86-64 `__stack_chk_fail, fclose, fopen, fread, free, malloc, memcmp, memcpy, printf`；aarch64 `fclose, fopen, fread, free, malloc, memcmp, memcpy, printf`；**无 `__multi3/__udivti3/__clzdi2/__ctzdi2/__popcountdi2/__stack_chk_fail` 等 libgcc 辅助**。探针对象（仅热路径辅助）undefined 为**空**（两架构）。
- 未测试 Clang、MSVC、32 位、big-endian、C++;仅本机 GCC 16.2.x + aarch64-linux-gnu-gcc 16.2.0。

### 2.3 QEMU 上的实际回环运行

| 程序 | 运行方式 | 结果 | 证据 |
|---|---|---|---|
| EX15 `tests_ex15`（24 尺寸 × 8 图案 = 192 例，含 CRC/截断拒绝） | aarch64 静态 ELF，`QEMU_CPU=cortex-a76` 直接执行（binfmt） | `synthetic cases=192 failures=0`，exit 0 | `results/portability_runs/tests_ex15_a64.out` |
| EX15 `real_check`（`i420_strat` 最小 3 项：win02/win08/photo06） | 同上 | `real items=3 failures=0 stream_bytes=559879`，exit 0 | `results/portability_runs/real_check_a64.out` |
| EX16 风格原型 `proto_test`（20 尺寸 × 8 图案 + 2 真实 Y 平面，含截断拒绝） | x86-64 原生 & aarch64 QEMU | 两者均 `proto cases=160 real_probes=2 failures=0`，exit 0；真实平面 `photo06` 1024×768、`hphoto01` 1920×1200 PASS | `results/portability_runs/proto_test_x86.out`、`proto_test_a64.out` |
| 原型 ASan/UBSan（x86-64） | `-O1 -g -fsanitize=address,undefined`，`detect_leaks=1:halt_on_error=1` | exit 0，`failures=0`，stderr 0 B | `results/portability_runs/proto_test_asan.out`（`proto_test_asan.err` 为 0 B，位于 ignored build） |

说明：EX15 `real_check` 只跑了 3 项最小子集（QEMU 仅作正确性，且控制时间）；原型真实平面只测试了 Y 平面（原型是单平面 demo，不是完整 EX16）。

### 2.4 关键反汇编/指令审计（x86-64 与 aarch64）

完整反汇编摘要在 `results/portability_key_disasm.txt`，单函数文件在 ignored `bin/qoi-next-research/build-exp16-port/portability/disasm_*`。

| 检查项 | x86-64 实际代码生成 | aarch64 实际代码生成 | 结论 |
|---|---|---|---|
| `64-bit` 未对齐读（`proto_rd64(p+1)`，memcpy 实现） | `mov 0x1(%rdi),%rax`（单条、无 memcpy 调用） | `ldur x0, [x0, #1]`（单条、无调用） | 未对齐 64-bit 读写安全单指令，无 libcall；依赖 LE 内存布局 |
| `64-bit` 未对齐写（`proto_wr64(p+1, v)`） | `mov %rsi,0x1(%rdi)` | `stur x1, [x0, #1]` | 同上 |
| `w4[16]` 宽度查表 | `test $0xf0,%al; jne ...; lea table; movzbl (%rax,%rdx,1),%eax`（两分支各一次表查） | `tst x0,#0xf0; b.ne ...; adrp; ldrb`（两分支） | **16 项 nibble 表 + 高半字节条件**；不是“无条件单次查表”。表在 `.rodata`：`proto_bl4` 16 B `r`（local）、`proto_cbias` 9 B `r`，两架构均如此（`nm -S`/`readelf -s`）。若必须单次 lookup，可用 256 项表或 7 次比较链，行数/空间需另权衡 |
| offset-binary 解码（`proto_line8`，w≤5 乘法前缀和） | `movabs $0x0101...; imul %rax,%rsi`；`movabs $0x807060504030201; shl; imul`；SWAR `bsub8/badd` 移位/与/异或；无 `call` | `mov x3,#0x0101...; mul x1,x1,x3`；`movk` 常量、`lsl`、`eor/and/add`；无 `bl` | w≤5 单次乘法前缀和成立（无跨字节进位）；w>5 用 `badd` 前缀和链；两架构均内联、无 libgcc |
| `pack8/unpack8`、`put16/get16` | 移位/掩码/单条 64-bit load/store；call/bl 计数均为 0 | 移位/掩码/`ldur`/`ldr`；call/bl 计数均为 0 | 字节对齐载荷无跨块位流；需要 **+8 B 缓冲余量**（见 §2.5） |
| 块热路径 `proto_enc_block` / `proto_dec_block` | call 计数 0；以 `mov/lea/shl/imul` 等为主 | `bl` 计数 0；以 `ldr/ldur/lsl/mul/eor` 等为主 | 块内部无函数调用/libgcc；`proto_decode` 仅调用 libc `malloc/memcpy/free`（aarch64 符号可见；x86-64 为本地 thunk） |
| EX15 目标文件 | 仅 libc + `__stack_chk_fail` | 仅 libc | gnu99 的 u128 位流在该两 64-bit 架构未引入 libgcc；但**仍非 ISO C99**（见 §2.2） |

其它发现：
- `proto_decode`/`proto_enc_block` 在 -O2 下各自展开到 374/238（x86/a64）条与 247/163 条指令量级，原型未针对可变 `w` 做特化/表驱动，**不作为 EX16 热路径性能结论**；仅证明这些结构可编译为无调用、无 libgcc 的标量代码。
- `proto_width_d` 的 `proto_bl4` 表访问在 x86-64 是 RIP 相对 `lea`+`movzbl`，aarch64 是 `adrp`+`ldrb`；`.rodata` 只读、无运行时可写表。
- 原型用 `memcpy` 做 64-bit LE 读写，依赖 **little-endian**；x86-64 与 aarch64 LE 均验证。big-endian aarch64（或其它 BE 目标）会读错字节序，若要支持需在 rd64/wr64 增加字节交换（未测试）。

### 2.5 可移植实现注意点（给 c99ref16）

1. **字节对齐载荷的尾部安全**：`put16` 对 w≤4 会写 8 B（实际载荷 2w ≤8），w=5..7 用两次 8 B 写（第二次可越过逻辑载荷最多 8−w 字节）；解码 `get16` 对 w≤4 读 8 B、w=5..7 读 `s` 与 `s+w` 的 8 B（最多越过载荷 8−w 字节）。因此编码缓冲区末尾留 ≥8 B slack，解码必须对 body 做带 padding 的拷贝（原型 `pad = malloc(body+16)`、复制后清 16 B）或对最后块走安全路径；**否则最后块越界读**。本实验原型的解码在 padding 后做 `pad+body` 校验并检查精确消耗/保留 tag 位/宽度/长度，未做全面 fuzz。
2. **Offset-Binary 偏置与 w≤5 前缀和**：`u_i = (d_i ^ 0x80) − (128 − 2^(w−1))`；解码 `d_i = (u_i + (128 − 2^(w−1))) ^ 0x80`（逐字节，和为 mod 256）。w≤5 时 `u_i≤31`，8 字节前缀和 ≤248 不溢出，可用 `u * 0x0101010101010101`；随后减去 `B·(1..8)` 的逐字节偏置必须用 SWAR 字节减/加（不能用普通 64-bit 加，否则跨字节进位）。w=5 时偏置字节会出现 128（0x80），标准 5-op `bsub8` 已覆盖（原型在 160 合成 + 2 真实平面中验证 w=1..8）。w>5 用 `badd` 前缀和链，避免溢出。
3. **宽度判定**：`mag = d ^ ((d & 0x80…80)>>7)*0xFF`，取 8 字节 OR 再折为 8-bit；我们的 `proto_width_d` 用 16 项 nibble 表 + 高半字节条件（两处表访问），不是单次查表；若要“无条件单查表”，需要 128/256 项宽度表或 7 次比较链。
4. **原生类型/位运算**：避免 `unsigned __int128`；所有偏移/掩码用 `uint64_t`/`uint32_t`，左移位数上限检查（`w=8` 时 `1<<(4w)`、`1<<(8w)` 等均在 64-bit 范围，但 `w=0` 不可进入 pack/unpack；原型 tag 校验拒绝 w>8 与保留位）。不使用 `__builtin_clz/ctz`（EX15 用了它们；原型改用表/折半循环）。
5. **线程安全与静态表**：原型表均为 `static const`（.rodata）；本实验 CRC 切片表是运行时懒初始化（`static uint32_t`，非线程安全，仅供消融）；正式参考若要可选 CRC，建议用只读 const 表或文档明确初始化/线程约束。

## 3 代码行数/预算（Task C.3）

计数规则：`c99ref15/count_lines.py` 的 `strip_comments` + 非空非注释物理行；完整输出 `results/lines.txt`、`results/line_budget.json`。

### 3.1 实测计数与节省

| 项目 | counted | physical | 说明 |
|---|---:|---:|---|
| `exp15/ex15.h` | **707** | 733 | 基线（wc -l 为 732，无末尾换行差异） |
| 生成 `crc_none/ex15.h` | **687** | 714 | **−20 counted / −19 physical** = 纯 CRC 行数成本（`ex_crc256`+`ex_init_tables` 13 counted、`ex_crc32` 5 counted、2 处 `ex_init_tables()` 调用 → 精确 20；encode/decode 的 CRC 赋值/校验行被替换为等行数代码） |
| `c99ref15/qoi_next.h` | **800** | 850 | 800 预算，余 0；`qn_crc32` 18 counted、`qn_rd32` 3 counted（仅 CRC 尾使用）、`qn_wr32` 3 counted（仅 CRC 尾使用）、尾写入/校验/长度调整 3 行 → **CRC-free 副本 773 counted / 821 physical（−27 counted / −29 physical）**，见 `results/ref15_nocrc_lines.json` |
| EX15 u128 位流相关 | **102** | — | `ExBW`/`ExBR` 结构体 2 行 + `ex_bw_bits` 18 + `ex_bw_wide` 5 + `ex_bw_finish` 10 + `ex_br_more` 16 + `ex_br_bits` 14 + `ex_bw_pack` 17 + `ex_br_unpack` 20 |
| 原型替换（rd/wr64 + put16/get16） | **21** | — | `proto_rd64` 1 + `proto_wr64` 1 + `proto_put16` 8 + `proto_get16` 11；pack8/unpack8（18 counted）原 EX15 已有，保留 |
| u128 剥离净节省 | **约 81** | — | 102 − 21；不含 `ex_put_byte` 等仍可能保留的辅助 |
| EX15 ZigZag 相关（参考） | 28 | — | `ex_zz[256]` 18 + `ex_zz8` 3 + `ex_unzz64` 3 + `ex_fold_or` 4；offset-binary 版的 `cbias` 表 1 + `mag/bias/unbias` 9 + `width_d` 8 = 18，约 −10 counted（未计入上面 81） |
| EX16 风格原型 `ex16_port_proto.h` | **210** | 222 | 单平面私有 demo：固定宽度+零块、1 字节 tag、无 escape/sparse/长 RUN/RGB/多平面；**不是完整 EX16 参考** |
| ├ 共享块原语（含 2 个表） | **77** | — | 16 个 helper 函数 75 counted + `proto_bl4`/`proto_cbias` 2 行；最核心可复用部分 |
| ├ 16 样本块编+解 | **44** | — | `proto_enc_block` 18 + `proto_dec_block` 26 |
| └ 容器+整图 API（单平面） | **76** | — | `proto_encode` 32 + `proto_decode` 44 |

注：`ex_bw_wide` 在 EX15 中未被调用（5 counted 行）；`ex_init_tables` 的函数计数 29 counted 包含了紧随其后的 `ex_zz` 表行（函数边界按方法划分），本文 CRC 节省 20 counted 是由整文件计数差精确测得（707→687），不受该归属影响。

### 3.2 给 c99ref16 的预算建议（实测锚点，非承诺）

- `c99ref15` 已 800/800；仅去掉 CRC 就释放 **27 counted**（800→773，实测）。若 c99ref16 采用 EX16 无 u128 字节对齐块，按 EX15 位流 102 counted → 原型 21 counted 的实测替换，**位流部分可净省约 81 counted**；加上去掉 CRC 的 27，合计约 **108 counted** 的结构性头部空间（相对 EX15 式位流+CRC+ZigZag 基线，不含新增宏组/模式/RGB 代码）。
- 实测组件锚点：共享原语 **77 counted**（含 16 项宽度表 8B 与 bias 表）；16 样本块编+解 **44 counted**（仅零块+固定宽度、byte tag）；容器+单平面 API **76 counted**。
- 建议分配（目标 740–790，留 ≥10 行余量；最终以 `count_lines.py` 硬计数）：
  - 容器/头/长度与边界校验/公共 API 与单次 malloc：~90–110；
  - 共享 SWAR / Offset-Binary / pack-unpack / 字节对齐 put-get / 9 项 bias 表：~80–100（原型实测 77）；
  - 16 样本块编解码（含固定宽度、稀疏/escape、模式估选）：~180–220（原型固定宽度+零块 44，额外模式约占 130–170）；
  - 平面/宏组几何、跨行 RUN、NV12 适配：~180–220；
  - RGB24/RGBA32 颜色变换、局部调色板/可选回退：~170–200。
- 建议默认**无 CRC**（去掉现有全部 CRC 路径省 27 counted，见上；默认关+保留可选 CRC 时该可选实现仍占约 24 counted；另省 1 KB 表/懒初始化 + 25% 解码 cycles）；可选 CRC 用头 flag 默认关，复用 `c99ref15::qn_crc32` 的 32 项 nibble 只读表即可（精确 CRC32，18 counted + rd32 3 + 调用 3）。不要为省行数把 CRC 表写成运行时 8×256 可写静态表（线程安全与初始化成本问题）；若需要 slicing-by-8 的速度，放到工程优化层。
- 避免 `unsigned __int128` 与 GCC builtins 才能通过严格 ISO C99 `-Wpedantic -Werror`；EX15 的 6 个 u128 错误已实证。
- 注意：上述原型 210 counted **不包括**宏组 tag 打包、跨行 RUN、稀疏/escape、Alpha、RGB/RGBA、多布局；预算分配是按其组件实测外推，Task A/B/D 的最终实现必须重新用 `count_lines.py` 实测；若预算超支，优先按 §3.1 的实测项砍：CRC（默认关闭可省 27 counted）、宽度表形态、escape 档数、调色板回退。

## 4 交付物与证据文件

源码/脚本（`research/qoi-next/exp16_port/`）：
- [REPORT.md](REPORT.md)（本报告）；`count_lines.py`（通用计数）；`line_budget.py`；`make_crc_variants.py`（从只读 `exp15/ex15.h` 生成 CRC 变体）；`crc_kernels.h`（serial/slice4/slice8/SWAR4 内核，可复用）；`crc_tests.c`（正确性+检测）；`crc_micro.c`（内核微基准）；`dump_streams.py`；`bench_crc.py`；`analyze_crc.py`；`check_variants.py`；`build.sh`；`portability.sh`；`proto_probe.c`。
- `ex16_port_proto.h`（纯 ISO C99 原型，210 counted，含可复用偏移/宽度/前缀和/字节对齐读写片段）；`proto_test.c`（原型测试）。

结果/证据（`research/qoi-next/exp16_port/results/`）：
- CRC：`variants.json`、`crc_micro.log`、`crc_micro` 原始输出、`bench_crc.log`、`timing_crc.json`、`crc_ablation_summary.json`、`crc_summary.txt`、`crc_detection.txt`、`crc_variant_tests.txt`、`crc_stream_equivalence.json`、`crc_streams_check.json`、`verify_crc.csv`、`verify_crc.log`、`sizes_crc.csv`、`raw_samples_crc.csv`、`run_info_crc.json`、`dump_streams.log`、`verify_crc.csv`（25×6 行）。
- 可移植性：`portability.log`、`portability_key_disasm.txt`、`qemu_version.txt`、`qemu_binfmt.txt`、`portability_runs/`（`proto_test_x86.out`、`proto_test_a64.out`、`proto_test_asan.out`、`tests_ex15_a64.out`、`real_check_a64.out`、未定义符号/编译日志）。
- 行数：`lines.txt`、`lines_variants.txt`、`line_budget.json`、`line_budget.txt`。
- 构建产物/流/反汇编单文件：ignored `bin/qoi-next-research/build-exp16-port/`（`driver`、`crc_*.so`、`crc_micro`、`crc_tests`、`streams/`、`portability/`、`inc/crc_*`、`logs/`）。

复现命令（worktree 根目录 WSL；不修改其他目录）：
```sh
bash research/qoi-next/exp16_port/build.sh
python3 -B research/qoi-next/exp16_port/dump_streams.py
./bin/qoi-next-research/build-exp16-port/crc_tests
./bin/qoi-next-research/build-exp16-port/crc_micro bin/qoi-next-research/build-exp16-port/streams/streams.tsv 300
python3 -B research/qoi-next/exp16_port/bench_crc.py crc 3 40 15
python3 -B research/qoi-next/exp16_port/analyze_crc.py
python3 -B research/qoi-next/exp16_port/check_variants.py
python3 -B research/qoi-next/exp16_port/line_budget.py
bash research/qoi-next/exp16_port/portability.sh
```

## 5 限制与风险

- **计时非最终**：全部 perf_driver 数据为 CPU13 短筛选（3 rounds、target 40 ms、warmup 15 ms、`--modes public`、seed 1605、loadavg 0.41→1.01、无其他 perf_driver；与其它 agent 的活动可能并存，loadavg 仅参考）；无 CI/独占窗口，不得作为 gate16 最终门槛。fast CRC 的端到端 cycles 受 `.so` 代码布局/对齐影响（slice8/swar 出现与内核预期相反的小幅差值）；以指令数（确定）与内核 cycles 为主，正式验收需 lead 的静默窗口复测。
- **数据范围**：仅 `perf14/i420_strat` 25 项（raw 95,595,682 B，EX15 码流 29,708,818 B，压缩率 0.310776）；不是全量 320 项/其它布局。CRC 的每 raw B 成本随压缩率线性缩放（本数据 0.31）；若 EX16 码流更小/更大，per raw B CRC 成本相应变化，但 per 压缩 B 内核数字不变。
- **SWAR4 检测**：仅做了有限错误模型测试（全部 0 miss 不代表安全/保证）；无 CRC 等价性、无形式证明、无密码学强度；不应作为 CRC 契约。
- **可移植性范围**：仅 GCC x86-64/aarch64 little-endian + QEMU 10.2.3 功能运行；未测 Clang、MSVC、32 位、big-endian、其他 ARM 核/硬件；未运行 NEON/SIMD 优化或 SIMD 一致性；QEMU 结果不用于性能。`aarch64-linux-gnu-gcc` 可由用户授权安装 QEMU 但本环境 `sudo` 需密码、`pacman` 无 qemu-user 包，故使用 WSL binfmt 既有 QEMU。
- **原型边界与安全**：`ex16_port_proto.h` 是单平面私有一字节 tag demo，未覆盖 EX16 宏组、escape/sparse、跨行零 RUN、Alpha、RGB/RGBA、NV12/多布局；仅合成+两个真实 Y 平面+截断/保留 tag/长度检查，未做完整负向 fuzz、随机损坏、恶意尺寸/分配失败注入；ASan/UBSan 只跑 x86-64；64-bit 载荷需要 buffer slack 的约束在原型中靠 padding 实现，正式参考必须显式校验（否则最后块越界）。原型未做性能目标/吞吐测量。
- **归因**：端到端循环差 = CRC 成本 + 插件代码布局/内联差异；`crc_serial` 与原 `crc_orig` 的 0.31 instr/B 编码差异说明生成/编译器地址方式影响真实成本（原 9.0 vs 内核 8.0 instr/压缩 B）；不要把微基准绝对 cycles 当作最终吞吐。
- **行数**：预算建议是按原型组件实测的估计，不是对 c99ref16 最终实现的保证；最终必须由 `count_lines.py` 硬计数并对全部 8 布局回归；本报告未触碰正式 c99ref16（未创建）。
- **未完成（不在本任务范围）**：Task A/B 的 EX16 YUV/RGB 原型与逐流字节数据、Task D 的参考实现/两页规范、正式 gate16 静默验收与独立 verify16，由对应任务负责；本任务只交付 CRC 消融、可移植性与行数预算证据。

## 6 任务状态

- 共享任务板：`task-92`（exp-port），claim 后完成；本报告落盘后 complete。
- 范围合规：仅写 `research/qoi-next/exp16_port/` 与 ignored `bin/qoi-next-research/build-exp16-port/`；未改其它目录，未 stage/commit。
- 最终结论：**完成**（REPORT.md、CRC 消融/检测/等价性实测、aarch64 严格 C99 结果、QEMU 实际回环、反汇编/符号审计、行数预算与可复用片段均已落盘；限制见 §5）。