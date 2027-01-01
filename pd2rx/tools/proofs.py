"""What a test module read in a passing run, so that a pull request can leave out a module nothing changed for.

run_tests.py runs each module in its own process and, with --proofs, keeps one proof for each pass: the repository files
the module opened, the folders it listed, the paths it looked for and the modules it imported, with their state. The same
test on the same inputs gives the same result, so a proof that still holds stands for the run (BRODIABLO/Diablo#2148).

A module that did what this cannot follow (a program that could read the repository, a file outside it, a write into it)
has a `doubt`, gets no proof and always runs. Two ways to spare a slow module that:
- start its programs in a temporary folder (`cwd=`), without the repository's path in their arguments or environment;
- when they do read the repository, name all they can read in the module: `CHILD_READS = ("pd2rx/hooks/pre-push", "tools/")`.
  A folder ends with a slash and covers all below it.
"""

from __future__ import annotations

import ctypes
import functools
import hashlib
import json
import os
import re
import subprocess
import sys
import sysconfig
import tempfile
import threading
from importlib import metadata
from pathlib import Path

# Read by every module or by the run itself: a change to one of them voids every proof.
SHARED = (".gitattributes", ".github/workflows/pd2rx-ci.yml", "toolkit.version", "pd2rx/tools/run_tests.py",
          "pd2rx/tools/proofs.py")
KEPT = 12  # proofs a module keeps: main, the open pull requests and their last pushes
PYC = re.compile(r"(?:^|/)__pycache__/([^/]+?)\.[^/]+\.pyc(?:\.\d+)?$")
IMPORTLIB = "importlib._bootstrap_external"
PRESENCE = ("exists", "lexists", "isfile", "isdir", "islink", "isjunction")


def _hash(lines: list[str]) -> str:
    return hashlib.sha256("\n".join(lines).encode("utf-8", "surrogateescape")).hexdigest()


class Tree:
    """The tracked files of a checkout without local changes, by lower-case path (Windows does not tell cases apart)."""

    def __init__(self, files: dict[str, str]):
        self.files = {path.lower(): blob for path, blob in files.items()}
        self.folders: dict[str, set[str]] = {"": set()}
        for path in files:
            at = ""
            for name in path.split("/"):
                self.folders.setdefault(at, set()).add(name)
                at = f"{at}/{name}".lower().lstrip("/")

    @classmethod
    def of(cls, root: Path) -> Tree | None:
        """None when the working files are not what Git holds, so that no proof can be made or trusted."""
        def git(*args):
            return subprocess.run(["git", "-C", str(root), *args], capture_output=True, check=True).stdout.decode("utf-8", "surrogateescape")
        if git("status", "--porcelain", "-z", "--untracked-files=no"):
            return None
        rows = (row.split("\t", 1) for row in git("ls-files", "-s", "-z").split("\0") if row)
        return cls({path: about.split()[1] for about, path in rows})

    def state(self, path: str) -> str:
        """A file's blob, `folder`, or `` for what is not tracked."""
        path = path.lower()
        return self.files.get(path) or ("folder" if path in self.folders else "")

    def kind(self, path: str) -> str:
        return "file" if path.lower() in self.files else self.state(path)

    def listing(self, path: str) -> str:
        return _hash(sorted(self.folders.get(path.lower(), ())))

    def below(self, path: str, blobs: bool = True) -> list[str]:
        """Every file of a folder (`` for all), or the one file, with its blob or only by name."""
        path = path.lower().strip("/")
        return sorted(f"{name} {blob}" if blobs else name for name, blob in self.files.items()
                      if not path or name == path or name.startswith(path + "/"))

    def importable(self, path: str, names: set[str]) -> list[str]:
        """What an import of one of `names` can find in the folder."""
        return sorted(n for n in self.folders.get(path.lower(), ()) if n.split(".", 1)[0] in names)


def shared(tree: Tree) -> str:
    """Python, its packages and the files of SHARED."""
    packages = sorted(f"{d.metadata['Name']}=={d.version}" for d in metadata.distributions())
    return hashlib.sha256(json.dumps([sys.version, packages, [tree.state(path) for path in SHARED]]).encode()).hexdigest()


