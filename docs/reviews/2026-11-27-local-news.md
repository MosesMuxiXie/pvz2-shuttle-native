# S8-local：公告与版本（本地化，零网络）

原计划的 S8 是两件「联网」的事：启动时查一次版本、启动时拉一次公告。用户要求把这两件都改成
**本地**，不再有任何网络行为。这份报告写的是替换方案、它凭什么等价、以及「零网络」怎么取证。

一句话结论：**版本来自编译期常量，公告来自 `CHANGELOG.md` 的编译期产物**，游戏运行时只读一个
本地 JSON 文件；仓库里没有任何 socket / HTTP 客户端 / 下载器代码，产物里也没有任何 URL。

---

## 1 交付物

| 交付物 | 位置 | 证据 |
| --- | --- | --- |
| 公告编译器 | `tools/contentc/news.py` | `--check` exit 0；24 条 Python 测试 |
| 编译产物 | `native/generated/announcements.json`（2,752 B，`sha256:a6b9bba40f06fb4e`） | 5 条：1 `build` + 4 `changelog` |
| 视图与模型 | `native/src/news.hpp` / `native/src/news.cpp` | `loadNews()` / `newsJson()` / `renderNewsHeadless()` / `fitNote()` |
| C++ 测试 | `native/tests/news_test.cpp` | 8 段；`news`（audit）+ `news_render`（desktop） |
| CMake | `native/CMakeLists.txt` | `news`、`news_render` 两个测试目标，`pvz_launcher` 加 `src/news.cpp` |
| 版本 | `native/src/main.cpp:79-80`（**未改动**） | `--version` → `PvZ2SHUTTLE 0.1.0` / `data 460.9` |

我这一轮没动 `main.cpp` / `menu_view.*`：菜单项与 `--news` 分发由队长接线（§10 给出三行插入点，
他已在 `dev` 上接好，§9.3 是接好之后的实机）。

### 1.1 队长三条反馈的收口（本轮）

| # | 反馈 | 处理 | 证据 |
| --- | --- | --- | --- |
| 1 | `news_test.cpp(260)` 桌面配置 `error C2065: 'Surface': undeclared identifier` | 命名空间写错：`sdl_support.hpp` 里是 `pvz::sdl`，`pathUtf8` 在 `pvz::`。改成 `pvz::sdl::Surface image(IMG_Load(pvz::pathUtf8(...)...)` | 桌面整树 `56/56`（§9.2） |
| 2 | `--news` 抛 `No mapping for the Unicode character exists…` | 他加的 `native/src/env_path.hpp` + `fromEnv() → ::pvz::envPath(name)` **原样保留**，并删掉已无用的窄读 `environmentValue()` | §10.1 |
| 3 | 版式：note 不裁剪，冲出卡片到 1280 之外 | `NewsLayout` 暴露 `kCardTextLimit = 1156 px`，`fitNote()` 按码点裁剪 + `…`；标题让位给日期；新增用例 ⑦ `testNotesFitTheCard` 逐条量宽 | §6.4、§7.2、§8.2、`work\_abc_shots\news_final.png` |

---

## 2 从「联网」到「本地」：两件事逐一对照

| | 原计划（联网） | 现方案（本地） | 为什么这样是等价的 |
| --- | --- | --- | --- |
| 版本 | 启动时向服务端问「最新版本是多少」 | 编译期常量 `PVZ_VERSION` / `PVZ_DATA_VERSION`，由 `native/CMakeLists.txt:2` 与 `:14` 定义，经 `target_compile_definitions` 注入 | 版本号本来就是构建产物的一部分：同一个 exe 里读到的版本必须等于它自己编译时的版本，问服务端反而会得到一个和本机 exe 无关的答案 |
| 公告 | 启动时从服务端拉一段 JSON | 构建时 `news.py` 把 `CHANGELOG.md` 编成 `native/generated/announcements.json`，运行时只读这个文件 | 公告的内容源本来就是这个仓库的 `CHANGELOG.md`。把它编进产物，等于把「拉取」这一步提前到构建期：内容一样、时间点更早、失败面更小 |
| 时间戳 | 服务端返回「拉取时间 / 发布时间」 | 内容寻址戳 `sha256:<16 hex>`（对整份 payload 求哈希，§4.4） | 本地没有「服务器时间」这回事。内容戳能回答本地真正关心的问题：这份表是不是当前这棵树生成的（`--check` 用的就是它） |
| 失败模式 | 超时、DNS、证书、离线启动卡白屏 | 表缺失或损坏 → `available:false` + 一句可读原因，屏幕照常打开 | 见 §3：这个函数**永不抛** |

