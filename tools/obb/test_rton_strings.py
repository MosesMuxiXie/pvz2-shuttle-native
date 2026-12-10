"""Android saves also use uncached and independently cached UTF-8 strings."""
import unittest
from test_rton_decode import rton, document, entry, string


def text(value):
    raw = value.encode('utf-8')
    return bytes([len(value), len(raw)]) + raw


class StringTableTest(unittest.TestCase):
    def test_numeric_reference_uid_byte_order(self):
        value = b'\x83\x02' + text('S') + b'\x02\x01\x01\x23\x45\x67'
        self.assertEqual(self.decode(entry('x', value)), {'x': 'RTID(1.2.67452301@S)'})

    def decode(self, body):
        return rton.to_plain(rton.decode_document(document(body))['doc'])

    def test_uncached_ascii_does_not_change_ascii_cache(self):
        body = entry('x', b'\x81\x01a') + entry('y', b'\x91\x01')
        self.assertEqual(self.decode(body), {'x': 'a', 'y': 'y'})

    def test_uncached_unicode_literal(self):
        self.assertEqual(self.decode(entry('x', b'\x82' + text('测试'))), {'x': '测试'})

    def test_unicode_cache_recall(self):
        body = entry('x', b'\x92' + text('测试')) + entry('y', b'\x93\x00')
        self.assertEqual(self.decode(body), {'x': '测试', 'y': '测试'})

    def test_unicode_cache_does_not_change_ascii_cache(self):
        body = entry('x', b'\x92' + text('测试')) + entry('y', b'\x91\x01')
        self.assertEqual(self.decode(body), {'x': '测试', 'y': 'y'})

    def test_unicode_recall_cannot_use_ascii_table(self):
        with self.assertRaises(rton.RtonError):
            self.decode(entry('x', b'\x93\x00'))


if __name__ == '__main__':
    unittest.main()
