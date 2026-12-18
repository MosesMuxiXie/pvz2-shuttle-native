"""Visual checkpoints for the Windows x64 offline tutorial at 1280×720."""
import time
from PIL import ImageStat


def matches(frame, box, color, tolerance=18):
    actual = ImageStat.Stat(frame.crop(box)).mean
    return max(abs(x - y) for x, y in zip(actual, bytes.fromhex(color))) <= tolerance


def scene(frame):
    # Calibrated on the Chinese 26.11.1 client. Check independent regions
    # before each input, including the UI anchors around the moving lawn.
    if matches(frame, (294, 280, 346, 302), "7c5bbb") and matches(frame, (277, 111, 352, 150), "70ac23"):
        return "sunflower"
    if matches(frame, (285, 316, 350, 339), "7a51c1") and matches(frame, (12, 45, 52, 70), "79bed5", 28):
        return "menu"
    if not matches(frame, (285, 316, 350, 339), "6c674a"):
        return None
    if (matches(frame, (162, 115, 186, 158), "7c706f") and
            matches(frame, (277, 111, 352, 150), "638138", 20) and
            matches(frame, (565, 10, 595, 32), "90a96a")):
        return "day-two"
    if not matches(frame, (12, 80, 51, 104), "9d9278"):
        return None
    if matches(frame, (565, 10, 595, 32), "828279", 13):
        if matches(frame, (12, 45, 52, 70), "a3c048"):
            if matches(frame, (220, 167, 248, 199), "668337", 10):
                return "first-plant"
            if matches(frame, (220, 167, 248, 199), "72a132", 13):
                return "second-plant"
        if matches(frame, (12, 45, 52, 70), "3d4317", 38):
            return "collect"
    if matches(frame, (565, 10, 595, 32), "90a96a"):
        if (matches(frame, (404, 115, 447, 140), "8d7b3d", 14) and
                matches(frame, (252, 249, 416, 284), "a57b43")):
            return "reward"
        return "battle"
    return None


def sun_position(frame):
    # Only collect falling suns in the one-lane tutorial. Wait for the
    # stationary part of the trajectory to avoid clicking behind a sun.
    pixels = frame.load()
    points = [(x, y) for y in range(142, 307, 2) for x in range(215, 615, 2)
              if pixels[x, y][0] > 245 and pixels[x, y][1] > 223 and pixels[x, y][2] < 100]
    if not 16 < len(points) < 110:
        return None
    xs, ys = zip(*points)
    if max(xs) - min(xs) > 35 or max(ys) - min(ys) > 35:
        return None
    return round(sum(xs) / len(xs)), round(sum(ys) / len(ys))


def first_level(game):
    def wait_for(label, timeout=90):
        game.job.update(label=label)
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if game.status()["phase"] in ("starting", "frame"):
                time.sleep(.25)
                continue
            state, frame = game.observe()
            # Loading fades can contain a few black frames. Keep input
            # paused until a fresh, recognized checkpoint or the deadline.
            if state.get("paused") == "black frame":
                time.sleep(.25)
                continue
            if state["phase"] in ("declaration", "failed", "exited") or state.get("paused"):
                raise ValueError(state.get("paused") or state["phase"])
            if frame:
                small = frame.resize((640, 360))
                found = scene(small)
                if found == label:
                    frame.save(game.frames / f"{label}.png")
                    return state["observation"]
                if label == "second-plant" and found == "collect":
                    pos = sun_position(small)
                    if pos:
                        x, y = pos
                        do(state["observation"], "click", 2*x, 2*y)
                if found in ("menu", "day-two", "sunflower") and found not in permitted.get(label, ()):
                    raise ValueError("unexpected scene " + found)
            time.sleep(.2)
        raise ValueError("scene timeout")

    def do(receipt, *action):
        state, _ = game.act(receipt, *action)
        if state.get("paused") or state["first_error"]:
            raise ValueError("paused after input")

    def enter_first_stage(timeout=90):
        game.job.update(label="first-plant")
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            state, frame = game.observe()
            if state["phase"] in ("starting", "frame") or state.get("paused") == "black frame":
                time.sleep(.25)
                continue
            if state["phase"] in ("declaration", "failed", "exited") or state.get("paused"):
                raise ValueError(state.get("paused") or state["phase"])
            if frame:
                small = frame.resize((640, 360))
                found = scene(small)
                if found == "first-plant":
                    frame.save(game.frames / "first-plant.png")
                    return state["observation"]
                if found == "menu":
                    do(state["observation"], "click", 640, 656)
                    return wait_for("first-plant", max(1, deadline - time.monotonic()))
                if found in ("day-two", "sunflower"):
                    raise ValueError("unexpected initial scene " + found)
            time.sleep(.2)
        raise ValueError("scene timeout")

    permitted = {"day-two": ("sunflower", "menu")}
    do(enter_first_stage(), "drag", 70, 114, 470, 364)
    do(wait_for("second-plant", 120), "drag", 68, 112, 562, 368)
    wait_for("battle")
    do(wait_for("reward", 180), "click", 850, 262)
    do(wait_for("sunflower"), "click", 640, 584)
    wait_for("day-two")
    game.job.update(label="restart")
    with game.session_lock:
        if game.close()["first_error"]:
            raise ValueError("exit failed")
        game.launch()
    do(wait_for("menu"), "click", 640, 656)
    wait_for("day-two")
    if not game.status()["loaded"]:
        raise ValueError("missing save-load event")
    game.job.update(reloaded=True, status="finished")
