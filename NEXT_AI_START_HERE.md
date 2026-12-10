# PvZ SHUTTLE 原生复刻：其他 AI 从这里接手

更新2026-11-17第十六轮：10项既有输入变化，145主指纹/123采集指纹；OBB158/158、dev49/49、核心定向8/8、桌面定向3/3通过，仅重编译启动测试。旧单层/空ID/点名摘要等已修，嵌套/schema/报告快照/回滚历史仍部分开放。egypt5→egypt_6表名证据新增，5556本轮离线；原版通过0。

## 1. 用户已经决定的事情

- 以原版 APK 26.10.1 / versionCode 460 为参照，完整重建原生 C++ 客户端；C++20、SDL3、CMake 已批准。最终发行入口统一切换原生客户端。
- 当前Windows 10/11 x64，提供原生安装程序和便携ZIP。
- **用户2026-11-15明确暂缓macOS，P14.3保留deferred，不参与当前执行、阻塞或Windows退出条件。**
- 联网功能也在范围内，逐项查明实际服务与桌面接入条件。仅对**经核实不可接入**的服务在发行说明中标注；不能把未调查、Google SDK 报错或模拟器联网问题当作停服。
- 开发辅助可用 Python、ADB、雷电、Craft Anything、Ghidra、ProcDump/CDB；发行运行时的逻辑不能依赖 Python、Android 或模拟器。
- 用户选择当前会话直接实施，已授权接管当前工作区，不需要每批重新询问“是否继续”。这不等于可以清空档案、公开私人证据或改写真实账号数据。

## 2. 阅读顺序与权威来源

1. [再审核后的八项剩余任务](docs/superpowers/plans/2026-11-17-windows-validation-followup-16.md)，再读[81工作包完整执行图](docs/superpowers/plans/2026-11-12-complete-replica-execution-map.md)。新计划是现有范围的前置修复，不是改换引擎。
2. 先读[第十六轮验证](docs/audits/2026-11-17-windows-verification-16.md)及[机器记录](docs/audits/2026-11-17-windows-verification-16.json)，再读[第十五轮验证](docs/audits/2026-11-17-windows-verification-15.md)及[机器记录](docs/audits/2026-11-17-windows-verification-15.json)，再读[第十四轮验证](docs/audits/2026-11-17-windows-verification-14.md)及[机器记录](docs/audits/2026-11-17-windows-verification-14.json)，再读[第十三轮复核](docs/audits/2026-11-17-windows-verification-13.md)及[机器记录](docs/audits/2026-11-17-windows-verification-13.json)，再读[第十二轮验证](docs/audits/2026-11-17-windows-verification-12.md)和[机器记录](docs/audits/2026-11-17-windows-verification-12.json)，再读[data460.9切换报告](docs/audits/2026-11-16-data4609-baseline-switch.md)及[活跃参考清单](docs/evidence/active-reference.json)，再读[第十一轮历史验证报告](docs/audits/2026-11-16-windows-verification-11.md)及其[机器记录](docs/audits/2026-11-16-windows-verification-11.json)：新构建、最小复现、哪些问题仍开放。并读[完整剩余清单](docs/handoff/windows-remaining-2026-11-16.md)。旧fidelity-status保留历史。
3. [参考版本、环境、命令和本地证据位置](docs/handoff/reference-and-environment.md)。
4. [完整范围快照](docs/handoff/scope-backlog.json)与[晚间覆盖层](docs/handoff/scope-updates-2026-11-12-late.json)、[第一轮覆盖层](docs/handoff/scope-updates-2026-11-13.json)、[第二轮覆盖层](docs/handoff/scope-updates-2026-11-13-2.json)、[第三轮覆盖层](docs/handoff/scope-updates-2026-11-13-3.json)、[第四轮覆盖层](docs/handoff/scope-updates-2026-11-13-4.json)、[第五轮覆盖层](docs/handoff/scope-updates-2026-11-13-5.json)、[第六轮覆盖层](docs/handoff/scope-updates-2026-11-13-6.json)、[第七轮覆盖层](docs/handoff/scope-updates-2026-11-13-7.json)、[第八轮覆盖层](docs/handoff/scope-updates-2026-11-15-windows.json)、[第九轮覆盖层](docs/handoff/scope-updates-2026-11-16-windows.json)、[第十轮覆盖层](docs/handoff/scope-updates-2026-11-16-windows-10.json)、[第十一轮覆盖层](docs/handoff/scope-updates-2026-11-16-windows-11.json)、[data460.9覆盖层](docs/handoff/scope-updates-2026-11-16-data4609.json)、[第十二轮覆盖层](docs/handoff/scope-updates-2026-11-17-windows-12.json)、[第十三轮复核层](docs/handoff/scope-updates-2026-11-17-windows-13.json)、[第十四轮验证层](docs/handoff/scope-updates-2026-11-17-windows-14.json)、[第十五轮层](docs/handoff/scope-updates-2026-11-17-windows-15.json)、[第十六轮层](docs/handoff/scope-updates-2026-11-17-windows-16.json)（依次叠加，同时应用platform_scope）：115类需求标签、1809关、1743个原始角色身份、旧注册表、26世界、产品界面及联网服务。保留原快照，按稳定ID应用覆盖层，不把旧摘要当当前源码。
5. [已批准设计](docs/superpowers/specs/2026-11-10-native-client-design.md)：目标和平台约束仍有效；其中早期环境/计数若与最新实测冲突，以新的核验记录为准。
6. 正在处理哪个子项目，再读它的详细计划和 ledger。历史文件用于追溯，不覆盖新的实测结论。

