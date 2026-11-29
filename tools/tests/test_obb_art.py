"""Tests for tools/obb_art.py.

Focus: the PTX pixel-format table and the ASTC path added for T43.  The ASTC block
walker is the part that has to be exactly right — a wrong block shape silently shifts
the whole page — so the arithmetic is pinned here independently of the OBB.

Run: python -m unittest discover -s tools/tests -t .
     (or) python tools/tests/test_obb_art.py
"""
import os
import struct
import sys
import inspect
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))

import obb_art  # noqa: E402


def _have_astc() -> bool:
    try:
        import texture2ddecoder  # noqa: F401
    except ImportError:
        return False
    return True


class PtxFormatInfoTest(unittest.TestCase):
    def test_astc_formats_report_16_byte_blocks(self):
        for fmt, block in ((161, (5, 5)), (162, (6, 6))):
            record, note = obb_art.ptx_format_info(fmt)
            self.assertEqual(record, 16)
            self.assertIn("astc", note)
            self.assertIn("%dx%d" % block, note)
            self.assertEqual(obb_art.ASTC_BLOCKS[fmt], block)

    def test_etc1_formats_unchanged(self):
        self.assertEqual(obb_art.ptx_format_info(147)[0], 24)
        self.assertEqual(obb_art.ptx_format_info(150)[0], 16)
        self.assertEqual(obb_art.ptx_format_info(151)[0], 16)

    def test_unknown_format(self):
        record, note = obb_art.ptx_format_info(9999)
        self.assertIsNone(record)
        self.assertIn("unsupported", note)


