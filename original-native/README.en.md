# PvZ 2 SHUTTLE 26.11.1

**English** · [简体中文](README.zh-CN.md) · [日本語](README.ja.md)

Play the original Android game in a desktop window. Bring your own 26.11.1 APK and 460.9 OBB.

[Plants vs. Zombies 2](https://www.ea.com/games/plants-vs-zombies/plants-vs-zombies-2) by PopCap Games, published by EA · [SHUTTLE](https://www.pvz2shuttle.cn/#follow-us-developers) by Plum, Hua Ren Tian Xia You and CZ · [Desktop port and component authors](CREDITS.md)

![Ancient Egypt, Day 5 — a sunflower planted in the top row](screenshots/egypt-day-5.jpg)

## Download

| Your computer | Installer |
| --- | --- |
| Windows 10 or 11 · Intel or AMD 64-bit processor | [Windows-x64.exe](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r4/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-x64.exe) |
| Windows 10 or 11 · ARM64 processor, such as Snapdragon | [Windows-arm64.exe](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r4/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-arm64.exe) |
| Mac with an Apple M-series chip · macOS 14 or later | [macOS-arm64.pkg](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r4/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-arm64.pkg) |
| Mac with an Intel processor · macOS 15 or later | [macOS-x86_64.pkg](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r4/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-x86_64.pkg) |

On Windows, open **Settings → System → About** and check **System type**. On a Mac, open ** → About This Mac** and check the chip or processor. [All four installers](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-r4)

## Install and play

<details>
<summary>Watch the first-install guide · 1:00</summary>

![Watch the first-install guide · 1:00](guides/install.en.webp)

[Download the MP4](https://github.com/MosesMuxiXie/pvz2-shuttle-native/raw/refs/tags/original-native-26.11.1-r4/original-native/guides/install.en.mp4) · Windows Setup starts at 0:15. Mac starts at 0:38.

</details>

Copy the APK and `main.460.com.ea.game.pvz2_shu.obb` from your Android installation.

- **Windows** — Run Setup and select both files. Launch the game from Start.
- **Mac** — Install the `.pkg` and open **PvZ 2 SHUTTLE** from Applications. Select both files on first launch.

The program reads the Android icon from your APK. Windows shows it in Start and the game window. On Mac it appears in the Dock while playing and on the launcher alias in `~/Applications`.

On Windows x64, the first launch can take several minutes while the game code is translated.

If Setup rejects the OBB, check that it is version 460.9. Several Android updates use the same filename. [OBB version guide](installer/README.md)

The Mac packages are unsigned and unnotarized. The apps carry ad-hoc signatures.

## Startup diagnostics

Builds with diagnostics record startup stages, architecture, errors and runtime output locally. Keep `shuttle-startup.log` after a failure. If you have already retried once, check `shuttle-startup.previous.log` in the same folder.

| Platform | Log folder |
| --- | --- |
| Windows x64 and ARM64 | The folder containing `ShuttleNative.exe`, normally `%LOCALAPPDATA%\Programs\PvZ2SHUTTLE-OriginalNative`. |
| Intel and Apple silicon Macs | Press `⌘⇧G` in Finder and enter `~/Library/Logs/PvZ2SHUTTLE-OriginalNative/`, or choose **Show Log** in the error dialog. |

Windows creates the log when you press **Play**. If the old log is locked, check `shuttle-startup.fallback.log`. Logs are never uploaded automatically. Review usernames, file paths and other personal details before sharing.

## Continue an Android save

On Windows, close the game and open **SHUTTLE Save Management** from Start. On Mac, choose **Save Management…** in the game menu and confirm the restart.

Choose **Restore Save** and select `pp.dat`, `ppshuttle.dat` or `pp.dat.bak`. The game opens with that progress. Your previous desktop save is kept as `pp.before-import.dat`. Choose **Back Up Save** to export your current progress.

## Controls

- Click or drag to tap or swipe.
- During battle, use `1`–`8` to select a card, `S` for the shovel, and `Space` to tap at the pointer.
- `P` opens the pause menu when the pause button is visible. `Esc` sends Android Back.
- **Mac full screen** — Choose **Window → Enter Full Screen** or press `Control-Command-F`. The game fills the display and keeps pointer input mapped to the game.

To use standard resolution once, turn off **High resolution (next launch)** in **SHUTTLE Settings** on Windows or the game menu on Mac.

## Tested on Windows 11 x64

After restoring an Android backup, we played Ancient Egypt Day 5. After a restart, Day 5 was still available and the balance was 5,690 coins. Windows ARM64 passed binary architecture checks. Both Mac packages were tested for installation. Gameplay on Windows 10, Windows ARM64 and Mac is unverified.

![The Ancient Egypt map with Day 5 unlocked](screenshots/egypt-map.jpg)

[Build and test notes](README.md) · [Licenses](licenses/)
