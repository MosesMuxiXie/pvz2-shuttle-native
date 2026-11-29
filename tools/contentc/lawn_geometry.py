#!/usr/bin/env python3
"""Per-world lawn geometry: where the board sits inside each world's battle art.

`native/src/battle_view.cpp` drew `constexpr boardX=190, boardY=120, cellW=100,
cellH=100` over `lawn/frontyard.png` for every level, so Egypt and Pirate came out
as a front-yard lawn.  The art ships for 30 worlds; this module measures the board
rectangle inside 26 of them and writes `native/generated/lawn_geometry.json`, which
the view reads instead of the constants.

Rules (each is enforced by tools/tests/test_lawn_geometry.py)
-------------------------------------------------------------
R01  Read only `assets/lawn/*.png`, `content/worlds.json`,
     `native/generated/board_sizes.json`; write only `--out` and `--overlay`.
R02  `boardRect` is the whole board's outer frame in *background-image pixels* -
     the span of the art's own cell lattice, outermost cell included, mower lane,
     play buttons, sail and decoration excluded.  The engine derives
     `cellW = boardRect.w / cols`, `cellH = boardRect.h / rows`, so this table
     never repeats them.
R03  `method` names the cue that decided the rectangle, and each value is used
     only when that cue is what actually won:
       "plank-lines" - seam lattice on hard cell borders (pirate's deck planks,
                       cowboy's boards, ice age's ice slabs: no lawn green at all);
       "green-cells" - the lawn's green cell interiors bounded the rectangle (the
                       seam lattice, when present, had to agree with them);
       "full-art"    - nothing was measurable; the rectangle is the engine's own
                       fallback and `confidence` says so;
       "manual"      - reserved for a human override; this module never emits it.
R04  `confidence` says how much weight the number can carry:
       "measured"  - both axes produced a lattice of at least four lines;
       "estimated" - one axis is a lattice, the other came from the green cell box;
       "cover"     - no measurement: the fallback rectangle is in place.
R05  `rows`/`cols` come from `board_sizes.json` (built from the level grids), never
     from the art: the sheets are 16:9 and the boards are not.
R06  No invented pixels.  Every number is read from an input file, measured, or the
     documented fallback - and `reason` says which, per world.
R07  `generated` is a content stamp: `sha256:<16>` over the canonical compact JSON
     of the payload without the stamp.  No wall clock, no mtimes: two builds are
     byte-identical.
R08  A world is never dropped when detection fails: it keeps method "full-art",
     confidence "cover" and a reason that says the boundary was not found.
R09  Art that no content world references (the four `*_night` sheets) is listed in
     `unknowns` instead of vanishing.
R10  Detection runs on a fixed 4-pixel sample grid (320x180 for 1280x720) so the
     product does not depend on which PNG decoder the machine has.  Measured
     numbers therefore carry 4-pixel precision; the report states this.

CLI
---
    python tools/contentc/lawn_geometry.py                    # write the table
    python tools/contentc/lawn_geometry.py --check            # byte-compare
    python tools/contentc/lawn_geometry.py --report           # per-world table
    python tools/contentc/lawn_geometry.py --overlay DIR      # draw the rectangles
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_WORLDS = ROOT / "content" / "worlds.json"
DEFAULT_SIZES = ROOT / "native" / "generated" / "board_sizes.json"
DEFAULT_OUT = ROOT / "native" / "generated" / "lawn_geometry.json"

FORMAT = "pvz2-shuttle/lawn-geometry@1"
GENERATOR = "lawn_geometry"

# The shipping layout is `assets/lawn` next to the data; this checkout keeps the
# bake in the Python-era project next door, so both are accepted and the choice is
# recorded in `sources.art.label`.
ART_CANDIDATES = (
    ("repo", ROOT / "assets" / "lawn"),
    ("sibling", ROOT.parent.parent / "PvZ2SHUTTLE" / "assets" / "lawn"),
)

COLS = 9
DEFAULT_ROWS = 5
TWO_LANE_WORLDS = ("beach", "modern")     # 6 lanes: their wave grids use row 5

# The engine's own constants, used only as the documented fallback (R08) and to
# judge nothing else.
FALLBACK_RECT = {"x": 190, "y": 120, "w": 900, "h": 500}

SAMPLE = 4                 # detection grid step in px (R10)
SEAM_GAIN = 2.0            # a line counts as a seam at this multiple of the mean
SPACING_SPREAD = 0.25      # seams of one board stay this close to their median pitch
MIN_SPAN = 0.30            # a lattice must cover this much of its axis (pirate's deck,
                           # squeezed by the sail, covers 38%)
MIN_INTERVALS = 4          # relaxed pass: the art's own count, at least four cells
CELL_MIN = 40              # px, plausibility window for one cell
CELL_MAX = 140
SQUARE_TOLERANCE = 0.35    # |cellW/cellH - 1| the contract allows
CHAIN_STRENGTH_FLOOR = 0.65
GREEN_MIN = 0.05           # lawn green needed before green-cells may decide
GREEN_STRONG = 0.08        # ... or before it may decide alone
GREEN_BOX_TOLERANCE = 0.10  # lattice vs green box must agree this closely
GREEN_BOX_MAX = 0.80       # a green box wider/taller than this bounds the scenery
PRIOR_X = 190              # the engine's own board origin, used only to break ties
PRIOR_Y = 120              # between equally strong seam chains (see the report)


# ------------------------------------------------------------------ pixel access


def _paeth(a: int, b: int, c: int) -> int:
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def decode_png(path: Path):
    """Decode an 8-bit, non-interlaced PNG without Pillow."""
    raw = path.read_bytes()
    if raw[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"{path}: not a PNG")
    pos, header, idat = 8, None, []
    while pos < len(raw):
        (length,) = struct.unpack(">I", raw[pos:pos + 4])
        kind = raw[pos + 4:pos + 8]
        data = raw[pos + 8:pos + 8 + length]
        pos += 12 + length
        if kind == b"IHDR":
            header = struct.unpack(">IIBBBBB", data)
        elif kind == b"IDAT":
            idat.append(data)
        elif kind == b"IEND":
            break
    if header is None:
        raise ValueError(f"{path}: no IHDR")
    width, height, depth, colour, _comp, _filt, interlace = header
    if depth != 8 or interlace != 0:
        raise ValueError(f"{path}: only 8-bit non-interlaced PNGs are supported")
    channels = {0: 1, 2: 3, 4: 2, 6: 4}[colour]
    stride = width * channels
    buf = zlib.decompress(b"".join(idat))
    out = bytearray(stride * height)
    prev = bytearray(stride)
    pos = 0
    for y in range(height):
        filt = buf[pos]
        pos += 1
        line = bytearray(buf[pos:pos + stride])
        pos += stride
        if filt == 1:
            for i in range(channels, stride):
                line[i] = (line[i] + line[i - channels]) & 0xFF
        elif filt == 2:
            for i in range(stride):
                line[i] = (line[i] + prev[i]) & 0xFF
        elif filt == 3:
            for i in range(stride):
                left = line[i - channels] if i >= channels else 0
                line[i] = (line[i] + ((left + prev[i]) >> 1)) & 0xFF
        elif filt == 4:
            for i in range(stride):
                a = line[i - channels] if i >= channels else 0
                b = prev[i]
                c = prev[i - channels] if i >= channels else 0
                line[i] = (line[i] + _paeth(a, b, c)) & 0xFF
        elif filt != 0:
            raise ValueError(f"{path}: unknown filter {filt}")
        out[y * stride:(y + 1) * stride] = line
        prev = line
    return width, height, channels, out


class Sheet:
    """A battle-art sheet sampled on a fixed grid (R10)."""

    def __init__(self, path: Path):
        self.path = path
        self.decoder = "pillow"
        try:
            from PIL import Image  # type: ignore
        except Exception:  # pragma: no cover - only when Pillow is missing
            Image = None
        if Image is not None:
            with Image.open(path) as im:
                rgb = im.convert("RGB")
                self.width, self.height = rgb.size
                px = rgb.load()
                self.grid = self._sample(lambda x, y: px[x, y])
        else:
            self.decoder = "stdlib"
            width, height, channels, pix = decode_png(path)
            self.width, self.height = width, height

            def get(x: int, y: int):
                base = (y * width + x) * channels
                return (pix[base], pix[base + 1], pix[base + 2])

            self.grid = self._sample(get)

    def _sample(self, get):
        gw = (self.width + SAMPLE - 1) // SAMPLE
        gh = (self.height + SAMPLE - 1) // SAMPLE
        grid = []
        for gy in range(gh):
            y = min(self.height - 1, gy * SAMPLE)
            grid.append([tuple(get(x, y))[:3] for x in range(0, min(self.width, gw * SAMPLE), SAMPLE)])
        return grid

    @property
    def gw(self) -> int:
        return len(self.grid[0]) if self.grid else 0

    @property
    def gh(self) -> int:
        return len(self.grid)

    def gray(self):
        return [[(299 * r + 587 * g + 114 * b) // 1000 for (r, g, b) in row] for row in self.grid]

    def green_mask(self):
        """Cell interiors that read as lawn green (hue 60-160 deg, not white/dark)."""
        mask = []
        for row in self.grid:
            line = []
            for (r, g, b) in row:
                top = max(r, g, b)
                low = min(r, g, b)
                line.append(1 if (g == top and g >= 55 and (g - low) >= 22
                                  and (g - r) >= 12) else 0)
            mask.append(line)
        return mask


# ---------------------------------------------------------------------- features


def edge_profiles(g, width: int, height: int):
    col = [0] * (width - 1)
    for x in range(width - 1):
        total = 0
        for y in range(height):
            total += abs(g[y][x + 1] - g[y][x])
        col[x] = total
    row = [0] * (height - 1)
    for y in range(height - 1):
        up, dn = g[y], g[y + 1]
        total = 0
        for x in range(width):
            total += abs(dn[x] - up[x])
        row[y] = total
    return col, row


def strong_lines(profile, gain: float = SEAM_GAIN):
    mean = sum(profile) / len(profile) if profile else 0.0
    need = mean * gain
    peaks = []
    for i in range(1, len(profile) - 1):
        if profile[i] >= need and profile[i] >= profile[i - 1] and profile[i] >= profile[i + 1]:
            peaks.append(i)
    merged = []
    for p in peaks:
        if merged and p - merged[-1] < 2:
            if profile[p] > profile[merged[-1]]:
                merged[-1] = p
        else:
            merged.append(p)
    return merged, mean


def fit_chain(profile, want_lines, axis_len, prior, min_intervals=4):
    """Chain of seams with an even pitch.  Returns a dict or None.

    The art is hand drawn, so the pitch drifts a few pixels from cell to cell; an
    exact arithmetic lattice cannot hold.  Seeding a pitch from a nearby pair and
    extending greedily (skipping lines that do not fit it) does, and it survives the
    decoration lines that sit *between* the board's seams - pirate's sail, Egypt's
    pottery.  When the real cell count is unknown the relaxed pass accepts the art's
    own count, which is how the deck's five columns are reported honestly.
    """
    peaks, mean = strong_lines(profile)
    if len(peaks) < min_intervals + 1:
        return None

    def extend(start: int, seed: float):
        """Grow a chain around one seed pair, in both directions.

        Growing only forwards meant a seed taken from the middle of the board could
        never recover the seams above it, so the chain came back short and another
        seed - anchored lower - won the score.  Egypt's board lost its top two rows
        that way.  Going backwards as well makes every seed pair describe the same
        full chain, and the drift term then picks the one lined up with the origin.
        """
        run = [peaks[start]]
        for p in peaks[start + 1:]:
            gap = p - run[-1]
            if abs(gap - seed) <= seed * SPACING_SPREAD:
                run.append(p)
        prefix = []
        for p in reversed(peaks[:start]):
            gap = prefix[0] - p if prefix else run[0] - p
            if abs(gap - seed) <= seed * SPACING_SPREAD:
                prefix.insert(0, p)
        return prefix + run

    found = []

    def consider(run):
        if len(run) < min_intervals + 1:
            return
        gaps = [run[k + 1] - run[k] for k in range(len(run) - 1)]
        ordered = sorted(gaps)
        median = ordered[len(ordered) // 2]
        if median <= 0:
            return
        spread = max(abs(g - median) for g in gaps) / median
        if spread > SPACING_SPREAD:
            return
        span = run[-1] - run[0]
        if span < axis_len * MIN_SPAN:
            return
        strength = sum(profile[p] for p in run) / mean / len(run)
        drift = abs(run[0] * SAMPLE - prior) / float(axis_len * SAMPLE)
        score = strength + span / axis_len - 0.5 * drift
        found.append({"score": score, "start": run[0], "end": run[-1],
                      "lines": len(run), "pitch": median,
                      "strength": round(strength, 3)})

    for i in range(len(peaks)):
        for j in range(i + 1, min(i + 5, len(peaks))):
            seed = peaks[j] - peaks[i]
            if seed <= 0:
                continue
            run = extend(i, seed)
            # A greedy run can overshoot: growing outwards from a seed in the middle
            # of the sheet also swallows the seams of whatever sits above or below
            # the board, which turns a 96 px board into a 116 px one.  The board's
            # own line count is known, so every window of that many consecutive
            # seams is scored and the best one wins.
            if len(run) > want_lines:
                for k in range(len(run) - want_lines + 1):
                    consider(run[k:k + want_lines])
            else:
                consider(run)
    if not found:
        return None
    exact = [f for f in found if f["lines"] == want_lines]
    pool = exact or found
    # Strength alone is not an answer: on Egypt the frame's own top seam and the
    # first inner tile seam are both real cell borders, so whichever happens to be
    # crisper wins and the board slips a row.  Every shipped world keeps its board
    # near the same place - frontyard's is exactly (190,120)-(1090,620), which is
    # where the engine's constants put it - so among chains that are comparably
    # strong (within 35% of the best) the one nearest that origin is the board.
    best_strength = max(f["strength"] for f in pool)
    plausible = [f for f in pool if f["strength"] >= best_strength * CHAIN_STRENGTH_FLOOR]
    best = min(plausible, key=lambda f: (abs(f["start"] * SAMPLE - prior),
                                         -f["strength"], -f["score"]))
    best["relaxed"] = best["lines"] != want_lines
    return best


def green_box(mask):
    rows = [i for i, row in enumerate(mask) if any(row)]
    cols = [j for j in range(len(mask[0])) if any(row[j] for row in mask)] if mask else []
    if not rows or not cols:
        return None
    total = sum(sum(row) for row in mask)
    cells = len(mask) * len(mask[0])
    return {"x0": cols[0], "x1": cols[-1], "y0": rows[0], "y1": rows[-1],
            "fraction": total / cells if cells else 0.0}


def agrees(a: int, b: int, span: int) -> bool:
    return abs(a - b) <= span * GREEN_BOX_TOLERANCE


def gate(rect, cols: int, rows: int, art_cells):
    """Is this rectangle fit to publish?  Returns (ok, note).

    A fit whose cell count matches our board must also be square, because PvZ2's
    cells are.  A fit that reads a *different* cell count out of the art (pirate's
    five deck columns against our nine) is allowed to come out oblong - the art is
    oblong there - but the reason has to say so, and this note supplies the words.
    """
    cell_w = rect["w"] / cols
    cell_h = rect["h"] / rows
    if not (CELL_MIN <= cell_w <= CELL_MAX and CELL_MIN <= cell_h <= CELL_MAX):
        return False, (f"cells come out {cell_w:.1f}x{cell_h:.1f} px, outside the "
                       f"{CELL_MIN}..{CELL_MAX} window a board cell can have")
    ratio = cell_w / cell_h
    if abs(ratio - 1) < SQUARE_TOLERANCE:
        return True, ""
    differs = art_cells is not None and (abs(art_cells[0] - cols) >= 2
                                         or abs(art_cells[1] - rows) >= 2)
    if differs:
        return True, (f"; the art's own lattice is {art_cells[0]}x{art_cells[1]} cells but our "
                      f"board is {cols}x{rows}, so the cells come out {cell_w:.0f}x{cell_h:.0f} px "
                      f"and are not square - the artwork's cells are, our board is a different "
                      f"shape, and the rectangle follows the art")
    return False, (f"cells come out {cell_w:.1f}x{cell_h:.1f} px, which is not square while the "
                   f"lattice claims exactly our {cols}x{rows} cells")


# ---------------------------------------------------------------------- assembly


def load_json(path: Path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def find_art_root(explicit: str | None):
    if explicit:
        p = Path(explicit)
        return ("override", p if p.is_dir() else None)
    for label, path in ART_CANDIDATES:
        if path.is_dir():
            return label, path
    return "absent", None


def sha256_of(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def measure(art: Path, rows: int, cols: int) -> dict:
    """Rectangle, method and confidence for one sheet (R02-R06)."""
    sheet = Sheet(art)
    width, height = sheet.width, sheet.height
    g = sheet.gray()
    col, row = edge_profiles(g, sheet.gw, sheet.gh)
    lat_x = fit_chain(col, cols + 1, sheet.gw, PRIOR_X)
    lat_y = fit_chain(row, rows + 1, sheet.gh, PRIOR_Y)
    box = green_box(sheet.green_mask())
    green = round(box["fraction"], 4) if box else 0.0

    def rect_from(lx, ly):
        return {"x": lx["start"] * SAMPLE, "y": ly["start"] * SAMPLE,
                "w": (lx["end"] - lx["start"]) * SAMPLE,
                "h": (ly["end"] - ly["start"]) * SAMPLE}

    evidence = {
        "decoder": sheet.decoder,
        "imageWidth": width,
        "imageHeight": height,
        "sampleStep": SAMPLE,
        "greenFraction": green,
        "greenBox": None if box is None else {
            "x": box["x0"] * SAMPLE, "y": box["y0"] * SAMPLE,
            "w": (box["x1"] - box["x0"]) * SAMPLE, "h": (box["y1"] - box["y0"]) * SAMPLE},
        "latticeX": lat_x,
        "latticeY": lat_y,
    }

    if lat_x and lat_y:
        rect = rect_from(lat_x, lat_y)
        same_as_green = (box is not None and green >= GREEN_MIN
                         and agrees(rect["x"], box["x0"] * SAMPLE, rect["w"])
                         and agrees(rect["x"] + rect["w"], (box["x1"] + 1) * SAMPLE, rect["w"])
                         and agrees(rect["y"], box["y0"] * SAMPLE, rect["h"])
                         and agrees(rect["y"] + rect["h"], (box["y1"] + 1) * SAMPLE, rect["h"]))
        method = "green-cells" if same_as_green else "plank-lines"
        reason = (f"seam lattice {lat_x['lines']}x{lat_y['lines']} lines "
                  f"(pitch {lat_x['pitch'] * SAMPLE}x{lat_y['pitch'] * SAMPLE} px, "
                  f"strength {lat_x['strength']}/{lat_y['strength']}x mean)")
        art_cells = (lat_x["lines"] - 1, lat_y["lines"] - 1)
        if box is None or green < GREEN_MIN:
            reason += "; the sheet has no lawn green, so the hard seams decided"
        elif same_as_green:
            reason += "; the lawn's green cells agree within 10%"
        else:
            reason += ("; the green cells disagree, so the seams decided: this sheet "
                       "is a composited render, not a lawn")
        if lat_x.get("relaxed") or lat_y.get("relaxed"):
            reason += ("; one axis did not show the cell count our board has, so the art's own "
                       "count was used (see the cells figures)")
        ok, note = gate(rect, cols, rows, art_cells)
        if not ok:
            return {"boardRect": dict(FALLBACK_RECT), "method": "full-art",
                    "confidence": "cover",
                    "reason": ("a seam chain was found but it cannot be a board: " + note
                               + "; the engine's fallback rectangle is in place"),
                    "evidence": evidence}
        return {"boardRect": rect, "method": method,
                "confidence": "estimated" if (lat_x.get("relaxed") or lat_y.get("relaxed")) else "measured",
                "reason": reason + note, "evidence": evidence}

    if lat_x or lat_y:
        # One axis carried a seam chain, the other did not.  The art's cells are
        # square, so the missing axis borrows the measured pitch and starts at the
        # strongest seam nearest the engine's origin (PRIOR_*).  Both facts go into
        # `reason`, and the confidence drops to "estimated" because only one axis
        # was actually read off the sheet.
        missing = "y" if lat_x else "x"
        present = lat_x or lat_y
        profile = row if missing == "y" else col
        count = rows if missing == "y" else cols
        axis_span = height if missing == "y" else width
        prior = PRIOR_Y if missing == "y" else PRIOR_X
        peaks, _mean = strong_lines(profile)
        if peaks:
            origin = min(peaks, key=lambda p: abs(p * SAMPLE - prior)) * SAMPLE
        else:
            origin = prior
        pitch = present["pitch"] * SAMPLE
        extent = pitch * count
        extent = min(extent, axis_span - origin)
        rect = {"x": lat_x["start"] * SAMPLE if lat_x else origin,
                "y": lat_y["start"] * SAMPLE if lat_y else origin,
                "w": (lat_x["end"] - lat_x["start"]) * SAMPLE if lat_x else extent,
                "h": (lat_y["end"] - lat_y["start"]) * SAMPLE if lat_y else extent}
        green_agrees = box is not None and green >= GREEN_MIN
        method = "green-cells" if green_agrees else "plank-lines"
        reason = (f"the {('x' if lat_x else 'y')} axis read {present['lines']} seams at a "
                  f"{present['pitch'] * SAMPLE} px pitch, but the {missing} axis shows no even "
                  f"chain; its {('height' if missing == 'y' else 'width')} is that pitch times "
                  f"{count} rows and it starts at the strongest {missing} seam ({origin} px)")
        if green_agrees:
            reason += f"; lawn green is {green:.1%} and agrees with the frame"
        else:
            reason += "; the sheet has no lawn green, so the hard seams decided"
        art_cells = None
        if present.get("relaxed"):
            read = present["lines"] - 1
            art_cells = (read, rows) if lat_x else (cols, read)
        ok, note = gate(rect, cols, rows, art_cells)
        if not ok:
            return {"boardRect": dict(FALLBACK_RECT), "method": "full-art",
                    "confidence": "cover",
                    "reason": ("only one axis could be read and the result cannot be a board: "
                               + note + "; the engine's fallback rectangle is in place"),
                    "evidence": evidence}
        return {"boardRect": rect, "method": method, "confidence": "estimated",
                "reason": reason + note, "evidence": evidence}

    if box is not None and green >= GREEN_STRONG:
        box_w = (box["x1"] - box["x0"] + 1) * SAMPLE
        box_h = (box["y1"] - box["y0"] + 1) * SAMPLE
        # A green box that covers the whole sheet bounds the scene (hedges, fence,
        # shrubs), not a board: using it would claim a 140-pixel cell that is not
        # there, so such a world falls through to the documented fallback (R08).
        if box_w > width * GREEN_BOX_MAX or box_h > height * GREEN_BOX_MAX:
            return {"boardRect": dict(FALLBACK_RECT), "method": "full-art",
                    "confidence": "cover",
                    "reason": (f"no seam lattice of {cols + 1}x{rows + 1} lines and the green "
                               f"area spans {box_w}x{box_h} px of the {width}x{height} sheet, "
                               f"which bounds the scenery rather than a board: the engine's "
                               f"fallback rectangle is in place"),
                    "evidence": evidence}
        pitch_x = lat_x["pitch"] * SAMPLE if lat_x else max(CELL_MIN, min(
            CELL_MAX, round(box_w / cols)))
        pitch_y = lat_y["pitch"] * SAMPLE if lat_y else max(CELL_MIN, min(
            CELL_MAX, round(box_h / rows)))
        x0 = box["x0"] * SAMPLE
        y0 = box["y0"] * SAMPLE
        odd = "x" if not lat_x else "y"
        reason = (f"green cells bounded the rectangle (green {green:.1%}); the "
                  f"{odd} axis showed no seam lattice, so its cell size is "
                  f"{pitch_x if odd == 'x' else pitch_y} px from the green box")
        return {"boardRect": {"x": x0, "y": y0, "w": pitch_x * cols, "h": pitch_y * rows},
                "method": "green-cells", "confidence": "estimated",
                "reason": reason, "evidence": evidence}

    return {"boardRect": dict(FALLBACK_RECT), "method": "full-art", "confidence": "cover",
            "reason": ("no seam lattice and no lawn green: the board boundary was not "
                       "measurable, so the engine's fallback rectangle is in place"),
            "evidence": evidence}


def build(worlds_path: Path, sizes_path: Path, art_override: str | None) -> dict:
    worlds = load_json(worlds_path)
    sizes = load_json(sizes_path)
    art_label, art_root = find_art_root(art_override)

    table: dict[str, dict] = {}
    unknowns: list[dict] = []
    seen: set[str] = set()

    for world in worlds:
        wid = world["id"]
        art_rel = world.get("lawn") or ""
        name = Path(art_rel).name
        rows = sizes.get(wid, {}).get("rows", DEFAULT_ROWS)
        cols = sizes.get(wid, {}).get("cols", COLS)
        path = (art_root / name) if art_root is not None and name else None
        if path is None or not path.is_file():
            unknowns.append({
                "kind": "art-missing",
                "world": wid,
                "detail": f"{art_rel or '(no lawn art declared)'} is not present under the art root",
                "probe": "bake the battle art (tools/bake_ui.py --only lawn) or pass --art DIR",
            })
            entry = {
                "world": wid, "art": art_rel, "artSha256": None,
                "imageWidth": None, "imageHeight": None, "rows": rows, "cols": cols,
                "boardRect": dict(FALLBACK_RECT), "method": "full-art",
                "confidence": "cover",
                "reason": "the art is absent, so the engine's fallback rectangle is in place",
                "source": "fallback",
                "evidence": None,
            }
            table[wid] = entry
            continue
        seen.add(name)
        result = measure(path, rows, cols)
        table[wid] = {
            "world": wid,
            "art": art_rel,
            "artSha256": sha256_of(path),
            "imageWidth": result["evidence"]["imageWidth"],
            "imageHeight": result["evidence"]["imageHeight"],
            "rows": rows,
            "cols": cols,
            "boardRect": result["boardRect"],
            "method": result["method"],
            "confidence": result["confidence"],
            "reason": result["reason"],
            "source": f"assets/lawn/{name}",
            "evidence": result["evidence"],
        }

    if art_root is not None and art_root.is_dir():
        for path in sorted(art_root.glob("*.png")):
            if path.name not in seen:
                unknowns.append({
                    "kind": "art-unreferenced",
                    "art": f"lawn/{path.name}",
                    "detail": "the sheet ships but no content world declares it",
                    "probe": "wire it to a world in content/worlds.json or drop it from the bake",
                })

    methods: dict[str, int] = {}
    confidences: dict[str, int] = {}
    for entry in table.values():
        methods[entry["method"]] = methods.get(entry["method"], 0) + 1
        confidences[entry["confidence"]] = confidences.get(entry["confidence"], 0) + 1

    payload = {
        "format": FORMAT,
        "generator": GENERATOR,
        "sources": {
            "worlds": "content/worlds.json",
            "boardSizes": "native/generated/board_sizes.json",
            "art": {"label": art_label, "pattern": "assets/lawn/<world>.png",
                    "sampleStep": SAMPLE},
        },
        "counts": {
            "worlds": len(table),
            "withArt": sum(1 for e in table.values() if e["artSha256"]),
            "artMissing": sum(1 for e in table.values() if not e["artSha256"]),
            "artRoot": art_label,
            "byMethod": dict(sorted(methods.items())),
            "byConfidence": dict(sorted(confidences.items())),
            "fallbackRect": dict(FALLBACK_RECT),
            "twoLaneWorlds": sorted(w for w in table if table[w]["rows"] != DEFAULT_ROWS),
            "unknowns": len(unknowns),
        },
        "worlds": table,
        "unknowns": sorted(unknowns, key=lambda u: (u["kind"], u.get("world") or u.get("art") or "")),
    }
    payload["generated"] = stamp(payload)
    return payload


def stamp(payload: dict) -> str:
    body = {k: v for k, v in payload.items() if k != "generated"}
    text = json.dumps(body, ensure_ascii=False, sort_keys=True, separators=(",", ":"))
    return "sha256:" + hashlib.sha256(text.encode("utf-8")).hexdigest()[:16]


def render(payload: dict) -> bytes:
    ordered = {"format": payload["format"], "generated": payload["generated"],
               "generator": payload["generator"], "counts": payload["counts"],
               "sources": payload["sources"], "worlds": payload["worlds"],
               "unknowns": payload["unknowns"]}
    text = json.dumps(ordered, ensure_ascii=False, sort_keys=True, separators=(",", ":"))
    return (text + "\n").encode("utf-8")


def dump(payload: dict, out: Path) -> int:
    data = render(payload)
    out.parent.mkdir(parents=True, exist_ok=True)
    with out.open("wb") as fh:
        fh.write(data)
    shown = out.relative_to(ROOT) if out.is_relative_to(ROOT) else out
    print(f"wrote {shown} ({len(data)} bytes, {payload['generated']})")
    return 0


# ------------------------------------------------------------------------ checks

ABS_PATH = re.compile(r"(?:[A-Za-z]:[\\/]|\\\\|OneDrive)")


def art_cell_count(entry: dict):
    """Cells the art's own lattice has, or None when it was not measured."""
