import base64
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest
from zipfile import ZIP_DEFLATED, ZipFile


INSTALLER = Path(__file__).resolve().parent
BUILD = Path(os.environ.get("SHUTTLE_BUILD_DIR", INSTALLER.parent / "build")).resolve()
CLANG_BIN = Path(os.environ.get("SHUTTLE_CLANG64", BUILD / "msys" / "clang64")) / "bin"
HOST = BUILD / "bin" / "shuttle-window.exe"


class RuntimeDependencyTests(unittest.TestCase):
    @unittest.skipUnless((BUILD / "win-arm64" / "shuttle-window.exe").exists(),
                         "build the Windows ARM64 host first")
    def test_arm64_host_and_mixed_payload(self):
        from installer.build_installer import runtime_dependencies

        host = BUILD / "win-arm64" / "shuttle-window.exe"
        readobj = CLANG_BIN / "llvm-readobj.exe"
        self.assertEqual(runtime_dependencies(readobj, [host], host.parent, "arm64"), [])
        with self.assertRaisesRegex(ValueError, "expected a Windows arm64 binary"):
            runtime_dependencies(readobj, [host, HOST], CLANG_BIN, "arm64")

    @unittest.skipUnless(HOST.is_file(), "build the native window host first")
    def test_missing_transitive_runtime_dll_is_reported(self):
        self.assertTrue((INSTALLER / "build_installer.py").is_file(),
                        "installer builder is missing")
        from installer.build_installer import runtime_dependencies

        with tempfile.TemporaryDirectory(dir=BUILD) as temp:
            runtime = Path(temp)
            for dll in ("libLLVM-23.dll", "libwinpthread-1.dll"):
                shutil.copyfile(CLANG_BIN / dll, runtime / dll)
            with self.assertRaisesRegex(ValueError, r"libLLVM-23\.dll.*libffi-8\.dll"):
                runtime_dependencies(CLANG_BIN / "llvm-readobj.exe", [HOST], runtime)

    @unittest.skipUnless(HOST.is_file(), "build the native window host first")
    def test_native_host_dependencies_include_transitive_libraries(self):
        self.assertTrue((INSTALLER / "build_installer.py").is_file(),
                        "installer builder is missing")
        from installer.build_installer import runtime_dependencies

        dependencies = runtime_dependencies(CLANG_BIN / "llvm-readobj.exe", [HOST], CLANG_BIN)
        self.assertEqual({path.name.lower() for path in dependencies}, {
            "libllvm-23.dll", "libwinpthread-1.dll", "libc++.dll", "libffi-8.dll",
            "libiconv-2.dll", "libxml2-16.dll", "libzstd.dll", "zlib1.dll",
        })


@unittest.skipUnless(HOST.is_file(), "build the native window host first")
class AppIconTests(unittest.TestCase):
    # A generated 192x192 lossless WebP with red, half-transparent green,
    # transparent, and blue quadrants.
    IMAGE = base64.b64decode(
        "UklGRkIAAABXRUJQVlA4TDUAAAAvv8AvEB8w/wKCIv9HExAU+T+agKDouuUCeGcC0YCFJz3pSXVVEtH/CQhe/P4blHDj99+gAAA="
    )
    MEMBER = "res/mipmap-xxxhdpi/pvz2_icon.webp"

    def setUp(self):
        temp = tempfile.TemporaryDirectory(dir=BUILD)
        self.addCleanup(temp.cleanup)
        self.install = Path(temp.name) / "图标 测试"
        self.install.mkdir()
        self.ico = self.install / "shuttle.ico"
        self.env = dict(os.environ, PATH=str(CLANG_BIN) + os.pathsep + os.environ.get("PATH", ""))

    def generate(self, member, payload):
        with ZipFile(self.install / "shuttle.apk", "w", compression=ZIP_DEFLATED) as apk:
            apk.writestr(member, payload)
        return subprocess.run([HOST, "--write-app-icon"], cwd=self.install, env=self.env,
                              capture_output=True, timeout=15)

    def test_generates_icon_from_the_android_launcher_image(self):
        run = self.generate(self.MEMBER, self.IMAGE)
        self.assertEqual(run.returncode, 0, run.stderr)
        icon = self.ico.read_bytes()
        reserved, image_type, count = struct.unpack_from("<HHH", icon)
        self.assertEqual((reserved, image_type), (0, 1))
        images = {}
        for index in range(count):
            width, height, _, _, planes, bits, length, offset = struct.unpack_from(
                "<BBBBHHII", icon, 6 + 16 * index)
            self.assertEqual((width, planes, bits), (height, 1, 32))
            images[width] = icon[offset:offset + length]
        self.assertTrue({16, 32, 48, 192}.issubset(images))
        original = images[192]
        self.assertEqual(struct.unpack_from("<III", original), (40, 192, 384))

        def pixel(x, y):
            offset = 40 + ((191 - y) * 192 + x) * 4
            return original[offset:offset + 4]

        self.assertEqual(pixel(20, 20), bytes((0, 0, 255, 255)))
        self.assertEqual(pixel(160, 20), bytes((0, 255, 0, 128)))
        self.assertEqual(pixel(20, 160), bytes((0, 0, 0, 0)))
        self.assertEqual(pixel(160, 160), bytes((255, 0, 0, 255)))

    def test_invalid_or_missing_image_leaves_previous_icon_usable(self):
        run = self.generate(self.MEMBER, self.IMAGE)
        self.assertEqual(run.returncode, 0, run.stderr)
        previous = self.ico.read_bytes()
        for member, payload in (("res/another_icon.webp", self.IMAGE), (self.MEMBER, b"invalid WebP")):
            with self.subTest(member=member):
                self.assertEqual(self.generate(member, payload).returncode, 1)
                self.assertEqual(self.ico.read_bytes(), previous)
                self.assertCountEqual([path.name for path in self.install.iterdir()],
                                      ["shuttle.apk", "shuttle.ico"])


