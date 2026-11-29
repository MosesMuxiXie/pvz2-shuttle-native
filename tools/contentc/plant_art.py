"""Give pack-derived plant rows a resolvable artwork key.

``content/plants.json`` holds 147 authored rows plus the playable rows derived
from the OBB's ``PlantTypes`` sheet.  The derived rows carried ``art: null``, so
a level that presets one of them (``pirate_1`` presets ``snapdragon``) reached
the view as ``plant snapdragon: no artwork for <no art key>`` and was drawn as
the shape stand-in.

This module joins ``id`` against the SHUTTLE art index
(``PvZ2SHUTTLE/assets/db/shuttle/index.json``) and writes

    "art": "shuttle/shuttle_<BASE>"

which is the key the engine's *first* resolution hop understands::

    native/src/art_index.cpp:186-205   rel = "db" / art
                                       looksLikeArtwork(assets / rel)

and ``looksLikeArtwork`` accepts a directory that carries a ``skeleton.json``
— exactly what ``assets/db/shuttle/shuttle_<BASE>/`` is.

Why not ``popAnim``: ``native/src/battle_view.cpp:66-70`` reads the popAnim key
from the rules pack (``catalog.rules->findPlant(id)->popAnim``), never from
``content/plants.json``.  A ``popAnim`` written here would be dead data, so the
only key that changes what the view draws is ``art``.  The index's ``popAnim``
is still recorded in the gaps file's evidence where it helps a human decide
what a miss should map to.

Matching is deliberately conservative (the project's rule: never invent a
near-miss base):

1. exact      ``PLANT`` + ``id.upper()``
2. normalised ``_``/``-``/space removed, trailing digits dropped, and a
              ``plant_``/``shuttle_`` prefix stripped — then the same lookups
3. miss       the row keeps ``art: null`` and lands in
              ``native/generated/plant_art_gaps.json`` with the candidates that
              were tried and the three closest bases for a human to review.

Authored rows are never touched: only ``source == "pack"`` rows are candidates,
and a pack row that already carries an artwork key from another producer
(``fieldSources.art`` = ``animrig-token`` / ``popanim-token``) is left alone.
"""

from __future__ import annotations

import argparse
import difflib
import json
import os
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path

if __package__ in (None, ""):  # `python tools/contentc/plant_art.py`
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools.contentc import emit
from tools.contentc.portable import portable

ROOT = Path(__file__).resolve().parents[2]
_SHUTTLE = ROOT.parent.parent / "PvZ2SHUTTLE"


def _assets_root() -> Path:
    """Where the extracted art tree lives.

    A clone holds no art (4.6 GB), and the dev layout is only one possible place, so the two
    environment variables the rest of the toolchain already honours win over the guess.
    """
    for name in ("PVZ_ASSETS", "PVZ_ASSET_ROOT"):
        value = os.environ.get(name)
        if value:
            candidate = Path(value)
            if candidate.is_dir():
                return candidate
    return _SHUTTLE / "assets"


DEFAULT_ASSETS = _assets_root()
DEFAULT_INDEX = DEFAULT_ASSETS / "db" / "shuttle" / "index.json"
DEFAULT_PLANTS = ROOT / "content" / "plants.json"
DEFAULT_GAPS = ROOT / "native" / "generated" / "plant_art_gaps.json"

MARKER = "plant-art-v1"
GAPS_MARKER = "plant-art-gaps-v1"
FORMAT = 1
PACK_SOURCE = "pack"
ART_PREFIX = "shuttle/shuttle_"
SOURCE_EXACT = "art-index"
SOURCE_NORMALISED = "art-index:normalised"
ART_SOURCES = (SOURCE_EXACT, SOURCE_NORMALISED)
#: How many nearest bases a miss lists for review.
NEAREST = 3


class InputError(RuntimeError):
    """输入缺失或形状不对——宁可停下，也不要写半份美术键。"""


@dataclass
class Match:
    kind: str  # "exact" | "normalised" | "miss"
    base: str = ""
    art: str = ""
    pop_anim: str = ""
    tried: list[str] = field(default_factory=list)
    reason: str = ""  # only on a miss: "no-base" / "no-skeleton"


@dataclass
class ArtResult:
    counts: dict
    gaps: list[dict]
    rows: list[dict]


@dataclass
class Index:
    bases: dict[str, dict]
    items: int
    path: Path


def _read_json(path: Path):
    if not path.is_file():
        raise InputError(f"找不到 {path}")
    try:
        return json.loads(path.read_text(encoding="utf-8-sig"))
    except ValueError as exc:  # pragma: no cover - corrupt input
        raise InputError(f"{path} 不是合法 JSON：{exc}") from exc


def _squash(text: str) -> str:
    """Only letters and digits, upper-cased — the join key across tables."""
    return re.sub(r"[^A-Za-z0-9]", "", text or "").upper()


