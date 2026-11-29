# P0-2 pack-only 植物的美术键（2026-11-29）

## 一、结论摘要

- `content/plants.json` 的 **262 条 pack 派生行**里，现在 **245 条带可解析的美术键**：
  23 条来自名册原有的 `animrig-token` / `popanim-token` 通道，**222 条由本次新增的
  `tools/contentc/plant_art.py` 补上**（187 条精确命中 + 35 条归一化命中）。
- **17 条**在原版 SHUTTLE 美术库里确实没有对应 base，保持 `art: null`，逐条进
  `native/generated/plant_art_gaps.json`（含试过的候选与最接近的 3 个 base，仅供人判断，
  **没有**把近似 base 写进任何产物）。
- `pirate_1` 的两株预置 `snapdragon` 不再落到占位框：同一条命令、同一个二进制做 A/B，
  快照 1,591,490 B → 1,718,650 B，**模拟哈希不变**（`0x5228ed1d3ece0e94`）——只换了画法，
  没有动玩法。
- 写进去的是 `art = "shuttle/shuttle_<BASE>"`，**不是** `popAnim`：引擎的
  `plantPopAnim()` 读的是 rules pack（`content.pack`），从不读 `content/plants.json`，
  往名册里写 `popAnim` 是死数据（证据见第五节）。
- 手工 147 行**逐字未动**（`authored text identical: True`，见第九节）。

## 二、判据：三步阶梯，不猜近似

| 步骤 | 规则 | 命中数 |
| --- | --- | --- |
| 1 精确 | `PLANT` + `id.upper()` | 187 |
| 2 归一化 | 去掉 `_` `-` 空格、去掉尾部数字、剥 `plant_` / `shuttle_` 前缀，再按同形查一遍 | 35 |
| 3 未命中 | 保留 `art: null`，只记缺口 | 17 |

归一化是**确定性改写**，不是相似度匹配：`difflib` 只用于缺口文件里的「最接近的 3 个 base」，
那份清单永远不会被写回名册。

一个必须钉住的边界：`plantern` 的大写形式 `PLANTERN` 恰好以 `PLANT` 开头，早期草稿的
「剥前缀」规则会把它改成 `ERN` —— 那是在编 base。现在的规则只对 `plant_` / `shuttle_`
这类带分隔符的前缀生效，`test_plantern_does_not_get_a_bogus_prefix_strip` 守住这一点。

## 三、数据源

`PvZ2SHUTTLE/assets/db/shuttle/index.json`（本次读取时）：

| 字段 | 值 |
| --- | --- |
| `counts.bases_total` / `ok` / `failed` / `skipped` | 1135 / 1134 / 0 / 1 |
| `counts.popanim_matched` / `popanim_null` | 591 / 543 |
| `items` | 1134 |
| base 含 `PLANT` 的条目 | 405（其中 302 条带 popAnim） |

`PLANTSNAPDRAGON` 这一条：`popAnim = POPANIM_PLANT_SNAPDRAGON`，18 animations / 20 rects，
目录 `assets/db/shuttle/shuttle_PLANTSNAPDRAGON/` 里 `skeleton.json` 238,664 B —— 正是
引擎第一跳要的形状。

`assets/db/plants/` 只有 **32** 个 web 导出目录（BloomerangPLANT、BonkChoyPLANT、
CabbagePultPLANT…），**一株 pack-only 行都对不上**：所以「写 `plants/xxxPLANT`」这条旧路
对这批行整体不可用，本次统一走 `shuttle/shuttle_<BASE>`。

## 四、命中率

| 类别 | 条数 |
| --- | --- |
| pack 派生行 | 262 |
| 名册原有美术键（`animrig-token` 19 + `popanim-token` 4） | 23 |
| 本次精确命中 | 187 |
| 本次归一化命中 | 35 |
| 本次未命中 | 17 |
| **合计** | **262** |

## 五、为什么写 `art` 而不是 `popAnim`

