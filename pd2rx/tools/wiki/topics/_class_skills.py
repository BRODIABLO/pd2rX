"""The class skill pages of BRODIABLO/Diablo#2070: per-level rows from the tables, the wiki's proven statements beside.

A page is one entry of `PAGES` plus a module of five lines that calls `topic`, because a topic has one title. Only
statements that are proven ship: ours from the tables, the wiki's when `pd2rx/wiki/corrections/class-skills.json`
corrects them or names them in a "checked" entry. The others are reported as left off. The wiki's changelogs are PD2's
history and ship as written; a correction replaces a line that states a wrong present value.
"""

import re

import item_database as db

from .. import markup, source
from ..properties import num
from .druid_elemental import BOUNDS, PER_FRAME, described, headed_tables, scaled, synergies

SPRITE = "files/data/hd/global/ui/spells/{0}/{1}skillicon.sprite"
CLASSES = {
    "Amazon": {"code": "ama", "icons": {"sprite": SPRITE.format("amazon", "am"), "frames": 60},
               "sections": ["Javelin and Spear Skills", "Passive and Magic Skills", "Bow and Crossbow Skills"]},
    "Assassin": {"code": "ass", "icons": {"sprite": SPRITE.format("assassin", "as"), "frames": 64},
                 "sections": ["Martial Arts", "Traps", "Shadow Disciplines"]},
    "Barbarian": {"code": "bar", "icons": {"sprite": SPRITE.format("barbarian", "ba"), "frames": 64},
                  "sections": ["Warcries", "Combat Masteries", "Combat Skills (Barbarian)"]},
    "Druid": {"code": "dru", "icons": {"sprite": SPRITE.format("druid", "dr"), "frames": 62},
              "sections": ["Elemental Skills", "Shape Shifting Skills", "Summoning Skills"]},
}
# the Decoy's attack rating by level is not proven, and monstats holds only its level-1 value
UNPROVEN = {("dopplezonnew", "Base Attack Rating")}
HARD_CAP = 20  # `blvl` counts base points, which stop here; `lvl` is the total level
FRACTIONAL = ("Mana Cost", "Radius (yards)", "Duration (seconds)", "Cooldown (seconds)", "Damage Frequency (seconds)",
              "Stun Length (seconds)")


def differing_level(label, wiki, ours):
    """The first level at which the wiki's value is not ours, past rounding; None when there is none."""
    limit = 0.11 if label in FRACTIONAL or label.endswith("(yards)") else 1
    return next((level for level, (a, b) in enumerate(zip(wiki, ours), 1)
                 if abs(db.number(a) - db.number(b)) > limit), None)


def arrows(number_of_arrows=True):
    rows = {"Attack Rating +%": "desc:desccalca4", "Number of Arrows": "calc1"} if number_of_arrows else {}
    return rows | {"Mana Cost": "mana"}


def damage(element, scale=""):
    kind = "pdm" if element == "Physical" else "edm"
    return {f"{element} Damage (min)": f"{kind}n{scale}", f"{element} Damage (max)": f"{kind}x{scale}"}


def strike(damage_column):
    return {"Damage +%": damage_column, "Attack Rating +%": "toht", "Mana Cost": "mana"}


def mastery(rows):
    return {"Damage +%": "ln34", "Attack Rating +%": "ln12"} | rows


def burning(missile):
    return {f"Burning Damage ({end})": f"miss:{missile}:{column}*75" for end, column in (("min", "EMin"), ("max", "EMax"))}


RADIUS = {"Radius (yards)": "yards:aurarangecalc"}
TIMED = RADIUS | {"Duration (seconds)": "auralencalc/25"}
CHARGED = damage("Lightning") | {"Mana Cost": "mana"}

def missile(name, label, column="E"):
    """The min and max rows of one missile's damage; `column` "E" is its elemental damage, "" its physical."""
    columns = ("EMin", "EMax") if column == "E" else ("MinDamage", "MaxDamage")
    return {f"{label} ({end})": f"miss:{name}:{c}" for end, c in zip(("min", "max"), columns)}


def per_second(name, label):
    return {f"{label} ({end})": f"miss:{name}:{c}*25" for end, c in (("min", "EMin"), ("max", "EMax"))}


def shadow(monster, attributes_formula, resist):
    """A shadow's table rows; its life per difficulty comes from monstats."""
    return {"Life (Normal)": f"life:{monster}", "Life (Nightmare)": f"life:{monster}:MinHP(N)",
            "Life (Hell)": f"life:{monster}:MinHP(H)", "Strength": attributes_formula,
            "Dexterity": attributes_formula, "Attack Rating +": "aurastatcalc1",
            "All Resistances +%": resist, "Mana Cost": "mana"}


# a tooltip's synergy line that a game check found wrong: (skill, its synergy) -> the value and the line we show
SYNERGY_FIXES = {("Valkyrie", "Decoy"): ("15", "+15% damage per base level of Decoy")}  # the tooltip says 20%
TEXT_FIXES = {"to it's own": "to its own"}  # the game's own descriptions


