// Generic (heirloom carry part): Kadala's Heirloom's carry-one pickup rule and its counters, registered by order
// (parts.h; BRODIABLO/Diablo#2188).
#include "part_registry.h"

#include "heirloom_carry.h"

namespace {

parts::PartReg r63(63, "heirloom", parts::Counted<InstallHeirloomCarry, 1>);
parts::CountersReg c59(59, HeirloomCarryCounters);

}  // namespace
