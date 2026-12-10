"""Resolve RTON identities against archive namespaces without global fallback."""
from __future__ import annotations

from collections import defaultdict, deque
import hashlib
from pathlib import PurePosixPath
import re

from level_index import walk_references

RTID = re.compile(r"RTID\(([^@()]*)@([^()]*)\)")


def document_source(blob: bytes, starts: list[int], index: int, used: int, entry=None) -> dict:
    offset = starts[index]
    end = starts[index + 1] if index + 1 < len(starts) else len(blob)
    slot = blob[offset:end]
    if not 0 < used <= len(slot):
        raise ValueError(f"Payload outside document slot {index}")
    result = {"offset": offset, "length": len(slot), "sha256": hashlib.sha256(slot).hexdigest(),
              "hash_scope": "aligned-slot", "payload_length": used,
              "payload_sha256": hashlib.sha256(slot[:used]).hexdigest()}
    if entry is not None:
        if entry.offset != offset or not used <= entry.size <= len(slot):
            raise ValueError(f"Archive file outside document slot {index}")
        result["file"] = {"path": entry.path, "offset": offset, "length": entry.size,
                          "hash_scope": "archive-file",
                          "sha256": hashlib.sha256(slot[:entry.size]).hexdigest()}
    return result


class PackageGraph:
    def __init__(self, documents: list[dict], paths: list[str]):
        if len(documents) != len(paths):
            raise ValueError("Each document needs its archive identity")
        self.documents = documents
        self.paths = paths
        self.namespaces = defaultdict(list)
        self.by_path = {}
        self.aliases = []
        for document, (doc, path) in enumerate(zip(documents, paths)):
            normal = path.replace('\\', '/')
            self.namespaces[PurePosixPath(normal).stem.casefold()].append(document)
            self.by_path[normal.casefold()] = document
            aliases = defaultdict(list)
            for index, obj in enumerate(doc.get("objects", [])):
                for alias in obj.get("aliases", []):
                    if index not in aliases[alias]:
                        aliases[alias].append(index)
            self.aliases.append(aliases)

    def target(self, document: int, index: int) -> dict:
        obj = self.documents[document]["objects"][index]
        return {"document": document, "index": index, "path": self.paths[document],
                "pointer": f"/objects/{index}", "objclass": obj.get("objclass")}

    def resolve(self, reference, document: int, pointer: str) -> dict:
        row = {"document": document, "pointer": pointer, "reference": reference, "targets": []}
        if reference == "RTID(0)":
            return {**row, "status": "null"}
        match = RTID.fullmatch(reference) if isinstance(reference, str) else None
        if not match:
            return {**row, "status": "malformed"}
        alias, scope = match.groups()
        row.update(alias=alias, scope=scope)
        if scope in ("CurrentLevel", "."):
            candidates = [document]
        else:
            # A scope that spells a path names exactly one document, normalised. It does
            # not fall back to a suffix or to a same-named file somewhere else: a path the
            # archive never shipped is an unresolved scope, not a lucky match. Only a bare
            # stem is a namespace query that can legitimately reach several documents.
            key = scope.replace('\\', '/').casefold()
            while "//" in key:
                key = key.replace("//", "/")
            if key.startswith("./"):
                key = key[2:]
            if "/" in key:
                exact = self.by_path.get(key)
                candidates = [exact] if exact is not None else []
            else:
                candidates = self.namespaces.get(PurePosixPath(key).stem, [])
        if not candidates:
            return {**row, "status": "unindexed_scope"}
        for candidate in candidates:
            row["targets"].extend(self.target(candidate, index) for index in self.aliases[candidate].get(alias, []))
        row["status"] = ("ambiguous" if len(candidates) > 1 or len(row["targets"]) > 1
                         else "resolved" if row["targets"] else "missing")
        return row

    def module_graph(self, document: int) -> dict:
        roots = [(index, obj) for index, obj in enumerate(self.documents[document].get("objects", []))
                 if obj.get("objclass") == "LevelDefinition"]
        declared, edges, reached = [], [], []
        queue = deque()
        for index, obj in roots:
            for n, reference in enumerate(obj.get("objdata", {}).get("Modules", [])):
                edge = self.resolve(reference, document, f"/objects/{index}/objdata/Modules/{n}")
                declared.append(edge)
                queue.append(edge)
        visited = set()
        while queue:
            edge = queue.popleft()
            edges.append(edge)
            if edge["status"] != "resolved":
                continue
            target = edge["targets"][0]
            key = (target["document"], target["index"])
            if key in visited:
                continue
            visited.add(key)
            reached.append(target)
            obj = self.documents[key[0]]["objects"][key[1]]
            for pointer, reference in walk_references(obj.get("objdata", {}), target["pointer"] + "/objdata"):
                queue.append(self.resolve(reference, key[0], pointer))
        return {"definition_count": len(roots), "declared": declared, "objects": reached, "references": edges}
