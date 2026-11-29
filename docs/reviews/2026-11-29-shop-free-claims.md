# 商店：gem / mint 计价行改为免费领取（t106）

日期：2026-11-29　作者：wirer　任务：t106（S8-local）

## 0. 一句话

商店里 **469 行宝石计价 + 10 行薄荷币计价** 的行不再需要玩家通过联网/充值付款：它们变成**免费领取**，
表价照旧记录并在界面上标成「免费领取（原价 N 宝石）」；金币行一行未改。可购买行 **72 → 478**，
「无法结算的货币」计数 **479 → 0**。

## 1. 改动前的口径

| 位置 | 原行为 |
| --- | --- |
| `native/src/shop.cpp:285`（`Shop::load`） | `spendable = currency=="free" \|\| (currency=="coin" && price>0)`，其余一律计入 `unmodelledCurrency_` |
| `Shop::purchase()` | `gem` / `mint` 行返回 `"currency gem is not modelled yet"`，不可买 |
| `shop_layout.cpp` | `ShopRow.price` 直接取表价，`shopRefusalReason()` 对 gem/mint 给「由服务器结算」类文案 |
| 汇总 | `--shop content --coins 1200` → `buyable 72 / unmodelledCurrency 479` |

数据：`content/shop.json` 共 585 行，`currency` 分布 `coin 100 / gem 469 / mint 10 / free 6`。

## 2. 语义改动

- **`Shop::load`**：`freeCurrency = free || gem || mint`；`spendable = freeCurrency || (coin && price>0)`。
  `unmodelledCurrency_` 只在 `!spendable` 时自增，语义收窄为「既不是 free/coin，也不是 gem/mint 的货币」。
  按当前数据，这个集合为空 → **0**。
- **`Shop::purchase`**：
  - `free` → `cost = 0`；
  - `coin` → 原逻辑不变（无正价格时 `"item has no coin price"`）；
  - **`gem` / `mint` → `cost = 0`，`freeCurrency = item->currency`**：不查钱包、不扣金币、不动宝石计数，
    仍走原有 payload 通路（costume / seed / coins / gems / key / …）；
  - 其它货币仍 `"currency X is not modelled yet"`（当前数据不触发）。
  - 回执加 `freeByCurrency`（`BuyResult::freeByCurrency`），说明这一行原来要什么货币。
- **金币行未改**：`coin` 行仍按表价扣金币，余额不足仍 `"not enough coins (need N, have M)"`，
  `one_time` 行第二次购买仍 `"already owned"`。

## 3. 界面与 JSON

- `shop_layout.cpp` 新增 `isFreeClaim(currency)`（gem/mint）与 `shopPriceLabel(row)`：
  - gem 行 → `免费领取（原价 3000 宝石）`（示例行 `obb_Tonywrite.Costume.1`，表价 3000）
  - mint 行 → `免费领取（原价 450000 薄荷币）`（`obb_com.pvz2.plant.jasmine`）
  - free 行 → `免费`；其余 → `N <currency>`
- `ShopRow` 新增 `originalPrice`（表价）与 `freeByCurrency`；`price` 对 gem/mint 行恒为 **0**，
  `affordable` 与 `purchase().ok` 一致（无宝石也可领取）。
- `shop_view.cpp`：列表与详情面板的价格都改用 `shopPriceLabel()`；页脚改为
  「宝石与薄荷币行免费领取（原价照录）；不可购买的行都会写明原因」；
  购买回执 JSON 加 `freeByCurrency`，成功行文案在免费领取时打印「免费领取（原价 <currency> 计价）」。
- 行 JSON 新增键 `originalPrice`、`freeByCurrency`。

## 4. 仍然不可购买的 107 行，原因照写

`reasons` 直方图（`shop_ui_test` 实测，585 行全覆盖）：

| 原因 | 行数 |
| --- | --- |
| `(buyable)` | 478 |
| `not implemented in this client` | 58 |
| `payload seed_pack is not modelled yet` | 24 |
| `payload setting is not modelled yet` | 16 |
| `payload sun_shovel is not modelled yet` | 3 |
| `payload seed_slots is not modelled yet` | 2 |
| `payload sun_start_bonus is not modelled yet` | 2 |
| `payload collectible is not modelled yet` | 1 |
| `payload mower_charges is not modelled yet` | 1 |

