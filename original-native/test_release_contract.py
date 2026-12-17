import copy
import unittest

from r10_runtime import R10Error, SUPPORTED_TARGETS, validate_release_manifest


def manifest():
    artifacts = []
    for target in sorted(SUPPORTED_TARGETS):
        suffix = ".pkg" if target.startswith("macOS-") else ".exe"
        name = f"PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-{target}{suffix}"
        artifacts.append({
            "platform": target,
            "url": f"https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r10/{name}",
            "size": 1234,
            "sha256": "sha256:" + "a" * 64,
        })
    return {"schema": 1, "releases": [{
        "tag": "original-native-26.11.1-r10", "game_version": "26.11.1", "artifacts": artifacts,
    }]}


class ReleaseContractTests(unittest.TestCase):
    def test_accepts_one_supported_download_per_platform(self):
        validate_release_manifest(manifest())

    def test_rejects_wrong_file_name_and_host(self):
        for key, value in ((
            "url", "https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/original-native-26.11.1-r10/other.exe"),):
            changed = manifest()
            changed["releases"][0]["artifacts"][0][key] = value
            with self.subTest(value=value), self.assertRaises(R10Error):
                validate_release_manifest(changed)
        changed = manifest()
        changed["releases"][0]["artifacts"][0]["url"] = (
            "https://evil.example/PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-Windows-arm64.exe")
        with self.assertRaises(R10Error):
            validate_release_manifest(changed)

    def test_rejects_unsupported_size_digest_and_duplicate_architecture(self):
        mutations = (
            lambda a: a.update(size=2**31),
            lambda a: a.update(sha256="a" * 64),
            lambda a: a.update(sha256="sha256:" + "g" * 64),
            lambda a: a.update(sha256="sha256:" + "A" * 64),
        )
        for mutate in mutations:
            changed = manifest()
            mutate(changed["releases"][0]["artifacts"][0])
            with self.assertRaises(R10Error):
                validate_release_manifest(changed)
        changed = manifest()
        changed["releases"][0]["artifacts"].append(
            copy.deepcopy(changed["releases"][0]["artifacts"][0]))
        with self.assertRaises(R10Error):
            validate_release_manifest(changed)

    def test_rejects_tag_mismatch_and_url_credentials_query_or_fragment(self):
        changed = manifest()
        changed["releases"][0]["tag"] = "original-native-27.11.1-r10"
        with self.assertRaises(R10Error):
            validate_release_manifest(changed)
        changed = manifest()
        base = changed["releases"][0]["artifacts"][0]["url"]
        for suffix in ("?token=private", "#download", "user:password@", ":444/"):
            candidate = copy.deepcopy(changed)
            artifact = candidate["releases"][0]["artifacts"][0]
            if suffix.endswith("@"):
                artifact["url"] = base.replace("github.com", suffix + "github.com")
            elif suffix.endswith("/"):
                artifact["url"] = base.replace("github.com/", "github.com:444/")
            else:
                artifact["url"] = base + suffix
            with self.subTest(suffix=suffix), self.assertRaises(R10Error):
                validate_release_manifest(candidate)

    def test_windows_offline_asset_name_is_accepted_for_updater_selection(self):
        changed = manifest()
        artifact = changed["releases"][0]["artifacts"][0]
        if artifact["platform"].startswith("Windows-"):
            artifact["url"] = artifact["url"].replace("-Setup-", "-Offline-Setup-")
        validate_release_manifest(changed)


if __name__ == "__main__":
    unittest.main()
