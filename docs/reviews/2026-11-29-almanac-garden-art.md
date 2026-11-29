# 图鉴立绘 + 模板清理，花园格子画面（S8-art）

任务：t113（t114 图鉴立绘与模板清理、花园格子画面）。写作用域：`native/src/almanac_view.*`、`native/src/garden_view.*`、`native/tests/almanac_test.cpp`、`native/tests/garden_test.cpp`、本报告。`main.cpp`、`native/CMakeLists.txt`、`shop_*`、`battle_view.*` 未改动。

## 一 做了什么

| 屏 | 之前 | 现在 |
| --- | --- | --- |
| 图鉴 | 左侧一列空着；详情正文原样打印 `{KEYWORD}范围：{STAT}…`；列表无图标 | 左侧 208×430 立绘框（第一帧，画不出时虚线框 +「暂无立绘」+ id 说明 + 「立绘：第一帧 / 立绘：同族匹配」）；列表每行 26×24 图标；正文在**加载期**清理成纯文本；详情里 `阳光 / 生命 / 族·类型` 走 loc 表 |
| 花园 | 左栏是四张 Zen 表的名字 + 9 条键值 + 12 个 76×28 的小方块 | 4×3 的 96×96 盆位格子（有植物画立绘，没植物画描边空盆 +「空盆」，锁定画「锁」，可收获画「可收获」）；顶部 `掉落物 65 · 盆 12 · 已种 N` + `Zen 4/4`；右侧按焦点显示该盆（编号/键/位置/解锁序/状态/植物名 `中文名 (id)` / 立绘来源 / 可收获）或掉落物详情；`Tab` 切焦点，方向键选盆 |

两屏都只在 JSON 上**加键**，旧的四个键含义不变。

## 二 立绘：从哪些资产来，覆盖率多少

取图链（`loadPortraits`，四步，命中即停）：

1. `resolveArt(assetRoot, index, art, popAnim)` —— `content/plants.json` 的 `art`（`db/plants/<X>` 的 web export）优先，其次 `plants_from_pack.json` 的 `packFacts.popAnim`；
2. 按 `popAnim` 精确命中 `db/shuttle/index.json` 的 1134 条 `shuttle_*`；
3. 名字规范化后精确命中 `norm / norm+basic / norm+default / norm+idle`；
4. **子串包含**：候选名与 id 规范化名任一方向包含，长度双向放宽 12，取最长候选，来源标 `fuzzy`。

第 1、2 步用到的 id 原本只有 `content/plants.json`（149 行）、`zombie_roster.json` 的 `added[]`（56 条）、`plants_from_pack.json`；这导致 428 个僵尸只有 **46** 个能出图。现在 `loadPortraits` 还会读 `metagame.json` 的 `almanac.plants` / `almanac.zombies` 全量 id（167 / 428），让第 3、4 步覆盖到屏幕上真正列出的每一行。

实测（almanac 测试打印，真实资产树 `PvZ2SHUTTLE/assets`）：

```
plants=167, zombies=428
plantPortraits=164  (missing 3)
zombiePortraits=256 (missing 172)
fuzzy=246           (其中植物 26、僵尸 220)
```

- 无立绘的 3 个植物、172 个僵尸在屏幕上落回「暂无立绘」框，框里写 `<id> 在 assets 里没有图集`；这一屏不会因此空掉。
- `fuzzy` 是**同族近似**：例如 `atlantis_armor1` 命中 `AtlantisArmor` 骨架。它只在 1–3 步全落空时才用，来源写进 `portraits.fuzzy` 计数，报告里可区分「精确」与「近似」。
- 权威资产事实：`db/plants/*`（web export）的 `armature.bounds` 是**角色外廓**（`PeashooterPLANT` = 135.2×140.7）；`db/shuttle/*` 的 `bounds` 是**图集页尺寸**（512 / 1024 / 2048 / 4096）。按 bounds 缩放后者会把植物画成一条缝，所以立绘改成「先量再画」。

