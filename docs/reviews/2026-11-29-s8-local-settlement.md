# S8-local：成就与每日挑战改为本地结算

日期：2026-11-29
范围：`native/src/achievement_rules.*`（新）、`native/src/achievements_view.*`、`native/src/daily_view.*`、两个测试、`native/CMakeLists.txt`
数据：`native/generated/metagame.json`（**一个字节没改**）、`native/generated/level_mechanics.json`（只读）

---

## 一、问题

改之前，这两个屏把「离线复刻没有服务器」当成了结论，而不是当成一个待解决的问题：

- `achievements_view.cpp` 直接读 metagame 的 `serverOnly`，53 条全部为 `true`；标题写「共 53 项 · 全部由服务器结算 · 本地只列条件」，右下写「这些成就由服务器结算，本地只展示条件」，行尾只有一个 `server` 徽章。可实际上 `Progress` 里已经有 `levels`（`cleared`/`stars`）、`coins`、`gems`、`keys`、`trophies`、`unlockedPlants` 这些字段，相当一部分条件本地就能判。
- `daily_view.cpp` 的 11 条 `open` 只认包内 `params.Disabled`（全为 `false`），底部注写「排期字段只有 Disabled：false 即开放，包里没有日期」——等于说「没有日历所以只能全开」。

S8-local 的立场是：**能本地算的本地算，算不出的老实说算不出，不再用「服务器」当解释。**

## 二、做法：只改读法，不改数据

三层切开，任何一层出问题都不会污染数据：

1. **数据层不动。** `native/generated/metagame.json` 原样读，`serverOnly`、`params.Disabled` 这些字段照旧解析，只是不再把它们当成最终结论。`AchievementsModel::serverOnly`、`AchievementRow::serverOnly`、`applyProgress` 全部保留，B4 的 headless 形状不变。
2. **判定层新增 `native/src/achievement_rules.{hpp,cpp}`。** 纯函数、不碰 SDL，输入是 `id` + 描述 + `Progress` + 世界关卡数表，输出 `LocalRule{known, done, current, target, rule | unknown}`。
3. **表现层。** `applyLocalRules()` / `applyLocalCalendar()` 在渲染前给每行打本地判定，视图按 `known` 分支画；`render*Headless()` 复制一份 `model` 再套规则，不改调用方传进来的模型。

世界关卡数来自 `engine::generatedDir()`：先读 `level_mechanics.json` 的 `levels`（1809 关），读不到再退 `minigames.json`（813 关）；键去掉尾部 `_<数字>` 得到世界前缀（`cowboy_1` → `cowboy`），统计每个前缀的关卡数。两个文件都读不到时表为空，星级族与完成族的目标退化为 0，屏仍然出图（视图对 `target == 0` 画「`current`（目标未知）」）。

## 三、本地判定表

### 表 A：星级族（3 条，按世界星星求和）

| 成就 id | 世界 | 本地关卡数 | 目标（关卡数 × 3） | 规则 |
| --- | --- | --- | --- | --- |
| `COWBOY_STARS` | cowboy | 42 | 126 | `@cowboy_*.stars 求和（满星 = 本地关卡数 42 × 3）` |
| `EGYPT_STARS` | egypt | 84 | 252 | `@egypt_*.stars 求和（满星 = 本地关卡数 84 × 3）` |
| `PIRATE_STARS` | pirate | 67 | 201 | `@pirate_*.stars 求和（满星 = 本地关卡数 67 × 3）` |

`current` = 该世界已获得星星之和；`done` = `current >= target`。目标用「关卡数 × 3」而不是写死数字，是因为原版星级上限就是每关 3 星，本地关卡表能给出最可靠的分母。

### 表 B：世界完成族（5 条，按世界已通关数）

| 成就 id | 世界 | 目标（关卡数） | 描述依据 |
| --- | --- | --- | --- |
| `OFF_THE_GREEN` | frontyard | 175 | 完成教学关卡 |
| `FUTURE_COMPLETE` | future | 71 | 完成未来世界 |
| `WAVE_GOODBYE` | beach | 95 | 完成巨浪海滩 |
| `ICEAGE_MELTDOWN` | iceage | 72 | 完成极寒冰窟全部关卡 |
| `EIGHTIES_DROP_THE_MIC` | eighties | 72 | 完成炫光魔音游，B 面 |

