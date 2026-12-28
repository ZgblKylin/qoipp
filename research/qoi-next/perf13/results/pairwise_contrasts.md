# 配对轮次对比与离群扫描

|run|op|a|b|对比|轮数|速度比 b/a 中位|p10–p90|bootstrap median 95% CI|b 更快轮数/a 更快轮数/持平轮数|
|---|---|---|---|---|---:|---:|---|---|---|
|q1_rgb24|encode|qn798|qn873|Q1 873/798|12|1.1223|0.9510–1.1794|0.9857–1.1659|8/4/0|
|q1_rgb24|decode|qn798|qn873|Q1 873/798|12|0.9586|0.8406–1.0411|0.8879–1.0028|3/9/0|
|q1_rgba32|encode|qn798|qn873|Q1 873/798|12|0.9771|0.9242–1.0368|0.9479–1.0061|3/9/0|
|q1_rgba32|decode|qn798|qn873|Q1 873/798|12|1.0514|0.9739–1.1198|0.9839–1.0930|8/4/0|
|q1_i420|encode|qn798|qn873|Q1 873/798|12|0.8249|0.7096–0.9270|0.7610–0.8563|1/11/0|
|q1_i420|decode|qn798|qn873|Q1 873/798|12|0.9040|0.8133–0.9606|0.8576–0.9380|1/11/0|
|q1_yuva420p|encode|qn798|qn873|Q1 873/798|12|0.9798|0.8790–1.1478|0.9370–1.0743|5/7/0|
|q1_yuva420p|decode|qn798|qn873|Q1 873/798|12|0.9460|0.8181–0.9818|0.8632–0.9754|1/11/0|
|q2_rgba_ablation|encode|v11_formal|v11_noref|REF17 at 0x24|12|0.9885|0.8247–1.1211|0.9729–1.0330|5/7/0|
|q2_rgba_ablation|encode|v11_formal|v11_noindex2|INDEX2 policy net|12|0.9809|0.8948–1.0839|0.9203–1.0124|5/7/0|
|q2_rgba_ablation|encode|v11_noindex2|v11_notab2|tab2 maintenance only|12|0.9912|0.9282–1.0355|0.9528–1.0162|5/7/0|
|q2_rgba_ablation|encode|v11_formal|v11_notab2|tab2+INDEX2 total|12|0.9467|0.9042–1.0764|0.9130–0.9871|2/10/0|
|q2_rgba_ablation|encode|v10_rgba10|v10_noref|REF17 at 0x04|12|1.0230|0.9347–1.0875|0.9855–1.0430|9/3/0|
|q2_rgba_ablation|encode|v11_formal|v10_rgba10|0x24 vs 0x04 formal|12|0.9568|0.8920–1.0420|0.9138–0.9935|3/9/0|
|q2_rgba_ablation|encode|v11_notab2|v10_rgba10|same payload size 0x24 vs 0x04|12|0.9999|0.9493–1.0631|0.9702–1.0369|6/6/0|
|q3_yuva_gap8|encode|v0d_noest|v0d_est|estimate-only cost|12|0.8800|0.8291–0.9265|0.8426–0.9149|0/12/0|
|q3_yuva_gap8|encode|v0d_noest|v15_formal|0x15 vs 0x0D noest|12|0.8251|0.7301–0.8498|0.7595–0.8447|0/12/0|
|q3_yuva_gap8|encode|v0d_est|v15_formal|emit+select net vs est-only|12|0.9143|0.8102–1.0032|0.8962–0.9462|2/10/0|
|q4_enc_i420|encode|stream_staged|stream_replay|replay vs staged encode|12|1.0365|0.9953–1.0897|1.0121–1.0644|9/3/0|
|q4_enc_yuva420p|encode|stream_staged|stream_replay|replay vs staged encode|12|1.1129|0.9695–1.1743|0.9955–1.1677|8/4/0|
|q4_dec_rgb24|decode|stream_staged|stream_rowsink|RowSink vs WholeRaw|12|0.9820|0.9093–1.0624|0.9467–1.0309|5/7/0|
|q4_dec_rgba32|decode|stream_staged|stream_rowsink|RowSink vs WholeRaw|12|0.9426|0.8850–1.0420|0.9184–1.0227|4/8/0|
|q4_dec_i420|decode|stream_staged|stream_rowsink|RowSink vs WholeRaw|12|1.0257|0.9413–1.0700|0.9779–1.0655|8/4/0|
|q4_dec_yuva420p|decode|stream_staged|stream_rowsink|RowSink vs WholeRaw|12|0.9738|0.9244–1.0562|0.9266–1.0203|4/8/0|
|q4_chunk_rgb24|decode|stream_staged|stream_chunk64|stream_chunk64 vs whole|10|0.8843|0.8300–1.0157|0.8503–0.9532|2/8/0|
|q4_chunk_rgb24|decode|stream_staged|stream_chunk4096|stream_chunk4096 vs whole|10|0.9968|0.9025–1.1476|0.9420–1.0900|5/5/0|
|q4_chunk_rgb24|decode|stream_staged|stream_chunk65536|stream_chunk65536 vs whole|10|1.0207|0.9023–1.1896|0.9483–1.1070|6/4/0|
|q4_chunk_yuva420p|decode|stream_staged|stream_chunk64|stream_chunk64 vs whole|10|0.9657|0.8996–1.0291|0.9165–1.0000|2/8/0|
|q4_chunk_yuva420p|decode|stream_staged|stream_chunk4096|stream_chunk4096 vs whole|10|1.0023|0.9597–1.0777|0.9683–1.0481|5/5/0|
|q4_chunk_yuva420p|decode|stream_staged|stream_chunk65536|stream_chunk65536 vs whole|10|1.0004|0.9443–1.1009|0.9684–1.0806|5/5/0|
|q5_copy799|encode|qn798|earlycmp|earlycmp vs base|12|1.0018|0.9640–1.0314|0.9788–1.0297|6/6/0|
|q5_copy799|encode|qn798|copy799|copy799 vs base|12|0.9761|0.9492–1.0570|0.9602–1.0035|3/9/0|
|q5_copy799|encode|earlycmp|copy799|copy799 vs earlycmp|12|0.9818|0.9284–1.0183|0.9522–1.0147|4/8/0|

