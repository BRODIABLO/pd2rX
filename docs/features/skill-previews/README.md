# Skill Previews

A Previews button on the skill tree opens a window: a class choice, then one scrolling page per class with every tree
skill in tree order (tabs left to right, then row, then column). Each skill shows its clip, or its icon when it has no
clip, then its name and the game's short description (BRODIABLO/Diablo#1806, spec BRODIABLO/Diablo#1805).

## Pages

`tools/skill_previews/generate.py` writes the layouts in `files/data/global/ui/layouts/skill-previews/` from
`skills.txt`, `skilldesc.txt`, the English skill strings and the clips on disk. Never edit them by hand. Run it again
after a clip is added or removed, or after a change to a tree skill's place, icon or short description. `--check`
(also run by `tools/tests/test_skill_previews.py`) fails on an out-of-date page, a missing sprite or a sprite whose size
does not match its header.

The window is plain `Panel` layouts opened by `PanelManager:OpenPanel` messages: no plugin. Mouse and keyboard only.

## Clips

A clip is `files/data/hd/global/ui/panel/pd2rx/skillpreviews/<*Id>.sprite` and its half-size twin
`<*Id>.lowend.sprite`, where `<*Id>` is the skill's row in `skills.txt`. Format: `SpA1` version 61 (BC3) strip of
400x224 frames, played at 12 frames per second, at most 40 frames (a strip is at most 16384 pixels wide).
