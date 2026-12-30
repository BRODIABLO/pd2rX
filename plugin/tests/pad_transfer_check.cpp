// #2131, #1423. The SDK discards queued game work on leave. Exercise the real stash listener
// with a delayed callback and a new game that reuses the same handles.
#include "../core-ui/pad_binds.cpp"

namespace {
using namespace D2RL;
using namespace ItemInteractions;
using C = Items::ItemContainer;
Items::ItemInfo source {};
bool cubeOwned = true;  // #1792: a Horadric Cube in the backpack
// True when the lookup was for the Cube, which it then answers
bool CubeAsked(const PluginContext* ctx, const Inventory::ItemFilter* filter, Inventory::ItemCallback visit, void* user) noexcept {
	if (filter == nullptr || filter->containerMask != pd2::cube_owner::Places) return false;
	const Items::ItemInfo box {.code = Items::MakeItemCode('b', 'o', 'x', ' '), .container = Items::ItemContainer::Inventory};
	if (cubeOwned) visit(ctx, &box, user);
	return true;
}
Threads::Callback callback {};
void* queued {};
bool busy {};
int32_t stat70 {};
unsigned scheduled {}, lookups {}, moves {};
}

bool controller_split::ModifierAndRbHeld() noexcept { return true; }
void stash_tabs::CancelBaseStep() noexcept {}
auto stash_affinity::StackCount(ItemHandle) noexcept -> int32_t { return stat70; }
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
bool item_moves::MayLog() noexcept { return false; }
bool item_moves::Fits(const Items::ItemInfo&, C to, Items::ItemPlace* cell) noexcept {
	if (cell) *cell = {.x = 3, .y = 2};
	return to != C::Cube || cubeRoom;
}
bool item_moves::Start(const Items::ItemInfo& item, C to, uint32_t, Arrived then) noexcept {
	++starts;
	asked = item;
	askedTo = to;
	arrived = then;
	return true;
}

constexpr bool ArrivalCases() {
	using namespace pad_binds::stage;
	Bag a, b;
	a.Add({3, 640, 0, 0, 3});
	b = a;
	if (Arrival(a, b, 640) != Wait) return false;
	b.Add({11, 640, 1, 0, 50});
	auto two = b, merged = a;
	two.Add({12, 640, 2, 0, 1});
	merged.cells[0].quantity = 53;
	return Arrival(a, b, 640) == 1 && Arrival(a, two, 640) == Reject && Arrival(a, b, 641) == Reject &&
	       Arrival(a, merged, 640) == Reject && Arrival(b, a, 640) == Reject;
}
static_assert(ArrivalCases());

Items::ItemInfo backpack[2] {};
unsigned backpackCount {}, commands {};
ClientCommands::GridSharedStashTransactionCommand command {};
Threads::Callback ui {};
void* uiToken {};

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
	arrived(now);
	if (sent.runtimeId != 7 || sent.container != C::Inventory) return 25;
	sent = {};
	guest = {2, 1};  // another game: the old request must not send there
	arrived(now);
	if (sent.runtimeId) return 26;
	// A Maps stack whose count reads 1 (#1628): one withdrawal, and the host answers it with a new item of 50.
	source.code = pd2::affinity::Code("imma");
	source.quality = Items::Quality::Normal;
	source.quantity = 1;
	source.sharedStashPage = pd2::affinity::MapsPage;
	source.x = 5, source.y = 6;
	backpack[0] = {.classId = 640, .runtimeId = 3, .container = C::Inventory, .quantity = 3};
	backpackCount = 1;
	if (!chord() || starts != 2 || commands != 1 || !ui) return 27;
	if (command.opcode != 0x55 || command.itemId != 7 || command.stashId != 0x31 || command.fromPage != 4 || command.fromX != 5 ||
	    command.fromY != 6 || command.toPage != 0 || command.toPosition != (2u << 16 | 3u) || command.direction != 1) return 28;
	if (!chord() || commands != 1) return 29;  // one at a time
	ui(nullptr, uiToken);
	if (sent.runtimeId || !g_stage.deadline) return 30;
	backpack[1] = {.classId = 640, .runtimeId = 11, .container = C::Inventory, .x = 1, .quantity = 50};
	backpackCount = 2;
	ui(nullptr, uiToken);
	if (sent.runtimeId != 11 || sent.quantity != 50 || g_stage.deadline) return 31;
	sent = {};
	backpackCount = 1;
	if (!chord() || commands != 2) return 32;
	backpackCount = 2;
	panels = false;  // the stash closed before the send: the stack stays in the backpack
	ui(nullptr, uiToken);
	return sent.runtimeId || g_stage.deadline ? 33 : 0;
}