### 立绘的绘制方式（`drawPortrait`）

1. 建一张与框同尺寸的 `SDL_TEXTUREACCESS_TARGET` 纹理，把模型以 `scale=1`、原点在纹理中心画一次；
2. `SDL_RenderReadPixels` 逐像素找 alpha ≥ 24 的包围盒（这就是这一帧真正用到的像素）；
3. `scale = min(框宽*0.9/用量宽, 框高*0.9/用量高)`，偏移 = `-scale × (包围盒中心 − 纹理中心)`；
4. 回到主 renderer，按框剪裁正式画一次。

两种 rig 都用同一条路径：web export 的 bounds 本来就能用，SHUTTLE 图集只有量出来才知道。**剪裁恢复必须写 `SDL_SetRenderClipRect(renderer, previous.w > 0 && previous.h > 0 ? &previous : nullptr)`** —— SDL 用空 rect 表示「无剪裁」，把空 rect 还原回去会把整帧后续绘制裁光（调试时确实出现过「只剩左列和图标、正文全白」）。

## 三 模板清理：屏幕上不许出现花括号

`lawn_strings.json` 19,055 个键里有 **5,026** 个含 `{`，植物描述形如 `{KEYWORD}范围：{STAT}草坪上的任何地方`、`{FLAVOR}…`。`cleanTemplateText(raw, values)` 的规则：

| token | 处理 |
| --- | --- |
| `KEYWORD` `STAT` `FLAVOR` `ICON` `SOUND`，以及前缀 `SAY:` `NPC_ENTER:` `EXCITED:` `PLAYFUL:` `SFX:` `VOICE:` | 版式/语音标记，**直接删除**（句意保留） |
| `PLANT_NAME` `PLANT` `ZOMBIE_NAME` `NAME` `WORLD` `COST` `HP` `FAMILY` | 用本行已知值**替换**（名字、世界、阳光、血量、家族） |
| 其它（`TOTAL` `CURRENT` `NUMBER` `LEVEL_NUMBER` …） | **整句删除**，token 记进 `unknowns`（去重，不带花括号） |
| 兜底 | `stripTemplateBraces` 逐字符丢弃任何残留的 `{` `}` |

清理发生在 **`readEntries` 构图那一处**（不是绘制时），所以 `AlmanacEntry::description` 本身就不含花括号，面板、JSON、以后任何消费者看到的是同一份文本。删掉的 token 汇总进 `AlmanacData::textUnknowns`，帧 JSON 的 `templateUnknowns` 就是它（本资产树为 `[]`：植物全部是版式标记，没有不可填的占位）。

测试钉住了三件事：所有 167 + 428 行 `description` 不含 `{`/`}`；`cleanTemplateText("{KEYWORD}冷却：{COOLDOWN} 秒，血量 {HP}。{FLAVOR}很香。", {COOLDOWN:7.5, HP:300})` 含 `7.5`/`300` 且 unknowns 空；`cleanTemplateText("前一页。{TOTAL} 个僵尸。最后一页。")` 只删中间那句、`unknowns[0] == "TOTAL"`。

## 四 花园版式坐标（1280×720）

