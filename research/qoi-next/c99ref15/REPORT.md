# c99ref15 REPORT：800 计行只读 CRC 参考候选（对 c99ref14 线格式逐字节一致）

- 任务：第十五轮参考工作流 `ref15`；工作树 `feat-qoi-next`，基线 HEAD `15b9eee`；日期 2026-12-29（Asia/Shanghai）。
- 写入范围：新增 `research/qoi-next/c99ref15/`；对 `research/qoi-next/c99ref14/` 的明确勘误（`tests/negative14.c`、`results/negative14_sanitizer*.txt`、`REPORT.md`）；ignored `bin/qoi-next-research/build-ref15/`。未改 `qnc2-spec14/`、已 staged 的 `bench-rounds/`、`c99ref12/`、`copy799/` 等；未 `git add`/`commit`/`stage`。
- 口径：所有数字均为本环境实际运行/读取结果；本目录 **不做性能计时/吞吐对比**（仅 CRC 正确性对 zlib），不把 CRC 表改动写成速度结论。`c99ref15` 是**参考候选**；工程优化实现（如 256 项只读表/批处理位流）与正式参考实现分开列报，不在本目录。

## 0. 结论与替代关系

**通过。** `research/qoi-next/c99ref15/qoi_next.h` 是 800 计行预算内的**只读 CRC 参考候选**：它以 `c99ref14/qoi_next.h`（799 counted / 848 physical，SHA `fb08f733…917f`）为来源，应用 `bin/qoi-next-research/review-ablation14/split.patch` 生成，结果与 `bin/qoi-next-research/review-ablation14/split/qoi_next.h` 逐字节相同（SHA `18cbf01b…c295`），**800 counted / 850 physical**（预算 800，余 0）。改动只有 `qn_crc32` 的 32 项编译期 `static const` 只读表、移除 `qn_raw`、ULEB/固定头/CRC 尾改走 `qn_put`/`qn_grow` 并预留空间；解码器与语法、操作码、flags、编码选择均未改动。线格式与 [`qnc2-spec14`](../qnc2-spec14/QNC2-spec.md) 及 `c99ref14` 相同。

- **`c99ref15` 为新的只读 CRC 参考候选**；**`c99ref14` 保留为历史 799 计行参考，已被 c99ref15 替代**（同一线格式，c99ref14 的既有回归结论继续有效）。
- **只读表**：`static const uint32_t t[32]` 位于 `qn_crc32` 内，编译期初始化；ELF 符号 `t.0` 为 128 B，位于 `.rodata`（section 13，flags `A` 无 `W`），`nm` 类型 `r`；头文件内所有 static 存储均为 `const`，没有可写静态表、没有首次调用标志或共享懒初始化，也不写入该表；`-Wcast-qual -Werror` 编译通过。因此参考头引入的 CRC 路径不存在共享写入（头文件实现下每个翻译单元各有一份私有只读表）。
- **c99ref14 勘误已完成**：`tests/negative14.c` 的 `bp()` 增加 `i < 32 &&` 保护（原提交 33,068 B SHA `f1c9b1b2…b94c` → 33,078 B SHA `62de4b98…5705c`；`qoi_next.h` 未改），原始 `exit=1` 失败日志原样保留为 `c99ref14/results/negative14_sanitizer_initial_exit1.txt`（137 B，SHA `aa107c94…a4cc`）。以原 ASan/UBSan 参数 fresh 重跑 `QN_SKIP_REAL=1 bash research/qoi-next/c99ref14/run_all.sh`（rc=0），geom13 10,592/0、negative14 4,498/0、failalloc 346/0 三份日志均实际 `exit=0`、无 sanitizer/泄漏报告；`c99ref14/REPORT.md` 已把“三套均 exit=0”的旧表述改为如实勘误（原因、修复、证据、哈希）。详见 §4。

## 1. 候选来源、计行与差异审计