class Recorder:
    """Watches this process from `start` on. Audit hooks see opens, listings, imports and processes; looking for a path
    (os.stat, exists, isfile) raises no audit event, so those functions are wrapped."""

    def __init__(self, root: Path):
        self.root = self._key(root)
        self.opened: set[str] = set()
        self.listed: set[str] = set()
        self.searched: set[str] = set()
        self.looked: set[str] = set()
        self.outside: set[str] = set()
        self.names = {part for name in sys.modules for part in name.split(".")}
        self.doubt = ""
        self.ran: list[str] = []  # the programs that could have read the repository
        self.named: set[str] = set()  # what `git ls-files` was asked for
        self.ignores = False
        self.own = threading.local()  # set while this thread is inside the recorder
        self.started = self.created = 0
        self.temp = {self._key(p) for t in (tempfile.gettempdir(),) for p in (t, os.path.realpath(t))}
        toolkit = os.environ.get("D2R_TOOLKIT")
        windows = os.environ.get("SystemRoot", r"C:\Windows")
        # Python and the pinned toolkit, which `shared` covers, and Windows itself (not all of its folder: Temp is there)
        self.known = {self._key(p) for p in (sys.prefix, sys.base_prefix, sysconfig.get_path("stdlib"), toolkit,
                                             *(os.path.join(windows, f) for f in ("System32", "SysWOW64", "WinSxS", "Fonts"))) if p}

    @staticmethod
    def _key(path) -> str:
        return os.path.abspath(os.fsdecode(path)).replace("\\", "/").rstrip("/")

    @staticmethod
    def _under(path: str, folders) -> bool:
        path = path.lower()
        return any(path == f.lower() or path.startswith(f.lower() + "/") for f in folders)

    def unsure(self, why: str) -> None:
        self.doubt = self.doubt or why

    def place(self, path) -> str | None:
        """The repository path of `path`; None for a path of no interest or outside (a doubt is the caller's)."""
        key = self._key(path)
        return key[len(self.root):].lstrip("/") if self._under(key, [self.root]) else None

    def note(self, into: set[str], path, what: str) -> None:
        if isinstance(path, int) or path is None:
            return
        at = self.place(path)
        if at is not None:
            into.add(at)
            return
        key = self._key(path)
        if os.path.basename(key).lower() in ("nul", "con") or key.startswith("//./") or self._under(key, self.temp | self.known):
            return
        self.unsure(f"{what} {key}")

    def look(self, path, presence: bool) -> None:
        """`presence`: only whether it is there matters. A plain os.stat also gives the size, so that counts as a read."""
        if isinstance(path, int):
            return
        at, key = self.place(path), self._key(path)
        if at is not None:
            (self.looked if presence else self.opened).add(at)
        elif not self._under(key, self.temp | self.known):
            self.outside.add(key)

    def process(self, args, cwd, env) -> None:
        """A program that starts outside the repository and is not told where it is cannot read it. Git also runs inside
        it, to list names or to ask what is ignored."""
        self.started += 1
        words, here = _words(args), self._key(cwd or os.getcwd())
        program = Path(words[0]).stem.lower()
        told = [*words, *(v for k, v in (env or {}).items() if os.environ.get(k) != v)]
        told = any(self.root.lower() in os.fsdecode(w).replace("\\", "/").lower() for w in told)
        if program == "git" and not any(k.upper().startswith("GIT_DIR") for k in (env or os.environ)):
            rest, at = words[1:], 0
            while at < len(rest) and rest[at].startswith("-"):
                if rest[at] == "-C" and at + 1 < len(rest):
                    here = self._key(os.path.join(here, rest[at + 1]))
                at += 2 if rest[at] in ("-C", "-c") else 1
            asked, flags = (rest[at], [w for w in rest[at + 1:] if w.startswith("-")]) if at < len(rest) else ("", [])
            if here.lower() == self.root.lower() and asked == "ls-files" and set(flags) <= {"-z", "--", "--error-unmatch"}:
                wanted = [w.strip("/") for w in rest[at + 1:] if not w.startswith("-")]
                if not any(c in w for w in wanted for c in "*?[:"):
                    self.named.update(wanted or [""])
                    return
            if here.lower() == self.root.lower() and asked == "check-ignore":
                self.ignores = True
                return
            if not told and (asked in ("init", "clone", "ls-remote") or rest == ["--exec-path"]):
                return
        elif program == "cmd" and [w.lower() for w in words[1:]] == ["/c", "ver"]:  # platform.win32_ver
            return
        elif not told and (program == "icacls" or (program == "cmd" and [w.lower() for w in words[1:3]] == ["/c", "mklink"])):
            return
        if told or self._under(here, [self.root]) or not self._under(here, self.temp | self.known):
            self.ran.append(" ".join(words)[:160])

    def event(self, event: str, args) -> None:
        if event == "open":
            path, mode, flags = args
            self.note(self.opened, path, "reads")
            writes = any(c in mode for c in "wax+") if isinstance(mode, str) else bool((flags or 0) & (os.O_WRONLY | os.O_RDWR))
            at = None if isinstance(path, int) or path is None else self.place(path)
            if writes and at is not None and "__pycache__" not in at:
                self.unsure(f"writes {at}")
        elif event in ("os.listdir", "os.scandir"):
            frame = sys._getframe(2)
            if IMPORTLIB in frame.f_code.co_filename:
                at = self.place(args[0] or ".")
                if at is not None:
                    self.searched.add(at)
            else:
                self.note(self.listed, "." if args[0] is None else args[0], "lists")
        elif event == "import":
            self.names.update(args[0].split("."))
        elif event == "subprocess.Popen":
            self.process(args[1], args[2], args[3])
        elif event == "_winapi.CreateProcess":
            self.created += 1
        elif event in ("_winapi.CopyFile2", "ctypes.dlopen", "sqlite3.connect"):
            if event != "ctypes.dlopen" or (args[0] and os.path.dirname(str(args[0]))):
                self.note(self.opened, args[0], "reads")
        elif event in ("os.symlink", "os.link", "_winapi.CreateJunction", "os.rename"):
            at = self.place(args[0])
            if at is not None and "__pycache__" not in at:  # Python renames each .pyc it writes into place
                self.unsure(f"{event} {args[0]}")
        elif event in ("os.system", "os.startfile", "os.exec", "os.spawn", "os.posix_spawn"):
            self.unsure(f"{event} {str(args[0])[:80]}")

    def start(self) -> None:
        def hook(event, args):
            if getattr(self.own, "busy", False) or event.startswith(("object.", "marshal.", "compile", "exec", "sys.")):
                return
            self.own.busy = True  # what this does itself is not the test's
            try:
                self.event(event, args)
            except Exception as error:  # an exception here would end the test's own call
                self.unsure(f"{event}: {type(error).__name__}: {error}")
            finally:
                self.own.busy = False

        def wrapped(real, presence):
            def call(path, *args, **kwargs):
                if not getattr(self.own, "busy", False):
                    self.own.busy = True
                    try:
                        self.look(path, presence or _asks_presence(sys._getframe(1)))
                    except (TypeError, ValueError):
                        pass  # not a path: the real function says so
                    finally:
                        self.own.busy = False
                return real(path, *args, **kwargs)
            return functools.update_wrapper(call, real)

        for name in ("stat", "lstat", "access", "readlink"):
            setattr(os, name, wrapped(getattr(os, name), False))
        for name in PRESENCE:
            setattr(os.path, name, wrapped(getattr(os.path, name), True))
        sys.addaudithook(hook)

    def seen(self) -> dict:
        """What the process used, as JSON. `make` turns it into a proof."""
        if self.created > self.started:
            self.unsure("starts a process this cannot see")
        return {"doubt": self.doubt, "ran": self.ran, "named": sorted(self.named), "ignores": self.ignores, "root": self.root, "opened": sorted(self.opened), "looked": sorted(self.looked),
                "listed": sorted(self.listed), "searched": sorted(self.searched), "names": sorted(self.names),
                "outside": sorted(self.outside)}