`current` = 该世界 `cleared` 的关卡数。这张表是**手工对齐**的：描述里点名了世界，而本地有 `@<world>_*` 的前缀可以精确计数，两边一一对应才算「可验证」。

`OUT_OF_DARKNESS`（完成复兴时代）**故意不收**：描述对不上唯一世界（`steam` 与 `renai` 都有复兴时代的内容），硬映射会把「另一个世界全清」误判成完成。它留在无法验证里，理由写清楚。

### 表 C：本地计数器（5 项，展示用）

| 名字 | 来源 |
| --- | --- |
| `clearedLevels` | `Progress::clearedLevels()` |
| `totalStars` | `Progress::totalStars()` |
| `coins` | `Progress::coins` |
| `keys` | `Progress::keys` |
| `unlockedPlants` | `Progress::unlockedPlants.size()` |

计数器出现在 `local.counters`，给下游做「本地能做什么」的解释用，**不参与 `done` 判定**——见第九节 U6。

### 表 D：无法验证（45 条）

凡条件落在关卡内动作上的（击杀方式、只用某植物、反弹子弹、收集指定数量种子包……），存档只记通关、星数和货币，判不了就判不了。每条都带具体原因，而不是一句「需要服务器」：

```
ALL_IN_JEST      → 条件是关卡内动作（在弄臣僵尸没有反弹任何子弹的条件下完成关卡），存档只记通关、星数与货币
BANANA_STORM     → 条件是关卡内动作（完成一个海滩关卡且只使用香蕉消灭僵尸），存档只记通关、星数与货币
BIG_KAHUNKA      → 条件是关卡内动作（击败深海巨人僵尸，收集他们的世界钥匙），存档只记通关、星数与货币
```

实测分布：**可验证 8 条**（表 A 3 + 表 B 5），**无法验证 45 条**，8 + 45 = 53，与 metagame 的条目数对齐。

## 四、成就屏：before → after

> 下表的 before 列是**已从源码删除的旧文案**，引用它只为留证据；`native/src` 里现在检索不到这些字句（`grep` 结果见第九节）。

| 位置 | before | after |
| --- | --- | --- |
| 标题行 | 共 53 项 · 全部由服务器结算 · 本地只列条件 | 共 53 项 · 本地可验证 8 · 本地无法验证 45 |
| 第二列列头 | 进度（本地存档） | 本地进度 |
| 第三列列头 | 来源 | 本地判定 |
| 行内第二列 | 一律 `-` | 可验证行 `current/target`（达成时用 accent 色），其余行「本地无法验证」 |
| 行尾徽章 | `server` | 已完成 / 未完成 / 无法验证（accent / warn / muted） |
| 右下注 | 这些成就由服务器结算，本地只展示条件 | 选中行的「本地判定：`<rule>`」或「本地无法验证：`<unknown>`」（超过 96 字截断加 `…`） |

截图里可以对照：`咿—哈！` 显示 `0/126` 与「未完成」，`坚果不一般` 显示 `0/252`，`潇洒扔麦` 显示 `0/72`；`向我开炮` 那行是「本地无法验证」，右下注跟着换成它自己的原因。计数器全为 0 是因为截图没带 `--progress`（见第九节 U5）。

## 五、每日挑战：本地日历

口径改成纯本地：

```
open      = (params.Disabled == false) && 有可读的本地日期
payable   = 奖励全部是 coins（原语义不变，只有金币能直接记进存档）
claimable = open && payable
```

- 日期由 `DailyOptions::date` 传入；调命令行时缺省取 `localToday()`（本机 `localtime`，`%Y-%m-%d`），测试用 `PVZ_LOCAL_DATE` 或直接给 `options.date` 注入固定日期。
- 日期读不到（`localToday()` 返回空且没给 `date`）时，11 行全部关闭，`reason` 写「本地日历未知：读不到系统日期，也没有 --date」，屏照常出图——不假装开放，也不崩。
- 包内 `Disabled=true` 的行仍单独标注「包内标记 Disabled=true」，因为那是数据里真实存在的开关。

before / after（before 列同样是已删除的旧文案，仅为对照）：

