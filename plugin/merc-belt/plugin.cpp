// Merc Belt: a potion belt for the mercenary. The potions sit on a saved 4x4 page of the character's own; the
// mercenary's worn belt opens its rows, and the mercenary drinks from it when hurt. PluginSDK 0.6.0 services, one hook
// (OnClientPlace) and one call of a game function (PetRecord) for two gaps in them.
// The page's identity is <plugin id>/<PageId>: changing either drops the stored potions from every save.
#include "policy.hpp"

#include "log.h"
#include "sig_hook.h"

#include <D2RLPlugin/api.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

namespace {

namespace inv = D2RL::Inventory;
namespace items = D2RL::Items;
namespace units = D2RL::Units;
namespace stats = D2RL::Stats;
namespace panels = D2RL::Panels;
namespace widgets = D2RL::Widgets;
namespace tables = D2RL::DataTables;
namespace comm = D2RL::PluginCommunication;
namespace input = D2RL::Input;
namespace net = D2RL::Network;
namespace sounds = D2RL::Sounds;
using namespace merc_belt;

constexpr const char* PluginId = "ruffneckk-merc-belt";
constexpr const char* PageId = "belt";
constexpr const char* PanelId = "Belt";
constexpr const char* PanelName = "ruffneckk-merc-belt/Belt";
constexpr const char* GridName = "ruffneckk-merc-belt/Grid";
constexpr const char* ButtonId = "BeltButton";
constexpr const char* StatsPanelName = "AdvancedStatsPanel";
constexpr uint32_t HostFrames = 5;        // a fifth of a second
constexpr uint32_t ClientMs = 50;
constexpr auto ThanksEvery = std::chrono::seconds(3);  // one voice line at most in this time
constexpr uint32_t BeltLocation = 8;      // bodylocs.txt belt
constexpr uint32_t LifeStat = 6, RegenStat = 74, HealingState = 100;  // itemstatcost.txt, states.txt

// settings-host's row ABI (settings-host/plugin.cpp `abi`): the calls this file makes
namespace settings_abi {
using RowHandle = uint64_t;
struct ToggleSpec {
	uint32_t structSize;
	uint32_t section;
	const char* pluginId;
	const char* key;
	const char* label;
	const char* tooltip;
	bool value;
	bool defaultValue;
	void(__cdecl* onApplied)(bool value, void* userData) noexcept;
	void* userData;
	bool(__cdecl* onRefresh)(void* userData) noexcept;
};
struct SliderSpec {
	uint32_t structSize;
	uint32_t section;
	const char* pluginId;
	const char* key;
	const char* label;
	const char* tooltip;
	int32_t value;
	int32_t defaultValue;
	void(__cdecl* onApplied)(int32_t value, void* userData) noexcept;
	void* userData;
	int32_t(__cdecl* onRefresh)(void* userData) noexcept;
};
struct ServiceV1 {
	uint32_t serviceSize;
	uint32_t serviceVersion;
	uint32_t(__cdecl* addToggle)(const ToggleSpec*, RowHandle*) noexcept;
	void* removeRow;
	uint32_t(__cdecl* addSlider)(const SliderSpec*, RowHandle*) noexcept;
};
static_assert(sizeof(ToggleSpec) == 72 && sizeof(SliderSpec) == 72);
}  // namespace settings_abi

const D2RL::PluginContext* g_context = nullptr;
const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::StatService* g_stats = nullptr;
const D2RL::CombatService* g_combat = nullptr;
const D2RL::DataTableService* g_tables = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
const D2RL::PanelService* g_panels = nullptr;
const D2RL::WidgetService* g_widgets = nullptr;
const D2RL::PluginCommunicationService* g_comms = nullptr;
const D2RL::SoundService* g_sounds = nullptr;  // null: the mercenary drinks without a word
const D2RL::NetworkService* g_network = nullptr;  // null: no belt for the guests of a TCP/IP game
net::ChannelHandle g_channel = net::InvalidChannelHandle;

inv::PageRegistrationHandle g_page = inv::InvalidHandle;
panels::RegistrationHandle g_panel = panels::InvalidHandle;

std::atomic<bool> g_on {true};
std::atomic<int> g_healing {50}, g_rejuvenation {25};
std::wstring g_file;
bool g_rowsAdded = false;

std::atomic<bool> g_settingsSent {false};  // on a guest: the host has the current settings

// this player's belt, for the panel and the console: written by the host callback, or on a guest by the host's messages
std::atomic<int> g_rows {1}, g_life {-1};
std::atomic<uint32_t> g_filled {0};  // a bit per filled cell
std::atomic<uint32_t> g_thanks {0};  // the monster class of this player's mercenary once it drank, 0 once the line played
std::atomic<uint32_t> g_drunk {0}, g_moved {0}, g_failed {0};
#ifdef MERC_BELT_TEST
std::atomic<int> g_hurt {0};  // test builds: set the mercenary's life to this percent once
#endif

auto Current() noexcept -> Settings { return {g_on.load(), g_healing.load(), g_rejuvenation.load()}; }

// One log line per new failure: the host callback runs five times a second.
void Fail(const char* what, uint32_t result) noexcept {
	static const char* s_what = nullptr;
	static uint32_t s_result = 0;
	++g_failed;
	if (what != s_what || result != s_result) {
		s_what = what;
		s_result = result;
		plog::Warn("%s refused (result %u)", what, result);
	}
}

// --- settings ---------------------------------------------------------------------------------------------------------
void Save() noexcept {
	try {
		const std::string text = Text(Current());
		FILE* file = _wfopen(g_file.c_str(), L"wb");
		const bool saved = file != nullptr && std::fwrite(text.data(), 1, text.size(), file) == text.size();
		if (file != nullptr) {
			std::fclose(file);
		}
		if (!saved) {
			Fail("saving the settings", 0);
		}
	} catch (...) {
	}
}

void Load() {
	FILE* file = _wfopen(g_file.c_str(), L"rb");
	if (file == nullptr) {
		return;
	}
	char text[1024];
	const size_t n = std::fread(text, 1, sizeof(text), file);
	std::fclose(file);
	const Settings s = Parse(std::string_view(text, n));
	g_on = s.on;
	g_healing = s.healing;
	g_rejuvenation = s.rejuvenation;
}

void __cdecl OnToggle(bool value, void*) noexcept {
	g_on = value;
	g_settingsSent = false;
	Save();
}
auto __cdecl ToggleNow(void*) noexcept -> bool { return g_on.load(); }
void __cdecl OnSlider(int32_t value, void* user) noexcept {
	*static_cast<std::atomic<int>*>(user) = Percent(value);
	g_settingsSent = false;
	Save();
}
auto __cdecl SliderNow(void* user) noexcept -> int32_t { return static_cast<std::atomic<int>*>(user)->load(); }

void AddRows() noexcept {
	if (g_rowsAdded || g_comms == nullptr) {
		return;
	}
	const comm::AcquireServiceRequest request {.structSize = comm::AcquireServiceRequestSize,
	                                           .providerPluginId = "aa-settings-host",
	                                           .name = "settings",
	                                           .minimumVersion = 1,
	                                           .minimumTableSize = sizeof(settings_abi::ServiceV1)};
	comm::AcquiredService acquired {};
	acquired.structSize = comm::AcquiredServiceSize;
	if (g_comms->acquireService(g_context, &request, &acquired) != comm::Result::Success || acquired.table == nullptr) {
		return;  // tried again on the host's "ready"
	}
	const auto* service = static_cast<const settings_abi::ServiceV1*>(acquired.table);
	const settings_abi::ToggleSpec toggle {.structSize = sizeof(settings_abi::ToggleSpec), .pluginId = PluginId, .key = "drink",
	                                       .label = "Mercenary drinks potions", .value = g_on.load(), .defaultValue = true,
	                                       .onApplied = OnToggle, .onRefresh = ToggleNow};
	const settings_abi::SliderSpec healing {.structSize = sizeof(settings_abi::SliderSpec), .pluginId = PluginId, .key = "healing",
	                                        .label = "Healing potion below life %", .value = g_healing.load(), .defaultValue = 50,
	                                        .onApplied = OnSlider, .userData = &g_healing, .onRefresh = SliderNow};
	const settings_abi::SliderSpec rejuvenation {.structSize = sizeof(settings_abi::SliderSpec), .pluginId = PluginId,
	                                             .key = "rejuvenation", .label = "Rejuvenation potion below life %",
	                                             .value = g_rejuvenation.load(), .defaultValue = 25, .onApplied = OnSlider,
	                                             .userData = &g_rejuvenation, .onRefresh = SliderNow};
	settings_abi::RowHandle row = 0;
	const uint32_t a = service->addToggle(&toggle, &row), b = service->addSlider(&healing, &row),
	               c = service->addSlider(&rejuvenation, &row);
	g_rowsAdded = true;
	plog::Info("Options rows: toggle %u, healing %u, rejuvenation %u (0 = added)", a, b, c);
}
void __cdecl OnHostReady(const D2RL::PluginContext*, const comm::EventView*, void*) noexcept { AddRows(); }

// --- the host's side --------------------------------------------------------------------------------------------------
// The client's grid placement (x, y, page, inventory, item). The game's item message has 3 bits for the page, so an item
// of any custom page comes here with the first one's number, FirstPage: on the Sacrifice Altar's 1x1 grid a belt item then
// stops the game (BRODIABLO/Diablo#1797). D2RLoader has already written the true page in the item's own data.
constexpr uint8_t FirstPage = 6;
constexpr size_t UnitData = 0x10, ItemDataPage = 0x55;  // the client game's page setter writes the same byte
constexpr char ClientPlacePattern[] = "40 55 53 56 57 41 56 41 57 48 8d ac 24 b8 fd ff ff 48 81 ec 48 03 00 00";
constexpr uint8_t ClientPlaceEntry[] = {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57,
                                        0x48, 0x8d, 0xac, 0x24, 0xb8, 0xfd, 0xff, 0xff};
using ClientPlaceFn = void (*)(uint16_t x, uint16_t y, uint8_t page, void* inventory, void* item) noexcept;
ClientPlaceFn g_clientPlace = nullptr;

void OnClientPlace(uint16_t x, uint16_t y, uint8_t page, void* inventory, void* item) noexcept {
	if (page == FirstPage && item != nullptr) {
		const auto* data = *reinterpret_cast<const uint8_t* const*>(static_cast<const uint8_t*>(item) + UnitData);
		const uint8_t own = data != nullptr ? data[ItemDataPage] : page;
		if (own > FirstPage && own != 0xFF) {
			page = own;
		}
	}
	g_clientPlace(x, y, page, inventory, item);
}

auto __cdecl OnItemPolicy(const D2RL::PluginContext*, const inv::ItemPolicyRequest* request, void*) noexcept -> inv::ItemPolicyDecision {
	// a rejuvenation potion's type is a child of the healing potion's; without the hook a placement could stop the game
	return g_clientPlace != nullptr && inv::ItemPolicyRequestMatchesType(request, inv::MakeItemTypeFourCC("hpot")) ? inv::ItemPolicyDecision::Allow
	                                                                                   : inv::ItemPolicyDecision::Reject;
}

// The SDK names no owner for a mercenary (D2RLoader/D2RLoader#272). The game's own lookup (player, unit ID) does: the record
// of that pet in the player's pet lists, or null when the player has no such pet. It only reads. Found by its call in the
// mercenary's attack, as in core-rules/merc_ai.cpp.
constexpr char PetRecordPattern[] = "41 b8 1b 0d 00 00 89 84 24 c8 00 00 00 48 8d 15 ?? ?? ?? ?? 48 8b cf e8 ?? ?? ?? ?? 8b d0 49 8b cf e8 ?? ?? ?? ?? "
                                    "48 85 c0 0f 84";
constexpr int PetRecordCall = 33;
using PetRecordFn = const void* (*)(D2RL::Native::Unit* player, uint32_t unitId) noexcept;
PetRecordFn g_petRecord = nullptr;

void FindPetRecord() noexcept {
	uint64_t site = 0;
	if (const int n = sigscan::ScanUnique(g_context->exeBase, PetRecordPattern, PetRecordCall, &site); n != 1) {
		plog::Warn("PetRecord not found (%d matches): no belt while another player is in the game", n);
		return;
	}
	int32_t relative = 0;
	std::memcpy(&relative, reinterpret_cast<const void*>(g_context->exeBase + site + 1), sizeof(relative));
	const uint64_t rva = site + 5 + static_cast<int64_t>(relative);
	g_petRecord = reinterpret_cast<PetRecordFn>(g_context->exeBase + rva);
	plog::Info("found PetRecord at 0x%llx", static_cast<unsigned long long>(rva));
}

struct OwnerCheck {
	uint32_t mercenary;
	bool owned = false;
};

auto Owns(D2RL::PlayerHandle player, uint32_t mercenary) noexcept -> bool {
	OwnerCheck check {mercenary};
	const auto look = [](const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* unit, void* user) noexcept {
		auto& c = *static_cast<OwnerCheck*>(user);
		c.owned = g_petRecord(unit, c.mercenary) != nullptr;
	};
	return g_petRecord != nullptr && g_units->withNativePlayer(g_context, player, look, &check) == units::Result::Success && check.owned;
}

struct Search {
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle, mercenary = D2RL::InvalidUnitHandle;
	D2RL::PlayerHandle owner = D2RL::InvalidPlayerHandle;
	int players = 0;
	uint32_t monster = 0;  // the mercenary's class
};

auto __cdecl PickPlayer(const D2RL::PluginContext*, const units::PlayerInfo* info, void* user) noexcept -> units::Visit {
	auto& search = *static_cast<Search*>(user);
	++search.players;
	if ((info->flags & units::PlayerLocal) != 0 && (info->flags & units::PlayerHasUnit) != 0) {
		search.player = info->unit;
	}
	return units::Visit::Continue;
}

auto __cdecl PickMercenary(const D2RL::PluginContext* context, const units::UnitInfo* info, void* user) noexcept -> units::Visit {
	auto& search = *static_cast<Search*>(user);
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	units::MonsterInfo monster {};
	monster.structSize = units::MonsterInfoSize;
	if ((info->flags & units::UnitDeadOrDying) != 0 ||
	    g_units->handleFromIdentity(context, &info->identity, &unit) != units::Result::Success ||
	    g_units->getMonsterInfo(context, unit, &monster) != units::Result::Success ||
	    (monster.hirelingAct == 0 && !IsHireling(info->identity.classId))) {  // 0 also for the hirelings of Hireling.txt Act 0
		return units::Visit::Continue;
	}
	if (g_petRecord != nullptr ? !Owns(search.owner, info->identity.id) : search.players != 1) {
		return units::Visit::Continue;
	}
	search.mercenary = unit;
	search.monster = info->identity.classId;
	return units::Visit::Stop;
}

auto Column(const tables::RowView& row, const char* name, int64_t& out) noexcept -> bool {
	tables::ColumnInfo info {};
	info.structSize = tables::ColumnInfoSize;
	if (const auto r = g_tables->getColumnInfo(g_context, row.tableId, name, &info); r != tables::Result::Success) {
		Fail(name, static_cast<uint32_t>(r));
		return false;
	}
	tables::ColumnValue value {};
	value.structSize = tables::ColumnValueSize;
	value.type = info.type;
	if (const auto r = g_tables->readColumn(g_context, &row, &info, &value); r != tables::Result::Success) {
		Fail(name, static_cast<uint32_t>(r));
		return false;
	}
	out = value.integer;
	return true;
}

// The rows of the mercenary's worn belt: numboxes of its belts.txt row.
auto BeltRows(D2RL::UnitHandle mercenary) noexcept -> int {
	items::ItemPlace place {};
	place.structSize = items::ItemPlaceSize;
	place.owner = mercenary;
	place.container = items::ItemContainer::Equipment;
	place.placement = items::Placement::Exact;
	place.x = BeltLocation;
	D2RL::UnitHandle belt = D2RL::InvalidUnitHandle;
	items::ItemInfo info {};
	info.structSize = sizeof(info);
	if (g_inventory->getItemAtPlace(g_context, &place, &belt) != inv::Result::Success || belt == D2RL::InvalidUnitHandle ||
	    g_items->getItemInfoForUnit(g_context, belt, &info) != items::Result::Success) {
		return 1;
	}
	tables::Bank bank {};
	tables::RowView layout {};
	layout.structSize = tables::RowViewSize;
	const int row = BeltRow(info.code);
	int64_t boxes = 0;
	if (row < 0 || g_tables->getUnitBank(g_context, mercenary, &bank) != tables::Result::Success ||
	    g_tables->getRow(g_context, bank, tables::TableId::Belts, static_cast<uint32_t>(row), &layout) != tables::Result::Success ||
	    !Column(layout, "numboxes", boxes)) {
		return 1;
	}
	return RowsOf(static_cast<int>(boxes));
}

auto CellPlace(D2RL::UnitHandle player, int cell) noexcept -> items::ItemPlace {
	items::ItemPlace place {};
	place.structSize = items::ItemPlaceSize;
	place.owner = player;
	place.container = items::ItemContainer::CustomPage;
	place.placement = items::Placement::Exact;
	place.customPageHandle = g_page;
	place.x = static_cast<uint32_t>(cell % Columns);
	place.y = static_cast<uint32_t>(cell / Columns);
	return place;
}

struct Belt {
	Grid grid {};
	D2RL::UnitHandle unit[Cells] {};
	uint32_t code[Cells] {};
};

// Returns a bit per filled cell.
auto Read(D2RL::UnitHandle player, Belt& belt) noexcept -> uint32_t {
	uint32_t filled = 0;
	for (int i = 0; i < Cells; ++i) {
		const items::ItemPlace place = CellPlace(player, i);
		items::ItemInfo info {};
		info.structSize = sizeof(info);
		D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
		if (g_inventory->getItemAtPlace(g_context, &place, &unit) != inv::Result::Success || unit == D2RL::InvalidUnitHandle ||
		    g_items->getItemInfoForUnit(g_context, unit, &info) != items::Result::Success) {
			continue;
		}
		const Potion* p = Find(info.code);
		belt.grid[static_cast<size_t>(i)] = p != nullptr ? p->kind : Kind::Other;
		belt.unit[i] = unit;
		belt.code[i] = info.code;
		filled |= 1u << i;
	}
	return filled;
}

auto PlaceItem(D2RL::ItemHandle item, const items::ItemPlace& place) noexcept -> items::ExistingItemOperation {
	items::ExistingItemOperation op {};
	op.structSize = items::ExistingItemOperationSize;
	op.kind = items::ExistingItemOperationKind::Place;  // Move takes nothing out of the player's own belt
	op.item = item;
	op.place = place;
	return op;
}

constexpr uint32_t PlayerBeltSlots = 16;
auto PlayerBeltPlace(D2RL::UnitHandle player, uint32_t slot) noexcept -> items::ItemPlace {
	return {.structSize = items::ItemPlaceSize, .owner = player, .container = items::ItemContainer::Belt,
	        .placement = items::Placement::Exact, .x = slot};
}

// to: a cell of the mercenary's belt, or Out for the inventory. A potion out of the player's own belt lets the ones above it
// in its column down a slot, as the game's own clicks do: D2RLoader does not, and the hotkey slot would stay empty.
void MoveItem(D2RL::PlayerHandle player, D2RL::UnitHandle owner, D2RL::UnitHandle unit, int to) noexcept {
	const items::ItemPlace inventory {.structSize = items::ItemPlaceSize, .owner = owner, .container = items::ItemContainer::Inventory,
	                                  .placement = items::Placement::Automatic};
	items::ExistingItemOperation ops[PlayerBeltSlots / Columns];
	uint32_t count = 0;
	D2RL::ItemHandle item = D2RL::InvalidItemHandle;
	if (g_units->toItemHandle(g_context, unit, &item) != units::Result::Success) {
		return;
	}
	// a closed row's potion comes here every frame: no transaction without room for it
	items::ItemPlace room {.structSize = items::ItemPlaceSize};
	if (to == Out && g_inventory->findPlacement(g_context, unit, &inventory, &room) != inv::Result::Success) {
		return;
	}
	ops[count++] = PlaceItem(item, to == Out ? inventory : CellPlace(owner, to));
	const auto inSlot = [&](uint32_t slot) {
		const items::ItemPlace place = PlayerBeltPlace(owner, slot);
		D2RL::UnitHandle found = D2RL::InvalidUnitHandle;
		return g_inventory->getItemAtPlace(g_context, &place, &found) == inv::Result::Success ? found : D2RL::InvalidUnitHandle;
	};
	uint32_t slot = 0;
	while (slot < PlayerBeltSlots && inSlot(slot) != unit) {
		++slot;
	}
	for (slot += Columns; slot < PlayerBeltSlots; slot += Columns) {
		const D2RL::UnitHandle above = inSlot(slot);
		if (above == D2RL::InvalidUnitHandle || g_units->toItemHandle(g_context, above, &item) != units::Result::Success) {
			break;
		}
		ops[count++] = PlaceItem(item, PlayerBeltPlace(owner, slot - Columns));
	}
	const items::ExistingItemTransaction batch {.structSize = items::ExistingItemTransactionSize, .player = player,
	                                            .operationCount = count, .operations = ops};
	items::ExistingItemTransactionResult result {};
	result.structSize = items::ExistingItemTransactionResultSize;
	const auto r = g_items->executeExistingItemTransaction(g_context, &batch, &result);
	if (r == items::Result::Success) {
		++g_moved;
	} else if (to != Out) {  // a full inventory keeps the potion in the belt: no failure
		Fail("moving a potion", static_cast<uint32_t>(r));
	}
}

// --- Ctrl + Shift + left click ------------------------------------------------------------------------------------------
constexpr uint32_t ClickSources = items::ContainerBit(items::ItemContainer::Inventory) | items::ContainerBit(items::ItemContainer::Belt) |
                                  items::ContainerBit(items::ItemContainer::PersonalStash) | items::ContainerBit(items::ItemContainer::SharedStash);
constexpr uint64_t BackOut = 1ULL << 32;  // in a click's user data, above the item ID: out of the belt

// Potions stay put while the player holds an item: a move then can take it off the client's cursor but not the server's. The
// belt just taken off the mercenary also gets its room before the potions do.
auto CursorEmpty(D2RL::PlayerHandle player) noexcept -> bool {
	D2RL::UnitHandle held = D2RL::InvalidUnitHandle;
	return g_inventory->getCursorItem(g_context, player, &held) == inv::Result::NotFound;
}

// Game thread, for the host's own player and for a guest. A second click before the potion's move shows finds it moved
// already, and does nothing. A guest can only move its own items: the transaction refuses another player's.
void ClickPotion(D2RL::PlayerHandle player, uint64_t click, int rows) noexcept {
	if (!CursorEmpty(player)) {  // the client's was empty at the click, but a guest's click takes time to arrive
		return;
	}
	// by ID: the UI thread's item handle is stale here
	const auto identity = units::Identity(D2RL::Lifecycle::UnitType::Item, static_cast<uint32_t>(click));
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle, clicked = D2RL::InvalidUnitHandle;
	items::ItemInfo info {};
	info.structSize = sizeof(info);
	if (g_units->handleFromPlayer(g_context, player, &unit) != units::Result::Success ||
	    g_units->handleFromIdentity(g_context, &identity, &clicked) != units::Result::Success ||
	    g_items->getItemInfoForUnit(g_context, clicked, &info) != items::Result::Success) {
		Fail("finding the clicked potion", 0);
		return;
	}
	Belt belt;
	(void)Read(unit, belt);
	if ((click & BackOut) != 0) {
		if (std::find(std::begin(belt.unit), std::end(belt.unit), clicked) != std::end(belt.unit)) {
			MoveItem(player, unit, clicked, Out);
		}
	} else if (Find(info.code) != nullptr && (items::ContainerBit(info.container) & ClickSources) != 0) {
		if (const int cell = FreeCell(belt.grid, rows); cell >= 0) {
			MoveItem(player, unit, clicked, cell);
		}
	}
}

void __cdecl OnClickedPotion(const D2RL::PluginContext* context, void* user) noexcept {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (g_inventory->getLocalPlayer(context, &player) == inv::Result::Success) {
		ClickPotion(player, reinterpret_cast<uintptr_t>(user), g_rows.load());
	}
}

// UI thread. An input listener, because the SDK's item click event does not come for the player's belt. Every click that is
// not ours stays the game's, or the next listener's.
auto __cdecl OnInput(const D2RL::PluginContext* context, input::InputEvent* event, void*) noexcept -> input::InputEventResult {
	constexpr uint32_t Shift = 0x03, Ctrl = 0x0c, Alt = 0x30;  // ModifierState: left and right
	if (event->kind != input::InputEventKind::Down || event->code != static_cast<uint32_t>(input::MouseButton::Left) ||
	    (event->modifiers & Shift) == 0 || (event->modifiers & Ctrl) == 0 || (event->modifiers & Alt) != 0) {
		return input::InputEventResult::Native;
	}
	widgets::UiFocus focus {};
	focus.structSize = widgets::UiFocusSize;
	units::SessionInfo session {};
	session.structSize = units::SessionInfoSize;
	items::ItemInfo info {};
	info.structSize = sizeof(info);
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::ItemHandle held = D2RL::InvalidItemHandle;
	const widgets::FocusEntry& slot = focus.hovered;
	if (g_widgets->getUiFocus(context, &focus) != widgets::Result::Success || (slot.flags & widgets::FocusItemSlot) == 0 ||
	    slot.item == D2RL::InvalidUnitHandle || g_items->getItemInfoForUnit(context, slot.item, &info) != items::Result::Success ||
	    Find(info.code) == nullptr || g_units->getSessionInfo(context, &session) != units::Result::Success ||
	    g_inventory->getLocalPlayer(context, &player) != inv::Result::Success ||
	    g_inventory->getCursorItem(context, player, &held) != inv::Result::NotFound) {
		return input::InputEventResult::Native;
	}
	const items::ItemContainer from = slot.place.container;
	const bool back = from == items::ItemContainer::CustomPage && slot.place.customPageHandle == g_page;
	const bool send = (items::ContainerBit(from) & ClickSources) != 0 && g_clientPlace != nullptr;
	const uint64_t click = info.runtimeId | (back ? BackOut : 0);
	if (!back && !send) {
		return input::InputEventResult::Native;
	}
	if (send && g_life.load() < 0) {  // no living mercenary: do nothing, where the game would drop the potion
		return input::InputEventResult::Consume;
	}
	bool taken = false;
	if (session.role != units::SessionRole::MultiplayerClient) {
		taken = g_threads->runOnGameThread(context, OnClickedPotion, reinterpret_cast<void*>(click)) == D2RL::Threads::Result::Success;
	} else if (g_network != nullptr) {
		const auto r = g_network->sendToHost(context, g_channel, GuestClick, &click, sizeof(click));
		// a full line loses the click: the game's own action for it would be a surprise
		taken = r == net::Result::Success || r == net::Result::RateLimited || r == net::Result::Busy;
	}
	return taken ? input::InputEventResult::Consume : input::InputEventResult::Native;
}

// True once the potion is used up and its healing is on the mercenary.
auto DrinkPotion(D2RL::PlayerHandle player, D2RL::UnitHandle mercenary, const Belt& belt, int cell, const stats::StatVitals& vitals) noexcept -> bool {
	const Potion* p = Find(belt.code[cell]);
	D2RL::ItemHandle item = D2RL::InvalidItemHandle;
	if (p == nullptr || g_units->toItemHandle(g_context, belt.unit[cell], &item) != units::Result::Success) {
		return false;
	}
	// used up first: a refusal then costs a potion once instead of healing without end
	if (const auto r = g_items->destroyItem(g_context, player, item, items::SocketedItemPolicy::RejectIfNotEmpty);
	    r != items::Result::Success) {
		Fail("using up a potion", static_cast<uint32_t>(r));
		return false;
	}
	uint32_t failed = 0;
	if (p->kind == Kind::Rejuvenation) {
		failed = static_cast<uint32_t>(
			g_stats->addStat(g_context, mercenary, LifeStat, 0, RejuvenationLife(*p, vitals.life, vitals.maxLife), nullptr));
	} else {
		D2RL::Combat::TimedStateRequest state {};
		state.structSize = D2RL::Combat::TimedStateRequestSize;
		state.unit = mercenary;
		state.stateId = HealingState;
		state.level = 1;
		state.duration = p->frames;
		state.statCount = 1;
		state.stats[0].statId = RegenStat;
		state.stats[0].value = RegenPerFrame(*p);
		D2RL::Combat::TimedStateResult result {};
		result.structSize = D2RL::Combat::TimedStateResultSize;
		failed = static_cast<uint32_t>(g_combat->applyTimedState(g_context, &state, &result));
	}
	if (failed != 0) {
		Fail("the potion's healing", failed);
		return false;
	}
	++g_drunk;
	return true;
}

// One player's belt. `rows` and `life` are kept from the last call.
struct Seat {
	D2RL::PlayerHandle owner = D2RL::InvalidPlayerHandle;
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	Settings settings;
	int rows = 1, life = -1, hurt = 0;  // hurt: test builds, set the mercenary's life to this percent
	uint32_t filled = 0;
	uint32_t drank = 0;  // the mercenary's monster class when it drank on this pass
};

void RunBelt(const D2RL::PluginContext* context, Seat& seat, int players) noexcept {
	Search search {.player = seat.player, .owner = seat.owner, .players = players};
	const units::UnitQuery query {.structSize = units::UnitQuerySize, .kindMask = units::KindMonster,
	                              .classId = D2RL::Lifecycle::InvalidUnitId};
	if (const auto r = g_units->forEachUnit(context, &query, PickMercenary, &search, nullptr); r != units::Result::Success) {
		Fail("finding the mercenary", static_cast<uint32_t>(r));
	}
	const D2RL::UnitHandle mercenary = search.mercenary;
	Belt belt;
	seat.filled = Read(seat.player, belt);
	if (mercenary == D2RL::InvalidUnitHandle) {  // dead or none: the belt keeps its rows and potions
		seat.life = -1;
		return;
	}
	seat.rows = BeltRows(mercenary);
	stats::StatVitals vitals {};
	vitals.structSize = stats::StatVitalsSize;
	if (const auto r = g_stats->readVitals(context, mercenary, &vitals); r != stats::Result::Success) {
		Fail("reading the mercenary's life", static_cast<uint32_t>(r));
		return;
	}
#ifdef MERC_BELT_TEST
	if (seat.hurt > 0) {
		(void)g_stats->setStat(context, mercenary, LifeStat, 0, static_cast<int32_t>(static_cast<int64_t>(vitals.maxLife) * seat.hurt / 100));
		return;
	}
#endif
	seat.life = vitals.maxLife > 0 ? static_cast<int>(static_cast<int64_t>(vitals.life) * 100 / vitals.maxLife) : -1;
	bool healing = false;
	(void)g_stats->hasState(context, mercenary, HealingState, &healing);
	if (const int cell = Drink(seat.settings, belt.grid, vitals.life, vitals.maxLife, healing); cell >= 0) {
		seat.drank = DrinkPotion(seat.owner, mercenary, belt, cell, vitals) ? search.monster : 0;
	} else if (const Move move = NextMove(belt.grid, seat.rows); move.from >= 0 && CursorEmpty(seat.owner)) {
		MoveItem(seat.owner, seat.player, belt.unit[move.from], move.to);
	}
}

// --- a TCP/IP game ------------------------------------------------------------------------------------------------------
static_assert(net::InvalidPeerHandle == 0);  // a free record
GuestTable g_guests;
std::mutex g_guestLock;  // never held across an SDK call: a send can call back at once

void __cdecl OnGuestClick(const D2RL::PluginContext* context, void* user) noexcept {
	const auto peer = static_cast<net::PeerHandle>(reinterpret_cast<uintptr_t>(user));
	Guest guest;
	{
		const std::lock_guard lock(g_guestLock);
		Guest* known = g_guests.Find(peer);
		if (known == nullptr) {
			return;
		}
		guest = *known;
		known->clickCount = 0;
	}
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (guest.clickCount == 0 || g_network->getPeerPlayer(context, g_channel, peer, &player) != net::Result::Success) {
		return;
	}
	for (size_t i = 0; i < guest.clickCount; ++i) {
		ClickPotion(player, guest.clicks[i], guest.rows);
	}
}

// On the host, from a guest.
void __cdecl OnGuestMessage(const D2RL::PluginContext* context, net::ChannelHandle, net::PeerHandle peer, uint16_t id,
                            const void* data, uint32_t size, void*) noexcept {
	if (peer == net::InvalidPeerHandle || data == nullptr) {
		return;
	}
	bool clicked = false;
	{
		const std::lock_guard lock(g_guestLock);
		Guest* guest = g_guests.Find(peer);
		if (id == GuestSettings && size == sizeof(WireSettings)) {
			if (guest == nullptr) {
				guest = &g_guests.Add(peer);
			}
			WireSettings wire {};
			std::memcpy(&wire, data, sizeof(wire));
			guest->settings = FromWire(wire);
			guest->sent = {.life = NeverSent};  // the guest may have lost its state: send it again
		} else if (id == GuestClick && size == sizeof(uint64_t) && guest != nullptr && guest->clickCount < guest->clicks.size()) {
			std::memcpy(&guest->clicks[guest->clickCount++], data, sizeof(uint64_t));
			clicked = true;
		}
#ifdef MERC_BELT_TEST
		else if (id == GuestHurt && size == sizeof(int) && guest != nullptr) {
			std::memcpy(&guest->hurt, data, sizeof(int));
		}
#endif
	}
	if (clicked) {  // if refused, RunGuests runs the click
		(void)g_threads->runOnGameThread(context, OnGuestClick, reinterpret_cast<void*>(static_cast<uintptr_t>(peer)));
	}
}

// On a guest, from the host.
void __cdecl OnBeltState(const D2RL::PluginContext*, net::ChannelHandle, uint16_t id, const void* data, uint32_t size, void*) noexcept {
	if (id == Drank && data != nullptr && size == sizeof(uint32_t)) {
		uint32_t monster = 0;
		std::memcpy(&monster, data, sizeof(monster));
		g_thanks = monster;
		return;
	}
	if (id != BeltState || data == nullptr || size != sizeof(WireState)) {
		return;
	}
	WireState state {};
	std::memcpy(&state, data, sizeof(state));
	g_filled = state.filled;
	g_life = state.life;
	g_rows = std::clamp<int>(state.rows, 1, Rows);
}

void RunGuests(const D2RL::PluginContext* context, uint64_t game, int players) noexcept {
	static uint64_t s_game = 0;
	if (game != s_game) {  // no guest of the last game is in this one
		s_game = game;
		const std::lock_guard lock(g_guestLock);
		g_guests = {};
	}
	for (Guest& record : g_guests.guests) {
		Guest guest;
		{
			const std::lock_guard lock(g_guestLock);
			guest = record;
			record.hurt = 0;
		}
		if (guest.peer == net::InvalidPeerHandle) {
			continue;
		}
		Seat seat {.settings = guest.settings, .rows = guest.rows, .hurt = guest.hurt};
		const bool here = g_network->getPeerPlayer(context, g_channel, guest.peer, &seat.owner) == net::Result::Success &&
		                  g_units->handleFromPlayer(context, seat.owner, &seat.player) == units::Result::Success;
		{
			const std::lock_guard lock(g_guestLock);
			if (record.peer != guest.peer) {
				continue;
			}
			if (!here) {
				g_guests.Missed(record);
				continue;
			}
			if (!g_guests.Seen(record, seat.owner)) {
				continue;
			}
		}
		if (guest.clickCount > 0) {
			OnGuestClick(context, reinterpret_cast<void*>(static_cast<uintptr_t>(guest.peer)));
		}
		RunBelt(context, seat, players);
		if (seat.drank != 0) {  // if refused, only the voice line is lost
			(void)g_network->sendToClient(context, g_channel, guest.peer, Drank, &seat.drank, sizeof(seat.drank));
		}
		const WireState state {seat.filled, static_cast<int16_t>(seat.life), static_cast<uint16_t>(seat.rows)};
		const bool sent = (guest.sent.life == NeverSent || Changed(state, guest.sent)) &&
		                  g_network->sendToClient(context, g_channel, guest.peer, BeltState, &state, sizeof(state)) == net::Result::Success;
		const std::lock_guard lock(g_guestLock);
		if (record.peer == guest.peer) {
			record.rows = seat.rows;
			if (sent && record.sent == guest.sent) {  // else new settings came meanwhile and ask for the state again
				record.sent = state;
			}
		}
	}
}

// On a guest's PC: connects to the host, and sends the settings once and after each change.
void SyncGuest(const D2RL::PluginContext* context) noexcept {
	static uint64_t s_game = 0;
	static std::chrono::steady_clock::time_point s_retry {};
	units::SessionInfo session {};
	session.structSize = units::SessionInfoSize;
	if (g_units->getSessionInfo(context, &session) != units::Result::Success) {
		return;
	}
	if (session.generation != s_game) {  // another game: nothing of the last one's belt holds
		s_game = session.generation;
		g_settingsSent = false;
		g_rows = 1;
		g_life = -1;
		g_filled = 0;
		g_thanks = 0;
	}
	net::ChannelInfo info {};
	info.structSize = net::ChannelInfoSize;
	if (session.role != units::SessionRole::MultiplayerClient || g_network == nullptr ||
	    g_network->getChannelInfo(context, g_channel, &info) != net::Result::Success) {
		return;
	}
	if (info.connectionState == net::ConnectionState::Connected) {
		if (!g_settingsSent.exchange(true)) {
			const WireSettings wire = ToWire(Current());
			if (g_network->sendToHost(context, g_channel, GuestSettings, &wire, sizeof(wire)) != net::Result::Success) {
				g_settingsSent = false;
			}
		}
		return;
	}
	g_settingsSent = false;
	const auto now = std::chrono::steady_clock::now();
	const bool retry = info.connectionState == net::ConnectionState::Disconnected ||
	                   (info.connectionState == net::ConnectionState::Rejected && info.rejectionReason == net::RejectionReason::HostUnavailable);
	if (retry && now >= s_retry) {
		s_retry = now + std::chrono::seconds(1);
		(void)g_network->connectToHost(context, g_channel);
	}
}

void __cdecl OnHostFrame(const D2RL::PluginContext* context, const D2RL::Threads::HostFrameEvent* event, void*) noexcept {
	Search search;
	(void)g_units->forEachPlayer(context, PickPlayer, &search, nullptr);
	Seat seat {.player = search.player, .settings = Current(), .rows = g_rows.load()};
	if (seat.player != D2RL::InvalidUnitHandle &&
	    g_units->toPlayerHandle(context, seat.player, &seat.owner) == units::Result::Success) {
#ifdef MERC_BELT_TEST
		seat.hurt = g_hurt.exchange(0);
#endif
		RunBelt(context, seat, search.players);
		g_rows = seat.rows;
		g_life = seat.life;
		g_filled = seat.filled;
		if (seat.drank != 0) {
			g_thanks = seat.drank;
		}
	}
	if (g_network != nullptr) {
		RunGuests(context, event->generation, search.players);
	}
}

// Only this player's PC plays the line, on the UI thread.
void SayThanks(const D2RL::PluginContext* context) noexcept {
	static std::chrono::steady_clock::time_point s_next {};
	static int s_last = -1;
	const uint32_t monster = g_thanks.exchange(0);
	const auto now = std::chrono::steady_clock::now();
	if (monster == 0 || g_sounds == nullptr || now < s_next) {
		return;
	}
	const auto roll = static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count());
	const sounds::SoundRequest line {.structSize = sounds::SoundRequestSize, .kind = sounds::SoundKind::Name,
	                                 .name = ThanksLine(monster, roll, s_last), .source = D2RL::InvalidUnitHandle, .volume = 1.0f};
	const auto r = g_sounds->playSound(context, &line, nullptr);
	if (r == sounds::Result::Success) {
		s_next = now + ThanksEvery;
	} else if (r != sounds::Result::Unavailable) {  // Unavailable: the sound is off
		Fail("the mercenary's thanks", static_cast<uint32_t>(r));
	}
#ifdef MERC_BELT_TEST
	plog::Info("thanks: %s result %u", line.name, static_cast<uint32_t>(r));
#endif
}

