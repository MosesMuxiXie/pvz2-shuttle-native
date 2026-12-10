"""Summarise every reachable level reference by scope and resolution status.

The execution map asks P03.1 to explain the unresolved edge set per scope rather
than to make it disappear. This report keeps one row per edge so a later change
can be compared edge by edge, and it never rewrites a reference to make it
resolve.
"""
from __future__ import annotations

import argparse
from collections import Counter
import json
from pathlib import Path

from level_index import load_documents, read_packages
from package_graph import PackageGraph

STATUSES = ("resolved", "ambiguous", "missing", "unindexed_scope", "malformed", "null")


def ambiguous_kind(edge):
    """Split "two candidates" into duplicates inside one document and real cross-package hits."""
    paths = {target.get("path") for target in edge.get("targets", [])}
    return "cross_package" if len(paths) > 1 else "duplicate_in_document"


def summarize(edges):
    """Count edges by status and by the scope that failed to resolve."""
    by_status = Counter()
    scope_by_status = {}
    alias_by_status = {}
    ambiguous_by_kind = Counter()
    distinct_aliases = {}
    for edge in edges:
        status = edge["status"]
        by_status[status] += 1
        if status in ("resolved", "null"):
            continue
        scope = (edge.get("scope") or "").casefold()
        scope_by_status.setdefault(status, Counter())[scope] += 1
        alias = edge.get("alias") or ""
        alias_by_status.setdefault(status, Counter())[alias] += 1
        distinct_aliases.setdefault(status, set()).add((scope, alias))
        if status == "ambiguous":
            ambiguous_by_kind[ambiguous_kind(edge)] += 1
    return {
        "total": len(edges),
        "by_status": {status: by_status.get(status, 0) for status in STATUSES},
        "unresolved": sum(by_status.get(status, 0)
                          for status in ("ambiguous", "missing", "unindexed_scope", "malformed")),
        "ambiguous_by_kind": {"duplicate_in_document": ambiguous_by_kind.get("duplicate_in_document", 0),
                              "cross_package": ambiguous_by_kind.get("cross_package", 0)},
        "distinct_aliases_by_status": {status: len(values)
                                       for status, values in distinct_aliases.items()},
        "scope_by_status": {status: dict(counter.most_common())
                            for status, counter in scope_by_status.items()},
        "alias_by_status": {status: dict(counter.most_common(20))
                            for status, counter in alias_by_status.items()},
    }


def collect(documents, paths, samples=40):
    graph = PackageGraph(documents, paths)
    edges = []
    levels = 0
    for document, doc in enumerate(documents):
        definition = next((index for index, obj in enumerate(doc.get("objects", []))
                           if obj.get("objclass") == "LevelDefinition"), None)
        if definition is None:
            continue
        levels += 1
        graph_result = graph.module_graph(document)
        for edge in graph_result["references"]:
            edges.append({**edge, "level_document": document, "level_path": paths[document]})
    sample = [edge for edge in edges if edge["status"] not in ("resolved", "null")][:samples]
    return levels, edges, sample


def markdown(report, sample):
    lines = ["# Level reference scope report", "",
             f"- levels with a LevelDefinition: {report['levels']}",
             f"- reachable edges: {report['total']}",
             f"- unresolved edges: {report['unresolved']}", "",
             "## Edges by status", "", "| status | count |", "| --- | --- |"]
    for status in STATUSES:
        lines.append(f"| {status} | {report['by_status'][status]} |")
    kinds = report.get("ambiguous_by_kind") or {}
    if kinds:
        lines += ["", "## Ambiguous split", "", "| kind | edges |", "| --- | --- |",
                  f"| duplicate_in_document | {kinds.get('duplicate_in_document', 0)} |",
                  f"| cross_package | {kinds.get('cross_package', 0)} |"]
    distinct = report.get("distinct_aliases_by_status") or {}
    if distinct:
        lines += ["", "## Distinct aliases per status", "", "| status | distinct |", "| --- | --- |"]
        for status in STATUSES:
            if status in distinct:
                lines.append(f"| {status} | {distinct[status]} |")
    for status in ("unindexed_scope", "missing", "ambiguous", "malformed"):
        scopes = report["scope_by_status"].get(status, {})
        if not scopes:
            continue
        lines += ["", f"## {status}: scopes", "", "| scope | edges |", "| --- | --- |"]
        for scope, count in scopes.items():
            lines.append(f"| `{scope or '<empty>'}` | {count} |")
        aliases = report["alias_by_status"].get(status, {})
        if aliases:
            lines += ["", f"### {status}: aliases (top 20)", "", "| alias | edges |", "| --- | --- |"]
            for alias, count in aliases.items():
                lines.append(f"| `{alias or '<empty>'}` | {count} |")
    if sample:
        lines += ["", "## Sample unresolved edges", "",
                  "| level | pointer | reference | status |", "| --- | --- | --- | --- |"]
        for edge in sample:
            lines.append(f"| `{Path(edge.get('level_path') or '').stem or '?'}` | `{edge.get('pointer', '')}` | "
                         f"`{edge.get('reference')}` | {edge['status']} |")
    lines += ["", "This report does not resolve anything by itself: every row keeps the original "
                  "reference text, and `unindexed_scope` means the archive has no namespace with that "
                  "name, not that the object is missing from the game."]
    return "\n".join(lines) + "\n"


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--obb", type=Path, required=True)
    parser.add_argument("--packages", type=Path, required=True)
    parser.add_argument("--json", type=Path, default=Path("build/obb-index/scope-report.json"))
    parser.add_argument("--markdown", type=Path, default=Path("docs/evidence/scope-report.md"))
    args = parser.parse_args(argv)

    entries, metadata = read_packages(args.obb)
    documents, _, _ = load_documents(args.packages, entries)
    paths = [path for _, path, _ in documents]
    levels, edges, sample = collect([doc for _, _, doc in documents], paths)
    report = {"levels": levels, **summarize(edges), "archive": metadata}
    args.json.parent.mkdir(parents=True, exist_ok=True)
    args.json.write_text(json.dumps({"report": report, "edges": edges}, indent=1), encoding="utf-8")
    args.markdown.write_text(markdown(report, sample), encoding="utf-8")
    print(json.dumps({key: report[key] for key in ("levels", "total", "unresolved", "by_status")}))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
