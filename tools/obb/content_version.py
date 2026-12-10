"""Record which derived content the reviewed build was selected against.

`content_at_selection` is the digest set the active reference wrote down when the build was
approved. `content_current` is what the work tree holds now. The two are allowed to differ,
but never silently: every drifting digest has to appear in `history` with a reason, so a
change cannot be absorbed by rewriting the record (W12-05).

The record is evidence, not a cache. Rewriting `content_at_selection` to match the tree is
exactly the move this file exists to make visible, and `check` refuses it.
"""

from __future__ import annotations

import argparse
import datetime
import hashlib
import copy
import json
import pathlib
import sys

CONTENT_FILES = {
    "inventory_sha256": "content/native/artifacts.json",
    "source_manifest_sha256": "content/native/source_manifest.json",
    "sun_droppers_sha256": "content/native/sun_droppers.json",
    "entrypoints_sha256": "content/native/entrypoints.json",
}

REFERENCE = "docs/evidence/active-reference.json"
RECORD = "docs/evidence/content-current.json"
STATUSES = ("verified", "unattributed")

# Every verification report has to name all five inputs it read, by role. A report that
# names one of them can be checked against a tree it never opened, so the set is required and
# the missing roles are reported by name (round-16 Task 3C).
REQUIRED_INPUTS = {
    "blob": "docs/evidence/obb/composite-shell.bin",
    "decoder": "docs/evidence/obb/rton_decode.py",
    "entries": "content/native/entrypoints.json",
    "manifest": "content/native/source_manifest.json",
    "ledger": "docs/evidence/sun-dropper-sources.json",
}

# Historical reports keep the logical input path and name an immutable copy through
# `input_snapshots`, so a later legitimate change to the input cannot turn an honest report
# into a forgery - and nothing is ever re-signed in place.
SNAPSHOT_ROOT = "docs/evidence/snapshots"


def digest(path: pathlib.Path) -> str:
    hasher = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1 << 20), b""):
            hasher.update(block)
    return hasher.hexdigest()


def snapshot(root: pathlib.Path) -> dict:
    """The four digests the native build compares itself against."""
    root = pathlib.Path(root)
    return {name: digest(root / relative) for name, relative in CONTENT_FILES.items()}


def selection(root: pathlib.Path) -> dict:
    """What the active reference recorded, in the same shape as `snapshot`."""
    root = pathlib.Path(root)
    recorded = json.loads((root / REFERENCE).read_text(encoding="utf-8"))["content"]
    return {name: recorded[name] for name in CONTENT_FILES}


def drift(at_selection: dict, current: dict) -> dict:
    return {name: {"at_selection": at_selection.get(name), "current": current.get(name)}
            for name in CONTENT_FILES
            if at_selection.get(name) != current.get(name)}


def build(root: pathlib.Path, measured_utc: str | None = None,
          previous: dict | None = None) -> dict:
    """The record for this tree, keeping any history it already had.

    `previous` is the record on disk: its history is evidence and is carried forward
    unchanged except for the entry that describes the current drift, which is refreshed
    rather than duplicated.
    """
    root = pathlib.Path(root)
    at_selection = selection(root)
    current = snapshot(root)
    moved = drift(at_selection, current)
    # The previous record is evidence: copy it instead of editing it, so a caller holding the
    # old object still sees what was written before (W12-05 history overwrite). A history row
    # that is not an object is refused here, before anything is written, because dropping it
    # would quietly rewrite the record's evidence (round-16 Task 3D).
    previous_history = (previous or {}).get("history") or []
    if not isinstance(previous_history, list):
        raise ValueError("the previous record's history is not a list")
    for position, item in enumerate(previous_history):
        if not isinstance(item, dict):
            raise ValueError(f"the previous record's history row {position} is not an object")
    history = copy.deepcopy(previous_history)
    if moved:
        entry = {
            "utc": measured_utc or datetime.datetime.now(datetime.timezone.utc)
            .replace(microsecond=0).isoformat().replace("+00:00", "Z"),
            "files": sorted(moved),
            "at_selection": {name: moved[name]["at_selection"] for name in sorted(moved)},
            "current": {name: moved[name]["current"] for name in sorted(moved)},
            "status": "unattributed",
            "reason": "digests drifted after the reference was selected; recorded in round 13 "
                      "as W12-05 and not yet attributed to a reviewed data change",
            "verified_by": None,
        }
        # Appending is the only write. Only the newest entry for these files speaks for the
        # tree, so a measurement that repeats the newest one adds nothing - but returning to a
        # state an older entry already described is still a new measurement (round-16 Task 3D).
        newest = None
        for existing in history:
            if sorted(existing.get("files") or []) == sorted(moved):
                newest = existing
        if not (newest is not None
                and (newest.get("current") or {}) == entry["current"]
                and newest.get("at_selection") == entry["at_selection"]):
            history.append(entry)
    return {
        "schema": 1,
        "recorded_for": json.loads((root / REFERENCE).read_text(encoding="utf-8"))["id"],
        "content_at_selection": at_selection,
        "content_current": current,
        "files": dict(CONTENT_FILES),
        "history": history,
    }


