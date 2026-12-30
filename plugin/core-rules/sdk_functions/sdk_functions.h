// pd2rX (BRODIABLO/Diablo#1416, #1578): skill and missile functions on D2RLoader 1.4.2 and later.
#pragma once

#include "d2r.h"

#include <D2RLPlugin/game_functions.h>

#include <cstdint>

namespace sdk_functions {

// The function of slot `slot` in the skill or missile table `table` (d2r::sig::SrvDoTable and the like): a rule's when one replaced it, else D2R's own;
// 0 for an empty slot.
auto SlotFunction(const sigscan::Entry& table, int slot) noexcept -> uint64_t;

// `function` runs for every row that names `slot`, from the end of the plugin's load. `expected` is what SlotFunction must
// return now (0 for a free slot). False, with nothing changed, when it does not, when the table was not checked, when the SDK
// has no kind for the table (missiles' srvdmg), or after the load.
auto Replace(const sigscan::Entry& table, int slot, uint64_t expected, const void* function) noexcept -> bool;

// The same, keeping the slot's present function in `own` for `function` to call; false for an empty slot.
template <typename Fn>
auto Wrap(const sigscan::Entry& table, int slot, Fn& own, Fn function) noexcept -> bool {
	const uint64_t current = SlotFunction(table, slot);
	own = reinterpret_cast<Fn>(current);
	return current != 0 && Replace(table, slot, current, reinterpret_cast<const void*>(function));
}

// D2R's stock client missile step for the missile whose cltdo function is running. D2RLoader 1.4.2 passes a registered
// function no frame fraction, so there the loader runs the stock step with the game's own arguments; outside such a
// call it runs directly with `partFrame`.
void ClientMissileStep(d2r::Unit* missile, float partFrame) noexcept;

// The loader's record of the missile hit whose srvhit function is running on this thread (its owner, level and target as
// handles), or null outside one. Valid until that function returns.
auto HostMissileHitCall() noexcept -> const D2RL::GameFunctions::MissileCall*;

// The skills.txt number behind a compiled srvdofunc, ItemEffect or srvprgfunc cell. The cell holds the loader's number for a
// function of ours; everywhere else `number` comes back unchanged.
auto SkillsTxtNumber(int32_t number) noexcept -> int32_t;

}  // namespace sdk_functions