_lexists = os.path.lexists


def _words(args) -> list[str]:
    """Windows reports a process's command as the one line it gets, and splits it by rules of its own."""
    if isinstance(args, (list, tuple)):
        return [os.fsdecode(a) for a in args]
    if os.name != "nt" or not args:
        return [str(args)]
    split, count = ctypes.windll.shell32.CommandLineToArgvW, ctypes.c_int()
    split.argtypes, split.restype = [ctypes.c_wchar_p, ctypes.POINTER(ctypes.c_int)], ctypes.POINTER(ctypes.c_wchar_p)
    found = split(str(args), ctypes.byref(count))
    return [found[at] for at in range(count.value)]


def _asks_presence(frame) -> bool:
    """Path.exists, is_file and is_dir ask through Path.stat."""
    if "pathlib" in frame.f_code.co_filename and frame.f_code.co_name == "stat":
        frame = frame.f_back
    return "pathlib" in frame.f_code.co_filename and frame.f_code.co_name in ("exists", "is_file", "is_dir", "is_symlink")


def _source(path: str) -> str:
    compiled = PYC.search(path)
    return f"{path[:compiled.start()]}/{compiled[1]}.py".lstrip("/") if compiled else path


def _outside(path: str, root: str) -> str:
    """A path beside the checkout goes by its way from there: each runner has a folder of its own."""
    try:
        shared_part = os.path.commonpath([path, root])
    except ValueError:  # another drive
        return path
    return path if len(shared_part) <= 3 else os.path.relpath(path, root).replace("\\", "/")


