// Where a Horadric Cube counts as owned (BRODIABLO/Diablo#1792), with an SDK inventory double.
#include "../core-ui/binds/cube_owner.h"

#include <cstdio>

namespace {
using namespace D2RL;
using C = Items::ItemContainer;
Items::ItemInfo carried {};
Inventory::Result read = Inventory::Result::Success;
int failures = 0;

auto Owns(uint32_t code, C container) -> bool {
	carried = {.structSize = Items::ItemInfoSize, .code = code, .container = container};
	static InventoryService inventory {};
	inventory.forEachInventoryItem = [](const PluginContext* context, PlayerHandle, const Inventory::ItemFilter*, Inventory::ItemCallback visit,
	                                    void* user) noexcept {
		visit(context, &carried, user);
		return read;
	};
	return pd2::cube_owner::Owned(nullptr, &inventory, 1);
}

void Check(bool ok, const char* what) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
	failures += ok ? 0 : 1;
}
}  // namespace

int main() {
	const auto box = Items::MakeItemCode('b', 'o', 'x', ' ');
	Check(Owns(box, C::Inventory), "a Cube in the backpack");
	Check(Owns(box, C::PersonalStash), "in the personal stash");
	Check(Owns(box, C::SharedStash), "in a shared stash tab");
	Check(!Owns(box, C::Cursor), "not one on the cursor");
	Check(!Owns(box, C::Ground), "nor one on the ground");
	Check(!Owns(Items::MakeItemCode("r01"), C::Inventory), "another item is no Cube");
	read = Inventory::Result::NotFound;
	Check(!Owns(box, C::Inventory), "an unread inventory owns none");
	Check(!pd2::cube_owner::Owned(nullptr, nullptr, 1), "no inventory service owns none");
	std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
	return failures == 0 ? 0 : 1;
}