#ifdef MERC_BELT_TEST
// Test builds log each voice line of the mercenaries, to compare the game's own with ours.
void __cdecl OnSound(const D2RL::PluginContext*, sounds::SoundEvent* event, void*) noexcept {
	if (event->soundId >= 4612 && event->soundId <= 4628) {
		plog::Info("sound row %u", event->soundId);
	}
}
#endif

// --- the panel --------------------------------------------------------------------------------------------------------
// Each closed row has a cover that takes its clicks. A cover opens while its row still holds a potion that found no room.
void __cdecl OnClient(const D2RL::PluginContext* context, const D2RL::Threads::ClientUpdateEvent* event, void*) noexcept {
	static bool statsAlone = false;  // Advanced Stats was open on the last update, and the belt was not
	if ((event->flags & D2RL::Threads::ClientUpdateLocalPlayerReady) == 0) {
		return;
	}
	SyncGuest(context);
	SayThanks(context);
	widgets::WidgetHandle panel {}, statsPanel {};
	const bool advanced = g_widgets->findPanel(context, StatsPanelName, &statsPanel) == widgets::Result::Success;
	if (advanced) {
		(void)g_widgets->releaseHandle(context, statsPanel);
	}
	// D2R keeps the belt's widget after it closes, so findPanel alone does not tell whether the belt is open
	panels::PanelInfo info {};
	info.structSize = panels::PanelInfoSize;
	if (g_panels->getPanelInfo(context, g_panel, &info) != panels::Result::Success ||
	    info.presentationState != panels::PresentationState::Open ||
	    g_widgets->findPanel(context, PanelName, &panel) != widgets::Result::Success) {
		statsAlone = advanced;
		return;
	}
	// both open in the same place beside the mercenary panel: the one just opened replaces the other
	if (advanced && !statsAlone) {
		(void)g_widgets->releaseHandle(context, panel);
		(void)g_panels->closePanel(context, g_panel);
		return;
	}
	if (advanced) {
		const widgets::UiAction close {.structSize = widgets::UiActionSize, .target = "PanelManager",
		                                .command = "ClosePanel", .text = StatsPanelName};
		(void)g_widgets->dispatchUiAction(context, &close);
	} else {
		statsAlone = false;  // only once it is gone: it may stay for an update after the message
	}
	panels::UiState ui {};
	ui.structSize = sizeof(ui);
	if (g_panels->getUiState(context, &ui) == panels::Result::Success &&
	    (ui.openStockPanels >> static_cast<uint32_t>(panels::StockPanel::HirelingInventory) & 1) == 0) {
		(void)g_widgets->releaseHandle(context, panel);
		(void)g_panels->closePanel(context, g_panel);
		return;
	}
	const int rows = g_rows.load();
	const uint32_t filled = g_filled.load();
	for (int y = 0; y < Rows - 1; ++y) {
		const bool cover = !RowOpen(y, rows) && (filled >> (y * Columns) & 0xF) == 0;
		char name[16];
		std::snprintf(name, sizeof(name), "catch%d", y);
		widgets::WidgetHandle widget {};
		if (g_widgets->findWidget(context, panel, name, &widget) == widgets::Result::Success) {
			(void)g_widgets->setWidgetVisible(context, widget, cover);
			(void)g_widgets->setWidgetEnabled(context, widget, cover);
			(void)g_widgets->releaseHandle(context, widget);
		}
	}
	(void)g_widgets->releaseHandle(context, panel);
}

