from contextlib import redirect_stderr
from io import StringIO
from pathlib import Path
import unittest

from inputs import APK, OBB, SHUTTLE_CORE
from installer import build_installer


class InstallerEditionTests(unittest.TestCase):
    def test_public_build_accepts_no_original_game_files(self):
        args = build_installer.parse_args(["--host-only", "--arch", "arm64"])
        self.assertIsNone(args.apk)
        self.assertIsNone(args.obb)
        self.assertIsNone(args.core)
        defines = build_installer.installer_defines(args)
        self.assertEqual(defines["HostOnly"], "1")
        self.assertEqual(defines["TargetArch"], "arm64")
        self.assertEqual(defines["OutputName"],
                         "PvZ2SHUTTLE-OriginalNative-Setup-26.10.1-dev-host-arm64")
        for prefix, (_, size, digest) in (("Apk", APK), ("Obb", OBB), ("Core", SHUTTLE_CORE)):
            self.assertEqual(defines[f"{prefix}Size"], str(size))
            self.assertEqual(defines[f"{prefix}Digest"], digest)

    def test_local_build_preserves_bundle_interface_and_output_name(self):
        args = build_installer.parse_args(["original.apk", "original.obb", "--core", "update.so"])
        self.assertEqual(args.apk, Path("original.apk"))
        self.assertEqual(args.obb, Path("original.obb"))
        self.assertEqual(args.core, Path("update.so"))
        defines = build_installer.installer_defines(args)
        self.assertEqual(defines["HostOnly"], "0")
        self.assertEqual(defines["OutputName"],
                         "PvZ2SHUTTLE-OriginalNative-Setup-26.10.1-dev-x64")

    def test_public_build_rejects_explicit_original_game_files(self):
        for argv in (["original.apk"], ["original.apk", "original.obb"], ["--core", "update.so"]):
            with self.subTest(argv=argv):
                stderr = StringIO()
                with redirect_stderr(stderr), self.assertRaises(SystemExit) as exc:
                    build_installer.parse_args(["--host-only", *argv])
                self.assertEqual(exc.exception.code, 2)
                self.assertIn("--host-only does not accept original game files", stderr.getvalue())
