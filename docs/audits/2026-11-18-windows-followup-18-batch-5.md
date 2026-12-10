# 第十八轮 批次 5：Windows 打包与验收记录

计划：`docs/superpowers/plans/2026-11-18-windows-native-followup.md` §5。

## 打包（同一份 staging，同一次提交）

| 产物 | 字节 | sha256 |
| --- | --- | --- |
| 便携 ZIP `dist/artifacts/pvz2shuttle-native-dev-26.10.1.zip` | 7754794 | `ed3c0d5ad6cc61ca892da90db24610a6a227c1ce34c0ef1637c595ad8a6611b3` |
| 安装包 `build/installer18/PvZ2SHUTTLE-native-26.10.1-setup.exe` | 6293188 | `aa1e1470c6d9baf8583b166cbe66ea564749cb20771fe49332e1a1eee207cdbf` |

ZIP 内 2663 项；`PvZ2SHUTTLE.exe` 的 sha256 `7a51359164bff6909782b49a13e7ca4292e0309af6a58387305c8b537c7d0397` 与构建输出 `一致`；第三方声明：`LICENSE`、`licenses/SDL3.txt`、`licenses/SDL3_image.txt`、`licenses/nlohmann_json.txt`。

## 安装关系

原生版改用独立 AppId `{{C2A7F1D4-9B6E-4E2A-8F3C-5D1B7A9E4F60}}`、按用户安装到 `{localappdata}\Programs\PvZ 2 SHUTTLE`；Python 版保留 `{{8B3E4B3A-6C43-4B7E-9E55-2D6B4A1E7C21}}`、装到 `{autopf}\PvZ 2 SHUTTLE`。共用 AppId 会让一次"升级"把另一个版本装进另一个目录并留下旧文件，所以两者分开、允许并存。

## 验收记录

`docs/audits/2026-11-18-release-acceptance.json` 记了版本、HEAD、脏文件数、输入清单摘要 `bd491a114b9f82b7…`、两套构建命令、两套测试总数与日志 sha256、两个包的哈希、EXE 与构建输出一致、许可证清单以及已知缺口。

## 未完成

- 干净 Win10 x64 / Win11 x64 机器上的双击、窗口输入、标准用户安装、覆盖升级或并存、便携启动、旧档导入、卸载保留档案：本机没有这两台机器，§5 第 2 项保持未勾选。
- SDL3_image 内置的 zlib/libpng 等编解码许可文本尚未进 `licenses/`。
