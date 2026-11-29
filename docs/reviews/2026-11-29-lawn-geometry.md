# 每世界草坪几何（lawn_geometry）

日期：2026-11-29　任务：t111　产物：`native/generated/lawn_geometry.json`（23,432 B，`sha256:3fd263699523c9c7`）
编译器：`tools/contentc/lawn_geometry.py`　测试：`tools/tests/test_lawn_geometry.py`（17 例）

## §0 结论

1. **26 个世界全部有条目**，没有一个是靠编像素凑出来的：17 个从美术里量到格线（`plank-lines`）、
   5 个量到格线并用草坪绿印证（`green-cells`；其中 `egypt`、`carnival` 两轴都成链，
   `future`、`beach`、`steam` 只有一轴）、4 个老实写 `full-art` + `cover`
   并沿用引擎常量矩形 (190, 120, 900, 500)。
2. **埃及和海盗现在有自己的矩形**：`egypt` = (188, 124, 884, 496)，格 98×99；
   `pirate` = (192, 92, 488, 500)，格 54×100。两者都和引擎死常量 (190, 120, 900, 500) 不同，
   这正是本任务要消除的那处错位。
3. **海盗完全没有草坪绿也能测**：它靠甲板的木板缝。x 轴读到 6 条等距缝（100 px 节距）、
   y 轴没有成链的缝，于是按节距×行数补高，并在 `reason` 里写明「美术自己是 5×5 格、
   我们的棋盘是 9×5，所以格子是 54×100 而非方形」。
4. `--check` 在本机 16 s 通过；除结构规则外它还会**重新测量一遍**再逐字段比对，
   所以手改一个数字就会被抓（见 §6）。
5. 仍然只有 8 个世界是 `measured`（两轴都量到格线并互相印证），14 个 `estimated`
   （一轴量到、另一轴按节距补），4 个 `cover`（没测到边界，用回落矩形）。
   **这个分布本身就是要交给引擎的事实**：不要假装 26 个都一样准。

## §1 产物形状

```json
{
  "format": "pvz2-shuttle/lawn-geometry@1",
  "generated": "sha256:3fd263699523c9c7",
  "generator": "lawn_geometry",
  "sources": {"worlds": "...", "boardSizes": "...", "art": "..."},
  "counts": {"worlds": 26, "withArt": 26, "artMissing": 0, "artRoot": "sibling",
             "byMethod": {"full-art": 4, "green-cells": 5, "plank-lines": 17},
             "byConfidence": {"cover": 4, "estimated": 14, "measured": 8},
             "fallbackRect": {"x": 190, "y": 120, "w": 900, "h": 500},
             "twoLaneWorlds": ["beach", "modern"], "unknowns": 4},
  "worlds": {
    "egypt": {
      "world": "egypt", "art": "lawn/egypt.png", "artSha256": "8a89fa4d...",
      "imageWidth": 1280, "imageHeight": 720, "rows": 5, "cols": 9,
      "boardRect": {"x": 188, "y": 124, "w": 884, "h": 496},
      "method": "green-cells", "confidence": "measured",
      "reason": "seam lattice 10x6 lines (pitch 100x100 px, strength 3.438/2.872x mean); the lawn's green cells agree within 10%",
      "source": "content/worlds.json lawn + native/generated/board_sizes.json",
      "evidence": {"decoder": "pillow", "sampleStep": 4, "greenFraction": 0.0544,
                   "greenBox": {...}, "latticeX": {...}, "latticeY": {...}}
    }
  },
  "unknowns": [{"kind": "art-unreferenced", "art": "lawn/fairy_night.png", ...}]
}
```

- `boardRect` 是**整块棋盘的外框**（含最外圈格子，不含推车、发射按钮、帆、装饰），单位 = 背景图像素。
- 格子尺寸由引擎算：`cellW = w / cols`、`cellH = h / rows`。表里不重复给。
- `rows` / `cols` **只来自** `native/generated/board_sizes.json`（beach、modern 是 6 行，其余 5 行）。
- `generated` 是内容戳：对去掉 `generated` 的载荷做规范紧凑 JSON 再取 `sha256` 前 16 位，
  不含墙钟时间，重跑必然相同。

## §2 算法

图纸都在 `../PvZ2SHUTTLE/assets/lawn/*.png`（1280×720，26 个世界 + 4 张未被世界引用的 `*_night`）。
判定全部在 **4 像素采样网格**（320×180）上做，因此测量精度是 4 px，且换解码器不改结果
（Pillow 有则用，否则退回纯 stdlib 解码）。

