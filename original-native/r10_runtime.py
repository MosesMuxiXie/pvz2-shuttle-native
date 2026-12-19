"""Shared r10 release, AOT, diagnostics, and update primitives.

The native hosts use the same rules through generated metadata.  Keeping the
validation here makes the release gate deterministic and gives the launcher a
safe offline path when an update service is unavailable.
"""
from __future__ import annotations

from dataclasses import dataclass
import base64
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import shlex
import subprocess
import tempfile
import time
from typing import Any, Callable, Iterable, Mapping
from urllib.parse import urlsplit
from urllib.error import HTTPError, URLError
from urllib.request import Request, urlopen
import zipfile


R10_GAME_VERSION = "26.11.1"
RELEASE_TAG = "original-native-26.11.1-t3"
R10_SCHEMA = 1
SUPPORTED_TARGETS = frozenset({
    "Windows-x64", "Windows-arm64", "macOS-x86_64", "macOS-arm64",
})
X64_AOT_TARGETS = frozenset({"Windows-x64", "macOS-x86_64"})
X64_AOT_CPU_BASELINE = "x86-64+cx16"
REQUIRED_AOT_FIELDS = (
    "schema", "release_tag", "game_version", "apk_sha256", "game_library_sha256",
    "core_sha256", "translator_version", "host_abi", "os", "arch", "cpu_baseline",
    "coverage", "components", "signature",
)
HEX64 = re.compile(r"^[0-9a-f]{64}$")
TAG = re.compile(
    r"^original-native-(\d{1,3})\.(\d{1,3})\.(\d{1,3})"
    r"(?:-([rt])(\d{1,5})(?:\.(\d{1,3}))?)?$"
)


class R10Error(ValueError):
    """An input cannot be used by the r10 release path."""


def canonical_json(value: Any) -> bytes:
    return (json.dumps(value, ensure_ascii=False, sort_keys=True, separators=(",", ":")) + "\n").encode("utf-8")


def parse_release_version(tag: str) -> tuple[int, int, int, int, int, int]:
    match = TAG.fullmatch(tag)
    if not match:
        raise R10Error(f"invalid release tag: {tag!r}")
    channel = {None: 0, "r": 1, "t": 2}[match.group(4)]
    return (int(match.group(1)), int(match.group(2)), int(match.group(3)), channel,
            int(match.group(5) or 0), int(match.group(6) or 0))


def compare_release_versions(left: str, right: str) -> int:
    a, b = parse_release_version(left), parse_release_version(right)
    return (a > b) - (a < b)


def sha256_file(path: Path, chunk_size: int = 1024 * 1024) -> tuple[int, str]:
    digest = hashlib.sha256()
    size = 0
    with path.open("rb") as stream:
        while chunk := stream.read(chunk_size):
            size += len(chunk)
            digest.update(chunk)
    return size, digest.hexdigest()


def _digest(value: Any, field: str) -> str:
    if not isinstance(value, str):
        raise R10Error(f"{field} must be a SHA-256 string")
    value = value.removeprefix("sha256:").lower()
    if not HEX64.fullmatch(value):
        raise R10Error(f"{field} must contain 64 hexadecimal characters")
    return value


def artifact_record(path: Path, component: str, relative_path: str | None = None) -> dict[str, Any]:
    if not path.is_file():
        raise R10Error(f"missing AOT component: {path}")
    size, digest = sha256_file(path)
    return {
        "component": component,
        "path": relative_path or path.name,
        "size": size,
        "sha256": digest,
    }


def signing_payload(manifest: Mapping[str, Any]) -> dict[str, Any]:
    payload = dict(manifest)
    payload.pop("signature", None)
    return payload


def manifest_digest(manifest: Mapping[str, Any]) -> str:
    return hashlib.sha256(canonical_json(signing_payload(manifest))).hexdigest()


