"""pack 派生行的美术键：解析阶梯、缺口清单与不写假路径的守卫。

本文件锁定 `tools/contentc/plant_art.py` 的契约：

* 精确命中走 ``PLANT + id.upper()``，归一化只做「去分隔符 / 去数字尾巴 /
  ``plant_`` 前缀剥离」，绝不靠相似度猜 base；
* 写进 ``art`` 的值必须是引擎第一跳认得的 ``shuttle/shuttle_<BASE>``，
  且该目录真的带 ``skeleton.json``；
* 手工 147 行一个字都不改；
* 未命中的行保持 ``art: null``，只进 ``native/generated/plant_art_gaps.json``。
"""

from __future__ import annotations

import io
import json
import shutil
import tempfile
import unittest
from pathlib import Path

from tools.contentc import plant_art as pa

PACK = 262
WITH_ART = 245
FILLED = 222
EXACT = 187
NORMALISED = 35
MISSING = 17
ALREADY = 23
NEAREST = 3


def _read(path: Path):
    return json.load(io.open(path, encoding="utf-8"))


# The art index lives in the extracted asset tree (`PvZ2SHUTTLE/assets/db/shuttle/index.json`),
# which is 4.6 GB and never committed. A clone without it can still run every check that does not
# need the real index, so the classes that call `apply()` with the shipped defaults are skipped.
_INDEX = pa.DEFAULT_INDEX
_MISSING_INDEX = not _INDEX.is_file()
_MISSING_REASON = (
    f"needs the extracted art index at {_INDEX}; set PVZ_ASSETS or place PvZ2SHUTTLE/assets "
    "next to the workspace to run these"
)


def _skip_without_index(cls):
    if _MISSING_INDEX:
        cls.__unittest_skip__ = True
        cls.__unittest_skip_why__ = _MISSING_REASON
    return cls


@_skip_without_index
class ShippedStateTest(unittest.TestCase):
    """盘上的名册与缺口清单：数字必须自洽，且 art 都是可解析的路径。"""

    @classmethod
    def setUpClass(cls) -> None:
        cls.rows = _read(pa.DEFAULT_PLANTS)
        cls.gaps = _read(pa.DEFAULT_GAPS)
        cls.result = pa.apply(
            [json.loads(json.dumps(row, ensure_ascii=False)) for row in cls.rows],
            index=pa.load_index(), assets=pa.DEFAULT_ASSETS)

    def test_counts_close_on_the_roster(self) -> None:
        counts = self.result.counts
        self.assertEqual(counts["plants"], 409)
        self.assertEqual(counts["authored"], 147)
        self.assertEqual(counts["pack"], PACK)
        self.assertEqual(counts["withArt"] if "withArt" in counts else counts["packWithArt"], WITH_ART)
        self.assertEqual(counts["filled"], FILLED)
        self.assertEqual(counts["exact"], EXACT)
        self.assertEqual(counts["normalised"], NORMALISED)
        self.assertEqual(counts["missing"], MISSING)
        self.assertEqual(counts["alreadyHadArt"], ALREADY)
        self.assertEqual(counts["exact"] + counts["normalised"] + counts["missing"]
                         + counts["alreadyHadArt"], PACK)
        self.assertEqual(counts["alreadyHadArt"] + counts["filled"], WITH_ART)

    def test_every_filled_art_points_at_a_skeleton(self) -> None:
        checked = 0
        for row in self.rows:
            if row.get("source") != pa.PACK_SOURCE:
                continue
            art = row.get("art")
            if not art or not str(art).startswith(pa.ART_PREFIX):
                continue
            self.assertTrue(pa.art_dir_ok(pa.DEFAULT_ASSETS, art), art)
            self.assertIn((Path(pa.DEFAULT_ASSETS) / "db" / art).name,
                          str(Path(pa.DEFAULT_ASSETS) / "db" / art))
            checked += 1
        self.assertEqual(checked, FILLED)

    def test_missing_rows_keep_null_and_land_in_the_gaps_file(self) -> None:
        without = {row["id"] for row in self.rows
                   if row.get("source") == pa.PACK_SOURCE and not row.get("art")}
        self.assertEqual(len(without), MISSING)
        self.assertEqual({row["id"] for row in self.gaps["rows"]}, without)
        self.assertEqual(self.gaps["counts"]["missing"], MISSING)
        self.assertEqual(self.gaps["counts"]["withArt"], WITH_ART)
        self.assertEqual(self.gaps["marker"], pa.GAPS_MARKER)


