"""The offline half of the recorder: tree skills, scene records, fingerprints and the list command."""
from __future__ import annotations

import csv
import hashlib
import json
import re
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SCENES = HERE / "scenes"
TEMPLATES = SCENES / "templates"
EXCEL = "files/data/global/excel"
CLIPS = "files/data/hd/global/ui" + "/panel/pd2rx/skillpreviews"  # made by the first recorded clip
MAX_FRAMES = 40
TABLES = ("skills.txt", "missiles.txt", "skilldesc.txt")  # what `Tables` reads
# Columns of missiles.txt that name another missile: ExplosionMissile, SubMissile1, CltHitSubMissile4 and so on.
SUB_MISSILE = re.compile(r"(ExplosionMissile|(Clt)?(Hit)?SubMissile\d)$")


def table(root: Path, name: str) -> list[dict]:
    with open(root / EXCEL / name, encoding="utf-8", errors="replace", newline="") as handle:
        return list(csv.DictReader(handle, delimiter="\t", quoting=csv.QUOTE_NONE))


class Tables:
    def __init__(self, root: Path = ROOT):
        self.skills, missiles, descriptions = (table(root, name) for name in TABLES)
        self.missiles = {row["Missile"]: row for row in missiles if row["Missile"]}
        pages = {row["skilldesc"] for row in descriptions if row.get("SkillPage") not in (None, "", "0")}
        # A tree skill: a class skill that the skill tree shows.
        self.tree = [row for row in self.skills if row["charclass"] and row["skilldesc"] in pages]

    def skill(self, name_or_id: str) -> dict:
        wanted = str(name_or_id).lower()
        for row in self.tree:
            if wanted in (row["*Id"], row["skill"].lower()):
                return row
        raise ValueError(f"not a tree skill: {name_or_id}")

    def missiles_of(self, skill: dict) -> dict[str, dict]:
        """Every missiles.txt row the skill names, and every row those name, by missile name."""
        waiting = [value for key, value in skill.items() if "missile" in key.lower() and value]
        found: dict[str, dict] = {}
        while waiting:
            name = waiting.pop()
            if name in found or name not in self.missiles:
                continue
            found[name] = self.missiles[name]
            waiting += [value for key, value in found[name].items() if SUB_MISSILE.match(key) and value]
        return found


def scene_path(skill_id: str, scenes: Path = SCENES) -> Path:
    return scenes / f"{skill_id}.json"


def merged(scene: dict, templates: Path = TEMPLATES) -> dict:
    """A scene over its `template`: the scene's keys win, and `cast` and `clip` merge key by key."""
    if "template" not in scene:
        return scene
    result = json.loads((templates / f"{scene['template']}.json").read_text(encoding="utf-8"))
    for key, value in scene.items():
        result[key] = {**result[key], **value} if key in ("cast", "clip") and key in result else value
    return result


def load_scene(path: Path) -> dict:
    scene = merged(json.loads(Path(path).read_text(encoding="utf-8")))
    missing = {"skill", "caster", "skill_icon", "setup", "monsters", "cast", "clip", "kills"} - scene.keys()
    if missing:
        raise ValueError(f"{path}: missing {', '.join(sorted(missing))}")
    if not 0 < scene["clip"]["frames"] <= MAX_FRAMES:
        raise ValueError(f"{path}: a clip has 1 to {MAX_FRAMES} frames")
    if not 0 <= scene["kills"] <= len(scene["monsters"]):
        raise ValueError(f"{path}: kills must be 0 to the number of monsters")
    return scene


def fingerprint(tables: Tables, scene: dict, caster: dict) -> str:
    """A hash of everything the clip was recorded from: the skill row, its missile rows, the scene and the caster."""
    skill = tables.skill(scene["skill"])
    filled = lambda row: {key: value for key, value in row.items() if value}  # noqa: E731  a new empty column is no change
    data = {
        "skill": filled(skill),
        "missiles": {name: filled(row) for name, row in tables.missiles_of(skill).items()},
        "scene": scene,
        "caster": caster,
    }
    return hashlib.sha256(json.dumps(data, sort_keys=True).encode("utf-8")).hexdigest()


def scene_fingerprint(tables: Tables, path: Path) -> str:
    scene = load_scene(path)
    caster = json.loads((HERE / scene["caster"]).read_text(encoding="utf-8"))
    return fingerprint(tables, scene, caster)


def report(tables: Tables, root: Path = ROOT, scenes: Path = SCENES) -> tuple[list[dict], list[dict]]:
    """(tree skills with no clip and no passive entry, skills whose clip is older than its data)."""
    missing, stale = [], []
    for row in tables.tree:
        clip = root / CLIPS / f"{row['*Id']}.sprite"
        if not (clip.is_file() and clip.with_name(f"{row['*Id']}.lowend.sprite").is_file()):
            if row["passive"] != "1":
                missing.append(row)
            continue
        scene = scene_path(row["*Id"], scenes)
        recorded = scene.with_suffix(".fingerprint")
        if not (scene.is_file() and recorded.is_file()
                and recorded.read_text(encoding="ascii").strip() == scene_fingerprint(tables, scene)):
            stale.append(row)
    return missing, stale
