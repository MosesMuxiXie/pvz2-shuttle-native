import base64
import copy
import hashlib
from pathlib import Path
import tempfile
import unittest
from zipfile import ZipFile
from unittest.mock import patch

from r10_runtime import (
    R10Error,
    StartupStageLogger,
    artifact_record,
    atomic_install_component,
    build_aot_manifest,
    build_diagnostic_bundle,
    canonical_json,
    compare_release_versions,
    download_resumable,
    manifest_digest,
    redact_sensitive,
    validate_aot_manifest,
    validate_release_signature,
    verify_aot_directory,
)


class R10RuntimeTests(unittest.TestCase):
    def test_windows_host_converts_unicode_command_line_to_utf8(self):
        host = Path(__file__).with_name("window.c").read_text(encoding="utf-8")
        self.assertIn("#include <shellapi.h>", host)
        self.assertIn("CommandLineToArgvW(GetCommandLineW(), &argc)", host)
        self.assertIn("WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS", host)
        self.assertIn("utf8_from_wide_argument(wide_argv[2])", host)
        self.assertIn("char *argv[5] = {crt_argv[0], crt_argv[1], utf8_data_dir, crt_argv[3], crt_argv[4]}", host)

    def test_signed_aot_mode_verifies_and_fails_closed_before_translation(self):
        root = Path(__file__).parent
        patch_text = (root / "shuttle-signed-aot.patch").read_text(encoding="utf-8")
        self.assertIn("shuttle_verify_aot(cache, P.apk)", patch_text)
        self.assertIn('"AOT-002", "signed AOT validation failed', patch_text)
        self.assertIn("shuttle_aot_verified_functions", patch_text)
        self.assertIn("snx_recompiled_functions(g_mod) != shuttle_aot_verified_functions", patch_text)
        self.assertIn('"AOT-003" : "code translation / linking"', patch_text)
        self.assertNotIn('\n+                "this host build has no verified AOT loader', patch_text)
        overlay_script = (root / "apply-window-overlays.py").read_text(encoding="utf-8")
        self.assertLess(overlay_script.index('"shuttle-core-init.patch"'),
                        overlay_script.index('"shuttle-signed-aot.patch"'))
        driver_patch = (root / "shuttle-driver.patch").read_text(encoding="utf-8")
        self.assertIn("refusing translation fallback", driver_patch)
        self.assertNotIn('tl_log_line("shuttle: loading release AOT code from %s", cache);', driver_patch)

    def test_cache_only_mode_rejects_misses_and_disables_runtime_jit(self):
        root = Path(__file__).parent
        api_patch = (root / "scarletnx-aot.patch").read_text(encoding="utf-8")
        host_patch = (root / "shuttle-cache-only.patch").read_text(encoding="utf-8")
        overlay_script = (root / "apply-window-overlays.py").read_text(encoding="utf-8")
        self.assertIn("if (r->cache_only)", api_patch)
        self.assertIn('if (m->cache_only) return NULL;', api_patch)
        self.assertIn("m->cache_only = r->cache_only;", api_patch)
        self.assertIn("TL_X64_CACHE_ONLY", host_patch)
        self.assertIn("snx_recompiler_set_cache_only(g_rec, 1)", host_patch)
        self.assertIn('"shuttle-cache-only.patch"', overlay_script)

    def test_aot_precompiles_the_full_host_stub_table_and_jump_helpers(self):
        root = Path(__file__).parent
        host_patch = (root / "shuttle-precompile-stubs.patch").read_text(encoding="utf-8")
        overlay_script = (root / "apply-window-overlays.py").read_text(encoding="utf-8")
        self.assertIn("TL_X64_STUBS - 1", host_patch)
        self.assertIn("tl_x64_guest_setjmp()", host_patch)
        self.assertIn("tl_x64_guest_longjmp()", host_patch)
        self.assertIn("snx_recompiled_function(g_mod, STUB_ADDR(i))", host_patch)
        self.assertIn('"shuttle-precompile-stubs.patch"', overlay_script)

    def test_release_versions_are_numeric(self):
        self.assertGreater(compare_release_versions("original-native-26.11.1-r9.10", "original-native-26.11.1-r9.2"), 0)
        self.assertGreater(compare_release_versions("original-native-26.11.1-r10", "original-native-26.11.1-r9.10"), 0)
        self.assertGreater(compare_release_versions("original-native-26.11.1-t1", "original-native-26.11.1-r10"), 0)
        self.assertGreater(compare_release_versions("original-native-26.11.1-t2", "original-native-26.11.1-t1"), 0)
        self.assertLess(compare_release_versions("original-native-26.11.1-r9", "original-native-26.11.1-r9.1"), 0)

    def test_aot_manifest_binds_inputs_and_component_hashes(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            apk = root / "apk"
            game = root / "game"
            core = root / "core"
            component = root / "module.bin"
            for path, data in ((apk, b"apk"), (game, b"game"), (core, b"core"), (component, b"aot")):
                path.write_bytes(data)
            record = artifact_record(component, "Windows x64 game module")
            apk_hash = hashlib.sha256(apk.read_bytes()).hexdigest()
            game_hash = hashlib.sha256(game.read_bytes()).hexdigest()
            core_hash = hashlib.sha256(core.read_bytes()).hexdigest()
            coverage = {
                "functions_total": 2,
                "functions_aot": 2,
                "dynamic_code_strategy": "pre-generated",
            }
            coverage_report = {
                "schema": 1,
                "release_tag": "original-native-26.11.1-t1",
                "game_version": "26.11.1",
                "target": "Windows-x64",
                "apk_sha256": apk_hash,
                "game_library_sha256": game_hash,
                "core_sha256": core_hash,
                "translator_version": "scarletnx-test",
                "host_abi": "snx-abi-18",
                "cpu_baseline": "x86-64+cx16",
                **coverage,
                "component_sha256": {record["component"]: record["sha256"]},
            }
            report_path = root / "coverage-report.json"
            valid_report_bytes = canonical_json(coverage_report)
            report_path.write_bytes(valid_report_bytes)
            report_hash = hashlib.sha256(report_path.read_bytes()).hexdigest()
            report_record = artifact_record(report_path, "coverage-report")
            manifest = build_aot_manifest(
                release_tag="original-native-26.11.1-t1",
                game_version="26.11.1",
                apk_sha256=apk_hash,
                game_library_sha256=game_hash,
                core_sha256=core_hash,
                translator_version="scarletnx-test",
                host_abi="snx-abi-18",
                os_name="Windows",
                arch="x64",
                cpu_baseline="x86-64+cx16",
                coverage={**coverage, "report_path": report_path.name, "report_sha256": report_hash},
                components=[record, report_record],
                signature={"algorithm": "ed25519", "key_id": "test", "value": base64.b64encode(b"s" * 64).decode()},
            )
            validate_aot_manifest(manifest, strict=True, signature_verifier=lambda payload, signature: payload and signature["key_id"] == "test")
            wrong_cpu = copy.deepcopy(manifest)
            wrong_cpu["cpu_baseline"] = "x86-64-v1"
            with self.assertRaisesRegex(R10Error, "pinned CPU baseline"):
                validate_aot_manifest(wrong_cpu, strict=True,
                                      signature_verifier=lambda payload, signature: True)
            (root / "manifest.json").write_bytes(canonical_json(manifest))
            verifier = lambda payload, signature: payload and signature["key_id"] == "test"
            self.assertEqual(verify_aot_directory(root / "manifest.json", strict=True,
                                                  signature_verifier=verifier)["release_tag"], manifest["release_tag"])
            component.unlink()
            self.assertEqual(verify_aot_directory(root / "manifest.json", strict=True,
                                                  signature_verifier=verifier, verify_components=False)["release_tag"],
                             manifest["release_tag"])
            with self.assertRaisesRegex(R10Error, "require strict"):
                verify_aot_directory(root / "manifest.json", strict=False,
                                     signature_verifier=verifier, verify_components=False)
            component.write_bytes(b"aot")
            self.assertEqual(len(manifest_digest(manifest)), 64)

            empty_coverage = copy.deepcopy(manifest)
            empty_coverage["coverage"]["functions_total"] = 0
            empty_coverage["coverage"]["functions_aot"] = 0
            with self.assertRaisesRegex(R10Error, "coverage report is empty"):
                validate_aot_manifest(empty_coverage, strict=True,
                                      signature_verifier=lambda payload, signature: True)

            bad_report_hash = copy.deepcopy(manifest)
            report_component = next(item for item in bad_report_hash["components"]
                                    if item["component"] == "coverage-report")
            report_path.write_bytes(report_path.read_bytes() + b" ")
            report_record = artifact_record(report_path, "coverage-report")
            report_component.update(size=report_record["size"], sha256=report_record["sha256"])
            (root / "manifest.json").write_bytes(canonical_json(bad_report_hash))
            with self.assertRaisesRegex(R10Error, "coverage report integrity failure"):
                verify_aot_directory(root / "manifest.json", strict=True,
                                     signature_verifier=lambda payload, signature: True)

            # Restore the original bundle, then make its report disagree with the
            # component hashes while keeping every outer file hash internally valid.
            bad_component_report = copy.deepcopy(manifest)
            coverage_report["component_sha256"][record["component"]] = "0" * 64
            report_path.write_bytes(canonical_json(coverage_report))
            report_component = next(item for item in bad_component_report["components"]
                                    if item["component"] == "coverage-report")
            report_record = artifact_record(report_path, "coverage-report")
            report_component.update(size=report_record["size"], sha256=report_record["sha256"])
            bad_component_report["coverage"]["report_sha256"] = report_record["sha256"]
            (root / "manifest.json").write_bytes(canonical_json(bad_component_report))
            with self.assertRaisesRegex(R10Error, "component hashes do not match"):
                verify_aot_directory(root / "manifest.json", strict=True,
                                     signature_verifier=lambda payload, signature: True)

            report_path.write_bytes(valid_report_bytes)
            component.write_bytes(b"aot")
            (root / "manifest.json").write_bytes(canonical_json(manifest))
            component.write_bytes(b"changed")
            with self.assertRaises(R10Error):
                verify_aot_directory(root / "manifest.json", strict=True, signature_verifier=verifier)

    def test_atomic_component_update_preserves_previous_file_on_failure(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            destination = root / "installed"
            source.write_bytes(b"new")
            destination.write_bytes(b"old")
            atomic_install_component(source, destination, expected_size=3,
                                     expected_sha256=__import__("hashlib").sha256(b"new").hexdigest())
            self.assertEqual(destination.read_bytes(), b"new")
            with self.assertRaises(R10Error):
                atomic_install_component(source, destination, expected_size=4, expected_sha256="0" * 64)
            self.assertEqual(destination.read_bytes(), b"new")

    def test_atomic_component_replace_failure_keeps_installed_file(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            destination = root / "installed"
            source.write_bytes(b"new")
            destination.write_bytes(b"old")
            with patch("r10_runtime.os.replace", side_effect=OSError("simulated replace failure")):
                with self.assertRaises(OSError):
                    atomic_install_component(source, destination, expected_size=3,
                                             expected_sha256=__import__("hashlib").sha256(b"new").hexdigest())
            self.assertEqual(destination.read_bytes(), b"old")
            self.assertFalse(any(root.glob(".installed.*.part")))

    def test_diagnostics_redact_user_paths_and_credentials(self):
        text = redact_sensitive(r"Authorization: Bearer abc C:\Users\Alice\game /Users/Bob/cache")
        self.assertNotIn("abc", text)
        self.assertNotIn("Alice", text)
        self.assertNotIn("Bob", text)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            log = root / "startup.log"
            log.write_text("Authorization: Bearer abc\nC:\\Users\\Alice\\game\n", encoding="utf-8")
            log.write_text(log.read_text() + 'ConfigWriteString("UserID", "private-value")\n'
                           'https://user:passwd@example.org/?code=private-value\n'
                           'Authorization: Basic mycredential\n', encoding="utf-8")
            save = root / "pp.dat"
            save.write_bytes(b"private-save")
            archive = build_diagnostic_bundle(root / "diagnostics.zip", logs=[log, save],
                                              metadata={"path": r"C:\Users\Alice Brown\game", "token": "private-key"})
            self.assertTrue(archive.is_file())
            with ZipFile(archive) as z:
                self.assertCountEqual(z.namelist(), ["log-1.txt", "metadata.json"])
                data = b"".join(z.read(name) for name in z.namelist())
                for marker in (b"Alice", b"Brown", b"private-", b"passwd", b"mycredential"):
                    self.assertNotIn(marker, data)

    def test_stage_logger_records_success_and_failure_without_blank_lines(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "startup.log"
            with StartupStageLogger(path) as logger:
                stage = logger.begin("AOT component validation")
                logger.end(stage)
                failed = logger.begin("constructor 40")
                logger.end(failed, error="C:\\Users\\Alice\\bad")
            lines = path.read_text(encoding="utf-8").splitlines()
            self.assertEqual(len(lines), 4)
            self.assertTrue(all(line.strip() for line in lines))
            self.assertIn("<user>", path.read_text(encoding="utf-8"))

    def test_platform_startup_diagnostics_capture_environment_stages_and_telemetry(self):
        root = Path(__file__).parent
        windows = (root / "window.c").read_text(encoding="utf-8")
        self.assertIn("environment=cpu_model:%s", windows)
        self.assertIn("GetProcessMemoryInfo", windows)
        self.assertIn("PF_AVX2_INSTRUCTIONS_AVAILABLE", windows)
        self.assertIn("PF_ARM_V8_INSTRUCTIONS_AVAILABLE", windows)
        self.assertIn("GetDiskFreeSpaceExW", windows)
        self.assertIn('log_file_metadata("apk"', windows)
        self.assertIn('log_file_metadata("obb"', windows)
        self.assertIn('stage_begin("08-translation-runtime")', windows)
        self.assertIn('stage=14-first-frame status=ok', windows)
        self.assertIn("telemetry=runtime", windows)
        self.assertIn("if (w == 2) log_runtime_resources();", windows)
        self.assertIn("KillTimer(hwnd, 2);", windows.split("case WM_DESTROY:", 1)[1])
        startup_poll = windows.split("static void update_startup(HWND hwnd)", 1)[1].split("static void client_to_game", 1)[0]
        self.assertNotIn("KillTimer(hwnd, 2);", startup_poll)
        installer = (root / "installer/launch.c").read_text(encoding="utf-8")
        self.assertIn("shuttle_diagnostic_log_directory", installer)
        self.assertIn("diagnostic_directory", installer)
        self.assertIn("memory.ullTotalPhys <= (8ull << 30)", installer)
        self.assertIn('L"automatic-low-memory"', installer)
        self.assertIn('L"stored-setting"', installer)
        self.assertIn('L"environment-override"', installer)
        consent_ui = (root / "consent-ui/shuttle-launcher.cpp").read_text(encoding="utf-8")
        self.assertIn('"performance-profile", profile', consent_ui)
        self.assertIn('"installer-download-progress"', consent_ui)
        self.assertIn("launcher_log_path(L\"shuttle-launcher.log\")", consent_ui)
        diagnostics = (root / "installer/diagnostics.h").read_text(encoding="utf-8")
        self.assertIn("LOCALAPPDATA", diagnostics)

        mac = (root / "macos/window.m").read_text(encoding="utf-8")
        launcher = (root / "macos/launcher.m").read_text(encoding="utf-8")
        consent = (root / "consent-ui/shuttle-launcher.cpp").read_text(encoding="utf-8")
        self.assertIn("shuttle_diagnostic_stage_begin", mac)
        self.assertIn("process_peak_rss_mib", mac)
        self.assertIn('shuttle_diagnostic_event("14-first-frame"', mac)
        self.assertIn('"19-installer-download"', launcher)
        self.assertIn('"http_status=%ld', launcher)
        self.assertIn('"network-request"', consent)
        self.assertIn('win32_error=%lu', consent)
        self.assertNotIn('launcher_log("network-request", url', consent)

    def test_release_signature_requires_real_verifier(self):
        manifest = {
            "schema": 1,
            "generated_at": 1,
            "releases": [],
            "signature": {
                "algorithm": "ed25519",
                "key_id": "release-test",
                "value": base64.b64encode(b"x" * 64).decode(),
            },
        }
        with self.assertRaises(R10Error):
            validate_release_signature(manifest)
        validate_release_signature(
            manifest,
            signature_verifier=lambda payload, signature: hashlib.sha256(payload).digest() and
            signature["key_id"] == "release-test",
        )

    def test_resumable_download_uses_range_and_retains_partial(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            target = b"0123456789" * 100
            partial = root / "artifact.part"
            partial.write_bytes(target[:137])
            calls = []

            class Response:
                status = 206

                def read(self, size):
                    if self.done:
                        return b""
                    self.done = True
                    return target[137:]

                done = False

            def opener(request, timeout):
                calls.append(dict(request.header_items()))
                return Response()

            result = download_resumable(
                "https://example.test/artifact",
                partial,
                expected_size=len(target),
                expected_sha256=hashlib.sha256(target).hexdigest(),
                opener=opener,
            )
            self.assertEqual(result, partial)
            self.assertEqual(partial.read_bytes(), target)
            self.assertEqual(calls[0].get("Range"), "bytes=137-")


if __name__ == "__main__":
    unittest.main()