`native/src/art_index.cpp:186-205` 的 `resolveArt()` 只有两跳：

1. `art` 非空 → `rel = "db" / art`，`looksLikeArtwork(assets / rel)` 为真就 `source=web`；
2. 否则 `index.byPopAnim(popAnim)` 精确命中 → `source=shuttle`。

而 `looksLikeArtwork()` 的全部要求是「是目录 + 目录里有 `skeleton.json`」——
`assets/db/shuttle/shuttle_PLANTSNAPDRAGON/` 满足。

第二跳的 `popAnim` 来自哪里？`native/src/battle_view.cpp:66-70`：

```cpp
std::string plantPopAnim(const Catalog& catalog, const std::string& type) {
    if (!catalog.rules)
        return {};
    const auto* definition = catalog.rules->findPlant(type);
    return definition == nullptr ? std::string{} : definition->popAnim;
}
```

`catalog.rules` 就是 `content.pack`。也就是说 `content/plants.json` 里的 `popAnim` 键
**没有任何读取者**，写进去只会让人以为修好了。唯一能改变「画什么」的键是 `art`。

顺带查到本次报错的真实成因：不带 `--pack` 时 `catalog.rules` 为空，第二跳直接失效
（`--art-audit` 的输出里写着 `rules=json (no pack requested)`），于是 `art` 为空的行只剩
`<no art key>` 一条路。补 `art` 之后，**不带 pack 也能出图**；带 `--pack` 时两跳都通。

## 六、归一化命中的 35 行

| 名册 id | 命中的 base |
| --- | --- |
| `akee1` | `PLANTAKEE` |
| `bloominghearts1` | `PLANTBLOOMINGHEARTS` |
| `boingsetta1` | `PLANTBOINGSETTA` |
| `cactus1` | `PLANTCACTUS` |
| `citron1` | `PLANTCITRON` |
| `citron2` | `PLANTCITRON` |
| `draftodil1` | `PLANTDRAFTODIL` |
| `electricitea1` | `PLANTELECTRICITEA` |
| `escaperoot1` | `PLANTESCAPEROOT` |
| `explodeonut1` | `PLANTEXPLODEONUT` |
| `explodeovine1` | `PLANTEXPLODEOVINE` |
| `firepeashooter1` | `PLANTFIREPEASHOOTER` |
| `holonut1` | `PLANTHOLONUT` |
| `inferno2` | `PLANTINFERNO` |
| `laser_bean` | `PLANTLASERBEAN` |
| `magnetshroom1` | `PLANTMAGNETSHROOM` |
| `olivepit1` | `PLANTOLIVEPIT` |
| `parsnip1` | `PLANTPARSNIP` |
| `phatbeet1` | `PLANTPHATBEET` |
| `pokra1` | `PLANTPOKRA` |
| `powervine1` | `PLANTPOWERVINE` |
| `puffball1` | `PLANTPUFFBALL` |
| `pvine1` | `PLANTPVINE` |
| `pyrevine1` | `PLANTPYREVINE` |
| `pyrevine2` | `PLANTPYREVINE` |
| `sapfling1` | `PLANTSAPFLING` |
| `snappea1` | `PLANTSNAPPEA` |
| `strawburst1` | `PLANTSTRAWBURST` |
| `sunbean1` | `PLANTSUNBEAN` |
| `sweetpotato1` | `PLANTSWEETPOTATO` |
| `teleportatomine1` | `PLANTTELEPORTATOMINE` |
| `threepeater1` | `PLANTTHREEPEATER` |
| `ultomato1` | `PLANTULTOMATO` |
| `vamporcini1` | `PLANTVAMPORCINI` |
| `witchhazel1` | `PLANTWITCHHAZEL` |

这些是关卡变体（`cactus1`）与带分隔符的 id（`laser_bean`）——去掉数字尾巴或分隔符之后与原版
base 完全同名，属于确定性改写。

## 七、未命中的 17 行