# page title: class, the skill that names its tree, and {skill: {the wiki's row label: formula}}. A formula is a column
# of the skill's skills.txt row, `desc:` a skilldesc.txt column, `miss:` a missile's damage and `of:` another skill's.
PAGES = {
    "Javelin and Spear Skills": {"class": "Amazon", "tab_of": "Jab", "rows": {
        "Jab": {"Damage +%": "calc1", "Attack Rating +%": "desc:desccalca3", "Mana Cost": "mana"},
        "Poison Javelin": damage("Poison", "*25") | {"Mana Cost": "mana"},
        "Javelin and Spear Mastery": {"Damage +%": "passivecalc1", "Critical Strike Multiplier +%": "passivecalc2"},
        "Power Strike": damage("Lightning") | {
            "Nova Damage (min)": "edmn", "Nova Damage (max)": "miss:powerstrikenova2:EMax",
            "Attack Rating +%": "desc:desccalca5", "Mana Cost": "mana"},
        "Lightning Bolt": CHARGED,
        "Fend": {"Damage +%": "calc2", "Attack Rating +%": "desc:desccalca3"},
        "Charged Strike": damage("Lightning") | {"Number of Bolts": "calc1", "Mana Cost": "mana"},
        "Plague Javelin": damage("Poison", "*75") | {"Attack Rating +%": "desc:desccalca4", "Mana Cost": "mana"},
        "Lightning Strike": damage("Lightning") | {"Number of Chains per Bolt": "calc2", "Mana Cost": "mana"},
        "Lightning Fury": damage("Lightning") | {"Maximum Number of Bolts": "calc1", "Mana Cost": "mana"},
    }},
    # "monsters": the summon's monstats row, for the attributes the wiki shows beside its levels
    "Passive and Magic Skills": {"class": "Amazon", "tab_of": "Inner Sight", "monsters": {"Decoy": "dopplezonnew", "Valkyrie": "valkyrie"},
                                 "rows": {
        "Inner Sight": {"Enemy Defense": "aurastatcalc1", "Enemy Attack Rating %": "aurastatcalc2"} | TIMED,
        "Critical Strike": {"Critical Strike +%": "passivecalc1"},
        "Evade": {"Movement Speed +%": "passivecalc2", "Evade Chance +%": "passivecalc1"},
        "Slow Movement": {"Enemy Movement Speed %": "aurastatcalc2",
                          "Enemy Missile Speed %": "aurastatcalc1-100"} | TIMED,
        "Pierce": {"Pierce Chance +%": "passivecalc1"},
        "Dodge": {"Dodge Chance +%": "passivecalc1", "Faster Hit Recovery +%": "passivecalc3"},
        "Decoy": {"Physical Damage (min)": "pdmn", "Physical Damage (max)": "pdmx", "Life": "life:dopplezonnew",
                  "All Resistances %": "aurastatcalc1", "Mana Cost": "mana", "Number of Decoys": "petmax"},
        "Penetrate": {"Attack Rating +%": "passivecalc1", "Physical Resistance Pierce %": "0-passivecalc2"},
        "Valkyrie": {
            "Valk Power Strike Level": "sumsk1calc", "Strength": "aurastatcalc1", "Dexterity": "aurastatcalc2",
            "Attack Rating +": "ToHitCalc", "Life +%": "calc1", "Defense +%": "passivecalc1",
            "All Resistances %": "aurastatcalc3", "Number of Valkyries": "petmax", "Mana Cost": "mana",
            "Lightning Damage (min)": "of:Valk Power Strike:edmn", "Lightning Damage (max)": "of:Valk Power Strike:edmx",
            "Nova Damage (min)": "of:Valk Power Strike:miss:powerstrikenova2valk:EMin", "Nova Damage (max)": "of:Valk Power Strike:miss:powerstrikenova2valk:EMax",
            "Attack Rating +%": "of:Valk Power Strike:toht", "Equipment Item Level": "calc2"},
    }},
    "Bow and Crossbow Skills": {"class": "Amazon", "tab_of": "Magic Arrow", "rows": {
        "Magic Arrow": damage("Magic", "*3/4") | {"Attack Rating +%": "desc:desccalca4"} | arrows(False)
        | {"Number of Arrows": "calc1"},
        "Multiple Shot": {"Damage +%": "calc4"} | arrows(),
        "Fire Arrow": damage("Fire", "/2") | burning("firearrow firewall") | arrows(),
        "Cold Arrow": damage("Cold", "/2") | arrows(),
        "Ice Arrow": damage("Cold") | {"Attack Rating +%": "desc:desccalca5"},
        "Guided Arrow": {"Damage +%": "calc1", "Mana Cost": "mana"},
        "Exploding Arrow": damage("Fire") | {"Attack Rating +%": "desc:desccalca5", "Secondary Explosions": "calc2",
                                             "Mana Cost": "mana",
                            "Primary Explosion Radius (yards)": "radius:explodingarrowexp2"},
        "Strafe": {"Damage +%": "calc2", "Attack Rating +%": "desc:desccalca4", "Number of Targets": "calc1"},
        "Immolation Arrow": damage("Fire") | burning("immolationarrow fire") | {
            "Attack Rating +%": "desc:desccalca5", "Mana Cost": "mana"},
        "Freezing Arrow": damage("Cold") | {"Attack Rating +%": "desc:desccalca4", "Mana Cost": "mana"} | RADIUS,
    }},
    "Martial Arts": {"class": "Assassin", "tab_of": "Tiger Strike", "game_split": {  # one page is over 1,000 widgets
        "Charge-up Skills": ["Tiger Strike", "Fists of Fire", "Cobra Strike", "Claws of Thunder", "Blades of Ice",
                             "Phoenix Strike"],
        "Finishing Moves": ["Dragon Talon", "Dragon Claw", "Dragon Tail", "Dragon Flight"]}, "rows": {
        "Tiger Strike": {"Charge 1 Damage +%": "ln12", "Charge 2 Damage +%": "ln12*2", "Charge 3 Damage +%": "ln12*3",
                         "Tiger Strike Attack Rating +%": "toht"},
        "Dragon Talon": {"Kick Damage +%": "calc2", "Number of Kicks": "calc1", "Attack Rating +%": "toht",
                         "Mana Cost": "mana"},
        "Dragon Claw": {"Damage +%": "calc1", "Attack Rating +%": "toht"},
        "Fists of Fire": damage("Fire") | burning("fistsoffirefirewall") | missile("fistsoffirenova", "Fire Nova Damage")
        | missile("fofmeteor", "Meteor Physical Damage", "") | missile("fofmeteor", "Meteor Fire Damage")
        | {"Fists of Fire Attack Rating +%": "toht", "Mana Cost": "mana"},
        "Cobra Strike": per_second("cobrastrikepoisonbolt", "Poison Bolt Damage")
        | {"Charge 2 Damage +%": "calc2", "Life & Mana Steal +%": "ln12"}
        | per_second("cobrastrikepoisoncloud", "Poison Cloud Damage") | {"Cobra Strike Attack Rating +%": "toht"},
        "Claws of Thunder": damage("Lightning") | missile("clawsofthundernova", "Nova Damage")
        | missile("clawsofthunderbolt", "Lightning & Bolt Damage") | {"Claws of Thunder Attack Rating +%": "toht"},
        "Dragon Tail": {"Kick Fire Damage +%": "calc1", "Attack Rating +%": "toht"},
        "Blades of Ice": damage("Cold") | missile("boiwavetrail", "Cold Wave damage")
        | missile("boichaosice", "Ice Bolt Damage") | {"Blades of Ice Attack Rating +%": "toht"},
        "Dragon Flight": {"Kick Damage +%": "calc2", "Attack Rating +%": "toht",
                          "Cooldown (seconds)": "desc:desccalca4/25"},
        "Phoenix Strike": missile("royalstrikemeteor", "Fire Damage") | burning("royalstrikemeteorfire")
        | missile("royalstrikechainlightning", "Lightning Damage") | missile("royalstrikechaosice", "Cold Damage")
        | {"Phoenix Strike Attack Rating +%": "toht"},
    }},
    "Traps": {"class": "Assassin", "tab_of": "Fire Blast", "rows": {
        "Fire Blast": damage("Fire") | {"Number of Bombs": "desc:desccalca3", "Mana Cost": "mana"},
        "Shock Web": damage("Lightning", "*25") | {"Number of Spikes": "desc:desccalca4"},
        "Blade Sentinel": damage("Physical", "") | {"Attack Rating +": "passivecalc1", "Attack Rating +%": "toht"},
        "Charged Bolt Sentry": damage("Lightning") | {"Number of Bolts": "calc3", "Mana Cost": "mana"},
        "Wake of Fire": damage("Fire") | {"Mana Cost": "mana"},
        "Blade Fury": damage("Physical") | {"Attack Rating +%": "toht", "Mana Cost": "mana"},
        "Blade Shield": damage("Physical") | {
            "Attack Rating +%": "toht", "Duration (seconds)": "auralencalc/25", "Mana Cost": "mana",
            # perdelay
            "Damage Frequency (seconds)": "(par3-blvl/2)/25"},
        "Lightning Sentry": damage("Lightning") | {"Mana Cost": "mana"},
        "Wake of Inferno": damage("Fire", "*25/3") | {"Mana Cost": "mana"},
        "Chain Lightning Sentry": damage("Lightning") | {"Mana Cost": "mana"},
        "Death Sentry": damage("Physical") | damage("Fire") | {"Mana Cost": "mana"},
    }},
    # "own_tables": rows the wiki counts by something other than the level, so they have no level column
    "Shadow Disciplines": {"class": "Assassin", "tab_of": "Claw and Dagger Mastery",
                           "own_tables": ("Extra Radius (yards)",), "rows": {
        "Claw and Dagger Mastery": {"Damage +%": "ln34", "Attack Rating +%": "ln12", "Critical Strike +%": "dm56"},
        "Psychic Hammer": damage("Magic", "") | {"Number of Hits": "calc1", "Mana Cost": "mana"},
        "Burst of Speed": {"Movement Speed +%": "aurastatcalc1", "Attack Speed +%": "aurastatcalc2",
                           "Duration (seconds)": "auralencalc/25"},
        "Weapon Block": {"Parry Chance %": "dm12", "Faster Block Rate +%": "passivecalc2"},
        "Cloak of Shadows": {"Defense +%": "passivecalc1", "Enemy Defense %": "aurastatcalc1"},
        "Mind Blast": damage("Physical", "") | {
            # the second by stacks of the consecutive-cast bonus
            "Base Radius (yards)": "yards:aurarangecalc", "Extra Radius (yards)": "yards:min(lvl,par6)*par5"},
        "Fade": {"All Resistances +%": "aurastatcalc1", "Physical Damage Reduction %": "desc:desccalca4",
                 "Curse Duration %": "0-min(ln34,30)", "Duration (seconds)": "auralencalc/25"},
        "Shadow Warrior": shadow("shadowwarrior", "aurastatcalc3", "dm78") | {
            "Defense +%": "aurastatcalc2"},
        "Venom": damage("Poison", "*25") | {"Duration (seconds)": "auralencalc/25"},
        "Shadow Master": shadow("shadowmaster", "aurastatcalc2", "dm34"),
    }},
    "Combat Masteries": {"class": "Barbarian", "tab_of": "Iron Skin",
                         "headings": {"One Handed Weapon Mastery": "One Handed Mastery",
                                      "Two Handed Weapon Mastery": "Two Handed Mastery"}, "rows": {
        "One Handed Weapon Mastery": mastery({"Critical Strike +%": "dm56",
                                              "Melee Splash Radius +%": "desc:desccalca1"}),
        "Throwing Mastery": mastery({"Critical Strike +%": "dm56", "Pierce Chance +%": "desc:desccalca4"}),
        "Two Handed Weapon Mastery": mastery({"Crushing Blow +%": "dm56", "Crushing Blow Efficiency +%": "desc:desccalca2",
                                              "Melee Splash Radius +%": "desc:desccalca1"}),
        "Combat Reflexes": {"Life +": "desc:desccalca2", "Stamina +%": "ln12", "Faster Hit Recovery +%": "passivecalc2"},
        "Iron Skin": {"Defense +%": "ln12", "Physical Damage Reduction %": "passivecalc2"},
        "Increased Speed": {"Movement Speed +%": "dm12", "Increased Attack Speed +%": "passivecalc2"},
        "Natural Resistance": {"All Resistances +%": "dm12"},
        "Deep Wounds": {"Open Wounds +%": "passivecalc2", "Open Wounds Damage": "passivecalc1"}}},
    "Warcries": {"class": "Barbarian", "tab_of": "Howl", "rows": {
        "Howl": {"Max Flee Distance (yards)": "yards:calc2"},
        "Find Potion": {"Potion Chance %": "calc1"},
        "Shout": {"Defense +%": "ln12"},
        "War Cry": damage("Physical") | {"Radius (yards)": "yards:8+calc1", "Mana Cost": "mana"},
        "Find Item": {"Item Chance %": "calc1"},
        "Taunt": {"Enemy Damage %": "ln34", "Enemy Attack Rating %": "ln12", "Duration (seconds)": "auralencalc/25"},
        "Battle Orders": {"Life +": "ln34", "Mana +": "desc:desccalca2"},
        "Grim Ward": {"Damage +%": "ln56", "Attack Rating +": "toht", "Radius (yards)": "yards:ln12"},
        "Battle Command": {"Damage +%": "ln34", "All Skills +": "aurastatcalc1"},
        "Battle Cry": {"Enemy Defense %": "aurastatcalc1"}}},
    "Combat Skills (Barbarian)": {"class": "Barbarian", "tab_of": "Bash", "rows": {
        "Bash": {"Damage +%": "calc1", "Damage +": "calc2", "Attack Rating +%": "toht", "Mana Cost": "mana"},
        "Leap": {"Leap Distance (yards)": "yards:dm12", "Knockback Radius (yards)": "yards:calc3"},
        "Double Swing": strike("calc1"),
        "Stun": damage("Physical") | {"Attack Rating +%": "40+lvl*15", "Stun Length (seconds)": "min(250,edln)/25"},
        "Double Throw": strike("calc1") | {"Number of Bounces": "calc2"},
        "Leap Attack": strike("calc1"),
        "Concentrate": {"Damage +%": "calc1", "Attack Rating +%": "toht", "Defense +%": "ln34",
                        "Physical Damage Converted to Magic %": "calc4"},
        "Frenzy": strike("calc1") | {"Frenzy Melee Splash Radius +%": "calc2", "Attack Speed +%": "dm56",
                                     "Movement Speed +%": "aurastatcalc1",
                                     "Duration (seconds)": "auralencalc/25"},
        "Whirlwind": strike("calc1") | {"Whirlwind Velocity +%": "aurastatcalc1"},
        "Berserk": {"Damage +%": "calc1", "Physical Resistance Pierce %": "0-min(ln56,45)", "Attack Rating +%": "toht",
                    "Physical Resistance Penalty %": "aurastatcalc1"},
        "Split Throw": strike("calc4") | {"Number of Projectiles": "calc1"}}},
    "Summoning Skills": {"class": "Druid", "tab_of": "Summon Ravens", "wiki_page": "Summoning Skills (Druid)", "rows": {
        "Summon Ravens": {"Cold Damage (min)": "edmn", "Cold Damage (max)": "edmx",
                          "Number of Ravens": "min(lvl/2+2,par2)", "Mana Cost": "mana", "Ravens per Cast": "1+blvl/10"},
        "Poison Creeper": {"Poison Damage (min)": "edmn*100", "Poison Damage (max)": "edmx*100", "Life +%": "calc1",
                           "Enemy Poison Resistance %": "aurastatcalc1", "Total Creepers": "1+blvl/10"},
        "Heart of Wolverine": {"Damage +%": "ln34", "Attack Rating +%": "ln56"} | {"Radius (yards)": "yards:of:Wolverine Aura:ln12"} | {"Mana Cost": "mana"},
        "Summon Spirit Wolf": {"Physical Damage (min)": "pdmn", "Physical Damage (max)": "pdmx",
                               "Attack Rating +": "passivecalc2", "Life +%": "calc1", "Defense +%": "passivecalc1",
                               "Resistances +%": "aurastatcalc1", "Number of Wolves": "min(lvl,6)"},
        "Carrion Vine": {"Heals (min)": "calc3", "Heals (max)": "calc4", "Life +%": "calc1"},
        "Spirit of Barbs": {"Damage Returned": "desc:desccalca3", "Deadly Strike +%": "7+lvl",
                            "Maximum Deadly Strike +%": "desc:dsc2calca1"} | {"Radius (yards)": "yards:of:Barbs Aura:ln12"} | {"Mana Cost": "mana"},
        "Summon Dire Wolf": {"Physical Damage (min)": "pdmn", "Physical Damage (max)": "pdmx",
                             "Physical Resistance Pierce %": "0-passivecalc4", "Attack Rating +": "passivecalc2",
                             "Life +%": "calc1", "Defense +%": "passivecalc1", "All Resistances +%": "aurastatcalc1",
                             "Number of Wolves": "min(lvl,3)"},
        "Solar Creeper": {"Mana Recovered (min)": "calc3", "Mana Recovered (max)": "calc4", "Life +%": "calc1",
                          "Mana Cost": "mana"},
        "Oak Sage": {"Life Regeneration": "edmn", "Max Life": "desc:desccalca3"} | {"Radius (yards)": "yards:of:Oak Sage Aura:ln12"} | {"Mana Cost": "mana"},
        "Summon Grizzly": {"Physical Damage (min)": "pdmn", "Physical Damage (max)": "pdmx", "Damage +%": "ln12",
                           "Attack Rating +": "passivecalc2", "Life +%": "calc1", "Defense +%": "passivecalc3",
                           "Resistances +%": "aurastatcalc1"}}},
    "Shape Shifting Skills": {"class": "Druid", "tab_of": "Werewolf", "rows": {
        "Werewolf": {"Damage +%": "desc:desccalca2", "Attack Speed +%": "dm34",
                     "Magic Damage Reduction": "desc:desccalca3", "Physical Damage Reduction": "desc:desccalca3"},
        "Lycanthropy": {"Life +%": "ln34", "Attack Rating +%": "ln12"},
        "Werebear": {"Damage +%": "ln12", "Uninterrupted Attack %": "desc:desccalca4", "Defense +%": "ln34"},
        # the state of a charge-up skill has the charge count as its level: these rows are at the maximum, calc2
        "Feral Rage": {"Damage +%": "calc1", "Attack Rating +%": "toht", "Maximum Charges": "calc2",
                       "Life Steal +% at Maximum Charges": "min(par2*lvl/2+4,10)",
                       "Movement Speed +% at Maximum Charges":
                           "par3+(par4-par3)*(110*(lvl/par7+par8)/(lvl/par7+par8+6))/100",
                       "Mana Cost": "mana"},
        "Maul": {"Attack Rating +%": "toht", "Maximum Charges": "calc2",
                 "Damage +% at Maximum Charges": "par3*calc2",
                 "Stun Length (seconds)": "max(par6,par5-(blvl-1)*par6)/25", "Mana Cost": "mana"},
        "Rabies": {"Poison Damage (min)": "edmn*125", "Poison Damage (max)": "edmx*125", "Attack Rating +%": "toht",
                   "Mana Cost": "mana"},
        "Fire Claws": {"Fire Attack Damage (min)": "edmn", "Fire Attack Damage (max)": "edmx",
                       "Fire Tendril Damage (min)": "miss:clawfirestorm:EMin*5",
                       "Fire Tendril Damage (max)": "miss:clawfirestorm:EMax*5",
                       "Fire Damage (min per tick)": "miss:clawfirestorm:EMin",
                       "Fire Damage (max per tick)": "miss:clawfirestorm:EMax", "Attack Rating +%": "toht",
                       "Number of Tendrils": "calc2", "Mana Cost": "mana"},
        "Hunger": {"Open Wounds +%": "aurastatcalc3", "Open Wounds Damage": "aurastatcalc4",
                   "Movement Speed +%": "aurastatcalc2", "Duration (seconds)": "auralencalc/25",
                   "Life Steal +%": "aurastatcalc1", "Mana Cost": "mana"},
        "Shock Wave": {"Physical Damage (min)": "pdmn", "Physical Damage (max)": "pdmx", "Number of Waves": "calc1",
                       "Mana Cost": "mana"},
        "Fury": {"Damage +%": "calc2", "Attack Rating +%": "toht", "Mana Cost": "mana"}}},
}


