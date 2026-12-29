你是 QOI Next 项目技术顾问。第19轮（自动目标轮次）将做你在 post_round18_response.md 中建议的“上报前最小高信息量速度补证实验”，请确认并细化精确改动与验收。使用简体中文，约 1000–1500 字。

背景：第18轮两轨：exp18_rgb/qoi_plus.h（AVG，339 counted；RGB 71/71胜QOI但−10.803%、RGBA 184/185 −25.761%、Bear−14.357%；短筛CPU11 RGB 1.024/0.952×、RGBA 1.810/1.273×）；exp18_yuv/qoi_yuv.h+api（1102+126 counted；I420 350/350胜、−0.879% vs ref16；YUVA 111/119、−0.513%；短筛CPU9 I420 enc 0.941×/23.79 instr/B、dec 1.448×/10.84；YUVA 1.182×/1.960×）。tools18 证明仅 YUV+API 1228 counted/828分号/49KB，>800/800/44KB。用户约束仍为正常格式化≤800行、性能-压缩率均优于上游；用户在等你提出的A/B/C/D取舍，尚未回复。目标要求继续迭代。

请确认第19轮最小实验：
1) Track1（新建 exp19_rgb 或修改副本，保留 exp18 原样）：修 qoi_plus.h 解码每次 RUN 的 64 位除法 pos%w/pos/w（改行内快加/指针推进）、逐像素乘法与运行时 is_a 分支、WIDE_LUMA/LUMA_A 分支；目标不改语法/字节，RGB 解码配对 ≥1.05× QOI（当前 0.952×），并顺手做 10min DIFF_G 消融（dg[-1,2]+dr-dg,db-dg[-2,1]）。请给出具体改法与风险。
2) Track2（新建 exp19_yuv 副本）：加 qn_enc16 编译期 n==16 专路、static inline/去 out-of-line、收紧 wl>=5 双评与 HALF_FIXED 触发；目标 I420 enc ≤19.0 instr/B 且 ≥1.05× QOY3，字节相对 exp18_yuv 微让 ≤+0.5%、I420 350/350 仍胜、行数增加如实报告。
3) 是否还值得并行做一次“行数极限验证”（例如把 YUV 压到≤460或全栈≤800的最小尝试，允许删功能，量化最少可行行数与性能/压缩代价），还是已由 post_round18 的预算表证明不可行、不必再试？请明确。
4) 第19轮验收与结束：这两项达到后，是否即可向用户给出“仅行数约束阻止 8/8”的最终证据？给出可测量验收清单与注意事项。

可读 research/qoi-next/exp18_rgb/qoi_plus.h、exp18_yuv/qoi_yuv.h、round18/agy/post_round18_response.md。