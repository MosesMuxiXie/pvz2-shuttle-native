"""The generated sun cadence must stay traceable to the shipped modules.

Schema 2 keeps a *runtime* table (what the client needs) and a separate source
ledger (why each row got its status). These tests pin both, and they pin the
status rules themselves: a chain the graph cannot follow is not a level whose
archive says "no dropper".
"""

from __future__ import annotations

import hashlib
import json
from pathlib import Path
import unittest

import package_graph
import sun_droppers

ROOT = Path(__file__).resolve().parents[2]
TABLE = ROOT / "content/native/sun_droppers.json"
LEDGER = ROOT / "docs/evidence/sun-dropper-sources.json"
EXPORT = ROOT / "content/native/frontyard_1.json"

FIELDS = ["initial_delay", "countdown_base", "countdown_range", "increase_per_sun", "countdown_max"]


def level_document(modules):
    return {"objects": [{"objclass": "LevelDefinition", "objdata": {"Modules": list(modules)},
                         "aliases": ["Level"]}]}


def level_with(modules, *objects):
    """A level document plus whatever it reaches inside the same slot."""
    level = level_document(modules)
    level["objects"].extend(objects)
    return level


def wrapper_object(inner):
    return {"objclass": "ModuleWrapper", "objdata": {"Inner": [inner]}, "aliases": ["Wrapper"]}


def dropper_object(alias, **fields):
    data = {"InitialSunDropDelay": 2, "SunCountdownBase": 6, "SunCountdownRange": 3,
            "SunCountdownIncreasePerSun": 0.1, "SunCountdownMax": 12}
    data.update(fields)
    return {"objclass": "SunDropperProperties", "objdata": data, "aliases": [alias]}


def graph_of(*documents, paths=None):
    paths = paths or [f"PACKAGES/DOCUMENT-{index}.RTON" for index in range(len(documents))]
    return package_graph.PackageGraph(list(documents), list(paths))


