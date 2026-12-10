# 2026-11-18 批次 §1 收口可交接基线

对应计划：[2026-11-18-windows-native-followup](../superpowers/plans/2026-11-18-windows-native-followup.md) §1。
对应审核：[第十七轮](../audits/2026-11-18-windows-verification-17.md)。

## 结论

§1 的第 1、3、4 项已完成并有干净构建证据；第 2 项只完成了本机可做的部分（按清单复制出的干净目录能独立配置、构建和跑测试），"另一台机器上重建"这一条在当前机器上无法完成，保持未勾选。

## 1. 输入清单

工具：`tools/dev/handover_inventory.py`，测试 `tools/dev/test_handover_inventory.py`（`Ran 6 tests ... OK`）。
从 `native/CMakeLists.txt` 的 `add_library` / `add_executable` / `target_sources` / `include(cmake/...)` 反查构建与安装输入（35 项），再对工作树逐项归类。

产物：`docs/audits/2026-11-18-handover-inputs.json`（摘要说明见同名 `.md`）。

| 项 | 值 |
| --- | --- |
| 清单摘要 | `bd491a114b9f82b74ce086b4d72721bf9f58ad946d15e257eb540737dd618e90` |
| 文件数 / 字节 | 3107 / 180559774 |
| 缺失输入 | 0 |
| 未归类 | 0 |
| 已跟踪改动 / 未跟踪 | 24 / 339 |
| 分类 | source 61、tooling 83、content 2648、docs 254、distribution 7、python 54、local-evidence 0 |

清单摘要按 `路径 NUL sha256` 排序后取 SHA-256，因此同时固定了文件集合与内容；改动其中任一文件都会改变摘要。

## 2. 干净复制构建（本机）

`build/audit/verification18/clean_copy.py` 只复制清单列出的文件（跳过 `build/`、`dist/`、`.git/`、`.superpowers/`、`.codex/`、`__pycache__/`），共 3107 个文件、180559774 字节，然后在该副本里配置和构建：

| 步骤 | 结果 |
| --- | --- |
| 复制 | `copied 3107 files, 180559774 bytes`；`inventory missing rows: 0` |
| 配置（Ninja Release） | exit 0 |
| 构建 | exit 0，无 error |
| 测试子集 | `100% tests passed, 0 tests failed out of 7` |
| 可执行文件 | `PvZ2SHUTTLE.exe` sha256 `13a22b668f19c490629dd5a09e04d608da94d70505cfee0072486d58f7852cb3` |

副本里 EXE 摘要与本机主工作树不同（`fe384d3f...`）；MSVC 会把绝对路径写进调试信息，因此这里只把"能否独立重建并跑测试"当作判据，不把按位一致当作判据。

**仍未完成**：计划要求这次检查与"带历史证据的机器"分离，实际仍在同一台机器上执行（另一台机器不可用）。该项保持未勾选。

## 3. MSVC UTF-8

`native/CMakeLists.txt` 在 `option(PVZ_ENABLE_DESKTOP ...)` 之后对项目自有目标加 `/utf-8`（非 MSVC 用 `-finput-charset=UTF-8`），并在 `FetchContent_Declare(SDL3 ...)` 之前用 `set_property(DIRECTORY PROPERTY COMPILE_OPTIONS "")` 把第三方子树隔离出去，`FetchContent_MakeAvailable(SDL3 SDL3_image)` 之后再恢复。

| 检查 | 结果 |
| --- | --- |
| 干净 native 构建日志中的 C4819 | 0 |
| 干净 desktop 构建日志中的 C4819 | 0 |
| 中文路径 CLI（`--audit-content`） | exit 0，`worlds=26 plants=147 zombies=55 levels=1809 synthesized=163 vasebreaker=45 synthesized_vasebreaker=42` |
| 中文路径 CLI（`--battle-facts frontyard_1`） | exit 0，输出含 `PACKAGES/LEVELS/YOURHOUSE1.RTON` 与中文卡名 |
| 中文路径内容 | `build/audit/verification18/中文内容/content`（2648 个真实文件，非链接） |