def is_digest(value) -> bool:
    return isinstance(value, str) and len(value) == 64 and all(
        character in "0123456789abcdef" for character in value)


def report_problems(root: pathlib.Path, reference: dict, relative: str, files,
                    digests, verify_changed: bool = True,
                    historical: bool = False) -> tuple[list[str], list[str]]:
    """What is wrong with a `verified` claim's report, and what merely needs migrating.

    A digest-bearing report is the only thing that can turn an unexplained drift into a
    reviewed one: the status alone is a label anyone can type (W12-05). Every report has to
    name all five inputs it read, and a report that has since been superseded is judged
    against the frozen copies it names - never against the files as they are today, which
    would call an honest earlier report a forgery (round-16 Task 3C).
    """
    path = pathlib.Path(root) / relative
    if not path.exists():
        return [f"the verification report {relative} does not exist"], []
    try:
        report = json.loads(path.read_text(encoding="utf-8"))
    except ValueError:
        return [f"the verification report {relative} is not JSON"], []
    if not isinstance(report, dict) or report.get("schema") != 1:
        return [f"the verification report {relative} is not schema 1"], []
    problems, cautions = [], []
    if report.get("baseline") != reference.get("id"):
        problems.append(
            f"the verification report {relative} was measured against {report.get('baseline')!r}, "
            f"not {reference.get('id')!r}")
    if (report.get("checks") or {}).get("complete") is not True:
        problems.append(f"the verification report {relative} did not pass")
    recorded = report.get("content") or {}
    for name in sorted(files):
        if recorded.get(name) != digests.get(name):
            problems.append(f"the verification report {relative} pins another {name}")
    inputs = report.get("inputs") or {}
    if not isinstance(inputs, dict) or not inputs:
        problems.append(f"the verification report {relative} records no input digests")
    else:
        missing = sorted(set(REQUIRED_INPUTS.values()) - set(inputs))
        for named in missing:
            roles = [role for role, path_of in REQUIRED_INPUTS.items() if path_of == named]
            problems.append(
                f"the verification report {relative} does not record the {roles[0]} input "
                f"({named})")
        if historical:
            frozen_problems, frozen_cautions = snapshot_problems(
                root, relative, inputs, report.get("input_snapshots"))
            problems.extend(frozen_problems)
            cautions.extend(frozen_cautions)
        else:
            problems.extend(material_problems(root, relative, inputs, "input", "records"))
    if verify_changed and report.get("changed"):
        problems.extend(material_problems(root, relative, report.get("changed"),
                                          "changed file", "recorded"))
    return problems, cautions


def snapshot_problems(root: pathlib.Path, report_relative: str, inputs: dict,
                      snapshots) -> tuple[list[str], list[str]]:
    """What is wrong with a superseded report's frozen inputs, and what needs migrating.

    The logical path stays in `inputs`; `input_snapshots` maps it to an immutable copy under
    the snapshot root. A report written before that map existed is a migration warning - its
    own bytes are unchanged evidence and nothing re-signs it - while a copy whose bytes moved
    is an error. The live input is never consulted here.
    """
    if not isinstance(snapshots, dict):
        return [], [f"the verification report {report_relative} names no input_snapshots, so it "
                    "cannot be re-checked after its inputs changed; it needs migration"]
    problems, cautions = [], []
    for name, value in sorted(inputs.items()):
        if not is_digest(value):
            continue
        copy = snapshots.get(name)
        if not isinstance(copy, str) or not copy:
            cautions.append(
                f"the verification report {report_relative} has no frozen copy of {name}; it "
                "needs migration")
            continue
        frozen = pathlib.Path(root) / copy
        if not frozen.is_file():
            problems.append(
                f"the verification report {report_relative} names a frozen copy that is "
                f"missing: {copy}")
            continue
        if digest(frozen) != value:
            problems.append(
                f"the frozen copy {copy} is not the {name} digest this report recorded")
    return problems, cautions