| 位置 | before | after |
| --- | --- | --- |
| 标题行 | 共 11 项 · 开放 11 · 页签 2 | 共 11 项 · 本地日历 2026-11-29 · 今日开放 11 · 本地可领 5 · 页签 2 |
| 行状态 | `开放` / `关闭` | `开放·可领` / `开放` / `关闭` |
| 右下注 | 排期字段只有 Disabled：false 即开放，包里没有日期 | 本地日历 2026-11-29：Disabled=false 的行今天开放，金币奖励可直接记入存档 |

实测（`--daily content --assets <assets>`）：`local.date = "2026-11-29"`、`open = 11`、`claimable = 5`，5 条可领的是 `COLLECT_SEED_PACKETS_40_DQ`、`PLAY_LEVEL_OF_THE_DAY`、`STORE_BUY_SKU_FREE_GIFT`、`WATCH_1_AD`、`WIN_POTW_LTE`——都是纯金币奖励。

## 六、顺带修的版式缺陷

「目标」列画的是任务类名，最长的是 `SeedPacketsCollectedQuestData`（26 字符），在 720p 下直接压到了「奖励」列上，出图后能明显看到「2000 金」和类名叠在一起。新增 `clipColumn()`（按 UTF-8 码点回退裁剪 + `…`），三列分别限宽：

| 列 | 字号 | 上限（像素） |
| --- | --- | --- |
| 名称 | 20 | 596 |
| 目标（类名） | 16 | 244 |
| 奖励 | 16 | 184 |

重出图后不再重叠，`SeedPacketsCollectedQ…`、`BeatXAdventureLevelsQ…` 都能读。这是本轮唯一一处与 S8-local 无关的改动，写在这里以免被当成「顺手改样式」的隐性问题。

## 七、headless JSON

**既有形状一字不动**（`achievementsJson` / `dailyJson` 的顶层键集合与行键集合都由既有测试逐键比对，本轮全部保留）：

- `achievements`：`{screen, total, serverOnly, perPage, page, pages, visible[{id,title,progress,server}]}`
- `daily`：`{screen, total, open, tabs, perPage, page, pages, visible[{id,title,target,reward,open,payable}]}`

**新增 `local` 块**（只由 `renderAchievementsHeadless` / `renderDailyHeadless` 合并进返回值，模型级 JSON 不含它）：

```jsonc
// --achievements
"local": {
  "done": 8, "unknown": 45,
  "counters": [{"name":"clearedLevels","current":0,"rule":"Progress::clearedLevels()"}, ...],
  "rows": [
    {"id":"COWBOY_STARS","current":0,"target":126,"done":false,"rule":"@cowboy_*.stars 求和（满星 = 本地关卡数 42 × 3）"},
    {"id":"ALL_IN_JEST","unknown":"条件是关卡内动作（…），存档只记通关、星数与货币"}
  ]
}

// --daily
"local": {
  "date": "2026-11-29", "open": 11, "claimable": 5,
  "note": "本地日历 2026-11-29：Disabled=false 的行今天开放，金币奖励可直接记入存档",
  "rows": [{"id":"COLLECT_SEED_PACKETS_40_DQ","open":true,"payable":true,"claimable":true}, ...]
}
```

不变式：`local.done + local.unknown == local.rows.size() == total`（实测 8 + 45 = 53）。

## 八、反向探针（2 条）

规则写错字段是最容易犯、也最不显形的错误，所以每条规则都对着「读的到底是哪个字段」做反证：

1. **星级族不许被货币影响。** 把存档改成 `coins = 99999`、`keys = 77`，`COWBOY_STARS.current` 必须仍等于 Σ`@cowboy_*.stars`。失败消息：
   `achievement total stars must follow Progress, got <n>`
2. **通关数与星数不许串线。** 把 `frontyard_1` 的 `stars` 清零但保留 `cleared = true`，则 `OFF_THE_GREEN.current` 仍等于已通关关卡数，而 `starsInWorld` 少一。失败消息：
   `achievement cleared levels must follow Progress, got <n>`

两条都在 `achievements_test.cpp::testLocalRulesReverseProbes` 里，跟着 `ctest -R achievements` 一起跑。

## 九、验证

