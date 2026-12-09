"""Inventory the shared 2.5D cache (PD2R_25D_CACHE) and, only with --delete, remove what nothing uses (#2506).

    py -3 tools/prune_25d_cache.py --game D2R_DIR [--cache DIR] [--checkout DIR ...] [--slots DIR] [--delete | --auto]

--toolkit with the pinned toolkit worktree also needs MODKIT_CASCLIB (the main toolkit's
build/CascLib/Release/CascLib.dll): the pinned one has no built CascLib, so no checkout's keys can be computed (#3032).
--auto (the end of tools/install.ps1): under FREE_TRIGGER free it starts a --delete run in the background and returns;
its output goes to CACHE/prune.log.

A dry run by default: it prints what is live, what is orphaned and the bytes a delete would free (a file hard-linked
from outside the orphans frees nothing). Live, so never deleted:
- CACHE/installed/<key> trees a directory junction points at (every Slot*/mods under --slots, --game's mods, each slot
  of the testing config (MODKIT_TESTING_CONFIG, with --toolkit) and every checkout's files/data are scanned without
  entering a junction; a junction leading outside the cache is scanned at its target), the newest KEEP_INSTALLED trees
  no junction points at, and the tree link_maps would link next (the newest manifest);
- on every D2R build among --game, MODKIT_GAME and the slots (their keys differ, #3032): the installed key and every
  map step entry (stage 1x, upscale, art, stage 4x, light) of each checkout's own tools/pd2_25d_install.py on its own
  files/data, with and without PD2R_25D_FINE_KEYS (default: every git worktree);
- the entries the art tools read whatever their key (#3015): per map the export pd2_art_gen.export_of() picks (the newest
  by .done, so it may belong to no checkout's key) and the upscale entries holding that export's atlases;
- anything changed in the last --min-age hours, and a <key>.<pid>.tmp whose process runs. A separate clone (not a git
  worktree of this repository) and its keys are protected only by --min-age, unless named with --checkout.
- every upscale step entry (out/upscale.json, no out/art.json), whatever its key (#3090): GPU upscales are off, so an
  upscale entry is never made again.
Never touched: the Real-ESRGAN tile cache (esrgan/objects, esrgan/tiles), the tool downloads and devices.json.
--delete waits while any 2.5D build runs or the process list cannot be read (checked again every CHECK_EVERY removals;
after the build it takes a new inventory; --wait minutes at most). A checkout whose keys could not be computed, or match
no entry (key drift), is skipped when it is stale (its HEAD lacks origin/next's last pd2_25d_*.py commit); one that is
not stale, or no checkout with usable keys, stops --delete. Each orphan is renamed to
<name>.del first (whole or not at all for a reader) and removed without entering a junction. The file name has no
pd2_25d_ prefix on purpose: the installed tree's key hashes every pd2_25d_*.py.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
CHECK_EVERY = 50   # --delete looks for a starting build again after this many removals
KEEP_INSTALLED = 2   # unlinked installed trees kept (#3032), ~11 GB each
FREE_TRIGGER = 150 * 2**30   # --auto prunes only under this
POLL = 60   # seconds between looks for the end of a build
sys.path.insert(0, str(TOOLS))
import hashlib  # noqa: E402
import pd2_25d_install as I  # noqa: E402
import pd2_art_gen as G  # noqa: E402

# Run in each checkout's own tools/ (its key code may differ from this one): -> {"installed": key, "maps": [keys]}.
# Read only: it never probes the GPU (the stored devices.json keys the steps) and never writes a .sha file.
KEYS = r'''
import json, os, sys, tempfile
from pathlib import Path
checkout, game, toolkit, cache = map(Path, sys.argv[1:5])
sys.path.insert(0, str(checkout / "tools"))
import pd2_25d_install as I
data = checkout / "files" / "data"
todo = I.maps(data)
out = {"installed": [], "maps": []}
for fine in ([False, True] if hasattr(I, "FINE_KEYS") else [False]):
    I.FINE_KEYS = fine
    out["installed"].append(I.cache_key({".build.info": I.sha_bytes((game / ".build.info").read_bytes())}, data,
                                        I.MXL_REV, json.dumps(I.U.PINS, sort_keys=True), todo))
if todo:
    store = cache / "maps"
    with tempfile.TemporaryDirectory(prefix="prune_25d_") as tmp:
        d2r = I.d2r_extract(game, toolkit, Path(tmp), I.d2r_files(todo))
    mxl = Path(os.environ["PD2R_MXL"]) if os.environ.get("PD2R_MXL") else cache / f"pd2r25d-{I.MXL_REV[:12]}"
    env = {"mxl_code": {f.relative_to(mxl).as_posix(): I.sha_bytes(f.read_bytes()) for f in sorted((mxl / "tools").rglob("*.py"))},
           "runtime": I.U.runtime(), "devices": json.loads((cache / "devices.json").read_text("utf-8"))["devices"]}
    def kept(key, sub=""):
        f = store / key / (f".sha-{sub}" if sub else ".sha")
        return f.read_text("utf-8").strip() if f.exists() else I.tree_sha(store / key / "out" / sub)
    for fine in ([False, True] if hasattr(I, "FINE_KEYS") else [False]):
        I.FINE_KEYS = fine
        for m in todo:
            k1 = I.map_key(m, data, d2r, env)
            out["maps"].append(k1)
            if not (store / k1 / ".done").exists():
                continue
            ku = I.step_key(step="upscale", export=kept(k1, "export"), code=I.code_of("pd2_25d_upscale.py"), mxl=I.MXL_REV,
                            esrgan=I.U.PINS, env=env)
            out["maps"].append(ku)
            if not (store / ku / ".done").exists():
                continue
            atlas = kept(ku)
            ka = I.art_key(m["name"], store / k1 / "out" / "export", kept(k1, "export"), atlas, env) if hasattr(I, "art_key") else None
            if ka:   # #2920: the stage 4x of a map with stored art reads the art step's output
                out["maps"].append(ka)
                if not (store / ka / ".done").exists():
                    continue
                atlas = kept(ka)
            k4 = I.step_key(step="stage 4x", stage1=k1, out1=kept(k1, "1x"), atlas=atlas)
            out["maps"].append(k4)
            if (store / k4 / ".done").exists():
                out["maps"].append(I.light_key(m, data, d2r, kept(k4), env))
print(json.dumps(out))
'''


def checkouts(repo: Path) -> list:
    """Every worktree of REPO's git repository that has the 2.5D install."""
    r = subprocess.run(["git", "-C", str(repo), "worktree", "list", "--porcelain"], capture_output=True, text=True, check=True)
    trees = [Path(ln[len("worktree "):]) for ln in r.stdout.splitlines() if ln.startswith("worktree ")]
    return [t for t in trees if (t / "tools/pd2_25d_install.py").is_file()]


