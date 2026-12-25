# QOI Next 第三轮素材基线汇总（自动生成）

由 summarize_corpus.py 从 manifest.json、corpus_stats.json 与 verification.json 生成；完整逐项结果见同目录 baseline.csv、tiers.csv、inventory.csv，叙述性报告见 ../REPORT.md。

口径：16 样本分量块基线（RUN/DIFF2/DIFF4/RAW，无字典/无跨通道，短尾有效长度原值），baseline_bpp 为载荷字节折 bpp（不含 32 B 帧头）；QOI 为 third_party/qoi.h 参考编码器总字节（含 14 B 头+8 B 尾）；QOY 为 qoy_ref_encode_blocks 参考编码器总字节。RGB24/RGBA32 走 QOI，I420 走 QOY；NV12 与 I420 逻辑样本相同，共用 I420 行。

## 1. 数量与覆盖

- 条目：**37**（不透明 22，带 alpha 15）；统计行：**89**（rgb24 37、rgba32 15、i420 37）。
- 像素总数（按条目）：160,719,944；奇宽/奇高条目：6（real_shot_game_character 891x800、real_ribbon_oddh 3840x2401、real_ribbon_oddw 3839x2400、real_paper_grey_oddw 3841x2400、real_silk_dark 2736x1539、real_silk_light 2736x1539）。
- 位深：全部 8 bit/通道；源模式：LA×2、RGB×21、RGBA×14。

| group | 条目 | rgb24 行 | rgba32 行 | i420 行 | 像素数 | categories |
|---|---:|---:|---:|---:|---:|---|
| real_wallpaper | 17 | 17 | 0 | 17 | 148,303,648 | natural_landscape, dark_abstract_glow, dark_abstract_ribbon, light_abstract_paper, windows_bloom, flat_color, silk_texture |
| real_screenshot | 1 | 1 | 0 | 1 | 712,800 | game_screenshot |
| real_system_asset | 8 | 8 | 8 | 8 | 4,480,200 | ui_icon_line, ui_icon_ribbon, ui_icon_color, ui_icon_sparse, illustration_alpha, ui_card_alpha |
| synthetic | 11 | 11 | 7 | 11 | 7,223,296 | ui_dashboard_light, ui_dashboard_dark, ui_code_editor, vector_chart, antialias_text_transparent, alpha_ramp, alpha_radial, flat_color_sprites, antialiased_icon, flat_transparent, flat_semitransparent |

## 2. 按 layout 的加权汇总（Σbytes / Σpixels）

| layout | 行数 | 像素数 | 基线 bpp | 基线 +32B 头 bpp | QOI/QOY 字节 bpp |
|---|---:|---:|---:|---:|---:|
| rgb24 | 37 | 160,719,944 | 8.8868 | 8.8868 | 4.6197 |
| rgba32 | 15 | 6,839,496 | 5.3076 | 5.3082 | 3.2668 |
| i420 | 37 | 160,719,944 | 3.6383 | 3.6383 | 2.5827 |

加权 tier 模型 bpp（不含 32 B 头；仅字节模型，不是实测码流）：

| layout | 4_only | 2_4 | 2_3_4 | 2_4_5 | 2_3_4_5 | 2_3_4_5_6 | 2_3_4_5_6_7 |
|---|---:|---:|---:|---:|---:|---:|---:|
| rgb24 | 11.4052 | 8.8868 | 8.3974 | 8.5259 | 8.0366 | 7.9062 | 7.8557 |
| rgba32 | 6.6819 | 5.3076 | 5.2733 | 5.2129 | 5.1786 | 5.1270 | 5.0828 |
| i420 | 4.9055 | 3.6383 | 3.5051 | 3.5084 | 3.3753 | 3.3214 | 3.3038 |

## 3. 逐项基线（bpp）

base = 16 样本基线载荷 bpp（含 32 B 头另见 CSV）；QOI = 总字节 bpp（含 22 B 头尾）；QOY = 总字节 bpp。— 表示该条目没有对应 layout（不透明条目没有 rgba32；I420 仅由 rgb24 外部转换而来）。