def make(seen: dict, tree: Tree, common: str) -> tuple[dict, str]:
    """(the proof of a passing run, the doubt that forbids it)."""
    root, doubt = seen["root"], seen["doubt"]
    children = seen.get("children")  # the module's CHILD_READS
    if children is None:
        doubt = doubt or (f"runs {seen['ran'][0]}" if seen["ran"] else "")
    for path in children or ():
        if not (tree.below(path, blobs=False) if path.endswith("/") else tree.state(path)):
            doubt = doubt or f"CHILD_READS names {path}, which is not tracked"
    opened = {path for path in map(_source, seen["opened"]) if "__pycache__" not in path}
    opened |= {path for path in children or () if not path.endswith("/")}
    if seen["ignores"]:
        opened |= {path for path in tree.files if path.rpartition("/")[2] == ".gitignore"}
    looked = {path for path in map(_source, seen["looked"]) if "__pycache__" not in path}
    for path in sorted(opened | looked):
        if path == ".git" or path.startswith(".git/"):
            doubt = doubt or "reads .git"
        elif not tree.state(path) and _lexists(f"{root}/{path}"):
            doubt = doubt or f"uses {path}, which is not tracked"
    names = set(seen["names"])
    return {"shared": common, "opened": {path: tree.state(path) for path in opened},
            "looked": {path: tree.kind(path) for path in looked},
            "folders": {path: _hash(tree.below(path)) for path in children or () if path.endswith("/")},
            "named": {path: _hash(tree.below(path, blobs=False)) for path in seen["named"]},
            "listed": {path: tree.listing(path) for path in seen["listed"] if "__pycache__" not in path},
            "searched": {path: tree.importable(path, names) for path in seen["searched"]}, "names": sorted(names),
            "outside": {_outside(path, root): _lexists(path) for path in seen["outside"]}}, doubt


def changed(proof: dict, tree: Tree, common: str, root: Path) -> str:
    """The first input that is not as the proof has it, or `` when the proof holds."""
    if proof["shared"] != common:
        return "the run itself"
    names = set(proof["names"])
    for path, state in proof["opened"].items():
        if tree.state(path) != state:
            return path
    for path, kind in proof["looked"].items():
        if tree.kind(path) != kind or (not kind and _lexists(os.path.join(root, path))):
            return path
    for path, state in proof["folders"].items():
        if _hash(tree.below(path)) != state:
            return path
    for path, state in proof["named"].items():
        if _hash(tree.below(path, blobs=False)) != state:
            return f"{path}/"
    for path, state in proof["listed"].items():
        if tree.listing(path) != state:
            return f"{path}/"
    for path, found in proof["searched"].items():
        if tree.importable(path, names) != found:
            return f"{path}/"
    return next((path for path, there in proof["outside"].items() if _lexists(os.path.join(root, path)) != there), "")


class Store:
    """The proofs of one test folder: <store>/<folder>/<module>/<hash>.json, shared by the PC's runners."""

    def __init__(self, at: Path, folder: str):
        self.at = Path(at) / folder.replace("/", "-")

    def holds(self, module: str, tree: Tree, common: str, root: Path) -> str:
        """`` when a proof of the module holds, else why it has to run."""
        why = "no passing run with these inputs is known"
        for file in sorted((self.at / module).glob("*.json"), key=lambda f: f.stat().st_mtime):  # the newest names the reason
            try:
                why = changed(json.loads(file.read_text(encoding="utf-8")), tree, common, root)
            except (OSError, ValueError, KeyError, TypeError, AttributeError):
                continue  # unreadable, or being replaced by another runner
            if not why:
                return ""
            why = f"{why} changed"
        return why

    def seconds(self, module: str) -> float:
        """How long its last passing run took; a module without one is taken for the slowest."""
        try:
            return float((self.at / module / "seconds").read_text(encoding="ascii"))
        except (OSError, ValueError):
            return float("inf")

    def keep(self, module: str, proof: dict, seconds: float) -> None:
        text = json.dumps(proof, sort_keys=True)
        folder = self.at / module
        folder.mkdir(parents=True, exist_ok=True)
        new = folder / f"{os.getpid()}.part"
        new.write_text(text, encoding="utf-8")
        os.replace(new, folder / f"{hashlib.sha256(text.encode()).hexdigest()[:24]}.json")
        (folder / "seconds").write_text(f"{seconds:.1f}", encoding="ascii")
        for old in sorted(folder.glob("*.json"), key=lambda f: f.stat().st_mtime, reverse=True)[KEPT:]:
            old.unlink(missing_ok=True)
