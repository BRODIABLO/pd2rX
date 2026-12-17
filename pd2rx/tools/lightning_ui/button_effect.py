"""Pass 3 button material derived from the deployed Lightning Skill Tree.

For a plain button face use skills_quests.tab(size, selected) over the parent's
stone. For glyphs and existing faces use transfer on the corresponding native
frame. No hit regions, focus masks, alpha silhouettes or state indices change.
"""
import numpy as np
from PIL import Image


# Verified against the class-page layers and SkillsTreePanel.hoverButtonTint.
SELECTED = (160, 113, 56, 29)
INACTIVE = (0, 0, 0, 88)
HOVER = (1.5, 1.447, 1.335)
# Median per-channel pressed to normal ratio across 259 nonempty icon pairs
# on the eight HD skillButtonFile atlases. Only those sheets use even/odd.
PRESS = (.86949123, .87440586, .88546705)


def transfer(im, state):
    """Adapt the skill material response to a single already mapped frame.

    S is for a selected native glyph or a shaped standalone state. On an
    already plated selected tab, use H or P alone for its transient states.
    """
    if state not in ("N", "H", "P", "D", "S", "SH", "SP", "F"):
        raise ValueError(state)
    if state == "N":
        return im.copy()
    pixels = np.array(im.convert("RGBA"))
    rgb = pixels[:, :, :3].astype(np.float32)
    keep = (pixels[:, :, 3] == 0)
    if state.startswith("S"):
        # Use the literal tab overlay. Leave saturated jewels and red warning
        # symbols untouched, including their antialiasing.
        red, green, blue = rgb.transpose(2, 0, 1)
        keep |= (red > 2*green+30) | (blue > red+25)
        a = SELECTED[3]/255
        rgb = rgb*(1-a) + np.array(SELECTED[:3])*a
    if state.endswith(("H", "F")):
        # Native focus uses a separate shape. Keep the mask and tint the metal.
        rgb *= HOVER
    elif state.endswith("P"):
        rgb *= PRESS
    elif state == "D":
        rgb *= 1-INACTIVE[3]/255
    pixels[:, :, :3] = np.where(keep[:, :, None], pixels[:, :, :3],
                                np.clip(np.rint(rgb), 0, 255).astype(np.uint8))
    return Image.fromarray(pixels)
