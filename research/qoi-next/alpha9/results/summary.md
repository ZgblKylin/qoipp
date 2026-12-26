# alpha9 四通道实际码流对比 - 自动汇总

由 summarize_alpha9.py 从 comparison.csv 生成；叙述见 ../REPORT.md。bpp = 8x完整流字节 / 像素数（含 32 B 固定头尾）。

## 0. 交叉校验

| 校验 | 结果 |
|---|---|
| rows_45 | PASS |
| all_errors_empty | PASS |
| all_roundtrips_exact | PASS |
| all_qoi3_roundtrips_exact | PASS |
| all_shas_64hex | PASS |
| legacy_qoi_matches_round5_tsv_15_15 | PASS |
| legacy_qoi_total_matches_round5 | PASS |
| legacy_qoy4_total_matches_qoy4_bench | PASS |
| legacy_qoy3_total_matches_round5_baseline | PASS |
| round9_qoi_total_matches_newdata | PASS |
| round9_qoy4_total_matches_newdata | PASS |
| yuva_a_plus_yuv_plus_overhead_matches_total | PASS |
| round9_qoi_per_item_bytes_sha_match_newdata | PASS |
| round9_qoy4_per_item_bytes_sha_match_newdata | PASS |
| verification_core checks/failures | 4881 / 0 |

## 1. 数据集与真实/合成/alpha 变化

| 数据集 | 项数 | 像素 | 真实/合成 | alpha 变化/常量 | A=0% | A=255% | 部分% |
|---|---:|---:|---|---:|---:|---:|---:|
| legacy15 | 15 | 6839496 | 8 / 7 | 13 / 2 | 64.8 | 15.6 | 19.6 |
| round8_alpha | 3 | 13941100 | 3 / 0 | 3 / 0 | 0.3 | 40.1 | 59.6 |
| round9_holdout | 27 | 25316524 | 27 / 0 | 27 / 0 | 55.7 | 11.1 | 33.2 |

## 2. 总字节 / 差 / 每流胜负（严格小于 = WIN）

| 数据集 | RGBA32 候选 B | QOI RGBA B | 差 B | 比值 | W/E/L | YUVA 候选 B | QOY4 B | 差 B | 比值 | W/E/L |
|---|---:|---:|---:|---:|---|---:|---:|---:|---:|---|
| legacy15 | 1615220 | 2792912 | -1177692 | 0.5783 | 12/0/3 | 1086783 | 1291191 | -204408 | 0.8417 | 3/0/12 |
| round8_alpha | 10760269 | 12888896 | -2128627 | 0.8348 | 3/0/0 | 4627646 | 6823870 | -2196224 | 0.6782 | 3/0/0 |
| round9_holdout | 18548666 | 25548046 | -6999380 | 0.7260 | 23/0/4 | 9244546 | 11618036 | -2373490 | 0.7957 | 10/0/17 |
| all_45 | 30924155 | 41229854 | -10305699 | 0.7500 | 38/0/7 | 14958975 | 19733097 | -4774122 | 0.7581 | 16/0/29 |

## 3. alpha 增量（同一样本：QOI RGBA-QOI RGB-only；QOY4-QOY3；候选 YUVA 的 A 平面精确 payload bits）

| 数据集 | QOI alpha Δ B (bpp) | QOY alpha Δ B (bpp) | 候选 YUVA A 平面 B (bpp) | 候选 YUVA YUV 部分 B (bpp) | 候选 A / QOY A |
|---|---:|---:|---:|---:|---:|
| legacy15 | 1536244 (1.7969) | 473789 (0.5542) | 365294 (0.4273) | 721004 (0.8433) | 0.771 |
| round8_alpha | 1257945 (0.7219) | 1066212 (0.6118) | 441232 (0.2532) | 4186316 (2.4023) | 0.414 |
| round9_holdout | 6719894 (2.1235) | 2614386 (0.8261) | 2079402 (0.6571) | 7164266 (2.2639) | 0.795 |
| all_45 | 9514083 (1.6511) | 4154387 (0.7210) | 2885928 (0.5008) | 12071586 (2.0950) | 0.695 |

## 4. 逐项 RGBA32（候选 vs QOI RGBA32；完整 SHA/往返/errors 见 comparison.csv）

