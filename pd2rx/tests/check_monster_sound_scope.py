"""Scope check of BRODIABLO/Diablo#1871 against a git ref: outside new rows, the sound tables differ only in a sound's
Redirect, a skeleton mage's two sound columns and the goatman's idle sound. Usage: python pd2rx/tests/check_monster_sound_scope.py origin/main"""
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ALLOWED = {"sounds": {"Redirect"}, "monsounds": set(), "monstats": {"MonSound", "UMonSound"}}
ALLOWED_ROWS = {("monsounds", "goatman"): {"Neutral", "NeuTime"}}


def rows(raw: bytes) -> list[list[str]]:
    return [line.split("\t") for line in raw.decode("latin-1").split("\r\n")[:-1]]


def main(ref: str) -> int:
    changed = subprocess.run(["git", "-C", str(ROOT), "diff", "--name-only", ref, "--", "files/data/global/excel"],
                             capture_output=True, check=True, text=True).stdout.split()
    failures = [f"unexpected table: {p}" for p in changed if Path(p).stem not in ALLOWED]
    for name, columns in ALLOWED.items():
        path = f"files/data/global/excel/{name}.txt"
        old = rows(subprocess.run(["git", "-C", str(ROOT), "show", f"{ref}:{path}"],
                                  capture_output=True, check=True).stdout)
        new = rows((ROOT / path).read_bytes())
        header, cells, edited = old[0], 0, 0
        if new[0] != header or len(new) < len(old):
            failures.append(f"{name}: header or old rows missing")
            continue
        for line, (a, b) in enumerate(zip(old[1:], new[1:]), 2):
            if a == b:
                continue
            diff = {header[i] for i in range(len(header)) if a[i] != b[i]}
            if len(a) != len(b) or a[0] != b[0] or diff - columns - ALLOWED_ROWS.get((name, a[0]), set()):
                failures.append(f"{name} line {line} ({a[0]}): changed {sorted(diff)}")
            cells, edited = cells + len(diff), edited + 1
        print(f"{name}: {len(old) - 1} old rows, {edited} with {cells} changed cells in {sorted(columns)} and {sorted(k for n, k in ALLOWED_ROWS if n == name)}, "
              f"{len(new) - len(old)} appended")
    print("\n".join(failures) or "OK")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