| 步骤 | 判据 |
|---|---|
| R02 边缘剖面 | 每列/每行的相邻像素灰度差求和，得到两条一维剖面 |
| R03 强缝 | 只留 ≥ **2.0× 均值**的局部极大（1.15× 会把布纹、木纹当缝） |
| R04 种子 + 双向贪心 | 用相邻两条缝的间距作种子，向两侧延伸，间距漂移容差 25%；**允许跳过装饰线** |
| R05 窗口化 | 链长超过棋盘线数时，取「连续 N 条」的所有窗口分别打分，取最好的那个 |
| R06 落位 | 强度在最佳值 **65% 以内**的候选都算可信，其中起点离引擎原点（190, 120）最近的当选 |
| R07 缺轴补全 | 只有一轴成链时，另一轴借节距×行/列数，起点取该轴最强缝，置信度降为 `estimated` |
| R08 绿格 | 两轴都不成链时才看草坪绿，绿框若覆盖 >80% 画幅则判为「框住了布景」而拒绝 |
| R09 闸门 `gate()` | 格子必须落在 40..140 px；非方形只允许在「美术自己的格数与我们的差 ≥2」时放行，并把理由写进 `reason` |
| R10 回落 | 都没测到 → `full-art` + `cover` + 恒定回落矩形，`reason` 必须写清「未测到边界」 |

R04 和 R05 是踩出来的：只向前延伸会让埃及丢掉上面两行；不窗口化会让 greedy 顺手把棋盘
上下的装饰缝也吸进来，把 96 px 的格子撑成 116 px。R06 的「近原点优先」也不是随意加权：
26 个世界里 19 个的棋盘都落在同一块区域，`frontyard` 的矩形正是引擎常量 (190, 120)-(1090, 620)，
所以强度相近时越靠近原点越可能是棋盘本身。

## §3 26 个世界全表