def build_aot_manifest(
    *,
    release_tag: str,
    game_version: str,
    apk_sha256: str,
    game_library_sha256: str,
    core_sha256: str,
    translator_version: str,
    host_abi: str,
    os_name: str,
    arch: str,
    cpu_baseline: str,
    coverage: Mapping[str, Any],
    components: Iterable[Mapping[str, Any]],
    signature: Mapping[str, Any] | None = None,
) -> dict[str, Any]:
    manifest = {
        "schema": R10_SCHEMA,
        "release_tag": release_tag,
        "game_version": game_version,
        "apk_sha256": _digest(apk_sha256, "apk_sha256"),
        "game_library_sha256": _digest(game_library_sha256, "game_library_sha256"),
        "core_sha256": _digest(core_sha256, "core_sha256"),
        "translator_version": translator_version,
        "host_abi": host_abi,
        "os": os_name,
        "arch": arch,
        "cpu_baseline": cpu_baseline,
        "coverage": dict(coverage),
        "components": [dict(component) for component in components],
        "signature": dict(signature) if signature else None,
    }
    validate_aot_manifest(manifest)
    return manifest


def _safe_relative(path: str) -> Path:
    candidate = Path(path)
    if not path or candidate.is_absolute() or ".." in candidate.parts:
        raise R10Error(f"unsafe component path: {path!r}")
    return candidate


def validate_aot_manifest(
    manifest: Mapping[str, Any],
    *,
    expected: Mapping[str, str] | None = None,
    strict: bool = False,
    signature_verifier: Callable[[bytes, Mapping[str, Any]], bool] | None = None,
) -> None:
    missing = [field for field in REQUIRED_AOT_FIELDS if field not in manifest]
    if missing:
        raise R10Error(f"AOT manifest missing fields: {', '.join(missing)}")
    if manifest["schema"] != R10_SCHEMA:
        raise R10Error(f"unsupported AOT manifest schema: {manifest['schema']!r}")
    release_tag = manifest["release_tag"]
    parse_release_version(release_tag)
    if manifest.get("game_version") != R10_GAME_VERSION:
        raise R10Error(f"AOT game version must be {R10_GAME_VERSION}")
    for field in ("apk_sha256", "game_library_sha256", "core_sha256"):
        _digest(manifest[field], field)
    if not isinstance(manifest["translator_version"], str) or not manifest["translator_version"].strip():
        raise R10Error("translator_version is required")
    if not isinstance(manifest["host_abi"], str) or not manifest["host_abi"].strip():
        raise R10Error("host_abi is required")
    target = f"{manifest['os']}-{manifest['arch']}"
    if target not in SUPPORTED_TARGETS:
        raise R10Error(f"unsupported AOT target: {target}")
    if target in X64_AOT_TARGETS and manifest.get("cpu_baseline") != X64_AOT_CPU_BASELINE:
        raise R10Error(f"x64 AOT artifacts require the pinned CPU baseline {X64_AOT_CPU_BASELINE}")
    coverage = manifest["coverage"]
    if not isinstance(coverage, Mapping):
        raise R10Error("coverage must be an object")
    for field in ("functions_total", "functions_aot"):
        if type(coverage.get(field)) is not int or coverage[field] < 0:
            raise R10Error(f"coverage.{field} must be a non-negative integer")
    if coverage["functions_aot"] > coverage["functions_total"]:
        raise R10Error("AOT coverage exceeds the discovered function count")
    strategy = coverage.get("dynamic_code_strategy")
    if strategy not in ("pre-generated", "interpreter"):
        raise R10Error("coverage.dynamic_code_strategy must be pre-generated or interpreter")
    components = manifest["components"]
    if not isinstance(components, list) or not components:
        raise R10Error("AOT manifest must list at least one component")
    component_names: set[str] = set()
    component_paths: set[str] = set()
    for component in components:
        if not isinstance(component, Mapping):
            raise R10Error("AOT component must be an object")
        if not isinstance(component.get("component"), str) or not component["component"]:
            raise R10Error("AOT component name is required")
        component_path = _safe_relative(str(component.get("path", ""))).as_posix()
        if component["component"] in component_names or component_path in component_paths:
            raise R10Error("AOT component names and paths must be unique")
        component_names.add(component["component"])
        component_paths.add(component_path)
        if not isinstance(component.get("size"), int) or component["size"] <= 0:
            raise R10Error("AOT component size must be positive")
        _digest(component.get("sha256"), f"component {component['component']} sha256")
    signature = manifest["signature"]
    if strict:
        if coverage["functions_total"] == 0:
            raise R10Error("release AOT coverage report is empty")
        if coverage["functions_aot"] != coverage["functions_total"]:
            raise R10Error("release AOT coverage is incomplete")
        if strategy == "interpreter":
            raise R10Error("release AOT cannot depend on an interpreter fallback")
        _digest(coverage.get("report_sha256"), "coverage.report_sha256")
        report_path = _safe_relative(str(coverage.get("report_path", ""))).as_posix()
        if report_path not in component_paths:
            raise R10Error("release AOT coverage report must be listed as a component")
        if not isinstance(signature, Mapping):
            raise R10Error("release AOT manifest must be signed")
        if signature.get("algorithm") != "ed25519" or not isinstance(signature.get("key_id"), str):
            raise R10Error("release AOT signature metadata is invalid")
        try:
            if len(base64.b64decode(signature.get("value", ""), validate=True)) != 64:
                raise ValueError("wrong signature length")
        except Exception as exc:
            raise R10Error("release AOT signature is not valid base64") from exc
        if signature_verifier is None or not signature_verifier(canonical_json(signing_payload(manifest)), signature):
            raise R10Error("release AOT signature could not be verified")
    if expected:
        for field, value in expected.items():
            if field in manifest and str(manifest[field]).lower() != str(value).lower():
                raise R10Error(f"AOT manifest {field} does not match the installed input")


