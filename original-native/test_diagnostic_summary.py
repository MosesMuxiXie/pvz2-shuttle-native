"""Exercise the filter that both native launchers use for local reports."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parent
CC = shutil.which("clang") or shutil.which("cc")


@unittest.skipUnless(CC, "a native C compiler is required")
class DiagnosticSummaryTests(unittest.TestCase):
    def test_native_report_only_includes_operational_fields(self):
        with tempfile.TemporaryDirectory() as temp:
            exe = Path(temp) / "summary.exe"
            subprocess.run([CC, "-std=c11", "-Werror", "-Wall", "-Wextra", "-I", ROOT,
                            "-x", "c", "-", "-o", exe], check=True, text=True,
                           input='#include "diagnostic-summary.h"\n'
                                 'int main(void){return shuttle_summary_write(stdin, stdout) <= 0;}\n')
            raw = '\n'.join([
                'environment=architecture:x64 os_version:10.0 build:26300',
                'environment=cpu_model:private',
                'telemetry=runtime elapsed_ms:30001 process_peak_working_set_mib:2701',
                'stage=02-environment status=ok detail=C:\\Users\\private',
                '[  2.123] x64: AOT offline callbacks=236/236 profile_entries=256/256',
                '[  2.223] pvz2: ConfigWriteString("UserID", "private")',
                'time=private event=update-check result=completed url=https://private',
                'AOT-003: private',
                'untrusted ' + 'x' * 4085 + 'stage=private',
                'stage=14-first-frame status=ok elapsed_ms=5100',
            ])
            result = subprocess.run([exe], input=raw, capture_output=True, text=True, check=True)
            self.assertEqual(result.stdout.splitlines(), [
                'architecture:x64 os_version:10.0 build:26300',
                'elapsed_ms:30001 process_peak_working_set_mib:2701',
                'stage=02-environment status=ok',
                'callbacks=236/236 profile_entries=256/256',
                'event=update-check result=completed',
                'error=AOT-003',
                'stage=14-first-frame status=ok elapsed_ms=5100',
            ])
