"""Corrupt RTON data and type-erasing comparisons must be rejected."""
from collections import Counter, defaultdict
from pathlib import Path
import sys
import struct
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'docs/evidence/obb'))
import rton_decode as decoder
from compare_rton import compare


class ValidationTest(unittest.TestCase):
    def test_compact_integer_widths(self):
        for tag, fmt, value in [(0x08, '<b', -128), (0x0a, '<B', 255),
                                (0x10, '<h', -300), (0x12, '<H', 65535)]:
            with self.subTest(tag=tag):
                raw = b'RTON\x01\x00\x00\x00\x90\x01x' + bytes([tag]) + struct.pack(fmt, value) + b'\xffDONE'
                self.assertEqual(decoder.decode_document(raw)['doc']['x'], value)

    def test_truncated_header_is_a_decoder_error(self):
        with self.assertRaises(decoder.RtonError):
            decoder.decode_document(b'RTON')

    def test_truncated_number_is_a_decoder_error(self):
        with self.assertRaises(decoder.RtonError):
            decoder.decode_document(b'RTON\x01\x00\x00\x00\x90\x01x\x20\x01')

    def test_missing_done_is_rejected(self):
        with self.assertRaises(decoder.RtonError):
            decoder.decode_document(b'RTON\x01\x00\x00\x00\xff')

    def test_equal_float_and_integer_are_not_semantically_identical(self):
        differences, examples = Counter(), defaultdict(list)
        compare({'a': [0.0]}, {'a': [0]}, 1, [], differences, examples)
        self.assertEqual(sum(differences.values()), 1)


if __name__ == '__main__':
    unittest.main()
