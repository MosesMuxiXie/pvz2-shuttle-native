# PlayerInfo 字段证据与受控保存采样

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans。当前会话直接继续，不重复请求执行许可。

**Goal:** 将原版字段注册与真实备份结构绑定，并用正常拾币操作验证候选字段；本批不写入原生进度。

**Architecture:** 离线工具只保留注册位置、键、成员偏移、类型调用和未知项。私人字段值仅留忽略目录；静态结构和动态含义分开验收，供后续 C++ 迁移使用。

**Tech Stack:** 已有 Craft Anything/Ghidra/ADB、离线 Python unittest、原生 C++ RTON 审计。

**Spec:** [批准设计](../specs/2026-11-10-native-client-design.md)、[完整实施 Task5](2026-11-11-verification-to-release.md)、[已通过的格式读取](2026-11-12-native-rton-reader.md)。

## Global Constraints

- 发行运行时全部C++；本工具仅供离线开发，不增加运行时依赖。
- 基库必须为SHA256 `3529dd6cdd3a3b92187cc8584c42903106f20083a43f6d6311713f43a4cff944`。Ghidra imagebase为`0x100000`，记录RVA与数据库地址，不套用外置核心地址。
- 参考组合为APK460/OBB460.1/外置核心460.10；更新后分组。macOS仍由Actions构建Universal2 DMG，不启动测试。
- 不清空/还原档案，不猜测短键，不输出私人值，不能把格式/类型匹配当进度迁移成功。

## Review Focus

1. 非常量赋值/遗留栈字节不得补出看似正确的键；逐调用重置状态，未知明确保留。
2. 两个调用出现同键或同偏移不得任选；输出重复冲突，不发放迁移资格。
3. 偏移是ARM64原对象布局，不是C++桌面结构布局；仅作证据。
4. 备份来自另一个进度/核心组合时不能声称单变量实验；记录来源和全部变化字段。
5. 视频只有画面无音频，ADB主机时间不能作为精确游戏tick。

### Task 1: 注册字段与备份结构核对工具

**Files:** 新建 `tools/dev/playerinfo_fields.py`、`tools/dev/test_playerinfo_fields.py`；摘要 `docs/evidence/android-playerinfo-fields.{json,md}`。

**Interfaces:** `extract_fields(text: str) -> list[dict]` 返回 `key/status/member_offset/code_line/type_calls/reasons`；`compare_schema(fields, keys_and_types) -> dict` 仅比较键与类型标签，不读取私人值。CLI接收已验证反编译文本、真实档案的类型摘要、来源manifest及输出路径；manifest必须含精确二进制SHA、RTTI/注册RVA、Ghidra基址与反编译文本SHA。

- [x] 写失败用例：十/十六进制字符、连续不同长度键、缺字节/非字面量、非法SSO长度/终止符、重复键/偏移、样本未注册字段；只比较类型标签。
- [x] 运行 `python -m unittest discover -s tools/dev -p 'test_*.py'`，观察缺实现失败。
- [x] 实现受限文本提取，不能解释的赋值保持未知；原始类型调用仅记录，不推断“金币/钻石”等语义。
- [x] 同命令通过；在本地85次原始注册调用和真实85键摘要上生成结果，验证每个已解析键的字节/偏移来源，未知/冲突保留；JSON不含存档字段值。

### Task 2: 正常操作与备份差分

**Files:** 本地 `build/reference-saves/`、`build/reference/`；更新字段证据摘要及当前审计。

- [x] 保留现有1088字节备份并记录当前画面真实关卡。已观察进入“你的房子－第5天”，不能改称首关或已绑定内部关卡ID。
- [x] 取得操作前样本、拾取指示金币并记录输入/录像，再保存操作后样本。执行修订：读取已观察到的原版外部 `No_Backup/pp.dat`，前后各两次副本间隔2秒且摘要相同，避免切到启动器触发生命周期保存；原件不修改。不能据此断言完整内存状态。
- [x] C++格式审计及独立解码都通过；私人全值差分仅本地保存，公开摘要只含变化键、类型、备份SHA和观察到的UI事件。
- [x] 将键含义保持为候选，重复实验及静态读写调用验证后才允许纳入另一个C++迁移合同。无法取得单变量样本时记录真实原因，先完成其余独立步骤。

本计划自检：范围只含字段证据，不承诺完整语义迁移。后续仍有世界/等级/装扮/模式/历史版本及完整复刻矩阵；源指纹、非字面量、重复声明和样本版本漂移都有对应门槛。

2026-11-12 结果：12项提取器测试通过；独立审阅的两项P2均复现后修复。85次注册中83键唯一关联，pbi/pli共用0x370偏移保留歧义。拾币前1099字节、后1100字节，两份都通过C++与独立解码，逐字段/类型比较仅c变化，UI金币显示200；只确立一次教程拾币候选，不认定普通金币面值、跨版本迁移或世界进度。公开结果见[字段表](../../evidence/android-playerinfo-fields.md)及[拾币样本](../../evidence/android-coin-sample.json)。未完成关卡通关对照；等待期间正常失败，随后选择退出到菜单，无存档还原。