def _relativeToAssets(path: Path, assets: Path) -> str:
    """`db/shuttle/index.json` and friends, written the same way in every checkout.

    A clone reaches the same art tree through PVZ_ASSETS, so absolute-or-workspace-relative
    strings differ even though the bytes of the artifact should not.
    """
    try:
        return path.resolve().relative_to(Path(assets).resolve()).as_posix()
    except ValueError:
        return portable(path)


def load_index(path: Path = DEFAULT_INDEX) -> Index:
    """``base.upper() -> item`` for every index entry that has a base."""
    doc = _read_json(path)
    items = doc.get("items")
    if not isinstance(items, list):
        raise InputError(f"{path}: items 必须是数组")
    bases: dict[str, dict] = {}
    for item in items:
        if not isinstance(item, dict):
            continue
        base = str(item.get("base") or "").strip()
        if not base:
            continue
        bases.setdefault(base.upper(), item)
    if not bases:
        raise InputError(f"{path}: 没有任何 base")
    return Index(bases=bases, items=len(items), path=Path(path))


def art_key(base: str) -> str:
    return ART_PREFIX + base


def art_dir_ok(assets: Path, art: str) -> bool:
    """The engine's own test: a directory that carries a ``skeleton.json``."""
    return (Path(assets) / "db" / art / "skeleton.json").is_file()


def candidate_bases(plant_id: str) -> list[str]:
    """Ordered lookups for one plant id; index 0 is the exact form."""
    out: list[str] = []

    def add(name: str) -> None:
        name = (name or "").upper()
        if name and name not in out:
            out.append(name)

    upper = (plant_id or "").upper()
    squashed = _squash(plant_id)
    add("PLANT" + upper)
    add("PLANT" + squashed)
    add(upper)
    add(squashed)
    for stem in (upper, squashed):
        stripped = re.sub(r"\d+$", "", stem)
        if stripped and stripped != stem:
            add("PLANT" + stripped)
            add(stripped)
    low = (plant_id or "").lower()
    for prefix in ("plant_", "shuttle_"):
        if low.startswith(prefix) and len(low) > len(prefix):
            rest = _squash(plant_id[len(prefix):])
            add("PLANT" + rest)
            add(rest)
    return out


def match(plant_id: str, index: Index, assets: Path = DEFAULT_ASSETS) -> Match:
    """Resolve one id against the index; never guesses a near-miss."""
    tried = candidate_bases(plant_id)
    saw_base = False
    for position, base in enumerate(tried):
        item = index.bases.get(base)
        if item is None:
            continue
        saw_base = True
        art = art_key(base)
        if not art_dir_ok(assets, art):
            continue
        kind = "exact" if position == 0 else "normalised"
        return Match(kind=kind, base=base, art=art,
                    pop_anim=str(item.get("popAnim") or ""), tried=tried)
    return Match(kind="miss", tried=tried,
                 reason="no-skeleton" if saw_base else "no-base")


def nearest_bases(plant_id: str, index: Index, limit: int = NEAREST) -> list[dict]:
    """The closest index bases, for a human to review — not a verdict."""
    probe = "PLANT" + _squash(plant_id)
    scored = []
    for base in index.bases:
        ratio = difflib.SequenceMatcher(None, probe, base).ratio()
        scored.append({"base": base, "ratio": round(ratio, 3)})
    scored.sort(key=lambda row: (-row["ratio"], row["base"]))
    return scored[:limit]


def apply(rows: list[dict], index: Index | None = None,
          assets: Path = DEFAULT_ASSETS) -> ArtResult:
    """Fill ``art`` on pack rows in place; authored rows are never examined."""
    idx = index or load_index()
    assets_root = Path(assets)
    counts = {
        "plants": len(rows),
        "authored": 0,
        "pack": 0,
        "packWithArt": 0,
        "alreadyHadArt": 0,
        "filled": 0,
        "exact": 0,
        "normalised": 0,
        "missing": 0,
    }
    gaps: list[dict] = []
    for row in rows:
        if not isinstance(row, dict):
            continue
        if row.get("source") != PACK_SOURCE:
            counts["authored"] += 1
            continue
        counts["pack"] += 1
        sources = row.get("fieldSources")
        provenance = sources.get("art") if isinstance(sources, dict) else None
        if row.get("art") and provenance not in ART_SOURCES:
            counts["alreadyHadArt"] += 1
            continue
        found = match(str(row.get("id") or ""), idx, assets_root)
        if found.kind == "miss":
            counts["missing"] += 1
            gaps.append({
                "id": str(row.get("id") or ""),
                "reason": found.reason,
                "tried": found.tried,
                "nearest": nearest_bases(str(row.get("id") or ""), idx),
            })
            continue
        row["art"] = found.art
        if isinstance(sources, dict):
            sources["art"] = SOURCE_EXACT if found.kind == "exact" else SOURCE_NORMALISED
        counts["filled"] += 1
        counts[found.kind] += 1
    counts["packWithArt"] = counts["alreadyHadArt"] + counts["filled"]
    gaps.sort(key=lambda row: row["id"])
    return ArtResult(counts=counts, gaps=gaps, rows=rows)


