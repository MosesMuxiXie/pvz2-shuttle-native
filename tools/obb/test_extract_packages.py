"""Wrong reference inputs must leave the selected PACKAGES output untouched."""
import hashlib
import pathlib
import tempfile
import unittest
from unittest.mock import patch

import extract_packages as X


class ExtractPackagesTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = pathlib.Path(self.temp.name)
        self.obb = self.root / 'reference.obb'
        self.obb.write_bytes(b'archive')
        self.output = self.root / 'active.bin'
        self.output.write_bytes(b'previous baseline')
        self.obb_hash = hashlib.sha256(b'archive').hexdigest()
        self.raw = b'verified packages'
        self.raw_hash = hashlib.sha256(self.raw).hexdigest()

    def test_wrong_obb_does_not_replace_active_stream(self):
        with self.assertRaises(ValueError):
            X.extract(self.obb, self.output, expected_obb_sha256='0'*64,
                      expected_stream_sha256=self.raw_hash)
        self.assertEqual(self.output.read_bytes(), b'previous baseline')

    def test_wrong_packages_does_not_replace_active_stream(self):
        with patch.object(X, 'read_packages_stream', return_value=([], {}, self.raw)):
            with self.assertRaises(ValueError):
                X.extract(self.obb, self.output, expected_obb_sha256=self.obb_hash,
                          expected_stream_sha256='0'*64)
        self.assertEqual(self.output.read_bytes(), b'previous baseline')

    def test_verified_inputs_replace_output_and_report_real_digests(self):
        with patch.object(X, 'read_packages_stream', return_value=([], {'subgroup_index': 687}, self.raw)):
            report = X.extract(self.obb, self.output, expected_obb_sha256=self.obb_hash,
                               expected_stream_sha256=self.raw_hash)
        self.assertEqual(self.output.read_bytes(), self.raw)
        self.assertEqual(report['obb_sha256'], self.obb_hash)
        self.assertEqual(report['decompressed_stream_sha256'], self.raw_hash)
        self.assertEqual(report['subgroup_index'], 687)

    def test_output_must_not_replace_source_archive(self):
        with patch.object(X, 'read_packages_stream', return_value=([], {}, self.raw)):
            with self.assertRaises(ValueError):
                X.extract(self.obb, self.obb, expected_obb_sha256=self.obb_hash,
                          expected_stream_sha256=self.raw_hash)
        self.assertEqual(self.obb.read_bytes(), b'archive')

    def test_metadata_must_not_replace_source_or_packages(self):
        for destination in (self.obb, self.output):
            with self.subTest(destination=destination), patch.object(X, 'extract', return_value={}) as extract:
                with patch('sys.argv', ['extract_packages.py', '--obb', str(self.obb),
                                       '--out', str(self.output), '--metadata', str(destination),
                                       '--expected-obb-sha256', self.obb_hash,
                                       '--expected-stream-sha256', self.raw_hash]):
                    with self.assertRaises(SystemExit):
                        X.main()
                extract.assert_not_called()


if __name__ == '__main__':
    unittest.main()