设计上刻意不做的事：没有「本地缓存 + 过期后联网刷新」，没有「联网但静默失败」，没有遥测。
`news.py` 只读写本地文件，`news.cpp` 只 `ifstream` 一个 JSON。

---

## 3 零网络的取证

### 3.1 `native/src` 全树 grep

接线前（`--news` 还没进 `main.cpp` 时）：

```
PS> Get-ChildItem -Path native\src -Recurse -Include *.cpp,*.hpp |
      Select-String -Pattern 'http|curl|socket' | ForEach-Object { "{0}:{1}" -f ..., $_.LineNumber }

native\src\news.hpp:13
native\src\news.hpp:14
total=2
```

队长接线之后同一命令（收尾时实测，`main.cpp` 里多了他写的两行注释）：

```
total=4
main.cpp:900: // Nothing here opens a socket, and a missing table is an answer, not a throw.
main.cpp:1037: // from CHANGELOG.md. Read-only, no socket, and frames == 0 keeps the
news.hpp:13: // The whole file therefore reads one local JSON document and draws it. There is no socket, no
news.hpp:14: // curl, no URL anywhere in this translation unit - the S8 report greps for that.
```

四条命中**全是注释**，其中两条是「这里没有网络」的自我声明。也就是说：`native/src` 里
**0 处网络调用**，唯一的「socket/curl/http」字样都在说「没有」。

### 3.2 网络头文件

```
PS> Get-ChildItem -Path native\src -Recurse -Include *.cpp,*.hpp |
      Select-String -Pattern '#include <(winsock|sys/socket|netdb|arpa)'
0
```

`CMakeLists.txt` 也没有链接 `ws2_32` / `wininet` / `winhttp`（`target_link_libraries` 里只有
nlohmann_json、SDL3、SDL3_image、freetype、pvz_*）。

### 3.3 产物里的 URL

Python 测试 `ShippedProduct.test_product_carries_no_network_string` 对
`announcements.json` 的全文断言不含 `http://`、`https://`、`curl`、`socket`、`www.`，并且
`build` 条目里确实写着「公告与版本都在本地编译，没有联网查询」（这句是产物的一部分，不是报告里
的保证）。

---

## 4 编译器 `tools/contentc/news.py`

### 4.1 命令行

| 选项 | 作用 |
| --- | --- |
| `--changelog <file>` | 源文件，默认仓库根的 `CHANGELOG.md` |
| `--cmake <file>` | 版本来源，默认 `native/CMakeLists.txt`（**读，不硬编码**） |
| `--out <file>` | 产物，默认 `native/generated/announcements.json` |
| `-n` / `--entries N` | 最多保留 N 条 changelog 条目（默认 12） |
| `--notes N` | 每条最多 N 个要点（默认 3） |
| `--clip N` | 每个要点最多 N 个字符（默认 120，`0` = 不截） |
| `--check` | 只校验：缺失 exit 2、过期 exit 2、当前 exit 0 |
| `--dry-run` | 打印摘要，不写盘 |

### 4.2 版本从哪来

```python
_VERSION_FROM_CMAKE     = re.compile(r"project\s*\(\s*PvZ2SHUTTLE\s+VERSION\s+(\d[\w.]*)")
_DATA_VERSION_FROM_CMAKE = re.compile(r'set\s*\(\s*PVZ_DATA_VERSION\s+"([^"]+)"')
```

读不到就报可读错误并 exit 2（`no \`project(PvZ2SHUTTLE VERSION x.y.z)\` line` /
`no \`set(PVZ_DATA_VERSION "...")\` line`），不回落、不猜。测试
`ShippedProduct.test_versions_come_from_the_cmake_file` 拿 `read_versions(CMakeLists.txt)`
和产物比对，`CommandLine.test_cmake_without_version_is_named` 用一个没有版本行的 CMakeLists
把报错原文钉住。

