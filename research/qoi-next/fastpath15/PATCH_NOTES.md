# fastpath15 → eng15 可复用规则/补丁建议（不修改 eng15 目录）

来源：research/qoi-next/fastpath15/PREREGISTRATION.md（冻结规则）+ tools/scan_fastpath.c 覆盖核对（0 不一致）+ ignored build-fastpath15/variants/{fpyuv,fpyuv_c4}/qoi_next.h 原型（与 ref 逐字节等价，旧四布局 strat 全量 + geom/negative/failalloc sanitizer 通过）。

## 1. RGB/RGBA（C1 repeat / C2 up）：有序检测 + 惰性 up

combined 当前的早退分支先算 up memcmp 再算 repeat（`first==st.prev && memcmp(7*ch)`），对 94–96% 同时 up 的 repeat 组多付一次 8*ch（24/32 B）memcmp。参考语义是 **mask==0（repeat）优先于 up**，且 repeat 组的 run 增量与发射顺序不变；只有 copy 标志更新依赖 up：

```c
const uint8_t *group = r + (size_t)x * ch;
uint32_t first = qn_pack(ch, group[0], group[1], group[2], ch == 4 ? group[3] : 255u);
int repeat = first == st.prev && !memcmp(group, group + ch, 7u * ch);
if (repeat) {
    /* up only needed for ch==4 copy flag when (run==0 || copy): copy = ch==4 && up && (!run || copy) */
    int up = (ch == 4 && (run == 0 || copy)) ? (y && hist && !memcmp(group, group - row, 8u * ch)) : 0;
    if (run == 256) { qn_run_put(w, &run, copy); /* 256 pre-flush */ }
    copy = ch == 4 && up && (!run || copy);
    run++;
    const uint8_t *last = group + 7 * ch;
    lv[0] = (last[0]-last[1]) & 255u; lv[1] = last[1]; lv[2] = (last[2]-last[1]) & 255u; if (ch == 4) lv[3] = last[3];
    continue;
}
if (y && hist && !memcmp(group, group - row, 8u * ch)) {
    qn_run_put(w, &run, copy);
    qn_put(w, 7, 3);
    for (int i = 0; i < 8; i++) { const uint8_t *p = group + i * ch; qn_note(&st, ch, qn_pack(ch, p[0], p[1], p[2], ch == 4 ? p[3] : 255u)); }
    const uint8_t *last = group + 7 * ch;
    lv[0] = (last[0]-last[1]) & 255u; lv[1] = last[1]; lv[2] = (last[2]-last[1]) & 255u; if (ch == 4) lv[3] = last[3];
    continue;
}
/* general path unchanged (pixel loop, qn_code, cg/maskCost) */
```

- 状态不变量：repeat 不改 QnState；up 用 8 次 qn_note 等价于参考对每个 v!=prev 像素 qn_code 末尾的 qn_note；结束时 st.prev=组末像素；lv 两种分支都取组末像素的 vv；run/copy/256 预冲刷、行末 qn_run_put 冲刷完全保持。
- 覆盖（full/strat）：RGB repeat 17.97/30.68% 组，RGBA repeat 53.30/72.79% 组；up-only 2.19/4.47%（RGB）、2.72/3.48%（RGBA）；qn_code 可省 1.09–7.64%。RGB full run==256 预冲刷命中 4,578 次、RGBA 3,989 次（strat 2,016/784），必须保留。
- 注意：RGBA 的 copy 标志依赖 up，因此 RGBA repeat 组不能在 (run==0 || copy) 时省 up memcmp；RGB（ch==3）copy 恒 0，可完全惰性。上面的检测成本微基准采用了 repeat 命中不再做 up memcmp 的乐观顺序，对 RGBA 估计略偏低；实现时按上式惰性补 up。

## 2. YUV（C3 零残差累计 / C2-Y 整块=上一行）：qn_row_put 原型

原型在 ignored bin/qoi-next-research/build-fastpath15/variants/fpyuv/qoi_next.h（SHA-256 6995e5ee…6b71；基于 exact，即 packed + 批量位 I/O）；fpyuv_c4（SHA 9fb47f49…0add）再加 qn_plan 的 C4 早退。相对 exact 只改 qn_row_put（fpyuv_c4 另改 qn_plan）。核心：