| 元素 | 坐标 |
| --- | --- |
| 顶栏 | `y 0..76`，标题「花园」`x=40,y=14,30px`，计数 `x=128,y=22,20px`，右上 `Zen 4/4` |
| 左「禅境花园」面板 | `{32, 88, 620, 560}`；标题 `(52,100,22px)`；四张表名从 `x=184,y=106,15px` 一行排开；`盆位 12 · 已种 N · 植物奖励表 3 张` 在 `y=140` |
| 盆位格子 | `4×3`，`96×96`，间距 `20`，左上角 `kPotX=120, kPotY=200`；格内左上 `PositionKey`（13px）、右上「锁」、底部「可收获」、中间立绘或「空盆」 |
| 说明三行 | `y=566`（种植状态）、`y=590`（`存档：<path>` 或「存档：无（PVZ_PROGRESS 未设置）」）、`y=614`（表的 note） |
| 中「掉落物」列表 | `{672, 88, 280, 560}`；标题 `y=100,19px`；焦点提示 `y=126,13px`；首行 `y=158`，行高 `28`、步距 `30`；页脚 `y=158+12*30+8` |
| 右详情面板 | `{976, 88, 272, 560}`，焦点=盆显示盆信息，焦点=掉落物显示采集品（标题/品类/商店匹配/价格/掉落来源） |
| 页脚 | `y=664,18px` 键位提示；`y=690,15px` 数据路径 |

键位：`Esc` 退出、`Tab` 切焦点、焦点=盆时 `←→` ±1 / `↑↓` ±4 / `PgUp·PgDn` ±12，焦点=掉落物时沿用 `↑↓`/`PgUp·PgDn` 翻页；鼠标点格子或行会连焦点一起切换。`result.selectedRect` 现在跟随焦点（盆格也给出矩形），测试可采样。

## 五 存档与 fixture

`metagame.json` 的 `garden.zenGarden.pots` 12 条只有 `Position` / `PositionKey`（数字 0,1,2,100…302）/ `UnlockIndex` / 部分 `IsLocked`（True×6、缺省×6），**没有「哪盆种了什么」**——原版把种植状态放账号侧。所以：

- 新增 `applyGardenPlantings(GardenData&, const std::filesystem::path& saveFile)`，读 `{"zenGarden":{"pots":[{"slot":N,"plant":"id","harvestable":bool}]}}`；
- 缺文件 / 坏 JSON / 没有 `zenGarden` 块都**不抛**，只写 `data.note`（「存档没有 zenGarden 块：12 个盆位保持为空（原版把种植状态放账号侧）」）；
- `renderGardenHeadless` 从 `envPath("PVZ_PROGRESS")` 取存档路径（`main.cpp` 的 `--garden` 不传 progress，而 `main.cpp` 不在写作用域）；
- 截图用的是 fixture `work/zen-garden-demo.json`（slot 0 `peashooter` 可收获、slot 5 `sunflower`、slot 11 `wallnut`），只为让人眼看到立绘；**默认存档仍是 12 个空盆**。

顺带修掉两个真实缺陷：`readZen` 原先用 `textField(pot,"positionKey")` 读小写键，而 JSON 是 `PositionKey` **且为数字** → 12 个盆位的键一直是空串（旧屏那些小方块里没有字就是这个原因）；字体的 `✓`（U+2713）缺字形，`✓ props` 会画成豆腐块，改为 `· props`。

## 六 验收

两张 1280×720 PNG（`cwd` 必须是仓库根，否则 `engine::generatedDir()` 找不到 `native/generated/`，徽标与立绘都静默不显示）：

| 文件 | 字节 | sha256 |
| --- | --- | --- |
| `docs/media/s6-almanac-art.png`（`--almanac content --kind plant --index 103`，豌豆射手页） | 143,667 | `7E078B50D09B8538FFE127307D4BC0FA541E9B9B7758A00C16F8C9FA9AD0AC3E` |
| `docs/media/s6-garden-grid.png`（`--garden content` + `PVZ_PROGRESS=work/zen-garden-demo.json`） | 121,924 | `5976431D9C794E67A9B3341E4EF2741B6C031E994B7F67B585F9514890D2CEDA` |
| `docs/media/s7-almanac-zombie-art.png`（僵尸页 `--kind zombie --index 40`，附证） | 115,481 | `A5EBE7F09C7E001A04E224E71BEAC7C70C923DC20023E08C5048E721024C4FA7` |

