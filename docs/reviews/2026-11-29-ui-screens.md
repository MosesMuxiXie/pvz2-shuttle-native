# 2026-11-29 三屏美术化（t112 / t113 P1）

范围：`native/src/menu_view.{hpp,cpp}`、`native/src/worldmap_view.cpp`、`native/src/level_select_view.cpp`。
不动 `battle_view.*`、`main.cpp`、`CMakeLists.txt`（队长接线）。未 commit。

## 0. 结论

三屏都从「深色表格」换成了「有背景、有卡片、有状态角标」的界面，同一帧里没有重叠与溢出（截图自证），既有 JSON 键与键盘语义未变，三个 ctest 全绿。名字与星级是这张屏上最容易被误读的部分，所以两条口径写在代码注释与本文里：关卡名在缺少本地化文本时会显式退回 `<世界中文名> 第 N 关`（不露 `SHUTTLE - AE - Day 1`），星级只按存档点亮。

## 1. 三张图

| 屏 | 路径 | 字节 | sha256（前 12） | 尺寸 |
| --- | --- | --- | --- | --- |
| 主菜单 | `build/t112/final/menu.png` | 651,108 | `483d0d69ed9c` | 1280×720 |
| 世界地图 | `build/t112/final/worldmap.png` | 788,630 | `9753e3985931` | 1280×720 |
| 选关 | `build/t112/final/level-select.png` | 68,067 | `6293a00c2f86` | 1280×720 |

复现：

```powershell
$exe='C:\pvzbuild\ui3\Release\PvZ2SHUTTLE.exe'; $assets='D:\OneDrive\文档\pvz_shuttle\PvZ2SHUTTLE\assets'
& $exe --menu          content --assets $assets --frames 2 --snapshot build\t112\final\menu.png
& $exe --worldmap-screen content --assets $assets --frames 2 --snapshot build\t112\final\worldmap.png
& $exe --level-select  content --world frontyard --assets $assets --frames 2 --snapshot build\t112\final\level-select.png
```

## 2. 主菜单

**改了什么**

- 背景铺 `ui/bg_home.jpg`（`drawCover`：按 `max(1280/w, 720/h)` 等比铺满，不拉伸），再压一层 `rgb(8,14,18,168)` 暗幕，保证 26 号字在任意画面上有对比。
- 十行共用一块 `ui/panel.png` 九宫格（`drawNineSlice`，切片 28 px，目的矩形 `{360, 104, 560, 560}`）；无 `panel.png` 时退回半透明深色填充，屏幕仍成立。
- 选中行左边挂 `ui/seedpacket.png`（40×36，x = 行左 − 52），行内加 6×6 状态方块（可选 = accent 绿，禁用 = `rgb(92,104,110)`），选中行描 accent 边框。
- 禁用行的原因（「没有可继续的存档」）改成**右对齐**在行尾：早先紧贴标签右侧，26 号「继续游戏」+16 号说明挤成一串。
- 页脚加一条 `rgb(10,17,21,210)` 底带，提示行 18 号在 (40,672)，存档路径 16 号在 (40,696)。

**对齐依据**

| 元素 | x / y（px） | 尺寸 / 字号 |
| --- | --- | --- |
| 行面板 | 360, 104 | 560×560（十行 52 步长） |
| 行矩形 | 400, 132 + i×52 | 480×44 |
| 行文字 | 行左 + 32, 行顶 + 16 | 26 |
| 状态方块 | 行左 + 12, 行顶 + 20 | 6×6 |
| 种子包图标 | 行左 − 52, 行顶 + 4 | 40×36 |
| 禁用原因 | 行右 − 18 − 文本宽, 行顶 + 20 | 16 |
| 页脚提示 / 路径 | 40, 672 / 40, 696 | 18 / 16 |

**还剩什么**：行高固定 44，十项正好 560，若菜单再加一项就会顶到页脚带（现在是 132+9×52+44 = 644，页脚带从 660 起，余量 16）。

## 3. 世界地图

**改了什么**

