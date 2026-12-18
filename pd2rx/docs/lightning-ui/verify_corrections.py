"""Validate the effective Pass 6 files. Optional Thin composition stays entirely offline."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import sys

DOCS = Path(__file__).resolve().parent
ROOT = DOCS.parents[2]
UI = ROOT / "files/data/hd/global/ui"
LAYOUT = ROOT / "files/data/global/ui/layouts"
R6 = DOCS / "pass6"
PASS = DOCS / "pass3"
PREVIOUS = DOCS / "pass2"
sys.path.insert(0, str(ROOT / "pd2rx/tools/lightning_ui"))
from masters import source as master_source  # noqa: E402
from panel_trim import apply_trim  # noqa: E402
from cinder import compose as compose_cinder  # noqa: E402
from verify_frontend_r3 import verify as frontend  # noqa: E402
from verify_inventory import verify as inventory  # noqa: E402
from verify_buttons_r6 import verify as buttons  # noqa: E402
from verify_cosmetics_r6 import check_routing, verify as cosmetics  # noqa: E402
from verify_skills_r6 import verify as skills  # noqa: E402
from verify_options import jsonc, verify as options, widgets  # noqa: E402


def digest(file):
    with file.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def load(file):
    return json.loads(file.read_bytes())


def verify_panels():
    for controller in (False, True):
        folder = LAYOUT / ("controller" if controller else "")
        layout = jsonc(folder / "playerinventoryoriginallayouthd.json")
        nodes = {n["name"]: n.get("fields", {}) for n in widgets(layout)}
        amount = nodes["gold_amount"]["rect"]
        coin = nodes["gold_button"]
        button = coin["rect"]
        if controller:
            assert layout["fields"]["rect"]["scale"] == .79
            assert nodes["InventoryStone"]["filename"] == "panel/pd2rx/lightning/inventory_shell"
            assert button == dict(x=551, y=1726, width=317, height=44)
            assert coin["navigation"]["up"]["name"] == "grid"
            assert nodes["grid"]["rect"] == dict(x=216, y=893)
            assert amount == dict(x=605, y=1724, width=257, height=48)
            outer = (196+342, 43+1670, 343, 70)
            bw, bh = button["width"], button["height"]
        else:
            assert coin["onClickMessage"] == "PlayerInventoryPanelMessage:DropGold"
            assert coin["hoveredFrame"] == 3 and coin["tooltipString"] == "@strGoldDrop"
            assert nodes["gold_amount_tooltip"]["fitToParent"]
            assert nodes["gold_amount"]["style"] == "$StyleGoldAmount"
            assert amount == dict(x=305, y=1712, width=249, height=48)
            assert button == dict(x=247, y=1711)
            outer, bw, bh = (220, 1704, 360, 64), 48, 49
        x, y, w, h = outer
        assert x < button["x"] < button["x"]+bw < x+w
        assert y < button["y"] < button["y"]+bh < y+h
        assert abs(button["y"]+bh/2 - (y+h/2)) <= .5
        assert amount["y"]+amount["height"]/2 == y+h/2
        assert amount["x"]+amount["width"] < x+w
        expansion = jsonc(folder/"playerinventoryexpansionlayouthd.json")
        children = [n["name"] for n in expansion["children"]]
        assert "gold_amount" in children and "gold_button" in children
        if controller:
            assert children.index("InventoryStone") < children.index("background")
            modal = jsonc(folder/"confirmationmodalhd.json")
            keys = [widget["name"] for widget in widgets(modal)]
            assert keys.count("Prompt") == keys.count("QuitIllustration") == 1
            assert all(k in keys for k in ("ConfirmLegend","DismissLegend"))
            assert "QuitReference" not in keys
        skill = (folder / "skillstreepanelhd.json").read_text("utf8")
        assert '"SkillCounter"' in skill and '"Tooltip"' in skill
        if controller:
            assert "SkillFooter" in skill and "MainPanelBG_FooterBar" not in skill
        for mode, counts in (("original",[6,6,6,3]), ("expansion",[6,6,6,3,6])):
            quest = jsonc(folder / ("questlogpanel"+mode+"hd.json"))
            q = {n["name"]:n for n in quest["children"]}
            assert "ShortDescription" in q and "LongDescription" in q
            assert [sum(i["type"]=="QuestLogButtonWidget" for i in q[f"Tab{a}"]["children"])
                    for a in range(len(counts))] == counts
    for suffix in (".sprite", ".lowend.sprite"):
        for name in ("controller/panel/spells/v2/skillfooter", "panel/waypoints/waypoints_overlay",
                     "panel/pd2rx/lightning/settings/innerclear"):
            assert not any((UI/(name+suffix)).read_bytes()[43::4]), name
        for name, count in [("waypoints_button",3),("waypoints_button_active",3),("waypoints_button_disabled",2)]:
            data = (UI / ("panel/waypoints/"+name+suffix)).read_bytes()
            fw, w, h, _, n = struct.unpack_from("<H4I", data, 6)
            assert n == count
            scale = 1 if h > 100 else 2
            row = 40 + w*4*(h//2)
            if "active" in name:
                assert max(data[row+4*(75//scale)+2:row+4*(109//scale):4]) > 140
            # Compare both sides of the former plaque outside the cinder branches.
            for i in range(n):
                origin = row + 4*round((w-fw)*i/(n-1))
                # x=16 lies beyond the left rule and just outside the blue halo at x=22.
                left, right = origin+4*(16//scale), origin+4*(fw//2)
                assert data[left:left+4] == data[right:right+4], name
    records = load(PREVIOUS/"skill-receipt.json")
    # The five Quest controls have new state artwork. No class tree may
    # escape the ID, footer, or byte-for-byte checks through this exception.
    revised = load(PASS/"changes.json")
    overlays = load(PASS/"buttons.json")["controls"]
    replacements = set(records["files"]) & set(revised)
    assert len(replacements) == 10
    for name in replacements:
        path = Path(name).relative_to("files/data/hd/global/ui").as_posix()
        key = path.removesuffix(".sprite").removesuffix(".lowend")
        assert "questlogtab" in key or key.endswith("/dialogue_red")
        quality = "lowend" if ".lowend." in name else "hd"
        item = overlays[key][quality]
        assert records["files"][name] == item["before"] and item["after"] == revised[name]
        records["files"][name] = item["after"]
    assert len({(row[0],row[1]) for row in records["branches"]}) == 96
    # R6 changes the tab bands and restores the missing Chaos corner.
    # Keep the entire earlier digest chain for everything outside those sheets.
    updates = load(R6/"skills.json")["files"]
    updated = set(records["files"]) & set(updates)
    assert len(updated) == 50
    for name in updated:
        record = updates[name]
        assert records["files"][name] == record["source"] and record["changed"]
        records["files"][name] = record["sha256"]
    apply_trim(ROOT, records["files"], skills_only=True)
    for name, expected in records["files"].items():
        assert digest(ROOT/name) == expected, name
    for branch, kind, frame, _, _, name in records["branches"]:
        raw = (ROOT/name).read_bytes()
        fw, w, h, _, n = struct.unpack_from("<H4I", raw, 6)
        assert n == 3 and w == (fw+2)*3
        scale = 2 if kind.endswith("lowend") else 1
        band = (1326 if kind.startswith("controller") else 1352)//scale
        for y in range(band-3,band+12):
            start = 40 + 4*(y*w+frame*(fw+2))
            # The recovered Chaos curl extends beyond its prior quadrant crop.
            right = 583 if frame == 0 and "waskilltree" in name else 396
            assert not any(raw[start+4*(396//scale)+3:start+4*(fw-right//scale):4]), branch


def vendor_files():
    """Verify the existing loader routes and the desktop-only footer."""
    entries = load(DOCS/"vendor-c.json")
    layout = "vendorpanellayouthd.json"
    art = "pd2rx_vendor_c/"
    files = {(LAYOUT / prefix / layout).relative_to(ROOT).as_posix() for prefix in ("", "controller")}
    for name in ("footer", "repair_button", "repairall_button", "refresh_button"):
        for ext, scale in ((".sprite", 1), (".lowend.sprite", 2)):
            sprite = UI / art / (name + ext)
            files.add(sprite.relative_to(ROOT).as_posix())
            with sprite.open("rb") as stream:
                _, _, fw, w, h, _, n, _, _, _, _ = struct.unpack("<4sHH8I", stream.read(40))
            size = (1162, 240, 1) if name == "footer" else (116, 116, 4)
            assert (fw * scale, h * scale, n) == size and w == fw * n, sprite
    assert set(entries) == files
    desktop = jsonc(LAYOUT / layout)["children"]
    names = [x["name"] for x in desktop]
    footer = "pd2rx_vendor_footer_art"
    assert names.index(footer) == names.index("background_repair") + 1
    fields = {x["name"]: x["fields"] for x in desktop if "fields" in x}
    assert fields[footer] == {"filename": art + "footer", "rect": dict(x=0, y=1214)}
    assert fields["grid"]["rect"]["y"] + 10 * jsonc(LAYOUT / "_profilehd.json")["ItemCellSize"]["y"] < 1214
    assert fields["D2RLoaderTradeRepairSlot"]["rect"] == dict(x=100, y=1277)
    assert fields["D2RLoaderTradeRefreshSlot"]["rect"] == dict(x=169, y=1277)
    for key, symbol, action in (("button_repair", "repair", "Repair"),
                                ("button_repair_all", "repairall", "RepairAll"),
                                ("button_refresh", "refresh", "RefreshAll"),
                                ("D2RLoaderRefreshStock", "refresh", "RefreshTradeStock")):
        control = fields[key]
        assert control["filename"] == art + symbol + "_button"
        assert control["onClickMessage"] == "VendorPanelMessage:" + action
        assert [control[s+"Frame"] for s in ("normal", "pressed", "hovered", "disabled")] == [0, 1, 2, 3]
    pad = jsonc(LAYOUT / "controller" / layout)
    assert pad["basedOn"].lower() == layout
    assert [x["fields"] for x in pad["children"] if x["name"] == footer] == [
        {"visible": False, "rect": dict(x=0, y=0, width=0, height=0)}]
    return entries


def apply_mercenary(final):
    receipt = load(DOCS / "mercenary.json")
    files = receipt["files"]
    layouts = receipt["baseline"]
    existing = (LAYOUT / "hirelinginventorypanelhd.json").relative_to(ROOT).as_posix()
    assert len(layouts) == 4 and len(files) == 26 and set(layouts) <= set(files)
    assert set(final) & set(files) == {existing} and final[existing] == layouts[existing]
    used = set()
    for mode in ("desktop", "controller"):
        folder = LAYOUT if mode == "desktop" else LAYOUT / "controller"
        equipment = jsonc(folder / "hirelinginventorypanelhd.json")
        menu = jsonc(folder / "hiremenupanelhd.json")

        def child(node, name):
            match, = [c for c in node["children"] if c.get("name") == name]
            return match

        def check(widget, resource, key="filename"):
            assert widget["fields"][key] == resource, resource
            for suffix in (".sprite", ".lowend.sprite"):
                used.add((UI / (resource + suffix)).relative_to(ROOT).as_posix())

        check(child(equipment, "Background"), "pd2rx_mercenary_c/equipment_" + mode)
        prefix = "pd2rx_hire_c/" + mode + "_"
        check(child(menu, "BackgroundImage"), prefix + "background")
        listing = child(menu, "ListContainer")
        option = child(listing, "OptionTemplate")
        check(child(option, "DialogBackground"), prefix + "row")
        check(child(listing, "Selection"), prefix + "selection")
        assert listing["fields"]["itemSelectionMessage"] == "DialogMessage:HireMenuSelection"
        trim = child(menu, "pd2rx_hire_list_trim")
        check(trim, prefix + "list_trim")
        if mode == "controller":
            check(option, prefix + "focus", "focusIndicatorFilename")
            assert trim["fields"]["rect"] == dict(x=18, y=8)
        else:
            overlay = child(menu, "Overlay")
            assert menu["children"].index(trim) == menu["children"].index(overlay) + 1
            assert trim["fields"]["rect"] == overlay["fields"]["rect"] == dict(x=150, y=166)
            assert overlay["fields"]["filename"].endswith("Hirables_Overlay")
    assert used == set(files) - set(layouts)
    final.update(files)


# The Exit Art plugin is retired: like ReMoDDeD, the confirmation layout shows the demon on every
# confirmation with no plugin. Historical receipts still list the plugin.
RETIRED = ("pd2rx/companions/d2rl-ruffneckk-pd2rx-exit-art.dll",
           "pd2rx/companions/exit-art/exit.cpp")


def verify_sources():
    first = load(DOCS/"corrections-sha256.json")
    groups = load(DOCS/"corrections.json")
    assert sorted(groups) == [f"C{i:02d}" for i in range(1, 11)]
    assert set(first) == set().union(*groups.values())
    prior = load(DOCS/"candidate-sha256.json") | first
    prior.update(load(PREVIOUS/"changes.json"))
    changed = load(PASS/"changes.json")
    final = prior | changed
    assert len(prior) == 514 and len(changed) == 341 and len(final) == 605
    updates = load(R6/"changes.json")
    assert len(updates) == 257 and updates.keys() <= final.keys()
    assert all(final[k] != value for k, value in updates.items())
    assert not (set(groups["C04"]) & set(updates))
    assert all("loading" not in key.lower() and "cathedral" not in key.lower() for key in updates)
    final.update(updates)
    apply_trim(ROOT, final)
    art = load(DOCS/"hud-loading.json")
    hud = (UI / "panel/hud_02/front_panel").relative_to(ROOT).as_posix()
    loading = (UI / "loading/loadingscreen_blank").relative_to(ROOT).as_posix()
    assert set(art) == {key + suffix for key in (hud, loading)
                        for suffix in (".sprite", ".lowend.sprite")}
    assert set(art) & set(final) == {hud + suffix for suffix in (".sprite", ".lowend.sprite")}
    final.update(art)
    vendor = vendor_files()
    assert vendor.keys().isdisjoint(final)
    final.update(vendor)
    apply_mercenary(final)
    for name in RETIRED:
        del final[name]
    # The always-visible demon and its moved prompt give the desktop layout this hash.
    final["files/data/global/ui/layouts/confirmationmodalhd.json"] = \
        "417428e90191ad0b695f2212392d4930a8c4af2acc2430db45ef444a548b79c7"
    for name, expected in final.items():
        assert name.startswith(("files/data/hd/global/ui/", "files/data/global/ui/layouts/",
                                "companions/manifest.json", "pd2rx/companions/")), name
        file = master_source(ROOT, name)
        assert digest(file) == expected, name
        if name.endswith(".sprite"):
            twin = name.replace(".lowend.sprite",".sprite") if ".lowend." in name else name[:-7]+".lowend.sprite"
            assert twin in final, name
            with file.open("rb") as f:
                magic, version, fw, w, h, _, frames, _, _, payload, fmt = struct.unpack("<4sHH8I", f.read(40))
            if name.startswith(loading + "."):
                # Ten BC3 frames with one four-pixel guard column per frame.
                assert (magic, version, frames, fmt) == (b"SpA1", 61, 10, 4)
                assert (fw, h) == ((800, 540) if ".lowend." in name else (1600, 1080))
                assert w == frames * (fw + 4) and payload == w*h == file.stat().st_size - 40
                continue
            assert magic in (b"SpA1", b"SPa1") and version == 31 and 0 < fw*frames <= w
            assert file.stat().st_size >= 40+4*w*h and fmt in (0,4), name
    for path in groups["C03"]:
        if "ribbon" in path or "pauselayout" in path:
            raw = master_source(ROOT, path).read_text(encoding="utf8")
            assert "ProjectWordmark" in raw
            assert not re.search("Logo_BottomFlame|BottomFlames|PXFooterFlame",raw)
    assert all(k not in changed for k in groups["C04"])
    print(f"Verified {len(final)} UI files including Vendor C, mercenary equipment and hiring.")
    return final


def combined(root, diablo, final, plugins, before=None, frames=None):
    """Yield the exact candidate list without launching, installing or changing the game."""
    from verify_stash import verify
    from verify_stash_r6 import verify as check_tabs
    if diablo:
        verify(root, diablo)
        check_tabs(root, before, diablo/"scratch/20261216-lightning-ui/thin-manifest.json")
    # Generated Cosmetics is ignored by git. ArtInstalled disables the entire
    # tab without its backdrop. Validate every asset and stage the complete set.
    generated = {"files/data/"+k: v for k, v in cosmetics(root).items()}
    assert len(generated) == 89 and generated.keys().isdisjoint(final)
    assert generated == load(DOCS / "cosmetics-sha256.json"), "Cosmetics inputs changed"
    final = final | generated
    patch = load(root/"pd2rx/lightning-ui/thin.json")["inputs"]
    # The optional Thin build pins the offline Shared page fixes in Core UI and Pyre.
    runtime = root/"pd2rx/lightning-ui/runtime"
    base = load(runtime/"manifest.json")
    assert len(base) == 167 and base.keys().isdisjoint(patch)
    merged = {}
    for dest, expected in (base | {k: v["sha256"] for k, v in patch.items()}).items():
        assert dest.startswith(("pd2rX.mpq/data/", "d2rloader/plugins/")) and ".." not in dest
        source = root/patch[dest]["path"] if dest in patch else runtime/dest
        if dest.endswith(".dll"):
            source = plugins / Path(dest).name
        if not source.is_file() or digest(source) != expected:
            raise ValueError(f"{dest}: missing or incorrect build input {source}, expected SHA256 {expected}")
        merged[dest] = (source, expected)
    # Standalone bank layouts and the optional Thin banks deliberately
    # occupy the same two paths. Thin must use its own full widget trees.
    banks = {"pd2rX.mpq/data/global/ui/layouts/"+prefix+"bankexpansionlayouthd.json"
             for prefix in ("", "controller/")}
    used = set()
    for name, expected in final.items():
        if name.startswith("files/"):
            dest = "pd2rX.mpq/"+name[6:]
        else:
            continue
        if dest in banks:
            assert dest in base and dest not in patch
            assert merged[dest][1] != expected
            used.add(dest)
            continue
        assert dest not in merged, dest
        merged[dest] = (master_source(root, name), expected)
    assert used == banks
    assert len([key for key in merged if key.endswith(".dll")]) == 5
    assert len(merged) == len(set(key.casefold() for key in merged)) == 3931+len(generated)
    # Resolve native and optional bank overrides first. The same exterior pass
    # then covers both, plus the altar from the pinned base mod.
    if frames is not None:
        compose_cinder(root, merged, frames)
        assert len(merged) == len({key.casefold() for key in merged}) == 4022
    print(f"Checked {len(merged)} unique offline destinations including the optional Thin overlay.")
    return [f"{key}={file.resolve()}@{value}" for key,(file,value) in sorted(merged.items())]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--diablo", type=Path, help="Verify the pinned Thin merge too (requires Pillow).")
    parser.add_argument("--plugins", type=Path, help="Fresh build_candidate.py plugins directory for Thin composition.")
    parser.add_argument("--candidate-output", type=Path, help="Write a fresh offline list and its sibling .frames directory.")
    parser.add_argument("--before-pass3", type=Path, help="Also compare against the frozen corrected Pass 3 tree.")
    args = parser.parse_args()
    if not __debug__:
        parser.error("Run with Python assertions enabled")
    if (args.diablo or args.candidate_output) and not args.plugins:
        parser.error("Thin composition requires --plugins from build_candidate.py (see README.md)")
    frames = None
    if args.candidate_output:
        frames = args.candidate_output.with_name(args.candidate_output.name + ".frames")
        if args.candidate_output.exists() or frames.exists():
            parser.error("Choose a fresh candidate filename and frame directory")
    final = verify_sources()
    verify_panels()
    options(ROOT)
    print(frontend(ROOT))
    print(inventory(ROOT))
    buttons(ROOT)
    print(skills(ROOT, args.before_pass3))
    check_routing(ROOT/"files/data")
    if frames is None:
        compose_cinder(ROOT, None, None)
    if args.diablo or args.candidate_output:
        records = combined(ROOT, args.diablo.resolve() if args.diablo else None, final,
                           args.plugins, args.before_pass3, frames)
        if args.candidate_output:
            with args.candidate_output.open("x", encoding="utf8") as out:
                json.dump(records,out,indent=2)
    print("Offline checks passed. Runtime acceptance remains open.")


if __name__ == "__main__":
    main()
