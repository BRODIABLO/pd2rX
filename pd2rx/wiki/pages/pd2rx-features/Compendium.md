# Compendium

## Compendium stash and Holy Grail

The Compendium is the default stash screen in pd2rX. It tracks your Holy Grail. <!-- FACTS "Compendium stash and Holy Grail" (attempt 3): plugin/compendium/README.md, companions/manifest.json, changelog line 222 -->

- All your softcore characters share their finds. All your hardcore characters share their finds. <!-- FACTS same section: plugin/core-events/maps/discovery_history.h sharedHistoryDirectory (season14-history-v2/{sc,hc}) -->
- A new find shows a yellow chat line: "Holy Grail New Item Discovered: <name>". <!-- discovery_feedback_text.h englishPrefix, ÿc9 -->
- Unique maps do not count. <!-- register unique-maps-chronicle (#1740); pd2rXChangelog line 29 -->

## What counts as a find

- Ground drops, shop buys and gambles all count. <!-- discovery_rules.h Ledger::dropped / stocked / identified -->
- A Unique or Set item counts when it is identified, in the game that made it. <!-- same -->
- A bought or gambled item counts only for the buyer. <!-- discovery.inc stock-on-gamble -->
- A dropped item counts for players who were in the same act at the drop and in the finder's party. <!-- discovery_rules.h -->

## Controller

The controller stash has its own layout. <!-- files/data/global/ui/layouts/controller/bankexpansionlayouthd.json -->
