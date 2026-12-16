"""Windows tests for the writable, per-user native diagnostics directory."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


@unittest.skipUnless(os.name == "nt", "native Windows log paths")
class DiagnosticPathTests(unittest.TestCase):
    def test_logs_are_created_under_local_app_data(self):
        root = Path(__file__).parent
        compiler = shutil.which("clang") or root / "build/msys/clang64/bin/clang.exe"
        with tempfile.TemporaryDirectory() as temporary:
            temporary_path = Path(temporary)
            program = temporary_path / "diagnostic-paths.exe"
            profile = temporary_path / "Local App Data"
            profile.mkdir()
            subprocess.run(
                [compiler, "-std=c11", "-Wall", "-Wextra", "-Werror", "-municode",
                 root / "tests/diagnostic-paths.c", "-o", program], check=True,
            )
            subprocess.run([program, profile], check=True)
            logs = profile / "PvZ2SHUTTLE" / "OriginalNative"
            self.assertTrue((logs / "shuttle-startup.log").is_file())
            self.assertTrue((logs / "shuttle-launcher.log").is_file())


if __name__ == "__main__":
    unittest.main()
