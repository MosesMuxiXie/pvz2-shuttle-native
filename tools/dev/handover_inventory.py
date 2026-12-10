"""Record which files a clean checkout of this branch still needs.

The plan's hand-over baseline asks for two things that this module answers with data:
which paths the build actually reads (parsed from `native/CMakeLists.txt`, never guessed),
and what the current work tree looks like once local evidence is filtered out. The digest
is over `path NUL sha256` lines so an unchanged tree reproduces it exactly.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import re
import subprocess
import sys

BUILD_FILES = ("native/CMakeLists.txt",)

CLASSES = (
    ("native/src/", "source"),
    ("native/tests/", "source"),
    ("native/cmake/", "source"),
    ("native/CMakeLists.txt", "source"),
    ("tools/", "tooling"),
    ("scripts/", "tooling"),
    ("content/", "content"),
    ("docs/", "docs"),
    ("installer/", "distribution"),
    ("VERSION", "distribution"),
    ("LICENSE", "distribution"),
    ("SHA256SUMS.txt", "distribution"),
    ("game/", "python"),
    ("tests/", "python"),
    ("packaging/", "python"),
    ("main.py", "python"),
    ("requirements.txt", "python"),
    ("run.bat", "python"),
    ("native/README.md", "docs"),
)

LOCAL_EVIDENCE = ("build/", ".superpowers/", ".codex/", ".git/", "dist/")

LOCAL_EVIDENCE_FILES = ("audit.json", "e.txt", "err.txt", "o.txt", ".git")

REPO_METADATA = (".gitattributes", ".gitignore", ".gitmodules")

LOCAL_EVIDENCE_PARTS = ("__pycache__/",)

TARGET = re.compile(r"^\s*(add_library|add_executable|target_sources)\s*\(([^)]*)\)")
INCLUDE = re.compile(r"^\s*include\s*\(\s*(cmake/[^)\s]+)\s*\)")
SOURCE = re.compile(r"\b(?:src|tests|cmake)/[\w./-]+\.(?:cpp|hpp|h|cmake)\b")


def read_required_inputs(text: str, prefix: str = "native/") -> list[str]:
    found: set[str] = set()
    body: list[str] = []
    depth = 0
    for line in text.splitlines():
        body.append(line)
        depth += line.count("(") - line.count(")")
        if depth <= 0:
            joined = " ".join(body)
            for match in INCLUDE.finditer(joined):
                found.add(prefix + match.group(1))
            for match in TARGET.finditer(joined):
                for source in SOURCE.findall(match.group(2)):
                    found.add(prefix + source)
            body = []
            depth = 0
    return sorted(found)


def classify(relative: str) -> str:
    normalized = relative.replace("\\", "/").rstrip("/")
    for prefix, name in LOCAL_EVIDENCE_CLASS.items():
        if normalized == prefix or normalized.startswith(prefix):
            return "local-evidence"
    if normalized in LOCAL_EVIDENCE_FILES:
        return "local-evidence"
    if any(part in normalized for part in LOCAL_EVIDENCE_PARTS):
        return "local-evidence"
    for prefix, name in CLASSES:
        if normalized == prefix or normalized.startswith(prefix):
            return name
    if normalized in REPO_METADATA:
        return "distribution"
    if normalized.startswith(".github/"):
        return "tooling"
    if "/" not in normalized and normalized.lower().endswith(".md"):
        return "docs"
    return "unknown"


LOCAL_EVIDENCE_CLASS = {name: "local-evidence" for name in LOCAL_EVIDENCE}


def digest_bytes(path: pathlib.Path) -> str:
    hasher = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            hasher.update(chunk)
    return hasher.hexdigest()


def normalize_state(state: str) -> str:
    """Accept both a raw `git status` code and a word, so callers can pass either."""
    text = state.strip()
    if text == "??" or text == "untracked":
        return "untracked"
    if text in {"M", "MM", "AM", "modified"}:
        return "modified"
    return text or "tracked"


def walk(root: pathlib.Path) -> list[str]:
    """Every file the digest speaks about, local evidence and unknowns excluded."""
    found, _ = walk_all(root)
    return [relative for relative, name in found if name != "unknown"]


def walk_all(root: pathlib.Path) -> tuple[list[tuple[str, str]], list[dict]]:
    """Every file below `root`, pruning local evidence before descending.

    Evidence trees (build outputs, framework caches) can hold thousands of files and
    directories this process is not allowed to read. Classifying each entry before
    descending keeps them out of the walk entirely, and a directory that still cannot be
    listed is reported instead of aborting the whole inventory.
    """
    found: list[tuple[str, str]] = []
    errors: list[dict] = []
    stack: list[tuple[pathlib.Path, str]] = [(root, "")]
    while stack:
        directory, prefix = stack.pop()
        try:
            with os.scandir(directory) as entries:
                children = list(entries)
        except OSError as error:
            errors.append({"path": prefix.rstrip("/") or ".", "error": describe(error)})
            continue
        for entry in children:
            relative = f"{prefix}{entry.name}"
            name = classify(relative)
            if name == "local-evidence":
                continue
            try:
                is_directory = entry.is_dir(follow_symlinks=False)
            except OSError as error:
                errors.append({"path": relative, "error": describe(error)})
                continue
            if is_directory:
                stack.append((pathlib.Path(entry.path), relative + "/"))
            else:
                found.append((relative, name))
    return found, errors


def describe(error: OSError) -> str:
    return f"{type(error).__name__}: {error}"


def read_changes(root: pathlib.Path) -> list[tuple[str, str]]:
    result = subprocess.run(["git", "status", "--porcelain"], cwd=root,
                            capture_output=True, text=True)
    if result.returncode != 0:
        return []
    changes: list[tuple[str, str]] = []
    for line in result.stdout.splitlines():
        if len(line) < 4:
            continue
        code, path = line[:2], line[3:]
        state = "untracked" if code == "??" else "modified"
        changes.append((state, path.replace('"', "").strip()))
    return changes


def scan(root: pathlib.Path, required: list[str] | None = None,
         changes: list[tuple[str, str]] | None = None) -> dict:
    root = root.resolve()
    if required is None:
        required = []
        for relative in BUILD_FILES:
            path = root / relative
            if path.is_file():
                required.extend(read_required_inputs(path.read_text(encoding="utf-8")))
    if changes is None:
        changes = read_changes(root)

    file_states: dict[str, str] = {}
    tree_states: list[tuple[str, str]] = []
    for raw_state, path in changes:
        state = normalize_state(raw_state)
        if path.endswith("/"):
            tree_states.append((path, state))
        else:
            file_states[path] = state
    required_set = set(required)

    def state_of(relative: str) -> str:
        if relative in file_states:
            return file_states[relative]
        for prefix, state in tree_states:
            if relative.startswith(prefix):
                return state
        return "required" if relative in required_set else "tracked"

    entries: list[dict] = []
    missing: list[str] = []
    unknown: set[str] = set()
    scanned, errors = walk_all(root)
    known = [relative for relative, name in scanned if name != "unknown"]
    for relative, name in scanned:
        if name == "unknown":
            unknown.add(relative)
    for relative in sorted(set(known) | set(file_states)):
        name = classify(relative)
        if name == "local-evidence":
            continue
        path = root / relative
        try:
            size = path.stat().st_size
            digest = digest_bytes(path)
        except FileNotFoundError:
            missing.append(relative)
            continue
        except OSError as error:
            # A file this account may see but not read cannot stand in for a hand-over
            # input: keep the path and the failure so the run is refused, not averaged.
            errors.append({"path": relative, "error": describe(error)})
            continue
        entries.append({
            "path": relative,
            "class": name,
            "state": state_of(relative),
            "size": size,
            "sha256": digest,
        })
    present = {row["path"] for row in entries}
    required_missing = sorted(relative for relative in required_set
                              if relative not in present)
    for relative in required_missing:
        if relative not in missing:
            missing.append(relative)

    totals: dict[str, int] = {name: 0 for _, name in CLASSES}
    totals.update({"local-evidence": 0, "unknown": 0})
    for row in entries:
        totals[row["class"]] = totals.get(row["class"], 0) + 1

    lines = "".join(f"{row['path']}\0{row['sha256']}\n" for row in sorted(entries, key=lambda r: r["path"]))
    return {
        "root": str(root),
        "digest": hashlib.sha256(lines.encode("utf-8")).hexdigest(),
        "required": len(required),
        "entries": entries,
        "missing": sorted(missing),
        "required_missing": required_missing,
        "unknown": sorted(unknown),
        "errors": sorted(errors, key=lambda row: row["path"]),
        "complete": not errors and not required_missing,
        "totals": totals,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", default=".")
    parser.add_argument("--out")
    args = parser.parse_args(argv)
    report = scan(pathlib.Path(args.root))
    if not report["complete"]:
        for row in report["errors"]:
            print(f"{row['path']}: {row['error']}", file=sys.stderr)
        for relative in report["required_missing"]:
            print(f"{relative}: required input is missing", file=sys.stderr)
        print(f"incomplete: {len(report['errors'])} unreadable path(s), "
              f"{len(report['required_missing'])} missing required input(s); "
              f"no hand-over record written", file=sys.stderr)
        return 2
    text = json.dumps(report, ensure_ascii=False, indent=1) + "\n"
    if args.out:
        pathlib.Path(args.out).write_text(text, encoding="utf-8")
        print(f"wrote {args.out}: digest {report['digest'][:16]}, "
              f"{len(report['entries'])} file(s), {len(report['missing'])} missing")
    else:
        sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
