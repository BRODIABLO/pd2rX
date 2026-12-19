# Soul skill adaptation for pd2rX

This design maps seven retired My Reimagined Soul lines to pd2rX at
`2afd7d0d18c0f8c99ef1506d98295b0241990194`. The Beacon, unlocks, pet limits, ID allocation,
production edits and live qualification belong to the parent port.
[Skill adaptation ticket](https://github.com/BRODIABLO/Diablo/issues/910),
[parent port](https://github.com/BRODIABLO/Diablo/issues/300),
[ID decision](https://github.com/BRODIABLO/Diablo/issues/839).

## Roster and provenance

- **My Reimagined (MR)** at `ca42c8a4e3e086b19330688d8b598f290e7e8388`, Studio `source/tables` under
  `Reimagined/Reimagined.mpq`. Expansion `monstats.json` has 70 Soul monsters on
  `ShadowMasterNoInit`. Its base bank has none. The reference behavior comes from expansion
  `skills.json`, `missiles.json`, `states.json` and the summoned monster rows.
- **ReMoDDeD RMD-MP, build 81914** from the installed `RMD-MP.mpq` archive directory. The 70
  `monstats.txt` variants use `ShadowMaster`. Every skill name, mode and level agrees with MR,
  including both exceptions below. The donor `skills.bin` has a 4-byte count of 763, followed by
  644-byte records. Within a record the name is at byte 2, `aitype` at 624, and signed `aibonus` at
  626. The binary read covers identity and AI metadata. The behavior comparison uses MR and pd2rX
  source fields. All 44 donor `aitype` values agree with the final MR expansion bank.
  The audited binary SHA-256 is `8f1096814295daf0a495534616f3c7188e326c91bd1b7c01f9b48aa7fbfcd357`.
- **Reconciliation.** The historical [#300 list](https://github.com/BRODIABLO/Diablo/issues/300)
  names the complete set. Its prose count of 37 `Sum*` names and 43 total is off by one.
  Four lines have seven slots and three have six, giving 46 assignments across the seven Tier 1
  rows and 460 across all tiers. Deduplicate `SumCharge` (30 assignments across Amazon, Paladin and
  Barbarian) to get 44 names, with 38 `Sum*` and six Amazon names. Only the six Amazon names exist
  verbatim in pd2rX, all with blank destination `aitype`. Donor Penetrate is passive at type 0.
  Each line has stable membership and slot order at all ten tiers. Slot 8 is empty throughout.
- **Progression.** Each populated slot uses `2 × tier` in both references except `sormon1` Meteor,
  which is level 20. Its progression is 20, 4, 6, 8, 10, 12, 14, 16, 18, 20. The proposed monotonic
  curve starts Meteor at 2, pending Vincent's decision. Assassin Cloak uses `SC` at Tier 1 and
  `A1` at tiers 2–10. Test both animation modes independently of the buff and AI type.

## Casting and shared behavior

The ordered tables specify each loadout. **Equivalent** uses an existing row with the same core
role. **Dedicated** identifies a pd2rX template for a Soul-only AI binding or variant.
**Substitution** changes the reference behavior and needs approval where flagged. A blank active
`aitype` still needs Soul-specific AI handling. A dedicated numbered row is pinned in `pd2rx/identities.toml`.

- A Soul uses `ShadowMasterNoInit` (row 143) with its own level and skills. D2MOO's row 106 init
  injects the owner's class skills through a pet-type filter. Row 143 sets the summoning skill
  level without injecting skills. The pd2rX row-106 wrapper also sets the first skill active and
  applies the summoning row's `sumskill1–5` formulas. Verify the row-143 initializer and `aip8`
  on the captured target before relying on row-106 behavior. Donor `aip8` indices refer to the
  donor's own summon skill rows.
  [Pinned D2MOO AI source](https://github.com/ThePhrozenKeep/D2MOO/blob/19019806df7f3e877fa105b05395d1e3597e2316/source/D2Game/src/AI/AiThink.cpp#L14230).
- The shared think scores castable skills. D2MOO gives examples of type 1 self-buffs with state
  checks, 2 target debuffs, 3 sentries, 4 close or melee, 5 ranged, 11 ranged with crowd scoring, and
  13 mobility with distance and retreat checks. In pd2rX Core Rules the shared think has changes to
  buff selection, owner targeting, basic attacks, crowd step, fallback and leash. Its forced
  `buff casts` branch skips a native in-combat buff path, so measure uptime in and out of combat.
  The Shadow Warrior eligibility routine is separate. pd2rX's idle-reselection override targets
  Shadow Master class 418, so Souls retain D2R's owner-area reselection.
  [Core Rules source](../../plugin/core-rules/summon_ai.cpp),
  [#848 qualification](https://github.com/BRODIABLO/Diablo/issues/848#issuecomment-7598676735).
- A global `aitype` edit can open new entries to row-106 owner-class users such as Valkyrie,
  Decoy and Shadow Master. If the row's formulas or missile fields also change, player casts and
  existing monster casters can change with it. Keep behavioral edits in Soul-local bindings or
  variants. Existing Assassin rows already have AI types and still need ownership and
  state-interaction checks.
- Verify equipment and `Sk#mode` against `monstats2`, the sequence table, item-type gates and hand
  selection. Resolve hard-point formulas and pet/mastery stats on the caster. The missile's
  `Skill` backreference, child links, hit delay and `HitShift` can change how a Soul variant deals
  damage. The mapping uses source fields as evidence of intent and prerequisites.

## The seven loadouts

The type column is ReMoDDeD's original `aitype`. Names in the candidate column are exact
pd2rX table keys. Each existing row is either a candidate for reuse or a template for adaptation.

### Amazon (`amamon`)

Lightning javelin skirmisher with poison, a defense debuff, passive accuracy and a gap closer.

| MR skill | Type | pd2rX candidate | Strategy | Behavior and cast dependency |
| --- | ---: | --- | --- | --- |
| `Charged Strike` | 4 | `Charged Strike` | Dedicated | A1 melee plus `chargedstrikebolt` lightning spray, start/do 6/11. Verify a javelin or spear and attack mode. Destination count cap 12 versus MR 24. `Valk Power Strike` provides a working type-4 monster lightning nova with a different shape. |
| `Lightning Strike` | 4 | `Lightning Strike` | Dedicated | A1 melee hit with bouncing `lightningstrike`, 10/14. Destination jump formulas differ. Verify adjacent targets as well as first contact. |
| `Lightning Fury` | 11 | `Lightning Fury` | Dedicated | A1 thrown javelin and on-hit lightning bolts. Trace `lightningfury` and its children, quantity and branching. The Core Rules multishot cap contains a special case for ID 35. |
| `SumCharge` | 5 | `SerpentCharge` | Dedicated | Physical gap closer, 31/67 and `seq_serpentcharge`. The target row has blank AI type. Player Charge uses 72/180. Share the monster template with Paladin and Barbarian and qualify their equipment and sequences independently. |
| `Inner Sight` | 2 | `Inner Sight` | Dedicated | SC area debuff, do 6, target state `innersight`. Both lower defense. The second stat is `damageresist` in MR and `item_tohit_percent` in pd2rX. Decide on the physical-resistance effect. |
| `Plague Javelin` | 11 | `Plague Javelin` | Dedicated | A1 physical projectile and `plaguejavelin → plaguejavcloud` poison. HitShift 3 in both, base poison length 75 frames in pd2rX versus 150. Verify the cloud on a monster thrower. |
| `Penetrate` | 0 | `Penetrate` | Equivalent | Passive `penetrate` state and `item_tohit_percent`. Keep type zero and the NU grant. Measure hit odds after the monster initializer grants the skill. |

### Sorceress (`sormon`)

Ranged cold, fire and lightning caster with reactive protection.

| MR skill | Type | pd2rX candidate | Strategy | Behavior and cast dependency |
| --- | ---: | --- | --- | --- |
| `SumFrozenOrb` | 5 | `Frozen Orb` | Dedicated | SC traveling cold orb, `frozenorb → frozenorbbolt / frozenorbnova`. Same base cold fields and HitShift 7. Destination missile range 45 versus 30, with an explicit explosion link. Check pass-through and shatter. |
| `SumFireBall` | 5 | `Fire Ball` | Dedicated | SC fire splash via `fireball`. MR do 8 uses a hard-point-dependent shot count, while pd2rX dispatches a single primary missile. `Tainted Fire Ball` is a type-11 monster fallback with different scaling. |
| `SumShiverArmor` | 1 | `Shiver Armor` | Dedicated | Self defense and cold retaliation on melee attack, do 18 and `shiverarmor`. Destination has faster block where MR has physical reduction. |
| `SumChainLightning` | 5 | `Chain Lightning` | Dedicated | SC targeted lightning chain, do 26 and `chainlightning`. Destination formulas cap jumps differently. Check pack and single-target scoring. |
| `SumTGodWrath` | 11 | `Thunder Storm` | Dedicated | Self state with intermittent enemy strikes, start/do 13/29, state `thunderstorm` and missile `thunderstorm1`. Check type 11 with a target and persistence afterward. Moving to type 1 changes the trigger. |
| `SumBlizzard` | 11 | `Blizzard` | Dedicated | SC targeted cold storm, do 28 and `blizzardcenter` with shard children. Check ground targeting, timing, shard count and repeated collision. |
| `SumMeteor` | 11 | `Meteor` | Dedicated | SC impact and `meteorcenter → meteorfire`, do 28. Destination center range is 15 frames versus 30 and the destination skill lists both physical and fire base damage. Verify impact separate from fire patch and resolve the Tier 1 anomaly. |

### Necromancer (`necmon`)

Magic and poison caster with personal armor, walls and party-facing curse support.

| MR skill | Type | pd2rX candidate | Strategy | Behavior and cast dependency |
| --- | ---: | --- | --- | --- |
| `SumBoneSpear` | 5 | `Bone Spear` | Dedicated | SC piercing magic line, `bonespear`, do 8. MR uses one spear plus a stat bonus. The destination adds spears at levels 15 and 25. The ordinary Soul curve would get a second spear at Tier 8. Decide on the breakpoint. |
| `SumPoisonNova` | 4 | `Poison Nova` | Dedicated | Self-centered poison ring, do 22 and `poisonnova`. Same base HitShift 4 and length 50 frames. Check that type 4 brings the Soul within damaging range. |
| `SumBoneArmor` | 1 | `Bone Armor` | Dedicated | SC self physical absorption with `bonearmor`, pool and max-pool stats and `absorbdamage` event. Verify refresh and caster-local scaling. |
| `SumTeeth` | 5 | `Teeth` | Dedicated | SC cone of magic missiles, do 8 and `teeth`. Compare spread, number and scaling, including destination HitShift 7 versus MR 8. |
| `SumBonePrison` | 5 | `Bone Prison` | Dedicated | SC target enclosure, 19/62 and `bonewall` with `BoneWall` AI and pettype `none`. Destination adds attacker-takes-damage support. Check tiles, player pathing, wall life and cleanup. |
| `SumLifeTap` | 2 | `Life Tap` | Dedicated | SC target curse, do 30, state `lifetap` and a damaged-in-melee event. Destination reads Curse Mastery. Confirm party healing, caster skill values and curse overwrites. |
| `SumWeaken` | 2 | `Weaken` | Dedicated | SC target curse, do 30 and `weaken`. Both reduce enemy damage. Destination reduces defense where MR affects magic resistance, changing magic-party damage. |

### Paladin (`palmon`)

Shielded frontliner with physical melee and ranged holy magic.

| MR skill | Type | pd2rX candidate | Strategy | Behavior and cast dependency |
| --- | ---: | --- | --- | --- |
| `SumBlessedHammer` | 4 | `Blessed Hammer` | Dedicated | SC self-centered orbital magic, do 73 and `blessedhammer`. Type 4 favors close casting. Verify spiral hits with enemies in different positions. |
| `SumShieldToss` | 5 | `Smite` | Substitution | MR do 26 uses `pala_shieldthrow` hit 12 for ranged physical shield strikes and retargeting. The missile is absent in pd2rX. Smite preserves shield offense and changes to aimed melee with shield requirements, knockback and a proposed type-4 assignment. A dedicated shield missile preserves range and needs ID approval. |
| `SumHolyShield` | 1 | `Holy Shield` | Dedicated | SC self block, 36/18 and `holyshield`. Use destination block and defense as the benchmark. Verify shield equip, defense, block mode and MR's added passive magic damage separately. |
| `SumSacrifice` | 4 | `Sacrifice` | Dedicated | A1 physical hit and self-cost, 29/64. The listed missile is `pala_bloodsplash` in MR and `sacrificecorpseexplosion` in pd2rX. Check self-cost and the kill-splash trigger when a Soul kills. |
| `SumFoH` | 11 | `Fist of the Heavens` | Dedicated | SC unit-target do 80, `fistoftheheavensdelay → fistoftheheavensbolt`. MR impact is magic. Destination impact is lightning and children are magic, with changed ally collision and hit handling. Approve lightning coverage or keep a dedicated magic impact. |
| `SumCharge` | 5 | `SerpentCharge` | Dedicated | Same physical charge template as Amazon. Check shield/weapon handling and interruption back to A1. |

### Barbarian (`barmon`)

Physical bruiser with party defense, area attacks, melee pressure and movement.

| MR skill | Type | pd2rX candidate | Strategy | Behavior and cast dependency |
| --- | ---: | --- | --- | --- |
| `SumGroundRender` | 11 | `Leap Attack` | Substitution | MR physical lob, start 39, `chasm_break → chasm_breaksec` with temporary damage and leech modifiers. The missile is absent in pd2rX. Leap Attack supplies physical area via `leapattacknova` and needs an aimed type-5 binding and its own sequence. It moves the Soul into melee and overlaps Charge's role. |
| `SumShout` | 1 | `Shout` | Dedicated | SC area defense, do 68 and `shout` carrier and state. Verify aura recipient filtering and effects on stronger player Shout. |
| `SumCharge` | 5 | `SerpentCharge` | Dedicated | Same physical charge template as Amazon. Check equipped hand and differentiate the single charge hit from area and spin attacks. |
| `SumFanOut` | 11 | `Goatman Cleave` | Substitution | MR physical melee fan, start/do 68/70 with two melee hand slots. Existing monster Cleave is type 4, 68/164 and requires a melee weapon. It changes the hand selection, arc and selection timing. |
| `SumBash` | 4 | `Korlic's Bash` | Equivalent | Existing type-4 monster weapon hit, A1 and 32/2. Player Bash uses do 190 and state `bash`. Verify displacement and independence from player Stun ranks. |
| `SumWhirlwind` | 13 | `MonWhirlwind` | Dedicated | Physical spin, 38/76 and `seq_ancientwhirlwind`. Template has blank type and lacks explicit stop 1. Param3 is 1, consumed by the PD2R hit-timer hook. Test stop and benchmark hits. Talic's boss row uses do 168 and escalation mechanics. |

### Druid (`drumon`)

Elemental caster with aimed ground fire, physical/fire hybrids, cold wind and absorb.

| MR skill | Type | pd2rX candidate | Strategy | Behavior and cast dependency |
| --- | ---: | --- | --- | --- |
| `SumLandslide` | 5 | `Eruption` | Dedicated | SC aimed ground fire, do 28 and `erruption center → erruption crack 1`. Same base fire fields, with a different center lifetime and skill delay. Verify ground placement. |
| `SumCycloneArmor` | 1 | `Cyclone Armor` | Dedicated | SC self absorption, `cyclonearmor`, do 18 and armor-pool stats. Verify fire, cold, lightning and any destination physical reduction on a monster caster. |
| `SumVolcano` | 5 | `Volcano` | Dedicated | SC aimed ground field, physical/fire, do 123 and `volcano → volcano debris 2`. Check both damage components and destination NextDelay 6 versus MR 10. |
| `SumRootCause` | 5 | `Cold Fissure` | Substitution | MR do 118 uses `twister` for moving cold projectiles. Cold Fissure keeps cold via do 28 and ground cracks, with fixed placement and a local delay. A dedicated cold Twister can preserve the traveling fan. |
| `SumTornado` | 5 | `Tornado` | Dedicated | SC traveling wind, do 118 and `tornado`. MR is cold with chill, while the destination is physical with different range and hit delay. Preserve cold on the dedicated template or approve the physical replacement. Check the missile's skill backreference. |
| `SumBoulder` | 5 | `Molten Boulder` | Dedicated | SC traveling physical/fire projectile, `moltenboulderemerge` into rolling, impact, fire path and flying-rock missiles. Verify collision, knockback and lingering damage. |

### Assassin (`assmon`)

Lightning, fire and cold trapper with self defense, speed and a persistent shock zone.

| MR skill | Type | pd2rX candidate | Strategy | Behavior and cast dependency |
| --- | ---: | --- | --- | --- |
| `SumCBSentry` | 3 | `Charged Bolt Sentry` | Equivalent | Type-3 ground trap, do 45, `chargeboltsentry → BoltSentry → sentrychargedbolt`. Compare shot cap, mastery and range (MR missile 98 versus pd2rX 32). |
| `SumInfernoSentry` | 3 | `Inferno Sentry` | Substitution | MR `flameburstsentry → FlameburstSentry` emits `flameburst_spawn → flameburst_nova_spawn → flameburst_homing_hit`. pd2rX type 3 creates `infernosentry → mon inferno sentry`, 53/95 and `inferno sentry 1/2`. Fire coverage changes from a homing burst to a directed stream. |
| `SumBladeShield` | 1 | `Blade Shield` | Equivalent | Self periodic close physical hits, `bladeshield`, 28/54 and `blade shield attachment`. Destination uses source damage 32 versus MR 96 and changes the damage missile skill link. Check weapon scaling and proximity. |
| `SumCloak` | 11 | `Lesser Fade` | Substitution | MR is a self `fade` buff, do 18 with elemental resistances, curse resistance and physical reduction. Cloak of Shadows uses a target debuff. Lesser Fade has the same `fade` state with type 1 and lower values. Check Quickness and the tier-mode exception. |
| `SumQuickness` | 1 | `Quickness` | Equivalent | Type-1 self move and attack speed, do 18 and `quickness`. Test shared state-group priority to prevent excessive switching. |
| `SumGlacialSentry` | 3 | `MonGlacialSpike` | Substitution | MR creates `glacialburstsentry → GlacialBurstSentry → glac_spawn → glac_1…glac_4 / glac_impact`. Monster Glacial Spike supplies a cold freeze projectile with a proposed type-5 assignment, losing the persistent sentry. Preserving the three-trap identity requires a dedicated cold emitter and pet route. |
| `SumShockField` | 11 | `Shock Field` | Equivalent | Type-11 lightning zone, do 43 and `shock field in air → shock field on ground`. It creates a missile field. Compare duration, damage rate and local delay. |

### Trap and shared state checks

The two target sentry templates use `assassintrap`, a cap formula of
`5 - stat('pvp_disable'.accr)`, and `AssassinSentry` emitters. MR uses
`5 + stat('extra_traps'.accr)`. Verify the owner of each spawned unit and who pays its cap.
Compare Soul traps with player traps and ordinary Shadow Master traps when the owner is an
Assassin, and then use an owner of another class. Confirm child cleanup when the Soul is
replaced. Read the actual emitter's hit, damage source, mastery and allegiance.

Check self-buffs on the Soul (including the Fade/Quickness state group), ally buffs on the
intended recipients and debuffs on enemies. Check stronger player curse or Shout interaction
before enabling automatic casts. Include a party member or their pet in the observation.

## Owner decisions before production

| Decision | Proposed benchmark | Behavior at stake |
| --- | --- | --- |
| Skill identity and AI | Prototype Soul-local assignments, then pin dedicated rows or strings in `pd2rx/identities.toml`. | Global AI assignment can change the spells selected by ordinary Shadow Master, Valkyrie and Decoy. |
| Tier progression | Start Tier 1 Meteor at 2 and evaluate the destination Bone Spear extra-shot breakpoint. | The original Meteor starts at level 20, then drops to 4. A second spear at Tier 8 changes hit count. |
| Amazon and Necromancer support | Start with destination Inner Sight and Weaken, with Life Tap and Bone Prison party checks. | Physical and magic amplification changes. Wall placement and curse overwrites affect allies. |
| Paladin | Compare shield toss versus melee Smite, and lightning versus magic FoH impact. | Range of physical offense and elemental coverage. |
| Barbarian | Compare Leap Attack and Goatman Cleave with the donor's ranged strike and melee fan. | Movement, coverage, weapon use and time spent in melee. |
| Druid | Keep cold on Tornado and compare Cold Fissure against a cold Twister variant. | Cold coverage, hit geometry and crowd control. |
| Assassin | Preserve the cold trap if an approved emitter path can support it. Benchmark Lesser Fade. | Glacial Spike preserves cold and loses the persistent trap. Inferno changes fire emission. Buff priority and trap cap can affect both Soul and player. |

For production, use an owner of another class and confirm the Soul selects and casts its own
skills. Compare with a matching-class owner, including existing summons using the same AI.
Record accepted targets, equipment, animation, damage type, caster scaling and each effect's
recipient. Test Tier 1, the flagged breakpoints and Tier 10, plus upgrades, save/re-entry and
child cleanup. The design records offline source behavior and leaves runtime qualification
with the parent port.

## Replay

From the pd2rX checkout, substitute the two audited source locations. Add `--trace` for the skill
fields, summoned monster/emitter rows and recursive missile links on both sides. The script
compares all 560 possible slots across the two sources and checks each documented destination key.

```powershell
py -3.12 -B pd2rx/tools/soul_skills.py --studio '<My Reimagined Studio source/tables>' --donor '<RMD-MP excel>'
```
