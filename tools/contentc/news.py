"""Compile ``CHANGELOG.md`` into ``native/generated/announcements.json`` (S8-local).

The announcements screen was originally planned as a network feature: a version check and a
news pull from a server. Neither is needed to ship the screen, and neither is done here. This
compiler makes both sources local and baked into the build:

* **version** - read from ``native/CMakeLists.txt`` (``project(... VERSION x.y.z)`` and
  ``PVZ_DATA_VERSION``), the same single source ``--version`` prints. Nothing is hard-coded, so
  bumping the project version moves the announcement with it.
* **announcements** - read from ``CHANGELOG.md``: every ``## <version> — <title>`` heading
  becomes one entry, together with a bounded number of its bullet points.

The product carries a content-addressed stamp (``sha256:<16>`` over the canonical payload, no
wall clock, no mtime), so ``--check`` can compare byte for byte on any machine.

Usage::

    python tools/contentc/news.py                 # writes native/generated/announcements.json
    python tools/contentc/news.py --check         # compare with disk, exit 2 on drift
    python tools/contentc/news.py -n 3            # keep at most 3 changelog entries
    python tools/contentc/news.py --notes 5       # at most 5 bullets per entry
    python tools/contentc/news.py --dry-run       # summary only, write nothing
    python tools/contentc/news.py --out build/a.json --changelog build/CHANGELOG.md
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent.parent
DEFAULT_CHANGELOG = REPO / "CHANGELOG.md"
DEFAULT_CMAKE = REPO / "native" / "CMakeLists.txt"
DEFAULT_OUT = REPO / "native" / "generated" / "announcements.json"

FORMAT = 1
DEFAULT_ENTRIES = 12
DEFAULT_NOTES = 3
#: A bullet in CHANGELOG.md can run for 300+ characters; the screen has one line per note.
DEFAULT_CLIP = 120

# `## 0.1.0 — 首次可打包发行（2026-11-25）` / `## 26.10.1 (2026-11-10)`
_HEADING = re.compile(r"^##\s+(?P<body>.+?)\s*$")
# An em dash (—), an en dash (–) or a spaced hyphen separate version from title.
_DASH = re.compile(r"\s+[—–]\s+|\s+-\s+")
# A trailing date in Chinese or ASCII parentheses.
_DATE = re.compile(r"[（(]\s*(?P<date>\d{4}-\d{2}-\d{2})\s*[)）]\s*$")
_VERSION_FROM_CMAKE = re.compile(r"project\s*\(\s*PvZ2SHUTTLE\s+VERSION\s+(?P<version>\d[\w.]*)")
_DATA_VERSION_FROM_CMAKE = re.compile(r'set\s*\(\s*PVZ_DATA_VERSION\s+"(?P<data>[^"]+)"')


class NewsError(Exception):
    """A source file cannot be compiled; the message names the file and what is wrong."""


def _dumps(payload: object) -> str:
    """The one serialiser both the writer and ``--check`` use."""
    return json.dumps(payload, ensure_ascii=False, sort_keys=True, separators=(",", ":"))


def stamp(payload: dict) -> str:
    """Content-addressed stamp: no wall clock, no mtime, stable across machines."""
    digest = hashlib.sha256(_dumps(payload).encode("utf-8")).hexdigest()
    return "sha256:" + digest[:16]


def read_versions(cmake: Path) -> tuple[str, str]:
    """``(project version, data version)`` straight out of ``native/CMakeLists.txt``."""
    try:
        text = cmake.read_text(encoding="utf-8")
    except OSError as error:
        raise NewsError(f"{cmake}: cannot read ({error.strerror or error})") from error
    project = _VERSION_FROM_CMAKE.search(text)
    if not project:
        raise NewsError(f"{cmake}: no `project(PvZ2SHUTTLE VERSION x.y.z)` line")
    data = _DATA_VERSION_FROM_CMAKE.search(text)
    if not data:
        raise NewsError(f"{cmake}: no `set(PVZ_DATA_VERSION \"...\")` line")
    return project.group("version"), data.group("data")


def _clip(text: str, limit: int) -> str:
    """Cut a note to one screen line. Mechanical: a hard cut plus an ellipsis, counted in the
    payload as ``notesClipped`` so the report can say how much was shortened."""
    if limit <= 0 or len(text) <= limit:
        return text
    return text[: limit - 1].rstrip() + "…"


def _plain(text: str) -> str:
    """Markdown emphasis markers out, single spaces in: the screen draws plain UTF-8."""
    text = text.replace("**", "").replace("`", "")
    return re.sub(r"\s+", " ", text).strip()


def _split_heading(body: str) -> tuple[str, str, str]:
    """``body`` -> ``(version, title, date)``; title falls back to the version."""
    date = ""
    match = _DATE.search(body)
    if match:
        date = match.group("date")
        body = body[: match.start()].strip()
    parts = _DASH.split(body, maxsplit=1)
    version = _plain(parts[0])
    title = _plain(parts[1]) if len(parts) > 1 else ""
    return version, title or version, date


def parse_changelog(text: str, note_limit: int = DEFAULT_NOTES) -> list[dict]:
    """Every ``## `` heading becomes one entry with up to ``note_limit`` bullets.

    A bullet that wraps onto the next line (the house style indents the continuation by two
    spaces) is joined back into one note; a note is never dropped silently - the payload's
    ``counts.notes`` counts what was kept and ``counts.notesDropped`` what the cap cut.
    """
    entries: list[dict] = []
    version = title = date = ""
    notes: list[str] = []
    buffer: list[str] | None = None

    def flush_note() -> None:
        nonlocal buffer
        if buffer is not None:
            note = _plain(" ".join(buffer))
            if note:
                notes.append(note)
            buffer = None

    def flush_entry() -> None:
        nonlocal notes
        flush_note()
        if not version:
            notes = []
            return
        if note_limit > 0:
            entries.append(
                {
                    "version": version,
                    "title": title,
                    "date": date,
                    "notes": notes[:note_limit],
                    "notesDropped": max(0, len(notes) - note_limit),
                }
            )
        else:
            entries.append(
                {
                    "version": version,
                    "title": title,
                    "date": date,
                    "notes": [],
                    "notesDropped": len(notes),
                }
            )
        notes = []

    for raw in text.splitlines():
        heading = _HEADING.match(raw)
        if heading:
            flush_entry()
            version, title, date = _split_heading(heading.group("body"))
            notes = []
            buffer = None
            continue
        if not version:
            continue
        stripped = raw.strip()
        if not stripped:
            flush_note()
            continue
        if stripped.startswith("- "):
            flush_note()
            buffer = [stripped[2:]]
            continue
        if buffer is not None and raw.startswith((" ", "\t")):
            buffer.append(stripped)  # continuation of the previous bullet
            continue
        if stripped.startswith("#"):
            continue
        flush_note()
    flush_entry()
    return entries


def build_payload(
    changelog_entries: list[dict],
    version: str,
    data: str,
    source: str,
    entry_limit: int = DEFAULT_ENTRIES,
    note_clip: int = DEFAULT_CLIP,
) -> dict:
    """The whole announcements table, build entry first.

    The ``build`` entry is what the screen shows at the top: the compiled-in version line, so a
    player reading the announcements can see which build they are on without a network call.
    Notes are clipped to one screen line each (``note_clip``); ``counts.notesClipped`` says how
    many were shortened, so nothing is quietly rewritten.
    """
    kept = changelog_entries[: max(0, entry_limit)]
    clipped = 0

    def clip(notes: list[str]) -> list[str]:
        nonlocal clipped
        out = []
        for note in notes:
            cut = _clip(note, note_clip)
            if cut != note:
                clipped += 1
            out.append(cut)
        return out

    items: list[dict] = [
        {
            "id": "build",
            "kind": "build",
            "version": version,
            "title": "当前构建",
            "date": "",
            "notes": [
                f"PVZ2SHUTTLE {version}",
                f"PvZ2 数据版本 {data}",
                "公告与版本都在本地编译，没有联网查询",
            ],
            "notesDropped": 0,
        }
    ]
    for index, entry in enumerate(kept):
        items.append(
            {
                "id": f"changelog:{index}:{entry['version']}",
                "kind": "changelog",
                "version": entry["version"],
                "title": entry["title"],
                "date": entry["date"],
                "notes": clip(list(entry["notes"])),
                "notesDropped": entry["notesDropped"],
            }
        )
    dropped = max(0, len(changelog_entries) - len(kept))
    counts = {
        "entries": len(items),
        "build": 1,
        "changelog": len(kept),
        "changelogTotal": len(changelog_entries),
        "changelogDropped": dropped,
        "notes": sum(len(item["notes"]) for item in items),
        "notesDropped": sum(int(item["notesDropped"]) for item in items),
        "notesClipped": clipped,
    }
    body = {
        "format": FORMAT,
        "source": source,
        "build": {"version": version, "data": data},
        "counts": counts,
        "entries": items,
    }
    return {"generated": stamp(body), **body}


def render_json(payload: dict) -> str:
    return _dumps(payload) + "\n"


def summarize(payload: dict) -> str:
    counts = payload["counts"]
    build = payload["build"]
    return (
        f"entries={counts['entries']} (build 1 + changelog {counts['changelog']}"
        f"/{counts['changelogTotal']}) notes={counts['notes']}"
        f" dropped={counts['notesDropped']} clipped={counts['notesClipped']}"
        f" build={build['version']}/{build['data']}"
    )


def compile_news(
    changelog: Path = DEFAULT_CHANGELOG,
    cmake: Path = DEFAULT_CMAKE,
    entries: int = DEFAULT_ENTRIES,
    notes: int = DEFAULT_NOTES,
    clip: int = DEFAULT_CLIP,
) -> dict:
    try:
        text = changelog.read_text(encoding="utf-8")
    except OSError as error:
        raise NewsError(f"{changelog}: cannot read ({error.strerror or error})") from error
    version, data = read_versions(cmake)
    parsed = parse_changelog(text, notes)
    if not parsed:
        raise NewsError(f"{changelog}: no `## <version> — <title>` heading to compile")
    return build_payload(parsed, version, data, changelog.name, entries, clip)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--changelog", type=Path, default=DEFAULT_CHANGELOG)
    parser.add_argument("--cmake", type=Path, default=DEFAULT_CMAKE)
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT)
    parser.add_argument("-n", "--entries", type=int, default=DEFAULT_ENTRIES,
                        help=f"how many changelog entries to keep (default {DEFAULT_ENTRIES})")
    parser.add_argument("--notes", type=int, default=DEFAULT_NOTES,
                        help=f"how many bullet points per entry (default {DEFAULT_NOTES})")
    parser.add_argument("--clip", type=int, default=DEFAULT_CLIP,
                        help=f"cut a note to this many characters (default {DEFAULT_CLIP}, 0 = off)")
    parser.add_argument("--check", action="store_true", help="compare with the file on disk")
    parser.add_argument("--dry-run", action="store_true", help="summary only, write nothing")
    args = parser.parse_args(argv)

    try:
        payload = compile_news(args.changelog, args.cmake, args.entries, args.notes, args.clip)
    except NewsError as error:
        print(f"[fail] {error}", file=sys.stderr)
        return 2
    text = render_json(payload)
    print(f"news: {summarize(payload)}")

    if args.check:
        if not args.out.exists():
            print(f"[fail] missing {args.out}", file=sys.stderr)
            print("产物需要重新生成：python tools/contentc/news.py", file=sys.stderr)
            return 2
        if args.out.read_text(encoding="utf-8") != text:
            print(f"[fail] {args.out} is stale", file=sys.stderr)
            print("产物需要重新生成：python tools/contentc/news.py", file=sys.stderr)
            return 2
        print(f"[ok] {args.out} is current ({payload['generated']})")
        return 0

    if args.dry_run:
        print("dry run: nothing written")
        return 0

    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(text.encode("utf-8"))  # LF on every platform: --check compares bytes
    print(f"wrote {args.out} ({args.out.stat().st_size:,} B, {payload['generated']})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
