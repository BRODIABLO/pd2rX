# Uber Lilith

The unit at `hd/character/enemy/pd2rx_lilith.json` serves only `uberandariel` (707).
It uses the existing Andariel skeleton, state machine and variant table. The
campaign and map entries still resolve to `andariel`.

The mesh was generated from four reference views with Tripo HD 3.5, then
simplified and rigged in Blender. The four detail levels have 52,388, 52,388,
39,994 and 19,996 triangles. All four use 33 bone bindings. The normal and
albedo maps are 4096 square, and the ORM map is 2048 square.

## Reapply the model record after an upstream index conflict

Start with the merged index containing the other models. From the repository
root, with the pinned toolkit on PYTHONPATH, run the following Python code.
The installer generates the loader's model records separately. Keep the five
`pd2rx_lilith/` entries in `files/data/hd/texture_desc_cache.json` when merging.
Each thumbnail contains the five smallest mipmaps from its own texture (16x16
through 1x1). Refresh the matching descriptor if a texture changes.

```python
import json
from pathlib import Path
from assetkit.formats import model_lod_desc as lod

path = "data/hd/character/enemy/pd2rx_lilith/torso.model"
index = Path("files/data/hd/model_lod_desc.bin")
record = json.loads(Path("pd2rx/art/lilith/lod.json").read_text())
table = index.read_bytes()
if lod.records(table, path) is None:
    table = lod.add_own(table, {path: record})
    index.write_bytes(table)
assert json.loads(json.dumps(lod.records(table, path))) == record
```

## Live checks

In an isolated Hell game, compare [Andariel on the left and Lilith on the right](comparison.png).
With monster AI active, check the [front view](front.png), [melee lunge](melee.png)
and [poison volley](poison.png). These captures use the Blood Moor for visibility.