`native/generated/plant_art_gaps.json` 的逐条内容（`reason` 全是 `no-base`：index 里连
同名 base 都没有）：

| 名册 id | 试过的候选（前两个） | 最接近的 3 个 base（仅建议，未写入） |
| --- | --- | --- |
| `burnade` | `PLANTBURNADE`、`BURNADE` | PLANTBROMELBLADE、PLANTBANANA、PLANTTURNIP |
| `coconutcannon_barrage` | `PLANTCOCONUTCANNON_BARRAGE`、`PLANTCOCONUTCANNONBARRAGE` | PLANTCOCONUTCANNON、PLANTCOBCANNON、PLANTBEERCOCONUT |
| `dazeychain` | `PLANTDAZEYCHAIN`、`DAZEYCHAIN` | PLANTENCHANTMINT、PLANTDANDELION、PLANTAPPEASEMINT |
| `evilshroom_speed` | `PLANTEVILSHROOM_SPEED`、`PLANTEVILSHROOMSPEED` | PLANTICESHROOM、PLANTSEASHROOM、PLANTFIRESHROOM |
| `evilshroom_toughness` | `PLANTEVILSHROOM_TOUGHNESS`、`PLANTEVILSHROOMTOUGHNESS` | PLANTICESHROOMINT、PLANTICESHROOM、PLANTSEASHROOM |
| `hocus` | `PLANTHOCUS`、`HOCUS` | PLANTHOCUSCROCUS、PLANTCACTUS、PLANTHOLONUT |
| `hollybarrierleafplantfood` | `PLANTHOLLYBARRIERLEAFPLANTFOOD`、`HOLLYBARRIERLEAFPLANTFOOD` | PLANTELDERBARRIEREFFECTS、PLANTPOWERPLANT、PLANTZOYBEANPOD |
| `kiwibeast_deprecated` | `PLANTKIWIBEAST_DEPRECATED`、`PLANTKIWIBEASTDEPRECATED` | PLANTKIWIBEAST、PLANTBEANSPROUT、PLANTTHREEPEATER |
| `minipeashooter` | `PLANTMINIPEASHOOTER`、`MINIPEASHOOTER` | PLANTPEASHOOTER、PLANTBITPEASHOOTER、PLANTPOISONPEASHOOTER |
| `oakshooter_barrage` | `PLANTOAKSHOOTER_BARRAGE`、`PLANTOAKSHOOTERBARRAGE` | PLANTOAKSHOOTER、PLANTPEASHOOTER、PLANTSEASHOOTER |
| `plantern` | `PLANTPLANTERN`、`PLANTERN` | PLANTPLANTAIN、PLANTJACKOLANTERN、PLANTREPEATER |
| `sprout` | `PLANTSPROUT`、`SPROUT` | PLANTBEANSPROUT、PLANTESCAPEROOT、PLANTXSHOT |
| `tombtangler` | `PLANTTOMBTANGLER`、`TOMBTANGLER` | PLANTMANGOFIER、PLANTTANGLEKELP、PLANTSUNDEWTANGLER |
| `unused_47` | `PLANTUNUSED_47`、`PLANTUNUSED47` | PLANTCUTEBUBUSEED、PLANTGUMNUT、PLANTSUNGUN |
| `unused_48` | `PLANTUNUSED_48`、`PLANTUNUSED48` | PLANTCUTEBUBUSEED、PLANTGUMNUT、PLANTSUNGUN |
| `unused_49` | `PLANTUNUSED_49`、`PLANTUNUSED49` | PLANTCUTEBUBUSEED、PLANTGUMNUT、PLANTSUNGUN |
| `xshot_barrage` | `PLANTXSHOT_BARRAGE`、`PLANTXSHOTBARRAGE` | PLANTSOLARSAGE、PLANTXSHOT、PLANTSTARREED |

分三类，都不是「找不到」而是「原版没有这一株」：