def stale(trees: list, repo: Path) -> list:
    """Those of TREES whose HEAD lacks the last origin/next commit that changed a pd2_25d_*.py. When git cannot say,
    a tree is not stale."""
    def git(*args):
        return subprocess.run(["git", *args], capture_output=True, text=True)
    last = git("-C", str(repo), "log", "-1", "--format=%H", "origin/next", "--", "tools/pd2_25d_*.py").stdout.strip()
    return [t for t in trees if last and git("-C", str(t), "merge-base", "--is-ancestor", last, "HEAD").returncode == 1]


def live_keys(trees: list, game: Path, toolkit: Path | None, cache: Path) -> tuple:
    """-> (live keys, {checkout: error}) from KEYS run in each checkout. A checkout whose maps' keys match no entry of
    CACHE/maps counts as failed: its key code differs from the one the entries were made with."""
    keys, failed = set(), {}
    for t in trees:
        r = subprocess.run([sys.executable, "-c", KEYS, str(t), str(game), str(toolkit or ""), str(cache)],
                           capture_output=True, text=True)
        try:
            got = json.loads(r.stdout.strip().splitlines()[-1])
            keys.update(got["installed"], got["maps"])
            if got["maps"] and not any((cache / "maps" / k / ".done").exists() for k in got["maps"]):
                failed[str(t)] = "its map keys match no cache entry (key drift)"
        except (ValueError, IndexError, KeyError, TypeError):
            if not (t / "tools/pd2_25d_install.py").is_file():
                continue   # removed while this ran (a lane's worktree): it references nothing now
            failed[str(t)] = (r.stderr.strip().splitlines() or ["no output"])[-1]
    return keys, failed