```c
while (x < pw) {
    uint32_t n = pw - x < 16u ? pw - x : 16u;
    if (n == 16u) {
        int prev0 = x ? cur[x - 1] : 0;
        uint64_t p8 = (uint64_t)(unsigned)(uint8_t)prev0 * 0x0101010101010101ull, a, b;
        memcpy(&a, cur + x, 8); memcpy(&b, cur + x + 8, 8);
        if (((a ^ p8) | (b ^ p8)) == 0) { pending++; x += 16u; continue; }   /* C3: all 16 == prev */
        if (up && !memcmp(cur + x, up + x, 16u)) {                            /* C2-Y full: non-pending == up row */
            qn_zero_run(w, &pending);
            qn_put(w, 15, 4); qn_put(w, 1, 1); qn_put(w, 0, 4);               /* 1111|1 + tag0 = 9 bits */
            x += 16u; continue;
        }
    }
    uint8_t ul[16]; unsigned ml = 0; int prev = x ? cur[x - 1] : 0;
    for (uint32_t j = 0; j < n; j++) { ul[j] = (uint8_t)qn_zz((unsigned)((int)cur[x + j] - prev)); prev = cur[x + j]; ml |= ul[j]; }
    if (n == 16u && ml == 0) { pending++; x += 16u; continue; }               /* retained as guard */
    if (n < 16u && up && !memcmp(cur + x, up + x, n)) {                        /* C2-Y tail: uu==0 */
        qn_zero_run(w, &pending);
        QnPlan lp = qn_plan(ul, (int)n);
        if (9u < (unsigned)lp.bits) { qn_put(w, 15, 4); qn_put(w, 1, 1); qn_put(w, 0, 4); }
        else qn_gh_put(w, ul, (int)n, lp);
        x += n; continue;
    }
    qn_zero_run(w, &pending);
    qn_block(w, cur, up, x, (int)n, ul, gap8);
    x += n;
}
qn_zero_run(w, &pending);
```

- 依据：（a）n==16 非 pending ⇒ ml!=0 ⇒ lp.bits≥4+17=21>9；gap 候选最小 10+gb≥11>9；故 uu==0 全块必选 useup 并发 9 位（4b15+1b1+tag0）。（b）尾块 uu==0 ⇒ pu={tag0,bits4}；useup ⇔ 9<lp.bits；gap 不能胜（gu 不必要，gl 下界 10+gl>9）。（c）C3 pending 的冲刷点严格保持：每个非 pending 块前、行末；qn_zero_run 的 p≥256/≥4/<4 分档原样调用。
- 等价性：fpyuv/fpyuv_c4 在 i420_strat(25)、yuva_strat(32) 全部逐字节等于 ref；geom13_reuse 10,592、negative14 4,498、failalloc 347 在 ASan/UBSan 下通过（-O1，exit=0）。i420_full320/yuva_full119 的 fpyuv 全量等价建议在 eng 侧复跑一次（本工作流只做了 strat 原型 + 扫描器全量规则核对）。
- 覆盖/预算：I420 full 零块 20.18% 完整块、C2-Y 7.32% upptr；可省 ul 迭代 412.84M、C2-Y 迭代 240.26M + 15.07M plan 调用（参考口径）；YUVA full 零块 51.81%、C2-Y 9.77% upptr、省 gap 871,984 次。检测微基准见 REPORT §4。

## 3. C4 低宽度残差早退（qn_plan）

```c
/* m = OR u[i], s = sum u[i], nz = count(u[i]!=0); m<4 reproduces reference tag/bits exactly */
if (m < 4u) {
    QnPlan p;
    if (m == 0u) { p.tag = 0; p.bits = 4; }
    else if ((int)s < n) { p.tag = 8; p.bits = 4 + n + (int)s; }
    else { p.tag = 1; p.bits = 4 + 2 * n; }   /* s==n tie keeps smaller tag 1 */
    p.nz = nz;
    return p;
}
```

- 证明：m<4 ⇒ wv∈{0,2}；初始 best=0/2n；tag9..13 成本≥2n；tag8=n+s；c14=n+s；s<n 时 tag8=n+s<2n（tag14 同值不严格更小），s≥n 时 tag1 保留。穷举 n≤10 全部 4^n 向量 + 400 万随机/结构化 n=11..16 共 5,398,100 例 0 不一致（results/verify_c4.txt）；真实数据 204.46M plan 调用 0 不一致。
- 成本/收益不确定：需要 m+s+nz 一遍（以支持 p.nz 与 gap8 下界）且未命中要再跑原 packed plan，两次遍历有风险；REPORT §4 微基准给出 hybrid vs packed 的实测差，若不为正则不要采用。fpyuv_c4 是受控原型，不建议未经实测直接进工程。

## 4. 边界与测试建议

- 合成用例必测：RGB width 为 8 的倍数使 run 到 256（参考已有 negative14 copyup_policy 的 W=2056/2064 类用例），验证 256 预冲刷后 copy 重新计算；RGBA repeat 同时 up（copy=1）与不 up（copy=0）的 copy 传递；YUV n=16 零块 run 跨 256/p≥256 分支（真实集未命中）、行尾 pending 冲刷、n<16 尾块且 uu==0 时 lp.bits≤9 与 >9 两种分支、常量行优先于上行、行包络跨行合并/平面末冲刷。
- 不建议：删除现有 Rice/UP 机制（review-ablation14 固定宽度诊断仍只有上游 45% 左右且逐流尺寸失败）；新增操作码；在正式 QNC2/规范中引入快路径专用语法。以上规则只作为等价工程优化。
