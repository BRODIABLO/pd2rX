"""Compile and compare upstream table identities and normalized cell digests."""
from __future__ import annotations

from pathlib import Path

import pd2_diff as gate
import reference_data as ref
from modkit import tsv
from shared.classic_import import ids
from shared.classic_import import tables as table_rules

D = gate.D
TOOLKIT_SOURCES = (ids.__file__, D.__file__, table_rules.__file__, tsv.__file__)


def input_digests(root: Path) -> dict[str, str]:
    """The fixture's normalization follows these sources and ID lists."""
    paths = ["pd2-baseline.json", "tools/pd2_port.py", "tools/pd2_diff.py", "tools/pd2_diff_reference.py"]
    paths.extend(f"merge/{p.name}" for p in sorted((root / "merge").glob("ids-*.tsv")))
    inputs = {name: ref.digest((root / name).read_text("utf-8").encode("utf-8")) for name in paths}
    for name in TOOLKIT_SOURCES:
        p = Path(name)
        inputs[f"toolkit/{p.name}"] = ref.digest(p.read_text("utf-8").encode("utf-8"))
    return inputs


def cell_digest(value, fingerprint):
    return fingerprint(("" if value == "0" else value).encode("utf-8"))


def columns(name, source, header, rows):
    """The toolkit's source column mapping, including the missing-column deviations."""
    mapping = ids.source_columns(name, source.header, header)
    lower = [c.lower() for c in source.header]
    used, output = set(mapping), {c.lower() for c in header}
    missing = [f"{name}.*.{c}" for i, c in enumerate(source.header)
               if i not in used and data(c) and (not c or lower.index(c.lower()) == i)
               and f"*{c.lower()}" not in output]
    pairs = [(i, j) for j, i in enumerate(mapping)
             if i is not None and data(source.header[i]) and (i != source.key or rows != "name")]
    return pairs, missing


def data(column):
    return not column.startswith("*") and column.lower() != "eol"


def identity_table(source, pairing):
    identity = {source.key}
    if isinstance(pairing, list):
        lower = [c.lower() for c in source.header]
        identity.update(lower.index(c.lower()) for c in pairing)
    if any(row[0] == "Expansion" for row in source.rows):
        identity_indices = identity | {0}
    else:
        identity_indices = identity
    indices = sorted(identity_indices)
    values = [[row[i] if i in identity or row[i] == "Expansion" else "" for i in indices] for row in source.rows]
    if all(all(cell == row[i] for i, cell in zip(indices, values_row)) and
           all(not cell for i, cell in enumerate(row) if i not in indices)
           for row, values_row in zip(source.rows, values)):
        raise D.GateError("upstream reference would retain a complete parity table")
    return [source.header, source.key, indices, values]


def key_digest(key):
    return ref.digest(key.encode("utf-8"))


def compile_key_index(name, source, mod, pairing, pairs):
    """One-column name tables have no comparable cells, only pairing and column coverage."""
    mapped, _ = columns(name, source, mod.header, pairing)
    if pairing != "name" or mapped or (name in pairs.get("list_paired", ()) and pairs.get("lists", {}).get(name)):
        raise D.GateError(f"{name}: unsupported one-column parity pairing")
    index = {"header": source.header}
    if name in pairs.get("by_row", ()):
        labels = ids.ident(source.names())
        where = {label.lower(): i for i, label in enumerate(labels)}
        index["positions"] = [where[label.lower()] for label in labels]
    else:
        renames = pairs["ren"].get(name, {})
        keys = []
        for key, row in D.keyed(source.rows, source.key).items():
            label = row[source.key].replace('"', "")
            renamed = renames.get(label.lower(), label).lower()
            keys.append(key_digest(renamed + key[len(label):]))
        index["keys"] = sorted(keys)
        index["counts"] = {key_digest(k): n for k, n in pairs["allowed"].items()}
    return index


