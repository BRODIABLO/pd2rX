"""Build and check the plugins, on a pull request only those it changes, and split over machines.

Usage:
    python pd2rx/tools/affected_build.py --base origin/main               # the pull request's changes: merge base of BASE and HEAD, to HEAD
    python pd2rx/tools/affected_build.py --part 1/2                       # no base (a push to main, a manual run): every plugin, first half
    python pd2rx/tools/affected_build.py --base origin/main --list        # configure and say what would be built, build nothing

CMake says which files each plugin DLL, library and native check is compiled from (its file API); the #include lines say
which files those read. A target is affected when a changed file is one of them, or when a target it depends on is. Every
target counts as affected when a changed file is no source of any target, such as a table, a CMake file, a script or a
deleted file. The affected ones are built and their checks run, with the two checks of the whole build
(tools/check_plugin_repro.py and tools/entry_uses.py) on their DLLs.

--part K/N takes one share of them: each target is in exactly one part, and a library two parts need is built in both.
A ctest check that no part would run fails every part.

Writes `built=true` to $GITHUB_OUTPUT when that was enough. `built=false` asks for plugin/build.ps1 -Tests: CMake's
answer cannot be read. Exit codes: 0 = built, or that build is needed; 1 = a target does not build, or its check failed.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
from pathlib import Path
from xml.sax.saxutils import quoteattr

import plugin_needed

REPO = Path(__file__).resolve().parents[2]
CORE = {"plugin_core_rules": "core-rules", "plugin_core_events": "core-events", "plugin_core_ui": "core-ui"}
KINDS = ("SHARED_LIBRARY", "STATIC_LIBRARY", "EXECUTABLE", "OBJECT_LIBRARY", "MODULE_LIBRARY")
INCLUDE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*(?:"([^"\n]+)"|<([^>\n]+)>|(\S.*))', re.MULTILINE)
QUOTED = re.compile(r'"([^"\n]*)"')


WHOLE = {"plugin_repro_check", "entry_uses_check"}  # ctest's checks of all DLLs at once, which check() runs on a part's


class Everything(Exception):
    """Every target is affected; the message says why."""


class Unreadable(Exception):
    """CMake's answer is not usable, so nothing can be chosen; the message says why."""


class Target:
    def __init__(self, name: str, kind: str, project: Path, sources: list[Path], folders: list[Path], needs: list[str],
                 output: Path | None = None):
        self.name, self.kind, self.project, self.output = name, kind, project, output
        self.sources, self.folders, self.needs = sources, folders, needs


def real(path: Path | str) -> Path:
    return Path(os.path.normcase(os.path.abspath(path)))


def targets(build: Path, source: Path) -> dict[str, Target]:
    """Every compiled target of the configured `build`, by CMake's id. Raises Unreadable when CMake left no answer."""
    reply = build / ".cmake/api/v1/reply"
    index = sorted(reply.glob("index-*.json"))
    if not index:
        raise Unreadable("CMake wrote no file API reply")
    model = json.loads(index[-1].read_text(encoding="utf-8"))["reply"]["codemodel-v2"]["jsonFile"]
    configurations = json.loads((reply / model).read_text(encoding="utf-8"))["configurations"]
    release = next(c for c in configurations if c["name"] == "Release")
    found = {}
    for entry in release["targets"]:
        about = json.loads((reply / entry["jsonFile"]).read_text(encoding="utf-8"))
        output = next((build / a["path"] for a in about.get("artifacts", []) if a["path"].endswith((".dll", ".exe"))), None)
        found[entry["id"]] = Target(
            about["name"], about["type"], build / about["paths"]["build"] / f"{about['name']}.vcxproj",
            [source / s["path"] for s in about.get("sources", [])],  # an absolute path stays one
            list(dict.fromkeys(Path(i["path"]) for g in about.get("compileGroups", []) for i in g.get("includes", []))),
            [d["id"] for d in about.get("dependencies", [])], output)
    return found


