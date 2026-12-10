# 第十三轮后计划：批次A证据（A1/Task7 + A2/Task3）

日期：2026-11-17（Asia/Shanghai）
工作树：`C:\Users\xiemu\.codex\worktrees\pvz-shuttle-native\pvz2-shuttle-pc`，分支 `feature/native-client`，HEAD `abcca37`
计划：[2026-11-17-windows-validation-followup-13.md](../superpowers/plans/2026-11-17-windows-validation-followup-13.md)
前序：[2026-11-17-windows-verification-13.md](2026-11-17-windows-verification-13.md)

本批次只做计划内的定向修复与复核：没有重编译、没有重打包、没有安装；原始参考身份仍是APK460/data460.9/core460.10，blob、OBB、私有档均未改动，也没有 stage 原包。

## 本批次改动的文件与摘要

| 文件 | sha256 | 作用 |
| --- | --- | --- |
| `tools/build_native_windows.ps1` | `6d086c885b3f501cf05684522842889c4de7afb244db1e952aed265431df3d52` | 无条件重解析点检查 + stage/build 反向包含拒绝 |
| `tools/dev/test_zip_guard.py` | `f2ff339f7ec9d624242ae0ce5b155f003b2cc6dc3ed68c237a9980e8e2697885` | 三个正式 RED→GREEN 用例（junction 缺父目录、ZIP 是 stage/build 祖先） |
| `tools/obb/source_validation.py` | `f8f32ef40d076cb6b8763f2da782111c95a1519f569ca988cf85033ce6269940` | 可信入口摘要、I/O 与格式错误合同、非表形入口拒绝 |
| `tools/obb/test_source_validation.py` | `b150e412b98e27174742a1c10de117523f1b9aedfc208f14a6aef7c37e1930c1` | 协调改动拒绝、缺摘要拒绝、6 条错误合同用例 |
| `tools/obb/content_version.py` | `ca7bb2d185872dd262dadb5e96c1ac0320baf1d3c8a4c3704dea76f17161d29d` | 选择时快照 vs 当前派生内容版本 |
| `tools/obb/test_content_version.py` | `6225ef9accd3b9bbe99f123186587ac22f2f0dd30e4590f8f316d1292f558de9` | 8 条版本记录用例 |
| `tools/obb/sun_droppers.py` | `c065ea213f7bb0bd0ead559ec68b82853319637b6ea6c1b7e34f83ee50584531` | 未知类型语义：全局 dropper 别名词表 |
| `tools/obb/test_sun_droppers.py` | `bd832ba2507de869e65001568bd7c9325ea674b129534e5dc6eab63ad9ee4487` | 外来 dropper 别名保持开放、词表来源 |
| `docs/evidence/content-current.json` | `0eeaa19254ee06d5627bd6c7759abf9bddbcd203213773d3901ef8b0d6f5a6d7` | 新增内容版本记录（不覆盖选择时快照） |

数据文件、`content/native/*` 生成物与 `native/src/canonical_sources.hpp` 均未重生成：本批次没有真实数据或 schema 变化，重生成后字节一致（见 A2-4）。

## A1 / Task7：ZIP 路径边界

- **RED**：三个新用例在修复前于 `pwsh.EXE` 与 `powershell.EXE` 各失败一次，合计 `FAILED (failures=6)`。三例都断言“没有副作用”：链接目标里的 `sentinel.txt` 字节不变、`newdir` 未被创建、祖先位置的 ZIP 未落盘。没有为测试删除任何危险目标。
- **GREEN**：`Assert-NoReparse` 从“直接 parent 存在才查”改为对候选完整路径**无条件**检查既存前缀（新建目录同样走这条路径），并把消息统一为 `refusing to use a path through a reparse point: <probe>`；`Resolve-ZipPath` 追加双向包含拒绝：`refusing to write the archive over an ancestor of the staging tree: <path>` 与 `... of the build tree: <path>`。
- **验证**：`tools/dev` 全套 `Ran 49 tests ... OK`（42.571s），其中 ZIP/stage 守卫 25 项；合法新 parent、`dist/` 与 `build/` 子目录安全 ZIP 正例仍通过；`-CheckZip`/`-CheckStage` 仍不创建任何东西。

## A2 / Task3：来源合同

1. **可信入口摘要（RED→GREEN）**：把 `beach_1`/`beach_10` 在 `entrypoints.json`、`source_manifest.json`、`sun-dropper-sources.json` 三处同步交换、blob 与 OBB 保持原样，旧路径（期望摘要取自被测表）返回 `complete=true`（`build/audit/swap_proof.py` 的 `self_vouched`）。改为由已审核记录提供摘要后：`anchored.complete=false`，错误为
   `the entry table digest does not match the reviewed inventory: 16a31836… is not a6ead735…`。锚取自 `docs/evidence/active-reference.json` 的 `content.entrypoints_sha256`，从不从被测表推导。
