# QNC2 规范附录：手算走查与位序

配套 [QNC2-spec.md](QNC2-spec.md) §6。此附录不计入两页正文页数；正文 §1 已给出位序图与容器格式。独立验证脚本 [check_examples.py](check_examples.py) 按规范规则解码并生成 [examples.json](examples.json)。

**例 E 手算（bit 顺序表；括号内为十进制/说明）：** 头 `51 4E 43 32 15 10 01`（L=7）。Y 平面行首 `0`=CODED_ROW；块头 `1111`(tag15) `1`(ext=1) `1111`(inner=15) `0`(pred=LEFT)。LEFT 预测初值 0：样本 100，`d=100,u=200`；样本 0，`d=(int8_t)(0−100)=−100,u=199`；余 14 个零残差为一零段 `g=14→gamma(15)=3 个 0+1111`（按 MSB-first 传 `0001111`）。body=`1`+`200`(LSB bits)+`1`+`199`+`0001111` = 25 bit；Y 行共 1+10+25=36 bit。U/V（pw=8,ph=1）与 A（pw=16,ph=1）为常量行→各 CONST_RUN：`11`+8-bit `00000000`+gamma(1)=`1`，各 11 bit。总 36+33=69 bit；最后字节只用了 5 bit，高 3 位补零。`p=69`→`P=9`，`L+P+4=20`；CRC 覆盖 `51..` 头+9 载荷字节（含补零），尾 4 B=`ac 09 84 e9`（u32LE `0xE98409AC`）。

**例 D（REF17/INDEX2 状态；W=3<8 全是短尾）：** 初 `prev=0x000000FF`, `color[64]=0`, `hint[64]=0`, `tab2=0`。像素1 `v1=(0,0,0,1)`，`A=01≠FF`、旧 `hint[0]=0` 且 `color[0].RGB=0` → REF17(slot0,A=01) 17 bit；显式更新 `color[slot(v1)=11]=v1, hint[0]=11, tab2[bucket(v1)]=v1, prev=v1`。像素2 `v2=(0,0,0,0x41)`，旧 `hint[0]=11` 且 `color[11].RGB=0` → REF17(slot11,A=41)，得 17 bit；`qoi_slot(v2)=11·65&63=11`，故显式更新 `color[11]=v2, hint[0]=11, tab2[bucket(v2)]=v2, prev=v2`——**覆盖了颜色槽 11 的 v1**。像素3 又为 v1：旧 INDEX 查 `color[11]=v2≠v1` 未命中；旧 hint[0]=11 的 `color[11].RGB=0` 命中 REF17(slot11,A=1) 17 bit；且 `tab2[bucket(v1)=158]==v1`，12-bit INDEX2 严格更短→选 INDEX2：`idx=158=0x9E`，首字节 `0xE0|(idx&15)=0xEE`，后 4-bit hi=`0x9`。总 bit `18+18+13=49`；`qoi_ref17=2,qoi_index2=1,qoi_index=0`；载荷 `80 05 58 16 c4 3d 01`、尾 `a7 77 3d 86`。


## 6. 位序、最小手算示例与结果（均可由独立解码器复算）

下表每行是完整 QNC2 流（hex；空格仅分组：`magic|flags|W|H|payload|CRC`）。`p` 为消耗位数，`L=7` 的头各为 `51 4E 43 32 <flags> <W> <H>`。`T` 表示总字节数。

| 例 | flags / W×H / raw | p；T | 完整 hex（`magic\|flags\|W\|H\|payload\|CRC`） |
|---|---|---:|---|
| A | `0x00` 8×1 全黑 | 10；13 | `514e433200080101009f2b0b5e` |
| B | `0x24` 1×1，`00000000` | 9；13 | `514e4332240101000090dc590e` |
| C | `0x01` 16×1，Y/U/V 全零 | 12；13 | `514e433201100100001e4cddef` |
| D | `0x24` 3×1，`(0,0,0,1)(0,0,0,0x41)(0,0,0,1)` | 49；18 | `514e433224030180055816c43d01a7773d86` |
| E | `0x15` 16×1，Y=`[100,0×15]`，U/V/A=0 | 69；20 | `514e4332151001fe8bfc183fc0010e10ac0984e9` |



`check_examples.py` 按规范独立解码本附录五条及两个附加向量（RGBA literal、短尾 gap8）；结果逐项见 `examples.json` 与下方摘要。

## 例 A–E 的 raw / 载荷结构