auto Command(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
#ifdef MERC_BELT_TEST
	if (command->argsLength > 0) {
		const int hurt = Percent(std::atoi(std::string(command->args, command->argsLength).c_str()));
		if (g_network == nullptr || g_network->sendToHost(g_context, g_channel, GuestHurt, &hurt, sizeof(hurt)) != net::Result::Success) {
			g_hurt = hurt;  // not a guest
		}
	}
#endif
	char line[240];
	std::snprintf(line, sizeof(line),
	              "mercbelt: rows=%d filled=0x%04x life=%d%% drinks=%s healing=%d rejuvenation=%d drunk=%u moved=%u failed=%u",
	              g_rows.load(), g_filled.load(), g_life.load(), g_on.load() ? "on" : "off", g_healing.load(), g_rejuvenation.load(),
	              g_drunk.load(), g_moved.load(), g_failed.load());
	command->plugin->WriteConsoleMessage(line);
	plog::Info("%s", line);
	return D2RL::ConsoleCommandResult::Handled;
}

template <class Service>
auto Query(const Service*& service, bool (*has)(const Service*, uint32_t), uint32_t size) noexcept -> bool {
	return g_context->QueryService(&service) == D2RL::ServiceQueryResult::Success && has(service, size);
}

// The page comes first and alone: without its registration D2RLoader takes the stored potions out of the save.
auto RegisterPage() noexcept -> bool {
	if (!Query(g_inventory, D2RL::HasInventoryServiceField, D2RL::InventoryServiceRequiredSize)) {
		return false;
	}
	const inv::PlayerPageRegistration page {.structSize = inv::PlayerPageRegistrationSize, .logicalId = PageId};
	const inv::PlayerPageConfiguration size {.structSize = inv::PlayerPageConfigurationSize, .width = Columns, .height = Rows};
	if (g_inventory->registerPlayerPage(g_context, &page, &g_page) != inv::Result::Success ||
	    g_inventory->configurePlayerPage(g_context, g_page, &size) != inv::Result::Success) {
		return false;
	}
	const inv::PlayerPageItemPolicy policy {.structSize = inv::PlayerPageItemPolicySize, .page = g_page, .callback = OnItemPolicy};
	return g_inventory->configurePlayerPageItemPolicy(g_context, &policy) == inv::Result::Success;
}

