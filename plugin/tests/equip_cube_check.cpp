// Host self-check of plugin/common/equip_cube.h (BRODIABLO/Diablo#857): Ctrl + click an equipped item into an open Cube.
#include "equip_cube.h"

#include <cstdio>

using namespace pd2rx::equip_cube;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

int main() {
	CHECK("head .. gloves are body slots", IsBodySlot(1) && IsBodySlot(3) && IsBodySlot(10));
	CHECK("no slot and the swap slots are not", !IsBodySlot(0) && !IsBodySlot(11) && !IsBodySlot(12));
	CHECK("Ctrl alone triggers", Triggers(true, false, false, false));
	CHECK("no Ctrl, or Alt or Shift with it, is D2R's click", !Triggers(false, false, false, false) && !Triggers(true, true, false, false) &&
	                                                             !Triggers(true, false, true, false));
	CHECK("the padlock keeps the item on", !Triggers(true, false, false, true));
	constexpr Command toCube {InventoryTransfer, 77, 5, 0, CubePage, 9};
	constexpr Command moved = Rewrite(toCube, 4);
	CHECK("the hook's move to the Cube becomes the equipped transfer",
	      moved.opcode == EquippedTransfer && moved.item == 77 && moved.target == Self && moved.a == 4 && moved.page == CubePage && moved.placement == 9);
	CHECK("outside the hook's move nothing changes", Rewrite(toCube, 0).opcode == InventoryTransfer && Rewrite(toCube, 0).target == 5);
	CHECK("another page or opcode goes out unchanged", Rewrite({InventoryTransfer, 77, 5, 0, 0, 9}, 4).opcode == InventoryTransfer &&
	                                                     Rewrite({0x20, 77, 5, 0, CubePage, 9}, 4).opcode == 0x20);
	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
