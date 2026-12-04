import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
CLI = ROOT / "tools/import_android_save.py"


def _rton(value):
    """Encode only the small set of RTON tags used by the synthetic fixture."""
    if type(value) is bool:
        return bytes([int(value)])
    if type(value) is int:
        return b"\x20" + value.to_bytes(4, "little", signed=True)
    if type(value) is str:
        chars = value.encode("ascii")
        return b"\x81" + bytes([len(chars)]) + chars
    if type(value) is list:
        return b"\x86\xfd" + bytes([len(value)]) + b"".join(map(_rton, value)) + b"\xfe"
    return b"\x85" + b"".join(_rton(k) + _rton(v) for k, v in value.items()) + b"\xff"


class AndroidSaveTest(unittest.TestCase):
    def setUp(self):
        self.directory = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.mapping = self.directory / "id_mapping.csv"
        self.mapping.write_text(
            "side,client_id,pack_type,integer_id,match_kind\n"
            "plant,sprout,sprout,2,exact\n"
            "plant,,lily,4,none\n"
            "plant,,missing,7,none\n"
            "plant,,sprout,8,none\n"
            "plant,,lily,8,none\n"
            "zombie,,sprout,9,none\n",
            encoding="utf-8",
        )
        self.content = self.directory / "content"
        self.content.mkdir()
        (self.content / "plants.json").write_text('[{"id":"sprout"},{"id":"lily"}]', encoding="utf-8")
        self.profile = {
            "v": 9, "p": [2, 4, 7, 8, 9], "c": 1234, "g": 18,
            "plis": [
                {"p": 2, "l": 1, "x": 6, "m": 3}, {"p": 4, "l": -1, "x": 0, "m": 0},
                {"p": 7, "l": 1, "x": 2, "m": 0},
            ],
            "wmed": [{"w": 3, "e": [{"i": 5}, {"i": 6}], "r": False}],
        }

    def test_confirmed_progress_and_rejected_claims_are_auditable(self):
        from tools.import_android_save import build_migration, read_map_crosswalk, read_plant_mapping

        plants = read_plant_mapping(self.mapping, self.content / "plants.json")
        levels = self.content / "levels"
        levels.mkdir()
        for name in ("beach_1", "beach_2"):
            (levels / f"{name}.json").write_text(
                json.dumps({"id": name, "extra": {"package": "pkg_0011"}}), encoding="utf-8",
            )
        self.profile["wmed"][0]["e"].append({"i": 7})
        crosswalk_path = self.directory / "crosswalk.json"
        crosswalk_path.write_text(json.dumps({"rows": [
            {"worldId": 3, "eventId": 5, "nativeLevelIds": ["beach_1"], "sourcePackage": "pkg_0011"},
            {"worldId": 3, "eventId": 6, "nativeLevelIds": ["beach_2"], "sourcePackage": "pkg_0011",
             "eventKindAmbiguous": True},
            {"worldId": 3, "eventId": 7, "nativeLevelIds": ["beach_1"], "sourcePackage": "pkg_0012"},
        ]}), encoding="utf-8")
        crosswalk = read_map_crosswalk(crosswalk_path, self.content)
        progress, report = build_migration(self.profile, plants, crosswalk)

        self.assertEqual(progress["unlockedPlants"], ["lily", "sprout"])
        self.assertEqual(progress["plantLevels"], {"sprout": 2})
        self.assertEqual(progress["seedPackets"], {"sprout": 6})
        self.assertEqual((progress["coins"], progress["gems"]), (1234, 18))
        self.assertEqual((progress["levels"], progress["keys"]), ({}, 0))
        self.assertNotIn("lastLevel", progress)
        self.assertEqual([row["status"] for row in report["ownership"]], [
            "imported", "imported", "no_client_plant", "ambiguous_android_id", "unknown_android_id",
        ])
        self.assertEqual(report["plantProgress"][0]["mastery"], 3)
        self.assertEqual(report["plantProgress"][0]["masteryStatus"], "unsupported")
        self.assertEqual(report["plantProgress"][1]["levelStatus"], "no_upgrade_record")
        self.assertEqual(report["mapEvents"][0]["status"], "identity_only")
        self.assertEqual(report["mapEvents"][1]["status"], "ambiguous_map_identity")
        self.assertEqual(report["mapEvents"][2]["status"], "unmapped_event")

    def test_invalid_currency_and_conflicting_plant_rows(self):
        from tools.import_android_save import build_migration, read_plant_mapping

        plants = read_plant_mapping(self.mapping, self.content / "plants.json")
        with self.assertRaisesRegex(ValueError, "coins"):
            build_migration(dict(self.profile, c=True), plants, {})
        self.profile["plis"].append({"p": 2, "l": 2, "x": 50, "m": 0})
        progress, report = build_migration(self.profile, plants, {})
        self.assertNotIn("plantLevels", progress)
        self.assertNotIn("seedPackets", progress)
        self.assertTrue(all(row["levelStatus"] == "duplicate_android_record"
                            for row in report["plantProgress"] if row["androidId"] == 2))

    def test_rton_cli_creates_equal_retries_and_preserves_existing_files(self):
        decoder_dir = os.environ.get("PVZ2_PYVZ2_DIR")
        if not decoder_dir:
            self.skipTest("set PVZ2_PYVZ2_DIR to exercise binary import with the external RTON decoder")
        document = {"version": 1, "objects": [{"objclass": "PlayerInfo", "objdata": self.profile}]}
        original = b"RTON\x01\x00\x00\x00" + _rton(document)[1:] + b"DONE"
        source = self.directory / "安卓 存档.dat"
        source.write_bytes(original)
        command = [
            sys.executable, str(CLI), str(source), "--content", str(self.content),
            "--plant-map", str(self.mapping), "--decoder-dir", decoder_dir,
        ]
        first = self.directory / "first.json"
        second = self.directory / "second.json"
        one = subprocess.run([*command, "--output", str(first)], capture_output=True, check=True)
        two = subprocess.run([*command, "--output", str(second)], capture_output=True, check=True)
        self.assertEqual(one.stdout, two.stdout)
        self.assertEqual(first.read_bytes(), second.read_bytes())
        self.assertEqual(source.read_bytes(), original)
        self.assertEqual(json.loads(one.stdout)["source"]["sha256"], hashlib.sha256(original).hexdigest())

        retry = subprocess.run([*command, "--output", str(first)], capture_output=True)
        self.assertNotEqual(retry.returncode, 0)
        self.assertEqual(first.read_bytes(), second.read_bytes())
        in_place = subprocess.run([*command, "--output", str(source)], capture_output=True)
        self.assertNotEqual(in_place.returncode, 0)
        self.assertEqual(source.read_bytes(), original)

        source.write_bytes(original[:-4])
        malformed = self.directory / "partial.json"
        rejected = subprocess.run([*command, "--output", str(malformed)], capture_output=True)
        self.assertNotEqual(rejected.returncode, 0)
        self.assertFalse(malformed.exists())
        self.assertEqual(list(self.directory.glob(".android-progress-*")), [])

    def test_native_audit_accepts_playable_progress_without_writing(self):
        executable = os.environ.get("PVZ_ANDROID_TEST_EXE")
        if not executable:
            self.skipTest("set PVZ_ANDROID_TEST_EXE to exercise the native client")
        path = self.directory / "进度.json"
        original = b'{"version":1,"coins":22,"levels":{"beach_1":{"cleared":true,"stars":2}}}\n'
        path.write_bytes(original)
        result = subprocess.run([executable, "--audit-save", str(path)], capture_output=True)
        self.assertEqual(result.returncode, 0, result.stderr.decode(errors="replace"))
        self.assertIn(b"save_schema=1", result.stdout)
        self.assertIn(b"completed=1", result.stdout)
        self.assertEqual(path.read_bytes(), original)

        wrapper = b'{"format":"pvz2-shuttle-native","schema_version":1,"progress":{"version":3,"completed":["frontyard:1"]}}'
        path.write_bytes(wrapper)
        legacy = subprocess.run([executable, "--audit-save", str(path)], capture_output=True, check=True)
        self.assertIn(b"completed=1", legacy.stdout)
        self.assertEqual(path.read_bytes(), wrapper)

        for data in (b'{"version":1,"levels":[]}', b'{"version":3,"completed":[]}', b'not json'):
            path.write_bytes(data)
            invalid = subprocess.run([executable, "--audit-save", str(path)], capture_output=True)
            self.assertNotEqual(invalid.returncode, 0)
            self.assertEqual(path.read_bytes(), data)
