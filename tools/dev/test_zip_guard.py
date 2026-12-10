"""The archive target is chosen before any build side effect, so it gets its own guard.

`-CheckZip` runs the whole validation path (stage directory *and* archive path) and stops
before cmake, before the staging delete and before the archive is written. These cases run
only that switch: a bad archive target must fail while nothing on disk has moved.
"""

import os
import pathlib
import shutil
import subprocess
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "tools" / "build_native_windows.ps1"
STAGE = ROOT / "dist" / "zip-guard-stage"


def shells() -> list[str]:
    found = [shutil.which(name) for name in ("pwsh", "powershell")]
    return [path for path in found if path]


def decode(blob: bytes | None) -> str:
    if not blob:
        return ""
    for encoding in ("utf-8", "oem", "gbk"):
        try:
            return blob.decode(encoding)
        except (UnicodeDecodeError, LookupError):
            continue
    return blob.decode("utf-8", errors="replace")


def check(
    zip_path: str,
    shell: str,
    stage: pathlib.Path | None = None,
    build: pathlib.Path | None = None,
) -> subprocess.CompletedProcess:
    arguments = [shell, "-NoProfile", "-NonInteractive", "-File", str(SCRIPT),
                 "-StageDir", str(stage or STAGE), "-Zip", zip_path, "-CheckZip"]
    if build is not None:
        arguments += ["-BuildDir", str(build)]
    raw = subprocess.run(arguments, cwd=str(ROOT), capture_output=True, timeout=180)
    return subprocess.CompletedProcess(raw.args, raw.returncode, decode(raw.stdout), decode(raw.stderr))


def make_junction(link: pathlib.Path, target: pathlib.Path) -> bool:
    """Create an NTFS junction. Junctions need no elevation, unlike symbolic links."""
    link.parent.mkdir(parents=True, exist_ok=True)
    target.mkdir(parents=True, exist_ok=True)
    made = subprocess.run(
        ["cmd", "/c", "mklink", "/J", str(link), str(target)],
        capture_output=True,
        timeout=60,
    )
    return made.returncode == 0 and link.exists()


def drop_junction(link: pathlib.Path, target: pathlib.Path) -> None:
    """Remove the link itself, never walking through it into the target."""
    if link.exists() or link.is_symlink():
        try:
            os.rmdir(link)
        except OSError:
            shutil.rmtree(link, ignore_errors=True)
    shutil.rmtree(target, ignore_errors=True)


