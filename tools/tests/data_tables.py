"""The built tables the tests read (#1103): files/data once it is committed (Part 2 of #1100), else a local out/data."""
import csv
from functools import cache
from pathlib import Path
from types import MappingProxyType

ROOT = Path(__file__).resolve().parents[2]
if (ROOT / "files/data/global/excel/levels.txt").exists():
    DATA = ROOT / "files/data"
else:
    DATA = ROOT / "out/data" if (ROOT / "out/data/global/excel/levels.txt").exists() else None


def need(testcase):
    if DATA is None:
        testcase.skipTest("no built tables: files/data (Part 2 of #1100) or a local out/data")


def text(rel):
    return (DATA / rel).read_text(encoding="latin-1")


def rows(table):
    """Share read-only rows for the duration of a test run. Table order and duplicate rows are preserved."""
    return _rows(DATA / f"global/excel/{table}.txt")


def committed_rows(table):
    return _rows(ROOT / "files/data/global/excel" / f"{table}.txt")


@cache
def _rows(path):
    lines = path.read_text(encoding="latin-1").split("\n")
    head = lines[0].rstrip("\r").split("\t")
    return tuple(MappingProxyType(dict(zip(head, ln.rstrip("\r").split("\t")))) for ln in lines[1:] if ln.strip())


@cache
def committed_csv_rows(table, *, encoding="latin-1", quoting=csv.QUOTE_MINIMAL):
    """Committed Excel rows for checks that need DictReader's short-row handling."""
    path = ROOT / "files/data/global/excel" / f"{table}.txt"
    with path.open(encoding=encoding, newline="") as stream:
        return tuple(MappingProxyType(row) for row in csv.DictReader(stream, delimiter="\t", quoting=quoting))


def table(text: str, key: str | None = None):
    """A Table from `|`-separated text, for tests on synthetic tables."""
    import tempfile

    import pd2_table
    with tempfile.TemporaryDirectory() as tmp:
        p = Path(tmp) / "t.txt"
        p.write_bytes(text.replace("|", "\t").encode("latin-1"))
        return pd2_table.Table(p, key)
