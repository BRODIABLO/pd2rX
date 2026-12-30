"""The 2.5D map art of a release, taken from PD2R's own release instead of built (BRODIABLO/Diablo#844).

    py -3 pd2rx/tools/release_art.py images [--cache DIR]     # before modkit build: the map images into files/data
    py -3 pd2rx/tools/release_art.py liquids [--cache DIR]    # after it: PD2R's moving water, lava and blood into out/data

Building the art needs PD2R's private repaint art and its upscale cache (tools/pd2_25d_install.py, tools/native_lava_maps.py).
Both results ship in PD2R's release archive, so release.yml takes them from there: TAG's archive, pinned by SHA256, is
downloaded and extracted once into CACHE (default <PD2R_CACHE>/release-art, else the runner's tool cache, else
.cache/release-art; a runner's checkout is cleaned on every run). `liquids` needs the toolkit on PYTHONPATH.

The art only fits the maps it was built for, so each run checks first and lays nothing on a mismatch:
- the maps' DS1 and DT1 files still have the digest TILES;
- every preset, biome and vis file of a painted map equals the archive's;
- the presets that differ are exactly those of the maps with moving liquids, and their painted versions here still have the
  digest PAINTED, taken from PD2R's TAG;
- hd/model_lod_desc.bin resolves every map model as the archive's does.
After a PD2R sync that changes a map, move TAG, SHA256, TILES and PAINTED to the PD2R release that ships it. For a map that
pd2rX itself changed, no PD2R release fits: if the change is visible, its art must be rebuilt; if not, move only the digest.

pd2rX's own model table stays: only the liquid models' entries are added to the built one. CACHE is only read after the
extraction; files go to the checkout as hard links where they can, and a file is replaced, never written through.
"""
from __future__ import annotations

import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import urllib.request

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

TAG = "v0.11.0-alpha"
ARCHIVE = "PD2Resurrected-0.11.0-alpha.7z"
SHA256 = "39c38201ea4846d8d602c924c93933b3430ca251acf801e7077b63b9f3b6f580"
# TAG's tiles, except necropolis_2.ds1: pd2rX removed four hidden exit tiles there, which draw nothing (BRODIABLO/Diablo#1502)
TILES = "7b7e1da93be60b0e1705e738fceb0d33618f98b0c2a0baf1132d3473b50c4633"
PAINTED = "a2674b345bb870f5523dee69a08745ab5ec97c4d83c5770bc5adbb3d35f125c3"
URL = f"https://github.com/Project-Resurrected/pd2-resurrected/releases/download/{TAG}/{ARCHIVE}"
INNER = "PD2Resurrected/PD2Resurrected.mpq/data"

IMAGES = ("hd/env/model/pd2r25d", "hd/env/texture/pd2r25d")
PRESETS = "hd/env/preset/pd2r25d"
LOD_DESC = "hd/model_lod_desc.bin"
TILE_FOLDERS = ("global/tiles/pd2r25d", "global/tiles/PD2assets")
SCENES = ((PRESETS, "*.json"), ("hd/env/biome", "pd2r25d_*"), ("hd/env/vis", "pd2r25d_*"))


class ArtError(Exception):
    """The art cannot be used; the message names the fix."""


def sha256(path: Path) -> str:
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def text_bytes(path: Path) -> bytes:
    """The bytes whatever line endings the checkout wrote."""
    return path.read_bytes().replace(b"\r\n", b"\n")


def default_cache() -> Path:
    shared = os.environ.get("PD2R_CACHE")
    if shared:
        return Path(shared) / "release-art"
    runner = os.environ.get("RUNNER_TOOL_CACHE")
    return Path(runner) / "pd2rx-release-art" if runner else ROOT / ".cache" / "release-art"


def download(url: str, out: Path) -> None:
    part = out.with_name(out.name + ".part")
    with urllib.request.urlopen(url, timeout=120) as r, part.open("wb") as f:
        shutil.copyfileobj(r, f, 1 << 20)
    os.replace(part, out)