def material_problems(root: pathlib.Path, report_relative: str, materials,
                      label: str, verb: str) -> list[str]:
    """Why the paths a report names are not the bytes it claims to have measured.

    A digest is only evidence when the file it names still hashes to it: a report whose
    input digests were typed in by hand (or whose snapshot has since moved) proves nothing
    about this tree (W12-05).
    """
    if not isinstance(materials, dict):
        return [f"the verification report {report_relative} does not name its {label}s as a map"]
    problems = []
    for name, value in sorted(materials.items()):
        if not isinstance(name, str) or not name:
            problems.append(
                f"the verification report {report_relative} names a {label} with no path: {name!r}")
            continue
        if not is_digest(value):
            problems.append(
                f"the verification report {report_relative} {verb} a {label} digest that is "
                f"not a sha256 for {name}: {value!r}")
            continue
        path = pathlib.Path(root) / name
        if not path.is_file():
            problems.append(
                f"the verification report {report_relative} names a {label} that is missing: {name}")
            continue
        if digest(path) != value:
            problems.append(
                f"the verification report {report_relative} {verb} another {label} digest for "
                f"{name}: the file is {digest(path)}")
    return problems


def check(record, root: pathlib.Path, reference: dict | None = None) -> dict:
    """Errors mean the record is wrong; warnings mean the drift is still unexplained."""
    root = pathlib.Path(root)
    report = {"errors": [], "warnings": [], "drift": {}}
    if not isinstance(record, dict) or record.get("schema") != 1:
        report["errors"].append("the content record is not schema 1")
        return report
    if reference is None:
        reference = json.loads((root / REFERENCE).read_text(encoding="utf-8"))
    if record.get("recorded_for") != reference.get("id"):
        report["errors"].append(
            f"recorded_for names {record.get('recorded_for')!r}, not the active reference "
            f"{reference.get('id')!r}")
    recorded = reference.get("content") or {}
    at_selection = record.get("content_at_selection") or {}
    current = record.get("content_current") or {}
    if set(at_selection) != set(CONTENT_FILES):
        report["errors"].append("content_at_selection does not cover the pinned content files")
    for name in CONTENT_FILES:
        if name in recorded and at_selection.get(name) != recorded[name]:
            report["errors"].append(
                f"content_at_selection.{name} was rewritten; the active reference records "
                f"{recorded[name]}")
    measured = snapshot(root)
    for name in CONTENT_FILES:
        if current.get(name) != measured[name]:
            report["errors"].append(
                f"content_current.{name} does not describe the work tree ({measured[name]})")
    report["drift"] = drift(at_selection, measured)
    history = record.get("history") or []
    # The newest entry for a field is the one that speaks about the work tree; older entries
    # are the record of what was measured then, so their `changed` materials cannot be hashed
    # against today's files (only their inputs, which never move).
    latest = {}
    for position, item in enumerate(history):
        if isinstance(item, dict):
            for name in item.get("files") or []:
                latest[name] = position
    for position, item in enumerate(history):
        if not isinstance(item, dict):
            report["errors"].append(f"history entry {position} is not an object")
            continue
        files = set(item.get("files") or [])
        if not files:
            report["errors"].append("a history entry names no file")
        if not item.get("reason"):
            report["errors"].append("a history entry gives no reason")
        status = item.get("status")
        if status not in STATUSES:
            report["errors"].append(f"a history entry has an unknown status {status!r}")
        for name in files:
            if name not in CONTENT_FILES:
                report["errors"].append(f"a history entry names an unknown field {name}")
        selected_here = item.get("at_selection") or {}
        current_here = item.get("current") or {}
        if set(selected_here) != files:
            report["errors"].append(
                "a history entry does not pin the selected digest of every file it names")
        if set(current_here) != files:
            report["errors"].append(
                "a history entry does not record the current digest of every file it names")
        for name in files & set(CONTENT_FILES):
            if selected_here.get(name) != at_selection.get(name):
                report["errors"].append(f"a history entry rewrites the selected {name}")
            for label, value in (("selected", selected_here.get(name)),
                                 ("current", current_here.get(name))):
                if not is_digest(value):
                    report["errors"].append(
                        f"a history entry has a {label} {name} that is not a sha256")
        if status == "verified":
            verified_by = item.get("verified_by")
            verified_sha = item.get("verified_by_sha256")
            if not isinstance(verified_by, str) or not verified_by:
                report["errors"].append("a verified history entry names no verification report")
            else:
                superseded = bool(files) and all(latest.get(name, position) > position
                                                 for name in files)
                problems, cautions = report_problems(
                    root, reference, verified_by, files, current_here,
                    verify_changed=not superseded, historical=superseded)
                report["warnings"].extend(cautions)
                if not verified_sha:
                    # A report path is not evidence by itself: an entry written before the
                    # digest was required must say it needs migration, never be re-signed.
                    report["warnings"].append(
                        f"the verified history entry for {sorted(files)} predates "
                        "verified_by_sha256 and needs migration")
                elif not is_digest(verified_sha):
                    problems.append(
                        f"the history entry has a verified_by_sha256 that is not a sha256: "
                        f"{verified_sha!r}")
                else:
                    report_path = pathlib.Path(root) / verified_by
                    if report_path.exists() and digest(report_path) != verified_sha:
                        problems.append(
                            f"the verification report {verified_by} is not the bytes this entry "
                            "was signed against")
                report["errors"].extend(problems)
    for name in sorted(set(report["drift"]) - set(latest)):
        report["errors"].append(f"{name} drifted without a history entry")
    for name, position in sorted(latest.items()):
        item = history[position]
        if (item.get("current") or {}).get(name) != measured.get(name):
            report["errors"].append(
                f"the latest history entry for {name} does not describe the work tree")
        if item.get("status") == "unattributed" and name in report["drift"]:
            report["warnings"].append(f"{name} drifted and is still unattributed")
    return report