肉眼可见：图鉴左侧是豌豆射手的头与叶，列表 12 行各带 26×24 图标，正文是纯中文、无花括号；花园左面板是 4×3 格子，第 0/5/11 格有植物立绘（豌豆射手/向日葵/坚果墙），其余是「空盆」描边，锁定格右上写「锁」，右上角 `Zen 4/4`，右侧显示「盆位 1 / 碗豆射手 (peashooter) / 立绘 db/plants/PeashooterPLANT / 可收获：是」。

`ctest -R '^(almanac|garden|almanac_render|garden_render)$'`：

```
1/2 Test #48: almanac_render ... Passed  22.00 sec
2/2 Test #49: garden_render  ... Passed   2.73 sec
100% tests passed, 0 tests failed out of 2
```

说明：本构建树里 **只有** `almanac_render` 与 `garden_render` 两个测试名（`ctest -N` 只有这两条），任务书写的 `almanac` / `garden` 两个审计测试在 `native/CMakeLists.txt` 里没有注册；两个测试覆盖了同样的断言（含新增的 11–13 节）。

测试新增（`native/tests/almanac_test.cpp` 第 11–13 节、`native/tests/garden_test.cpp` 第 11–13 节）：

- 图鉴 11：立绘表 `present`；植物 ≥ 140、僵尸 ≥ 150 有图；`fuzzy > 0`；每个 model 路径是资产相对路径（不 `D:`/`C:` 开头、不含 `..`）；未知 id 解析为空。
- 图鉴 12：167 + 428 行描述都不含 `{}`；`withProse ≥ 20`；三个 `cleanTemplateText` 用例（替换、整句删除 + unknowns、纯标记清空）+ `stripTemplateBraces`。
- 图鉴 13：帧 JSON 的 `portraits.{plants,zombies,plantsMissing,fuzzy}` 与表一致、`templateUnknowns` 是数组、PNG > 10 KB；旧的四个 wire 键仍在（改为 `contains` 断言，允许加键）。
- 花园 11：`data.pots` 12 格、index 连续、`positionKey` 与表一致且非空、默认无植物。
- 花园 12：fixture 存档 → `planted == 3`、`pots[0].harvestable`、`pots[5]` 不可收获、`pots[1]` 空；帧 JSON `potsPlanted == 3`、`focus == "pots"`、`selectedPot == "0:peashooter"`、旧四键不变；`pot0Ink > pot1Ink + 200`（有立绘的格子像素明显多于空盆）、帧 1280×720。
- 花园 13：无 `zenGarden` 块 / 坏 JSON / 缺文件三种存档都只留 note、不抛、不丢盆位。

## 七 构建：`pvz_shop` 链接回归与本次绕过

`native/CMakeLists.txt` 的 `pvz_launcher` 源列表已含 `src/shop_view.cpp`、`src/shop_layout.cpp`（:443），但它的 `target_link_libraries(pvz_launcher PUBLIC …)`（:453-454）仍没有 `pvz_shop`，于是任何链 `pvz_launcher` 的目标在链接阶段报：

```
pvz_launcher.lib(shop_layout.obj) : error LNK2019: unresolved external symbol "… pvz::owns(…) "
… pvz::grantKindName / pvz::Shop::load / pvz::purchase / pvz::Shop::find …
fatal error LNK1120: 5 unresolved externals
```

这不是本任务的改动引起的（`shop_*` 不在我的写作用域，`CMakeLists.txt` 也不在）。为了让验收能跑，构建目录里做了**不改仓库**的绕行：

1. 先建 `pvz_shop` 目标拿到 `C:\pvzbuild\art1\Release\pvz_shop.lib`；
2. `D:\Temp\User\patch_shop.ps1` 在 `garden_render_test.vcxproj` / `almanac_render_test.vcxproj` 的 `Release\pvz_launcher.lib;` 前插入 `Release\pvz_shop.lib;`（幂等）；
3. `D:\Temp\User\t95_build.ps1` 只跑 `cmake --build`（不 configure，避免把补丁覆盖掉）。

