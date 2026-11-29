"""Tests for native/generated/lawn_geometry.json and tools/contentc/lawn_geometry.py.

Two groups, like every other generator in this tree:

* `Shipped*` reads the committed table and holds it to the contract the captain
  set: every world has an entry, the rectangle stays inside the sheet, the cells
  are a plausible board cell, a world with no lawn green still gets a rectangle
  and says how it got one, and the stamp can be recomputed from the payload.
* `Compile*` rebuilds the table from the artwork and requires the bytes to match,
  then tries to get a bad table past `--check`.

The art lives in the sibling Python project (`PvZ2SHUTTLE/assets/lawn`), so the
compile group skips when it is not on this machine - the shipped group does not.
"""

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PRODUCT = ROOT / "native" / "generated" / "lawn_geometry.json"
MODULE = ROOT / "tools" / "contentc" / "lawn_geometry.py"
WORLDS = ROOT / "content" / "worlds.json"
SIZES = ROOT / "native" / "generated" / "board_sizes.json"
MEDIA = ROOT / "docs" / "media"

sys.path.insert(0, str(ROOT))

from tools.contentc import lawn_geometry as lg  # noqa: E402


def load(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


class ShippedGeometryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.payload = load(PRODUCT)
        cls.worlds = {w["id"]: w for w in load(WORLDS)}
        cls.sizes = load(SIZES)

    # -- the contract's four acceptance points --------------------------------

    def test_every_world_in_content_has_an_entry(self):
        self.assertEqual(sorted(self.payload["worlds"]), sorted(self.worlds),
                         "the table must cover exactly the worlds content declares")
        self.assertEqual(self.payload["counts"]["worlds"], 26)

    def test_board_rect_stays_on_the_sheet(self):
        for world, entry in self.payload["worlds"].items():
            rect = entry["boardRect"]
            width, height = entry["imageWidth"], entry["imageHeight"]
            with self.subTest(world=world):
                self.assertEqual((width, height), (1280, 720))
                self.assertGreater(rect["w"], 0)
                self.assertGreater(rect["h"], 0)
                self.assertGreaterEqual(rect["x"], 0)
                self.assertGreaterEqual(rect["y"], 0)
                self.assertLessEqual(rect["x"] + rect["w"], width)
                self.assertLessEqual(rect["y"] + rect["h"], height)

    def test_cells_are_a_plausible_board_cell(self):
        for world, entry in self.payload["worlds"].items():
            cell_w = entry["boardRect"]["w"] / entry["cols"]
            cell_h = entry["boardRect"]["h"] / entry["rows"]
            with self.subTest(world=world):
                self.assertGreaterEqual(cell_w, lg.CELL_MIN)
                self.assertLessEqual(cell_w, lg.CELL_MAX)
                self.assertGreaterEqual(cell_h, lg.CELL_MIN)
                self.assertLessEqual(cell_h, lg.CELL_MAX)
                ratio = cell_w / cell_h
                if abs(ratio - 1) < lg.SQUARE_TOLERANCE:
                    continue
                # PvZ2 cells are square.  The only worlds allowed to break that are
                # ones whose artwork shows a *different* cell count, and they must
                # say so in the reason rather than quietly publishing oblong cells.
                art = lg.art_cell_count(entry)
                self.assertIsNotNone(art, f"{world}: oblong cells with no lattice reading")
                self.assertNotEqual(art, (entry["cols"], entry["rows"]),
                                    f"{world}: oblong cells while the art has our count")
                self.assertIn("not square", entry["reason"], f"{world}: reason is silent")

    def test_rows_and_cols_come_from_board_sizes(self):
        for world, entry in self.payload["worlds"].items():
            size = self.sizes[world]
            with self.subTest(world=world):
                self.assertEqual(entry["rows"], size["rows"])
                self.assertEqual(entry["cols"], size["cols"])
        # The two six-row worlds are still the only two.
        self.assertEqual(sorted(self.payload["counts"]["twoLaneWorlds"]), ["beach", "modern"])
        self.assertEqual(self.payload["worlds"]["beach"]["rows"], 6)
        self.assertEqual(self.payload["worlds"]["egypt"]["rows"], 5)

    # -- the two worlds that made the task exist ------------------------------

    def test_egypt_is_measured_and_differs_from_the_old_constant(self):
        entry = self.payload["worlds"]["egypt"]
        self.assertEqual(entry["confidence"], "measured")
        self.assertIn(entry["method"], ("plank-lines", "green-cells"))
        rect = entry["boardRect"]
        # The engine's constant board is (190,120,900,500); Egypt's frame is not
        # that, and the whole point of the table is that the difference survives.
        self.assertNotEqual((rect["x"], rect["y"], rect["w"], rect["h"]),
                            (190, 120, 900, 500))
        self.assertAlmostEqual(rect["x"], 188, delta=8)
        self.assertAlmostEqual(rect["y"], 124, delta=8)
        self.assertAlmostEqual(rect["w"], 884, delta=16)
        self.assertAlmostEqual(rect["h"], 496, delta=16)

    def test_pirate_has_an_entry_and_says_how_without_green(self):
        entry = self.payload["worlds"]["pirate"]
        self.assertEqual(entry["art"], "lawn/pirate.png")
        # The deck is wood: there is no lawn green to threshold, so the method has
        # to name the evidence it used instead of falling back to full-art.
        self.assertLess(entry["evidence"]["greenFraction"], lg.GREEN_MIN)
        self.assertEqual(entry["method"], "plank-lines")
        self.assertIn("no lawn green", entry["reason"])
        # And its own cell count is five columns against our nine.
        self.assertEqual(lg.art_cell_count(entry), (5, 5))
        self.assertIn("not square", entry["reason"])
        rect = entry["boardRect"]
        self.assertAlmostEqual(rect["x"], 190, delta=12)
        self.assertAlmostEqual(rect["y"], 95, delta=12)
        self.assertAlmostEqual(rect["w"], 470, delta=40)

    def test_cowboy_also_has_no_green_but_keeps_an_entry(self):
        entry = self.payload["worlds"]["cowboy"]
        self.assertLess(entry["evidence"]["greenFraction"], lg.GREEN_MIN)
        self.assertIn(entry["method"], ("plank-lines", "full-art"))
        self.assertTrue(entry["reason"])

    def test_a_world_that_could_not_be_measured_says_so(self):
        covers = [w for w, e in self.payload["worlds"].items() if e["confidence"] == "cover"]
        self.assertTrue(covers, "at least one world falls back, and it must be visible")
        for world in covers:
            entry = self.payload["worlds"][world]
            with self.subTest(world=world):
                self.assertEqual(entry["method"], "full-art")
                self.assertEqual(entry["boardRect"], lg.FALLBACK_RECT)
                self.assertIn("fallback", entry["reason"])
                self.assertTrue(entry["reason"].strip())

    # -- the table has to be reproducible --------------------------------------

    def test_generated_stamp_is_content_addressed(self):
        stamp = self.payload["generated"]
        self.assertRegex(stamp, r"^sha256:[0-9a-f]{16}$")
        self.assertEqual(stamp, lg.stamp(self.payload))

    def test_unreferenced_art_is_recorded_not_dropped(self):
        kinds = {u["kind"] for u in self.payload["unknowns"]}
        self.assertIn("art-unreferenced", kinds)
        arts = {u["art"] for u in self.payload["unknowns"] if u["kind"] == "art-unreferenced"}
        self.assertEqual(arts, {"lawn/fairy_night.png", "lawn/heian_night.png",
                                "lawn/memorytour_night.png", "lawn/plantagenet_night.png"})
        for unknown in self.payload["unknowns"]:
            with self.subTest(kind=unknown["kind"]):
                self.assertTrue(unknown["detail"].strip())
                self.assertTrue(unknown["probe"].strip())

    def test_three_overlays_exist_for_the_captains_review(self):
        for world in ("frontyard", "egypt", "pirate"):
            path = MEDIA / f"lawn-geometry-{world}.png"
            with self.subTest(world=world):
                self.assertTrue(path.is_file(), f"{path} is the evidence for {world}")
                self.assertGreater(path.stat().st_size, 200_000)

    def test_table_is_one_line_per_world_and_lf(self):
        data = PRODUCT.read_bytes()
        self.assertNotIn(b"\r", data)
        self.assertTrue(data.endswith(b"\n"))
        self.assertEqual(data.count(b"\n"), 1, "the table is compact JSON, one line")


class CompileGeometryTests(unittest.TestCase):
    def run_module(self, *args):
        return subprocess.run([sys.executable, str(MODULE), *args],
                              cwd=str(ROOT), capture_output=True, text=True)

    @classmethod
    def setUpClass(cls):
        root, path = lg.find_art_root(None)
        cls.art_root = path
        if path is None:
            raise unittest.SkipTest("battle art is not on this machine")

    def test_rebuild_matches_the_committed_bytes(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "lawn_geometry.json"
            done = self.run_module("--out", str(out))
            self.assertEqual(done.returncode, 0, done.stderr)
            self.assertEqual(out.read_bytes(), PRODUCT.read_bytes())

    def test_check_is_idempotent(self):
        first = self.run_module("--check")
        second = self.run_module("--check")
        self.assertEqual(first.returncode, 0, first.stdout + first.stderr)
        self.assertEqual(second.returncode, 0, second.stdout + second.stderr)
        self.assertEqual(first.stdout, second.stdout)
        self.assertIn("OK", first.stdout)

    def test_check_rejects_a_moved_rectangle(self):
        payload = load(PRODUCT)
        entry = payload["worlds"]["egypt"]
        entry["boardRect"] = dict(entry["boardRect"], x=entry["boardRect"]["x"] + 40)
        # Keep the stamp honest so the geometry rule is what has to catch this: a
        # table whose only fault is a rectangle that no longer matches the sheet.
        payload["generated"] = lg.stamp(payload)
        with tempfile.TemporaryDirectory() as tmp:
            bad = Path(tmp) / "lawn_geometry.json"
            bad.write_bytes(lg.render(payload))
            problems = lg.check(payload, bad, WORLDS, SIZES, None)
        self.assertTrue(any("egypt" in p for p in problems), problems)

    def test_check_rejects_a_full_art_entry_that_claims_measured(self):
        payload = load(PRODUCT)
        world = next(w for w, e in payload["worlds"].items() if e["method"] == "full-art")
        payload["worlds"][world]["confidence"] = "measured"
        with tempfile.TemporaryDirectory() as tmp:
            bad = Path(tmp) / "lawn_geometry.json"
            bad.write_bytes(lg.render(payload))
            problems = lg.check(payload, bad, WORLDS, SIZES, None)
        self.assertTrue(any("confidence" in p for p in problems), problems)

    def test_check_rejects_a_stale_stamp(self):
        payload = load(PRODUCT)
        payload["worlds"]["frontyard"]["boardRect"] = dict(lg.FALLBACK_RECT, w=880)
        with tempfile.TemporaryDirectory() as tmp:
            bad = Path(tmp) / "lawn_geometry.json"
            bad.write_bytes(lg.render(payload))
            problems = lg.check(payload, bad, WORLDS, SIZES, None)
        self.assertTrue(any("generated" in p for p in problems), problems)


if __name__ == "__main__":
    unittest.main()