LEDGER_DAYS = 7   # an art run's ledger rows keep their exports this long (#3017)


def ledger_exports(store: Path, now: float, days: float = LEDGER_DAYS) -> set:
    """maps/ entry names the art ledger's rows of the last DAYS days name in `exports` (pd2_art_gen call rows)."""
    out = set()
    try:
        lines = (store / "ledger.jsonl").read_text("utf-8").splitlines()
    except OSError:
        return out
    for ln in lines:
        try:
            row = json.loads(ln)
            if now - float(row["t"]) <= days * 86400:
                out.update(str(x) for x in row.get("exports", ()))
        except (ValueError, KeyError, TypeError, AttributeError):
            continue
    return out


def art_keep(cache: Path, now: float = None, store: Path = None) -> set:
    """Names of the maps/ entries pd2_art_gen reads: for each map the export export_of() picks, the exports the art ledger
    named in the last 7 days (a newer install may have superseded them under a running art run), and the finished upscale
    entries (not an art step's copy) whose atlases were made from those exports' pictures (Pixels.up)."""
    import pd2_25d_art
    store = store or pd2_25d_art.store_root()
    maps, keep, atlases = cache / "maps", set(), set()
    names = {p.name[:-len("_floor_atlas.json")] for p in maps.glob("*/out/export/*_floor_atlas.json")}
    for m in names:
        try:
            keep.add(G.export_of(cache, m).parents[1].name)
        except SystemExit:   # no finished export of m
            continue
    keep |= {n for n in ledger_exports(store, time.time() if now is None else now) if (maps / n / ".done").exists()}
    for n in keep:
        atlases.update(hashlib.sha256(f.read_bytes()).hexdigest() for f in (maps / n / "out/export").glob("*_atlas.png"))
    for uj in maps.glob("*/out/upscale.json"):
        if (uj.parents[1] / ".done").exists() and not (uj.parent / "art.json").exists():
            try:
                made = {a.get("in_png") for a in json.loads(uj.read_text("utf-8")).get("atlases", {}).values()}
            except (OSError, ValueError, AttributeError):
                continue
            if made & atlases:
                keep.add(uj.parents[1].name)
    return keep


def junction_targets(roots: list, cache: Path) -> set:
    """Resolved targets inside CACHE of every junction or symlink below ROOTS. No link is entered; one leading outside
    the cache is scanned at its target (a slot's mods may be a junction to another drive)."""
    cache = os.path.normcase(os.path.realpath(cache))
    found, seen, todo = set(), set(), [str(r) for r in roots if os.path.isdir(r)]
    while todo:
        d = todo.pop()
        key = os.path.normcase(os.path.realpath(d))
        if key in seen:
            continue
        seen.add(key)
        try:
            entries = list(os.scandir(d))
        except OSError:
            continue
        for e in entries:
            if e.is_junction() or e.is_symlink():
                target = os.path.normcase(os.path.realpath(e.path))
                if target == cache or target.startswith(cache + os.sep):
                    found.add(target)
                elif os.path.isdir(target):
                    todo.append(target)
            elif e.is_dir(follow_symlinks=False):
                todo.append(e.path)
    return found


def running_builds() -> list:
    """Command lines of running processes that run a pd2_25d tool (an install, a step, a lane's build). It sees only the
    processes whose command line it may read (another user's elevated process can hide one). Fails closed: a query
    that fails or lists no command line at all -> a one-item list that says so."""
    r = subprocess.run(["powershell", "-NoProfile", "-Command",
                        "Get-CimInstance Win32_Process | Where-Object CommandLine | ForEach-Object { $_.Name + ' ' + $_.CommandLine }"],
                       capture_output=True, text=True)
    lines = [c for c in r.stdout.splitlines() if c.strip()]
    if r.returncode or not lines:
        return [f"the process list could not be read (exit {r.returncode})"]
    # only Python runs a build: a shell, editor or search naming a tool is none; nor is its test or another prune
    return [c for c in lines if c.lower().startswith("py") and re.search(r"(?<!test_)pd2_25d_", c) and "prune_25d" not in c]