| name | category | 尺寸 | A | rgb24 base | rgba32 base | i420 base | QOI rgb24 | QOI rgba32 | QOY i420 |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|
| real_land_lake_forest | natural_landscape | 3840x2400 |  | 14.8746 | — | 6.0556 | 9.1603 | — | 4.6892 |
| real_land_sunrise | natural_landscape | 3840x2400 |  | 11.5146 | — | 4.4648 | 6.6560 | — | 3.6935 |
| real_land_mountains | natural_landscape | 3840x2400 |  | 11.9648 | — | 4.4994 | 6.1830 | — | 3.6442 |
| real_land_sunset_hires | natural_landscape | 6400x4000 |  | 8.6104 | — | 3.3410 | 3.7183 | — | 2.3654 |
| real_shot_game_character | game_screenshot | 891x800 |  | 5.9037 | — | 3.3916 | 3.2508 | — | 1.4540 |
| real_glow_purple | dark_abstract_glow | 3840x2400 |  | 6.8334 | — | 2.8092 | 3.1516 | — | 1.9374 |
| real_glow_green | dark_abstract_glow | 3840x2400 |  | 7.7597 | — | 3.2535 | 4.1800 | — | 2.4240 |
| real_ribbon_orange | dark_abstract_ribbon | 3840x2400 |  | 10.5515 | — | 4.5962 | 6.3761 | — | 2.8832 |
| real_ribbon_oddh | dark_abstract_ribbon | 3840x2401 |  | 7.7087 | — | 3.5266 | 5.1520 | — | 2.0081 |
| real_ribbon_oddw | dark_abstract_ribbon | 3839x2400 |  | 9.3313 | — | 4.0874 | 5.8240 | — | 2.6596 |
| real_paper_pink | light_abstract_paper | 3840x2400 |  | 8.6524 | — | 3.3281 | 4.3127 | — | 2.7540 |
| real_paper_grey_oddw | light_abstract_paper | 3841x2400 |  | 8.8970 | — | 3.3209 | 4.9748 | — | 3.0840 |
| real_paper_pale_blue | light_abstract_paper | 3840x2400 |  | 6.8127 | — | 2.6863 | 2.2355 | — | 1.6755 |
| real_bloom_dark_1200 | windows_bloom | 1920x1200 |  | 10.0074 | — | 4.4755 | 5.9471 | — | 2.8728 |
| real_bloom_bright_uhd | windows_bloom | 3840x2160 |  | 8.1622 | — | 3.2656 | 4.1795 | — | 2.5952 |
| real_flat_blue | flat_color | 1920x1200 |  | 1.6500 | — | 0.8833 | 0.1291 | — | 0.0003 |
| real_silk_dark | silk_texture | 2736x1539 |  | 13.0281 | — | 5.3001 | 7.8505 | — | 3.9299 |
| real_silk_light | silk_texture | 2736x1539 |  | 7.5066 | — | 3.0575 | 2.8027 | — | 2.0476 |
| real_icon_answer | ui_icon_line | 96x96 | Y | 15.2083 | 7.0590 | 7.3438 | 1.5156 | 2.5990 | 2.5799 |
| real_icon_ignore | ui_icon_line | 96x96 | Y | 15.4167 | 6.8889 | 7.3472 | 1.3090 | 2.5200 | 2.4766 |
| real_icon_ribbon | ui_icon_ribbon | 256x256 | Y | 10.8398 | 6.0210 | 5.1445 | 0.7026 | 1.0217 | 1.1007 |
| real_icon_family | ui_icon_color | 256x256 | Y | 10.4448 | 9.4619 | 5.9424 | 0.9141 | 1.0909 | 1.2429 |
| real_icon_tinytile | ui_icon_color | 284x284 | Y | 7.7862 | 8.3694 | 4.1091 | 2.0497 | 3.9067 | 1.2269 |
| real_icon_splash | ui_icon_sparse | 2480x1200 | Y | 2.0827 | 2.5186 | 1.0679 | 0.3159 | 0.4861 | 0.1297 |
| real_icon_icecream | illustration_alpha | 1080x1080 | Y | 5.4731 | 5.8974 | 2.7370 | 2.3854 | 2.6054 | 1.2360 |
| real_ui_card_paused | ui_card_alpha | 414x260 | Y | 14.5216 | 15.3638 | 7.6534 | 9.7087 | 9.7252 | 3.9889 |
| syn_ui_dashboard_light | ui_dashboard_light | 1600x900 |  | 5.3856 | — | 2.8789 | 0.7507 | — | 0.8135 |
| syn_ui_dashboard_dark | ui_dashboard_dark | 1600x900 |  | 4.7016 | — | 2.3460 | 0.6944 | — | 0.6748 |
| syn_ui_code_editor_dark | ui_code_editor | 1280x800 |  | 4.2615 | — | 1.8753 | 0.8064 | — | 0.7262 |
| syn_chart_vector | vector_chart | 1200x800 |  | 5.6145 | — | 3.6866 | 1.3260 | — | 0.9158 |
| syn_text_strip_aa | antialias_text_transparent | 1536x384 | Y | 5.6808 | 6.6715 | 2.7918 | 1.1490 | 1.4097 | 1.1909 |
| syn_alpha_ramp | alpha_ramp | 1024x512 | Y | 7.2350 | 9.9936 | 3.5922 | 4.6370 | 13.6035 | 2.8507 |
| syn_alpha_radial | alpha_radial | 768x768 | Y | 5.9368 | 7.5800 | 3.0409 | 3.7284 | 13.2742 | 2.2276 |
| syn_sprite_flat | flat_color_sprites | 512x512 | Y | 9.5009 | 10.4113 | 5.5215 | 0.5742 | 0.6470 | 1.1504 |
| syn_icon_antialiased | antialiased_icon | 512x512 | Y | 5.9747 | 6.4366 | 3.5425 | 1.0569 | 1.2599 | 0.6491 |
| syn_flat_transparent | flat_transparent | 256x256 | Y | 3.0000 | 2.0000 | 1.7500 | 0.1323 | 0.1320 | 0.0039 |
| syn_flat_semitransparent | flat_semitransparent | 256x256 | Y | 3.0000 | 4.0000 | 1.7500 | 0.1323 | 0.1324 | 0.0039 |

