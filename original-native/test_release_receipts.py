import json
from pathlib import Path
import tempfile
import unittest

from build_release_manifest import receipt_artifact
from release_gate import aot_receipts, validate_remote_package_receipt
from r10_runtime import R10Error


class RemoteReleaseReceiptTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.path = Path(self.directory.name) / "asset.json"
        self.target = "macOS-arm64"
        self.name = "PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-macOS-arm64.pkg"
        self.url = (
            "https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/"
            f"original-native-26.11.1-t1/{self.name}"
        )
        self.digest = "sha256:" + "a" * 64
        self.record = {
            "id": 123,
            "name": self.name,
            "size": 1234,
            "digest": self.digest,
            "state": "uploaded",
            "browser_download_url": self.url,
        }
        self.write_receipt()

    def write_receipt(self):
        self.path.write_text(json.dumps(self.record), encoding="utf-8")

    def test_manifest_builder_uses_github_digest_without_package_download(self):
        artifact = receipt_artifact(f"{self.target}={self.path}={self.url}")
        self.assertEqual(artifact, {
            "platform": self.target,
            "url": self.url,
            "size": 1234,
            "sha256": self.digest,
        })

    def test_release_gate_matches_receipt_against_signed_artifact_metadata(self):
        artifact = {"url": self.url, "size": 1234, "sha256": self.digest}
        result = validate_remote_package_receipt(self.target, self.path, artifact)
        self.assertEqual(result["asset_id"], 123)
        self.assertEqual(result["sha256"], "a" * 64)

    def test_rejects_receipt_with_wrong_size_digest_url_or_upload_state(self):
        artifact = {"url": self.url, "size": 1234, "sha256": self.digest}
        for key, value in (
            ("size", 1235),
            ("digest", "sha256:" + "b" * 64),
            ("browser_download_url", self.url + "?download=1"),
            ("state", "new"),
        ):
            with self.subTest(key=key):
                self.record[key] = value
                self.write_receipt()
                with self.assertRaises(R10Error):
                    validate_remote_package_receipt(self.target, self.path, artifact)
                self.record[key] = {
                    "size": 1234,
                    "digest": self.digest,
                    "browser_download_url": self.url,
                    "state": "uploaded",
                }[key]
        self.write_receipt()

    def test_aot_receipt_requires_manifest_and_positive_actions_run_id(self):
        parsed = aot_receipts(["macOS-x86_64=C:/release/manifest.json=50062324032"])
        self.assertEqual(parsed["macOS-x86_64"], (Path("C:/release/manifest.json"), 50062324032))
        for value in (
            "macOS-x86_64=C:/release/manifest.json=0",
            "macOS-x86_64=C:/release/manifest.json=run",
            "Windows-arm64=C:/release/manifest.json=50062324032",
        ):
            with self.subTest(value=value), self.assertRaises(R10Error):
                aot_receipts([value])


if __name__ == "__main__":
    unittest.main()
