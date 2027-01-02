# Souls

A Soul is a class companion the Beacon of Hope grants and upgrades at the Cube ([#300](https://github.com/BRODIABLO/Diablo/issues/300)).
The Amazon Soul ([#917](https://github.com/BRODIABLO/Diablo/issues/917)) is the first, the Sorceress Soul
([#918](https://github.com/BRODIABLO/Diablo/issues/918)) the second. This page records how a Soul is built and how the
others are ported and checked. Skill choices per class are in [soul-skills.md](soul-skills.md).

## How a Soul is built

- **Identities** (`pd2rx/identities.toml`): ten tier skills with consecutive IDs (`AmaSummon`-`AmaSummon10`, 701-710),
  ten monsters (`amamon1`-`amamon10`, 1340-1349) and ten tier names (`pd2rxSoulAmazon1`-`10`, strings 60013-60022, at
  the end of PD2R's `skills.json`). Soul-only skills get their own pin (`SumCharge`, 711). The Sorceress Soul takes
  `SorSummon`-`SorSummon10` (712-721), `sormon1`-`sormon10` (1350-1359) and `pd2rxSoulSorceress1`-`10` (strings
  60133-60142). Later classes take the next IDs.
- **Tables**: the tier skill summons its tier's monster (`srvdofunc` 49, `petmax` 1, the class's own `pettype`). The
  monster runs `ShadowMasterNoInit` with its loadout in `Skill1`-`Skill8` and `aip8` = its tier skill. `states` takes no new
  row (#839): the tier skill's `aurastate` reuses an existing player-graphics state of the class (the Amazon uses
  Decoy's `dopplezon`; no state draws a Sorceress, see below). `monstats2`, `monequip`, `skilldesc` and `pettype` rows are appended; `hd/character/monsters.json`
  maps each monster to `invisopet`. The player skills the Soul casts carry ReMoDDeD's `aitype`.
- **Cube**: Beacon + 1 class token unlocks Tier 1; Beacon + n tokens upgrades to Tier n. Each row's first output mod is
  `oskill` +1 on the new tier, its second `oskill` -1 on the old one.
- **Beacon as a charm**: the Beacon's base (`boh`) is typed `char`, so its `oskill` applies from the inventory like any
  charm: only in the inventory's lower four rows (#358), never from the cube or the stash.
- **Tier gate** (`plugin/core-events/cube_ops.h` and `.cpp`): a found row whose first mod grants a tier skill of a line
  in `pd2rx::soul::Lines` runs only when the Beacon in the cube holds exactly the tier below. A new class adds its Tier 1
  skill ID to `Lines`.
- **Cap**: one active Soul per class (Vincent, 2026-12-14). One `pettype` per class with `petmax` 1 gives it: a second
  summon of the class replaces the first, and Souls of other classes coexist.

## The Sorceress Soul's state

The only player-graphics states PD2R has are Decoy's, Valkyrie's (class 0) and Shadow Warrior's (class 6). The
Sorceress Soul reuses `passive_salvation` (state ID 239) and sets the `dopplezon` flags, `gfxtype` 2 and `gfxclass` 1.
The row held only a name and an ID, and is PD2's row past vanilla 3.4's last state (231), so the engine cannot hard-code
it. No file of `files/`, `plugin/`, `pd2rx/` or `tools/` referred to it by name or by number (`merge/ids-states.tsv` and
the PD2 import list its states row only). That is a reading of files: a game check has to confirm that she is drawn as a
Sorceress and that the Salvation aura is unchanged.

Her loadout, each at level 2n at tier n: Frozen Orb, Fire Ball, Shiver Armor, Chain Lightning, Thunder Storm, Blizzard
and Meteor, all cast in `SC` mode (a player's Frozen Orb and Chain Lightning use `SQ`). Meteor starts at level 2, as
[soul-skills.md](soul-skills.md) recommends, not ReMoDDeD's 20.

## Validation pattern for each class

Run on the PR head (`live_slot.py open --ref <head>`), with a character of another class than the Soul's.

1. **Load**: startup with no `TXT data issue` line and no assertion; a game entered.
2. **Unlock**: `cheat spawn boh,typ=u,inv=0` and one class token; Cube both: the Beacon shows Tier 1 of the line.
   Cube again with one token: nothing happens, the token stays, and the core-events status `refusals` rises by one.
3. **Upgrade**: 2 tokens give Tier 2 and the Tier 1 line is gone (no `+0` or negative line). A wrong count (3 tokens on
   Tier 1) does nothing. Repeat to Tier 10; 10 tokens on Tier 10 does nothing.
4. **Summon**: move the Beacon to the inventory's lower four rows (`cheat spawn ft1,inv=3` puts tokens straight into
   the cube), then cast the Beacon skill outside town: the Soul appears in the class's art and gear, follows, and casts every skill of its
   loadout (one screenshot or log line per skill). The game shows no stats
   for a friendly unit, so a passive (`NU` mode) needs a log line; for the Amazon Soul's Penetrate it is the trace below,
   which also shows her Inner Sight (a skill with no damage).
5. **Cap and coexistence**: cast again: one Soul remains. A Valkyrie, Decoy or Shadow Master (or the class's own summon)
   coexists and behaves as before.
6. **Persistence**: Save and Exit, re-enter: the Beacon keeps its tier, the Soul can be summoned again.
7. **Multiplayer**, where a pair slot is available: a second player sees the Soul and its casts.

## The Amazon Soul trace

Start the game with `PD2RX_SOUL_TRACE=1` in its environment (a slot inherits it from the shell that runs `live_slot.py open`).
The host's core-events (`plugin/core-events/ubers/soul_trace_part.cpp`) then writes one line to `core-maps.log` for each
Amazon Soul summoned, read from the live unit:

```
soul-trace: Amazon Soul tier 1 (class 1340, unit 57) of <character>: Penetrate level 2 (base 2), attack rating +45% from Penetrate, +45% in all
```

- It is off by default; the core-events status line `soultrace` says whether it is on.
- `unread` is a value the unit did not give after five tries (about a second), not a zero.
- By the tables, tier n has Penetrate level 2n, and level L adds 35 + 10 x (L - 1) % attack rating: +45% at Tier 1, +225% at Tier 10.
- Her Inner Sight does no damage, so no hit line shows it. The trace writes one line for each monster her cast reaches,
  with the defense reduction and duration it carries (stat 31 is defense). The line is written before the game's own
  rule for a state already there, so it does not prove a mark: a monster with a higher-level Inner Sight keeps that one:

```
soul-trace: Amazon Soul tier 3 (class 1342, unit 57) of <character>: Inner Sight (skill 8, level 6) reached monster 19 (unit 83), carrying stat 31 -165 for 700 frames
```

  A cast that reaches no monster writes none. She picks Inner Sight only for a target that does not have it yet, and it
  loses 10 points in her choice while an enemy is within 5 subtiles. The random part of the choice is 20 points at Tiers 1
  and 2 and 80 from Tier 3 (`aip2`), so a Tier 1 Soul in a melee crowd hardly ever casts it: check it at Tier 3 or higher,
  with few monsters more than 5 subtiles from her.
- A joined TCP/IP client writes no line; the host writes it for every player's Soul.
