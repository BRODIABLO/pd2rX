// Host self-check of common/beacon.h (BRODIABLO/Diablo#913).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target beacon_drop_check
#include "beacon.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace {

// A fake inventory (0x80 bytes, magic at +0, owner list head at +0x68) and its owner nodes (0x18 bytes each)
struct FakeInventory {
	alignas(8) uint8_t inventory[0x80] = {};
	std::vector<std::vector<uint8_t>> nodes;

	explicit FakeInventory(uint32_t magic = pd2rx::beacon::InventoryMagic) { std::memcpy(inventory, &magic, sizeof magic); }

	void Add(uint32_t id, bool advanced) {
		nodes.emplace_back(0x18, uint8_t {0});
		std::memcpy(nodes.back().data(), &id, sizeof id);
		nodes.back()[pd2rx::beacon::NodeAdvanced] = advanced ? 1 : 0;
	}

	auto Link() -> const uint8_t* {
		const uint8_t* next = nullptr;
		for (auto it = nodes.rbegin(); it != nodes.rend(); ++it) {
			std::memcpy(it->data() + pd2rx::beacon::NodeNext, &next, sizeof next);
			next = it->data();
		}
		std::memcpy(inventory + pd2rx::beacon::OwnersAt, &next, sizeof next);
		return inventory;
	}
};

}  // namespace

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
	check("solo with unread tabs gets none", !ShouldDrop(1, 0, 1));
	check("one holder, one unread: none", !ShouldDrop(2, 1, 1));
	check("one holder, one unread, one without: drops", ShouldDrop(3, 1, 1));
	check("code is 'boh '", Code == (static_cast<uint32_t>('b') | 'o' << 8 | 'h' << 16 | ' ' << 24));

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

	FakeInventory tabs;
	tabs.Add(0x31, false);
	tabs.Add(0x32, false);
	tabs.Add(0x33, true);
	std::vector<PageOwner> seen;
	const int count = ForEachPageOwner(tabs.Link(), [&](const PageOwner& o) { seen.push_back(o); });
	check("three page owners in tab order", count == 3 && seen.size() == 3 && seen[0].id == 0x31 && seen[1].id == 0x32 &&
	                                            seen[2].id == 0x33);
	check("the advanced stash node is marked", !seen[0].advanced && !seen[1].advanced && seen[2].advanced);
	FakeInventory none;
	check("no shared tabs: zero owners", ForEachPageOwner(none.Link(), [](const PageOwner&) {}) == 0);
	FakeInventory bad(0xdeadbeef);
	bad.Add(0x31, false);
	int visits = 0;
	check("not an inventory: unread, nothing visited", ForEachPageOwner(bad.Link(), [&](const PageOwner&) { ++visits; }) == -1 &&
	                                                      visits == 0);
	check("null inventory: unread", ForEachPageOwner(nullptr, [](const PageOwner&) {}) == -1);
	FakeInventory loop;
	loop.Add(0x31, false);
	const uint8_t* head = loop.Link();
	const uint8_t* self = loop.nodes[0].data();
	std::memcpy(loop.nodes[0].data() + NodeNext, &self, sizeof self);  // a node that points at itself
	check("a looping list stops as unread", ForEachPageOwner(head, [](const PageOwner&) {}) == -1);
	return fail;
}
