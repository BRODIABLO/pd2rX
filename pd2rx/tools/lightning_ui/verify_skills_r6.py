"""Validate Pass 6 quest, skill and waypoint resources with Python's standard library.

--root is the integrated worktree. An optional --before verifies that only
the intended pixels changed and also supports checking a sparse staging root.
"""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import struct

from panel_trim import RECEIPT, apply_trim
from verify_options import jsonc

UI = Path("files/data/hd/global/ui")
LAY = Path("files/data/global/ui/layouts")
REPORT = Path("pd2rx/docs/lightning-ui/pass6/skills.json")
HEADER = struct.Struct("<4sHH8I")
EXT = (".sprite", ".lowend.sprite")
PAD_QUEST = LAY/"controller/questlogpaneloriginalhd.json"


def rows(data, width, x, y, right, end):
    assert 0 <= x < right <= width
    return [data[40+4*(width*j+x):40+4*(width*j+right)] for j in range(y, end)]


def check_face(data, w, box, s, active):
    """Check all four sides, a jewel-free center and the correct hot frame."""
    x, y, right, end = box
    strips = rows(data, w, x, y, right, end)
    for edge in (strips[:3], strips[-3:]):
        for at in range(16, len(edge[0])-16, 4):
            assert max(line[at] for line in edge) >= 30
    for strip in strips[4:-4]:
        assert max(strip[0:12:4]) >= 30 and max(strip[-12::4]) >= 30
    interior = b"".join(r[12:-12] for r in strips[3:-3])
    red, blue = interior[0::4], interior[2::4]
    # Registered crops use the original HD frame at both quality levels.
    warmth = (sum(red)-sum(blue))/len(red)
    if active:
        assert warmth > 8 and sum(r >= 115 for r in red) >= 50//s
        assert max(red) >= 200
    else:
        # Inactive corners still have engraved metal, but no hot cracks.
        assert warmth < 4 and max(red) < 190


def no_jewel(data):
    assert not any(b > r+60 and a > 85 for r, b, a in zip(data[::4], data[2::4], data[3::4]))


