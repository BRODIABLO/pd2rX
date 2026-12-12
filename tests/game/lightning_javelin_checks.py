"""Observe the client projectiles for Lightning Bolt and Lightning Fury in the running game."""

from game_checks import check

from runtime_observations import check_single_cast


@check("lightning-bolt", tags=["lightning-bolt", "game"])
def lightning_bolt(ctx):
    """One Lightning Bolt cast throws one lightningjavelin (PD2's cltmissilea)."""
    return check_single_cast(ctx, "lightningjavelin", 1)


@check("lightning-fury", tags=["lightning-fury", "game"])
def lightning_fury(ctx):
    """One Lightning Fury cast throws one lightningfury (PD2's cltmissilea)."""
    return check_single_cast(ctx, "lightningfury", 1)
