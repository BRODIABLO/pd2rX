"""Read generated upstream reference metadata, checking its committed inventory."""
from __future__ import annotations

import functools
import gzip
import hashlib
import hmac
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DIRECTORY = Path("tools/reference")
FIXTURES = {"parity", "stock", "checks", "art"}
FORMAT = 3
PD2_TABLE_COUNT = 93
WANDERING_SOURCE_PATHS = ("global/excel/wanderingmon.txt", "global/excel/base/wanderingmon.txt")


def digest(value: bytes) -> str:
    return hashlib.sha256(value).hexdigest()


def json_bytes(value) -> bytes:
    return json.dumps(value, separators=(",", ":"), ensure_ascii=True).encode("ascii")


def json_digest(value) -> str:
    return digest(json.dumps(value, sort_keys=True, separators=(",", ":")).encode("ascii"))


def project_fingerprint(root: Path, purpose: str):
    """Bind lookup digests to project context outside the fixture payloads."""
    baseline = json.loads((root / "pd2-baseline.json").read_bytes())
    context = hashlib.sha256(json_bytes(baseline)).digest()
    return lambda value: hmac.digest(context, purpose.encode("ascii") + b"\0" + value, "sha256").hex()


def python_digest(path: Path) -> str:
    return digest(path.read_text("utf-8").encode("utf-8"))


@functools.cache
def manifest(root: Path = ROOT) -> dict:
    result = json.loads((root / DIRECTORY / "manifest.json").read_bytes())
    if result["format"] != FORMAT:
        raise ValueError("unrecognized upstream reference format")
    if set(result["fixtures"]) != FIXTURES:
        raise ValueError("upstream reference manifest is missing fixture identities")
    names = result["pd2_tables"]
    if len(names) != PD2_TABLE_COUNT or names != sorted(set(names)):
        raise ValueError("upstream reference manifest does not enumerate the pinned PD2 tables")
    return result


@functools.cache
def load(name: str, root: Path = ROOT):
    info = manifest(root)["fixtures"][name]
    path = root / DIRECTORY / f"{name}.json.gz"
    blob = path.read_bytes()
    if len(blob) != info["bytes"] or digest(blob) != info["sha256"]:
        raise ValueError(f"upstream reference checksum mismatch: {path}")
    raw = gzip.decompress(blob)
    if digest(raw) != info["content_sha256"]:
        raise ValueError(f"upstream reference content checksum mismatch: {path}")
    return json.loads(raw)


def write(directory: Path, name: str, payload) -> dict:
    raw = json_bytes(payload)
    blob = gzip.compress(raw, compresslevel=9, mtime=0)
    (directory / f"{name}.json.gz").write_bytes(blob)
    return {"bytes": len(blob), "sha256": digest(blob), "content_sha256": digest(raw)}
