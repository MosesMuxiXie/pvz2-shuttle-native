# PvZ SHUTTLE 原生复刻：其他 AI 从这里接手

更新：2026-11-13第七轮验证。**核心27/27、桌面34/34、OBB78/78通过；直接矛盾/同类歧义/单改字段拒绝有效。下一批入口四态、全部歧义目标、inventory唯一覆盖及构建可信锚；当前机制/原版对照仍0。** 未启动参考程序，设备未连接，分组继续隔离。

## 1. 用户已经决定的事情

- 以原版 APK 26.10.1 / versionCode 460 为参照，完整重建原生 C++ 客户端；C++20、SDL3、CMake 已批准。最终发行入口统一切换原生客户端。
- Windows 10/11 x64，提供安装程序和便携包；macOS 11+、Intel/Apple Silicon，提供 Universal 2 DMG。
- **macOS 用 GitHub Actions 构建和检查架构、部署目标、依赖、镜像及包内容，不要求启动测试。**不要再要求用户提供 Mac 实机来完成已豁免的项目。
- 联网功能也在范围内，逐项查明实际服务与桌面接入条件。仅对**经核实不可接入**的服务在发行说明中标注；不能把未调查、Google SDK 报错或模拟器联网问题当作停服。
- 开发辅助可用 Python、ADB、雷电、Craft Anything、Ghidra、ProcDump/CDB；发行运行时的逻辑不能依赖 Python、Android 或模拟器。
- 用户选择当前会话直接实施，已授权接管当前工作区，不需要每批重新询问“是否继续”。这不等于可以清空档案、公开私人证据或改写真实账号数据。

## 2. 阅读顺序与权威来源

1. [再审核后的八项剩余任务](docs/superpowers/plans/2026-11-13-validation-followup.md)，再读[81工作包完整执行图](docs/superpowers/plans/2026-11-12-complete-replica-execution-map.md)。新计划是现有范围的前置修复，不是改换引擎。
2. [第七轮验证报告](docs/audits/2026-11-13-native-verification-7.md)及其[机器记录](docs/audits/2026-11-13-native-verification-7.json)：新构建、最小复现、哪些问题仍开放。旧fidelity-status保留历史。
3. [参考版本、环境、命令和本地证据位置](docs/handoff/reference-and-environment.md)。
4. [完整范围快照](docs/handoff/scope-backlog.json)与[晚间覆盖层](docs/handoff/scope-updates-2026-11-12-late.json)、[第一轮覆盖层](docs/handoff/scope-updates-2026-11-13.json)、[第二轮覆盖层](docs/handoff/scope-updates-2026-11-13-2.json)、[第三轮覆盖层](docs/handoff/scope-updates-2026-11-13-3.json)、[第四轮覆盖层](docs/handoff/scope-updates-2026-11-13-4.json)、[第五轮覆盖层](docs/handoff/scope-updates-2026-11-13-5.json)、[第六轮覆盖层](docs/handoff/scope-updates-2026-11-13-6.json)、[第七轮覆盖层](docs/handoff/scope-updates-2026-11-13-7.json)（依次叠加）：115类需求标签、1809关、1743个原始角色身份、旧注册表、26世界、产品界面及联网服务。保留原快照，按稳定ID应用覆盖层，不把旧摘要当当前源码。
5. [已批准设计](docs/superpowers/specs/2026-11-10-native-client-design.md)：目标和平台约束仍有效；其中早期环境/计数若与最新实测冲突，以新的核验记录为准。
6. 正在处理哪个子项目，再读它的详细计划和 ledger。历史文件用于追溯，不覆盖新的实测结论。

冲突顺序：用户后续明确指令 → 已批准范围及其明确修订 → 当前执行图/新核验事实 → 对应子项目合同 → 历史计划。发现冲突先记录具体裁定，不靠默默改数解决。

完整执行图共81个工作包；范围JSON约3MB，应按ID/类型筛选读取，不要一次塞进AI上下文。筛选与维护说明见[清单使用手册](docs/handoff/README.md)；115类模块的可读表见[模块索引](docs/handoff/module-index.md)。

## 3. 当前真实基线

| 项目 | 2026-11-13 已核验状态 |
| --- | --- |
| 工作目录 | `C:/Users/xiemu/.codex/worktrees/pvz-shuttle-native/pvz2-shuttle-pc` |
| Git | `feature/native-client`，HEAD `abcca37fde3fd06b01856779d43c65dc0885280c` |
| 工作区 | 本轮开始21项已跟踪修改；完整未跟踪数见本轮JSON；大量实现尚未提交，保留现场，不按旧数量推断范围 |
| 最近回归 | 核心27/27、桌面34/34、OBB78/78、dev12/12、基础6/6；新增artifact CTest及8个离线测试。全绿不关闭本轮联合清单/混合类别/入口未知/覆盖反例 |
| 独立解码 | 本轮独立核4500个sun字段、4495个manifest字段；C++2116/3私档为第五轮、Python2116全文为第六轮证据，解析器/输入未变，本轮适用CTest通过 |
| 关卡成熟度 | parsed1809 / initializable1797 / mechanism0 / compared0；Boss2/罐子5/轨道5初始化阻塞 |
| 新增静态基础 | sun状态898/764/128/19不变；新增source_manifest899项、inventory1831文件/23角色，当前源值与树匹配。inventory只在测试使用，无构建内置锚；联合改值仍15tick且机制true |
| 来源图 | 2070条未解析可达引用边；不是缺2070个文件 |
| 原始角色 | 共享PlantType319、共享ZombieType1127、局部ZombieType297；1743是身份记录数，不是可选角色数 |
| 桌面旧注册表 | 147植物、55僵尸；精确名字候选44/147、20/55，不代表行为相同 |
| Android字段 | 85次注册，83键唯一静态关联；pbi/pli共用原对象偏移0x370，仍歧义 |
| 动态档样本 | “你的房子－第5天”教程拾币前后只有c变化；仍不是完整语义迁移证明 |
| 参考组合 | 本地归档APK460/数据460.1/核心460.10；最后观察设备组数据460.9，新OBB已私有归档且第五轮SHA核验保留。本轮emulator-5554未连接、ready=false，未启动；先P01.1隔离/更新控制再采样，不接受为新基线或回滚档案 |
| 安装包 | 本轮gh只读重查的最新macOS成功运行仍对应旧HEAD，不含未提交改动；Mac已配置编译全部默认目标及元数据，仍缺含修复提交的实跑；不启动 |