class Sources:
    """The files a target reads. What lies outside the plugin folder, its build folder included, is not followed: no pull
    request changes a file of the toolkit or an SDK without a change to the pin, and that builds everything."""

    def __init__(self, folder: Path):
        self.folder = real(folder)
        self.texts: dict[Path, str] = {}
        self.files = set()
        for where, folders, names in os.walk(self.folder):
            if Path(where) == self.folder and "build" in folders:
                folders.remove("build")
            self.files |= {Path(where, os.path.normcase(name)) for name in names}

    def text(self, path: Path) -> str:
        if path not in self.texts:
            self.texts[path] = path.read_text(encoding="utf-8", errors="replace")
        return self.texts[path]

    def included(self, path: Path, folders: list[Path]) -> set[Path]:
        found = set()
        for quoted, angled, other in INCLUDE.findall(self.text(path)):
            name = quoted or angled
            if not name:
                raise Everything(f"{path.name} includes a macro: {other.strip()}")
            # every folder that holds it, not only the first: one too many costs time
            here = {real(folder / name) for folder in (path.parent, *folders)} & self.files
            if not here:  # the compiler also looks beside the files that include this one
                tail = os.path.normcase("/" + re.sub(r"^(?:\.\.?/)+", "", name.replace("\\", "/")))
                here = {f for f in self.files if str(f).endswith(tail)}
            found |= here
        if path.suffix == ".rc":  # a file the DLL holds
            found |= {real(path.parent / name) for name in QUOTED.findall(self.text(path))} & self.files
        return found

    def read_by(self, target: Target) -> set[Path]:
        seen, todo = set(), [real(source) for source in target.sources]
        folders = [real(folder) for folder in target.folders]
        while todo:
            path = todo.pop()
            if path in seen or path not in self.files:
                continue
            seen.add(path)
            todo += self.included(path, folders)
        return seen


def affected(all_targets: dict[str, Target], sources: Sources, changed: list[Path]) -> list[Target]:
    """The targets the changed files reach. Raises Everything for a file no target is compiled from."""
    changed = [real(path) for path in changed]
    compiled = {key: target for key, target in all_targets.items() if target.kind in KINDS}
    reads = {key: sources.read_by(target) for key, target in compiled.items()}
    for path in changed:
        if not any(path in files for files in reads.values()):
            raise Everything(f"no plugin or check is compiled from {path.relative_to(sources.folder).as_posix()}")
    names = {path.name for path in changed}
    hit = set()
    for key, files in reads.items():
        if files & set(changed):
            hit.add(key)
        # a check can also open a source file when it runs
        elif any(os.path.normcase(text.replace("\\", "/")).replace("\\", "/").rsplit("/", 1)[-1] in names
                 for path in files for text in QUOTED.findall(sources.text(path))):
            hit.add(key)
    while more := {key for key, target in all_targets.items() if key not in hit and hit & set(target.needs)}:
        hit |= more
    return sorted((compiled[key] for key in hit if key in compiled), key=lambda target: target.name)


def closure(all_targets: dict[str, Target], key: str) -> set[str]:
    """The target and all it depends on."""
    seen, todo = set(), [key]
    while todo:
        if (key := todo.pop()) not in seen and key in all_targets:
            seen.add(key)
            todo += all_targets[key].needs
    return {key for key in seen if all_targets[key].kind in KINDS}


def share(all_targets: dict[str, Target], chosen: list[Target], part: int, parts: int) -> list[Target]:
    """The chosen targets of one part. The largest go first, each to the part that is done soonest with it."""
    def cost(keys):  # files to compile, and one link for each target
        return sum(1 + sum(source.suffix in (".c", ".cpp") for source in all_targets[key].sources) for key in keys)

    keys = {id(target): key for key, target in all_targets.items()}
    needs = {id(target): closure(all_targets, keys[id(target)]) for target in chosen}
    built, mine = [set() for _ in range(parts)], [[] for _ in range(parts)]
    for target in sorted(chosen, key=lambda target: (-cost(needs[id(target)]), target.name)):
        best = min(range(parts), key=lambda n: (cost(built[n] | needs[id(target)]), n))
        built[best] |= needs[id(target)]
        mine[best].append(target)
    return sorted(mine[part - 1], key=lambda target: target.name)


