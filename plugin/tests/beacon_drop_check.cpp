// Host self-check of common/beacon.h (BRODIABLO/Diablo#913).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target beacon_drop_check
#include "beacon.h"

#include <cstdio>
#include <initializer_list>

int main() {
	using namespace pd2rx::beacon;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	check("Hell Baal only", IsHellBaal(544, 2) && !IsHellBaal(544, 1) && !IsHellBaal(544, 0) && !IsHellBaal(543, 2));
	check("solo without a Beacon drops", ShouldDrop(1, 0));
	check("solo holder gets none", !ShouldDrop(1, 1));
	check("one of two without drops", ShouldDrop(2, 1));
	check("every player holds: none", !ShouldDrop(8, 8));
	check("no player seen: none", !ShouldDrop(0, 0));
	check("solo with unread items gets none", !ShouldDrop(1, 0, 1));
	check("one holder, one unread: none", !ShouldDrop(2, 1, 1));
	check("one holder, one unread, one without: drops", ShouldDrop(3, 1, 1));
	check("code is 'boh '", Code == (static_cast<uint32_t>('b') | 'o' << 8 | 'h' << 16 | ' ' << 24));

	const auto credited = [](std::initializer_list<bool> players) {
		int pick = -1, i = 0;
		bool lives = false;
		for (const bool living : players) {
			pick = Credited(pick, i++, living, lives);
			lives = lives || living;
		}
		return pick;
	};
	check("nobody: no credited player", credited({}) == -1);
	check("dead only: the dead player is credited, the drop is kept", credited({false}) == 0 && credited({false, false}) == 0);
	check("dead and living: the living player is credited, in either order", credited({false, true}) == 1 && credited({true, false}) == 0);
	check("two living: the first", credited({true, true}) == 0 && credited({false, true, true}) == 1);

	uint8_t pickup[17] = {0x16, 0x2a, 0x01, 0, 0, 4, 0, 0, 0};
	uint32_t id = 0;
	check("0x16 of 17 bytes names its item at +1", PickupItemId(pickup, 17, &id) && id == 0x12a);
	check("0x16 of another size is not read", !PickupItemId(pickup, 13, &id) && !PickupItemId(pickup, 18, &id));
	pickup[0] = 0x17;
	check("another opcode is not read", !PickupItemId(pickup, 17, &id));
	check("no bytes are not read", !PickupItemId(nullptr, 17, &id));
	check("a holder cannot pick up a Beacon", ShouldRefusePickup(Code, 1) && ShouldRefusePickup(Code, 3));
	check("a non-holder can", !ShouldRefusePickup(Code, 0));
	check("other items are never refused", !ShouldRefusePickup(0x20706a74, 1));

	return fail;
}