| 项目 | 实际值 |
|---|---|
| 候选文件 | [qoi_next.h](qoi_next.h)，36,260 B |
| SHA-256 | `18cbf01be6021396558c3ecb756147f65ef03cca50276882e0f1b57c9dbbc295` |
| 计行 | **800 counted / 850 physical**（预算 800，余 0）；模块 api/bit+crc/RGB+RGBA/planar/container = **35/66/274/305/120**；`qnref.c` 不计 |
| 来源 | `research/qoi-next/c99ref14/qoi_next.h`（35,892 B，SHA `fb08f73331a53f7501de76fbb7b6da90c7cc20dab1a40450253e7e896ba7917f`，799/848） |
| 补丁 | `bin/qoi-next-research/review-ablation14/split.patch`（3,321 B，SHA `b94e63d7f0bf6d322abeeaadac4cc3c618b04934be3a44422fd2926c971af0a9`） |
| 生成验证 | `patch -p1 --batch` 应用到 c99ref14 头副本得到候选；`patch_apply_verified=true`，与 review-ablation14/split 头 `cmp` 逐字节相同 |
| 差异补丁 | [results/diff_c99ref14_to_c99ref15.patch](results/diff_c99ref14_to_c99ref15.patch)（3,321 B，SHA `d196b0ba295d19122440aa2cf25c9481a64e4391f5f2d14abf2c9a1492e3a943`） |
| 来源/补丁/候选哈希 | 见 [PROVENANCE.json](PROVENANCE.json)（SHA `50ad416863fb8506207ebf470f8257489ec15ebac4e3632920a02036b15cc646`） |

差异审阅（`results/diff_c99ref14_to_c99ref15.patch`）：仅两处语义改动——(1) `qn_crc32` 由逐位循环改为 32 项半字节只读表（`c = (c >> 8) ^ t[b & 15] ^ t[16 + (b >> 4)]`）；(2) 写入器简化：删除 `qn_raw`，`qn_leb_put` 改走 `qn_put`，编码入口以 `qn_grow` 预留 5 B 固定头、结束后预留 4 B CRC 尾并直接写入；失败路径仍不产出半成品输出（`bad` 释放）。**解码函数、码字/语法、`qn_fmts` flags 表、操作码集合均未出现在 diff 中。**

## 2. 验证结果（实际运行）

| 检查 | 实际结果 | 证据 |
|---|---|---|
| 严格 C99 零警告 | `gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror`：候选 CLI、geom13、negative14、failalloc、flagcli、c99ref14 对照全部 rc=0，stderr 0 B；另 `-Wcast-qual` 构建 rc=0 | [results/compile_qnref15.txt](results/compile_qnref15.txt)、[compile_geom13_reuse.txt](results/compile_geom13_reuse.txt)、[compile_negative14.txt](results/compile_negative14.txt)、[compile_failalloc.txt](results/compile_failalloc.txt)、[compile_const_qual.txt](results/compile_const_qual.txt) |
| 八布局合成 | geom13 复用 **10,592 checks / 0 failures**（O2 与 ASan/UBSan 均 exit=0） | [geom13_reuse_stdout.txt](results/geom13_reuse_stdout.txt)、[geom13_reuse_sanitizer.txt](results/geom13_reuse_sanitizer.txt) |
| 负向/策略/API | negative14 **4,498 / 0**（O2 与 ASan/UBSan 均 exit=0；使用修正后的测试副本 SHA `62de4b98…`） | [negative14_stdout.txt](results/negative14_stdout.txt)、[negative14_sanitizer.txt](results/negative14_sanitizer.txt) |
| 分配失败注入 | failalloc **346 / 0**（O2 与 ASan/UBSan 均 exit=0） | [failalloc_stdout.txt](results/failalloc_stdout.txt)、[failalloc_sanitizer.txt](results/failalloc_sanitizer.txt) |
| CRC 对 zlib | **1,288 / 1,288** 一致（`b"123456789"`、1 MiB 随机块前缀 0..1024 与 4095/4096/4097/65535/65536/1048576、单字节值 0..255） | [streams_summary.json](results/streams_summary.json)、[streams_stdout.txt](results/streams_stdout.txt) |
| 固定 29 项（bench manifests） | 与 c99ref14 编码 **29/29 逐字节相同**（RGB7+RGBA7+I420 8+YUVA7；总 10,132,194 B）；两版本解码回环通过 | 同上；明细 ignored `build-ref15/streams/fixed29.csv` |
| YUVA119 | 与 c99ref14 编码 **119/119 逐字节相同**；记录 SHA/bytes **119/119** 匹配；总 21,851,087 B；回环通过 | 同上；明细 ignored `build-ref15/streams/yuva119.csv` |
| 旧四 646 实际流 | **646/646** 与 c99ref14 **逐字节相同**并按项解码通过：RGB59（373,122,995 B；旧 QNRG 元数据 59/59、迁移 QNC2 与候选相等 59/59）、RGBA148（40,251,951 B；记录 SHA/bytes 148/148）、I420 306+video14（600,714,542 + 18,207,565 B）、YUVA119（21,851,087 B；记录 SHA/bytes 119/119）；合计 1,054,148,140 B | [real_compare_summary.json](results/real_compare_summary.json)、[real_compare_stdout.txt](results/real_compare_stdout.txt)；明细 ignored `build-ref15/real_compare/real_compare.csv`（646 行） |
| flags | 与 c99ref14 的 256 值扫描输出逐字节相同：恰好接受 8 个 `00/01/15/24/41/55/81/95` | [flags14_vs_15.txt](results/flags14_vs_15.txt)、[flags14.txt](results/flags14.txt)、[flags15.txt](results/flags15.txt) |
| 规范独立解码交叉 | 用 c99ref15 的 qnref 编码、qnc2-spec14 独立 Python 解码器：**896/896** 随机/结构化用例、**12/12** 定向行用例、**15/15** examples；总计 908/908，errors=[]；运行后 examples.json 与原文件一致 | [spec_crosscheck15.txt](results/spec_crosscheck15.txt)；ignored `build-ref15/spec_crosscheck/crosscheck_results.json` |
| 只读表审计 | `t.0` 128 B 位于 `.rodata`；所有 static 存储均 const；无写入/懒初始化；`nm` 类型 `r`；`-Wcast-qual` 零警告 | [readonly_table_audit.txt](results/readonly_table_audit.txt) |

