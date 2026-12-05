"""``tools/contentc/news.py`` 的回归测试（S8-local 公告与版本）。

两类断言：

* **产物测试**：对仓库里已生成的 ``native/generated/announcements.json`` 直接断言
  1 条 build 和已编译的 changelog、版本与 ``native/CMakeLists.txt`` 一致、
  时间戳是内容寻址的 ``sha256:<16>``、整份产物里没有任何 URL/协议串（本地化就是要 0 网络）。
* **夹具测试**：在临时目录里造 changelog 与 CMakeLists，钉住标题解析（破折号 / 括号日期 /
  无标题）、备注上限与换行续行合并、``-n`` 条数上限、``--clip`` 截断、``--check`` 的
  「过期/缺失返回 2」、以及两种缺源报错。

跑法::

    python -m unittest tools.tests.test_news
"""

from __future__ import annotations

import contextlib
import io
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "contentc"))

import news as N  # noqa: E402

PRODUCT = ROOT / "native" / "generated" / "announcements.json"
CMAKE = ROOT / "native" / "CMakeLists.txt"
CHANGELOG = ROOT / "CHANGELOG.md"

FIXTURE_CHANGELOG = """# 更新记录

## 2.0.0 — 大版本（2026-12-01）

- 第一条要点，很长很长，尾巴会折到下一行
  继续在缩进里
- 第二条要点
- 第三条要点
- 第四条要点

## 1.9.0 (2026-11-01)

- 只有 ASCII 括号的日期

## 1.8.0 - ASCII 破折号

- 用短横线分节
"""

FIXTURE_CMAKE = '''cmake_minimum_required(VERSION 3.24)
project(PvZ2SHUTTLE VERSION 7.7.7 LANGUAGES CXX)
set(PVZ_DATA_VERSION "999.1" CACHE STRING "data")
'''


def _quiet(argv: list[str]) -> tuple[int, str, str]:
    """Run ``news.main`` without letting its prints into the test output."""
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        code = N.main(argv)
    return code, out.getvalue(), err.getvalue()


class Fixture(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name)
        self.changelog = self.tmp / "CHANGELOG.md"
        self.changelog.write_text(FIXTURE_CHANGELOG, encoding="utf-8")
        self.cmake = self.tmp / "CMakeLists.txt"
        self.cmake.write_text(FIXTURE_CMAKE, encoding="utf-8")
        self.out = self.tmp / "announcements.json"

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def compile(self, **kwargs):
        return N.compile_news(
            kwargs.pop("changelog", self.changelog),
            kwargs.pop("cmake", self.cmake),
            kwargs.pop("entries", N.DEFAULT_ENTRIES),
            kwargs.pop("notes", N.DEFAULT_NOTES),
            kwargs.pop("clip", N.DEFAULT_CLIP),
        )


