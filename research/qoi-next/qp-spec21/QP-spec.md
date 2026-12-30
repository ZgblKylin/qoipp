# QP v1 规范：4:4:4 统一 Trait 核心（第21轮正式核心标准）

**范围与标记。** 本规范定义 `QP` 外封与 4:4:4 载荷：模型 0=RGB（`RGB24`/`RGBA32`）与模型 1=YUV 4:4:4（`I444`/`YUVA444P`），通道数 3/4；参考实现为 `c99ref21_core/qoi_unified.h` + `qoi_unified_core.h`（SHA-256 `b4933bdc24a73e71baed0b68a8f722fe75281a287ea9e5399c4c5b74844bcd3f` / `a46cbe006f32d72173c02282c1fa67a15aef0ee64c5eaa4a3d73a0eb385d231c`）。未标 E 的规则均为 D：解码器必须遵守并接受所有语法合法流，不得按编码代价、最短性或 cache/预测选择拒绝；§5 选择关系为 E，只约束参考编码器。4:2:0/4:2:2 不在本文；4:4:4 不得有其他码流。所有多字节整数小端，位字段 LSB-first（字段 i 位于位偏移 i·w），样本算术均 mod 256。无 CRC、无长度字段、无终止标记。**strip64 未定义**：模型字节必须恰为 0 或 1，任何高位标志（≥2，含 strip64）一律拒绝；`channels` 必须为 3 或 4。

## 1 容器与校验（D）

| 偏移 | 0..1 | 2 | 3 | 4..7 | 8..11 |
|---|---|---|---|---|---|
| 字段 | `QP` (0x51,0x50) | channels=3/4 | model=0 RGB,1 YUV444 | W u32le | H u32le |

头固定 **12 B**；载荷自偏移 12 至流末，长度只能由语法推出。**必须恰好消费全部载荷字节**：多 1 字节即失败。维度规则 `W>0 ∧ H>0 ∧ (uint64)W·H ≤ 400000000`（溢出安全）；channels∉{3,4}、model>1、magic 错、size<12、维度越界→失败。所有公开解码入口以返回值 0 表示失败、成功返回解码 raw 字节数（W·H·channels）；不提供部分成功，失败时输出缓冲内容未定义（可能已部分写入），调用方不得使用。截断任何算子载荷（INDEX 以外均可能）、空载荷（W·H>0 却无算子）、保留算子 `0xFD`、3 通道流出现带 Alpha 的算子、RUN/UP_RUN 越界，均为失败。头解析按上述字段一次校验，头合法后载荷错误同样整体失败。编码侧要求 `out_cap ≥ 12 + W·H·(channels+1)`，否则返回 0（参考编码器的最坏上界：RGB 模型每像素 4 B、含 Alpha 每像素 5 B）；实际流长由返回值给出。

## 2 逻辑像素、Trait 与预测（D）

逻辑像素为 `uint32_t v`：字节 0=通道0（R 或 Y）、字节1=通道1（G 或 U）、字节2=通道2（B 或 V）、字节3=Alpha；即 `v=R|G<<8|B<<16|A<<24`（YUV 同式 Y|U<<8|V<<16|A<<24）；等价地可视为 `uint8_t[4]` 四字节（字节 i=通道 i）与同一 `uint32_t` 的打包（小端主机；码流字节顺序固定为通道 0..3，不依赖主机端序）。3 通道模型的逻辑 Alpha 恒为 255（读取 INDEX 的零槽等任何路径都补 `0xFF000000`），写回时不写 Alpha 字节。逻辑像素顺序为行主序 (x=0..W−1, y=0..H−1)，行宽 W；`pos=y·W+x`。

| Trait | 模型 0 RGB | 模型 1 YUV444 |
|---|---|---|
| 颜色变换 | 绿相对：LUMA/WIDE/LUMA_A 中 q=ΔG，t1=ΔR−ΔG，t2=ΔB−ΔG（DIFF 直接三通道） | 恒等：无颜色差变换，q=Δ通道0，t1=Δ通道1，t2=Δ通道2；DIFF 直接三通道 |
| 初始像素 INIT | R,G,B,A=(0,0,0,255)=0xFF000000 | Y,U,V,A=(0,128,128,255)=0xFF808000 |
| 通道数 | 3 或 4（头字节 2） | 3 或 4（头字节 2） |
| 位宽 | 每通道 8 bit，全部运算 mod 256 | 同左 |
| 哈希 | `h(v)=((v^(v>>16))·0x45D9F3B mod 2^32)>>26`（0..63，含 Alpha 全 32 位） | 同左 |
| 预测 | 逐字节向下取整平均 AVG | 同左 |
| 打包/布局 | 紧排 RGB24/RGBA32 或视图 | 紧排平面 I444/YUVA444P 或视图 |
| strip64 | 未定义；model≥2 拒绝 | 同左 |