class StatusRules(unittest.TestCase):
    """The four statuses are decided by the chain, not by a missing dropper count."""

    def status(self, graph):
        droppers, _producers, edges = sun_droppers.resolve(graph, 0)
        declared = sun_droppers.declared_classes(graph.documents)
        return sun_droppers.status_of(droppers, edges, declared=declared, graph=graph)

    def test_a_local_dropper_resolves(self):
        level = level_with(["RTID(Dropper@CurrentLevel)"], dropper_object("Dropper"))
        graph = graph_of(level, paths=["PACKAGES/LEVEL.RTON"])
        self.assertEqual(self.status(graph)[0], "resolved")

    def test_a_shared_dropper_resolves(self):
        level = level_with(["RTID(DefaultSunDropper@LevelModules)"])
        shared = {"objects": [dropper_object("DefaultSunDropper")]}
        graph = graph_of(level, shared, paths=["PACKAGES/LEVELS/LEVEL1.RTON", "PACKAGES/LEVELMODULES.RTON"])
        status, _evidence = self.status(graph)
        self.assertEqual(status, "resolved")

    def test_an_absent_alias_is_unresolved_not_undropped(self):
        level = level_with(["RTID(Absent@LevelModules)"])
        shared = {"objects": [dropper_object("DefaultSunDropper")]}
        graph = graph_of(level, shared, paths=["PACKAGES/LEVELS/LEVEL1.RTON", "PACKAGES/LEVELMODULES.RTON"])
        self.assertEqual(self.status(graph)[0], "unresolved")

    def test_an_unknown_namespace_is_unresolved(self):
        graph = graph_of(level_document(["RTID(Absent@NoSuchNamespace)"]), paths=["PACKAGES/LEVEL.RTON"])
        self.assertEqual(self.status(graph)[0], "unresolved")

    def test_a_malformed_reference_is_unresolved(self):
        graph = graph_of(level_document(["RTID(Broken"]), paths=["PACKAGES/LEVEL.RTON"])
        self.assertEqual(self.status(graph)[0], "unresolved")

    def test_two_candidates_are_ambiguous(self):
        level = level_with(["RTID(DefaultSunDropper@LevelModules)"])
        shared = {"objects": [dropper_object("DefaultSunDropper"), dropper_object("DefaultSunDropper")]}
        graph = graph_of(level, shared, paths=["PACKAGES/LEVELS/LEVEL1.RTON", "PACKAGES/LEVELMODULES.RTON"])
        self.assertEqual(self.status(graph)[0], "ambiguous")

    def test_a_walked_chain_without_a_dropper_is_undropped(self):
        level = level_with(["RTID(Mowers@LevelModules)"])
        shared = {"objects": [{"objclass": "LawnMowerProperties", "objdata": {}, "aliases": ["Mowers"]}]}
        graph = graph_of(level, shared, paths=["PACKAGES/LEVELS/LEVEL1.RTON", "PACKAGES/LEVELMODULES.RTON"])
        self.assertEqual(self.status(graph)[0], "no_dropper_declared")

    def test_a_candidate_beside_an_open_sun_alias_is_ambiguous(self):
        # One dropper was reached, but a second alias of the same class can still
        # select another one: the choice is not settled by arriving first.
        level = level_with(["RTID(Dropper@CurrentLevel)", "RTID(Other@CurrentLevel)"],
                           dropper_object("Dropper"),
                           dropper_object("Other"), dropper_object("Other"))
        graph = graph_of(level, paths=["PACKAGES/LEVEL.RTON"])
        status, evidence = self.status(graph)
        self.assertEqual(status, "ambiguous")
        self.assertTrue(evidence, "an open sun alias must keep its evidence")

    def test_a_candidate_beside_an_unreadable_sun_alias_is_ambiguous(self):
        level = level_with(["RTID(Dropper@CurrentLevel)", "RTID(Dropper@NoSuchNamespace)"],
                           dropper_object("Dropper"))
        graph = graph_of(level, paths=["PACKAGES/LEVEL.RTON"])
        self.assertEqual(self.status(graph)[0], "ambiguous")

    def test_an_undeclared_alias_is_not_excluded(self):
        # `Ghost` appears nowhere in the archive, so its target type is unknown rather
        # than absent: a candidate beside it is not the settled answer (W12-03).
        level = level_with(["RTID(Dropper@CurrentLevel)", "RTID(Ghost@NoSuchNamespace)"],
                           dropper_object("Dropper"))
        graph = graph_of(level, paths=["PACKAGES/LEVEL.RTON"])
        status, evidence = self.status(graph)
        self.assertEqual(status, "ambiguous")
        self.assertTrue(evidence, "an undeclared alias must keep its evidence")

    def test_a_declared_non_sun_alias_is_excluded(self):
        # The same blocked reference is excludable once the archive declares `Ghost` as
        # a mower: the exclusion comes from the type, not from the spelling.
        level = level_with(["RTID(Dropper@CurrentLevel)", "RTID(Ghost@NoSuchNamespace)"],
                           dropper_object("Dropper"))
        shared = {"objects": [{"objclass": "LawnMowerProperties", "objdata": {},
                               "aliases": ["Ghost"]}]}
        graph = graph_of(level, shared,
                         paths=["PACKAGES/LEVELS/LEVEL1.RTON", "PACKAGES/LEVELMODULES.RTON"])
        self.assertEqual(self.status(graph)[0], "resolved")

    def test_status_refuses_to_guess_without_the_declared_table(self):
        graph = graph_of(level_with(["RTID(Dropper@CurrentLevel)"], dropper_object("Dropper")),
                         paths=["PACKAGES/LEVEL.RTON"])
        droppers, _producers, edges = sun_droppers.resolve(graph, 0)
        with self.assertRaises(TypeError):
            sun_droppers.status_of(droppers, edges)  # type: ignore[call-arg]

    def test_a_foreign_dropper_alias_keeps_the_level_open(self):
        # `FastSunDropper` names a dropper in the shipped tables. A reference this level
        # could not follow therefore says "unknown", not "no dropper here": nothing
        # excluded it, so the candidate is not the settled answer (W12-03).
        level = level_with(["RTID(Dropper@CurrentLevel)", "RTID(FastSunDropper@NoSuchNamespace)"],
                           dropper_object("Dropper"))
        graph = graph_of(level, paths=["PACKAGES/LEVEL.RTON"])
        droppers, _producers, edges = sun_droppers.resolve(graph, 0)
        # The earlier state: with no type table the open alias was invisible and the
        # level read as resolved. The declared table is now required, so the same input
        # can only be asked about with the evidence present.
        declared = sun_droppers.declared_classes(graph.documents)
        self.assertNotIn("FastSunDropper", declared)
        status, evidence = sun_droppers.status_of(droppers, edges, declared=declared,
                                                   graph=graph)
        self.assertEqual(status, "ambiguous")
        self.assertTrue(evidence, "an unknown sun alias must keep its evidence")
        declared["FastSunDropper"] = frozenset({"LawnMowerProperties"})
        self.assertEqual(sun_droppers.status_of(droppers, edges, declared=declared,
                                                graph=graph)[0], "resolved")

    def test_a_wrapper_that_carries_a_sun_is_not_excluded(self):
        # Two same-name wrappers hold one dropper each. Their direct class is not a sun
        # class, but the references inside them are: a candidate beside them is not the
        # settled answer (W12-03, round-15 counter-example).
        level = level_with(["RTID(Dropper@CurrentLevel)", "RTID(Wrapper@LevelModules)"],
                           dropper_object("Dropper"))
        shared = {"objects": [wrapper_object("RTID(HiddenA@LevelModules)"),
                              wrapper_object("RTID(HiddenB@LevelModules)"),
                              dropper_object("HiddenA"), dropper_object("HiddenB")]}
        graph = graph_of(level, shared,
                         paths=["PACKAGES/LEVELS/LEVEL1.RTON", "PACKAGES/LEVELMODULES.RTON"])
        status, evidence = self.status(graph)
        self.assertEqual(status, "ambiguous")
        self.assertEqual([edge["alias"] for edge in evidence], ["Wrapper"])

    def test_a_wrapper_whose_contents_cannot_carry_a_sun_is_excluded(self):
        # The same shape, but the wrapper reaches a mower: nothing inside it can select a
        # second dropper, so the single candidate is the answer.
        level = level_with(["RTID(Dropper@CurrentLevel)", "RTID(Wrapper@LevelModules)"],
                           dropper_object("Dropper"))
        shared = {"objects": [{"objclass": "ModuleWrapper",
                               "objdata": {"Inner": ["RTID(Mower@LevelModules)"]},
                               "aliases": ["Wrapper"]},
                              {"objclass": "LawnMowerProperties", "objdata": {},
                               "aliases": ["Mower"]}]}
        graph = graph_of(level, shared,
                         paths=["PACKAGES/LEVELS/LEVEL1.RTON", "PACKAGES/LEVELMODULES.RTON"])
        self.assertEqual(self.status(graph)[0], "resolved")

    def test_a_cycle_inside_a_wrapper_keeps_the_level_open(self):
        # The wrapper points at itself: nothing proves what it ends on, so the level stays
        # open instead of defaulting to "no second dropper".
        level = level_with(["RTID(Dropper@CurrentLevel)", "RTID(Loop@LevelModules)"],
                           dropper_object("Dropper"))
        shared = {"objects": [{"objclass": "ModuleWrapper",
                               "objdata": {"Inner": ["RTID(Loop@LevelModules)"]},
                               "aliases": ["Loop"]}]}
        graph = graph_of(level, shared,
                         paths=["PACKAGES/LEVELS/LEVEL1.RTON", "PACKAGES/LEVELMODULES.RTON"])
        self.assertEqual(self.status(graph)[0], "ambiguous")

    def test_an_ambiguous_branch_inside_a_wrapper_keeps_the_level_open(self):
        # The wrapper is not the last link: its `Inner` alias has two declarations, one
        # that ends on a dropper and one on a mower. Until that inner choice is settled a
        # second sun is still reachable, so the single visible candidate is not the answer
        # (round-16 Task 3A: recursion has to descend through ambiguity, not stop at the
        # inner alias' own non-sun class).
        level = level_with(["RTID(Direct@CurrentLevel)", "RTID(Outer@LevelModules)"],
                           dropper_object("Direct"))
        shared = {"objects": [
            wrapper_object("RTID(Inner@LevelModules)"),
            wrapper_object("RTID(Inner@LevelModules)"),
            {"objclass": "ModuleWrapper",
             "objdata": {"Inner": ["RTID(TinyDropper@LevelModules)"]},
             "aliases": ["Inner"]},
            {"objclass": "ModuleWrapper",
             "objdata": {"Inner": ["RTID(Mower@LevelModules)"]},
             "aliases": ["Inner"]},
            dropper_object("TinyDropper"),
            {"objclass": "LawnMowerProperties", "objdata": {}, "aliases": ["Mower"]}]}
        graph = graph_of(level, shared,
                         paths=["PACKAGES/LEVELS/LEVEL1.RTON", "PACKAGES/LEVELMODULES.RTON"])
        status, evidence = self.status(graph)
        self.assertEqual(status, "ambiguous")
        self.assertTrue(evidence, "an ambiguous inner branch must keep its evidence")

    def test_a_resolved_wrapper_with_an_ambiguous_inside_stays_open(self):
        # The level's own edge to `Outer` is resolved: exactly one declaration. The choice
        # that is not settled sits one level deeper, where `Inner` has two declarations,
        # one of them ending on a dropper. A resolved outer edge says nothing about its
        # contents, so the level must stay ambiguous (round-16 Task 3A).
        level = level_with(["RTID(Direct@CurrentLevel)", "RTID(Outer@LevelModules)"],
                           dropper_object("Direct"))
        shared = {"objects": [
            wrapper_object("RTID(Inner@LevelModules)"),
            {"objclass": "ModuleWrapper",
             "objdata": {"Inner": ["RTID(TinyDropper@LevelModules)"]},
             "aliases": ["Inner"]},
            {"objclass": "ModuleWrapper",
             "objdata": {"Inner": ["RTID(Mower@LevelModules)"]},
             "aliases": ["Inner"]},
            dropper_object("TinyDropper"),
            {"objclass": "LawnMowerProperties", "objdata": {}, "aliases": ["Mower"]}]}
        graph = graph_of(level, shared,
                         paths=["PACKAGES/LEVELS/LEVEL1.RTON", "PACKAGES/LEVELMODULES.RTON"])
        status, evidence = self.status(graph)
        self.assertEqual(status, "ambiguous")
        self.assertTrue(evidence, "a wrapper's unsettled inside must keep its evidence")

    def test_an_unknown_scope_wrapper_is_judged_by_its_declarations(self):
        # The scope cannot be walked, so the edge carries no targets. The archive still
        # declares `Wrapper` as a ModuleWrapper whose own `Inner` reaches a dropper: the
        # alias' class alone cannot prove that no sun sits behind it (round-16 Task 3A).
        level = level_with(["RTID(Dropper@CurrentLevel)", "RTID(Wrapper@GhostScope)"],
                           dropper_object("Dropper"))
        shared = {"objects": [wrapper_object("RTID(Hidden@LevelModules)"),
                              dropper_object("Hidden")]}
        graph = graph_of(level, shared,
                         paths=["PACKAGES/LEVELS/LEVEL1.RTON", "PACKAGES/LEVELMODULES.RTON"])
        status, evidence = self.status(graph)
        self.assertEqual(status, "ambiguous")
        self.assertTrue(evidence, "an unwalked wrapper must keep its evidence")

    def test_the_dropper_vocabulary_is_read_from_the_documents(self):
        documents = [{"objects": [dropper_object("Dropper"), dropper_object("FastSunDropper"),
                                  {"objclass": "LawnMowerProperties", "objdata": {},
                                   "aliases": ["Other"]}]}]
        self.assertEqual(sun_droppers.dropper_aliases(documents),
                         {"Dropper", "FastSunDropper"})

    def test_a_mixed_alias_is_ambiguous_whatever_the_visit_order(self):
        # One alias resolves to a mower *and* a dropper. Reading only the first
        # candidate made the answer depend on object order; both orders must agree.
        mower = {"objclass": "LawnMowerProperties", "objdata": {}, "aliases": ["Other"]}
        second = dropper_object("Other")
        for first, later in ((mower, second), (second, mower)):
            level = level_with(["RTID(Dropper@CurrentLevel)", "RTID(Other@CurrentLevel)"],
                               dropper_object("Dropper"), first, later)
            graph = graph_of(level, paths=["PACKAGES/LEVEL.RTON"])
            self.assertEqual(self.status(graph)[0], "ambiguous", "order changed the verdict")

    def test_evidence_does_not_depend_on_object_order(self):
        # Object order changes the pointers on purpose (indexes follow the file), so
        # the comparison is on what the chain *says*: alias, reference, status and the
        # target classes. The pointers are checked separately, in CompleteChains.
        mower = {"objclass": "LawnMowerProperties", "objdata": {}, "aliases": ["Other"]}
        evidence, statuses = [], []
        for first, later in ((mower, dropper_object("Other")), (dropper_object("Other"), mower)):
            level = level_with(["RTID(Dropper@CurrentLevel)", "RTID(Other@CurrentLevel)"],
                               dropper_object("Dropper"), first, later)
            status, resolved_evidence = self.status(graph_of(level, paths=["PACKAGES/LEVEL.RTON"]))
            statuses.append(status)
            evidence.append(sorted(
                (edge["alias"], edge["reference"], edge["status"], tuple(edge["objclasses"]))
                for edge in sun_droppers.necessary(resolved_evidence)))
        self.assertEqual(statuses[0], statuses[1])
        self.assertEqual(evidence[0], evidence[1])