// #1620: the chord on a Maps slot. The SDK reads quantity 1 for a stack of 3 maps; stat 70 reads 3.
int Slots() {
	using namespace pad_binds;
	panels = cubeRoom = true;
	source.code = pd2::affinity::Code("m12");
	source.quality = Items::Quality::Normal;
	source.quantity = 1;
	source.sharedStashPage = pd2::affinity::HomeOf(source.code).page;
	stat70 = 1;
	const auto before = starts, sentCommands = commands, jobs = scheduled;
	cubeOwned = false;  // #1792: a guest without a Cube asks the host for nothing
	stat70 = 3;
	if (!SlotToCube(21, source) || starts != before || commands != sentCommands || scheduled != jobs) return 44;
	cubeOwned = true;
	stat70 = 1;
	if (SlotToCube(21, source) || starts != before || scheduled != jobs) return 40;  // one map: its button takes it
	stat70 = 3;
	if (!SlotToCube(21, source) || starts != before + 1 || askedTo != C::Cube || asked.quantity != 3 || commands != sentCommands) return 41;
	guest = {};
	if (!SlotToCube(21, source) || scheduled != jobs + 1 || starts != before + 1) return 42;
	source.quality = Items::Quality::Rare;
	stat70 = 0;
	return SlotToCube(21, source) ? 43 : 0;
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
	inventory.forEachInventoryItem = [](const PluginContext* ctx, PlayerHandle, const Inventory::ItemFilter* filter,
	                                    Inventory::ItemCallback visit, void* user) noexcept {
		if (CubeAsked(ctx, filter, visit, user)) return Inventory::Result::Success;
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
	cubeOwned = false;  // #1792: the chord is still ours, and nothing moves
	if (!activate()) return 9;
	callback(nullptr, queued);
	if (moves != 2) return 10;
	cubeOwned = true;
	inventory.forEachInventoryItem = [](const PluginContext* ctx, PlayerHandle, const Inventory::ItemFilter* filter,
	                                    Inventory::ItemCallback visit, void* user) noexcept {
		if (CubeAsked(ctx, filter, visit, user)) return Inventory::Result::Success;
		for (unsigned i = 0; i < backpackCount; ++i) visit(ctx, &backpack[i], user);
		return Inventory::Result::Success;
	};
	threads.runOnUiThread = [](const PluginContext*, Threads::Callback fn, void* token) noexcept {
		ui = fn;
		uiToken = token;
		return Threads::Result::Success;
	};
	NetworkService network {};
	network.sendClientCommand = [](const PluginContext*, const uint8_t* bytes, uint32_t size) noexcept {
		if (size != sizeof command) return Network::Result::InvalidArgument;
		std::memcpy(&command, bytes, size);
		++commands;
		return Network::Result::Success;
	};
	UnitService units {};
	units.getUnitInfo = [](const PluginContext*, UnitHandle, Units::UnitInfo* out) noexcept {
		out->identity.id = 0x31;
		return Units::Result::Success;
	};
	g_network = &network;
	g_units = &units;
	const int failed = Guest();
	return failed ? failed : Slots();
}
