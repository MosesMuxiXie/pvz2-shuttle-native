"""Guards for the authored wave-plan extraction (evidence, not runtime data).

The extraction may only name a manager the level declares, or - when the level
declares none - a single scanned candidate that is labelled as such. Actions are
resolved through the package graph so ambiguity stays visible, and shipped rows keep
their JSON type instead of being coerced.
"""
from __future__ import annotations

import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WAVES = ROOT / "content/native/waves.json"
sys.path.insert(0, str(ROOT / "tools/obb"))

import wave_layouts  # noqa: E402
from package_graph import PackageGraph  # noqa: E402


def document(objects, path):
    return {"objects": objects, "path": path}


def obj(objclass, objdata, aliases):
    return {"objclass": objclass, "objdata": objdata, "aliases": aliases}


def reference(scope, alias):
    return [scope, alias]


def level_document(modules, manager_alias="WaveManager", manager=None, extra=()):
    objects = [
        obj("LevelDefinition", {"Modules": modules}, ["Level"]),
        obj("WaveManagerProperties", manager if manager is not None else {"WaveCount": 1, "Waves": []},
            [manager_alias]),
    ]
    objects.extend(extra)
    return document(objects, "PACKAGES/LEVELS/ONE.RTON")


class GraphResolutionTest(unittest.TestCase):
    def test_declared_manager_is_used(self):
        graph = PackageGraph([level_document([reference("CurrentLevel", "WaveManager")])],
                             ["PACKAGES/LEVELS/ONE.RTON"])
        managers, edges = wave_layouts.declared_managers(graph, 0)
        self.assertEqual(len(managers), 1)
        self.assertEqual(edges[0]["status"], "resolved")

    def test_undeclared_manager_is_not_selected(self):
        graph = PackageGraph([level_document([])], ["PACKAGES/LEVELS/ONE.RTON"])
        managers, _ = wave_layouts.declared_managers(graph, 0)
        self.assertEqual(managers, [])
        plan = wave_layouts.wave_plan(graph, {"id": "one"}, 0, "PACKAGES/LEVELS/ONE.RTON", set())
        self.assertEqual(plan["status"], "planned_scanned")
        self.assertEqual(plan["manager"]["index"], 1)

    def test_two_managers_stay_ambiguous(self):
        second = obj("WaveManagerProperties", {"WaveCount": 2, "Waves": []}, ["WaveManager2"])
        graph = PackageGraph([level_document(
            [reference("CurrentLevel", "WaveManager"), reference("CurrentLevel", "WaveManager2")],
            extra=(second,))], ["PACKAGES/LEVELS/ONE.RTON"])
        plan = wave_layouts.wave_plan(graph, {"id": "one"}, 0, "PACKAGES/LEVELS/ONE.RTON", set())
        self.assertEqual(plan["status"], "ambiguous_manager")
        self.assertEqual(len(plan["candidates"]), 2)

    def test_shared_manager_is_reached_by_declaration(self):
        shared = document([obj("WaveManagerProperties", {"WaveCount": 3, "Waves": []}, ["SharedManager"])],
                          "PACKAGES/SHARED/SHARED.RTON")
        local = document([obj("LevelDefinition", {"Modules": [reference("SHARED", "SharedManager")]},
                              ["Level"])], "PACKAGES/LEVELS/TWO.RTON")
        graph = PackageGraph([local, shared], ["PACKAGES/LEVELS/TWO.RTON", "PACKAGES/SHARED/SHARED.RTON"])
        managers, edges = wave_layouts.declared_managers(graph, 0)
        self.assertEqual(edges[0]["status"], "resolved")
        self.assertEqual([manager["document"] for manager in managers], [1])

    def test_cycle_between_managers_terminates(self):
        manager = obj("WaveManagerProperties", {"WaveCount": 1, "Waves": []}, ["Loop"])
        manager["objdata"]["Next"] = reference("CurrentLevel", "Loop")
        graph = PackageGraph([level_document([reference("CurrentLevel", "Loop")], extra=(manager,))],
                             ["PACKAGES/LEVELS/ONE.RTON"])
        managers, _ = wave_layouts.declared_managers(graph, 0)
        self.assertEqual(len(managers), 1)

    def test_same_alias_twice_is_ambiguous(self):
        first = obj("WaveManagerProperties", {"WaveCount": 1, "Waves": []}, ["Same"])
        second = obj("WaveManagerProperties", {"WaveCount": 2, "Waves": []}, ["Same"])
        graph = PackageGraph([level_document([reference("CurrentLevel", "Same")], extra=(first, second))],
                             ["PACKAGES/LEVELS/ONE.RTON"])
        plan = wave_layouts.wave_plan(graph, {"id": "one"}, 0, "PACKAGES/LEVELS/ONE.RTON", set())
        self.assertEqual(plan["status"], "ambiguous_manager")

    def test_rows_keep_their_json_type(self):
        spawn = obj("SpawnZombiesJitteredWaveActionProps",
                    {"Zombies": [{"Type": reference("CurrentLevel", "Basic"), "Row": True},
                                 {"Type": reference("CurrentLevel", "Basic"), "Row": 1.5},
                                 {"Type": reference("CurrentLevel", "Basic"), "Row": "2"},
                                 {"Type": reference("CurrentLevel", "Basic"), "Row": None}]},
                    ["Spawn"])
        manager = {"WaveCount": 1, "Waves": [[reference("CurrentLevel", "Spawn")]]}
        graph = PackageGraph([level_document([reference("CurrentLevel", "WaveManager")], manager=manager,
                                            extra=(spawn,))], ["PACKAGES/LEVELS/ONE.RTON"])
        plan = wave_layouts.wave_plan(graph, {"id": "one"}, 0, "PACKAGES/LEVELS/ONE.RTON", set())
        zombies = plan["waves"][0]["entries"][0]["action"]["zombies"]
        self.assertEqual([zombie["row"] for zombie in zombies], [True, 1.5, "2", None])
        self.assertEqual([zombie["row_kind"] for zombie in zombies], ["boolean", "number", "string", "null"])


    def test_wave_pointer_follows_the_shipped_nesting(self):
        spawn = obj("SpawnZombiesJitteredWaveActionProps", {"Zombies": []}, ["Spawn"])
        manager = {"WaveCount": 1, "Waves": [[reference("CurrentLevel", "Spawn")]]}
        graph = PackageGraph([level_document([reference("CurrentLevel", "WaveManager")], manager=manager,
                                            extra=(spawn,))], ["PACKAGES/LEVELS/ONE.RTON"])
        plan = wave_layouts.wave_plan(graph, {"id": "one"}, 0, "PACKAGES/LEVELS/ONE.RTON", set())
        pointer = plan["waves"][0]["entries"][0]["pointer"]
        self.assertEqual(pointer, "/objects/1/objdata/Waves/0/0")
        node = graph.documents[0]["objects"][1]["objdata"]["Waves"][0][0]
        self.assertEqual(wave_layouts.as_reference(node), "RTID(Spawn@CurrentLevel)")

    def test_malformed_rows_keep_their_json_type(self):
        manager = {"WaveCount": 1, "Waves": [[0, True, None, ["a", "b", "c"]]]}
        graph = PackageGraph([level_document([reference("CurrentLevel", "WaveManager")], manager=manager)],
                             ["PACKAGES/LEVELS/ONE.RTON"])
        plan = wave_layouts.wave_plan(graph, {"id": "one"}, 0, "PACKAGES/LEVELS/ONE.RTON", set())
        entries = plan["waves"][0]["entries"]
        self.assertEqual([entry["status"] for entry in entries], ["malformed"] * 4)
        self.assertEqual([entry["value"] for entry in entries], [0, True, None, ["a", "b", "c"]])
        self.assertEqual([entry["value_kind"] for entry in entries],
                         ["number", "boolean", "null", "list"])

    def test_identity_mismatch_is_refused(self):
        class Entry:
            path = "PACKAGES/LEVELS/ONE.RTON"
            offset = 0
            size = 4

        record = {"id": "one", "document": 0, "offset": 0, "slot_sha256": "0" * 64,
                  "payload_length": 4, "payload_sha256": "0" * 64}
        blob = b"RTON" + b"\0" * 4092
        with self.assertRaises(SystemExit):
            wave_layouts.verify_identity(blob, [0], record, Entry())

    def test_manager_is_reached_through_a_link_chain(self):
        link = obj("LevelModule", {"Next": reference("CurrentLevel", "Manager")}, ["Link"])
        graph = PackageGraph([level_document([reference("CurrentLevel", "Link")],
                                             manager_alias="Manager", extra=(link,))],
                             ["PACKAGES/LEVELS/ONE.RTON"])
        managers, edges = wave_layouts.declared_managers(graph, 0)
        self.assertEqual([manager["objclass"] for manager in managers], ["WaveManagerProperties"])
        self.assertTrue(all(edge["status"] == "resolved" for edge in edges))

    def test_source_digest_mismatch_stops_generation(self):
        import hashlib
        import tempfile

        class Decoder:
            __file__ = __import__("pathlib").Path(wave_layouts.__file__)

        with tempfile.TemporaryDirectory() as folder:
            entries = __import__("pathlib").Path(folder) / "entrypoints.json"
            entries.write_text("{}", encoding="utf-8")
            import hashlib
            decoder_sha = hashlib.sha256(__import__("pathlib").Path(Decoder.__file__).read_bytes()).hexdigest()
            blob_sha = hashlib.sha256(b"blob").hexdigest()
            # No expectation at all: the generator refuses to run.
            wave_layouts.EXPECTED_BLOB_SHA256 = ""
            wave_layouts.EXPECTED_DECODER_SHA256 = ""
            with self.assertRaises(SystemExit):
                wave_layouts.verify_sources(b"blob", Decoder, entries)
            # Wrong blob expectation: refused.
            wave_layouts.EXPECTED_BLOB_SHA256 = "0" * 64
            wave_layouts.EXPECTED_DECODER_SHA256 = decoder_sha
            with self.assertRaises(SystemExit):
                wave_layouts.verify_sources(b"blob", Decoder, entries)
            # Pinned pair: accepted and reported.
            wave_layouts.EXPECTED_BLOB_SHA256 = blob_sha
            try:
                report = wave_layouts.verify_sources(b"blob", Decoder, entries)
            finally:
                wave_layouts.EXPECTED_BLOB_SHA256 = ""
                wave_layouts.EXPECTED_DECODER_SHA256 = ""
            self.assertEqual(report["blob_sha256"], blob_sha)


class WavePlanTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data = json.loads(WAVES.read_text(encoding="utf-8"))
        cls.summary = cls.data["summary"]
        cls.levels = {record["id"]: record for record in cls.data["levels"]}

    def test_every_level_is_reported(self):
        self.assertEqual(self.data["schema"], 3)
        self.assertEqual(self.summary["levels"], 1809)
        self.assertEqual(len(self.levels), 1809)
        statuses = self.summary["manager_status"]
        self.assertEqual(sum(statuses.values()), 1809)

    def test_identity_is_recomputed_from_the_stream(self):
        self.assertEqual(self.summary["identity_verified"], 1809)
        for plan in self.data["levels"]:
            identity = plan["identity"]
            self.assertEqual(identity["document"], plan["document"], plan["id"])
            self.assertEqual(len(identity["slot_sha256"]), 64, plan["id"])
            self.assertEqual(len(identity["payload_sha256"]), 64, plan["id"])
            self.assertLessEqual(identity["payload_length"], identity["slot_length"], plan["id"])

    def test_wave_pointers_name_the_shipped_path(self):
        pointers = 0
        for plan in self.data["levels"]:
            for wave in plan.get("waves") or []:
                for entry in wave.get("entries") or []:
                    pointers += 1
                    self.assertNotIn("Entries", entry["pointer"], plan["id"])
                    self.assertTrue(entry["pointer"].startswith("/objects/"), plan["id"])
        self.assertGreater(pointers, 0)

    def test_manager_status_is_explicit(self):
        statuses = self.summary["manager_status"]
        self.assertEqual(statuses.get("planned"), 1709)
        self.assertEqual(statuses.get("planned_scanned"), 4)
        self.assertEqual(statuses.get("no_wave_manager"), 96)
        self.assertEqual(len(self.summary["entrypoints_sha256"]), 64)
        self.assertNotIn("undeclared_manager", statuses)

    def test_action_resolution_is_measured(self):
        # Ambiguity is a property of the package graph, so it must be counted rather
        # than silently collapsed into the first candidate.
        resolutions = self.summary["resolutions"]
        self.assertEqual(resolutions.get("resolved", 0) + resolutions.get("ambiguous", 0) +
                         resolutions.get("missing", 0), 29765 + 40 + 12)
        self.assertEqual(self.summary.get("unhandled_actions"), 8229)

    def test_zombie_identities_stay_unresolved(self):
        self.assertEqual(self.summary["zombie_types"], 781)
        self.assertEqual(self.summary["zombie_types_known"], 19)
        self.assertEqual(len(self.summary["blob_sha256"]), 64)
        self.assertEqual(len(self.summary["decoder_sha256"]), 64)

    def test_frontyard_one_keeps_authored_waves(self):
        plan = self.levels["frontyard_1"]
        # The manager is now reached through the level's own declaration chain.
        self.assertEqual(plan["status"], "planned")
        self.assertIn("manager", plan)
        self.assertEqual(plan["wave_count"], 6)
        self.assertEqual(plan["flag_wave_interval"], 6)
        self.assertEqual(plan["wave_refs"], 10)
        first = plan["waves"][0]["entries"][0]["action"]
        self.assertEqual(first["objclass"], "SpawnZombiesJitteredWaveActionProps")
        self.assertEqual([zombie["type"] for zombie in first["zombies"]],
                         ["RTID(tutorial@ZombieTypes)", "RTID(tutorial@ZombieTypes)"])
        flag_wave = plan["waves"][4]["entries"][0]["action"]
        self.assertEqual(flag_wave["additionalplantfood"], 1)
        self.assertEqual(flag_wave["additionalplantfood_kind"], "number")
        # Shipped rows are strings; they are kept as shipped, not coerced to ints.
        rows = [(zombie["row"], zombie["row_kind"]) for zombie in flag_wave["zombies"]]
        self.assertIn(("5", "string"), rows)

    def test_every_plan_explains_its_manager(self):
        for plan in self.data["levels"]:
            self.assertIn(plan["status"], {"planned", "planned_scanned", "no_wave_manager", "ambiguous_manager"},
                          plan["id"])
            if plan["status"] in {"planned", "planned_scanned"}:
                self.assertIn("manager", plan, plan["id"])


