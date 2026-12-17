# PvZ 2 SHUTTLE 26.11.1

**English** · [简体中文](README.zh-CN.md) · [日本語](README.ja.md)

The all-in-one installers include the 26.11.1 APK and 460.9 OBB. [All downloads](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-r9.2)

[Plants vs. Zombies 2](https://www.ea.com/games/plants-vs-zombies/plants-vs-zombies-2) by PopCap Games, published by EA · [SHUTTLE](https://www.pvz2shuttle.cn/#follow-us-developers) by Plum, Hua Ren Tian Xia You and CZ · [Desktop port and component authors](CREDITS.md)

![Ancient Egypt, Day 5 — a sunflower planted in the top row](screenshots/egypt-day-5.jpg)

## Download

| Your computer | Installer |
| --- | --- |
| Windows 10 or 11 · Intel or AMD 64-bit processor | [Windows-x64.exe](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r9/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-Windows-x64.exe) |
| Windows 10 or 11 · ARM64 processor, such as Snapdragon | [Windows-arm64.exe](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r9/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-Windows-arm64.exe) |
| Mac with an Apple M-series chip · macOS 14 or later | [macOS-arm64.pkg](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r9/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-arm64.pkg) |
| Mac with an Intel processor · macOS 15 or later | [macOS-x86_64.pkg](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r9.2/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-x86_64.pkg) |

On Windows, open **Settings → System → About** and check **System type**. On a Mac, open ** → About This Mac** and check the chip or processor.

## Hardware and storage

| System and 64-bit CPU | Graphics backend | Suggested RAM | Free disk space before download |
| --- | --- | ---: | ---: |
| Windows 10/11 · Intel or AMD x64 | Direct3D 11 | 16 GB | 8 GB |
| Windows 10/11 · ARM64 | Direct3D 11 | 8 GB | 6 GB |
| macOS 14+ · Apple M series | Metal | 8 GB | 6 GB |
| macOS 15+ · Intel x86_64 | Metal, with an OpenGL fallback | 16 GB | 10 GB |

Use the installer for your CPU and a driver that supports the listed graphics backend. There is no 32-bit build. RAM and disk figures are planning estimates for a fresh install. Minimum RAM and VRAM have not been established.

- Allow about 2.2 GB for the bundled download and 2.15 GB for the APK and OBB in the installed game. The table includes both, the app, temporary files and cache. Standard installers keep the selected originals and install a separate copy.
- Windows x64 and Intel Macs translate code on first launch. One Windows x64 install used 2.85 GB including 0.50 GB of translation cache. Intel Macs also need room on the system volume for temporary files and swap. Both ARM64 builds run the game code directly.

## Install and play

Open **PvZ 2 SHUTTLE** from Start on Windows or Applications on Mac. Choose the resolution and frame-rate limit, then start the game. The launcher also provides save management, official game notices, and GitHub update checks.

On Intel Macs and Windows x64 PCs, the first launch translates the game code and can take several minutes. Keep the window open while the percentage advances. Later launches reuse the local cache.

If Windows lacks a compatible WebView2 Runtime, Setup downloads it from Microsoft automatically. The video covers the standard installation method.

For the standard Mac package, choose your extracted 26.11.1 APK and main.460 OBB. r8 checks SHA-256 and upgrades 460.1 or 460.2 to 460.9 on a local copy. The all-in-one installers above need no file selection.

<details>
<summary>Watch the first-install guide · 1:00</summary>

![Watch the first-install guide · 1:00](guides/install.en.webp)

[Download the MP4](https://github.com/MosesMuxiXie/pvz2-shuttle-native/raw/refs/tags/original-native-26.11.1-r4/original-native/guides/install.en.mp4) · Windows Setup starts at 0:15. Mac starts at 0:38.

</details>

The program reads the Android icon from your APK. Windows shows it in Start and the game window. On Mac it appears in the Dock while playing and on the launcher alias in `~/Applications`.

The Mac packages are unsigned and unnotarized. The apps carry ad-hoc signatures.

## Startup diagnostics

Builds with diagnostics record startup stages, architecture, errors and runtime output locally. Keep `shuttle-startup.log` after a failure. If you have already retried once, check `shuttle-startup.previous.log` in the same folder.

On Intel Macs, r9.2 flushes the instruction cache after writing the guest stub page. Intel cold, cached, and offline-installed startup checks passed. This is an Intel startup fix. The first launch still translates game code locally, and minimum requirements have not been lowered. The r9 launcher may not recognize the dotted r9.2 revision, so download the Intel installer above directly when upgrading.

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
- **Mac full screen** — Choose **Window → Enter Full Screen** or press `Control-Command-F`. The game fills the display and keeps pointer input mapped to the game.

| Key | Action |
| --- | --- |
| `1` `2` `3` `4` | Card slots 1–4, top to bottom |
| `Q` `W` `E` `R` | Card slots 5–8, top to bottom |
| `A` | Collect available sun, coins, gems, Plant Food and sprouts in battle (r10) |
| `F` | Select Plant Food |
| `D` | Select the shovel |
| `V` | Toggle fast forward |
| `Space` | Open the pause menu |
| `Enter` | Tap at the pointer |
| `Esc` | Android Back |

Press A once per collection. It has no effect during a pause or text entry. Other shortcuts are available from r8 onward. Numpad `1–8` also selects slots. Card and tool shortcuts tap fixed positions, so use them when the corresponding buttons are visible. Choose **Resume** in the pause menu to continue.

To use standard resolution once, turn off **High resolution (next launch)** in **SHUTTLE Settings** on Windows or the game menu on Mac.

## Tested on Windows 11 x64

After restoring an Android backup, we played Ancient Egypt Day 5. After a restart, Day 5 was still available and the balance was 5,690 coins. Windows ARM64 passed binary architecture checks. Both Mac packages were tested for installation. Gameplay on Windows 10, Windows ARM64 and Mac is unverified.

![The Ancient Egypt map with Day 5 unlocked](screenshots/egypt-map.jpg)

[Build and test notes](README.md) · [Licenses](licenses/)
