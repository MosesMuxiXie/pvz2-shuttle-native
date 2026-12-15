"""Generate the static, platform-scoped r10 update manifest."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys

from r10_runtime import R10Error, R10_RELEASE_TAG, build_release_manifest, canonical_json, sha256_file, validate_release_manifest


def arguments() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tag", default=R10_RELEASE_TAG)
    parser.add_argument("--notes", default="")
    parser.add_argument("--artifact", action="append", default=[], metavar="TARGET=FILE=URL")
    parser.add_argument("--signature", type=Path, help="JSON signature object produced by the offline signer")
    parser.add_argument("--output", type=Path, required=True)
    return parser


def parse_artifact(value: str) -> tuple[str, Path, str]:
    target, separator, remainder = value.partition("=")
    if not separator:
        raise R10Error(f"invalid artifact: {value!r}")
    path_text, separator, url = remainder.rpartition("=")
    if not separator or not path_text or not url.startswith("https://"):
        raise R10Error(f"invalid artifact: {value!r}")
    return target, Path(path_text), url


def main(argv: list[str] | None = None) -> int:
    parser = arguments()
    args = parser.parse_args(argv)
    try:
        artifacts = []
        for value in args.artifact:
            target, path, url = parse_artifact(value)
            size, digest = sha256_file(path)
            artifacts.append({"platform": target, "url": url, "size": size, "sha256": f"sha256:{digest}"})
        if not artifacts:
            raise R10Error("at least one release artifact is required")
        signature = json.loads(args.signature.read_text(encoding="utf-8")) if args.signature else None
        manifest = build_release_manifest([{"tag": args.tag, "game_version": "26.11.1", "notes": args.notes,
                                           "artifacts": artifacts}], signing=signature)
        validate_release_manifest(manifest)
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_bytes(canonical_json(manifest))
        print(args.output)
        return 0
    except (OSError, R10Error, json.JSONDecodeError) as exc:
        parser.exit(1, f"Release manifest failed: {exc}\n")


if __name__ == "__main__":
    sys.exit(main())