class ShippedProduct(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.payload = json.loads(PRODUCT.read_text(encoding="utf-8"))

    def test_product_holds_build_and_changelog(self) -> None:
        entries = self.payload["entries"]
        self.assertEqual(self.payload["format"], 1)
        self.assertEqual(self.payload["source"], "CHANGELOG.md")
        published = N.parse_changelog(CHANGELOG.read_text(encoding="utf-8"))
        self.assertEqual(len(entries), 1 + min(len(published), N.DEFAULT_ENTRIES))
        self.assertEqual(entries[0]["id"], "build")
        self.assertEqual(entries[0]["kind"], "build")
        self.assertEqual(self.payload["counts"]["build"], 1)
        self.assertEqual(self.payload["counts"]["changelog"], len(entries) - 1)
        self.assertEqual(self.payload["counts"]["changelogTotal"], len(published))

    def test_versions_come_from_the_cmake_file(self) -> None:
        version, data = N.read_versions(CMAKE)
        self.assertEqual(self.payload["build"], {"version": version, "data": data})
        self.assertEqual(self.payload["entries"][0]["version"], version)
        self.assertEqual(self.payload["entries"][1]["version"], version)
        self.assertEqual(data, "460.9")

    def test_stamp_is_content_addressed(self) -> None:
        stamp = self.payload["generated"]
        self.assertRegex(stamp, r"^sha256:[0-9a-f]{16}$")
        body = {key: value for key, value in self.payload.items() if key != "generated"}
        self.assertEqual(stamp, N.stamp(body), "the stamp must recompute from the payload")

    def test_product_carries_no_network_string(self) -> None:
        text = json.dumps(self.payload, ensure_ascii=False)
        for needle in ("http://", "https://", "curl", "socket", "www."):
            self.assertNotIn(needle, text, f"the local table must not carry {needle!r}")
        self.assertIn("没有联网查询", text, "the build entry says it in words")

    def test_changelog_dates_are_real(self) -> None:
        for entry in self.payload["entries"]:
            if entry["kind"] == "build":
                self.assertEqual(entry["date"], "")
                continue
            self.assertRegex(entry["date"], r"^\d{4}-\d{2}-\d{2}$", entry["id"])

    def test_notes_are_clipped_to_one_line(self) -> None:
        for entry in self.payload["entries"]:
            for note in entry["notes"]:
                self.assertLessEqual(len(note), N.DEFAULT_CLIP, entry["id"])


class HeadingParsing(Fixture):
    def test_em_dash_heading_with_chinese_date(self) -> None:
        entry = self.compile()["entries"][1]
        self.assertEqual(entry["version"], "2.0.0")
        self.assertEqual(entry["title"], "大版本")
        self.assertEqual(entry["date"], "2026-12-01")

    def test_ascii_parentheses_date_and_no_title(self) -> None:
        entries = self.compile()["entries"]
        no_title = [e for e in entries if e["version"] == "1.9.0"][0]
        self.assertEqual(no_title["date"], "2026-11-01")
        self.assertEqual(no_title["title"], "1.9.0", "a heading without a title falls back to it")

    def test_ascii_dash_separator(self) -> None:
        entry = [e for e in self.compile()["entries"] if e["version"] == "1.8.0"][0]
        self.assertEqual(entry["title"], "ASCII 破折号")
        self.assertEqual(entry["date"], "")

    def test_bullets_keep_wrapped_continuation(self) -> None:
        notes = self.compile(notes=4)["entries"][1]["notes"]
        self.assertEqual(len(notes), 4)
        self.assertIn("继续在缩进里", notes[0], "an indented continuation joins the bullet above")
        self.assertTrue(notes[0].startswith("第一条要点"))


class Bounds(Fixture):
    def test_note_cap_counts_what_it_dropped(self) -> None:
        payload = self.compile(notes=2)
        entry = payload["entries"][1]
        self.assertEqual(len(entry["notes"]), 2)
        self.assertEqual(entry["notesDropped"], 2)
        self.assertEqual(payload["counts"]["notesDropped"], 2)

    def test_entries_cap_keeps_the_newest(self) -> None:
        payload = self.compile(entries=1)
        versions = [e["version"] for e in payload["entries"]]
        self.assertEqual(versions, ["7.7.7", "2.0.0"], "build first, then the newest heading")
        self.assertEqual(payload["counts"]["changelog"], 1)
        self.assertEqual(payload["counts"]["changelogTotal"], 3)
        self.assertEqual(payload["counts"]["changelogDropped"], 2)

    def test_clip_cuts_and_counts(self) -> None:
        payload = self.compile(clip=6)
        note = payload["entries"][1]["notes"][0]
        self.assertTrue(note.endswith("…"), note)
        self.assertEqual(len(note), 6)
        self.assertGreaterEqual(payload["counts"]["notesClipped"], 1)

    def test_clip_zero_disables_the_cut(self) -> None:
        payload = self.compile(clip=0)
        self.assertEqual(payload["counts"]["notesClipped"], 0)
        self.assertGreater(len(payload["entries"][1]["notes"][0]), 6)

    def test_stamp_is_stable_and_content_bound(self) -> None:
        first = self.compile()["generated"]
        second = self.compile()["generated"]
        self.assertEqual(first, second, "same sources must stamp the same")
        self.changelog.write_text(FIXTURE_CHANGELOG.replace("第二条要点", "第二条要点（改）"),
                                  encoding="utf-8")
        self.assertNotEqual(first, self.compile()["generated"], "a changed bullet changes the stamp")


class CommandLine(Fixture):
    def test_writes_then_check_passes(self) -> None:
        code, out, _ = _quiet(["--changelog", str(self.changelog), "--cmake", str(self.cmake),
                               "--out", str(self.out)])
        self.assertEqual(code, 0)
        self.assertIn("entries=4", out)
        self.assertTrue(self.out.is_file())
        code, _, err = _quiet(["--changelog", str(self.changelog), "--cmake", str(self.cmake),
                               "--out", str(self.out), "--check"])
        self.assertEqual(code, 0, err)
        self.assertIn("[ok]", _quiet(["--changelog", str(self.changelog), "--cmake",
                                      str(self.cmake), "--out", str(self.out), "--check"])[1])

    def test_check_reports_a_missing_product(self) -> None:
        code, _, err = _quiet(["--changelog", str(self.changelog), "--cmake", str(self.cmake),
                               "--out", str(self.tmp / "nope.json"), "--check"])
        self.assertEqual(code, 2)
        self.assertIn("missing", err)

    def test_check_reports_a_stale_product(self) -> None:
        self.out.write_text('{"entries":[]}\n', encoding="utf-8")
        code, _, err = _quiet(["--changelog", str(self.changelog), "--cmake", str(self.cmake),
                               "--out", str(self.out), "--check"])
        self.assertEqual(code, 2)
        self.assertIn("stale", err)

    def test_dry_run_writes_nothing(self) -> None:
        code, out, _ = _quiet(["--changelog", str(self.changelog), "--cmake", str(self.cmake),
                               "--out", str(self.out), "--dry-run"])
        self.assertEqual(code, 0)
        self.assertIn("dry run", out)
        self.assertFalse(self.out.exists())

    def test_missing_changelog_is_named(self) -> None:
        code, _, err = _quiet(["--changelog", str(self.tmp / "nope.md"), "--cmake", str(self.cmake),
                               "--out", str(self.out)])
        self.assertEqual(code, 2)
        self.assertIn("nope.md", err)
        self.assertIn("cannot read", err)

    def test_cmake_without_version_is_named(self) -> None:
        self.cmake.write_text("project(Other VERSION 1.0)\n", encoding="utf-8")
        code, _, err = _quiet(["--changelog", str(self.changelog), "--cmake", str(self.cmake),
                               "--out", str(self.out)])
        self.assertEqual(code, 2)
        self.assertIn("project(PvZ2SHUTTLE VERSION", err)

    def test_empty_changelog_is_refused(self) -> None:
        self.changelog.write_text("# 更新记录\n\n没有标题\n", encoding="utf-8")
        code, _, err = _quiet(["--changelog", str(self.changelog), "--cmake", str(self.cmake),
                               "--out", str(self.out)])
        self.assertEqual(code, 2)
        self.assertIn("no `## <version>", err)


class RealSources(unittest.TestCase):
    def test_repository_changelog_shape(self) -> None:
        text = CHANGELOG.read_text(encoding="utf-8")
        headings = [line for line in text.splitlines() if line.startswith("## ")]
        self.assertTrue(headings, "the changelog must have at least one release heading")
        self.assertEqual(len(N.parse_changelog(text)), len(headings))
        self.assertTrue(all(re.match(r"^## \S", line) for line in headings))

    def test_product_matches_a_fresh_compile(self) -> None:
        payload = N.compile_news(CHANGELOG, CMAKE)
        self.assertEqual(N.render_json(payload), PRODUCT.read_text(encoding="utf-8"),
                         "the shipped table is stale: run python tools/contentc/news.py")


if __name__ == "__main__":
    unittest.main()
