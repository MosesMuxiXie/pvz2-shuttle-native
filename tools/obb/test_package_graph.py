"""Scoped source graph regression tests; no APK/OBB required for these cases."""
import unittest

from package_graph import PackageGraph, document_source
from scope_report import summarize, markdown


def obj(alias, kind="TestProperties", **data):
    return {"aliases": [alias], "objclass": kind, "objdata": data}


def doc(*objects):
    return {"objects": list(objects)}


class ScopedGraphTest(unittest.TestCase):
    def test_missing_local_alias_never_falls_back_to_other_level(self):
        graph = PackageGraph([doc(), doc(obj("Rail"))], ["PACKAGES/LEVELS/A.RTON", "PACKAGES/LEVELS/B.RTON"])
        self.assertEqual(graph.resolve("RTID(Rail@CurrentLevel)", 0, "/x")["status"], "missing")

    def test_duplicate_alias_is_ambiguous_even_when_class_matches(self):
        graph = PackageGraph([doc(obj("Rail"), obj("Rail"))], ["PACKAGES/LEVELS/A.RTON"])
        result = graph.resolve("RTID(Rail@.)", 0, "/x")
        self.assertEqual(result["status"], "ambiguous")
        self.assertEqual(len(result["targets"]), 2)

    def test_levelmodules_does_not_search_zombieproperties(self):
        graph = PackageGraph([doc(), doc(obj("Rail"))],
                             ["PACKAGES/LEVELMODULES.RTON", "PACKAGES/ZOMBIEPROPERTIES.RTON"])
        self.assertEqual(graph.resolve("RTID(Rail@LevelModules)", 1, "/x")["status"], "missing")

    def test_unknown_scope_does_not_search_known_alias(self):
        graph = PackageGraph([doc(obj("Rail"))], ["PACKAGES/LEVELMODULES.RTON"])
        self.assertEqual(graph.resolve("RTID(Rail@LevelModule)", 0, "/x")["status"], "unindexed_scope")

    def test_explicit_missing_path_never_falls_back_to_a_same_named_stem(self):
        # PACKAGES/KNOWN.RTON exists, but the reference spells a different directory.
        # Matching it by stem would resolve a document the archive never named.
        graph = PackageGraph([doc(obj("Rail")), doc(obj("Other"))],
                             ["PACKAGES/KNOWN.RTON", "PACKAGES/LEVELS/A.RTON"])
        result = graph.resolve("RTID(Rail@DOES/NOT/EXIST/KNOWN.RTON)", 1, "/x")
        self.assertEqual(result["status"], "unindexed_scope")
        self.assertEqual(result["targets"], [])

    def test_explicit_path_resolves_one_document_even_when_the_stem_repeats(self):
        graph = PackageGraph([doc(obj("Rail")), doc(obj("Rail"))],
                             ["PACKAGES/A/PLANTTYPES.RTON", "PACKAGES/B/PLANTTYPES.RTON"])
        result = graph.resolve("RTID(Rail@PACKAGES/B/PLANTTYPES.RTON)", 0, "/x")
        self.assertEqual(result["status"], "resolved")
        self.assertEqual([target["path"] for target in result["targets"]],
                         ["PACKAGES/B/PLANTTYPES.RTON"])

    def test_explicit_path_accepts_a_relative_prefix(self):
        graph = PackageGraph([doc(obj("Rail"))], ["PACKAGES/A/PLANTTYPES.RTON"])
        result = graph.resolve("RTID(Rail@./PACKAGES/A/PLANTTYPES.RTON)", 0, "/x")
        self.assertEqual(result["status"], "resolved")

    def test_shared_local_references_stay_in_shared_document_and_cycle_terminates(self):
        level = doc(obj("Definition", "LevelDefinition", Modules=["RTID(Root@LevelModules)"]), obj("Child", "WrongProperties"))
        shared = doc(obj("Root", Next="RTID(Child@CurrentLevel)"), obj("Child", Next="RTID(Root@.)"))
        graph = PackageGraph([level, shared], ["PACKAGES/LEVELS/A.RTON", "PACKAGES/LEVELMODULES.RTON"])
        result = graph.module_graph(0)
        self.assertEqual(len(result["objects"]), 2)
        self.assertEqual({row["document"] for row in result["objects"]}, {1})
        self.assertEqual(len(result["references"]), 3)
        self.assertTrue(all(row["status"] == "resolved" for row in result["references"]))
        self.assertEqual(result["declared"][0]["pointer"], "/objects/0/objdata/Modules/0")

    def test_explicit_package_scope_and_null_reference(self):
        graph = PackageGraph([doc(), doc(obj("Plant"))], ["PACKAGES/LEVELS/A.RTON", "PACKAGES/PLANTTYPES.RTON"])
        result = graph.resolve("RTID(Plant@PlantTypes)", 0, "/x")
        self.assertEqual(result["status"], "resolved")
        self.assertEqual(result["targets"][0]["document"], 1)
        self.assertEqual(graph.resolve("RTID(0)", 0, "/x")["status"], "null")

    def test_duplicate_package_stems_are_ambiguous(self):
        graph = PackageGraph([doc(obj("Plant")), doc(obj("Plant"))],
                             ["PACKAGES/A/PLANTTYPES.RTON", "PACKAGES/B/PLANTTYPES.RTON"])
        self.assertEqual(graph.resolve("RTID(Plant@PlantTypes)", 0, "/x")["status"], "ambiguous")

    def test_document_slot_hash_does_not_include_next_document(self):
        first = b"RTONfirstDONE\0\0\0"
        one = document_source(first + b"RTONnextDONE", [0, len(first)], 0, 13)
        two = document_source(first + b"RTONCHANGED!", [0, len(first)], 0, 13)
        self.assertEqual(one, two)
        self.assertEqual(one["hash_scope"], "aligned-slot")
        self.assertEqual(one["length"], len(first))
        self.assertEqual(one["payload_length"], 13)


