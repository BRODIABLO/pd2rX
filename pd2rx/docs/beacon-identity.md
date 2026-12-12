# Beacon identity and persistence (#909)

The version-6 extended item format carries a 16-bit stat ID and a 32-bit layer when `Save Param Bits` is set. The current `oskill` property uses function 22 and writes `item_nonclassskill` (97), whose table still declares 9 `Save Param Bits` and 9 `Send Param Bits`. Those fields describe different paths. A nine-bit path aliases skill 687 to 175. In the offline extended-save check the item recovered skill 687, Teleport (54), and its 199 Soul Points before and after simulated upstream additions. A Loader 1.4.1 diagnostic on a different slot source passed equip, save, reload and the Amazon Soul field cast with plain-append IDs (see [Native diagnostic](#native-diagnostic)). A run of this PR's fixed-start projection is still open. [#909](https://github.com/BRODIABLO/Diablo/issues/909) · [#839](https://github.com/BRODIABLO/Diablo/issues/839)

## Sources and limits

- pd2rX base `2afd7d0d18c0f8c99ef1506d98295b0241990194` tracks PD2R `af91c6ca7f1ac37e75e7d83bc1864c30998411fc`. `mod.json` enables extended saves. `tools/tests/test_item_skill_param_bits.py` checks the smallest declared Save/Send width for item property references. The generated probe has no row in those tables. A future live candidate needs a corresponding check for the selected path. [Extended saves ADR](../../docs/adr/0003-extended-saves-from-day-one.md) · [PD2R property test](../../tools/tests/test_item_skill_param_bits.py)
- The version-6 codec's `_read_list` and `_write_list` consume 32 bits per parameter and the row's original `Save Bits` per value. Its format reference documents native item evidence from Loader 1.4.0-beta. The codec uses zero-based 16-bit unique `qid` values and 16-bit item-stat IDs, with `0xffff` terminating a stat list. Its broader corpus predates the current Loader 1.4.1 slot pin. [Pinned toolkit format and evidence](https://github.com/synpoox/d2rAI-toolkit/blob/6918caf2e6ca7fc58b4ac35090229e9fd38cd540/knowledge/saves.md#extended-items-version-6-d2rloader-140) · [Pinned codec](https://github.com/synpoox/d2rAI-toolkit/blob/6918caf2e6ca7fc58b4ac35090229e9fd38cd540/modkit/save_items.py)
- Retired My Reimagined at `ca42c8a4e3e086b19330688d8b598f290e7e8388` provides the representative data. `Soul_Tracker` (492) has 11 `Save Bits`, `Save Add` 10, no item parameter, and 16 `Send Bits`. `AmaSummon` (894) uses `amamon1`, pet type `amasum`, and field casting. pd2rX already uses 492–500. At 492 it has `map_glob_add_mon_vamp`, while 496 is `extra_bonespears` and 500 is `mon_cooldown2`. The earlier My Reimagined Preview 3 replay recovered Tier II through `item_nonclassskill` layer 895 and later showed 199 points plus Teleport after re-entry. It establishes what that historical build did. [Retired pilot and Loader evidence](https://github.com/BRODIABLO/Diablo/blob/5929e12b6a724c79d6db1a1bea57779f1f69c9e1/projects/reimagined/heyday/stages/04-beacon-and-souls/README.md)
- `modifierlist_skill` (350) separately uses nine `Send Bits` for a skill ID stored as a **value** on an aura state. The earlier high-ID monster cast assertion is evidence to trace this path for any high-ID Soul buff. Item sent layers, aura-state values, bound skills, stash, and TCP/IP each need their own checks when relevant. [Retired cast assertion analysis](https://github.com/BRODIABLO/Diablo/blob/5929e12b6a724c79d6db1a1bea57779f1f69c9e1/projects/reimagined/heyday/stages/04-beacon-and-souls/ISSUE-300-SKILLS2009-ASSERT.md)

## Offline reproduction

`beacon_identity.py` uses in-memory records derived from the current tables. The offline carrier uses Annihilus's existing charm base and a synthetic unique record. The simulated summon uses a Valkyrie-derived skill and monster identity. The disposable Amazon is derived from the pinned game-written QA Amazon save. The item writer emits a new `.d2s` and linked `.d2rl`, and the existing pd2rX validator verifies the checksum, hashes, and pair linkage. Decoding and re-encoding the inventory yields the same bytes on both projected banks. The optional save mode imports the toolkit's `modkit/save_items.py`.

Starts below are per-run projections: each is the current maximum plus the provisional reserve (`RESERVE`), recomputed on every run, and none is a pinned allocation. Pinning real starts is the [#839](https://github.com/BRODIABLO/Diablo/issues/839) decision. Figures are at pd2rX `main` `d10aa8af189153d98719fa82abff4d5163497db7` and drift with each upstream sync.

| Namespace | Current | Projected probe ID | ID after growth |
| --- | ---: | ---: | ---: |
| `skills` | 683 records | 687 | 687 |
| `itemstatcost` | 655 records | 659 | 659 |
| `uniqueitems` | 521 records | 525 | 525 |
| `monstats` | 1,323 records | 1,327 | 1,327 |
| Strings | Highest ID 51,710 | 51,715 | 51,715 |

The simulation consumes two of four provisional padding records in each table and adds two upstream string IDs after the current highest one, then rechecks the string range and collisions; a fifth addition would cross the reserve and the check refuses. Ordinary appending would have put a custom skill at 683 before those additions and 685 after them. The fixed start keeps it at 687 in both bank layouts. The probe rejects a changed upstream identity prefix, a full reserve followed by another upstream addition, and a colliding custom name, string `id`, or string `Key`. The four-slot reserves and all displayed IDs are experiment inputs.

The eight pinned class fixtures validated as existing v6 save pairs. Their 61 root items re-encoded byte for byte and their inventory, character stats, and class skill bytes stayed equal across the original and both projected banks. The disposable archive recovered unique 525 with stat 97 at layers 54 and 687, both rank 1, and stat 659 with value 199. The emitted archive is an offline codec round trip. The QA corpus covers existing starter inventories, with broader game-written gear covered only by the toolkit's own documented tests. [QA fixtures at the lane base](https://github.com/BRODIABLO/Diablo/tree/5929e12b6a724c79d6db1a1bea57779f1f69c9e1/tools/agent-workflow/gameplay/fixtures/characters)

From the pd2rX repository root, the in-memory projection runs with `py -3.12 -B pd2rx/tools/beacon_identity.py`. To include the saves, point `$toolkit` to a checkout of the commit pinned in `toolkit.version`, `$characters` to the Diablo fixture directory linked above, and `$scratch` to a fresh lane scratch path outside pd2rX and all live save directories.

```powershell
$env:PYTHONPATH = $toolkit
$fixtures = foreach ($save in Get-ChildItem -LiteralPath $characters -Recurse -Filter '*.d2s') {
    if ($save.Directory.Name -like 'class-*') { '--fixture'; $save.FullName }
}
py -3.12 -B pd2rx/tools/beacon_identity.py --out $scratch @fixtures
py -3.12 -B -m unittest discover -s pd2rx/tests -p test_beacon_identity.py
```

## Requirements for an allocation decision

| Namespace | Identity and admission requirements |
| --- | --- |
| Skills | Freeze the compiled row ordinal and its matching `*Id` in each supported data bank. Confirm newly assigned rows have blank class ownership where appropriate so the class-skill array neither grows nor shifts. Resolve `oskill`, `skilldesc`, monster references, client sends, hotkey bounds, and aura-state paths against the same ID. |
| Item stats | Freeze the row ordinal, `*ID`, width, parameter presence, `Save Add`, grouping, and signedness of every published item stat. Use the extended ID bank and reserve `0xffff`. Prove the intended end-to-end point range and check stash transfers. Changing value width or adding a parameter to an existing serialized row can shift the rest of an older record. |
| Uniques | Freeze the unique item's compiled zero-based ordinal and base item code and verify the resulting extended `qid`. `Expansion` is a table separator. Use stable keys that distinguish same-name variants and check the compiled ordering. Check the cube copies the intended instance during deposit and unlock. |
| Monsters | Pin destination `monstats` row identity and check `*hcIdx`, the summoned class, `BaseId`, assets, pet type, AI, and numeric plugin consumers. Locate the position in the compiled bank. The offline probe resolves the monster through the skill's symbolic `summon` field. Persistent follower class IDs would need their own proof if a plugin saves pet records. |
| Strings | Reserve explicit IDs separately from table positions. Check every localization file for collisions by both numeric `id` and intended `Key`, including keys with existing locale overlays. Prove lookup and the compatible range in the target loader. Track upstream headroom against the reserved interval. |

Prefer a generated fixed-start projection if native tests confirm valid inert fillers and sufficient capacity. Keep PD2R's ordered prefix and put pd2rX records at manifest IDs. Fill only the space between upstream's end and the first custom ID. An upstream append replaces one filler and preserves all later published identities. An upstream collision or exhausted reserve stops sync for an owner decision. Keep removed published records as inert, width-compatible tombstones where format and runtime behavior permit. A genuine sparse scheme would avoid padded records, but needs compiler/runtime proof for each table. Reallocating a colliding suffix would require an explicit migration for characters and stashes plus coordinated client/server identity during the transition.

Extend `pd2rx/tools/check_customizations.py` only after approval of production allocations. Have it validate an allocation manifest by namespace, stable key, numeric ID, and where applicable an immutable serialization signature. Validate the compiled order separately from comments, verify the whole upstream prefix against the recorded sync base, enforce exact generated fillers and tombstones, check symbolic and numeric consumers, and fail on any unregistered change. Include `monstats` explicitly. The generic numbered-table list presently omits it. The checker and CI should validate last available capacity and refuse the first append that crosses it. Keep exceptions limited to the approved manifest entries and enforce global string ownership across files. [Current checker](../tools/check_customizations.py)

Extend `pd2rx/tools/upstream_sync.py` to merge the incoming upstream source and generate the pd2rX projection from the pinned allocations, before running the register and layout gates and updating the tracked upstream revision. Require the same existing ID map and save schemas before and after regeneration. Test append, reordering, string-key and ID collision, reserve exhaustion, and repeatable builds. Hold automation on a collision or upstream edit that changes the interpretation of shipped IDs. [Current sync](../tools/upstream_sync.py)

## Native diagnostic

The approved release-compatible diagnostic in [#909](https://github.com/BRODIABLO/Diablo/issues/909) ran on slot source `1b8429ba8ec2e1dada365342b51ab44b9d3630e9` with D2RLoader 1.4.1 and a disposable Amazon. Equip, save, reload and the Amazon Soul field cast passed. The game-written v6 pair kept layer 683 (above 511) and stat 655 = 199 under 9-bit `item_nonclassskill` declarations. The Teleport control cast raised assertion `2E513CD85DB4B145` ([#932](https://github.com/BRODIABLO/Diablo/issues/932)).

Limits: it ran on a different source than this PR's head; it used plain-append IDs 683/655/521, not the projected 687/659/525; and the Teleport control failed, so the control is unqualified.

## Governed live proof still required

Only a run of the fixed-start projection is open. Exact-head runs now build through the release-bin fallback ([#962](https://github.com/BRODIABLO/Diablo/issues/962)), so [#929](https://github.com/BRODIABLO/Diablo/issues/929) no longer blocks them.

1. With approval for a test-only overlay, build one real field-cast Amazon summon and Beacon from the final pd2rX PR base at the projected IDs; pin each changed build file's hash. Use `live_slot.py open --ref <full PR head> --candidate <mod-relative path>=<file>@<sha256>` to stage them in a disposable slot.
2. Repeat the Save and Exit and re-enter check from the diagnostic, with a known low-ID oskill control that casts without the #932 assertion. The proof is the game-written pair recovering the progression value and both layers, plus the field cast.
3. Keep the receipt and verdict with the exact PR source commit and candidate hashes. A passing run qualifies the projected IDs for this experiment only; production allocation needs its own approved scope.

## Adopted allocation (#912)

Vincent approved the fixed-start scheme on 2026-12-11 under [#912](https://github.com/BRODIABLO/Diablo/issues/912): 16 inert filler rows in each of `skills`, `itemstatcost`, `uniqueitems` and `monstats`, custom strings from 60000, a manifest (`pd2rx/identities.toml`, empty), and a checker and sync that refuse rather than renumber (see the README, Identities). The four-row reserves and the displayed IDs above are #909's probe inputs; the probe is unchanged. The native proof that the engine reads the filler rows is still a game check, due before the first real allocation.
