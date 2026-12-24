// The SDK discards queued game work on leave. Exercise the real stash listener
// with a delayed callback and a new game that reuses the same handles.
#include "../core-ui/pad_binds.cpp"

namespace {
using namespace D2RL;
using namespace ItemInteractions;
using C = Items::ItemContainer;
Items::ItemInfo source {};
Threads::Callback callback {};
void* queued {};
bool busy {};
unsigned scheduled {}, lookups {}, moves {};
}

bool controller_split::ModifierAndRbHeld() noexcept { return true; }
void stash_tabs::CancelBaseStep() noexcept {}
bool hotkeys::CubeSplit(PlayerHandle, const Items::ItemInfo&, Items::Result*, bool) noexcept { return false; }
namespace {
hotkeys::binds::ConnectionId guest {};
Items::ItemInfo sent {}, asked {};
C askedTo {};
item_moves::Arrived arrived {};
unsigned starts {};
bool open {}, cubeRoom = true, panels = true;
}
bool hotkeys::StashPanelsOpen() noexcept { return panels; }
hotkeys::binds::ConnectionId hotkeys::binds::CurrentGuest() noexcept { return guest; }
bool hotkeys::binds::Send(const Items::ItemInfo& item, ConnectionId expected) noexcept {
	if (expected != guest) return false;
	sent = item;
	return true;
}
bool item_moves::Busy() noexcept { return open; }
bool item_moves::Fits(const Items::ItemInfo&, C) noexcept { return cubeRoom; }
bool item_moves::Start(const Items::ItemInfo& item, C to, uint32_t, Arrived then) noexcept {
	++starts;
	asked = item;
	askedTo = to;
	arrived = then;
	return true;
}

// #2131, #1423: a joined client asks for the move, and never lets D2R also pick the stack up.
int Guest() {
	using namespace pad_binds;
	guest = {1, 9};
	source = {.code = 42, .classId = 640, .runtimeId = 7, .container = C::SharedStash, .quantity = 50};
	const ItemInteractionEvent event {.player = 21, .item = 17, .action = Action::Activate,
	    .inputSource = InputSource::Controller, .container = C::SharedStash};
	const auto before = scheduled;
	const auto chord = [&] { return OnActivate(nullptr, &event, nullptr) == Decision::Consume; };
	if (!chord() || scheduled != before || starts != 1 || asked.runtimeId != 7 || askedTo != C::Cube || arrived) return 20;
	open = true;  // the first request has no result yet
	if (!chord() || starts != 1) return 21;
	open = false;
	panels = false;
	if (!chord() || starts != 1) return 22;
	panels = true;
	source.quantity = 250;  // #2899: past a stack it goes through the backpack, and the host sends 50 of it
	cubeRoom = false;
	if (!chord() || starts != 1) return 23;
	cubeRoom = true;
	if (!chord() || starts != 2 || askedTo != C::Inventory || !arrived || sent.runtimeId) return 24;
	auto now = source;
	now.container = C::Inventory;
	source.code = pd2::affinity::Code("imma");  // #1628: a stack whose count reads 1 never goes straight to the Cube
	source.quality = Items::Quality::Normal;
	source.quantity = 1;
	if (!chord() || starts != 3 || askedTo != C::Inventory || !arrived) return 27;
	arrived(now);
	if (sent.runtimeId != 7 || sent.container != C::Inventory) return 25;
	sent = {};
	guest = {2, 1};  // another game: the old request must not send there
	arrived(now);
	return sent.runtimeId ? 26 : 0;
}

int main() {
	using namespace pad_binds;
	source.handle = 17;
	source.runtimeId = 7;
	source.code = 42;
	source.quantity = 40;
	source.container = C::PersonalStash;
	ItemService service {};
	service.getItemInfo = [](const PluginContext*, ItemHandle, Items::ItemInfo* out) noexcept {
		*out = source;
		return Items::Result::Success;
	};
	service.executeExistingItemTransaction = [](const PluginContext*, const Items::ExistingItemTransaction* tx,
	                                            Items::ExistingItemTransactionResult*) noexcept {
		if (tx->player == 21 && tx->operationCount == 1 && tx->operations->item == source.handle &&
		    tx->operations->move.destination.container == C::Cube) ++moves;
		return Items::Result::Success;
	};
	g_items = &service;
	ThreadService threads {};
	threads.runOnGameThread = [](const PluginContext*, Threads::Callback fn, void* token) noexcept {
		++scheduled;
		callback = fn;
		queued = token;
		return busy ? Threads::Result::Busy : Threads::Result::Success;
	};
	g_threads = &threads;
	InventoryService inventory {};
	inventory.forEachInventoryItem = [](const PluginContext* ctx, PlayerHandle, const Inventory::ItemFilter*,
	                                    Inventory::ItemCallback visit, void* user) noexcept {
		++lookups;
		visit(ctx, &source, user);
		return Inventory::Result::Success;
	};
	inventory.getLocalPlayer = [](const PluginContext*, PlayerHandle* out) noexcept {
		*out = 21;
		return Inventory::Result::Success;
	};
	inventory.getCursorItem = [](const PluginContext*, PlayerHandle, ItemHandle*) noexcept { return Inventory::Result::NotFound; };
	g_inventory = &inventory;
	const ItemInteractionEvent event {.player = 21, .item = 17, .action = Action::Activate,
	    .inputSource = InputSource::Controller, .container = C::PersonalStash};
	auto activate = [&] { return OnActivate(nullptr, &event, nullptr) == Decision::Consume; };
	if (!activate() || !queued || !callback) return 1;
	const auto old = queued;
	if (!activate() || scheduled != 1) return 2;
	GameLeft(nullptr, nullptr, nullptr);
	if (!activate() || scheduled != 2 || queued == old) return 3;
	callback(nullptr, old);
	if (lookups || moves) return 4;
	callback(nullptr, queued);
	callback(nullptr, queued);
	if (lookups != 1 || moves != 1) return 5;
	busy = true;
	if (!activate() || scheduled != 3) return 6;
	busy = false;
	if (!activate() || scheduled != 4) return 7;
	callback(nullptr, queued);
	if (lookups != 2 || moves != 2) return 8;
	return Guest();
}