- 布局从「两列 × 13 行文字行」换成 **5 列 × 6 行的卡片网格**（列优先，`perColumn = 6`，←→ 仍然整列跳，语义与原来一致）。
- 每张卡画该世界的 `world/<id>.png`（`drawThumbnail`：按 `max()` 裁切并取中间偏下 `bias=0.55`，因为棋盘在地图下半部）；锁定世界把纹理 alpha 调到 96 再恢复 255，所以「没解锁但仍认得出是哪个世界」。
- 卡片文字两行：名字 16 号（`ellipsize` 到 `card.w − 12`，148 宽放不下「月虹市场」四个字加边距时才截断）、`95关 ★0` 11 号。
- 门的要求从整句（「1 把钥匙」52 px，会盖住缩略图）改成**角标药丸**：`钥匙 N` / `★ N` / `锁`，画在卡片右上、带 `rgb(10,16,20,216)` 底；整句留在右侧详情面板。
- 「已通关」标记从 `✓` 改成文字「通关」（字体没有 U+2713，原样是豆腐块）。
- 右侧详情面板顶部加 150 高横幅（该世界大图 + accent 分隔线），正文 y 从 258 起，内容与原来一致（名字、`id · state`、描述、门票、关卡/门、回车提示）。
- 背景用**所选世界**的大图 + `rgb(8,14,18,208)` 暗幕：翻列时整屏换景，卡片仍压得住。

**对齐依据**

| 元素 | x / y（px） | 尺寸 / 字号 |
| --- | --- | --- |
| 卡片 | 30 + col×158, 92 + line×96 | 148×88 |
| 缩略图 | 卡内 +4, +4 | 140×54 |
| 卡名 | 卡左 + 6, 卡顶 + 58 | 16 |
| `N关 ★K` | 卡左 + 6, 卡顶 + 74 | 11 |
| 门角标 | 卡右 − 14 − 文本宽, 卡顶 + 4 | 12 + 8 内距 |
| 详情面板 | 840, 92 | 400×560 |
| 横幅 | 856, 108 | 368×150 |

**还剩什么**：世界之间没有连线/路径（原版是关卡路径图，不是卡片墙）；26 张缩略图直接取 OBB 里的世界图，没有原版卡片边框与木纹底。

## 4. 选关

**改了什么**

- 列表（14 行 × id 文本）换成 **4×4 卡片网格**（16 关/页，↑↓ 换行、←→ 换格、PgUp/PgDn 整页、鼠标按同一格命中）。
- 每张卡：`#index` 14 号、三颗星（`★`/`☆`，每格 20 px，点亮 `rgb(236,196,92)`、空 `rgb(96,106,112)`）、中文标题 18 号（`ellipsize` 到 `card.w − 20`）、关卡 id 13 号、`玩法 N` 14 号、通关用左侧 4 px accent 竖条 + 右下「通关」14 号。
- 标题解析：`loc::load(<content 根>)` + `extra["name_key"]`（去 `[` `]`）→ `loc::resolve`。**解析结果里带 `SHUTTLE` 或等于键名的一律弃用**，因为本仓的草坪文本把 `EGYPT_LEVEL_NAME` 这类键定义成 `SHUTTLE - AE - Day {LEVEL_NUMBER}`，那是导入痕迹而不是关卡名。退回顺序是「id 末尾数字 → `extra.level_number` → `index`」，所以 `frontyard_11` 显示「前院 第 11 关」而不是跟着章节重复的「第 1 关」（这是看图时发现并修掉的第一处）。
- 详情面板保留原来的字段，但标题/星数改成可读形式：星数一行文字 + 右端三颗星（同一行左文右星，之前两者叠在一起），id 用 dim 色，`玩法` 后面仍是 chips（未接入的带「（未接入）」）。
- 背景加该世界地图 + `rgb(9,15,19,150)` 暗幕（214 时几乎看不见图，150 时卡片仍然清楚）；页脚改为 `1–16 / 175`，存档路径 `ellipsize` 到 1200 宽（原来被右边界直接切断）。

**对齐依据**

| 元素 | x / y（px） | 尺寸 / 字号 |
| --- | --- | --- |
| 卡片 | 40 + col×190, 116 + row×122 | 176×112 |
| `#index` / 星 | 卡左 + 12 / 卡右 − 8, 卡顶 + 6 | 14 / 三格各 20 |
| 标题 | 卡左 + 10, 卡顶 + 28 | 18 |
| id / `玩法 N` / 通关 | 卡左 + 10, 卡顶 + 54 / +76 / 右下 +76 | 13 / 14 / 14 |
| 页脚 `a–b / n` | 40, 604 | 16 |
| 详情面板 | 840, 116 | 400×504 |
| 底部提示 / 存档 | 40, 664 / 40, 692 | 18 / 16 |

**还剩什么**：卡片上没有章节分组（frontyard 175 关平铺成 11 页）；没有原版的关卡节点连线；没有缩略图（关卡层面的截图资产本仓没有）。

## 5. 既有契约未变