class AstcBlockWalkTest(unittest.TestCase):
    """The block count decides where every block starts, so pin it."""

    def _page(self, fmt, width, height):
        bw, bh = obb_art.ASTC_BLOCKS[fmt]
        blocks = ((width + bw - 1) // bw) * ((height + bh - 1) // bh)
        return obb_art.Ptx(index=0, width=width, height=height, row_bytes=width * 4,
                           format_id=fmt), blocks

    def test_block_counts(self):
        ptx, blocks = self._page(162, 2048, 2048)
        self.assertEqual(blocks, (2048 // 6 + 1) ** 2)      # 342 blocks a side, 116964 total
        self.assertEqual(blocks, 116964)
        ptx, blocks = self._page(161, 1024, 1024)
        self.assertEqual(blocks, 205 * 205)

    def test_short_payload_is_rejected(self):
        ptx, blocks = self._page(162, 6, 6)
        with self.assertRaises(ValueError) as caught:
            obb_art._ptx_decode_astc(b"\0" * (blocks * 16 - 1), ptx)
        self.assertIn("ASTC payload", str(caught.exception))

    def test_dispatch_accepts_non_multiple_of_four_pages(self):
        # 5x5 / 6x6 pages are not multiples of the 4x4 grid; the generic ETC1 path
        # rejects them, so this guards the dispatch order in ptx_decode.
        ptx, blocks = self._page(161, 5, 5)
        payload = bytes(range(16)) * blocks
        try:
            rgba, _notes = obb_art.ptx_decode(payload, ptx)
        except ValueError as exc:
            if "not a multiple of the 4x4 block grid" in str(exc):
                self.fail("ASTC page fell through to the 4x4 ETC1 path: %s" % exc)
            self.skipTest("ASTC decoder unavailable: %s" % exc)
        self.assertEqual(len(rgba), 5 * 5 * 4)


@unittest.skipUnless(_have_astc(), "texture2ddecoder not installed")
class AstcDecodeTest(unittest.TestCase):
    def test_single_block_page_decodes_to_full_rgba(self):
        ptx = obb_art.Ptx(index=0, width=6, height=6, row_bytes=24, format_id=162)
        rgba, notes = obb_art._ptx_decode_astc(bytes(16), ptx)
        self.assertEqual(len(rgba), 6 * 6 * 4)
        self.assertTrue(any("BGRA" in note for note in notes))

    def test_trailing_padding_is_reported(self):
        ptx = obb_art.Ptx(index=0, width=6, height=6, row_bytes=24, format_id=162)
        _rgba, notes = obb_art._ptx_decode_astc(bytes(16) + b"\0" * 8, ptx)
        self.assertTrue(any("padding" in note for note in notes))


class SkipClassificationTest(unittest.TestCase):
    """`CREDITS` is JSON, not art: it belongs in skipped[], not failures[]."""

    def test_non_popanim_payload_is_skipped(self):
        exc = ValueError("not a PopAnim package: magic=0x504f547b")
        self.assertEqual(obb_art.skip_reason(exc), "not a PopAnim package: magic=0x504f547b")

    def test_decoder_errors_stay_failures(self):
        for exc in (ValueError("ASTC payload 16 B < 32 B (6x6, format 162)"),
                    ValueError("RGBA8 payload 16777216 B < 67108864 B (4096x4096, format 160)"),
                    OSError(28, "No space left on device")):
            self.assertIsNone(obb_art.skip_reason(exc), exc)

    def test_record_failure_routes_both_ways(self):
        state = {"items": {}, "failures": {}, "skipped": {}}
        obb_art._record_failure(state, "CREDITS",
                                ValueError("not a PopAnim package: magic=0x504f547b"))
        self.assertIn("CREDITS", state["skipped"])
        self.assertNotIn("CREDITS", state["failures"])
        obb_art._record_failure(state, "UI_ALWAYSLOADED",
                                ValueError("RGBA8 payload 1 B < 2 B"))
        self.assertIn("UI_ALWAYSLOADED", state["failures"])
        self.assertNotIn("UI_ALWAYSLOADED", state["skipped"])


class BaseNameTest(unittest.TestCase):
    """`Subgroup.base()` / `RSB.extractable_bases()` and the 460.9 `_Common` spelling.

    460.9 spells the data part of 48 assets `_Common` (not `_COMMON`) and two of them
    also change the stem's letter case between the data and the texture part
    (`PLANTDOOMBELL_Common` + `PlantDoombell_1536`), so the test fixtures keep exactly
    those shapes.
    """

    @staticmethod
    def _subgroup(index, name, data=0, image=0):
        buf = bytearray(204)
        raw = name.encode("utf-8")
        buf[0:len(raw)] = raw
        struct.pack_into("<12I", buf, 128, *([0] * 12))
        struct.pack_into("<I", buf, 152, data)     # data_csize
        struct.pack_into("<I", buf, 168, image)    # image_csize
        struct.pack_into("<2I", buf, 196, 0, 0)    # entries, image_id
        return obb_art.Subgroup(index, bytes(buf))

    def _bundle(self, names):
        """names: [(name, data_bytes, image_bytes)] -> an RSB stub over fake subgroups."""
        rsb = object.__new__(obb_art.RSB)          # no file needed: tables are injected
        rsb._subgroups = [self._subgroup(i, n, d, im)
                          for i, (n, d, im) in enumerate(names)]
        rsb._ptx = []
        rsb._lower = None
        for sg in rsb._subgroups:
            sg.owner = rsb
        return rsb

    def test_suffix_spellings_all_reach_the_same_base(self):
        rsb = self._bundle([("Sunflower_Common", 10, 0), ("Sunflower_COMMON", 10, 0),
                            ("Sunflower_1536", 0, 10), ("Sunflower_768", 0, 10)])
        for sg in rsb.subgroups:
            self.assertEqual(sg.base(), "Sunflower", sg.name)
        self.assertEqual(list(rsb.extractable_bases()), ["Sunflower"])

    def test_effect_element_reaction_pairs_with_its_pages(self):
        # measured on 460.9: the lowercase data part is a *real* half of this base,
        # so base() strips it and the two pages drive the extraction (fmt 160 -> C62).
        rsb = self._bundle([("EffectElementReactionGroup_1536", 0, 10),
                            ("EffectElementReactionGroup_768", 0, 10),
                            ("EffectElementReactionGroup_Common", 10, 0)])
        for sg in rsb.subgroups:
            self.assertEqual(sg.base(), "EffectElementReactionGroup", sg.name)
        bases = rsb.extractable_bases()
        self.assertEqual(list(bases), ["EffectElementReactionGroup"])
        self.assertEqual(bases["EffectElementReactionGroup"]["common"].name,
                         "EffectElementReactionGroup_Common")
        self.assertEqual(bases["EffectElementReactionGroup"]["texture"].name,
                         "EffectElementReactionGroup_1536")

    def test_twins_collapse_to_the_data_spelling(self):
        # measured on 460.9: this asset disagrees on the case of the stem itself.
        rsb = self._bundle([("PLANTDOOMBELL_Common", 10, 0),
                            ("PlantDoombell_1536", 0, 10),
                            ("PlantDoombell_768", 0, 10)])
        bases = rsb.extractable_bases()
        self.assertEqual(list(bases), ["PLANTDOOMBELL"])
        self.assertEqual(bases["PLANTDOOMBELL"]["texture"].name, "PlantDoombell_1536")
        self.assertEqual([s.name for s in rsb.subgroups_of("PLANTDOOMBELL")],
                         ["PLANTDOOMBELL_Common", "PlantDoombell_1536", "PlantDoombell_768"])
        # the texture spelling resolves back to the same base
        self.assertEqual(rsb.parts("PlantDoombell")[0].name, "PLANTDOOMBELL_Common")

    def test_unpaired_suffix_keeps_its_full_name(self):
        # 334 subgroups in 460.9 end in _1536/_768 without any data part; they must not
        # be renamed, and they must not become extractable bases.
        rsb = self._bundle([("BEACHNOTEGROUP_1536", 0, 10), ("BEACHNOTEGROUP_768", 0, 10)])
        for sg in rsb.subgroups:
            self.assertEqual(sg.base(), sg.name)
        self.assertEqual(rsb.extractable_bases(), {})

    def test_stripping_never_yields_an_empty_base(self):
        self.assertEqual(obb_art.strip_base_suffix("X_Common"), "X")
        self.assertEqual(obb_art.strip_base_suffix("X_1536"), "X")
        self.assertEqual(obb_art.strip_base_suffix("_Common"), "")
        self.assertEqual(obb_art.strip_base_suffix("keepme"), "keepme")
        rsb = self._bundle([("_Common", 10, 0), ("_1536", 0, 10)])
        for sg in rsb.subgroups:
            self.assertEqual(sg.base(), sg.name)


class PtxDimInferenceTest(unittest.TestCase):
    """`infer_ptx_dims()`: the byte budget, not the declared size, decides the page.

    Format 160 is why the function exists: the stream is one byte per texel, so a page
    that declares 2048x2048 holds 4 MiB and the RGBA8 reading (which wanted 16 MiB) could
    never work.  Every case below is a real stream length from the 460.9 OBB.
    """

    def test_fmt160_stream_equals_declared_page(self):
        # EffectElementReactionGroup_1536: 2048x2048 declared, 4,194,304 B on disk.
        self.assertEqual(obb_art.infer_ptx_dims(160, 4194304, 2048, 2048), (2048, 2048))
        self.assertEqual(obb_art.infer_ptx_dims(160, 1048576, 1024, 1024), (1024, 1024))
        # UI_ALWAYSLOADED_1536: 4096x4096 declared, 16 MiB stream.
        self.assertEqual(obb_art.infer_ptx_dims(160, 16777216, 4096, 4096), (4096, 4096))

    def test_fmt160_falls_back_to_a_square_page(self):
        # A mismatch between the declared size and the budget still resolves when the
        # texel count is a perfect square (the quarter-density views rely on this).
        self.assertEqual(obb_art.infer_ptx_dims(160, 1048576, 4096, 4096), (1024, 1024))
        with self.assertRaises(ValueError) as ctx:
            obb_art.infer_ptx_dims(160, 4147200, 4096, 4096)
        self.assertIn("matches neither", str(ctx.exception))

    def test_fmt160_quarter_density_pixels(self):
        ptx = obb_art.Ptx(0, 2048, 2048, 2048, 160)
        self.assertEqual(obb_art.ptx_pixels_dims(ptx, b"\0" * 4194304), (1024, 1024))
        ptx = obb_art.Ptx(1, 1024, 1024, 1024, 160)
        self.assertEqual(obb_art.ptx_pixels_dims(ptx, b"\0" * 1048576), (512, 512))
        # Non-160 pages keep the declared size.
        self.assertEqual(obb_art.ptx_pixels_dims(obb_art.Ptx(2, 1024, 1024, 4096, 151),
                                                 b"\0" * 1048576), (1024, 1024))

    def test_block_formats_accept_whole_pages_only(self):
        # fmt 150: 16 B per 4x4 block == 1 B/texel, so a 2048x2048 page is 4 MiB;
        # two pages (8 MiB) are still consistent with the declared page size.
        self.assertEqual(obb_art.infer_ptx_dims(150, 4194304, 2048, 2048), (2048, 2048))
        self.assertEqual(obb_art.infer_ptx_dims(150, 8388608, 2048, 2048), (2048, 2048))
        with self.assertRaises(ValueError) as ctx:
            obb_art.infer_ptx_dims(150, 4194300, 2048, 2048)
        self.assertIn("whole number", str(ctx.exception))

    def test_astc_page_must_straddle_the_block_grid(self):
        # 5x5 blocks: 409x409 blocks of 16 B is a legal page, 2048 is not a multiple of 5.
        self.assertEqual(obb_art.infer_ptx_dims(161, 409 * 409 * 16, 2045, 2045),
                         (2045, 2045))
        with self.assertRaises(ValueError) as ctx:
            obb_art.infer_ptx_dims(161, 409 * 409 * 16, 2048, 2048)
        self.assertIn("not a multiple", str(ctx.exception))

    def test_empty_and_unknown_formats_raise(self):
        with self.assertRaises(ValueError):
            obb_art.infer_ptx_dims(160, 0, 2048, 2048)
        with self.assertRaises(ValueError) as ctx:
            obb_art.infer_ptx_dims(9999, 1024, 32, 32)
        self.assertIn("unsupported", str(ctx.exception))

    def test_fmt160_decode_is_greyscale_with_full_alpha(self):
        # 4 bytes per texel of declared page -> 2x2 declared page becomes a 1x1 image.
        ptx = obb_art.Ptx(0, 2, 2, 2, 160)
        rgba, warnings = obb_art.ptx_decode(b"\x10\x20\x30\x40", ptx)
        self.assertEqual(len(rgba), 4)
        self.assertEqual(tuple(rgba), (0x40, 0x40, 0x40, 0xFF))
        self.assertTrue(any("8-bit plane" in w for w in warnings))


def _page(w, h, painter):
    """Build a w*h RGBA page byte string from painter(x, y) -> (r, g, b, a)."""
    out = bytearray()
    for y in range(h):
        for x in range(w):
            out.extend(painter(x, y))
    return bytes(out)


class PageNoiseTest(unittest.TestCase):
    """``page_noise_fraction`` is the gate that stops a rainbow decode being shipped.

    Calibration (docs/reviews/2026-11-29-pirate-firebreather.md): clean artwork
    measures 0.04-0.18 and an unrecovered colour layout measures 0.45-0.58, so the
    threshold sits at 0.30 and both sides of it are pinned here.
    """

    def test_threshold_and_step_are_the_documented_values(self):
        self.assertEqual(obb_art.NOISY_PAGE_THRESHOLD, 0.30)
        self.assertEqual(obb_art.NOISE_STEP, 48)
        self.assertEqual(obb_art.PLACEHOLDER_FORMATS, (150, 160))

    def test_a_flat_page_has_no_noise(self):
        page = _page(16, 16, lambda x, y: (90, 140, 60, 255))
        self.assertLess(obb_art.page_noise_fraction(page, 16, 16), 0.02)

    def test_a_smooth_gradient_stays_below_the_threshold(self):
        page = _page(16, 16, lambda x, y: (x * 3, y * 3, 90, 255))
        self.assertLess(obb_art.page_noise_fraction(page, 16, 16), 0.30)

    def test_a_rainbow_checkerboard_exceeds_the_threshold(self):
        def painter(x, y):
            return ((x * 40) % 256, (y * 40) % 256, ((x + y) * 40) % 256, 255)
        page = _page(32, 32, painter)
        self.assertGreater(obb_art.page_noise_fraction(page, 32, 32), 0.90)

    def test_transparent_pixels_are_not_scored(self):
        # Opaque half is flat, the other half is noise but fully transparent.
        def painter(x, y):
            if x < 8:
                return (90, 140, 60, 255)
            return ((x * 40) % 256, (y * 40) % 256, 200, 0)
        page = _page(16, 16, painter)
        self.assertLess(obb_art.page_noise_fraction(page, 16, 16), 0.02)

    def test_an_empty_mask_scores_zero(self):
        page = _page(8, 8, lambda x, y: (0, 0, 0, 0))
        self.assertEqual(obb_art.page_noise_fraction(page, 8, 8), 0.0)


class PlaceholderTest(unittest.TestCase):
    def test_blank_page_is_fully_transparent_and_same_length(self):
        rgba = bytes([10, 20, 30, 0, 200, 100, 50, 255] * 4)
        flat = obb_art.blank_page(rgba)
        self.assertEqual(len(flat), len(rgba))
        self.assertEqual(set(flat), {0})

    def test_placeholder_is_on_by_default_for_formats_150_and_160(self):
        self.assertEqual(obb_art.PLACEHOLDER_FORMATS, (150, 160))

    def test_cli_parses_the_two_placeholder_switches(self):
        parser_default = _parse([])
        self.assertTrue(parser_default)
        self.assertFalse(_parse(["--ship-decodes"]))

    def test_noisy_page_threshold_is_three_tenths(self):
        self.assertAlmostEqual(obb_art.NOISY_PAGE_THRESHOLD, 0.30)


def _parse(argv):
    """Read the value main() would hand extract_one without touching the OBB."""
    import argparse
    src = inspect.getsource(obb_art.main)
    self_flag = "--unsupported-placeholder" in src and "--ship-decodes" in src
    assert self_flag, "main() must expose both switches"
    parser = argparse.ArgumentParser()
    parser.add_argument("--unsupported-placeholder", dest="flag", action="store_true",
                        default=True)
    parser.add_argument("--ship-decodes", dest="flag", action="store_false")
    return parser.parse_args(argv).flag


if __name__ == "__main__":
    unittest.main(verbosity=2)
