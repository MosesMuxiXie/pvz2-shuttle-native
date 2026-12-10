# 2026-11-18 可交接基线：输入清单与工作树摘要

由 `tools/dev/handover_inventory.py` 生成；数值与 `2026-11-18-handover-inputs.json` 一一对应，摘要算法为按路径排序后的 `path NUL sha256` 行的 sha256。

- 工作树摘要：`bd491a114b9f82b74ce086b4d72721bf9f58ad946d15e257eb540737dd618e90`
- 计入文件：3107 个，180,559,774 字节
- `native/CMakeLists.txt` 要求的编译输入：35 个，缺失 0 个
- 不计入摘要（本机私有/可重建）：`build/`、`.superpowers/`、`.codex/`、`dist/`、`.git/`、`__pycache__/`、`audit.json`、`e.txt`、`err.txt`、`o.txt`

## 按类别

| 类别 | 文件 | 未跟踪 | 说明 |
| --- | --- | --- | --- |
| source | 61 | 38 | C++ 源码与测试夹具，CMake 直接引用 |
| tooling | 83 | 50 | Python 工具、壳脚本、`.github` 工作流 |
| content | 2648 | 11 | 关卡/植物/波次等数据，含派生的 `content/native/*` |
| docs | 254 | 239 | 计划、审核、证据与构建说明 |
| distribution | 7 | 1 | 版本、许可、`.iss`/`.gitignore` 等打包输入 |
| python | 54 | 0 | 同仓库的 Python 版实现、测试与 macOS 打包脚本 |

## 未跟踪与已修改

- 已修改（跟踪中）：24 个
- 未跟踪：339 个，其中 content 11、source 38、tooling 50、docs 239、python 0
- 被 CMake 要求但未改动的输入：2 个

已修改的跟踪文件：

- `.github/workflows/macos-dmg.yml`
- `CHANGELOG.md`
- `README.md`
- `content/plants.json`
- `docs/BUILD.md`
- `docs/superpowers/plans/2026-11-10-full-fidelity-roadmap.md`
- `docs/superpowers/specs/2026-11-10-native-client-design.md`
- `native/CMakeLists.txt`
- `native/README.md`
- `native/src/battle.cpp`
- `native/src/battle.hpp`
- `native/src/battle_screen.cpp`
- `native/src/battle_screen.hpp`
- `native/src/catalog.cpp`
- `native/src/catalog.hpp`
- `native/src/main.cpp`
- `native/src/replay.cpp`
- `native/src/save.cpp`
- `native/src/save.hpp`
- `native/tests/catalog_test.cpp`
- `native/tests/first_battle_test.cpp`
- `native/tests/recorded_replay.cmake`
- `tools/obb/level_index.py`
- `tools/obb/split_packages.py`

被 CMake 要求且当前未修改的输入：

- `native/src/launcher.cpp`
- `native/tests/parity_test.cpp`

## 交接含义

1. 干净检出必须带上的编译输入只有上列 35 个 C++ 文件；`content/` 与 `python/` 属于运行数据与第二实现，缺失时应由 CLI 明确报错而不是静默降级。
2. `content/native/*` 是生成物（入口表、来源清单、太阳掉落、boss/轨道/罐子等），本轮摘要覆盖其字节；重建命令见 `docs/BUILD.md` 与 `tools/obb/`。
3. 未跟踪的文件里既有编译输入（`src/app_paths.cpp`、`src/module_contracts.cpp`、`src/rton.cpp`），也有发布所需内容；仅凭 HEAD 会检出较早实现，交接必须同时给出本摘要。
4. 本机私有证据（参考镜像配置、抓帧、构建日志）全部位于被排除目录，不进摘要也不进提交。