**建议的正式修法**（留给 `CMakeLists.txt` 的负责人）：给 `pvz_launcher` 的 `PUBLIC` 链接加 `pvz_shop`，或至少给 `almanac_render_test` / `garden_render_test` 补 `pvz_shop`（`worldmap_render_test`、`menu_render_test`、`level_select_render_test` 已经这样补过了）。每次 `CMakeLists.txt` 被改动会触发隐式 re-configure 并覆盖上面的补丁，重建前要重新 patch。

## 八 未知项

- U1 `db/shuttle/*` 的 `armature.bounds` 是图集页尺寸，不能当角色外廓；已用「量像素再缩放」绕过，但那只保证首帧在框内，不等同于原版的取景。
- U2 `fuzzy` 同族匹配（246 条）是名字近似，可能把近亲骨架当成本体；来源在 JSON 里可区分，但屏幕只写「立绘：同族匹配」。
- U3 立绘用 `scale=1` 描一次再量，每帧每行多一次离屏绘制（12 行 + 详情 = 13 次），静态屏可接受；若以后做动画预览要换缓存。
- U4 花园盆位种植状态在原版属于账号侧，本地存档没有这块；`PVZ_PROGRESS` 只是本轮的旁路，正式接线应由 `main.cpp` 传 `--progress`。

## 九 第二轮：去内部键名（t118）

第一轮把花括号清了，但屏上一半的字还是数据：`suncost · MISSING INFO`、`peashooter · plant`、`#107` 被裁成 `#10`、`collectable_ba…`、`键 0 / 位置 -201,-61 / 解锁序 0`、`数据：native\generated\metagame.json`。这一轮把每一条都换成玩家语言，**JSON 键与数值一律不动**（`almanac_test` / `garden_test` 的既有断言依赖原字段），新增的只有 `almanacFacts()` / `almanacNameText()` / `almanacDataLabel()` / `gardenDropName()` / `gardenPotWords()` / `gardenDataLabel()` / `gardenSaveLabel()` 这组共享文本函数，两个测试各加一节直接断言它们的输出（不是只断言图片）。

### 9.1 图鉴 · 详情面板（`native/src/almanac_view.cpp`，面板 x 792–1248）

| 位置 | 改前（第一轮 `s6-almanac-art.png`） | 改后（`s6-almanac-art2.png`） |
| --- | --- | --- |
| 标题下 y≈146 | `peashooter · plant`（名字下方再写一遍 id） | 整行删除；标题改由 `almanacNameText()` 出，`名称：` 行下移到 y≈163 |
| y≈189 | `世界：tutorial` | 内容表 `content/worlds.json` 命中的世界才画（如 `世界：上古埃及`）；`tutorial` / `rift1a` / `skycity` 这类没有中文的扩展 id **整行省略**，不回退显示 token |
| y≈215 | `族/类型：rosemary` | `族/类型：迷迭香家族植物`（走 `loc`），表内为空写 `族/类型：无` |
| y≈241 | `出场关卡 1 关（表内只给计数）` | `出场关卡 42 关` |
| y≈289–399，22 px 一行 | `suncost · MISSING INFO` / `recharge · 快` / `armor · 普通` / `damage · 正常` / `range · 直线` / `plantfoodpower · 持续时间`（英文键 + 中点 + 值；`MISSING INFO` 是 354 行 `valueKey` 的字面值） | `阳光 100` / `冷却 快` / `护甲 普通` / `伤害 正常` / `射程 直线` / `大招 持续时间`：标签 16 px `palette.dim`，值 16 px `palette.ink`，中间留 10 px 空白，不再用 `·`；无值画 `—`（`readableValue()` 把空串、等于键、"MISSING…" 都算无值）；最多 6 条，顺序 = 表内 stats → 阳光兜底 → 生命 |
| 页脚 y=690 | `数据：native\generated\metagame.json` | `数据：本地图鉴表`（`almanacDataLabel()`），路径只进 JSON |

