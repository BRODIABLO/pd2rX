// Placements of one encounter (#947): a private author edits this file only (docs/cartographer/contracts.md).
#include "placements.h"

#include <iterator>

namespace {
using placements::Source;
// Diablo Clone (#958): level 145 was Cartographer's arena (retired, #2367): the key's `len` 145 opens dclonefort when
// its DS1 is installed, else it is refused (uber_entry.cpp). No places here.
// dclonefort (#2328): level 170, PD2's own Pandemonium Fortress (UberDiabloLvl.ds1, PD2 level 137) as a native level
// from PD2R's tables (levels.txt, lvlprest.txt), no Cartographer arena, so it is not Private: these places own its spots.
// Its fight units (uberdiablonew and nine ubertrappedsoul1-5) are the DS1's own monster presets (#2369, Act IV monpreset
// rows 29-34), at world subtile (15000 + x, 6500 + y) as PD2's (OffsetX/Y 3000/1300 as PD2 137): uberdiablonew at PD2's
// arena centre (15129, 6548, uber-bosses-dll.md section 5). Players arrive at the native DS1 spawn (#3179).
const placements::Binding bindings[] = {
	{"dclone", 145, 145, Source::Private, true, true},
	{"dclonefort", 170, 170, Source::Vanilla, true, true},
};
const placements::Place places[] = {
	{"dclonefort", "centre", 15129, 6548, 0, 0, 0},
};
const placements::Reg reg(bindings, std::size(bindings), places, std::size(places));
}  // namespace