def wait_for_builds(deadline: float) -> bool:
    """True once no 2.5D build runs; False at DEADLINE."""
    while time.time() < deadline:
        time.sleep(POLL)
        if not running_builds():
            return True
    return False


def config_slots(toolkit: Path | None) -> list:
    """Each slot folder of the toolkit's testing config (MODKIT_TESTING_CONFIG), when both are there; else []."""
    if not toolkit or not os.environ.get("MODKIT_TESTING_CONFIG"):
        return []
    sys.path.insert(0, str(toolkit / "testing"))
    try:
        import testing_config
        cfg = testing_config.load()
        out = []
        for n in range(1, cfg.slot_count + 1):
            try:
                out.append(Path(cfg.slot_dir(n)))
            except Exception:   # a slot the config leaves unset
                pass
        return out
    except Exception:   # no readable config: the newest installed trees still stay
        return []


def games_of(game: Path, slots: list) -> list:
    """GAME, then one folder of each other D2R build among MODKIT_GAME and the slots: the keys differ per build, and an
    entry any of them reads stays (#3032)."""
    found = {}
    env = os.environ.get("MODKIT_GAME")
    for g in [game, *([Path(env)] if env else []), *(m.parent for m in slots)]:
        info = g / ".build.info"
        if g == game or info.is_file():
            found.setdefault(info.read_bytes() if info.is_file() else b"", g)
    return list(found.values())


def all_live_keys(trees: list, games: list, toolkit: Path | None, cache: Path) -> tuple:
    """live_keys() over GAMES: the union of the keys; a checkout failed only if it has no usable keys on any of them."""
    keys, failed = set(), None
    for g in games:
        got, bad = live_keys(trees, g, toolkit, cache)
        keys |= got
        failed = bad if failed is None else {t: e for t, e in failed.items() if t in bad}
    return keys, failed


def candidates(cache: Path) -> list:
    """(kind, path) of everything this may remove: map step entries, installed trees, their .tmp/.del leftovers and
    the upscale's temporary folders."""
    out = []
    for kind in ("maps", "installed"):
        if (cache / kind).is_dir():
            out += [(kind, p) for p in (cache / kind).iterdir() if p.is_dir() and not p.is_junction()]
    if (cache / "esrgan/tmp").is_dir():
        out += [("esrgan tmp", p) for p in (cache / "esrgan/tmp").iterdir()]
    return out


def under(p: Path, linked: set) -> bool:
    """Whether a junction target of LINKED is P or inside it."""
    real = os.path.normcase(os.path.realpath(p))
    return any(t == real or t.startswith(real + os.sep) for t in linked)


def newest_installed(cache: Path, linked: set = frozenset()) -> set:
    """The names of the newest KEEP_INSTALLED trees of CACHE/installed no junction of LINKED points into (by mtime: a
    use touches its tree), and of the one with the newest manifest (link_maps links that one next)."""
    root = cache / "installed"
    trees = [o for o in root.iterdir() if o.is_dir() and "." not in o.name] if root.is_dir() else []
    free = sorted((o for o in trees if not under(o, linked)), key=lambda o: o.stat().st_mtime)
    done = [o for o in trees if (o / I.MANIFEST).is_file()]
    nxt = [max(done, key=lambda o: (o / I.MANIFEST).stat().st_mtime)] if done else []
    return {o.name for o in free[max(0, len(free) - KEEP_INSTALLED):] + nxt}