| 命令 | 结果 |
| --- | --- |
| `achievements_test <temp>` | `achievements tests passed`（exit 0） |
| `daily_test <temp>` | `daily tests passed`（exit 0） |
| `ctest -R '^(achievements_render\|daily_render\|achievements\|daily)$'` | **4/4 Passed**（achievements 3.94 s / daily 2.56 s / achievements_render 6.74 s / daily_render 5.93 s，Total 19.22 s） |
| `--achievements` | `local.done=8`、`local.unknown=45`，旧键齐全 |
| `--daily` | `local.open=11`、`local.claimable=5`、`local.date=2026-11-29` |
| `grep -rn "服务器" native/src` | 无命中（源码与文案都已清掉「服务器结算」说法） |

两张截图（1280×720，cwd 必须是仓库根，否则 `engine::generatedDir()` 找不到 `native/generated/`）：

| 文件 | 大小 | sha256 |
| --- | --- | --- |
| `docs/media/s6-achievements-screen.png` | 84,446 B | `C7101B6EE996009A4EBB95186B366CCECD963DCB48CC90FF07BE538FC5F77AA5` |
| `docs/media/s6-daily-screen.png` | 119,101 B | `540B04216F7D73EB847DA20396E2C54D7CD102E058A8EEDD273C8EB5200300C3` |

## 十、改动清单

新增：

- `native/src/achievement_rules.hpp`、`native/src/achievement_rules.cpp`
- `docs/media/s6-achievements-screen.png`、`docs/media/s6-daily-screen.png`

修改：

- `native/src/achievements_view.hpp` / `.cpp`：`AchievementRow` 增 `description`、`local`；`AchievementsModel` 增 `localDone`/`localUnknown`/`counters`；新增 `applyLocalRules`、`achievementsLocalJson`；`load()` 读 `descKey` 并走 `loc::resolve` 解析描述；渲染改文案与徽章，返回 `local` 块。
- `native/src/daily_view.hpp` / `.cpp`：`DailyRow` 增 `disabled`；`DailyModel` 增 `date`；新增 `applyLocalCalendar`、`dailyLocalJson`；`DailyOptions` 增 `date`；渲染改文案、新增 `clipColumn` 裁剪三列，返回 `local` 块。
- `native/tests/achievements_test.cpp`：+4 段（表覆盖、用真实关卡索引校验目标、两条反向探针、`local` JSON 形状），桌面段断言返回值含 `local`。
- `native/tests/daily_test.cpp`：+4 段（固定日期全开、无日期全关且有原因、`Disabled=true` 单行、`dailyLocalJson` 形状），桌面段固定 `options.date = "2026-11-29"`。
- `native/CMakeLists.txt`：`src/achievement_rules.cpp` 分别加入 `pvz_launcher`、`achievements_test`、`daily_test`、`achievements_render_test`、`daily_render_test`（render 两目标同时链 `pvz_launcher`，静态库按需抽取，无重复定义；没有新增测试目标）。

未动：`native/generated/**`、`content/**`、`tools/**`、`main.cpp`、`menu_view.cpp`、`shop_*`、`news_*`。

## 十一、未知与未做

- **U1** `main.cpp` 的 `--daily` 没有接 `--date`，命令行只能取系统当天；测试是直接注入 `DailyOptions::date` 的。要可复现的截图日期，需要给 main 加一个参数（不在本任务作用域）。
- **U2** 世界完成族只收 5 条。`OUT_OF_DARKNESS` 这类「完成某时代」但本地世界有歧义的成就继续留 unknown，没有硬映射。
- **U3** 成就**奖励**仍无本地来源：metagame 的 achievements 只有 `id`/`titleKey`/`descKey`，没有奖励字段（原版在服务器侧）。本轮只判定「完成没完成」，不发奖励，也没有编数值。
- **U4** 星级族只有 3 条，因为 metagame 里只有 3 个 `*_STARS`；其余 45 条没有「世界 + 阈值」这种可解析结构，只能靠人工逐条对齐——那是数据工作，不是视图能推断的。
- **U5** 截图没带 `--progress`，所以计数器全 0、`current` 全 0，只看得到目标值。带存档时 `local.counters` 与 `current` 会跟着走（测试里用样例存档验证过 20/252 这类非零值）。
- **U6** 计数器只展示、不参与 `done` 判定。像「攒够 N 金币」这种成就如果按金币硬判，会把「其实是关卡动作」的成就误判成完成；宁可少判，不让判定失真。
- **U7** 每日的`claimable` 只表示「本地口径下今天可领」，真正入账仍要走存档写入路径（`--daily` 是预览，不写档），这一层本轮没动。
