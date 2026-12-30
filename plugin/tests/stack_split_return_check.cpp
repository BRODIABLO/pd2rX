// A stack our own move put on the cursor is never split when it lands, also with LB still held (BRODIABLO/Diablo#1792:
// a TCP/IP host refuses a move and the stack returns). A stack the player picked up still splits.
#include "../core-ui/stack_split.cpp"

#include <cstdio>

namespace {
bool g_moving = false;
uint32_t g_id = 7;  // the stack on the cursor
}

bool controller_split::ModifierHeld() noexcept { return true; }  // LB held all along
bool controller_split::ModifierIsLb() noexcept { return true; }
void stash_tabs::CancelBaseStep() noexcept {}
bool stash_tabs::OwnView() noexcept { return false; }
bool item_moves::Moving(uint32_t runtimeId) noexcept { return g_moving && runtimeId == 7; }

namespace {

using namespace D2RL;
bool onCursor = false;
int splits = 0, failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
	failures += ok ? 0 : 1;
}

// The stack shows on the cursor for one update and is put down on the next; returns the splits queued
auto PutDown(bool ourMove, bool resultFirst) -> int {
	const int before = splits;
	stack_split::g_busy = false;
	g_moving = ourMove;
	onCursor = true;
	stack_split::g_watching = false;
	stack_split::StartWatch(nullptr, nullptr, nullptr);
	if (resultFirst) g_moving = false;  // the move's result can arrive before the watch sees the empty cursor
	onCursor = false;
	stack_split::g_watching = false;
	stack_split::StartWatch(nullptr, nullptr, nullptr);
	return splits - before;
}

}  // namespace

int main() {
	InventoryService inventory {};
	inventory.getLocalPlayer = [](const PluginContext*, PlayerHandle* player) noexcept {
		*player = 1;
		return Inventory::Result::Success;
	};
	inventory.getCursorItem = [](const PluginContext*, PlayerHandle, ItemHandle* item) noexcept {
		*item = g_id;
		return onCursor ? Inventory::Result::Success : Inventory::Result::NotFound;
	};
	inventory.forEachInventoryItem = [](const PluginContext*, PlayerHandle, const Inventory::ItemFilter*, Inventory::ItemCallback, void*) noexcept {
		return Inventory::Result::Success;
	};
	ItemService items {};
	items.getItemInfo = [](const PluginContext*, ItemHandle, Items::ItemInfo* info) noexcept {
		*info = {.structSize = Items::ItemInfoSize, .handle = g_id, .code = Items::MakeItemCode("r01"), .runtimeId = g_id,
		         .container = Items::ItemContainer::Cursor};
		info->quantity = 10;
		return Items::Result::Success;
	};
	items.isItemOfType = [](const PluginContext*, auto, auto, bool* is) noexcept {
		*is = false;
		return Items::Result::Success;
	};
	ThreadService threads {};
	threads.runOnGameThread = [](const PluginContext*, Threads::Callback job, void*) noexcept {
		splits += job == stack_split::SplitNow ? 1 : 0;
		return Threads::Result::Success;
	};
	threads.runOnUiThread = [](const PluginContext*, Threads::Callback, void*) noexcept { return Threads::Result::Success; };
	stack_split::g_inventory = &inventory;
	stack_split::g_items = &items;
	stack_split::g_threads = &threads;

	Check(PutDown(false, false) == 1, "a stack the player picked up splits");
	Check(PutDown(true, false) == 0, "a returned stack does not");
	Check(PutDown(true, true) == 0, "nor when the move's result arrives first");
	Check(PutDown(false, false) == 1, "the next stack the player picks up splits again");
	// swapped on the cursor for a stack the player takes: the cursor never empties in between
	g_moving = true;
	onCursor = true;
	stack_split::g_watching = false;
	stack_split::StartWatch(nullptr, nullptr, nullptr);
	g_moving = false;
	g_id = 8;
	Check(PutDown(false, false) == 1, "a stack swapped onto the cursor splits");
	std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
	return failures == 0 ? 0 : 1;
}