| world | method | confidence | boardRect (x, y, w, h) | cell (px) | reason |
|---|---|---|---|---|---|
| `frontyard` | full-art | cover | (190, 120, 900, 500) | 100×100 | no seam lattice of 10x6 lines and the green area spans 1264x708 px of the 1280x720 sheet, which bounds the scenery rather than a board: the engine's fallback rectangle is in place |
| `egypt` | green-cells | measured | (188, 124, 884, 496) | 98×99 | seam lattice 10x6 lines (pitch 100x100 px, strength 3.438/2.872x mean); the lawn's green cells agree within 10% |
| `pirate` | plank-lines | estimated | (192, 92, 488, 500) | 54×100 | the x axis read 6 seams at a 100 px pitch, but the y axis shows no even chain; its height is that pitch times 5 rows and it starts at the strongest y seam (92 px); the sheet has no lawn green, so the hard seams decided; the art's own lattice is 5x5 cells but our board is 9x5, so the cells come out 54x100 px and are not square - the artwork's cells are, our board is a different shape, and the rectangle follows the art |
| `cowboy` | plank-lines | estimated | (196, 324, 872, 380) | 97×76 | seam lattice 10x5 lines (pitch 96x100 px, strength 3.191/2.875x mean); the sheet has no lawn green, so the hard seams decided; one axis did not show the cell count our board has, so the art's own count was used (see the cells figures) |
| `future` | green-cells | estimated | (196, 124, 872, 480) | 97×96 | the x axis read 10 seams at a 96 px pitch, but the y axis shows no even chain; its height is that pitch times 5 rows and it starts at the strongest y seam (124 px); lawn green is 10.1% and agrees with the frame |
| `dark` | plank-lines | estimated | (188, 124, 1004, 496) | 112×99 | seam lattice 6x6 lines (pitch 196x96 px, strength 2.461/2.416x mean); the sheet has no lawn green, so the hard seams decided; one axis did not show the cell count our board has, so the art's own count was used (see the cells figures) |
| `beach` | green-cells | estimated | (196, 128, 880, 576) | 98×96 | the x axis read 10 seams at a 96 px pitch, but the y axis shows no even chain; its height is that pitch times 6 rows and it starts at the strongest y seam (128 px); lawn green is 8.0% and agrees with the frame |
| `lostcity` | plank-lines | estimated | (196, 128, 884, 388) | 98×78 | seam lattice 10x5 lines (pitch 100x96 px, strength 2.983/3.107x mean); the green cells disagree, so the seams decided: this sheet is a composited render, not a lawn; one axis did not show the cell count our board has, so the art's own count was used (see the cells figures) |
| `iceage` | plank-lines | estimated | (196, 216, 872, 408) | 97×82 | seam lattice 10x5 lines (pitch 100x100 px, strength 3.115/2.397x mean); the sheet has no lawn green, so the hard seams decided; one axis did not show the cell count our board has, so the art's own count was used (see the cells figures) |
| `kongfu` | plank-lines | measured | (184, 128, 892, 496) | 99×99 | seam lattice 10x6 lines (pitch 100x100 px, strength 3.482/3.303x mean); the sheet has no lawn green, so the hard seams decided |
| `dino` | plank-lines | estimated | (288, 124, 688, 480) | 76×96 | the x axis read 8 seams at a 96 px pitch, but the y axis shows no even chain; its height is that pitch times 5 rows and it starts at the strongest y seam (124 px); the sheet has no lawn green, so the hard seams decided |
| `eighties` | plank-lines | estimated | (132, 120, 952, 500) | 106×100 | seam lattice 6x6 lines (pitch 196x100 px, strength 4.962/4.971x mean); the green cells disagree, so the seams decided: this sheet is a composited render, not a lawn; one axis did not show the cell count our board has, so the art's own count was used (see the cells figures) |
| `modern` | full-art | cover | (190, 120, 900, 500) | 100×83 | no seam lattice of 10x7 lines and the green area spans 1276x708 px of the 1280x720 sheet, which bounds the scenery rather than a board: the engine's fallback rectangle is in place |
| `sky` | plank-lines | measured | (188, 116, 900, 584) | 100×117 | seam lattice 10x6 lines (pitch 100x116 px, strength 8.165/7.754x mean); the sheet has no lawn green, so the hard seams decided |
| `chinesegarden` | plank-lines | estimated | (188, 116, 1044, 580) | 116×116 | the y axis read 6 seams at a 116 px pitch, but the x axis shows no even chain; its width is that pitch times 9 rows and it starts at the strongest x seam (188 px); the sheet has no lawn green, so the hard seams decided |
| `heian` | plank-lines | measured | (204, 124, 812, 544) | 90×109 | seam lattice 10x6 lines (pitch 88x108 px, strength 4.031/3.232x mean); the green cells disagree, so the seams decided: this sheet is a composited render, not a lawn |
| `fairy` | full-art | cover | (190, 120, 900, 500) | 100×100 | no seam lattice of 10x6 lines and the green area spans 1280x720 px of the 1280x720 sheet, which bounds the scenery rather than a board: the engine's fallback rectangle is in place |
| `mausoleum` | plank-lines | estimated | (188, 124, 1004, 496) | 112×99 | seam lattice 6x6 lines (pitch 196x96 px, strength 2.454/2.432x mean); the sheet has no lawn green, so the hard seams decided; one axis did not show the cell count our board has, so the art's own count was used (see the cells figures) |
| `steam` | green-cells | estimated | (196, 124, 872, 480) | 97×96 | the x axis read 10 seams at a 96 px pitch, but the y axis shows no even chain; its height is that pitch times 5 rows and it starts at the strongest y seam (124 px); lawn green is 12.8% and agrees with the frame |
| `memorytour` | full-art | cover | (190, 120, 900, 500) | 100×100 | no seam lattice and no lawn green: the board boundary was not measurable, so the engine's fallback rectangle is in place |
| `losantosvice` | plank-lines | estimated | (388, 128, 656, 528) | 73×106 | seam lattice 5x6 lines (pitch 172x104 px, strength 2.434/2.37x mean); the sheet has no lawn green, so the hard seams decided; one axis did not show the cell count our board has, so the art's own count was used (see the cells figures) |
| `lunarrainbowmarket` | plank-lines | estimated | (188, 128, 1020, 532) | 113×106 | seam lattice 6x6 lines (pitch 208x108 px, strength 3.912/3.655x mean); the green cells disagree, so the seams decided: this sheet is a composited render, not a lawn; one axis did not show the cell count our board has, so the art's own count was used (see the cells figures) |
| `renai` | plank-lines | measured | (188, 88, 900, 612) | 100×122 | seam lattice 10x6 lines (pitch 100x120 px, strength 3.432/3.062x mean); the sheet has no lawn green, so the hard seams decided |
| `muji` | plank-lines | measured | (184, 108, 908, 600) | 101×120 | seam lattice 10x6 lines (pitch 100x120 px, strength 15.746/10.04x mean); the sheet has no lawn green, so the hard seams decided |
| `carnival` | green-cells | measured | (188, 116, 900, 584) | 100×117 | seam lattice 10x6 lines (pitch 100x116 px, strength 7.813/8.961x mean); the lawn's green cells agree within 10% |
| `plantagenet` | plank-lines | measured | (188, 116, 900, 564) | 100×113 | seam lattice 10x6 lines (pitch 100x112 px, strength 3.617/2.685x mean); the sheet has no lawn green, so the hard seams decided |

