"""The hand-over inventory has to say which files a clean checkout still needs.

Every case here builds a tiny tree with its own `native/CMakeLists.txt`, so the parser is
tested against the shapes it actually meets (`add_library`, `add_executable`,
`target_sources`, `include(cmake/...)`) rather than against the real repository.
"""

import io
import pathlib
import tempfile
import unittest
from contextlib import redirect_stderr
from unittest import mock

import handover_inventory as inventory


CMAKE = """cmake_minimum_required(VERSION 3.24)
include(cmake/Dependencies.cmake)
add_library(shuttle_catalog STATIC src/catalog.cpp
    src/save.cpp)
add_executable(PvZ2SHUTTLE src/main.cpp)
target_sources(PvZ2SHUTTLE PRIVATE src/launcher.cpp)
if(BUILD_TESTING)
    add_executable(catalog_test tests/catalog_test.cpp)
endif()
"""


class ParsingTest(unittest.TestCase):
    def test_referenced_inputs_come_from_the_targets(self):
        found = inventory.read_required_inputs(CMAKE)
        self.assertEqual(
            found,
            [
                "native/cmake/Dependencies.cmake",
                "native/src/catalog.cpp",
                "native/src/launcher.cpp",
                "native/src/main.cpp",
                "native/src/save.cpp",
                "native/tests/catalog_test.cpp",
            ],
        )

    def test_a_missing_input_is_reported_not_ignored(self):
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            (root / "native").mkdir()
            (root / "native" / "CMakeLists.txt").write_text(CMAKE, encoding="utf-8")
            (root / "native" / "src").mkdir()
            (root / "native" / "src" / "catalog.cpp").write_text("// a\n", encoding="utf-8")
            report = inventory.scan(root)
        self.assertIn("native/src/save.cpp", report["missing"])
        self.assertIn("native/src/catalog.cpp", [row["path"] for row in report["entries"]])
        self.assertNotIn("native/src/catalog.cpp", report["missing"])


class ClassificationTest(unittest.TestCase):
    def test_every_class_is_named(self):
        cases = {
            "native/src/catalog.cpp": "source",
            "native/tests/catalog_test.cpp": "source",
            "tools/dev/handover_inventory.py": "tooling",
            "content/native/entrypoints.json": "content",
            "docs/audits/2026-11-18-handover-inputs.md": "docs",
            "installer/PvZ2SHUTTLE.iss": "distribution",
            "VERSION": "distribution",
            "build/audit/probe.py": "local-evidence",
            ".superpowers/sdd/progress.md": "local-evidence",
            "audit.json": "local-evidence",
            "NEXT_AI_START_HERE.md": "docs",
            "game/engine/board.py": "python",
            "main.py": "python",
            "packaging/macos/build_mac_app.py": "python",
            "requirements.txt": "python",
            ".git/config": "local-evidence",
            "game/__pycache__/app.cpython-312.pyc": "local-evidence",
            "mystery.bin": "unknown",
        }
        for path, expected in cases.items():
            with self.subTest(path=path):
                self.assertEqual(inventory.classify(path), expected)

    def test_untracked_and_modified_paths_carry_their_state(self):
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            (root / "native").mkdir()
            (root / "native" / "CMakeLists.txt").write_text("// a\n", encoding="utf-8")
            (root / "content" / "native").mkdir(parents=True)
            (root / "content" / "native" / "waves.json").write_text("{}\n", encoding="utf-8")
            report = inventory.scan(
                root,
                required=[],
                changes=[(" M", "native/CMakeLists.txt"), ("??", "content/native/waves.json")],
            )
        states = {row["path"]: row["state"] for row in report["entries"]}
        self.assertEqual(states["native/CMakeLists.txt"], "modified")
        self.assertEqual(states["content/native/waves.json"], "untracked")

    def test_a_path_that_cannot_be_read_refuses_the_record(self):
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            (root / "native" / "src").mkdir(parents=True)
            unreadable = root / "native" / "src" / "catalog.cpp"
            unreadable.write_text("// a\n", encoding="utf-8")
            (root / "native" / "src" / "save.cpp").write_text("// b\n", encoding="utf-8")
            output = root / "record.json"
            real = inventory.digest_bytes

            def refuse(path):
                if path.name == "catalog.cpp":
                    raise PermissionError(13, "Access is denied", str(path))
                return real(path)

            with mock.patch.object(inventory, "digest_bytes", refuse):
                report = inventory.scan(root)
                with redirect_stderr(io.StringIO()):
                    code = inventory.main(["--root", str(root), "--out", str(output)])

        self.assertFalse(report["complete"])
        self.assertEqual([row["path"] for row in report["errors"]], ["native/src/catalog.cpp"])
        self.assertIn("Access is denied", report["errors"][0]["error"])
        self.assertNotIn("native/src/catalog.cpp", [row["path"] for row in report["entries"]])
        self.assertEqual(code, 2)
        self.assertFalse(output.exists())