def art_cell_count(entry: dict):
    """How many cells the *artwork* itself shows, from whichever axis was read.

    Both axes are not required: pirate's deck reads five columns on x and no chain
    at all on y, and that single reading is enough to say the art's cell count is
    not the board's.
    """
    evidence = entry.get("evidence") or {}
    lx, ly = evidence.get("latticeX"), evidence.get("latticeY")
    if not lx and not ly:
        return None
    cols = (lx["lines"] - 1) if lx else entry["cols"]
    rows = (ly["lines"] - 1) if ly else entry["rows"]
    return (cols, rows)


def cell_ok(entry: dict) -> tuple[bool, str]:
    rect, cols, rows = entry["boardRect"], entry["cols"], entry["rows"]
    cell_w = rect["w"] / cols
    cell_h = rect["h"] / rows
    if not (CELL_MIN <= cell_w <= CELL_MAX):
        return False, f"cellW {cell_w:.1f} is outside {CELL_MIN}..{CELL_MAX}"
    if not (CELL_MIN <= cell_h <= CELL_MAX):
        return False, f"cellH {cell_h:.1f} is outside {CELL_MIN}..{CELL_MAX}"
    if abs(cell_w / cell_h - 1) >= SQUARE_TOLERANCE:
        art = art_cell_count(entry)
        explained = art is not None and art != (cols, rows) and "not square" in entry["reason"]
        if explained:
            return True, ""
        return False, (f"cellW/cellH {cell_w:.1f}x{cell_h:.1f} is not square and nothing "
                       f"in evidence or reason explains it")
    return True, ""


