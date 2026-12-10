# 2026-11-16 第九轮Windows验证与未完成范围

> 当前见[第十轮验证](2026-11-16-windows-verification-10.md)：路径/缺表/回放旁路已修，dev默认新增2项错误，守卫和完整来源边界见新报告。本文保留历史。

**Windows开发发行链已有实质进展：全新核心29/29、桌面38/38、OBB94/94通过，原生ZIP和Setup均编译成功，打包无参headless帧通过。完整高精度复刻仍未签收第一关原版对照。** 此次只验证、审阅和更新文档，没有修产品代码；范围继续Windows10/11 x64。

审计`20261116T011309Z-verification9-windows`，北京时间2026-11-16 09:13开始。HEAD仍abcca37、分支feature/native-client、未提交树。17项已知来源变更、15项新纳入指纹（其中VERSION/旧ISS/build_exe仅扩大覆盖），121项摘要保存。

[机器记录](2026-11-16-windows-verification-9.json) · [当前实施计划](../superpowers/plans/2026-11-16-windows-validation-followup.md) · **[全部未完成范围与后续顺序](../handoff/windows-remaining-2026-11-16.md)** · [稳定81包](../superpowers/plans/2026-11-12-complete-replica-execution-map.md)。全部原始日志/私有副本/包在`build/audit/20261116T011309Z-verification9-windows/`，不随clone自动传递。

## 本轮结果

| 核验 | 新结果 | 限制 |
| --- | --- | --- |
| 全新核心/Windows桌面 | 29/29（202.15秒）、38/38（230.77秒） | 测试全绿不等于所有CLI/原版验收全绿 |
| OBB/dev/RTON基础 | 94/94、18/18、6/6 | 新含来源验证和安装脚本合同测试 |
| 关卡 | parsed1809 / initializable1797 / mechanism0 / compared0 | Boss2/vase5/rail5初始化阻塞仍在 |
| 模块合同 | implemented5 /partial4 /data_only1 /unimplemented105，共115 | 内部implemented不作原版完成 |
| 原始字段与数据 | sun4500、schema2 manifest4500字段独立源匹配；1809源记录一致 | 当前正确值不证明错误输入都会拒绝 |
| 波次再生成 | 与正式表相同；引用29765 resolved/40歧义/12缺失 | 8229动作未处理；781别名仅认识19，仍data_only |
| 原生开发ZIP/Setup | 约7.59MB /6.29MB，均实际生成并记SHA | Setup未执行，不是完整发行验收 |
| 打包默认入口 | 中文路径、无PVZ_CONTENT_ROOT、无参数、非包/工程cwd，exit0且生成帧 | dummy一帧smoke，不是互动游玩 |
| 参考设备 | ready=false，未连接 | 没有启动原版或修改档案 |

包路径/精确字节/SHA见机器记录windows_packages与`windows-package-results.json`。stage2662文件、EXE与Release一致，含VC运行库与许可证。ISCC已找到且用于实际编译，不再列为缺工具。构建脚本只传经验证位于本轮audit目录的绝对输出路径；没有安装/卸载玩家程序。

## 已验证的修复与仍失败的入口

已修：reviewed缺inventory拒绝；改已列level字节拒绝；fixture显式选择且不授予mechanism；固定role/path映射与交换拒绝；Windows安装staging和无参路由已实现；波次真实数组pointer及malformed JSON原值保留已改。

仍失败，首次结果均保留：

1. **W9-01/P1：相对路径回归。** `--audit-levels content`exit1，报cannot relate the file to the content root；`./content`和绝对路径exit0。catalog.cpp对root.parent_path()的空路径求absolute。最初collect-evidence因此失败；后来绝对路径只用于收集统计，没有覆盖失败。
2. **W9-02/P1：缺optional文件绕过。** 保留完整inventory只删native/plantfood.json，reviewed仍加载exit0；分支先exists判断，没进入bytesOf。应核完整必需集合。
3. **W9-03/P2：来源验证仍主要比较声明。** 本轮在完整真实输入执行：单改激活SHA被拒；同步改manifest/ledger并造document999999的假链、改不存在archive_path均无错误；0改False且kind仍number也无错误；两边同时漏同一level得到1808项仍通过。独立复审还确认自报长度可截为1重算摘要、原始四态未重建。它已有候选字段/类型正例核验，尚未完成真实目录/边界/全ID/激活链证明。
4. **W9-04/P1源码发现：打包脚本StageDir删除无边界。** 本轮没有执行危险目标反例；应在任何递归删除前限制目标/重叠路径。只为复现而删除真实root或源目录不可接受。
5. **W9-05/P2源码发现：replay测试关卡仍走未review的重载。** 正式Catalog字节核验不等于所有CLI输入都已纳入；capabilities也仍核后按路径重读。原版回放验收须明确真实入口与fixture界限。

入口默认absent/自由状态/逐声明覆盖、未知alias排除证据和源边定位仍未完成，不接受旧计划把这些勾成已做。波次真实归档路径/边界核验、完整未解析后续边与激活摘要也待补。

## 距完整复刻还差什么

八项前置计划不是全部剩余项目。[剩余矩阵](../handoff/windows-remaining-2026-11-16.md)按P00–P14逐类列明：接手与可重建提交、核心确定性与实体边界、参考隔离与测量、原始数据/激活链、原版纹理/PAM/事件/字体/音频、第一份整关同版样板、全部机制/1743身份/模式/Boss、长期进度与Android迁移/真实存档故障、24产品流程、九类联网、1809关及新增内容的独立回放/组合/性能，以及干净Windows安装升级卸载和同提交交付。

当前1797仅是初始化覆盖，不能用1797/1809推算整体完成率。3档格式与83键静态关联不等于业务迁移，migration_verified仍false。源码/内容/发布物仍未形成正式同提交签收；现有Setup/ZIP只能标开发产物。

下一批先修路径和缺文件，再补严格来源/波次；脚本边界与实际安装测试独立推进。参考先隔离/控制更新，闭合所选入口/演员/资源/模块切片，完成P04/P05第一份原版整关样板，再逐族推广到P06–P13，最后正式Windows发行。其他平台继续用户暂缓状态。
