你是 QOI Next 项目的技术评审/交叉验收顾问。请对第17轮迭代做交叉验收，并给出第18轮可执行方案。使用简体中文，约 2000–3000 字。

## 背景
用户要求持续迭代到性能-压缩率基本收敛/约束内无法提升/开始过拟合为止；约束见 qoi-next-plan.md 顶部（纯C99参考、性能与压缩率均优于上游、每轮相对上游与上一轮帕累托、正常格式化核心≤800行、spec≤2页、KISS、SIMD/SIMT兼容、QEMU仅功能验证）。
第17轮预讨论（你在 pre_round17_response.md 中）建议：P0 性能（Step A 正常格式化重构→Step B 解码快路径→Step C 编码优化/RGB单轨/undo/预筛）、P1 YUVA119/119+正常格式化≤800行、P2 QNC3 v2 语法（HALF_FIXED/稀疏组头/A子头/am3/B2R RUN）；Stage1 instr/B 门禁 I420≤16.5/≤11.0、YUVA≤9.0/≤4.8、RGBA≤9.5/≤5.5、RGB≤19.0/≤14.0。

## 第17轮结果
1) **ref17（research/qoi-next/c99ref17，agent ref17）**：从 c99ref16 出发，Step A+B 完成且 **14 manifests 762 项与 c99ref16 逐字节等价**（diffs=0，1,162,703,497B）；但：
- **正常格式化 counted=1172（上限800/目标755）FAIL**；物理1189行；>120=1、max=126、分号=945（>850）；无≥3语句/行；模块 api63/swar269/rgb465/yuv314/container61。远未压到800，虽已删 pack_bits/get_bits、合并短块/槽/alpha/extract 等。
- Step C 后 **字节相对 ref16 回退 +1.405%**（1,179,037,082B），相对上游 −17.400%，对上游逐项严格胜 **698/762**（RGBA 41、YUVA 11 项超）；相对 ref16 全部回退（i420_full320 +0.169%、yuva_full119 +0.573%、rgb_full59 +3.311%、rgba_full148 +3.563%、bear_rgba +3.673%）。主因疑为 B2R 门控阈值/4点预筛/RUN代价修正/escape 按 w 剪枝的副作用。
- 短筛选（CPU7，非最终，3×80ms）：I420 编/解 **31.06/15.13 instr/B（306.86/558.65 MB/s）**（ref16 31.47/16.27；QOY 19.33/17.00）；YUVA **11.90/5.98（756.39/1233.22）**（ref16 12.12/6.81；QOY4 12.25/9.50）；RGB **43.36/22.29（224.19/460.78）**（ref16 55.41/21.22；QOI 18.31/12.77）；RGBA **13.03/7.94（750.50/1233.97）**（ref16 18.44/7.79；QOI 9.48/5.29）。8方向全部未过 Stage1；编码改善有限，I420/YUVA解码改善，RGB/RGBA解码略退。
- 正确性：合成1296/负向0、真实762项0失败、ASan/UBSan合成+116真实0失败、x86-64/aarch64严格C99零告警、aarch64 QEMU合成1296/0；qn_store_group末组多写1B已修。
- 事故：ref17 bench.py 曾误写 c99ref16/results 的14对 verify 文件，lead 已用 git checkout 恢复（当前保留文件已还原，工作树仅新增4个目录）。
2) **exp17-grammar**：完成 QNC3 v2 语法原型与消融；推荐 **B_b2r_open**（HALF_FIXED 占 tag15 替换 ESC3、保留 SPARSE2=tag12；YUV稀疏组头 kind2 sub1/2；A子头 am=0 1B单槽16项表/am=1重排/am=3严格；B2R挂起RUN仅!rq_open计费）：762项总 1,147,698,983B（−1.2905% vs ref16），**vs上游 757胜/0平/5负**（ref16 753/0/9），Bear 3/3胜，YUVA full119 **115/119**（剩 r10a52+387、r10a37+101、real_icon_family+20、r10a44+16）；相对 ref16 718胜/23平/21负；正确性5050合成+89负向+762真实全回环0失败。原型在 c99ref16 压行风格上724→827 counted（未正常格式化）。
3) **simd17**：AVX2/NEON 各60612块对拍0失败；AVX2块核中位加速 enc_fixed 2.31×/dec_fixed 4.26×/enc_up 2.36×/dec_up 4.03×/RGB-RGBA 6.1–8.3×；NEON交叉编译零告警+QEMU功能对拍通过；CUDA行首LEFT=0仅+0.0047%字节建议合入，64行strip复位+0.56%（RGBA +1.52%）；clang CUDA PTX在RTX2080Ti跑__shfl_up_sync前缀0 mismatch（WSL无nvcc）。
4) 上一轮及本轮所有文件路径见 research/qoi-next/c99ref17/REPORT.md、exp17_grammar/REPORT.md、exp17_grammar/results/ablation_variants.md、simd17/REPORT.md、round17/agy/pre_round17_response.md。

## 请回答
1) 对第17轮定性/诚实边界：ref17 是否还值得作为 c99ref18 的起点，还是应回退到 c99ref16 快照（或仅取 Step A+B 的字节等价结构）？请指出你认为 ref17 性能/字节退步的最可能根因（可读其 REPORT.md/code），以及先修哪些。
2) **≤800 正常格式化行**是硬约束：在保留四布局、压缩率优于上游、性能目标不崩的前提下，1172→≤800 需要砍 ~372 行；应该删哪些功能/如何重构（例如砍掉 B2R 改更简单 RGB 路径？砍 YUVA 复杂 A 子头/短组？合并预测器？是否允许保留压缩率略低）？请给出结构级方案与取舍，并诚实说明是否现实在下一轮同时满足“≤800行正常格式化 + 8/8性能双超 + 压缩率逐项全胜”。
3) 压缩率：B_b2r_open 应如何合入？YUVA 剩余4条（+16..+387B）是否值得再改语法，还是按防过拟合止损不再加微语法？I420 相对 QNC2 仍 +?（ref16 661.2M vs QNC2 618.9M）在≤800/性能目标下是否需接受？
4) 性能：ref17 的实测只小幅改善（I420编31 instr/B vs目标16.5；RGB编43 vs目标19；解码也远未达）；是否应继续沿 QNC3 块语法的标量优化路径，还是需要另一种更简单的表示（例如重新评估 per-pixel/dictionary 快速结构、或放宽某些压缩模式）？请给出具体高杠杆方向与下一轮止损/收敛判据。若我们的 Stage1 目标本身过于乐观，请给出合理的“基本收敛”定义（在约束下）。
5) 给出第18轮明确计划：保留/删除哪些第17轮产物，要做的实验（并行分工）、每项验收指标/闸门、是否/何时跑静默 gate；以及在什么条件下判定“已基本收敛/约束内无法继续/开始过拟合”并停止继续加语法。

可读取工作树 research/qoi-next/c99ref17/、exp17_grammar/、simd17/、round17/agy/ 等文件。请直接给可执行结论。