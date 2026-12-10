"""The inventory must describe the tree, not itself.

`native/tests/artifact_test.cpp` re-hashes every row from C++. These cases keep
the Python side honest: the recorded table has to equal a fresh walk, and a
tampered file has to make `--check` fail.
"""

from __future__ import annotations

import json
import pathlib
import shutil
import sys
import tempfile
import unittest

TOOLS = pathlib.Path(__file__).resolve().parent
ROOT = TOOLS.parents[1]
sys.path.insert(0, str(TOOLS))

import artifacts  # noqa: E402


class Inventory(unittest.TestCase):
    def test_recorded_table_matches_the_tree(self) -> None:
        recorded = json.loads((ROOT / "content/native/artifacts.json").read_text(encoding="utf-8"))
        fresh = artifacts.build(ROOT)
        self.assertEqual(recorded["files"], fresh["files"])
        self.assertEqual(recorded["count"], len(fresh["files"]))
        self.assertEqual(recorded["roles"], fresh["roles"])

    def test_every_role_is_present(self) -> None:
        recorded = json.loads((ROOT / "content/native/artifacts.json").read_text(encoding="utf-8"))
        self.assertEqual(set(recorded["roles"]), artifacts.REQUIRED)
        self.assertEqual(recorded["roles"]["levels"], 1809)

    def test_paths_stay_inside_the_repository(self) -> None:
        recorded = json.loads((ROOT / "content/native/artifacts.json").read_text(encoding="utf-8"))
        for row in recorded["files"]:
            path = pathlib.PurePosixPath(row["path"])
            self.assertFalse(path.is_absolute(), row["path"])
            self.assertNotIn("..", path.parts, row["path"])
            self.assertGreater(row["size"], 0, row["path"])
            self.assertEqual(len(row["sha256"]), 64, row["path"])

    def test_missing_role_is_refused(self) -> None:
        with tempfile.TemporaryDirectory() as scratch:
            root = pathlib.Path(scratch)
            for role, target, _ in artifacts.SOURCES:
                if role == "decoder":
                    continue
                source = ROOT / target
                destination = root / target
                destination.parent.mkdir(parents=True, exist_ok=True)
                if source.is_dir():
                    shutil.copytree(source, destination, dirs_exist_ok=True)
                else:
                    shutil.copyfile(source, destination)
            with self.assertRaises(SystemExit):
                artifacts.build(root)

    def test_edited_file_breaks_the_check(self) -> None:
        with tempfile.TemporaryDirectory() as scratch:
            root = pathlib.Path(scratch)
            for role, target, _ in artifacts.SOURCES:
                source = ROOT / target
                destination = root / target
                destination.parent.mkdir(parents=True, exist_ok=True)
                if source.is_dir():
                    shutil.copytree(source, destination, dirs_exist_ok=True)
                else:
                    shutil.copyfile(source, destination)
            (root / "content/native/artifacts.json").write_text(
                json.dumps(artifacts.build(root), indent=1), encoding="utf-8"
            )
            victim = root / "content/plants.json"
            victim.write_text(victim.read_text(encoding="utf-8") + "\n", encoding="utf-8")
            recorded = json.loads((root / "content/native/artifacts.json").read_text(encoding="utf-8"))
            self.assertNotEqual(recorded["files"], artifacts.build(root)["files"])


if __name__ == "__main__":
    unittest.main()
