# PvZ 2 SHUTTLE desktop port

**English** · [简体中文](docs/README.zh-CN.md) · [日本語](docs/README.ja.md)

Play the original Android release of **PvZ 2 SHUTTLE 26.11.1** in a desktop window. The port runs the original game code and uses its artwork, audio and rules. The desktop host provides the window, graphics, audio and input. On Windows x64 it translates the game's ARM64 instructions locally.

## Start playing

1. Gather the **26.11.1 APK** and **460.9 OBB** (`main.460.com.ea.game.pvz2_shu.obb`) from your Android installation. The host loads the 460.11 core directly from the APK. [OBB update guide](original-native/installer/README.md)
2. Download the installer for your computer from the [dev.11 release](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-dev.11). On Windows, run the Setup file ending in `-host-x64.exe` or `-host-arm64.exe`, select both files in the wizard, then launch the game from Start. On Apple Silicon, install the `-macOS-arm64.pkg`, open the game from Applications, and select the files on first launch.
3. Complete the original consent screen when prompted. To continue an Android game, follow the save import steps below.

On Windows, close the game, open **SHUTTLE Settings** from Start and set **High resolution (next launch)**. On Mac, use the same option in the application menu. Turn it off to use standard resolution for one launch. The following launch defaults to high resolution, as on Android.

### Import an Android save

On Windows, close the game and open **SHUTTLE Save Management** from Start. On Mac, open **存档管理** (Save Management) in the application menu and confirm the restart. Choose **恢复存档** (Restore Save), select your Android `pp.dat`, `ppshuttle.dat`, or a `.bak` file containing a SHUTTLE player save, and confirm. The game starts with the imported progress. Your previous desktop save is backed up as `pp.before-import.dat`. Use **备份存档** (Back Up Save) to export your current progress.

## Controls

| Input | In-game action |
| --- | --- |
| Mouse click / drag | Tap or swipe as on Android. Click the lawn to plant a selected card. |
| `1`–`8` (number row or keypad) | Select the corresponding card slot on the left during battle. |
| `S` | Select the shovel during battle. |
| Space | Tap at the pointer. Place the pointer over a lawn tile to plant. |
| `P` | Open the original pause menu when the pause button is visible. Click Resume (继续) to return. |
| `Esc` | Send the Android Back action. |

Release a shortcut key to finish the tap. Text fields and the consent form use their own keyboard controls.

## Platforms

| Platform | Installer and verification |
| --- | --- |
| Windows 10 / 11 x64 | On Windows 11 x64, a fresh 26.11.1 Setup displayed the original consent form. The installed game loaded an Android save and ran Renaissance Age Night 2. Windows 10 gameplay remains unverified. |
| Windows 10 / 11 ARM64 | 26.11.1 Setup built. The host, launcher, consent and graphics binaries were checked for ARM64. Gameplay remains unverified. |
| macOS 14+ on Apple Silicon | 26.11.1 package installed on a macOS 15 ARM64 CI runner. The installed files, receipt, app signature and architecture passed verification. Gameplay remains unverified. The app is ad-hoc signed. The installer is unsigned and unnotarized. |
| Intel Mac | In development. The window and consent components build for x86_64. Executing the ARM64 game code still requires a translation and call backend. No installer yet. |

## Porting progress

| Release | Milestone |
| --- | --- |
| dev.4 | The 26.10.1 build uses the same `CDN.26.10` cache directory as Android. |
| dev.5 | Pause, resume, card selection, planting and shoveling verified in Renaissance Age Night 2 on Windows 11 x64. |
| dev.6 | Published two Windows installers and an Apple Silicon package. Verified Android save import and planting with Space on Windows 11 x64. |
| dev.7 | Matched Android high-resolution rendering on 26.10.1. Verified that the x64 installer starts the game and loads its save. Rebuilt the ARM64 installer and Apple Silicon package. |
| dev.8 | Published Windows x64, Windows ARM64 and Apple Silicon installers for the 26.11.1 APK. The Windows 11 x64 game queried the CDN.26.11 cache. Full online level content remains unverified. |
| dev.9 | The installers use only the APK and OBB. On Windows 11 x64, uninstalling and reinstalling preserved the imported profile, its previous backup and the consent settings. The reinstalled game loaded the profile. |
| dev.10 | Select the original standard or high resolution for the next launch on Windows and Apple Silicon. |
| dev.11 | The save picker accepts Android backup files. On Windows 11 x64, a blocked restore preserved both the active save and previous backup. |

Windows playtests for 26.10.1 covered the tutorial, Renaissance Age Night 2, the Almanac, ability cards and the jukebox. Of 1,248 world-map nodes, 1,247 match level definitions in the OBB. The complete online level archive is still missing. All-world coverage, special modes and scene-by-scene graphics and audio parity remain under verification.

## Build and project history

[Implementation and test notes](original-native/README.md) · [Windows installer build](original-native/installer/README.md) · [macOS build and verification](original-native/macos/README.md)

Builders supply their own original game files. Installer output goes to `original-native/build/installer/`. Reflourished-Darwin derivatives use GPL-2.0-or-later. The Windows x64 host links ScarletNX under GPL-3.0. [Component licenses](original-native/licenses/)

Original-port release tags begin with `original-native-`. Tag `v26.10.1` and its Windows and universal macOS builds belong to the earlier [Reimagined project](https://github.com/MosesMuxiXie/pvz2-shuttle-native/tree/archive/reimagined-2026-12-10).
