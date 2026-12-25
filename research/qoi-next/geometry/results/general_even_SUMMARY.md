# Geometry benchmark auto-summary (general_even)

variant=force_general; rounds=[1]; loadavg: R1 3.39 4.36 3.95 3/742 16631→3.28 4.25 3.92 2/744 16819

## Odd corpus items vs matched even crop controls

| item | layout | policy | before G | after G | speedup | before P95 ms | after P95 ms | instr/B b→a | branches/B b→a | misses/B b→a | matched ctrl G | after/ctrl |
|---|---|---|---:|---:|---:|---:|---:|---|---|---|---:|---:|

## Group summary (pixel-weighted MP/s over median-of-rounds item medians)

| group | layout | policy | items | before G | after G | weighted speedup | item speedup median [min,max] | instr/B b→a | P95 ms median b→a |
|---|---|---|---:|---:|---:|---:|---|---|---|
| even_corpus | i420 | 2_4 | 5 | 2.015 | 2.180 | 1.08× | 1.09 [0.98,1.17] | 2.40→2.41 | 6.05→5.88 |
| even_corpus | i420 | 2_4_5 | 5 | 1.998 | 1.874 | 0.94× | 0.92 [0.90,1.00] | 2.61→2.55 | 6.88→7.21 |
| even_corpus | nv12 | 2_4 | 5 | 1.984 | 2.051 | 1.03× | 1.02 [0.97,1.13] | 2.45→2.46 | 6.45→5.81 |
| even_corpus | nv12 | 2_4_5 | 5 | 1.810 | 1.835 | 1.01× | 1.01 [0.98,1.06] | 2.73→2.60 | 6.24→6.14 |
| even_matched | i420 | 2_4 | 3 | 2.298 | 2.504 | 1.09× | 1.11 [1.00,1.20] | 1.95→1.94 | 5.29→5.18 |
| even_matched | i420 | 2_4_5 | 3 | 2.343 | 2.325 | 0.99× | 0.99 [0.97,1.02] | 2.28→2.20 | 4.52→5.22 |
| even_matched | nv12 | 2_4 | 3 | 2.378 | 2.515 | 1.06× | 1.06 [1.02,1.09] | 2.00→1.99 | 4.91→4.39 |
| even_matched | nv12 | 2_4_5 | 3 | 2.086 | 2.114 | 1.01× | 1.01 [1.00,1.03] | 2.37→2.25 | 5.86→5.20 |

