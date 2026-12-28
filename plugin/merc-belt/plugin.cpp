// Merc Belt: a potion belt for the mercenary. The potions sit on a saved 4x4 page of the character's own; the
// mercenary's worn belt opens its rows, and the mercenary drinks from it when hurt. PluginSDK 0.6.0 services, and one hook
// for a gap in them (OnClientPlace).
// The page's identity is <plugin id>/<PageId>: changing either drops the stored potions from every save.
#include "policy.hpp"

#include "log.h"
#include "sig_hook.h"

#include <D2RLPlugin/api.h>

#include <atomic>
#include <cstdio>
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

inv::PageRegistrationHandle g_page = inv::InvalidHandle;
panels::RegistrationHandle g_panel = panels::InvalidHandle;

std::atomic<bool> g_on {true};
std::atomic<int> g_healing {50}, g_rejuvenation {25};
std::wstring g_file;
bool g_rowsAdded = false;

// written by the host callback, read by the panel and the console
std::atomic<int> g_rows {1}, g_life {-1};
std::atomic<uint32_t> g_filled {0};  // a bit per filled cell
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
	Save();
}
auto __cdecl ToggleNow(void*) noexcept -> bool { return g_on.load(); }
void __cdecl OnSlider(int32_t value, void* user) noexcept {
	*static_cast<std::atomic<int>*>(user) = Percent(value);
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

struct Search {
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle, mercenary = D2RL::InvalidUnitHandle;
	int players = 0;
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
	// a hireling can have no owner record: it is then the player's own only when no other player is in the game
	if (info->owner != search.player && (info->owner != D2RL::InvalidUnitHandle || search.players != 1)) {
		return units::Visit::Continue;
	}
	search.mercenary = unit;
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

void Read(D2RL::UnitHandle player, Belt& belt) noexcept {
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
	g_filled = filled;
}

void MovePotion(D2RL::PlayerHandle player, const Belt& belt, const Move& move) noexcept {
	items::ExistingItemOperation op {};
	op.structSize = items::ExistingItemOperationSize;
	op.kind = items::ExistingItemOperationKind::Move;
	if (g_units->toItemHandle(g_context, belt.unit[move.from], &op.item) != units::Result::Success) {
		return;
	}
	op.move.destination.structSize = items::ItemDestinationSize;
	if (move.to == Out) {
		op.move.destination.container = items::ItemContainer::Inventory;
		op.move.destination.placement = items::Placement::Automatic;
	} else {
		op.move.destination.container = items::ItemContainer::CustomPage;
		op.move.destination.placement = items::Placement::Exact;
		op.move.destination.customPageHandle = g_page;
		op.move.destination.x = static_cast<uint32_t>(move.to % Columns);
		op.move.destination.y = static_cast<uint32_t>(move.to / Columns);
	}
	const items::ExistingItemTransaction batch {.structSize = items::ExistingItemTransactionSize, .player = player,
	                                            .operationCount = 1, .operations = &op};
	items::ExistingItemTransactionResult result {};
	result.structSize = items::ExistingItemTransactionResultSize;
	const auto r = g_items->executeExistingItemTransaction(g_context, &batch, &result);
	if (r == items::Result::Success) {
		++g_moved;
	} else if (move.to != Out) {  // a full inventory keeps the potion in its closed row: no failure
		Fail("moving a potion", static_cast<uint32_t>(r));
	}
}

void DrinkPotion(D2RL::PlayerHandle player, D2RL::UnitHandle mercenary, const Belt& belt, int cell, const stats::StatVitals& vitals) noexcept {
	const Potion* p = Find(belt.code[cell]);
	D2RL::ItemHandle item = D2RL::InvalidItemHandle;
	if (p == nullptr || g_units->toItemHandle(g_context, belt.unit[cell], &item) != units::Result::Success) {
		return;
	}
	// used up first: a refusal then costs a potion once instead of healing without end
	if (const auto r = g_items->destroyItem(g_context, player, item, items::SocketedItemPolicy::RejectIfNotEmpty);
	    r != items::Result::Success) {
		Fail("using up a potion", static_cast<uint32_t>(r));
		return;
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
		return;
	}
	++g_drunk;
}

void __cdecl OnHostFrame(const D2RL::PluginContext* context, const D2RL::Threads::HostFrameEvent*, void*) noexcept {
	Search search;
	D2RL::PlayerHandle owner = D2RL::InvalidPlayerHandle;
	(void)g_units->forEachPlayer(context, PickPlayer, &search, nullptr);
	const D2RL::UnitHandle player = search.player;
	if (player == D2RL::InvalidUnitHandle || g_units->toPlayerHandle(context, player, &owner) != units::Result::Success) {
		return;
	}
	const units::UnitQuery query {.structSize = units::UnitQuerySize, .kindMask = units::KindMonster,
	                              .classId = D2RL::Lifecycle::InvalidUnitId};
	if (const auto r = g_units->forEachUnit(context, &query, PickMercenary, &search, nullptr); r != units::Result::Success) {
		Fail("finding the mercenary", static_cast<uint32_t>(r));
	}
	const D2RL::UnitHandle mercenary = search.mercenary;
	Belt belt;
	Read(player, belt);
	if (mercenary == D2RL::InvalidUnitHandle) {  // dead or none: the belt keeps its rows and potions
		g_life = -1;
		return;
	}
	g_rows = BeltRows(mercenary);
	stats::StatVitals vitals {};
	vitals.structSize = stats::StatVitalsSize;
	if (const auto r = g_stats->readVitals(context, mercenary, &vitals); r != stats::Result::Success) {
		Fail("reading the mercenary's life", static_cast<uint32_t>(r));
		return;
	}
#ifdef MERC_BELT_TEST
	if (const int hurt = g_hurt.exchange(0); hurt > 0) {
		(void)g_stats->setStat(context, mercenary, LifeStat, 0, static_cast<int32_t>(static_cast<int64_t>(vitals.maxLife) * hurt / 100));
		return;
	}
#endif
	g_life = vitals.maxLife > 0 ? static_cast<int>(static_cast<int64_t>(vitals.life) * 100 / vitals.maxLife) : -1;
	bool healing = false;
	(void)g_stats->hasState(context, mercenary, HealingState, &healing);
	if (const int cell = Drink(Current(), belt.grid, vitals.life, vitals.maxLife, healing); cell >= 0) {
		DrinkPotion(owner, mercenary, belt, cell, vitals);
	} else if (const Move move = NextMove(belt.grid, g_rows.load()); move.from >= 0) {
		MovePotion(owner, belt, move);
	}
}

// --- the panel --------------------------------------------------------------------------------------------------------
// Each closed row has a cover that takes its clicks. A cover opens while its row still holds a potion that found no room.
void __cdecl OnClient(const D2RL::PluginContext* context, const D2RL::Threads::ClientUpdateEvent* event, void*) noexcept {
	static bool statsAlone = false;  // Advanced Stats was open on the last update, and the belt was not
	if ((event->flags & D2RL::Threads::ClientUpdateLocalPlayerReady) == 0) {
		return;
	}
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
		g_hurt = Percent(std::atoi(std::string(command->args, command->argsLength).c_str()));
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

auto Install() noexcept -> const char* {
	if (!sigscan::HookBySignature(g_context, "ClientGridPlace", ClientPlacePattern, 0, ClientPlaceEntry, sizeof(ClientPlaceEntry),
	                              OnClientPlace, &g_clientPlace)) {
		plog::Error("ClientGridPlace not hooked: the belt takes no potion");
	}
	if (!RegisterPage()) {
		return "the belt's page was refused";
	}
	if (!(D2RL::HasInventoryServiceField(g_inventory, offsetof(D2RL::InventoryService, getItemAtPlace) + sizeof(void*)) &&
	      Query(g_items, D2RL::HasItemServiceField, D2RL::ItemServiceRequiredSize) &&
	      Query(g_units, D2RL::HasUnitServiceField, D2RL::UnitServiceRequiredSize) &&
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
	const D2RL::Threads::HostFrameCallbackRegistration host {.structSize = D2RL::Threads::HostFrameCallbackRegistrationSize,
	                                                         .everyFrames = HostFrames, .callback = OnHostFrame};
	const D2RL::Threads::ClientUpdateCallbackRegistration client {.structSize = D2RL::Threads::ClientUpdateCallbackRegistrationSize,
	                                                              .minIntervalMs = ClientMs, .callback = OnClient};
	D2RL::Threads::CallbackHandle handle {};
	if (g_threads->registerHostFrameCallback(g_context, &host, &handle) != D2RL::Threads::Result::Success ||
	    g_threads->registerClientUpdateCallback(g_context, &client, &handle) != D2RL::Threads::Result::Success) {
		return "a frame callback was refused";
	}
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
	.version = "0.1.0",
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
