"""The source tables may only say what the archive says.

Each case here takes the shipped manifest, edits one claim, and requires the
validator to refuse it. The positive case runs on the real tables so the tests
fail when the generator stops agreeing with the archive, not only when the
validator stops agreeing with itself.
"""

from __future__ import annotations

import copy
import hashlib
import json
import pathlib
import shutil
import subprocess
import sys
import tempfile
import unittest

import source_validation as V

ROOT = pathlib.Path(__file__).resolve().parents[2]
BLOB = ROOT / "docs" / "evidence" / "obb" / "composite-shell.bin"
MANIFEST = ROOT / "content" / "native" / "source_manifest.json"
LEDGER = ROOT / "docs" / "evidence" / "sun-dropper-sources.json"
DECODER = ROOT / "docs" / "evidence" / "obb" / "rton_decode.py"
ENTRIES = ROOT / "content" / "native" / "entrypoints.json"
REFERENCE = ROOT / "docs" / "evidence" / "active-reference.json"


def reviewed_entries_sha256():
    """The entry-table digest the active reference record approved for this build."""
    record = json.loads(REFERENCE.read_text(encoding="utf-8"))
    return record["content"]["entrypoints_sha256"]


REVIEWED_ENTRIES_SHA256 = reviewed_entries_sha256()


