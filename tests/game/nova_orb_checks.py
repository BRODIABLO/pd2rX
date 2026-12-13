"""Observe Thunder Storm's client sub-missile ring in the running game."""

from game_checks import check

from runtime_observations import missile_bursts


@check("thunder-storm-nova", tags=["nova-orb", "game"])
def thunder_storm_nova(ctx):
    """Each Thunder Storm bolt hit leaves a 64-missile client ring."""
    # PD2 cHitPar1 is empty, so hit function 4 emits one missile in each of 64 directions.
    # See docs/research/skills/nova-orb-hits.md.
    sizes = missile_bursts(ctx, "thunderstormnova", 20, cast=True)
    assert sizes and all(n == 64 for n in sizes), f"nova rings {sizes}, expected 64 missiles per strike"
    return f"{len(sizes)} strike(s), 64 thunderstormnova client missiles each"