def extract(archive: Path, out: Path) -> None:
    seven = shutil.which("7z") or str(Path(os.environ.get("ProgramFiles", "C:/Program Files")) / "7-Zip" / "7z.exe")
    inner = INNER.replace("/", os.sep)
    wanted = [os.path.join(inner, *p.split("/")) for p in (LOD_DESC, "hd/env/model/pd2r*", "hd/env/texture/pd2r*", PRESETS,
                                                           "hd/env/biome/pd2r25d_*", "hd/env/vis/pd2r25d_*")]
    done = subprocess.run([seven, "x", "-y", "-bso0", "-bsp0", f"-o{out}", str(archive), *wanted])
    if done.returncode:
        raise ArtError(f"7-Zip could not extract {archive} (exit {done.returncode})")


def art_tree(cache: Path, fetch=download, unpack=extract) -> Path:
    """The extracted art of TAG: its data folder, downloaded and extracted once."""
    tree = cache / f"{TAG}-{SHA256[:12]}"
    if (tree / "done").is_file():
        return tree / INNER
    cache.mkdir(parents=True, exist_ok=True)
    archive = cache / ARCHIVE
    if not archive.is_file() or sha256(archive) != SHA256:
        fetch(URL, archive)
        if (got := sha256(archive)) != SHA256:
            archive.unlink()
            raise ArtError(f"{URL} has SHA256 {got}, not the pinned {SHA256}")
    work = cache / f"{tree.name}.tmp"
    for leftover in (work, tree):   # an extraction that died halfway
        if leftover.exists():
            shutil.rmtree(leftover)
    unpack(archive, work)
    os.replace(work, tree)
    (tree / "done").write_text(SHA256 + "\n", "utf-8")
    archive.unlink()
    return tree / INNER


def liquid_maps() -> dict[str, tuple]:
    """{slug: its maps} of PD2R's moving liquids (tools/native_liquid_*.py)."""
    import native_lava_maps
    return {slug: module.MAPS for slug, module in native_lava_maps.modules().items()}


def painted_digest(data: Path, maps) -> str:
    """One digest over the painted presets of `maps`."""
    h = hashlib.sha256()
    for m in sorted(maps):
        h.update(f"{m} {hashlib.sha256(text_bytes(data / PRESETS / f'{m}.json')).hexdigest()}\n".encode())
    return h.hexdigest()


def tiles_digest(data: Path) -> str:
    """One digest over the maps' layouts and tiles (DS1 and DT1)."""
    h = hashlib.sha256()
    for f in sorted((f for folder in TILE_FOLDERS for f in (data / folder).rglob("*") if f.is_file()), key=lambda f: f.as_posix()):
        h.update(f"{f.relative_to(data).as_posix()} {sha256(f)}\n".encode())
    return h.hexdigest()


def model_paths(art: Path, folder: str) -> list[str]:
    """The game paths (data/hd/...) of the models below a folder of the art."""
    return sorted({"data/" + f.relative_to(art).as_posix().rsplit("_lod", 1)[0] + ".model"
                   for f in (art / folder).rglob("*_lod[0-9].model")})


def check(art: Path, data: Path, liquids: dict, painted: str, tiles: str) -> None:
    """Refuse art that was not built for DATA's maps (the module doc's rules)."""
    from model_lod_records import fnv1a
    from pd2_25d_stage import lod_entries
    if (got := tiles_digest(data)) != tiles:
        raise ArtError(f"the maps' DS1 or DT1 files have digest {got}, not {tiles}: {TAG}'s pictures may no longer fit them "
                       "(the module doc says which pin to move)")
    maps = {m for group in liquids.values() for m in group}
    changed = set()
    for folder, pattern in SCENES:
        ours = {f.name: f for f in (data / folder).glob(pattern)}
        theirs = {f.name: f for f in (art / folder).glob(pattern)}
        if ours.keys() != theirs.keys():
            raise ArtError(f"{folder}: only one side has {sorted(ours.keys() ^ theirs.keys())[:5]}; move the pin to the "
                           "PD2R release that ships these maps")
        for name, f in ours.items():
            if text_bytes(f) != text_bytes(theirs[name]):
                changed.add(f"{folder}/{name}")
    expected = {f"{PRESETS}/{m}.json" for m in maps}
    if changed != expected:
        raise ArtError(f"map files differ from {TAG}'s: {sorted(changed - expected)[:5]}; liquid maps still painted in it: "
                       f"{sorted(expected - changed)[:5]}; move the pin to the PD2R release that ships these maps")
    if (got := painted_digest(data, maps)) != painted:
        raise ArtError(f"the painted presets of the liquid maps have digest {got}, not {TAG}'s {painted}: "
                       "move the pin to the PD2R release that ships them")
    for slug in liquids:
        if not (art / f"hd/env/model/pd2r_{slug}").is_dir():
            raise ArtError(f"{TAG} has no pd2r_{slug} models")
    mine, theirs = (lod_entries((d / LOD_DESC).read_bytes()) for d in (data, art))
    models = model_paths(art, IMAGES[0])
    bad = [p for p in models if fnv1a(p) not in theirs or mine.get(fnv1a(p)) != theirs[fnv1a(p)]]
    if bad or not models:
        raise ArtError(f"{LOD_DESC} resolves {len(bad)} of {len(models)} map models otherwise than {TAG}'s {bad[:3]}: "
                       "the game would assert at startup (PD2R #3043)")


