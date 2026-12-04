"""Tests for tools/contentc/level_playability.py — the A6 per-level ledger.

Two groups:

* `ShippedLedgerTests` only reads `native/generated/level_playability.json` plus the three
  generated sheets it derives from, so it runs on a box with no OBB: the shipped ledger must
  be complete, self-consistent, and agree with the engine's own `kCovered` list.
* `CompileLedgerTests` rebuilds from the same inputs: the shipped bytes must equal a fresh
  render, `--check` must be idempotent, and a stale or missing file must be rejected.

Every number here was measured against the 460.9 content tree (see
docs/reviews/2026-11-26-level-playability.md). A change means the data or the口径 moved, not
just the formatting.
"""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
from collections import Counter
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))

from contentc import level_playability  # noqa: E402

SHIPPED = level_playability.DEFAULT_OUT

# Measured on the 460.9 tree; see the review doc's §2 table.
EXPECTED_MECHANICS = {
    "boardGrid": 49,
    "boss": 71,
    "conveyor": 350,
    "events.frost": 64,
    "events.strength": 60,
    "events.tide": 60,
    "initialGridItems": 466,
    "initialPlants": 249,
    "minecarts": 190,
    "mutators": 13,
    "mutators.maxSun": 8,
    "night": 187,
    "protectThePlant": 286,
    "rail": 192,
    "suppressFlagZombie": 215,
    "vasebreaker": 47,
}

EXPECTED_SPAWNERS = {
    "spawners.beach": 82,
    "spawners.dino": 93,
    "spawners.fish": 26,
    "spawners.gravestone": 353,
    "spawners.grid": 237,
    "spawners.ground": 100,
    "spawners.jittered": 1615,
    "spawners.portal": 130,
    "spawners.spider": 118,
    "spawners.storm": 119,
}

EXPECTED_BLOCKERS = {
    "mutators": 1,
}


def load() -> dict:
    with SHIPPED.open(encoding="utf-8") as handle:
        return json.load(handle)


def expected_blockers(row: dict) -> list[str]:
    out = [m["kind"] for m in row["mechanics"] if not m["wired"]]
    out += ["minigame:" + m["kind"] for m in row["minigames"] if not m["playable"]]
    return out


