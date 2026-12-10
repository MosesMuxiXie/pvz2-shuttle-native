# 2026-11-15 第八轮Windows审核与验证

> 当前见[第九轮验证](2026-11-16-windows-verification-9.md)：原生ZIP/Setup及默认启动已有本轮通过证据；旧缺口按新报告逐项裁定，本文仅保留第八轮时间边界。

**按用户最新指令，本轮集中Windows10/11 x64；macOS暂缓，已从当前实施和阻塞信息移出，不计完成。** 本轮全新核心27/27、Windows桌面34/34、OBB80/80通过。内置摘要、混合类型顺序、明确入口未知态和清单重复路径有实际修复；仍缺强制内容验证、全部输入字节核验、Windows默认启动及原生发行链。项目未完成。

审计`20261115T133310Z-verification8-windows`，北京时间2026-11-15 21:33开始。HEAD仍`abcca37fde3fd06b01856779d43c65dc0885280c`、分支`feature/native-client`；对比第七轮8项已知变化、2个新源文件，106项摘要留存。当前为未提交工作树。本轮只改审核/计划/接手文档，没有修产品代码。

[机器记录](2026-11-15-windows-verification-8.json) · [当前Windows八项计划](../superpowers/plans/2026-11-15-windows-validation-followup.md) · [81包执行图](../superpowers/plans/2026-11-12-complete-replica-execution-map.md) · [Windows覆盖层](../handoff/scope-updates-2026-11-15-windows.json)。日志、临时完整内容副本、stage和probes在`build/audit/20261115T133310Z-verification8-windows/`，不随clone自动传递。

## 1. 新验证结果

| 检查 | 实测 | 范围 |
| --- | --- | --- |
| 全新核心构建/CTest | 27/27，84.01秒 | 只复用依赖源码，没有旧对象 |
| 全新Windows SDL构建/CTest | 34/34，54.73秒 | 仍是内部回归 |
| OBB/dev/RTON基础 | 80/80、12/12、6/6 | 新增2个太阳顺序测试；保留历史首次失败 |
| 真实来源 | APK/OBB/blob符合旧基线，PACKAGES流一致，1809入口/slot/payload/archive-file零差异 | 旧460.1归档；未接受设备460.9组 |
| 独立原字段 | sun4500字段、manifest4495字段零差异 | 独立PyVZ2值/类型；表/ledger/manifest再生成一致 |
| inventory | 当前1831文件/23role与树匹配 | 正例正确，不表示运行时逐文件已接线 |
| 关卡状态 | parsed1809 / initializable1797 / mechanism0 / compared0 | Boss2、vase5、rail5初始化阻塞仍在 |
| Windows无参启动 | fresh SDL EXE exit2、打印Usage | 未打开默认游戏界面 |
| Windows安装staging | cmake --install exit0，目录为空、无游戏EXE | 尚无Windows原生安装规则 |
| Windows依赖 | MSVCP140/VCRUNTIME140/140_1及UCRT等 | dumpbin实查，干净机器部署策略未验 |
| 参考设备 | ready=false、emulator-5554 not found | 本轮未启动原版/模拟器 |

固定三SHA与当前文件及生成器header逐字一致，属于真实编译锚；不再把它描述为“仅旁置文件互证”。本轮没有访问暂缓平台CI。C++2116全文/3私档为第五轮证据，Python2116全文为第六轮证据，未重复导出；解析器/碰撞/存档/波次源未变，适用CTest通过，`migration_verified=false`和存档根因open保留。

## 2. 已过子项

- 原mixed Mower/Sun目标两种顺序均ambiguous，evidence一致。仍需完整候选定位与未知类型排除证据，不把所有blocked边判错。
- 精简语义fixture（不带inventory）通过真实load函数解析入口unresolved/ambiguous与空no_dropper，均保留可加载、机制false，诊断sun-declaration。旧明确状态绕过已关闭；默认absent/自由字符串/多声明覆盖未完整处理。
- 重复level行现在C++拒绝，并核全部实际level路径集合；正式1831行正例通过。
- 保留inventory时，联合改sun/manifest并重算inventory被固定二进制拒绝；单改字段和直接矛盾等已过回归保留。

