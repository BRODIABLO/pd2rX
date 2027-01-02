# Controller controls

## Lightning UI

The controller inventory, stash, vendor, mercenary equipment and hiring panels use the controller layouts.
Engraved Bronze changes their outside frames. The focus indicator and the hiring list remain separate from the frame.
Keep the native selection, scrolling and back controls. No new binding is required.

The fullscreen review covered the visual candidate. Offline checks cover both texture qualities and frame joins.
Controller focus at both ends of the hiring list, scrolling, equipment swaps and stash tab navigation still need
an in-game check with a controller.

Every controller control the mod ships: D2R's own binds and ours. pd2rX no longer ships the Controller QOL Updates companion (#1160), so D2R's native binds apply wherever a row is missing.
Status is from the [controller audit](research/controller/controller-audit.md) and the merged controller PRs.
"Untested" means no in-game check yet. Parent issue: [#340](https://github.com/Project-Resurrected/pd2-resurrected/issues/340).
Decoy (#2068): core-rules sends a Decoy cast beside the character to the nearest enemy within 20 subtiles.
Native aim per skill (#4126): `files/data/hd/global/excel/controllerskillsettings.json` is D2R's own file, one skill per line, keyed by skill id. A new class skill needs an entry there: without one D2R aims it at no unit and puts it 2 tiles in front of the character. Copy the entry of the closest D2R skill (`targetGroup` 0 enemies, 1 corpses, 8 enemies and allies).
To drive the pad in a game slot, see [Driving the pad](agents/game-check.md#driving-the-pad).


Source: **PD2 mirror** (PD2's bind), **D2R native** (D2R's bind, unchanged), or **Our own**.
No control is a PD2 mirror yet; see [PD2 binds](#pd2-binds) for each PD2 bind's status.

| Control | What it does | Works in | Source | Status |
|---|---|---|---|---|
| RB / LB | Show / hide the [death summary](loader-1.4.md#death-recap) | death screen | Death Recap | manual only, unavailable after revival (#3452) |
| D-pad up / down, left / right | Inspect sources, inspect damage types | death summary | Death Recap | #3449 |
| START | Continue after death | death screen | D2R native | unchanged (#3449) |
| Left stick | Moves the character | world | D2R native | works (audit, section 1) |
| A | Interacts with a world object (altar, portal, map device); picks up and places items | world, inventory | D2R native | works (audit, sections 1 and 2; #1449 for the 10 x 8 grid) |
| X | Tapped on a focused stash item, drops it on the ground at the character's feet, a stack whole; held, it seems to move it to the inventory (the help bar, cut off on screen, reads "X ...op (Held to Move to I...") | stash | D2R native | tap: works (#1637); hold: untested. A 40-Eld stack tapped with X in the Personal tab left the stash and lay on the ground as "40x Eld Rune"; nothing is lost, but the ground is hidden while the stash is open |
| D-pad | Drinks belt potions. The harness pad's D-pad moved no inventory focus (#1449); D2R's D-pad moves focus in the altar panel (#1454) | world, inventory, altar | D2R native | works for potions and the altar (audit, section 2 altar row; #1454); inventory focus not moved (#1449) |
| START | Opens the tabbed game menu on the Inventory tab | world | D2R native | works (audit, section 2) |
| B | Closes the menu | inventory, Cube, skill tree, altar | D2R native | works (audit, section 2; #1454 for the altar) |
| LS | Opens the Horadric Cube | inventory | D2R native | works (audit, section 2); focus start open (#1444) |
| Y | Transmutes | Cube | D2R native | works (audit, section 2) |
| Modifier (LB) + A | Splits a stack on the cursor, as Ctrl-click does: 1 stays in the cell, the rest goes back to the cursor. While a splittable stack is held with the inventory open, LB does not switch the menu tab; with an empty cursor or another item it does, and RB always does. The other menu tabs follow the same rule: with the stack held, RB is the way round to Inventory again. Closing the menu with the pad puts the stack back in the inventory. A stack picked up with the mouse stays held when the inventory closes; the game is then in mouse mode, LB is left to D2R, and the press opens the inventory (BRODIABLO/Diablo#1659). LB is kept from the game by an SDK input listener (`LbClaim` in `stack_split.h`), no hook (BRODIABLO/Diablo#1598) | inventory, stash, Cube | Our own (the modifier is LB) | works in the inventory, the stash and the Cube on D2RLoader 1.4.2 (virtual pad, BRODIABLO/Diablo#1598); a legend "LB + A Split Stack" shows in the right margin beside the inventory grid only while the cursor holds a splittable stack (more than one item, not a tome, a throwable or ammo): `pd2rSplitLegendLB` + `pd2rSplitLegend` (`controller/playerinventoryexpansionlayouthd.json`, hidden by default, #387), shown and hidden by `stack_split.cpp`'s cursor watch through the SDK WidgetService (findPanel, findWidget, setWidgetVisible; on a state change or a reopened panel; no hook). Two widgets as a ButtonLegendWidget draws its presets A first; the LB glyph follows `cycleLeft`. On one line at 1280x720 (#1598). Seen in game, covering nothing (a left-margin spot hid behind the Cube panel) |
| Modifier (LB) + RB + A | Sends the stack under the pad focus (stash or stack tab) to the Cube, at most 50 (its max stack): a stash stack past 50 (up to 255) gives 50 and the rest stays home, the same path as Ctrl+Shift+right click (#2899). From a stack tab, one SDK withdrawal puts one stack of up to 50 in the Cube; an item that makes no stack (potions, tokens) comes out one by one (BRODIABLO/Diablo#1423) | stash, stack tab | Our own (the modifier is LB) | Maps currency uses the native count when the SDK undercounts (#2955). A stack of 250 should leave 200 in Maps and put 50 in the Cube. This fix awaits a game check. Personal stash verified before #2955: with a real LB + RB on the virtual pad and the 40-rune stack focused, LB+RB+A logged `chord on container 7 page 4 cell 0,0` and `stack of 40 to the Cube moved`, and the stash cell emptied (#1516) |
| RB + A | On a stack-tab cell (Runes, Gems), moves 5 to the inventory and merges them onto carried stacks of that item, as a Ctrl+click take does (#2131); LB + RB + A there moves up to 50 to the Cube (#2899). One SDK input listener sees the A press and `getUiFocus` names the cell; the take is an SDK withdrawal, with no hook (BRODIABLO/Diablo#1423) | stack tab | Our own | works from the Runes tab (#1515): RB + A took the stack 80 to 75 and put 5 in the inventory, RB did not change the tab |
| START, then LB/RB to the altar tab | Removed (#1480): the altar opens only from the altar object in the Temple, so there is no altar tab | altar | Our own | cut (#1480) |
| D-pad up / down | Moves focus between the amulet slot and the confirm button | altar | Our own | works (#1456: the first DOWN lights the confirm button); amulet pickup and place not proven |
| A on the altar | Opens the altar panel with the pad frame, the help bar and focus on the amulet slot; B closes it | world | D2R native | works (#1456, `docs/research/controller/altar-world-focus.md`) |
| Pause menu: D-pad down to Loot Filter, then A | Opens the loot filter settings panel and refreshes the active profile on each open (#3115). The panel takes the pad's focus from the pause menu, on the profile row, and gives it back when it closes, as D2R's own screen does (`SyncPadFocus`, #3946): the D-pad moves over the rows, A changes one, B closes the panel. Light Glows follows Light Beams in the same focus order. The Classic/Expansion pause layout places RotW's native Loot Filter button below Recreate Game (#3100). Without the filter plugin, RotW opens D2R's own screen and Classic/Expansion hide the button. | pause menu | D2R native button, our placement | Classic route checked (#3113). Layout and route covered by `tools/tests/test_pause_loot_filter.py`, the focus by `plugin/tests/loot_filter_pad_check.cpp`, untested in game (#3946). |
| Pause menu: D-pad down to Challenges, then A | Alpha League only: opens the Challenges panel (#3495). The button sits below Chronicle (RotW) or Loot Filter (Classic/Expansion) and is hidden on Standard. In the panel the D-pad moves up and down the chevrons of the rows that open (the map tiers and each Uber; focus starts on the first) and the list scrolls with focus; A opens or closes that row's how-to; B or Esc closes the panel. See [Season Challenges](features/season-challenges/README.md#season-challenges-panel) | pause menu, panel | D2R native pause and panel controls, our button | in game (#3520, c64e5c7f): B and Esc close it, D-pad and A reached the game; since then the panel takes pad focus as the altar does (#1456 steps, untested in game); layout, scroll view and focus links covered by `tools/tests/test_season_challenges_panel.py` |
| D-pad | Moves focus over the mercenary's gear, laid out like the inventory's (gloves, belt and right ring below the torso row; boots, amulet and left ring on the right; taller panel, `controller/hirelinginventorypanelhd.json`, #1627, #1657; handheld PCs use the same panel with smaller text, `controller/pc/handheld/`, #3849, a file that has to list every widget to show it, #4066) | mercenary | Our own | untested |
| D-pad right from the gold button, then A | Focuses the inventory padlock (bottom right under the grid) and toggles Lock Inventory (`controller/playerinventoryoriginallayouthd.json`, #1660); focus stays on the padlock, so A again toggles back (one button under a locked-art image, help bar says Toggle, #1675) | inventory, mercenary | Our own | inventory and mercenary tabs verified in game (focus, A lock and unlock, locked item move refused; on the mercenary tab a locked merc helm pick-up and unequip are refused; #1675: A twice with no D-pad press locks then unlocks with focus kept, inventory and mercenary tabs) |
| D-pad right from the mercenary's off-hand slot or boots | Moves the focus to the inventory beside the mercenary; D-pad left from the inventory's edge goes back | mercenary | D2R native, the link on the boots is ours | off-hand: D2R's link; boots untested in game (#3948), links covered by `tools/tests/test_merc_inventory.py` |
| START, then RT from Inventory | Opens the **Cosmetics** tab, a native tab-strip page between Inventory and Skill Tree on the stock Inventory page frame, showing only Cosmetics: no gear, bag or gold (#3424). The D-pad moves over the category tabs (Town Portal, Backlight, Footsteps, Back; focus switches the category) and down into the option cards (three columns, scrolling as focus moves); focus stays on the page at every edge. The large preview and the text under it show the focused option, its rule when locked, and what is equipped. Standard shows Alpha rewards as locked previews with their requirements. A equips an unlocked option (help bar "Equip"); B closes the menu; LT returns to Inventory | menu | Our own, registered through the PluginSDK controller route (`core-rules/CosmeticsPanel`) | verified in game (#3424): tab strip, category switch, scroll, locked rule, equip, persistence across a restart, edge focus held, LT back to an untouched Inventory, Mercenary, stash and Cube with item moves after a visit; the same tab in the Legacy view |
| Skill button held, left stick | While Whirlwind is held, the left stick steers the spin; a centered stick keeps the heading; releasing the button ends the spin | world | Our own | worked in single player (#1430, virtual pad, also after a reconnect); a TCP/IP guest on a controller is untested |
| (display) Charm rows 5-8 tint | The inventory grid's rows 5-8, the only rows where charms count, carry the same `inventory_charm_tint` sprite as the mouse layout (`charm_tint` in `controller/playerinventoryoriginallayouthd.json`, grid x 216, y 893 + 4 * 98; #1701). A charm outside them is inactive and its cell is red | inventory | D2R native cell colours, our tint sprite | works (#1701, virtual pad): rows 5-8 show the tint; a small charm of Dexterity (+1) at cell (0,0) has a red cell and Dexterity stays 20, with a second one in row 8 it reads 21 |
| LT / RT | Switches stash tabs (on the HD layout the Maps tab is one of the stock bar's tabs; with LB held see LB + LT / RT below). On the Legacy stash layout, RT goes Personal, Shared, Maps, Bossing and wraps to Personal (LT the other way). Core-ui takes LT/RT from a PluginSDK input listener before D2R sees them (BRODIABLO/Diablo#1596; before that, from the panel's OnMessage, #1671): the stash's own tab bar stays on Shared under our tabs, as an index past 4 (5 or more) crashes the stash (`controller/bankexpansionlayouthd.json`, #1661) | stash | Our own (stock bar extended) | works (#1661, redone for #1671 on the action catch, virtual pad only: a rebound LT/RT and DS4 untested): Runes RT Maps (page 16), RT Bossing (page 20), RT Personal; LT back the same way, no assert. The Maps tab shows its tier 1-5 and base buttons (#2383) and the Maps and Bossing backgrounds (#1669). The stash counts as open only while `getWidgetState` reads it visible (loader 1.4.0; 1.3.1 uses the Open/ClosePanel messages), so a close that sends no message cannot leave LT/RT caught in the world (#1676): on 1.4.0-beta, B, death in town and in the field, and a panel hide each sent ClosePanel, and LT/RT after them were not caught |
| LB / RB, left stick click | On the Maps tab: release LB or RB alone to pick the previous or next map of the shown tier's row, as it reads left to right, round from either end; the left stick click (D2R's `option3`) steps the tier I to V and round (BRODIABLO/Diablo#1710). Holding both for the Cube chord picks nothing (#2955). On Legacy graphics they step the selected base instead, as the base buttons do (#1669). On Bossing they do nothing; on Shared they turn the page on release (BRODIABLO/Diablo#1659), on the stock tabs they keep their usual roles, and the right stick click stays Hold to Sort | stash (Maps tab) | Our own | checked in game on the HD layout in single player, as TCP/IP host and as guest (BRODIABLO/Diablo#1710, `089dcd02`, 2026-12-26). Hints on the panel under the lower divider: LB Previous Map, RB Next Map, LS Next Tier, and LB + LT/RT Page (`pd2rMapsLegend`, `pd2rMapsPageLegend` in `controller/bankexpansionlayouthd.json`, shown by core-ui on Maps only) |
| D-pad, A | The D-pad moves over the tier buttons, the map row, the 15 x 3 grid, the map materials, the Cube and the inventory. A takes the highlighted map, or puts the held one into its grid; on a material it takes the stack or puts the held one back. The highlighted grid cell shows that stored map's tooltip wherever the mouse pointer rests (Compendium 0.3.8). In controller mode every grid cell, material and page arrow on show is enabled, empty ones too, and a tier, map or page change that hides the focused button moves the focus to the one in its place (BRODIABLO/Diablo#1710) | stash (Maps tab) | D2R native focus and select, our grid | checked in game on the HD layout in single player, as TCP/IP host and as guest (BRODIABLO/Diablo#1710, `089dcd02`, 2026-12-26) |
| D-pad, A | On the Materials tab the D-pad moves over the slots, empty ones too. A takes the slot's item, or puts the held one back. After either the focus stays on the slot and the next A works at once; a held A moves it once (BRODIABLO/Diablo#1834) | stash (Materials tab) | Our own | not checked in game |
| LB + LT / RT | On the Maps tab: turns the grid's page; at the first and last page it does nothing, and the stash tab never changes there (BRODIABLO/Diablo#1710) | stash (Maps tab) | Our own | checked in game on the HD layout in single player, as TCP/IP host and as guest (BRODIABLO/Diablo#1710, `089dcd02`, 2026-12-26) |
| (none) | The Maps and Bossing tabs glow when a quick-moved item goes home to them, as Gems, Materials and Runes do: core-ui shows and fades BankTabs' own notification icon on its tabs 5 and 6 through D2R's tab-bar calls, with the stash's fade (#2116). On the Maps tab a map gone home to another tier fades that tier's button, one to another base of the shown tier that base's button (`pd2rTierGlow<n>`, `pd2rBaseGlow<n>_<i>`) | stash | Our own | untested (#2116; the earlier blink build worked on the mouse) |
| LB + LT / RT | Pages the Shared tab; one press turns one page, and both directions stop at the first and last public page. The pages kept for Maps, Bossing and the old stash (`shared_pages.h`) are skipped. Caught by the same input listener while LB is held (BRODIABLO/Diablo#1596), then queued as the page arrow from `stash_tabs.cpp`, with an empty cursor or any held item (BRODIABLO/Diablo#1659). LB or RB alone also turns the page, on release, so the LB of a chord does not turn one as well; a bumper tapped while the other is held turns nothing. What is held is read from the pad's own state at the press, so a release D2RLoader never reports (the pad unplugged or the window left after a press D2R kept) leaves nothing stuck (BRODIABLO/Diablo#1665). While a splittable stack is held the split owns LB, and LB alone does not page (BRODIABLO/Diablo#1598) | stash | Our own | works (BRODIABLO/Diablo#1659, virtual pad on D2RLoader 1.4.2-beta, single player; a rebound LB, LT or RT, a DS4 pad and Steam Input not retested). The last page and the late releases (stash closed, tab changed, after a split) are also in `stash_affinity_check` |
| (none) | Stash search and page grid hidden in the controller stash: `controller/bankexpansionlayouthd.json` places a `StashSearchAnchor` widget off-screen (x 20000), and Stash Page Grid hides itself while that anchor is off-screen; the mouse layout has none and keeps both (#1684). The Compendium panel is scaled by 0.82 to stay in the stash half of the screen (BRODIABLO/Diablo#1195) | stash | Our own | works with Stash Page Grid on D2RLoader 1.4.2 (BRODIABLO/Diablo#1195, virtual pad): Shared pages turn with the page arrows |
| D-pad | On Uniques, Sets and Runewords the D-pad moves over the item cards too, from the filters above and from the footer. The focused card has the gold frame and shows its tooltip. The stash cells under the collection take no focus, and a card that goes away with a page or filter change hands the focus to one still on screen, or to the Holy Grail button on an empty page. Up from the right page arrow goes to the close button, because no card is above it; left goes to the left arrow, and up from there to the cards (BRODIABLO/Diablo#1614) | stash (Uniques, Sets, Runewords) | D2R native focus, our cards (Compendium 0.3.10) | checked in game on D2RLoader 1.4.2 with a virtual pad (BRODIABLO/Diablo#1614) |
| A, X, B, Y, RB, RT | Skill slots 1 to 6 | world | D2R native | from strings (`ControllerHelpSkill1..6`), not tested |
| Town Portal slot (default skill button) | Casts the scroll, else the tome, else the Horadric Navigator (#4127) | world | D2R native, the Navigator is our own | untested |
| LT | Swaps the skill bar (Skills Bar and Skills Back Bar) | world | D2R native | from strings (`ControllerHelpSkillsBar`, `ControllerHelpSkillsBackBar`), not tested |
| L3 | Run / walk toggle | world | D2R native | from strings (`ControllerHelpRun`), not tested |
| R3 | Swaps weapons; hold for the emote wheel | world | D2R native | from strings (the "Swap Weapons" and "Emote wheel" help text), not tested |
| Automap | Opens the Automap, used in place of PD2's LT minimap | world | D2R native | from strings (`ControllerHelpAutoMap`), not tested |
| Interact, Loot, Show Items | Pseudo-skills in the skill bar: interact with the world, pick up items, show item labels | world | D2R native | from strings (`SkillNameInteract`, `SkillNameLoot`, `ControllerHelpHighItems`), not tested |

On a TCP/IP guest, the modifier + A stack split is done by the host (BRODIABLO/Diablo#1335). Plain LB + A on the guest's pad uses the same path (BRODIABLO/Diablo#1598).

The controller's mercenary panel has no Advanced Stats button, as in D2R's own controller panel (#4072).

Leaving a game cancels any queued LB + RB + A stash transfer. The next game can accept a new transfer immediately (#2131).

On a cell of the Maps page or the Bossing block, LB + RB + A sends the slot's first stack to the Cube the same way, in
single player, as the host and as a TCP/IP guest; A alone still takes from the slot (BRODIABLO/Diablo#1620).

A character who owns no Horadric Cube (backpack or personal stash) sends nothing: the stack stays where it is, on a
stack-tab cell too (BRODIABLO/Diablo#1792). A stack a refused guest move puts back is never split, also with LB held.
The chord does not move a single map: A takes it as usual. For a
guest the host does what A asks (BRODIABLO/pd2rX#114); with a full Cube or no free backpack cell the stack stays where it was.

On a TCP/IP guest, LB + RB + A on a stash stack of up to 50 asks the host for one move straight to the Cube
(BRODIABLO/Diablo#1423). A Maps or Bossing stack past 50 first gives 50 to the backpack, and that new stack goes to the Cube
over the guest Cube channel; the rest stays home. Any other stack past 50 goes to the backpack whole, and the host sends 50 of
it to the Cube. A full Cube moves nothing. If the Cube request is refused, the stack stays in the backpack (#2131).

The confirm button of the Sacrifice Altar has the mouse panel's "Sacrifice" tooltip (#4073).

## PD2 binds

One line per PD2 pad bind, with its status.

- Assign a skill: covered by D2R.
- LT minimap: D2R's Automap is used instead, since LT clashes.
- RT swap weapons: covered by D2R (R3).
- RT attack with the right skill: covered by D2R.
- LB show loot: covered by D2R.
- Always show loot: covered by D2R's Show Items.
- Belt potion to mercenary: covered natively by D2R's LT + D-pad left/right, proven in game 2026-11-21, no plugin bind (#1513).
- Run/walk: covered by D2R (L3).
- Resync: cut, since D2R has no resync.
- Per-skill auto-aim: cut with the Controller QoL companion (#1160).
- Inventory LT/RT as Shift/Ctrl: replaced by the LB modifier of our stack split.
- Identify, transfer, drop, Cube transfer and sell: D2R prompts only; the Controller QoL LB chords are gone (#1160).
- Multi-buy: additional PD2-style functionality cut by owner decision (#3180, 2026-12-10). Retain native D2R bulk-buy for supported items; no custom LB + Y shop chord or expansion.
- Stack-tab "transfer 5": built as RB + A on a stack-tab cell (#1515), see the table.
- Stack-tab stack to the Cube: built as LB + RB + A (#1472), up to 50 (#2899), see the table.
- Gamble Refresh and Repair All: unverified.

PD2's own combos can't be mirrored: its LT + X multi-buy was cut (#3180), and its other three are keyboard-only in PD2.

## Dark Cathedral Cube

The controller Cube uses a separately fitted Dark Cathedral background,
`PANEL\pd2rx\cathedral\cube_reliquary_controller_bg`, at its native 1302 x 1414 texture size. Its layout changes
only the background filename. The grid at (449, 448), Transmute at (589, 882), localized title, native buttons,
focus art, navigation and actions retain their existing definitions. No binds change.

See the [art and build notes](../pd2rx/art/cube-reliquary/README.md).

## Dark Cathedral Sacrifice Altar

The Altar's painted background is shared by desktop and controller: 1162 x 1507 pixels, with a 581 x 753 low-end
variant. The painting supplies the empty slot frame, so the paperdoll amulet overlay is gone. The 98 x 98 item cell
stays at (529, 683) and the confirm button at (520, 969). No binds change.
See the [art and build notes](../pd2rx/art/altar-sacrificial-slab/README.md).

## Shop confirmation text

The native Buy confirmation keeps its gold item-name color and omits a redundant inline gold marker from Anya's map
orb names (#2249). Other item-name contexts keep their original formatting. No binds change.

## Known gaps

- #1444: Cube focus starts on the wrong widget (the belt slot, not the grid).
- #1457: closed by #1480 (the altar tab is gone, so no "Missing string" tab).
- #1463: stack split with modifier + A onto an occupied cell is not checked in game. The split onto an empty cell, without Controller QoL, is (BRODIABLO/Diablo#1598).
- #1466: Holy Sword parry is missing (PD2's class-5 parry roll).
- #1468: the Item Roll Ranges companion is dropped on loader 1.4 ([#2687](https://github.com/Project-Resurrected/pd2-resurrected/issues/2687)); the loader's own item stat ranges are not yet game-checked on 1.4 with a pad.
- #1469: Potion Counter shows no counts under the controller HUD.
- #1513, #1515: PD2 pad bind gaps (belt potion to mercenary, stack-tab transfer); #1514: historical multi-buy research, cut in #3180; #1516: owner pad check of the Cube chord.
- #1448: aim assist. Owner test of D2R's aim behaviour.

## Rule

- Controller binds mirror PD2 where possible, or reuse D2R's own binds.
- No new binds without the owner's approval.
- Every controller PR updates this file.
