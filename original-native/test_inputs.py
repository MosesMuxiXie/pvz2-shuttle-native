import hashlib
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
from zipfile import ZipFile

from inputs import check_file, verify


class BuildInputTests(unittest.TestCase):
    def test_rejects_changed_contents_even_when_size_matches(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "game.apk"
            path.write_bytes(b"wrong")
            with self.assertRaisesRegex(ValueError, "game.apk.*SHA-256"):
                check_file(path, 5, hashlib.sha256(b"right").hexdigest())

    def test_checks_core_inside_apk(self):
        def spec(name, data):
            return name, len(data), hashlib.sha256(data).hexdigest()

        with tempfile.TemporaryDirectory() as directory:
            apk = Path(directory) / "game.apk"
            obb = Path(directory) / "game.obb"
            obb.write_bytes(b"obb")
            game = spec("lib/arm64-v8a/libPVZ2.so", b"game")
            core = spec("shuttle-core-460.11.so", b"core")
            for content in (b"core", b"fake"):
                with self.subTest(content=content):
                    with ZipFile(apk, "w") as archive:
                        archive.writestr(game[0], b"game")
                        archive.writestr("lib/arm64-v8a/libczProject.so", content)
                    with patch.multiple("inputs", APK=spec(apk.name, apk.read_bytes()),
                                        OBB=spec(obb.name, b"obb"), GAME=game, SHUTTLE_CORE=core):
                        if content == b"core":
                            verify(apk, obb)
                        else:
                            with self.assertRaisesRegex(ValueError, "libczProject.so.*SHA-256"):
                                verify(apk, obb)

    def test_reports_truncated_input(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "game.obb"
            path.write_bytes(b"")
            with self.assertRaisesRegex(ValueError, "game.obb.*size"):
                check_file(path, 1, hashlib.sha256(b"x").hexdigest())
