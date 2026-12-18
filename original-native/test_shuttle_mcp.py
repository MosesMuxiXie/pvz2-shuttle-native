"""Run on the Windows acceptance machine with the optional MCP dependencies."""
import sys
import time
import tempfile
from pathlib import Path
import unittest
from unittest.mock import Mock, patch

if sys.platform == "win32":
    try:
        import shuttle_mcp as m
    except ImportError as exc:
        if exc.name not in {"mcp", "win32service", "win32event", "win32con", "PIL"}:
            raise
        m = None
else:
    m = None


@unittest.skipUnless(m, "requires Windows, pywin32, Pillow and MCP")
class AcceptanceTests(unittest.TestCase):
    def setUp(self):
        self.game = m.Session.__new__(m.Session)
        self.game.id = "fixture"
        self.game.receipt = "current"
        self.game.seen = time.monotonic()
        self.game.worker = None
        self.game.process = Mock()
        self.game.job = {}
        self.game.cursor = 0
        self.game.began = time.monotonic()
        self.game.capture = Mock()

    def test_session_receipt_and_background_job_are_exclusive(self):
        with patch.dict(m.sessions, {"one": self.game}, clear=True):
            with self.assertRaises(ValueError):
                m.lookup("two")
            self.game.worker = Mock()
            self.game.worker.is_alive.return_value = True
            with self.assertRaises(ValueError):
                m.lookup("one", exclusive=True)
            self.assertIs(m.lookup("one"), self.game)
        for token in ("", "previous", None):
            with self.assertRaisesRegex(ValueError, "expired"):
                self.game.act(token, "click")
        self.game.seen -= 21
        with self.assertRaisesRegex(ValueError, "expired"):
            self.game.act("current", "drag")
        self.game.capture.assert_not_called()

    def test_foreign_window_and_modal_dialog_block_input(self):
        desktop = Mock()
        desktop.EnumDesktopWindows.return_value = [7]
        with patch.object(m.wg, "IsWindowVisible", return_value=True), \
                patch.object(m.wp, "GetWindowThreadProcessId", return_value=[123, 456]), \
                patch.object(m.wg, "GetClassName", return_value="ShuttleNative26") as cls:
            for pid, tid in ((455, 123), (456, 124)):
                with self.assertRaises(ValueError):
                    m.window_for(desktop, pid, tid)
            self.assertEqual(m.window_for(desktop, 456, 123, False), 7)
            cls.return_value = "#32770"
            with self.assertRaises(ValueError):
                m.window_for(desktop, 456, 123)

    def test_declarations_faults_and_late_failures(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(m.we, "WaitForSingleObject", return_value=258):
            self.game.log = Path(tmp) / "run.log"
            for marker in ("AGE_GATE_SHOWN", "NOTICE_SHOWN", "AOT-001", "AOT-002", "AOT-003",
                           "undefined instruction", "guest_fault_after_startup", "fatal", "(compiled)",
                           "x64: translating "):
                self.game.log.write_text("its save is loaded\nprivate path\n" + marker)
                state, frame = self.game.observe()
                self.assertIsNone(frame)
                self.assertIn(state["phase"], ("declaration", "failed"))
                self.assertNotIn("private", str(state))
                with self.assertRaises(ValueError):
                    self.game.window()
                self.game.cursor = 0
        self.game.capture.assert_not_called()

    def test_moving_scene_or_offscreen_point_invalidates_click(self):
        with self.assertRaisesRegex(ValueError, "outside"):
            self.game.act("current", "click", 1280, 200)
        self.game.receipt = "new"
        self.game.last = m.Bitmap.new("RGB", (640,360), "white")
        self.game.capture.return_value = (12, m.Bitmap.new("RGB", (640,360), "black"))
        with self.assertRaisesRegex(ValueError, "scene changed"):
            self.game.act("new", "click")
        self.assertIsNone(self.game.receipt)

    def test_fixture_is_copied_and_not_shared(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            data = root / "fixture"
            (data / m.DATA).mkdir(parents=True)
            (data / "config").mkdir()
            for relative in (m.DATA / "pp.dat", Path("config/pvz2-config")):
                (data / relative).write_bytes(b"test")
            for name in ("first", "second"):
                m.copy_fixture(data, root / name)
            (root / "first" / m.DATA / "pp.dat").write_bytes(b"changed")
            for name in ("fixture", "second"):
                self.assertEqual((root / name / m.DATA / "pp.dat").read_bytes(), b"test")
