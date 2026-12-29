"""The live half of the recorder: open a test slot, play each scene, capture it and always give the slot back.

The slot tools are Diablo's `live_slot.py`, its `slot_owner.py` and its pinned toolkit's `game_ctl.py`; they are
called from the Diablo checkout the caller names, never copied here. Every input and capture goes through
`slot_owner.OwnedGame`, which refuses a slot whose lock this run does not hold.
"""
from __future__ import annotations

import hashlib
import json
import os
import re
import subprocess
import sys
import threading
import time
from pathlib import Path

import preview_capture
import preview_catalog as catalog
import preview_sprite as sprite

ZOMBIE = 941  # monstats row: a zombie that drops no loot
AREA = 42  # Dry Hills
TOWNS = (1, 40, 75, 103, 109)
CROP = (504, 120, 1144, 478)  # of the 1280x720 client: the scene without HUD, overlay or plugin buttons
MAP_SEED = 1807  # one map for every recording, so a scene meets the same ground again
SAVE_AND_EXIT = (0.5, 0.44)  # in the Esc menu of a running game
ASSERTION = "ASSERTION - a game check failed"  # in the loader's log
# Laid for the run and removed by `live_slot.py close`: no damage numbers, MapSense's seed picker on MAP_SEED, and no
# loot filter. Its beams and glows on dropped items assert when a game ends (translation.cpp:288, BRODIABLO/Diablo#1331).
CONFIGS = {
    "d2rloader/config/loot-filter.toml":
        "[loot-filter]\nenabled = false\nauto_show_items_on_join = false\nalt_pickup_override = false\n"
        "light_beams = false\nlight_glows = false\nminimap_icons = false\ndrop_sounds = false\n",
    "d2rloader/config/ruffneckk-floating-damage.toml": "[general]\nenabled = false\n",
    "d2rloader/config/map-seed-selector.toml":
        f'config_version = 1\nselected_seed = "preview"\n\n[[seeds]]\nname = "preview"\nseed = {MAP_SEED}\n',
}
# The clips are dark, and since pd2rX's zone darkness Dry Hills is lit like day (BRODIABLO/Diablo#1865). A run also gets
# the checkout's level table with that one level dark, and the checkout's lighting file that the dark level then shows
# (Dry Hills uses the Act 2 town's files) with the values of the look the first clips were recorded in: before the zone
# darkness, the plugin's day and night showed the old `act2_town_day.json` there.
LEVELS = "d2rloader/horror-night/levels.tsv"
LOOK = "data/hd/env/vis/act2_town_dawn2.json"


def _xyz(x: float, y: float, z: float, **w: float) -> dict:
    return {"x": x, "y": y, "z": z, **w}


LOOK_VALUES = {  # by component name
    "component_visualdata": {
        "iblIntensity": 0.12, "keyLightShadowPitchDeg": 45, "characterShadowDarkness": 0.9,
        "characterShadowOrientation": _xyz(0.420583248, 0.0888337, -0.0414238349, w=0.9019437),
        "playerUnitLightDistanceScaler": 0.86645, "unitLightPower": 1500,
        "depthFogColor": _xyz(0.8156863, 0.8156863, 0.654902), "depthFogDensity": 0.675,
        "heightFogColor": _xyz(0.8156863, 0.8156863, 0.654902), "heightFogDensity": 1,
    },
    "component_directionallight1": {"color": _xyz(0.9372549, 0.9333333, 0.6941177), "power": 2},
    "component_transform1": {"orientation": _xyz(-0.378458083, 0.313054949, -0.137747481, w=-0.8601114)},
    "monster_fill_light_components_DirectionalLightDefinitionComponent": {"power": 90},
    "monster_back_light_components_DirectionalLightDefinitionComponent": {"power": 12},
}


class RecordError(Exception):
    pass


class Asserted(RecordError):
    """The game shows an assertion dialog: nothing more can run on this slot."""


def dark_levels(text: str) -> str:
    """The level table `text` with Dry Hills fully dark, and every other line as it was."""
    lines = text.split("\n")
    column = next(line for line in lines if line.startswith("level\t")).rstrip("\r").split("\t").index("dark")
    for number, line in enumerate(lines):
        fields = line.split("\t")
        if fields[0] == str(AREA):
            fields[column] = "100"
            lines[number] = "\t".join(fields)
            return "\n".join(lines)
    raise RecordError(f"{LEVELS} has no level {AREA}")