冲突顺序：用户后续明确指令 → 已批准范围及其明确修订 → 当前执行图/新核验事实 → 对应子项目合同 → 历史计划。发现冲突先记录具体裁定，不靠默默改数解决。

完整执行图共81个工作包；范围JSON约3MB，应按ID/类型筛选读取，不要一次塞进AI上下文。筛选与维护说明见[清单使用手册](docs/handoff/README.md)；115类模块的可读表见[模块索引](docs/handoff/module-index.md)。

## 3. 当前真实基线

| 项目 | 2026-11-17 Windows已核验状态 |
| --- | --- |
| 工作目录 | `C:/Users/xiemu/.codex/worktrees/pvz-shuttle-native/pvz2-shuttle-pc` |
| Git | `feature/native-client`，HEAD `abcca37fde3fd06b01856779d43c65dc0885280c` |
| 工作区 | 10项既有输入变化，新增6份材料；145主指纹/123采集指纹；本轮不改产品；HEAD不含大量未提交实现 |
| 最近回归 | 本轮OBB158/158、dev49/49、核心定向8/8、桌面定向3/3、RTON6/6；只重编译start_contract_test。全量30/39和ZIP/Setup编译保留第十五轮，旧包新帧过 |
| 独立解码 | 新460.9流全部2116文档由第二解码器独立核对零差异；旧2116/私人档证据保留原组，不自动继承；full来源1809/900正例过 |
| 关卡成熟度 | parsed1809 / initializable1797 / mechanism0 / compared0；Boss2/罐子5/轨道5初始化阻塞 |
| 新增静态基础 | sun860/546/236/167、inventory1832/24role及编译锚未变；旧单层/空ID/报告真实SHA已修，嵌套wrapper/schema/报告冻结材料/回滚历史仍open |
| 来源图 | 2070条未解析可达引用边；不是缺2070个文件 |
| 原始角色 | 共享PlantType319、共享ZombieType1127、局部ZombieType297；1743是身份记录数，不是可选角色数 |
| 桌面旧注册表 | 147植物、55僵尸；精确名字候选44/147、20/55，不代表行为相同 |
| Android字段 | 85次注册，83键唯一静态关联；pbi/pli共用原对象偏移0x370，仍歧义 |
| 动态档样本 | “你的房子－第5天”教程拾币前后只有c变化；仍不是完整语义迁移证明 |
| 参考组合 | 5556当前未连接、ready=false；本地归档OBB完整SHA匹配460.9。历史日志证明加载egypt5表，唯一映射egypt_6/doc617；实际payload/core覆盖与YourHouse5身份未证 |
| Windows交付 | 本轮无新产品编译/打包，重核第十五轮EXE/ZIP/Setup摘要和旧包无参dummy新帧；未实际安装/互动/升级卸载 |

