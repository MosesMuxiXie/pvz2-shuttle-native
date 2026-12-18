import json
import os
from pathlib import Path
import unittest

from aot_contract import intel_build_coverage
from aot_indirect_targets import Image, analyze, canonical, header, sha256, targets, writes
from indirect_coverage import unit_entries
from r10_runtime import R10Error, validate_indirect


class IndirectTests(unittest.TestCase):
    def test_signed_table_is_read_only_and_target_must_be_code(self):
        image = Image.__new__(Image)
        image.start, image.end = 0x100, 0x120
        image.words = [0] * 8
        image.data = b"\xfc\xff\xff\xff\x02\x03\x00\x00"
        image.loads = [(0x200, 0x208, 0, 4)]
        image.relocations = {0x200: 0x104}
        self.assertEqual(image.read_targets(0x200, 4, 1, 0x108, 0), [0x104])
        self.assertEqual(image.read_targets(0x200, 8, 1, 0, 0), [0x104])
        self.assertEqual(image.read_targets(0x204, 1, 2, 0x100, 2), [0x108, 0x10c])
        for args in [(0x204, 1, 5, 0x100, 2), (0x204, 1, 1, 0x200, 2),
                     (0x204, 1, 1, 0x100, 0), (0x204, 1, 0, 0x100, 0)]:
            with self.assertRaises(ValueError):
                image.read_targets(*args)

    def test_register_lifetime(self):
        self.assertTrue(writes(0x91000108, 8))
        self.assertFalse(writes(0x1e211808, 8))  # FDIV S8
        self.assertTrue(writes(0x94000000, 8))
        self.assertFalse(writes(0x94000000, 23))

    def test_cache_and_build_evidence_fail_closed(self):
        with self.assertRaises(R10Error):
            unit_entries(b"SNXJIT01" + bytes(32))
        for record in ({}, None, {"priority": 51}, {"post_init": 9940, "static": 9941}):
            with self.assertRaises(R10Error):
                validate_indirect(record)
        with self.assertRaises(R10Error):
            intel_build_coverage("Intel AOT build-only initialization complete\n")

    @unittest.skipUnless(os.getenv("SHUTTLE_APK"), "requires the release APK")
    def test_official_switch_maps(self):
        manifest = analyze(Path(os.environ["SHUTTLE_APK"]))
        digest = sha256(canonical(manifest)).hexdigest()
        modules = manifest["modules"]
        count = sum(len(targets(m)) for m in modules.values())
        validate_indirect(dict(total=count, static=count, post_init=count, priority=51,
                               targets_sha256=digest, detail_sha256="a"*64))
        self.assertIn(digest, header(manifest))
        by_pc = {row["branch"]: row["targets"] for row in modules["libPVZ2.so"]["tables"]}
        for pc, n in [(0x244d610, 319), (0x244d658, 320), (0x24887b4, 261), (0x20aed38, 5)]:
            self.assertEqual(len(by_pc[pc]), n)
        self.assertEqual([i for i, x in enumerate(by_pc[0x200fd64]) if x == 0x200fd68], [0, 149])
        self.assertEqual(len(targets(modules["libc++_shared.so"])), 576)
