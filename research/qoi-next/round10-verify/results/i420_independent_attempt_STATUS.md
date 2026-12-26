# I420 flags7 本轮独立复核：未完成（不采用）

- 第十轮尝试中，独立 I420 验证器的 raw 映射/解码结果与 raw 不一致（320 条 raw_equal=0，重编码字节也不等），说明我本轮写的 I420 封装/raw 映射有 bug，不能作为有效结果。
- 按 lead 要求已终止 verify10_i420（job pwsh-ca0cbd28af574450 已 kill），部分 CSV 被移出 results 并改名 PARTIAL_INVALID（bin/qoi-next-research/round10-verify/tmp/invalid-i420/verify_i420_flags7.PARTIAL_INVALID.csv），二进制已删除。
- 本轮不声称独立复核了 306+14 条 I420 flags7 实际流。既有证据只有第九轮已发布的 round9-verify 报告（306/306 flags7 严格胜 QOY，14/14 新视频 flags7 严格胜，总 600,720,356 / 18,207,831 B）；本轮仅转述，未独立再跑。
- 复现线索（供后续修复，不影响已交付结论）：manifest 的 306 项 raw 由 stem=<id去掉auto_前缀>_i420 在 round6/7/8 raw 目录按文件名匹配；可能命中同名不同内容的旧 raw，需与 mem10 的 collectRaws 迭代顺序核对。
