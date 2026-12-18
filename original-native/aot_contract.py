"""Build and validate the fixed r10 game module layout shared with the native loader."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import shutil
from zipfile import ZipFile

from inputs import APK, GAME, SHUTTLE_CORE, check_file
from indirect_coverage import verify_outputs
from r10_runtime import (
    validate_indirect,
    R10Error, RELEASE_TAG, X64_AOT_CPU_BASELINE, artifact_record,
    build_aot_manifest, canonical_json, verify_aot_directory,
    sha256_file, verify_signature_with_command,
)

ABI = "snx-abi-18"
TRANSLATORS = {
    "Windows-x64": ("scarletnx-f5c2fa84-llvm23.1.5-t2", ".dll"),
    "macOS-x86_64": ("scarletnx-f5c2fa84-llvm22.1.8-t2", ".intel-macos.objs"),
}
UNITS = "library-jit.cache"
REPORT = "coverage-report.json"


def verified_signature(payload, signature):
    return verify_signature_with_command(
        ["node", Path(__file__).with_name("ed25519_tool.cjs"), "--verify"], payload, signature)


def metadata(target):
    return dict(release_tag=RELEASE_TAG, game_version="26.11.1", apk_sha256=APK[2],
                game_library_sha256=GAME[2], core_sha256=SHUTTLE_CORE[2],
                translator_version=TRANSLATORS[target][0], host_abi=ABI,
                cpu_baseline=X64_AOT_CPU_BASELINE)


def validate_post_init(evidence):
    if not isinstance(evidence, dict) or not all(
            type(evidence.get(k)) is int and evidence[k] > 0
            for k in ("changed_slots", "lookups", "callbacks", "returns", "profile_entries")) or \
            evidence["lookups"] > evidence["changed_slots"] or evidence["callbacks"] != 236 or \
            evidence["returns"] != 236 or evidence["profile_entries"] != 256:
        raise R10Error("missing or incomplete post-init AOT coverage")


def validate_windows_host(report, host=None):
    digest = report.get("host_sha256")
    if not isinstance(digest, str) or not re.fullmatch("[0-9a-f]{64}", digest):
        raise R10Error("missing Windows AOT host digest")
    if host is not None and sha256_file(host)[1] != digest:
        raise R10Error("Windows host does not match the signed AOT coverage report")


def tested_windows_host(log, host):
    if host is None or not host.is_file():
        raise R10Error("Windows-x64 requires --host from the tested build")
    hashes = re.findall(r"^environment=host_sha256:([a-f0-9]{64})\r?$", log, re.M)
    if hashes != [sha256_file(host)[1]]:
        raise R10Error("host SHA-256 must match one tested Windows startup session")
    return hashes[0]


def validate_bundle(path, target, host=None):
    os_name, arch = target.split("-")
    checked = verify_aot_directory(path, strict=True, signature_verifier=verified_signature,
                                   expected=dict(os=os_name, arch=arch, **metadata(target)))
    if canonical_json(checked) != path.read_bytes():
        raise R10Error("non-canonical signed AOT manifest")
    files = checked["components"]
    if [f["component"] for f in files] != ["module", "units", "coverage-report"] or \
            not re.fullmatch("[a-f0-9]{32}" + re.escape(TRANSLATORS[target][1]), files[0]["path"]) or \
            [f["path"] for f in files[1:]] != [UNITS, REPORT] or checked["coverage"]["report_path"] != REPORT:
        raise R10Error("AOT components do not match the r10 native loader")
    if checked["coverage"]["report_sha256"] != files[2]["sha256"]:
        raise R10Error("AOT report digest mismatch")
    report = json.loads((path.parent / REPORT).read_bytes())
    validate_post_init(report.get("post_init"))
    if target == "Windows-x64":
        validate_windows_host(report, host)
    if any((path.parent / f["path"]).is_symlink() for f in files):
        raise R10Error("AOT components must be regular files")
    expected = manifest_for(target, files, checked["coverage"]["functions_total"], checked["signature"])
    if checked != expected:
        raise R10Error("non-canonical AOT contract")
    return checked


def stage_bundle(path, destination, target, host=None):
    if target == "Windows-x64" and host is None:
        raise R10Error("cannot stage a Windows AOT bundle without its host")
    checked = validate_bundle(path, target, host)
    destination.mkdir(parents=True, exist_ok=False)
    for f in checked["components"]:
        shutil.copyfile(path.parent / f["path"], destination / f["path"])
    shutil.copyfile(path, destination / "manifest.json")
    validate_bundle(destination / "manifest.json", target, host)


def manifest_for(target, files, total, signature=None):
    os_name, arch = target.split("-")
    return build_aot_manifest(**metadata(target), os_name=os_name, arch=arch, components=files,
                              coverage=dict(functions_aot=total, functions_total=total,
                                            report_path=REPORT, report_sha256=files[2]["sha256"],
                                            dynamic_code_strategy="pre-generated"), signature=signature)


def native_format(target):
    # Generate the canonical JSON grammar instead of maintaining a second JSON serializer in C.
    files = [dict(component=name, path=path, size=900001+i, sha256=str(i+1)*64)
             for i, (name, path) in enumerate([("module", "MODULE_FILE"), ("units", UNITS),
                                                ("coverage-report", REPORT)])]
    manifest = manifest_for(target, files, 900004)
    del manifest["signature"]
    raw = canonical_json(manifest).decode()
    for before, after in [("MODULE_FILE", "%s"), ("1"*64, "%s"), ("2"*64, "%s"), ("3"*64, "%s"),
                          ("900001", "%llu"), ("900002", "%llu"), ("900003", "%llu"), ("900004", "%u")]:
        raw = raw.replace(before, after)
    return '#define AOT_FORMAT ' + json.dumps(raw) + '\n#define AOT_APK "' + APK[2] + '"\n'


def post_init_from_log(log):
    changed = re.findall(r"AOT post-init mode=cache-only status=ok changed_slots=(\d+) "
                         r"lookups=(\d+) first_failure=0(?:x0)?\b", log)
    returns = re.findall(r"AOT callback returns=(\d+)\b", log)
    callbacks = re.findall(r"AOT offline callbacks=(\d+)/236 profile_entries=(\d+)/256\b", log)
    if len(changed) != 1 or len(returns) != 1 or len(callbacks) != 1:
        raise R10Error("expected exactly one cache-only post-init check")
    result = dict(changed_slots=int(changed[0][0]), lookups=int(changed[0][1]),
                  returns=int(returns[0]), callbacks=int(callbacks[0][0]), profile_entries=int(callbacks[0][1]))
    validate_post_init(result)
    return result


def coverage_from_log(log, target):
    matches = re.findall(r"AOT descriptor coverage=(\d+)/(\d+)", log)
    if len(matches) != 1 or matches[0][0] != matches[0][1] or int(matches[0][0]) <= 65537:
        raise R10Error("missing or incomplete loaded descriptor coverage")
    count = int(matches[0][0])
    markers = ["cache-only mode enabled", "AOT host stubs=65535/65535 jump helpers=2/2",
               f"module ready, {count} functions (cached)", "libczProject.so JNI_OnLoad -> 65542",
               "shuttle: first frame presented", "egl: swap #3,"]
    if target == "macOS-x86_64":
        markers.extend(["Intel core after ctor=40 ", "Intel core after ctor=254 ", "loaded cached module"])
    if any(m not in log for m in markers) or not re.search("AGE_GATE_SHOWN|NOTICE_SHOWN", log) or \
            re.search(r"undefined instruction|cache-only mode: required|AOT-00[123]|MEM-002|SHUTTLE fatal|guest.fault|"
                      r"shuttle: startup failed|\(compiled\)|\n[ \t]*\n[ \t]*\n", log, re.I):
        raise R10Error("cache-only run did not pass startup checks")
    return count


def intel_build_coverage(log):
    matches = re.findall(r"AOT descriptor coverage=(\d+)/(\d+)", log)
    if len(matches) != 1 or matches[0][0] != matches[0][1] or int(matches[0][0]) <= 65537:
        raise R10Error("incomplete Intel compiler descriptor evidence")
    count = int(matches[0][0])
    markers = ["Intel AOT build-only initialization complete", "cache-only mode enabled",
               "AOT host stubs=65535/65535 jump helpers=2/2", f"module ready, {count} functions (cached)",
               "libczProject.so JNI_OnLoad -> 65542", "loaded cached module",
               "Intel core after ctor=40 ", "Intel core after ctor=254 "]
    if any(m not in log for m in markers) or re.search(
            r"undefined instruction|AOT-00[123]|cache-only mode: required|MEM-002|fatal|guest.fault|\(compiled\)", log, re.I):
        raise R10Error("invalid Intel compiler evidence")
    return count


def prepare(target, apk, cache, log, out, host=None):
    check_file(apk, *APK[1:])
    with ZipFile(apk) as archive:
        from inputs import check_stream
        for name, size, digest in [GAME, ("lib/arm64-v8a/libczProject.so", *SHUTTLE_CORE[1:])]:
            with archive.open(name) as stream:
                check_stream(stream, name, archive.getinfo(name).file_size, size, digest)
    run = log.read_text(encoding="utf-8", errors="replace")
    count = intel_build_coverage(run) if target == "macOS-x86_64" else coverage_from_log(run, target)
    post_init = post_init_from_log(run)
    digest = tested_windows_host(run, host) if target == "Windows-x64" else None
    modules = [p for p in cache.iterdir() if re.fullmatch("[a-f0-9]{32}" + re.escape(TRANSLATORS[target][1]), p.name)]
    if len(modules) != 1 or not (cache / UNITS).is_file():
        raise R10Error("expected exactly one module and a unit cache")
    out.mkdir(parents=True, exist_ok=False)
    files = []
    for path, role in [(modules[0], "module"), (cache / UNITS, "units")]:
        if path.is_symlink() or not path.is_file():
            raise R10Error("invalid code input")
        shutil.copyfile(path, out / path.name)
        files.append(artifact_record(out / path.name, role))
    report = dict(schema=1, target=target, **metadata(target), functions_total=count, functions_aot=count,
                  dynamic_code_strategy="pre-generated", host_stubs=65535, jump_helpers=2,
                  post_init=post_init, component_sha256={f["component"]: f["sha256"] for f in files})
    if target == "Windows-x64":
        report["host_sha256"] = digest
    report["indirect"] = verify_outputs(apk, run, out / modules[0].name, out / UNITS, out.parent / (out.name + "-evidence"))
    validate_indirect(report["indirect"])
    (out / REPORT).write_bytes(canonical_json(report))
    files.append(artifact_record(out / REPORT, "coverage-report"))
    (out / "unsigned.json").write_bytes(canonical_json(manifest_for(target, files, count)))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", choices=TRANSLATORS)
    parser.add_argument("--header", type=Path)
    parser.add_argument("--verify", type=Path)
    parser.add_argument("--host", type=Path, help="tested Windows x64 shuttle-window.exe")
    for option in ("cache", "log", "apk", "out"):
        parser.add_argument("--" + option, type=Path)
    args = parser.parse_args()
    try:
        if args.header:
            args.header.write_text(native_format(args.target), encoding="ascii")
        elif args.verify:
            validate_bundle(args.verify, args.target, args.host)
            print("Signed module, unit cache, coverage report and target verified.")
        elif all((args.cache, args.log, args.apk, args.out)):
            prepare(args.target, args.apk, args.cache, args.log, args.out, args.host)
        else:
            parser.error("provide --header, --verify or --cache --log --apk --out")
    except (OSError, ValueError, KeyError) as error:
        parser.exit(1, f"AOT contract failed: {error}\n")
