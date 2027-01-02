// #1423. One First-stage SDK input listener replaces the hooks on D2R's grid and stack-tab clicks: it sees a click or the pad's A
// before D2R acts. A joined TCP/IP client has no game thread, so its moves are SDK move requests; the host and single player use
// transactions (hotkeys.cpp Run, TakeNow below). A request to another grid runs through the cursor, and its result alone does not
// say where the item is, so each result is checked against the item itself (After).
#include "item_moves.h"

#include "../controller_split.h"
#include "../hotkeys.h"
#include "../pad_binds.h"
#include "../stash_affinity.h"
#include "shard_corrupt.h"
#include "stock_take.h"
#include "cube_owner.h"
#include "stash_upgrade.h"
#include "log.h"
#include "map_grid.h"
#include "map_slots.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/input.h>
#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>
#include <D2RLPlugin/widgets.h>

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

namespace item_moves {
namespace {

namespace in = D2RL::Input;
namespace inv = D2RL::Inventory;
using D2RL::ItemInteractions::Modifier;
using D2RL::ItemInteractions::ModifierBit;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::InputService* g_input = nullptr;
const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::WidgetService* g_widgets = nullptr;
const D2RL::DataTableService* g_tables = nullptr;

constexpr uint32_t MaxLines = 60;
std::atomic<uint32_t> g_lines {0};

bool Info(D2RL::ItemHandle item, items::ItemInfo* info) noexcept {
	*info = {.structSize = items::ItemInfoSize};
	return item != D2RL::InvalidItemHandle && g_items->getItemInfo(g_context, item, info) == items::Result::Success;
}

bool EmptyCursor(D2RL::PlayerHandle* player) noexcept {
	D2RL::ItemHandle held {};
	return g_inventory->getLocalPlayer(g_context, player) == inv::Result::Success &&
	       g_inventory->getCursorItem(g_context, *player, &held) == inv::Result::NotFound;
}

// The Advanced Stash and ItemPlace take the player's unit handle, not the PlayerHandle.
bool PlayerUnit(D2RL::PlayerHandle player, D2RL::UnitHandle* unit) noexcept {
	return g_units != nullptr && g_units->handleFromPlayer(g_context, player, unit) == D2RL::Units::Result::Success;
}

uint32_t TabCount(D2RL::PlayerHandle player, uint32_t classId) noexcept {
	D2RL::UnitHandle unit {};
	inv::AdvancedStashEntry entry {.structSize = inv::AdvancedStashEntrySize};
	return PlayerUnit(player, &unit) && g_inventory->getAdvancedStashEntry(g_context, unit, classId, &entry) == inv::Result::Success ? entry.count : 0;
}

// ---- a guest's requests: one at a time, in g_move ----
struct Move {
	bool open;
	bool withdrawal;  // it adds singles: nothing goes through the cursor
	Step step;
	D2RL::ItemHandle item;
	items::ItemInfo from;
	Container target;
	Arrived arrived;
};
Move g_move {};

void OnResult(const D2RL::PluginContext*, const inv::ItemMoveResult* result, void*) noexcept;

inv::Result Ask(const items::ItemPlace& place, uint32_t quantity = 0) noexcept {
	const inv::ItemMoveRequest request {
	    .structSize = inv::ItemMoveRequestSize, .item = g_move.item, .target = place, .quantity = quantity, .callback = OnResult};
	uint64_t id = 0;
	const auto result = g_inventory->requestItemMove(g_context, &request, &id);
	g_move.open = result == inv::Result::Success;
	if (!g_move.open && MayLog()) {
		plog::Info("item move: guest %.4s to container %u not sent (%u)", reinterpret_cast<const char*>(&g_move.from.code),
		           static_cast<unsigned>(place.container), static_cast<unsigned>(result));
	}
	return result;
}

items::ItemPlace Automatic(Container target, uint32_t page = 0) noexcept {
	return {.structSize = items::ItemPlaceSize, .container = target, .placement = items::Placement::Automatic, .page = page};
}

void OnResult(const D2RL::PluginContext*, const inv::ItemMoveResult* result, void*) noexcept {
	const Move done = g_move;
	g_move.open = false;
	items::ItemInfo now {};
	// result->item can be invalid; a missing item is Lost, and nothing is sent for it
	const bool known = Info(result->item, &now);
	const Where where = Locate(known ? &now : nullptr, done.from, done.step == Step::PickUp ? Container::Cursor : done.target);
	const Next next = done.withdrawal ? (result->outcome == Outcome::Applied ? Next::Done : Next::Stop) : After(done.step, result->outcome, where);
	if (MayLog()) {
		plog::Info("item move: guest %.4s id %u to container %u step %u: outcome %u, item at %u, next %u", reinterpret_cast<const char*>(&done.from.code),
		           done.from.runtimeId, static_cast<unsigned>(done.target), static_cast<unsigned>(done.step), static_cast<unsigned>(result->outcome),
		           static_cast<unsigned>(where), static_cast<unsigned>(next));
	}
	if (done.withdrawal && next != Next::Done) inventory_lock::CancelStock();
	if (next == Next::Drop) {
		g_move.step = Step::Drop;
		// a second step that is not accepted leaves the item on the cursor too
		if (Ask(Automatic(Container::Ground)) == inv::Result::Success) return;
	}
	if (next == Next::Drop || next == Next::Return) {
		g_move.step = Step::Return;
		g_move.target = done.from.container;
		auto home = Automatic(done.from.container, done.from.container == Container::SharedStash ? static_cast<uint32_t>(done.from.sharedStashPage) : 0);
		home.placement = items::Placement::Exact;
		home.x = static_cast<uint32_t>(done.from.x);
		home.y = static_cast<uint32_t>(done.from.y);
		Ask(home);
		return;
	}
	if (next == Next::Done && done.step == Step::Single && !done.withdrawal) {
		hotkeys::DropSound(done.from.runtimeId);
		if (done.arrived != nullptr && known) done.arrived(now);
	} else if (next == Next::Done && done.step == Step::Place && done.arrived != nullptr && known) {
		done.arrived(now);
	}
}

// ---- Gems, Materials and Runes cells ----
// The class's stack in its tab. Two of them (a remove-only tab from another season): not told apart.
struct TabStack {
	uint32_t found = 0;
	items::ItemInfo info {};
};

bool FindTabStack(uint32_t classId, TabStack* stack) noexcept {
	namespace un = D2RL::Units;
	const un::UnitQuery query {.structSize = un::UnitQuerySize, .kindMask = un::KindItem, .classId = classId};
	uint32_t count = 0;
	const auto visit = [](const D2RL::PluginContext*, const un::UnitInfo* seen, void* user) noexcept {
		auto& out = *static_cast<TabStack*>(user);
		D2RL::UnitHandle unit {};
		D2RL::ItemHandle item {};
		items::ItemInfo info {};
		if (g_units->handleFromIdentity(g_context, &seen->identity, &unit) != un::Result::Success ||
		    g_units->toItemHandle(g_context, unit, &item) != un::Result::Success || !Info(item, &info) || !InTab(info)) return un::Visit::Continue;
		++out.found;
		out.info = info;
		out.info.handle = item;
		return un::Visit::Continue;
	};
	return g_units->forEachUnit(g_context, &query, visit, stack, &count) == un::Result::Success && stack->found == 1;
}

// Game thread. The take is one new stack: the tab's count drops and the stack appears, or nothing happens. Carried stacks of
// the class are then filled from it (#1775). Each fill is undone if its other half fails, so the total stays the same.
void FillCarried(D2RL::PlayerHandle player, D2RL::ItemHandle taken, uint32_t quantity) noexcept {
	struct Bag {
		items::ItemInfo source {};
		items::ItemInfo stacks[80] {};
		uint32_t count = 0;
	};
	static Bag bag;  // game thread only; too big for the stack
	bag = {};
	// the SDK misread some stacks before (#1628), and filling from a wrong count would lose or make items
	if (!Info(taken, &bag.source) || bag.source.quantity != static_cast<int32_t>(quantity)) return;
	const inv::ItemFilter filter {.structSize = inv::ItemFilterSize, .containerMask = items::ContainerBit(Container::Inventory)};
	const auto collect = [](const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept {
		auto& out = *static_cast<Bag*>(user);
		if (item->classId == out.source.classId && item->runtimeId != out.source.runtimeId && item->quality == out.source.quality && out.count < 80) {
			out.stacks[out.count++] = *item;
		}
		return inv::IterationAction::Continue;
	};
	if (g_inventory->forEachInventoryItem(g_context, player, &filter, collect, &bag) != inv::Result::Success) return;
	const auto set = [player](D2RL::ItemHandle item, int32_t count) noexcept {
		const items::ItemEdit edit {.structSize = items::ItemEditSize, .fields = items::EditFieldBit(items::EditField::Quantity),
		                            .quantity = static_cast<uint32_t>(count)};
		return g_items->editItem(g_context, player, item, &edit) == items::Result::Success;
	};
	int32_t left = bag.source.quantity;
	for (uint32_t i = 0; i < bag.count && left > 0; ++i) {
		const auto& stack = bag.stacks[i];
		const int32_t add = TopUp(stack.quantity, left);
		if (add == 0) continue;
		if (!set(stack.handle, stack.quantity + add)) return;
		const bool paid = add == left ? g_items->destroyItem(g_context, player, taken, items::SocketedItemPolicy::RejectIfNotEmpty) == items::Result::Success
		                              : set(taken, left - add);
		if (!paid) {
			if (!set(stack.handle, stack.quantity)) plog::Warn("item move: a carried stack's count could not be put back to %d", stack.quantity);
			return;
		}
		left -= add;
	}
}

// The whole job fits in the queue's pointer, so two quick clicks never share state.
constexpr uint64_t Pack(uint32_t classId, uint32_t wanted, bool cube) noexcept {
	return uint64_t {classId} << 16 | uint64_t {wanted} << 1 | uint64_t {cube};
}

void TakeNow(const D2RL::PluginContext*, void* token) noexcept {
	const auto job = reinterpret_cast<uint64_t>(token);
	const bool cube = (job & 1) != 0;
	D2RL::PlayerHandle player {};
	items::AdvancedStashWithdrawRequest request {.structSize = items::AdvancedStashWithdrawRequestSize,
	                                             .classId = static_cast<uint32_t>(job >> 16),
	                                             .quantity = static_cast<uint32_t>(job >> 1) & 0x7fff,
	                                             .place = Automatic(cube ? Container::Cube : Container::Inventory)};
	if (g_inventory->getLocalPlayer(g_context, &player) != inv::Result::Success || !PlayerUnit(player, &request.place.owner)) return;
	if (cube && !pd2::cube_owner::Owned(g_context, g_inventory, player)) return;  // #1792
	request.player = player;
	items::AdvancedStashWithdrawResult result {.structSize = items::AdvancedStashWithdrawResultSize};
	auto status = g_items->withdrawAdvancedStashItem(g_context, &request, &result);
	const uint32_t wanted = request.quantity;
	uint32_t taken = status == items::Result::Success ? wanted : 0;
	const bool singles = status == items::Result::Unsupported && wanted > 1;
	if (singles) {  // potions, tokens and shards make no stack: one at a time, until one does not fit
		request.quantity = 1;
		while (taken < wanted && (status = g_items->withdrawAdvancedStashItem(g_context, &request, &result)) == items::Result::Success) ++taken;
	}
	if (MayLog()) {
		plog::Info("item move: tab class %u x%u to the %s: result %u, %u taken, %u left", request.classId, wanted, cube ? "Cube" : "inventory",
		           static_cast<unsigned>(status), taken, result.remainingCount);
	}
	if (status == items::Result::Success && !cube && !singles) FillCarried(player, result.item, wanted);
}

// True when the click is ours. A refused take leaves the tab as it was.
bool TakeFromTab(uint32_t classId, uint32_t limit, bool cube) noexcept {
	D2RL::PlayerHandle player {};
	if (!EmptyCursor(&player)) return false;
	// #1792: ours, so D2R does not pick the stack up either, and nothing is taken
	if (cube && !pd2::cube_owner::Owned(g_context, g_inventory, player)) return true;
	const uint32_t wanted = TabTake(TabCount(player, classId), limit);
	if (wanted == 0) return false;
	if (!Guest()) {
		return g_threads->runOnGameThread(g_context, TakeNow, reinterpret_cast<void*>(Pack(classId, wanted, cube))) == D2RL::Threads::Result::Success;
	}
	if (g_move.open) return true;
	TabStack stack {};
	if (!FindTabStack(classId, &stack)) {
		if (MayLog()) plog::Info("item move: guest tab class %u not taken: %u stacks found", classId, stack.found);
		return true;
	}
	// the host merges the new singles onto carried stacks once this client has seen them (#2191)
	if (!cube) inventory_lock::GuestStock(player, stack.info.runtimeId, classId, wanted);
	g_move = {.withdrawal = true, .step = Step::Single, .item = stack.info.handle, .from = stack.info, .target = cube ? Container::Cube : Container::Inventory};
	if (Ask(Automatic(g_move.target), wanted) != inv::Result::Success) inventory_lock::CancelStock();
	return true;
}

// ---- the listener ----
// A tab cell has no item handle: its widget is named "<advancedstash tab>/<item code>".
bool CellClass(const D2RL::Widgets::FocusEntry& entry, uint32_t* classId) noexcept {
	namespace dt = D2RL::DataTables;
	const char* leaf = std::strrchr(entry.widgetName, '/');
	if (leaf == nullptr || std::strncmp(entry.widgetName, "advancedstash", 13) != 0) return false;
	const size_t length = std::strlen(++leaf);
	if (length < 3 || length > 4) return false;
	char text[4] = {' ', ' ', ' ', ' '};
	std::memcpy(text, leaf, length);
	uint32_t code = 0;
	std::memcpy(&code, text, sizeof code);
	dt::RowView row {.structSize = dt::RowViewSize};
	if (g_tables->findRowByCode(g_context, dt::Bank::Rotw, dt::TableId::Items, code, &row) != dt::Result::Success) return false;
	*classId = row.rowIndex;
	return true;
}

// The Maps and Bossing pages lie under pd2rX's own buttons, "RXMapSlot<id>" (map_slots.h), so the pointer is on no grid cell there.
// The button's stack on the page the stash shows, the first in the order its take button uses. A map stays on its tier's storage
// page while the Maps page shows its button: storage finds it there too.
int MapSlotId(const D2RL::Widgets::FocusEntry& entry) noexcept {
	constexpr char Prefix[] = "RXMapSlot";
	const char* leaf = std::strrchr(entry.widgetName, '/');
	leaf = leaf == nullptr ? entry.widgetName : leaf + 1;
	return std::strncmp(leaf, Prefix, sizeof Prefix - 1) == 0 ? std::atoi(leaf + sizeof Prefix - 1) : 0;
}

// The Maps tab's grid cell "RXGridCell<n>" (1 to 45), or 0
int MapGridCell(const D2RL::Widgets::FocusEntry& entry) noexcept {
	constexpr char Prefix[] = "RXGridCell";
	const char* leaf = std::strrchr(entry.widgetName, '/');
	leaf = leaf == nullptr ? entry.widgetName : leaf + 1;
	return std::strncmp(leaf, Prefix, sizeof Prefix - 1) == 0 ? std::atoi(leaf + sizeof Prefix - 1) : 0;
}

// What that cell shows as last drawn, null for nothing
const map_grid::Entry* MapGridEntry(const D2RL::Widgets::FocusEntry& entry) noexcept {
	return map_grid::view.at(MapGridCell(entry) - 1);
}

bool MapSlotItem(const D2RL::Widgets::FocusEntry& entry, items::ItemInfo* info, bool storage = false) noexcept {
	const int id = MapSlotId(entry);
	const auto* shown = MapGridEntry(entry);
	const uint32_t cell = shown != nullptr ? shown->item : 0;
	if (id == 0 && cell == 0) return false;
	if (id != 0 && id <= 40 && !storage) return false;  // the map row only selects (BRODIABLO/Diablo#1709)
	struct Slot {
		int id;
		uint32_t page;
		int order;
		items::ItemInfo* info;
		bool storage;
		uint32_t item;
	} slot {id, stash_affinity::ViewPage(), INT32_MAX, info, false, cell};
	slot.storage = storage && slot.id <= 40 && slot.page == map_slots::viewPage(0);
	const auto visit = [](const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept {
		auto& out = *static_cast<Slot*>(user);
		if (out.item != 0) {
			if (item->runtimeId != out.item) return inv::IterationAction::Continue;
			out.order = 0;
			*out.info = *item;
			return inv::IterationAction::Stop;
		}
		if ((item->sharedStashPage != out.page && !out.storage) || map_slots::index(item->code) != out.id ||
		    !map_slots::belongs(out.id, item->sharedStashPage, item->x, item->y)) {
			return inv::IterationAction::Continue;
		}
		if (const int order = map_slots::withdrawalOrder(item->sharedStashPage, item->x, item->y); order < out.order) {
			out.order = order;
			*out.info = *item;
		}
		return inv::IterationAction::Continue;
	};
	const inv::ItemFilter filter {.structSize = inv::ItemFilterSize, .containerMask = items::ContainerBit(Container::SharedStash)};
	D2RL::PlayerHandle player {};
	return g_inventory->getLocalPlayer(g_context, &player) == inv::Result::Success &&
	       g_inventory->forEachInventoryItem(g_context, player, &filter, visit, &slot) == inv::Result::Success && slot.order != INT32_MAX;
}

constexpr uint32_t Modifiers(uint32_t held) noexcept {
	return ((held & 0x03) != 0 ? ModifierBit(Modifier::Shift) : 0) | ((held & 0x0c) != 0 ? ModifierBit(Modifier::Control) : 0) |
	       ((held & 0x30) != 0 ? ModifierBit(Modifier::Alt) : 0);
}

constexpr uint32_t Grids = items::ContainerBit(Container::Inventory) | items::ContainerBit(Container::Cube) |
                           items::ContainerBit(Container::PersonalStash) | items::ContainerBit(Container::SharedStash) |
                           items::ContainerBit(Container::CustomPage) | items::ContainerBit(Container::Trade);

in::InputEventResult __cdecl OnInput(const D2RL::PluginContext*, in::InputEvent* event, void*) noexcept {
	using in::InputEventResult;
	const bool mouse = event->device == in::InputDevice::Mouse;
	const bool right = mouse && event->code == static_cast<uint32_t>(in::MouseButton::Right);
	const bool left = mouse && event->code == static_cast<uint32_t>(in::MouseButton::Left);
	const bool pad = event->device == in::InputDevice::Controller && event->code == static_cast<uint32_t>(in::ControllerButton::A);
	if (event->kind != in::InputEventKind::Down || (!right && !left && !pad)) return InputEventResult::Native;
	D2RL::Widgets::UiFocus focus {.structSize = D2RL::Widgets::UiFocusSize};
	if (g_widgets->getUiFocus(g_context, &focus) != D2RL::Widgets::Result::Success) return InputEventResult::Native;
	const auto& entry = pad ? focus.focused : focus.hovered;
	const uint32_t mods = Modifiers(event->modifiers);
	const bool bound = right || (left && hotkeys::IsCubeLeft(mods));  // #2055: the clicks GridClick takes
	bool ours = false;
	if (uint32_t classId = 0; CellClass(entry, &classId)) {
		const bool cube = pad && controller_split::ModifierAndRbHeld();
		const bool upgrade = right && mods == ModifierBit(Modifier::Shift) && hotkeys::stash_upgrade::Has(classId);  // #2055: in place of the take
		uint32_t limit = 0;
		if (right && mods == ModifierBit(Modifier::Shift) && hotkeys::StashBindIsShiftRight()) limit = 50;  // #2180
		if (left && mods == ModifierBit(Modifier::Control)) limit = 50;                                      // #2185
		if (cube) limit = 50;                                                                                // #2899
		else if (pad && controller_split::RbAloneHeld()) limit = 5;                                          // #1515
		if ((limit != 0 || upgrade) && g_move.open) return InputEventResult::Consume;  // a double click must not cancel the first take's merge
		inventory_lock::CancelStock();
		ours = upgrade ? hotkeys::stash_upgrade::Click(classId) : limit != 0 && TakeFromTab(classId, limit, cube);
	} else if (items::ItemInfo info {}; (bound || (pad && controller_split::ModifierAndRbHeld())) && MapSlotItem(entry, &info, pad)) {
		// #1620: consumed, so the button under the pad focus does not also take from the slot. What the chord does not move
		// (a single map) stays the button's, as on any stash cell
		D2RL::PlayerHandle player {};
		const auto* shown = right ? MapGridEntry(entry) : nullptr;
		if (shown != nullptr && hotkeys::IsStashRight(mods)) {
			// #1709: one map a click, as the cell's Ctrl + click. The bind would move a whole stack, and on a guest no map at all.
			hotkeys::shard::PutAway();  // as any other right click: the next left click on the map must not corrupt it
			stash_affinity::QueueMapClick(-map_slots::index(info.code), 0, false, false, info.runtimeId);
			ours = true;  // also while the last take is still running: the stack never goes whole
		} else if (bound) {
			ours = hotkeys::GridClick(&info, mods, right);
		} else if (g_inventory->getLocalPlayer(g_context, &player) == inv::Result::Success) {
			ours = pad_binds::SlotToCube(player, info);
		}
	} else if (bound && (entry.flags & D2RL::Widgets::FocusItemSlot) != 0 && (items::ContainerBit(entry.place.container) & Grids) != 0) {
		D2RL::ItemHandle item {};
		const bool held = g_units->toItemHandle(g_context, entry.item, &item) == D2RL::Units::Result::Success && Info(item, &info);
		ours = hotkeys::GridClick(held ? &info : nullptr, mods, right);
	} else if (right && (MapSlotId(entry) != 0 || MapGridCell(entry) != 0)) {
		hotkeys::shard::PutAway();  // the map row, an empty cell or an empty slot: nothing to take, still a right click
	} else if (const int id = pad && controller_split::ModifierAndRbHeld() ? MapSlotId(entry) : 0; id != 0) {
		if (static bool logged = false; !logged) {  // UI thread
			logged = true;
			plog::Info("item move: the chord on slot %d is left to its button: no item found for it on page %u", id, stash_affinity::ViewPage());
		}
	}
	return ours ? InputEventResult::Consume : InputEventResult::Native;
}

}  // namespace

bool MayLog() noexcept {
	return g_lines.load() < MaxLines && g_lines.fetch_add(1) < MaxLines;
}

bool Guest() noexcept {
	return g_threads != nullptr &&
	       g_threads->runOnGameThread(g_context, [](const D2RL::PluginContext*, void*) noexcept {}, nullptr) == D2RL::Threads::Result::Unavailable;
}

bool Busy() noexcept { return g_move.open; }

bool Moving(uint32_t runtimeId) noexcept { return g_move.open && g_move.from.runtimeId == runtimeId; }

bool Start(const items::ItemInfo& item, Container target, uint32_t page, Arrived arrived) noexcept {
	if (g_inventory == nullptr || g_move.open) return false;
	g_move = {.step = Step::Single, .item = item.handle, .from = item, .target = target, .arrived = arrived};
	return Ask(Automatic(target, page)) == inv::Result::Success;
}

bool Drop(const items::ItemInfo& item) noexcept {
	if (g_inventory == nullptr || g_move.open) return false;
	g_move = {.step = Step::PickUp, .item = item.handle, .from = item, .target = Container::Ground};
	return Ask(Automatic(Container::Cursor)) == inv::Result::Success;
}

bool Place(const items::ItemInfo& item, const items::ItemPlace& to, Arrived arrived) noexcept {
	if (g_inventory == nullptr || g_move.open) return false;
	g_move = {.step = Step::Place, .item = item.handle, .from = item, .target = to.container, .arrived = arrived};
	return Ask(to) == inv::Result::Success;
}

bool Fits(const items::ItemInfo& item, Container target, items::ItemPlace* cell) noexcept {
	D2RL::UnitHandle unit {};
	items::ItemPlace place = Automatic(target), found {.structSize = items::ItemPlaceSize};
	if (g_units == nullptr || g_units->handleFromItem(g_context, item.handle, &unit) != D2RL::Units::Result::Success ||
	    g_inventory->findPlacement(g_context, unit, &place, &found) != inv::Result::Success) return false;
	if (cell != nullptr) *cell = found;
	return true;
}

bool MayDropLocked(const items::ItemInfo& item) noexcept {
	bool charm = true;
	return g_items->isItemOfType(g_context, item.unit, inv::MakeItemTypeFourCC("char"), &charm) == items::Result::Success && !charm;
}

bool TabItem(D2RL::ItemHandle item) noexcept {
	D2RL::UnitHandle unit {};
	uint32_t classId = 0;
	return g_units->handleFromItem(g_context, item, &unit) == D2RL::Units::Result::Success &&
	       g_inventory->getAdvancedStashClass(g_context, unit, &classId) == inv::Result::Success;
}

items::Result Deposit(D2RL::PlayerHandle player, const items::ItemInfo& item, int32_t count) noexcept {
	D2RL::UnitHandle owner {};
	uint32_t classId = 0;
	if (!PlayerUnit(player, &owner) || g_inventory->getAdvancedStashClass(g_context, item.unit, &classId) != inv::Result::Success) {
		return items::Result::Unavailable;
	}
	const auto run = [&](std::initializer_list<items::ExistingItemOperation> ops) {
		const items::ExistingItemTransaction transaction {.structSize = items::ExistingItemTransactionSize, .player = player,
		                                                  .operationCount = static_cast<uint32_t>(ops.size()), .operations = ops.begin()};
		items::ExistingItemTransactionResult result {.structSize = items::ExistingItemTransactionResultSize};
		return g_items->executeExistingItemTransaction(g_context, &transaction, &result);
	};
	const auto change = [&](int32_t delta) {
		items::ExistingItemOperation op {.structSize = items::ExistingItemOperationSize, .kind = items::ExistingItemOperationKind::AdvancedStashChange};
		op.stashChange = {.classId = classId, .delta = delta};
		return op;
	};
	const auto read = [&](inv::AdvancedStashEntry* entry) {
		*entry = {.structSize = inv::AdvancedStashEntrySize};
		return g_inventory->getAdvancedStashEntry(g_context, owner, classId, entry) == inv::Result::Success;
	};
	inv::AdvancedStashEntry entry {}, after {};
	const bool known = read(&entry);  // a cell that was never used has no entry yet: the Place makes it
	const int32_t units = known ? TabUnits(count, entry.count, entry.capacity) : count;
	if (units == 0 || (entry.flags & inv::AdvancedStashRemoveOnly) != 0) return items::Result::NoSpace;
	if (units < count) {
		if (item.quantity != count) return items::Result::Unsupported;  // the debit would work on another count (#1628)
		items::ExistingItemOperation debit {.structSize = items::ExistingItemOperationSize, .kind = items::ExistingItemOperationKind::Debit,
		                                    .item = item.handle};
		debit.debit.quantity = static_cast<uint32_t>(units);
		return run({change(units), debit});
	}
	items::ExistingItemOperation place {.structSize = items::ExistingItemOperationSize, .kind = items::ExistingItemOperationKind::Place,
	                                    .item = item.handle};
	place.place = Automatic(Container::AdvancedStash);
	place.place.owner = owner;
	const auto status = units > 1 ? run({place, change(units - 1)}) : run({place});
	// a later SDK whose Place counts the stack itself must not double it
	if (const int32_t want = static_cast<int32_t>(entry.count) + units;
	    status == items::Result::Success && read(&after) && static_cast<int32_t>(after.count) != want) {
		const auto fixed = run({change(want - static_cast<int32_t>(after.count))});
		if (MayLog()) plog::Warn("item move: a stash tab read %u after a deposit, set to %d: result %u", after.count, want, static_cast<unsigned>(fixed));
	}
	return status;
}

bool Install(const D2RL::PluginContext* context) noexcept {
	using D2RL::ServiceQueryResult;
	const D2RL::UnitService* units = nullptr;
	const D2RL::InventoryService* inventory = nullptr;
	g_context = context;
	if (context->QueryService(&g_input) != ServiceQueryResult::Success || context->QueryService(&inventory) != ServiceQueryResult::Success ||
	    !D2RL::HasInventoryServiceField(inventory, D2RL::InventoryServiceItemMoveFieldEnd) ||
	    context->QueryService(&g_items) != ServiceQueryResult::Success || !D2RL::HasItemServiceField(g_items, D2RL::ItemServiceSize) ||
	    context->QueryService(&g_threads) != ServiceQueryResult::Success || context->QueryService(&units) != ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(units, D2RL::UnitServiceToItemHandleFieldEnd) ||
	    context->QueryService(&g_widgets) != ServiceQueryResult::Success || context->QueryService(&g_tables) != ServiceQueryResult::Success) return false;
	g_inventory = inventory;
	g_units = units;
	// BRODIABLO/Diablo#1951: the stash page grid draws its search list over the stash, and its pointer listener (INT_MIN + 1)
	// consumes a press there. The mouse listener runs after it, so it never acts on the cell behind the list. The pad has no
	// pointer on the list and keeps its place among the other pad listeners.
	const auto listen = [context](int32_t priority, in::InputDeviceMask device, in::InputEventMask events) noexcept {
		const in::InputListenerRegistration listener {
		    .structSize = in::InputListenerRegistrationSize, .priority = priority, .stage = in::InputStage::First,
		    .devices = static_cast<uint32_t>(device), .events = static_cast<uint32_t>(events), .callback = OnInput};
		in::ListenerHandle handle {};
		return g_input->registerInputListener(context, &listener, &handle) == in::Result::Success;
	};
	return listen(INT32_MIN, in::InputDeviceMask::Mouse, in::InputEventMask::MouseButton) &&
	       listen(50, in::InputDeviceMask::Controller, in::InputEventMask::ControllerButton);
}

}  // namespace item_moves
