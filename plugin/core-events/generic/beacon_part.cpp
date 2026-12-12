// Generic rules (beacon part): the Beacon of Hope's Hell Baal drop and its counters, registered by order (parts.h;
// BRODIABLO/Diablo#913). A sibling of cube_part.cpp, so plugin.cpp and parts_shared.cpp stay untouched.
#include "part_registry.h"

#include "beacon_drop.h"

namespace {

parts::PartReg r62(62, "beacon", parts::Counted<InstallBeaconDrop, 1>);
parts::CountersReg c57(57, BeaconDropCounters);

}  // namespace