def validate_indirect(evidence):
    if not isinstance(evidence, dict) or any(
        type(evidence.get(k)) is not int or evidence[k] != expected
        for k, expected in (("priority", 58), ("total", 11284), ("static", 11284), ("post_init", 11284))
    ) or any(not isinstance(evidence.get(k), str) or not re.fullmatch("[a-f0-9]{64}", evidence[k])
             for k in ("targets_sha256", "detail_sha256")):
        raise R10Error("incomplete indirect AOT coverage")
    if evidence["targets_sha256"] != "b3729c393883877067359f99fcf96a9ab9df92f34c19fd1f4be12e44fcc62d50":
        raise R10Error("unexpected indirect target list for 26.11.1")


def verify_aot_directory(
    manifest_path: Path,
    *,
    expected: Mapping[str, str] | None = None,
    strict: bool = False,
    signature_verifier: Callable[[bytes, Mapping[str, Any]], bool] | None = None,
) -> dict[str, Any]:
    try:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise R10Error(f"cannot read AOT manifest {manifest_path}") from exc
    if not isinstance(manifest, Mapping):
        raise R10Error("AOT manifest must be a JSON object")
    validate_aot_manifest(manifest, expected=expected, strict=strict, signature_verifier=signature_verifier)
    root = manifest_path.parent
    for component in manifest["components"]:
        path = root / _safe_relative(component["path"])
        if not path.is_file():
            raise R10Error(f"missing AOT component file: {path}")
        size, digest = sha256_file(path)
        if size != component["size"] or digest != component["sha256"].removeprefix("sha256:").lower():
            raise R10Error(f"AOT component integrity failure: {component['component']}")
    if strict:
        coverage = manifest["coverage"]
        report_path = root / _safe_relative(coverage["report_path"])
        report_size, report_digest = sha256_file(report_path)
        if report_size <= 0 or report_digest != coverage["report_sha256"].removeprefix("sha256:").lower():
            raise R10Error("release AOT coverage report integrity failure")
        try:
            report = json.loads(report_path.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError) as exc:
            raise R10Error("cannot read release AOT coverage report") from exc
        expected_report = {
            "schema": 1,
            "release_tag": manifest["release_tag"],
            "game_version": manifest["game_version"],
            "target": f"{manifest['os']}-{manifest['arch']}",
            "apk_sha256": manifest["apk_sha256"],
            "game_library_sha256": manifest["game_library_sha256"],
            "core_sha256": manifest["core_sha256"],
            "translator_version": manifest["translator_version"],
            "host_abi": manifest["host_abi"],
            "cpu_baseline": manifest["cpu_baseline"],
            "functions_total": coverage["functions_total"],
            "functions_aot": coverage["functions_aot"],
            "dynamic_code_strategy": coverage["dynamic_code_strategy"],
        }
        if not isinstance(report, Mapping) or any(report.get(key) != value for key, value in expected_report.items()):
            raise R10Error("release AOT coverage report does not match the manifest")
        if manifest["release_tag"] == RELEASE_TAG:
            validate_indirect(report.get("indirect"))
        reported_components = report.get("component_sha256")
        actual_components = {
            item["component"]: item["sha256"].removeprefix("sha256:").lower()
            for item in manifest["components"] if item["path"] != coverage["report_path"]
        }
        if not isinstance(reported_components, Mapping) or {
            name: str(digest).removeprefix("sha256:").lower() for name, digest in reported_components.items()
        } != actual_components:
            raise R10Error("release AOT coverage report component hashes do not match")
    return dict(manifest)