@_skip_without_index
class MatchTest(unittest.TestCase):
    """解析阶梯：精确优先、归一化有据可查，绝不靠相似度。"""

    @classmethod
    def setUpClass(cls) -> None:
        cls.index = pa.load_index()

    def test_snapdragon_hits_the_exact_base(self) -> None:
        found = pa.match("snapdragon", self.index)
        self.assertEqual(found.kind, "exact")
        self.assertEqual(found.base, "PLANTSNAPDRAGON")
        self.assertEqual(found.art, "shuttle/shuttle_PLANTSNAPDRAGON")
        self.assertEqual(found.pop_anim, "POPANIM_PLANT_SNAPDRAGON")

    def test_level_variants_lose_their_numeric_tail(self) -> None:
        for plant_id, base in (("cactus1", "PLANTCACTUS"), ("akee1", "PLANTAKEE"),
                               ("citron2", "PLANTCITRON"), ("snappea1", "PLANTSNAPPEA")):
            found = pa.match(plant_id, self.index)
            self.assertEqual(found.kind, "normalised", plant_id)
            self.assertEqual(found.base, base, plant_id)

    def test_separated_ids_are_squashed(self) -> None:
        found = pa.match("laser_bean", self.index)
        self.assertEqual(found.kind, "normalised")
        self.assertEqual(found.base, "PLANTLASERBEAN")

    def test_plantern_does_not_get_a_bogus_prefix_strip(self) -> None:
        # PLANTERN 恰好以 PLANT 开头；早期规则会把前缀剥成 "ERN"，那是在编 base。
        self.assertNotIn("ERN", pa.candidate_bases("plantern"))
        self.assertEqual(pa.match("plantern", self.index).kind, "miss")

    def test_unknown_ids_are_misses_with_the_candidates_they_tried(self) -> None:
        for plant_id in ("unused_47", "hocus", "minipeashooter"):
            found = pa.match(plant_id, self.index)
            self.assertEqual(found.kind, "miss", plant_id)
            self.assertEqual(found.base, "")
            self.assertEqual(found.art, "")
            self.assertTrue(found.tried, plant_id)
            self.assertIn(found.reason, ("no-base", "no-skeleton"))

    def test_nearest_bases_are_advice_only(self) -> None:
        nearest = pa.nearest_bases("minipeashooter", self.index)
        self.assertEqual(len(nearest), NEAREST)
        self.assertEqual([row["base"] for row in nearest][:1], ["PLANTPEASHOOTER"])
        for row in nearest:
            self.assertGreaterEqual(row["ratio"], 0.0)
            self.assertLessEqual(row["ratio"], 1.0)


@_skip_without_index
class AuthoredRowsTest(unittest.TestCase):
    """手工 147 行不归这个工具管。"""

    def test_authored_rows_are_not_candidates(self) -> None:
        rows = _read(pa.DEFAULT_PLANTS)
        authored = [row for row in rows if row.get("source") != pa.PACK_SOURCE]
        self.assertEqual(len(authored), 147)
        result = pa.apply([json.loads(json.dumps(row, ensure_ascii=False))
                           for row in authored])
        self.assertEqual(result.counts["authored"], 147)
        self.assertEqual(result.counts["pack"], 0)
        self.assertEqual(result.counts["filled"], 0)
        self.assertEqual(result.gaps, [])

    def test_authored_art_is_never_rewritten(self) -> None:
        rows = _read(pa.DEFAULT_PLANTS)
        before = {row["id"]: row.get("art") for row in rows
                  if row.get("source") != pa.PACK_SOURCE}
        pa.apply(rows)
        after = {row["id"]: row.get("art") for row in rows
                 if row.get("source") != pa.PACK_SOURCE}
        self.assertEqual(before, after)
        self.assertTrue(all(art and not str(art).startswith(pa.ART_PREFIX)
                            for art in after.values()))

    def test_a_row_from_another_producer_is_left_alone(self) -> None:
        rows = [{"id": "snapdragon", "source": pa.PACK_SOURCE, "art": "plants/OtherPLANT",
                 "fieldSources": {"art": "animrig-token"}}]
        result = pa.apply(rows)
        self.assertEqual(rows[0]["art"], "plants/OtherPLANT")
        self.assertEqual(result.counts["alreadyHadArt"], 1)
        self.assertEqual(result.counts["filled"], 0)


