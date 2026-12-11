# PvZ 2 SHUTTLE 26.11.1

**English** · [简体中文](docs/README.zh-CN.md) · [日本語](docs/README.ja.md)

Play the original Android game in a desktop window. Bring your own 26.11.1 APK and 460.9 OBB. [All four installers](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1)

![Ancient Egypt, Day 5 — a sunflower planted in the top row](original-native/screenshots/egypt-day-5.jpg)

## Download

| Your computer | Installer |
| --- | --- |
| Windows 10 or 11 · Intel or AMD 64-bit processor | [Windows-x64.exe](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-x64.exe) |
| Windows 10 or 11 · ARM64 processor, such as Snapdragon | [Windows-arm64.exe](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-arm64.exe) |
| Mac with an Apple M-series chip · macOS 14 or later | [macOS-arm64.pkg](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-arm64.pkg) |
| Mac with an Intel processor · macOS 15 or later | [macOS-x86_64.pkg](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-x86_64.pkg) |

On Windows, open **Settings → System → About** and check **System type**. On a Mac, open ** → About This Mac** and check the chip or processor.

## Install and play

Copy the APK and `main.460.com.ea.game.pvz2_shu.obb` from your Android installation.

- **Windows** — Run Setup and select both files. Launch the game from Start.
- **Mac** — Install the `.pkg` and open **PvZ 2 SHUTTLE** from Applications. Select both files on first launch.

The Mac packages are unsigned and unnotarized. The apps carry ad-hoc signatures.

## Continue an Android save

On Windows, close the game and open **SHUTTLE Save Management** from Start. On Mac, choose **Save Management…** in the game menu and confirm the restart.

Choose **Restore Save** and select `pp.dat`, `ppshuttle.dat` or `pp.dat.bak`. The game opens with that progress. Your previous desktop save is kept as `pp.before-import.dat`. Choose **Back Up Save** to export your current progress.

## Tested on Windows 11 x64

After restoring an Android backup, we played Ancient Egypt Day 5. After a restart, Day 5 was still available and the balance was 5,690 coins. Windows ARM64 passed binary architecture checks. Both Mac packages were tested for installation. Gameplay on Windows 10, Windows ARM64 and Mac is unverified.

<details>
<summary>The Ancient Egypt map with Day 5 unlocked</summary>

![The Ancient Egypt map with Day 5 unlocked](original-native/screenshots/egypt-map.jpg)

</details>

[Player guide](original-native/README.en.md) · [Build and test notes](original-native/README.md) · [Licenses](original-native/licenses/)
