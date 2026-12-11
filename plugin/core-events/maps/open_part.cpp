// Native maps (open part): the parts and status counters this lane installs, registered by order (parts.h; #943).
// New parts register here or in a sibling file of this folder and never edit plugin.cpp. Orders are one global sequence.
#include "part_registry.h"

#include "map_open.h"

namespace {

parts::PartReg r20(20, "open", parts::Counted<InstallMapOpen, MapOpenCount>);
parts::CountersReg c20(20, MapOpenCounters);

}  // namespace