- **关卡变体 / 弹幕形态**：`coconutcannon_barrage`、`oakshooter_barrage`、`xshot_barrage`、
  `minipeashooter`、`hocus` —— 原版有近亲（`PLANTCOCONUTCANNON`、`PLANTXSHOT`、
  `PLANTHOCUSCROCUS`），但那不是同一株，按规则不认。
- **已废弃 / 占位 id**：`kiwibeast_deprecated`、`unused_47/48/49`。
- **原版美术库真没有**：`burnade`、`dazeychain`、`evilshroom_speed/toughness`、`plantern`、
  `sprout`、`tombtangler`、`hollybarrierleafplantfood`（特效类）。

这 17 行在引擎里继续走 `battle_view.cpp` 的既有兜底（画形状占位 + 只报一次），
不会再额外刷日志。

## 八、引擎验证（同一二进制 A/B）

命令就是任务书里给的那条（**不带** `--pack`）：

```
PvZ2SHUTTLE.exe --play-script content pirate_1 --seconds 1 --snapshot x.png --assets <assets>
```

**改之前**（`content/plants.json` 的 pack 行 `art: null`）：

```
warning: plant snapdragon: no artwork for <no art key>
snapshotBytes : 1591490
hash          : 0x5228ed1d3ece0e94
```

**改之后**（同一二进制、同一命令；只把 222 行 `art` 补上）：

```
（没有任何 artwork 警告）
snapshotBytes : 1718650
hash          : 0x5228ed1d3ece0e94
```

两点结论：

1. `warning: plant snapdragon: no artwork for <no art key>` **不再出现**——这一句是实际跑出来的，
   不是推断。
2. 快照变大 127,160 B（真的画出了 20 张图的 Snapdragon 骨骼动画），而**模拟哈希一模一样**，
   说明这次改动只影响渲染，不碰玩法。

另：`build/desktop-gate/Release/PvZ2SHUTTLE.exe` 在本任务进行中被别的构建覆盖过，A/B 用的是
`build/package/Release/PvZ2SHUTTLE.exe`（2026-11-29 18:22 构建），两次跑的是**同一个**二进制。

## 九、影响面与产物

| 项 | 改前 | 改后 |
| --- | --- | --- |
| `content/plants.json` | 290,401 B | **310,629 B**（`git diff --stat`：+666 / −444） |
| `native/generated/plant_art_gaps.json` | 不存在 | **6,716 B**（17 行；`sources` 写工作区相对串，不含本机盘符） |
| `--content-report` 的 plants 行 | `… packRoster=339` | `… packRoster=339 artKeys=245 artMissing=17` |
| `--content-report` 的 `mismatches` | `none` | `none` |
| `plant_playable --check` | total 339 / playable 304 / new 262 / blocked 35 / missingArt 15 | **不变**（美术键只影响渲染，不改可玩判定） |
| 引擎 `--art-audit content` | contentPlants 409：webHit **134** / missing **275** | contentPlants 409：webHit **356** / missing **53** |
| `native/generated/original_gaps.json` | clientOnly **14216** | clientOnly **14438**（+222，见下） |
| `test_plants_merge` 的 art 断言 | 23 / 239 | **245 / 17**（真实变化，已同步并加注释） |
| `test_gate_coverage` | — | 新增登记 `plant_art_gaps.json`（`no-check` + `covered_by=test_plant_art.py`） |

`original_gaps.json` 那 +222 是本次改动的直接后果，值得单说：它的 `plants` 表把客户端的 `art`
与 pack 的 `PopAnim` 当同一对字段比（`tools/contentc/original_gaps.py:915-922` 的
`PLANT_PAIRS`），而这两个键从来不是同一命名空间——改前 `agree` 就已经是 **0**（44 条同名手工行
的 `plants/PeashooterPLANT` 同样对不上 `POPANIM_…`）。以前 239 条 `art: null` 的行没有值、不进
`clientOnly`；补上值之后它们也进了这一类，于是 `clientOnly` 126 → 348（`mapped 44` / `agree 0`
都不变）。产物与报告已按新口径重生成（`python tools/contentc/original_gaps.py`，
`--check` 退 0），这不是把断言改松，而是把「art 与 PopAnim 不同源」这件事如实记进来。