**预测值 P。** 首行（`pos < W`）：`P = prev`。其余行：`P = AVG(prev, up)`，`up` 为 `pos−W` 处已解码像素；逐字节 `AVG(l,u) = (l&u) + (((l^u)&0x00FEFEFE)>>1)`，等价于每字节 `floor((l+u)/2)`。Alpha 不参与 Delta 运算，P 的 Alpha 字节与增量无关。**上行** 即 `pos≥W`；UP_RUN 只能在有上行且不跨行的位置出现。x 坐标只用于首行判定与行界：x = pos mod W。

**Cache。** 64 个 `uint32_t` 槽，初值全 0，再置 `cache[h(INIT)] = INIT`。`h` 使用完整 32 位 v（含 Alpha）。INDEX 之外、RUN/UP_RUN 之外的算子解码后执行 `cache[h(px)] = px`。**不更新 cache**：INDEX（槽本身即命中值）、RUN、UP_RUN。解码器不校验 INDEX 槽号与 `h(px)` 的一致性，也不校验缓存命中所需的前置写入；任意 0..63 槽号都可读。

## 3 十类算子（D；码流语义）

`b0` 为首字节；`pre` 按 §2 取 P。所有 `+`/`−` 按字节 mod 256（32 位 SWAR 时按字节加、无跨字节进位）；`|` 为按位或。`px` 的未指定字节：见各行。

| 字节/范围 | 算子 | 载荷与解码 |
|---|---|---|
| `00..3F` | INDEX64 | 无载荷；`px=cache[b0]`；channels=3 时 `px\|=0xFF000000`。prev←px，cache 不变。 |
| `40..7F` | DIFF | 无载荷；`dR=((b0>>4)&3)−1`，`dG=((b0>>2)&3)−1`，`dB=(b0&3)−1`（各 mod 256）；`pxRGB=preRGB+d`；A=prevA。 |
| `80..BF` | LUMA | 再读 b1；`q=b0&0x3F`，`t1=b1>>4`，`t2=b1&15`。RGB：`dR=q+t1−40`，`dG=q−32`，`dB=q+t2−40`；YUV：`d0=q−32`，`d1=t1−8`，`d2=t2−8`。`pxRGB=preRGB+d`；A=prevA。 |
| `F0..F7` | WIDE_LUMA | 再读 b1,b2；`v=(b0&7)<<16\|b1<<8\|b2`；`q=(v>>12)&0x7F`，`t1=(v>>6)&0x3F`，`t2=v&0x3F`。RGB：`dR=q+t1−96`，`dG=q−64`，`dB=q+t2−96`；YUV：`d0=q−64`，`d1=t1−32`，`d2=t2−32`。其余同 LUMA。 |
| `C0..DE` | RUN（短） | `n=b0−0xBF`（1..31）；输出 prev 重复 n 次；prev 不变，cache 不变。可跨行，但 `n≤剩余像素`。 |
| `DF xx` | RUN（长） | `n=xx+32`（32..287）；其余同短 RUN。 |
| `E0..EE` | UP_RUN（短） | `n=b0−0xDF`（1..15）；把上一行同列像素原样复制 n 个到当前位置；必须 `pos≥W` 且 `n≤W−x`（**不得跨行**）；cache 不变；若复制后仍有像素（pos+n<W·H），prev←最后复制的像素，否则 prev 不变。 |
| `EF xx` | UP_RUN（长） | `n=xx+16`（16..271）；其余同短 UP_RUN。 |
| `F8..FB` | LUMA_A | 仅 channels=4；再读 b1,b2（b2=新 Alpha）。`q=((b0&3)<<2)\|(b1>>6)`，`t1=(b1>>3)&7`，`t2=b1&7`。RGB：`dR=q+t1−12`，`dG=q−8`，`dB=q+t2−12`；YUV：`d0=q−8`，`d1=t1−4`，`d2=t2−4`。RGB 通道=preRGB+d，A=b2。 |
| `FC xx` | OP_A | 仅 channels=4；无更多载荷；`px=(prev&0x00FFFFFF)\|(xx<<24)`；cache 更新。 |
| `FE R G B` | RGB | 后续 3 字节 R,G,B；`px=R\|G<<8\|B<<16\|(prevA<<24)`；channels 3/4 均可；cache 更新。 |
| `FF R G B A` | RGBA | 仅 channels=4；后续 4 字节；`px=R\|G<<8\|B<<16\|A<<24`；cache 更新。 |
| `FD` | 保留 | 一律失败（两个模型、两种通道数、任意位置）。 |