- JSON 键：`worldMapScreenJson` 仍是 `worlds/unlocked/completed/stars/keys/selected/entered/level/clearedWorlds/almanac{plants,zombies}/garden{drops}`；`levelSelectJson` 仍是 `world/levels/cleared/selected/badges[{label,kind?,wired,marker?}]`；`--menu` 的 `choice` 未动。三屏都没有新增/删除键（只改了绘制与内部布局常量）。
- 键盘：世界地图 ↑↓ 单步、←→ 整列（`perColumn = 6`）；选关 ↑↓ 整行、←→ 单格、PgUp/PgDn 整页、Enter/Esc 不变；主菜单 ↑↓ 只落在可选行。
- 渲染测试的硬断言仍满足：`menu_render`（10 项、选中项 ink≥420、两次渲染逐字节相同、缺字体抛 `font_zh.ttc`）、`level_select`（行数与 `frontyard` 关卡数相等、`cleared==2`、`rows.front().id=="frontyard_1"`、选中卡 ink≥120、两次渲染相同、未知世界 0 行仍出图）、`worldmap`（26 个世界、`entered/level` 语义）。

## 6. ctest 原文

```
Test project C:/pvzbuild/ui3
    Start  3: worldmap
1/3 Test  #3: worldmap .........................   Passed    0.19 sec
    Start 46: menu_render
2/3 Test #46: menu_render ......................   Passed    2.36 sec
    Start 47: level_select
3/3 Test #47: level_select .....................   Passed    2.01 sec

100% tests passed, 0 tests failed out of 3
```

注：`ctest -R '^(menu_render|worldmap|level_select|level_select_render)$'` 只匹配到 3 个测试——本仓的桌面渲染测试注册名是 `level_select`（可执行文件叫 `level_select_render_test`），没有单独的 `level_select_render` 测试名。三个测试就是这条命令能匹配到的全部。

## 7. 仍然最不像原版的两处

1. **没有原版的卡片外壳与路径图**。原版世界地图是「一张大地图 + 关卡节点 + 弯曲路径」，卡片墙只是把 26 个世界排整齐；选关屏同理，没有章节分组与关卡节点连线。要靠近原版，需要先把「每个世界在地图上的坐标/路径」变成数据（本仓没有这份数据），再谈画法。
2. **关卡名是生成的，不是原版文案**。仓库里没有本地化文本表（`resolved.titleZh` 只说明 OBB 里查到了键），而草坪文本把 `*_LEVEL_NAME` 定义成 `SHUTTLE - …` 这种导入串，所以 1724/1809 关最终显示的是「神秘埃及 第 12 关」。这正确、可读、且不撒谎，但它不是原版名字。要还原，需要把 `pkg_0231/0232` 的 19,055 条文案真正接进 content（本任务范围之外）。

## 8. 过程中的环境事实（都不是本次改动引入）

- 三个旧桌面测试曾集体链接失败：`pvz_launcher` 里加了 `shop_view.cpp`（商店入口接线）而它们的链接行没有 `pvz_shop`，报 5 个未解析符号；队长在 `native/CMakeLists.txt` 的三行里补 `pvz_shop` 后恢复（现在 L562/L569/L574）。
- `PvZ2SHUTTLE` 一度缺 `pvz::locateContentRoot` / `pvz::runGame`（`game_loop.cpp` 未进源列表），同样由队长补 `pvz_game_loop` 后恢复。
- 构建期间 `native/src/almanac_view.cpp:703` 被别人写到一半（`C3493: 'metagame' cannot be implicitly captured`），用「等 85 秒重试」跨过；这不是我的文件。
- 看图修掉的三处：关卡号用 `index` 导致 11–16 号全显示「第 1 关」；`星数 N` 与三颗星重叠；`✓` 在 `font_zh.ttc` 里是豆腐块（改文字「通关」，世界地图同理）。

## 9. 第二轮：去调试文字、缩略图回退、焦点与暗幕

第二轮针对「看起来没做完」的四处，文件仍是 `native/src/{menu_view,worldmap_view,level_select_view}.cpp`（未碰 `main.cpp` / `CMakeLists.txt` / `battle_view.*`）。

### 9.1 世界地图右栏：不再露 id 与英文状态

改前右栏第二行是 `frontyard · available`，第三段是 `关卡 175 · 世界门 0`，进入提示是 `回车进入 frontyard_1`。三处都是内部字段直出。