未跑/限制：
- 本目录**没有任何性能计时、吞吐、指令数或内存访问测量**；只判断 CRC 与线格式正确性。32 项参考表与工程 256 项表的快慢比较不属于本轮结论；split 的筛选计时见 review-ablation14 只读记录，未作为最终验收。
- 没有对派生新四布局 646 条流做 c99ref15 vs c99ref14 的逐字节复跑；新四布局覆盖来自八布局合成 10,592、规范交叉 896（8 格式各 112 编码/独立解码）与既有 c99ref14 结论。旧四布局 646 条为本次全量实际流对比。
- sanitizer 只覆盖三套 C 合成/负向/分配测试，未对 646 条实流或 CLI 全量跑。
- 未验证/未改动 Alpha 载荷设计（仍未产品冻结）；未新增操作码、flags、语法；未改 `qnc2-spec14`、未改 staged `bench-rounds`、未做 LZ4/SIMD/CUDA。
- c99ref15/qoi_next.h 预算余 0；后续任何正式增行需先裁剪。

## 3. 规范线格式与 flags 不变依据

- 差异补丁不含任何解码函数、码字/语法、flags 表或 profile 几何改动；`qn_fmts`、`qn_old_magic` 原样保留。
- 头 flags 扫描对 c99ref14 / c99ref15 完全相同（见上表）。
- 独立规范解码器用 `QN_REF14_BIN=bin/qoi-next-research/build-ref15/qnref15` 交叉 908 项全部通过（编码字节由 `check_examples.decode` 独立解码并与原始 raw 逐字节比较；15 个规范示例流也由 c99ref15 编码器逐字节重建）。
- 固定 29 项、YUVA119、旧四 646 项与 c99ref14 逐字节相同，进一步约束容器头/ULEB/CRC 尾/补零与 payload 均未改变。

## 4. c99ref14 勘误（ref15 复核）