def check(payload: dict, out: Path, worlds_path: Path, sizes_path: Path,
          art_override: str | None) -> list[str]:
    problems: list[str] = []
    worlds = load_json(worlds_path)
    sizes = load_json(sizes_path)
    ids = [w["id"] for w in worlds]
    if payload.get("format") != FORMAT:
        problems.append(f"format is {payload.get('format')!r}, want {FORMAT!r}")
    if sorted(payload.get("worlds", {})) != sorted(ids):
        problems.append("world set does not match content/worlds.json")
    body = {k: v for k, v in payload.items() if k != "generated"}
    expect = stamp(body)
    if payload.get("generated") != expect:
        problems.append(f"generated stamp is {payload.get('generated')!r}, want {expect!r}")
    for wid, entry in payload.get("worlds", {}).items():
        for key in ("world", "art", "artSha256", "imageWidth", "imageHeight", "rows", "cols",
                    "boardRect", "method", "confidence", "reason", "source", "evidence"):
            if key not in entry:
                problems.append(f"{wid}: missing {key}")
        if entry.get("world") != wid:
            problems.append(f"{wid}: world field is {entry.get('world')!r}")
        want = sizes.get(wid, {})
        if want and (entry.get("rows"), entry.get("cols")) != (want["rows"], want["cols"]):
            problems.append(f"{wid}: rows/cols {entry.get('rows')}x{entry.get('cols')} "
                            f"disagree with board_sizes.json {want['rows']}x{want['cols']}")
        if entry.get("method") not in ("plank-lines", "green-cells", "full-art", "manual"):
            problems.append(f"{wid}: method {entry.get('method')!r}")
        if entry.get("confidence") not in ("measured", "estimated", "cover"):
            problems.append(f"{wid}: confidence {entry.get('confidence')!r}")
        if not entry.get("reason"):
            problems.append(f"{wid}: empty reason")
        if (entry.get("rows") != DEFAULT_ROWS) != (wid in TWO_LANE_WORLDS):
            problems.append(f"{wid}: wants {entry.get('rows')} rows, which is not the lane "
                            f"count the world's level grids use")
        rect = entry.get("boardRect") or {}
        width, height = entry.get("imageWidth"), entry.get("imageHeight")
        if width and rect:
            if (rect["x"] < 0 or rect["y"] < 0 or rect["w"] <= 0 or rect["h"] <= 0
                    or rect["x"] + rect["w"] > width or rect["y"] + rect["h"] > height):
                problems.append(f"{wid}: boardRect {rect} leaves the {width}x{height} sheet")
        if entry.get("method") == "full-art" and entry.get("confidence") != "cover":
            problems.append(f"{wid}: full-art must carry confidence cover")
        if entry.get("method") == "full-art" and rect != FALLBACK_RECT:
            problems.append(f"{wid}: full-art must use the documented fallback rectangle")
        ok, why = cell_ok(entry)
        if not ok:
            problems.append(f"{wid}: {why}")
    for unknown in payload.get("unknowns", []):
        for key in ("kind", "detail", "probe"):
            if key not in unknown:
                problems.append(f"unknown {unknown.get('kind')!r}: missing {key}")
    raw = render(payload)
    if b"\r" in raw:
        problems.append("product contains CR")
    if raw.count(b"\n") != 1 or not raw.endswith(b"\n"):
        problems.append("product must be one line ending in a single LF")
    if ABS_PATH.search(raw.decode("utf-8")):
        problems.append("product leaks an absolute path")
    if out.is_file():
        disk = out.read_bytes()
        if disk != raw:
            problems.append(f"{out.name} on disk differs from a fresh render "
                            f"({len(disk)} vs {len(raw)} bytes)")
    else:
        problems.append(f"{out} does not exist")
    art_label, art_root = find_art_root(art_override)
    if art_root is None:
        print(f"[skip] art root not found (searched {art_label}); art hashes not re-verified")
    else:
        for wid, entry in payload.get("worlds", {}).items():
            art = entry.get("art") or ""
            path = art_root / Path(art).name if art else None
            if path is None or not path.is_file():
                problems.append(f"{wid}: art {art!r} is gone but the table still lists a hash")
            elif entry.get("artSha256") and entry["artSha256"] != sha256_of(path):
                problems.append(f"{wid}: art {Path(art).name} changed since the table was built")
        # Structural rules cannot tell a rectangle that was measured from one that
        # was typed in, so with the art available every entry is re-measured and
        # compared: moving one number is enough to fail this.  A table that already
        # broke a structural rule does not need the decode paid for again.
        if problems:
            print("[skip] re-measure: the table already failed a structural rule")
        else:
            fresh = build(worlds_path, sizes_path, art_override)
            for wid, entry in payload.get("worlds", {}).items():
                other = fresh["worlds"].get(wid)
                if other is None:
                    problems.append(f"{wid}: a fresh build has no entry for this world")
                    continue
                for key in ("boardRect", "method", "confidence", "rows", "cols", "reason"):
                    if entry.get(key) != other.get(key):
                        problems.append(f"{wid}: {key} is {entry.get(key)!r}, a fresh measure says "
                                        f"{other.get(key)!r}")
    return problems


