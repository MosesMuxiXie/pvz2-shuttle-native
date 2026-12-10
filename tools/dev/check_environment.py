"""Check configured tool paths and the installed reference without changing it."""
from __future__ import annotations

import argparse
from datetime import datetime, timezone
from pathlib import Path

from env_common import ROOT, configuration, decode_output, identity, run, write_json


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify-obb", action="store_true", help="Hash the full device OBB")
    parser.add_argument("--output", type=Path, default=ROOT / "build/environment/verified.json")
    args = parser.parse_args()
    config = configuration()
    report = {"captured_utc": datetime.now(timezone.utc).isoformat(), "tools": {}, "errors": []}
    tools = config["Tools"]
    for name, path in tools.items():
        present = bool(path) and Path(path).exists()
        report["tools"][name] = {"path": path, "exists": present}
        if not present:
            report["errors"].append(f"Missing tool: {name}")
    probes = {"Adb": ["version"], "CMake": ["--version"], "Python": ["--version"]}
    for name, arguments in probes.items():
        if report["tools"][name]["exists"]:
            try:
                output = run([tools[name], *arguments])
                report["tools"][name]["version"] = decode_output(output.stdout).splitlines()[0]
            except Exception as error:
                report["errors"].append(str(error))
    if report["tools"]["Craft"]["exists"]:
        import json
        result = run([tools["Craft"], "engines-adb-check", "--output-format", "json"])
        evidence = json.loads(decode_output(result.stdout))
        report["craft_adb"] = evidence
        if not evidence.get("result", {}).get("available"):
            report["errors"].append("Craft Anything cannot find ADB")
    try:
        report["reference"] = identity(config, verify_obb=args.verify_obb)
        if report["reference"]["baseline_mismatches"]:
            report["errors"].append("Reference APK/OBB/data/core does not match configured baseline")
    except Exception as error:
        report["errors"].append(str(error))
    report["ready"] = not report["errors"]
    write_json(args.output, report)
    print(f"Environment ready: {report['ready']}; report: {args.output.resolve()}")
    for error in report["errors"]:
        print(error)
    return 0 if report["ready"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
