# data460.9数据基线切换记录

**已按用户明确指令改用APK460 / data460.9 / 外置core460.10。** 本机配置、选定归档、活跃PACKAGES流、native生成表/来源账本、artifact清单和C++编译摘要已同步。环境检查ready=true，新构建接受新内容并拒绝旧清单。旧460.1原包、输入和生成物快照保留；未修改模拟器玩家档或操作原版界面。

[公共基线清单](../evidence/active-reference.json) · [机器记录](2026-11-16-data4609-baseline-switch.json) · [切换实施记录](../superpowers/plans/2026-11-16-data4609-baseline-switch.md) · [460.9下后续计划](../superpowers/plans/2026-11-16-windows-validation-followup-4609.md)。本轮证据`build/audit/20261116T152559Z-adopt-data4609/`及本机2GB原包不随clone传递。

| 输入 | 当前选定身份 |
| --- | --- |
| APK | 26.10.1，versionCode460，SHA `0b7a281f4a61a1c5b98b8e91a6ec237ca687a0aadd16b7057b1cbb0bf5d20adf` |
| data460.9 OBB | 2,096,463,872字节，SHA `93d92e784e9d8e7ff6d006cec1245ca7305a47462efd0ab727b7bf1e3e1496be` |
| 外置core460.10 | SHA `fda2f09c404ae27e340af11de9ad8e374a47b24cc43f01a814940c8c4b4f272c`；460.9指数据版本，不是核心版本 |
| PACKAGES | 23,199,744字节，2116文档，subgroup687；SHA `c8ed1270406c557353b0817731117cf466e39a01b02d3a4736049ecd7e8feec6` |
| 解码器 | SHA `0182f7e82ef4e7f9b4e2d33964d6af15943a48f00aad2f86f3b5d93ff75fa33a`，未修改语义 |

本机稳定新OBB位于`C:/Users/xiemu/.codex/tools/pvz-shuttle/references/apk460-data4609-core46010/`，配置保存在用户目录environment.json。旧OBB在原OneDrive路径保持不动；旧配置/blob/content/native/header快照在本轮`previous/`。历史460.1录像、计时、反编译地址及对照资格不自动继承。

## 实际数据变化与发布顺序

全部2116条路径及序号一致，无增删；PACKAGES中6份payload变化：英/中文案、共享LEVELMODULES、ELEMENT7、ELEMENT8、活动日程。共享模块新增RlConfig；活动定义27→30。这是静态候选，入口/运行原义和服务资格仍待确认，不当作已实现。ELEMENT7消息变化对应现有egypt_25身份，ELEMENT8的SuppressFlagZombie对应memorytour_2身份；旧桌面ID不是原版地图位置证明。

先备份旧组并按目录核新流，十项生成器在独立staging重跑；第二解码器全部2116文档零差异、完整source1809条/900候选正例通过后，才发布6份实际变动的native表及账本，刷新inventory/header。capabilities、Boss和vases重新生成后语义相等，不因此提高玩法成熟度。新manifest配旧blob明确失败，新的固定C++二进制拒绝旧inventory。

新增`tools/obb/extract_packages.py`按PACKAGES名称定位并核OBB/流两个SHA，再原子替换输出；不再使用旧固定684偏移提取器。提取器错误SHA不改旧输出，输入/输出/metadata别名冲突也在写入前拒绝；该边界经RED→GREEN验证。旧固定路径的extract/split脚本仅保留历史用途。

## 本轮验证

| 验证 | 实测结果 |
| --- | --- |
| 参考环境 | data460.9/core460.10/完整OBB SHA均匹配，ready=true；不等于自动更新隔离已经完成 |
| 核心 / Windows桌面 | 29/29、38/38，新构建目录 |
| OBB / dev / 基础RTON | 最终110/110、34/34、6/6，无skip；首次OBB108/108另保留，提取器边界修改后重跑最终全套 |
| 独立解码 / 来源 | 2116/2116零差异；full1809条、900候选通过；混入旧blob被拒绝 |
| 开发发行物 | 新ZIP与Setup重新编译，stage2662文件；中文路径/不同cwd/无内容override一帧通过，EXE与本轮Release一致 |

Setup未执行，干净Win10/11安装/升级/卸载与真实互动未验收。parsed1809 / initializable1797 / mechanism0 / compared0不变；5 implemented/4 partial/1 data_only/105 unimplemented及sun898/546/226/139不变。

## 后续与审阅裁定

独立审阅已核公共manifest、生成表、编译摘要和发布顺序；其提取器路径覆盖Important已用3个失败断言→5项GREEN修复，并重跑最终OBB全套。保留的Minor：在同一终端加载缺pin的旧配置时可能继承先前wave环境变量；回查旧基线须新开终端并明确设置历史pins，当前460.9完整配置不受此影响。

用户已完成“选择参考组”决定，不再等待批准460.9；P01仍需隔离实例/自动更新控制、采样前后身份一致和独立声画/玩法证据。既有W11 ZIP输出、full逐ID绑定、完整激活链/未知语义及存档根因不因换基线关闭。继续按8项近期任务、81稳定工作包及12类完整剩余范围推进，当前只验收Windows。
