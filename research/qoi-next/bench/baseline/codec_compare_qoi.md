# qoipp / qoypp codec comparison

- Generated: 2026-12-24T15:22:47Z
- Host: Desktop-ZgblKylin
- Platform: Linux 6.18.58.1-microsoft-standard-WSL2 x86_64
- CPU: Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz
- Compiler: gcc 16.2.1 20260810
- LZ4: 1.11.1
- Configuration: size=1024, samples=25, warmup=3, prewarm_ms=200, cpu=0, pinned_cpu=0, directions=both, codec=qoi, cases=photo_3ch,ui_3ch,gradient_3ch,noise_3ch,alpha_4ch, layouts=yuv420p,nv12,yuva420p

## QOI

| 场景 | 实现 | bps | 编码 MP/s | 解码 MP/s | bps 相对 qoipp | 编码相对 qoipp | 解码相对 qoipp |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| photo_3ch | qoipp | 18.010 | 63.91 | 150.47 | 100.0% | 100.0% | 100.0% |
| photo_3ch | qoi | 18.010 | 59.43 | 127.20 | 100.0% | 93.0% | 84.5% |
| photo_3ch | LZ4 | 24.002 | 795.00 | 2620.02 | 133.3% | 1244.0% | 1741.2% |
| ui_3ch | qoipp | 0.195 | 567.66 | 1854.82 | 100.0% | 100.0% | 100.0% |
| ui_3ch | qoi | 0.195 | 349.97 | 639.82 | 100.0% | 61.7% | 34.5% |
| ui_3ch | LZ4 | 0.113 | 2281.40 | 2667.35 | 57.7% | 401.9% | 143.8% |
| gradient_3ch | qoipp | 5.022 | 307.49 | 318.10 | 100.0% | 100.0% | 100.0% |
| gradient_3ch | qoi | 5.022 | 219.74 | 235.21 | 100.0% | 71.5% | 73.9% |
| gradient_3ch | LZ4 | 7.794 | 231.73 | 592.02 | 155.2% | 75.4% | 186.1% |
| noise_3ch | qoipp | 31.984 | 146.83 | 258.90 | 100.0% | 100.0% | 100.0% |
| noise_3ch | qoi | 31.984 | 132.36 | 195.37 | 100.0% | 90.1% | 75.5% |
| noise_3ch | LZ4 | 24.002 | 831.97 | 2389.55 | 75.0% | 566.6% | 923.0% |
| alpha_4ch | qoipp | 22.303 | 141.88 | 146.70 | 100.0% | 100.0% | 100.0% |
| alpha_4ch | qoi | 22.303 | 113.00 | 119.58 | 100.0% | 79.6% | 81.5% |
| alpha_4ch | LZ4 | 29.751 | 155.10 | 820.90 | 133.4% | 109.3% | 559.6% |

