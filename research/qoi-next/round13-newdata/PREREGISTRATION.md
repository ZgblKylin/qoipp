# round13-newdata 预注册（在读取任何新候选像素/alpha 统计之前冻结）

- 任务：共享 `task-74`（newdata13）；Timeline `tree-0d5c83f0c4888f01`，`tasks=newdata13`。
- 写入范围：仅 `research/qoi-next/round13-newdata/` 与 ignored `bin/qoi-next-research/build-round13-newdata/`。旧目录（含 round12-newdata、c99ref12、review-rate12、旧 build）只读；不 `git add/commit/stage`。
- 本文件在运行任何新候选透明度/像素统计之前写定；候选本地路径只写入 ignored 的 `inventory_specs.json` 与后续 ignored 文件，本 tracked 文件不记录本机用户目录或本地绝对路径。

## 1. 证据边界（全部只作排除）

- 旧 148 = alpha9 旧 45 + round10-newdata 74 + round11-newdata 25 + round12-newdata 4（`r12n00..r12n03`），**全部是设计集**，只进入排除集合，绝不进入本轮统计。
- round12 同族备选亦全部排除，不作为新来源：秋叶 `realLeaf1..4` 全目录族、`yellow_rose`/`ducky` 所在 Qt/Chromium Skia images 目录族、`earthcloud`/`saturnring` 的 solarsystemscope 目录族、`uranusring` 的 nasa 目录族；以及 round12 已明确不合格的聊天教程爱因斯坦/海明威头像（仅圆角 alpha，非透明抠图），本轮也不作为新项。
- 排除以四道闸执行：源 SHA-256、源路径、源直接父目录、历史 raw SHA；round12 的同族目录/资产按 SHA、路径与显式族规则排除。命中者跳过，不按结果补位。
- 私人目录、用户文档/图片/下载桌面、聊天/模型/角色卡目录、商业游戏拆包/游戏资源、Steam/Epic/商业平台内容、来源不明目录一律不读取、不纳入；不联网。

## 2. 类别定义（唯一主类别，按来源语义判定，不按编码结果判定）

1. `natural_cutout`：真实拍摄的自然/现实主体照片经合法透明抠图得到；逐像素 alpha 变化且具备透明背景（不是仅圆角/边缘抗锯齿的头像/图标）。软件随附的**实拍对象透明抠图**（如水果、花、物件、动物）计入此类；渲染/矢量/合成对象不计入。
2. `original_character_artwork`：明确公开/软件随附来源的独立原创角色立绘/原画。须是可辨识角色形象的非图标化插画（可含角色吉祥物插画，但排除仅 logo/图标/徽标/表情/小尺寸图标）；非商业游戏拆包、非改色/换装/同源复制变体、非 AI 生成、非私人角色卡。
3. `texture_material`：真实摄影材质/贴图（纸张、布料、木纹、陆地/岩石、自然颗粒等）且 PNG alpha 实际逐像素变化；不接受程序化/渲染/AI/合成纹理、数据遮罩、天文环/云等 round12 已有族。
4. 其余一律 `excluded`：软件 UI/图标/logo/截图/绘图、设备边框、手绘/矢量渲染插图、地图瓦片、训练标签/掩码、分割结果、纯合成图、AI 绘画模板/生成图、商业游戏资源、来源不明或属于旧族。

## 3. 合法来源根（只读盘点）

- **复用 round12 合法根做增量复核**（允许，但排除旧 148 及 round12 同族）：MATLAB R2018b 随附 toolboxes+examples；Qt 5.15.2/6.12 安装源码/示例/文档 bundle（含 Qt/Chromium 资源）；WSL Arch `/usr/share`；Windows 公共壁纸/公共图片；MSYS2 `/usr/share`；Microsoft Office 随附模板/资源；OpenTTD 随附；两个 round12 已扫描的 AppData 软件；公开 GitHub mod AllPick/AllAttackPreview（已知为旧排除族，仅作确认）。round12 已扫描的 16 个旧根（DSH Desktop、VS Code/Cursor、Inkscape、Wireshark、PowerToys、RPG Maker、Blog 等）不再纳入。
- **本轮新增合法软件随附/公开源码根**：
  - WSL 软件装包目录：Arch Python site-packages、Qt6 QML 模块、Ruby gems、WSL 驱动图标、`/usr/local`、`/opt/1panel`（仅软件随附资源）。
  - Windows 已安装软件 bundle（只读、不拆包商业游戏）：RetroArch 资源/覆盖层、Xpra、FileZilla、Gpg4win、CMake、Git、GitHub CLI、Microsoft Visual Studio、NVIDIA CUDA Toolkit、Android Studio（随附 sampleData 与 device-art 资源）、Windows Kits、Microsoft SDKs、Edge、Google Chrome、Motrix、KeePassXC、Docker、Node.js、Firefox Nightly、ScreenToGif、QHYCCD、Rime、bilibili/biliup、7-Zip、PuTTY、qBittorrent、Synergy、Everything、dotnet、Java、LLVM、Cppcheck、bottom、WindowsApps 等已安装目录；未安装或 0 图片者如实记 0。
  - 已安装 Python 运行环境的软件数据：uv 管理的 CPython/tcl-tk 附随图片、uv 包缓存（公开 Python 包随附数据，含 matplotlib sample_data 等）、Windows Store Python 安装目录；本地 AppDataPrograms 中已安装软件资源：Cherry Studio、Typora、Zed、Clash for Windows、ILSpy、imFile、Ollama、WingetUI、antigravity、ai.opencode.desktop 等（仅软件目录，不读聊天记录/用户文档）。
  - 明确公开 GitHub 来源的本机源码工作副本（仅其 tracked 图片）：DeepSearch、Pelican、iperf。非公开/私有/LAN 仓库（CamPlayerV2、ZhangMenRiJi 等）、角色扮演/AI 角色资源（tavern_resource、SillyTavern）、个人 Blog、qoipp 自身、dsh-* 均不纳入。