合计 478 + 107 = 585。免费领取只去掉「货币不能结算」这一类原因，**payload 未实装的行仍然拒绝并给具体原因**，
例如 `obb_com.popcap.pvz2.mints.1.consume`（mint 计价，但 payload 是 `setting`）。

## 5. 测试改动

`native/tests/shop_test.cpp`

- `unmodelledCurrency() == 0`、`buyable() == 478`；分项统计加 `coinBundles`（gem 计价的 3000 金币包）
  并断言各项之和 == `buyable`（`seeds 23 / costumes 447 / keys 1 / slots 2 / refresh 1 / gems 2 / coinBundles 2`）。
- `testGemRowIsRefused` → **`testGemRowIsAFreeClaim`**：gem 行 `ok`、`freeByCurrency=="gem"`、
  `coinsSpent==0`、金币与宝石都不动、`owns()` 记录、costume payload 仍发放；同一用例追加 mint 行
  `obb_com.pvz2.plant.jasmine` 的 `ok` / `freeByCurrency=="mint"` / `coinsSpent==0` / 钱包不动。
- `testCoinsPayloadIsCredited`：gem 计价的 3000 金币包现在**免费发放**，钱包 `100000 → 103000`。
- `testBundleWithUnknownHalfIsRefused` / `testWorldRowNeverMintsAKey`：starreed 与 egypt pinata 的拒绝原因
  由「货币不能结算」改为真正的 `payload seed_pack is not modelled yet`（世界钥匙没有被免费撬开）。

`native/tests/shop_ui_test.cpp`

- `buyable 478`、`layout.total 478`、`tabSizes {buyable 478, coin 100, free 6, gem 469, mint 10}` 不变（分页改 60 页 / 末页 6 行 / cursor 上限 477）。
- 行 JSON 键集加 `originalPrice`、`freeByCurrency`；gem/mint 行**不得因货币被拒**：
  `shopRefusalReason(gemRow).find("currency") == npos`，modelled 且 implemented 时为空。
- 新增屏幕行断言：`obb_Tonywrite.Costume.1` 的 `price==0`、`originalPrice==表价`、`freeByCurrency=="gem"`、
  `affordable`、`shopPriceLabel()=="免费领取（原价 3000 宝石）"`；mint 行同样断言
  `price==0`/`freeByCurrency=="mint"`/`免费领取（原价 450000 薄荷币）`。

## 6. 两条反向探针（原文）

探针 A —— 把 gem/mint 分支改回拒绝（`} else if (false && (… gem || … mint)) { // PROBE_T106A`）：

```
shop test failed: gem-priced row must be free, got refused: currency gem is not modelled yet
PROBE_A_EXIT=1
```

探针 B —— 让 mint 行扣 1 金币（`cost = item->currency == "mint" ? 1 : 0; // PROBE_T106B`）：

```
shop test failed: a mint row must not spend coins, spent 1
PROBE_B_EXIT=1
```

还原后：`shop tests passed (25 sections)`、`shop ui tests passed`，源码中 `PROBE_T106` 命中 **0**。

## 7. 门禁与命令

```
# 构建（只构建本任务的 target）
MSBuild.exe C:\pvzbuild\shop1\PvZ2SHUTTLE.sln /t:shop_test;shop_ui_test;PvZ2SHUTTLE /p:Configuration=Release /p:Platform=x64
→ BUILD=0

ctest --test-dir C:\pvzbuild\shop1 -C Release -R '^(shop|shop_ui)$' --output-on-failure
→ 100% tests passed, 0 tests failed out of 2   (CTEST_EXIT=0)

# 全量 audit（外部 pvz::meta 链接问题被其负责人修好之后）
pwsh -NoProfile -File tools/build_native.ps1 -AuditOnly -BuildDir C:\pvzbuild\shop1-aud
→ 100% tests passed, 0 tests failed out of 39   (Test #38 shop Passed 2.52 sec, #39 shop_ui Passed 1.31 sec)
→ AUDIT_EXIT=0

# 桌面构建：整包被他人 news_test.cpp 编译错挡住（见 §8），本任务三个 target 单独构建后全绿
MSBuild.exe C:\pvzbuild\shop1-desk\PvZ2SHUTTLE.sln /t:shop_render_test;shop_ui_test;PvZ2SHUTTLE /p:Configuration=Release
→ BUILD=0
ctest --test-dir C:\pvzbuild\shop1-desk -C Release -R 'shop' --output-on-failure
→ 100% tests passed, 0 tests failed out of 3   (#54 shop_render, #55 shop, #56 shop_ui)
```

