你是 QOI Next 项目技术评审/交叉验收顾问。请对第18轮（方案A：Track1 QOI-Plus RGB + Track2 精简 YUV + tools18）进行迭代后交叉验收，并给出下一步（第19轮或停止/边界上报）的明确建议。使用简体中文，约1800–2500字。

## 第18轮实测结果
预讨论（conversation 501af9b3-2884-432a-8052-6e32c5e600d5）的方案见 research/qoi-next/round18/agy/pre_round18_response.md。用户约束：性能与压缩率均优于上游、相对上游与上一轮帕累托、正常格式化核心≤800行、spec≤2页、KISS、SIMD/SIMT兼容、QEMU仅功能验证。

1) **Track1 exp18_rgb/qoi_plus.h（SHA 4fcc12aa…dfc9）**：
- 行数（tools18 count_lines18 硬检口径）：counted **339**（目标≤200未达），physical 361，semicolons 203，bytes 14,072，max line 126，0 comma chains，0 压行语句。
- 正确性：x86-64/aarch64严格C99零告警；AVG 84,578 checks/0 fail、Edge 83,636/0；O2+ASan/UBSan 0失败；660回环+截断/尾随负向；perf_driver 6 manifest 256条(71 RGB+185 RGBA) failures=0。
- 压缩（AVG默认）：RGB 71项 457,278,833 vs QOI 512,661,001 = **−10.803%，71/71逐项严格小**（未达≤−14%目标；rgb_full59 −10.198%、rgb_strat −14.801%）；RGBA 185项 46,838,841 vs 63,091,624 = **−25.761%，184/185**（唯一失败 r10a50 120×120 +72B）；Bear −14.357% 1/1；new4 −31.289% 4/4。AVG-Edge：RGB −10.966% 71/71、RGBA −25.884% 185/185、Bear −16.068%，但RGB解码配对0.874×不达标。
- 短筛（CPU11，非最终，public 3×80ms）：QOI RGB 18.31/12.77 instr/B；qoi_plus AVG RGB 17.45/11.80，MB/s 423.67/516.97，配对 **1.024×/0.952×**；RGBA QOI 9.48/5.29；qoi_plus 4.30/2.93，1806.77/1907.56，**1.810×/1.273×**。4/4≥0.95×，3/4≥1.00×。

2) **Track2 exp18_yuv/qoi_yuv.h + qoi_yuv_api.h**：
- 行数：qoi_yuv.h **1102 counted** / 742 semicolons / 43,870B（max120，0 comma chain，0压行）；API 126 counted/86 semicolons/5,175B；合计 **1228 counted/828 semicolons/49KB**（目标≤460严重未达；会超集成800/800/44KB）。结构原因：dec16+dec_tail双通路、10 tag、宏组/run/4种A子头、6块调用点；删允许删的项仅省~85行。
- 正确性：x86-64/aarch64严格C99零告警；合成3820 checks O2+ASan/UBSan 0失败；真实YUV 506项O2 0失败(711,093,871B)；ASan/UBSan 116项0失败；14 manifests/762项回环0失败；QEMU aarch64 3820 checks 0失败。
- 压缩：I420 **350/350胜QOY3**（full320 320/320），I420合计 −0.879% vs ref16；YUVA full119 **111/119**（未达≥114；strat 28/32），−0.513% vs ref16；YUV合计 −0.866% vs ref16，762项全量（RGB=ref16）−0.534%。bear 3/3。YUVA失败8项：r10a52 +445、r10a37 +247、r10a44 +189、r10a41 +161、r10a42 +133、real_icon_family +113、syn_flat_semi +7、syn_flat_trans +5；根因是按精简目标删除的 yconst 短组与稀疏组头/am0 表；消融证实不是预测/escape剪枝造成（fullpred+fullesc省−247,991B/−0.446%，仍有8项负：r10a41+38、r10a42+29、real_icon+67、syn_flat不变）。
- 短筛（CPU9非最终）：I420 enc **359.49 MB/s / 23.79 instr/B / 11.04 cyc/B = 0.941× QOY3**（目标≤19.0且≥1.05×未达，唯一双项未达）；dec 738.56/10.84/5.53 **=1.448×**（≤11.0且≥1.40×达标）；YUVA enc 898.07/9.36/4.59 **=1.182×**（≤9.5且≥1.10×达标）；dec 1643.34/4.49/2.56 **=1.960×**（≤4.8且≥1.75×达标）。I420 enc 反汇编显示 qn_enc_block/qn_plan/qn_dec16/dec_tail out-of-line；去 plan 数组循环后 I420 enc 27.32→23.79但对上游仅0.941×。

3) **tools18**：count_lines18.py 24测试通过；硬检 counted≤800、semicolons≤800、bytes≤44KB、>140=0、>120≤10、≥3语句行=0、逗号串联=0（ref17抓169条）；clang-format WSL不可用，静态回退。
4) 结果文件：research/qoi-next/exp18_rgb/REPORT.md、exp18_yuv/REPORT.md、tools18/REPORT.md、round18/agy/pre_round18_response.md。

## 请回答
1) 对第18轮分项验收：Track1/Track2 是否算达标/部分达标？特别请判断：① Track1 RGB 总字节 −10.80%（目标−14%）但71/71逐项胜、速度4/4≥0.95×（3/4≥1.00×），是否应接受并进入集成，还是先补RGB短码/压缩（如WIDE_LUMA调整、3B/2B短码、AVG-Edge选择性）？② Track2 I420编码0.941×（目标1.05）+YUVA111/119+行数1102，是否还能在允许语法内补救，还是应按止损接受部分结果？
2) **800正常格式化行硬约束 vs 两轨实际行数（339+1228≈1567）**：请阅读 qoi_plus.h 与 qoi_yuv.h，判断是否存在真正可行的结构压缩到 ≤800（例如 YUV砍掉更多tag/宏组/A子头/合并通路、RGB简化op、拆成两个参考头是否违反约束、或接受超800但保持KISS？）。请给出具体削减清单与预计行数；若物理上不可行，请明确指出这是约束冲突，并建议向用户提出哪些取舍选项（放宽800/拆分规范/接受标量RGB速度下限等）。
3) 关于用户“迭代到收敛/无法提升/过拟合”的停止条件：我们目前第16-18轮连续三轮回退/部分失败或超预算；哪些证据已表明接近“现有约束下无法同时达成”的边界？第19轮应继续做什么最小实验才最有信息量，还是应停止代码迭代并向用户报告边界与选择？请给出明确建议。
4) 若继续第19轮：给出按优先级的具体计划（Track1压缩/速度微调、Track2 I420编码、行数重构、集成/验证顺序；哪些必须放弃）；若建议集成一个超800 but 功能/性能显著提升的候选做gate/规范以收集证据，请说明这是否符合用户约束及如何标注。
5) 请给出一个可执行的“收敛/停止”判据与对用户汇报的要点（不要空泛）。

可读取工作树 research/qoi-next/exp18_rgb/、exp18_yuv/、tools18/、round18/agy/、docs/qoi-next-validation-17.md 等。