def skill(name, data, old, head, pad, scale):
    fw, w, h, count = head[2], head[3], head[4], head[6]
    general = "skilltreeextra" in name
    band = (126 if general else 130 if pad else 270)//scale
    assert count == (1 if general else 3)
    assert w == (fw if general else 3*(fw+2))
    no_jewel(data[40:40+4*w*band])
    for index in range(count):
        offset = index*(fw+2)
        for k in range(4 if pad else 3):
            x, y, dx, dy = (269+314*k, 17, 313, 96) if pad else (136+297*k, 161, 294, 89)
            if general:
                x, y = x-19, y-4
            box = (offset+x//scale, y//scale, offset+(x+dx+scale-1)//scale, (y+dy+scale-1)//scale)
            check_face(data, w, box, scale, k == (3 if general else index))
        if not general:
            # Check the former central footer rule. The actual outer rail
            # and the graph controls are independent of this band.
            y = (1326 if pad else 1352)//scale
            # The recovered Chaos curl now extends left of the former x512
            # donor crop. Leave room only for that genuine corner layer.
            right = 583 if index == 0 and "waskilltree" in name else 396
            middle = rows(data, w, offset+396//scale, y-3, offset+fw-right//scale, y+12)
            assert not any(any(line[3::4]) for line in middle)
            assert not any(any(line[3::4]) for line in rows(data, w, offset, h-16//scale, offset+fw, h))
    if "waskilltree" in name:
        # The previously missing third of the lower-right corner contains
        # separate strands, including the curl about source x498.
        x = fw-19//scale-564//scale
        y = h-17//scale-564//scale
        right = x+188//scale
        lower = rows(data, w, x, y, right, h-17//scale)
        coverage = b"".join(lower)[3::4]
        if old:
            # Every added stroke lies behind and clear of the native graph.
            for j, line in enumerate(lower, y):
                a = 40+4*(w*j+x)
                b = a+len(line)
                original = old[a:b]
                for at in range(0, len(line), 4):
                    if original[at+3]:
                        assert original[at:at+4] == line[at:at+4]
                old[a:b] = line
        tail = coverage[-(124//scale)*(188//scale):]
        assert sum(v > 60 for v in tail) > 600//(scale*scale)
    if old:
        first = 40+4*w*band
        # Includes frame 1 Eldritch, frame 2 Demon, native graph and all
        # other class drawings. No class-specific control was re-sampled.
        assert old[first:] == data[first:], name


def control(name, data, old, head, pad, scale, states):
    fw, w, h, count = head[2], head[3], head[4], head[6]
    if "questlogtab" in name or "waypointstab" in name or "waypoints_tab" in name:
        assert states == ["selected", "normal"]
        no_jewel(data[40:])
        quest = "questlogtab" in name
        top, end = ((14, 108) if quest else (8, 108)) if pad else (0, 70 if quest else 63)
        for i in range(2):
            x = (w-fw)*i
            box = (x+2//scale, top//scale, x+fw-2//scale, (end+scale-1)//scale)
            check_face(data, w, box, scale, i == 0)
            tail = rows(data, w, x, (end+scale-1)//scale+3, x+fw, h)
            assert not any(any(line[3::4]) for line in tail)
    elif "hoverimages/" in name or "dialogue_red" in name:
        assert states == (["focus"] if "hoverimages/" in name else ["normal", "pressed", "disabled", "hover"])
        if old:
            assert data[43::4] == old[43::4]
    elif "waypoint" in name:
        for idx, state in enumerate(states):
            x = round((w-fw)*idx/max(count-1, 1))
            edge = x+(172 if pad else 166)//scale
            markers = rows(data, w, x, 0, edge, h)
            if state.startswith("selected"):
                colors = b"".join(markers)
                assert sum(b > r+45 and a > 100 for b, r, a in zip(colors[2::4], colors[::4], colors[3::4])) > 80
            if old:
                assert markers == rows(old, w, x, 0, edge, h)
                assert rows(data, w, x, h-7//scale, x+fw, h) == rows(old, w, x, h-7//scale, x+fw, h)
                if state in ("normal", "disabled"):
                    assert rows(data, w, x, 0, x+fw, h) == rows(old, w, x, 0, x+fw, h)
    elif states == ["narrative"] and old:
        left, top, right, bottom = (149, 826, 1649, 1394) if pad else (175, 801, 948, 1368)
        margin = 3 if scale == 2 else 0
        for j in range(top//scale-margin, (bottom+scale-1)//scale+margin):
            a = 40+4*(w*j+left//scale-margin)
            b = 40+4*(w*j+(right+scale-1)//scale+margin)
            old[a:b] = data[a:b]
        assert old == data


def layouts(path):
    for pad in (False, True):
        folder = LAY/("controller" if pad else "")
        for expansion in (False, True):
            name = "questlogpanelexpansionhd.json" if expansion else "questlogpaneloriginalhd.json"
            source = jsonc(path(folder/name))
            parts = {node["name"]: node for node in source["children"]}
            n = 4+expansion
            tabs = parts["Tabs"]["fields"]
            counts = [sum(k["type"] == "QuestLogButtonWidget" for k in parts[f"Tab{i}"]["children"])
                      for i in range(n)]
            assert counts == [6, 6, 6, 3]+[6]*expansion
            if expansion or not pad:
                assert tabs["activeFrames"] == [0]*n and tabs["inactiveFrames"] == [1]*n
                assert tabs["textStrings"] == ["I", "II", "III", "IV", "V"][:n]
            if not expansion:
                title = parts["ShortDescription"]["fields"]["rect"]
                long = parts["LongDescription"]["fields"]
                if pad:
                    assert title == dict(x=175, y=850, width=1442, height=87)
                    assert long["rect"] == dict(x=180, y=992, width=1442, height=378)
                    assert title["y"]+title["height"] < 954 < 974 < long["rect"]["y"]
                    assert long["rect"]["y"]+long["rect"]["height"]+16 == 1386 < 1394
                else:
                    assert long["style"]["options"]["lineWrap"]
                    assert parts["Speech"]["fields"]["onClickMessage"] == "QuestLogPanelMessage:PlayDialogue"
                    assert tabs["onSwitchTabMessage"] == "QuestLogPanelMessage:SelectTab"
        skills = jsonc(path(folder/"skillstreepanelhd.json"))
        assert len(skills["fields"]["skillBackgroundFile"]) == 8
        assert skills["fields"]["skillBackgroundFile"][-1].lower().endswith("waskilltree")
        if not pad:
            assert skills["fields"]["textTab0"][-1] == "@SkillCategoryWa3"


def verify(root, before=None):
    root = Path(root)
    before = Path(before) if before else None

    def path(rel):
        return root/rel if (root/rel).exists() or not before else before/rel

    report = json.loads((root/REPORT).read_bytes())
    # Sparse Pass 6 builds precede the final background cleanup.
    if (root / RECEIPT).exists():
        apply_trim(root, report["preserved"], skills_only=True)
    for rel, expected in report["preserved"].items():
        assert sha256(path(rel).read_bytes()).hexdigest() == expected, rel
    assert len(report["files"]) == 77 and len(report["preserved"]) == 37
    changed = 0
    for rel, info in report["files"].items():
        current = root/rel if info["changed"] else path(rel)
        raw = current.read_bytes()
        assert sha256(raw).hexdigest() == info["sha256"], rel
        changed += int(info["changed"])
        old = bytearray((before/rel).read_bytes()) if before else None
        if old:
            assert sha256(old).hexdigest() == info["source"]
        if Path(rel) == PAD_QUEST:
            if old:
                assert raw == old.replace(b'"x": 180, "y": 1020,', b'"x": 180, "y": 992,')
            continue
        head = HEADER.unpack_from(raw)
        assert head[:2] == (b"SpA1", 31) and len(raw) == 40+4*head[3]*head[4]
        assert head[1:] == tuple(info["header"]) and len(info["states"]) == head[6]
        if old:
            assert raw[:40] == old[:40]
        pad = "/controller/" in rel or "/pad_questlog" in rel
        scale = 2 if rel.endswith(EXT[1]) else 1
        if "skilltree" in rel:
            skill(rel, raw, old, head, pad, scale)
        else:
            control(rel, raw, old, head, pad, scale, info["states"])
    assert changed == 73
    for s, suffix in enumerate(EXT, 1):
        parent = UI/"panel/pd2rx/lightning"
        cover = path(parent/("quest_log_qlpanelcover"+suffix)).read_bytes()
        quest = path(parent/("quest_red"+suffix)).read_bytes()
        width, height = HEADER.unpack_from(cover)[3:5]
        x, y = 64//s, 496//s
        assert b"".join(rows(quest, HEADER.unpack_from(quest)[3], x, y, x+width, y+height)) == cover[40:]
    layouts(path)
    return "Pass 6 skills, quest log and waypoints passed (96 branch variants, 2 General, 16 Act sheets)."


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path.cwd())
    parser.add_argument("--before", type=Path)
    args = parser.parse_args()
    print(verify(args.root, args.before))
