import json
import os
from pathlib import Path
import struct
import unittest

from aot_contract import intel_build_coverage
from aot_indirect_targets import Image, analyze, bound, canonical, header, sha256, targets, writes
from indirect_coverage import pe_entries, unit_entries
from r10_runtime import R10Error, validate_indirect


def descriptor_pe(layout):
    """Build a tiny PE whose export uses one pinned ABI-18 thunk layout."""
    image = bytearray(0x1600)
    pe = 0x80
    optional = pe + 24
    section_table = optional + 240
    struct.pack_into("<I", image, 0x3c, pe)
    image[pe:pe+4] = b"PE\0\0"
    struct.pack_into("<HHIIIHH", image, pe+4, 0x8664, 3, 0, 0, 0, 240, 0x2022)
    struct.pack_into("<H", image, optional, 0x20b)
    struct.pack_into("<Q", image, optional+24, 0x180000000)
    struct.pack_into("<I", image, optional+56, 0x4000)
    struct.pack_into("<I", image, optional+60, 0x400)
    struct.pack_into("<I", image, optional+108, 16)
    struct.pack_into("<II", image, optional+112, 0x2000, 0x80)
    sections = [
        (b".text", 0x1000, 0x200, 0x400, 0x200, 0x60000020),
        (b".rdata", 0x2000, 0x1000, 0x600, 0x1000, 0x40000040),
        (b".bss", 0x3000, 0x1000, 0, 0, 0xc0000080),
    ]
    for i, (name, rva, virtual_size, raw, raw_size, flags) in enumerate(sections):
        struct.pack_into("<8sIIIIIIHHI", image, section_table+40*i,
                         name, virtual_size, rva, raw_size, raw, 0, 0, 0, 0, flags)

    # Export table and its three small arrays live in .rdata.
    export_file = 0x600
    struct.pack_into("<IIHHIIIIIII", image, export_file, 0, 0, 0, 0, 0, 0, 1, 1,
                     0x2040, 0x2050, 0x2060)
    struct.pack_into("<I", image, 0x640, 0x1100)
    struct.pack_into("<I", image, 0x650, 0x2070)
    struct.pack_into("<H", image, 0x660, 0)
    image[0x670:0x670+15] = b"snx_lib_module\0"

    code = bytearray(b"\xcc" * 82)
    pc = 0x1100

    def rel32(displacement_offset, next_offset, target):
        struct.pack_into("<i", code, displacement_offset, target - (pc + next_offset))

    if layout == "legacy":
        code[0:2] = b"\xc7\x05"
        rel32(2, 10, 0x3000)
        struct.pack_into("<I", code, 6, 18)
        code[10:13] = b"\x48\xc7\x05"
        rel32(13, 21, 0x3008)
        struct.pack_into("<I", code, 17, 4)
        code[21:24] = code[35:38] = b"\x48\x8d\x05"
        rel32(24, 28, 0x2100)
        rel32(38, 42, 0x2120)
    elif layout == "llvm-bss":
        code[0:2] = b"\xc7\x05"
        rel32(2, 10, 0x3000)
        struct.pack_into("<I", code, 6, 18)
        code[10:13] = b"\x48\x8d\x05"
        rel32(13, 17, 0x3000)
        code[17:20] = b"\x48\xc7\x05"
        rel32(20, 28, 0x3008)
        struct.pack_into("<I", code, 24, 4)
        code[28:31] = b"\x48\x8d\x0d"
        rel32(31, 35, 0x2100)
        code[35:38] = b"\x48\x89\x0d"
        rel32(38, 42, 0x3010)
        code[42:45] = b"\x48\x8d\x0d"
        rel32(45, 49, 0x2120)
        code[49:52] = b"\x48\x89\x0d"
        rel32(52, 56, 0x3018)
        code[56:59] = b"\x48\xc7\x05"
        rel32(59, 67, 0x3020)
        code[67:70] = b"\x48\x8d\x0d"
        rel32(70, 74, 0x2140)
        code[74:77] = b"\x48\x89\x0d"
        rel32(77, 81, 0x3028)
        code[81] = 0xc3
    else:
        raise ValueError(layout)
    image[0x500:0x500+len(code)] = code

    for i, target in enumerate((0x100, 0x104, 0x108, 0x10c)):
        struct.pack_into("<Q", image, 0x700 + i*8, target)
        struct.pack_into("<Q", image, 0x720 + i*8, 0x180001100 + i*4)
    return image