2. **完整正例**：原始 1809 入口沿用原表时仍通过（`checked.entries/slots/payloads=1809`，`droppers=900`，四态 `898/546/226/139`）。
3. **内容版本（RED→GREEN）**：`active-reference.content` 仍是选择时快照；`docs/evidence/content-current.json` 记录当前真实摘要与验证报告，自检显示 `drift=["inventory_sha256","source_manifest_sha256"]`、`errors=0`、`warnings=2`（两条“still unattributed”）。改写选择时值或伪造当前值都会被拒；差异只能靠带原因的历史条目消除，不能被自动重签。
4. **未知类型语义（RED→GREEN）**：`status_of` 现在并入全局 dropper 别名词表（本包恰好 7 个：`DefaultSunDropper, FastSunDropper, GTASunDropper, SlowSunDropper, SunDropper, VeryFastSunDropper, VerySlowSunDropper`）。`FastSunDropper@NoSuchNamespace` 这类无排除证据的引用保持 `ambiguous`，不再默认为 `resolved`；重生成 `sun_droppers.json`/`sun-dropper-sources.json`/`source_manifest.json` 与 shipped 字节一致（`b2ad2bcb…`/`3aefd572…`/`6334e320…`），四态计数不变。
5. **错误合同（RED→GREEN）**：缺 OBB 从 `FileNotFoundError` 变为 `errors=["the archive is missing: <path>"]` 且 `complete=false`；缺 blob、坏 manifest JSON、坏入口表（非 `levels` 数组）、坏归档流都返回命名为 `FileNotFoundError`/`JSONDecodeError`/`not a level table` 的错误；CLI 仍打印 JSON 并以非 0 退出。编程错误未被吞掉（只捕获 `OSError`/`ValueError`）。

## 回归

| 套件 | 结果 |
| --- | --- |
| `python -m unittest discover -s tools/dev -p "test_*.py"` | `Ran 49 tests ... OK`（42.571s） |
| `uv run --no-project --with zstandard python -m unittest discover -s tools/obb -p "test_*.py"` | `Ran 133 tests ... OK`（194.582s） |
| `ctest --test-dir build/native -C Release -R 'content_trust|entrypoint_trust|requirement_trust|level_support|artifacts|catalog$|level_entrypoints'` | 7/7 通过（43.31s） |
| `python tools/obb/content_version.py` | `drift=2, errors=0, warnings=2`，退出码 0 |

## 批次B（P01/P04/P05）已开始的证据

本轮接着做了P01的隔离步骤，没有改任何玩家档：

- **参考身份基线**：`python tools/dev/check_environment.py --verify-obb` → `Environment ready: True`，`baseline_mismatches={}`；apk `0b7a281f…`、OBB `93d92e78…`（本轮设备端实际哈希）、`data_version_record=460.9`、external core `fda2f09c…`、Android 14 / `emulator-5554`。报告：`build/environment/verified.json`。
- **隔离实例**：`ldconsole quit --index 0` 后 `ldconsole copy --name pvz-reference-4609 --from 0` 克隆出实例1，`ldconsole launch --index 1` → `emulator-5556`。原实例保持退出，克隆体单独在线；克隆身份复校仍 `ready=True`（`build/environment/verified-reference-clone-emulator5556.json`）。设备配置通过 `PVZ_DEV_CONFIG=~/.codex/tools/pvz-shuttle/environment-reference.json`（`Android.Serial=emulator-5556`）注入，没有改动用户原配置。
- **证据目录**（`tools/dev/capture_reference.py`，每个目录含 `manifest.json`/`screen.png`/前台活动/进程/身份）：
  - `build/reference/20261117T031911Z-p05-launcher-4609-d57597c9`：启动器 + 通知中心，未做任何导航。
  - `build/reference/20261117T032038Z-p05-battle-yourhouse-day5-c6d91e5e`：进入战斗的瞬时状态。
  - `build/reference/20261117T032111Z-p05-skip-dialog-mod-a226dc0b`：投降对话框。

### 观察到的真实入口与差异（需在P05/C归因）

1. `开始游戏` 直接进入战斗，**没有世界地图、没有选卡界面**：显示 `你的房子 - 第 5 天`，初始阳光 **100**，左侧固定 5 张卡（豌豆射手100、向日葵50、坚果50、土豆雷25、冰莴苣100），6 台割草机，右侧成排墓碑地形。
2. 战斗内 `投降` 打开的是 **`跳过关卡`（消耗30钻石）**，不是原版的暂停/失败重试流程；这是该发行版本的既有机制，后续原生端要么照做，要么明确记为差异。
3. 烘焙的 `content/levels/frontyard_5.json` 记的是 `sun=310`、4 张卡（无冰莴苣）、12 波，与上面观察到的入口状态不一致；`frontyard_1.json` 记 `sun=150`、4 卡、7 波，标题 `Your House - Chapter 1 - Day 1`。这不是“原版与复刻”的差异，而是**派生内容与真实入口状态之间的缺口**，需要按入口文档归因，不能把 curated 首关当标准答案。
4. 原生客户端目前把 `frontyard_1` 写死在战斗视图里，无法选择 `frontyard_5`，因此“同一入口的完整对照”还差导航/选卡能力；这是首份 `compared` 记录的前置条件，而不是测量口径问题。

剩余：把关卡身份从 OBB 入口文档归因；原生端补关卡选择与暂停/跳过语义；再用隔离实例跑完整样板（导航→选卡→战斗→暂停/失败→结算→保存重启）。

## 剩余差异与未关项

- 计划中 Task7 的“4 正式验收”仍是 open：干净 Win10/11 普通用户安装、升级修复/卸载保留档案、portable 迁移需要独立环境，本轮没有安装动作，也没有用已有包的一帧替代。
- `content-current.json` 的两处漂移仍是 `unattributed`：需要先有明确的数据变更与独立核验，才能把历史条目标成 `verified`；本轮不做归因。
- 批次 B 只完成了 P01 隔离与入口取证，首份 `compared` 记录尚未产生；批次 C（P06–P13）、D（P14）未开始；`mechanism0/compared0` 没有被本批次的单测数量抬高。
- 参考实例 `pvz-reference-4609`（实例1/`emulator-5556`）目前处于运行中且停在战斗画面；原实例0保持退出。下一次取证前应确认克隆体身份未变。
- 本批次没有 commit、没有 reset/clean；改动全部留在工作树中供复核。