class DigestTest(unittest.TestCase):
    def test_the_tree_digest_ignores_content_free_changes(self):
        with tempfile.TemporaryDirectory() as first, tempfile.TemporaryDirectory() as second:
            for root in (pathlib.Path(first), pathlib.Path(second)):
                (root / "native" / "src").mkdir(parents=True)
                (root / "native" / "src" / "catalog.cpp").write_text("// a\n", encoding="utf-8")
            one = inventory.scan(pathlib.Path(first))
            two = inventory.scan(pathlib.Path(second))
            self.assertEqual(one["digest"], two["digest"])
            (pathlib.Path(second) / "native" / "src" / "catalog.cpp").write_text(
                "// b\n", encoding="utf-8")
            three = inventory.scan(pathlib.Path(second))
        self.assertNotEqual(one["digest"], three["digest"])

    def test_local_evidence_stays_out_of_the_digest(self):
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            (root / "native" / "src").mkdir(parents=True)
            (root / "native" / "src" / "catalog.cpp").write_text("// a\n", encoding="utf-8")
            (root / "build").mkdir()
            (root / "build" / "log.txt").write_text("noise\n", encoding="utf-8")
            report = inventory.scan(root)
        paths = [row["path"] for row in report["entries"]]
        self.assertNotIn("build/log.txt", paths)
        self.assertEqual(report["totals"]["local-evidence"], 0)

    def test_an_evidence_tree_is_pruned_before_it_is_walked(self):
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            (root / "native" / "src").mkdir(parents=True)
            (root / "native" / "src" / "catalog.cpp").write_text("// a\n", encoding="utf-8")
            (root / "build" / "SDL3.framework" / "Headers").mkdir(parents=True)
            (root / "build" / "SDL3.framework" / "Headers" / "SDL.h").write_text(
                "// c\n", encoding="utf-8")
            found, errors = inventory.walk_all(root)
        self.assertEqual(found, [("native/src/catalog.cpp", "source")])
        self.assertEqual(errors, [])

    def test_an_added_or_missing_input_changes_the_input_set(self):
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            (root / "native" / "src").mkdir(parents=True)
            (root / "native" / "src" / "catalog.cpp").write_text("// a\n", encoding="utf-8")
            (root / "native" / "CMakeLists.txt").write_text(
                "add_executable(shuttle src/catalog.cpp src/late.cpp)\n", encoding="utf-8")
            first = inventory.scan(root)
            (root / "native" / "src" / "late.cpp").write_text("// b\n", encoding="utf-8")
            second = inventory.scan(root)
            (root / "native" / "src" / "late.cpp").unlink()
            third = inventory.scan(root)
        self.assertEqual(first["required_missing"], ["native/src/late.cpp"])
        self.assertFalse(first["complete"])
        self.assertNotEqual(first["digest"], second["digest"])
        self.assertEqual(second["required_missing"], [])
        self.assertTrue(second["complete"])
        self.assertEqual(third["required_missing"], ["native/src/late.cpp"])
        self.assertEqual(first["digest"], third["digest"])


if __name__ == "__main__":
    unittest.main()