| id | set | WxH | alpha min..max | zero% | 候选 B | QOI B | ΔB | 比值 | 判定 | RT |
|---|---|---|---:|---:|---:|---:|---:|---:|---|---|
| real_icon_answer | legacy15 | 96x96 | 0..255 | 77.2 | 2815 | 2994 | -179 | 0.940 | cand_smaller | exact |
| real_icon_ignore | legacy15 | 96x96 | 0..255 | 78.6 | 3273 | 2903 | +370 | 1.127 | cand_larger | exact |
| real_icon_ribbon | legacy15 | 256x256 | 0..255 | 72.9 | 8943 | 8370 | +573 | 1.068 | cand_larger | exact |
| real_icon_family | legacy15 | 256x256 | 0..255 | 75.2 | 10507 | 8937 | +1570 | 1.176 | cand_larger | exact |
| real_icon_tinytile | legacy15 | 284x284 | 0..255 | 61.7 | 22925 | 39387 | -16462 | 0.582 | cand_smaller | exact |
| real_icon_splash | legacy15 | 2480x1200 | 0..255 | 94.7 | 82587 | 180814 | -98227 | 0.457 | cand_smaller | exact |
| real_icon_icecream | legacy15 | 1080x1080 | 0..255 | 52.4 | 322323 | 379861 | -57538 | 0.849 | cand_smaller | exact |
| real_ui_card_paused | legacy15 | 414x260 | 64..255 | 0.0 | 111632 | 130852 | -19220 | 0.853 | cand_smaller | exact |
| syn_text_strip_aa | legacy15 | 1536x384 | 0..255 | 81.5 | 86244 | 103937 | -17693 | 0.830 | cand_smaller | exact |
| syn_alpha_ramp | legacy15 | 1024x512 | 0..255 | 0.0 | 521452 | 891522 | -370070 | 0.585 | cand_smaller | exact |
| syn_alpha_radial | legacy15 | 768x768 | 0..231 | 8.6 | 387490 | 978682 | -591192 | 0.396 | cand_smaller | exact |
| syn_sprite_flat | legacy15 | 512x512 | 0..255 | 46.8 | 17093 | 21201 | -4108 | 0.806 | cand_smaller | exact |
| syn_icon_antialiased | legacy15 | 512x512 | 0..255 | 45.5 | 37223 | 41286 | -4063 | 0.902 | cand_smaller | exact |
| syn_flat_transparent | legacy15 | 256x256 | 0..0 | 100.0 | 354 | 1081 | -727 | 0.327 | cand_smaller | exact |
| syn_flat_semitransparent | legacy15 | 256x256 | 128..128 | 0.0 | 359 | 1085 | -726 | 0.331 | cand_smaller | exact |
| r8win00 | round8_alpha | 1282x721 | 8..255 | 0.0 | 1097302 | 1217277 | -119975 | 0.901 | cand_smaller | exact |
| r8game09 | round8_alpha | 3840x1824 | 0..255 | 0.5 | 4328960 | 5339745 | -1010785 | 0.811 | cand_smaller | exact |
| r8game11 | round8_alpha | 3541x1698 | 0..255 | 0.0 | 5334007 | 6331874 | -997867 | 0.842 | cand_smaller | exact |
| r9a00 | round9_holdout | 1152x2048 | 0..254 | 50.3 | 2767951 | 3691162 | -923211 | 0.750 | cand_smaller | exact |
| r9a01 | round9_holdout | 1152x2048 | 0..254 | 46.2 | 3547808 | 4448813 | -901005 | 0.797 | cand_smaller | exact |
| r9a02 | round9_holdout | 1152x2048 | 0..254 | 36.9 | 3620415 | 4705220 | -1084805 | 0.769 | cand_smaller | exact |
| r9a03 | round9_holdout | 1152x2048 | 0..254 | 57.0 | 2646083 | 3380250 | -734167 | 0.783 | cand_smaller | exact |
| r9a04 | round9_holdout | 30x30 | 0..255 | 37.7 | 1036 | 1054 | -18 | 0.983 | cand_smaller | exact |
| r9a05 | round9_holdout | 30x30 | 0..255 | 39.4 | 693 | 721 | -28 | 0.961 | cand_smaller | exact |
| r9a06 | round9_holdout | 30x30 | 0..255 | 47.7 | 710 | 735 | -25 | 0.966 | cand_smaller | exact |
| r9a07 | round9_holdout | 30x30 | 0..255 | 38.9 | 1006 | 1027 | -21 | 0.980 | cand_smaller | exact |
| r9a08 | round9_holdout | 30x30 | 0..255 | 39.9 | 989 | 987 | +2 | 1.002 | cand_larger | exact |
| r9a09 | round9_holdout | 30x30 | 0..255 | 37.1 | 835 | 846 | -11 | 0.987 | cand_smaller | exact |
| r9a10 | round9_holdout | 30x30 | 0..255 | 40.1 | 894 | 893 | +1 | 1.001 | cand_larger | exact |
| r9a11 | round9_holdout | 30x30 | 0..255 | 34.3 | 717 | 805 | -88 | 0.891 | cand_smaller | exact |
| r9a12 | round9_holdout | 190x38 | 0..255 | 24.8 | 12621 | 17496 | -4875 | 0.721 | cand_smaller | exact |
| r9a13 | round9_holdout | 256x256 | 0..255 | 82.1 | 8137 | 7571 | +566 | 1.075 | cand_larger | exact |
| r9a14 | round9_holdout | 128x128 | 0..255 | 72.7 | 3437 | 3085 | +352 | 1.114 | cand_larger | exact |
| r9a15 | round9_holdout | 176x176 | 0..255 | 90.0 | 3065 | 3318 | -253 | 0.924 | cand_smaller | exact |
| r9a16 | round9_holdout | 176x176 | 0..255 | 73.3 | 2528 | 2663 | -135 | 0.949 | cand_smaller | exact |
| r9a17 | round9_holdout | 50x50 | 0..255 | 71.2 | 995 | 1133 | -138 | 0.878 | cand_smaller | exact |
| r9a18 | round9_holdout | 150x150 | 0..255 | 98.5 | 593 | 691 | -98 | 0.858 | cand_smaller | exact |
| r9a19 | round9_holdout | 72x72 | 0..255 | 84.9 | 1156 | 1313 | -157 | 0.880 | cand_smaller | exact |
| r9a20 | round9_holdout | 1536x1536 | 0..255 | 49.9 | 1589171 | 2556127 | -966956 | 0.622 | cand_smaller | exact |
| r9a21 | round9_holdout | 1536x1536 | 0..255 | 44.4 | 1468375 | 1938922 | -470547 | 0.757 | cand_smaller | exact |
| r9a22 | round9_holdout | 1536x1536 | 0..255 | 42.9 | 2130798 | 3707442 | -1576644 | 0.575 | cand_smaller | exact |
| r9a23 | round9_holdout | 2480x1200 | 0..255 | 96.3 | 121536 | 221664 | -100128 | 0.548 | cand_smaller | exact |
| r9a24 | round9_holdout | 2480x1200 | 0..255 | 94.9 | 154600 | 256574 | -101974 | 0.603 | cand_smaller | exact |
| r9a25 | round9_holdout | 1208x1224 | 0..255 | 1.4 | 116529 | 172793 | -56264 | 0.674 | cand_smaller | exact |
| r9a26 | round9_holdout | 1224x966 | 0..255 | 43.0 | 345988 | 424741 | -78753 | 0.815 | cand_smaller | exact |