class SunDropperTable(unittest.TestCase):
    """The shipped table: every row names its slot and its shipped fields."""

    @classmethod
    def setUpClass(cls):
        cls.table = json.loads(TABLE.read_text(encoding="utf-8"))
        cls.rows = cls.table["levels"]
        cls.ledger = json.loads(LEDGER.read_text(encoding="utf-8"))

    def test_every_level_has_one_row(self):
        self.assertEqual(len(self.rows), 1809)
        self.assertEqual(len({row["id"] for row in self.rows}), 1809)

    def test_rows_keep_their_slot_digest(self):
        for row in self.rows:
            self.assertEqual(len(row["slot_sha256"]), 64, row["id"])
            self.assertIsInstance(row["document"], int)

    def test_fields_are_the_shipped_ones(self):
        # Schema 2: a candidate carries document/object/pointer plus the five
        # shipped fields with their RTON kind, and never an invented value.
        seen = set()
        for row in self.rows:
            for dropper in row["droppers"]:
                self.assertEqual(sorted(dropper), sorted(["document", "object", "pointer",
                                                          "fields", "unexpected_fields"]))
                self.assertEqual(dropper["pointer"], f"/objects/{dropper['object']}")
                self.assertEqual(sorted(dropper["fields"]), sorted(FIELDS))
                for name in FIELDS:
                    self.assertEqual(dropper["fields"][name]["kind"], "number", row["id"])
                seen.add(dropper["document"])
        self.assertIn(234, seen)  # the shared LevelModules document

    def test_statuses_stay_honest(self):
        statuses = {row["status"] for row in self.rows}
        self.assertLessEqual(statuses, {"resolved", "no_dropper_declared", "ambiguous", "unresolved"})
        counts = {}
        for row in self.rows:
            counts[row["status"]] = counts.get(row["status"], 0) + 1
        self.assertGreater(counts.get("resolved", 0), 800)
        self.assertGreater(counts.get("no_dropper_declared", 0), 0)
        self.assertGreater(counts.get("ambiguous", 0), 0)
        self.assertGreater(counts.get("unresolved", 0), 0)

    def test_the_ledger_explains_every_blocked_row(self):
        self.assertEqual(self.ledger["blob_sha256"], self.table["blob_sha256"])
        by_id = {row["id"]: row for row in self.ledger["levels"]}
        self.assertEqual(len(by_id), len(self.rows))
        blocked = 0
        for row in self.rows:
            source = by_id[row["id"]]
            self.assertEqual(source["status"], row["status"])
            if row["status"] in ("ambiguous", "unresolved"):
                blocked += 1
                self.assertTrue(source["status_evidence"], row["id"])
                # An open choice can come from two resolved candidates rather than a
                # blocked edge, so the ledger has to point at one of the two.
                self.assertTrue(
                    source["chain"]["blocked"] > 0 or len(source["droppers"]) > 1,
                    row["id"],
                )
        self.assertGreater(blocked, 0)

    def test_frontyard_one_matches_the_export(self):
        row = next(row for row in self.rows if row["id"] == "frontyard_1")
        self.assertEqual(row["status"], "resolved")
        self.assertEqual(row["document"], 1996)
        self.assertEqual(len(row["droppers"]), 1)
        dropper = row["droppers"][0]
        self.assertEqual((dropper["document"], dropper["object"]), (234, 132))
        self.assertEqual(dropper["pointer"], "/objects/132")
        self.assertEqual([dropper["fields"][name]["value"] for name in FIELDS],
                         [2, 6, 3, 0.1, 12])
        # The legacy extra export still says the same thing; it is a cross-check,
        # not the source of truth.
        extra = json.loads(EXPORT.read_text(encoding="utf-8"))["extra"]
        self.assertEqual(extra["first_sun"], 2)
        self.assertEqual(extra["sky_sun_interval"], 6)
        self.assertEqual(extra["sky_sun_range"], 3)
        self.assertAlmostEqual(extra["sky_sun_increase"], 0.1)
        self.assertEqual(extra["sky_sun_cap"], 12)

    def test_ambiguous_and_conflicting_rows_are_named(self):
        by_id = {row["id"]: row for row in self.rows}
        self.assertEqual(by_id["lunarrainbowmarket_31"]["status"], "ambiguous")
        candidates = json.loads(LEDGER.read_text(encoding="utf-8"))["levels"]
        source = next(row for row in candidates if row["id"] == "lunarrainbowmarket_31")
        self.assertGreaterEqual(len(source["droppers"]), 2)