| 位置 | 改前 | 改后 | x / y |
| --- | --- | --- | --- |
| 右栏第一行 | `前院`（28 px） | 不变 | (864, 258) |
| 右栏第二行 | `frontyard · available`（16 px muted） | `可进入` / `已通关` / `需要 N 把钥匙` / `需要 N 颗星` / `尚未开放`（18 px accent） | (864, 292) |
| 右栏事实行 | `关卡 175 · 世界门 0`（18 px） | `175 关 · 世界门 0` | (864, 366) |
| 右栏进入提示 | `回车进入 frontyard_1`（18 px accent） | `回车进入 前院 第 1 关`（18 px accent） | (864, 412) |

状态文案由 `stateLabel(const WorldStatus&)` 一处产出：`completed` → `已通关`，`available` → `可进入`，`locked` 时按 `requiredKeys` / `requiredStars` 分别是 `需要 N 把钥匙` / `需要 N 颗星`，都没有则 `尚未开放`。`levelLabel()` 与选关屏同一规则（世界中文名 + 第 N 关，N 取 id 末尾数字）；关卡找不到时退成 `回车进入这一世界`。

### 9.2 选关详情：标题与第二行都只留中文

| 行 | 改前 | 改后 | y |
| --- | --- | --- | --- |
| 标题 | `前院 第 1 关`（24 px） | 不变 | 140 |
| 第二行 | `前院 · 序号 1`（18 px muted） | `第 1 关 · 共 175 关`（18 px muted） | 178 |
| 第三行 | `frontyard_1`（14 px dim） | 已删除 | — |
| 星数 | `星数 3` + 右端三星 | 不变，上移 34 px | 212 |

id 只保留在 JSON 里（`levelSelectJson` 的 `selected` 与 `levels`）。这里刻意没有把 id 放回屏幕：一屏 16 张卡已经用编号与中文标题区分，id 只是导入拼写。

### 9.3 世界卡缩略图：不是噪点，是裁切

结论先行：**`assets/world/<world>.png` 本身是干净的 1280×720 插画，不是噪点**。判定过程：

1. 直接打开 `PvZ2SHUTTLE/assets/world/egypt.png`（642,737 B，1280×720）——画面是漂浮岛 + 星空，边缘与色阶都正常，没有 fmt150 那种花屏。
2. 复原旧裁切：`drawThumbnail` 用整幅 1280 宽按 cover 缩到 140×54，缩放系数 0.109，主体（岛）只占画面中间约 1/3，54 像素高再被压一次，于是「糊成一团」。`assets/lawn/*.png` 是平铺草坪/地砖（`egypt.png` 1,276,796 B），换上去只会变成一块草地，辨识度更低——所以**没有采用 lawn 回退作为主路径**。
3. 对比三种裁法（`build/t117/thumb-trials.png`、`thumb-zoom.png`）：全幅 cover（旧）→ 糊；45% 中心窗 → 能认出岛；32% 中心窗 → 岛体、椰树、断裂边缘都清楚。

改法：`drawThumbnail` 取 `constexpr float kThumbZoom = 0.32f` 的中心窗（`cropW = w * 0.32`、`cropH = cropW * dst.h / dst.w`，等比，不拉伸），再铺满卡面 148×54。`lawn/<id>.png` 只在 `world/<id>.png` 缺失时兜底（例如裁剪过的资源目录），代码注释写明这个顺序。

对比图：`docs/media/ui-worldcards-before.png`（旧整幅 cover）与 `docs/media/ui-worldcards-after.png`（32% 中心窗），各含 `神秘埃及` / `海盗港湾` / `回忆之旅` 三行。

### 9.4 主菜单焦点与选关暗幕

| 改动 | 改前 | 改后 | 数值 |
| --- | --- | --- | --- |
| 行首焦点标记 | 每行 `{rect.x + 14, rect.y + 20, 6, 6}` 的绿方块（未选中是灰方块，看起来像掉了一个图标） | 只有选中行画整行左侧竖条 `{rect.x, rect.y, 6, rect.h}` | 竖条 x = 400..406，y = 行顶，高 44 |
| 选中行底色 | `palette.itemSelected` = `rgb(52, 82, 66)` | `rgb(66, 104, 80)`（更亮，补上竖条让出的注意力） | 十行同一 x/y，文字仍从 `rect.x + 32` 起 |
| 未选中行 | 有灰方块 | 不画任何标记 | 文字不位移（无占位） |
| 选关全屏暗幕 | `rgb(9, 15, 19, 150)` | `rgb(9, 15, 19, 92)` | 覆盖整屏 1280×720 |
| 选关左侧竖条 | `rgb(12, 19, 24, 140)` | `rgb(12, 19, 24, 72)` | `{0, 96, 820, 544}` |
| 卡片边框 | 只有选中卡有 accent 边框 | 未选中 `palette.dim` 1 px；选中 `palette.accent` 1 px + 外扩 1 px 再一圈（视觉 2 px） | 卡 176×112，外框 `{card.x-1, card.y-1, card.w+2, card.h+2}` |