def old_look(text: str) -> str:
    """The lighting file `text` with `LOOK_VALUES` set."""
    found = set()

    def set_values(node: dict) -> dict:
        values = LOOK_VALUES.get(node.get("name"), {})
        if values and values.keys() <= node.keys():
            node.update(values)
            found.add(node["name"])
        return node

    look = json.loads(text, object_hook=set_values)
    if found != LOOK_VALUES.keys():
        raise RecordError(f"{LOOK} lacks {', '.join(sorted(LOOK_VALUES.keys() - found))}")
    return json.dumps(look, indent=2)


def overlays_of(root: Path = catalog.ROOT) -> dict[str, str]:
    """Every file laid for a run, as its path in the slot's mod folder and its text."""
    levels = (root / catalog.EXCEL / LEVELS).read_bytes().decode("utf-8")
    look = (root / "files" / LOOK).read_text(encoding="utf-8-sig")
    return {**CONFIGS, f"pd2rX.mpq/data/global/excel/{LEVELS}": dark_levels(levels),
            f"pd2rX.mpq/{LOOK}": old_look(look)}


class Game:
    """The game of one open slot, through Diablo's slot_owner: the toolkit's game, behind the slot's lock."""

    def __init__(self, slot_owner, config, slot: int, owner: str):
        self.ctl = slot_owner.OwnedGame(config, slot, owner=owner, log=lambda *_: None)
        self.ctl.need_window()  # fail at once when the slot is not this run's or has no game
        self.log = Path(config.mod_dir(slot)) / "d2rloader" / "logs" / "test-harness.log"
        self.loader_log = self.log.parents[4] / "d2rloader" / "logs" / "d2rloader.log"

    def check(self) -> None:
        try:
            text = self.loader_log.read_text(encoding="utf-8", errors="replace")
        except OSError:
            return
        if ASSERTION in text:
            message = re.search(r"Message : (.*?)\s*\|", text[text.index(ASSERTION):])
            raise Asserted(f"the loader log shows ASSERTION: {message[1] if message else self.loader_log}")

    def console(self, command: str) -> None:
        self.check()
        self.ctl.console(command)
        time.sleep(0.25)

    def record(self, window: int, seconds: float) -> tuple[list, list[float]]:
        """Capture `window` for `seconds`; refused, and the frames dropped, when the slot is not this run's. The caller
        looks the window up before the cast clock starts: the lookup takes most of a frame."""
        self.ctl.require_lock()
        frames = preview_capture.record(window, seconds)
        self.ctl.require_lock()  # the slot may have changed hands during the capture
        return frames

    def new_lines(self, offset: int) -> str:
        with open(self.log, "rb") as handle:
            handle.seek(offset)
            return handle.read().decode("utf-8", "replace")

    def ask(self, command: str, done: str, timeout: float = 30.0) -> str:
        """Send `command` until the harness logs a line matching `done`; the new log text."""
        end = time.monotonic() + timeout
        while True:
            offset = self.log.stat().st_size
            self.console(command)
            time.sleep(0.4)
            text = self.new_lines(offset)
            if re.search(done, text):
                return text
            if time.monotonic() > end:
                raise RecordError(f"{command!r} never logged {done!r}")
            time.sleep(1)

    def position(self, command: str = "state 0") -> tuple[int, int]:
        text = self.ask(command, r"state: game=running.* position=\d")
        return tuple(map(int, re.search(r" position=(\d+),(\d+)", text).groups()))

    def monsters(self, kind: int = ZOMBIE) -> list[dict]:
        text = self.ask("state 60 50", r"targets: listed=")
        found = re.findall(rf"target: kind=monster class={kind} unit=(\d+) position=(\d+),(\d+) ", text)
        return [{"unit": int(unit), "position": (int(x), int(y))} for unit, x, y in found]