### 4.3 标题解析

`## ` 三级信息：版本、标题、日期。实测四种写法都覆盖（测试 `HeadingParsing`）：

| 写法 | 版本 | 标题 | 日期 |
| --- | --- | --- | --- |
| `## 0.1.0 — 首次可打包发行（2026-11-25）` | `0.1.0` | 首次可打包发行 | `2026-11-25` |
| `## 2.0.0 — 大版本（2026-12-01）` | `2.0.0` | 大版本 | `2026-12-01` |
| `## 1.9.0 (2026-11-01)` | `1.9.0` | `1.9.0`（无标题时回落成版本） | `2026-11-01` |
| `## 1.8.0 - ASCII 破折号` | `1.8.0` | ASCII 破折号 | `""`（没有日期） |

要点是 `- ` 起的 bullet；**缩进两格的续行会并回上一条**（仓库的 house style 就把长句折行），
`_plain()` 去 `**` 与反引号、把连续空白压成单空格——屏幕画的是纯文本。

### 4.4 内容寻址戳

```python
def stamp(payload: dict) -> str:
    return "sha256:" + hashlib.sha256(_dumps(payload).encode("utf-8")).hexdigest()[:16]
```

`_dumps` 用 `ensure_ascii=False, sort_keys=True, separators=(",", ":")`，和 `loc.py` 同一套。
**不用 mtime、不用当前时间**：同一份 CHANGELOG + 同一份 CMakeLists 必须得到同一个戳（测试
`Bounds.test_stamp_is_stable_and_content_bound`：同源两次相等，改一条 bullet 就不同）。
产物顶层的 `generated` 字段就是它。

### 4.5 `--check` 的三种结局

```
PS> python tools\contentc\news.py --check
news: entries=5 (build 1 + changelog 4/4) notes=15 dropped=13 clipped=6 build=0.1.0/460.9
[ok] D:\...\native\generated\announcements.json is current (sha256:a6b9bba40f06fb4e)
exit=0
```

- 产物不存在 → `[fail] ... missing` + `产物需要重新生成：python tools/contentc/news.py`，exit 2
- 产物与重新编译的结果不一致 → `[fail] ... stale`，同样的提示，exit 2
- 一致 → `[ok]`，exit 0

### 4.6 上界与记账

`--entries` / `--notes` / `--clip` 都是机械截断，但**截了多少必须写进产物**：

```json
"counts": {"build":1,"changelog":4,"changelogDropped":0,"changelogTotal":4,
           "entries":5,"notes":15,"notesClipped":6,"notesDropped":13}
```

`notesDropped` 是「被 3 条上限砍掉」的要点数，逐条记在条目里（合计 13）：

| 条目 | 保留 | 砍掉 |
| --- | --- | --- |
| `changelog:0:0.1.0` | 3 | 3 |
| `changelog:1:Unreleased`（engine kernel S0–S3） | 3 | 5 |
| `changelog:2:Unreleased`（rebuild preview） | 3 | 1 |
| `changelog:3:26.10.1` | 3 | 4 |

截断的要点以 `…` 结尾，字数按**字符**算（不是字节）。

---

## 5 产物形状

`native/generated/announcements.json`（单行、LF、2,752 B）：

| # | id | kind | title | date | notes |
| --- | --- | --- | --- | --- | --- |
| 0 | `build` | build | 当前构建 | `""` | 3（`PVZ2SHUTTLE 0.1.0` / `PvZ2 数据版本 460.9` / `公告与版本都在本地编译，没有联网查询`） |
| 1 | `changelog:0:0.1.0` | changelog | 首次可打包发行 | 2026-11-25 | 3 |
| 2 | `changelog:1:Unreleased` | changelog | native engine kernel S0–S3 | 2026-11-20 | 3 |
| 3 | `changelog:2:Unreleased` | changelog | native rebuild preview | 2026-11-11 | 3 |
| 4 | `changelog:3:26.10.1` | changelog | 26.10.1 | 2026-11-10 | 3 |

`build` 条目永远排第一（屏幕顶部那一行就是它），`id` 稳定可引用。

---

## 6 C++ 侧

### 6.1 两个入口，两种宽度

