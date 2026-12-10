"""Freeze and re-check the production inputs of a native release.

A release record is only worth something if it names the bytes that produced it. This
module hashes the four groups a desktop build actually consumes -- source, generated
content, build configuration and installer script -- so a build can be tied to one frozen
manifest, and any later edit, added input or removed input shows up as a mismatch instead
of silently reusing the old claim. Audit output lives under build/ and is never an input,
which is why the manifest can be written there.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import re
import sys

GROUPS = (
    ("source", ("native/src/", "native/tests/", "native/CMakeLists.txt")),
    ("content", ("content/",)),
    ("build", ("VERSION", "CMakePresets.json", "tools/build_native_windows.ps1")),
    ("installer", ("installer/", "tools/build_installer.ps1")),
    # What the installer copies beside the binary is a production input too: a notice
    # that no longer matches the compiled components ships with the release.
    ("packaging", ("NOTICE.md", "LICENSE")),
)

PRUNED_PARTS = ("__pycache__/",)

# A release is not allowed to succeed from an empty or half-checked-out tree: these are
# the files a Windows desktop build cannot start without, and the directories whose
# absence turns the manifest into a confident-looking zero.
REQUIRED_FILES = (
    "native/CMakeLists.txt",
    "VERSION",
    "tools/build_native_windows.ps1",
    "installer/PvZ2SHUTTLE-native.iss",
    "tools/build_installer.ps1",
    "NOTICE.md",
    "LICENSE",
)
REQUIRED_DIRECTORIES = ("native/src", "native/tests", "content", "installer")
DECLARE_PATTERN = re.compile(r"FetchContent_Declare\(\s*(\w+)(.*?)\)", re.S)
HASH_PATTERN = re.compile(r"URL_HASH\s+SHA256=([0-9a-f]{64})")
URL_PATTERN = re.compile(r"URL\s+(\S+)")


def group_of(relative: str) -> str | None:
    normalized = relative.replace("\\", "/")
    for name, prefixes in GROUPS:
        for prefix in prefixes:
            if normalized == prefix or normalized.startswith(prefix):
                return name
    return None


def digest_file(path: pathlib.Path) -> str:
    hasher = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            hasher.update(chunk)
    return hasher.hexdigest()


def declared_dependencies(cmakelists: pathlib.Path) -> dict[str, dict]:
    """Pinned dependency contracts, read from the file the build actually includes."""
    if not cmakelists.is_file():
        return {}
    text = cmakelists.read_text(encoding="utf-8", errors="replace")
    declared = {}
    for match in DECLARE_PATTERN.finditer(text):
        name, body = match.group(1), match.group(2)
        url = URL_PATTERN.search(body)
        digest = HASH_PATTERN.search(body)
        if digest is None:
            continue
        tag = ""
        if url is not None:
            tag_match = re.search(r"/refs/tags/([^/]+)$", url.group(1))
            tag = tag_match.group(1) if tag_match else url.group(1).rstrip("/").rsplit("/", 1)[-1]
        declared[name] = {"url": url.group(1) if url else None,
                          "sha256": digest.group(1), "version": tag}
    return declared


def scan_tree(path: pathlib.Path) -> tuple[str, int, list[dict]]:
    """Digest of a dependency source tree: every relative path and file hash."""
    root = path.resolve()
    rows: list[tuple[str, str]] = []
    errors: list[dict] = []
    stack: list[tuple[pathlib.Path, str]] = [(root, "")]
    while stack:
        directory, prefix = stack.pop()
        try:
            with os.scandir(directory) as scanned:
                children = list(scanned)
        except OSError as error:
            errors.append({"path": prefix.rstrip("/"), "error": f"{type(error).__name__}: {error}"})
            continue
        for entry in children:
            if entry.name == "__pycache__":
                continue
            relative = f"{prefix}{entry.name}"
            try:
                info = entry.stat(follow_symlinks=False)
                # macOS framework mirrors and junctions inside an unpacked dependency are
                # reparse points; opening them can be denied, and a Windows build never
                # consumes their targets. The link itself still participates in the digest.
                if getattr(info, "st_file_attributes", 0) & 0x400:
                    rows.append((relative, "reparse-point"))
                    continue
                is_directory = entry.is_dir(follow_symlinks=False)
            except OSError as error:
                errors.append({"path": relative, "error": f"{type(error).__name__}: {error}"})
                continue
            if is_directory:
                stack.append((pathlib.Path(entry.path), relative + "/"))
                continue
            try:
                rows.append((relative, digest_file(pathlib.Path(entry.path))))
            except OSError as error:
                errors.append({"path": relative, "error": f"{type(error).__name__}: {error}"})
    rows.sort()
    hasher = hashlib.sha256()
    for relative, digest in rows:
        hasher.update(f"{relative}\0{digest}\0".encode("utf-8"))
    return hasher.hexdigest(), len(rows), errors


def collect(root: pathlib.Path) -> tuple[list[dict], list[dict]]:
    root = root.resolve()
    entries: list[dict] = []
    errors: list[dict] = []

    def add(relative: str, path: pathlib.Path) -> None:
        group = group_of(relative)
        if group is None:
            return
        if any(part in relative for part in PRUNED_PARTS):
            return
        try:
            entries.append({
                "path": relative,
                "group": group,
                "size": path.stat().st_size,
                "sha256": digest_file(path),
            })
        except OSError as error:
            errors.append({"path": relative, "error": f"{type(error).__name__}: {error}"})

    for relative in sorted({prefix for _, prefixes in GROUPS for prefix in prefixes}):
        target = root / relative.rstrip("/")
        if target.is_file():
            add(relative.rstrip("/"), target)
        elif target.is_dir():
            stack: list[tuple[pathlib.Path, str]] = [(target, relative if relative.endswith("/") else relative + "/")]
            while stack:
                directory, prefix = stack.pop()
                try:
                    with os.scandir(directory) as scanned:
                        children = list(scanned)
                except OSError as error:
                    errors.append({"path": prefix.rstrip("/"), "error": f"{type(error).__name__}: {error}"})
                    continue
                for entry in children:
                    child = f"{prefix}{entry.name}"
                    try:
                        directory_child = entry.is_dir(follow_symlinks=False)
                    except OSError as error:
                        errors.append({"path": child, "error": f"{type(error).__name__}: {error}"})
                        continue
                    if directory_child:
                        stack.append((pathlib.Path(entry.path), child + "/"))
                    else:
                        add(child, pathlib.Path(entry.path))
    entries.sort(key=lambda row: row["path"])
    errors.sort(key=lambda row: row["path"])
    return entries, errors


def tree_digest(entries: list[dict]) -> str:
    lines = "".join(f"{row['path']}\0{row['sha256']}\n" for row in entries)
    return hashlib.sha256(lines.encode("utf-8")).hexdigest()


def freeze(root: pathlib.Path, tools: dict[str, str] | None = None,
           dependencies: dict[str, pathlib.Path] | None = None) -> dict:
    root = pathlib.Path(root).resolve()
    entries, errors = collect(root)
    present = {row["path"] for row in entries}
    for relative in REQUIRED_FILES:
        if relative not in present:
            errors.append({"path": relative, "error": "missing required release input"})
    for relative in REQUIRED_DIRECTORIES:
        prefix = relative.rstrip("/") + "/"
        if not any(path.startswith(prefix) for path in present):
            errors.append({"path": relative, "error": "required input directory is empty or absent"})
    declared = declared_dependencies(root / "native/CMakeLists.txt")
    dependency_rows = []
    for name in sorted(declared):
        source = (dependencies or {}).get(name)
        if source is None:
            errors.append({"path": f"dependency:{name}",
                           "error": "missing dependency source; pass --dependency NAME=PATH"})
            continue
        source = pathlib.Path(source)
        digest, files, dependency_errors = scan_tree(source)
        errors.extend({"path": f"dependency:{name}/{row['path']}", "error": row["error"]}
                      for row in dependency_errors)
        try:
            stored = os.path.relpath(source.resolve(), root)
        except ValueError:
            stored = str(source.resolve())
        dependency_rows.append({"name": name, "path": stored, "digest": digest,
                                "files": files, **declared[name]})
    errors.sort(key=lambda row: row["path"])
    return {
        "version": 1,
        "root": str(pathlib.Path(root).resolve()),
        "digest": tree_digest(entries),
        "entries": entries,
        "errors": errors,
        "complete": not errors,
        "tools": dict(sorted((tools or {}).items())),
        "dependencies": dependency_rows,
    }


def verify(root: pathlib.Path, manifest: dict) -> dict:
    listed = manifest.get("entries", [])
    expected_digest = tree_digest(listed)
    problems: list[dict] = []
    if manifest.get("digest") != expected_digest:
        problems.append({
            "kind": "manifest-digest",
            "path": "",
            "expected": manifest.get("digest"),
            "actual": expected_digest,
        })
    for dependency in manifest.get("dependencies", []):
        path = pathlib.Path(dependency.get("path", ""))
        if not path.is_absolute():
            path = pathlib.Path(root) / path
        name = dependency.get("name", "?")
        if not path.is_dir():
            problems.append({"kind": "dependency-missing", "path": f"dependency:{name}",
                             "expected": dependency.get("digest"), "actual": None})
            continue
        digest, files, dependency_errors = scan_tree(path)
        problems.extend({"kind": "dependency-unreadable",
                         "path": f"dependency:{name}/{row['path']}", **row}
                        for row in dependency_errors)
        if digest != dependency.get("digest") or files != dependency.get("files"):
            problems.append({"kind": "dependency-changed", "path": f"dependency:{name}",
                             "expected": dependency.get("digest"), "actual": digest,
                             "expected_files": dependency.get("files"), "actual_files": files})
    current, errors = collect(root)
    problems.extend({"kind": "unreadable", **row} for row in errors)
    current_by_path = {row["path"]: row for row in current}
    listed_by_path = {row["path"]: row for row in listed}
    for relative in sorted(listed_by_path.keys() - current_by_path.keys()):
        problems.append({"kind": "missing", "path": relative,
                         "expected": listed_by_path[relative]["sha256"], "actual": None})
    for relative in sorted(current_by_path.keys() - listed_by_path.keys()):
        problems.append({"kind": "added", "path": relative,
                         "expected": None, "actual": current_by_path[relative]["sha256"]})
    for relative in sorted(current_by_path.keys() & listed_by_path.keys()):
        if current_by_path[relative]["sha256"] != listed_by_path[relative]["sha256"]:
            problems.append({"kind": "changed", "path": relative,
                             "expected": listed_by_path[relative]["sha256"],
                             "actual": current_by_path[relative]["sha256"]})
    return {
        "root": str(pathlib.Path(root).resolve()),
        "manifest_digest": manifest.get("digest"),
        "digest": tree_digest(current),
        "entries": len(current),
        "problems": problems,
        "complete": not problems,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("freeze", "verify"))
    parser.add_argument("--root", default=".")
    parser.add_argument("--out", help="freeze: manifest path; verify: report path")
    parser.add_argument("--manifest", help="verify: frozen manifest")
    parser.add_argument("--tool", action="append", default=[],
                        metavar="NAME=VERSION", help="freeze: record a tool version")
    parser.add_argument("--dependency", action="append", default=[],
                        metavar="NAME=PATH", help="freeze: local source tree of a pinned dependency")
    args = parser.parse_args(argv)
    root = pathlib.Path(args.root)

    if args.action == "freeze":
        tools = {}
        for item in args.tool:
            name, _, version = item.partition("=")
            tools[name] = version
        dependencies = {}
        for item in args.dependency:
            name, _, value = item.partition("=")
            dependencies[name] = pathlib.Path(value)
        report = freeze(root, tools, dependencies)
        if not report["complete"]:
            for row in report["errors"]:
                print(f"{row['path']}: {row['error']}", file=sys.stderr)
            print("input freeze is incomplete; no manifest written", file=sys.stderr)
            return 2
        text = json.dumps(report, ensure_ascii=False, indent=1) + "\n"
        if args.out:
            out = pathlib.Path(args.out)
            out.parent.mkdir(parents=True, exist_ok=True)
            out.write_text(text, encoding="utf-8")
            print(f"froze {args.out}: digest {report['digest'][:16]}, {len(report['entries'])} input(s)")
        else:
            sys.stdout.write(text)
        return 0

    if not args.manifest:
        parser.error("verify needs --manifest")
    manifest = json.loads(pathlib.Path(args.manifest).read_text(encoding="utf-8"))
    report = verify(root, manifest)
    text = json.dumps(report, ensure_ascii=False, indent=1) + "\n"
    if args.out:
        pathlib.Path(args.out).write_text(text, encoding="utf-8")
    else:
        sys.stdout.write(text)
    if not report["complete"]:
        for row in report["problems"][:40]:
            print(f"{row['kind']}: {row['path']}", file=sys.stderr)
        print(f"inputs do not match the frozen manifest ({len(report['problems'])} problem(s))",
              file=sys.stderr)
        return 2
    print(f"inputs match: digest {report['digest'][:16]}, {report['entries']} input(s)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