def write_record(root: pathlib.Path, relative: str = RECORD) -> tuple[str, int]:
    """Write the record, keeping its history; refuse to rewrite the selection it records."""
    root = pathlib.Path(root)
    target = root / relative
    existing = json.loads(target.read_text(encoding="utf-8")) if target.exists() else None
    if existing is not None and (existing.get("content_at_selection") or {}) != selection(root):
        raise ValueError("the recorded selection no longer matches the active reference; "
                         "the record is evidence for that selection and is not rewritten")
    payload = build(root, previous=existing)
    target.write_text(json.dumps(payload, indent=1, ensure_ascii=False) + "\n",
                      encoding="utf-8")
    added = len(payload["history"]) - len((existing or {}).get("history") or [])
    return ("initialized" if existing is None else f"appended {added} entry/entries",
            len(payload["history"]))


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", default=".")
    parser.add_argument("--record", default=RECORD)
    parser.add_argument("--write", action="store_true")
    args = parser.parse_args()
    root = pathlib.Path(args.root).resolve()
    target = root / args.record
    if args.write:
        try:
            state, count = write_record(root, args.record)
        except ValueError as refusal:
            print(f"error: {refusal}", file=sys.stderr)
            return 1
        print(f"wrote {args.record}: {count} drift record(s), {state}")
        return 0
    if not target.exists():
        print(f"{args.record}: missing", file=sys.stderr)
        return 1
    report = check(json.loads(target.read_text(encoding="utf-8")), root)
    for message in report["errors"]:
        print(f"error: {message}", file=sys.stderr)
    for message in report["warnings"]:
        print(f"warning: {message}", file=sys.stderr)
    print(json.dumps({"drift": sorted(report["drift"]), "errors": len(report["errors"]),
                      "warnings": len(report["warnings"])}, indent=1))
    return 1 if report["errors"] else 0


if __name__ == "__main__":
    raise SystemExit(main())