class ShippedLedgerTests(unittest.TestCase):
    def setUp(self) -> None:
        self.table = load()
        self.levels = self.table["levels"]
        self.counts = self.table["counts"]

    def test_top_level_shape(self) -> None:
        for key in ("format", "generated", "criterion", "sources", "engineKcovered",
                    "mechanisms", "minigameEngine", "counts", "singleBlockerLevels", "levels"):
            self.assertIn(key, self.table)
        self.assertEqual(self.table["format"], "pvz2-shuttle/level-playability@1")
        self.assertEqual(self.table["generated"], "2026-12-01")
        self.assertIn("data-only", self.table["criterion"])
        self.assertEqual(len(self.levels), 1809)

    def test_counts_reconcile_to_the_row_set(self) -> None:
        counts = self.counts
        self.assertEqual(counts["levels"], 1809)
        self.assertEqual(counts["playable"], 1808)
        # blockedDataOnly / blockedMinigame are inclusive; blockedBoth is their overlap.
        self.assertEqual(counts["blockedDataOnly"], 1)
        self.assertEqual(counts["blockedMinigame"], 0)
        self.assertEqual(counts["blockedBoth"], 0)
        self.assertEqual(counts["blockedDataOnly"] + counts["blockedMinigame"]
                         - counts["blockedBoth"], counts["levelsWithAnyBlocker"])
        self.assertEqual(counts["playable"] + counts["levelsWithAnyBlocker"], counts["levels"])
        playable = sum(1 for row in self.levels.values() if row["playable"])
        self.assertEqual(playable, counts["playable"])
        self.assertEqual(counts["levelsWithAnyBlocker"], 1)
        self.assertEqual(counts["blockerKindTotal"], sum(counts["blockersByKind"].values()))
        blocks = sum(len(row["blockers"]) for row in self.levels.values())
        self.assertEqual(blocks, counts["blockerKindTotal"])

    def test_every_row_follows_the_criterion(self) -> None:
        for level, row in self.levels.items():
            with self.subTest(level=level):
                self.assertEqual(row["level"], level)
                self.assertEqual(row["world"], level.rsplit("_", 1)[0])
                self.assertEqual(row["wiredCount"],
                                 sum(1 for m in row["mechanics"] if m["wired"]))
                self.assertEqual(row["dataOnlyCount"],
                                 sum(1 for m in row["mechanics"] if not m["wired"]))
                self.assertEqual(row["blockers"], expected_blockers(row))
                self.assertEqual(row["playable"], not row["blockers"])
                for mech in row["mechanics"]:
                    self.assertTrue(mech["source"], msg=f"{level}: {mech['kind']} has no citation")

    def test_mechanics_are_in_registry_order(self) -> None:
        order = level_playability.MECH_ORDER
        for level, row in self.levels.items():
            kinds = [m["kind"] for m in row["mechanics"]]
            with self.subTest(level=level):
                self.assertEqual(kinds, [k for k in order if k in set(kinds)])

    def test_mechanics_by_kind_matches_the_measured_table(self) -> None:
        measured = {kind: row["levels"] for kind, row in self.counts["mechanicsByKind"].items()}
        spawners = {kind: n for kind, n in measured.items() if kind.startswith("spawners.")}
        others = {kind: n for kind, n in measured.items() if not kind.startswith("spawners.")}
        self.assertEqual(others, EXPECTED_MECHANICS)
        self.assertEqual(spawners, EXPECTED_SPAWNERS)
        # The per-row list has to agree with the aggregate.
        actual = Counter(m["kind"] for row in self.levels.values() for m in row["mechanics"])
        self.assertEqual(dict(sorted(actual.items())),
                         {k: v["levels"] for k, v in self.counts["mechanicsByKind"].items()})

    def test_conveyor_levels_are_wired(self) -> None:
        conveyor = [row for row in self.levels.values()
                    if any(m["kind"] == "conveyor" for m in row["mechanics"])]
        self.assertEqual(len(conveyor), 350)
        for row in conveyor:
            with self.subTest(level=row["level"]):
                entry = next(m for m in row["mechanics"] if m["kind"] == "conveyor")
                self.assertTrue(entry["wired"])
                self.assertIn("world.cpp:825", entry["source"])
                self.assertNotIn("conveyor", row["blockers"])
        self.assertTrue(self.counts["mechanicsByKind"]["conveyor"]["wired"])

    def test_column_and_invisighoul_use_local_rules(self) -> None:
        supported = Counter()
        for row in self.levels.values():
            for mini in row["minigames"]:
                if mini["kind"] in ("column", "invisighoul"):
                    self.assertTrue(mini["playable"] and mini["engineImplemented"], msg=row["level"])
                    supported[mini["kind"]] += 1
        self.assertEqual(supported, {"column": 8, "invisighoul": 8})

    def test_blockers_match_mechanics_and_minigame_overlap(self) -> None:
        both = [row["level"] for row in self.levels.values()
                if any(not b.startswith("minigame:") for b in row["blockers"])
                and any(b.startswith("minigame:") for b in row["blockers"])]
        self.assertEqual(len(both), self.counts["blockedBoth"])

    def test_blockers_by_kind_matches_the_measured_histogram(self) -> None:
        self.assertEqual(self.counts["blockersByKind"], EXPECTED_BLOCKERS)
        recomputed = Counter(b for row in self.levels.values() for b in row["blockers"])
        self.assertEqual(dict(sorted(recomputed.items())), EXPECTED_BLOCKERS)

    def test_night_has_an_active_sky_rule(self) -> None:
        night = [row for row in self.levels.values()
                 if any(m["kind"] == "night" for m in row["mechanics"])]
        self.assertEqual(len(night), 187)
        for row in night:
            entry = next(m for m in row["mechanics"] if m["kind"] == "night")
            self.assertTrue(entry["wired"])
            self.assertIn("World::nightMode", entry["source"])
            self.assertNotIn("night", row["blockers"])

    def test_validation_distinguishes_derived_metrics_and_partial_mutators(self) -> None:
        strength = [m for row in self.levels.values() for m in row["mechanics"] if m["kind"] == "events.strength"]
        self.assertEqual(len(strength), 60)
        self.assertTrue(all(m["wired"] and m["classification"] == "derived" for m in strength))
        mutators = [m for row in self.levels.values() for m in row["mechanics"] if m["kind"] == "mutators"]
        self.assertEqual(len(mutators), 13)
        self.assertEqual(sum(bool(m["remaining"]) for m in mutators), 1)
        self.assertEqual(self.levels["mausoleum_40"]["blockers"], ["mutators"])
        self.assertTrue(all(m["wired"] == (not m["remaining"]) for m in mutators))

    def test_package_join_and_route_exceptions(self) -> None:
        audit = self.table["routeAudit"]
        self.assertEqual(audit["packagesChecked"], 1809)
        self.assertEqual(audit["packageConflicts"], [])
        self.assertEqual(len({row["package"] for row in self.levels.values()}), 1809)
        self.assertEqual(len(audit["standaloneOverlaps"]), 12)
        for overlap in audit["standaloneOverlaps"]:
            self.assertEqual(overlap["composedTags"], overlap["otherTags"], overlap["level"])
            self.assertEqual(overlap["uncomposedTags"], [], overlap["level"])
        self.assertEqual(audit["railFlagOnly"], ["cowboy_41", "cowboy_42", "kongfu_44"])
        self.assertEqual(len(audit["railTagOnly"]), 7)
        self.assertEqual([entry["level"] for entry in audit["railTagOnly"] if entry["trackOnly"]],
                         ["egypt_46", "frontyard_98"])

    def test_registry_agrees_with_the_engine_kcovered_list(self) -> None:
        covered = self.table["engineKcovered"]
        self.assertEqual(len(covered), 18)
        for kind in covered:
            spec = level_playability.MECH_BY_ID[kind]
            self.assertTrue(spec["wired"], msg=kind)
        spider = level_playability.MECH_BY_ID["spawners.spider"]
        self.assertTrue(spider["wired"])
        self.assertIn("mechanics.cpp:288", spider["source"])
        self.assertEqual(self.counts["wiredKinds"], 25)
        self.assertEqual(self.counts["dataOnlyKinds"], 1)
        self.assertEqual(self.counts["mechanicKinds"], 26)

    def test_boss_rail_vasebreaker_and_flag_suppression_are_wired(self) -> None:
        for kind, levels in (("boss", 71), ("rail", 192), ("vasebreaker", 47),
                             ("suppressFlagZombie", 215), ("minecarts", 190)):
            with self.subTest(kind=kind):
                rows = [row for row in self.levels.values()
                        if any(m["kind"] == kind for m in row["mechanics"])]
                self.assertEqual(len(rows), levels)
                self.assertTrue(self.counts["mechanicsByKind"][kind]["wired"])
                for row in rows:
                    self.assertNotIn(kind, row["blockers"])

    def test_vasebreaker_level_without_a_preset_is_noted(self) -> None:
        row = self.levels["frontyard_166"]
        self.assertIn("vasebreaker", [m["kind"] for m in row["mechanics"]])
        self.assertEqual(row["notes"], ["vasebreaker-flag-without-preset"])
        self.assertEqual(self.counts["notesByKind"], {"vasebreaker-flag-without-preset": 1})
        noted = [r["level"] for r in self.levels.values() if r["notes"]]
        self.assertEqual(noted, ["frontyard_166"])

    def test_minigame_rows_say_whether_the_engine_implements_the_mode(self) -> None:
        implemented = set(self.table["minigameEngine"])
        self.assertEqual(implemented, set(self.counts["minigamesByKind"]))
        self.assertEqual(len(implemented), 20)
        for level, row in self.levels.items():
            for mini in row["minigames"]:
                with self.subTest(level=level, kind=mini["kind"]):
                    self.assertEqual(mini["engineImplemented"], mini["kind"] in implemented)
                    self.assertTrue(mini["source"])
                    self.assertEqual(mini["kind"] in row["minigameEngineGaps"],
                                     not mini["engineImplemented"])
        gap_kinds = self.counts["minigameEngineGapsByKind"]
        self.assertEqual(gap_kinds, {})
        self.assertEqual(self.counts["levelsWithEngineGap"], 0)

    def test_playable_in_engine_is_stricter_than_playable(self) -> None:
        self.assertEqual(self.counts["playableInEngine"], 1808)
        for level, row in self.levels.items():
            with self.subTest(level=level):
                if row["playableInEngine"]:
                    self.assertTrue(row["playable"])
                    self.assertEqual(row["minigameEngineGaps"], [])
                self.assertEqual(row["playableInEngine"],
                                 row["playable"] and not row["minigameEngineGaps"])

    def test_single_blocker_list_is_capped_sorted_and_consistent(self) -> None:
        rows = self.table["singleBlockerLevels"]
        self.assertEqual(len(rows), 1)
        self.assertEqual(self.counts["levelsWithSingleBlocker"], 1)
        keys = [(row["blocker"], row["level"]) for row in rows]
        self.assertEqual(keys, sorted(keys))
        for row in rows:
            with self.subTest(level=row["level"]):
                self.assertEqual(self.levels[row["level"]]["blockers"], [row["blocker"]])
        singles = [r for r in self.levels.values() if len(r["blockers"]) == 1]
        self.assertEqual(len(singles), 1)

    def test_render_is_compact_sorted_and_lf_only(self) -> None:
        blob = level_playability.render(self.table)
        self.assertNotIn(b"\r\n", blob)
        self.assertTrue(blob.endswith(b"}\n"))
        self.assertFalse(blob.endswith(b"\n\n"))
        self.assertNotIn(b'", "', blob)  # compact separators, not the pretty printer
        first = json.loads(blob)
        self.assertEqual(first["counts"], self.counts)


