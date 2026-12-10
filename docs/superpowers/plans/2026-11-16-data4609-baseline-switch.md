# 460.9数据基线切换实施计划

> **For agentic workers:** Use superpowers:executing-plans；当前会话直接实施。用户明确要求460.9替代旧数据基线，无需再次确认。

**Goal:** 将开发参考、原始PACKAGES输入、生成来源数据和Windows构建切到已核SHA的data460.9组，同时保留460.1历史证据。

**Architecture:** APK460和core460.10保持实际文件身份，数据组改为460.9。用真实归档目录逐路径比对/重生成，显式记录变化与未实现语义，不继承旧版原版验收。

**Tech Stack:** Python离线工具、ADB/Craft CLI、C++20/SDL3/CMake、CTest。

**Spec:** 用户2026-11-16“改为使用新版460.9的数据基线”；[现行原生设计](../specs/2026-11-10-native-client-design.md)和[第十一轮剩余计划](2026-11-16-windows-validation-followup-11.md)。本计划仅切换基线，不顺带关闭ZIP/逐ID来源链等已知问题。

## Global Constraints

- 保留原460.1 OBB、blob/生成物快照及历史报告；不清模拟器档案，不操作正在运行的原版。
- 选择组为APK460/data460.9/core460.10；逐项核文件、数据记录与core SHA，不仅核APK。
- 旧原版时序、地址、场景样本不自动升级；mechanism/compared不得因换基线提高。
- Windows为当前范围；不执行macOS构建。

## Review Focus

1. 配置改成460.9但blob仍旧版必须失败。
2. 同APK/OBB但data记录或core不符必须显式报告。
3. 文档序号变动不可让旧extra.package静默指错文件。
4. 正式生成物/清单/编译锚必须同源，旧二进制不能代表新输入。
5. 不同参考组的旧样本必须可追溯，切换不代表更新隔离与玩法完成。

### Task 1: 核对和归档

- [x] 核已归档新OBB与当前设备SHA；保存旧配置、blob、生成物及当前工作树指纹。
- [x] 比较全部归档路径/顺序、payload和原字段差异，必要时按路径重映射；不按文档序号盲目继承。

### Task 2: 参考组合同与输入切换

**Files:** `tools/dev/env_common.py`、`test_reference_baseline.py`、`Enter-DevEnvironment.ps1`、`environment.example.json`、`docs/evidence/active-reference.json`、本机私有environment.json。
- [x] 先跑新测试，旧data/core必须RED；加入可选DataVersion/ExternalCoreSha256匹配，保留旧配置只读兼容，再GREEN。
- [x] 将新OBB保存到稳定本机reference目录，核SHA后更新配置；设置新blob和decoder pins，记录明确用户授权与旧组。

### Task 3: 同源重生成和独立核验

**Files:** 活跃blob、native requirements/entrypoints/capabilities/railcarts/sun/waves/manifest、角色索引、来源账本及artifact/header；受影响的内容投影。
- [x] 新blob下重新生成源定位和表，核全部2116文档及1809入口；新增/删除/变动逐项留档。
- [x] 第二解码器独立对照全部文档，检查6个变动包的字段/模块影响；未实现仍明确保留。
- [x] 完整来源full验证与artifact检查通过后更新构建锚；不得仅靠自比重签。

### Task 4: Windows验证和交接

- [x] 环境检查核data/core/OBB，核心/桌面构建及CTest、OBB/dev测试通过，生成安全独立目录的开发ZIP并检查默认帧。
- [x] 更新active参考手册、当前计划/范围覆盖层和NEXT入口；旧审计保持历史边界。
- [x] 最终独立审阅切换范围，修复切换本身的重要问题；保留第十一轮已知未完项和真实安装/原版验收缺口。

执行结果：基线切换与新组验证完成；隔离/玩法及W11既有缺口继续按460.9后续计划执行，不随本计划勾选关闭。独立审阅的重要提取器路径问题已RED→GREEN，旧配置终端pin Minor记录为延后项。
