# PvZ 2 SHUTTLE Original Native

**English** · [简体中文](README.zh-CN.md) · [日本語](README.ja.md)

Play the original Android release of **PvZ 2 SHUTTLE 26.11.1** in a desktop window. The port runs the original game code with the original artwork, audio and rules. Windows x64 translates the game's ARM64 code on your computer.

## Install and play

1. Copy the **SHUTTLE 26.11.1 APK** and **460.9 OBB** (`main.460.com.ea.game.pvz2_shu.obb`) from your Android installation. The 460.11 game core is already in the APK. Android updates have reused the OBB filename, so check your OBB version if the installer rejects it. [OBB update guide](installer/README.md#如果安装器提示-main460-obb-版本不匹配)
2. These installers contain the desktop host and its dependencies. Provide your own APK and OBB, and a save if you want to import progress. [Download 26.11.1 dev.11](https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/tag/original-native-26.11.1-dev.11).
   - On **Windows x64 or ARM64**, run the Setup file ending in `-host-x64.exe` or `-host-arm64.exe`. Select both game files in Setup, then open **PvZ 2 SHUTTLE Original Native (Development)** from Start. The first launch on x64 can take a few minutes while the game code is translated.
   - On a **Mac with Apple Silicon**, run the `-macOS-arm64.pkg` installer. Open **PvZ 2 SHUTTLE** from Applications and select both game files at first launch.
3. Complete the original consent form when it appears. You can start a new game or import your Android progress.

## Saves and resolution

- **Import or export a save.** On Windows, close the game and open **SHUTTLE Save Management** from Start. On Mac, choose **Save Management…** (**存档管理…**) in the application menu and confirm that the game can close. Choose **Restore Save** (**恢复存档**) and open `pp.dat`, `ppshuttle.dat` or a `.bak` file containing a valid SHUTTLE player save. After you confirm the restore, the game starts with the imported progress and saves any existing desktop progress as `pp.before-import.dat`. Use **Back Up Save** (**备份存档**) to export the current save.
- **Change resolution for the next launch.** On Windows, close the game and open **SHUTTLE Settings** from Start. On Mac, use the application menu. Turn off **High resolution (next launch)** to use standard resolution for one launch. High resolution is restored for the launch after that.
- **Reinstall on Windows.** Setup can reuse the game files when upgrading in the same directory. Uninstalling keeps your desktop saves and game settings. Reinstall in the same directory and select the original APK and OBB again to resume play.

## Controls

| Input | In-game action |
| --- | --- |
| Mouse click or drag | Tap or swipe. Click a lawn tile after selecting a card to plant. |
| `1`–`8` on the number row or keypad | Select the corresponding card slot during battle. |
| `S` | Select the shovel during battle. |
| Space | Tap at the pointer. Point to a lawn tile to plant. |
| `P` | Open the original pause menu while the pause button is visible. Click Resume (继续) to return. |
| `Esc` | Send Android's Back action. |

Release a shortcut key to finish the tap. Text fields and the consent form use their own keyboard controls.

## Platform and content status

| Platform | 26.11.1 dev.11 status |
| --- | --- |
| Windows 10 / 11 x64 | On Windows 11, upgrading from dev.10 kept the current save, previous backup and consent settings. Restore tests locked each save file in turn and verified that both files survived the failed restore with their original contents. Earlier 26.11.1 builds loaded Android progress and ran Renaissance Age Night 2. Windows 10 gameplay is pending. |
| Windows 10 / 11 ARM64 | Setup is available. The host, launcher, consent and graphics binaries passed architecture checks. Gameplay is pending. |
| macOS 14 or later on Apple Silicon | The dev.11 installer passed installation, receipt, file, architecture and signature checks on macOS 15 ARM64 CI. Gameplay is pending. The app is ad-hoc signed, and the package is unsigned and unnotarized. |
| Intel Mac | The game still needs a backend to translate and call ARM64 game code on Darwin x86_64. Installer availability is pending. |

The complete `CDN.26.11` online level archives are unavailable for verification. The 460.9 OBB contains definitions for 1,247 of its 1,248 world-map level nodes, with per-level playability still to be tested. The Android launcher's notice center and incremental update screen remain pending in dev.11, as do full world and special-mode coverage and scene-by-scene graphics and audio comparisons.

[Development and verification notes](README.md) · [Windows installer build](installer/README.md) · [macOS build and verification](macos/README.md) · [Component licenses](licenses/)