class PointerDereferenceTest(unittest.TestCase):
    """A pointer is only evidence if it resolves to the reference it claims."""

    @classmethod
    def setUpClass(cls):
        import sys as _sys

        evidence = ROOT / "docs/evidence/obb"
        _sys.path.insert(0, str(evidence))
        import rton_decode

        blob = (evidence / "composite-shell.bin").read_bytes()
        cls.documents = [rton_decode.to_plain(rton_decode.decode_document(raw)["doc"])
                         for _, raw in rton_decode.find_documents(blob)]
        cls.data = json.loads(WAVES.read_text(encoding="utf-8"))

    @staticmethod
    def dereference(document, pointer):
        parts = pointer.strip("/").split("/")
        node = document["objects"][int(parts[1])]
        for part in parts[2:]:
            node = node[int(part)] if part.lstrip("-").isdigit() else node[part]
        return node

    def test_recorded_pointers_resolve_to_their_reference(self):
        checked = 0
        for plan in self.data["levels"]:
            if checked >= 200:
                break
            document = self.documents[plan["document"]]
            for wave in plan.get("waves") or []:
                for entry in wave.get("entries") or []:
                    if not entry.get("reference"):
                        continue
                    node = self.dereference(document, entry["pointer"])
                    self.assertEqual(wave_layouts.as_reference(node), entry["reference"], plan["id"])
                    checked += 1
        self.assertGreaterEqual(checked, 200)


if __name__ == "__main__":
    unittest.main()