# what `Formulas` computes from the total level, beside `lnXY` and `dmXY`
LEVELED = ("lvl", "edmn", "edmx", "pdmn", "pdmx", "edln", "toht", "mana")


class Formulas:
    """A skill's formulas at one level, with no synergy and no other bonus. `reads` collects the levels they count."""

    def __init__(self, tables, row, desc, level):
        self.tables, self.row, self.desc, self.total, self.reads = tables, row, desc, level, set()

    @property
    def level(self):
        self.reads.add("total")
        return self.total

    @property
    def hard(self):
        """All the points a skill at this level can have from base points."""
        self.reads.add("hard")
        return min(self.total, HARD_CAP)

    def value(self, formula):
        if formula.startswith("of:"):
            _, name, inner = formula.split(":", 2)
            return Formulas(self.tables, self.tables["skills"][name], {}, self.level_of(name)).value(inner)
        if formula.startswith("life:"):  # a summon that gains par1 percent of its monstats life per level
            _, name, *column = formula.split(":")
            monster = self.tables["monstats"][name]
            return db.number(monster[column[0] if column else "minHP"]) * (100 + (self.level - 1) * self["par1"]) // 100
        if formula.startswith("radius:"):  # an explosion's sHitPar1, subtiles to yards
            return db.number(self.tables["missiles"][formula[7:]]["sHitPar1"]) * 2 / 3
        if formula.startswith("miss:"):
            _, name, rest = formula.split(":")
            column, _, times = rest.partition("*")
            row = self.tables["missiles"][name]
            step = {"EMin": "MinELev", "EMax": "MaxELev", "MinDamage": "MinLevDam", "MaxDamage": "MaxLevDam"}[column]
            return scaled({**row, "HitShift": row["HitShift"] or "8"}, column, step, self.level) * int(times or 1)
        if formula.startswith("desc:"):
            formula = self.desc[formula[5:]]
        text = re.sub(r"(skill|stat)\('[^']*'(\.\w+)?\)", "0", formula.strip().strip('"'))
        text = re.sub(r"\((\([^()]*\)|[^?:()]+)\?(\w+):(\w+)\)", r"(\2 if \1 else \3)", text)
        return eval(text.replace("/", "//"), {"__builtins__": {}, "min": min, "max": max}, self)

    def level_of(self, skill):
        """The level this skill gives `skill` to its summon or aura (`sumskill` columns), else its own."""
        for i in range(1, 6):
            if self.row.get(f"sumskill{i}") == skill:
                return self.value(self.row[f"sumsk{i}calc"])
        return self.level

    def __getitem__(self, name):
        row = self.row
        if name == "blvl":
            return self.hard
        if name in ("min", "max"):
            raise KeyError(name)  # the builtins of the formula's globals
        if found := re.fullmatch(r"par(\d+)", name):
            return db.number(row[f"Param{found[1]}"])
        if name not in LEVELED and not re.fullmatch(r"(ln|dm)\d\d", name):
            if row.get(name):
                return self.value(row[name])
            raise SystemExit(f"class skills: {row['skill']} has no formula {name!r}")
        level = self.level
        if name == "lvl":
            return level
        if found := re.fullmatch(r"(ln|dm)(\d)(\d)", name):
            first, second = self[f"par{found[2]}"], self[f"par{found[3]}"]
            if found[1] == "ln":
                return first + (level - 1) * second
            return min(second, first + int((second - first) * int(110 * level / (level + 6)) / 100))
        columns = {"edmn": ("EMin", "EMinLev"), "edmx": ("EMax", "EMaxLev"),
                   "pdmn": ("MinDam", "MinLevDam"), "pdmx": ("MaxDam", "MaxLevDam")}
        if name in columns:
            return scaled(row, *columns[name], level)
        if name == "edln":
            steps = zip((*BOUNDS[:2], (17, 999)), (1, 2, 3))
            return db.number(row["ELen"]) + sum(
                db.number(row[f"ELevLen{i}"]) * max(0, min(level, last) - first + 1) for (first, last), i in steps)
        if name == "toht":
            return db.number(row["ToHit"]) + db.number(row["LevToHit"]) * (level - 1)
        cost = (db.number(row["mana"]) + db.number(row["lvlmana"]) * (level - 1))
        return max(db.number(row["minmana"]), cost * 2 ** (db.number(row["manashift"]) - 8))