不把“能开局”“测试通过”“字段解析成功”改写成“完美复刻已完成”。

## 4. 接手的前30分钟

1. 确认这是同一个工作区；保存当前 `git status --short` 和差异清单。**不执行 reset/clean，不整批stage所有未跟踪文件。**其中有原始游戏二进制和取证材料，公开提交前按文件审阅。
2. 同机接手保留当前目录；仅重新clone GitHub会丢失当前未跟踪实现、忽略的build证据、私人测试档和Ghidra工程。跨机需要按环境文档补齐，不假设Git已包含它们。
3. 进入开发环境，验证工具、原包和已有审计来源摘要；用户已经完成出生年月输入，**不要再清数据或让用户重填**。
4. 运行下面命令。基线失败要保留首次结果，再判断；不要反复重跑到绿后删掉最初失败。
5. 读取本轮审核及剩余修复计划，再按下节写负例、修真实路径。部分修复已通过，不重新实施；审计probes在build/audit/20261116T145255Z-verification11-windows，不能把probe本身当产品修复。

```powershell
. ./tools/dev/Enter-DevEnvironment.ps1 -ConfigPath 'C:/Users/xiemu/.codex/tools/pvz-shuttle/environment-reference.json'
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

1. 已有按ID通道、新启动负fixture和差异记录纠错不重做。Task3修嵌套wrapper/schema/必需报告输入与冻结快照/A-B-A及坏历史；同时恢复5556，优先验证egypt_6选卡数量/按钮条件，利用现有通道完成P04/P05。
2. 首个完整样板只需P03的**所选入口/演员/模块切片**闭合；其余2070边/1743身份仍需全量处理，但不能误解为第一关样板的全量前置。P04资源和P01取证方法可滚动推进。
3. P10.3语义映射仍开放：重复普通金币/读写路径、世界/等级/模式/奖励及pbi/pli。3份格式通过与单次c候选不是迁移资格，保持`migration_verified=false`。

460.9参考组和隔离克隆已核验；先补更新控制、实际入口绑定与连续/音频样本，同时可做资源和C++逻辑。等待账号时可做HTTP适配与离线失败流程。不能因为一个依赖暂缺就重做所有已通过的基础。

## 6. 接手时不要再犯的错误

- 不重新选引擎，不重新写一份只有方向、没有代码和验收入口的路线图。
- CurrentLevel/`.`只解析当前文档；不恢复全局别名兜底；不把ZOMBIEPROPERTIES当LevelModules。
- Railcart原始空列表保留为空；8个布局不截断、不钳位；矿车自动扫排原型不是原版载体行为。
- 不套用旧核心地址；不把Ghidra退出0当分析完成；PAM标签顺序不等于玩法finish回调。
- 不把旧Python行为、占位图、通用Boss模板、合成波次当原版标准答案。
- 不把Android录屏当带音频或精确tick的样本；不把采集脚本complete当游戏场景验收通过。
- 不把内部测试和同一实现自比当原版对照；没有证据的差异继续开放。

## 7. 可直接交给下一位AI的任务说明

> 接管Windows原生C++复刻，APK460/data460.9/core460.10。先读第十六轮报告/计划：145主指纹/123采集指纹；本轮158/49及核心定向8/桌面定向3通过，只重编译启动测试；30/39与包编译保留第十五轮。单层wrapper、空ID、报告点名SHA、previous不变及启动负fixture已过，不重做；嵌套wrapper、真实manifest schema、必需报告集合/历史冻结输入、A-B-A/坏行仍需修。对照记录已纠正3/3/3、尝试1/通过0；日志egypt5.rton唯一对应egypt_6/doc617，表名归属有证，payload/覆盖链仍待证，YourHouse5仍未绑定。5556当前离线，先恢复并核身份/备份，再测5张已选但有空卡槽是否未满足开战条件，不盲点按钮或付费解锁。已有通道推进同入口完整声画/流程样板；mechanism0/compared0。81工作包、18覆盖层、8任务、12类未完和Windows最终验收保留。
