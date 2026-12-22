// pd2rX (BRODIABLO/Diablo#1416): skill and missile functions on D2RLoader 1.4.2 and later.
#pragma once

#include "d2r.h"

namespace sdk_functions {

// D2R's stock client missile step for the missile whose cltdo function is running. D2RLoader 1.4.2 passes a registered
// function no frame fraction, so there the loader runs the stock step with the game's own arguments; outside such a
// call it runs directly with `partFrame`.
void ClientMissileStep(d2r::Unit* missile, float partFrame) noexcept;

// The skills.txt number behind a compiled srvdofunc, ItemEffect or srvprgfunc cell. On D2RLoader 1.4.2 the cell holds the loader's number for a
// function of ours; everywhere else `number` comes back unchanged.
auto SkillsTxtNumber(int32_t number) noexcept -> int32_t;

}  // namespace sdk_functions