### 9.2 图鉴 · 左列列表（`kListX=248`，行宽 520）

| 位置 | 改前 | 改后 |
| --- | --- | --- |
| 行首 x≈258 | `#107` 被 36 px 的编号列裁成 `#10`（`#1`+图标重叠） | 编号列整列删除；注释写明原因（没人要求的序号不值得为它加宽行） |
| 图标 x≈252 | 26×24 首帧，挤在编号右边 | 图标移到 `rect.x+8`（x≈256） |
| 名字 x≈286 | `MoonFlower` / `Nightcap` / `OlivePit`（`content/plants.json` 只有 `name_en` 的行直接画英文） | `月光花` / `暗夜菇` / `橄榄坑`：`lawn_strings` 的 `zh` 优先 → `content` 的 `name_zh` → 都没有才画 `?id`（`minishroom` 唯一命中，显示 `?minishroom`）；英文不再作为名字来源 |
| 行尾右对齐 x→758 | `tutorial` / `kongfu` / `steam`（世界 id） | 只画内容表命名过的世界：`蒸汽时代` / `功夫世界` / `中国园林`；未命名的行留空 |

### 9.3 花园（`native/src/garden_view.cpp`）

| 位置 | 改前 | 改后 |
| --- | --- | --- |
| 标题行 y≈100–118 | `禅境花园` + 下一行 `· props · slotProps · bee · floatingText`（四个表名） | `禅境花园`（y=98）／`可种 12 盆 · 已种 3 · 掉落 65`（y=130，accent）／`植物奖励表 3 张 · Zen 4/4`（y=154）——第一版把摘要放在 y=108 撞上 22 px 标题，已下移 |
| 盆格左上角 | `PositionKey` 数字（0,1,2,100…302） | 序号 `1`…`12`（`盆位 N` 与详情同一套计数） |
| 盆格底部 | 空盆只写「空盆」 | 「空盆」保留；有植物时画立绘 + 底部 `可收获` 角标 |
| 掉落列表 x≈680 | `collectable_ba…` / `costume_rewa…` / `dangerroom_b…`（内部 id 被 150 px 裁断） | `培根` / `装扮奖励` / `提基文明传承者` / `彩罐 · 狂野西部`：`rewardDialogTitleKey` → `pinata_*` 世界名 → 12 条常用词典 → 去 `collectable_/costume_/dangerroom_/powerup` 前缀；仍过长用码点截断加 `…` |
| 掉落详情（焦点=掉落物） | `品类 CollectableJunk`、`商店匹配 sku`、`价格 coins`、`掉落来源 QuestRewardTablesProps` | `品类 杂项`、`商店匹配 商城条目`、`价格 金币`、`掉落来源 任务奖励表`（`sheetWord()` 一张小词典） |
| 右列 y≈140/160/182/204 | `键 0` / `位置 -201,-61` / `解锁序 0` / `立绘：db/plants/PeashooterPLANT` / `豌豆射手 (peashooter)` | `盆位 1` / `解锁：初始` / `状态：已解锁` / `豌豆射手` / `可收获：是`（坐标、`PositionKey`、`UnlockIndex`、模型路径与括号 id 全部不上屏，仍在 JSON） |
| 页脚 | `存档：D:\OneDrive\文档\…\work\zen-garden-demo.json`、`数据：native\generated\metagame.json` | `存档：zen-garden-demo.json`（只留文件名，与选关屏同口径）、`数据：本地花园表` |

`解锁：` 的判据：`IsLocked=false` 或该键缺省 → `解锁：初始`；`IsLocked=true` → `解锁：需先解锁前一段花园`。`metagame.json` 的 12 个盆位只有 `Position` / `PositionKey` / `UnlockIndex`，**没有星数门**，所以不写具体星数（不编数字）。

### 9.4 断言（不是只断言图片）