class TamperCase(unittest.TestCase):
    def setUp(self):
        self.directory = pathlib.Path(tempfile.mkdtemp(prefix="pvz-source-"))
        self.manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))

    def tearDown(self):
        shutil.rmtree(self.directory, ignore_errors=True)

    def verify(self, manifest=None, ledger=LEDGER, mode="partial"):
        path = self.directory / "manifest.json"
        path.write_text(json.dumps(manifest if manifest is not None else self.manifest,
                                   ensure_ascii=False), encoding="utf-8")
        return V.verify(BLOB, path, ledger, DECODER, mode=mode)

    def archive(self):
        """The reference OBB, when this machine has it configured."""
        config = pathlib.Path.home() / ".codex" / "tools" / "pvz-shuttle" / "environment.json"
        if not config.exists():
            return None
        recorded = json.loads(config.read_text(encoding="utf-8")).get("Reference", {}).get("Obb")
        if not recorded:
            return None
        path = pathlib.Path(recorded.rstrip("/"))
        return path if path.exists() else None

    def shipped_row(self, manifest, status="resolved"):
        for entry in manifest["entries"]:
            if entry["status"] == status and entry["candidates"]:
                return entry
        raise AssertionError(f"no shipped row in state {status}")

    def test_shipped_tables_match_the_archive(self):
        # Full mode needs the directory, the entry table and the decoder: without them a
        # matching pair of tables is not evidence about the archive (W10-03).
        archive = self.archive()
        if archive is None:
            self.skipTest("no reference OBB is configured on this machine")
        report = V.verify(BLOB, MANIFEST, LEDGER, DECODER, ENTRIES, archive, mode="full",
                          expected_entries_sha256=REVIEWED_ENTRIES_SHA256)
        self.assertTrue(report["complete"], report["errors"])
        self.assertEqual(report["errors"], [])
        self.assertEqual(report["checked"]["entries"], 1809)
        self.assertEqual(report["checked"]["entries_sha256"], REVIEWED_ENTRIES_SHA256)
        self.assertEqual(report["checked"]["slots"], 1809)
        self.assertEqual(report["checked"]["payloads"], 1809)
        self.assertEqual(report["checked"]["droppers"], 900)
        self.assertEqual(report["checked"]["ledger_states"],
                         {"resolved": 860,
                             "no_dropper_declared": 546,
                             "unresolved": 236,
                             "ambiguous": 167})
        self.assertEqual(report["checked"]["rebuilt_states"],
                         report["checked"]["ledger_states"],
                         "the validator must reach the generator's states, not its own")

    def test_a_coordinated_swap_is_refused(self):
        # The three tables agree with each other and the archive is untouched, so nothing
        # inside the inputs can contradict the swap. Only the reviewed entry-table digest
        # can, and it has to be checked before the tables are compared (W12-02).
        archive = self.archive()
        if archive is None:
            self.skipTest("no reference OBB is configured on this machine")
        manifest = copy.deepcopy(self.manifest)
        ledger = json.loads(LEDGER.read_text(encoding="utf-8"))
        entries = json.loads(ENTRIES.read_text(encoding="utf-8"))
        first, second = "beach_1", "beach_10"
        for table in (manifest["entries"], ledger["levels"], entries["levels"]):
            rows = {row["id"]: row for row in table}
            a, b = rows[first], rows[second]
            a["id"], b["id"] = second, first
        manifest_path = self.directory / "manifest.json"
        manifest_path.write_text(json.dumps(manifest, ensure_ascii=False), encoding="utf-8")
        ledger_path = self.directory / "ledger.json"
        ledger_path.write_text(json.dumps(ledger, ensure_ascii=False), encoding="utf-8")
        entries_path = self.directory / "entries.json"
        entries_path.write_text(json.dumps(entries, ensure_ascii=False), encoding="utf-8")
        self.assertNotEqual(hashlib.sha256(entries_path.read_bytes()).hexdigest(),
                            REVIEWED_ENTRIES_SHA256)
        report = V.verify(BLOB, manifest_path, ledger_path, DECODER, entries_path, archive,
                          mode="full", expected_entries_sha256=REVIEWED_ENTRIES_SHA256)
        self.assertFalse(report["complete"])
        self.assertTrue(any("entry table digest does not match" in error
                            for error in report["errors"]), report["errors"][:3])
        # And the untouched table still passes, so the refusal is about the edit.
        report = V.verify(BLOB, MANIFEST, LEDGER, DECODER, ENTRIES, archive, mode="full",
                          expected_entries_sha256=REVIEWED_ENTRIES_SHA256)
        self.assertTrue(report["complete"], report["errors"])

    def test_full_mode_needs_the_reviewed_entry_digest(self):
        # Without an independent digest the entry table would be its own authority.
        archive = self.archive()
        if archive is None:
            self.skipTest("no reference OBB is configured on this machine")
        report = V.verify(BLOB, MANIFEST, LEDGER, DECODER, ENTRIES, archive, mode="full")
        self.assertFalse(report["complete"])
        self.assertTrue(any("reviewed entry table digest" in error
                            for error in report["errors"]), report["errors"][:3])

    def test_swapped_ids_are_refused(self):
        # Same id set, same archive, same decoder: only the mapping from id to document is
        # rewritten. A table that agrees only with itself would still look complete (W11).
        manifest = copy.deepcopy(self.manifest)
        ledger = json.loads(LEDGER.read_text(encoding="utf-8"))
        first, second = "beach_1", "beach_10"
        rows = {row["id"]: row for row in manifest["entries"]}
        ledger_rows = {row["id"]: row for row in ledger["levels"]}
        a, b = rows[first], rows[second]
        a["id"], b["id"] = second, first
        la, lb = ledger_rows[first], ledger_rows[second]
        la["id"], lb["id"] = second, first
        path = self.directory / "manifest.json"
        path.write_text(json.dumps(manifest, ensure_ascii=False), encoding="utf-8")
        ledger_path = self.directory / "ledger.json"
        ledger_path.write_text(json.dumps(ledger, ensure_ascii=False), encoding="utf-8")
        report = V.verify(BLOB, path, ledger_path, DECODER,
                          ROOT / "content" / "native" / "entrypoints.json", None, mode="partial")
        self.assertFalse(report["complete"])
        self.assertTrue(any("the entry table does not" in error for error in report["errors"]),
                        report["errors"])

    def test_edited_cadence_is_refused(self):
        manifest = copy.deepcopy(self.manifest)
        row = self.shipped_row(manifest)
        row["candidates"][0]["values"]["initial_delay"] = 0.25
        report = self.verify(manifest)
        self.assertTrue(any("recorded cadence differs" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_edited_value_kind_is_refused(self):
        manifest = copy.deepcopy(self.manifest)
        row = self.shipped_row(manifest)
        row["candidates"][0]["kinds"]["countdown_max"] = "string"
        report = self.verify(manifest)
        self.assertTrue(any("value types differ" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_edited_slot_digest_is_refused(self):
        manifest = copy.deepcopy(self.manifest)
        row = manifest["entries"][0]
        row["slot_sha256"] = "0" * 64
        report = self.verify(manifest)
        self.assertTrue(any("slot digest" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_edited_state_is_refused(self):
        manifest = copy.deepcopy(self.manifest)
        row = self.shipped_row(manifest)
        row["status"] = "no_dropper_declared"
        report = self.verify(manifest)
        self.assertTrue(any("still names a candidate" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_edited_activation_digest_is_refused(self):
        manifest = copy.deepcopy(self.manifest)
        row = self.shipped_row(manifest)
        row["activation_sha256"] = "1" * 64
        report = self.verify(manifest)
        self.assertTrue(any("another activation chain" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_manifest_that_drops_levels_is_refused(self):
        manifest = copy.deepcopy(self.manifest)
        manifest["entries"] = manifest["entries"][:-1]
        report = self.verify(manifest)
        self.assertTrue(any("ledger covers" in error or "does not cover" in error
                            for error in report["errors"]), report["errors"][:3])

    def test_missing_candidate_document_is_refused(self):
        manifest = copy.deepcopy(self.manifest)
        row = self.shipped_row(manifest)
        row["candidates"][0]["document"] = 99999
        report = self.verify(manifest)
        self.assertTrue(any("candidate document is not in the archive" in error
                            for error in report["errors"]), report["errors"][:3])


    def test_full_mode_refuses_to_pass_without_the_inputs(self):
        report = self.verify(ledger=LEDGER, mode="full")
        self.assertFalse(report["complete"])
        self.assertTrue(any("full verification needs" in message for message in report["errors"]))
        self.assertEqual(sorted(report["missing"]), ["entries", "obb"])

    def test_partial_mode_says_it_is_not_complete(self):
        report = self.verify(ledger=LEDGER, mode="partial")
        self.assertFalse(report["complete"])
        self.assertEqual(report["errors"], [])

    def test_a_missing_archive_is_reported_not_raised(self):
        # Round 12 asked for a full pass against an archive that was not there and got
        # FileNotFoundError: the caller learned nothing about the claim under test.
        absent = self.directory / "no-archive.obb"
        report = V.verify(BLOB, MANIFEST, LEDGER, DECODER, ENTRIES, absent, mode="partial")
        self.assertFalse(report["complete"])
        self.assertTrue(any("archive is missing" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_a_missing_blob_is_reported_not_raised(self):
        report = V.verify(self.directory / "no-blob.bin", MANIFEST, LEDGER, DECODER, ENTRIES,
                          None, mode="partial")
        self.assertFalse(report["complete"])
        self.assertTrue(any("FileNotFoundError" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_a_malformed_manifest_is_reported_not_raised(self):
        path = self.directory / "manifest.json"
        path.write_text('{"schema": 2,', encoding="utf-8")
        report = V.verify(BLOB, path, LEDGER, DECODER, ENTRIES, None, mode="partial")
        self.assertFalse(report["complete"])
        self.assertTrue(any("JSONDecodeError" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_an_empty_id_list_is_reported_not_raised(self):
        # Round 15: `id: []` reached the id index and raised TypeError, so the checker
        # printed no JSON at all. An id is a name, and an empty list is not one.
        manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
        manifest["entries"][0]["id"] = []
        path = self.directory / "manifest.json"
        path.write_text(json.dumps(manifest), encoding="utf-8")
        report = V.verify(BLOB, path, LEDGER, DECODER, ENTRIES, None, mode="partial")
        self.assertFalse(report["complete"])
        self.assertTrue(any("is not a name" in error or "is not an id" in error
                            or "is not a path" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_candidate_lists_must_hold_names(self):
        # Round 15: `candidates: [null]` raised AttributeError while the ledger was read.
        ledger = json.loads(LEDGER.read_text(encoding="utf-8"))
        ledger["levels"][0]["candidates"] = [None]
        path = self.directory / "ledger.json"
        path.write_text(json.dumps(ledger), encoding="utf-8")
        report = V.verify(BLOB, MANIFEST, path, DECODER, None, None, mode="partial")
        self.assertFalse(report["complete"])
        self.assertTrue(any("candidates that are not ids" in error
                            for error in report["errors"]), report["errors"][:3])

    def cli(self, manifest=None, ledger=None):
        """Run the command line on a tampered input and require a JSON refusal."""
        manifest_path = self.directory / "manifest.json"
        manifest_path.write_text(
            json.dumps(manifest if manifest is not None else self.manifest, ensure_ascii=False),
            encoding="utf-8")
        arguments = [sys.executable, str(ROOT / "tools" / "obb" / "source_validation.py"),
                     "--blob", str(BLOB), "--manifest", str(manifest_path), "--mode", "partial"]
        if ledger is not None:
            ledger_path = self.directory / "ledger.json"
            ledger_path.write_text(json.dumps(ledger, ensure_ascii=False), encoding="utf-8")
            arguments += ["--ledger", str(ledger_path)]
        completed = subprocess.run(arguments, cwd=ROOT, capture_output=True, text=True,
                                   encoding="utf-8", errors="replace")
        self.assertNotEqual(completed.returncode, 0, completed.stdout[:400])
        report = json.loads(completed.stdout)
        self.assertFalse(report["complete"])
        self.assertTrue(report["errors"], report)
        return report

    def test_an_id_list_of_one_name_is_refused(self):
        # Round 16: `id: ["level"]` is still not an id. Accepting a one-element list let a
        # list-shaped id through the whole comparison because the index took it as a key.
        manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
        manifest["entries"][0]["id"] = ["level"]
        report = self.verify(manifest=manifest)
        self.assertFalse(report["complete"])
        self.assertTrue(any("id" in error for error in report["errors"]), report["errors"][:3])
        self.cli(manifest=manifest)

    def test_a_null_manifest_candidate_is_refused(self):
        # Round 16: the manifest names the objects a level reaches. A candidate list of
        # nulls is not a candidate list, and reading it may only report, never raise.
        manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
        manifest["entries"][0]["candidates"] = [None]
        report = self.verify(manifest=manifest)
        self.assertFalse(report["complete"])
        self.assertTrue(any("candidate" in error for error in report["errors"]),
                        report["errors"][:3])
        self.cli(manifest=manifest)

    def test_a_candidate_pointer_that_is_not_a_pointer_is_refused(self):
        manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
        row = self.shipped_row(manifest)
        row["candidates"][0]["pointer"] = []
        report = self.verify(manifest=manifest)
        self.assertFalse(report["complete"])
        self.assertTrue(any("pointer" in error for error in report["errors"]),
                        report["errors"][:3])
        self.cli(manifest=manifest)

    def test_a_ledger_status_that_is_not_a_status_is_refused(self):
        ledger = json.loads(LEDGER.read_text(encoding="utf-8"))
        ledger["levels"][0]["status"] = []
        path = self.directory / "ledger.json"
        path.write_text(json.dumps(ledger), encoding="utf-8")
        report = V.verify(BLOB, MANIFEST, path, DECODER, None, None, mode="partial")
        self.assertFalse(report["complete"])
        self.assertTrue(any("status" in error for error in report["errors"]),
                        report["errors"][:3])
        self.cli(ledger=ledger)

    def test_a_malformed_entry_table_is_reported_not_raised(self):
        path = self.directory / "entries.json"
        path.write_text("[1, 2, 3]", encoding="utf-8")
        report = V.verify(BLOB, MANIFEST, LEDGER, DECODER, path, None, mode="partial")
        self.assertFalse(report["complete"])
        self.assertTrue(any("not a level table" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_an_undecodable_archive_stream_is_reported_not_raised(self):
        blob = self.directory / "corrupt.bin"
        blob.write_bytes(b"not an rton stream" * 8)
        report = V.verify(blob, MANIFEST, LEDGER, DECODER, ENTRIES, None, mode="partial")
        self.assertFalse(report["complete"])
        self.assertTrue(report["errors"], "a corrupt stream must be reported")

    def test_the_cli_reports_the_failure_as_json_and_a_non_zero_exit(self):
        interpreter = sys.executable
        completed = subprocess.run(
            [interpreter, str(ROOT / "tools" / "obb" / "source_validation.py"),
             "--blob", str(self.directory / "no-blob.bin"), "--manifest", str(MANIFEST),
             "--mode", "partial"],
            cwd=ROOT, capture_output=True, text=True, encoding="utf-8", errors="replace")
        self.assertNotEqual(completed.returncode, 0)
        report = json.loads(completed.stdout)
        self.assertFalse(report["complete"])
        self.assertTrue(report["errors"])

    def verify_with_archive(self, manifest=None):
        """Full verification against the reference OBB, or a skip when it is absent."""
        archive = self.archive()
        if archive is None:
            self.skipTest("no reference OBB is configured on this machine")
        path = self.directory / "manifest.json"
        path.write_text(json.dumps(manifest if manifest is not None else self.manifest,
                                   ensure_ascii=False), encoding="utf-8")
        return V.verify(BLOB, path, LEDGER, DECODER, ENTRIES, archive, mode="full",
                        expected_entries_sha256=REVIEWED_ENTRIES_SHA256)

    def test_the_directory_confirms_every_identity(self):
        report = self.verify_with_archive()
        self.assertEqual(report["errors"], [])
        self.assertTrue(report["complete"])
        self.assertEqual(report["checked"]["path_table"], "archive directory")
        self.assertEqual(report["checked"]["directory"], report["checked"]["documents"])

    def test_an_invented_archive_path_is_refused(self):
        manifest = copy.deepcopy(self.manifest)
        row = self.shipped_row(manifest)
        row["archive_path"] = "PACKAGES/LEVELS/INVENTED.RTON"
        report = self.verify_with_archive(manifest)
        self.assertIn(f"{row['id']}: names an archive path the directory does not have",
                      report["errors"])

    def test_a_shifted_offset_is_refused(self):
        manifest = copy.deepcopy(self.manifest)
        row = self.shipped_row(manifest)
        row["offset"] = row["offset"] + 4096
        report = self.verify_with_archive(manifest)
        self.assertIn(f"{row['id']}: records an offset the directory does not have",
                      report["errors"])

    def test_a_widened_slot_is_refused(self):
        manifest = copy.deepcopy(self.manifest)
        row = self.shipped_row(manifest)
        row["slot_length"] = row["slot_length"] + 4096
        report = self.verify_with_archive(manifest)
        self.assertIn(f"{row['id']}: records a slot the directory does not cover",
                      report["errors"])

    def test_a_shortened_payload_is_refused(self):
        manifest = copy.deepcopy(self.manifest)
        row = self.shipped_row(manifest)
        row["payload_length"] = row["payload_length"] - 1
        report = self.verify_with_archive(manifest)
        self.assertIn(f"{row['id']}: records a payload length the directory does not have",
                      report["errors"])

    def test_ledger_edges_must_be_the_walk(self):
        ledger = json.loads(LEDGER.read_text(encoding="utf-8"))
        rows = ledger["levels"]
        target = next(row for row in rows if row["status"] == "resolved" and row["declared"])
        target["declared"] = target["declared"][:-1]
        path = self.directory / "ledger.json"
        path.write_text(json.dumps(ledger, ensure_ascii=False), encoding="utf-8")
        archive = self.archive()
        if archive is None:
            self.skipTest("no reference OBB is configured on this machine")
        manifest_path = self.directory / "manifest.json"
        manifest_path.write_text(json.dumps(self.manifest, ensure_ascii=False), encoding="utf-8")
        report = V.verify(BLOB, manifest_path, path, DECODER, ENTRIES, archive, mode="full",
                          expected_entries_sha256=REVIEWED_ENTRIES_SHA256)
        self.assertTrue(any(target["id"] in error and "edges" in error
                            for error in report["errors"]), report["errors"][:5])


    def test_a_manifest_root_array_is_reported_not_raised(self):
        # Round 14: a legal-JSON manifest whose root is an array raised AttributeError,
        # so the caller saw a traceback instead of a finding.
        path = self.directory / "manifest.json"
        path.write_text("[]", encoding="utf-8")
        report = V.verify(BLOB, path, LEDGER, DECODER, ENTRIES, None, mode="partial")
        self.assertFalse(report["complete"])
        self.assertTrue(any("not an object" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_a_null_manifest_row_is_reported_not_raised(self):
        manifest = copy.deepcopy(self.manifest)
        manifest["entries"][7] = None
        report = self.verify(manifest)
        self.assertFalse(report["complete"])
        self.assertTrue(any("row 7 is not an object" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_a_wrong_typed_slot_length_is_reported_not_raised(self):
        table = json.loads(ENTRIES.read_text(encoding="utf-8"))
        table["levels"][3]["slot_length"] = "4096"
        path = self.directory / "entries.json"
        path.write_text(json.dumps(table, ensure_ascii=False), encoding="utf-8")
        report = V.verify(BLOB, MANIFEST, LEDGER, DECODER, path, None, mode="partial")
        self.assertFalse(report["complete"])
        self.assertTrue(any("not a count" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_a_null_ledger_row_is_reported_not_raised(self):
        ledger = json.loads(LEDGER.read_text(encoding="utf-8"))
        ledger["levels"][5] = None
        path = self.directory / "ledger.json"
        path.write_text(json.dumps(ledger, ensure_ascii=False), encoding="utf-8")
        report = self.verify(ledger=path)
        self.assertFalse(report["complete"])
        self.assertTrue(any("row 5 is not an object" in error for error in report["errors"]),
                        report["errors"][:3])

    def test_a_truncated_archive_stream_is_reported_not_raised(self):
        # Half the stream still starts with a valid header but has no DONE marker.
        data = BLOB.read_bytes()
        blob = self.directory / "truncated.bin"
        blob.write_bytes(data[:len(data) // 2])
        report = V.verify(blob, MANIFEST, LEDGER, DECODER, ENTRIES, None, mode="partial")
        self.assertFalse(report["complete"])
        self.assertTrue(report["errors"], "a truncated stream must be reported")
        self.assertTrue(all(isinstance(error, str) for error in report["errors"]))

    def test_corrupt_compression_is_reported_not_raised(self):
        data = bytearray(BLOB.read_bytes())
        for offset in range(0x40, 0x60):
            data[offset] ^= 0xFF
        blob = self.directory / "corrupt-block.bin"
        blob.write_bytes(bytes(data))
        report = V.verify(blob, MANIFEST, LEDGER, DECODER, ENTRIES, None, mode="partial")
        self.assertFalse(report["complete"])
        self.assertTrue(report["errors"], "a damaged block must be reported")


if __name__ == "__main__":
    unittest.main()
