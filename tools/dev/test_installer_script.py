"""Contract guards for the native Windows installer script.

The installer is not built here (that needs ISCC); this file only proves the script
still says the things the plan requires: a per-user install, the CMake staging as its
single input, a shortcut and post-install run that both open the game executable, and no
inheritance of the legacy rule that deleted a save file from the install folder.
"""
from __future__ import annotations

import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
ISS = ROOT / "installer/PvZ2SHUTTLE-native.iss"
LEGACY_ISS = ROOT / "installer/PvZ2SHUTTLE.iss"
BUILD = ROOT / "tools/build_installer.ps1"

# The two installers are separate products: the native one must never share the Python
# build's identity, or Windows would treat an upgrade as a downgrade and reuse its files.
NATIVE_APP_ID = "{{C2A7F1D4-9B6E-4E2A-8F3C-5D1B7A9E4F60}"
LEGACY_APP_ID = "{{8B3E4B3A-6C43-4B7E-9E55-2D6B4A1E7C21}"


class InstallerScriptTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.text = ISS.read_text(encoding="utf-8")
        cls.lines = [line.strip() for line in cls.text.splitlines()]
        # Comments explain the legacy rule; only directives can delete anything.
        cls.active = "\n".join(line.strip() for line in cls.text.splitlines()
                               if not line.strip().startswith(";"))

    def test_install_is_per_user(self):
        self.assertIn("PrivilegesRequired=lowest", self.lines)
        self.assertIn("DefaultDirName={localappdata}\\Programs\\{#AppName}", self.lines)
        # Comments name the legacy machine-wide rule; directives are what run.
        self.assertNotIn("{autopf}", self.active)

    def test_app_id_is_fixed_and_distinct_from_the_python_build(self):
        self.assertIn(f'#define AppId "{NATIVE_APP_ID}"', self.text)
        self.assertIn("AppId={#AppId}", self.lines)
        legacy = LEGACY_ISS.read_text(encoding="utf-8")
        self.assertIn(f"AppId={LEGACY_APP_ID}", legacy)
        self.assertNotEqual(NATIVE_APP_ID, LEGACY_APP_ID)

    def test_input_is_the_cmake_staging(self):
        sources = [line for line in self.lines if line.startswith("Source:")]
        self.assertEqual(len(sources), 1)
        self.assertIn("{#Staging}\\*", sources[0])
        self.assertIn("recursesubdirs", sources[0])
        # The legacy Python dist must never be a source again.
        self.assertNotIn("dist\\PvZ2SHUTTLE\\*", self.text)
        for legacy in ("pygame", "pyinstaller", "build_exe", "python.exe"):
            self.assertNotIn(legacy.lower(), self.text.lower())

    def test_shortcut_and_run_open_the_game(self):
        icons = [line for line in self.lines if line.startswith("Name: \"{auto")]
        self.assertEqual(len(icons), 2)
        for icon in icons:
            self.assertIn('Filename: "{app}\\{#AppExe}"', icon)
        run = [line for line in self.lines if line.startswith("Filename: \"{app}")]
        self.assertEqual(len(run), 1)
        self.assertIn("{#AppExe}", run[0])
        self.assertIn("nowait", run[0])

    def test_user_progress_is_never_deleted(self):
        # Saves live in defaultSavePath, so an uninstaller must not remove any file.
        self.assertNotIn("[UninstallDelete]", self.active)
        self.assertNotIn("save.json", self.active.lower())

    def test_output_is_named_and_pinned(self):
        self.assertIn("OutputDir=..\\build\\installer", self.lines)
        self.assertIn("OutputBaseFilename=PvZ2SHUTTLE-native-{#AppVersion}-setup", self.lines)

    def test_build_script_checks_before_and_after(self):
        script = BUILD.read_text(encoding="utf-8")
        for needle in ("native-dev", "PvZ2SHUTTLE.exe", "content\\plants.json",
                       "ISCC.exe", "Inno Setup 6", "python", "ISCC failed", "sha256"):
            self.assertIn(needle, script)


if __name__ == "__main__":
    unittest.main()