def in_units(formula):
    """The formula in the game's units, and the factor to the page's."""
    if formula.startswith("yards:"):  # subtiles to yards
        return formula.removeprefix("yards:"), 2 / 3
    if formula.endswith("/25"):  # frames to seconds
        return formula.removesuffix("/25"), 1 / 25
    return formula, 1


def own_row(tables, row, desc, label, formula):
    """A row of ours: by hard level when its formula counts nothing else, by total level otherwise."""
    at_one = Formulas(tables, row, desc, 1)
    at_one.value(in_units(formula)[0])
    levels, start = (range(HARD_CAP + 1), {"start": 0}) if at_one.reads == {"hard"} else (range(1, 61), {})
    return {"label": label, **start, "source": "pd2rx",
            "values": formula_values(tables, row, desc, label, formula, levels)}


def formula_values(tables, row, desc, label, formula, levels):
    """The row's values at `levels`, as the wiki writes them."""
    formula, times = in_units(formula)
    out = []
    for level in levels:
        value = Formulas(tables, row, desc, level).value(formula) * times
        radius = label.endswith("(yards)")
        if radius:
            value = int(value * 10 + 1e-9) / 10  # the tooltips cut the second decimal
        out.append(num(round(value, 3)) if radius or label in FRACTIONAL else num(int(round(value, 6))))
    return out


