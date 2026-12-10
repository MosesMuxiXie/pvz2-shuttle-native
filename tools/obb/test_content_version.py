"""The content record may describe drift, it may not absorb it.

The active reference pinned four derived-content digests when the build was approved. Some of
them no longer match the work tree (W12-05, and the Task 3 sun-semantics regeneration). The
record under test has to keep showing that: a record that matches today's tree by rewriting
what was selected, or that calls itself verified without a digest-bearing report behind it, is
the defect, not the fix.
"""

from __future__ import annotations

import copy
import hashlib
import json
import pathlib
import tempfile
import unittest

import content_version as C

ROOT = pathlib.Path(__file__).resolve().parents[2]
RECORD = ROOT / "docs" / "evidence" / "content-current.json"
REPORT = "docs/audits/2026-11-17-task3-semantics.json"


def make_tree(root: pathlib.Path, files=None, reference_id="apk-test") -> None:
    """A miniature tree with the four pinned files and an active reference."""
    files = files or {name: f"{name}-bytes" for name in C.CONTENT_FILES}
    (root / "content" / "native").mkdir(parents=True, exist_ok=True)
    for name, relative in C.CONTENT_FILES.items():
        (root / relative).write_text(files[name], encoding="utf-8")
    (root / "docs" / "evidence").mkdir(parents=True, exist_ok=True)
    (root / C.REFERENCE).write_text(json.dumps({
        "schema": 1,
        "id": reference_id,
        "content": C.snapshot(root),
    }), encoding="utf-8")


def write_inputs(root: pathlib.Path) -> None:
    """The five inputs every report has to name, so a miniature tree can be verified."""
    for relative in C.REQUIRED_INPUTS.values():
        path = root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        if not path.exists():
            path.write_text(f"{pathlib.Path(relative).name}-input\n", encoding="utf-8")


def report_for(root: pathlib.Path, label: str) -> dict:
    """A complete report, with frozen copies of its inputs under the snapshot root."""
    inputs = {}
    snapshots = {}
    for role, relative in sorted(C.REQUIRED_INPUTS.items()):
        source = root / relative
        inputs[relative] = C.digest(source)
        copy = f"docs/evidence/snapshots/{label}/{pathlib.Path(relative).name}"
        target = root / copy
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(source.read_bytes())
        snapshots[relative] = copy
    changed = {}
    for relative in C.CONTENT_FILES.values():
        changed[relative] = C.digest(root / relative)
    return {
        "schema": 1,
        "baseline": json.loads((root / C.REFERENCE).read_text(encoding="utf-8"))["id"],
        "what": f"{label} measurement",
        "inputs": inputs,
        "input_snapshots": snapshots,
        "changed": changed,
        "content": C.snapshot(root),
        "checks": {"complete": True},
    }


def sign(record: dict, root: pathlib.Path, report_path: pathlib.Path) -> None:
    """Attach a report's bytes to the newest history entry, the way a reviewer signs it."""
    entry = record["history"][-1]
    entry["status"] = "verified"
    entry["verified_by"] = str(report_path.relative_to(root)).replace("\\", "/")
    entry["verified_by_sha256"] = hashlib.sha256(report_path.read_bytes()).hexdigest()


