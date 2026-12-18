"""Stage the standard Lightning UI in modkit output before release packaging."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory

import cinder
from masters import overrides, source


def standard_jobs(root):
    folder = root / "pd2rx/lightning-ui"
    jobs = json.loads((folder / "cinder/frames.json").read_bytes())["panels"]
    thin = json.loads((folder / "thin.json").read_bytes())["inputs"]
    return {key: job for key, job in jobs.items() if cinder.PREFIX + key not in thin}


def verify(root, data):
    expected = {name: row["after"] for name, row in overrides(root).items()}
    frames = standard_jobs(root)
    if len(frames) != 108 or len(expected) != 6:
        raise ValueError("Incomplete standard Lightning inventory")
    # The Cube is both a stock override and a framed panel.
    expected.update({"hd/global/ui/" + key: job["after"] for key, job in frames.items()})
    for name, sha in expected.items():
        if cinder.digest((data / name).read_bytes()) != sha:
            raise ValueError(f"Packaged Lightning asset changed: {name}")
    print(f"Verified {len(frames)} Bronze frames and {len(expected)-len(frames)} other overrides")


def stage(root, data):
    if data.resolve() == (root / "files/data").resolve():
        raise ValueError("Refusing to modify source assets")
    changes = {}
    for name, row in overrides(root).items():
        target = data / name
        prior = cinder.digest(target.read_bytes()) if target.exists() else None
        if prior != row["before"]:
            raise ValueError(f"Unexpected stock input: {name}")
        master = source(root, Path("files/data") / name)
        if cinder.digest(master.read_bytes()) != row["after"]:
            raise ValueError(f"Lightning master changed: {name}")
        changes[name] = master

    merged = {}
    for key, job in standard_jobs(root).items():
        name = "hd/global/ui/" + key
        merged[cinder.PREFIX + key] = (changes.get(name, data / name), job["before"])
    # Prepare every file before publishing any. Replace files so modkit hard
    # links cannot propagate changes back into the source checkout.
    with TemporaryDirectory(dir=data.parent) as tmp:
        scratch = Path(tmp)
        cinder.compose(root, merged, scratch / "frames", standard=True)
        for dest, (path, _) in merged.items():
            changes[dest.removeprefix("pd2rX.mpq/data/")] = path
        for name, path in changes.items():
            target = data / name
            target.parent.mkdir(parents=True, exist_ok=True)
            staged = scratch / "asset"
            staged.write_bytes(path.read_bytes())
            staged.replace(target)
    verify(root, data)


if __name__ == "__main__":
    checkout = Path(__file__).resolve().parents[3]
    stage(checkout, checkout / "out/data")
