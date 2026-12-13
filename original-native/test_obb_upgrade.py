"""Exercise the same streaming importer as the Mac picker and Windows Setup."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

import inputs


class UpgradeTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.source = self.root / "renamed.bin"
        self.delta = self.root / "upgrade.bin"
        self.destination = self.root / "copy.obb"

    def test_import_is_based_on_contents(self):
        self.source.write_bytes(b"abc")
        with self.assertRaises(ValueError):
            inputs.write_obb_delta(self.source, self.delta)
        self.assertFalse(self.delta.exists())

    def compile_reader(self):
        compiler = shutil.which("clang") or "build/msys/clang64/bin/clang.exe"
        self.reader = self.root / "importer.exe"
        subprocess.run([compiler, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                        "installer/upgrade-obb.c", "-o", self.reader,
                        *(["-municode"] if os.name == "nt" else [])], check=True)

    def test_partial_input_cannot_publish(self):
        self.compile_reader()
        self.source.write_bytes(b"abc")
        self.delta.write_bytes(b"short")
        cmd = [self.reader, self.source, self.delta, self.destination]
        self.assertNotEqual(subprocess.run(cmd).returncode, 0)
        self.assertFalse(self.destination.exists())
        self.destination.write_bytes(b"live")
        self.assertNotEqual(subprocess.run(cmd).returncode, 0)
        self.assertEqual(self.destination.read_bytes(), b"live")

    @unittest.skipUnless(os.getenv("SHUTTLE_OBB_FIXTURES"), "requires three verified OBB revisions")
    def test_official_inputs(self):
        self.compile_reader()
        versions = Path(os.environ["SHUTTLE_OBB_FIXTURES"])
        inputs.write_obb_delta(versions / "460.9.obb", self.delta)
        for version, digest in inputs.LEGACY_OBBS.items():
            source = versions / (version + ".obb")
            with source.open("rb") as stream:
                self.assertEqual(hashlib.file_digest(stream, "sha256").hexdigest(), digest)
            subprocess.run([self.reader, source, self.delta, self.destination], check=True)
            inputs.check_file(self.destination, *inputs.OBB[1:])
            print(version, "-> 460.9", inputs.OBB[2], flush=True)
            self.destination.unlink()
