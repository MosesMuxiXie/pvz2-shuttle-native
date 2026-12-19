"""Production bridge tests using a disposable log directory and no live service."""
import gzip
import io
import json
import os
from pathlib import Path
import subprocess
import tarfile
import tempfile
import time
import unittest

from collect_aot_faults import collect

ROOT = Path(__file__).resolve().parent
BUILD = Path(os.getenv("SHUTTLE_BUILD_DIR", ROOT / "build")).resolve()
CLANG = Path(os.getenv("SHUTTLE_CLANG64", BUILD / "msys/clang64")) / "bin/clang.exe"
RUNTIME = BUILD / "Reflourished-Darwin-9e78183476ededd1f14e5ae83b96f906c4d1052f/runtime"
DRIVER = RUNTIME / "src/translation-layer-next"


class FaultCollectorTests(unittest.TestCase):
    def test_only_resolved_aligned_offsets_leave_the_log(self):
        first = ["private AOT image libPVZ2.so base=0x5a00001e4000",
                 "AOT-003: unit pc=0x5a0001d2787c count=1 accountId=secret",
                 "AOT-003: unit pc=0x5a0001d2787c count=1",
                 "AOT-003: unit pc=0x5a0001d2787d count=1",
                 "SHUTTLE diagnostics-2 session started",
                 "AOT-003: unit pc=0x5a0001d2787c count=1"]
        result = collect([first, first[1:2]], {"libPVZ2.so": (0x1000, 0x2200000)})
        self.assertEqual(result["unmapped"], 3)
        self.assertEqual(result["faults"], [dict(module="libPVZ2.so", offset="0x1b4387c", hits=2)])
        self.assertNotIn("secret", json.dumps(result))


@unittest.skipUnless(os.name == "nt" and CLANG.exists() and (DRIVER / "yyjson.c").exists(),
                     "requires the prepared Windows host build")
class NativeTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        def cleanup():
            # The watcher exits just after its parent. Windows can still have
            # the executable mapped while the final process handle closes.
            for _ in range(100):
                try:
                    tmp.cleanup()
                    return
                except PermissionError:
                    time.sleep(.05)
            tmp.cleanup()
        self.addCleanup(cleanup)
        self.tmp = Path(tmp.name)
        self.env = {k: v for k, v in os.environ.items() if not k.startswith(("TL_", "SHUTTLE_"))}

    def build(self, code, *extra):
        exe = self.tmp / "probe.exe"
        src = self.tmp / "test.c"
        src.write_text(code, encoding="utf-8")
        subprocess.run([CLANG, "-std=gnu11", "-D_WIN32_WINNT=0x0A00", "-static",
                        "-I", ROOT, "-I", DRIVER, "-I", RUNTIME / "win",
                        src, *extra, "-o", exe], check=True)
        return exe

    def test_unexpected_exit_and_normal_relaunch(self):
        exe = self.build(r'''
#include "shuttle-session.h"
#include <windows.h>
#include <string.h>
#include <assert.h>
int main(int argc, char **argv) {
    if (argc == 3 && !strcmp(argv[1], "--watch-session")) return shuttle_watch(argv[2]);
    shuttle_session_start(NULL);
    assert(!shuttle_diagnostic_line("ConfigWriteString private"));
    assert(!shuttle_diagnostic_line("Authorization: Bearer private"));
    assert(!shuttle_diagnostic_line("https://invalid.example/?token=private"));
    shuttle_memory_profile(1);
    assert(shuttle_texture_budget() == 2097152);
    shuttle_texture(5, 4194304);
    shuttle_texture(5, 1048576);
    shuttle_texture(5, 0);
    if (argc > 1) {
        Sleep(1000);
        TerminateProcess(GetCurrentProcess(), 42);
    }
    shuttle_session_end(0);
    return 0;
}
''', ROOT / "shuttle-session.c", "-lbcrypt", "-lpsapi")
        state = self.tmp / "shuttle-last-session.json"
        result = subprocess.run([exe, "abort"], cwd=self.tmp, env=self.env, timeout=10)
        self.assertEqual(result.returncode, 42)
        for _ in range(100):
            try:
                if json.loads(state.read_bytes())["state"] == "abnormal":
                    break
            except PermissionError:
                # MoveFileExW can deny opens during the watcher's atomic swap.
                pass
            time.sleep(.05)
        self.assertEqual(json.loads(state.read_bytes())["reason"], "SYS-002")
        self.assertIn("monitor_exit=42", (self.tmp / "shuttle-crash.log").read_text())
        state.write_text('{"pid":1,"state":"running","snapshot":"rss_mib=223"}')
        subprocess.run([exe], cwd=self.tmp, env=self.env, check=True)
        data = json.loads(state.read_bytes())
        self.assertEqual(data["state"], "ended")
        self.assertIn("textures=0 texture_mib=0", data["snapshot"])
        self.assertIn("rss_mib=223", (self.tmp / "shuttle-crash.log").read_text())
        for path in self.tmp.glob("shuttle-*"):
            self.assertNotIn(b"private", path.read_bytes())

    def test_windows_cache_and_ten_transport_recoveries(self):
        exe = self.build((ROOT / "tests/t3-network.c").read_text(),
                         DRIVER / "yyjson.c", "-lz", "-lwinhttp")
        subprocess.run([exe], cwd=self.tmp, env=self.env, timeout=20, check=True)

    def test_archives_and_wrong_responses(self):
        exe = self.build(r'''
#include "shuttle-content.h"
int main(int argc, char **argv) {
    unsigned char body[65536];
    FILE *in = fopen("body", "rb");
    size_t n = fread(body, 1, sizeof body, in);
    fclose(in);
    return shuttle_valid(argv[1], argv[2], body, n) ? 0 : 1;
}
''', DRIVER / "yyjson.c", "-lz")
        archive = io.BytesIO()
        with tarfile.open(fileobj=archive, mode="w") as tar:
            entry = tarfile.TarInfo("levels/example.json")
            entry.size = 2
            tar.addfile(entry, io.BytesIO(b"{}"))
        raw = archive.getvalue()
        packed = gzip.compress(raw)
        for body, valid in [(raw, True), (packed, True), (raw[:1536], False),
                            (raw[:1] + b"!" + raw[2:], False), (packed[:-1], False),
                            (packed + b"x", False), (bytes(10240), False), (b"<html>", False)]:
            (self.tmp / "body").write_bytes(body)
            rc = subprocess.run([exe, "main.tar.26.11", "application/octet-stream"], cwd=self.tmp)
            self.assertEqual(rc.returncode, 0 if valid else 1)
        for body, mime in [(b"{}", "application/json"), (b'{"version":"26.11"}', "application/json"),
                           (b'{"objects":[{"objclass":"CDNConfigData"}]}', "application/json"),
                           (b'{"success":false,"resources":[1]}', "application/json"), (b'{"version":"26.11"}', "text/html"),
                           (b'{"code":500,"message":"error"}', "application/json"),
                           (b"not-json", "text/plain")]:
            (self.tmp / "body").write_bytes(body)
            rc = subprocess.run([exe, "forceupdateconfig.json", mime], cwd=self.tmp)
            self.assertEqual(rc.returncode, 1)
