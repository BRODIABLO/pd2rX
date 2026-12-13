"""Verify committed reference fixtures or regenerate them from explicit upstream inputs."""
from __future__ import annotations

import argparse
import hashlib
import importlib
import json
import re
import shutil
import sys
import tempfile
import zipfile
from pathlib import Path, PurePosixPath

import reference_data as ref
import reference_projection_audit

PD2_RELEASE = "S14P2M2"
PD2_ASSET = "Season14Patch2Maint2.zip"
PD2_SHA256 = "1d0ab3d38476a6cff094bcf2d05d001dd309670aacb27615f7f5121b861ae2a5"
D2R_BUILD = "93847"
CHECKS = ("dclone_ring_hd", "hd_unit_copies", "invader_dress", "invaders_hd", "panels",
          "pd2_25d_automap", "sequence_states_hd")


def extract_pd2(root: Path, archive_path: Path, temporary: Path):
    import pd2_table  # noqa: F401  (load the pinned toolkit)
    from shared.classic_import.mpq import Archive

    with archive_path.open("rb") as stream:
        if hashlib.file_digest(stream, "sha256").hexdigest() != PD2_SHA256:
            raise ValueError(f"{archive_path} does not match {PD2_RELEASE}")
    expected = json.loads((root / "pd2-baseline.json").read_bytes())["archives"]
    mpq = temporary / "pd2data.mpq"
    with zipfile.ZipFile(archive_path) as release:
        for name, wanted in expected.items():
            with release.open(name) as stream:
                if hashlib.file_digest(stream, "sha256").hexdigest() != wanted:
                    raise ValueError(f"{PD2_RELEASE} {name} does not match pd2-baseline.json")
        with release.open("pd2data.mpq") as stream, mpq.open("wb") as out:
            shutil.copyfileobj(stream, out)
    reader = Archive(mpq)
    files = {}
    for name in reader.names():
        path = name.replace("\\", "/").lower()
        if re.fullmatch(r"data/global/excel/[a-z0-9_]+\.txt", path):
            if path in files:
                if not reader.has(name):
                    continue
                raise ValueError(f"duplicate PD2 Excel path: {path}")
            files[path] = name
    excel = temporary / "data/global/excel"
    excel.mkdir(parents=True)
    for path, name in sorted(files.items()):
        (excel / PurePosixPath(path).name).write_bytes(reader.read(name))
    return excel.parents[1], sorted(p.stem for p in excel.iterdir())


def d2r_source(game: Path, scratch: Path):
    import pd2_table  # noqa: F401
    from modkit import base

    if not game.is_dir():
        raise ValueError(f"D2R install does not exist: {game}")
    # A fresh extract avoids using (or filling) the maintainers' local cache.
    base.CACHE = scratch
    stock = base.Base(game)
    if stock.build != D2R_BUILD:
        raise ValueError(f"expected D2R {D2R_BUILD}, found {stock.build}")
    return stock


def check_references(stock, art_store):
    """The checked behaviors supply the local projection of their upstream inputs."""
    sys.path.insert(0, str(ref.ROOT / "tools/tests"))
    before = set(path for path in stock.root.rglob("*") if path.is_file())
    data = {name: importlib.import_module(f"test_{name}").reference(stock) for name in CHECKS}
    paths = sorted(path for path in stock.root.rglob("*") if path.is_file() and path not in before)
    paths.extend(stock.root / path for path in ("data/global/excel/lvltypes.txt", "data/global/excel/skills.txt",
                                               "data/global/excel/missiles.txt"))
    data["source_sha256"] = {p.relative_to(stock.root).as_posix(): ref.digest(p.read_bytes()) for p in sorted(paths)}
    art = importlib.import_module("test_pd2_25d_art").art_reference(art_store)
    return data, art


def parity_evidence(root: Path, stock: Path, pd2: Path):
    """Compare full reports from the two independent input paths."""
    import pd2_diff
    from pd2_diff_reference import reference_gate

    for scope in pd2_diff.SCOPES:
        live = pd2_diff.gate(root, stock, scope, pd2)
        clean = reference_gate(root, scope)
        summarize = lambda report: [(r.table, r.source, [k for k, _, _ in r.open], r.covered)  # noqa: E731
                                    for r in report.results]
        if summarize(live) != summarize(clean) or live.entries != clean.entries:
            raise ValueError(f"upstream parity reports differ in {scope}")
        print(f"{scope}: live and fixture agree on {len(clean.results)} tables, "
              f"{len(clean.open())} open, {sum(r.covered for r in clean.results)} listed differences")