## 原始样本离群扫描（超出该组中位 ±15%）

|run|label|op|n|median MB/s|min|max|max/min|离群样本(round: MB/s)|
|---|---|---|---:|---:|---:|---:|---:|---|
|frame_rgb_photo|lz4_fast|decode|9|3160.78|2440.21|3505.87|1.437|6:2440.2|
|frame_rgb_photo|lz4_fast|encode|9|2914.12|2227.71|4299.17|1.930|0:4152.8, 1:4211.4, 2:2271.3, 4:2227.7, 7:3944.8, 8:4299.2|
|frame_rgb_photo|qn798|decode|9|548.69|460.19|660.85|1.436|6:460.2, 7:660.8|
|frame_rgb_photo|qn798|encode|9|290.34|235.01|351.83|1.497|0:351.8, 1:342.0, 5:235.0|
|frame_rgb_photo|qoi_c|decode|9|1467.79|1218.09|1776.44|1.458|0:1716.2, 5:1218.1, 8:1776.4|
|frame_rgb_photo|qoi_c|encode|9|847.68|732.68|1082.10|1.477|0:1034.0, 8:1082.1|
|frame_rgb_photo|stream13|decode|9|1029.03|693.88|1183.32|1.705|4:778.9, 5:693.9|
|frame_rgb_photo|stream13|encode|9|214.36|180.16|276.48|1.535|5:180.2, 7:276.5|
|frame_rgb_ui|lz4_fast|decode|9|7647.47|6231.30|8974.85|1.440|3:6231.3, 7:8974.8|
|frame_rgb_ui|lz4_fast|encode|9|4313.36|3613.53|5422.02|1.500|1:3613.5, 4:5422.0, 5:5302.4, 7:5050.2|
|frame_rgb_ui|qn798|decode|9|645.69|465.34|715.22|1.537|3:465.3|
|frame_rgb_ui|qn798|encode|9|339.96|282.48|368.03|1.303|8:282.5|
|frame_rgb_ui|qoi_c|decode|9|1606.23|1315.98|1695.47|1.288|3:1316.0|
|frame_rgb_ui|qoi_c|encode|9|958.77|722.28|1056.50|1.463|2:722.3|
|frame_rgb_ui|stream13|decode|9|924.36|588.99|1063.03|1.805|2:748.8, 3:589.0, 6:1063.0|
|frame_rgb_ui|stream13|encode|9|226.56|190.85|276.27|1.448|0:268.6, 3:190.9, 4:276.3|
|frame_rgba_sysui|lz4_fast|decode|9|14801.42|12070.86|17984.79|1.490|4:12070.9, 5:17984.8, 8:17537.5|
|frame_rgba_sysui|qn798|decode|9|852.46|721.26|918.24|1.273|5:721.7, 8:721.3|
|frame_rgba_sysui|qoi_c|decode|9|2778.81|2201.28|2983.72|1.355|4:2201.3|
|frame_rgba_sysui|stream13|encode|9|293.42|239.75|320.23|1.336|4:239.7|
|frame_yuva_sysui|lz4_fast|decode|9|10629.63|8945.60|12538.73|1.402|4:12538.7, 6:8945.6|
|frame_yuva_sysui|lz4_fast|encode|9|5188.32|4300.22|5464.60|1.271|5:4300.2|
|frame_yuva_sysui|qn798|decode|9|1941.36|1498.93|2022.43|1.349|1:1498.9|
|frame_yuva_sysui|stream13|decode|9|2417.91|1944.16|2572.13|1.323|5:1944.2|
|q1_i420|qn798|decode|12|66.70|55.61|75.04|1.350|7:55.6|
|q1_i420|qn798|encode|12|53.97|38.41|60.60|1.578|7:38.4, 8:42.4|
|q1_i420|qn873|decode|12|58.53|46.57|67.51|1.450|1:67.5, 4:46.6|
|q1_i420|qn873|encode|12|43.11|33.32|50.24|1.508|0:50.2, 1:49.8, 8:33.3|
|q1_rgb24|qn798|decode|12|121.66|100.79|141.85|1.407|0:100.8, 10:141.8|
|q1_rgb24|qn798|encode|12|81.84|72.86|99.17|1.361|10:99.2, 11:95.8|
|q1_rgb24|qn873|decode|12|118.55|85.85|135.17|1.575|0:85.8, 2:100.7|
|q1_rgb24|qn873|encode|12|91.91|72.06|102.68|1.425|0:72.1, 11:74.1|
|q1_yuva420p|qn798|encode|12|254.00|176.59|268.12|1.518|4:176.6, 5:203.2|
|q1_yuva420p|qn873|decode|12|533.98|367.20|581.03|1.582|4:367.2|
|q1_yuva420p|qn873|encode|12|252.85|203.67|272.25|1.337|4:203.7|
|q2_rgba_ablation|v10_noref|encode|12|296.97|241.07|313.31|1.300|4:241.1|
|q2_rgba_ablation|v11_noref|encode|12|305.89|241.43|313.31|1.298|5:241.4, 9:243.7|
|q2_rgba_ablation|v11_notab2|encode|12|291.04|243.53|303.29|1.245|5:243.5|
|q3_yuva_gap8|v15_formal|encode|12|256.99|212.35|275.65|1.298|1:212.3|
|q4_chunk_rgb24|stream_chunk65536|decode|10|134.90|111.75|137.20|1.228|3:111.7|
|q4_chunk_yuva420p|stream_chunk4096|decode|10|768.52|645.44|808.86|1.253|5:645.4|
|q4_dec_i420|stream_rowsink|decode|12|101.04|71.20|105.60|1.483|0:71.2|
|q4_dec_i420|stream_staged|decode|12|97.83|77.88|103.67|1.331|0:82.9, 1:77.9|
|q4_dec_rgba32|stream_staged|decode|12|642.56|483.25|706.99|1.463|6:483.2, 11:531.4|
|q4_enc_yuva420p|stream_replay|encode|12|188.77|142.83|199.75|1.399|10:142.8|
|q6_i420|lz4_fast|encode|12|771.59|615.83|877.03|1.424|3:615.8|
|q6_i420|qn798|decode|12|70.63|58.40|74.27|1.272|11:58.4|
|q6_i420|qoy_c|encode|12|517.10|417.90|547.57|1.310|8:417.9|
|q6_rgb24|lz4_fast|decode|12|3863.90|2986.22|4153.82|1.391|8:2986.2, 9:3197.6|
|q6_rgb24|lz4_fast|encode|12|1161.26|934.07|1307.27|1.400|7:969.0, 8:960.8, 9:934.1|
|q6_rgb24|qn798|decode|12|137.07|96.02|145.74|1.518|6:107.4, 8:112.4, 9:96.0, 11:116.2|
|q6_rgb24|qn798|encode|12|91.71|75.47|101.16|1.340|9:75.5|
|q6_rgb24|qoi_c|decode|12|632.39|523.21|666.62|1.274|9:523.2|
|q6_rgb24|qoi_c|encode|12|431.32|307.08|487.75|1.588|9:307.1|
|q6_rgb24|stream13|decode|12|130.47|90.80|136.94|1.508|9:90.8|
|q6_rgb24|stream13|encode|12|88.53|73.60|95.53|1.298|8:73.6|
|q6_rgba32|lz4_fast|decode|12|8218.38|6448.87|9669.85|1.499|2:6448.9, 7:9669.9, 9:6833.5|
|q6_rgba32|qoi_c|decode|12|1918.64|1624.24|1985.56|1.222|1:1624.2|
|q6_rgba32|stream13|decode|12|654.48|548.62|702.47|1.280|4:548.6|
|q6_rgba32|stream13|encode|12|229.40|178.37|244.29|1.370|1:192.1, 2:178.4|
|q6_yuva420p|lz4_fast|decode|12|8607.65|5414.74|9926.88|1.833|1:5669.8, 2:5414.7, 3:6497.6, 4:6758.5, 5:6679.2, 7:9926.9|
|q6_yuva420p|lz4_fast|encode|12|2964.33|2395.47|3308.90|1.381|1:2395.5|
|q6_yuva420p|qn798|decode|12|565.34|384.68|621.19|1.615|2:384.7|
|q6_yuva420p|qn798|encode|12|245.65|194.54|282.92|1.454|3:194.5, 10:282.9|
|q6_yuva420p|qoy_c|encode|12|1085.57|884.02|1295.79|1.466|5:884.0, 6:1295.8, 8:1277.8|
|q6_yuva420p|stream13|decode|12|718.97|564.45|816.68|1.447|2:564.5|
|q6_yuva420p|stream13|encode|12|157.82|132.90|183.31|1.379|5:132.9, 7:183.3|