| 例 | raw 与载荷结构（传输顺序） | 载荷（整字节） | CRC 尾（LE bytes） |
|---|---|---|---|
| A | 24×00；RUN `10`+8-bit `00000000`（n−1=0）；10 bit → `01 00` | `01 00` | `9f 2b 0b 5e` |
| B | raw `00000000`；短尾 `same=0` + INDEX0 8 bit `00000000`；9 bit → `00 00` | `00 00` | `90 dc 59 0e` |
| C | 16×00 + 8×00 + 8×00；Y 完整全零块的规范 flush tag0=`0000`，U、V 各短尾全零 GH tag0=`0000`；12 bit → `00 00` | `00 00` | `1e 4c dd ef` |
| D | 短尾：`same=0`+REF17(slot0,A=01)；`same=0`+REF17(slot11,A=41)；`same=0`+INDEX2(idx=158=0x9E→`0xEE`+hi=`9`)；49 bit | `80 05 58 16 c4 3d 01` | `a7 77 3d 86` |
| E | Y：`0`+gap8 `1111 1 1111 0`+body（`gamma(1)`+`200`，`gamma(1)`+`199`，`gamma(15)`=`0001111`）=36 bit；U/V/A 各 `11`+`00000000`+`gamma(1)`=11 bit；69 bit | `fe 8b fc 18 3f c0 01 0e 10` | `ac 09 84 e9` |

## 位序示意（与正文 §1 相同）

```
位序号 j:    0  1  2  3  4  5  6  7 |  8  9 10 11 12 13 14 15 | ...
字节与位:   payload[0] 的 b0..b7   |  payload[1] 的 b0..b7  | ...
逻辑字段:   n-bit 数值 v 依次送 (v>>0)&1, (v>>1)&1, ...；(v>>j)&1 位于 payload[j>>3] 的 bit j&7。
前缀:       “10” = 先发 1 再发 0；“110” = 1,1,0；“111” = 1,1,1。
例外:       gamma 的 k+1 位二进制后缀按逻辑 MSB-first 发送（先最高位 1），仍逐位写入字节低位。
```

## 边界与非法枚举（正文 §6 摘要的展开）

非法首字节、INDEX(EMPTY)、INDEX2 `idx≠bucket(v)`、tag14 u<4、Rice q>255/u>255、首行 UP（I420 inner=15 先 `ERR_GRAMMAR`；inner<15 先 `ERR_PREFIX`）、RUN 越行/短尾/跨块、gamma k>16、gap8 g 越块尾/u==0、截断、补零非零、长度多/少、CRC 错、旧 magic、非正式 flags 都必须非 OK。合法但非最短的码字/宽度/Rice/UP/gap8 与任意合法行包络序列必须可解。解码器不得因 `gap8` 前缀先于首行检查而误拒首行合法 LEFT gap8，也不得把 gap8 的 `inner=15` 当作旧 profiles 的嵌套错误。

## 逐例自检摘要

| 例 | p（bit） | P（B） | L（B） | T（B） | CRC 尾（LE bytes） |
|---|---:|---:|---:|---:|---|
| A | 10 | 2 | 7 | 13 | `9f 2b 0b 5e` |
| B | 9 | 2 | 7 | 13 | `90 dc 59 0e` |
| C | 12 | 2 | 7 | 13 | `1e 4c dd ef` |
| D | 49 | 7 | 7 | 18 | `a7 77 3d 86` |
| E | 69 | 9 | 7 | 20 | `ac 09 84 e9` |

**附加短尾 gap8 向量（规范编码器实际选择）：** flags=`0x15`，W=15,H=1，Y=`[0×14,128]`，U/V/A 全零（raw 46 B）。Y 短尾 uL=`[0×14,255]`：GH tag14 需 `4+14·1+12=30` bit，而 gap8 只需 `10+gamma(15)(7)+8=25` bit，故规范编码器在**短尾**发 gap8；实测 `p=59,T=19`，hex `514e4332150f01fec3ff0f70800304407fdd7c`；独立解码逐字节等于 raw。该实证同时否定 [yuva11/FORMAT.md](../yuva11/FORMAT.md) §3.2 “短尾 gap8 不可能更短”的括注（详见 SELF_AUDIT §5）。

`check_examples.py` 的独立解码器还通过了：PADDING、CRC、TRAILING、FLAGS（0x04、0x05、0x0D、0x1C、0x2C）、LEGACY、MAGIC、TRUNCATED、I420 首行 inner=15 先 GRAMMAR 再 inner=0 PREFIX、YUVA 首行 pred=1 PREFIX、合法非最短全零 gap8 可解、gap8 u==0 GRAMMAR、gap8 零段越块尾 RUN、tag14 转义 u<4 GRAMMAR、INDEX2 未写槽 GRAMMAR、RGB INDEX(EMPTY) GRAMMAR。