| 函数 | 查找范围 | 用途 |
| --- | --- | --- |
| `loadNews(generatedDir)` | **只**这个目录（或直接给文件路径） | 测试、以及「我知道表在哪」的调用方。名字所指之处没有表 → 老实返回 `available:false` |
| `locateAnnouncements(contentRoot)` | `PVZ_GENERATED_DIR` → `contentRoot/announcements.json` → `contentRoot` 及往上 **2 层祖先**各自的 `native/generated` 与 `generated`（5 个候选） | 屏幕入口用（装好的树、构建树、仓库根三种布局都能起） |

这条分界是刻意的：`loadNews()` 若也去「向上找」，一个写错的路径会静默读到另一棵树的公告，
测试里「表缺失」的用例就永远绿——本任务的 `testMissingTableIsAnAnswer` 正是这么发现的
（第一版 `loadNews` 会 walk up，用例红了，见 §8）。

第二版把宽搜也收紧了一次：原先 `locateAnnouncements` 末尾还有「从 cwd 向上 6 层」，于是桌面用例
`renderNewsHeadless(gTemp/"no-such-root", ...)` 在仓库根跑时又摸到了仓库的表，报
`a missing table must come back unavailable, not throw`。现在**进程工作目录不参与查找**，只在
`contentRoot` 及其两层祖先里找，一个空的临时目录就真的回 `available:false`。
`walkUp()` 留下来只服务 `locateAssetRoot()`（找 `assets/ui/font_zh.ttc`）。

### 6.2 `newsJson()` 两种形状

可用（8 键）：

```json
{"screen":"news","available":true,"entries":5,
 "items":[{"id":"build","kind":"build","version":"0.1.0","title":"当前构建","date":"","notes":["..."]}, ...],
 "build":{"version":"0.1.0","data":"460.9"},
 "generated":"sha256:a6b9bba40f06fb4e","source":"CHANGELOG.md"}
```

不可用（4 键，**没有** `items`/`build`）：

```json
{"screen":"news","entries":0,"available":false,"reason":"..."}
```

任务要求的 `screen`/`entries`/`items`/`build` 四个键都在；`available` 是两支共有的判据，
`generated`/`source` 是溯源用的附加键（与 `achievementsJson()` 同一习惯）。如果接线方要求
「恰好四个键」，删掉这三个附加键即可，模型侧不用动。

### 6.3 三种失败都是答案，不是异常

`renderNewsHeadless(contentRoot, frames, snapshot)`：

| 情况 | 结果 |
| --- | --- |
| 表缺失 / 坏 JSON / `entries` 不是数组 / 标题为空 | 直接返回 `available:false` + 原因（不建窗口、不写图） |
| 表在，但找不到 `assets/ui/font_zh.ttc` | 照样返回该 JSON，附 `"rendered":false` 与原因 |
| 渲染中途抛（字体文件坏等） | 捕获后转 `"rendered":true→false"` + 原因 |

只有 `renderNewsHeadless(model, options)`（调用方已经把 `assetRoot` 指定好的那一支）在缺字体时
**抛**，报错点名 `font_zh.ttc`——那条路径是给测试和「我知道资源在哪」的调用方用的，静默画一张
没有文字的图更糟。

---

### 6.4 版式：每个 note 都必须留在卡片内

第一版把每条 note 原样 `text.draw(card.x + 28, ...)` 画出去，**不裁剪也不换行**。实机截图里
`0.1.0` 段那条 300+ 字的要点直接冲出卡片右边界，跑到 1280 之外（队长复核时截到的就是这张）。

现在几何是算出来的，不是"看着没问题"：

| 常量（`NewsLayout`） | 值 | 含义 |
| --- | --- | --- |
| `kNoteInset` | 28 px | 文字起点相对卡片左边 |
| `kCardPadRight` | 16 px | 卡片右侧留白 |
| `kNotePixelSize` | 18 | note 的像素字号（测量与绘制同一个值） |
| `kCardTextLimit` | **1156 px** = 1200 − 28 − 16 | note 的可用宽度上限 |

`fitNote(text, note, limit = kCardTextLimit)` 是公开函数（`news.hpp`，桌面半边）：先量整句，
放得下就原样返回；放不下就**按码点**逐字回退（`(b & 0xC0) == 0x80` 跳过续字节，绝不切半个汉字），
每退一个字都重新量 `out + "…"`，直到落进 `limit`。渲染器画的就是它返回的字符串，
`news_test` 再拿同一个 `TextRenderer` 把结果量一遍——**"note 不出卡片"是被断言出来的属性**，
而不是看截图看出来的。

