你是 QOI Next 项目技术顾问。第21轮已提交 E+ RC（code+spec freeze），第22轮需要完成最终封板。请就以下收口问题给出具体建议，简体中文约1400–2000字。

## 当前状态（第21轮已完成并提交 2d710a3/c966913）
- 主标准 c99ref21_core（QP 4:4:4 统一 Trait 核）：2头750 counted/357分号/32,552B，tools18 7/7 PASS；256项RGB/RGBA与exp19逐字节diffs=0(504,117,674B)；28351 checks O2+ASan/UBSan+aarch64 QEMU全过；短筛RGB编1.122×/解1.238×QOI（vs exp19 1.071/1.018）、RGBA 1.987/1.585×QOI；30排列+I444/YUVA444P视图全测；strip64未实现（model仅0/1），rowzero未实现。
- 扩展核 c99ref21_yuv（QNC3 420/422 共享采样trait）：单头1382 counted/916分号/58,033B（>1350目标32行、≤1400止损；800/800/44KiB按扩展预算FAIL）；420 506项与exp19逐字节diffs=0(713,096,861B)，I420 350/350胜QOY3，短筛I420 1.010/1.090×exp19、1.124/1.448×QOY3，YUVA vs QOY4 1.164/1.992×但YUVA vs exp19短筛中位0.950/0.958×（按轮0.957/0.958<0.98，需静默复核）；422从RGB派生449项(非原生)全回环、聚合单调I420<I422<I444、I422/I420 0.979/1.079×、比LZ4省39.5%、无QOY422模式；QEMU/ASan/AVX2+NEON 60,612块对拍全过。flags 0x01/0x15/0x41/0x55。
- 规范：qp-spec21与qnc3-spec21各2页A4 PDF+独立Python解码各10,500 fuzz全一致；spec21发现 QNC3-spec21 与旧 spec16 共用`QNC3` magic/0x01/0x15但语法不同（tag15 ESC3 vs HALF_FIXED等）。verify21技术PASS但正式封板gate未做；wide16 1,006原生项未全量跑。

## 第22轮请确认
1) **QNC3版本冲突修复**：是改名magic（如QNC4/QNCS）、在flags/hflags加版本位、还是声明spec16为作废草稿并沿用QNC3？请评估对420字节等同exp19、规范/独立Python解码器/SHA/验证成本与长期KISS的影响，给出最小改动方案与必须重跑的验证清单。
2) **strip64/rowzero/SIMT**：核心/扩展是否必须实现strip64与rowzero，还是可接受用“独立帧/行带切片API层并行”作为SIMT兼容说明并把strip64/rowzero记为未来扩展？为满足用户“兼容SIMT(CUDA)与SIMD(AVX2/NEON)”约束，E+封板需要的最小证据/文档是什么（已有simd17 AVX2/NEON块核+rowzero消融+strip消融，但rowzero/strip未并入实现）。
3) **正式静默 gate22 协议**：请给出可落地的最小但可信方案（哪些套件：4 core suites RGB/RGBA vs QOI+exp19；4 YUV suites I420/YUVA vs QOY3/4+exp19；I422/YUVA422P vs I420/LZ4；轮数/时长/阈值/95%CI/复跑规则/安静判定/CPU绑定；主体是短筛已达标还是需静默重新验收）。YUVA vs exp19 0.95–0.958短筛<0.98：先跑静默看CI还是先修？若不达标怎么处理。
4) **wide16全量验证映射**：wide16有1139项(i420 400,rgb24 292,rgba32 157,yuva420p 157,nv12 118,nv12a 15)。E+双格式下如何最小完整验证：RGB/RGBA用QP核心；I420/YUVA420P/NV12/NV12A转语义用QNC3扩展；422/444用派生449项；需要跑哪些全量项、回环/字节/格式转换口径？以及最终交付是否需要整合目录/统一API（E+允许两份参考头/规范）？
5) **完成判据**：第22轮结束时满足哪些才能将goal标记完成？给出封板报告/README/最终artifacts/独立verify的最小清单与止损。

可读取 research/qoi-next/c99ref21_core/、c99ref21_yuv/、qp-spec21/、qnc3-spec21/、round21-verify/REPORT.md、round21/agy/post_round21_response.md、docs/qoi-next-validation-21.md。