def build_release_manifest(
    releases: Iterable[Mapping[str, Any]],
    *,
    signing: Mapping[str, Any] | None = None,
) -> dict[str, Any]:
    result = {"schema": R10_SCHEMA, "generated_at": int(time.time()), "releases": [dict(item) for item in releases]}
    if signing:
        result["signature"] = dict(signing)
    return result


def validate_release_manifest(manifest: Mapping[str, Any], *, platform: str | None = None) -> None:
    if manifest.get("schema") != R10_SCHEMA or not isinstance(manifest.get("releases"), list):
        raise R10Error("invalid static release manifest")
    seen_tags: set[str] = set()
    for release in manifest["releases"]:
        if not isinstance(release, Mapping):
            raise R10Error("release entry must be an object")
        tag = release.get("tag")
        if not isinstance(tag, str):
            raise R10Error("release entry is missing tag")
        version = parse_release_version(tag)
        if version[:3] != (26, 11, 1):
            raise R10Error(f"release {tag} does not target game version 26.11.1")
        if tag in seen_tags:
            raise R10Error(f"duplicate release entry: {tag}")
        seen_tags.add(tag)
        if release.get("game_version") != R10_GAME_VERSION:
            raise R10Error(f"release {tag} has an unsupported game version")
        artifacts = release.get("artifacts")
        if not isinstance(artifacts, list) or not artifacts:
            raise R10Error(f"release {tag} has no artifacts")
        seen_platforms: set[str] = set()
        for artifact in artifacts:
            if not isinstance(artifact, Mapping):
                raise R10Error("release artifact must be an object")
            if artifact.get("platform") not in SUPPORTED_TARGETS:
                raise R10Error(f"unsupported release platform in {tag}")
            target = artifact["platform"]
            if target in seen_platforms:
                raise R10Error(f"duplicate release platform in {tag}: {target}")
            seen_platforms.add(target)
            if platform and artifact["platform"] != platform:
                continue
            value = artifact.get("url")
            if not isinstance(value, str):
                raise R10Error(f"invalid release URL in {tag}")
            try:
                parsed = urlsplit(value)
                port = parsed.port
            except ValueError as exc:
                raise R10Error(f"invalid release URL in {tag}") from exc
            if (parsed.scheme != "https" or parsed.username or parsed.password or port not in (None, 443) or
                    parsed.query or parsed.fragment or
                    parsed.hostname not in {"github.com", "down.pvz2shuttle.cn"}):
                raise R10Error(f"untrusted release URL in {tag}")
            extension = ".pkg" if target.startswith("macOS-") else ".exe"
            filename = f"PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-{target}{extension}"
            names = {filename}
            if target.startswith("Windows-"):
                names.add(filename.replace("-Setup-", "-Offline-Setup-", 1))
            if Path(parsed.path).name not in names:
                raise R10Error(f"invalid release asset filename for {target} in {tag}")
            if parsed.hostname == "github.com" and parsed.path != (
                    f"/MosesMuxiXie/pvz2-shuttle-native/releases/download/{tag}/{Path(parsed.path).name}"):
                raise R10Error(f"release URL does not match tag for {target} in {tag}")
            if type(artifact.get("size")) is not int or not 0 < artifact["size"] < 2**31:
                raise R10Error(f"invalid release size in {tag}")
            digest = artifact.get("sha256")
            if (not isinstance(digest, str) or
                    not HEX64.fullmatch(digest.removeprefix("sha256:")) or digest != digest.lower()):
                raise R10Error(f"invalid release {tag} artifact sha256")
            if not digest.startswith("sha256:"):
                raise R10Error(f"release {tag} artifact sha256 must use sha256:<hex>")