标题同理会收在日期左边（`headingLimit = dateX - 12 - (card.x + 16)`），日期右对齐到
`card 右边 − kCardPadRight`（1224 px），不再贴着卡片边框。

实测（`news_render_test` 打印）：

```
notes: 15 notes, 4 clipped, widest fitted 167 bytes, limit 1156 px
```

15 条 note 里 4 条超宽被截，最宽的那条截断后 167 字节（UTF-8）；`…` 结尾也已断言。
成品图 `D:\OneDrive\文档\pvz_shuttle\work\_abc_shots\news_final.png`（137,185 B，SHA256
`B1A0DB30F2BCD825D4650491674D48D1F3FF96ADD3B86BD6F1D81917A6C61F42`）：每条都以 `…` 收尾，
最右一列是日期，全部落在卡片内。

---

## 7 测试

### 7.1 `tools/tests/test_news.py`（24 例，`python -m unittest tools.tests.test_news`）

| 类 | 例数 | 钉住的东西 |
| --- | --- | --- |
| `ShippedProduct` | 6 | 产物 5 条 / 版本来自 CMakeLists / 戳可重算 / 产物无网络串 / 日期格式 / 要点长度 |
| `HeadingParsing` | 4 | em dash + 中文括号日期、ASCII 括号无标题回落、ASCII 短横线、续行合并 |
| `Bounds` | 5 | `--notes` 的 dropped 计数、`--entries` 保留最新、`--clip` 截断与计数、`clip=0` 不截、戳稳定且随内容变 |
| `CommandLine` | 7 | 写盘后 `--check` 0、缺失 2、过期 2、`--dry-run` 不写、缺 changelog 报名字、CMake 无版本报名字、空 changelog 被拒 |
| `RealSources` | 2 | 仓库 CHANGELOG 恰好 4 个标题；磁盘产物逐字等于重新编译的结果 |

### 7.2 `native/tests/news_test.cpp`（8 段）

| 段 | 钉住的东西 |
| --- | --- |
| ① `testShippedTable` | 5 条、首条是 `build`、版本 `0.1.0`/`460.9`、戳前缀、日期格式、每条 ≤3 notes 且每个 note ≤120 **字符**（UTF-8 按字形数，不按字节——中文字符 3 字节，按字节比会误判） |
| ② `testJsonShape` | `entries` 是数出来的（探针锚点）、`items` 每项 6 键、两次 dump 相同、无换行 |
| ③ `testMissingTableIsAnAnswer` | 不抛、`available:false`、原因含 `announcements.json`、JSON 只有 4 键 |
| ④ `testBrokenTableIsAnAnswer` | `entries:"nope"` → `not an array`；坏 JSON → `invalid JSON`；空标题 → `empty \`title\`` |
| ⑤ `testFixtureTable` | 3 条夹具的顺序/备注计数/空备注仍是数组/戳透传/`loadNews(<file>)` 也接受文件 |
| ⑥ `testTwoRendersAreByteIdentical`（桌面） | 两次 PNG 逐字节相同、1280×720、删到 1 条图就不同、`rendered` 标记、缺 assets 时不写图 |
| ⑦ `testNotesFitTheCard`（桌面，本轮新增） | `kCardTextLimit` 由卡片几何算出；**每条 note 经 `fitNote` 后实测宽度 ≤ 1156 px**；被截的必须以 `…` 结尾、没截的必须原样；产物里必须真有被截的（否则这条测试什么也没证明）；短句不被动、400 字形长句一定被缩短且仍落进预算 |
| ⑧ `testMissingFontThrows`（桌面） | 缺 `font_zh.ttc` 抛且点名，不留半张图 |

---

## 8 反向探针

把 `newsJson()` 的 `entries` 写死成常量：

```cpp
    out["entries"] = 1;  // PROBE t108: hardcoded count
```

重建 `news_test` 后：

```
news test failed: news must count the compiled entries, got 1
[exit code: 1]
```