def link(src: Path, dst: Path) -> None:
    """dst becomes src: a hard link where the volume allows one, else a copy. The old dst is replaced, not written."""
    dst.parent.mkdir(parents=True, exist_ok=True)
    tmp = dst.with_name(f"{dst.name}.{os.getpid()}.tmp")
    try:
        try:
            os.link(src, tmp)
        except OSError:
            shutil.copyfile(src, tmp)
        os.replace(tmp, dst)
    finally:
        tmp.unlink(missing_ok=True)


def lay(art: Path, data: Path, folder: str) -> int:
    """DATA/folder holds exactly the art's files."""
    if (data / folder).exists():
        shutil.rmtree(data / folder)
    files = [f for f in (art / folder).rglob("*") if f.is_file()]
    for f in files:
        link(f, data / f.relative_to(art))
    return len(files)


def write_new(path: Path, body: bytes) -> None:
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_bytes(body)
    os.replace(tmp, path)


def lay_images(art: Path, data: Path) -> int:
    import model_lod_records
    count = sum(lay(art, data, folder) for folder in IMAGES)
    model_lod_records.write(data, linked=IMAGES[:1])
    return count


def lay_liquids(art: Path, built: Path, liquids: dict) -> int:
    """The liquid models, textures, presets and model entries into BUILT, the presets last."""
    from assetkit.formats import model_lod_desc
    import model_lod_records
    from pd2_25d_stage import lod_entries
    folders = [f"hd/env/{kind}/pd2r_{slug}" for slug in liquids for kind in ("model", "texture")]
    table = (art / LOD_DESC).read_bytes()
    added = {p: model_lod_desc.records(table, p) for folder in folders if "/model/" in folder for p in model_paths(art, folder)}
    if lost := [p for p, entry in added.items() if entry is None]:
        raise ArtError(f"{TAG}'s {LOD_DESC} has no entry for {lost[:3]}")
    before = (built / LOD_DESC).read_bytes()
    after = model_lod_desc.add_own(before, added)
    was, now, theirs = lod_entries(before), lod_entries(after), lod_entries(table)
    keys = {model_lod_records.fnv1a(p) for p in added}
    if any(now.get(k) != v for k, v in was.items() if k not in keys) or any(now.get(k) != theirs[k] for k in keys):
        raise ArtError(f"adding the liquid models changed another entry of {LOD_DESC}")
    count = sum(lay(art, built, folder) for folder in folders if (art / folder).is_dir())
    write_new(built / LOD_DESC, after)
    model_lod_records.write(built, linked=(IMAGES[0], *(f for f in folders if "/model/" in f)))
    for m in (m for group in liquids.values() for m in group):
        link(art / PRESETS / f"{m}.json", built / PRESETS / f"{m}.json")
        count += 1
    return count


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("step", choices=("images", "liquids"))
    ap.add_argument("--cache", type=Path)
    a = ap.parse_args(argv)
    data, built = ROOT / "files" / "data", ROOT / "out" / "data"
    try:
        art = art_tree((a.cache or default_cache()).resolve())
        liquids = liquid_maps()
        check(art, data, liquids, PAINTED, TILES)
        if a.step == "images":
            print(f"release art: {lay_images(art, data)} map images of {TAG}")
        else:
            print(f"release art: {lay_liquids(art, built, liquids)} moving liquid files of {TAG}")
    except ArtError as e:
        print(f"release_art: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
