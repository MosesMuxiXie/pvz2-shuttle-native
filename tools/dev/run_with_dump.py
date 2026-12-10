"""Run one selected native executable under ProcDump and preserve its evidence."""
from __future__ import annotations

import argparse
from pathlib import Path
import shutil
import struct
import subprocess

from env_common import ROOT, configuration, decode_output, evidence_directory, run, sha256, write_json


def dump_identity(path: Path) -> dict:
    with path.open("rb") as stream:
        header = stream.read(32)
        if len(header) != 32 or header[:4] != b"MDMP":
            raise ValueError(f"Invalid minidump header: {path}")
        count, directory = struct.unpack_from("<II", header, 8)
        if directory + count * 12 > path.stat().st_size:
            raise ValueError(f"Truncated stream directory: {path}")
        stream.seek(directory)
        entries = [struct.unpack("<III", stream.read(12)) for _ in range(count)]
        result = {"file": path.name, "bytes": path.stat().st_size, "sha256": sha256(path)}
        for kind, size, offset in entries:
            if kind == 6 and size >= 168:
                stream.seek(offset + 8)
                result["exception_code"] = f"0x{struct.unpack('<I', stream.read(4))[0]:08X}"
        return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--output-root", type=Path, default=ROOT / "build/dumps")
    parser.add_argument("--timeout", type=int, default=300)
    parser.add_argument("--analyze", action="store_true", help="Open captured dumps with configured CDB and matching local PDB")
    parser.add_argument("arguments", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    target = args.exe.resolve(strict=True)
    output = evidence_directory(target.stem, args.output_root)
    arguments = args.arguments[1:] if args.arguments[:1] == ["--"] else args.arguments
    config = configuration()
    binary_dir = output / "binary"
    binary_dir.mkdir()
    shutil.copy2(target, binary_dir / target.name)
    command = [config["Tools"]["ProcDump"], "-accepteula", "-ma", "-e", "-x", str(output), str(target), *arguments]
    report = {"executable": str(target), "executable_sha256": sha256(target),
              "arguments": arguments, "working_directory": str(Path.cwd()),
              "command": command, "procdump_exit_code": None}
    report["binary_snapshot"] = f"binary/{target.name}"
    pdb = target.with_suffix(".pdb")
    if pdb.exists():
        shutil.copy2(pdb, binary_dir / pdb.name)
        report["pdb"] = {"path": str(pdb), "sha256": sha256(pdb)}
    write_json(output / "manifest.json", report)
    try:
        result = run(command, timeout=args.timeout, check=False)
        stdout, stderr, exit_code = result.stdout, result.stderr, result.returncode
    except subprocess.TimeoutExpired as error:
        stdout, stderr, exit_code = error.stdout or b"", error.stderr or b"", 124
        report["timed_out"] = True
        report["limitation"] = "ProcDump monitoring timed out; the target may still be running"
    (output / "procdump.stdout.bin").write_bytes(stdout)
    (output / "procdump.stderr.bin").write_bytes(stderr)
    log = decode_output(stdout) + "\n" + decode_output(stderr)
    (output / "procdump.log").write_text(log, encoding="utf-8")
    report["procdump_exit_code"] = exit_code
    report["dumps"] = [dump_identity(path) for path in sorted(output.glob("*.dmp"))]
    write_json(output / "manifest.json", report)
    if args.analyze:
        report["analyses"] = []
        for dump in report["dumps"]:
            analysis = run([config["Tools"]["Cdb"], "-z", str(output / dump["file"]),
                            "-y", str(binary_dir), "-c", ".ecxr; kv; q"], check=False)
            log_name = dump["file"] + ".cdb.txt"
            (output / log_name).write_text(decode_output(analysis.stdout) + decode_output(analysis.stderr), encoding="utf-8")
            report["analyses"].append({"file": log_name, "cdb_exit_code": analysis.returncode})
        write_json(output / "manifest.json", report)
    print(f"ProcDump evidence: {output}; exit={exit_code}; dumps={len(report['dumps'])}")
    for dump in report["dumps"]:
        print(f"{dump['file']}: {dump.get('exception_code', 'no exception stream')}")
    # This is ProcDump's exit code, not a claim about the target's exit status.
    return exit_code


if __name__ == "__main__":
    raise SystemExit(main())
