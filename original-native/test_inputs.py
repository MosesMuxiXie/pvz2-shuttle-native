import hashlib
import tempfile
import unittest
from pathlib import Path

from inputs import check_file


class BuildInputTests(unittest.TestCase):
    def test_rejects_changed_contents_even_when_size_matches(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "game.apk"
            path.write_bytes(b"wrong")
            with self.assertRaisesRegex(ValueError, "game.apk.*SHA-256"):
                check_file(path, 5, hashlib.sha256(b"right").hexdigest())

    def test_reports_truncated_input(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "game.obb"
            path.write_bytes(b"")
            with self.assertRaisesRegex(ValueError, "game.obb.*size"):
                check_file(path, 1, hashlib.sha256(b"x").hexdigest())
