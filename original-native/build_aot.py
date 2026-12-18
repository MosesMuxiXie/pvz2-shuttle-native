"""Build a portable r10 AOT package and its verified manifest.

This command deliberately accepts already generated translator output.  The
translator remains a build-machine dependency and is never silently shipped
as a user-side fallback.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import shutil
import sys

from inputs import APK, GAME, SHUTTLE_CORE, check_file
from r10_runtime import R10Error, RELEASE_TAG, artifact_record, build_aot_manifest, canonical_json, sha256_file


X64_AOT_CPU_BASELINE = "x86-64+cx16"

TARGETS = {
    "Windows-x64": ("Windows", "x64"),
    "macOS-x86_64": ("macOS", "x86_64"),
    "Windows-arm64": ("Windows", "arm64"),
    "macOS-arm64": ("macOS", "arm64"),
}


def arguments() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--target", choices=TARGETS, required=True)
    parser.add_argument("--apk", type=Path, required=True)
    parser.add_argument("--game-library", type=Path, required=True)
    parser.add_argument("--core", type=Path, required=True)
    parser.add_argument("--translator-version", required=True)
    parser.add_argument("--host-abi", required=True)
    parser.add_argument("--cpu-baseline", default=X64_AOT_CPU_BASELINE)
    parser.add_argument("--component", action="append", default=[], metavar="NAME=FILE",
                        help="AOT component to copy into the package")
    parser.add_argument("--coverage-report", type=Path, required=True,
                        help="translator-generated JSON report binding function coverage and component hashes")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--release-tag", default=RELEASE_TAG)
    parser.add_argument("--signature", type=Path, help="JSON signature object created by the release signer")
    return parser


def parse_component(value: str) -> tuple[str, Path]:
    name, separator, path = value.partition("=")
    if not separator or not name or not path:
        raise R10Error(f"invalid --component value: {value!r}")
    return name, Path(path)


def main(argv: list[str] | None = None) -> int:
    parser = arguments()
    args = parser.parse_args(argv)
    try:
        check_file(args.apk, *APK[1:])
        check_file(args.core, *SHUTTLE_CORE[1:])
        check_file(args.game_library, *GAME[1:])
        target_os, target_arch = TARGETS[args.target]
        if target_arch in ("x64", "x86_64") and args.cpu_baseline != X64_AOT_CPU_BASELINE:
            raise R10Error(f"x64 AOT artifacts require the pinned CPU baseline {X64_AOT_CPU_BASELINE}")
        report_bytes = args.coverage_report.read_bytes()
        if not report_bytes or len(report_bytes) > 16 * 1024 * 1024:
            raise R10Error("coverage report is empty or too large")
        report = json.loads(report_bytes)
        if not isinstance(report, dict):
            raise R10Error("coverage report must be a JSON object")
        input_digests = {
            "apk_sha256": sha256_file(args.apk)[1],
            "game_library_sha256": sha256_file(args.game_library)[1],
            "core_sha256": sha256_file(args.core)[1],
        }
        expected_report = {
            "schema": 1,
            "release_tag": args.release_tag,
            "game_version": "26.11.1",
            "target": args.target,
            "translator_version": args.translator_version,
            "host_abi": args.host_abi,
            "cpu_baseline": args.cpu_baseline,
            **input_digests,
        }
        if any(report.get(key) != value for key, value in expected_report.items()):
            raise R10Error("coverage report does not match the selected target or build inputs")
        from r10_runtime import validate_indirect
        validate_indirect(report.get("indirect"))
        coverage_total = report.get("functions_total")
        coverage_aot = report.get("functions_aot")
        strategy = report.get("dynamic_code_strategy")
        if type(coverage_total) is not int or coverage_total <= 0 or type(coverage_aot) is not int or \
                coverage_aot < 0 or coverage_aot > coverage_total or strategy not in ("pre-generated", "interpreter"):
            raise R10Error("coverage report has invalid function coverage or dynamic-code strategy")
        if coverage_aot != coverage_total:
            raise R10Error("r10 AOT output must cover every discovered game function")
        if strategy != "pre-generated":
            raise R10Error("r10 AOT output cannot use an interpreter fallback")
        report_components = report.get("component_sha256")
        if not isinstance(report_components, dict):
            raise R10Error("coverage report must list component_sha256")
        args.output.mkdir(parents=True, exist_ok=True)
        components = []
        copied_digests = {}
        for name, source in map(parse_component, args.component):
            if not source.is_file():
                raise R10Error(f"missing generated AOT component: {source}")
            source_digest = sha256_file(source)[1]
            copied_digests[name] = source_digest
            if report_components.get(name) != source_digest:
                raise R10Error(f"coverage report hash does not match component {name}")
            destination = args.output / source.name
            if destination.resolve() == source.resolve():
                raise R10Error("AOT output must be separate from translator input files")
            shutil.copyfile(source, destination)
            components.append(artifact_record(destination, name))
        if not components:
            raise R10Error("at least one generated AOT component is required")
        if set(report_components) != set(copied_digests):
            raise R10Error("coverage report components do not match the provided AOT components")
        report_path = args.output / "coverage-report.json"
        shutil.copyfile(args.coverage_report, report_path)
        _, report_digest = sha256_file(report_path)
        components.append(artifact_record(report_path, "coverage-report"))
        signature = json.loads(args.signature.read_text(encoding="utf-8")) if args.signature else None
        manifest = build_aot_manifest(
            release_tag=args.release_tag,
            game_version="26.11.1",
            apk_sha256=__import__("hashlib").sha256(args.apk.read_bytes()).hexdigest(),
            game_library_sha256=__import__("hashlib").sha256(args.game_library.read_bytes()).hexdigest(),
            core_sha256=__import__("hashlib").sha256(args.core.read_bytes()).hexdigest(),
            translator_version=args.translator_version,
            host_abi=args.host_abi,
            os_name=target_os,
            arch=target_arch,
            cpu_baseline=args.cpu_baseline,
            coverage={
                "functions_total": coverage_total,
                "functions_aot": coverage_aot,
                "dynamic_code_strategy": strategy,
                "report_path": report_path.name,
                "report_sha256": report_digest,
            },
            components=components,
            signature=signature,
        )
        (args.output / "manifest.json").write_bytes(canonical_json(manifest))
        print(args.output / "manifest.json")
        return 0
    except (OSError, KeyError, R10Error, json.JSONDecodeError) as exc:
        parser.exit(1, f"AOT build failed: {exc}\n")


if __name__ == "__main__":
    sys.exit(main())
