"""Generate active level requirements from scoped archive identities and references."""
from __future__ import annotations

import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import re
import sys

from level_index import read_packages
from package_graph import PackageGraph, document_source

ROOT = Path(__file__).resolve().parents[2]
EVIDENCE = ROOT / "docs/evidence/obb"
MODULE_SUFFIXES = ("ModuleProperties", "ModuleProps", "ChallengeProperties")


def tag_for(objclass: str) -> str:
    name = re.sub(r"(ModuleProperties|ModuleProps|ChallengeProperties)$", "", objclass)
    name = re.sub(r"Properties$", "", name)
    return re.sub(r"(?<!^)(?=[A-Z])", "_", name).lower().strip("_") or objclass.lower()


def local_obb():
    config = Path(os.environ.get("PVZ_DEV_CONFIG", Path.home() / ".codex/tools/pvz-shuttle/environment.json"))
    if config.exists():
        return json.loads(config.read_text(encoding="utf-8-sig")).get("Reference", {}).get("Obb")
    return None


def build_requirements(blob: bytes, entries, levels: list[dict], decoder, *, retain_graph=False):
    starts = decoder.document_starts(blob)
    if [entry.offset for entry in entries] != starts:
        raise ValueError("Archive directory does not match document starts")
    decoded = [decoder.decode_document(blob[offset:(starts[i + 1] if i + 1 < len(starts) else len(blob))])
               for i, offset in enumerate(starts)]
    documents = [decoder.to_compare(item["doc"]) for item in decoded]
    graph = PackageGraph(documents, [entry.path for entry in entries])
    blob_hash = hashlib.sha256(blob).hexdigest()
    decoder_hash = hashlib.sha256(Path(decoder.__file__).read_bytes()).hexdigest()
    records, full_graphs = [], []
    for level in levels:
        package = level.get("extra", {}).get("package", "")
        if not re.fullmatch(r"pkg_\d+", package):
            raise ValueError(f"Missing/invalid package for {level['id']}: {package}")
        index = int(package[4:])
        if index >= len(starts):
            raise ValueError(f"Package outside archive for {level['id']}: {package}")
        reachable = graph.module_graph(index)
        declared = []
        for edge in reachable["declared"]:
            row = dict(edge)
            if edge["status"] == "resolved":
                row["objclass"] = edge["targets"][0]["objclass"]
                row["tag"] = tag_for(row["objclass"])
            declared.append(row)
        modules = {row["tag"] for row in declared if "tag" in row}
        modules.update(tag_for(node["objclass"]) for node in reachable["objects"]
                       if node["objclass"].endswith(MODULE_SUFFIXES))
        unresolved = [row for row in reachable["references"] if row["status"] not in ("resolved", "null")]
        if reachable["definition_count"] != 1:
            unresolved.append({"document": index, "pointer": "/objects", "status": "invalid_definition_count",
                               "count": reachable["definition_count"], "targets": []})
        detected = sorted({tag_for(obj["objclass"]) for obj in documents[index].get("objects", [])
                           if obj.get("objclass", "").endswith(MODULE_SUFFIXES)})
        source = document_source(blob, starts, index, decoded[index]["used"], entries[index])
        source.update(blob_sha256=blob_hash, decoder_sha256=decoder_hash)
        records.append({"schema": 2, "id": level["id"], "package": package, "document": index,
                        "source": source, "modules": sorted(modules), "declared": declared,
                        "detected": detected, "unresolved": unresolved,
                        "dependency_classes": sorted({node["objclass"] for node in reachable["objects"]}),
                        "reference_count": len(reachable["references"])})
        if retain_graph:
            full_graphs.append({"id": level["id"], **reachable})
    return records, full_graphs


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--blob", type=Path, default=EVIDENCE / "composite-shell.bin")
    parser.add_argument("--obb", type=Path, default=local_obb())
    parser.add_argument("--content", type=Path, default=ROOT / "content")
    parser.add_argument("--out", type=Path, default=ROOT / "content/native/level_requirements.json")
    parser.add_argument("--report", type=Path, default=ROOT / "docs/evidence/level-requirements.md")
    parser.add_argument("--graph-out", type=Path)
    args = parser.parse_args(argv)
    if args.obb is None:
        parser.error("--obb or a configured local reference OBB is required for namespace identities")
    sys.path.insert(0, str(EVIDENCE))
    import rton_decode as decoder
    blob = args.blob.read_bytes()
    entries, metadata = read_packages(args.obb)
    if hashlib.sha256(blob).hexdigest() != metadata["decompressed_stream_sha256"]:
        raise ValueError("Blob does not match the selected OBB PACKAGES stream")
    levels = [json.loads(path.read_text(encoding="utf-8")) for path in sorted((args.content / "levels").glob("*.json"))]
    records, graphs = build_requirements(blob, entries, levels, decoder, retain_graph=bool(args.graph_out))
    totals = Counter(tag for record in records for tag in record["modules"])
    statuses = Counter(row["status"] for record in records for row in record["unresolved"])
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(records, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    report = ["# 每关作用域模块需求", "", f"关卡 {len(records)}；未解析可达引用 {sum(statuses.values())}：{dict(statuses)}", "",
              "namespace 来自原始归档路径；没有全局别名回退。detected 仅为扫描结果，不激活规则。",
              "source 区分归档文件、对齐槽位及有效载荷；已检查 blob 与 OBB PACKAGES 相同。", "",
              "| 已声明/可达模块 | 关卡数 |", "| --- | --- |"]
    report += [f"| {tag} | {count} |" for tag, count in totals.most_common()]
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text("\n".join(report) + "\n", encoding="utf-8")
    if args.graph_out:
        args.graph_out.parent.mkdir(parents=True, exist_ok=True)
        args.graph_out.write_text(json.dumps({"source": metadata, "levels": graphs}, ensure_ascii=False), encoding="utf-8")
    print(f"levels={len(records)} modules={len(totals)} unresolved={sum(statuses.values())} statuses={dict(statuses)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
