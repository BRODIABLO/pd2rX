"""Live core-rules skill effects observed through the client unit table."""

import time

import unit_probe
from game_checks import check

from runtime_observations import check_single_cast, installed_row_ids, missile_bursts


@check("split-throw-client-cast", tags=["split-throw"])
def split_throw_client_cast(ctx):
    """At skill level 10, one Split Throw with a throwing axe creates five client axes."""
    # PD2 calc1: par1 + min(lvl / 5, par2), with Param1 3 and Param2 4.
    return check_single_cast(ctx, "splitthrowaxe", 5)


@check("double-throw-client-cast", tags=["double-throw"])
def double_throw_client_cast(ctx):
    """One Double Throw with a throwing axe creates one client axe."""
    return check_single_cast(ctx, "doublethrowaxe", 1)


@check("combustion-cast", tags=["core-rules-w27"])
def combustion_cast(ctx):
    """One Combustion cast creates the 32 client missiles specified by PD2's calc2."""
    return check_single_cast(ctx, "combustion", 32)


@check("valkyrie-power-strike", tags=["core-rules-w6"])
def valkyrie_power_strike(ctx):
    """The client draws a Valkyrie's Power Strike even though she is not the local player."""
    sizes = missile_bursts(ctx, "powerstrikenova1valk", 30)
    assert sizes, "no new Valkyrie Power Strike missile in 30 s (summon her next to monsters)"
    return f"{len(sizes)} Valkyrie strike(s) drawn, {sizes[0]} missile(s) in the first"


@check("golem-count", tags=["core-rules-w14"])
def golem_count(ctx):
    """At base Golem Mastery 10, Clay, Blood and Fire Golems share a limit of three."""
    rows = set(installed_row_ids(ctx, "monstats", "claygolem", "bloodgolem", "firegolem"))
    limit = 3  # PD2 petmax = 1 + Golem Mastery blvl / 5, with no extra_golem
    ctx.ensure_running()
    seen, most = set(), 0
    with unit_probe.UnitProbe.for_slot(ctx.cfg, ctx.slot, owner=ctx.game.owner) as probe:
        end = time.monotonic() + 30
        while time.monotonic() < end:
            alive = {unit for unit, row in probe.units(unit_probe.MONSTER).items() if row in rows}
            seen.update(alive)
            most = max(most, len(alive))
            time.sleep(0.05)
    if len(seen) <= limit:
        ctx.skip(f"{len(seen)} distinct golems in 30 s, need {limit + 1} (summon four while this runs)")
    assert most == limit, f"{most} golems at once after observing {len(seen)} golems, PD2 keeps {limit}"
    return f"{len(seen)} distinct golems, at most {most} at once"
