"""Windows x64 acceptance tools. Run locally with the stdio transport only."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import ctypes
from ctypes import wintypes
import io
import json
import msvcrt
import os
from pathlib import Path
import re
import shutil
import threading
import time
from typing import Literal
import uuid

from mcp.server.fastmcp import FastMCP, Image
from PIL import Image as Bitmap, ImageChops, ImageStat
import win32con as wc
import win32event as we
import win32gui as wg
import win32process as wp
import win32service as ws

from aot_contract import validate_bundle
from inputs import OBB, verify
from r10_runtime import sha256_file

ROOT = Path(__file__).resolve().parent / "build/t3/playtest"
ANDROID = Path("sdcard/Android")
DATA = ANDROID / "data/com.ea.game.pvz2_shu/files/No_Backup"
EXPANSION = ANDROID / "obb/com.ea.game.pvz2_shu" / OBB[0]
FAULT = re.compile(r"AOT-00[123]|undefined instruction|guest.fault|MEM-002|\bfatal\b|"
                   r"\(compiled\)|x64: translating |cache-only mode: required|shuttle: startup failed", re.I)
EVENTS = re.compile(r"cache-only mode enabled|AOT indirect mode=cache-only covered=\d+/\d+|"
                    r"first frame presented|its save is loaded|AGE_GATE_SHOWN|NOTICE_SHOWN|"
                    r"stage=\d+-[\w-]+ status=[\w-]+")
server = FastMCP("shuttle-acceptance")
sessions = {}
lock = threading.RLock()


class ThreadState(ctypes.Structure):
    _fields_ = [("size", wintypes.DWORD), ("flags", wintypes.DWORD)] + [
        (name, wintypes.HWND) for name in ("active", "focus", "capture", "menu", "move", "caret")
    ] + [("rect", wintypes.RECT)]


def window_for(desktop, pid, thread, focused=True):
    matches = []
    for handle in desktop.EnumDesktopWindows():
        hwnd = int(handle)
        if not wg.IsWindowVisible(hwnd):
            continue
        cls = wg.GetClassName(hwnd)
        if wp.GetWindowThreadProcessId(hwnd) == [thread, pid] and cls == "ShuttleNative26":
            matches.append(hwnd)
        elif focused and cls not in ("UAC_InputIndicatorOverlayWnd", "UAC Input Indicator"):
            raise ValueError("unexpected window")
    if len(matches) != 1:
        raise ValueError("game window unavailable")
    hwnd = matches[0]
    info = ThreadState()
    info.size = ctypes.sizeof(info)
    if focused and (wg.IsIconic(hwnd) or not ctypes.windll.user32.GetGUIThreadInfo(thread, ctypes.byref(info))
                    or info.active != hwnd or info.focus != hwnd or info.menu):
        raise ValueError("focus lost or overlay visible")
    return hwnd


def visual_delta(a, b):
    return ImageStat.Stat(ImageChops.difference(a.resize((64, 36)), b.resize((64, 36)))).mean[0]


def copy_fixture(source, data):
    for relative in (DATA, Path("config/pvz2-config")):
        src = source / relative
        dest = data / relative
        if not src.resolve().is_relative_to(source) or not src.exists():
            raise ValueError("incomplete test profile")
        dest.parent.mkdir(parents=True, exist_ok=True)
        if src.is_dir():
            if any(p.is_symlink() or p.is_junction() for p in src.rglob("*")):
                raise ValueError("test fixture must not include links")
            shutil.copytree(src, dest)
        else:
            shutil.copyfile(src, dest)


class Session:
    def __init__(self, install, fixture, network, low_memory=False):
        self.id = uuid.uuid4().hex
        self.root = ROOT / self.id
        self.network = network
        self.low_memory = low_memory
        self.runs = []
        self.job = {}
        self.worker = None
        self.process = None
        self.session_lock = threading.RLock()
        self.root.mkdir(parents=True)
        for pattern in ("*.dll", "shuttle-window.exe", "shuttle.apk"):
            for file in install.glob(pattern):
                shutil.copyfile(file, self.root / file.name)
        data = self.root / "game-data"
        (data / EXPANSION.parent).mkdir(parents=True)
        shutil.copyfile(install / "game-data" / EXPANSION, data / EXPANSION)
        shutil.copytree(install / "game-data/aot", data / "aot")
        if fixture:
            copy_fixture(fixture, data)
        self.launch()

    def launch(self):
        data = self.root / "game-data"
        verify(self.root / "shuttle.apk", data / EXPANSION)
        host = self.root / "shuttle-window.exe"
        validate_bundle(data / "aot/manifest.json", "Windows-x64", host)
        self.frames = self.root / f"run-{len(self.runs)+1}"
        self.frames.mkdir()
        self.log = self.frames / "startup.log"
        self.last = self.receipt = None
        self.cursor = 0
        self._log_tick = self._log_state = None
        self.began = time.monotonic()
        name = "Shuttle-" + uuid.uuid4().hex
        self.desktop = ws.CreateDesktop(name, 0, wc.GENERIC_ALL, None)
        # GetGUIThreadInfo needs the caller on the same desktop. This worker
        # never changes the input desktop or attaches to another process.
        self.inspector = ThreadPoolExecutor(max_workers=1, initializer=self.desktop.SetThreadDesktop)
        env = {key: value for key, value in os.environ.items()
               if not key.upper().startswith(("SHUTTLE_", "TL_", "WEBVIEW2_"))}
        env.update(SHUTTLE_AOT_DIR="game-data/aot", SHUTTLE_AOT_STRICT="1",
                   TL_X64_CACHE_ONLY="1", TL_X64_OPT="0", TL_X64_JOBS="5",
                   SHUTTLE_FRAME_DIR=self.frames.name, SHUTTLE_LATEST_FRAME="1",
                   WEBVIEW2_USER_DATA_FOLDER=str(data / "cache/consent-webview2"))
        if self.low_memory:
            env.update(SHUTTLE_LOW_MEMORY="1", SHUTTLE_FPS_LIMIT="30", SHUTTLE_HIGH_RESOLUTION="0")
        if self.network == "offline":
            env["TL_PVZ2_CDN"] = "offline"
        info = wp.STARTUPINFO()
        info.lpDesktop = name
        info.dwFlags = wc.STARTF_USESTDHANDLES | wc.STARTF_USESHOWWINDOW
        info.wShowWindow = wc.SW_SHOW
        with self.log.open("xb") as stream, open(os.devnull, "rb") as empty:
            info.hStdOutput = info.hStdError = msvcrt.get_osfhandle(stream.fileno())
            info.hStdInput = msvcrt.get_osfhandle(empty.fileno())
            for handle in (info.hStdInput, info.hStdOutput):
                os.set_handle_inheritable(handle, True)
            self.process, thread, self.pid, self.tid = wp.CreateProcess(
                str(host), "shuttle-window.exe shuttle.apk game-data libEGL.dll libGLESv2.dll",
                None, None, True, wc.CREATE_NO_WINDOW, env, str(self.root), info)
            thread.Close()

    def status(self, consume=False):
        # An input drag rechecks the window at each step. Scan an unchanged
        # multi-MiB log only once, but always observe process termination.
        stat = self.log.stat()
        tick = (stat.st_size, stat.st_mtime_ns)
        if tick != getattr(self, "_log_tick", None):
            text = self.log.read_text(encoding="utf8", errors="replace")
            self._log_state = (text, FAULT.search(text), "AGE_GATE_SHOWN" in text or "NOTICE_SHOWN" in text,
                               "its save is loaded" in text, "first frame presented" in text)
            self._log_tick = tick
        text, fault, blocked, loaded, first_frame = self._log_state
        exited = we.WaitForSingleObject(self.process, 0) != wc.WAIT_TIMEOUT
        phase = ("failed" if fault else "exited" if exited else "declaration" if blocked else
                 "loaded" if loaded else "frame" if first_frame else "starting")
        events = EVENTS.findall(text[self.cursor:])
        if consume:
            self.cursor = len(text)
        return dict(session=self.id, phase=phase, events=events, elapsed=round(time.monotonic()-self.began, 2),
                    loaded=loaded, first_error=fault[0] if fault else "unexpected exit" if exited else None,
                    exit_code=wp.GetExitCodeProcess(self.process) if exited else None, job=self.job.copy())

    def window(self):
        state = self.status()
        if state["phase"] not in ("frame", "loaded"):
            raise ValueError(state["first_error"] or state["phase"])
        return self.inspector.submit(window_for, self.desktop, self.pid, self.tid).result()

    def capture(self, timeout=3):
        deadline = time.monotonic() + timeout
        current = self.frames / "latest.bmp"
        saved = self.frames / "sample.bmp"
        # Win32 rename does not replace the old destination. Consume it and
        # wait for a new swap, even after a long period without an observer.
        with_old = current.exists()
        while time.monotonic() < deadline:
            self.window()
            try:
                current.replace(saved)
                if with_old:
                    with_old = False
                    continue
                number = int((self.frames / "count").read_text())
                frame = Bitmap.open(saved).convert("RGB")
            except (OSError, ValueError):
                time.sleep(.06)
                continue
            if frame.size != (1280, 720):
                raise ValueError("unexpected frame")
            if frame.convert("L").getextrema()[1] < 12:
                raise ValueError("black frame")
            self.window()
            return number, frame
        raise ValueError("frame timed out")

    def observe(self):
        state = self.status(True)
        if state["phase"] in ("loaded", "frame"):
            try:
                number, frame = self.capture()
            except ValueError as exc:
                self.receipt = None
                return dict(state, paused=str(exc)), None
            self.last = frame
            self.receipt = uuid.uuid4().hex
            self.seen = time.monotonic()
            state.update(frame=number, observation=self.receipt, surface="game")
            return state, frame
        return dict(state, surface="overlay" if state["phase"] == "declaration" else "unavailable"), None

    def act(self, observation, action, x=0, y=0, end_x=0, end_y=0):
        if not observation or observation != self.receipt or time.monotonic()-self.seen > 20:
            raise ValueError("expired observation")
        self.receipt = None
        if any(not 0 <= a < limit for a, limit in ((x,1280), (y,720), (end_x,1280), (end_y,720))):
            raise ValueError("outside game")
        number, fresh = self.capture()
        if visual_delta(self.last, fresh) > 18:
            raise ValueError("scene changed")
        hwnd = self.window()
        _, _, width, height = wg.GetClientRect(hwnd)

        def post(msg, key, position):
            if self.window() != hwnd:
                raise ValueError("window changed")
            wg.PostMessage(hwnd, msg, key, position)

        def point(a, b):
            return int(a * width / 1280) | (int(b * height / 720) << 16)

        if action in ("back", "enter"):
            key = wc.VK_ESCAPE if action == "back" else wc.VK_RETURN
            post(wc.WM_KEYDOWN, key, 1)
            post(wc.WM_KEYUP, key, 0xc0000001)
        elif action in ("click", "drag"):
            position = point(x,y)
            post(wc.WM_LBUTTONDOWN, wc.MK_LBUTTON, position)
            try:
                time.sleep(.07)
                if action == "drag":
                    for i in range(1, 13):
                        position = point(x+(end_x-x)*i/12, y+(end_y-y)*i/12)
                        post(wc.WM_MOUSEMOVE, wc.MK_LBUTTON, position)
                        time.sleep(.025)
                post(wc.WM_LBUTTONUP, 0, position)
            except Exception:
                if window_for(self.desktop, self.pid, self.tid, False) == hwnd:
                    wg.PostMessage(hwnd, wc.WM_CANCELMODE, 0, 0)
                raise
        else:
            raise ValueError("unsupported input")
        with (self.frames / "actions.jsonl").open("a") as file:
            print(json.dumps(dict(frame=number, action=action, x=x, y=y, end_x=end_x, end_y=end_y)), file=file)
        return self.observe()

    def close(self):
        unexpected = we.WaitForSingleObject(self.process, 0) != wc.WAIT_TIMEOUT
        if not unexpected:
            hwnd = window_for(self.desktop, self.pid, self.tid, False)
            wg.PostMessage(hwnd, wc.WM_CLOSE, 0, 0)
            if we.WaitForSingleObject(self.process, 15000) == wc.WAIT_TIMEOUT:
                raise ValueError("normal exit timed out")
        state = self.status(True)
        if not unexpected and state["exit_code"] == 0 and state["first_error"] == "unexpected exit":
            state["first_error"] = None
        state.update(log_sha256=sha256_file(self.log)[1])
        self.runs.append(state)
        self.process.Close()
        self.process = None
        self.inspector.shutdown()
        self.desktop.CloseDesktop()
        (self.root / "runs.json").write_text(json.dumps(self.runs, indent=2))
        return state


def lookup(session, *, exclusive=False):
    instance = sessions.get(session)
    if not instance or instance.process is None:
        raise ValueError("unknown or closed session")
    if exclusive and instance.worker and instance.worker.is_alive():
        raise ValueError("scenario running")
    return instance


def content(result):
    state, frame = result
    blocks = [json.dumps(state)]
    if frame:
        data = io.BytesIO()
        frame.save(data, format="PNG")
        blocks.append(Image(data=data.getvalue(), format="png"))
    return blocks


@server.tool()
def shuttle_start(build: Literal["t3"] = "t3", arch: Literal["x64"] = "x64",
                  profile: Literal["empty","copy"] = "empty", network: Literal["offline","online"] = "offline",
                  low_memory: bool = False):
    """Start an isolated signed candidate. Only the operator can configure fixture and media paths."""
    if network == "online" and not args.allow_online:
        raise ValueError("online tests disabled")
    if profile == "copy" and not args.fixture:
        raise ValueError("no test copy configured")
    with lock:
        instance = Session(args.install, args.fixture if profile == "copy" else None, network, low_memory)
        sessions[instance.id] = instance
        return dict(session=instance.id, build=build, arch=arch, installer_sha256=args.digest, network=network)


@server.tool()
def shuttle_observe(session: str):
    """Return the game frame, observation receipt and sanitized diagnostics."""
    game = lookup(session, exclusive=True)
    with game.session_lock:
        return content(game.observe())


@server.tool()
def shuttle_act(session: str, observation: str, action: Literal["click","drag","back","enter"],
                x: int = 0, y: int = 0, end_x: int = 0, end_y: int = 0):
    """Act on a recent 1280x720 observation once and return a new observation."""
    game = lookup(session, exclusive=True)
    with game.session_lock:
        return content(game.act(observation, action, x, y, end_x, end_y))


@server.tool()
def shuttle_wait(session: str, until: Literal["frame","loaded","change","fault","job"] = "loaded", timeout: int = 30):
    """Wait up to 120 seconds for a phase, changed picture, failure or completed task."""
    game = lookup(session, exclusive=until == "change")
    deadline = time.monotonic() + min(120,max(0,timeout))
    while True:
        with game.session_lock:
            state = game.status()
        phase = state["phase"]
        if phase in ("failed", "exited", "declaration", until) or (until == "frame" and phase == "loaded"):
            with game.session_lock:
                return game.status(True)
        if until == "job" and (not game.worker or not game.worker.is_alive()):
            return game.status(True)
        if until == "change" and game.last and visual_delta(game.last, game.capture()[1]) > 12:
            return dict(game.status(True), changed=True)
        if time.monotonic() >= deadline:
            with game.session_lock:
                return dict(game.status(True), timed_out=True)
        time.sleep(.2)


@server.tool()
def shuttle_restart(session: str):
    """Exit normally and relaunch with the same isolated progress."""
    game = lookup(session, exclusive=True)
    with game.session_lock:
        state = game.close()
        if state["first_error"]:
            return state
        game.launch()
        return dict(game.status(), previous=state)


@server.tool()
def shuttle_finish(session: str):
    """Close normally, report each run and retain evidence on the local machine."""
    game = lookup(session, exclusive=True)
    with game.session_lock:
        game.close()
        sessions.pop(session)
        return dict(runs=game.runs, takeovers=0)


def run_steps(game):
    try:
        from shuttle_scenario import first_level
        first_level(game)
    except Exception as exc:
        game.job.update(status="paused", reason=str(exc) if isinstance(exc, ValueError) else type(exc).__name__)


@server.tool()
def shuttle_run_scenario(session: str, scenario: Literal["offline-first-level"] = "offline-first-level"):
    """Play day one and verify day two after restart, using only observed UI."""
    game = lookup(session, exclusive=True)
    if game.network != "offline":
        raise ValueError("offline session required")
    with game.session_lock:
        game.job = dict(id=uuid.uuid4().hex, scenario=scenario, status="running")
        game.worker = threading.Thread(target=run_steps, args=(game,), daemon=True)
        game.worker.start()
        return game.job.copy()


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--install", required=True, type=Path)
    parser.add_argument("--media", required=True, type=Path)
    parser.add_argument("--fixture", type=Path)
    parser.add_argument("--allow-online", action="store_true")
    args = parser.parse_args()
    args.install = args.install.resolve()
    if args.fixture:
        args.fixture = args.fixture.resolve()
    args.digest = sha256_file(args.media)[1]
    try:
        server.run(transport="stdio")
    finally:
        for instance in list(sessions.values()):
            if instance.process:
                instance.close()
