"""Build and validate the committed mod against the offline D2R stock reference."""
from __future__ import annotations

import argparse
import json
import re
from pathlib import Path

import pd2_table  # noqa: F401  (load the pinned toolkit)
import reference_data as ref
from modkit import validate as V

# Tables the toolkit's engine rules read separately from the data guide.
ENGINE_FIELDS = {
    "weapons": {"code"}, "armor": {"code"}, "misc": {"code"}, "itemtypes": {"code"},
    "treasureclassex": {"treasure class"}, "uniqueitems": {"index"}, "setitems": {"index", "set"},
    "monstats": {"monstatsex"}, "hireling": {"namefirst", "namelast"},
    "levels": {"drlgtype", "id", "depend"}, "lvlprest": {"levelid"}, "lvlmaze": {"level"},
    "skills": {"charclass", "skilldesc", "anim", "seqnum"},
    "skilldesc": {"skillpage", "skillrow", "skillcolumn"}, "inventory": set(),
}
FORMULA_REFS = re.compile(r"\$!([^!#]+)#([^!]+)!\$")
SCOPE = re.compile(r"(Skill|Missile|Item|Monster|Treasure Class) scope BBE")
STOCK_BANKS = ("", "base")
MEMBERSHIP_TABLES = ("colors", "compcode", "elemtypes", "hitclass", "monplace", "storepage")
# Both banks of build 93847 have this SHA-256 of their sorted table names.
STOCK_TABLE_INVENTORY = "df395e188cbbf78784b89328b5b25967c91c4bf3d42ad0806f14a7d86212f47d"


def value_type(field):
    raw = field.get("type", {})
    return raw if isinstance(raw, dict) else {"type": raw}


def parse_description(description):
    """Keep the DataGuide parser directives as a tiny descriptor, with prose discarded."""
    desc = re.sub(r"\s+", " ", description)
    if (match := SCOPE.search(desc)):
        return match[0]
    refs = " ".join(f"$!{t}#{c}!$" for t, c in FORMULA_REFS.findall(desc))
    if desc.startswith("A number or references"):
        return "A number or references " + refs
    if desc.startswith("Reference") and "described below" not in desc:
        return "Reference " + refs
    if "compcode" in desc:
        return "compcode"
    return ""


def compile_schema(schema):
    out = {}
    for table, spec in schema.files.items():
        fields = []
        for field in spec.get("fields", ()):
            typ = value_type(field)
            kept = {k: typ[k] for k in ("type", "file", "field", "dataLength") if k in typ}
            if typ.get("type") == "parse":
                desc = parse_description(typ.get("description", ""))
                if desc:
                    kept["description"] = desc
            data = {"name": field["name"], "type": kept}
            if field.get("altNames"):
                data["altNames"] = field["altNames"]
            allowed = schema.allowed(field)
            if allowed is not None:
                data["allowed"] = sorted(allowed)
            fields.append(data)
        # The projected fields already carry their enum memberships.
        out[table] = {k: spec[k] for k in ("guideOnly", "appendFiles", "ignoreFields") if k in spec}
        out[table]["fields"] = [] if table == "enums" else fields
    return out


class Schema(V.Schema):
    def __init__(self, files):
        self.files = files
        self._fields = {}

    def allowed(self, spec):
        values = spec.get("allowed")
        return set(values) if values is not None else None


def lookup_fields(schema):
    """Columns a mod column or formula can resolve against stock when the mod omits a table."""
    fields = {name: set(columns) for name, columns in ENGINE_FIELDS.items()}
    for name, col in (("skills", "skill"), ("missiles", "missile"), ("itemstatcost", "stat"),
                      ("compcode", "code"), *((t, "code") for t in V.SCOPE_CODES.values()),
                      *((t, "alternategfx") for t in ("weapons", "armor", "misc")),
                      *((t, c) for refs in V.COND_TABLES.values() for t, c in refs),
                      *((t, c) for _, _, t, c in V.EXPLICIT_REFS)):
        fields.setdefault(name, set()).add(col.lower())
    for spec in schema.files.values():
        for field in spec["fields"]:
            typ = value_type(field)
            refs = FORMULA_REFS.findall(typ.get("description", ""))
            if typ.get("type") == "reference" and typ.get("file"):
                refs.append((typ["file"], typ.get("field") or ""))
            for t, c in refs:
                fields.setdefault(t.lower(), set()).add(c.lower())
    return fields


