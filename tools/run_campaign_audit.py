"""Run campaign_audit in small, resumable batches from one set of game data."""

from __future__ import annotations

import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor, as_completed
import hashlib
import json
import os
from pathlib import Path
import subprocess


def json_bytes(data: object) -> bytes:
    return (json.dumps(data, ensure_ascii=False, indent=1, sort_keys=True) + "\n").encode("utf-8")


def read_json(path: Path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def write_json(path: Path, data: object) -> None:
    temporary = path.with_suffix(path.suffix + ".tmp")
    temporary.write_bytes(json_bytes(data))
    temporary.replace(path)


def file_digest(path: Path) -> str:
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def input_digest(content: Path, generated: Path) -> str:
    digest = hashlib.sha256()
    for index, root in enumerate((content, generated)):
        for path in sorted(root.rglob("*")):
            if path.suffix in {".json", ".pack", ".csv"} and path.is_file():
                digest.update(f"{index}/{path.relative_to(root).as_posix()}\0".encode("utf-8"))
                digest.update(bytes.fromhex(file_digest(path)))
    return digest.hexdigest()


def run(args: argparse.Namespace) -> int:
    exe, content, output = args.exe.resolve(), args.content.resolve(), args.output.resolve()
    generated = next(path for path in (content / "generated", content.parent / "generated",
                                       content.parent / "native/generated") if (path / "content.pack").is_file())
    profile = args.profile.resolve() if args.profile else None
    available = {path.stem for path in (content / "levels").glob("*.json")}
    requested = read_json(args.levels) if args.levels else sorted(available)
    if not isinstance(requested, list) or not all(isinstance(level, str) and level in available for level in requested):
        raise ValueError("the level list must be an array of known level ids")
    ids = sorted(set(requested))
    if not ids:
        raise ValueError("there are no levels to audit")
    chunks = [ids[i:i + args.batch] for i in range(0, len(ids), args.batch)]
    output.mkdir(parents=True, exist_ok=True)
    manifest = {
        "format": "pvz2-shuttle/campaign-batch@1", "binary": file_digest(exe),
        "data": input_digest(content, generated), "profile": file_digest(profile) if profile else None,
        "seconds": args.seconds, "strategy": args.strategy, "batch": args.batch,
        "levels": hashlib.sha256(json_bytes(ids)).hexdigest(),
    }
    manifest_path = output / "manifest.json"
    if manifest_path.exists():
        if read_json(manifest_path) != manifest:
            raise ValueError("audit inputs changed; use a separate output directory")
    else:
        write_json(manifest_path, manifest)

    environment = os.environ.copy()
    environment["PVZ_GENERATED_DIR"] = str(generated)

    def load_batch(path: Path, group: list[str]) -> list[dict] | None:
        if not path.is_file():
            return None
        try:
            report = read_json(path)
            rows = report["levels"]
            label = "default" if args.strategy in {"campaign", "json"} else args.strategy
            if (report["seconds"] != args.seconds or report["rules"] != ("json" if args.strategy == "json" else "pack")
                    or report["strategy"] != label or sorted(row["level"] for row in rows) != group
                    or any(row["status"] not in {"won", "lost", "playing"} for row in rows)):
                return None
            return rows
        except (KeyError, TypeError, ValueError):
            return None

    def probe(index: int, group: list[str]) -> tuple[list[dict], bool]:
        path = output / f"batch-{index + 1:03d}.json"
        saved = load_batch(path, group)
        if saved is not None:
            return saved, True
        temporary = path.with_suffix(".pending.json")
        command = [str(exe), str(content), str(temporary), str(args.seconds), args.strategy]
        if profile:
            command.extend(["--profile", str(profile)])
        command.extend(group)
        result = subprocess.run(command, cwd=content.parent, env=environment, capture_output=True,
                                text=True, encoding="utf-8", errors="replace", timeout=900, check=False)
        if result.returncode != 0:
            raise RuntimeError(f"batch {index + 1} exited {result.returncode}: {result.stderr.strip()}")
        rows = load_batch(temporary, group)
        if rows is None:
            raise RuntimeError(f"batch {index + 1} did not produce a complete report")
        temporary.replace(path)
        return rows, False

    rows = []
    restored = 0
    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        jobs = [pool.submit(probe, index, chunk) for index, chunk in enumerate(chunks)]
        for job in as_completed(jobs):
            completed, cached = job.result()
            rows.extend(completed)
            restored += len(completed) if cached else 0
            print(f"{len(rows)}/{len(ids)} levels complete ({restored} restored)", flush=True)
    if input_digest(content, generated) != manifest["data"] or file_digest(exe) != manifest["binary"]:
        raise RuntimeError("campaign data or audit binary changed during the run")
    if profile and file_digest(profile) != manifest["profile"]:
        raise RuntimeError("campaign profile changed during the run")
    counts = dict(Counter(row["status"] for row in rows))
    write_json(output / "report.json", {"format": manifest["format"], "seconds": args.seconds,
               "strategy": args.strategy, "profileKind": "owned-deck" if profile else "starter-deck",
               "statusCounts": counts, "resumedLevels": restored, "levels": sorted(rows, key=lambda row: row["level"])})
    print(json.dumps(counts, sort_keys=True), flush=True)
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--content", type=Path, default=Path("content"))
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--levels", type=Path, help="JSON array of level ids, defaults to the whole campaign")
    parser.add_argument("--strategy", choices=("campaign", "json", "courier", "adaptive", "defend", "search", "reinforce", "field", "siege"),
                        default="search")
    parser.add_argument("--profile", type=Path, help="optional owned cards and upgrades for search")
    parser.add_argument("--seconds", type=int, default=720)
    parser.add_argument("--workers", type=int, default=6)
    parser.add_argument("--batch", type=int, default=20)
    args = parser.parse_args()
    if args.seconds not in range(1, 3601) or min(args.workers, args.batch) < 1:
        parser.error("seconds must be in [1, 3600], workers and batch must be positive")
    if args.profile and args.strategy not in {"search", "reinforce", "field", "siege"}:
        parser.error("only search, reinforce, field and siege accept a profile")
    try:
        return run(args)
    except (OSError, ValueError, RuntimeError, StopIteration, subprocess.SubprocessError) as error:
        parser.exit(1, f"campaign audit: {error or 'no generated content pack'}\n")


if __name__ == "__main__":
    raise SystemExit(main())
