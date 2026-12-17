"""Run the non-negotiable t1 release checks before publishing artifacts."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import shutil
import sys
from urllib.parse import unquote, urlparse

from aot_contract import metadata, validate_post_init, validate_windows_host
from r10_runtime import (
    R10Error,
    RELEASE_TAG,
    SUPPORTED_TARGETS,
    sha256_file,
    validate_release_manifest,
    validate_release_signature,
    verify_aot_directory,
    verify_signature_with_command,
)

AOT_TARGETS = frozenset({"Windows-x64", "macOS-x86_64"})


def arguments() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--release-manifest", type=Path, required=True)
    parser.add_argument("--aot", action="append", default=[], metavar="TARGET=MANIFEST",
                        help="AOT manifest for Windows-x64 and macOS-x86_64")
    parser.add_argument("--aot-receipt", action="append", default=[], metavar="TARGET=MANIFEST=RUN_ID",
                        help="Signed AOT metadata tested by a successful GitHub Actions package run")
    parser.add_argument("--package", action="append", default=[], metavar="TARGET=FILE",
                        help="Final package path for each supported target")
    parser.add_argument("--package-receipt", action="append", default=[], metavar="TARGET=JSON",
                        help="GitHub Release asset API record for a package not downloaded locally")
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--allow-unverified", action="store_true",
                        help="Run structural checks for development builds without release signatures")
    parser.add_argument("--signature-verifier", nargs="+", metavar="COMMAND",
                        help="verifier command, such as node ed25519_tool.cjs --verify")
    return parser


def pairs(values: list[str]) -> dict[str, Path]:
    result = {}
    for value in values:
        target, separator, path = value.partition("=")
        if not separator or target not in SUPPORTED_TARGETS or not path:
            raise R10Error(f"invalid target mapping: {value!r}")
        if target in result:
            raise R10Error(f"duplicate target mapping: {target}")
        result[target] = Path(path)
    return result


def validate_remote_package_receipt(target: str, receipt_path: Path, artifact: dict) -> dict:
    """Match a saved GitHub Release asset API record to the signed manifest."""
    try:
        receipt = json.loads(receipt_path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise R10Error(f"cannot read GitHub asset receipt for {target}: {exc}") from exc
    if not isinstance(receipt, dict):
        raise R10Error(f"GitHub asset receipt for {target} must be an object")
    expected_name = unquote(Path(urlparse(artifact["url"]).path).name)
    if receipt.get("name") != expected_name:
        raise R10Error(f"GitHub asset receipt filename does not match package for {target}")
    if type(receipt.get("size")) is not int or receipt["size"] <= 0 or receipt["size"] >= 2**31:
        raise R10Error(f"GitHub asset receipt size is invalid for {target}")
    digest = receipt.get("digest")
    if (not isinstance(digest, str) or digest != artifact["sha256"] or
            not digest.startswith("sha256:") or len(digest) != 71 or digest != digest.lower() or
            any(c not in "0123456789abcdef" for c in digest[7:])):
        raise R10Error(f"GitHub asset receipt SHA-256 does not match package for {target}")
    if receipt["size"] != artifact["size"]:
        raise R10Error(f"GitHub asset receipt size does not match package for {target}")
    if receipt.get("browser_download_url") != artifact["url"]:
        raise R10Error(f"GitHub asset receipt download URL does not match package for {target}")
    if receipt.get("state", "uploaded") != "uploaded":
        raise R10Error(f"GitHub asset is not fully uploaded for {target}")
    asset_id = receipt.get("id")
    if type(asset_id) is not int or asset_id <= 0:
        raise R10Error(f"GitHub asset receipt is missing its asset ID for {target}")
    return {
        "receipt": str(receipt_path),
        "asset_id": asset_id,
        "size": receipt["size"],
        "sha256": digest.removeprefix("sha256:"),
        "verification": "GitHub Release asset API digest and size",
    }


def aot_receipts(values: list[str]) -> dict[str, tuple[Path, int]]:
    result = {}
    for value in values:
        target, separator, remainder = value.partition("=")
        manifest, separator2, run_id_text = remainder.rpartition("=")
        if (not separator or not separator2 or target not in AOT_TARGETS or not manifest or
                not run_id_text.isdecimal() or int(run_id_text) <= 0):
            raise R10Error(f"invalid AOT receipt mapping: {value!r}")
        if target in result:
            raise R10Error(f"duplicate AOT receipt target: {target}")
        result[target] = (Path(manifest), int(run_id_text))
    return result


def main(argv: list[str] | None = None) -> int:
    parser = arguments()
    args = parser.parse_args(argv)
    report = {"release_manifest": str(args.release_manifest), "packages": {}, "aot": {}, "errors": []}
    try:
        manifest = json.loads(args.release_manifest.read_text(encoding="utf-8"))
        validate_release_manifest(manifest)
        if not args.allow_unverified:
            verifier_command = args.signature_verifier or [
                shutil.which("node") or "node", str(Path(__file__).with_name("ed25519_tool.cjs")), "--verify"
            ]
        else:
            verifier_command = args.signature_verifier
        verifier = None
        if verifier_command:
            verifier = lambda payload, signature: verify_signature_with_command(
                verifier_command, payload, signature
            )
        if not args.allow_unverified:
            validate_release_signature(manifest, signature_verifier=verifier)
        packages = pairs(args.package)
        remote_receipts = pairs(args.package_receipt)
        overlap = packages.keys() & remote_receipts.keys()
        if overlap:
            raise R10Error(f"package supplied both locally and remotely: {', '.join(sorted(overlap))}")
        missing = sorted(SUPPORTED_TARGETS - packages.keys() - remote_receipts.keys())
        if missing:
            raise R10Error(f"missing final packages: {', '.join(missing)}")
        matching_releases = [item for item in manifest["releases"] if item.get("tag") == RELEASE_TAG]
        if len(matching_releases) != 1:
            raise R10Error(f"release manifest must contain exactly one {RELEASE_TAG} entry")
        artifacts = matching_releases[0]["artifacts"]
        artifact_targets = [item.get("platform") for item in artifacts]
        if set(artifact_targets) != SUPPORTED_TARGETS or len(artifact_targets) != len(SUPPORTED_TARGETS):
            raise R10Error("release manifest must contain exactly one artifact for each supported platform")
        artifact_by_target = {item["platform"]: item for item in artifacts}
        for target, path in packages.items():
            if not path.is_file() or path.stat().st_size == 0:
                raise R10Error(f"missing or empty package for {target}: {path}")
            artifact = artifact_by_target[target]
            size, digest = sha256_file(path)
            if artifact["size"] != size or artifact["sha256"] != f"sha256:{digest}":
                raise R10Error(f"release manifest size or SHA-256 does not match package for {target}")
            if unquote(Path(urlparse(artifact["url"]).path).name) != path.name:
                raise R10Error(f"release URL filename does not match package for {target}")
            report["packages"][target] = {"path": str(path), "size": size, "sha256": digest}
        for target, receipt_path in remote_receipts.items():
            report["packages"][target] = validate_remote_package_receipt(
                target, receipt_path, artifact_by_target[target]
            )
        aot = pairs(args.aot)
        remote_aot = aot_receipts(args.aot_receipt)
        unexpected_aot = (aot.keys() | remote_aot.keys()) - AOT_TARGETS
        if unexpected_aot:
            raise R10Error(f"unexpected AOT targets: {', '.join(sorted(unexpected_aot))}")
        overlap = aot.keys() & remote_aot.keys()
        if overlap:
            raise R10Error(f"AOT manifest supplied both locally and by receipt: {', '.join(sorted(overlap))}")
        for target in ("Windows-x64", "macOS-x86_64"):
            if target not in aot and target not in remote_aot:
                raise R10Error(f"missing release AOT manifest for {target}")
            manifest_path = aot[target] if target in aot else remote_aot[target][0]
            checked = verify_aot_directory(
                manifest_path,
                expected=dict(zip(("os", "arch"), target.split("-")), **metadata(target)),
                strict=not args.allow_unverified,
                signature_verifier=verifier,
                verify_components=target not in remote_aot,
            )
            if not args.allow_unverified:
                evidence = json.loads((aot[target].parent / checked["coverage"]["report_path"]).read_bytes())
                validate_post_init(evidence.get("post_init"))
                if target == "Windows-x64":
                    validate_windows_host(evidence)
            report["aot"][target] = {
                "manifest": str(manifest_path),
                "release_tag": checked["release_tag"],
                "coverage": checked["coverage"],
            }
            if target in remote_aot:
                report["aot"][target]["actions_run_id"] = remote_aot[target][1]
                report["aot"][target]["component_verification"] = "GitHub Actions package run"
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        print(args.report)
        return 0
    except (OSError, json.JSONDecodeError, R10Error) as exc:
        report["errors"].append(str(exc))
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        parser.exit(1, f"r10 release gate failed: {exc}\n")


if __name__ == "__main__":
    sys.exit(main())