def stock_table(name, stock, schema, lookups):
    """Keep engine fields and the columns that may reference live mod data."""
    columns, formulas, strings = [], set(), []
    for i, col in enumerate(stock.header):
        field = schema.field(name, col)[0] if schema.has(name) else None
        typ = value_type(field or {})
        kind, desc = typ.get("type"), typ.get("description", "")
        if kind == "string" and (name, col.lower()) not in V.ROW_KEYS:
            strings.append((col.lower(), sorted({key for row in stock.rows if i < len(row) and
                                                 (key := row[i])})))
        keep = (col.lower() in lookups.get(name, ()) or (name == "treasureclassex" and
                re.fullmatch(r"Item\d+", col)) or kind == "reference" or
                any(tb == name and re.fullmatch(pat, col, re.I) for tb, pat, _, _ in V.EXPLICIT_REFS) or
                (kind == "parse" and desc))
        if keep:
            columns.append(i)
            if kind == "parse" and SCOPE.search(desc):
                formulas.add(i)
    # Keep the first cell for diagnostics where a column slice already omits data.
    # MonPreset needs its Place references.
    if 0 not in columns and len({0, *columns}) < len(stock.header):
        columns.insert(0, 0)
    if len(columns) == len(stock.header) and stock.header:
        raise ValueError(f"{name}: upstream reference would retain a complete stock table")
    header = [stock.header[i] for i in columns]
    # Constant-only BBE formulas cannot gain a broken name when the mod shadows a stock table.
    rows = [[row[i] if i < len(row) and (i not in formulas or external_formula(row[i])) else "" for i in columns]
            for row in stock.rows] if columns else []
    # The toolkit uses cell zero as the diagnostic label. Leave it blank when
    # the actual key was omitted.
    if columns and columns[0] != 0:
        header.insert(0, "")
        rows = [["", *row] for row in rows]
    lines = stock.lines if rows else []
    return [header, rows, lines], [[col, [string_key(key) for key in keys]] for col, keys in strings]


def external_formula(value):
    return bool(re.search(r"\b(?:skill|sksrc|sklvl|miss|stat|cond)\s*\(", value))


def string_key(key):
    return ref.digest(key.encode("latin-1"))


class Strings:
    def __init__(self, stock, mod):
        keys, ids = V.load_strings([mod])
        self.keys = {string_key(k): ids.get(k) for k in sorted(keys)}
        overrides = {p.name.lower() for p in mod.glob("*.json")}
        for name, values in stock.items():
            if name not in overrides:
                for key, n in values.items():
                    if self.keys.get(key) is None:
                        self.keys[key] = n

    def __contains__(self, key):
        return self.has_digest(string_key(key))

    def get(self, key, default):
        result = self.keys.get(string_key(key))
        return default if result is None else result

    def has_digest(self, key):
        return key in self.keys


def read_stock_strings(directory):
    result = {}
    for path in sorted(directory.glob("*.json")):
        keys, ids = strings_in(path)
        result[path.name.lower()] = {string_key(k): ids.get(k) for k in sorted(keys)}
    return result


def strings_in(path):
    # Same file and key semantics as toolkit load_strings, with the per-file overlay boundary preserved.
    keys, ids = set(), {}
    try:
        content = json.loads(path.read_text("utf-8-sig"))
    except (ValueError, UnicodeDecodeError):
        return keys, ids
    if isinstance(content, list):
        for row in content:
            if isinstance(row, dict) and "Key" in row:
                k = str(row["Key"]).encode("utf-8").decode("latin-1")
                keys.add(k)
                if isinstance(row.get("id"), int):
                    ids.setdefault(k, row["id"])
    return keys, ids


def toolkit_digest():
    return ref.digest(Path(V.__file__).read_text("utf-8").encode("utf-8"))


def check_stock_banks(banks):
    if set(banks) != set(STOCK_BANKS):
        raise ValueError("stock reference must contain both the current and base banks")
    for name in STOCK_BANKS:
        if ref.json_digest(sorted(banks[name]["tables"])) != STOCK_TABLE_INVENTORY:
            raise ValueError(f"stock reference table inventory mismatch in the {name or 'current'} bank")