class IndirectTests(unittest.TestCase):
    def test_pe_descriptor_supports_both_abi18_layouts(self):
        expected = [0x100, 0x104, 0x108, 0x10c]
        for layout in ("legacy", "llvm-bss"):
            with self.subTest(layout=layout):
                self.assertEqual(list(pe_entries(descriptor_pe(layout))), expected)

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
        image.loads = [(0x200, 0x208, 0, 6)]
        with self.assertRaisesRegex(ValueError, "writable"):
            image.read_targets(0x204, 1, 2, 0x100, 2)
        self.assertEqual(image.read_targets(0x200, 8, 1, 0, 0), [0x104])

    def test_unbounded_and_clobbered_index(self):
        image = Image.__new__(Image)
        image.start, image.end = 0, 12
        image.words = [0xd503201f, 0xd503201f, 0xd503201f]
        with self.assertRaisesRegex(ValueError, "unproven"):
            bound(image, 12, 8, 0, {})
        image.words[0] = 0x12000908  # AND W8,W8,#7
        self.assertEqual(bound(image, 12, 8, 0, {}), (8, "mask"))
        image.words[1] = 0x91000108
        with self.assertRaisesRegex(ValueError, "unproven"):
            bound(image, 12, 8, 0, {})

    def test_t3_report_rejects_stale_tables_and_changed_counts(self):
        good = dict(total=11284, static=11284, post_init=11284, priority=58, detail_sha256="a"*64,
                    targets_sha256="b3729c393883877067359f99fcf96a9ab9df92f34c19fd1f4be12e44fcc62d50")
        validate_indirect(good)
        with self.assertRaises(R10Error):
            validate_indirect(dict(good, total=9949, static=9949, post_init=9949,
                                   targets_sha256="d37ce1f2b44cf885fd02810bc71eb00e204d85a4760f0b0e6dc90f137b57602a"))
        for field in good:
            bad = {**good, field: 9948 if isinstance(good[field], int) else "bad"}
            with self.subTest(field=field), self.assertRaises(R10Error):
                validate_indirect(bad)
        with self.assertRaises(R10Error):
            validate_indirect(dict(good, targets_sha256="0"*64))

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
        validate_indirect(dict(total=count, static=count, post_init=count, priority=58,
                               targets_sha256=digest, detail_sha256="a"*64))
        self.assertIn(digest, header(manifest))
        by_pc = {row["branch"]: row["targets"] for row in modules["libPVZ2.so"]["tables"]}
        for pc, n in [(0x244d610, 319), (0x244d658, 320), (0x24887b4, 261), (0x20aed38, 5)]:
            self.assertEqual(len(by_pc[pc]), n)
        self.assertEqual([i for i, x in enumerate(by_pc[0x200fd64]) if x == 0x200fd68], [0, 149])
        self.assertEqual(by_pc[0x1e0e5f0], [0x1e0e5f4, 0x1e0e654, 0x1e0e61c, 0x1e0e638,
                                            0x1e0e600, 0x1e0e670, 0x1e0e68c, 0x1e0e6bc])
        self.assertEqual(by_pc[0xe1fdf8], [0xe1fdfc, 0xe1fe54, 0xe1fe2c, 0xe1fe40, 0xe1fe18])
        self.assertFalse(any(row["branch"] in (0x1e0e5f0, 0xe1fdf8)
                             for row in modules["libPVZ2.so"]["unresolved"]))
        self.assertEqual(by_pc[0x1b43850], [0x1b43854, 0x1b43854, 0x1b4386c, 0x1b4387c,
                                            0x1b4388c, 0x1b438a0, 0x1b438bc, 0x1b438d4])
        self.assertEqual(len(by_pc[0x2570d04]), 10)
        self.assertEqual(sum(len(m.get("supplemental_returns", [])) for m in modules.values()), 719)
        self.assertEqual(count, 11284)
        self.assertEqual(digest, "b3729c393883877067359f99fcf96a9ab9df92f34c19fd1f4be12e44fcc62d50")
        self.assertEqual(len(targets(modules["libc++_shared.so"])), 687)