def attributes(context, monster):
    """The summon's facts from its monstats row, which holds one value per difficulty."""
    row = next(r for r in context.gen.tables.table("monstats") if r["Id"] == monster)

    def per_difficulty(column):
        values = [num(db.number(row[c])) for c in (column, f"{column}(N)", f"{column}(H)")]
        return " / ".join(values) + " (Normal / Nightmare / Hell)"

    delay = db.number(row["aidel"])
    facts = {"Base Attack Rating": per_difficulty("A1TH"), "Base Defense": per_difficulty("AC"),
             "Physical Resist": per_difficulty("ResDm"), "Magic Resist": per_difficulty("ResMa"),
             # DamageRegen is in 4096ths of the maximum life per frame
             "Life Regen": f"{num(round(db.number(row['DamageRegen']) * 25 * 100 / 4096, 1))}% per second",
             "AI Delay": f"{num(round(delay / 25, 2))} seconds ({delay} frames)"}
    return [{"label": label, "value": value, "source": "pd2rx", "checked": True, "corrected": False}
            for label, value in facts.items() if (monster, label) not in UNPROVEN]


def base_life(context, monster, wiki):
    """The summon's monstats life at each difficulty, beside what the wiki says when it differs."""
    row = next(r for r in context.gen.tables.table("monstats") if r["Id"] == monster)
    ours = [f"{num(db.number(row[low]))}-{num(db.number(row[high]))}"
            for low, high in (("minHP", "maxHP"), ("MinHP(N)", "MaxHP(N)"), ("MinHP(H)", "MaxHP(H)"))]
    return {"label": "Base Life", "value": " / ".join(ours) + " (Normal / Nightmare / Hell)", "source": "pd2rx",
            "checked": True, "corrected": wiki != ours}