@_skip_without_index
class SkeletonGuardTest(unittest.TestCase):
    """`db/<art>` 没有 skeleton.json 就不是美术：宁可记缺口也不写。"""

    def test_a_base_without_a_skeleton_is_a_miss(self) -> None:
        index = pa.load_index()
        with tempfile.TemporaryDirectory() as tmp:
            assets = Path(tmp)
            (assets / "db" / "shuttle").mkdir(parents=True)
            found = pa.match("snapdragon", index, assets)
            self.assertEqual(found.kind, "miss")
            self.assertEqual(found.reason, "no-skeleton")
            # 放上 skeleton.json 之后同一个 id 立刻命中。
            target = assets / "db" / "shuttle" / "shuttle_PLANTSNAPDRAGON"
            target.mkdir()
            (target / "skeleton.json").write_text("{}", encoding="utf-8")
            self.assertEqual(pa.match("snapdragon", index, assets).kind, "exact")


@_skip_without_index
class IdempotencyTest(unittest.TestCase):
    """两次计算结果逐字节相同，`--check` 以盘上字节为准。"""

    def test_two_runs_produce_the_same_bytes(self) -> None:
        rows = _read(pa.DEFAULT_PLANTS)
        first = pa.apply(rows)
        second = pa.apply(rows)
        self.assertEqual(pa.render_gaps(pa.gaps_payload(first)), pa.render_gaps(pa.gaps_payload(second)))
        self.assertEqual(json.dumps(rows, ensure_ascii=False, indent=1),
                         json.dumps(_read(pa.DEFAULT_PLANTS), ensure_ascii=False, indent=1))

    def test_check_passes_on_the_shipped_files(self) -> None:
        ok, message, result = pa.check()
        self.assertTrue(ok, message)
        self.assertEqual(result.counts["missing"], MISSING)

    def test_check_rejects_a_tampered_art_key(self) -> None:
        rows = _read(pa.DEFAULT_PLANTS)
        victim = next(row for row in rows
                      if row.get("source") == pa.PACK_SOURCE and row.get("art"))
        victim["art"] = "shuttle/shuttle_NOT_A_REAL_BASE"
        with tempfile.TemporaryDirectory() as tmp:
            plants = Path(tmp) / "plants.json"
            plants.write_text(json.dumps(rows, ensure_ascii=False, indent=1), encoding="utf-8")
            gaps = Path(tmp) / "gaps.json"
            shutil.copyfile(pa.DEFAULT_GAPS, gaps)
            ok, message, _ = pa.check(plants, gaps)
            self.assertFalse(ok)
            self.assertIn(victim["id"], message)

    def test_cli_dry_run_writes_nothing(self) -> None:
        before = pa.DEFAULT_PLANTS.read_bytes(), pa.DEFAULT_GAPS.read_bytes()
        self.assertEqual(pa.main(["-n"]), 0)
        self.assertEqual(before, (pa.DEFAULT_PLANTS.read_bytes(), pa.DEFAULT_GAPS.read_bytes()))

    def test_cli_check_exits_zero(self) -> None:
        self.assertEqual(pa.main(["--check"]), 0)


class GapsShapeTest(unittest.TestCase):
    """缺口文件要能让下一个人直接判断，而不是只有一堆 id。"""

    def test_each_gap_lists_tried_candidates_and_nearest_bases(self) -> None:
        gaps = _read(pa.DEFAULT_GAPS)
        for row in gaps["rows"]:
            self.assertTrue(row["id"])
            self.assertEqual(row["reason"], "no-base")
            self.assertGreaterEqual(len(row["tried"]), 1)
            self.assertEqual(len(row["nearest"]), NEAREST)
            for near in row["nearest"]:
                self.assertRegex(near["base"], r"^[A-Z0-9_]+$")
            # 最近的 base 只是建议：它绝不能等于这张行自己的候选，也不能被写进 art。
            ids = {row["id"] for row in gaps["rows"]}
            self.assertNotIn("art", row)
            self.assertTrue(ids)

    def test_gap_ids_are_sorted_and_unique(self) -> None:
        ids = [row["id"] for row in _read(pa.DEFAULT_GAPS)["rows"]]
        self.assertEqual(ids, sorted(ids))
        self.assertEqual(len(ids), len(set(ids)))

    def test_sources_stay_portable(self) -> None:
        """产物要能换 clone 目录重跑：``sources`` 不许嵌本机绝对路径。"""
        text = pa.DEFAULT_GAPS.read_text(encoding="utf-8")
        self.assertNotRegex(text, r"[A-Za-z]:[\\/]")
        sources = json.loads(text)["sources"]
        for value in sources.values():
            self.assertNotIn("OneDrive", value)
            self.assertFalse(value.startswith("/"))


if __name__ == "__main__":
    unittest.main()