def validate_release_signature(
    manifest: Mapping[str, Any],
    *,
    signature_verifier: Callable[[bytes, Mapping[str, Any]], bool] | None = None,
) -> None:
    """Validate the optional signed envelope used by release clients.

    The actual public-key operation deliberately stays behind an injected
    verifier.  Builders may use an offline signing tool while clients can
    bind this callback to a platform crypto implementation.  A release gate
    in strict mode must provide the callback instead of treating metadata as
    a signature.
    """
    signature = manifest.get("signature")
    if not isinstance(signature, Mapping):
        raise R10Error("release manifest must contain a signature")
    if signature.get("algorithm") != "ed25519":
        raise R10Error("release manifest signature algorithm must be ed25519")
    key_id = signature.get("key_id")
    value = signature.get("value")
    if not isinstance(key_id, str) or not key_id.strip() or not isinstance(value, str):
        raise R10Error("release manifest signature metadata is invalid")
    try:
        decoded = base64.b64decode(value, validate=True)
    except Exception as exc:
        raise R10Error("release manifest signature is not valid base64") from exc
    if len(decoded) != 64:
        raise R10Error("release manifest signature must contain 64 bytes")
    if signature_verifier is None or not signature_verifier(canonical_json(signing_payload(manifest)), signature):
        raise R10Error("release manifest signature could not be verified")


def verify_signature_with_command(command: str | Path | Iterable[str], payload: bytes,
                                  signature: Mapping[str, Any]) -> bool:
    """Call an external offline verifier without exposing secret material.

    The verifier receives the canonical payload on stdin and a compact JSON
    signature object on the command line.  It must exit with status zero.
    """
    if isinstance(command, (str, Path)):
        parts = shlex.split(str(command), posix=os.name != "nt")
    else:
        parts = [str(part) for part in command]
    if not parts:
        return False
    completed = subprocess.run(
        [*parts, json.dumps(dict(signature), ensure_ascii=False, separators=(",", ":"))],
        input=payload,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.PIPE,
        check=False,
    )
    return completed.returncode == 0