def required_skills(context, tables, row):
    """Every skill the tree asks for on the way to this one, each with its required level, as the wiki writes them."""
    found, todo = {}, [row]
    while todo:
        current = todo.pop()
        for i in (1, 2, 3):
            name = current.get(f"reqskill{i}")
            if name and name not in found:
                found[name] = tables["skills"][name]
                todo.append(found[name])
    ordered = sorted(found.values(), key=lambda r: (db.number(r["reqlevel"]), int(r["*Id"])))
    return ", ".join(f"{context.gen.skills[r['*Id']][0]} [{db.number(r['reqlevel'])}]" for r in ordered) or "None"


def read_tables(context):
    keys = {"skills": "skill", "skilldesc": "skilldesc", "missiles": "Missile", "monstats": "Id"}
    return {name: {r[key]: r for r in context.gen.tables.table(name) if r[key]} for name, key in keys.items()}


def records(context, tables, page):
    """[(entry, table row, skilldesc row)] of the page's tree, in the order of the levels that unlock them."""
    code = CLASSES[page["class"]]["code"]
    found = [(context.gen.skills[r["*Id"]][0], r, tables["skilldesc"][r["skilldesc"]])
             for r in tables["skills"].values()
             if r["charclass"] == code and r["*Id"] and r["skilldesc"] in tables["skilldesc"]]
    tab = next((desc["SkillPage"] for name, _, desc in found if name == page["tab_of"]), None)
    out = []
    for name, row, desc in sorted((s for s in found if s[2]["SkillPage"] == tab),
                                  key=lambda s: (db.number(s[1]["reqlevel"]), int(s[1]["*Id"]))):
        rows = page["rows"].get(name)
        if rows is None:
            raise SystemExit(f"class skills: no rows for {name}")
        out.append(({
            "name": name, "skill_id": int(row["*Id"]), "icon_frame": db.number(desc["IconCel"]),
            "description": described(context.gen.tr(desc["str long"], "")),
            "required_level": db.number(row["reqlevel"]), "source": "pd2rx",
            "rows": [own_row(tables, row, desc, label, formula)
                     for label, formula in rows.items() if label not in page.get("own_tables", ())],
            "synergies": synergies(context, row, desc)}, row, desc))
    return out


