"""Read installed row IDs and observe new client missiles through the toolkit probe."""

import csv
from pathlib import Path

import unit_probe

REPO = Path(__file__).resolve().parents[2]


def installed_row_ids(ctx, table: str, *names: str) -> tuple[int, ...]:
    mod = Path(ctx.cfg.mod_dir(ctx.slot))
    path = mod / f"{ctx.cfg.mod_folder()}.mpq" / "data/global/excel" / f"{table}.txt"
    with path.open(encoding="latin-1", newline="") as stream:
        rows = csv.reader(stream, delimiter="\t", quoting=csv.QUOTE_NONE)
        next(rows)
        ids = {row[0]: index for index, row in enumerate(rows) if row and row[0] in names}
    missing = set(names) - ids.keys()
    assert not missing, f"{path}: missing installed rows {sorted(missing)}"
    return tuple(ids[name] for name in names)


class _NewMissiles:
    def __init__(self, probe):
        self.probe = probe
        self.before = set(probe.missiles())

    def missiles(self):
        return {unit: row for unit, row in self.probe.missiles().items() if unit not in self.before}


def missile_bursts(ctx, missile: str, seconds: float, *, cast: bool = False) -> list[int]:
    row, = installed_row_ids(ctx, "missiles", missile)
    ctx.ensure_running()
    with unit_probe.UnitProbe.for_slot(ctx.cfg, ctx.slot, owner=ctx.game.owner) as probe:
        fresh = _NewMissiles(probe)
        if cast:
            ctx.game.click(0.6, 0.45, "right")
        return unit_probe.bursts(fresh, row, seconds)


def check_single_cast(ctx, missile: str, expected: int) -> str:
    sizes = missile_bursts(ctx, missile, 3, cast=True)
    assert sizes == [expected], f"one cast of {missile} produced bursts {sizes}, expected [{expected}]"
    return f"one cast made {expected} {missile} client missile(s)"