不把“能开局”“测试通过”“字段解析成功”改写成“完美复刻已完成”。

## 4. 接手的前30分钟

1. 确认这是同一个工作区；保存当前 `git status --short` 和差异清单。**不执行 reset/clean，不整批stage所有未跟踪文件。**其中有原始游戏二进制和取证材料，公开提交前按文件审阅。
2. 同机接手保留当前目录；仅重新clone GitHub会丢失当前未跟踪实现、忽略的build证据、私人测试档和Ghidra工程。跨机需要按环境文档补齐，不假设Git已包含它们。
3. 进入开发环境，验证工具、原包和已有审计来源摘要；用户已经完成出生年月输入，**不要再清数据或让用户重填**。
4. 运行下面命令。基线失败要保留首次结果，再判断；不要反复重跑到绿后删掉最初失败。
5. 读取本轮审核及剩余修复计划，再按下节写负例、修真实路径。部分修复已通过，不重新实施；审计probes仍在build/audit/20261113T121845Z-verification7，不能把probe本身当产品修复。

```powershell
. ./tools/dev/Enter-DevEnvironment.ps1
python tools/dev/check_environment.py --verify-obb
cmake -S native -B build/native -DPVZ_ENABLE_DESKTOP=OFF
cmake --build build/native --config Release --parallel 4
ctest --test-dir build/native -C Release --output-on-failure
cmake -S native -B build/desktop -DPVZ_ENABLE_DESKTOP=ON
cmake --build build/desktop --config Release --parallel 4
ctest --test-dir build/desktop -C Release --output-on-failure
python -m unittest discover -s tools/obb -p 'test_*.py'
python -m unittest discover -s tools/dev -p 'test_*.py'
python tools/obb/test_rton_decode.py
./build/native/Release/PvZ2SHUTTLE.exe --audit-levels ./content
```

日志输出到本次新建的 `build/` 子目录。不要在同一build目录重叠构建；两个构建目录的独立只读测试可并行。

## 5. 下一批优先任务

1. 保留Task1–8和已过回归；Task3直接矛盾、同类歧义、单改字段拒绝已过。下一批入口四态→全部歧义目标/顺序不变性→inventory唯一覆盖与可信构建锚，随后Task4共用原始来源/typed值/pointer。联合改sun+manifest并重算inventory可两种清单检查全过、首落15且机制true；入口unresolved/ambiguous仍可被当无声明。正常120tick不重做，计时/金额/完整原版证据、P01隔离、Mac同提交CI和存档根因继续开放。
2. 首个完整样板只需P03的**所选入口/演员/模块切片**闭合；其余2070边/1743身份仍需全量处理，但不能误解为第一关样板的全量前置。P04资源和P01取证方法可滚动推进。
3. P10.3语义映射仍开放：重复普通金币/读写路径、世界/等级/模式/奖励及pbi/pli。3份格式通过与单次c候选不是迁移资格，保持`migration_verified=false`。

等待设备时可做作用域、资源和C++逻辑工作；等待账号时可做HTTP适配与离线失败流程。不能因为一个依赖暂缺就重做所有已通过的基础。

## 6. 接手时不要再犯的错误

- 不重新选引擎，不重新写一份只有方向、没有代码和验收入口的路线图。
- CurrentLevel/`.`只解析当前文档；不恢复全局别名兜底；不把ZOMBIEPROPERTIES当LevelModules。
- Railcart原始空列表保留为空；8个布局不截断、不钳位；矿车自动扫排原型不是原版载体行为。
- 不套用旧核心地址；不把Ghidra退出0当分析完成；PAM标签顺序不等于玩法finish回调。
- 不把旧Python行为、占位图、通用Boss模板、合成波次当原版标准答案。
- 不把Android录屏当带音频或精确tick的样本；不把采集脚本complete当游戏场景验收通过。
- 不把内部测试和同一实现自比当原版对照；没有证据的差异继续开放。

## 7. 可直接交给下一位AI的任务说明

> 接管当前PvZ SHUTTLE原生C++重建。读第七轮审核、现行八项计划和依次应用到第七轮的覆盖层，不重置未提交树。核心27/27、桌面34/34、OBB78/78、dev12/12、基础6/6；保留直接矛盾/同类歧义/单改字段及Task1/2/5/6有效修复。下一批入口四态、全部歧义目标/顺序不变性、inventory唯一覆盖与可信构建锚，再共用到波次。当前1831文件清单只作测试；sun+manifest联合改值再刷新清单仍能首落15且机制true，入口未知也能误证无声明。正式4500/4495字段当前正确不代表门槛闭合。参考未连接，先隔离/控更新再同版采样；Mac Actions Universal2 DMG不启动且同提交CI待证，真实存档根因open。沿81稳定包推进完整样板、全量内容与最终发行。