def plain_label(label):
    """The wiki's label without its charge column; "Damage +%" alone says which charge."""
    found = re.match(r"(All|None\*|[\d +]+?) *(?:!!|\|\|) *(.*)", label)
    if not found:
        return label
    return f"Charge {found[1]} {found[2]}" if found[2] == "Damage +%" else found[2]


def imported(context, tables, title, entry, row, desc, body):
    """The wiki's statements that are proven, and the rows that count hard levels, computed from the tables."""
    name, spec = entry["name"], PAGES[title]["rows"][entry["name"]]
    body = context.corrected(title, name, body)
    ours = {r["label"]: r for r in entry["rows"]}
    result = {"facts": [], "rows": [], "synergies": [], "notes": [], "changelog": markup.changelog(body)}
    if monster := PAGES[title].get("monsters", {}).get(name):
        result["facts"] += attributes(context, monster)

    def keep(kind, item, what):
        if item["checked"] or item["corrected"]:
            result[kind].append(item)
        else:
            context.report["differences"].append(f"{title} / {name}: left off, not proven: {what}")

    def differs(label, values, right, start):
        level = differing_level(label, values, right)
        if level:
            context.report["differences"].append(f"{title} / {name}: {label} at level {level - 1 + start}: "
                                                 f"wiki {values[level - 1]}, pd2rX {right[level - 1]}")
        return bool(level)

    for head, label, values in headed_tables(body):
        label, start = plain_label(label), 0 if head[0] == "Hard Level" else 1
        by_level = head[0] in ("Level", "Hard Level")
        counts = {"start": start} if by_level else {"start": start, "head": head}
        if label == "Base Life":  # by difficulty, not by level
            result["facts"].append(base_life(context, row["summon"], values))
        elif label in ours and not by_level:
            context.report["differences"].append(f"{title} / {name}: {label}: the wiki counts by {head[0]}, we by level")
        elif label in spec:  # our numbers, compared at what the wiki counts
            right = formula_values(tables, row, desc, label, spec[label], range(start, start + len(values)))
            different = differs(label, values, right, start)
            if label not in ours:
                result["rows"].append({"label": label, **counts, "values": right, "checked": True,
                                       "corrected": different})
            elif different:
                result["rows"].append({"label": label, **counts, "values": values, "replaced_by_pd2rx": True})
        else:
            keep("rows", {"label": label, **counts, "values": values,
                          **context.value_marks(title, name, label, f"{label} {' '.join(values)}")}, label)
    known = {f["label"] for f in result["facts"]} | set(ours)
    for table in body.split('{| class="non-table')[1:]:  # the wiki's "Other Attributes", which we do not read
        for label in map(markup.plain, re.findall(r'scope="row" *\| *([^\n|]+)\n\|', table)):
            if label not in known and "per frame" not in label:
                context.report["differences"].append(f"{title} / {name}: left off, not proven: {label}")
    required = required_skills(context, tables, row)
    in_synergies = False
    values = {(s["skill"], s["value"]) for s in entry["synergies"]}
    for line in re.sub(r"\{\|.*?\n\|\}", "", body, flags=re.S).split("\n"):
        raw, text = line.strip(), markup.plain(line).lstrip("*: ")
        if not text or raw.startswith(("{", "|", "!", "}")):
            continue
        fact = re.match(r"(Description|Required Level|Required Skills):\s*(.*)", text) \
            or (raw.startswith("*") and re.match(r"\*\s*'''.*?'''\s*:", raw) and re.match(r"([^:]+):\s*(.*)", text))
        if re.search(r"(receives|benefits from|gets) bonuses from", text, re.I):
            in_synergies = True
        elif fact:
            in_synergies = False
            label, value = fact[1].strip(), fact[2].strip()
            known = {"Required Level": str(entry["required_level"]),
                     "Mana Cost": str(ours.get("Mana Cost", {}).get("values", [None])[0])}.get(label)
            if label == "Required Skills":
                result["facts"].append({"label": label, "value": required, "checked": True,
                                        "corrected": value != required})
            elif label == "Description" or known == value:
                continue
            elif known not in (None, "None"):
                context.report["differences"].append(f"{title} / {name}: {label} wiki {value}, pd2rX {known}")
            else:
                keep("facts", {"label": label, "value": value,
                               **context.value_marks(title, name, label, f"{label}: {value}")}, f"{label}: {value}")
        elif in_synergies and raw.startswith("*"):
            skill, _, rest = text.partition(":")
            said = re.search(r"\+(\d+)", rest)
            same = said and (skill, said[1]) in values and not re.search("Nova|Freeze|Meteor", rest)
            if not same:
                keep("synergies", {"text": text, **context.value_marks(title, name, text, text)}, text)
        else:
            in_synergies = False
            for note in context.notes(title, name, [PER_FRAME.sub("", text)]):
                keep("notes", note, note["text"])
    return result


