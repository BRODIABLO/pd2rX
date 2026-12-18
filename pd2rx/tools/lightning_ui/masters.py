"""Resolve only the six Lightning overrides kept outside upstream stock inputs."""
from functools import lru_cache
import json
from pathlib import Path


@lru_cache
def overrides(root):
    return json.loads((root / "pd2rx/lightning-ui/masters.json").read_bytes())


def source(root, relative):
    key = Path(relative).as_posix()
    data = key.removeprefix("files/data/")
    if data != key and data in overrides(root):
        return root / "pd2rx/lightning-ui/masters" / data
    return root / relative
