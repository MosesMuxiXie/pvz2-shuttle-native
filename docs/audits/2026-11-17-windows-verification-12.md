# 2026-11-17 第十二轮Windows/data460.9验证

**核心29/29、桌面38/38、OBB115/115、开发工具46/46通过；基础RTON6/6。** 新ZIP预检、逐关卡入口比对和激活路径记录已实测改善。仍有链接目录下缺失父目录绕过ZIP检查、多文件协调修改绕过full来源锚等缺口，不能报告全部来源/发行验收完成。

本轮`20261117T005943Z-verification12-data4609-windows`，北京时间2026-11-17 08:59开始。对比460.9切换记录，129项旧指纹有9项变动，新增ZIP测试后共跟踪130项输入；HEAD仍abcca37，未提交树保留。本轮只写审计辅助和文档，未修产品代码、未重签正式生成物。

[机器记录](2026-11-17-windows-verification-12.json) · [新计划](../superpowers/plans/2026-11-17-windows-validation-followup-12.md) · [全部剩余范围](../handoff/windows-remaining-2026-11-16.md) · [81工作包](../superpowers/plans/2026-11-12-complete-replica-execution-map.md)。日志/隔离副本/包在`build/audit/20261117T005943Z-verification12-data4609-windows/`，不随clone传递。

| 验证 | 实际结果 | 边界 |
| --- | --- | --- |
| 独立新目录构建/CTest | 核心29/29（217.78秒）、桌面38/38（214.09秒） | 仅复用固定依赖源码缓存，无旧对象 |
| OBB/dev/RTON | 115/115、46/46、6/6 | 缺省环境，无skip；完整日志保留 |
| 完整来源正例 | 原始460.9 OBB/blob/decoder/entries/ledger，1809条、900候选，errors=[] | 共享图算法不等于原版玩法对照 |
| ID负例 | 原入口表不动，manifest+ledger互换ID被拒；连入口表一起换则complete=true | 关闭旧双文件子项，可信入口字节锚仍开放 |
| 激活链负例 | direct与wrapped现在摘要不同，owner/pointer/target及中间路径被保留 | 未知其他alias仍resolved，不能算类型排除已证明 |
| 临时重生成 | sun表、账本、manifest三项与正式JSON相等 | 未替换正式文件；2116第二解码器结果沿用基线切换，原始输入/decoder未变 |
| 打包 | 本轮重新编译ZIP/Setup，中文路径、不同cwd、无内容override一帧通过 | 未安装、未作真实互动/干净Win10/11验收 |

当前参考仍为APK460/data460.9/core460.10；环境ready=true，具体身份/错误见机器记录。未启动或操作原版、未改配置或玩家档。parsed1809/initializable1797/mechanism0/compared0不变；sun898/546/226/139及115标签5 implemented/4 partial/1 data_only/105 unimplemented不变。

## 本轮裁定

**W12-01/P1，ZIP边界只部分关闭。** pwsh7.6.9与Windows PowerShell5.1均拒源码、旧battle.cpp目标和已存在链接父目录；但`junction/absent/portable.zip`的parent不存在，`if(Test-Path parent)`跳过Assert-NoReparse，仍允许。Zip为StageDir/BuildDir祖先且名称以.zip结尾时也允许。探针只提取并执行验证函数，未执行删除或打包到这些目标；合法新父目录正例保留。

**W12-02/P2，入口表仍未核可信字节。** 真实1809输入中仅交换beach_1/beach_10的manifest和ledger ID现在拒绝14项；同步交换临时entrypoints的ID后，原OBB/blob不动，full仍errors=[]、complete=true。代码虽称entries被inventory pin住，verify没有核它的可信摘要。此为离线签收缺口，不证明固定C++二进制接受改过的inventory。

**W12-03/P2，未知语义未关。** 现有Dropper加`Other@NoSuchNamespace`仍resolved；没有原始类型或可达性排除证据，不能仅因alias不同视为与太阳无关。新的路径记录是有效修复，不关闭这个独立问题。

**W12-04/P2，输入诊断未关。** full给不存在OBB仍抛FileNotFoundError；缺参数full已拒、partial complete=false不变，剩余I/O/格式错误应返回结构化失败。

**W12-05/P2，原始基线与派生内容版本须分开。** `active-reference.json.content`记录选定时的inventory/source_manifest SHA，已不等于本次正式文件；原始OBB/blob/decoder与460.9身份没有变化。机器记录分别保存选择时和当前值；本轮不静默覆盖历史证据或重新授信，应补当前派生版本指针和元数据自检。

## 新次序与完成边界

先修ZIP所有既存前缀及双向重叠，再收口可信entry摘要与当前内容版本记录，补未知语义/输入错误合同。已通过的入口双文件比较和激活路径保留只留回归，不重新实现。P01隔离/更新控制与P04资源可独立推进，所选P03切片闭合后尽快完成P05第一份完整导航→选卡→战斗→结算→保存重启原版样板，不等待全1743身份/2070引用边。

之后按P06–P13扩展机制、角色、模式/Boss、声画、长期进度、24流程、9类联网和全量独立回放，最终P14 Windows同提交真实安装/升级/卸载签收。Task1–8、81稳定ID和12类未完范围保留；当前只处理Windows。

全树`git diff --check`仍报CHANGELOG末尾空行，本轮未改该文件；已修改tracked文档范围检查通过。输入与文档一致性检查不代表以上产品缺口通过。
