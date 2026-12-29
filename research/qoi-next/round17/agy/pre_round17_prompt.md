你是 QOI Next 项目的技术顾问。第17轮迭代开始前，请与 lead 讨论并确定第17轮的具体实施方案。请使用简体中文，控制在约 1800–2500 字，不要重复大表。

## 已知上下文
第16轮结束：c99ref16/qoi_next.h（QNC3 v1，724 counted 压行口径/772物理行，正常格式化约1250-1400行；四布局 RGB24/RGBA32/I420/YUVA420P；SHA b4ceaba4…f88f）已提交（commit a3ec920/4d689e7）。技术证据独立复核 PASS，但用户约束 FAIL：
- 性能短筛选（CPU7，非最终）：I420 273.4/551.0 MB/s vs QOY3 373.9/484.4（0.731/1.137×）；YUVA 675.9/1214.8 vs QOY4 724.3/793.1（0.933/1.532×）；RGB 153.1/477.8 vs QOI 371.0/535.2（0.413/0.893×）；RGBA 455.2/1276.5 vs QOI 866.0/1463.0（0.526/0.873×）。
- 压缩率（vs 上游）：I420 320/320 −15.53%；RGB 59/59 −22.27%；RGBA 148/148 −24.09%；YUVA 112/119 −21.00%（7条小超+14..+608B）。相对上一轮 QNC2：I420 +6.837%、RGBA +2.907%、RGB −7.242%、YUVA −0.353%。
- 你在上一轮 post_round16_response.md 中给出的第17轮建议（P0 性能全面拉过上游 > P1 YUVA 7条小超+正常格式化≤800重构 > P2 收窄相对QNC2回退；保持四布局，第18轮扩八布局+NV12；具体优化排序与验收闸门）见 research/qoi-next/round16/agy/post_round16_response.md 与 docs/qoi-next-validation-16.md §10。

## 本轮请回答
1) 是否维持 post_round16 给出的第17轮优先级与验收闸门？如有更新请明确。请给出第17轮实现的**精确变更清单**（按文件/函数/顺序），特别是：如何在不损失性能的前提下把 c99ref17 按正常格式化压回 ≤800 counted 行（合并 n==16/短尾路径、消除重复块规划/发射、单轨门控、统一左右/上下块与宏组调度等）；哪些 helper/模式可删；哪些改动应保留字节等价或允许小幅字节变化。
2) 逐项给出 P0 性能改动的预期 instr/B 收益/置信度与实现注意点（RGB/RGBA 单轨门控+取消256B cache拷贝+undo log；单预测器预筛；YUV 预测器/escape 剪枝、n==16 快路径、合并计数乘法、w≤5 乘法前缀和、tag0 短路、批量写像素等）。
3) P1/P2 语法改动（HALF_FIXED 替换 SPARSE2、YUV 稀疏组头/A 子头压1B、修 B2R 挂起 RUN 代价、am=3 k=0 过接受严格化）是否都纳入第17轮？若纳入，对 spec v2 与独立解码器的最小要求是什么？
4) 验证与门禁安排：Stage1 短筛 instr/B 闸门数值是否维持？Stage2 静默窗口 gate17 的套件/样本/CI/阈值与“工程实现/参考实现”主体如何定；压缩率需测试的固定14 manifests + wide16四布局1006/1139项如何纳入；何时算本轮完成。
5) simd17 的最小范围：AVX2/NEON 16样本块内核（覆盖 FIXED/HALF_FIXED/Offset-Binary/RGB变换）与 CUDA 兼容性（行首wrap/跨行Run/cache/tile复位 hflags）消融；预期输出与验收标准。
6) 本轮可能的风险与止损条件：若正常格式化≤800与性能双超无法同时达成，按什么优先级取舍；哪些情况下应停止继续压行/过拟合而不是硬凑。

你可以读取工作树 research/qoi-next/c99ref16/qoi_next.h、c99ref16/REPORT.md、round16-verify/REPORT.md、round16/agy/post_round16_response.md、exp16_* 报告与 qoi-next-plan.md。请直接给出可执行的轮次计划。