def screen(offset: tuple[int, int]) -> tuple[float, float]:
    """Window fractions of the ground `offset` subtiles from the caster, who stays at the middle of the picture."""
    dx, dy = offset
    return 0.5 + 0.015 * (dx - dy), 0.42 + 0.0153 * (dx + dy)


def enter(game: Game, first: bool) -> None:
    """A clean game from the character screen. A later scene first waits for the last one's effects to end and leaves
    by Save and Exit: Recreate Game has asserted on a game with effects (BRODIABLO/Diablo#1331)."""
    game.check()
    if not first:
        time.sleep(2)
        game.ctl.key("esc")
        time.sleep(1)
        game.ctl.click(*SAVE_AND_EXIT)
        time.sleep(7)
        game.check()
    game.ctl.key("enter")  # Play, with the one staged character
    time.sleep(3)
    game.ctl.click(0.5, 0.42)  # Normal
    time.sleep(8)
    game.check()
    game.ask("state 0", rf" level=({'|'.join(map(str, TOWNS))}) ", timeout=90)
    time.sleep(3)


def schedule(scene: dict, offsets: list = ()) -> list[tuple]:
    """Every click of the scene as (seconds after the cast begins, button, offset or "centre", hold), in time order.

    `cast` is the skill's click and `then` adds others, such as a melee swing after an enchant. `at` is "centre", an
    offset, a list of offsets used in turn, or "each": the spawned monsters' own `offsets`, in turn.
    """
    clicks = []
    for step in (scene["cast"], *scene.get("then", ())):
        at = [list(offset) for offset in offsets] if step["at"] == "each" else step["at"]
        points = at if isinstance(at, list) and at and isinstance(at[0], list) else [at]
        for index in range(step.get("times", 1)):
            clicks.append((step.get("after", 0.0) + index * step.get("gap", 1.0), step.get("button", "right"),
                           points[index % len(points)], step.get("hold", 0.1)))
    return sorted(clicks, key=lambda click: click[0])


