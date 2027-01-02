# Soul Shards and Beacon

## Soul Shards

Soul Shards are a pd2rX item. They drop in Hell, in Desecrated Zones, in maps and from pinnacle bosses. <!-- FACTS "Soul Shards": treasureclassex.txt "Soul Gate"/"Soul Pay" rows; pd2rx/docs/soul-drops.md -->

Odds below are for one player. More players raise them.

### Hell

| Monster | Odds | In a Desecrated Zone |
|---|---|---|
| Normal monster | 1 in 100,000 | 1 in 66,667 |
| Champion | 1 in 10,000 | |
| Random unique | 1 in 2,000 | |
| Superunique | 1 in 400 | |
| Andariel, Duriel, Mephisto | 0.2% | 0.3% |
| Diablo | 1% | 1.5% |
| Baal | 2% | 2.5% |

### Maps

| Monster | Odds |
|---|---|
| Normal monster, Tier 1 / 2 / 3 / 4 / unique | 1 in 50,000 / 40,000 / 32,000 / 20,000 / 16,000 |
| Champion | 1 in 5,000 |
| Random unique | 1 in 1,000 |
| Superunique | 1 in 200 |
| Map miniboss | 1 in 40 |
| Finishing the map, Tier 1 / 2 / 3 / 4 / unique | 10% / 15% / 20% / 25% / 30% |

### Pinnacle bosses

| Boss | Odds |
|---|---|
| Uber Tristram | 25% |
| Mini ubers | 10% |
| Diablo Clone, Rathma, Lucion | 50% |
<!-- all rows: FACTS "Soul Shards" verdict (treasureclassex.txt "Soul Gate"/"Soul Pay"; pd2rx/docs/soul-drops.md) -->

## Beacon of Hope

The Beacon of Hope is a charm. <!-- pd2rx/docs/souls.md "How a Soul is built": boh typed char -->

Hell Baal drops one Beacon per kill, when at least one player in the game has none. Beacons in the shared stash, Cube, stash or on the cursor count. A player who has one cannot pick up another. <!-- FACTS "Beacon": plugin/common/beacon.h ShouldDrop; plugin/core-events/ubers/beacon_drop.cpp header -->

## Soul Points

Put the Beacon and 1 to 20 Soul Shards in the Cube. N shards give N to 3N Soul Points in one roll. <!-- cubemain "pd2rX Beacon - Deposit N Soul Shards" rows: pd2rx-soul-points min N max 3N; register beacon-drop-tokens -->

The Beacon holds up to 2037 points. A deposit of N shards is refused if the Beacon has more than 2037 - 3N points. <!-- same rows op 16 stat 671 limit 2037-3N; itemstatcost pd2rx_soul_points 11 bits -->

## Class tokens

- Put the Beacon alone in the Cube to forge an Amazon Token for 200 Soul Points. <!-- cubemain "Forge Amazon Token": input boh, pd2rx-soul-points -200 -->
- Put a token alone in the Cube to change its class. The order is Amazon, Sorceress, Necromancer, Paladin, Barbarian, Druid, Assassin, then Amazon again. There is no Warlock token. <!-- cubemain "Cycle ... Token" rows ft1..ft7 -->

## Amazon Soul

The Amazon Soul is a companion. <!-- pd2rx/docs/souls.md first paragraph -->

- Cube the Beacon with 1 Amazon Token for Tier 1. <!-- cubemain "Unlock the Amazon Soul (Tier 1)": boh + ft1 -->
- For Tier 2 to 10, cube the Beacon with 2 to 10 Amazon Tokens (as many as the new tier). <!-- cubemain "Upgrade the Amazon Soul to Tier N": boh + ft1 qty=N -->
- Keep the Beacon in the lower four rows of your inventory. It does nothing in the Cube or stash. <!-- souls.md "Beacon as a charm" -->
- Cast the Beacon's skill outside town to summon the Soul. <!-- FACTS "Beacon" verdict; souls.md -->
- You can have one Soul of each class at a time. <!-- souls.md "Cap" -->

## Sorceress Soul

The Sorceress Soul is a companion that casts cold, fire and lightning spells. <!-- monstats sormon1..10 Skill1..7 -->

- Cube the Beacon with 1 Sorceress Token for Tier 1. <!-- cubemain "Unlock the Sorceress Soul (Tier 1)": boh + ft2 -->
- For Tier 2 to 10, cube the Beacon with 2 to 10 Sorceress Tokens (as many as the new tier). <!-- cubemain "Upgrade the Sorceress Soul to Tier N": boh + ft2 qty=N -->
- Summon her with the Beacon's skill, as the Amazon Soul. <!-- souls.md "Beacon as a charm" -->

<!-- open / left out:
- which classes' Souls exist besides the Amazon and the Sorceress: only their rows are in cubemain; not stated
-->