- `native/tests/almanac_test.cpp` 第 14 节：`loc::load(metagameTablePath(content).parent_path().parent_path().string())`（必须传 `std::string`，`pathUtf8` 在 UTF-8 代码页下读不到表），断言豌豆射手 facts 恰为 `阳光 100` / `冷却 快` / `护甲 普通` / `伤害 正常` / `射程 直线` / `大招 持续时间`；167 植物 + 428 僵尸全部 567 行的名字与 facts 不含 `MISSING INFO`、`suncost`、`recharge`、`armor`、`damage`、`plantfoodpower`、`STAT_`、`peashooter · plant`、`{`、`}`，且 facts 总数 > 500；`minishroom` 必须显示 `?minishroom`（未知名恰为 1 条）；`almanacDataLabel()` 不含 `native` / `\` / `:`。
- `native/tests/garden_test.cpp` 第 14 节：65 个 `gardenDropName()` 全部非空、无花括号、不再以 `collectable_` / `costume_` / `dangerroom_` / `pinata_` / `powerup` / `endlevelreward` 开头；盆位 0 的 `gardenPotWords()` 恰为 `豌豆射手` / `解锁：初始` / `状态：已解锁` / `可收获：是`，空盆行写 `空盆`；`gardenDataLabel()` 与 `gardenSaveLabel()` 不含 `\`、`:`、`native`、`db/`，存档标签保留文件名。

### 9.5 验收

两张图均为 1280×720，cmd 的 cwd 是仓库根（否则 `engine::generatedDir()` 找不到 `native/generated/`，徽标与表整屏空）：

| 图 | 字节 | sha256 |
| --- | --- | --- |
| `docs/media/s6-almanac-art2.png` | 116,495 | `CC4BE3601E49B02C7E2722A59D857FDF2EEA72C08B5010629750F91CAA7E9266` |
| `docs/media/s6-garden-grid2.png` | 112,388 | `6962C4813F74D4776DDCB5CD1AFB929947D8825650219993BAFCCE4FD13D4B2D` |

人眼核对：两张图上都不再出现 `MISSING INFO`、`suncost`、`recharge`、`armor`、`damage`、`plantfoodpower`、`props`、`slotProps`、`floatingText`、`键 `、`位置 `、`解锁序`、`(peashooter)`、`db/plants/`、`native\generated\`、盘符路径，也没有 `世界：tutorial` 与任何世界 id。

```text
C:\> ctest --test-dir C:\pvzbuild\art1 -C Release -R "^(almanac_render|garden_render)$" --output-on-failure
Test project C:/pvzbuild/art1
    Start 48: almanac_render
1/2 Test #48: almanac_render ...................   Passed   12.36 sec
    Start 49: garden_render
2/2 Test #49: garden_render ....................   Passed    1.80 sec

100% tests passed, 0 tests failed out of 2

Total Test time (real) =  14.18 sec
```

### 9.6 这一轮仍未接的（只列，不改出作用域）

- R1 图鉴 `族/类型` 之外的原版字段（`almanacBackdrop`、`tooltipKey`、`worldSource`、`inPlantTypes`）仍未展示；`tooltipKey` 在 `lawn_strings` 里有中文，但面板没位置放。
- R2 花园 `zenGarden.props` / `slotProps` / `bee` / `floatingText` 四张表被摘要替换后，屏上不再出现它们的任何数字；若要展示（例如「蜜蜂 3 级」）需要另加一格版位。
- R3 掉落物 24 行既无 `rewardDialogTitleKey` 也无中文，现靠 12 条词典 + 去前缀兜底（`彩罐 · <世界>` 之类）。真正的名字在包里没有字符串，要补只能从原版 UI 资源里挖。
- R4 名字 `懈寄火仙子`（`perfume-shroom`）等 `zh` 是 `lawn_strings` 的原文，看着像机翻，但没有第二来源可比，按数据照画。