def compile_wandering_refs(bank, fingerprint):
    """Stock links that can break when a candidate shadows monstats."""
    table = bank.pristine("wanderingmon")
    if [c.lower() for c in table.header] != ["class"]:
        raise ValueError("unexpected wanderingmon layout")
    known = bank.lower_values("monstats", "id")
    return sorted({fingerprint(value.encode("latin-1")) for row in table.rows
                   if (value := table.get(row, "class").lower()) in known})


def compile_stock(data, project):
    guide = data / "global/dataguide/data/files"
    excel = data / "global/excel"
    strings = data / "local/lng/strings"
    raw_schema = V.Schema(guide)
    files = compile_schema(raw_schema)
    schema = Schema(files)
    lookups = lookup_fields(schema)
    maxima = V.function_maxima(data)
    banks = {}
    source_hashes = {}
    membership = {table: ref.project_fingerprint(project, f"stock-code/{table}") for table in MEMBERSHIP_TABLES}
    wandering = ref.project_fingerprint(project, "wandering-link")
    for path in [*sorted(guide.glob("*.js")), *sorted(excel.rglob("*.txt")), *sorted(strings.glob("*.json"))]:
        relative = path.relative_to(data).as_posix()
        # A raw WanderingMon hash selects its single row from the stored monstats IDs.
        if relative not in ref.WANDERING_SOURCE_PATHS:
            source_hashes[relative] = ref.digest(path.read_bytes())
    for name in STOCK_BANKS:
        directory = excel / name
        bank = V.Bank(name, directory, directory)
        report = V.Report()
        validator = V.Validator(bank, raw_schema, report, None, {}, {}, maxima, False)
        tables, string_fields = {}, {}
        for table in bank.mod_tables():
            if table in membership or table == "wanderingmon":
                tables[table], string_fields[table] = [[], [], []], []
            else:
                tables[table], string_fields[table] = stock_table(table, bank.pristine(table), schema, lookups)
            if raw_schema.has(table):
                validator.check_table(table)
        findings = sorted({ref.digest(ref.json_bytes((t, c.lower(), p, v))) for _s, t, _r, c, p, v in report.raw})
        code_indices = {}
        for table, fingerprint in membership.items():
            codes = bank.values(table, "code")
            if codes is None:
                raise ValueError(f"{table}: missing stock code column")
            code_indices[table] = [sorted({fingerprint(v.encode("latin-1")) for v in values})
                                   for values in (codes, {v.lower() for v in codes})]
        banks[name] = {"tables": tables, "strings": string_fields, "findings": findings,
                       "code_indices": code_indices, "wandering_refs": compile_wandering_refs(bank, wandering)}
    check_stock_banks(banks)
    return {"toolkit": toolkit_digest(), "context": wandering(b""), "files": source_hashes, "schema": files,
            "strings": read_stock_strings(strings), "banks": banks,
            "maxima": [[t, c, n] for (t, c), n in sorted(maxima.items())]}


class HashedMembership:
    """Support the toolkit's reference membership tests and unions with literal values."""
    def __init__(self, digests, fingerprint, literals=()):
        self.digests = frozenset(digests)
        self.fingerprint = fingerprint
        self.literals = frozenset(literals)

    def __contains__(self, value):
        return value in self.literals or self.fingerprint(value.encode("latin-1")) in self.digests

    def __bool__(self):
        return bool(self.digests or self.literals)

    def union(self, *values):
        return HashedMembership(self.digests, self.fingerprint, self.literals.union(*values))

    __ror__ = union
    __or__ = __ror__