一次失败记录：先用目录联接（`mklink /J`）指向 `content` 时，`--audit-content` 报 `<路径>: reads a file the reviewed inventory does not list` 并 exit 1。原因是来源信任按相对路径核对清单，联接后的相对路径不再是清单里的 `plants.json`。改用真实副本后通过；这条负例同时说明该信任检查确实按路径身份工作。

## 4. 两套干净 Release 构建

工具链：MSVC 19.44.35228 x64（Build Tools 2022）、CMake 3.31.6-msvc6、Ninja 1.12.1、Windows SDK `C:\Program Files (x86)\Windows Kits\10\`。
依赖：nlohmann/json v3.12.0、SDL3 3.2.28、SDL3_image 3.2.4、FreeType 2.13.3，均为 `URL_HASH SHA256=...` 固定，下载目录 `build/downloads`。
脚本：`build/audit/verification18/run_builds.ps1`；日志 `native-configure.log`、`native-build.log`、`native-ctest.log`、`desktop-configure.log`、`desktop-build.log`、`desktop-ctest.log`、`desktop-ctest2.log`。

| 配置 | 配置 | 构建 | 测试 | EXE sha256 | C4819 |
| --- | --- | --- | --- | --- | --- |
| `-DPVZ_ENABLE_DESKTOP=OFF` | exit 0 | exit 0 | `100% tests passed, 0 tests failed out of 30`（145.97 s） | `fe384d3ff57cc40f7c44f18d717c8e6d463281e5ce002ee604df92afc7163113` | 0 |
| `-DPVZ_ENABLE_DESKTOP=ON` | exit 0 | exit 0 | `100% tests passed, 0 tests failed out of 39`（147.89 s） | `37b140233a0bed2c34da0bd6af38447ce58931c59262e1e080d7c8ba870b0f9a` | 0 |

第一次 desktop 运行是 `97% tests passed, 1 tests failed out of 39`：`install_staging` 用 `${BUILD_DIR}/Release/PvZ2SHUTTLE.exe` 定位产物，而 Ninja 是单配置生成器，产物在 `${BUILD_DIR}/`。修复方式是让测试接收 `-DEXE=$<TARGET_FILE:PvZ2SHUTTLE>`，脚本里按 EXE → `BUILD_DIR/CONFIG/` → `BUILD_DIR/` 依次解析，找不到就明确失败。修复后重跑单项通过，整套 desktop 为 39/39。

构建环境记录：本机 `cmake -S native -B <新目录> -G "Visual Studio 17 2022" -A x64` 在全新目录会报 `No CMAKE_CXX_COMPILER could be found`，直接用 `cmake --build` 还会碰到 `error MSB6001 ... Key in dictionary: 'NO_PROXY' Key being added: 'no_proxy'`（宿主环境里存在大小写重复的代理变量）。因此 §1 的两套干净构建改用 `cmd /c call vcvars64.bat && cmake -G Ninja`，脚本开头同时清掉这些变量。该问题属于本机环境，不影响产物判定，但换机器时要按同样方式准备工具链。

## 变更文件

| 文件 | 说明 |
| --- | --- |
| `tools/dev/handover_inventory.py` | 清单工具（反查 CMake 输入、分类、摘要） |
| `tools/dev/test_handover_inventory.py` | 6 个用例 |
| `docs/audits/2026-11-18-handover-inputs.json` | 清单产物 |
| `docs/audits/2026-11-18-handover-inputs.md` | 清单说明 |
| `native/CMakeLists.txt` | 项目 UTF-8 编译选项，第三方子树隔离；`install_staging` 传入 `$<TARGET_FILE:...>` |
| `native/tests/install_staging.cmake` | 单配置/多配置产物定位 |
| `build/audit/verification18/run_builds.ps1` | 两套干净构建与测试 |
| `build/audit/verification18/clean_copy.py` | 按清单复制并独立构建 |

## 剩余

- §1 第 2 项的"另一台机器上重建"未做；本机只证明了清单足够复现构建与测试。
- 存档事务、启动/回放合同、原创样板、发布验收属于 §2–§5，未在本批次处理。