说明：`FC` 后为 1 字节 Alpha（共 2 B），`F8..FB` 后为 2 字节（共 3 B），`F0..F7` 后 2 字节（共 3 B），`FE` 共 4 B，`FF` 共 5 B。范围外字节（如 channels=3 的 `F8..FF`、`FD`）按上表失败；`E0..EF` 在无上行时失败。RUN 写入后 prev 不变且不更新 cache；INDEX 使 prev←px。其余 1 像素算子（DIFF/LUMA/WIDE/LUMA_A/OP_A/RGB/RGBA）结束都置 prev←px，并更新 cache。`LUMA_A`/`RGBA`/`OP_A` 在 channels=3 失败（必须在读到操作码时判定，不得静默忽略 Alpha）。

## 4 布局接口层契约（D）

紧排与平面入口的物理布局固定；通用视图把布局参数化。**同一逻辑像素序列、同一 model/channels 的码流与布局无关**：紧排、平面、任意视图编码器必须产生相同载荷（编码器选择一致的参考实现），解码器只按头中 model/channels/W/H 解释语义，布局仅决定读写地址。

| 入口 | 读取/写入布局 | 语义与约束 |
|---|---|---|
| `qpu_encode(pixels,W,H,ch,out,cap)` | 紧排：RGB24 每像素 R,G,B（3W H 字节）；RGBA32 每像素 R,G,B,A（4W H 字节） | 仅 model 0；channels 参数 3/4；pixels/out 非空；cap 按 §1；返回流字节数或 0。尾像素只写 3 B（不得越界写第 4 B）。 |
| `qpu_decode(data,size,out,cap)` | 仅 model 0；ch 取自头 | 头不合法或 model≠0→0；`cap≥W·H·ch` 否则 0；成功返回 W·H·ch 并写紧凑输出。 |
| `qpu_encode_planar444(y,u,v,a,W,H,out,cap)` | 紧排平面：Y[W·H]、U[W·H]、V[W·H] 依次连续（全分辨率、无行/平面填充），a 非空时后接 A[W·H]；否则 3 通道 | 仅 model 1；y,u,v,out 非空；a 可选（ch=4 当且仅当 a≠NULL）；cap 按 §1；返回流字节数或 0。 |
| `qpu_decode_planar444(data,size,y,u,v,a,W,H)` | 同上平面布局；无容量参数，调用方保证缓冲 | 要求头 model=1、头 W/H 等于参数 W/H、`(ch==4)==(a≠NULL)`，否则 0；成功返回 W·H·ch。 |
| `qpu_encode_view(view,W,H,out,cap)` / `qpu_decode_view(data,size,view,W,H)` | 视图 `qpu_view{plane[4],stride[4],step[4],offset[4],channels,model}`：通道 k 在 (x,y) 的字节地址 `plane[k]+y·stride[k]+x·step[k]+offset[k]` | view 合法：view 非空，channels∈{3,4}，model∈{0,1}，k<channels 时 plane[k] 非空且 step[k]≠0；其余不校验（stride/offset 任意，调用方保证地址有效）。装载时 Alpha 仅为 4 通道读取，3 通道逻辑 Alpha=0xFF；写回时 3 通道不写第 4 平面。视图可打包也可平面（plane 可相同/不同，offset/step 任意），如 packed RGB24：plane0=base,stride=3W,step=3,offset={0,1,2}；NV24：Y plane stride=W,step=1；U/V 同 plane，step=2，offset 0/1，stride=W；AYUV：step=4，ch4 的 offset={1,2,3,0}（通道序 Y,U,V,A）。编码要求 out 非空、view 合法、cap 按 §1；解码要求头 W/H 等于参数、头 model/channels 等于 view.model/view.channels，否则 0；成功返回 W·H·channels。 |