**另外修掉一个真 bug（第二轮才发现）**：选关屏从没设置过 `SDL_SetRenderDrawBlendMode(..., SDL_BLENDMODE_BLEND)`。没有混合时 SDL 把 alpha 直接写进目标，截图里暗幕那一层是「半透明像素」，看图软件按白底合成，于是整屏发灰、世界图消失——这也是「暗幕很重」的真正原因之一。加了混合后同一张 92 的暗幕直接透出 `frontyard.png`（`build/t112/final2/level-select.png` 中可见岛屿与星空）。世界地图那边本来就有这行，故不受影响。

### 9.5 三张新图

| 文件 | 字节 | sha256（前 12） |
| --- | --- | --- |
| `build/t112/final2/menu.png` | 649,353 | `BFBC5509BFFB` |
| `build/t112/final2/worldmap.png` | 810,671 | `A8B9EF1B3B6A` |
| `build/t112/final2/level-select.png` | 260,910 | `19E967A5AEC4` |

均 1280×720，`--frames 2`，`--progress build/t117/progress.json`（4 星 2 钥匙、frontyard 前两关已通）。

### 9.6 回归

```
$ ctest -C Release -R '^(menu_render|worldmap|level_select)$'
1/3 Test  #3: worldmap .........................   Passed    0.12 sec
2/3 Test #46: menu_render ......................   Passed    3.40 sec
3/3 Test #47: level_select .....................   Passed    2.49 sec

100% tests passed, 0 tests failed out of 3
```

三条既有硬断言仍在（测试自身原文，未改断言）：
- `menu render tests passed`：`items == 10`、两次渲染逐字节相同、`selectedRect` 内 inset 4 的 240×46 带 ink ≥ 420、缺字体抛 `font_zh.ttc`。
- `level_select render tests passed (levels=175, cleared=2, ink=...)`：行数 = 该世界关卡数、`cleared == 2`、`selected == 0`、`rows.front().id == "frontyard_1"`、inset 6 的 ink ≥ 120、两次渲染逐字节相同、未知世界 0 行仍出图。
- `worldmap tests passed`：世界数、门与状态判定、JSON 键。

### 9.7 JSON 键未变的证据

不是「看起来没动」，而是可以对字节：三个文件的 JSON 函数在改动前后**逐字符相同**（用 `git show HEAD:<file>` 与工作树逐行比对，从函数首行到文件尾）：

```
native/src/worldmap_view.cpp :: from 'Json worldMapScreenJson(...)' :: identical=True :: sha12=16E68052B120
native/src/level_select_view.cpp :: from 'Json levelSelectJson(...)' :: identical=True :: sha12=3F2DC01B47A0
```

对应 `git diff` 的 hunk 到 `worldmap_view.cpp:551` / `level_select_view.cpp:530` 为止，而两个 JSON 函数分别在 575 / 562 行之后，未被任何 hunk 触及。CLI 侧同一份数据的键也照旧：

```
--worldmap-screen → {"completed":0,"entered":"","keys":2,"level":"","selected":"frontyard","stars":4,"unlocked":25,"worlds":26}
--level-select     → {"cleared":2,"levels":175,"selected":"frontyard_1","world":"frontyard"}
```

### 9.8 这一轮还剩什么

- 世界地图卡上的「钥匙 1」角标压在缩略图右上角，缩略图放大后更挤；要彻底干净，需要把角标移到卡外或改成行内文字（本轮未动，因为会改卡片高度与命中框）。
- 选关行的 `frontyard_1` 仍是卡片上的小字 id（详情里已删）。若用户也不想要卡片上的 id，需要同时调整 4 列卡片的行距（当前 13 px 行占 `card.y + 54`）。
- 世界地图与选关仍未画「关卡节点 + 连线」，那需要地图坐标数据（见 §7）。
实测三条（`C:\pvzbuild\ui3\Release\*_test.exe` 原文）：

```
menu render tests passed (ink=4837)
level select render tests passed (levels=175, cleared=2, ink=1158)
worldmap render tests passed
```