void OpenChannel() noexcept {
	const net::ChannelRegistration channel {.structSize = net::ChannelRegistrationSize, .localChannelId = 1,
	                                        .compatibilityToken = WireVersion, .hostMessage = OnGuestMessage, .clientMessage = OnBeltState};
	if (!Query(g_network, D2RL::HasNetworkServiceField, D2RL::NetworkServiceRequiredSize) ||
	    g_network->registerChannel(g_context, &channel, &g_channel) != net::Result::Success) {
		g_network = nullptr;
		plog::Warn("no network channel: in a TCP/IP game only the host's mercenary drinks");
	}
}

void ListenForClick() noexcept {
	// BRODIABLO/Diablo#2024: the stash page grid draws its search list over the stash, and its pointer listener (INT_MIN + 1)
	// consumes a press there. This listener runs after it, so it never takes a potion from behind the list. core-ui's
	// hotkeys share this priority and send other items to the Cube with the same click. They leave the potions of policy.hpp to
	// this listener (BRODIABLO/Diablo#2055, core-ui/binds/cube_clicks.h BeltTakes), so which of the two runs first does not matter.
	const D2RL::InputService* inputs = nullptr;
	const input::InputListenerRegistration click {.structSize = input::InputListenerRegistrationSize, .priority = INT32_MIN,
	                                              .stage = input::InputStage::First,
	                                              .devices = static_cast<uint32_t>(input::InputDeviceMask::Mouse),
	                                              .events = static_cast<uint32_t>(input::InputEventMask::MouseButton), .callback = OnInput};
	input::ListenerHandle listener {};
	if (!Query(inputs, D2RL::HasInputServiceField, D2RL::InputServiceRegisterInputListenerFieldEnd) ||
	    inputs->registerInputListener(g_context, &click, &listener) != input::Result::Success) {
		plog::Warn("Ctrl + Shift + left click is off: no input listener");
	}
}