def compare_key_index(name, index, mod):
    source = ids.Table.of(index["header"], [])
    mapped, missing = columns(name, source, mod.header, "name")
    if mapped:
        raise D.GateError(f"{name}: mapped columns changed; regenerate upstream references")
    result = [(label, "", "") for label in missing]
    if "positions" in index:
        length = len(mod.records())
        result.extend((f"{name}.row {position + 1}.*", "", "") for position in index["positions"] if position >= length)
    else:
        mod_rows = D.keyed(mod.rows, mod.key)
        seen = {}
        present = {key_digest(k) for k in mod_rows}
        result.extend((f"{name}.sha256-{key}.*", "", "") for key in index["keys"] if key not in present)
        for key, row in mod_rows.items():
            label = row[mod.key].replace('"', "")
            lower = label.lower()
            n = seen[lower] = seen.get(lower, 0) + 1
            if n > index["counts"].get(key_digest(lower), n):
                result.append((f"{name}.{label + key[len(label):]}.*", "", "row added"))
    return result


def source_table(record):
    header, key, indices, values = record
    rows = []
    for values_row in values:
        row = [""] * len(header)
        for i, value in zip(indices, values_row, strict=True):
            row[i] = value
        rows.append(row)
    return ids.Table.of(header, rows, key=key)


def normalized(name, src, header, src_row, ren, args, mapped, controls):
    """Spell and finish a row in its destination layout as toolkit diff.compare does."""
    fix_row = args.get("fix_row")
    pr = fix_row(name, src.header, src_row) if fix_row else src_row
    want = [""] * len(header)
    for j, value in controls.items():
        want[j] = value
    spell = args.get("spell", ids.spell)
    for i, j in mapped:
        want[j] = spell(name, header[j], pr[i], ren)
    if fix := args.get("fix"):
        fix(name, header, want, src.header, pr)
    refs = args.get("num_refs", ids.NUM_REFS).get(name, {})
    id_map = args.get("id_map", {})
    for j, column in enumerate(header):
        target = refs.get(column) or (name if ids.ID_COLS.get(name) == column else None)
        if target:
            want[j] = id_map.get(target, {}).get(want[j], want[j])
    return pr, want


def control_columns(name, header, mapped, args):
    """Finish hooks can read mod cells that have no PD2 column, such as qualityitems' key."""
    if not args.get("fix"):
        return {}
    have = {j for _, j in mapped}
    for func, _, missile, fallback in gate.P.MISSILE_FUNCS.get(name, ()):
        if func in header and any(c not in header or header.index(c) not in have for c in (func, missile, fallback)):
            raise D.GateError(f"{name}: upstream reference cannot project this missile finish layout")
    if name == "missiles":
        if "pSrvHitFunc" in header and header.index("pSrvHitFunc") not in have:
            raise D.GateError(f"{name}: upstream reference cannot project an unmapped hit function")
        return {}
    if "id_map" not in args:
        return {}
    out = {j: "property" for j, p in ids.prop_columns(header)
           if j not in have and have.intersection(range(p, p + 3))}
    if "op" in header and "param" in header and header.index("op") not in have and header.index("param") in have:
        out[header.index("op")] = "cube_op"
    return out


def control_value(role, value, property_kinds):
    if role == "property":
        return property_kinds.get(value, "")
    return "stat" if value.isdigit() and 3 <= int(value) <= 26 else ""


def compile_comparison(name, src, mod, rows, args, pair_args, property_kinds, intern, fingerprint, raw_values=False):
    header = mod.header
    mapped, _ = columns(name, src, header, rows)
    controls = control_columns(name, header, mapped, args)
    paired = {id(sr): mr for _, sr, mr in D.pairs(name, src, mod, rows=rows, **pair_args)} if controls else {}
    matrix = []
    conditions = []
    for source_row in src.rows:
        target = paired.get(id(source_row))
        control_cells = {j: target[j] if target else "" for j in controls}
        if controls:
            conditions.append([control_value(role, control_cells[j], property_kinds) for j, role in controls.items()])
        pr, want = normalized(name, src, header, source_row, pair_args["ren"], args, mapped, control_cells)
        matrix.append([intern(cell_digest(want[j], fingerprint)) for _, j in mapped])
        if raw_values:
            matrix[-1] += [intern(fingerprint(pr[i].encode("utf-8"))) for i, _ in mapped]
    return {"header": header, "cells": matrix, "with_raw": raw_values,
            "controls": list(controls.items()), "conditions": conditions}