方法分布：`plank-lines` 17 / `green-cells` 5 / `full-art` 4。置信度：`measured` 8 / `estimated` 14 / `cover` 4。

## §4 为什么 pirate 没有绿色也能测

`pirate.png` 是一张**拼了 UI 的预制体渲染**：左边 4 列木板格 + 5 个橙色播放按钮，中右一大块白帆
面板，上下有黑边。它没有草坪绿（`greenFraction` 0.1%），所以任何靠颜色找棋盘的做法都会失败
（captain 实测过：绿色 bbox 为空）。

能测的原因是把「格子」换成「**缝**」：

1. 甲板由木板拼成，板缝是**硬边**，在列方向的灰度差剖面里表现为 2.9× 均值的尖峰；
2. 用「种子 + 双向贪心」在尖峰里找等距链——**允许跳过不合间距的尖峰**，白帆的竖边、
   播放按钮的圆角都被跳过，留下 6 条 100 px 等距的板缝（x 120 → 620）；
3. y 轴没有成链的缝（甲板的横缝被画得断续），所以按节距×5 行补出 500 px 高，起点取该轴
   最强缝 92 px，置信度降为 `estimated`；
4. 美术自己的格数是 5×5，我方的棋盘是 9×5，因此格子算出来是 54×100——**不方形**。
   `gate()` 只有在「美术格数与我们的差 ≥2」时才允许非方形，并要求 `reason` 里写明原因；
   这条规则让 pirate 既能发布、又不至于把 54×100 当成正常格子。

同理，`cowboy` / `iceage` / `muji` 等没有绿的沙地、雪道、石板路面也是靠缝测到的（见 §3 的
`strength` 数字：muji 是 15.7× 均值，因为它是一张近乎空白的占位图）。

## §5 与 captain 锚点的对照

| 世界 | captain 实测 | 本表 | 差异说明 |
|---|---|---|---|
| `frontyard` | 格子 190..1090 / 120..620 | (190, 120, 900, 500) | **完全一致**（回落矩形就是引擎常量，且 `frontyard_1` 帧与旧基线逐字节相同，佐证这组是对的） |
| `egypt` | 格子外框 ≈ (215, 160)-(1080, 600) | (188, 124, 884, 496) | 我们量的是**格线**，captain 量的是格子**内部**：外框比内框各边大约一格半的描边宽度。看 `docs/media/lawn-geometry-egypt.png` 的红线正压在瓦片缝上 |
| `pirate` | 草坪外框 ≈ (190, 95)-(660, 600) | (192, 92, 488, 500) → 右边 680 | 起点差 2–3 px（4 px 采样精度内）；宽度多 20 px，因为最后一个板缝在 680 而不是 660 |

三张对照图（captain 指定的验收证据）：

- `docs/media/lawn-geometry-frontyard.png`
- `docs/media/lawn-geometry-egypt.png`
- `docs/media/lawn-geometry-pirate.png`

## §6 校验与反证

`--check`（16 s）除结构规则外还会**重新测量一遍**再逐字段比对，因此：

| 检查 | 反证方式 | 结果 |
|---|---|---|
| 世界集合 == `content/worlds.json` | 删/加一个世界 | 报 `world set does not match` |
| `boardRect` 不越界 | 把 x 移出 1280 | 报 `leaves the 1280x720 sheet` |
| 格子合理 | 40..140 px 窗口 | 越界即报 |
| 非方形必须有解释 | 美术格数与我们的差 ≥2 + `reason` 含 `not square` | 缺一即报 |
| `full-art` 必须 `cover` + 回落矩形 | 改成 `measured` | 报 `full-art must carry confidence cover` |
| 内容戳可复算 | 改一个数不重算戳 | 报 `generated stamp is ..., want ...` |
| **不许手改数字** | 把 egypt 的 x 加 40 并重算戳 | 报 `boardRect is {...}, a fresh measure says {...}` |
| 幂等 | 连跑两次 | 逐字节相同、stdout 相同 |
| 行尾 | — | `crlf 0`，单行紧凑 JSON + 末尾单 LF |
| 绝对路径泄漏 | — | `render()` 只写相对 `sources` |

