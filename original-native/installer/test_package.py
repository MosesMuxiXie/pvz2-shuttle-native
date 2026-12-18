from contextlib import redirect_stderr
from io import StringIO
from pathlib import Path
import os
import tempfile
import unittest

from inputs import APK, OBB
from installer import build_installer


class InstallerEditionTests(unittest.TestCase):
    def test_outdated_launcher_cannot_enter_t1_package(self):
        with tempfile.TemporaryDirectory() as work:
            dll = Path(work) / "shuttle-consent.dll"
            with self.assertRaisesRegex(ValueError, "Missing launcher DLL"):
                build_installer.check_launcher_build(dll)
            dll.write_bytes(b"fixture")
            os.utime(dll, (1, 1))
            with self.assertRaisesRegex(ValueError, "older than its inputs"):
                build_installer.check_launcher_build(dll)
            dll.touch()
            build_installer.check_launcher_build(dll)

    def test_isolated_build_cannot_replace_the_public_package(self):
        release = build_installer.installer_defines(build_installer.parse_args(["--host-only"]))
        test = build_installer.installer_defines(build_installer.parse_args(["--host-only", "--isolated-test"]))
        self.assertNotIn("IsolatedTest", release)
        self.assertEqual(test["IsolatedTest"], "1")
        self.assertEqual(test["OutputName"], "TEST-" + release["OutputName"])

    def test_desktop_release_identifiers(self):
        tag = build_installer.parse_args(["--host-only"]).release_tag
        self.assertEqual(tag, "original-native-26.11.1-t2")
        self.assertEqual(build_installer.parse_args([
            "--host-only", "--release-tag", "original-native-26.11.1-r9.2"
        ]).release_tag, "original-native-26.11.1-r9.2")
        self.assertIn(tag, (build_installer.ROOT / "installer/launch.c").read_text(encoding="utf-8"))
        self.assertIn("original-native-26.11.1-t2", (build_installer.ROOT / "macos/launcher.m").read_text(encoding="utf-8"))
        self.assertIn("RELEASE_TAG", (build_installer.ROOT / "macos/package.py").read_text(encoding="utf-8"))
        self.assertIn("original-native-26.11.1-t2", (build_installer.ROOT / "macos/tests/package_offline.sh").read_text(encoding="utf-8"))

    def test_signed_release_manifest_uses_stable_latest_release_asset(self):
        windows_launcher = (build_installer.ROOT / "consent-ui/shuttle-launcher.cpp").read_text(encoding="utf-8")
        mac_launcher = (build_installer.ROOT / "macos/launcher.m").read_text(encoding="utf-8")
        latest_asset = "releases/latest/download/desktop-release-manifest.json"
        self.assertIn(latest_asset, windows_launcher)
        self.assertIn(latest_asset, mac_launcher)
        self.assertIn("url == release_manifest_url", windows_launcher)
        self.assertIn("release-assets.githubusercontent.com", mac_launcher)

    def test_public_build_accepts_no_original_game_files(self):
        args = build_installer.parse_args(["--host-only", "--arch", "arm64"])
        self.assertIsNone(args.apk)
        self.assertIsNone(args.obb)
        self.assertIsNone(args.core)
        defines = build_installer.installer_defines(args)
        self.assertEqual(defines["HostOnly"], "1")
        for prefix, (_, size, digest) in (("Apk", APK), ("Obb", OBB)):
            self.assertEqual(defines[f"{prefix}Size"], str(size))
            self.assertEqual(defines[f"{prefix}Digest"], digest)

    def test_public_build_uses_release_names_for_both_architectures(self):
        for arch, name in (
            ("x64", "PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-x64"),
            ("arm64", "PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-arm64"),
        ):
            with self.subTest(arch=arch):
                args = build_installer.parse_args(["--host-only", "--arch", arch])
                defines = build_installer.installer_defines(args)
                self.assertEqual(defines["TargetArch"], arch)
                self.assertEqual(defines["OutputName"], name)

    def test_local_build_preserves_bundle_interface_and_output_name(self):
        args = build_installer.parse_args(["original.apk", "original.obb", "--core", "update.so"])
        self.assertEqual(args.apk, Path("original.apk"))
        self.assertEqual(args.obb, Path("original.obb"))
        self.assertEqual(args.core, Path("update.so"))
        defines = build_installer.installer_defines(args)
        self.assertEqual(defines["HostOnly"], "0")
        self.assertEqual(defines["OutputName"],
                         "PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-dev-x64")

    def test_offline_release_embeds_data_and_uses_architecture_specific_names(self):
        for arch in ("x64", "arm64"):
            for options, variant, bootstrap in (
                ([], "Offline", "1"),
                (["--bundle-webview2"], "Offline-Complete", "0"),
            ):
                with self.subTest(arch=arch, variant=variant):
                    args = build_installer.parse_args([
                        "--offline", "--arch", arch, *options, "original.apk", "original.obb",
                    ])
                    defines = build_installer.installer_defines(args)
                    self.assertEqual(defines["HostOnly"], "0")
                    self.assertEqual(defines["Offline"], "1")
                    self.assertEqual(defines["WebView2Bootstrap"], bootstrap)
                    self.assertEqual(defines["TargetArch"], arch)
                    self.assertEqual(defines["OutputName"],
                                     f"PvZ2SHUTTLE-OriginalNative-{variant}-Setup-26.11.1-Windows-{arch}")

    def test_invalid_offline_combinations_are_rejected(self):
        for argv in (["--offline"], ["--offline", "original.apk"],
                     ["--offline", "--host-only"], ["--host-only", "--bundle-webview2"],
                     ["--bundle-webview2", "original.apk", "original.obb"],
                     ["--offline", "--arch", "x64", "--aot-manifest", "manifest.json",
                      "original.apk", "original.obb"],
                     ["--offline", "--arch", "x64", "--aot-host", "host.exe",
                      "original.apk", "original.obb"]):
            with self.subTest(argv=argv), redirect_stderr(StringIO()), self.assertRaises(SystemExit) as exc:
                build_installer.parse_args(argv)
            self.assertEqual(exc.exception.code, 2)

    def test_public_build_rejects_explicit_original_game_files(self):
        for argv in (["original.apk"], ["original.apk", "original.obb"], ["--core", "update.so"]):
            with self.subTest(argv=argv):
                stderr = StringIO()
                with redirect_stderr(stderr), self.assertRaises(SystemExit) as exc:
                    build_installer.parse_args(["--host-only", *argv])
                self.assertEqual(exc.exception.code, 2)
                self.assertIn("--host-only does not accept original game files", stderr.getvalue())

    def test_aot_package_requires_the_host_built_with_its_manifest(self):
        with redirect_stderr(StringIO()) as error, self.assertRaises(SystemExit) as exc:
            build_installer.parse_args([
                "--offline", "--aot-manifest", "manifest.json", "original.apk", "original.obb",
            ])
        self.assertEqual(exc.exception.code, 2)
        self.assertIn("--aot-host from the same build artifact", error.getvalue())