def topic(context, title):
    """The topic of one page of `PAGES`."""
    page = PAGES[title]
    group = CLASSES[page["class"]]
    try:
        tables = read_tables(context)
    except FileNotFoundError:  # a cut-down tree, such as the test fixture's
        tables = None
    found = records(context, tables, page) if tables else []
    text = context.page(page.get("wiki_page", title)) if found else None
    bodies = {} if text is None else {markup.plain(k): v for k, v in source.sections(text, 2).items()}
    order = list(bodies)
    for entry, row, desc in found:
        heading = page.get("headings", {}).get(entry["name"], entry["name"])  # the wiki's; ours go by skill
        entry["corrections"] = context.corrections(title, entry["name"])
        for wrong, right in TEXT_FIXES.items():
            if wrong in entry.get("description", ""):
                entry["description"] = entry["description"].replace(wrong, right)
        for synergy in entry["synergies"]:
            if fix := SYNERGY_FIXES.get((entry["name"], synergy["skill"])):
                synergy["value"], synergy["effect"] = fix
        if heading in bodies:
            entry["imported"] = {"order": order.index(heading),
                                 **imported(context, tables, title, entry, row, desc, bodies[heading])}
    if text is not None:
        names = {page.get("headings", {}).get(entry["name"], entry["name"]) for entry, _, _ in found}
        context.report["differences"] += [f"{title} / {n}: on the wiki, not in pd2rX's tables"
                                          for n in order if n not in names]
    every = f"All {page['class']} Skills"
    pages = [{"id": title, "title": title, "label": title, "wiki_page": page.get("wiki_page", title),
              "entries": [entry for entry, _, _ in found],
              **({"game_split": page["game_split"]} if "game_split" in page else {})}] if found else []
    name = f"{page['class']} - {title}"
    return {"id": re.sub(r"[^a-z]+", "-", name.lower()).removesuffix("-skills"), "title": name, "kind": "skills",
            **({"icons": group["icons"]} if pages else {}),  # the website reads the sprite of every topic that has one
            # a tree with no page asks the wiki text for nothing it would not read anyway
            "all_page": {"id": every, "title": every, "wiki_page": every if pages else "Main Page",
                         "sections": group["sections"]},
            "pages": pages}
