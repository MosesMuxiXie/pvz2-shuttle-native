"""Generate the static, platform-scoped t3 update manifest."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import sys

from r10_runtime import (
    R10Error, RELEASE_TAG, SUPPORTED_TARGETS, build_release_manifest, canonical_json,
    sha256_file, validate_release_manifest,
)


def arguments() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tag", default=RELEASE_TAG)
    parser.add_argument("--notes", default="")
    parser.add_argument("--artifact", action="append", default=[], metavar="TARGET=FILE=URL")
    parser.add_argument("--artifact-receipt", action="append", default=[], metavar="TARGET=JSON=URL",
                        help="Use a GitHub Release asset API record without downloading the package")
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


def read_package_receipt(target: str, path: Path, url: str) -> dict:
    """Check a Release API asset, preserving the original draft URL for audit."""
    try:
        receipt = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, json.JSONDecodeError) as exc:
        raise R10Error(f"cannot read GitHub asset receipt for {target}: {exc}") from exc
    if not isinstance(receipt, dict):
        raise R10Error(f"GitHub asset receipt for {target} must be an object")
    if target not in SUPPORTED_TARGETS:
        raise R10Error(f"unsupported release platform: {target}")
    ext = "pkg" if target.startswith("macOS-") else "exe"
    name = f"PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-{target}.{ext}"
    base = "https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/"
    if receipt.get("name") != name or url != f"{base}download/{RELEASE_TAG}/{name}":
        raise R10Error(f"unexpected release target or name for {target}")
    # The API uses a temporary tag until publication. Only accept that tag
    # when the parent draft binds its URL, permanent tag and asset together.
    if receipt.get("draft") is True:
        tag = receipt.get("tag_name")
        page = receipt.get("html_url")
        if (tag != RELEASE_TAG or not isinstance(page, str) or
                not re.fullmatch(re.escape(base) + r"tag/untagged-[a-zA-Z0-9-]+", page)):
            raise R10Error(f"invalid draft identity for {target}")
        url = f"{base}download/{page.rsplit('/', 1)[1]}/{name}"
    elif (receipt.get("draft", False) is not False or
          receipt.get("tag_name", RELEASE_TAG) != RELEASE_TAG or
          receipt.get("html_url", f"{base}tag/{RELEASE_TAG}") != f"{base}tag/{RELEASE_TAG}"):
        raise R10Error(f"invalid published release identity for {target}")
    if receipt.get("browser_download_url") != url:
        raise R10Error(f"GitHub asset receipt filename or URL does not match {target}")
    size, digest = receipt.get("size"), receipt.get("digest")
    if type(size) is not int or not 0 < size < 2**31:
        raise R10Error(f"GitHub asset receipt size is invalid for {target}")
    if (not isinstance(digest, str) or not digest.startswith("sha256:") or len(digest) != 71 or
            digest != digest.lower() or any(c not in "0123456789abcdef" for c in digest[7:])):
        raise R10Error(f"GitHub asset receipt SHA-256 is invalid for {target}")
    if receipt.get("state") != "uploaded":
        raise R10Error(f"GitHub asset is not fully uploaded for {target}")
    if type(receipt.get("id")) is not int or receipt["id"] <= 0:
        raise R10Error(f"GitHub asset receipt is missing its asset ID for {target}")
    return receipt


def receipt_artifact(value: str) -> dict:
    target, path, url = parse_artifact(value)
    record = read_package_receipt(target, path, url)
    return {"platform": target, "url": url, "size": record["size"], "sha256": record["digest"]}


def main(argv: list[str] | None = None) -> int:
    parser = arguments()
    args = parser.parse_args(argv)
    try:
        artifacts = []
        for value in args.artifact:
            target, path, url = parse_artifact(value)
            size, digest = sha256_file(path)
            artifacts.append({"platform": target, "url": url, "size": size, "sha256": f"sha256:{digest}"})
        artifacts.extend(receipt_artifact(value) for value in args.artifact_receipt)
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