## 5. 逐项 YUVA420P（候选 vs QOY4；A 平面 bpp 与 QOY alpha Δ）

| id | set | WxH | zero% | 候选 B | QOY4 B | ΔB | 比值 | 判定 | 候选 A bpp | QOY alphaΔ B | YUV 候选 B | QOY3 B | RT |
|---|---|---|---:|---:|---:|---:|---:|---|---:|---:|---:|---:|---|
| real_icon_answer | legacy15 | 96x96 | 77.2 | 8743 | 4712 | +4031 | 1.855 | cand_larger | 3.4196 | 1740 | 4771 | 2972 | exact |
| real_icon_ignore | legacy15 | 96x96 | 78.6 | 8253 | 4707 | +3546 | 1.753 | cand_larger | 3.1141 | 1854 | 4633 | 2853 | exact |
| real_icon_ribbon | legacy15 | 256x256 | 72.9 | 30016 | 14250 | +15766 | 2.106 | cand_larger | 1.6353 | 5233 | 16587 | 9017 | exact |
| real_icon_family | legacy15 | 256x256 | 75.2 | 35669 | 15913 | +19756 | 2.242 | cand_larger | 1.8984 | 5731 | 20085 | 10182 | exact |
| real_icon_tinytile | legacy15 | 284x284 | 61.7 | 26588 | 23336 | +3252 | 1.139 | cand_larger | 1.0513 | 10966 | 15956 | 12370 | exact |
| real_icon_splash | legacy15 | 2480x1200 | 94.7 | 74747 | 80191 | -5444 | 0.932 | cand_smaller | 0.0648 | 31947 | 50598 | 48244 | exact |
| real_icon_icecream | legacy15 | 1080x1080 | 52.4 | 208574 | 198239 | +10335 | 1.052 | cand_larger | 0.2406 | 18034 | 173458 | 180205 | exact |
| real_ui_card_paused | legacy15 | 414x260 | 0.0 | 56715 | 54175 | +2540 | 1.047 | cand_larger | 0.0057 | 505 | 56605 | 53670 | exact |
| syn_text_strip_aa | legacy15 | 1536x384 | 81.5 | 156723 | 147705 | +9018 | 1.061 | cand_larger | 0.9153 | 59903 | 89204 | 87802 | exact |
| syn_alpha_ramp | legacy15 | 1024x512 | 0.0 | 173419 | 329364 | -155945 | 0.527 | cand_smaller | 1.1783 | 142541 | 96165 | 186823 | exact |
| syn_alpha_radial | legacy15 | 768x768 | 8.6 | 204878 | 339462 | -134584 | 0.604 | cand_smaller | 1.2737 | 175227 | 110941 | 164235 | exact |
| syn_sprite_flat | legacy15 | 512x512 | 46.8 | 57315 | 49430 | +7885 | 1.160 | cand_larger | 0.4290 | 11734 | 43225 | 37696 | exact |
| syn_icon_antialiased | legacy15 | 512x512 | 45.5 | 44794 | 29639 | +15155 | 1.511 | cand_larger | 0.1890 | 8370 | 38570 | 21269 | exact |
| syn_flat_transparent | legacy15 | 256x256 | 100.0 | 168 | 34 | +134 | 4.941 | cand_larger | 0.0041 | 2 | 102 | 32 | exact |
| syn_flat_semitransparent | legacy15 | 256x256 | 0.0 | 181 | 34 | +147 | 5.324 | cand_larger | 0.0056 | 2 | 103 | 32 | exact |
| r8win00 | round8_alpha | 1282x721 | 0.0 | 516689 | 592638 | -75949 | 0.872 | cand_smaller | 0.0053 | 5256 | 516043 | 587382 | exact |
| r8game09 | round8_alpha | 3840x1824 | 0.5 | 1836357 | 2963170 | -1126813 | 0.620 | cand_smaller | 0.2612 | 558426 | 1607639 | 2404744 | exact |
| r8game11 | round8_alpha | 3541x1698 | 0.0 | 2274600 | 3268062 | -993462 | 0.696 | cand_smaller | 0.2820 | 502530 | 2062634 | 2765532 | exact |
| r9a00 | round9_holdout | 1152x2048 | 50.3 | 1252698 | 1611361 | -358663 | 0.777 | cand_smaller | 0.8319 | 236816 | 1007338 | 1374545 | exact |
| r9a01 | round9_holdout | 1152x2048 | 46.2 | 1644726 | 1931666 | -286940 | 0.851 | cand_smaller | 1.0590 | 313454 | 1332378 | 1618212 | exact |
| r9a02 | round9_holdout | 1152x2048 | 36.9 | 1760791 | 2058202 | -297411 | 0.856 | cand_smaller | 1.1076 | 319235 | 1434102 | 1738967 | exact |
| r9a03 | round9_holdout | 1152x2048 | 57.0 | 1172012 | 1522475 | -350463 | 0.770 | cand_smaller | 0.6473 | 174870 | 981076 | 1347605 | exact |
| r9a04 | round9_holdout | 30x30 | 37.7 | 1744 | 922 | +822 | 1.892 | cand_larger | 5.4689 | 312 | 1096 | 610 | exact |
| r9a05 | round9_holdout | 30x30 | 39.4 | 1529 | 598 | +931 | 2.557 | cand_larger | 5.4211 | 292 | 886 | 306 | exact |
| r9a06 | round9_holdout | 30x30 | 47.7 | 1443 | 655 | +788 | 2.203 | cand_larger | 5.4611 | 291 | 796 | 364 | exact |
| r9a07 | round9_holdout | 30x30 | 38.9 | 1573 | 923 | +650 | 1.704 | cand_larger | 5.4044 | 294 | 933 | 629 | exact |
| r9a08 | round9_holdout | 30x30 | 39.9 | 1878 | 922 | +956 | 2.037 | cand_larger | 6.0622 | 309 | 1164 | 613 | exact |
| r9a09 | round9_holdout | 30x30 | 37.1 | 1665 | 726 | +939 | 2.293 | cand_larger | 5.6833 | 321 | 993 | 405 | exact |
| r9a10 | round9_holdout | 30x30 | 40.1 | 1603 | 772 | +831 | 2.076 | cand_larger | 5.1678 | 285 | 989 | 487 | exact |
| r9a11 | round9_holdout | 30x30 | 34.3 | 1209 | 798 | +411 | 1.515 | cand_larger | 5.2389 | 293 | 587 | 505 | exact |
| r9a12 | round9_holdout | 190x38 | 24.8 | 11497 | 10433 | +1064 | 1.102 | cand_larger | 5.3127 | 4596 | 6670 | 5837 | exact |
| r9a13 | round9_holdout | 256x256 | 82.1 | 17029 | 8775 | +8254 | 1.941 | cand_larger | 1.4066 | 4261 | 5473 | 4514 | exact |
| r9a14 | round9_holdout | 128x128 | 72.7 | 7645 | 4971 | +2674 | 1.538 | cand_larger | 2.4970 | 2032 | 2499 | 2939 | exact |
| r9a15 | round9_holdout | 176x176 | 90.0 | 6077 | 4428 | +1649 | 1.372 | cand_larger | 0.9459 | 1776 | 2382 | 2652 | exact |
| r9a16 | round9_holdout | 176x176 | 73.3 | 4665 | 4023 | +642 | 1.160 | cand_larger | 0.7555 | 1532 | 1707 | 2491 | exact |
| r9a17 | round9_holdout | 50x50 | 71.2 | 1520 | 1186 | +334 | 1.282 | cand_larger | 4.5108 | 963 | 78 | 223 | exact |
| r9a18 | round9_holdout | 150x150 | 98.5 | 836 | 524 | +312 | 1.595 | cand_larger | 0.2496 | 492 | 102 | 32 | exact |
| r9a19 | round9_holdout | 72x72 | 84.9 | 2891 | 2098 | +793 | 1.378 | cand_larger | 2.6036 | 916 | 1171 | 1182 | exact |
| r9a20 | round9_holdout | 1536x1536 | 49.9 | 796363 | 1038315 | -241952 | 0.767 | cand_smaller | 0.7124 | 354992 | 586240 | 683323 | exact |
| r9a21 | round9_holdout | 1536x1536 | 44.4 | 724925 | 1020501 | -295576 | 0.710 | cand_smaller | 0.4404 | 233936 | 595013 | 786565 | exact |
| r9a22 | round9_holdout | 1536x1536 | 42.9 | 1174446 | 1521217 | -346771 | 0.772 | cand_smaller | 1.2379 | 595739 | 809328 | 925478 | exact |
| r9a23 | round9_holdout | 2480x1200 | 96.3 | 85571 | 106537 | -20966 | 0.803 | cand_smaller | 0.0527 | 25953 | 65944 | 80584 | exact |
| r9a24 | round9_holdout | 2480x1200 | 94.9 | 93745 | 126400 | -32655 | 0.742 | cand_smaller | 0.0419 | 26779 | 78116 | 99621 | exact |
| r9a25 | round9_holdout | 1208x1224 | 1.4 | 206364 | 201684 | +4680 | 1.023 | cand_larger | 0.5358 | 89359 | 107295 | 112325 | exact |
| r9a26 | round9_holdout | 1224x966 | 43.0 | 268101 | 436924 | -168823 | 0.614 | cand_smaller | 0.8671 | 224288 | 139911 | 212636 | exact |