@unittest.skipUnless(HOST.is_file(), "build the native window host first")
class StartupFailureTests(unittest.TestCase):
    def test_invalid_apk_reports_stage_and_filename(self):
        with tempfile.TemporaryDirectory(dir=BUILD) as folder:
            (Path(folder) / "incomplete.apk").write_bytes(b"not a zip")
            env = dict(os.environ, PATH=str(CLANG_BIN) + os.pathsep + os.environ.get("PATH", ""))
            result = subprocess.run([HOST, "incomplete.apk", "game-data", "libEGL.dll", "libGLESv2.dll"],
                                    cwd=folder, env=env, capture_output=True, timeout=20)
            self.assertEqual(result.returncode, 1, result.stderr)
            self.assertIn(b"startup failure: APK loading: incomplete.apk", result.stderr)


@unittest.skipUnless((CLANG_BIN / "clang.exe").is_file(), "MSYS2 CLANG64 is required")
class LauncherTests(unittest.TestCase):
    @staticmethod
    def player_save(profile):
        return (
            b"RTON\x01\0\0\0"
            b"\x90\x07objects\x86\xfd\x01\x85"
            b"\x90\x08objclass\x90\x0aPlayerInfo"
            b"\x90\x07objdata\x85\x90\x04Name\x81"
            + bytes([len(profile)]) + profile
            + b"\xff\xff\xfe\xffDONE"
        )

    def setUp(self):
        launcher = INSTALLER / "launch.c"
        self.assertTrue(launcher.is_file(), "installer launcher is missing")
        temp = tempfile.TemporaryDirectory(dir=BUILD)
        self.addCleanup(temp.cleanup)
        self.parent = Path(temp.name)
        self.installed = self.parent / "测试 安装"
        self.installed.mkdir()
        self.exe = self.installed / "ShuttleNative.exe"
        (self.installed / "game-data/sdcard/Android/obb/com.ea.game.pvz2_shu").mkdir(parents=True)
        (self.installed / "game-data/sdcard/Android/obb/com.ea.game.pvz2_shu/main.460.com.ea.game.pvz2_shu.obb").touch()
        self.choice = self.installed / "launcher-choice.txt"
        launcher_stub = self.parent / "launcher-stub.c"
        launcher_stub.write_text(r'''#include <stdio.h>
#include <wchar.h>
__declspec(dllexport) int __cdecl shuttle_launcher(const wchar_t *tag, int ready, int bundled,
 int *high, int *fps, wchar_t *path, size_t capacity, void (__cdecl *saves)(void)) {
    (void)tag; (void)bundled; (void)path; (void)capacity; (void)saves;
    if (!ready) return 0;
    FILE *file = fopen("launcher-choice.txt", "r");
    if (!file) return 1;
    int play = 0;
    if (fscanf(file, "%d %d %d", &play, high, fps) != 3) play = 0;
    fclose(file);
    return play;
}
''', encoding="utf-8")
        self.save = self.installed / "game-data/sdcard/Android/data/com.ea.game.pvz2_shu/files/No_Backup/pp.dat"
        self.previous = self.save.with_name("pp.before-import.dat")
        self.local_data = self.parent / "本地 用户数据"
        self.local_data.mkdir()
        self.log = self.local_data / "PvZ2SHUTTLE/OriginalNative/shuttle-startup.log"
        stub = self.parent / "host.c"
        stub.write_text(r'''
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

int main(int argc, char **argv)
{
    if (argc != 5 || strcmp(argv[1], "shuttle.apk") ||
        strcmp(argv[2], "game-data") || strcmp(argv[3], "libEGL.dll") ||
        strcmp(argv[4], "libGLESv2.dll"))
        return 1;
    FILE *file = fopen(argv[1], "rb");
    if (!file) return 2;
    fclose(file);
    const char *opt = getenv("TL_X64_OPT");
    if (!opt || strcmp(opt, "0")) return 3;
    fprintf(stderr, "Game arguments and working directory verified.\n");
    const char *quality = getenv("SHUTTLE_HIGH_RESOLUTION");
    fprintf(stderr, "High resolution: %s\n", quality ? quality : "default");
    const char *fps = getenv("SHUTTLE_FPS_LIMIT");
    fprintf(stderr, "Frame cap: %s\n", fps ? fps : "default");
    const wchar_t *profile = _wgetenv(L"WEBVIEW2_USER_DATA_FOLDER");
    wchar_t expected[32768];
    DWORD length = GetFullPathNameW(L"game-data\\cache\\consent-webview2", ARRAYSIZE(expected), expected, NULL);
    if (profile && length && length < ARRAYSIZE(expected) && !wcscmp(profile, expected))
        fprintf(stderr, "Install-specific WebView2 profile verified.\n");
    FILE *save = fopen("game-data/sdcard/Android/data/com.ea.game.pvz2_shu/files/No_Backup/pp.dat", "rb");
    if (save) {
        unsigned char bytes[256];
        size_t count = fread(bytes, 1, sizeof(bytes), save);
        if (count > 1) fwrite(bytes, 1, count, stdout);
        fclose(save);
    }
    return 0;
}
''', encoding="utf-8")
        (self.installed / "shuttle.apk").touch()
        clang = CLANG_BIN / "clang.exe"
        resource = self.parent / "launcher-settings.o"
        subprocess.run([CLANG_BIN / "windres.exe", "-I", INSTALLER, "-i", INSTALLER / "settings.rc",
                        "-O", "coff", "-o", resource], check=True)
        for args in (
            ["-municode", "-mwindows", f'-DAPP_MUTEX=L"ShuttleLauncherTest-{self.parent.name}"',
             str(launcher), str(INSTALLER / "settings.c"), str(resource),
             str(INSTALLER / "saves.c"), str(INSTALLER.parent / "save-profile.c"),
             "-o", str(self.exe),
             "-lcomdlg32", "-lshell32", "-lgdi32"],
            ["-shared", str(launcher_stub), "-o", str(self.installed / "shuttle-consent.dll")],
            [str(stub), "-o", str(self.installed / "shuttle-window.exe")],
        ):
            subprocess.run([clang, *args], check=True)

    def launch(self, *args, check=True):
        env = dict(os.environ, LOCALAPPDATA=str(self.local_data))
        return subprocess.run([self.exe, *args], cwd=self.parent, env=env, timeout=15, check=check)

    def write_current_save(self, contents):
        self.save.parent.mkdir(parents=True, exist_ok=True)
        self.save.write_bytes(contents)

    def test_startup_report_preserves_previous_session(self):
        self.launch()
        first = self.log.read_bytes()
        self.assertIn(b"session started", first)
        self.assertIn(b"release=original-native-26.11.1", first)
        self.assertIn(b"host exit code: 0", first)
        self.assertFalse((self.installed / self.log.name).exists())
        self.launch()
        self.assertEqual(self.log.with_name("shuttle-startup.previous.log").read_bytes(), first)

    def test_busy_log_does_not_block_play_or_destroy_diagnostics(self):
        self.log.parent.mkdir(parents=True)
        self.log.write_bytes(b"prior failure")
        with self.log.open("rb"):
            self.launch()
        self.assertEqual(self.log.read_bytes(), b"prior failure")
        fallback = self.log.with_name("shuttle-startup.fallback.log")
        self.assertIn(b"Game arguments and working directory verified.", fallback.read_bytes())

    def test_launcher_uses_relative_game_paths_from_its_unicode_directory(self):
        self.launch()
        log = self.log.read_text(encoding="ascii")
        self.assertIn("Game arguments and working directory verified.", log)
        self.assertIn("Install-specific WebView2 profile verified.", log)

    def test_default_entry_waits_for_play_and_passes_graphics_choices(self):
        self.choice.write_text("0 0 30", encoding="ascii")
        self.launch()
        self.assertFalse(self.log.exists())
        self.choice.write_text("1 0 30", encoding="ascii")
        self.launch()
        log = self.log.read_text(encoding="ascii")
        self.assertIn("High resolution: 0", log)
        self.assertIn("Frame cap: 30", log)

    def test_restore_android_save_and_load_it_through_the_normal_host(self):
        config = self.installed / "game-data/config"
        config.mkdir(parents=True)
        (config / "launcher.ini").write_text("[Graphics]\nHighResolution=0\n", encoding="ascii")
        old_save = self.player_save(b"desktop profile")
        imported = self.player_save(b"android profile")
        self.write_current_save(old_save)
        backup = self.parent / "手机 存档.dat"
        backup.write_bytes(imported)

        self.launch("--import-save", backup.name)
        self.assertIn(b"High resolution: 0", self.log.read_bytes())

        self.assertEqual(self.save.read_bytes(), imported)
        self.assertEqual(self.previous.read_bytes(), old_save)
        self.assertEqual(backup.read_bytes(), imported)
        self.assertIn(b"android profile", self.log.read_bytes())

        self.launch()

        self.assertIn(b"android profile", self.log.read_bytes())
        self.assertNotIn(b"High resolution: 0", self.log.read_bytes())

    def test_restore_on_first_launch_creates_the_save_directory(self):
        imported = self.player_save(b"first launch profile")
        backup = self.parent / "pp.dat"
        backup.write_bytes(imported)

        self.launch("--import-save", backup)

        self.assertEqual(self.save.read_bytes(), imported)
        self.assertFalse(self.previous.exists())
        self.assertIn(b"first launch profile", self.log.read_bytes())

    def test_corrupt_save_does_not_replace_existing_progress_or_start_the_host(self):
        old_save = self.player_save(b"desktop profile")
        self.write_current_save(old_save)
        backup = self.parent / "damaged.dat"
        valid = self.player_save(b"other profile")
        # Keep the recognizable header, class and footer. The byte in the
        # middle is an invalid RTON value tag for the Name property.
        backup.write_bytes(valid.replace(b"Name\x81", b"Name\xa0"))

        result = self.launch("--import-save", backup, check=False)

        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(self.save.read_bytes(), old_save)
        self.assertFalse(self.previous.exists())
        self.assertFalse(self.log.exists())

    def test_locked_save_preserves_both_generations_on_failed_restore(self):
        current = self.player_save(b"current")
        previous = self.player_save(b"previous")
        self.write_current_save(current)
        source = self.parent / "pp.dat.bak"
        source.write_bytes(self.player_save(b"incoming"))

        for locked in (self.save, self.previous):
            self.previous.write_bytes(previous)
            with self.subTest(locked=locked.name), locked.open("rb"):
                result = self.launch("--import-save", source, check=False)
                self.assertNotEqual(result.returncode, 0)
                self.assertEqual(self.save.read_bytes(), current)
                self.assertEqual(self.previous.read_bytes(), previous)
                self.assertFalse(self.log.exists())
                self.assertCountEqual(self.save.parent.iterdir(), [self.save, self.previous])

    def test_backup_exports_android_save_without_starting_the_host(self):
        current = self.player_save(b"backup profile")
        self.write_current_save(current)
        backup = self.parent / "导出 存档.dat"

        self.launch("--backup-save", backup.name)

        self.assertEqual(backup.read_bytes(), current)
        self.assertEqual(self.save.read_bytes(), current)
        self.assertFalse(self.log.exists())


if __name__ == "__main__":
    unittest.main()