class CompileLedgerTests(unittest.TestCase):
    def setUp(self) -> None:
        self.table = level_playability.build(
            level_playability.DEFAULT_MECH,
            level_playability.DEFAULT_MINI,
            level_playability.DEFAULT_RULES,
            level_playability.DEFAULT_VASE,
            level_playability.DEFAULT_LEVELS,
        )

    def test_shipped_bytes_equal_a_fresh_build(self) -> None:
        self.assertEqual(level_playability.render(self.table), SHIPPED.read_bytes())

    def test_check_is_idempotent(self) -> None:
        self.assertEqual(level_playability.check(self.table, SHIPPED), [])

    def test_two_builds_are_byte_identical(self) -> None:
        again = level_playability.build(
            level_playability.DEFAULT_MECH,
            level_playability.DEFAULT_MINI,
            level_playability.DEFAULT_RULES,
            level_playability.DEFAULT_VASE,
            level_playability.DEFAULT_LEVELS,
        )
        self.assertEqual(level_playability.render(again), level_playability.render(self.table))

    def test_stale_file_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            stale = Path(tmp) / "level_playability.json"
            stale.write_bytes(level_playability.render(self.table).replace(
                b'"playable":true', b'"playable":false', 1))
            problems = level_playability.check(self.table, stale)
            self.assertTrue(any("stale" in p for p in problems), msg=problems)

    def test_missing_file_is_reported(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            missing = Path(tmp) / "nope.json"
            problems = level_playability.check(self.table, missing)
            self.assertTrue(any("does not exist" in p for p in problems), msg=problems)

    def test_crlf_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            crlf = Path(tmp) / "level_playability.json"
            crlf.write_bytes(level_playability.render(self.table).replace(b"\n", b"\r\n"))
            problems = level_playability.check(self.table, crlf)
            self.assertTrue(any("CRLF" in p for p in problems), msg=problems)


if __name__ == "__main__":
    unittest.main()