def compare(name, source, mod, compiled, digests, pairing, row_args, property_kinds, fingerprint):
    # A different mapped layout can change how finishes read adjacent columns. It requires source-backed regeneration.
    mapped, missing = columns(name, source, mod.header, pairing)
    expected_map, _ = columns(name, source, compiled["header"], pairing)
    if mod.header != compiled["header"]:
        if [(i, mod.header[j]) for i, j in mapped] != [(i, compiled["header"][j]) for i, j in expected_map]:
            raise D.GateError(f"{name}: mapped columns changed; regenerate upstream references")
        if row_args.get("fixed_layout"):
            raise D.GateError(f"{name}: column layout changed; regenerate upstream references")
    result = [(label, "", "") for label in missing]
    index = {id(row): i for i, row in enumerate(source.rows)}
    row_args = {k: v for k, v in row_args.items() if k != "fixed_layout"}
    for label, pr, mr in D.pairs(name, source, mod, rows=pairing, **row_args):
        if pr is None or mr is None:
            result.append((f"{name}.{label}.*", "", "" if pr is not None else "row added"))
            continue
        row_number = index[id(pr)]
        controls = compiled["controls"]
        if controls and [control_value(role, mr[j], property_kinds) for j, role in controls] != compiled["conditions"][row_number]:
            raise D.GateError(f"{name}.{label}: remap dependency changed; regenerate upstream references")
        cells = compiled["cells"][row_number]
        length = len(mapped)
        for k, ((i, j), expected) in enumerate(zip(mapped, cells[:length], strict=True)):
            if cell_digest(mr[j], fingerprint) != digests[expected]:
                original = digests[cells[k + length]] if compiled["with_raw"] else digests[expected]
                result.append((f"{name}.{label}.{source.header[i]}", original, mr[j]))
    return result


def compile_reference(root, pd2, d2r):
    imported, lists, options = gate.gate_inputs(root)
    ren = ids.renames(lists)
    property_kinds = {}
    compare_args = gate.comparison_args(lists, pd2, d2r, property_kinds)
    mod_excel = root / "files/data/global/excel"
    d2r_excel = d2r / "global/excel"
    digests = {}
    records = {}
    fingerprint = ref.project_fingerprint(root, "parity-cell")

    def intern(value):
        return digests.setdefault(value, len(digests))

    for path in sorted((pd2 / "global/excel").glob("*.txt")):
        t = path.stem
        key = ids.KEY.get(t)
        mod_path, stock_path = mod_excel / path.name, d2r_excel / path.name
        owned = f"data/global/excel/{path.name}" in imported
        pairing = options.get(t, {}).get("rows", "name") if owned else "name"
        source = ids.Table(path, key)
        rec = {"source_sha256": ref.digest(path.read_bytes())}
        records[t] = rec
        stock = ids.Table(stock_path, key) if stock_path.is_file() else None
        counts = D.counts(stock) if stock is not None else {}
        if stock is not None:
            rec["stock_sha256"] = ref.digest(stock_path.read_bytes())
        if mod_path.is_file() or stock is not None:
            args = compare_args(t)
            if mod_path.is_file():
                mod = ids.Table(mod_path, key)
                rec["pairing"] = pairing
                allowed = allowed_counts(t, source, counts, options, ren, owned)
                pairs = {"ren": ren, "lists": lists, "allowed": allowed,
                         "by_row": args["by_row"], "list_paired": args["list_paired"]}
                if len(source.header) == 1:
                    rec["key_index"] = compile_key_index(t, source, mod, pairing, pairs)
                else:
                    rec["source"] = identity_table(source, pairing)
                    rec["stock_counts"] = counts
                    rec["mod"] = compile_comparison(t, source, mod, pairing, args, pairs, property_kinds, intern, fingerprint,
                                                    raw_values=stock is not None and not owned)
                    rec["fixed_layout"] = bool(args.get("fix"))
                if stock is not None and not owned:
                    if len(stock.header) == 1 or "key_index" in rec:
                        raise D.GateError(f"{t}: unsupported one-column parity overlay")
                    rec["stock"] = identity_table(stock, "name")
                    rec["stock_edit"] = compile_comparison(t, stock, mod, "name", {}, {"ren": {}, "allowed": allowed},
                                                          property_kinds, intern, fingerprint, raw_values=True)
            if stock is not None:
                # A stock-only fallback is fixed at this game version. Keep its findings, not its stock cells.
                allowed = allowed_counts(t, source, counts, options, ren, False)
                fallback = D.compare(t, source, stock, ren, lists, allowed=allowed, **args)
                rec["fallback_open"] = [[k, fingerprint(a.encode("utf-8")) if a else "",
                                         fingerprint(v.encode("utf-8")) if v else ""] for k, a, v in fallback.open]
    return {"inputs": input_digests(root), "tables": records, "digests": list(digests), "property_kinds": property_kinds}