auto Install() noexcept -> const char* {
	if (!sigscan::HookBySignature(g_context, "ClientGridPlace", ClientPlacePattern, 0, ClientPlaceEntry, sizeof(ClientPlaceEntry),
	                              OnClientPlace, &g_clientPlace)) {
		plog::Error("ClientGridPlace not hooked: the belt takes no potion");
	}
	if (!RegisterPage()) {
		return "the belt's page was refused";
	}
	if (!(D2RL::HasInventoryServiceField(g_inventory, offsetof(D2RL::InventoryService, findPlacement) + sizeof(void*)) &&
	      Query(g_items, D2RL::HasItemServiceField, D2RL::ItemServiceRequiredSize) &&
	      Query(g_units, D2RL::HasUnitServiceField, offsetof(D2RL::UnitService, withNativePlayer) + sizeof(void*)) &&
	      Query(g_stats, D2RL::HasStatServiceField, D2RL::StatServiceHasStateFieldEnd) &&
	      Query(g_combat, D2RL::HasCombatServiceField, offsetof(D2RL::CombatService, applyTimedState) + sizeof(void*)) &&
	      Query(g_tables, D2RL::HasDataTableServiceField, offsetof(D2RL::DataTableService, readColumn) + sizeof(void*)) &&
	      Query(g_threads, D2RL::HasThreadServiceField, offsetof(D2RL::ThreadService, registerClientUpdateCallback) + sizeof(void*)) &&
	      Query(g_panels, D2RL::HasPanelServiceField, offsetof(D2RL::PanelService, getUiState) + sizeof(void*)) &&
	      Query(g_widgets, D2RL::HasWidgetServiceField, offsetof(D2RL::WidgetService, releaseHandle) + sizeof(void*)))) {
		return "a PluginSDK 0.6.0 service is missing";
	}
	const panels::PanelRegistration panel {.structSize = panels::PanelRegistrationSize, .flags = panels::PanelFlags::CloseOnEscape,
	                                       .localId = PanelId};
	const panels::ChildLayoutRegistration button {.structSize = panels::ChildLayoutRegistrationSize,
	                                              .flags = panels::ChildLayoutFlags::KeyboardMouseOnly,
	                                              .stockPanel = panels::StockPanel::HirelingInventory,
	                                              .localId = ButtonId};
	panels::ChildLayoutHandle child {};
	if (g_panels->registerPanel(g_context, &panel, &g_panel) != panels::Result::Success) {
		return "the belt panel was refused";
	}
	const panels::PlayerPageGridBinding grid {.structSize = panels::PlayerPageGridBindingSize, .panel = g_panel, .page = g_page,
	                                          .childName = GridName};
	if (g_panels->bindPlayerPageGrid(g_context, &grid) != panels::Result::Success ||
	    g_panels->registerChildLayout(g_context, &button, &child) != panels::Result::Success) {
		return "the belt's grid or button was refused";
	}
	FindPetRecord();
	OpenChannel();
	if (!Query(g_sounds, D2RL::HasSoundServiceField, D2RL::SoundServicePlaySoundFieldEnd)) {
		g_sounds = nullptr;
		plog::Warn("no sound service: the mercenary drinks without a word");
	}
#ifdef MERC_BELT_TEST
	const sounds::SoundListener ear {.structSize = sounds::SoundListenerSize, .callback = OnSound};
	sounds::ListenerHandle heard {};
	if (g_sounds != nullptr) {
		(void)g_sounds->registerSoundListener(g_context, &ear, &heard);
	}
#endif
	const D2RL::Threads::HostFrameCallbackRegistration host {.structSize = D2RL::Threads::HostFrameCallbackRegistrationSize,
	                                                         .everyFrames = HostFrames, .callback = OnHostFrame};
	const D2RL::Threads::ClientUpdateCallbackRegistration client {.structSize = D2RL::Threads::ClientUpdateCallbackRegistrationSize,
	                                                              .minIntervalMs = ClientMs, .callback = OnClient};
	D2RL::Threads::CallbackHandle handle {};
	if (g_threads->registerHostFrameCallback(g_context, &host, &handle) != D2RL::Threads::Result::Success ||
	    g_threads->registerClientUpdateCallback(g_context, &client, &handle) != D2RL::Threads::Result::Success) {
		return "a frame callback was refused";
	}
	ListenForClick();
	if (Query(g_comms, D2RL::HasPluginCommunicationServiceField, D2RL::PluginCommunicationServiceRequiredSize)) {
		const comm::EventSubscription ready {.structSize = comm::EventSubscriptionSize, .publisherPluginId = "aa-settings-host",
		                                     .name = "ready", .minimumVersion = 1, .callback = OnHostReady};
		comm::SubscriptionHandle subscription {};
		(void)g_comms->subscribeEvent(g_context, &ready, &subscription);
		AddRows();
	} else {
		g_comms = nullptr;
	}
	return nullptr;
}