def configure(repo: Path, build: Path, toolkit: Path) -> None:
    """What plugin/build.ps1 -Tests configures, with a question for the file API."""
    query = build / ".cmake/api/v1/query"
    query.mkdir(parents=True, exist_ok=True)
    (query / "codemodel-v2").touch()
    subprocess.run(["cmake", "-S", str(repo / "plugin"), "-B", str(build), "-A", "x64", "-DMODKIT_PLUGIN_NAME=loot-filter",
                    "-DMODKIT_MOD_NAME=", "-DMODKIT_SOUND_ROWS=0", f"-DMODKIT_TOOLKIT_DIR={toolkit}",
                    "-DMODKIT_BUILD_TESTS=ON"], check=True)


def msbuild(build: Path) -> Path:
    """The MSBuild of the Visual Studio CMake chose."""
    found = re.search(r"^CMAKE_GENERATOR_INSTANCE:\w+=(.+)$", (build / "CMakeCache.txt").read_text(encoding="utf-8"), re.MULTILINE)
    exe = Path(found[1].strip(), "MSBuild/Current/Bin/amd64/MSBuild.exe") if found else None
    if exe is None or not exe.is_file():
        raise Unreadable("no MSBuild in the Visual Studio CMake's cache names")
    return exe


def compile_targets(build: Path, chosen: list[Target]) -> bool:
    """One MSBuild run over the chosen projects, side by side; each project brings the ones it depends on."""
    items = "".join(f"<Project Include={quoteattr(str(target.project))} />" for target in chosen)
    traversal = build / "pd2rx-affected.proj"
    traversal.write_text(f'<Project DefaultTargets="Build"><ItemGroup>{items}</ItemGroup><Target Name="Build">'
                         '<MSBuild Projects="@(Project)" Properties="Configuration=Release;Platform=x64" '
                         'BuildInParallel="true" /></Target></Project>', encoding="utf-8")
    jobs = os.environ.get("CMAKE_BUILD_PARALLEL_LEVEL", "2")
    return subprocess.run([str(msbuild(build)), str(traversal), f"/m:{jobs}", "/nologo", "/v:minimal"]).returncode == 0


def check(repo: Path, build: Path, toolkit: Path, known: dict[str, Target], chosen: list[Target]) -> bool:
    """Run the chosen native checks and the two checks of built DLLs."""
    listed = json.loads(subprocess.run(["ctest", "--test-dir", str(build), "-C", "Release", "--show-only=json-v1"],
                                       capture_output=True, check=True).stdout)
    tests = {test["name"] for test in listed["tests"]}
    programs = {target.name for target in known.values() if target.kind == "EXECUTABLE"}
    names = [target.name for target in chosen if target.kind == "EXECUTABLE"]
    passed = True
    if wrong := (tests - programs - WHOLE) | (set(names) - tests):
        print(f"FAIL: a check and its program need the same name: {', '.join(sorted(wrong))}")
        passed = False
    if names:
        passed &= subprocess.run(["ctest", "--test-dir", str(build), "-C", "Release", "--output-on-failure",
                                  "--no-tests=error", "-R", f"^({'|'.join(map(re.escape, names))})$"]).returncode == 0
    dlls = [target for target in chosen if target.kind == "SHARED_LIBRARY"]
    if dlls:
        passed &= subprocess.run([sys.executable, str(repo / "tools/check_plugin_repro.py"), "--root", str(repo), "--root",
                                  str(toolkit), *(str(target.output) for target in dlls)]).returncode == 0
    if cores := tuple(CORE[target.name] for target in dlls if target.name in CORE):
        code = ("import sys; sys.path.insert(0, sys.argv.pop(1)); import entry_uses; "
                "entry_uses.PLUGINS = tuple(sys.argv.pop(1).split(',')); sys.exit(entry_uses.main())")
        passed &= subprocess.run([sys.executable, "-c", code, str(repo / "tools"), ",".join(cores), "--check", "--build",
                                  str(build), "--api", str(toolkit / "shared/plugin-common/src/d2r.h")]).returncode == 0
    return passed