def download_resumable(
    url: str,
    partial: Path,
    *,
    expected_size: int,
    expected_sha256: str,
    timeout: float = 30.0,
    opener: Callable[..., Any] | None = None,
) -> Path:
    """Download an artifact with HTTP Range resume and final hash checking.

    A partial file is retained on network or integrity failure.  The caller
    can retry later and the existing prefix will be requested with a Range
    header when the server supports it.  The returned path is still a staged
    partial and must be passed to :func:`atomic_install_component`.
    """
    if expected_size <= 0:
        raise R10Error("expected download size must be positive")
    expected_sha256 = _digest(expected_sha256, "expected_sha256")
    if not url.startswith(("https://", "file://")):
        raise R10Error("downloads must use HTTPS or file:// test URLs")
    partial.parent.mkdir(parents=True, exist_ok=True)
    existing = partial.stat().st_size if partial.exists() else 0
    if existing > expected_size:
        partial.unlink()
        existing = 0
    request_headers = {"User-Agent": "PvZ2SHUTTLE-r10", "Accept-Encoding": "identity"}
    if existing:
        request_headers["Range"] = f"bytes={existing}-"
    request = Request(url, headers=request_headers)
    open_url = opener or urlopen
    try:
        response = open_url(request, timeout=timeout)
        status = getattr(response, "status", None)
        if status is None:
            status = response.getcode()
        resumed = bool(existing and status == 206)
        if existing and not resumed:
            existing = 0
        mode = "ab" if resumed else "wb"
        with partial.open(mode) as output:
            while True:
                chunk = response.read(1024 * 1024)
                if not chunk:
                    break
                output.write(chunk)
        actual_size, actual_digest = sha256_file(partial)
        if actual_size != expected_size or actual_digest != expected_sha256:
            raise R10Error(
                f"downloaded artifact failed integrity validation: size={actual_size}, sha256={actual_digest}"
            )
        return partial
    except (HTTPError, URLError, TimeoutError, OSError) as exc:
        raise R10Error(f"download failed and partial data was retained: {exc}") from exc


def available_space(path: Path) -> int:
    return shutil.disk_usage(path if path.exists() else path.parent).free


def require_space(path: Path, required_bytes: int) -> None:
    free = available_space(path)
    if free < required_bytes:
        raise R10Error(f"DISK-001: {path} has {free} bytes free, {required_bytes} required")


def atomic_install_component(source: Path, destination: Path, *, expected_size: int, expected_sha256: str,
                             minimum_free_bytes: int = 0) -> None:
    expected_sha256 = _digest(expected_sha256, "expected_sha256")
    size, digest = sha256_file(source)
    if size != expected_size or digest != expected_sha256:
        raise R10Error(f"downloaded component failed integrity validation: {source}")
    destination.parent.mkdir(parents=True, exist_ok=True)
    if minimum_free_bytes:
        require_space(destination.parent, minimum_free_bytes)
    fd, temporary_name = tempfile.mkstemp(prefix=f".{destination.name}.", suffix=".part", dir=destination.parent)
    os.close(fd)
    temporary = Path(temporary_name)
    backup = destination.with_name(destination.name + ".previous")
    try:
        if not destination.exists() and backup.exists():
            os.replace(backup, destination)
        with source.open("rb") as src, temporary.open("wb") as dst:
            while chunk := src.read(1024 * 1024):
                dst.write(chunk)
            dst.flush()
            os.fsync(dst.fileno())
        size, digest = sha256_file(temporary)
        if size != expected_size or digest != expected_sha256:
            raise R10Error("staged component failed integrity validation")
        # The staged file is on the destination volume, so replacement is atomic.
        # Keeping the old name in place until this call avoids a crash window with no install.
        os.replace(temporary, destination)
    finally:
        if temporary.exists():
            temporary.unlink()


def redact_sensitive(text: str) -> str:
    text = re.sub(r"(?i)(authorization)\s*[:=]\s*(?:(?:bearer|basic)\s+)?[^\s,;]+", r"\1=<redacted>", text)
    text = re.sub(r"(?i)(proxy[-_ ]?(?:user|password|token)|cookie)\s*[:=]\s*[^\s,;]+", r"\1=<redacted>", text)
    text = re.sub(r"(?i)([A-Z]:[\\/]Users[\\/]|/Users/|/home/)[^\\/\r\n\"<>]+", r"\1<user>", text)
    text = re.sub(r"(?i)\b(?:https?|socks5?)://[^\s\"<>]+", "<url>", text)
    text = re.sub(r"(?i)\b[0-9a-f]{8}-(?:[0-9a-f]{4}-){3}[0-9a-f]{12}\b", "<id>", text)
    text = re.sub(r'(?im)^.*(?:ConfigWriteString\(|setUserID:|player[_-]?id[:=]|user[_-]?id[:=]).*$', '<private>', text)
    return text