## 4. i420 逐项 tier 模型 bpp（不含 32 B 头）

base 为 E2 基线；其余列为位宽档集合的 E2b 字节模型（RUN→最小可用档→RAW，短尾原值）。

| name | category | base | 4_only | 2_4 | 2_3_4 | 2_4_5 | 2_3_4_5 | 2_3_4_5_6 | 2_3_4_5_6_7 |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| real_land_lake_forest | natural_landscape | 6.0556 | 6.9332 | 6.0556 | 5.7260 | 5.7238 | 5.3942 | 5.2744 | 5.1909 |
| real_land_sunrise | natural_landscape | 4.4648 | 5.7597 | 4.4648 | 4.1602 | 4.3355 | 4.0310 | 3.9530 | 3.9435 |
| real_land_mountains | natural_landscape | 4.4994 | 5.6108 | 4.4994 | 4.2614 | 4.1662 | 3.9281 | 3.8872 | 3.8608 |
| real_land_sunset_hires | natural_landscape | 3.3410 | 4.8875 | 3.3410 | 3.2142 | 3.2614 | 3.1346 | 3.1216 | 3.1203 |
| real_shot_game_character | game_screenshot | 3.3916 | 3.4816 | 3.3916 | 3.3220 | 3.2195 | 3.1500 | 3.0033 | 2.9582 |
| real_glow_purple | dark_abstract_glow | 2.8092 | 4.4420 | 2.8092 | 2.7408 | 2.7979 | 2.7295 | 2.7135 | 2.7127 |
| real_glow_green | dark_abstract_glow | 3.2535 | 5.0881 | 3.2535 | 3.1276 | 3.2406 | 3.1148 | 3.1003 | 3.0994 |
| real_ribbon_orange | dark_abstract_ribbon | 4.5962 | 5.2093 | 4.5962 | 4.4096 | 4.3050 | 4.1185 | 3.9771 | 3.9390 |
| real_ribbon_oddh | dark_abstract_ribbon | 3.5266 | 4.0509 | 3.5266 | 3.4674 | 3.2872 | 3.2281 | 3.0604 | 3.0166 |
| real_ribbon_oddw | dark_abstract_ribbon | 4.0874 | 4.9321 | 4.0874 | 3.9333 | 3.8470 | 3.6929 | 3.5801 | 3.5499 |
| real_paper_pink | light_abstract_paper | 3.3281 | 5.0311 | 3.3281 | 3.2180 | 3.2766 | 3.1665 | 3.1473 | 3.1435 |
| real_paper_grey_oddw | light_abstract_paper | 3.3209 | 5.0275 | 3.3209 | 3.2051 | 3.2678 | 3.1521 | 3.1501 | 3.1499 |
| real_paper_pale_blue | light_abstract_paper | 2.6863 | 4.3413 | 2.6863 | 2.6641 | 2.6618 | 2.6396 | 2.6346 | 2.6344 |
| real_bloom_dark_1200 | windows_bloom | 4.4755 | 5.8912 | 4.4755 | 4.3748 | 4.2822 | 4.1815 | 4.0467 | 3.9900 |
| real_bloom_bright_uhd | windows_bloom | 3.2656 | 5.2023 | 3.2656 | 3.2050 | 3.2174 | 3.1568 | 3.1428 | 3.1396 |
| real_flat_blue | flat_color | 0.8833 | 0.8833 | 0.8833 | 0.8833 | 0.8833 | 0.8833 | 0.8833 | 0.8833 |
| real_silk_dark | silk_texture | 5.3001 | 6.5546 | 5.3001 | 5.0248 | 4.9565 | 4.6812 | 4.6204 | 4.6140 |
| real_silk_light | silk_texture | 3.0575 | 5.0500 | 3.0575 | 3.0131 | 3.0531 | 3.0087 | 3.0083 | 3.0083 |
| real_icon_answer | ui_icon_line | 7.3438 | 7.5139 | 7.3438 | 7.2135 | 7.3385 | 7.2083 | 7.2049 | 7.1302 |
| real_icon_ignore | ui_icon_line | 7.3472 | 7.5556 | 7.3472 | 7.2431 | 7.2743 | 7.1701 | 7.1701 | 7.0729 |
| real_icon_ribbon | ui_icon_ribbon | 5.1445 | 5.3525 | 5.1445 | 5.0273 | 5.1365 | 5.0193 | 5.0061 | 4.9282 |
| real_icon_family | ui_icon_color | 5.9424 | 5.9512 | 5.9424 | 5.9380 | 5.8728 | 5.8684 | 5.5208 | 5.1401 |
| real_icon_tinytile | ui_icon_color | 4.1091 | 4.6733 | 4.1091 | 4.0778 | 4.1014 | 4.0700 | 4.0311 | 3.9133 |
| real_icon_splash | ui_icon_sparse | 1.0679 | 1.1546 | 1.0679 | 1.0645 | 1.0670 | 1.0636 | 1.0601 | 1.0487 |
| real_icon_icecream | illustration_alpha | 2.7370 | 3.3125 | 2.7370 | 2.6938 | 2.6736 | 2.6304 | 2.5745 | 2.5386 |
| real_ui_card_paused | ui_card_alpha | 7.6534 | 8.1177 | 7.6534 | 7.4849 | 7.1860 | 7.0176 | 6.5729 | 6.4279 |
| syn_ui_dashboard_light | ui_dashboard_light | 2.8789 | 2.9296 | 2.8789 | 2.8516 | 2.8459 | 2.8185 | 2.6740 | 2.6405 |
| syn_ui_dashboard_dark | ui_dashboard_dark | 2.3460 | 2.4360 | 2.3460 | 2.3278 | 2.3183 | 2.3001 | 2.1972 | 2.1700 |
| syn_ui_code_editor_dark | ui_code_editor | 1.8753 | 1.8791 | 1.8753 | 1.8695 | 1.8561 | 1.8504 | 1.8384 | 1.8209 |
| syn_chart_vector | vector_chart | 3.6866 | 3.7703 | 3.6866 | 3.6486 | 3.4178 | 3.3798 | 3.0497 | 3.0276 |
| syn_text_strip_aa | antialias_text_transparent | 2.7918 | 2.8123 | 2.7918 | 2.7810 | 2.7655 | 2.7547 | 2.7163 | 2.6700 |
| syn_alpha_ramp | alpha_ramp | 3.5922 | 6.1749 | 3.5922 | 3.5898 | 3.5922 | 3.5898 | 3.5898 | 3.5742 |
| syn_alpha_radial | alpha_radial | 3.0409 | 4.9793 | 3.0409 | 3.0361 | 3.0409 | 3.0361 | 3.0361 | 3.0152 |
| syn_sprite_flat | flat_color_sprites | 5.5215 | 5.5359 | 5.5215 | 5.5094 | 5.3913 | 5.3792 | 5.2619 | 5.0964 |
| syn_icon_antialiased | antialiased_icon | 3.5425 | 3.6060 | 3.5425 | 3.5128 | 3.4914 | 3.4617 | 3.3193 | 3.1908 |
| syn_flat_transparent | flat_transparent | 1.7500 | 1.7500 | 1.7500 | 1.7500 | 1.7500 | 1.7500 | 1.7500 | 1.6875 |
| syn_flat_semitransparent | flat_semitransparent | 1.7500 | 1.7500 | 1.7500 | 1.7500 | 1.7500 | 1.7500 | 1.7500 | 1.7500 |