def play(game: Game, scene: dict, first: bool) -> tuple[list, int]:
    """Set the scene, cast and capture: (the clip's frames, how many monsters died inside them)."""
    enter(game, first)
    game.ctl.click(0.537, 0.963)  # the right skill button opens the skill picker
    time.sleep(1)
    game.ctl.click(*scene["skill_icon"])
    time.sleep(0.5)
    for command in ("cheat savecheatitems 1", "god 1", "cheat easykill 0", "cheat monfreeze 1", f"goto {AREA}"):
        game.console(command)
    game.ask("state 0", rf" level={AREA} ")
    time.sleep(2)
    arrival = game.position()
    dx, dy = scene.get("warp", (0, 0))
    game.console(f"warp {arrival[0] + dx} {arrival[1] + dy}")
    time.sleep(3)
    caster = game.position()
    for command in scene["setup"]:
        game.console(command)
    kind = scene.get("monster", ZOMBIE)
    for mx, my in scene["monsters"]:
        game.console(f"cheat mspawn {kind},1 @ {caster[0] + mx},{caster[1] + my}")
        time.sleep(0.3)
    time.sleep(2)
    monsters = game.monsters(kind)
    if len(monsters) != len(scene["monsters"]):
        raise RecordError(f"{len(monsters)} of {len(scene['monsters'])} monsters spawned")
    print("caster", caster, "monsters", [(m["position"][0] - caster[0], m["position"][1] - caster[1]) for m in monsters])
    offsets = [(m["position"][0] - caster[0], m["position"][1] - caster[1]) for m in monsters]
    clicks = schedule(scene, offsets)
    centre = None
    if offsets:  # the monster whose farthest neighbour is closest: one splash then reaches them all
        centre = min(offsets, key=lambda a: max((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2 for b in offsets))
    game.console("events deaths on")
    offset = game.log.stat().st_size
    game.console("cheat monfreeze 0")
    casts: list[float] = []
    errors: list[Exception] = []

    def cast(begin: float) -> None:
        try:
            for after, button, at, hold in clicks:
                time.sleep(max(0.0, begin + 0.3 + after - time.perf_counter()))
                casts.append(time.perf_counter() - begin)
                game.ctl.click(*screen(centre if at == "centre" else at), button, hold=hold)
                game.ctl.click(*screen((0, 0)), move_only=True)  # a cursor left on the waypoint would show its label
        except Exception as error:  # a refused click must stop the run, not end this thread unseen
            errors.append(error)

    clip = scene["clip"]
    last_click = 0.3 + max(after + hold for after, _, _, hold in clicks)
    seconds = max(last_click + 0.2, 0.3 + clip["start"] + clip["frames"] / sprite.FPS + 0.1)
    window = game.ctl.need_window()
    wall, begin = time.time(), time.perf_counter()
    thread = threading.Thread(target=cast, args=(begin,))
    thread.start()
    try:
        frames, times = game.record(window, seconds)
    finally:
        thread.join()
    game.check()  # first: a click that failed because the game asserted is reported as Asserted
    if errors:
        raise errors[0]
    log = game.new_lines(offset)
    game.console("events off")
    start = casts[0] + clip["start"]
    died = deaths(log, {monster["unit"] for monster in monsters}, wall + start, wall + start + clip["frames"] / sprite.FPS)
    return cut(frames, times, start, clip["frames"]), died


def deaths(log: str, units: set[int], begin: float, end: float) -> int:
    """How many of `units` the harness log has dying between `begin` and `end`, both in seconds since the epoch."""
    found = re.findall(r"^\[([\d-]+ [\d:]+)\.(\d+)\].* type=death unit=monster:(\d+) ", log, re.MULTILINE)
    return len(units & {int(unit) for stamp, millis, unit in found
                        if begin <= time.mktime(time.strptime(stamp, "%Y-%m-%d %H:%M:%S")) + int(millis) / 1000 <= end})


def cut(frames: list, times: list[float], start: float, count: int) -> list:
    """`count` frames at 12 a second from `start` seconds, cropped and scaled to the clip's size."""
    from PIL import Image

    left, top, right, bottom = CROP
    picked = []
    for index in range(count):
        wanted = start + index / sprite.FPS
        nearest = min(range(len(times)), key=lambda i: abs(times[i] - wanted))
        picked.append(Image.fromarray(frames[nearest][top:bottom, left:right]).resize(sprite.SIZE, Image.LANCZOS))
    return picked


def live_slot(diablo: Path, *arguments: str) -> tuple[int, str]:
    """Run Diablo's live_slot.py, showing its lines as they come (an open can wait ten minutes for a slot)."""
    command = ["py", "-3.12", "-B", "-u", str(diablo / "tools" / "agent-workflow" / "live_slot.py"), *arguments]
    lines = []
    with subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8",
                          errors="replace", cwd=diablo) as process:
        for line in process.stdout:
            lines.append(line)
            print(line, end="", flush=True)
    return process.returncode, "".join(lines)


def open_slot(diablo: Path, out: Path, owner: str, slot: int | None, ref: str, caster: str,
              after_crash: str | None = None) -> tuple:
    """`live_slot.py open`; (slot_owner module, testing config, slot). A refused open leaves nothing to close."""
    arguments = ["open", "--owner", owner, "--out", str(out), "--ref", ref,
                 "--character", str(catalog.HERE / caster)]
    arguments += ["--slot", str(slot)] if slot else ["--first-free"]
    arguments += ["--after-crash", after_crash] if after_crash else []
    overlays = out.parent / f"{out.name}-configs"
    overlays.mkdir(parents=True, exist_ok=True)
    for target, text in overlays_of().items():
        source = overlays / Path(target).name
        source.write_bytes(text.encode("utf-8"))
        arguments += ["--candidate", f"{target}={source}@{hashlib.sha256(text.encode('utf-8')).hexdigest()}"]
    code, output = live_slot(diablo, *arguments)
    if code:
        raise RecordError(f"live_slot.py open refused (exit {code})")
    values = dict(re.findall(r"^(MODKIT_\w+)=(.+?)\s*$", output, re.MULTILINE))
    try:
        os.environ.update(values)
        sys.path[:0] = [str(diablo / "tools" / "agent-workflow")]
        import slot_owner  # puts the pinned toolkit on sys.path
        import testing_config

        return slot_owner, testing_config.load(), int(values["MODKIT_SLOT"])
    except BaseException:
        live_slot(diablo, "close", "--owner", owner)
        raise