def build_diagnostic_bundle(output: Path, *, logs: Iterable[Path], metadata: Mapping[str, Any]) -> Path:
    output.parent.mkdir(parents=True, exist_ok=True)
    def sanitize(value):
        if isinstance(value, str):
            return redact_sensitive(value)
        if isinstance(value, dict):
            return {key: "<redacted>" if re.search(r"(?i)password|cookie|token|authorization", key)
                    else sanitize(item) for key, item in value.items()}
        if isinstance(value, (tuple, list)):
            return [sanitize(item) for item in value]
        return value
    safe_metadata = sanitize(dict(metadata))
    with tempfile.TemporaryDirectory(dir=output.parent, prefix="diagnostics-") as directory:
        root = Path(directory)
        (root / "metadata.json").write_bytes(canonical_json(safe_metadata))
        for index, log in enumerate(logs):
            if log.is_symlink() or not log.is_file() or log.suffix.lower() not in (".log", ".stderr", ".stdout"):
                continue
            (root / f"log-{index + 1}.txt").write_text(redact_sensitive(log.read_text(encoding="utf-8", errors="replace")), encoding="utf-8")
        temporary = output.with_suffix(output.suffix + ".tmp")
        with zipfile.ZipFile(temporary, "w", compression=zipfile.ZIP_DEFLATED) as archive:
            for path in root.rglob("*"):
                if path.is_file():
                    archive.write(path, path.relative_to(root).as_posix())
        os.replace(temporary, output)
    return output


@dataclass
class StartupStage:
    name: str
    started_at: float
    ended_at: float | None = None
    status: str = "running"
    error: str | None = None


class StartupStageLogger:
    """Write bounded JSON-lines stage events with an optional fallback path."""

    def __init__(self, path: Path, fallback: Path | None = None):
        self.path = path
        self.fallback = fallback or path.with_name(path.stem + ".fallback" + path.suffix)
        self._stream = None
        self._stages: list[StartupStage] = []

    def __enter__(self) -> "StartupStageLogger":
        self.path.parent.mkdir(parents=True, exist_ok=True)
        try:
            self._stream = self.path.open("a", encoding="utf-8", buffering=1)
        except OSError:
            self._stream = self.fallback.open("a", encoding="utf-8", buffering=1)
        return self

    def __exit__(self, exc_type, exc, traceback) -> None:
        if self._stream:
            self._stream.flush()
            self._stream.close()

    def _write(self, value: Mapping[str, Any]) -> None:
        if not self._stream:
            return
        line = canonical_json(value).decode("utf-8")
        try:
            self._stream.write(line)
        except OSError:
            try:
                with self.fallback.open("a", encoding="utf-8") as stream:
                    stream.write(line)
            except OSError:
                pass

    def begin(self, name: str) -> StartupStage:
        stage = StartupStage(name, time.monotonic())
        self._stages.append(stage)
        self._write({"event": "stage", "stage": name, "status": "begin", "time": time.time()})
        return stage

    def end(self, stage: StartupStage, *, error: str | None = None) -> None:
        stage.ended_at = time.monotonic()
        stage.status = "failed" if error else "ok"
        stage.error = redact_sensitive(error) if error else None
        self._write({"event": "stage", "stage": stage.name, "status": stage.status,
                     "elapsed_ms": round((stage.ended_at - stage.started_at) * 1000, 3),
                     **({"error": stage.error} if stage.error else {})})

    @property
    def stages(self) -> tuple[StartupStage, ...]:
        return tuple(self._stages)


__all__ = [
    "R10Error", "R10_GAME_VERSION", "RELEASE_TAG", "SUPPORTED_TARGETS",
    "atomic_install_component", "artifact_record", "available_space", "build_aot_manifest",
    "build_diagnostic_bundle", "build_release_manifest", "canonical_json", "compare_release_versions",
    "download_resumable", "manifest_digest", "parse_release_version", "redact_sensitive", "require_space",
    "signing_payload", "StartupStageLogger", "validate_aot_manifest", "validate_release_manifest",
    "validate_release_signature", "verify_aot_directory", "verify_signature_with_command",
]