`content/plants.json` 的 diff 里只有 pack 行：手工 147 行的序列化文本与改前**逐字节相同**
（`authored text identical: True`，比对方式见第十节）。

一处**需要 D6 负责人跟进**的漂移：`docs/COMPLETENESS.md` / `docs/PARITY_BASELINE.md` 目前写的
还是「409 行命中 134 / 缺 275」，本次补键之后真实值是 **356 / 53**。文档不在本任务作用域，
没有代改。

`test_gate_coverage` 曾因 `native/generated/lawn_geometry.json`（另一个 agent 在途的新产物）未登记
而红 2 例；我登记了自己的 `plant_art_gaps.json`，没有代它登记（不是我的文件，也不该由我给它挑
gate）。收尾时对方已补登记，该模块 **20 tests OK**。

全量 `python -m unittest discover -s tools/tests -p "test_*.py"`：

```
Ran 1018 tests in 429.876s
FAILED (failures=2, skipped=2)
```

两例红都在 `test_loc_wiring.LocWiringTest.test_known_fallbacks_stay_documented`
（`almanac_view.cpp` 的 `descKey`、`garden_view.cpp` 的 `titleKey`）——那是别人在改的 C++ 本地化
接线，本任务没有碰 `native/src/**`。与本任务相关的模块全绿：`test_plant_art` 21、`test_plants_merge`
36、`test_plant_playable` 28、`test_original_gaps` 28、`test_portable_paths` 3、
`test_gate_coverage` 20。

## 十、复现命令

```powershell
# 只重算美术键，不写盘
python tools\contentc\plant_art.py -n

# 重建名册（手工行原样 + pack 行 + 美术键）与三份产物
python tools\contentc\plants_merge.py

# 三份产物 + 美术键是否与重算一致
python tools\contentc\plants_merge.py --check
python tools\contentc\plant_art.py --check

# 名册口径（plants=409 / artKeys=245 / artMissing=17 / mismatches: none）
python tools\obb_build_content_v2.py --content-report

# 下游产物（本次因 art 有值而重生成，见第九节）
python tools\contentc\original_gaps.py --check

# 引擎侧：不带 pack 也必须能出图
.\build\package\Release\PvZ2SHUTTLE.exe --play-script content pirate_1 --seconds 1 `
    --snapshot "$env:TEMP\x.png" --assets D:\OneDrive\文档\pvz_shuttle\PvZ2SHUTTLE\assets

# 美术审计
.\build\package\Release\PvZ2SHUTTLE.exe --art-audit content `
    --assets D:\OneDrive\文档\pvz_shuttle\PvZ2SHUTTLE\assets

# 测试
python -m unittest tools.tests.test_plant_art
```

手工行未变的核对方式：把改前的 `content/plants.json` 备份与现在的文件分别按
`source != "pack"` 过滤，再各自 `json.dumps(ensure_ascii=False, indent=1)` 比较字符串——
结果为 `True`。

## 十一、边界

- 未改 `native/src/**`、`native/CMakeLists.txt`、`assets/db/shuttle/**`（artifex 的资产）。
- 除新增/改动的工具与名册外，只重生成了一份下游产物 `native/generated/original_gaps.json` 与其
  报告 `docs/reviews/2026-11-24-original-gaps.md`（原因见第九节：`art` 有值之后多出 222 条
  client-only 记录，不重生成就会长期报「产物过期」）。
- 未 commit。
- 临时探针（`work/_t115_recon*.py`、`_t115_verify.py`、`_t115_tables.py`）已删除；
  改前备份留在 `%TEMP%\t115_plants_before.json`、`t115_plants_after.json`。