- **初始失败证据**：`bin/qoi-next-research/review-rate14/negative14.patch` 所指的测试越界移位经复现属实。原 `research/qoi-next/c99ref14/results/negative14_sanitizer.txt` 内容为：
  `research/qoi-next/c99ref14/tests/negative14.c:63:47: runtime error: shift exponent 32 is too large for 32-bit type 'unsigned int'` + `exit=1`。
  原因：测试辅助 `bp(BW *w, uint32_t v, int n)` 在 `n>32` 时（`copyup_policy` 等构造位流需要写 256/64 个零位）执行 `v >> i`，`i>=32` 是 32 位无符号移位的未定义行为；`UBSAN_OPTIONS=halt_on_error=1` 使进程非零终止，`run_all.sh` 随即以非零退出停止。
- **保留证据**：原失败日志已原样保存为 `c99ref14/results/negative14_sanitizer_initial_exit1.txt`（137 B，SHA `aa107c94bd9b983ecd08934ae7a5c93b02b064fb4954c1f7adeea483a175a4cc`），未覆盖/未删除。
- **修复**：仅在 `c99ref14/tests/negative14.c` 第 63 行条件前加 `i < 32 &&`（超出 32 位部分仍逐位推进位置并写入零初始化缓冲区，测试长度不变），与 review-rate14 patch 等价；`c99ref14/qoi_next.h` 未改（仍 SHA `fb08f733…`，799 counted / 848 physical）；`PROVENANCE.json` 未变（SHA `17eecfd1…43f`）。
- **fresh 复跑**：`QN_SKIP_REAL=1 bash research/qoi-next/c99ref14/run_all.sh`，rc=0（stdout 存 ignored `build-ref15/ref14_run_all_skipreal.log`）。原 ASan/UBSan 参数 `-std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Wshadow -Werror`、`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1`：geom13 10,592/0（39 B，SHA `30333f55…334f`）、negative14 4,498/0（481 B，SHA `26cb0b7a…25cd`）、failalloc 346/0（37 B，SHA `7be7e9c8…5bf`），三份日志均 `exit=0`，无 sanitizer/泄漏报告；O2 日志同步刷新为 exit=0。
- **run_all.sh 不掩盖失败**：`set -euo pipefail`；`compile_step` 把 rc 写入 `results/compile_*.txt` 后非零即 `exit 1`；测试块把 `exit=$rc` 追加到输出后非零即 `exit 1`；`run_san` 记录 `exit=$rc` 后非零即 `exit 1`；真实套件用 `|| true` 收集后由 `--merge` 汇总并在缺套件/失败时返回非零。初始 `exit=1` 日志本身证明失败时不会写成全绿。原 REPORT 中“三套均 exit=0”的表述已更正为“修复测试后 fresh 复跑 exit=0；初始负向 sanitizer 曾 exit=1（原始日志保留）”，并在 §0、§1 表、§4.4、§8 哈希表同步。
- c99ref14 REPORT 已注明 c99ref15 的来源/替代关系；本次未重跑 c99ref14 的旧实流/派生实流（`QN_SKIP_REAL=1`），其记录仍为上一段全量结果，候选头与 PROVENANCE 未变。

## 5. 复跑

在 worktree 根目录的 WSL 环境运行（只写 ignored `bin/qoi-next-research/build-ref15` 与 c99ref15 小日志）：

```sh
# 完整：严格 C99 编译、计行、provenance、三套 C 测试 O2+ASan/UBSan、flags 交叉、CRC 1288、固定29、YUVA119、旧四 646 逐字节对比
bash research/qoi-next/c99ref15/run_all.sh
# 仅核心（跳过 646 实流对比）：
QN_SKIP_REAL=1 bash research/qoi-next/c99ref15/run_all.sh
# c99ref14 勘误后的 fresh 复跑（写 c99ref14/results；先在 git 中保留 initial_exit1 证据）：
QN_SKIP_REAL=1 bash research/qoi-next/c99ref14/run_all.sh
```

规范交叉（不改 `qnc2-spec14`：把 `check_examples.py`、`crosscheck_ref.py`、`examples.json` 复制到 ignored 目录后运行，输出只落在该 ignored 目录）：

```sh
d=bin/qoi-next-research/build-ref15/spec_crosscheck
mkdir -p "$d"
cp research/qoi-next/qnc2-spec14/check_examples.py research/qoi-next/qnc2-spec14/crosscheck_ref.py research/qoi-next/qnc2-spec14/examples.json "$d/"
QN_REF14_BIN="$PWD/bin/qoi-next-research/build-ref15/qnref15" python3 -B "$d/crosscheck_ref.py"
```

