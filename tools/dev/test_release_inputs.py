"""The release record has to break when any production input changes."""

import io
import json
import pathlib
import shutil
import tempfile
import unittest
from contextlib import redirect_stderr

import release_inputs


def seed(root: pathlib.Path) -> None:
    for relative, text in {
        "native/src/catalog.cpp": "// catalog\n",
        "native/src/save.cpp": "// save\n",
        "native/CMakeLists.txt": "add_library(shuttle src/catalog.cpp src/save.cpp)\n",
        "native/tests/save_test.cpp": "// test\n",
        "content/plants.json": "{}\n",
        "content/native/plants.json": "{}\n",
        "installer/PvZ2SHUTTLE-native.iss": "[Setup]\n",
        "tools/build_native_windows.ps1": "cmake\n",
        "tools/build_installer.ps1": "iscc\n",
        "VERSION": "26.10.1\n",
        "NOTICE.md": "# NOTICE\n",
        "LICENSE": "MIT\n",
    }.items():
        path = root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")


PINNED = """FetchContent_Declare(Tiny
    URL https://example.invalid/tiny/refs/tags/v1.0.0
    URL_HASH SHA256={hash})
FetchContent_MakeAvailable(Tiny)
"""


class FreezeTest(unittest.TestCase):
    def test_the_same_tree_freezes_to_the_same_digest(self):
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            seed(root)
            first = release_inputs.freeze(root)
            second = release_inputs.freeze(root)
        self.assertTrue(first["complete"])
        self.assertEqual(first["digest"], second["digest"])
        self.assertEqual({row["group"] for row in first["entries"]},
                         {"source", "content", "build", "installer", "packaging"})

    def test_audit_output_is_not_an_input(self):
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            seed(root)
            frozen = release_inputs.freeze(root)
            (root / "build" / "audit").mkdir(parents=True)
            (root / "build" / "audit" / "release-inputs.json").write_text(
                json.dumps(frozen), encoding="utf-8")
            report = release_inputs.verify(root, frozen)
        self.assertTrue(report["complete"])

    def test_changed_added_and_missing_inputs_all_break_the_record(self):
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            seed(root)
            frozen = release_inputs.freeze(root)
            (root / "content" / "native" / "plants.json").write_text("{}\n\n", encoding="utf-8")
            changed = release_inputs.verify(root, frozen)
            self.assertEqual([row["kind"] for row in changed["problems"]], ["changed"])
            self.assertEqual(changed["problems"][0]["path"], "content/native/plants.json")

            (root / "native" / "src" / "extra.cpp").write_text("// extra\n", encoding="utf-8")
            added = release_inputs.verify(root, frozen)
            self.assertIn("added", [row["kind"] for row in added["problems"]])

            (root / "installer" / "PvZ2SHUTTLE-native.iss").unlink()
            missing = release_inputs.verify(root, frozen)
            self.assertIn("missing", [row["kind"] for row in missing["problems"]])

    def test_verify_refuses_a_tampered_manifest(self):
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            seed(root)
            frozen = release_inputs.freeze(root)
            frozen["entries"][0]["sha256"] = "0" * 64
            report = release_inputs.verify(root, frozen)
        self.assertFalse(report["complete"])
        self.assertIn("manifest-digest", [row["kind"] for row in report["problems"]])

    def test_missing_required_inputs_are_named(self):
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            seed(root)
            (root / "native" / "CMakeLists.txt").unlink()
            report = release_inputs.freeze(root)
            empty = pathlib.Path(temp) / "empty"
            empty.mkdir()
            empty_report = release_inputs.freeze(empty)
        self.assertFalse(report["complete"])
        self.assertIn({"path": "native/CMakeLists.txt", "error": "missing required release input"},
                      report["errors"])
        self.assertFalse(empty_report["complete"])
        named = {row["path"] for row in empty_report["errors"]}
        self.assertTrue(set(release_inputs.REQUIRED_FILES) <= named)

    def test_a_dependency_tree_change_breaks_the_record(self):
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            seed(root)
            (root / "native" / "CMakeLists.txt").write_text(PINNED.format(hash="0" * 64),
                                                            encoding="utf-8")
            source = root / "deps" / "tiny"
            source.mkdir(parents=True)
            (source / "tiny.h").write_text("#pragma once\n", encoding="utf-8")
            frozen = release_inputs.freeze(root, dependencies={"Tiny": source})
            (source / "tiny.h").write_text("#pragma once\n// changed\n", encoding="utf-8")
            changed = release_inputs.verify(root, frozen)
            (source / "extra.h").write_text("// added\n", encoding="utf-8")
            added = release_inputs.verify(root, frozen)
            (source / "tiny.h").unlink()
            (source / "extra.h").unlink()
            (source / "tiny.h").write_text("#pragma once\n", encoding="utf-8")
            shutil.rmtree(source)
            missing = release_inputs.verify(root, frozen)
        self.assertTrue(frozen["complete"])
        self.assertEqual(frozen["dependencies"][0]["version"], "v1.0.0")
        self.assertEqual([row["kind"] for row in changed["problems"]], ["dependency-changed"])
        self.assertEqual([row["kind"] for row in added["problems"]], ["dependency-changed"])
        self.assertEqual([row["kind"] for row in missing["problems"]], ["dependency-missing"])

    def test_cli_requires_the_dependency_source_it_declares(self):
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            seed(root)
            (root / "native" / "CMakeLists.txt").write_text(PINNED.format(hash="0" * 64),
                                                            encoding="utf-8")
            source = root / "deps" / "tiny"
            source.mkdir(parents=True)
            (source / "tiny.h").write_text("#pragma once\n", encoding="utf-8")
            output = root / "build" / "frozen.json"
            output.parent.mkdir(parents=True)
            with redirect_stderr(io.StringIO()) as errors:
                missing = release_inputs.main(["freeze", "--root", str(root), "--out", str(output)])
            self.assertFalse(output.exists())
            with redirect_stderr(io.StringIO()):
                provided = release_inputs.main(["freeze", "--root", str(root), "--out", str(output),
                                                "--dependency", f"Tiny={source}"])
            written = output.exists()
        self.assertEqual(missing, 2)
        self.assertIn("dependency:Tiny", errors.getvalue())
        self.assertEqual(provided, 0)
        self.assertTrue(written)

    def test_cli_refuses_to_freeze_an_unreadable_input(self):
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            seed(root)
            output = root / "build" / "frozen.json"
            output.parent.mkdir(parents=True)
            real = release_inputs.digest_file

            def refuse(path):
                if path.name == "save.cpp":
                    raise PermissionError(13, "Access is denied", str(path))
                return real(path)

            release_inputs.digest_file = refuse
            try:
                with redirect_stderr(io.StringIO()):
                    code = release_inputs.main([
                        "freeze", "--root", str(root), "--out", str(output)])
            finally:
                release_inputs.digest_file = real
        self.assertEqual(code, 2)
        self.assertFalse(output.exists())


if __name__ == "__main__":
    unittest.main()