def stock_evidence(root, data):
    from pd2_validate import V, validate

    candidate = root / "files/data"
    config = json.loads((root / "mod.json").read_bytes())
    live = V.validate(candidate, data / "global/dataguide/data/files",
                      base_data_dir=data, allow_extended_saves=config.get("extendedSaves", False),
                      plugin_values=config.get("pluginValues"))
    clean = validate(candidate, root)
    if live.summary != clean.summary or set(live.raw) != set(clean.raw):
        only_live = sorted(set(live.raw) - set(clean.raw))
        only_clean = sorted(set(clean.raw) - set(live.raw))
        raise ValueError(f"live and fixture stock validation differ: {live.summary}, {clean.summary}\n"
                         f"live only: {only_live[:6]}\nfixture only: {only_clean[:6]}")
    print(f"stock: live and fixture agree on {len(clean.tables)} tables, {len(clean.errors)} errors, "
          f"{len(clean.plugin)} plugin needs, {len(clean.warnings)} warnings")


def audit_projections(parity, stock, pd2, data):
    headers = {}
    for directory in (pd2 / "global/excel", data / "global/excel"):
        for path in directory.rglob("*.txt"):
            with path.open("r", encoding="latin-1") as stream:
                header = tuple(stream.readline().rstrip("\r\n").split("\t"))
            headers.setdefault(path.stem, set()).add(header)
    private_source_hashes = {path: ref.digest((data / path).read_bytes()) for path in ref.WANDERING_SOURCE_PATHS}
    count = reference_projection_audit.check(parity, stock, headers, private_source_hashes)
    print(f"combined projections: zero complete table matches against {count} upstream table hashes")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    sub = ap.add_subparsers(dest="action", required=True)
    sub.add_parser("verify", help="check the tracked fixture checksums without upstream inputs")
    for command in ("generate", "reproduce"):
        cmd = sub.add_parser(command)
        cmd.add_argument("--pd2-mirror", type=Path, required=True)
        cmd.add_argument("--d2r-game", type=Path, required=True)
        cmd.add_argument("--art-store", type=Path, required=True)
    args = ap.parse_args(argv)
    root = ref.ROOT
    directory = root / ref.DIRECTORY
    if args.action == "verify":
        manifest = ref.manifest(root)
        for name in manifest["fixtures"]:
            ref.load(name, root)
            print(f"{name}: {manifest['fixtures'][name]['bytes']:,} bytes, checksum verified")
        count = reference_projection_audit.check(ref.load("parity", root), ref.load("stock", root))
        print(f"combined projections: zero complete table matches against {count} upstream table hashes")
        return 0

    from pd2_diff_reference import compile_reference
    from pd2_validate import compile_stock
    with tempfile.TemporaryDirectory() as tmp:
        scratch = Path(tmp)
        pd2, inventory = extract_pd2(root, args.pd2_mirror, scratch)
        stock = d2r_source(args.d2r_game, scratch / "d2r")
        stock.fetch(["data/global/excel/", "data/global/dataguide/data/files/", "data/local/lng/strings/"])
        data = stock.root / "data"
        parity = compile_reference(root, pd2, data)
        if len(inventory) != ref.PD2_TABLE_COUNT or inventory != sorted(parity["tables"]):
            raise ValueError(f"expected the {ref.PD2_TABLE_COUNT}-table S14 baseline, extracted {len(inventory)} tables")
        staging = scratch / "reference"
        staging.mkdir()
        checks, art = check_references(stock, args.art_store)
        stock_reference = compile_stock(data, root)
        audit_projections(parity, stock_reference, pd2, data)
        generated = {"parity": ref.write(staging, "parity", parity),
                     "stock": ref.write(staging, "stock", stock_reference),
                     "checks": ref.write(staging, "checks", checks), "art": ref.write(staging, "art", art)}
        manifest = {"format": ref.FORMAT, "pd2_release": PD2_RELEASE, "pd2_archive": PD2_ASSET,
                    "pd2_sha256": PD2_SHA256, "pd2_tables": inventory, "d2r_build": D2R_BUILD,
                    "fixtures": generated}
        (staging / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", "utf-8", newline="\n")
        if args.action == "generate":
            directory.mkdir(parents=True, exist_ok=True)
            for path in staging.iterdir():
                shutil.copyfile(path, directory / path.name)
        else:
            expected = ref.manifest(root)
            if manifest.keys() != expected.keys() or any(manifest[k] != expected[k] for k in manifest if k != "fixtures"):
                raise ValueError("generated upstream source inventory differs from the committed manifest")
            if generated.keys() != expected["fixtures"].keys():
                raise ValueError("generated fixture inventory differs from the committed manifest")
            for name, info in generated.items():
                ref.load(name, root)
                if info["content_sha256"] != expected["fixtures"][name]["content_sha256"]:
                    raise ValueError(f"regenerated {name} content differs from the committed fixture")
        parity_evidence(root, data, pd2)
        stock_evidence(root, data)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
