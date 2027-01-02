"""The in-game menu: the PD2 wiki's own menu page (../menu.py) with our additions. A release has no wiki text to read it
from, so it is written out here. A page shows once it is written; one without a place here stops the build."""

CLASSES = ("Amazon", "Assassin", "Barbarian", "Druid", "Necromancer", "Paladin", "Sorceress", "Warlock")
# an entry that lists its trees or, for the mercenaries, its acts
CLASS_PAGES = (*(f"All {name} Skills" for name in CLASSES), "Mercenary Skills")


def _same(*names):
    return tuple((name, name) for name in names)


# (title, ((the content file's page id, or the "All ..." page of a class, label), ...))
MENU = (
    ("Navigation", (("mainpage", "Main Page"), ("Special:RecentChanges", "Recent Changes"), ("helppage", "Wiki Help"))),
    ("Info", (*_same("FAQ", "Patch Notes"), ("Links", "Links & Guides"),
              *_same("Customization", "Item Filtering", "Credits"))),
    ("pd2rX", _same("New pd2rX Items", "Compendium", "Item Notes", "Loot Filter", "Maps and MapSense",
                   "Quality of Life", "Stash and Inventory", "Right-click Crafting", "Drops", "pd2rX Maps",
                   "Soul Shards and Beacon", "Splash Tiers", "pd2rX Mercenaries", "Companions", "Multiplayer",
                   "Campaign Changes", "Skill Previews", "Skill Controls", "Appearance and Sound",
                   "Changes from PD2")),
    ("Topics", _same("General Changes", "Game Mechanics",
                     "Game Mechanics 2", "Breakpoints", "Wereform", "OSkill Wereform",
                     "OSkill Wereform 2", "Thresholds", "Recipes", "Crafting", "Corruptions",
                     "Item Bases", "Armor Bases", "Item Affixes", "Zones", "Maps", "Individual Maps", "Monsters",
                     "Pinnacle Bosses", "Mercenaries")),
    ("Skills", (("Skill Changes", "Skill Overview"), *zip(CLASS_PAGES, CLASSES),
                ("Mercenary Skills", "Mercenary Skills"), ("Item Skills", "Item-Only Skills"))),
    ("Weapons", _same("All Unique Weapons", "Axes", "Maces", "Swords", "Daggers", "Throwing", "Spears", "Polearms",
                      "Bows", "Crossbows", "Staves", "Wands", "Scepters", "Class Weapons")),
    ("Non-Weapons", (*_same("All Unique Non-Weapons", "Helms", "Chests", "Shields", "Gloves", "Boots", "Belts",
                            "Quivers", "Amulets", "Rings"), ("Charms", "Charms & Jewels"))),
    ("Sets", (("All Set Items", "All Set Items"), ("Normal", "Common"), ("Exceptional", "Uncommon"),
              ("Elite", "Class-Focused"))),
    ("Runewords", (("All Runewords", "All Runewords"), ("RWHelms", "Helms"), ("RWChests", "Chests"),
                   ("RWShields", "Shields"), ("RWQuivers", "Quivers"), ("RWWeapons", "Weapons"))),
    ("Misc", (("Runes", "Runes & Gems"), *_same("New Items", "Cosmetics", "All Items", "All Skills", "All Topics"))),
)
