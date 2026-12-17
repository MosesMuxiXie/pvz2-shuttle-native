# PvZ 2 SHUTTLE 26.11.1 t1

**English** · [简体中文](README.zh-CN.md) · [日本語](README.ja.md)

**[Download t1](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-t1)** · Choose the standard installer if you already have the 26.11.1 APK and 460.9 OBB. The complete offline edition includes both files.

Windows x64 and Intel Mac load signed, precompiled game code on first launch. Windows ARM64 and Apple silicon run the game code directly. Press `A` during a battle to collect available items.

[Plants vs. Zombies 2](https://www.ea.com/games/plants-vs-zombies/plants-vs-zombies-2) by PopCap Games, published by EA · [SHUTTLE](https://www.pvz2shuttle.cn/#follow-us-developers) by Plum, Hua Ren Tian Xia You and CZ · [Desktop port and component authors](CREDITS.md)

![Ancient Egypt, Day 5 — a sunflower planted in the top row](screenshots/egypt-day-5.jpg)

## Download

| Your computer | Standard | Complete offline |
| --- | --- | --- |
| Windows 10/11 · Intel or AMD x64 | [.exe · 437.5 MB](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-x64.exe) | [.exe](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64.exe) + [-1.bin](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64-1.bin) + [-2.bin](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64-2.bin) · 2.57 GB |
| Windows 10/11 · ARM64 (such as Snapdragon) | [.exe · 297.7 MB](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-arm64.exe) | [.exe](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64.exe) + [-1.bin](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64-1.bin) + [-2.bin](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64-2.bin) · 2.43 GB |
| Apple M-series Mac · macOS 14+ | [.pkg · 12.3 MB](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-arm64.pkg) | [.pkg](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-arm64.pkg) · 2.09 GB |
| Intel Mac · macOS 15+ | [.pkg · 102.1 MB](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-x86_64.pkg) | [.dmg](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-x86_64.dmg) + [.002.dmgpart](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Setup-26.11.1-macOS-x86_64.002.dmgpart) · 2.18 GB |

**Choose one edition in your row.** For the Windows offline edition, download the `.exe` and **both** `.bin` files to the same folder. Keep the filenames unchanged and run the `.exe`. On Apple silicon, open the `.pkg` directly. On Intel Mac, put the `.dmg` and `.002.dmgpart` files together, open the `.dmg` and run the installer inside. [Verify SHA-256 checksums](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/SHA256SUMS.txt).

**Upgrading from r9 or r9.2?** Back up your save, close the game and install t1 manually. On Windows, choose the existing installation folder to reuse verified game files. Older launchers may not recognize the new `t1` tag.

On Windows, open **Settings → System → About** and check **System type**. On a Mac, open ** → About This Mac** and check the chip or processor.

## Hardware and storage

| System and 64-bit CPU | Graphics backend | Suggested RAM | Free disk space before download |
| --- | --- | ---: | ---: |
| Windows 10/11 · Intel or AMD x64 | Direct3D 11 | 16 GB | 8 GB |
| Windows 10/11 · ARM64 | Direct3D 11 | 8 GB | 6 GB |
| macOS 14+ · Apple M series | Metal | 8 GB | 6 GB |
| macOS 15+ · Intel x86_64 | Metal, with an OpenGL fallback | 16 GB | 10 GB |

Use the installer for your CPU and a driver that supports the listed graphics backend. There is no 32-bit build. RAM and disk figures are planning estimates for a fresh install. Minimum RAM and VRAM have not been established.

- The installed APK and OBB use about 2.15 GB. Allow room for the download, app and temporary files as well. Standard installers copy the selected files and keep the originals.
- Intel Macs also need free space on the system volume for temporary files and swap.

## Install and play

Open **PvZ 2 SHUTTLE** from Start on Windows or Applications on Mac. Choose the resolution and frame-rate limit, then start the game. The launcher also provides save management, official game notices, and GitHub update checks.

Both Windows editions include the WebView2 Runtime installer and run it if needed. The video shows a standard installation.

For a fresh standard installation, select the 26.11.1 APK and main.460 OBB. Setup verifies both files and can upgrade a local copy of 460.1 or 460.2 to 460.9.

<details>
<summary>Watch the first-install guide · 1:00</summary>

![Watch the first-install guide · 1:00](guides/install.en.webp)

[Download the MP4](https://github.com/MosesMuxiXie/pvz2-shuttle-native/raw/refs/tags/original-native-26.11.1-r4/original-native/guides/install.en.mp4) · Windows Setup starts at 0:15. Mac starts at 0:38.

</details>

The program reads the Android icon from your APK. Windows shows it in Start and the game window. On Mac it appears in the Dock while playing and on the launcher alias in `~/Applications`.

The Mac packages are unsigned and unnotarized. The apps carry ad-hoc signatures.

## Startup diagnostics

t1 records startup stages, architecture, errors and runtime output locally. Keep `shuttle-startup.log` after a failure. If you have already retried once, check `shuttle-startup.previous.log` in the same folder.

The launcher can open the logs or export a local diagnostic summary. For Windows update issues, also check `shuttle-launcher.log`.

| Platform | Log folder |
| --- | --- |
| Windows x64 and ARM64 | `%LOCALAPPDATA%\PvZ2SHUTTLE\OriginalNative` |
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
| `A` | Collect available sun, coins, gems, Plant Food and sprouts in battle (added in t1) |
| `F` | Select Plant Food |
| `D` | Select the shovel |
| `V` | Toggle fast forward |
| `Space` | Open the pause menu |
| `Enter` | Tap at the pointer |
| `Esc` | Android Back |

Press A once per collection. It has no effect during a pause or text entry. Other shortcuts are available from r8 onward. Numpad `1–8` also selects slots. Card and tool shortcuts tap fixed positions, so use them when the corresponding buttons are visible. Choose **Resume** in the pause menu to continue.

To use standard resolution once, turn off **High resolution (next launch)** in **SHUTTLE Settings** on Windows or the game menu on Mac.

## Tested on Windows 11 x64

On Windows 11 x64 we verified offline play, level completion, rewards and save loading after a restart. On Windows ARM64, Apple silicon and Intel Mac we tested installation and startup and reviewed the logs. We did not test full levels on those platforms or run a separate 8 GB device test.

![The Ancient Egypt map with Day 5 unlocked](screenshots/egypt-map.jpg)

[Build and test notes](README.md) · [Licenses](licenses/)