- 不扫描整盘；不读取用户 Documents/Pictures/Desktop/Downloads/个人媒体；不联网；不拆包商业游戏或商业应用归档。只做有界单次盘点，不做全盘无限扫描。

## 4. 透明 PNG / 尺寸 / 匿名规则

- 仅纳入 Pillow 实开为 PNG 的文件；直通 RGBA 解码，不预乘、不去透明 RGB、不做 ICC/色彩变换、不重采样。要求 `alpha_min < 255` 且 `alpha_unique > 1`。
- 预注册尺寸/文件限制同 round12：`16 ≤ width,height ≤ 8192`，`4,096 ≤ pixels ≤ 16,777,216`，源 PNG `≤ 25,000,000 B`。非 PNG（含 WebP/JPG/GIF）、alpha 恒定、超限仅记入盘点排除统计。
- 来源族：同一直接父目录、同系列/同角色变体、同一软件/包图标族、同源副本（含跨副本/版本/改名）、改色/裁剪/重采样/合成变体均同族；每族最多 1 项。若同族有多个合格项，族代表取源 SHA-256 字典序最小者；同一源字节多副本取路径字典序最小者作 canonical（仅 ignored 记录）。已由旧集/round12 代表的族不再取任何项。
- 匿名 ID：所有合格且去重后来源按类别优先级 `natural_cutout → original_character_artwork → texture_material`、再按源 SHA-256 字典序分配 `r13n00, r13n01, ...`；不按编码结果挑选或排序。每类最多 40、总上限 40（预注册上限）。
- 若某类别为 0 或极少：如实报告缺口、已检查范围/数量、负向证据与排除原因，不用旧 148、软件 UI、AI 图、合成图或 WebP/JPG 不透明照片冒充。

## 5. 盘点方法（header 与 Pillow 双闸）

- 盘点脚本只读：先列文件/扩展名，再读 PNG 签名/IHDR/tRNS（color type 4/6 或 tRNS）筛可能含 alpha 的 PNG，再用 Pillow 实开验证 PNG 格式、尺寸、alpha 变化与源 SHA/统计；全量图片只统计路径/扩展名，不把软件图标当候选。
- 盘点产物 `inventory_assets.json`/`inventory_summary.json` 只写 ignored 构建目录（可含本地路径）；tracked 只写匿名报告、汇总 CSV/JSON 与可复现脚本。语义复核先按路径族/名称/尺寸筛选，再目视确认；保留负向探针记录。

## 6. 若发现合格来源：实际验收（不以估算代替）

- 每项生成透明直通 `rgba32.raw`（R,G,B,A 直线，保留隐藏 RGB）、`i420.raw`（同 round10/9 的 BT.601 有限范围整数公式 + 奇边复制 + 2×2 盒式平均）、`alpha.raw`（全分辨率 straight A）、`yuva420p.raw`（i420 + 全分辨率 A，四平面 Y|U|V|A）。raw/码流/编译物只写 ignored `build-round13-newdata/`。
- 实际上游：QOI RGBA32（仓库 QOI 参考实现 channels=4，完整头尾）与 QOY4（benchmark 参考 QOI/QOY 实现，YCbCr420A 完整头尾并回写四平面校验）；只读复用 round12/round9 的既有 upstream 工具源码在本轮 ignored build 编译。QOI/QOY4 实际码流落盘并做回环。
- 实际最终候选：只读当前的 798 行 C99 参考基线 `research/qoi-next/c99ref12/{qoi_next.h,qnref.c}`（qoi_next.h SHA-256 `d8d2a977…`，与 review-rate11 冻结版相同；qnref.c 为整图 CLI），本轮编译到 ignored build 后实际执行 `encode rgba`（RGBA11 0x24，第二表 b=8/256 槽）与 `encode yuvar`（YUVA11 0x15，ROW_RUN + 四平面 gap8）；逐项解码回 raw、核对 header flags 与字节，不修改参考源码。若 c99ref12 与 round13 当前冻结工具不一致，按 lead 指定以 c99ref12 为准并记录 SHA。
- 逐项记录完整码流字节/相对上游胜负/回环；按类别与来源家族汇总；不按结果删项；不写性能/SIMD/CUDA 结论；不新增解码操作码/压缩机制。