if __name__ == "__main__":
    unittest.main()


class CompleteChains(unittest.TestCase):
    """A chain is evidence only if its owner, source pointer and targets are kept.

    Two levels can end at the same dropper numbers through different paths; the
    activation digest must tell them apart, otherwise "the walk produced these
    bytes" degrades into "the numbers line up".
    """

    def digest(self, edges):
        chain = sun_droppers.necessary(edges)
        payload = json.dumps(chain, sort_keys=True, ensure_ascii=False, separators=(",", ":"))
        return hashlib.sha256(payload.encode()).hexdigest(), chain

    def test_direct_and_wrapped_references_are_not_the_same_chain(self):
        direct = level_with(["RTID(Dropper@CurrentLevel)"], dropper_object("Dropper"))
        wrapped = level_with(
            ["RTID(Wrapper@CurrentLevel)"],
            {"objclass": "ModuleWrapper", "aliases": ["Wrapper"],
             "objdata": {"Inner": "RTID(Dropper@CurrentLevel)"}},
            dropper_object("Dropper"))
        direct_graph = graph_of(direct, paths=["PACKAGES/LEVELS/LEVEL1.RTON"])
        wrapped_graph = graph_of(wrapped, paths=["PACKAGES/LEVELS/LEVEL1.RTON"])
        direct_droppers, _p, direct_edges = sun_droppers.resolve(direct_graph, 0)
        wrapped_droppers, _q, wrapped_edges = sun_droppers.resolve(wrapped_graph, 0)
        self.assertEqual(direct_droppers[0]["fields"]["initial_delay"]["value"], 2)
        self.assertEqual(wrapped_droppers[0]["fields"]["initial_delay"]["value"], 2)
        direct_digest, direct_chain = self.digest(direct_edges)
        wrapped_digest, wrapped_chain = self.digest(wrapped_edges)
        self.assertNotEqual(direct_digest, wrapped_digest)
        self.assertNotEqual(direct_chain, wrapped_chain)
        self.assertEqual([edge["pointer"] for edge in direct_chain],
                         ["/objects/0/objdata/Modules/0"])
        self.assertIn("/objects/1/objdata/Inner", [edge["pointer"] for edge in wrapped_chain])

    def test_the_same_alias_from_two_owners_keeps_both_edges(self):
        # The level declares the dropper directly *and* a wrapper whose own objdata
        # declares the same dropper. Both source pointers must survive: the second is
        # a different place in the file, and dropping it would let one declaration
        # stand in for the other.
        level = level_with(
            ["RTID(Dropper@CurrentLevel)", "RTID(Wrapper@CurrentLevel)"],
            dropper_object("Dropper"),
            {"objclass": "ModuleWrapper", "aliases": ["Wrapper"],
             "objdata": {"Inner": "RTID(Dropper@CurrentLevel)"}})
        graph = graph_of(level, paths=["PACKAGES/LEVELS/LEVEL1.RTON"])
        _droppers, _producers, edges = sun_droppers.resolve(graph, 0)
        pointers = sorted(edge["pointer"] for edge in sun_droppers.necessary(edges))
        self.assertEqual(pointers, ["/objects/0/objdata/Modules/0",
                                    "/objects/0/objdata/Modules/1",
                                    "/objects/2/objdata/Inner"])

    def test_a_cross_document_target_names_its_own_document(self):
        level = level_with(["RTID(DefaultSunDropper@PACKAGES/LEVELMODULES.RTON)"])
        shared = {"objects": [dropper_object("DefaultSunDropper")]}
        graph = graph_of(level, shared,
                         paths=["PACKAGES/LEVELS/LEVEL1.RTON", "PACKAGES/LEVELMODULES.RTON"])
        droppers, _producers, edges = sun_droppers.resolve(graph, 0)
        self.assertEqual(droppers[0]["document"], 1)
        chain = sun_droppers.necessary(edges)
        self.assertEqual(chain[0]["document"], 0)
        self.assertEqual(chain[0]["targets"], [{"document": 1, "pointer": "/objects/0",
                                                "objclass": "SunDropperProperties"}])

    def test_a_cycle_terminates_with_the_same_edges_twice(self):
        level = level_with(
            ["RTID(Left@CurrentLevel)"],
            {"objclass": "ModuleWrapper", "aliases": ["Left"],
             "objdata": {"Next": "RTID(Right@CurrentLevel)"}},
            {"objclass": "ModuleWrapper", "aliases": ["Right"],
             "objdata": {"Next": "RTID(Left@CurrentLevel)"}})
        graph = graph_of(level, paths=["PACKAGES/LEVELS/LEVEL1.RTON"])
        first = {edge["pointer"]: edge for edge in sun_droppers.necessary(sun_droppers.resolve(graph, 0)[2])}
        second = {edge["pointer"]: edge for edge in sun_droppers.necessary(sun_droppers.resolve(graph, 0)[2])}
        self.assertEqual(first.keys(), second.keys())
        self.assertLessEqual(len(first), 3)