class ScopeReportTest(unittest.TestCase):
    def test_unresolved_edges_are_counted_by_status_and_scope_without_rewriting(self):
        edges = [
            {"status": "resolved", "alias": "A", "scope": "LevelModules", "reference": "RTID(A@LevelModules)"},
            {"status": "unindexed_scope", "alias": "B", "scope": "$ZombieProperties",
             "reference": "RTID(B@$ZombieProperties)"},
            {"status": "unindexed_scope", "alias": "C", "scope": "$ZombieProperties",
             "reference": "RTID(C@$ZombieProperties)"},
            {"status": "missing", "alias": "D", "scope": "LevelModules", "reference": "RTID(D@LevelModules)"},
            {"status": "null", "reference": "RTID(0)"},
        ]
        report = summarize(edges)
        self.assertEqual(report["total"], 5)
        self.assertEqual(report["unresolved"], 3)
        self.assertEqual(report["by_status"]["resolved"], 1)
        self.assertEqual(report["by_status"]["unindexed_scope"], 2)
        self.assertEqual(report["scope_by_status"]["unindexed_scope"], {"$zombieproperties": 2})
        self.assertEqual(report["alias_by_status"]["missing"], {"D": 1})
        self.assertEqual([edge["reference"] for edge in edges],
                         ["RTID(A@LevelModules)", "RTID(B@$ZombieProperties)", "RTID(C@$ZombieProperties)",
                          "RTID(D@LevelModules)", "RTID(0)"])
        self.assertEqual(report["ambiguous_by_kind"], {"duplicate_in_document": 0, "cross_package": 0})
        text = markdown({"levels": 1, **report}, [edges[1]])
        self.assertIn("| unindexed_scope | 2 |", text)
        self.assertIn("`$zombieproperties`", text)

    def test_ambiguous_split_tells_duplicates_from_cross_package_hits(self):
        same = {"status": "ambiguous", "alias": "Rail", "scope": "LevelModules",
                "targets": [{"path": "PACKAGES/A.RTON", "index": 0}, {"path": "PACKAGES/A.RTON", "index": 1}]}
        across = {"status": "ambiguous", "alias": "Plant", "scope": "PlantTypes",
                  "targets": [{"path": "PACKAGES/A/PLANTTYPES.RTON", "index": 0},
                              {"path": "PACKAGES/B/PLANTTYPES.RTON", "index": 0}]}
        report = summarize([same, across])
        self.assertEqual(report["ambiguous_by_kind"], {"duplicate_in_document": 1, "cross_package": 1})
        self.assertEqual(report["distinct_aliases_by_status"]["ambiguous"], 2)

    def test_statuses_that_never_appear_are_reported_as_zero(self):
        report = summarize([{"status": "resolved", "alias": "A", "scope": "."}])
        self.assertEqual(set(report["by_status"]), {"resolved", "ambiguous", "missing",
                                                    "unindexed_scope", "malformed", "null"})
        self.assertEqual(report["by_status"]["ambiguous"], 0)
        self.assertEqual(report["unresolved"], 0)


if __name__ == "__main__":
    unittest.main()