## 6. 关键交付文件 SHA-256

| 文件 | 字节 | SHA-256 |
|---|---:|---|
| [qoi_next.h](qoi_next.h) | 36,260 | `18cbf01be6021396558c3ecb756147f65ef03cca50276882e0f1b57c9dbbc295` |
| [qnref.c](qnref.c) | 6,267 | `10c59d2a4016cd0932c78e160def6a1f56815824d7dc5b269fa7553adda3a4e3` |
| [count_lines.py](count_lines.py) | 4,435 | `3b566213ca847c7103fe2836590c809a2f611bcee22dcde0954f29dcf39732bd` |
| [run_all.sh](run_all.sh) | 4,380 | `a18e3a830f1d6080eceab4fce4a501f0cce0a0331e7a1b7431b4e07172cdd5f2` |
| [tests/geom13_reuse.c](tests/geom13_reuse.c) | 11,647 | `0e671a48992338ea5d0742a6073b0fb491584589698922d4c557d0378b009fe2` |
| [tests/negative14.c](tests/negative14.c) | 33,078 | `62de4b98d5403eafb72a7c2e65ee1c5dd50c302a6f0544deb732c9ee7905705c` |
| [tests/failalloc.c](tests/failalloc.c) | 7,041 | `f4a7304ed570170d1a8e04890b99a88dcd7faca5cb23d20b3f99ccad1af5bdfe` |
| [tests/test_streams.py](tests/test_streams.py) | 6,897 | `0c72a40898b4d9c5b1d1fd2dd7546e8c71225559004ac7f973ee21f7786e36f9` |
| [tests/compare_real15.py](tests/compare_real15.py) | 13,559 | `96f15be0700debbe4b0f1e4ccebb3655e4a05b0a8f85ec7f1bf90701597e40b4` |
| [tools/derive14.c](tools/derive14.c) | 3,373 | `fb69f64de0a60106fc501f8201d41a5e700f3cf7af43e4fee32a72eb739607dd` |
| [tools/provenance.py](tools/provenance.py) | 4,503 | `f400aa2d88bd891286755803d9d806825e482921304b9407ed5798d637f99878` |
| [PROVENANCE.json](PROVENANCE.json) | 2,435 | `50ad416863fb8506207ebf470f8257489ec15ebac4e3632920a02036b15cc646` |
| [results/diff_c99ref14_to_c99ref15.patch](results/diff_c99ref14_to_c99ref15.patch) | 3,321 | `d196b0ba295d19122440aa2cf25c9481a64e4391f5f2d14abf2c9a1492e3a943` |
| [results/line_count.txt](results/line_count.txt) | 2,469 | `cab006a639ba406b002117df24bc2c1e81a1583d877becfa857d1e6d2fbb9dcb` |
| [results/streams_summary.json](results/streams_summary.json) | 633 | `4b476d47746d9b69d60a3c37e008fb5d60b1c47b56f3dc6f0ce5df7519e807be` |
| [results/readonly_table_audit.txt](results/readonly_table_audit.txt) | 2,117 | `ff6d8b2eedf3424fd7562713f1c805a5be3c74a8337d03ac735d8c5358b0866b` |
| [results/spec_crosscheck15.txt](results/spec_crosscheck15.txt) | 634 | `d5db1ccbdbd433c204190359aa47a04e7035ea515fbd7b3c660f8df525ccb37b` |
| [results/real_compare_summary.json](results/real_compare_summary.json) | 1,258 | `7e75fb5c3cff89d9330d2a287a0229c76f80f477148e9f688fb994657db6006a` |
| [results/real_compare_stdout.txt](results/real_compare_stdout.txt) | 310 | `3cecda756a4fe1882c0b6cf36a8964374300e85a6395674ccf4eb415f30a0d02` |

注：本报告自身不列哈希；表中为定稿时实际文件值。明细 CSV（固定 29 项、YUVA119、646 实流）与原始构建产物在 ignored `bin/qoi-next-research/build-ref15/`，未纳入 tracked。
