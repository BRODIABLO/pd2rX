// A monster next to the player on a join, shared by the summons that come back: revives (revive_persist.cpp, which
// defines both) and bound demons (bind_and_summon.cpp).
#pragma once

#include <cstdint>

namespace d2r {
struct Game;
struct Unit;
}

namespace pd2rx::revive {

// Spawns monster class `classId` at a free spot by the player, or returns null. Game thread.
auto SpawnNear(d2r::Game* game, d2r::Unit* player, int32_t classId) noexcept -> d2r::Unit*;
// Takes a monster SpawnNear made out of the game again. Game thread.
void RemoveMonster(d2r::Game* game, d2r::Unit* monster) noexcept;

}  // namespace pd2rx::revive
