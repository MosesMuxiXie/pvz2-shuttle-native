import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch


INSTALLER = Path(__file__).resolve().parent
BUILD = INSTALLER.parent / "build"
CLANG_BIN = BUILD / "msys" / "clang64" / "bin"
HOST = BUILD / "bin" / "shuttle-window.exe"


class CoreStagingTests(unittest.TestCase):
    def test_verified_core_is_staged_beside_the_apk(self):
        from installer import build_installer

        contents = b"verified SHUTTLE core"
        expected = (
            "shuttle-core-460.11.so",
            len(contents),
            hashlib.sha256(contents).hexdigest(),
        )
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source = root / "libczProject_official.so"
            stage = root / "payload"
            stage.mkdir()
            apk = stage / "shuttle.apk"
            source.write_bytes(contents)
            apk.touch()

            with patch.object(build_installer, "SHUTTLE_CORE", expected, create=True):
                staged = build_installer.stage_shuttle_core(source, stage)

            self.assertEqual(staged, apk.with_name(expected[0]))
            self.assertEqual(staged.read_bytes(), contents)

    def test_core_with_an_unexpected_digest_is_rejected(self):
        from installer import build_installer

        contents = b"changed SHUTTLE core"
        expected = (
            "shuttle-core-460.11.so",
            len(contents),
            hashlib.sha256(b"expected SHUTTLE core").hexdigest(),
        )
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source = root / "libczProject_official.so"
            source.write_bytes(contents)

            with patch.object(build_installer, "SHUTTLE_CORE", expected, create=True):
                with self.assertRaisesRegex(ValueError, r"libczProject_official\.so.*SHA-256"):
                    build_installer.stage_shuttle_core(source, root / "payload")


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
                os.link(CLANG_BIN / dll, runtime / dll)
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


class LauncherTests(unittest.TestCase):
    @unittest.skipUnless((CLANG_BIN / "clang.exe").is_file(), "MSYS2 CLANG64 is required")
    def test_launcher_uses_relative_game_paths_from_its_unicode_directory(self):
        launcher = INSTALLER / "launch.c"
        self.assertTrue(launcher.is_file(), "installer launcher is missing")
        with tempfile.TemporaryDirectory(dir=BUILD) as temp:
            parent = Path(temp)
            installed = parent / "测试 安装"
            installed.mkdir()
            exe = installed / "ShuttleNative.exe"
            stub = parent / "host.c"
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
    const wchar_t *profile = _wgetenv(L"WEBVIEW2_USER_DATA_FOLDER");
    wchar_t expected[32768];
    DWORD length = GetFullPathNameW(L"game-data\\cache\\consent-webview2", ARRAYSIZE(expected), expected, NULL);
    if (profile && length && length < ARRAYSIZE(expected) && !wcscmp(profile, expected))
        fprintf(stderr, "Install-specific WebView2 profile verified.\n");
    return 0;
}
''', encoding="utf-8")
            (installed / "shuttle.apk").touch()
            clang = CLANG_BIN / "clang.exe"
            for args in (
                ["-municode", "-mwindows", f'-DAPP_MUTEX=L"ShuttleLauncherTest-{parent.name}"',
                 str(launcher), "-o", str(exe)],
                [str(stub), "-o", str(installed / "shuttle-window.exe")],
            ):
                subprocess.run([clang, *args], check=True)
            subprocess.run([exe], cwd=parent, timeout=15, check=True)
            log = (installed / "shuttle-startup.log").read_text(encoding="ascii")
            self.assertIn("Game arguments and working directory verified.", log)
            self.assertIn("Install-specific WebView2 profile verified.", log)


if __name__ == "__main__":
    unittest.main()