def allowed_counts(name, source, stock_counts, options, ren, owned):
    count = D.counts(source, ren.get(name, {}))
    replace_group = owned and options.get(name, {}).get("repeats") == "replace group"
    for k, n in stock_counts.items():
        if not (replace_group and k in count):
            count[k] = max(count.get(k, 0), n)
    return count


def reference_gate(root: Path, scope: str):
    fixture = ref.load("parity", root)
    tables = fixture["tables"]
    if sorted(tables) != ref.manifest(root)["pd2_tables"]:
        raise D.GateError("upstream reference does not cover the pinned PD2 table inventory")
    if fixture["inputs"] != input_digests(root):
        raise D.GateError("parity comparison inputs changed; regenerate upstream references")
    imported, lists, options = gate.gate_inputs(root)
    ren = ids.renames(lists)
    fingerprint = ref.project_fingerprint(root, "parity-cell")
    patterns, entries = D.deviations(root / "docs/deviations", gate.STATUSES)
    results = []
    for name, rec in tables.items():
        if not gate.SCOPES[scope](name):
            continue
        path = root / "files/data/global/excel" / f"{name}.txt"
        if not path.is_file():
            if "stock_sha256" in rec:
                result = D.Result(name, [tuple(x) for x in rec["fallback_open"]], source="D2R")
            else:
                result = D.Result(name, [(f"{name}.*.*", "", "")], source="none")
        else:
            if any(D.whole_table(p, name.lower()) for p in patterns):
                raise D.GateError(f"deviations still covers all of {name}, which is merged now")
            owned = f"data/global/excel/{name}.txt" in imported
            pairing = options.get(name, {}).get("rows", "name") if owned else "name"
            if pairing != rec.get("pairing") or ("stock_sha256" in rec and
                                                                  ("stock_edit" in rec) == owned):
                raise D.GateError(f"{name}: table ownership or pairing changed; regenerate upstream references")
            mod = ids.Table(path, ids.KEY.get(name))
            if "key_index" in rec:
                opened = compare_key_index(name, rec["key_index"], mod)
            else:
                source = source_table(rec["source"])
                counts = allowed_counts(name, source, rec["stock_counts"], options, ren, owned)
                digests = fixture["digests"]
                opened = compare(name, source, mod, rec["mod"], digests, pairing,
                                 {"ren": ren, "lists": lists, "by_row": tuple(gate.P._BY_ROW),
                                  "list_paired": tuple(gate.LIST_PAIRED), "allowed": counts,
                                  "fixed_layout": rec["fixed_layout"]}, fixture["property_kinds"], fingerprint)
            if "stock_edit" in rec:
                stock = source_table(rec["stock"])
                opened.extend(change for change in compare(name, stock, mod, rec["stock_edit"], digests, "name",
                                                           {"ren": {}, "lists": {}, "allowed": counts}, {}, fingerprint)
                              if change not in opened)
            result = D.Result(name, opened, source="committed" if owned else "D2R")
        results.append(D.triage(result, patterns))
    return D.Report(results, entries)
