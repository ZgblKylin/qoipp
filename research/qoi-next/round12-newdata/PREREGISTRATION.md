# round12-newdata 预注册（在任何候选像素/alpha 统计之前冻结）

- 任务：shared `task-67`（newdata12）；Timeline `tree-12baf26830d48f66`，`tasks=newdata12`。
- 写入范围：仅 `research/qoi-next/round12-newdata/` 与 ignored `bin/qoi-next-research/build-round12-newdata/`。
- 本文件在运行候选透明度核验之前写定；候选本地路径只写入 ignored `inventory_specs.json`，本 tracked 文件不记录本机路径。

## 1. 证据边界（不可变）

- 旧 119（alpha9 的 `round9_holdout` 27 + `legacy15` 15 + `round8_alpha` 3 = 45；round10-newdata 61 主组 + 13 补充组 = 74）与第十一轮 25（`r11a00..r11a24`，合计 144）**全部是设计集**，只进入排除集合，绝不进入本轮新集统计，也不得被当成自然透明证据。第十一轮 25 是软件随附/开源图形，不是自然照片/独立立绘。
- 本轮只寻找**真正未参与任何旧设计集**、来源可合法追溯的本地公开/软件随附/开源仓库透明 PNG。私人目录、不明目录、商业游戏拆包、用户个人媒体、AI 角色卡/成人目录一律不读取、不纳入。
- 不联网抓图；不生成/改色/合成/重采样/拼贴自然透明图来补数；不用软件 UI、图标、logo、截图、地图瓦片、合成图形、训练标签/掩码充实新集。
- 不写性能/SIMD/CUDA 结论；不新增 packed/hybrid 等压缩机制。

## 2. 类别定义（唯一主类别，按来源语义判定，不由压缩结果判定）

1. `natural_cutout`：真实拍摄的自然/现实主体照片经合法透明抠图得到的 PNG；逐像素 alpha 变化，透明直通保留隐藏 RGB。须能说明是照片/自然素材而非软件渲染、图标或合成图。
2. `original_character_artwork`：有明确公开/软件随附来源的独立原创角色立绘/原画（非商业游戏拆包、非改色/换装变体、非 AI 私人角色卡）。
3. `texture_material`：真实摄影材质/贴图（如纸张、布料、木纹、自然颗粒等）且 PNG alpha 实际变化；不接受矢量/程序化图案、UI 图形、合成噪声或遮罩数据。
4. 其余一律 `excluded`：软件 UI/图标/logo/截图/绘图、开源交通标志/应用程序插图、地图瓦片、数据集手写数字/车辆帧/标签掩码、分割结果、纯合成图形、商业游戏预览/拆包、来源不明或属于旧族。

## 3. 来源规则与来源族隔离

- 只盘点预注册的本机、无网络来源根：MATLAB R2018b 软件随附 `toolbox` 与 `examples` 样本数据；WSL `/usr/share` 软件随附文件；Windows 公共壁纸/公共图片；MSYS2/Qt 软件随附；本机已安装且非旧族的软件包（Office、OpenTTD、少量新 app）；公开远端可查的本地仓库 tracked 图片（AllPick/AllAttackPreview）。第十一轮已盘点/排除的 16 个根（含 DSH Desktop、VS Code/Cursor、Inkscape、Wireshark、PowerToys、RPG Maker、Blog 等）不再纳入；`qoipp` 自身、SillyTavern、Steam/商业游戏、私人/用户数据目录不纳入。
- 不扫描整盘；不读取用户文档、图片、下载、模型目录、聊天/配置数据。
- 同一来源族最多 1 项。族按最保守归一：同一直接父目录、同角色/同素材系列的所有变体、同一软件/包的图标族、同源副本（跨副本/版本/改名）、改色/合成/重采样/裁剪变体都视为同族；仅 1 个目录代表可入选。不同目录但明显同源（logo、同素材）也同族。
- 源 SHA-256、源路径、直接父目录不得与历史/旧119/round11 25 并集重合；构建时四布局 raw SHA 也不得与历史并集或新集内其他项重复，命中则按预注册跳过，不按码率补位。

## 4. 透明 PNG / 尺寸 / 匿名规则

- 仅纳入 Pillow 实际识别为 PNG 的文件；直通 RGBA 解码，不预乘、不去透明 RGB、不做 ICC 变换、不重采样。要求 alpha 变化：`alpha_min < 255` 且 `alpha_unique > 1`。源文件须字节完整且 SHA-256 可复核。
- 预注册尺寸/文件限制：`16 ≤ width,height ≤ 8192`，`4,096 ≤ pixels ≤ 16,777,216`，源 PNG `≤ 25,000,000 B`。超限或非 PNG/alpha 不变仅记入盘点排除统计，不进入编码。
- 匿名 ID：所有合格且去重后来源按类别优先级 `natural_cutout → original_character_artwork → texture_material`、再按源 SHA-256 字典序分配 `r12n00, r12n01, ...`；不按编码结果挑选或排序。若某类合格项很少，全部纳入并明示代表性局限；若合格项超过 40，则先按上述顺序每类最多 40（预注册上限，不做逐结果筛选），且仍须满足族唯一。
- 若最终为 0 或极少：如实报告缺口、已检查范围与数量、负向证据/排除原因，绝不拿旧 144、软件 UI 或合成图冒充。

## 5. 盘点方法（header 与 Pillow 双闸）

- 盘点脚本先只读文件签名/IHDR（PNG color type 4/6 或 tRNS）筛出可能含 alpha 的 PNG，再用 Pillow 打开验证格式、尺寸、alpha 变化、K_rgba/K_rgb、alpha 统计与源 SHA；对全量图片只统计文件路径/扩展名，不把软件图标当候选。
- 盘点产物 `inventory_assets.json`/`inventory_summary.json` 只写 ignored 构建目录（含本地路径）；tracked 只写匿名报告、汇总 CSV/JSON 与可复现脚本。

## 6. 若发现合格来源：实际验收（不以估算代替）

- 每项生成透明直通 `rgba32.raw`（R,G,B,A 直线，保留隐藏 RGB）、`i420.raw`（同 round10/9 的 BT.601 有限范围整数公式 + 2×2 盒式平均）、`alpha.raw`（全分辨率 straight A）、`yuva420p.raw`（i420 + 全分辨率 A，四平面 Y|U|V|A）。raw/码流/编译物仅写 ignored build 目录。
- 实际上游：QOI RGBA32（仓库 QOI 参考实现 channels=4，完整头尾）与 QOY4（benchmark 参考 QOI/QOY 实现，YCbCr420A 完整头尾并回写四平面校验）；实际最终候选 RGBA11 0x24（第二表 b=8/256 槽）与 YUVA11 0x15（ROW_RUN + 四平面 gap8）——只读调用 `review-rate11` 的简化 C99 或 `c99ref11` FORM/CLI；若 `c99ref12` 未冻结则用已冻结旧实现，不改任何参考源码。
- 逐项记录完整码流字节/相对上游胜负；按 `natural_cutout`/`original_character_artwork`/`texture_material` 及来源家族分组汇总；逐项回环/CRC 通过；不按结果删项。
