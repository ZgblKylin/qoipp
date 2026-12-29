# QNC3 v2 语法定向消融（14 manifests / 762 项）

基线：c99ref16（ref16）；上游 third_party/qoi.h（RGB/RGBA）与 qoy.h（I420/YUVA）。A 结果复用 results/bench/*.v2.tsv；B/C/A_b2r_open/B_b2r_open 新测，仅编码 QN（BENCH_SKIP_UPSTREAM=1，回环逐项校验）。

变体定义：
- **A**：当前 v2（tag12=HALF_FIXED 替换 SPARSE2；ESC3=tag15 保留；sparse group + A 快捷码 + am3 严格 + B2R 当前计费）。
- **B**：HALF_FIXED 改用 tag15（替换 ESC3），保留 SPARSE2=tag12 与 ESC2=13/ESC4=14；其余同 A。
- **C**：不引入 HALF_FIXED（SPARSE2=tag12、ESC3=tag15 恢复 v1），仅 sparse group + A 子头 + am3 + B2R。
- **D1**：HALF_FIXED 改用 tag14（替换 ESC4），保留 SPARSE2=tag12、ESC2=13、ESC3=15；其余同 A（检验 ESC3/ESC4 谁让位）。
- **A_b2r_open**：A，但 B2R 挂起 RUN 1B 仅当 !rq_open 计费。
- **B_b2r_open**：B，但 B2R 同上。

Errors: 0

## 1 逐布局总字节与胜负

| 变体 | 布局 | 项数 | 变体 B | vs ref16 | <ref16/平/负 | vs 上游 | <上游/平/负 |
|---|---|---:|---:|---:|---|---:|---|
| A | rgb24 | 71 | 393,376,006 | -1.3384% | 64/0/7 | -23.2678% | 71/0/0 |
| A | rgba32 | 185 | 45,978,985 | -1.5142% | 98/6/81 | -27.1235% | 185/0/0 |
| A | i420 | 350 | 680,743,763 | -1.4663% | 329/0/21 | -16.7188% | 349/0/1 |
| A | yuva420p | 156 | 26,046,187 | -1.4574% | 111/6/39 | -23.9589% | 150/1/5 |
| **A** | **all** | 762 | 1,146,144,941 | **-1.4241%** | 602/12/148 | **-19.7045%** | 755/1/6 |
| B | rgb24 | 71 | 393,336,133 | -1.3484% | 71/0/0 | -23.2756% | 71/0/0 |
| B | rgba32 | 185 | 45,955,079 | -1.5654% | 120/12/53 | -27.1614% | 185/0/0 |
| B | i420 | 350 | 682,358,652 | -1.2325% | 347/0/3 | -16.5213% | 350/0/0 |
| B | yuva420p | 156 | 26,041,471 | -1.4753% | 149/7/0 | -23.9726% | 151/0/5 |
| **B** | **all** | 762 | 1,147,691,335 | **-1.2911%** | 687/19/56 | **-19.5962%** | 757/0/5 |
| C | rgb24 | 71 | 398,461,350 | -0.0630% | 64/0/7 | -22.2759% | 71/0/0 |
| C | rgba32 | 185 | 46,668,862 | -0.0365% | 91/17/77 | -26.0300% | 184/1/0 |
| C | i420 | 350 | 690,022,883 | -0.1232% | 332/18/0 | -15.5836% | 350/0/0 |
| C | yuva420p | 156 | 26,340,610 | -0.3435% | 147/9/0 | -23.0993% | 147/0/9 |
| **C** | **all** | 762 | 1,161,493,705 | **-0.1040%** | 634/44/84 | **-18.6293%** | 752/1/9 |
| D1 | rgb24 | 71 | 393,336,133 | -1.3484% | 71/0/0 | -23.2756% | 71/0/0 |
| D1 | rgba32 | 185 | 45,955,079 | -1.5654% | 120/12/53 | -27.1614% | 185/0/0 |
| D1 | i420 | 350 | 682,978,479 | -1.1428% | 344/0/6 | -16.4454% | 350/0/0 |
| D1 | yuva420p | 156 | 26,029,756 | -1.5196% | 149/7/0 | -24.0068% | 149/0/7 |
| **D1** | **all** | 762 | 1,148,299,447 | **-1.2388%** | 684/19/59 | **-19.5536%** | 755/0/7 |
| A_b2r_open | rgb24 | 71 | 393,390,725 | -1.3347% | 64/0/7 | -23.2649% | 71/0/0 |
| A_b2r_open | rgba32 | 185 | 45,972,968 | -1.5271% | 103/7/75 | -27.1330% | 185/0/0 |
| A_b2r_open | i420 | 350 | 680,743,763 | -1.4663% | 329/0/21 | -16.7188% | 349/0/1 |
| A_b2r_open | yuva420p | 156 | 26,046,187 | -1.4574% | 111/6/39 | -23.9589% | 150/1/5 |
| **A_b2r_open** | **all** | 762 | 1,146,153,643 | **-1.4234%** | 607/13/142 | **-19.7039%** | 755/1/6 |
| B_b2r_open | rgb24 | 71 | 393,350,086 | -1.3449% | 71/0/0 | -23.2729% | 71/0/0 |
| B_b2r_open | rgba32 | 185 | 45,948,774 | -1.5789% | 151/16/18 | -27.1714% | 185/0/0 |
| B_b2r_open | i420 | 350 | 682,358,652 | -1.2325% | 347/0/3 | -16.5213% | 350/0/0 |
| B_b2r_open | yuva420p | 156 | 26,041,471 | -1.4753% | 149/7/0 | -23.9726% | 151/0/5 |
| **B_b2r_open** | **all** | 762 | 1,147,698,983 | **-1.2905%** | 718/23/21 | **-19.5957%** | 757/0/5 |

## 2 BearSheet / 目标清单

| 变体 | bear_i420 | bear_yuva | bear_rgba | bear_yuva vs ref16 | i420_full320 vs ref16 | yuva_full119 vs ref16 | yuva_full119 <上游 |
|---|---:|---:|---:|---:|---:|---:|---:|
| A | 171,127 | 226,846 | 265,207 | +2.4667% | -1.4560% | -1.4572% | 114/119 (平1 负4) |
| B | 167,950 | 220,013 | 264,915 | -0.6197% | -1.2257% | -1.4009% | 115/119 (平0 负4) |
| C | 168,826 | 220,939 | 265,530 | -0.2015% | -0.1216% | -0.3004% | 112/119 (平0 负7) |
| D1 | 167,870 | 219,933 | 264,915 | -0.6559% | -1.1325% | -1.4598% | 114/119 (平0 负5) |
| A_b2r_open | 171,127 | 226,846 | 264,811 | +2.4667% | -1.4560% | -1.4572% | 114/119 (平1 负4) |
| B_b2r_open | 167,950 | 220,013 | 264,499 | -0.6197% | -1.2257% | -1.4009% | 115/119 (平0 负4) |

## 3 变体相对 ref16 的失败项（按 delta 降序，最多 12 条）

### A（胜/平/负：602/12/148）
- r8screen08 (i420_full320/screen): v=1036184 ref16=1027142 up=1762379 Δref=+9042
- r13n00 (bear_yuva/character_sheet): v=226846 ref16=221385 up=228958 Δref=+5461
- r8screen11 (rgb_full59/ui_screen): v=1337985 ref16=1333848 up=1647739 Δref=+4137
- r8screen10 (rgb_strat/ui_screen): v=1323164 ref16=1319089 up=1630953 Δref=+4075
- r8screen10 (rgb_full59/ui_screen): v=1323164 ref16=1319089 up=1630953 Δref=+4075
- r8screen15 (rgb_full59/ui_screen): v=1378837 ref16=1375334 up=1701704 Δref=+3503
- r8screen09 (rgb_full59/ui_screen): v=1350879 ref16=1347411 up=1669749 Δref=+3468
- r13n00 (bear_i420/character_sheet): v=171127 ref16=169039 up=170480 Δref=+2088
- r9a25 (yuva_full119/r9_alpha): v=97571 ref16=95587 up=201684 Δref=+1984
- r8screen08 (rgb_strat/ui_screen): v=887630 ref16=885750 up=1085359 Δref=+1880
- r8screen08 (rgb_full59/ui_screen): v=887630 ref16=885750 up=1085359 Δref=+1880
- r10a60 (yuva_strat/new_ui_logo): v=30723 ref16=28963 up=36779 Δref=+1760

### B（胜/平/负：687/19/56）
- hphoto19 (i420_full320/photo): v=4704294 ref16=4696130 up=5264503 Δref=+8164
- win13 (i420_full320/window): v=392143 ref16=387163 up=491327 Δref=+4980
- r8photo14 (i420_full320/photo): v=2491877 ref16=2487355 up=2524252 Δref=+4522
- r10a23 (rgba_full148/new_char_expressions): v=296987 ref16=296796 up=301812 Δref=+191
- r10a10 (rgba_full148/new_char_expressions): v=288679 ref16=288494 up=293299 Δref=+185
- r10a06 (rgba_strat/new_char_expressions): v=292565 ref16=292410 up=297287 Δref=+155
- r10a06 (rgba_full148/new_char_expressions): v=292565 ref16=292410 up=297287 Δref=+155
- r10a07 (rgba_full148/new_char_expressions): v=299562 ref16=299411 up=305926 Δref=+151
- r10a11 (rgba_full148/new_char_expressions): v=295061 ref16=294911 up=299791 Δref=+150
- r10a27 (rgba_full148/new_char_expressions): v=297270 ref16=297121 up=302043 Δref=+149
- r10a02 (rgba_full148/new_char_expressions): v=299337 ref16=299205 up=305304 Δref=+132
- r10a04 (rgba_full148/new_char_expressions): v=293527 ref16=293401 up=298730 Δref=+126

### C（胜/平/负：634/44/84）
- r8screen11 (rgb_full59/ui_screen): v=1334331 ref16=1333848 up=1647739 Δref=+483
- r8screen10 (rgb_strat/ui_screen): v=1319561 ref16=1319089 up=1630953 Δref=+472
- r8screen10 (rgb_full59/ui_screen): v=1319561 ref16=1319089 up=1630953 Δref=+472
- r13n00 (bear_rgba/character_sheet): v=265530 ref16=265089 up=287187 Δref=+441
- r10a09 (rgba_full148/new_char_expressions): v=298922 ref16=298523 up=303768 Δref=+399
- r10a18 (rgba_full148/new_char_expressions): v=297634 ref16=297247 up=303290 Δref=+387
- r10a07 (rgba_full148/new_char_expressions): v=299793 ref16=299411 up=305926 Δref=+382
- r10a10 (rgba_full148/new_char_expressions): v=288875 ref16=288494 up=293299 Δref=+381
- r10a17 (rgba_full148/new_char_expressions): v=300416 ref16=300058 up=306162 Δref=+358
- r10a11 (rgba_full148/new_char_expressions): v=295268 ref16=294911 up=299791 Δref=+357
- r10a01 (rgba_full148/new_char_expressions): v=304116 ref16=303760 up=309633 Δref=+356
- r10a04 (rgba_full148/new_char_expressions): v=293756 ref16=293401 up=298730 Δref=+355

### D1（胜/平/负：684/19/59）
- r8photo19 (i420_full320/photo): v=13916247 ref16=13849819 up=15745607 Δref=+66428
- photo11 (i420_full320/photo): v=7608361 ref16=7545043 up=8135239 Δref=+63318
- r8photo22 (i420_full320/photo): v=12751408 ref16=12724493 up=14211341 Δref=+26915
- photo14 (i420_full320/photo): v=6923039 ref16=6911568 up=7481548 Δref=+11471
- r8photo20 (i420_full320/photo): v=4155913 ref16=4149486 up=4748683 Δref=+6427
- hphoto21 (i420_full320/photo): v=7003581 ref16=7003380 up=7513194 Δref=+201
- r10a23 (rgba_full148/new_char_expressions): v=296987 ref16=296796 up=301812 Δref=+191
- r10a10 (rgba_full148/new_char_expressions): v=288679 ref16=288494 up=293299 Δref=+185
- r10a06 (rgba_strat/new_char_expressions): v=292565 ref16=292410 up=297287 Δref=+155
- r10a06 (rgba_full148/new_char_expressions): v=292565 ref16=292410 up=297287 Δref=+155
- r10a07 (rgba_full148/new_char_expressions): v=299562 ref16=299411 up=305926 Δref=+151
- r10a11 (rgba_full148/new_char_expressions): v=295061 ref16=294911 up=299791 Δref=+150

### A_b2r_open（胜/平/负：607/13/142）
- r8screen08 (i420_full320/screen): v=1036184 ref16=1027142 up=1762379 Δref=+9042
- r13n00 (bear_yuva/character_sheet): v=226846 ref16=221385 up=228958 Δref=+5461
- r8screen11 (rgb_full59/ui_screen): v=1337593 ref16=1333848 up=1647739 Δref=+3745
- r8screen10 (rgb_strat/ui_screen): v=1322742 ref16=1319089 up=1630953 Δref=+3653
- r8screen10 (rgb_full59/ui_screen): v=1322742 ref16=1319089 up=1630953 Δref=+3653
- r8screen15 (rgb_full59/ui_screen): v=1378632 ref16=1375334 up=1701704 Δref=+3298
- r8screen09 (rgb_full59/ui_screen): v=1350641 ref16=1347411 up=1669749 Δref=+3230
- r13n00 (bear_i420/character_sheet): v=171127 ref16=169039 up=170480 Δref=+2088
- r9a25 (yuva_full119/r9_alpha): v=97571 ref16=95587 up=201684 Δref=+1984
- r10a60 (yuva_strat/new_ui_logo): v=30723 ref16=28963 up=36779 Δref=+1760
- r10a60 (yuva_full119/new_ui_logo): v=30723 ref16=28963 up=36779 Δref=+1760
- r8screen08 (rgb_strat/ui_screen): v=887413 ref16=885750 up=1085359 Δref=+1663

### B_b2r_open（胜/平/负：718/23/21）
- hphoto19 (i420_full320/photo): v=4704294 ref16=4696130 up=5264503 Δref=+8164
- win13 (i420_full320/window): v=392143 ref16=387163 up=491327 Δref=+4980
- r8photo14 (i420_full320/photo): v=2491877 ref16=2487355 up=2524252 Δref=+4522
- r10u01 (rgba_full148/new_sysui_fresh): v=6603 ref16=6566 up=17407 Δref=+37
- real_icon_ignore (rgba_full148/ui_icon_line): v=2616 ref16=2591 up=2903 Δref=+25
- real_icon_ribbon (rgba_full148/ui_icon_ribbon): v=7368 ref16=7345 up=8370 Δref=+23
- r9a14 (rgba_full148/r9_alpha): v=2857 ref16=2836 up=3085 Δref=+21
- r10u12 (rgba_full148/new_sysui_fresh): v=5191 ref16=5181 up=6552 Δref=+10
- r11a14 (rgba_strat/c256): v=41417 ref16=41408 up=58839 Δref=+9
- r11a14 (rgba_full148/c256): v=41417 ref16=41408 up=58839 Δref=+9
- r10u07 (rgba_strat/new_sysui_fresh): v=5608 ref16=5600 up=52527 Δref=+8
- r10u07 (rgba_full148/new_sysui_fresh): v=5608 ref16=5600 up=52527 Δref=+8

## 4 变体相对上游的失败项

### A（胜/平/负：755/1/6）
- real_icon_family (yuva_strat/ui_icon_color): v=17302 up=15913 ref16=16031 Δup=+1389
- real_icon_family (yuva_full119/ui_icon_color): v=17302 up=15913 ref16=16031 Δup=+1389
- r13n00 (bear_i420/character_sheet): v=171127 up=170480 ref16=169039 Δup=+647
- r10a52 (yuva_full119/new_reaction_small): v=9118 up=8629 ref16=9237 Δup=+489
- r10a37 (yuva_full119/new_reaction_small): v=10914 up=10876 ref16=11139 Δup=+38
- r10a41 (yuva_full119/new_reaction_small): v=8286 up=8264 ref16=8408 Δup=+22

### B（胜/平/负：757/0/5）
- r10a52 (yuva_full119/new_reaction_small): v=9016 up=8629 ref16=9237 Δup=+387
- r10a37 (yuva_full119/new_reaction_small): v=10977 up=10876 ref16=11139 Δup=+101
- real_icon_family (yuva_strat/ui_icon_color): v=15933 up=15913 ref16=16031 Δup=+20
- real_icon_family (yuva_full119/ui_icon_color): v=15933 up=15913 ref16=16031 Δup=+20
- r10a44 (yuva_full119/new_reaction_small): v=12212 up=12196 ref16=12547 Δup=+16

### C（胜/平/负：752/1/9）
- r10a52 (yuva_full119/new_reaction_small): v=9225 up=8629 ref16=9237 Δup=+596
- r10a44 (yuva_full119/new_reaction_small): v=12540 up=12196 ref16=12547 Δup=+344
- r10a37 (yuva_full119/new_reaction_small): v=11130 up=10876 ref16=11139 Δup=+254
- r10a41 (yuva_full119/new_reaction_small): v=8401 up=8264 ref16=8408 Δup=+137
- r10a42 (yuva_strat/new_reaction_small): v=13348 up=13244 ref16=13349 Δup=+104
- r10a42 (yuva_full119/new_reaction_small): v=13348 up=13244 ref16=13349 Δup=+104
- real_icon_family (yuva_strat/ui_icon_color): v=16006 up=15913 ref16=16031 Δup=+93
- real_icon_family (yuva_full119/ui_icon_color): v=16006 up=15913 ref16=16031 Δup=+93
- r10a33 (yuva_full119/new_reaction_small): v=8396 up=8392 ref16=8406 Δup=+4

### D1（胜/平/负：755/0/7）
- r10a52 (yuva_full119/new_reaction_small): v=9046 up=8629 ref16=9237 Δup=+417
- r10a37 (yuva_full119/new_reaction_small): v=10955 up=10876 ref16=11139 Δup=+79
- real_icon_family (yuva_strat/ui_icon_color): v=15936 up=15913 ref16=16031 Δup=+23
- real_icon_family (yuva_full119/ui_icon_color): v=15936 up=15913 ref16=16031 Δup=+23
- r10a44 (yuva_full119/new_reaction_small): v=12210 up=12196 ref16=12547 Δup=+14
- r10a42 (yuva_strat/new_reaction_small): v=13247 up=13244 ref16=13349 Δup=+3
- r10a42 (yuva_full119/new_reaction_small): v=13247 up=13244 ref16=13349 Δup=+3

### A_b2r_open（胜/平/负：755/1/6）
- real_icon_family (yuva_strat/ui_icon_color): v=17302 up=15913 ref16=16031 Δup=+1389
- real_icon_family (yuva_full119/ui_icon_color): v=17302 up=15913 ref16=16031 Δup=+1389
- r13n00 (bear_i420/character_sheet): v=171127 up=170480 ref16=169039 Δup=+647
- r10a52 (yuva_full119/new_reaction_small): v=9118 up=8629 ref16=9237 Δup=+489
- r10a37 (yuva_full119/new_reaction_small): v=10914 up=10876 ref16=11139 Δup=+38
- r10a41 (yuva_full119/new_reaction_small): v=8286 up=8264 ref16=8408 Δup=+22

### B_b2r_open（胜/平/负：757/0/5）
- r10a52 (yuva_full119/new_reaction_small): v=9016 up=8629 ref16=9237 Δup=+387
- r10a37 (yuva_full119/new_reaction_small): v=10977 up=10876 ref16=11139 Δup=+101
- real_icon_family (yuva_strat/ui_icon_color): v=15933 up=15913 ref16=16031 Δup=+20
- real_icon_family (yuva_full119/ui_icon_color): v=15933 up=15913 ref16=16031 Δup=+20
- r10a44 (yuva_full119/new_reaction_small): v=12212 up=12196 ref16=12547 Δup=+16

## 5 B2R 挂起 RUN 计费：当前 vs 仅 !rq_open

### A vs A_b2r_open
- rgb24: 393,376,006 → 393,390,725 (+14719 B, +0.0037%); open胜/平/负 = 20/2/49
  - 变化项: rgb_full59/r8game09(-1229), rgb_strat/r8game09(-1229), rgb_full59/r8game05(-1068), rgb_full59/r8game01(-711), rgb_full59/r8game07(-624), rgb_full59/r8screen10(-422), rgb_strat/r8screen10(-422), rgb_full59/r8screen11(-392), rgb_full59/r8screen14(-389), rgb_full59/r8screen12(-291), rgb_full59/r8screen09(-238), rgb_full59/r8screen08(-217), rgb_strat/r8screen08(-217), rgb_full59/r8screen15(-205), rgb_full59/r8screen00(-166), rgb_full59/r8win00(-25), rgb_strat/r8win00(-25), rgb_full59/r8win01(-4), rgb_strat/r8win01(-4), rgb_full59/r8photo03(-2), rgb_full59/r8screen03(+9), rgb_full59/r8photo04(+10), rgb_full59/r8photo19(+14), rgb_full59/r8win02(+14), rgb_full59/r8photo02(+19)
- rgba32: 45,978,985 → 45,972,968 (-6017 B, -0.0131%); open胜/平/负 = 80/57/48
  - 变化项: rgba_full148/r8game09(-1538), bear_rgba/r13n00(-396), rgba_full148/r10a27(-304), rgba_full148/r10a09(-300), rgba_full148/r10a25(-291), rgba_full148/r10a07(-286), rgba_full148/r10a17(-281), rgba_full148/r10a23(-272), rgba_full148/r10a02(-270), rgba_full148/r10a22(-270), rgba_full148/r10a03(-264), rgba_full148/r10a01(-257), rgba_full148/r10a00(-254), rgba_full148/r10a05(-254), rgba_strat/r10a00(-254), rgba_full148/r10a10(-250), rgba_full148/r10a16(-246), rgba_full148/r10a13(-245), rgba_full148/r10a06(-242), rgba_full148/r10a18(-242), rgba_strat/r10a06(-242), rgba_full148/r10a11(-240), rgba_full148/r10a08(-235), rgba_full148/r10a12(-235), rgba_strat/r10a12(-235)
- all: 1,146,144,941 → 1,146,153,643 (+8702 B, +0.0008%)

### B vs B_b2r_open
- rgb24: 393,336,133 → 393,350,086 (+13953 B, +0.0035%); open胜/平/负 = 20/2/49
  - 变化项: rgb_full59/r8game09(-1250), rgb_strat/r8game09(-1250), rgb_full59/r8game05(-1068), rgb_full59/r8game01(-713), rgb_full59/r8game07(-626), rgb_full59/r8screen11(-573), rgb_full59/r8screen10(-565), rgb_strat/r8screen10(-565), rgb_full59/r8screen09(-385), rgb_full59/r8screen14(-368), rgb_full59/r8screen12(-326), rgb_full59/r8screen15(-314), rgb_full59/r8screen08(-211), rgb_strat/r8screen08(-211), rgb_full59/r8screen00(-167), rgb_full59/r8win00(-26), rgb_strat/r8win00(-26), rgb_full59/r8win01(-4), rgb_strat/r8win01(-4), rgb_full59/r8photo03(-2), rgb_full59/r8photo04(+10), rgb_full59/r8screen03(+10), rgb_full59/r8photo19(+14), rgb_full59/r8win02(+14), rgb_full59/r8photo02(+19)
- rgba32: 45,955,079 → 45,948,774 (-6305 B, -0.0137%); open胜/平/负 = 92/36/57
  - 变化项: rgba_full148/r8game09(-1559), bear_rgba/r13n00(-416), rgba_full148/r10a09(-301), rgba_full148/r10a25(-291), rgba_full148/r10a27(-290), rgba_full148/r10a07(-289), rgba_full148/r10a01(-286), rgba_full148/r10a22(-279), rgba_full148/r10a10(-272), rgba_full148/r10a02(-271), rgba_full148/r10a18(-270), rgba_full148/r10a23(-267), rgba_full148/r10a17(-266), rgba_full148/r10a03(-262), rgba_full148/r10a05(-261), rgba_full148/r10a16(-261), rgba_full148/r10a13(-253), rgba_full148/r10a00(-251), rgba_strat/r10a00(-251), rgba_full148/r10a08(-238), rgba_full148/r10a15(-235), rgba_full148/r10a11(-234), rgba_full148/r10a12(-234), rgba_strat/r10a12(-234), rgba_full148/r10a06(-229)
- all: 1,147,691,335 → 1,147,698,983 (+7648 B, +0.0007%)

## 6 结论、D 方案与推荐

### 6.1 方案对比结论

- **A（当前 v2）**：总字节最小 **−1.4241%** vs ref16；但 BearSheet 三项相对 ref16 均回退（bear_i420 +1.2352%、bear_yuva +2.4667%、bear_rgba +0.0445%），bear_* 相对上游仅 2/3（bear_i420 171,127 > 170,480）；逐项 602/12/148，vs 上游 755/1/6；YUVA full119 114/119。
- **B（HALF_FIXED=tag15 替换 ESC3，保留 SPARSE2=tag12）**：总字节 −1.2911% vs ref16（比 A 多 1,546,394 B，约 +0.135% of ref16）；四布局均 < ref16，**逐项 687/19/56**，vs 上游 **757/0/5**；**BearSheet 全部修复**：bear_i420 −0.65%、bear_yuva −0.62%、bear_rgba −0.07%，bear_* 3/3 胜上游；YUVA full119 115/119（仅 r10a52 +387、r10a37 +101、real_icon_family +20、r10a44 +16 vs 上游）；I420 相对 ref16 降至 −1.2325%（ESC3 让位的代价：i420_full320 −1.2257%，3 项回退：hphoto19 +8164、win13 +4980、r8photo14 +4522）。
- **C（无 HALF_FIXED，仅 sparse/A/am3/B2R）**：总字节 −0.1040% vs ref16，证明 sparse group + A 快捷码 + am3 + B2R 的净收益仅约 −0.10%；HALF_FIXED 是本轮字节收益主体（A−C ≈ −1.32%）。C 的 YUVA full119 112/119（比 ref16 的 112 持平）、BearSheet 仍基本回到 ref16 附近。
- **D1（HALF_FIXED=tag14 替换 ESC4，保留 SPARSE2 与 ESC3）**：总字节 −1.2388% vs ref16（比 B 更差 608,112 B），I420 −1.1428%（最差），YUVA −1.5196%（略优于 B 但 full119 仅 114/119）；说明 ESC4 比 ESC3 更不该让位。
- **B2R 计费**：见 §5；当前计费（所有采纳后仍挂起 RUN 的候选 +1B）相对“仅 !rq_open 计费”：A 的 RGBA −6,017 B（open 更好）但 RGB +14,719 B（open 更差），合计 open 多 8,702 B；B 的 RGBA −6,305 B、RGB +13,953 B，合计 open 多 7,648 B。open-only 会显著减少 RGBA 失败项（A: 98/6/81→103/7/75；B: 120/12/53→151/16/18）并增加 RGBA 胜项，但 RGB 多 49 项变差；按逐项胜负 open-only 更优。

### 6.2 D：为什么 115/119 仍差 4 条，以及最小语法增益建议

- B 已经实现了“稀疏组头 + 2 个块内 SPARSE2-like 数据”的组合：稀疏组 sub=1/2 选中的块仍可用 tag12=SPARSE2（以及 tag15=HALF_FIXED、ESC2/ESC4 等）；这正是 B 相比 A 修复 BearSheet（恢复 SPARSE2 对 c=2/w>4 块的 3B 编码）并让 real_icon_family 从 +1389 降到 +20 的原因。
- 剩余 4 条 YUVA full119 失败（r10a52 +387、r10a37 +101、real_icon_family +20、r10a44 +16 vs 上游）已无法靠 tag 分配再腾挪：tag 0..15 无空闲（13=ESC2、14=ESC4、15=ESC3/最高 HALF 取舍已测）；去掉 ESC4(D1) 或 ESC3(B) 都伤 I420/全量；稀疏组 sub=2 的信息量（kind 2b + sub 判别 3b + achg 1b + 2×idx 4b + 2×field 10b）已超过 2 B 头容量，sub=1 已是 2 B，sub=2 已是 3 B，sub=3/4 头不优于 normal 4 B。
- 最小语法增益候选（未在本次 15–20 min 内实现/实测，供 lead 决定）：复用 A 子头 **am=1 的空闲码 `0x09`** 为 **A-UP-zero + 1 个 am=0 单槽快捷码**（共 2 B 头：0x09 + am0 code，随后该槽块载荷；未覆盖槽保持 A-UP-zero 语义）。当前编码器遇到“A 大部分等于上行、仅 1 槽例外”的组会走 am=2（3 B 头 + 4 槽字段），该模式可省 1 B/组且不改动 am=0/am=3 现有语义；预期主要影响 r10a52/r10a37/r10a44 类 alpha 图标，需实现后以 762 项实测确认（可能仍不足以全修 +387 B 的 r10a52）。
- 备选：为 YUVA 增加 am=1 `0x09` 的 k≤1 例外，或把 `am=0` 的 16 项表牺牲一个低频 tag 换成 ESC2/ESC3 以覆盖 k=1 的 escape 槽；均需新测试与 spec 同步，不建议在未验证前冻结。

### 6.3 推荐

- **若以压缩率全集硬闸门（bear_* 3/3、四布局严格小、逐项胜数）为优先：选 B_b2r_open**（= B + B2R 仅 !rq_open 计费）：总字节 1,147,698,983 B（−1.2905% vs ref16），逐项 **718/23/21** vs ref16、**757/0/5** vs 上游；bear_* 3/3；YUVA full119 115/119；四布局均小于 ref16。它比 B 多 7,648 B（+0.0007%），但 RGBA 失败项从 53 降到 18、逐项胜数 +31。
- **若只看总字节/性能外的最小码流：保留 A**（−1.4241%），但需接受 BearSheet 回退和 bear_* 2/3（不满足硬闸门）。
- 产物：`qoi_next_v2_B_b2r_open.h`（SHA-256 `09da5e6cda63308c282d969c9def3fe6ff0b41144e9e601137f0ebcd547b1ab3`）、`qoi_next_v2_B_b2r_open.patch`（对 c99ref16，已验证 `patch -p1` 后逐字节一致）、`qoi_next_v2_B.h`/`.patch`（SHA-256 `a39a4cf8617400042e8b37782d9a1c2be326544fbacfa9d4f0cea9c329fef9c4`）；全部变体头在 `variants/`。
- 仍需 lead 决策：YUVA 119/119 的 4 条差距（+387/+101/+20/+16）是否值得再引入新语法（如 0x09 模式）；本轮未改 c99ref16/17，未改动其他目录。