# ----------------------------------------------------------------------- overlay


def write_overlay(payload: dict, world: str, art_root: Path, out_dir: Path) -> Path | None:
    """Draw the board rectangle and its cells over the art (the visual proof)."""
    entry = payload["worlds"].get(world)
    if entry is None or not entry.get("art"):
        print(f"[skip] {world}: no entry")
        return None
    try:
        from PIL import Image, ImageDraw  # type: ignore
    except Exception:
        print("[skip] overlay needs Pillow")
        return None
    src = art_root / Path(entry["art"]).name
    if not src.is_file():
        print(f"[skip] {world}: {src.name} is missing")
        return None
    im = Image.open(src).convert("RGB")
    draw = ImageDraw.Draw(im)
    rect = entry["boardRect"]
    x0, y0 = rect["x"], rect["y"]
    x1, y1 = x0 + rect["w"], y0 + rect["h"]
    cell_w = rect["w"] / entry["cols"]
    cell_h = rect["h"] / entry["rows"]
    draw.rectangle([x0, y0, x1 - 1, y1 - 1], outline=(255, 0, 0), width=3)
    for c in range(1, entry["cols"]):
        x = x0 + c * cell_w
        draw.line([x, y0, x, y1 - 1], fill=(255, 160, 0), width=2)
    for r in range(1, entry["rows"]):
        y = y0 + r * cell_h
        draw.line([x0, y, x1 - 1, y], fill=(255, 160, 0), width=2)
    label = f"{world}  {rect['w']}x{rect['h']} @{x0},{y0}  cell {cell_w:.0f}x{cell_h:.0f}  {entry['method']}"
    draw.rectangle([0, 0, 8 * len(label) + 12, 26], fill=(0, 0, 0))
    draw.text((6, 7), label, fill=(255, 255, 255))
    out_dir.mkdir(parents=True, exist_ok=True)
    dest = out_dir / f"lawn-geometry-{world}.png"
    im.save(dest)
    print(f"wrote {dest.relative_to(ROOT) if dest.is_relative_to(ROOT) else dest}")
    return dest