## 6. 输给上游的流（硬约束未过）

### RGBA32 候选 > QOI RGBA32（7 条）

| id | set | group | WxH | 候选 B | QOI B | ΔB | 比值 |
|---|---|---|---|---:|---:|---:|---:|
| real_icon_ignore | legacy15 | real_system_asset | 96x96 | 3273 | 2903 | +370 | 1.127 |
| real_icon_ribbon | legacy15 | real_system_asset | 256x256 | 8943 | 8370 | +573 | 1.069 |
| real_icon_family | legacy15 | real_system_asset | 256x256 | 10507 | 8937 | +1570 | 1.176 |
| r9a08 | round9_holdout | new_sprite_small | 30x30 | 989 | 987 | +2 | 1.002 |
| r9a10 | round9_holdout | new_sprite_small | 30x30 | 894 | 893 | +1 | 1.001 |
| r9a13 | round9_holdout | new_sysres_alpha | 256x256 | 8137 | 7571 | +566 | 1.075 |
| r9a14 | round9_holdout | new_sysres_alpha | 128x128 | 3437 | 3085 | +352 | 1.114 |

### YUVA420P 候选 > QOY4（29 条）

| id | set | group | WxH | 候选 B | QOY4 B | ΔB | 比值 |
|---|---|---|---|---:|---:|---:|---:|
| real_icon_answer | legacy15 | real_system_asset | 96x96 | 8743 | 4712 | +4031 | 1.855 |
| real_icon_ignore | legacy15 | real_system_asset | 96x96 | 8253 | 4707 | +3546 | 1.753 |
| real_icon_ribbon | legacy15 | real_system_asset | 256x256 | 30016 | 14250 | +15766 | 2.106 |
| real_icon_family | legacy15 | real_system_asset | 256x256 | 35669 | 15913 | +19756 | 2.241 |
| real_icon_tinytile | legacy15 | real_system_asset | 284x284 | 26588 | 23336 | +3252 | 1.139 |
| real_icon_icecream | legacy15 | real_system_asset | 1080x1080 | 208574 | 198239 | +10335 | 1.052 |
| real_ui_card_paused | legacy15 | real_system_asset | 414x260 | 56715 | 54175 | +2540 | 1.047 |
| syn_text_strip_aa | legacy15 | synthetic | 1536x384 | 156723 | 147705 | +9018 | 1.061 |
| syn_sprite_flat | legacy15 | synthetic | 512x512 | 57315 | 49430 | +7885 | 1.159 |
| syn_icon_antialiased | legacy15 | synthetic | 512x512 | 44794 | 29639 | +15155 | 1.511 |
| syn_flat_transparent | legacy15 | synthetic | 256x256 | 168 | 34 | +134 | 4.941 |
| syn_flat_semitransparent | legacy15 | synthetic | 256x256 | 181 | 34 | +147 | 5.324 |
| r9a04 | round9_holdout | new_sprite_small | 30x30 | 1744 | 922 | +822 | 1.891 |
| r9a05 | round9_holdout | new_sprite_small | 30x30 | 1529 | 598 | +931 | 2.557 |
| r9a06 | round9_holdout | new_sprite_small | 30x30 | 1443 | 655 | +788 | 2.203 |
| r9a07 | round9_holdout | new_sprite_small | 30x30 | 1573 | 923 | +650 | 1.704 |
| r9a08 | round9_holdout | new_sprite_small | 30x30 | 1878 | 922 | +956 | 2.037 |
| r9a09 | round9_holdout | new_sprite_small | 30x30 | 1665 | 726 | +939 | 2.293 |
| r9a10 | round9_holdout | new_sprite_small | 30x30 | 1603 | 772 | +831 | 2.076 |
| r9a11 | round9_holdout | new_sprite_small | 30x30 | 1209 | 798 | +411 | 1.515 |
| r9a12 | round9_holdout | new_logo_small | 190x38 | 11497 | 10433 | +1064 | 1.102 |
| r9a13 | round9_holdout | new_sysres_alpha | 256x256 | 17029 | 8775 | +8254 | 1.941 |
| r9a14 | round9_holdout | new_sysres_alpha | 128x128 | 7645 | 4971 | +2674 | 1.538 |
| r9a15 | round9_holdout | new_sysres_alpha | 176x176 | 6077 | 4428 | +1649 | 1.372 |
| r9a16 | round9_holdout | new_sysres_alpha | 176x176 | 4665 | 4023 | +642 | 1.160 |
| r9a17 | round9_holdout | new_sysres_alpha | 50x50 | 1520 | 1186 | +334 | 1.282 |
| r9a18 | round9_holdout | new_sysres_alpha | 150x150 | 836 | 524 | +312 | 1.595 |
| r9a19 | round9_holdout | new_sysres_alpha | 72x72 | 2891 | 2098 | +793 | 1.378 |
| r9a25 | round9_holdout | new_sysapps_alpha | 1208x1224 | 206364 | 201684 | +4680 | 1.023 |