桌面截图（`shop_render_test`，1280×720，宝石页第 1 页）：
`C:\pvzbuild\shop1-desk\Testing\fixtures\shop-gem.png`，98,984 B，
sha256 `df4bf1efe4eb4c316d86d92a09e956eb95b10bcf4d0afe2bb8d20159e4431750`。
画面：宝石页 469 行、每行右侧「免费领取（原价 N 宝石）」、详情面板「价格 免费领取（原价 90000 宝石）」、
页脚「宝石与薄荷币行免费领取（原价照录）；不可购买的行都会写明原因」、底部「目录 585 行·可购买 478 行」。
（同目录 `shop-buyable.png` 77,719 B。）

多配置生成器必须带 `-C Release`，否则 ctest 报 `Not Run`（不是测试失败）。

CLI（`C:\pvzbuild\shop1\Release\PvZ2SHUTTLE.exe`）：

```
--shop content --coins 0
→ {"buyable":478,…,"unmodelledCurrency":0,…}

--shop content --coins 0 --buy obb_Tonywrite.Costume.1      # gem 行，钱包 0
→ {"ok":true,"coinsSpent":0,"costumes":1,"granted":[{"id":"1","kind":"costume"}],"coins":0,…,}

--shop content --coins 0 --buy obb_com.pvz2.plant.jasmine   # mint 行，钱包 0
→ {"ok":true,"coinsSpent":0,"granted":[{"id":"jasmine","kind":"seed"}],"seeds":1,"coins":0,…,}

--shop content --coins 0 --buy obb_com.popcap.pvz2.mints.1.consume   # mint 行但 payload 未实装
→ {"ok":false,"reason":"payload setting is not modelled yet",…}
```

改动前后对比：`buyable` **72 → 478**，`unmodelledCurrency` **479 → 0**。

## 8. 构建过程说明

本任务开工时，全量 `tools/build_native.ps1 -AuditOnly` 被**他人**改动挡住：
`achievements_view.obj` 未解析 `pvz::meta::ruleFor` / `pvz::meta::localCounters`（`LNK2019` ×2 / `LNK1120`），
出现在 `achievements_test` 与 `daily_test` 的链接阶段，与本任务文件无关。因此中途用**单 target 构建**
（`shop_test`、`shop_ui_test`、`PvZ2SHUTTLE`，`-DPVZ_ENABLE_DESKTOP=OFF`）推进，三个 TU 零警告零错误。
该外部问题随后由其负责人修好，收尾时的全量 audit 已是 **39/39 全绿、`AUDIT_EXIT=0`**（见 §7）。

`--shop-screen`（desktop 截图）需要 `-DPVZ_ENABLE_DESKTOP=ON` 的构建；本任务的桌面上半在
`shop_render_test`（`CMakeLists.txt:625-627` 才带 `PVZ_ENABLE_DESKTOP=1`，`shop_ui_test` 不带），
该 target 单独构建后通过并产出 §7 的两张截图。

桌面上半的整包 `-BuildDir C:\pvzbuild\shop1-desk` 当前**失败在他人文件**：
`native/tests/news_test.cpp(260,10) error C2065: 'Surface': undeclared identifier`（另有 `pathUtf8` 未找到、
`check` 参数不匹配等连带错误，`news_render_test.vcxproj`），与本任务无关。

## 9. 边界

- 只改「能否结算」：**表价没有动**，`originalPrice` 如实照录，界面写明原价；
- 免费领取仍然遵守原有发放与去重规则（`one_time` 的 `owns()` 记录、不可交付 payload 仍然拒绝）；
- 未引入任何联网/充值通路，gem 与 mint 计数保持只读（领取不消耗、也不增加）。
