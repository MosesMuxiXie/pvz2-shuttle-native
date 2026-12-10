#!/usr/bin/env python
"""Compare the in-repo RTON decoder against the independent one (D01).

The audit `docs/audits/2026-11-11-data-crosscheck.md` found 1,817 of 2,116
documents decoded to different values.  This script re-runs the comparison
after the tag-semantics fix and fails unless the supported semantics are
identical for every document.

    python tools/obb/compare_rton.py
    python tools/obb/compare_rton.py --report build/rton-compare.json
"""

import argparse
import collections
import hashlib
import io
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
BLOB = ROOT / "docs" / "evidence" / "obb" / "composite-shell.bin"
DECODER = ROOT / "docs" / "evidence" / "obb" / "rton_decode.py"
INDEPENDENT = pathlib.Path(
    "D:/OneDrive/文档/pvz_shuttle/work/deps/pyvz2-main/OBBEdit/libraries")

sys.path.insert(0, str(DECODER.parent))
import rton_decode as mine  # noqa: E402


def compare(actual, reference, where, report, differences, examples):
    if isinstance(actual, dict) and isinstance(reference, dict):
        for key in actual.keys() - reference.keys():
            differences["extra_key"] += 1
            if len(examples["extra_key"]) < 10:
                examples["extra_key"].append({"document": where,
                                              "pointer": key,
                                              "decoder": actual[key]})
        for key in reference.keys() - actual.keys():
            differences["missing_key"] += 1
            if len(examples["missing_key"]) < 10:
                examples["missing_key"].append({"document": where,
                                                "pointer": key,
                                                "reference": reference[key]})
        for key in actual.keys() & reference.keys():
            compare(actual[key], reference[key], where, report,
                    differences, examples)
    elif isinstance(actual, list) and isinstance(reference, list):
        if len(actual) != len(reference):
            differences["array_length"] += 1
            if len(examples["array_length"]) < 10:
                examples["array_length"].append({"document": where,
                                                 "decoder": len(actual),
                                                 "reference": len(reference)})
        for left, right in zip(actual, reference):
            compare(left, right, where, report, differences, examples)
    elif actual != reference or type(actual) is not type(reference):
        kind = "other_value"
        if isinstance(actual, int) and not isinstance(actual, bool) \
                and isinstance(reference, int) and not isinstance(reference, bool):
            kind = "integer_value"
        elif isinstance(actual, float) and isinstance(reference, float):
            kind = "float_value"
        elif isinstance(actual, str) and isinstance(reference, str):
            kind = "string_value"
        differences[kind] += 1
        if len(examples[kind]) < 10:
            examples[kind].append({"document": where,
                                   "decoder": actual,
                                   "reference": reference})
        report.append({"document": where, "kind": kind,
                       "decoder": actual, "reference": reference})


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--report", default=None)
    parser.add_argument("--independent-dir", type=pathlib.Path, default=INDEPENDENT)
    args = parser.parse_args()
    sys.path.insert(0, str(args.independent_dir))
    from pyvz2rton import RTONDecoder

    blob = BLOB.read_bytes()
    documents = list(mine.find_documents(blob))
    decoder = RTONDecoder(repairFiles=False, warning_message=lambda msg: None)

    differences = collections.Counter()
    examples = collections.defaultdict(list)
    mismatched = []
    decoded = 0
    for index, (offset, raw) in enumerate(documents):
        stream = io.BytesIO(raw[4:])
        stream.name = "doc%d" % index
        reference = json.loads(decoder.parse_root_object(stream))
        actual = mine.to_compare(mine.decode_document(raw)["doc"])
        decoded += 1
        before = sum(differences.values())
        compare(actual, reference, index, [], differences, examples)
        if sum(differences.values()) != before:
            mismatched.append(index)

    fingerprint = {
        "decoder": str(DECODER.relative_to(ROOT)),
        "decoder_sha256": hashlib.sha256(DECODER.read_bytes()).hexdigest(),
        "independent_sha256": hashlib.sha256((args.independent_dir / "pyvz2rton.py").read_bytes()).hexdigest(),
        "blob": str(BLOB.relative_to(ROOT)),
        "blob_sha256": hashlib.sha256(blob).hexdigest(),
        "documents": len(documents),
        "decoded": decoded,
        "mismatched": len(mismatched),
        "differences": dict(differences),
        "first_mismatched": mismatched[:20],
        "examples": {k: v for k, v in examples.items()},
    }
    print(json.dumps({k: fingerprint[k] for k in
                      ("documents", "decoded", "mismatched", "differences")},
                     ensure_ascii=False))
    if mismatched:
        print("first mismatched: %s" % mismatched[:20])
        for kind, rows in examples.items():
            for row in rows[:3]:
                print("  %-14s doc%-4d decoder=%r reference=%r"
                      % (kind, row["document"], row.get("decoder"),
                         row.get("reference")))

    if args.report:
        path = pathlib.Path(args.report)
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(fingerprint, ensure_ascii=False, indent=1),
                        encoding="utf-8")
        print("report: %s" % path)
    return 1 if mismatched else 0


if __name__ == "__main__":
    sys.exit(main())