def is_live(kind: str, p: Path, keys: set, linked: set, now: float, min_age: float, newest: set = frozenset()) -> str:
    """Why P stays ('' when it is orphaned)."""
    if under(p, linked):
        return "junction"
    name = p.name
    if name.endswith(".tmp") and name.count(".") >= 2 and name.split(".")[1].isdigit() and I.pid_running(int(name.split(".")[1])):
        return "building"
    if kind == "installed" and name in newest:
        return "newest"
    if kind != "esrgan tmp" and name in keys:
        return "key"
    if kind == "maps" and (p / "out/upscale.json").is_file() and not (p / "out/art.json").is_file():
        return "upscale"   # #3090: never made again (GPU upscales are off), so never removed
    if now - newest_mtime(p) < min_age * 3600:
        return "recent"
    return ""


def newest_mtime(p: Path) -> float:
    """P's own mtime and its top-level children's (a build touches the entry folder and its .done/out)."""
    try:
        return max([p.stat().st_mtime] + [c.stat().st_mtime for c in p.iterdir()]) if p.is_dir() else p.stat().st_mtime
    except OSError:
        return time.time()


def files(p: Path):
    """Every file below P, never entering a junction."""
    if p.is_file():
        yield p
        return
    for root, dirs, names in os.walk(p):
        dirs[:] = [d for d in dirs if not os.path.isjunction(os.path.join(root, d)) and not os.path.islink(os.path.join(root, d))]
        for n in names:
            yield Path(root) / n


def freed_bytes(paths: list) -> tuple:
    """(bytes all of PATHS hold, bytes deleting all of them frees): a file whose hard links are not all inside PATHS
    frees nothing."""
    inodes = {}
    for p in paths:
        for f in files(p):
            try:
                st = os.stat(f, follow_symlinks=False)
            except OSError:
                continue
            got = inodes.setdefault((st.st_dev, st.st_ino), [st.st_size, st.st_nlink, 0])
            got[2] += 1
    return sum(v[0] for v in inodes.values()), sum(v[0] for v in inodes.values() if v[2] >= v[1])


def remove(p: Path):
    """P renamed to <name>.del (a reader sees it whole or not at all), then removed without entering a junction."""
    if not p.is_dir() or p.is_junction():
        os.unlink(p)   # a file (esrgan/tmp holds some) or a link: never what it points at
        return
    gone = p if p.suffix == ".del" else p.rename(p.with_name(p.name + ".del"))
    shutil.rmtree(gone, onexc=I.writable)