class ZipGuardTest(unittest.TestCase):
    def each_shell(self, zip_path: str, expected: str | None) -> None:
        available = shells()
        if not available:
            self.skipTest("no PowerShell interpreter is available")
        for shell in available:
            with self.subTest(shell=pathlib.Path(shell).name, zip=zip_path):
                result = check(zip_path, shell)
                message = result.stderr + result.stdout
                if expected is None:
                    self.assertEqual(result.returncode, 0, message)
                    self.assertIn(str(ROOT), message)
                else:
                    self.assertNotEqual(result.returncode, 0, message)
                    self.assertIn(expected, message)

    def test_source_tree_is_refused(self):
        self.each_shell(str(ROOT / "native" / "archive.zip"), "outside dist")

    def test_outside_the_repository_is_refused(self):
        self.each_shell("C:\\Windows\\Temp\\pvz-guard.zip", "outside the repository")

    def test_wildcard_is_refused(self):
        self.each_shell(str(ROOT / "dist" / "*.zip"), "wildcard")

    def test_dist_root_is_refused(self):
        self.each_shell(str(ROOT / "dist"), "dist root")

    def test_non_zip_is_refused(self):
        self.each_shell(str(ROOT / "dist" / "archive.bin"), "not a .zip")

    def test_staging_tree_is_refused(self):
        self.each_shell(str(STAGE / "portable.zip"), "over the staging tree")

    def test_build_tree_is_refused(self):
        self.each_shell(str(ROOT / "build" / "desktop" / "portable.zip"), "inside the build tree")

    def test_existing_directory_is_refused(self):
        blocked = ROOT / "dist" / "zip-guard-dir.zip"
        blocked.mkdir(parents=True, exist_ok=True)
        try:
            self.each_shell(str(blocked), "over a directory")
        finally:
            shutil.rmtree(blocked, ignore_errors=True)

    def test_dist_archive_is_allowed(self):
        self.each_shell(str(ROOT / "dist" / "pvz-guard.zip"), None)

    def test_missing_parent_below_junction_is_refused(self):
        """A junction above a not-yet-created directory must still be caught (W12-01).

        `dist\\artifacts\\zip-guard-link` is a junction; the requested archive lives in
        `newdir` below it, which does not exist. Deciding from the immediate parent only
        skipped the check entirely and accepted the path. The target directory keeps a
        sentinel file so a guard that deletes or rewrites the target fails this test.
        """
        available = shells()
        if not available:
            self.skipTest("no PowerShell interpreter is available")
        artifacts = ROOT / "dist" / "artifacts"
        target = artifacts / "zip-guard-link-target"
        link = artifacts / "zip-guard-link"
        shutil.rmtree(link, ignore_errors=True)
        if not make_junction(link, target):
            self.skipTest("NTFS junctions are not available here")
        sentinel = target / "sentinel.txt"
        sentinel.write_text("do not delete", encoding="utf-8")
        try:
            inside = link / "newdir" / "portable.zip"
            self.assertFalse((link / "newdir").exists())
            for shell in available:
                with self.subTest(shell=pathlib.Path(shell).name):
                    result = check(str(inside), shell)
                    message = result.stderr + result.stdout
                    self.assertNotEqual(result.returncode, 0, message)
                    self.assertIn("reparse", message)
                    self.assertFalse((link / "newdir").exists(), "the guard created a directory")
                    self.assertTrue(sentinel.is_file(), "the guard touched the junction target")
                    self.assertEqual(sentinel.read_text(encoding="utf-8"), "do not delete")
        finally:
            drop_junction(link, target)

    def test_archive_ancestor_of_staging_tree_is_refused(self):
        """The archive cannot be a parent directory of the staging tree (W12-01)."""
        archive = ROOT / "dist" / "zip-guard-ancestor.zip"
        stage = archive / "stage"
        available = shells()
        if not available:
            self.skipTest("no PowerShell interpreter is available")
        for shell in available:
            with self.subTest(shell=pathlib.Path(shell).name):
                result = check(str(archive), shell, stage=stage)
                message = result.stderr + result.stdout
                self.assertNotEqual(result.returncode, 0, message)
                self.assertIn("ancestor of the staging tree", message)
                self.assertFalse(archive.exists(), "the guard created the archive")

    def test_archive_ancestor_of_build_tree_is_refused(self):
        """The archive cannot be a parent directory of the build tree either (W12-01)."""
        archive = ROOT / "dist" / "zip-guard-build.zip"
        build = archive / "build"
        available = shells()
        if not available:
            self.skipTest("no PowerShell interpreter is available")
        for shell in available:
            with self.subTest(shell=pathlib.Path(shell).name):
                result = check(str(archive), shell, build=build)
                message = result.stderr + result.stdout
                self.assertNotEqual(result.returncode, 0, message)
                self.assertIn("ancestor of the build tree", message)
                self.assertFalse(archive.exists(), "the guard created the archive")

    def test_build_subdirectory_archive_is_allowed(self):
        self.each_shell(str(ROOT / "build" / "artifacts" / "pvz-guard.zip"), None)

    def test_check_zip_creates_nothing(self):
        available = shells()
        if not available:
            self.skipTest("no PowerShell interpreter is available")
        parent = ROOT / "dist" / "zip-guard-side-effect"
        target = parent / "portable.zip"
        if parent.exists():
            shutil.rmtree(parent, ignore_errors=True)
        result = check(str(target), available[0])
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assertFalse(target.exists(), "the guard wrote the archive")
        self.assertFalse(parent.exists(), "the guard created the archive directory")

    def test_archive_guard_precedes_side_effects(self):
        text = SCRIPT.read_text(encoding="utf-8")
        guard = text.index("Resolve-ZipPath $Zip $root $StageDir $BuildDir")
        self.assertIn("function Resolve-ZipPath", text)
        self.assertLess(guard, text.index("cmake -S"))
        self.assertLess(guard, text.index("Remove-Item -LiteralPath $StageDir"))
        self.assertLess(guard, text.index("Compress-Archive"))
        self.assertIn("$CheckZip", text)
        self.assertIn("[switch]$CheckZip", text)


if __name__ == "__main__":
    unittest.main()
