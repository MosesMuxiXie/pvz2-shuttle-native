"""Local, offline developer tooling; never imported by the C++ client."""
from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path
import subprocess
from datetime import datetime, timezone
import uuid

ROOT = Path(__file__).resolve().parents[2]


def configuration() -> dict:
    path = Path(os.environ.get(
        "PVZ_DEV_CONFIG", Path.home() / ".codex/tools/pvz-shuttle/environment.json"))
    result = json.loads(path.read_text(encoding="utf-8-sig"))
    if result.get("SchemaVersion") != 1:
        raise ValueError(f"Unsupported environment config: {path}")
    return result


def decode_output(raw: bytes) -> str:
    # Sysinternals writes UTF-16LE to redirected pipes, sometimes without a BOM.
    if raw.startswith((b"\xff\xfe", b"\xfe\xff")):
        return raw.decode("utf-16", errors="replace")
    if b"\x00" in raw[:200]:
        return raw.decode("utf-16-le", errors="replace")
    return raw.decode("utf-8", errors="replace")


def run(argv: list[str], *, timeout: int = 60, check: bool = True,
        env: dict | None = None, cwd: Path | None = None) -> subprocess.CompletedProcess:
    result = subprocess.run([str(a) for a in argv], capture_output=True,
                            timeout=timeout, env=env, cwd=cwd)
    if check and result.returncode:
        message = decode_output(result.stderr or result.stdout).strip()
        raise RuntimeError(f"{Path(argv[0]).name}: exit {result.returncode}: {message}")
    return result


def adb(config: dict, *arguments: str, timeout: int = 60, check: bool = True) -> str:
    result = run([config["Tools"]["Adb"], "-s", config["Android"]["Serial"],
                  *arguments], timeout=timeout, check=check)
    return decode_output(result.stdout).strip()


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def write_json(path: Path, data: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def evidence_directory(label: str, parent: Path) -> Path:
    if not label or any(c not in "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_" for c in label):
        raise ValueError("Label must contain only ASCII letters, digits, '-' and '_'")
    timestamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    path = parent.resolve() / f"{timestamp}-{label}-{uuid.uuid4().hex[:8]}"
    path.mkdir(parents=True, exist_ok=False)
    return path


def identity(config: dict, *, verify_obb: bool = False) -> dict:
    android = config["Android"]
    package = android["Package"]
    package_dump = adb(config, "shell", "dumpsys", "package", package)
    import re
    version = re.search(r"versionName=(\S+)", package_dump)
    code = re.search(r"versionCode=(\d+)", package_dump)
    if not version or not code:
        raise RuntimeError(f"Package is not installed: {package}")
    apk_paths = adb(config, "shell", "pm", "path", package).splitlines()
    if len(apk_paths) != 1 or not apk_paths[0].startswith("package:"):
        raise RuntimeError("Expected the single base APK; inspect split installation separately")
    installed_hash = adb(config, "shell", "sha256sum", apk_paths[0][8:]).split()[0]
    obb_bytes = int(adb(config, "shell", "stat", "-c", "%s", android["ObbPath"]))
    patch_hash = adb(config, "shell", "sha256sum", android["PatchPath"], check=False)
    data_version = adb(config, "shell", "cat", android["DataVersionPath"], check=False)
    result = {
        "package": package, "version_name": version.group(1), "version_code": code.group(1),
        "apk_sha256": installed_hash, "obb_bytes": obb_bytes,
        "obb_sha256": None, "obb_hash_verified_this_run": verify_obb,
        "external_core_sha256": patch_hash.split()[0] if patch_hash else None,
        "data_version_record": data_version or None,
        "android_release": adb(config, "shell", "getprop", "ro.build.version.release"),
        "abis": adb(config, "shell", "getprop", "ro.product.cpu.abilist"),
        "native_bridge": adb(config, "shell", "getprop", "ro.dalvik.vm.native.bridge"),
        "display": adb(config, "shell", "wm", "size"),
        "density": adb(config, "shell", "wm", "density"),
    }
    if verify_obb:
        result["obb_sha256"] = adb(config, "shell", "sha256sum", android["ObbPath"], timeout=180).split()[0]
    reference = config["Reference"]
    expected = {"version_name": reference["VersionName"], "version_code": reference["VersionCode"],
                "apk_sha256": reference["ApkSha256"], "obb_bytes": reference["ObbBytes"]}
    if verify_obb:
        expected["obb_sha256"] = reference["ObbSha256"]
    # A data release can change while the APK remains identical. Older configurations
    # remain inspectable; selected baselines pin the complete observed reference group.
    for field, configured in (("data_version_record", "DataVersion"),
                              ("external_core_sha256", "ExternalCoreSha256")):
        if configured in reference:
            expected[field] = reference[configured]
    mismatches = {key: {"expected": value, "actual": result[key]}
                  for key, value in expected.items() if result[key] != value}
    result["baseline_mismatches"] = mismatches
    return result
