"""Build in a fresh work folder and compare all bytes except COFF and debug timestamps."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[1]
EXPECTED = "8c5131a3aa79b2e9e8e398c91280698e4a144ac82729f7d47d69e1ffa70493f5"


def digest(data):
    return hashlib.sha256(data).hexdigest()


def normalized(data):
    offset = struct.unpack_from("<I", data, 60)[0]
    if data[offset:offset+4] != b"PE\0\0":
        raise ValueError("Missing PE signature")
    def word(at):
        return struct.unpack_from("<H", data, at)[0]

    optional = offset + 24
    if word(optional) != 0x20B:
        raise ValueError("Expected PE32+")
    debug_rva = struct.unpack_from("<I", data, optional + 112 + 6 * 8)[0]
    sections = optional + word(offset + 20)
    for index in range(word(offset + 6)):
        section = sections + 40 * index
        address, size, raw = struct.unpack_from("<III", data, section + 12)
        if address <= debug_rva < address + size:
            debug = raw + debug_rva - address
            result = bytearray(data)
            for start in (offset + 8, debug + 4):
                result[start:start+4] = bytes(4)
            return bytes(result)
    raise ValueError("Missing debug directory")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path, help="New disposable directory outside the archive")
    args = parser.parse_args()
    work = args.work.resolve()
    if work.is_relative_to(ROOT):
        parser.error("Choose a separate build location")
    approved = (ROOT / "companions" / "cathedral-flight.dll").read_bytes()
    if digest(approved) != EXPECTED:
        raise SystemExit("Pinned DLL hash mismatch")
    source = ROOT / "companions" / "cathedral"
    shutil.copytree(source, work)
    build = work / "flightclock"
    shutil.copyfile(ROOT / "tests" / "cathedral_flight_test.cpp", build / "cathedral_flight_test.cpp")
    result = subprocess.run(["cmd.exe", "/d", "/c", "build.cmd", "test"], cwd=build,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    (work / "compile.log").write_bytes(result.stdout)
    if result.returncode:
        raise SystemExit(f"Build failed. Inspect {work / 'compile.log'}")
    rebuilt = (build / "cathedral-flight.dll").read_bytes()
    match = normalized(approved) == normalized(rebuilt)
    print(json.dumps({
        "approvedSha256": digest(approved),
        "rebuiltSha256": digest(rebuilt),
        "binaryIdentical": approved == rebuilt,
        "identicalExcludingPeTimestamps": match,
        "approvedNormalizedSha256": digest(normalized(approved)),
        "rebuiltNormalizedSha256": digest(normalized(rebuilt)),
        "sourceSha256": {f.relative_to(source).as_posix(): digest(f.read_bytes())
                         for f in sorted(source.rglob("*")) if f.is_file()},
    }, indent=2))
    return 0 if match else 1


if __name__ == "__main__":
    raise SystemExit(main())
