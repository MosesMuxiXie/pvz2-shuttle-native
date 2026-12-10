"""Capture the current Android reference; never installs, updates or clears it."""
from __future__ import annotations

import argparse
from datetime import datetime, timezone
import json
from pathlib import Path
import uuid

from env_common import ROOT, adb, configuration, evidence_directory, identity, sha256, write_json


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--label", required=True)
    parser.add_argument("--context", type=Path, help="JSON with scene/level/plant levels/difficulty/costume/save provenance")
    parser.add_argument("--record-seconds", type=int, default=0)
    parser.add_argument("--verify-obb", action="store_true")
    parser.add_argument("--output-root", type=Path, default=ROOT / "build/reference")
    args = parser.parse_args()
    if not 0 <= args.record_seconds <= 180:
        parser.error("--record-seconds must be 0..180")
    context = json.loads(args.context.read_text(encoding="utf-8-sig")) if args.context else {
        "scene": args.label, "level": "unrecorded", "plant_levels": "unrecorded",
        "difficulty": "unrecorded", "costumes": "unrecorded", "save_provenance": "unrecorded",
        "audio": "screenrecord has no audio; capture separately for audio parity",
    }
    config = configuration()
    output = evidence_directory(args.label, args.output_root)
    report = {"captured_utc": datetime.now(timezone.utc).isoformat(), "context": context,
              "reference": identity(config, verify_obb=args.verify_obb), "complete": False}
    write_json(output / "manifest.json", report)
    if report["reference"]["baseline_mismatches"]:
        raise RuntimeError(f"Reference mismatch; evidence retained at {output}")
    token = uuid.uuid4().hex
    temporary = []
    try:
        remote_png = f"/sdcard/Pictures/pvz-reference-{token}.png"
        temporary.append(remote_png)
        adb(config, "shell", "screencap", "-p", remote_png)
        adb(config, "pull", remote_png, str(output / "screen.png"))
        foreground = adb(config, "shell", "dumpsys", "activity", "activities")
        report["foreground"] = [line.strip() for line in foreground.splitlines()
                                if "ResumedActivity" in line]
        processes = adb(config, "shell", "pidof", config["Android"]["Package"], check=False).split()
        report["app_pids"] = processes
        for process_id in processes:
            log = adb(config, "logcat", "-d", "--pid", process_id, "-v", "threadtime", "-t", "2000")
            (output / f"app-{process_id}.log").write_text(log + "\n", encoding="utf-8")
        if report["reference"]["external_core_sha256"]:
            patch = output / "active-libczProject.so"
            adb(config, "pull", config["Android"]["PatchPath"], str(patch))
            if sha256(patch) != report["reference"]["external_core_sha256"]:
                raise RuntimeError("Active core changed during capture; capture a stable reference again")
        if args.record_seconds:
            remote_video = f"/sdcard/Movies/pvz-reference-{token}.mp4"
            temporary.append(remote_video)
            print(f"Recording {args.record_seconds}s; perform the reference actions now", flush=True)
            adb(config, "shell", "screenrecord", "--time-limit", str(args.record_seconds),
                "--bit-rate", "8000000", remote_video, timeout=args.record_seconds + 30)
            adb(config, "pull", remote_video, str(output / "screen.mp4"), timeout=120)
        report["reference_after"] = identity(config)
        for key in ("apk_sha256", "external_core_sha256", "data_version_record", "obb_bytes"):
            if report["reference_after"][key] != report["reference"][key]:
                raise RuntimeError(f"Reference changed during capture: {key}")
        report["files"] = {path.name: {"bytes": path.stat().st_size, "sha256": sha256(path)}
                           for path in sorted(output.iterdir()) if path.name != "manifest.json"}
        report["complete"] = True
    finally:
        write_json(output / "manifest.json", report)
        # Only delete files uniquely created by this invocation.
        for path in temporary:
            adb(config, "shell", "rm", "-f", path, check=False)
    print(f"Reference evidence: {output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
