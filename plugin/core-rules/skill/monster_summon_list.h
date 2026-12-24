// Which target lists a summon can join (BRODIABLO/Diablo#1532).
// No engine types here: monster_summon_list.cpp has the hook, plugin/tests/monster_summon_list_check.cpp the host check.
#pragma once

#include <cstdint>

namespace pd2r::monster_summon_list {

// Lists 0 to 7 belong to the players (and to what they own), 8 and 9 to other units, 11 means in no list.
constexpr int32_t PlayerLists = 8;

// D2R asserts on 8 and more, and then adds nothing. Below that the call is D2R's, whatever the number.
constexpr auto JoinsList(int32_t list) noexcept -> bool {
	return list < PlayerLists;
}

}  // namespace pd2r::monster_summon_list