## 5. alpha 与奇尺寸覆盖

| name | alpha min..max | zero share | partial share | 尺寸 |
|---|---|---:|---:|---|
| real_icon_answer | 0..255 | 0.7721 | 0.0565 | 96x96 |
| real_icon_ignore | 0..255 | 0.7865 | 0.0773 | 96x96 |
| real_icon_ribbon | 0..255 | 0.7290 | 0.0244 | 256x256 |
| real_icon_family | 0..255 | 0.7521 | 0.0278 | 256x256 |
| real_icon_tinytile | 0..255 | 0.6174 | 0.2255 | 284x284 |
| real_icon_splash | 0..255 | 0.9469 | 0.0173 | 2480x1200 |
| real_icon_icecream | 0..255 | 0.5241 | 0.0106 | 1080x1080 |
| real_ui_card_paused | 64..255 | 0.0000 | 0.0038 | 414x260 |
| syn_text_strip_aa | 0..255 | 0.8148 | 0.1384 | 1536x384 |
| syn_alpha_ramp | 0..255 | 0.0000 | 0.9999 | 1024x512 |
| syn_alpha_radial | 0..231 | 0.0862 | 0.9138 | 768x768 |
| syn_sprite_flat | 0..255 | 0.4679 | 0.1529 | 512x512 |
| syn_icon_antialiased | 0..255 | 0.4546 | 0.0180 | 512x512 |
| syn_flat_transparent | 0..0 | 1.0000 | 0.0000 | 256x256 |
| syn_flat_semitransparent | 128..128 | 0.0000 | 1.0000 | 256x256 |

- 奇尺寸条目：real_shot_game_character 891x800、real_ribbon_oddh 3840x2401、real_ribbon_oddw 3839x2400、real_paper_grey_oddw 3841x2400、real_silk_dark 2736x1539、real_silk_light 2736x1539。

## 6. 校验

- verification.json: **passed=True**，7 项检查，与既有 stats_tool 三张真实图（win_img0/28/50，rgb24+i420）共 324 项比较全部通过。