constexpr D2RL::PluginInfo Info {
	.infoSize = D2RL::PluginInfoSize,
	.abiVersion = D2RL_PLUGIN_ABI_VERSION,
	.id = PluginId,
	.name = "Merc Belt",
	.version = "0.1.1",
	.author = "RuffnecKk",
	.description = "A potion belt for the mercenary, who drinks from it when hurt.",
	.flags = D2RL::PluginFlags::Client | D2RL::PluginFlags::Server | D2RL::PluginFlags::NativeHooks,
};

}  // namespace

D2RL_PLUGIN_EXPORT auto D2RLoaderGetPluginInfo() noexcept -> const D2RL::PluginInfo* { return &Info; }

D2RL_PLUGIN_EXPORT auto D2RLoaderLoadPlugin(const D2RL::PluginContext* context) noexcept -> bool {
	if (!D2RL::HasContext(context)) {
		return false;
	}
	g_context = context;
	plog::Init(context, "merc-belt");
	try {
		g_file = context->pluginConfigPath != nullptr ? context->pluginConfigPath : L"";
		Load();
	} catch (...) {
	}
	const char* why = Install();
	if (why != nullptr) {
		plog::Error("off: %s", why);
	} else {
		plog::Info("on: drinks %s, healing below %d%%, rejuvenation below %d%%", g_on.load() ? "on" : "off", g_healing.load(),
		           g_rejuvenation.load());
	}
	(void)context->RegisterConsoleCommand("mercbelt", Command, "Prints the mercenary belt's rows, potions and counters.");
	return true;  // loaded even when off, so the page stays registered
}

D2RL_PLUGIN_EXPORT void D2RLoaderUnloadPlugin() noexcept { g_context = nullptr; }
