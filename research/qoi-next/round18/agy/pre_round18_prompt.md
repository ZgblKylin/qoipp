你是 QOI Next 项目技术顾问。第18轮迭代前，请基于你在 round17/agy/post_round17_response.md 中提出的方案A（架构解耦），细化第18轮具体实施。请使用简体中文，约1600–2200字。

已知：第17轮 c99ref17 判 FAIL（正常格式化约1400-1500行、字节+1.405%、Stage1 8/8未过），改用 c99ref16 语义基线 + exp17-grammar 证明的 HALF_FIXED（tag15替ESC3）收益 + simd17 rowzero（+0.0047%）；用户约束见 qoi-next-plan.md 顶部。

你在后验收中给出：
- Track 1 RGB/RGBA 单遍“QOI-Plus”快核（RUN+UP_RUN+INDEX64+AVG/LEFT+DIFF+LUMA+3B WIDE_LUMA+RGB/RGBA），目标≤200真实正常行；对QOI 100%胜（RGB≤−14%、RGBA≤−24%、Bear胜）、编解4/4≥0.95×QOI（目标≥1.00×）。
- Track 2 YUV：真正正常格式重写≤460计行，合入 HALF_FIXED(tag15替ESC3)+rowzero+修am3，砍yconst短组/稀疏组头/am0表；恢复n==16快解码与编码单次算宽/预测器剪枝/每块最多1档escape；准入 I420 编≤19.0 instr/B且≥1.05×QOY3、解≤11.0(≥1.40×)；YUVA 编≤9.5(≥1.10×)、解≤4.8(≥1.75×)；I420 350/350胜、YUVA≥114/119、总字节较ref16≤−0.8%。
- 集成 c99ref18 才做正常格式化硬检 counted≤800、分号≤800、≤44KB、零逗号串行；Track1/2均过关才集成+gate18/spec18。

请回答：
1) 对 Track 1 QOI-Plus：给出完整但简洁的码流语法与token/熵约束（如何在几乎零额外分支下比 QOI 压缩更好且速度≥0.95×：例如 RUN/UP_RUN/INDEX 如何复用、AVG 预测或 LEFT/UP 何时启用、INDEX64 哈希与更新时机、是否需要带位宽的 DIFF/LUMA、3B WIDE_LUMA 何时用、RGB与RGBA差异、如何处理小图/图标/BearSheet）；编码器如何避免多数 QOI 实现的 per-pixel 分支代价（预测/哈希/表更新的最小化、是否存在批处理/延迟表更新的空间）；给出预计 instr/B 与行数预算；陷阱与不要做什么。
2) 对 Track 2 YUV：给出真正正常格式≤460行的模块划分（块核/宏组/调度/容器），保留/删除的 tag/kind/A子头精确清单，如何恢复 exp16_yuv 原型级别 I420 dec 10.74/enc<19（n==16专用解码、去栈清零、w8直通、编译期k、w≤5乘法前缀和、escape剪枝、预测器双评条件、HALF_FIXED编码选择）；如何保证 SIMD/SIMT（AVX2/NEON/CUDA rowzero/strip）仍可优化。
3) 对第18轮执行：并行分工（Track1/Track2/其他）、时间盒、各自必须提交的最小证据/报告格式、集成顺序与冲突避免；是否要同时做 c99ref18 的 spec18/verify18 准备。
4) 收敛判据与风险：如果 Track1 达标而 Track2 不达、或反之，如何处理；何时应停止加语法/向用户报告约束边界。请给一个简洁可执行的验收清单。

可读取 research/qoi-next/c99ref16/qoi_next.h、qoi-next-plan.md、round16/exp16_yuv 原型（I420 353.9/703.1 MB/s、24.11/10.74 instr/B）与 round17/agy/post_round17_response.md。