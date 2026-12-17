# PvZ 2 SHUTTLE 26.11.1

**English** · [简体中文](README.zh-CN.md) · [日本語](README.ja.md)

The all-in-one installers include the 26.11.1 APK and 460.9 OBB. [Download all SHUTTLE 26.11.1 t1 packages](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-t1)

t1 is the current release. Windows x64 and Intel Mac packages include signature-verified precompiled game code, avoiding full translation on first launch. Windows ARM64 and Apple silicon run the game code natively. Windows offline gameplay, level completion and save loading after restart were confirmed in a real play session. Other platforms passed installation and startup-log checks. Those checks do not claim full level play testing.

[Plants vs. Zombies 2](https://www.ea.com/games/plants-vs-zombies/plants-vs-zombies-2) by PopCap Games, published by EA · [SHUTTLE](https://www.pvz2shuttle.cn/#follow-us-developers) by Plum, Hua Ren Tian Xia You and CZ · [Desktop port and component authors](CREDITS.md)

![Ancient Egypt, Day 5 — a sunflower planted in the top row](screenshots/egypt-day-5.jpg)

## Download

| Your computer | Standard package | Complete offline package |
| --- | --- | --- |
| Windows 10/11 · Intel or AMD x64 | [Windows x64 standard](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-x64.exe) | [Windows x64 complete offline](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-x64.exe) |
| Windows 10/11 · ARM64, such as Snapdragon | [Windows ARM64 standard](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-arm64.exe) | [Windows ARM64 complete offline](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-t1/PvZ2SHUTTLE-OriginalNative-Offline-Complete-Setup-26.11.1-Windows-arm64.exe) |
| Mac with an Apple M-series chip · macOS 14+ | [Select the Apple silicon standard `.pkg` on the t1 Release page](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-t1) | [Download the Apple silicon complete offline package](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-t1) |
| Mac with an Intel processor · macOS 15+ | [Select the Intel standard `.pkg` on the t1 Release page](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-t1) | [Download the Intel complete offline package and every volume](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-t1) |

On Windows, open **Settings → System → About** and check **System type**. On a Mac, open ** → About This Mac** and check the chip or processor.

For a complete Windows offline installer, keep the `.exe` and all numbered `.bin` volumes together. Verify them with `SHA256SUMS-Windows-x64.txt` or `SHA256SUMS-Windows-arm64.txt`. If a Mac offline package is split, download the `.dmg` and every matching `.dmgpart` volume. Verify them with the matching `SHA256SUMS-macOS-arm64.txt` or `SHA256SUMS-macOS-x86_64.txt` attachment. Standard installers require your original APK and OBB. Their hashes are also listed in the signed update manifest.

## Hardware and storage

| System and 64-bit CPU | Graphics backend | Suggested RAM | Free disk space before download |
| --- | --- | ---: | ---: |
| Windows 10/11 · Intel or AMD x64 | Direct3D 11 | 16 GB | 8 GB |
| Windows 10/11 · ARM64 | Direct3D 11 | 8 GB | 6 GB |
| macOS 14+ · Apple M series | Metal | 8 GB | 6 GB |
| macOS 15+ · Intel x86_64 | Metal, with an OpenGL fallback | 16 GB | 10 GB |

Use the installer for your CPU and a driver that supports the listed graphics backend. There is no 32-bit build. RAM and disk figures are planning estimates for a fresh install. Minimum RAM and VRAM have not been established.

- Allow about 2.2 GB for the bundled download and 2.15 GB for the APK and OBB in the installed game. The table includes both, the app, temporary files and cache. Standard installers keep the selected originals and install a separate copy.
- Windows x64 and Intel Mac packages include signature-verified precompiled code, avoiding full game-code translation on first launch. Intel Macs still need room on the system volume for temporary files and swap. Windows ARM64 and Apple silicon run the game code directly.

## Install and play

Open **PvZ 2 SHUTTLE** from Start on Windows or Applications on Mac. Choose the resolution and frame-rate limit, then start the game. The launcher also provides save management, official game notices, and GitHub update checks.

Windows x64 and Intel Mac use verified precompiled code and do not need a full game-code translation on first launch. Apple silicon and Windows ARM64 run native game code.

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

Windows x64 level completion, game settlement and save loading after restart were confirmed by the user. Windows ARM64 and both Mac architectures passed release-package installation, startup and detailed-log checks. No 8 GB device test was included, and the published hardware guidance has not been lowered.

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

After restoring an Android backup, we played Ancient Egypt Day 5. After a restart, Day 5 was still available and the balance was 5,690 coins. Windows ARM64 passed binary architecture checks. Both Mac packages were tested for installation. Gameplay on Windows 10, Windows ARM64 and Mac is unverified.

![The Ancient Egypt map with Day 5 unlocked](screenshots/egypt-map.jpg)

[Build and test notes](README.md) · [Licenses](licenses/)
