// #1423. A guest's move requests against a fake SDK: what follows each result, and that a move with an unknown outcome is never
// asked for again. Then the take from a tab: 50 at most (#2899), and carried stacks filled without changing the total.
#include "../core-ui/binds/item_moves.cpp"

#include <cstdio>
#include <vector>

namespace {
using namespace item_moves;
using D2RL::PluginContext;
items::ItemInfo g_now {};
bool g_known = true;
std::vector<inv::ItemMoveRequest> g_asked;
inv::Result g_accept = inv::Result::Success;
unsigned g_sounds {}, g_cancels {}, g_arrived {};
std::vector<items::ItemInfo> g_bag;
bool g_failDebit = false;
uint32_t g_view {};
bool g_chord = false;
uint32_t g_cubed {};
int g_mapAction {};
uint32_t g_mapItem {};
int g_putAway {};
bool g_cube = true;  // #1792: a Horadric Cube in the backpack
}  // namespace

bool controller_split::ModifierAndRbHeld() noexcept { return g_chord; }
bool pad_binds::SlotToCube(D2RL::PlayerHandle, const D2RL::Items::ItemInfo& item) noexcept {
	if (item.quantity < 2) return false;
	g_cubed = item.runtimeId;
	return true;
}
bool controller_split::RbAloneHeld() noexcept { return false; }
void inventory_lock::CancelStock() noexcept { ++g_cancels; }
bool inventory_lock::GuestStock(D2RL::PlayerHandle, uint32_t, uint32_t, uint32_t) noexcept { return true; }
bool hotkeys::StashBindIsShiftRight() noexcept { return true; }
static uint32_t g_clicked = 0, g_clickMods = 0;  // #2055: the item, modifiers and button that reached the hotkeys
static bool g_clickRight = false;
bool hotkeys::GridClick(const items::ItemInfo* item, uint32_t mods, bool right) noexcept {
	g_clicked = item != nullptr ? item->runtimeId : 0;
	g_clickMods = mods;
	g_clickRight = right;
	return item != nullptr && item->runtimeId == 61;
}
bool hotkeys::IsCubeLeft(uint32_t mods) noexcept {
	using D2RL::ItemInteractions::Modifier;
	return mods == (D2RL::ItemInteractions::ModifierBit(Modifier::Control) | D2RL::ItemInteractions::ModifierBit(Modifier::Shift));
}
static uint32_t g_upgradable = 0, g_upgraded = 0;  // #2055: the one class with an upgrade, and the clicks that asked for it
bool hotkeys::stash_upgrade::Has(uint32_t classId) noexcept { return classId == g_upgradable; }
bool hotkeys::stash_upgrade::Click(uint32_t) noexcept {
	++g_upgraded;
	return true;
}
void hotkeys::shard::PutAway() noexcept { ++g_putAway; }
void hotkeys::DropSound(uint32_t) noexcept { ++g_sounds; }
auto stash_affinity::ViewPage() noexcept -> uint32_t { return g_view; }
auto hotkeys::IsStashRight(uint32_t mods) noexcept -> bool { return mods == D2RL::ItemInteractions::ModifierBit(D2RL::ItemInteractions::Modifier::Shift); }
bool stash_affinity::QueueMapClick(int action, uint32_t, bool, bool modified, uint32_t item) noexcept {
	g_mapAction = modified ? 0 : action;
	g_mapItem = item;
	return true;
}