def changes(repo: Path, base: str | None, sources: Sources) -> list[Path]:
    """The plugin sources the pull request changes. Raises Everything when it changes anything else the build reads."""
    if not base:
        raise Everything("not a pull request")
    try:
        changed = [path for path in plugin_needed.changed(repo, base) if plugin_needed.reads(path)]
    except (OSError, subprocess.CalledProcessError) as error:
        raise Everything(f"the changed files cannot be read ({error})") from error
    if not changed:
        raise Everything("no changed file was found")
    if outside := next((path for path in changed if not path.startswith("plugin/")), None):
        raise Everything(f"{outside} is no plugin source")
    if gone := next((path for path in changed if real(repo / path) not in sources.files), None):
        raise Everything(f"{gone} was deleted or moved")
    return [repo / path for path in changed]


def build_part(repo: Path, base: str | None, part: int = 1, parts: int = 1, only_list: bool = False) -> bool:
    """True when this part's targets build and pass, False when one does not. Raises Unreadable."""
    if not os.environ.get("D2R_TOOLKIT"):
        raise Unreadable("D2R_TOOLKIT is not set")
    toolkit, build, sources = Path(os.environ["D2R_TOOLKIT"]), repo / "plugin/build", Sources(repo / "plugin")
    configure(repo, build, toolkit)
    known = targets(build, repo / "plugin")
    everything = [target for target in known.values() if target.kind in KINDS]
    try:
        chosen = affected(known, sources, changes(repo, base, sources))
        print(f"{len(chosen)} of {len(everything)} plugins, libraries and checks are affected")
    except Everything as reason:
        chosen = everything
        print(f"all {len(everything)} plugins, libraries and checks are built: {reason}")
    mine = share(known, chosen, part, parts)
    print(f"part {part} of {parts}: {len(mine)}: {', '.join(target.name for target in mine)}", flush=True)
    return only_list or not mine or (compile_targets(build, mine) and check(repo, build, toolkit, known, mine))


def part_of(text: str) -> tuple[int, int]:
    part, parts = map(int, text.split("/"))
    if not 1 <= part <= parts:
        raise ValueError(text)
    return part, parts


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--base", help="ref the pull request targets, e.g. origin/main; without it everything is built")
    parser.add_argument("--part", type=part_of, default=(1, 1), metavar="K/N", help="build the Kth of N shares")
    parser.add_argument("--repo", type=Path, default=REPO)
    parser.add_argument("--list", action="store_true", help="say what would be built, build nothing")
    args = parser.parse_args(argv)
    built = passed = False
    try:
        built = passed = build_part(args.repo.resolve(), args.base, *args.part, args.list)
    except (Unreadable, OSError, subprocess.CalledProcessError, KeyError, StopIteration, ValueError) as error:
        passed = True
        print(f"plugin/build.ps1 is needed: {error if isinstance(error, Unreadable) else repr(error)}", flush=True)
    if os.environ.get("GITHUB_OUTPUT") and not args.list:
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as out:
            out.write(f"built={'true' if built else 'false'}\n")
    if not passed:
        print("FAIL: a plugin or check")
    return 0 if passed else 1


if __name__ == "__main__":
    sys.stdout.reconfigure(errors="backslashreplace")
    sys.exit(main())