`qpu_view` 的 step/offset 为字节且为 unsigned char；stride 为 size_t。`qpu_encode_view` 使用 `view->channels` 进行容量上界检查；`qpu_decode_view` 无容量参数。视图编码读逻辑像素时按 (x,y) 地址装载；视图解码按坐标写回，不触碰未使用平面。**回环**：任一入口编码后用匹配入口解码，得到逐字节相同逻辑像素；用另一等价布局（如平面↔NV24 视图↔AYUV 视图）编码的流互相等价（相同 model/channels 时字节相同），解码结果逻辑等价。非匹配入口（如用 packed 解码读 YUV 流、平面解码读 RGB 流、view 的 model/ch/dims 不匹配）一律返回 0。

## 5 参考编码选择（E）与边界

参考编码器按光栅顺序：若 `px==prev`，取最长同值行程 n，按每块 ≤287 拆成 RUN（短 1..31；≥32 用长码）；否则若 `pos≥W` 且 `px==up`，取行内最长同上行行程（n≤W−x，≤271）发 UP_RUN；否则若 `cache[h(px)]==px` 发 INDEX；否则若 4 通道且 Alpha 改变且 RGB 与 prev 相同发 OP_A；否则若 4 通道且 RGB 增量满足 LUMA_A 范围发 LUMA_A；否则若 RGB 增量各为 −1..2 发 DIFF；否则按模型计算 q/t1/t2，满足 LUMA 范围发 LUMA；否则满足 WIDE 范围发 WIDE_LUMA；否则（Alpha 改变）RGBA，或 RGB（保 Alpha）。每次发出非 INDEX 算子后更新 `cache[h(px)]=px`。E 规则不约束解码器。

- **边界**：W·H 上限 400,000,000；`out_cap` 按 `12+W·H·(ch+1)` 比较（size_t，须防溢出）。容量不足任何编码入口返回 0；解码 `qpu_decode` 需要 `cap≥W·H·ch`，其余解码入口无容量参数。指针参数非空是前提（有输出指针的入口 out 非空，紧排/平面输入非空）。
- **3 字节 RGB24 尾部**：编码器/解码器按行主序写 RGB24 时，最后一个像素只能写 3 字节（4 字节写入会越界）；RUN 同值填充在末像素处同样截断；YUV 平面每平面恰 W·H 字节。
- **负向清单**：magic/channels/model/dims 非法；size<12；头合法但载荷为空/截断；尾随字节；`0xFD`；3 通道流中 `F8..FF`；UP_RUN 在首行或跨行；RUN 超出剩余像素；UP_RUN 超出剩余像素（`n>W−x` 或越过总像素）；索引 0..63 均合法（不因零槽 Alpha 不同而拒绝）；DIFF/LUMA/WIDE 解码不校验字段与编码器范围（2-bit/4-bit/6-bit 字段任意值均按公式解码）。

## 6 锚点向量（C99 + Python 双解码对账）

下表每行均以参考 C99 解码器（`qoi_unified.h`）与独立 Python 解码器（`qp_decode.py`）逐字节对账一致；完整清单与哈希见 `crosscheck_results.json`。流列为完整十六进制（含 12 B 头）；raw 列为解码输出（model 0 紧排 RGB/RGBA；model 1 为 Y|U|V[|A] 平面串接）。`h(0xFF000000)=1`、`h(0xFF808000)=0`。

| 名称 | 流 hex | 解码 raw（hex 或说明） |
|---|---|---|
| RGB24 1×1 INDEX(初始像素) | `51500300010000000100000001` | `000000` |
| RGB24 1×1 DIFF d=(+1,−1,+2) | `51500300010000000100000063` | `01ff02` |
| RGB24 1×1 LUMA RGB | `515003000100000001000000a1a5` | `0301fe` |
| RGBA32 1×1 LUMA_A A=7 | `515004000100000001000000fa2b07` | `0100ff07` |
| RGB24 2×2 首行/AVG 预测 DIFF | `515003000200000002000000fe0a141efe1e28327f40` | `0a141e1e283216202a19232d` |
| RGB24 2×2 UP_RUN n=2 | `515003000200000002000000016ae1` | `000000010101000000010101` |
| YUV444 1×1 INDEX(初始像素) | `51500301010000000100000000` | `008080` |
| YUV444 1×1 WIDE_LUMA | `515003010100000001000000f3bab4` | `fb8a94` |

示例：`515003000200000002000000fe0a141efe1e28327f40` 解出第 3 像素 `16 20 2a`=(22,32,42)，它正是 `AVG((30,40,50),(10,20,30))=(20,30,40)` 加 DIFF(2,2,2) 的结果；第 4 像素 `19 23 2d`=(25,35,45) 为 `AVG((22,32,42),(30,40,50))=(26,36,46)` 加 DIFF(−1,−1,−1)。