还原后同一命令 `news tests passed`（`native/src/news.cpp` SHA256
`7C66356C28A7D991A0F2E932B046AE182E2712653D442347168EEB869E912A86`，`PROBE` 字样 0 命中）。

同一轮里另一处顺带发现的真 bug（不是探针，是用例第一次跑出来的）：

1. `loadNews()` 起初会 `walkUp(cwd)`，于是「给一个不存在的目录」也读到了仓库的表 →
   `news test failed: a missing table must report available:false`。改成 §6.1 的严格/放宽分界。
2. 要点长度按 `std::string::size()`（字节）断言 → 一条 120 字符的中文要点是 148 字节，
   报 `a note longer than the 120-character clip: 148 chars in changelog:0:0.1.0`。改成数字形。

### 8.2 第二条探针：把裁剪去掉（队长反馈 #3 的守卫）

`fitNote()` 改成原样返回（`// PROBE t108: clipping removed on purpose`），重建 `news_render_test`：

```
news test failed: a note must be drawn within 1156 px, got 1191 px for changelog:0:0.1.0
[exit code: 1]
```

还原后：

```
notes: 15 notes, 4 clipped, widest fitted 167 bytes, limit 1156 px
news render tests passed
[exit code: 0]
```

`native/src/news.cpp` 现为 SHA256 `2A621B996EFE10386F59007FE5F944F22DDA7C7BF05E03DB16316C0913C33772`，
源码里 `PROBE` 0 命中。

---

## 9 构建与验收

### 9.1 审计构建（全新目录）

第一次 `C:\pvzbuild\news2`：`100% tests passed, 0 tests failed out of 39`（`news` Passed 0.32 s）。

收尾（版式与宽搜修改之后、探针还原之后）**又起了一个全新目录** `C:\pvzbuild\news7`：

```
20/39 Test #20: news .............................   Passed    0.30 sec
100% tests passed, 0 tests failed out of 39
Built and tested: C:\pvzbuild\news7\Release\PvZ2SHUTTLE.exe
```

`news` 用真实产物跑：5 条、版本 `0.1.0`/`460.9`、戳 `sha256:a6b9bba40f06fb4e`。

### 9.2 桌面构建（`C:\pvzbuild\news3-desk`，`-DPVZ_ENABLE_DESKTOP=ON`）

```
20/56 Test #20: news .............................   Passed    0.34 sec
51/56 Test #51: news_render ......................   Passed    1.20 sec
100% tests passed, 0 tests failed out of 56
Built and tested: C:\pvzbuild\news3-desk\Release\PvZ2SHUTTLE.exe
```

同一棵树上的 `shop`(0.90)/`shop_ui`(0.51)/`shop_render`(1.21)/`achievements`(1.86) 也都是绿的——
本轮结束时桌面配置**整树 56/56**，`news_test.cpp` 的 `pvz::sdl::Surface` 修好后再没有挡住
`news_render_test.vcxproj`。

### 9.3 `--news`（队长已接线）实机

```
PS> PvZ2SHUTTLE.exe --news native\generated --frames 2 --snapshot ...\news_final.png
{"available":true,"build":{"data":"460.9","version":"0.1.0"},"entries":5,
 "generated":"sha256:a6b9bba40f06fb4e","items":[...5 条...],"rendered":true,
 "screen":"news","source":"CHANGELOG.md"}
exit=0
```

PNG 1280×720、137,185 B、SHA256 `B1A0DB30F2BCD825D4650491674D48D1F3FF96ADD3B86BD6F1D81917A6C61F42`。
`--frames 2` 两次跑同一路径得到同一 SHA（`--news` 是纯函数，没有时钟/随机量）。

### 9.4 `--version` 仍是编译期常量

```
PS> PvZ2SHUTTLE.exe --version
PvZ2SHUTTLE 0.1.0
data 460.9
exit=0
```

`main.cpp:73-80` 未改动；数字来自 `native/CMakeLists.txt:2` 与 `:14`。

### 9.5 `news.py --check`

见 §4.5，exit 0。

---

## 10 交接：队长接线（三行 + 一个菜单项）

`news.cpp` 已在 `pvz_launcher` 的源表里，`renderNewsHeadless` 在 `PVZ_ENABLE_DESKTOP=1` 下导出。
**队长已在 `dev` 上接线完成**（`--news` 可用，见 §9.3），本节留作形状记录。