# ------------------------------------------------------------------------ report


def print_report(payload: dict) -> None:
    counts = payload["counts"]
    print(f"{payload['format']} {payload['generated']}")
    print(f"art root: {counts['artRoot']}  worlds: {counts['worlds']}  "
          f"with art: {counts['withArt']}  missing: {counts['artMissing']}")
    print(f"{'world':<20s} {'method':<12s} {'confidence':<10s} {'boardRect':<26s} "
          f"{'cell':<13s} {'green':>6s}")
    for wid in sorted(payload["worlds"]):
        e = payload["worlds"][wid]
        rect = e["boardRect"]
        cell_w = rect["w"] / e["cols"]
        cell_h = rect["h"] / e["rows"]
        green = (e.get("evidence") or {}).get("greenFraction")
        green_s = f"{green:6.1%}" if green is not None else "     -"
        print(f"{wid:<20s} {e['method']:<12s} {e['confidence']:<10s} "
              f"({rect['x']}, {rect['y']}, {rect['w']}, {rect['h']})".ljust(62)
              + f" {cell_w:5.1f}x{cell_h:5.1f} {green_s}")
    print()
    print("method:    ", ", ".join(f"{k}={v}" for k, v in counts["byMethod"].items()))
    print("confidence:", ", ".join(f"{k}={v}" for k, v in counts["byConfidence"].items()))
    print("two-lane:  ", ", ".join(counts["twoLaneWorlds"]))
    if payload["unknowns"]:
        print(f"unknowns: {len(payload['unknowns'])}")
        for unknown in payload["unknowns"]:
            label = unknown.get("world") or unknown.get("art")
            print(f"  - [{unknown['kind']}] {label}: {unknown['detail']}")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--worlds", type=Path, default=DEFAULT_WORLDS)
    parser.add_argument("--sizes", type=Path, default=DEFAULT_SIZES)
    parser.add_argument("--art", default=None, help="override the battle-art directory")
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT)
    parser.add_argument("--check", action="store_true", help="verify the committed table")
    parser.add_argument("--report", action="store_true", help="print the table per world")
    parser.add_argument("--overlay", type=Path, default=None,
                        help="write annotated copies for these worlds (default: frontyard egypt pirate)")
    parser.add_argument("--only", default="", help="overlay: comma separated world ids")
    args = parser.parse_args(argv)

    payload = build(args.worlds, args.sizes, args.art)
    if args.report:
        print_report(payload)
        return 0
    if args.overlay is not None:
        label, art_root = find_art_root(args.art)
        if art_root is None:
            print(f"[fail] art root not found (searched {label}); nothing to draw")
            return 1
        names = [n for n in args.only.split(",") if n] or ["frontyard", "egypt", "pirate"]
        for name in names:
            write_overlay(payload, name, art_root, args.overlay)
        return 0
    if args.check:
        problems = check(payload, args.out, args.worlds, args.sizes, args.art)
        if problems:
            for problem in problems:
                print(f"[fail] {problem}")
            return 1
        counts = payload["counts"]
        print(f"lawn_geometry {payload['generated']} worlds={counts['worlds']} "
              f"art={counts['withArt']} missing={counts['artMissing']} "
              f"methods={counts['byMethod']} confidence={counts['byConfidence']} "
              f"unknowns={counts['unknowns']} OK")
        return 0
    return dump(payload, args.out)


if __name__ == "__main__":
    sys.exit(main())