class ContentVersionTest(unittest.TestCase):
    def setUp(self):
        self.record = json.loads(RECORD.read_text(encoding="utf-8"))

    def check(self, record=None):
        return C.check(record if record is not None else self.record, ROOT)

    def latest(self, record, name):
        positions = [position for position, item in enumerate(record["history"])
                     if name in (item.get("files") or [])]
        return record["history"][max(positions)] if positions else None

    def recorded(self):
        """A field the record already has a history entry for."""
        names = {name for item in self.record["history"] for name in (item.get("files") or [])}
        return sorted(set(self.record["content_current"]) & names)[0]

    def test_the_snapshot_reads_the_pinned_files(self):
        measured = C.snapshot(ROOT)
        self.assertEqual(measured["entrypoints_sha256"], C.selection(ROOT)["entrypoints_sha256"])
        self.assertEqual(sorted(measured), sorted(C.CONTENT_FILES))

    def test_the_record_describes_the_work_tree(self):
        report = self.check()
        self.assertEqual(report["errors"], [])
        self.assertEqual(sorted(report["drift"]),
                         sorted(C.drift(C.selection(ROOT), C.snapshot(ROOT))))

    def test_drift_is_kept_visible(self):
        report = self.check()
        for name in report["drift"]:
            entry = self.latest(self.record, name)
            self.assertIsNotNone(entry, name)
            if entry["status"] == "unattributed":
                self.assertTrue(any(name in warning and "unattributed" in warning
                                    for warning in report["warnings"]),
                                (name, report["warnings"]))

    def test_a_rewritten_selection_is_refused(self):
        record = copy.deepcopy(self.record)
        record["content_at_selection"]["inventory_sha256"] = record["content_current"]["inventory_sha256"]
        report = self.check(record)
        self.assertTrue(any("was rewritten" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_a_stale_current_snapshot_is_refused(self):
        record = copy.deepcopy(self.record)
        record["content_current"]["entrypoints_sha256"] = "0" * 64
        report = self.check(record)
        self.assertTrue(any("does not describe the work tree" in error
                            for error in report["errors"]), report["errors"][:3])

    def test_drift_without_history_is_refused(self):
        record = copy.deepcopy(self.record)
        record["history"] = []
        report = self.check(record)
        self.assertTrue(any("drifted without a history entry" in error
                            for error in report["errors"]), report["errors"][:3])

    def test_a_history_entry_without_a_reason_is_refused(self):
        record = copy.deepcopy(self.record)
        record["history"][0]["reason"] = ""
        report = self.check(record)
        self.assertTrue(any("gives no reason" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_a_wrong_recorded_for_is_refused(self):
        record = copy.deepcopy(self.record)
        record["recorded_for"] = "apk000-data000-core000"
        report = self.check(record)
        self.assertTrue(any("not the active reference" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_a_forged_history_digest_is_refused(self):
        record = copy.deepcopy(self.record)
        name = self.recorded()
        self.latest(record, name)["current"][name] = "f" * 64
        report = self.check(record)
        self.assertTrue(any("does not describe the work tree" in error
                            for error in report["errors"]), report["errors"][:3])

    def test_a_history_entry_may_not_rewrite_the_selection(self):
        record = copy.deepcopy(self.record)
        name = self.recorded()
        self.latest(record, name)["at_selection"][name] = "e" * 64
        report = self.check(record)
        self.assertTrue(any("rewrites the selected" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_a_non_digest_is_refused(self):
        record = copy.deepcopy(self.record)
        name = self.recorded()
        self.latest(record, name)["current"][name] = "not-a-digest"
        report = self.check(record)
        self.assertTrue(any("is not a sha256" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_an_unknown_status_is_refused(self):
        record = copy.deepcopy(self.record)
        record["history"][0]["status"] = "probably-fine"
        report = self.check(record)
        self.assertTrue(any("unknown status" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_a_verified_entry_needs_its_report(self):
        record = copy.deepcopy(self.record)
        entry = record["history"][-1]
        entry["status"] = "verified"
        entry["verified_by"] = None
        report = self.check(record)
        self.assertTrue(any("names no verification report" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_a_verified_entry_needs_a_matching_report(self):
        record = copy.deepcopy(self.record)
        entry = record["history"][-1]
        entry["status"] = "verified"
        entry["verified_by"] = "docs/audits/2026-11-17-windows-verification-14.md"
        report = self.check(record)
        self.assertTrue(any("verification report" in error and "is not" in error
                            or "was measured against" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_an_attributed_entry_clears_the_warning(self):
        # The record already carries a signed entry for the current drift. Taking the signature
        # away makes the field unexplained again; putting it back explains it. This is the
        # transition that matters, and it needs a report whose digests still describe the tree.
        signed = json.loads(json.dumps(self.record))
        entry = signed["history"][-1]
        report_relative = entry["verified_by"]
        report_sha = entry["verified_by_sha256"]
        entry["status"] = "unattributed"
        entry["verified_by"] = None
        entry["verified_by_sha256"] = None
        unexplained = C.check(signed, ROOT)
        self.assertTrue(any("still unattributed" in warning
                            for warning in unexplained["warnings"]), unexplained["warnings"])

        entry["status"] = "verified"
        entry["verified_by"] = report_relative
        entry["verified_by_sha256"] = report_sha
        explained = C.check(signed, ROOT)
        self.assertEqual(explained["errors"], [])
        self.assertEqual([warning for warning in explained["warnings"]
                          if "still unattributed" in warning], [])

    def test_a_report_whose_inputs_are_forged_is_refused(self):
        # Round 15: zeroed input digests and a nonexistent path passed as zeros/any string.
        with tempfile.TemporaryDirectory() as folder:
            tree = pathlib.Path(folder)
            make_tree(tree)
            (tree / C.CONTENT_FILES["inventory_sha256"]).write_text("drifted\n", encoding="utf-8")
            report_path = tree / "docs" / "audits" / "report.json"
            report_path.parent.mkdir(parents=True, exist_ok=True)
            report = {
                "schema": 1,
                "baseline": "apk-test",
                "inputs": {str(tree / "content" / "native" / "artifacts.json"): "0" * 64},
                "content": C.snapshot(tree),
                "checks": {"complete": True},
            }
            report_path.write_text(json.dumps(report), encoding="utf-8")
            record = C.build(tree, measured_utc="2026-11-17T00:00:00Z")
            entry = record["history"][-1]
            entry["status"] = "verified"
            entry["verified_by"] = str(report_path.relative_to(tree))
            entry["verified_by_sha256"] = hashlib.sha256(report_path.read_bytes()).hexdigest()
            verdict = C.check(record, tree)
            self.assertTrue(any("input digest" in error for error in verdict["errors"]),
                            verdict["errors"])

    def test_a_report_that_moved_since_it_was_signed_is_refused(self):
        with tempfile.TemporaryDirectory() as folder:
            tree = pathlib.Path(folder)
            make_tree(tree)
            (tree / C.CONTENT_FILES["inventory_sha256"]).write_text("drifted\n", encoding="utf-8")
            report_path = tree / "report.json"
            report_path.write_text(json.dumps({
                "schema": 1, "baseline": "apk-test", "inputs": {}, "changed": {},
                "content": C.snapshot(tree), "checks": {"complete": True}}), encoding="utf-8")
            record = C.build(tree, measured_utc="2026-11-17T00:00:00Z")
            entry = record["history"][-1]
            entry["status"] = "verified"
            entry["verified_by"] = "report.json"
            entry["verified_by_sha256"] = "1" * 64
            verdict = C.check(record, tree)
            self.assertTrue(any("not the bytes this entry was signed against" in error
                                for error in verdict["errors"]), verdict["errors"])

    def test_an_old_verified_entry_asks_to_be_migrated(self):
        # Entries written before the digest existed are reported, never silently re-signed.
        with tempfile.TemporaryDirectory() as folder:
            tree = pathlib.Path(folder)
            make_tree(tree)
            (tree / C.CONTENT_FILES["inventory_sha256"]).write_text("drifted\n", encoding="utf-8")
            (tree / "report.json").write_text(json.dumps({
                "schema": 1, "baseline": "apk-test", "inputs": {}, "changed": {},
                "content": C.snapshot(tree), "checks": {"complete": True}}), encoding="utf-8")
            record = C.build(tree, measured_utc="2026-11-17T00:00:00Z")
            entry = record["history"][-1]
            entry["status"] = "verified"
            entry["verified_by"] = "report.json"
            verdict = C.check(record, tree)
            self.assertTrue(any("needs migration" in warning for warning in verdict["warnings"]),
                            verdict["warnings"])

    def test_building_never_edits_the_previous_record(self):
        # Round 15: `build(previous)` mutated the caller's history in place and replaced the
        # old digest, leaving one entry where two measurements happened.
        with tempfile.TemporaryDirectory() as folder:
            tree = pathlib.Path(folder)
            make_tree(tree)
            first = C.build(tree, measured_utc="2026-11-17T00:00:00Z")
            kept = json.loads(json.dumps(first))
            (tree / C.CONTENT_FILES["inventory_sha256"]).write_text("moved\n", encoding="utf-8")
            second = C.build(tree, measured_utc="2026-11-17T01:00:00Z", previous=first)
            self.assertEqual(first, kept, "the previous record was edited in place")
            self.assertEqual(len(second["history"]), len(kept["history"]) + 1,
                             "a new measurement must append an entry")

    def test_writing_appends_and_never_rewrites_the_selection(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = pathlib.Path(temporary)
            make_tree(root)
            state, count = C.write_record(root, "docs/evidence/content-current.json")
            self.assertEqual((state, count), ("initialized", 0))
            (root / C.CONTENT_FILES["inventory_sha256"]).write_text("changed", encoding="utf-8")
            state, count = C.write_record(root, "docs/evidence/content-current.json")
            self.assertEqual((state, count), ("appended 1 entry/entries", 1))
            reference = json.loads((root / C.REFERENCE).read_text(encoding="utf-8"))
            reference["content"]["inventory_sha256"] = "a" * 64
            reference["id"] = "apk-other"
            (root / C.REFERENCE).write_text(json.dumps(reference), encoding="utf-8")
            with self.assertRaises(ValueError):
                C.write_record(root, "docs/evidence/content-current.json")

    def test_a_report_must_record_every_input(self):
        # Round 16: a report naming only one of its inputs still verified, so a report could
        # describe a tree it never read.
        with tempfile.TemporaryDirectory() as folder:
            tree = pathlib.Path(folder)
            make_tree(tree)
            write_inputs(tree)
            (tree / C.CONTENT_FILES["inventory_sha256"]).write_text("drifted\n", encoding="utf-8")
            report_path = tree / "report.json"
            report_path.write_text(json.dumps({
                "schema": 1,
                "baseline": "apk-test",
                "inputs": {C.REQUIRED_INPUTS["entries"]: C.digest(
                    tree / C.REQUIRED_INPUTS["entries"])},
                "content": C.snapshot(tree),
                "checks": {"complete": True},
            }), encoding="utf-8")
            record = C.build(tree, measured_utc="2026-11-17T00:00:00Z")
            sign(record, tree, report_path)
            verdict = C.check(record, tree)
            self.assertTrue(any("does not record the" in error for error in verdict["errors"]),
                            verdict["errors"])

    def test_a_historical_report_is_checked_against_its_snapshot(self):
        # Round 16: an earlier report must stay checkable after a later, legitimate input
        # change. Its own bytes are the evidence, so it is verified through the frozen copies
        # it names - never by re-reading today's file and calling it a forgery.
        with tempfile.TemporaryDirectory() as folder:
            tree = pathlib.Path(folder)
            make_tree(tree)
            write_inputs(tree)
            (tree / C.CONTENT_FILES["inventory_sha256"]).write_text("drifted\n", encoding="utf-8")
            first = tree / "docs" / "audits" / "first.json"
            first.parent.mkdir(parents=True, exist_ok=True)
            first.write_text(json.dumps(report_for(tree, "first")), encoding="utf-8")
            record = C.build(tree, measured_utc="2026-11-17T00:00:00Z")
            sign(record, tree, first)
            self.assertEqual(C.check(record, tree)["errors"], [])

            # A later reviewed change to the manifest, reported and signed on its own.
            (tree / C.REQUIRED_INPUTS["manifest"]).write_text("manifest-v2\n", encoding="utf-8")
            (tree / C.CONTENT_FILES["source_manifest_sha256"]).write_text(
                "source_manifest_sha256-bytes-v2", encoding="utf-8")
            second = tree / "docs" / "audits" / "second.json"
            second.write_text(json.dumps(report_for(tree, "second")), encoding="utf-8")
            record = C.build(tree, measured_utc="2026-11-17T01:00:00Z", previous=record)
            sign(record, tree, second)
            verdict = C.check(record, tree)
            self.assertEqual(verdict["errors"], [], "the historical report was re-judged "
                                                   "against today's inputs")

    def test_history_is_append_only_through_a_return_to_an_earlier_state(self):
        # Round 16: A -> B -> A left one entry, because a match anywhere in the history was
        # taken as "already recorded". Only the newest entry for a file set speaks for it.
        with tempfile.TemporaryDirectory() as folder:
            tree = pathlib.Path(folder)
            make_tree(tree)
            inventory = tree / C.CONTENT_FILES["inventory_sha256"]
            inventory.write_text("state-a", encoding="utf-8")
            first = C.build(tree, measured_utc="2026-11-17T00:00:00Z")
            inventory.write_text("state-b", encoding="utf-8")
            second = C.build(tree, measured_utc="2026-11-17T01:00:00Z", previous=first)
            inventory.write_text("state-a", encoding="utf-8")
            third = C.build(tree, measured_utc="2026-11-17T02:00:00Z", previous=second)
            self.assertEqual(len(first["history"]), 1)
            self.assertEqual(len(second["history"]), 2)
            self.assertEqual(len(third["history"]), 3, "a returned state is a new measurement")
            self.assertEqual(C.check(third, tree)["errors"], [])

    def test_a_null_history_row_stops_the_write(self):
        # Round 16: a null row was silently dropped while the file was rewritten.
        with tempfile.TemporaryDirectory() as folder:
            tree = pathlib.Path(folder)
            make_tree(tree)
            inventory = tree / C.CONTENT_FILES["inventory_sha256"]
            inventory.write_text("state-a", encoding="utf-8")
            record = C.build(tree, measured_utc="2026-11-17T00:00:00Z")
            record["history"].append(None)
            target = tree / "docs" / "evidence" / "content-current.json"
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text(json.dumps(record), encoding="utf-8")
            before = target.read_bytes()
            inventory.write_text("state-b", encoding="utf-8")
            with self.assertRaises(ValueError):
                C.write_record(tree, "docs/evidence/content-current.json")
            self.assertEqual(target.read_bytes(), before, "the record was rewritten anyway")


if __name__ == "__main__":
    unittest.main()
