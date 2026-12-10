"""Resolve each level's sun cadence from the modules it actually declares.

The dropper lives in the level's own document or in a shared one reachable through
``Modules`` and their links, so a missing row in a document scan says nothing about
the level. This tool walks the declaration chain with :class:`package_graph`, keeps
the document/object/pointer it landed on, and preserves the shipped JSON types. A
level that reaches no dropper, or more than one, is reported as such instead of
being given a default.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "docs" / "evidence" / "obb"))
sys.path.insert(0, str(ROOT / "tools" / "obb"))

import package_graph  # noqa: E402
import rton_decode as R  # noqa: E402
from level_index import walk_references  # noqa: E402

DROPPER = "SunDropperProperties"
FIELDS = {
    "InitialSunDropDelay": "initial_delay",
    "SunCountdownBase": "countdown_base",
    "SunCountdownRange": "countdown_range",
    "SunCountdownIncreasePerSun": "increase_per_sun",
    "SunCountdownMax": "countdown_max",
}
PRODUCERS = {"PowerPropsSunProducer", "SunProducer50", "SunProducer"}
SUN_CLASSES = {DROPPER} | PRODUCERS
# Objects that hold a reference of their own: only their contents can hide a sun behind
# an alias whose direct class is not sun typed.
WRAPPERS = {"ModuleWrapper"}


def reference_of(value):
    if isinstance(value, list) and len(value) == 2 and all(isinstance(part, str) for part in value):
        return f"RTID({value[1]}@{value[0]})"
    if isinstance(value, str) and value.startswith("RTID("):
        return value
    return None


def walk(node, pointer):
    reference = reference_of(node)
    if reference is not None:
        yield pointer, reference
        return
    if isinstance(node, dict):
        for key, value in node.items():
            yield from walk(value, f"{pointer}/{key}")
    elif isinstance(node, list):
        for index, value in enumerate(node):
            yield from walk(value, f"{pointer}/{index}")


def typed(value):
    if isinstance(value, bool):
        return value, "boolean"
    if isinstance(value, (int, float)):
        return value, "number"
    if isinstance(value, str):
        return value, "string"
    if value is None:
        return None, "null"
    return None, "unexpected"


def resolve(graph, document):
    """Objects the level's Modules reach, using the graph's scoped lookup."""
    modules = graph.module_graph(document)
    droppers, producers = [], []
    for target in modules["objects"]:
        obj = graph.documents[target["document"]]["objects"][target["index"]]
        objclass = obj.get("objclass", "")
        data = obj.get("objdata") or {}
        if objclass == DROPPER:
            fields = {}
            for shipped, name in FIELDS.items():
                value, kind = typed(data.get(shipped))
                fields[name] = {"value": value, "kind": kind}
            droppers.append({"document": target["document"], "object": target["index"],
                             "pointer": target["pointer"], "fields": fields,
                             "unexpected_fields": sorted(set(data) - set(FIELDS))})
        elif objclass in PRODUCERS or "SunProducer" in objclass:
            value, kind = typed(data.get("Amount"))
            producers.append({"document": target["document"], "object": target["index"],
                              "objclass": objclass, "amount": value, "amount_kind": kind})
    # Every candidate class the reference resolved to, not just the first one: one
    # alias can reach a mower *and* a dropper, and the answer must not depend on
    # which of the two the walk happened to visit first. Each edge also keeps where
    # it was written (owner document and source pointer) and the full target list,
    # so a chain that merely *sums* to the same dropper cannot stand in for another
    # chain: a direct reference and a wrapper are different evidence even when the
    # numbers they end at are identical.
    edges = []
    for edge in modules["references"]:
        targets = [{"document": target["document"], "pointer": target["pointer"],
                    "objclass": target.get("objclass") or ""}
                   for target in edge.get("targets") or []]
        targets.sort(key=lambda item: (item["document"], item["pointer"], item["objclass"]))
        classes = sorted({target["objclass"] for target in targets})
        edges.append({"document": edge["document"], "pointer": edge["pointer"],
                      "alias": edge.get("alias"), "scope": edge.get("scope"),
                      "status": edge.get("status"), "reference": edge.get("reference"),
                      "targets": targets, "objclasses": classes,
                      "objclass": classes[0] if classes else None})
    return droppers, producers, edges


def necessary(edges):
    """The edges that carry the answer: dropper links and everything unfollowed.

    The walk revisits shared modules, so the same blocked reference shows up many
    times per level. One copy per distinct (alias, scope, status, reference) is
    the whole distinct evidence; the row's ``chain`` counts keep the totals.
    """
    def key(edge):
        return (edge["document"], edge["pointer"], edge["reference"], edge["status"],
                tuple((target["document"], target["pointer"], target["objclass"])
                      for target in edge["targets"]))

    # The answer itself: references that reach a dropper, and references the walk
    # could not follow. Everything else the modules reach (actors, props, sounds)
    # is not part of the sun chain and would only bury the real evidence.
    kept, seen = [], set()
    for edge in edges:
        if DROPPER in edge["objclasses"] or edge["status"] not in ("resolved", "null"):
            identity = key(edge)
            if identity not in seen:
                seen.add(identity)
                kept.append(edge)

    # ...plus the intermediate resolved hops that lead to those answers. A wrapper
    # object is evidence in its own right: the level reaches the dropper *through*
    # it, and a direct reference that lands on the same numbers must not pass as
    # the same chain.
    changed = True
    while changed:
        changed = False
        # An edge leads to an answer when the object it reaches *contains* a reference
        # already kept: the wrapper sits at /objects/2 and the dropper reference is
        # written at /objects/2/objdata/Inner.
        for edge in edges:
            if key(edge) in seen:
                continue
            leads = False
            for target in edge["targets"]:
                for kept_edge in kept:
                    if (kept_edge["document"] == target["document"]
                            and kept_edge["pointer"].startswith(target["pointer"] + "/")):
                        leads = True
                        break
                if leads:
                    break
            if leads:
                seen.add(key(edge))
                kept.append(edge)
                changed = True
    kept.sort(key=lambda item: (item["document"], item["pointer"], item["reference"]))
    return kept


def declared_classes(documents):
    """Every alias the archive declares, with the object classes that carry it.

    This is the archive's own type vocabulary. A reference can only be excluded from the
    dropper search when the alias it names is declared somewhere and none of those
    declarations is sun related; a spelling nothing in the archive uses proves nothing.
    """
    classes = {}
    for document in documents:
        for obj in document.get("objects") or []:
            objclass = obj.get("objclass") or ""
            for alias in obj.get("aliases") or []:
                classes.setdefault(alias, set()).add(objclass)
    return {alias: frozenset(found) for alias, found in classes.items()}


def dropper_aliases(documents):
    """Aliases that name a sun dropper anywhere in the archive."""
    return {alias for alias, classes in declared_classes(documents).items() if DROPPER in classes}


def status_of(droppers, edges, *, declared, graph):
    """Why a level is resolved, ambiguous, unresolved or really has no dropper.

    A level whose chain the graph could not follow is *not* a level without a
    dropper: only a fully walked chain with no candidate earns that label. A reference
    whose alias the archive never declares keeps the level open too, because its target
    type is unknown rather than absent (W12-03).

    An edge is only excluded once the object it reaches is proven unable to carry a sun
    source *through its own contents*: a ``ModuleWrapper`` is not sun typed itself, yet the
    reference it holds may still land on a dropper, so its direct class says nothing about
    the transitive chain (W12-03 wrapper counter-example).
    """
    statuses_seen = [edge["status"] for edge in edges]
    if len(droppers) > 1:
        # The candidates themselves are the evidence: each pointer is checkable.
        return "ambiguous", [{"document": d["document"], "pointer": d["pointer"]} for d in droppers]

    reachable = {}
    cycle_hits = set()
    declared_objects = {}
    for document_index, document in enumerate(graph.documents):
        for object_index, obj in enumerate(document.get("objects") or []):
            for alias in obj.get("aliases") or []:
                declared_objects.setdefault(alias, []).append(
                    (document_index, f"/objects/{object_index}"))

    def object_carries_sun(document, pointer, pending=frozenset(), speculative=False):
        """Whether an object can still reach a sun source through its own references."""
        key = (document, pointer)
        if key in reachable:
            return reachable[key]
        if key in pending:
            if speculative:
                # A declaration that only loops back on itself proves no sun; this probe is
                # about what the declaration holds, not about the level's own chain.
                return False
            # A cycle is not evidence of absence: keep the level open rather than guess.
            cycle_hits.add(key)
            return True
        index = int(pointer.rsplit("/", 1)[1])
        obj = graph.documents[document]["objects"][index]
        answer = (obj.get("objclass") or "") in SUN_CLASSES
        if not answer:
            inner_pending = pending | {key}
            for inner_pointer, reference in walk_references(obj.get("objdata") or {},
                                                            pointer + "/objdata"):
                inner = graph.resolve(reference, document, inner_pointer)
                if inner["status"] in ("resolved", "null"):
                    for target in inner["targets"]:
                        if object_carries_sun(target["document"], target["pointer"],
                                              inner_pending, speculative):
                            answer = True
                            break
                elif carries_sun_anyway(inner, speculative):
                    answer = True
                if answer:
                    break
        if not speculative:
            # Only a judged chain may be memoised: a speculative answer says something
            # about one declaration, not about the level's own reach.
            reachable[key] = answer
        return answer

    def carries_sun_anyway(edge, speculative=False):
        """An edge the walk could not follow, judged by what the archive declares."""
        classes = edge.get("objclasses")
        if classes is None:
            # An edge taken straight from the package graph carries its classes on the
            # targets rather than in the projected list.
            classes = [target.get("objclass") or "" for target in edge.get("targets") or []]
        if any(objclass in SUN_CLASSES for objclass in classes):
            return True
        alias = edge.get("alias")
        declared_classes = declared.get(alias)
        if declared_classes is None or (declared_classes & SUN_CLASSES):
            return True
        if speculative:
            # One level of probing only: a declaration's own unknown references are not
            # widened into a search over every declaration of every alias it names.
            return False
        if not (declared_classes & WRAPPERS):
            # Only a module wrapper hides a reference behind a same-name declaration. Any
            # other alias (a wave, an armor) is not part of the Modules chain, and walking
            # its contents would wander back into the level and count its own dropper.
            return False
        # The alias' own class cannot settle what sits behind it: an unknown scope leaves
        # the reference unwalked, while the archive still shows declarations of that alias
        # whose contents reach a dropper (round-16 Task 3A).
        for document, pointer in declared_objects.get(alias, ()):
            if object_carries_sun(document, pointer, speculative=True):
                return True
        return False

    # A reached candidate is only enough when no edge that could select another
    # dropper is still open. Blocked actor or prop links stay out of this test; an edge
    # stays sun relevant when it targets a sun object, when the objects it reaches can
    # carry a sun source inside them, or when its alias is undeclared and therefore of
    # unknown type.
    def sun_relevant(edge):
        if any(objclass in SUN_CLASSES for objclass in edge["objclasses"]):
            return True
        # The objects an ambiguous edge reaches still hold references of their own: two
        # same-name ModuleWrappers each carry a dropper, and the alias table alone would
        # call them plain wrappers (W12-03). Probe the contents before trusting the class.
        if any(object_carries_sun(target["document"], target["pointer"])
               for target in edge["targets"]):
            return True
        if edge["status"] not in ("resolved", "null"):
            return carries_sun_anyway(edge)
        return False

    # Every edge is judged, not only the blocked ones: a resolved reference can still
    # close on itself inside a wrapper, and that cycle has to be seen before the single
    # candidate is accepted.
    relevant = {index: sun_relevant(edge) for index, edge in enumerate(edges)}
    sun_open = sorted((edge for index, edge in enumerate(edges)
                       if edge["status"] not in ("resolved", "null") and relevant[index]),
                      key=lambda edge: (edge["alias"] or "", edge["scope"] or "",
                                        edge["status"] or "", edge["reference"] or ""))
    if sun_open:
        # One candidate plus an open alternative is still not a settled choice.
        return ("ambiguous" if droppers else
                ("ambiguous" if any(edge["status"] == "ambiguous" for edge in sun_open)
                 else "unresolved")), sun_open
    if cycle_hits:
        # A reference that lands back on itself never shows what it ends on: the chain is
        # unproven, so the level stays open instead of defaulting to the candidate.
        return "ambiguous", [{"document": document, "pointer": pointer}
                             for document, pointer in sorted(cycle_hits)]
    if droppers:
        return "resolved", []
    if "ambiguous" in statuses_seen:
        return "ambiguous", [edge for edge in edges if edge["status"] == "ambiguous"]
    blocking = [edge for edge in edges if edge["status"] not in ("resolved", "null")]
    if blocking:
        return "unresolved", blocking
    return "no_dropper_declared", []


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--blob", required=True)
    parser.add_argument("--content", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--report", required=True)
    parser.add_argument("--sources", required=True)
    parser.add_argument("--manifest", required=True)
    parser.add_argument("--obb", help="archive whose directory names every document")
    args = parser.parse_args()

    blob = pathlib.Path(args.blob).read_bytes()
    content = pathlib.Path(args.content)
    entries = json.loads((content / "native" / "entrypoints.json").read_text(encoding="utf-8"))["levels"]
    documents = [R.to_compare(R.decode_document(raw)["doc"]) for _, raw in R.find_documents(blob)]
    paths = [f"PACKAGES/UNIDENTIFIED-{index}.RTON" for index in range(len(documents))]
    if args.obb:
        # The directory is the only place that knows what each slot is called. Building
        # the table from other generated tables made a name resolution depend on what
        # those tables happened to record, which is what verification is supposed to
        # check rather than repeat.
        from level_index import read_packages

        archived, _ = read_packages(pathlib.Path(args.obb))
        if len(archived) != len(documents):
            raise SystemExit(f"{len(archived)} archive entries for {len(documents)} documents")
        paths = [entry.path for entry in archived]
        path_table = "archive directory"
    else:
        path_table = "recorded archive_path values"
        for entry in entries:
            paths[entry["document"]] = entry.get("archive_path") or paths[entry["document"]]
        requirements = json.loads((content / "native" / "level_requirements.json").read_text(encoding="utf-8"))
        for record in requirements:
            for declaration in record.get("declared", []):
                for target in declaration.get("targets", []):
                    paths[target["document"]] = target.get("path") or paths[target["document"]]
    graph = package_graph.PackageGraph(documents, paths)
    blob_sha = hashlib.sha256(blob).hexdigest()
    declared_types = declared_classes(documents)

    rows, sources, statuses = [], [], {}
    for entry in entries:
        droppers, producers, edges = resolve(graph, entry["document"])
        row = {"id": entry["id"], "package": entry["package"], "document": entry["document"],
               "slot_sha256": entry["slot_sha256"], "droppers": droppers}
        row["status"], evidence = status_of(droppers, edges, declared=declared_types,
                                               graph=graph)
        statuses[row["status"]] = statuses.get(row["status"], 0) + 1
        rows.append(row)
        declared = necessary(edges)
        # The chain digest lets a reviewer tie the shipped table to the exact list
        # of declarations it was derived from, instead of trusting a re-generated
        # copy of both halves.
        chain_digest = hashlib.sha256(json.dumps(declared, sort_keys=True,
                                                 ensure_ascii=False,
                                                 separators=(",", ":")).encode("utf-8")).hexdigest()
        sources.append({"id": row["id"], "document": row["document"], "status": row["status"],
                        "droppers": [{"document": d["document"], "object": d["object"],
                                      "pointer": d["pointer"]} for d in droppers],
                        "producers": producers, "declared": declared,
                        "activation_sha256": chain_digest,
                        "status_evidence": (necessary(evidence)
                                            if evidence and "alias" in evidence[0] else evidence),
                        "chain": {"edges": len(edges),
                                  "blocked": sum(1 for edge in edges
                                                 if edge["status"] not in ("resolved", "null"))}})

    payload = {"schema": 2, "blob_sha256": blob_sha, "path_table": path_table,
               "decoder": "docs/evidence/obb/rton_decode.py", "levels": rows}
    pathlib.Path(args.out).write_text(json.dumps(payload, indent=1), encoding="utf-8")
    source_payload = {"schema": 1, "blob_sha256": blob_sha, "path_table": path_table,
                      "decoder": "docs/evidence/obb/rton_decode.py", "levels": sources}
    pathlib.Path(args.sources).write_text(json.dumps(source_payload, indent=1), encoding="utf-8")

    # The manifest is what lets the client recognise a row that was edited after
    # generation. It covers every level, not only the resolved ones: a level that
    # has no dropper, an unresolved chain and an open choice are all claims about
    # the archive, and each is recorded with the candidates and chain digest it
    # was derived from.
    decoder_path = pathlib.Path("docs/evidence/obb/rton_decode.py")
    manifest = {"schema": 2, "blob_sha256": blob_sha, "path_table": path_table,
                "decoder": "docs/evidence/obb/rton_decode.py",
                "decoder_sha256": hashlib.sha256(decoder_path.read_bytes()).hexdigest(),
                "entries": []}
    sources_by_id = {record["id"]: record for record in sources}
    for row in rows:
        entry = next(record for record in entries if record["id"] == row["id"])
        ledger = sources_by_id[row["id"]]
        candidates = []
        for dropper in row["droppers"]:
            values = {name: dropper["fields"][name]["value"] for name in FIELDS.values()}
            kinds = {name: dropper["fields"][name]["kind"] for name in FIELDS.values()}
            candidates.append({"document": dropper["document"], "pointer": dropper["pointer"],
                               "object": dropper["object"], "values": values, "kinds": kinds})
        manifest["entries"].append({
            "id": row["id"], "archive": entry.get("archive"), "archive_path": entry.get("archive_path"),
            "document": entry["document"], "offset": entry.get("offset"),
            "slot_length": entry.get("slot_length"), "slot_sha256": entry.get("slot_sha256"),
            "payload_length": entry.get("payload_length"), "payload_sha256": entry.get("payload_sha256"),
            "status": row["status"], "candidates": candidates,
            "activation_sha256": ledger["activation_sha256"]})
    pathlib.Path(args.manifest).write_text(json.dumps(manifest, indent=1), encoding="utf-8")

    lines = ["# Shipped sun cadence", "", f"- levels: {len(rows)}"]
    for name, count in sorted(statuses.items()):
        lines.append(f"- {name}: {count}")
    lines.append(f"- blob sha256: `{blob_sha}`")
    pathlib.Path(args.report).write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(" ".join(f"{k}={v}" for k, v in sorted(statuses.items())))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