namespace {
static_assert(TabTake(255, 50) == 50 && TabTake(255, 200) == 50 && TabTake(7, 50) == 7 && TabTake(80, 5) == 5 && TabTake(0, 50) == 0);
static_assert(TabUnits(20, 240, 250) == 10 && TabUnits(20, 250, 250) == 0 && TabUnits(20, 200, 250) == 20 && TabUnits(1, 250, 250) == 0);
static_assert(TopUp(20, 50) == 30 && TopUp(49, 5) == 1 && TopUp(50, 5) == 0 && TopUp(255, 5) == 0 && TopUp(3, 0) == 0);
static_assert(After(Step::Drop, Outcome::TimedOut, Where::Cursor) == Next::Stop);
static_assert(After(Step::PickUp, Outcome::Cancelled, Where::Cursor) == Next::Stop);
static_assert(After(Step::Return, Outcome::Refused, Where::Cursor) == Next::Stop);
static_assert(After(Step::PickUp, Outcome::Applied, Where::Source) == Next::Stop);
static_assert(After(Step::Single, Outcome::Refused, Where::Lost) == Next::Stop);

items::ItemInfo Cap() {
	return {.handle = 17, .code = items::MakeItemCode('c', 'a', 'p', ' '), .runtimeId = 9, .container = Container::Inventory, .x = 2, .y = 1, .quantity = 1};
}

void Begin(items::ItemInfo item) {
	g_now = item;
	g_known = true;
	g_asked.clear();
	g_accept = inv::Result::Success;
	g_sounds = g_cancels = g_arrived = 0;
	g_move = {};
}

// The host's answer while the item is in container (Inventory: its old cell)
void Answer(Outcome outcome, Container container) {
	g_now.container = container;
	const inv::ItemMoveResult result {.structSize = inv::ItemMoveResultSize, .outcome = outcome,
	                                  .item = g_known ? D2RL::ItemHandle {17} : D2RL::InvalidItemHandle};
	g_asked.back().callback(nullptr, &result, g_asked.back().userData);
}

bool Home(const inv::ItemMoveRequest& request) {
	return request.target.container == Container::Inventory && request.target.placement == items::Placement::Exact && request.target.x == 2 && request.target.y == 1;
}

int Moves() {
	const auto stash = [] { Begin(Cap()); return Start(Cap(), Container::PersonalStash, 0, [](const items::ItemInfo&) noexcept { ++g_arrived; }); };
	if (!stash() || !Busy() || Start(Cap(), Container::Cube) || Drop(Cap()) || g_asked.size() != 1) return 1;
	Answer(Outcome::Applied, Container::PersonalStash);
	if (Busy() || g_asked.size() != 1 || g_sounds != 1 || g_arrived != 1) return 2;
	stash();
	Answer(Outcome::Refused, Container::Inventory);  // in place
	if (Busy() || g_asked.size() != 1 || g_sounds || g_arrived) return 3;
	stash();
	Answer(Outcome::Refused, Container::Cursor);  // the second command failed: back to its cell, once
	if (!Busy() || g_asked.size() != 2 || !Home(g_asked[1])) return 4;
	Answer(Outcome::Refused, Container::Cursor);
	if (Busy() || g_asked.size() != 2 || g_sounds || g_arrived) return 5;
	stash();
	g_known = false;  // gone
	Answer(Outcome::Refused, Container::PersonalStash);
	if (Busy() || g_asked.size() != 1 || g_arrived) return 6;
	for (const auto at : {Container::Inventory, Container::Cursor, Container::PersonalStash}) {
		for (const auto outcome : {Outcome::TimedOut, Outcome::Cancelled}) {
			stash();
			Answer(outcome, at);
			if (Busy() || g_asked.size() != 1 || g_arrived) return 7;
		}
	}
	// pd2rX #114: one named move to or from the cursor. Whatever the answer and wherever the item is, no second move follows
	for (const auto at : {Container::Inventory, Container::Cursor, Container::SharedStash}) {
		for (const auto outcome : {Outcome::Applied, Outcome::Refused, Outcome::TimedOut, Outcome::Cancelled}) {
			Begin(Cap());
			if (!Place(Cap(), {.structSize = items::ItemPlaceSize, .container = Container::Cursor}, [](const items::ItemInfo&) noexcept { ++g_arrived; }) ||
			    Place(Cap(), {}, nullptr)) return 9;
			Answer(outcome, at);
			if (Busy() || g_asked.size() != 1 || g_sounds || g_arrived != (outcome == Outcome::Applied ? 1U : 0U)) return 10;
		}
	}
	Begin(Cap());
	g_accept = inv::Result::NoSpace;  // full: refused before anything is sent
	if (Start(Cap(), Container::PersonalStash) || Busy() || g_asked.size() != 1) return 8;
	return 0;
}

int Drops() {
	const auto pick = [] { Begin(Cap()); return Drop(Cap()) && g_asked[0].target.container == Container::Cursor; };
	if (!pick()) return 20;
	Answer(Outcome::Applied, Container::Cursor);
	if (!Busy() || g_asked.size() != 2 || g_asked[1].target.container != Container::Ground) return 21;
	Answer(Outcome::Refused, Container::Unknown);  // as measured: it is on the ground, reported as Refused
	if (Busy() || g_asked.size() != 2) return 22;
	pick();
	Answer(Outcome::Applied, Container::Cursor);
	Answer(Outcome::Refused, Container::Cursor);
	if (!Busy() || g_asked.size() != 3 || !Home(g_asked[2])) return 23;
	Answer(Outcome::Applied, Container::Inventory);
	if (Busy() || g_asked.size() != 3) return 24;
	pick();
	Answer(Outcome::Applied, Container::Cursor);
	Answer(Outcome::TimedOut, Container::Cursor);  // it may still land on the ground
	if (Busy() || g_asked.size() != 2) return 25;
	pick();
	Answer(Outcome::Refused, Container::Inventory);
	if (Busy() || g_asked.size() != 1) return 26;
	return 0;
}

int Total() {
	int sum = 0;
	for (const auto& item : g_bag) sum += item.quantity;
	return sum;
}

int Fills() {
	const auto stack = [](D2RL::ItemHandle handle, int32_t count) {
		return items::ItemInfo {.handle = handle, .classId = 640, .runtimeId = static_cast<uint32_t>(handle), .container = Container::Inventory, .quantity = count};
	};
	g_bag = {stack(1, 20), stack(2, 50), stack(3, 50)};
	FillCarried(1, 3, 50);
	if (g_bag[0].quantity != 50 || g_bag[1].quantity != 50 || g_bag[2].quantity != 20) return 40;
	g_bag = {stack(1, 47), stack(2, 48), stack(3, 5)};
	FillCarried(1, 3, 5);
	if (g_bag.size() != 2 || Total() != 100) return 41;
	g_bag = {stack(1, 20), stack(3, 50)};
	g_failDebit = true;
	FillCarried(1, 3, 50);
	g_failDebit = false;
	if (g_bag[0].quantity != 20 || g_bag[1].quantity != 50) return 42;
	g_bag = {stack(1, 20), stack(3, 1)};  // #1628: the new stack of 50 reads 1, so it is left alone
	FillCarried(1, 3, 50);
	return g_bag.size() == 2 && g_bag[0].quantity == 20 ? 0 : 43;
}

// Orbs on the Maps page lie under the button RXMapSlot41 + index: the stack on the shown page answers, no other page's.
int MapSlots(D2RL::InventoryService& inventory) {
	inventory.forEachInventoryItem = [](const PluginContext* context, D2RL::PlayerHandle, const inv::ItemFilter* filter, inv::ItemCallback visit, void* user) noexcept {
		if (filter != nullptr && filter->containerMask == pd2::cube_owner::Places) {
			const items::ItemInfo box {.code = items::MakeItemCode('b', 'o', 'x', ' '), .container = Container::Inventory};
			if (g_cube) visit(context, &box, user);
			return inv::Result::Success;
		}
		for (const auto& item : g_bag) visit(context, &item, user);
		return inv::Result::Success;
	};
	const uint32_t code = pd2::affinity::Code("imma");
	const auto home = pd2::affinity::HomeOf(code);
	const auto at = [&](uint32_t id, uint32_t page) {
		return items::ItemInfo {.code = code, .runtimeId = id, .container = Container::SharedStash, .sharedStashPage = page, .x = home.column, .y = home.row, .quantity = 60};
	};
	D2RL::Widgets::FocusEntry entry {};
	std::snprintf(entry.widgetName, sizeof entry.widgetName, "RXMapSlot%d", map_slots::index(code));
	items::ItemInfo info {};
	g_view = home.page;
	g_bag = {at(3, home.page + 1), at(4, home.page)};
	if (!MapSlotItem(entry, &info) || info.runtimeId != 4) return 80;
	g_bag = {at(3, home.page + 1)};
	if (MapSlotItem(entry, &info)) return 81;
	g_bag = {at(4, home.page)};
	std::snprintf(entry.widgetName, sizeof entry.widgetName, "RXMapSlot%d", map_slots::index(code) + 1);
	if (MapSlotItem(entry, &info)) return 82;
	std::strcpy(entry.widgetName, "basicstash_container/grid");
	if (MapSlotItem(entry, &info)) return 83;
	// #1620: LB + RB + A on the slot's button goes to the Cube and never reaches the button; A alone does
	static D2RL::WidgetService widgets {};
	static char focused[64];
	std::snprintf(focused, sizeof focused, "RXMapSlot%d", map_slots::index(code));
	widgets.getUiFocus = [](const PluginContext*, D2RL::Widgets::UiFocus* focus) noexcept {
		std::memcpy(focus->focused.widgetName, focused, sizeof focused);
		return D2RL::Widgets::Result::Success;
	};
	inventory.getLocalPlayer = [](const PluginContext*, D2RL::PlayerHandle* player) noexcept {
		*player = 1;
		return inv::Result::Success;
	};
	g_widgets = &widgets;
	g_inventory = &inventory;
	D2RL::Input::InputEvent press {};
	press.device = D2RL::Input::InputDevice::Controller;
	press.kind = D2RL::Input::InputEventKind::Down;
	press.code = static_cast<uint32_t>(D2RL::Input::ControllerButton::A);
	g_chord = false;
	if (OnInput(nullptr, &press, nullptr) != D2RL::Input::InputEventResult::Native || g_cubed != 0) return 84;
	// a map stack is on its tier's storage page while the Maps page shows its button; a single map stays the button's
	const uint32_t map = pd2::affinity::Code("m12");
	const auto orbs = g_bag;
	const auto store = pd2::affinity::HomeOf(map);
	g_bag = {{.code = map, .runtimeId = 7, .container = Container::SharedStash, .sharedStashPage = store.page, .x = 2, .y = store.row, .quantity = 8}};
	std::snprintf(focused, sizeof focused, "RXMapSlot%d", map_slots::index(map));
	g_chord = true;
	if (store.page == g_view || OnInput(nullptr, &press, nullptr) != D2RL::Input::InputEventResult::Consume || g_cubed != 7) return 86;
	g_cubed = 0;
	g_bag[0].quantity = 1;
	if (OnInput(nullptr, &press, nullptr) != D2RL::Input::InputEventResult::Native || g_cubed != 0) return 87;
	g_view = pd2::affinity::BossingPage;
	g_bag[0].quantity = 8;
	if (OnInput(nullptr, &press, nullptr) != D2RL::Input::InputEventResult::Native || g_cubed != 0) return 88;
	g_view = home.page;
	g_bag = orbs;
	std::snprintf(focused, sizeof focused, "RXMapSlot%d", map_slots::index(code));
	g_chord = false;
	g_chord = true;
	if (OnInput(nullptr, &press, nullptr) != D2RL::Input::InputEventResult::Consume || g_cubed != 4) return 85;
	g_chord = false;
	return 0;
}

// #1709: the stash bind on a cell of the Maps grid takes one map, as Ctrl + click there does, whatever the map is: the bind's own
// path moves no map out of the stash for a guest. Each puts an armed Worldstone Shard away, or the next left click on the map
// corrupts it. Uses MapSlots' services.
int GridStashBind() {
	const uint32_t map = pd2::affinity::Code("m13");
	const auto home = pd2::affinity::HomeOf(map);
	static D2RL::WidgetService widgets {};
	static const char* hovered;
	hovered = "RXGridCell1";
	widgets.getUiFocus = [](const PluginContext*, D2RL::Widgets::UiFocus* focus) noexcept {
		std::snprintf(focus->hovered.widgetName, sizeof focus->hovered.widgetName, "%s", hovered);
		return D2RL::Widgets::Result::Success;
	};
	g_widgets = &widgets;
	g_bag = {{.code = map, .runtimeId = 7, .container = Container::SharedStash, .sharedStashPage = home.page, .x = 2, .y = home.row, .quantity = 1}};
	map_grid::view.open = true;
	map_grid::view.list.count = 0;
	map_grid::view.list.add({.item = 7, .units = 10});
	D2RL::Input::InputEvent click {};
	click.device = D2RL::Input::InputDevice::Mouse;
	click.kind = D2RL::Input::InputEventKind::Down;
	click.code = static_cast<uint32_t>(D2RL::Input::MouseButton::Right);
	click.modifiers = 0x01;  // Shift
	if (OnInput(nullptr, &click, nullptr) != D2RL::Input::InputEventResult::Consume || g_mapAction != -13 || g_mapItem != 7) return 90;
	int failed = g_putAway == 1 ? 0 : 93, at = 100;
	g_mapAction = 0;
	click.modifiers = 0x04;  // Ctrl: the drop bind keeps its own path
	OnInput(nullptr, &click, nullptr);
	if (g_mapAction != 0) return 91;
	click.modifiers = 0x01;
	// a single map of any kind, on the host and on a guest (no game thread); m33 is a tier 5 map
	static D2RL::ThreadService threads {};
	g_threads = &threads;
	struct Single {
		const char* code;
		int slot;
		items::Quality quality;
		map_grid::Kind kind;
	};
	for (const bool guest : {false, true}) {
		if (guest) threads.runOnGameThread = [](const PluginContext*, D2RL::Threads::Callback, void*) noexcept { return D2RL::Threads::Result::Unavailable; };
		else threads.runOnGameThread = [](const PluginContext*, D2RL::Threads::Callback, void*) noexcept { return D2RL::Threads::Result::Success; };
		for (const Single& one : {Single {"m13", 13, items::Quality::Normal, map_grid::Kind::White}, Single {"m13", 13, items::Quality::Rare, map_grid::Kind::Rare},
		                          Single {"m13", 13, items::Quality::Magic, map_grid::Kind::Magic}, Single {"m33", 33, items::Quality::Unique, map_grid::Kind::Unique}}) {
			const uint32_t code = pd2::affinity::Code(one.code);
			const auto row = pd2::affinity::HomeOf(code);
			g_bag = {{.code = code, .runtimeId = 9, .container = Container::SharedStash, .sharedStashPage = row.page, .x = 2, .y = row.row,
			          .quality = one.quality, .quantity = 1}};
			map_grid::view.list.count = 0;
			map_grid::view.list.add({.item = 9, .units = 1, .kind = one.kind});
			g_mapAction = 0;
			g_mapItem = 0;
			g_putAway = 0;
			if (Guest() != guest || OnInput(nullptr, &click, nullptr) != D2RL::Input::InputEventResult::Consume || g_mapAction != -one.slot || g_mapItem != 9 || g_putAway != 1) {
				std::printf("item_moves_check: single map case %d failed (shard put away %d times)\n", at, g_putAway);
				failed = failed ? failed : at;
			}
			++at;
		}
	}
	g_threads = nullptr;
	if (failed) return failed;
	map_grid::view.list.count = 0;  // an empty cell takes nothing
	g_mapAction = 0;
	if (OnInput(nullptr, &click, nullptr) != D2RL::Input::InputEventResult::Native || g_mapAction != 0) return 92;
	// a right click that takes nothing: the empty cell above, and the map row, which only selects
	for (const char* name : {"RXGridCell1", "RXMapSlot13"}) {
		for (const uint32_t held : {0x00u, 0x01u}) {
			hovered = name;
			click.modifiers = held;
			g_putAway = 0;
			if (OnInput(nullptr, &click, nullptr) != D2RL::Input::InputEventResult::Native || g_mapAction != 0 || g_putAway != 1) {
				std::printf("item_moves_check: right click on %s with modifiers %u: shard put away %d times\n", name, held, g_putAway);
				failed = 94;
			}
		}
	}
	if (failed) return failed;
	map_grid::view.close();
	return 0;
}

// #2055: the Cube bind on the left button takes the right click's way: a grid cell and a slot of the reserved pages, but no other left click.
int LeftCube() {
	static D2RL::WidgetService widgets {};
	static D2RL::UnitService units {};
	static const char* hovered;
	hovered = "";
	widgets.getUiFocus = [](const PluginContext*, D2RL::Widgets::UiFocus* focus) noexcept {
		std::snprintf(focus->hovered.widgetName, sizeof focus->hovered.widgetName, "%s", hovered);
		focus->hovered.flags = D2RL::Widgets::FocusItemSlot;
		focus->hovered.item = 61;
		focus->hovered.place.container = Container::PersonalStash;
		return D2RL::Widgets::Result::Success;
	};
	units.toItemHandle = [](const PluginContext*, D2RL::UnitHandle unit, D2RL::ItemHandle* item) noexcept { *item = unit; return D2RL::Units::Result::Success; };
	const auto* before = g_units;
	g_widgets = &widgets;
	g_units = &units;
	g_bag = {{.handle = 61, .code = items::MakeItemCode("cap"), .runtimeId = 61, .container = Container::PersonalStash, .quantity = 1}};
	D2RL::Input::InputEvent click {};
	click.device = D2RL::Input::InputDevice::Mouse;
	click.kind = D2RL::Input::InputEventKind::Down;
	click.code = static_cast<uint32_t>(D2RL::Input::MouseButton::Left);
	const auto press = [&](uint32_t held) {
		g_clicked = 0;
		click.modifiers = held;
		return OnInput(nullptr, &click, nullptr) == D2RL::Input::InputEventResult::Consume;
	};
	int failed = 0;
	if (!press(0x05) || g_clicked != 61 || g_clickRight || !hotkeys::IsCubeLeft(g_clickMods)) failed = 110;
	for (const uint32_t held : {0x00u, 0x01u, 0x04u, 0x15u}) {
		if (press(held) || g_clicked != 0) failed = 111;
	}
	const uint32_t key = pd2::affinity::Code("imma");  // an orb under its own button
	const auto home = pd2::affinity::HomeOf(key);
	static char slot[32];
	std::snprintf(slot, sizeof slot, "RXMapSlot%d", map_slots::index(key));
	hovered = slot;
	g_view = home.page;
	g_bag = {{.handle = 61, .code = key, .runtimeId = 61, .container = Container::SharedStash, .sharedStashPage = home.page, .x = home.column, .y = home.row, .quantity = 3}};
	if (!press(0x05) || g_clicked != 61 || g_clickRight) failed = 112;
	g_view = 0;
	g_units = before;
	return failed;
}

// #2055: Shift + right click on a tab's stack with an upgrade asks for it and takes nothing out; every other take stays.
int g_takes = 0;
int TabUpgrades(D2RL::InventoryService& inventory) {
	static D2RL::WidgetService widgets {};
	static D2RL::DataTableService tables {};
	static D2RL::ThreadService threads {};
	static const char* hovered;
	widgets.getUiFocus = [](const PluginContext*, D2RL::Widgets::UiFocus* focus) noexcept {
		std::snprintf(focus->hovered.widgetName, sizeof focus->hovered.widgetName, "%s", hovered);
		return D2RL::Widgets::Result::Success;
	};
	tables.findRowByCode = [](const PluginContext*, D2RL::DataTables::Bank, D2RL::DataTables::TableId, uint32_t code, D2RL::DataTables::RowView* row) noexcept {
		row->rowIndex = code == items::MakeItemCode("r07") ? 615 : 641;
		return D2RL::DataTables::Result::Success;
	};
	threads.runOnGameThread = [](const PluginContext*, D2RL::Threads::Callback callback, void*) noexcept {
		g_takes += callback == TakeNow;
		return D2RL::Threads::Result::Success;
	};
	inventory.getCursorItem = [](const PluginContext*, D2RL::PlayerHandle, D2RL::ItemHandle*) noexcept { return inv::Result::NotFound; };
	inventory.getAdvancedStashEntry = [](const PluginContext*, D2RL::UnitHandle, uint32_t, inv::AdvancedStashEntry* out) noexcept {
		out->count = 9;
		return inv::Result::Success;
	};
	g_widgets = &widgets;
	g_tables = &tables;
	g_threads = &threads;
	g_upgradable = 615;
	D2RL::Input::InputEvent click {};
	click.device = D2RL::Input::InputDevice::Mouse;
	click.kind = D2RL::Input::InputEventKind::Down;
	const auto press = [&](D2RL::Input::MouseButton button, uint32_t held) {
		g_takes = 0, g_upgraded = 0;
		click.code = static_cast<uint32_t>(button);
		click.modifiers = held;
		return OnInput(nullptr, &click, nullptr) == D2RL::Input::InputEventResult::Consume;
	};
	using D2RL::Input::MouseButton;
	int failed = 0;
	hovered = "advancedstashrunes/r07";
	if (!press(MouseButton::Right, 0x01) || g_upgraded != 1 || g_takes != 0) failed = 120;
	if (!press(MouseButton::Left, 0x04) || g_upgraded != 0 || g_takes != 1) failed = 121;
	if (press(MouseButton::Right, 0x05) || g_upgraded != 0 || g_takes != 0) failed = 122;
	g_move.open = true;
	if (!press(MouseButton::Right, 0x01) || g_upgraded != 0) failed = 123;  // a guest's take is still running
	g_move.open = false;
	hovered = "advancedstashrunes/r33";
	if (!press(MouseButton::Right, 0x01) || g_upgraded != 0 || g_takes != 1) failed = 124;
	g_threads = nullptr;
	return failed;
}

// A joined client's take finds the tab's stack among all the items of its class. The places are as the SDK gave them on 1.4.2: a
// stack put in the tab in this game, one the game was loaded with, and what must never be taken for it.
int TabStacks(D2RL::UnitService& units, D2RL::InventoryService& inventory) {
	units.forEachUnit = [](const PluginContext* context, const D2RL::Units::UnitQuery* query, D2RL::Units::UnitCallback visit, void* user, uint32_t* count) noexcept {
		for (const auto& item : g_bag) {
			if (item.classId != query->classId) continue;
			const D2RL::Units::UnitInfo unit {.structSize = D2RL::Units::UnitInfoSize, .identity = {.id = item.runtimeId}};
			++*count;
			visit(context, &unit, user);
		}
		return D2RL::Units::Result::Success;
	};
	units.handleFromIdentity = [](const PluginContext*, const D2RL::Lifecycle::UnitIdentity* identity, D2RL::UnitHandle* unit) noexcept {
		*unit = identity->id;
		return D2RL::Units::Result::Success;
	};
	units.toItemHandle = [](const PluginContext*, D2RL::UnitHandle unit, D2RL::ItemHandle* item) noexcept {
		*item = unit;
		return D2RL::Units::Result::Success;
	};
	inventory.getCursorItem = [](const PluginContext*, D2RL::PlayerHandle, D2RL::ItemHandle*) noexcept { return inv::Result::NotFound; };
	inventory.getAdvancedStashEntry = [](const PluginContext*, D2RL::UnitHandle, uint32_t classId, inv::AdvancedStashEntry* out) noexcept {
		*out = {.structSize = inv::AdvancedStashEntrySize, .classId = classId, .count = 100, .capacity = 250};
		return inv::Result::Success;
	};
	static D2RL::ThreadService threads {};
	threads.runOnGameThread = [](const PluginContext*, D2RL::Threads::Callback, void*) noexcept { return D2RL::Threads::Result::Unavailable; };
	g_threads = &threads;
	const auto at = [](uint32_t id, Container container, int32_t inventoryPage, uint32_t sharedPage) {
		return items::ItemInfo {.handle = id, .classId = 545, .runtimeId = id, .container = container, .inventoryPage = inventoryPage,
		                        .sharedStashPage = sharedPage, .quantity = 1};
	};
	const auto placed = at(14, Container::Belt, 4, UINT32_MAX), loaded = at(3, Container::SharedStash, 4, UINT32_MAX);
	const auto belt = at(15, Container::Belt, -1, UINT32_MAX), carried = at(16, Container::Inventory, 0, UINT32_MAX);
	const auto page = at(5, Container::SharedStash, 4, 2);
	const auto takes = [](std::vector<items::ItemInfo> bag) {
		Begin(Cap());
		g_bag = std::move(bag);
		const bool ours = TakeFromTab(545, 50, false);  // ours even when nothing is found: D2R's own click must not run
		return ours && !g_asked.empty() && g_asked[0].quantity == 50 && Busy() ? g_asked[0].item : D2RL::ItemHandle {};
	};
	if (takes({belt, carried, placed, page}) != 14) return 90;
	if (takes({page, belt, loaded, carried}) != 3) return 91;
	if (takes({belt, carried, page}) != 0 || !g_asked.empty()) return 92;
	if (takes({placed, loaded}) != 0) return 93;
	Begin(Cap());
	if (Moving(9) || !Start(Cap(), Container::Cube) || !Moving(9) || Moving(8)) return 94;
	g_move = {};
	return 0;
}

// A tab of potions: they make no stack, so a take of 6 is six takes of one, and it stops at the first that does not fit.
unsigned g_tab {}, g_room {}, g_calls {};
int Singles(D2RL::ItemService& service) {
	service.withdrawAdvancedStashItem = [](const PluginContext*, const items::AdvancedStashWithdrawRequest* request,
	                                       items::AdvancedStashWithdrawResult*) noexcept {
		++g_calls;
		if (request->quantity != 1) return items::Result::Unsupported;
		if (g_room == 0) return items::Result::NoSpace;
		--g_room;
		--g_tab;
		return items::Result::Success;
	};
	g_tab = 20, g_room = 40;
	TakeNow(nullptr, reinterpret_cast<void*>(Pack(515, 6, false)));
	if (g_tab != 14 || g_calls != 7) return 50;
	g_room = 2;
	TakeNow(nullptr, reinterpret_cast<void*>(Pack(515, 6, true)));
	if (g_tab != 12) return 51;
	g_cube = false;  // #1792: without a Cube the tab keeps its stack
	g_room = 40;
	TakeNow(nullptr, reinterpret_cast<void*>(Pack(515, 6, true)));
	g_cube = true;
	return g_tab == 12 ? 0 : 52;
}

// A deposit credits every unit of the stack. As measured in game: a Place alone adds 1, whatever the stack holds, and a cell that
// was never used has no entry until then.
inv::AdvancedStashEntry g_entry {};
bool g_noEntry {};
int g_placeCounts {};
items::Result g_answer {};
int Deposits(D2RL::InventoryService& inventory, D2RL::ItemService& service) {
	inventory.getAdvancedStashClass = [](const PluginContext*, D2RL::UnitHandle, uint32_t* classId) noexcept { *classId = 640; return inv::Result::Success; };
	inventory.getAdvancedStashEntry = [](const PluginContext*, D2RL::UnitHandle, uint32_t, inv::AdvancedStashEntry* out) noexcept {
		if (g_noEntry) return inv::Result::Unavailable;
		*out = g_entry;
		return inv::Result::Success;
	};
	service.executeExistingItemTransaction = [](const PluginContext*, const items::ExistingItemTransaction* t, items::ExistingItemTransactionResult*) noexcept {
		using Kind = items::ExistingItemOperationKind;
		if (g_answer != items::Result::Success) return g_answer;
		for (uint32_t i = 0; i < t->operationCount; ++i) {
			const auto& op = t->operations[i];
			if (op.kind == Kind::Place && op.place.container == Container::AdvancedStash) {
				g_entry.count += g_placeCounts;
				g_noEntry = false;
				g_bag.clear();
			} else if (op.kind == Kind::AdvancedStashChange && op.item == D2RL::InvalidItemHandle && !g_noEntry) {
				g_entry.count += op.stashChange.delta;
			} else if (op.kind == Kind::Debit) {
				g_bag[0].quantity -= static_cast<int32_t>(op.debit.quantity);
			} else {
				return items::Result::InvalidArgument;
			}
		}
		return items::Result::Success;
	};
	const auto put = [](uint32_t count, int32_t quantity, int32_t units) {
		g_entry = {.structSize = inv::AdvancedStashEntrySize, .classId = 640, .count = count, .capacity = 250};
		g_bag = {{.handle = 1, .classId = 640, .container = Container::Inventory, .quantity = quantity}};
		return Deposit(1, g_bag[0], units);
	};
	g_answer = items::Result::Success;
	g_placeCounts = 1;
	if (put(5, 20, 20) != items::Result::Success || g_entry.count != 25 || !g_bag.empty()) return 70;
	g_noEntry = true;
	if (put(0, 20, 20) != items::Result::Success || g_entry.count != 20 || !g_bag.empty()) return 71;
	if (put(3, 0, 1) != items::Result::Success || g_entry.count != 4 || !g_bag.empty()) return 72;  // a potion has no count
	if (put(240, 20, 20) != items::Result::Success || g_entry.count != 250 || g_bag[0].quantity != 10) return 73;
	if (put(250, 20, 20) != items::Result::NoSpace || g_entry.count != 250 || g_bag[0].quantity != 20) return 74;
	if (put(240, 1, 20) != items::Result::Unsupported || g_entry.count != 240 || g_bag[0].quantity != 1) return 75;
	g_placeCounts = 20;  // an SDK that counts the stack itself
	if (put(5, 20, 20) != items::Result::Success || g_entry.count != 25) return 76;
	g_answer = items::Result::Busy;
	return put(5, 20, 20) == items::Result::Busy && g_entry.count == 5 && g_bag.size() == 1 ? 0 : 77;
}

// The loader refuses unknown mask bits, and a missing one drops the mouse or the pad without a word.
std::vector<in::InputListenerRegistration> g_registered;
template <class Service>
const void* Full() {
	static Service service {.serviceSize = sizeof(Service), .serviceVersion = Service::AbiVersion};
	return &service;
}
int Installs() {
	static D2RL::InputService input {.serviceSize = sizeof(D2RL::InputService), .serviceVersion = D2RL::InputService::AbiVersion};
	input.registerInputListener = [](const PluginContext*, const in::InputListenerRegistration* registration, in::ListenerHandle*) noexcept {
		g_registered.push_back(*registration);
		return in::Result::Success;
	};
	static D2RL::PluginApi api {.apiSize = sizeof(D2RL::PluginApi)};
	api.queryService = [](const PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept {
		switch (id) {
		case D2RL::ServiceId::Input: *service = &input; break;
		case D2RL::ServiceId::Inventory: *service = Full<D2RL::InventoryService>(); break;
		case D2RL::ServiceId::Item: *service = Full<D2RL::ItemService>(); break;
		case D2RL::ServiceId::Thread: *service = Full<D2RL::ThreadService>(); break;
		case D2RL::UnitService::Id: *service = Full<D2RL::UnitService>(); break;
		case D2RL::ServiceId::Widget: *service = Full<D2RL::WidgetService>(); break;
		case D2RL::ServiceId::DataTable: *service = Full<D2RL::DataTableService>(); break;
		default: return D2RL::ServiceQueryResult::Unavailable;
		}
		return D2RL::ServiceQueryResult::Success;
	};
	static PluginContext context {.contextSize = sizeof(PluginContext), .api = &api};
	if (!Install(&context)) return 60;
	// BRODIABLO/Diablo#1951: the stash page grid's pointer listener (INT_MIN + 1) owns a press on what it draws over the stash,
	// so the mouse listener runs after it: a higher priority runs first and a consumed press goes no further. The pad stays at 50.
	constexpr int32_t GridPriority = INT32_MIN + 1;
	uint32_t devices = 0;
	for (const auto& listener : g_registered) {
		if (listener.stage != in::InputStage::First) return 61;
		if ((listener.devices & 2u) != 0 && (listener.priority >= GridPriority || listener.events != 0x02u)) return 62;
		if ((listener.devices & 4u) != 0 && (listener.priority != 50 || listener.events != 0x10u)) return 63;
		devices |= listener.devices;
	}
	return g_registered.size() == 2 && devices == (2u | 4u) ? 0 : 64;
}
}  // namespace

int main() {
	static D2RL::InventoryService inventory {};
	static D2RL::ItemService itemService {};
	inventory.requestItemMove = [](const PluginContext*, const inv::ItemMoveRequest* request, uint64_t* id) noexcept {
		g_asked.push_back(*request);
		*id = g_asked.size();
		return g_accept;
	};
	inventory.forEachInventoryItem = [](const PluginContext* context, D2RL::PlayerHandle, const inv::ItemFilter* filter, inv::ItemCallback visit, void* user) noexcept {
		if (filter != nullptr && filter->containerMask == pd2::cube_owner::Places) {
			const items::ItemInfo box {.code = items::MakeItemCode('b', 'o', 'x', ' '), .container = Container::Inventory};
			if (g_cube) visit(context, &box, user);
			return inv::Result::Success;
		}
		for (const auto& item : g_bag) visit(context, &item, user);
		return inv::Result::Success;
	};
	itemService.getItemInfo = [](const PluginContext*, D2RL::ItemHandle handle, items::ItemInfo* out) noexcept {
		if (handle == 17) *out = g_now;
		for (const auto& item : g_bag) if (item.handle == handle) *out = item;
		return items::Result::Success;
	};
	itemService.editItem = [](const PluginContext*, D2RL::PlayerHandle, D2RL::ItemHandle handle, const items::ItemEdit* edit) noexcept {
		if (g_failDebit && handle == 3) return items::Result::Conflict;
		for (auto& item : g_bag) if (item.handle == handle) item.quantity = static_cast<int32_t>(edit->quantity);
		return items::Result::Success;
	};
	itemService.destroyItem = [](const PluginContext*, D2RL::PlayerHandle, D2RL::ItemHandle handle, items::SocketedItemPolicy) noexcept {
		std::erase_if(g_bag, [handle](const auto& item) { return item.handle == handle; });
		return items::Result::Success;
	};
	g_inventory = &inventory;
	g_items = &itemService;
	int failed = Moves();
	if (failed == 0) failed = Drops();
	if (failed == 0) failed = Fills();
	static D2RL::UnitService unitService {};
	unitService.handleFromPlayer = [](const PluginContext*, D2RL::PlayerHandle, D2RL::UnitHandle*) noexcept { return D2RL::Units::Result::Success; };
	inventory.getLocalPlayer = [](const PluginContext*, D2RL::PlayerHandle*) noexcept { return inv::Result::Success; };
	g_units = &unitService;
	if (failed == 0) failed = Singles(itemService);
	if (failed == 0) failed = Deposits(inventory, itemService);
	if (failed == 0) failed = MapSlots(inventory);
	if (failed == 0) failed = GridStashBind();
	if (failed == 0) failed = LeftCube();
	if (failed == 0) failed = TabUpgrades(inventory);
	if (failed == 0) failed = TabStacks(unitService, inventory);
	if (failed == 0) failed = Installs();  // last: it replaces every service
	if (failed != 0) std::printf("item_moves_check: case %d failed\n", failed);
	return failed;
}
