"""Live core-rules installation, fault and counter checks. See README.md for slot setup."""

import re
import time

from check_helpers import plugin_log
from game_checks import check

from runtime_observations import REPO


def _status(ctx) -> str:
    assert ctx.game.is_running(), "the game is no longer running"
    return ctx.game.console_text("core-rules")


def _part(ctx, name: str) -> str:
    ctx.ensure_running()
    text = _status(ctx)
    match = re.search(rf"(?m)^.*?\b{name} (\d+/\d+ installed[^\r\n]*)", text)
    assert match, f"no {name} installation summary in the core-rules console reply: {text.strip()!r}"
    return match[1]


def _skill_registry() -> tuple[int, int, int]:
    """Count PD2R_SLOT, PD2R_RULE and PD2R_RULE_N install attempts from the current sources."""
    slots = rules = installs = 0
    for path in (REPO / "plugin/core-rules").rglob("*.cpp"):
        with path.open(encoding="utf-8") as source:
            for line in source:
                if line.startswith(("PD2R_SLOT(", "PD2R_RULE(", "PD2R_RULE_N(")):
                    is_slot = line.startswith("PD2R_SLOT(")
                    slots += is_slot
                    rules += not is_slot
                    if line.startswith("PD2R_RULE_N("):
                        installs += int(line.rsplit(",", 1)[1].strip().removesuffix(")"))
                    else:
                        installs += 1
    assert slots and rules, "the current sources must register skills slots and rules"
    return slots, rules, installs


@check("core-rules-loads", tags=["core-rules", "game"])
def core_rules_loads(ctx):
    """Every skills slot and rule in the source registry is installed in the running game."""
    line = _part(ctx, "skills")
    slots, rules, n = _skill_registry()
    expected = f"{n}/{n} installed ({slots} slots, {rules} rules); 0 partial, 0 failed"
    assert line == expected, f"skills: expected {expected!r}, got {line!r}; see `core-rules installs failed`"
    return f"skills {line}"


@check("items-installed", tags=["core-rules", "core-rules-p12", "core-rules-ir4", "core-rules-ir7"])
def items_installed(ctx):
    """The running plugin reports success for every item-rule install it attempted."""
    line = _part(ctx, "items")
    installed, expected = map(int, line.split()[0].split("/"))
    assert installed == expected > 0, f"items {line}"
    return f"items {line}"


@check("cube-installed", tags=["core-rules", "core-rules-ir6"])
def cube_installed(ctx):
    """The running plugin installed the cube executor hook."""
    line = _part(ctx, "cube")
    assert line.split()[0] == "1/1", f"cube {line}"
    return f"cube {line}"


def _counters(ctx, pattern: str) -> tuple[int, ...]:
    reply = _status(ctx)
    match = re.search(pattern, reply)
    assert match, f"missing counters matching {pattern!r} in the core-rules console reply: {reply.strip()!r}"
    return tuple(map(int, match.groups()))


@check("bash-knockback", tags=["core-rules-w10"])
def bash_knockback(ctx):
    """After at least 30 landed Bash hits, the knockback frequency is consistent with PD2's 50%."""
    hits, knockbacks = _counters(ctx, r"\bbash hits (\d+), knockbacks (\d+)\b")
    if hits < 30:
        ctx.skip(f"{hits} Bash hits so far, need 30 (Bash monsters, then run again)")
    rate = knockbacks / hits
    assert 0.3 <= rate <= 0.7, f"{knockbacks} knockbacks in {hits} hits ({rate:.0%}), PD2 knocks back 50%"
    return f"{knockbacks} knockbacks in {hits} hits ({rate:.0%})"


@check("desecrate-corpses-hide", tags=["core-rules-w13"])
def desecrate_corpses_hide(ctx):
    """After one observed cast and its expiry window, all five corpse-hide callbacks ran."""
    pattern = r"\bdesecrates (\d+), client \d+, corpses hidden (\d+)\b"
    casts_before, hidden_before = _counters(ctx, pattern)
    time.sleep(25)
    casts_after, hidden_after = _counters(ctx, pattern)
    delta = casts_after - casts_before
    if delta == 0:
        ctx.skip("no Desecrate cast observed (cast once as soon as the check starts)")
    assert delta == 1, f"expected one Desecrate cast, observed {delta}"
    hidden = hidden_after - hidden_before
    assert hidden == 5, f"one Desecrate cast expired {hidden} corpses, expected 5"
    return "one Desecrate cast, five corpse-hide callbacks"


@check("corruption-one-press", tags=["core-rules-ir6"])
def corruption_one_press(ctx):
    """A single transmute runs the second cube pass immediately after the corruption roll."""
    pattern = r"\bcorruption roll rows (\d+), one-press outcomes (\d+)\b"
    rolls_before, outcomes_before = _counters(ctx, pattern)
    time.sleep(10)
    rolls_after, outcomes_after = _counters(ctx, pattern)
    rolls, outcomes = rolls_after - rolls_before, outcomes_after - outcomes_before
    if (rolls, outcomes) == (0, 0):
        ctx.skip("no corruption transmute observed (press Transmute once while the check runs)")
    assert (rolls, outcomes) == (1, 1), f"one press must run one roll and one outcome, got {rolls} and {outcomes}"
    return "one corruption roll and one outcome pass after one transmute"


@check("core-rules-no-crash", tags=["core-rules", "game"])
def core_rules_no_crash(ctx):
    """The game is still running, with no new crash artifact or core-rules fault diagnostic."""
    new = ctx.game.new_crash_files(ctx.shared["crash_before"])
    assert not new, f"new crash files: {new}"
    assert ctx.game.is_running(), "the game stopped before the crash check"
    log = plugin_log(ctx, "core-rules", scope="mod")
    assert log, "no core-rules load record to check for faults"
    fault = re.search(r"core-rules: FAULT[^\n]*", log)
    assert fault is None, fault[0]
    return "game still running, no new crash artifact or core-rules fault"