def record(tables: catalog.Tables, scenes: list[Path], diablo: Path, out: Path, ref: str, slot: int | None = None,
           dest: Path | None = None, after_crash: str | None = None) -> None:
    """Record every scene file in `scenes` on one slot per caster, and give each slot back however the run ends."""
    by_caster: dict[str, list[Path]] = {}
    for path in scenes:
        by_caster.setdefault(catalog.load_scene(path)["caster"], []).append(path)
    failures = []
    for index, (caster, paths) in enumerate(by_caster.items()):
        run = out if len(by_caster) == 1 else out / str(index)
        owner = f"skill-preview-{os.getpid()}-{index}"
        slot_owner, config, taken = open_slot(diablo, run, owner, slot, ref, caster, after_crash)
        try:
            game = Game(slot_owner, config, taken, owner)
            for number, path in enumerate(paths):
                scene = catalog.load_scene(path)
                skill = tables.skill(scene["skill"])
                began = time.monotonic()
                try:
                    frames, died = play(game, scene, first=number == 0)
                except Asserted as error:
                    failures.append(f"{scene['skill']}: {error}; {len(paths) - number} scenes not recorded")
                    print("STOP", failures[-1], flush=True)
                    live_slot(diablo, "assertion-exit", "--slot", str(taken), "--owner", owner)
                    raise RecordError("; ".join(failures)) from None
                except RecordError as error:
                    failures.append(f"{scene['skill']}: {error}")
                    print("FAIL", failures[-1], flush=True)
                    continue
                gif = run / f"{skill['*Id']}.gif"
                frames[0].save(gif, save_all=True, append_images=frames[1:], duration=1000 // sprite.FPS, loop=0)
                if died < scene["kills"]:
                    failures.append(f"{scene['skill']}: {died} of {scene['kills']} monsters died in the clip ({gif})")
                    print("FAIL", failures[-1], flush=True)
                    continue
                folder = dest or catalog.ROOT / catalog.CLIPS
                size = sprite.write(folder / f"{skill['*Id']}.sprite", frames)
                recorded = (dest / f"{skill['*Id']}.fingerprint") if dest else path.with_suffix(".fingerprint")
                recorded.write_text(catalog.scene_fingerprint(tables, path) + "\n", encoding="ascii", newline="\n")
                print(f"recorded {scene['skill']}: {len(frames)} frames, {died} monsters died, "
                      f"{size / 1e6:.2f} MB in {folder}, {time.monotonic() - began:.0f}s; preview {gif}", flush=True)
        except slot_owner.game_ctl.GameCtlError as error:  # OwnedGame's refusal, or a game that is gone
            failures.append(str(error))
            print("STOP", error, flush=True)
        finally:
            code, _ = live_slot(diablo, "close", "--owner", owner)
            if code:
                failures.append(f"live_slot.py close exit {code}: see {run / 'receipt.json'}")
    if failures:
        raise RecordError("; ".join(failures))


def built_ref(ref: str | None = None, root: Path = catalog.ROOT) -> str:
    """The commit the slot builds: the clip must show the data the fingerprint is taken from."""
    def git(*arguments: str) -> str:
        done = subprocess.run(["git", "-C", str(root), *arguments], capture_output=True, text=True)
        if done.returncode:
            raise RecordError(f"git {' '.join(arguments)}: {done.stderr.strip()}")
        return done.stdout.strip()

    if ref is None:
        if git("status", "--porcelain", "--", "files/data", "plugin"):
            raise RecordError("files/data or plugin has uncommitted changes: commit them, or name a commit with --ref")
        return git("rev-parse", "HEAD")
    commit = git("rev-parse", "--verify", f"{ref}^{{commit}}")
    # The fingerprint reads these tables from this checkout, so they must be the ones the slot builds.
    tables = [f"{catalog.EXCEL}/{name}" for name in catalog.TABLES]
    if git("diff", "--name-only", commit, "--", *tables):
        raise RecordError(f"--ref {ref}: its skill tables differ from this checkout's; record from a checkout of it")
    return commit


def default_out(diablo: Path) -> Path:
    return diablo / "analysis-cache" / "skill-previews" / time.strftime("%Y%m%d-%H%M%S")