def gaps_payload(result: ArtResult, index: Index | None = None,
                 plants_path: Path = DEFAULT_PLANTS,
                 assets: Path = DEFAULT_ASSETS) -> dict:
    """The auditable miss list: 17 rows that keep ``art: null``."""
    idx = index
    return {
        "format": FORMAT,
        "marker": GAPS_MARKER,
        "sources": {
            "index": _relativeToAssets(idx.path if idx is not None else DEFAULT_INDEX, assets),
            "assets": ".",
            "plants": portable(plants_path),
        },
        "counts": {
            "pack": result.counts["pack"],
            "withArt": result.counts["packWithArt"],
            "filled": result.counts["filled"],
            "exact": result.counts["exact"],
            "normalised": result.counts["normalised"],
            "missing": result.counts["missing"],
        },
        "rows": result.gaps,
    }


def render_gaps(payload: dict) -> bytes:
    return emit.dumps(payload).encode("utf-8")


def summarize(result: ArtResult) -> str:
    c = result.counts
    return (
        f"pack={c['pack']} withArt={c['packWithArt']} filled={c['filled']} "
        f"exact={c['exact']} normalised={c['normalised']} missing={c['missing']} "
        f"alreadyHadArt={c['alreadyHadArt']}"
    )


def _load_plants(path: Path) -> list[dict]:
    doc = _read_json(path)
    if not isinstance(doc, list):
        raise InputError(f"{path}: 顶层必须是数组")
    return doc


def check(plants_path: Path = DEFAULT_PLANTS, gaps_path: Path = DEFAULT_GAPS,
          index_path: Path = DEFAULT_INDEX,
          assets: Path = DEFAULT_ASSETS) -> tuple[bool, str, ArtResult]:
    """Is the file on disk already what ``apply`` would produce?

    This re-derives the expected keys from the index and the ids — it does not
    re-run the roster merge — so a stale art key or a hand-edited miss is
    caught even when ``plants_merge.py --check`` happens to agree.
    """
    index = load_index(index_path)
    rows = _load_plants(plants_path)
    expected = apply([json.loads(json.dumps(row, ensure_ascii=False)) for row in rows],
                     index=index, assets=assets)
    problems: list[str] = []
    actual = {str(row.get("id")): row for row in rows if isinstance(row, dict)}
    for row in expected.rows:
        if row.get("source") != PACK_SOURCE:
            continue
        rid = str(row.get("id"))
        want = row.get("art")
        got = actual.get(rid, {}).get("art")
        if want != got:
            problems.append(f"{rid}: 盘上 art={got!r}，期望 {want!r}")
    want_gaps = render_gaps(gaps_payload(expected, index, plants_path, assets))
    if not Path(gaps_path).is_file():
        problems.append(f"{gaps_path} 不存在")
    elif Path(gaps_path).read_bytes() != want_gaps:
        problems.append(f"{gaps_path} 与重算结果不一致")
    if problems:
        head = "；".join(problems[:5])
        if len(problems) > 5:
            head += f"（共 {len(problems)} 处）"
        return False, head, expected
    return True, f"{plants_path} 的美术键与 {gaps_path} 已是最新", expected


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description="resolve artwork keys for pack-derived plant rows")
    ap.add_argument("--plants", type=Path, default=DEFAULT_PLANTS)
    ap.add_argument("--index", type=Path, default=DEFAULT_INDEX)
    ap.add_argument("--assets", type=Path, default=DEFAULT_ASSETS)
    ap.add_argument("--gaps", type=Path, default=DEFAULT_GAPS)
    ap.add_argument("--check", action="store_true",
                    help="只比对，不写盘；不一致退 1")
    ap.add_argument("-n", "--dry-run", action="store_true",
                    help="只打印计数，不写盘")
    args = ap.parse_args(argv)

    try:
        if args.check:
            ok, message, result = check(args.plants, args.gaps, args.index, args.assets)
            print(f"{MARKER}: {summarize(result)}")
            print(message)
            return 0 if ok else 1
        index = load_index(args.index)
        rows = _load_plants(args.plants)
        result = apply(rows, index=index, assets=args.assets)
        print(f"{MARKER}: {summarize(result)}")
        if args.dry_run:
            for gap in result.gaps:
                print(f"  miss {gap['id']} ({gap['reason']}) tried={gap['tried'][:3]}")
            return 0
        args.plants.write_bytes(
            json.dumps(rows, ensure_ascii=False, indent=1).encode("utf-8"))
        args.gaps.parent.mkdir(parents=True, exist_ok=True)
        args.gaps.write_bytes(
            render_gaps(gaps_payload(result, index, args.plants, args.assets)))
        print(f"写入 {args.plants} 与 {args.gaps}")
        return 0
    except InputError as exc:
        print(f"输入错误：{exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
