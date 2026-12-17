"""Release evidence for code changed by the 460.11 core."""
import hashlib
from pathlib import Path
import re
import tempfile
import unittest

from aot_contract import (coverage_from_log, post_init_from_log, tested_windows_host,
                          validate_post_init, validate_windows_host)
from r10_runtime import R10Error


class PostInitTests(unittest.TestCase):
    log = """x64: AOT post-init mode=cache-only status=ok changed_slots=36818 lookups=2540 first_failure=0
x64: AOT callback returns=236
x64: AOT offline callbacks=236/236 profile_entries=256/256
"""

    def test_title_battle_and_collect_entries_are_prewarmed(self):
        root = Path(__file__).parent
        patch = (root / "shuttle-post-init.patch").read_text(encoding="utf-8")
        table = patch.split("shuttle_profile_entries[] = {", 1)[1].split("+};", 1)[0]
        entries = [int(x, 16) for x in re.findall(r"0x[0-9a-f]+", table)]
        self.assertEqual(entries, sorted(set(entries)))
        self.assertEqual(len(entries), post_init_from_log(self.log)["profile_entries"])
        self.assertTrue(all(0xd71000 <= p < 0x2694180 and p % 4 == 0 for p in entries))
        self.assertIn(0x120db10, entries)
        patch = (root / "shuttle-collect.patch").read_text(encoding="utf-8")
        calls = re.findall(r"DROP_(?!POOL\b)[A-Z_]+ = (0x[0-9a-f]+)", patch)
        self.assertEqual(len(calls), 14)
        self.assertTrue({int(x, 16) for x in calls}.issubset(entries))

    def test_offline_checks_use_one_cache_only_run(self):
        self.assertEqual(post_init_from_log(self.log), dict(
            changed_slots=36818, lookups=2540, callbacks=236, returns=236, profile_entries=256))
        for malformed in ("", self.log * 2, self.log.replace("cache-only", "build"),
                          self.log.replace("returns=236", "returns=235"),
                          self.log.replace("236/236", "235/236"),
                          self.log.replace("256/256", "20/20"), self.log.replace("256/256", "255/256"),
                          self.log.replace("failure=0", "failure=0x1"),
                          self.log.replace("36818", "0"), self.log.replace("2540", "40000")):
            with self.subTest(log=malformed), self.assertRaises(R10Error):
                post_init_from_log(malformed)

    def test_missing_coverage_and_wrong_host_are_rejected(self):
        for evidence in (None, {}, {**post_init_from_log(self.log), "lookups": True}):
            with self.assertRaises(R10Error):
                validate_post_init(evidence)
        with tempfile.TemporaryDirectory() as folder:
            host = Path(folder) / "shuttle-window.exe"
            host.write_bytes(b"tested host")
            report = {"host_sha256": hashlib.sha256(host.read_bytes()).hexdigest()}
            validate_windows_host(report, host)
            session = "environment=host_sha256:" + report["host_sha256"] + "\r\n"
            self.assertEqual(tested_windows_host(session, host), report["host_sha256"])
            for record in ("", session + session, "environment=host_sha256:unavailable"):
                with self.assertRaises(R10Error):
                    tested_windows_host(record, host)
            host.write_bytes(b"other host")
            with self.assertRaises(R10Error):
                tested_windows_host(session, host)
            for data in ({}, report):
                with self.assertRaises(R10Error):
                    validate_windows_host(data, host)

    def test_late_failures_invalidate_first_frame_evidence(self):
        log = self.log + """AOT descriptor coverage=171373/171373
cache-only mode enabled
AOT host stubs=65535/65535 jump helpers=2/2
module ready, 171373 functions (cached)
libczProject.so JNI_OnLoad -> 65542
shuttle: first frame presented
egl: swap #3, actual surface 1280x720
AGE_GATE_SHOWN
"""
        self.assertEqual(coverage_from_log(log, "Windows-x64"), 171373)
        for fault in ("AOT-003", "undefined instruction", "MEM-002", "shuttle: startup failed"):
            with self.assertRaises(R10Error):
                coverage_from_log(log + fault, "Windows-x64")
