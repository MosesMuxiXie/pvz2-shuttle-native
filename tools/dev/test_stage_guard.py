"""The packaging script deletes its staging directory, so it must refuse targets that are
not its own. These cases run the guard alone (`-CheckStage`), never the build or a real
delete: an unsafe target has to fail before cmake is ever invoked.

Subprocess output is captured as bytes and decoded explicitly. `text=True` decodes with the
parent locale (cp936 here), which turns a UTF-8 diagnostic from the shell into a decode
error and then a `None` concatenation - that was W10-01, not a guard failure.
"""

import pathlib
import shutil
import subprocess
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "tools" / "build_native_windows.ps1"


def shells() -> list[str]:
    found = [shutil.which(name) for name in ("pwsh", "powershell")]
    return [path for path in found if path]


def run(stage: str, shell: str) -> subprocess.CompletedProcess:
    """Run the stage guard and return a result whose streams are already text."""
    raw = subprocess.run(
        [shell, "-NoProfile", "-NonInteractive", "-File", str(SCRIPT), "-StageDir", stage, "-CheckStage"],
        cwd=str(ROOT),
        capture_output=True,
        timeout=180,
    )
    return subprocess.CompletedProcess(
        raw.args,
        raw.returncode,
        decode(raw.stdout),
        decode(raw.stderr),
    )


def decode(blob: bytes | None) -> str:
    """Decode a captured stream without trusting the parent locale.

    PowerShell 7 writes UTF-8; Windows PowerShell writes the OEM code page. Try strict
    UTF-8 first, then the local bare encoding, and never return None so a failure message
    can always be composed.
    """
    if not blob:
        return ""
    for encoding in ("utf-8", "oem", "gbk"):
        try:
            return blob.decode(encoding)
        except (UnicodeDecodeError, LookupError):
            continue
    return blob.decode("utf-8", errors="replace")


class StageGuardTest(unittest.TestCase):
    def guard_rejects(self, stage: str, expected: str) -> None:
        available = shells()
        if not available:
            self.skipTest("no PowerShell interpreter is available")
        for shell in available:
            with self.subTest(shell=pathlib.Path(shell).name, stage=stage):
                result = run(stage, shell)
                message = result.stderr + result.stdout
                self.assertNotEqual(result.returncode, 0, message)
                self.assertIn(expected, message)

    def test_drive_root_is_refused(self):
        self.guard_rejects("C:\\", "refusing to stage")

    def test_repository_root_is_refused(self):
        self.guard_rejects(str(ROOT), "repository root")

    def test_source_directory_is_refused(self):
        self.guard_rejects(str(ROOT / "native"), "refusing to stage")

    def test_outside_the_repository_is_refused(self):
        self.guard_rejects("C:\\Windows\\Temp\\pvz-unrelated", "outside the repository")

    def test_build_root_is_refused(self):
        self.guard_rejects(str(ROOT / "build"), "refusing to stage")

    def test_build_directory_is_refused(self):
        self.guard_rejects(str(ROOT / "build" / "desktop"), "refusing to stage")

    def test_wildcard_is_refused(self):
        self.guard_rejects(str(ROOT / "dist" / "*"), "wildcard")

    def test_dist_root_is_refused(self):
        self.guard_rejects(str(ROOT / "dist"), "refusing to stage")

    def test_allowed_target_is_absolute_and_inside_dist(self):
        available = shells()
        if not available:
            self.skipTest("no PowerShell interpreter is available")
        result = run(str(ROOT / "dist" / "native-dev"), available[0])
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assertIn(str(ROOT / "dist" / "native-dev"), result.stdout)

    def test_guard_precedes_deletion_and_install(self):
        text = SCRIPT.read_text(encoding="utf-8")
        guard = text.index("Resolve-StageDir $StageDir $root $BuildDir")
        self.assertLess(guard, text.index("Remove-Item -LiteralPath $StageDir"))
        self.assertLess(guard, text.index("--install"))
        self.assertIn("function Resolve-StageDir", text)
        self.assertNotIn("-Recurse -Force $StageDir }", text)


if __name__ == "__main__":
    unittest.main()