def start_auto(cache: Path, argv: list) -> int:
    """--auto: under FREE_TRIGGER free, one background --delete run with the same arguments (the caller never waits)."""
    if not cache.is_dir() or shutil.disk_usage(cache).free >= FREE_TRIGGER:
        return 0
    pid = cache / "prune.pid"
    try:
        if I.pid_running(int(pid.read_text("utf-8"))):
            return 0
    except (OSError, ValueError):
        pass
    with open(cache / "prune.log", "w", encoding="utf-8") as log:
        child = subprocess.Popen([sys.executable, str(Path(__file__).resolve()), *(x for x in argv if x != "--auto"), "--delete"],
                                 stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT, cwd=cache,
                                 creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    pid.write_text(str(child.pid), encoding="utf-8")
    print(f"2.5D cache: under {FREE_TRIGGER >> 30} GiB free, pruning in the background -> {cache / 'prune.log'}")
    return 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game", required=True, help="a D2R folder (its .build.info and CASC are read, never written)")
    ap.add_argument("--cache", default=I.default_cache())
    ap.add_argument("--toolkit", help="the toolkit checkout with modkit (default: modkit importable); "
                                      "the pinned one also needs MODKIT_CASCLIB")
    ap.add_argument("--checkout", action="append", help="a checkout whose keys stay (repeat; default: every git worktree)")
    config = os.environ.get("MODKIT_TESTING_CONFIG")
    ap.add_argument("--slots", default=os.environ.get("PD2R_SLOTS_DIR") or (str(Path(config).parent) if config else None),
                    help="the folder of the game slots (default: PD2R_SLOTS_DIR, else MODKIT_TESTING_CONFIG's folder); "
                         "each Slot*/mods is scanned for junctions")
    ap.add_argument("--min-age", type=float, default=24, help="hours: anything changed since stays")
    ap.add_argument("--delete", action="store_true", help="remove the orphans (default: report only)")
    ap.add_argument("--auto", action="store_true", help="--delete in the background, only when the disk is low")
    ap.add_argument("--wait", type=float, default=60, help="minutes --delete waits for running 2.5D builds")
    argv = sys.argv[1:] if argv is None else list(argv)
    a = ap.parse_args(argv)
    if a.auto:
        return start_auto(Path(a.cache), argv)
    if not a.slots:
        ap.error("--slots (or PD2R_SLOTS_DIR, MODKIT_TESTING_CONFIG) is required: the trees the slots' junctions point at must stay")
    cache, game = Path(a.cache), Path(a.game)
    toolkit = Path(a.toolkit) if a.toolkit else None
    slots = list(Path(a.slots).glob("Slot*/mods"))
    if not slots:
        ap.error(f"--slots {a.slots} holds no Slot*/mods: a wrong folder would leave every slot's tree unprotected")
    deadline = time.time() + a.wait * 60
    while True:
        code = prune(a, cache, game, toolkit, slots)
        if code is not None:
            return code
        if not wait_for_builds(deadline):
            print(f"not deleting: a 2.5D build still runs after {a.wait:g} minutes")
            return 1


def prune(a, cache: Path, game: Path, toolkit: Path | None, slots: list) -> int | None:
    """One inventory and, with --delete, its removals. None: a build runs, take a new inventory after it."""
    trees = [Path(c) for c in a.checkout] if a.checkout else checkouts(TOOLS.parent)
    games = games_of(game, slots)
    keys, failed = all_live_keys(trees, games, toolkit, cache)
    art = art_keep(cache)
    keys |= art
    roots = [*slots, *(g / "mods" for g in games), *(d / "mods" for d in config_slots(toolkit)), *(t / "files/data" for t in trees)]
    linked = junction_targets(roots, cache)
    newest = newest_installed(cache, linked)
    skipped = stale([Path(t) for t in failed], TOOLS.parent)
    skipped = {str(t): failed.pop(str(t)) for t in skipped}
    now, kept, orphans = time.time(), {}, []
    for kind, p in candidates(cache):
        why = is_live(kind, p, keys, linked, now, a.min_age, newest)
        if why:
            kept[f"{kind} {why}"] = kept.get(f"{kind} {why}", 0) + 1
        else:
            orphans.append((kind, p))
    total, freed = freed_bytes([p for _k, p in orphans])
    by_kind = {}
    for kind, _p in orphans:
        by_kind[kind] = by_kind.get(kind, 0) + 1
    print(json.dumps({"checkouts": len(trees), "checkouts_failed": failed,
                      "checkouts_skipped_stale": skipped, "live_keys": len(keys), "art_keep": len(art),
                      "junction_targets": sorted(linked), "kept": kept, "orphans": by_kind,
                      "orphan_bytes": total, "reclaimable_bytes": freed,
                      "reclaimable_gib": round(freed / 2**30, 2)}, indent=1))
    if not a.delete:
        return 0
    if failed or len(skipped) == len(trees):
        print(f"not deleting: {len(failed) or len(skipped)} checkouts have no usable keys")
        return 1
    busy = running_builds()
    if busy:
        print(f"waiting: {busy[0]}")
        return None
    linked, done = junction_targets(roots, cache), 0
    newest = newest_installed(cache, linked)
    for i, (kind, p) in enumerate(orphans):
        if i and i % CHECK_EVERY == 0 and running_builds():
            print(f"paused after {done} deletions: a 2.5D build started")
            return None
        if kind == "installed":   # link_maps is no "build": look at the junctions again right before each tree
            linked = junction_targets(roots, cache)
        if is_live(kind, p, keys, linked, time.time(), a.min_age, newest):
            continue   # used since the inventory
        try:
            remove(p)
            done += 1
        except OSError as e:
            print(f"kept {p}: {e}")   # a file still open: the next run takes the rest
    print(f"deleted {done} orphans")
    return 0


if __name__ == "__main__":
    sys.exit(main())