class Bank(V.Bank):
    def __init__(self, name, mod, data, project):
        super().__init__(name, mod, mod)
        self.stock = {}
        if set(data["code_indices"]) != set(MEMBERSHIP_TABLES):
            raise ValueError("stock reference code index inventory mismatch")
        self.codes = {}
        for table, indices in data["code_indices"].items():
            fingerprint = ref.project_fingerprint(project, f"stock-code/{table}")
            self.codes[table] = [HashedMembership(keys, fingerprint) for keys in indices]
        for table, (header, rows, lines) in data["tables"].items():
            col = {}
            for i, h in enumerate(header):
                col.setdefault(h.lower(), i)
            self.stock[table] = V.Table(header, rows, lines, col)

    def _load(self, name, pristine):
        name = name.lower()
        return self.stock.get(name) if pristine else super()._load(name, False) or self.stock.get(name)

    def stock_codes(self, name, column, pristine=False):
        return (name in self.codes and column.lower() == "code"
                and (pristine or not (self.mod / f"{name}.txt").is_file()))

    def values(self, name, column, pristine=False):
        if self.stock_codes(name.lower(), column, pristine):
            return self.codes[name.lower()][0]
        return super().values(name, column, pristine)

    def lower_values(self, name, column):
        if self.stock_codes(name.lower(), column):
            return self.codes[name.lower()][1]
        return super().lower_values(name, column)


def check_wandering_refs(bank, entries, report, fingerprint):
    shipped = bank.mod_tables()
    if "wanderingmon" in shipped or "monstats" not in shipped:
        return
    values = bank.values("monstats", "id")
    if values is None:
        return
    known = {fingerprint(value.encode("latin-1")) for value in bank.lower_values("monstats", "id")}
    for missing in sorted(set(entries) - known):
        report.add("error", bank.prefix("wanderingmon"), "-", "class",
                   "no monstats.Id (in D2R's own copy, which the mod does not ship)", f"sha256-{missing}")


class KnownFindings:
    def __init__(self, data, strings):
        self.findings = set(data["findings"])
        self.strings = strings
        self.fields = data["strings"]

    def __contains__(self, finding):
        table, col, problem, value = finding
        if problem == "string key not in the string tables":
            key = string_key(value)
            return not self.strings.has_digest(key) and any(c == col and key in keys
                                                            for c, keys in self.fields.get(table.split("/")[-1], ()))
        return ref.digest(ref.json_bytes(finding)) in self.findings


def validate(data: Path, project: Path):
    stock = ref.load("stock", project)
    check_stock_banks(stock["banks"])
    if stock["toolkit"] != toolkit_digest():
        raise ValueError("stock reference needs regeneration with the current toolkit validator")
    mod = json.loads((project / "mod.json").read_bytes())
    excel = V.excel_root(data)
    if excel is None:
        raise FileNotFoundError(f"no global/excel/*.txt under {data}")
    strings = Strings(stock["strings"], data / "local/lng/strings")
    schema, report = Schema(stock["schema"]), V.Report()
    maxima = {(t, c): n for t, c, n in stock["maxima"]}
    wandering = ref.project_fingerprint(project, "wandering-link")
    if stock["context"] != wandering(b""):
        raise ValueError("stock reference needs regeneration with the current project baseline")
    for name in STOCK_BANKS:
        bank_data = stock["banks"][name]
        mod_bank = excel / name
        if name and not any(mod_bank.glob("*.txt")):
            continue
        bank = Bank(name, mod_bank, bank_data, project)
        validator = V.Validator(bank, schema, report, strings, strings, {}, maxima, mod.get("extendedSaves", False),
                                mod.get("pluginValues"))
        validator.same = KnownFindings(bank_data, strings)
        validator.run()
        for table in sorted(bank.stock.keys() - set(bank.mod_tables())):
            validator.check_table(table, fallback=True)
        check_wandering_refs(bank, bank_data["wandering_refs"], report, wandering)
    return report


class OfflineBuild:
    """The existing build can copy committed files without an installed game."""
    def __getattr__(self, name):
        raise ValueError(f"the offline build attempted stock asset access ({name})")


def main(argv=None):
    from modkit.project import Build

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("project", type=Path, nargs="?", default=ref.ROOT)
    args = parser.parse_args(argv)
    build = Build(args.project, OfflineBuild())
    build.run()
    report = validate(build.out, args.project)
    path = build.out.parent / "validation.md"
    path.write_text(report.to_markdown(), "utf-8")
    print(f"validation: {len(report.errors)} errors, {len(report.plugin)} need a plugin, "
          f"{len(report.warnings)} warnings -> {path}")
    for finding in report.errors[:15]:
        print(f"  ERROR {finding.table} {finding.row} {finding.column}: {finding.message}")
    return int(not report.ok)


if __name__ == "__main__":
    raise SystemExit(main())