精简`sun-fixtures`只隔离加载/战斗/支持度语义，没有inventory；其中accepted修改不代表保留清单时编译锚失效。完整`artifact-fixture`另行验证保留/删除清单和实际文件漂移，W8-01/02结论来自后者。

## 3. 剩余实测缺口

### W8-01 / P1：删除inventory就跳过全部编译摘要

`catalog.cpp:601–613`核验块受fs::exists(inventory)保护。在完整私有副本联合把首落改为0.25并更新清单，保留清单时加载拒绝；仅删清单后加载exit0，Battle首落15tick、受控sun-only机制true。正式内容缺清单不能切换成可信模式；开发fixture须显式区分并不授予机制资格。

### W8-02 / P1：清单固定但实际消费文件未核

保留原inventory、sun、source_manifest全部原始字节，仅把frontyard_1关卡初始sun加1。客户端audit-levels exit0，而C++/Python清单核验均拒绝实际漂移。运行路径目前只hash清单及两份太阳文件，没有逐行核entrypoints/requirements/levels/capabilities等输入。需核全部实际消费的字节及集合后再解析，发行不要依赖离线decoder脚本。

### W8-03 / P2：C++role/path合同仍不完整

交换plants/zombies两行role，当前C++ exit0、Python exit1。重复路径/level集合修复可关闭，但全23role映射、roles统计与预期路径集合尚未共享核验。它是新清单工具缺口，正式清单当前没有这些错行。

### W8-04 / P1：Windows原生EXE没有默认GUI启动

`main.cpp:220–221`在Windows无参数时走Usage/exit2。现ISS快捷方式与安装后运行都无参数，因此只把旧dist EXE替换成原生目标仍打不开游戏。需要基于exe目录定位content/assets、既有用户数据路径、Windows无参路由，并保留CLI和smoke入口。当前检查没有启动原版，也未安装到用户程序目录。

### W8-05 / P1：Windows原生安装/便携链尚缺

本轮实际cmake --install到私有stage成功但没有文件。`tools/build_exe.ps1`仍PyInstaller/pygame/game/main.py，ISS仍取该dist；它们的产物不是当前C++目标。需原生Release staging、内容/资源/许可证和运行库部署、ZIP及ISS共用输入。现ISS还含卸载删除app/save.json的legacy策略，不应继承到新用户数据管理。

MSVC工具已安装；dumpbin不在开发脚本PATH，使用VS绝对路径后已取依赖日志，首次审计helper错误单独保留，不是产品测试失败。ISCC仅在PATH和两个常见目录未找到，需定位或安装，未穷举整台机器。没有执行旧打包脚本、安装/卸载真实程序或清用户档。

## 4. 仍未核实的原版事实与更新后的计划

原始OBB/decoder/完整激活链验证仍需实现；新header脚本只是hash当前树，不会证明输入本身正确。生成器只保留候选class，丢owner/target定位；未知scope不同alias仍因名称被排除，不能据此判安全无太阳影响。入口缺tag不能直接当absent，需要封闭状态和多声明聚合。881个带任意blocked的resolved行不全判太阳错误。

先做Task7 Windows默认启动与开发staging，随后Task3强制可信模式/所有输入、Task4波次和P01/P03/P04/P05完整样板。安装包最终还须Windows10/11干净环境的双击/中文路径/高DPI/存档重启/升级修复/卸载及portable迁移。当前本机测试不替代这些验收。

P01.1参考隔离/更新控制、天空金额50和base5/max3原义、资源/音频、完整UI/进度、九类联网调查、真实存档故障仍开放。沿81稳定包推进，其中P14.3用户暂缓不列当前Windows前置；不再要求该项CI/打包才能继续。全部当前Windows范围通过及同提交安装/便携签收后才声明完成。