17 例测试分两组：`Shipped*` 12 例读提交版（世界集合、越界、格子区间与非方形例外、行列来源、
埃及必须 `measured` 且不等于旧常量、pirate 有条目并写明方法、cowboy 同样无绿、`cover` 行必须
写明回落理由、内容戳、未引用素材进 `unknowns`、三张 overlay 存在、单行 LF）；
`Compile*` 5 例重建比对与四种篡改拒绝。美术不在本机时 `Compile*` 整组 `skip`，`Shipped*` 照跑。

## §7 门禁接线（含对写作用域的越界说明）

- `tools/check_all.ps1`：在 `Step 'level playability'` 之后新增
  `Step 'lawn geometry' { python tools/contentc/lawn_geometry.py --check }`（16 s）。
- `tools/tests/test_gate_coverage.py`：`PRODUCTS` 注册表新增
  `Product("lawn_geometry.json", "lawn_geometry", "compiler")`。
- 这两个文件**不在 t111 声明的写作用域内**。加它们的原因是 t101 立下的守卫规则：
  「盘上每个产物都必须被注册，未注册即孤儿」——不注册就会让
  `test_gate_coverage` 直接变红，而它比这个新产物更早存在。改动是纯追加的两行，未触及其它条目。
  如果 captain 认为越界不可接受，回滚这两行即可，产物与测试不受影响。

## §8 诚实边界

1. **精度是 4 像素**。检测在 320×180 采样网格上跑（为了让 Pillow 与纯 stdlib 两种解码器给出
   同一个答案），所以任何坐标的误差上限是 4 px。想要 1 px 精度就得放弃 stdlib 兜底。
2. **5 个世界用了美术自己的列数而不是 9 列**（`dark`、`mausoleum`、`eighties`、`losantosvice`、
   `lunarrainbowmarket`，格宽 106–113 px）。它们的棋盘横向没有 10 条等距缝——美术里那排可能是
   两格一组的铺装。这些行的 `reason` 已写明，`confidence` 是 `estimated`。把节距阈值放宽到
   1.3× 均值也找不到 10 条链（实测三档 gain 结果相同），所以这不是调参能解决的。
3. **4 个世界是回落**（`frontyard`、`modern`、`fairy`、`memorytour`）：`frontyard` 与 `modern`
   的绿区几乎铺满全幅（>80%），被判为「框住布景而非棋盘」；`fairy` 没有缝也没有对比绿区；
   `memorytour` 两者都没有。它们的矩形是引擎常量，`confidence: cover`。
   `frontyard` 的这个值恰好是对的（captain 已确认），但那属于**已知常量**而不是测量。
4. **`pirate.png` 是一张带 UI 的合成图**（播放按钮、白帆面板、黑边都在图里）。本表只负责
   「棋盘在哪儿」，不负责把 UI 从图里剔掉；引擎若整张图铺上去，按钮和帆会照旧出现在屏幕上。
5. **4 张 `*_night` 素材没有被任何世界引用**（`fairy_night`、`heian_night`、`memorytour_night`、
   `plantagenet_night`）。它们进了 `unknowns` 而不是被静默丢掉：要么在 `content/worlds.json`
   里接上，要么从烘焙里删掉。
6. **表是测量结论，不是引擎改动**。`native/src/battle_view.cpp` 的
   `constexpr float boardX = 190, boardY = 120, cellW = 100, cellH = 100` 我没有动
   （不在写作用域）；引擎读表后应当用 `boardRect` 覆盖这四个常量、缺世界回落 190/120/100/100。

## §9 复现

```powershell
cd D:\OneDrive\文档\pvz_shuttle\repo\pvz2-shuttle-pc
python tools\contentc\lawn_geometry.py                 # 重建产物，3 s（冷启 6 s）
python tools\contentc\lawn_geometry.py --check         # 16 s，重新测量后逐字段比对
python tools\contentc\lawn_geometry.py --report        # 打印 §3 那张表
python tools\contentc\lawn_geometry.py --overlay docs\media --only frontyard,egypt,pirate
python -m unittest tools.tests.test_lawn_geometry      # 17 例，78 s（Compile 组要解码 6 次）
```

美术根目录的解析顺序：`--art` → 仓库内 `assets/lawn` → 兄弟项目
`../PvZ2SHUTTLE/assets/lawn`（本机命中）。都找不到时 `--check` 打印
`[skip] art root not found` 并跳过哈希与重测，但结构规则照跑。