```cpp
// main.cpp，与 --daily / --achievements 那一排并列
#include "news.hpp"
if (args.size() >= 3 && args[1] == "--news") {
    std::cout << pvz::news::renderNewsHeadless(args[2], 2, args.size() > 4 ? args[4] : "").dump()
              << '\n';
    return 0;
}
```

（若 `--frames`/`--snapshot` 已有公共解析，用公共的；这里只是形状。）

菜单项：`menu_view.cpp` 的 `MenuChoice` 加 `news`、`menuChoiceName()` 加 `"news"`、条目表加一行
「公告」，`main.cpp` 的 `case MenuChoice::news:` 调 `renderNewsHeadless(assetRoot, 0, "")`。
**`--version` 不要动。**

给接线方的两个注意点：

1. `renderNewsHeadless(contentRoot, ...)` 里的 `contentRoot` 可以传任何一棵树：它先找
   `contentRoot/announcements.json`，再往上 **2 层**找 `native/generated` 与 `generated`
   （`locateAnnouncements`；**不搜进程工作目录**）。装好的发行树把 `generated/announcements.json`
   放在 content 同级即可。
2. `loadNews()` 是严格的——只认你给的那个目录。写测试时想要「表缺失」就用它，不要用宽搜。

### 10.1 非 ASCII 路径：`fromEnv` 走宽读

队长修的这条**原样保留**：`news.cpp` 的 `fromEnv()` 现在就是

```cpp
fs::path fromEnv(const char* name) {
    // Wide reader (`env_path.hpp`, `_wgetenv` on Windows) ...
    return ::pvz::envPath(name);
}
```

窄读版本的 `environmentValue()`（`_dupenv_s`）已经删掉——它把 `PVZ_ASSET_ROOT=...\文档\...` 的
ANSI 字节当 UTF-8 用，`--news` 会抛
`error: No mapping for the Unicode character exists in the target multi-byte code page.`。
保留一条观察给队长：`native/src/env_path.hpp:34` 的 `_wgetenv` 在 MSVC 下报
`warning C4996: '_wgetenv': This function or variable may be unsafe`（`pvz_catalog` 与
`pvz_launcher` 各出现一次）。只是警告、不挡构建；要清掉得换 `_wdupenv_s` 或加
`_CRT_SECURE_NO_WARNINGS`——那是他作用域内的文件，我没动。

---

## 11 已知限制

1. **公告内容 = CHANGELOG 的前 N 条要点**。`CHANGELOG.md` 里 `0.1.0` 那段每条 300+ 字，被
   `--clip 120` 机械截断（`counts.notesClipped=6`）。**屏幕上是二级截断**：120 字符在 18 px 下
   仍有 4 条宽于卡片，`fitNote` 再把它们收进 1156 px。要更好读的公告就得手写一份专门的公告源，
   那属于内容工作，不在本任务范围。
2. **没有「已读」状态**：公告屏每次打开都从头画，不记录哪条看过。要做得改 `Progress`。
3. `build` 条目的日期是空串（编译期没有「发布日期」这个概念）。若希望显示构建时间，得让 CMake
   注入一个时间常量——那会把可复现构建打破，故未做。
4. Python 测试读的是仓库里的真实 `CHANGELOG.md`，`RealSources.test_product_matches_a_fresh_compile`
   会在有人改了 CHANGELOG 却没重跑 `news.py` 时变红——这正是想要的，但意味着 **改 CHANGELOG 要
   记得重编公告**（`python tools/contentc/news.py`）。
5. 表里 `source` 字段固定写 `CHANGELOG.md`（文件名，不含路径），换机器/换目录不影响戳。
6. 一屏只画到 y=660（页脚要留位置），所以 5 条里第 5 条（`26.10.1`）落在屏外，页脚写
   `还有 1 条未显示`。要做滚动得加键盘位移与 `Progress` 里的滚动位置——本任务没做。
7. `fitNote` 是**截断**不是**换行**：一行一条要点，超出就 `…`。多行折行会让卡片高度不再等于
   `kHeaderHeight + 行数 × kNoteHeight`，需要同步改 `cardHeight()` 与翻页逻辑。
