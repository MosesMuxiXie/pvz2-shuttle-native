# 2026-11-16 第十一轮Windows验证与后续计划

**7个文件更新后的内部回归全通过：核心29/29、桌面38/38、OBB105/105、dev默认28/28、基础RTON6/6。** 编码、stage目录的已测边界、显式不存在scope、full必需参数与目录字段核对已改善。新负例仍发现ZIP可指向源码、完整来源可互换关卡ID；不能报告来源证明或完整复刻完成。

本轮`20261116T145255Z-verification11-windows`，北京时间2026-11-16 22:52开始。HEAD仍abcca37，开始22项tracked修改、278项未跟踪条目。对比第十轮122项指纹有7项变动，无缺失；本轮仅新增审计辅助和更新文档，未改产品逻辑或正式生成物。

[机器记录](2026-11-16-windows-verification-11.json) · [当前实施计划](../superpowers/plans/2026-11-16-windows-validation-followup-11.md) · [全部未完成范围](../handoff/windows-remaining-2026-11-16.md) · [81工作包](../superpowers/plans/2026-11-12-complete-replica-execution-map.md)。原始日志/探针/副本/包在`build/audit/20261116T145255Z-verification11-windows/`，不随clone自动交付。

| 验证 | 本轮实际结果 | 边界 |
| --- | --- | --- |
| 独立新目录构建/CTest | 核心29/29，141.84秒；桌面38/38，121.74秒 | 复用固定依赖源缓存，未复用旧对象 |
| OBB/dev/基础RTON | 105/105，311.289秒；28/28，14.098秒；6/6 | dev使用缺省父编码，未以-X utf8替换；无skip |
| 来源full正例 | 真实旧归档/decoder/entries/ledger，1809条、900候选，errors=[]、complete=true | 使用项目解码/图算法，不是APK行为验收 |
| 来源模式/负例 | full缺OBB被拒；partial缺OBB complete=false；假archive_path和假declared均拒绝 | 不关闭ID-document与完整源边问题 |
| 包图scope | 不存在显式路径unindexed_scope；真实显式路径及短namespace resolved | 旧stem兜底子项关闭 |
| 两版PowerShell目录探针 | 7.6.9和5.1.26100.9818均拒repo/build/dist根、BuildDir相等/双向重叠、通配符和junction；独立安全stage通过 | 只运行guard；未实删负例目录 |
| 运行时内容负例 | 缺inventory、改level字节、缺plantfood均拒；fixture诊断正常 | 保留旧修复；fixture不授机制资格 |
| 临时重生成 | sun表/账本/manifest及wave表/账本5项均与正式JSON相等 | 未替换正式文件；独立PyVZ2字段核对沿用第十轮，未重跑第二解码器 |
| 新开发ZIP | 2662文件、约7.55MB；EXE与本轮Release一致，中文路径/不同cwd/无内容override无参一帧通过 | Setup沿用第十轮编译证据，本轮未编译或执行安装；无真实互动/干净系统验收 |

## 新状态：设备恢复连接，但参考组仍未签收

Craft CLI确认ADB可用。只读环境检查已读到设备APK460、data460.9、core460.10；现有原版进程PID1814，本轮没有启动或操作原版。设备OBB为2,096,463,872字节、SHA93d92e78…，与历史已观察460.9组一致；本地460.1旧OBB仍为2,095,579,136字节、SHAb0173af5…，本轮APK/OBB文件摘要重核与配置一致。

因此环境ready=false的当前原因是**设备参考组与配置不匹配**，不是设备离线。未改配置接受新SHA、未回滚/清除玩家档。P01.1隔离与更新控制仍须完成：选择并冻结同版参考组合后再采样，不能混用460.9画面与460.1数据作对照。

## 实测仍开放的四项

**W11-01/P1：ZIP输出边界。** 从脚本AST/原文仅提取ZIP验证语句，排除New/Remove/Compress后，在两版PowerShell均接受`native/src/battle.cpp`、仓库外普通文件、stage/build目录本身及junction下的输出。脚本后段会对已存在ZIP目标执行Remove-Item；本轮没有执行这些危险目标的删除。当前ZIP检查还在构建和stage操作之后，需在任何副作用前统一验证输出路径。

**W11-02/P2：full仍允许关卡身份互换。** 在真实1809条manifest中仅互换beach_1/beach_10的id，并同步交换ledger的id；原始OBB、blob、decoder及entrypoints不动，full仍errors=[]、complete=true。entries目前只取ID集合，重建起点仍来自manifest.document。须核每个ID对应的已审核入口定位。此负例针对离线来源证明，不宣称固定C++客户端接受改过的manifest。

**W11-03/P2：完整激活路径与未知边。** 实际PackageGraph对“Level直接连Dropper”和“Level经Wrapper再连Dropper”产出不同源边；sun必要边投影及activation摘要却相同，owner/pointer/targets和中间resolved边被丢弃。另一个已知Dropper加不同alias未知Modules仍resolved。新增declared与重建投影相等检查有效，但不能证明完整路径，也不能仅凭alias排除未知太阳声明。

**W11-04/P2：错误输入诊断。** full传一个不存在的OBB路径会FileNotFoundError，未返回结构化complete=false报告。缺参数的早退已修；路径不存在、不可读、格式错等输入仍需稳定的错误合同。

## 进度与计划调整

parsed1809/initializable1797/mechanism0/compared0不变；115标签仍5 implemented/4 partial/1 data_only/105 unimplemented。sun四态898/546/226/139、inventory1832文件/24角色分类不变。内部通过不换算成复刻百分比。

先修Task7的ZIP输出预检，再Task3逐ID定位与完整源边/异常合同；Task4保留已过显式scope回归、继续原值/波次和未知语义。设备已连接，P01隔离/同版参考取证可推进，所选P03切片闭合后做P04/P05第一份整关样板。随后按P06–P13推广全部机制/角色/模式/Boss、声画资源、长期进度、24流程与9类联网，最终P14同提交Windows安装/便携验收。真实存档故障根因仍open。

保留Task1–8和81个稳定ID、12类剩余范围；用户暂缓项不进入Windows阻塞。新计划不重新实施已通过的编码、stage已测边界、full基本入口和显式scope修复。

完整工作树`git diff --check`仍报CHANGELOG末尾多余空行（详见机器记录）；本轮未改该文件，已修改tracked文档范围检查通过。来源与交接一致性检查不等于上述产品缺口通过。
