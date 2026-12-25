// pd2rX: right-click a Worldstone Shard (or a Tainted one), then click an inventory item to corrupt it.
//
// The cubemain rows stay the only source: this walks the rows the Cube would (cube_input_match.h, shard_odds.h) for the
// shard and the item, shows their odds on the item's tooltip while the shard is armed, and on the click the host rolls,
// takes one shard and applies the row. The Cube's executor is not used: every item in the Cube is an input of its match,
// so it would need an empty Cube.
#include "shard_corrupt.h"
#include "shard_channel.h"

#include "corruption_lines.h"
#include "cube_input_match.h"
#include "cube_refusals.h"
#include "../inventory_lock.h"
#include "log.h"
#include "part_registry.h"
#include "pd2_engine.h"
#include "property_ids.h"
#include "shard_odds.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace hotkeys::shard {
namespace {

namespace items = D2RL::Items;
namespace inv = D2RL::Inventory;
namespace odds = pd2rx::shard;
using d2r::At;
using d2r::Game;
using d2r::Unit;
using C = items::ItemContainer;

constexpr uint32_t Worldstone = items::MakeItemCode("wss"), Tainted = items::MakeItemCode("cwss");
constexpr int32_t StatCorrupted = 413, StatCorruptor = 414;  // as corruption_marks.cpp
constexpr uint16_t InputUnique = 0x40;                       // a row input that names a unique: its row + 1 at +8 (0x529fb9)
constexpr int CubeOut = 0x5e;                                // output A: int32 class id at +2 (a named item's)
constexpr int SoundReady = 12, SoundUse = 13;                // sounds.txt cursor_identify_ready, cursor_identify_item
constexpr int PanelInventory = 1, Trading[] = {0xb, 0xd, 0x16};
constexpr ULONGLONG ClickMs = 150;  // a left click that reaches no item cancels after this

const D2RL::PluginContext* g_context = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
const D2RL::UnitService* g_units = nullptr;
GridUi g_ui {};
int32_t g_sockProp = -1;  // properties.txt sock
struct UniqueRow {
	uint32_t row, level;
	bool only;  // the code has one row
};
std::map<uint32_t, UniqueRow> g_uniques;  // item code -> its uniqueitems row
std::atomic<uint32_t> g_done {0}, g_replaced {0}, g_refused {0};
std::atomic<bool> g_trace {false};  // `shard-trace on`, a test aid, off at start

constexpr auto IsShard(uint32_t code) noexcept -> bool { return code == Worldstone || code == Tainted; }

// ---- the rows, on either side ----

// `item`'s rows with a shard of class `shardClass`, in file order. `uniqueRow`: uniqueitems row, -1 when not unique
auto ReadRows(Unit* item, int32_t shardClass, int32_t uniqueRow) -> std::vector<odds::Row> {
	using namespace d2r::rva;
	std::vector<odds::Row> rows;
	const uint32_t dataFlag = d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::UnitDataFlag)(item);
	const auto record = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::CubeRecipe);
	const int32_t count = d2r::Engine<int32_t (*)(uint32_t) noexcept>(d2r::sig::CubeRecipeCount)(dataFlag);
	for (int32_t i = 0; i < count; ++i) {
		const uint8_t* r = record(dataFlag, i);
		if (r == nullptr || r[CubeEnabled] == 0 || r[CubeNumInputs] != 2 || At<int32_t>(r + CubeInputs + CubeInputSize, 2) != shardClass) {
			continue;
		}
		const int op = r[CubeOp];
		if (op != odds::OpRefuse && ((op != odds::OpOutcome && op != odds::OpRoll) || At<int32_t>(r, CubeParam) != StatCorruptor)) {
			continue;
		}
		const uint8_t* in = r + CubeInputs;
		if (!pd2::CubeInputMatches(in, item) || ((At<uint16_t>(in, 0) & InputUnique) != 0 && uniqueRow != At<uint16_t>(in, 8) - 1)) {
			continue;
		}
		odds::Row row {.op = op, .value = At<int32_t>(r, CubeValue), .record = r};
		const auto* mod = r + CubeOutMods;
		if (op == odds::OpRoll) {
			row.rollMin = At<int16_t>(mod, 6);
			row.rollMax = At<int16_t>(mod, 8);
		} else if (op == odds::OpOutcome) {
			const uint8_t out = r[CubeOutType];
			if (out == 0xfe) {
				row.kind = odds::Kind::Bonus;
				for (int m = 0; m < 5 && At<int32_t>(mod + m * CubeModSize, 0) != -1; ++m) {
					row.kind = At<int32_t>(mod + m * CubeModSize, 0) == g_sockProp ? odds::Kind::Sockets : row.kind;
				}
			} else {
				row.kind = odds::KindOfOutput(out, r[CubeOutQuality]);
			}
		}
		rows.push_back(row);
	}
	return rows;
}

// Read natively: ItemInfo.socketedItemCount can be 0 for filled sockets (a cube reroll's, a reloaded runeword's; cube_rules.cpp)
auto HasSocketed(Unit* item) noexcept -> bool {
	void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(item, __FILE__, __LINE__);
	return inventory != nullptr && d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::InventoryFirstItem)(inventory) != nullptr;
}

struct Judged {
	std::vector<odds::Row> rows;
	odds::Plan plan;
	odds::Target target;
};

void Judge(Unit* item, const items::ItemInfo& info, int32_t shardClass, Judged* out) {
	using namespace d2r::rva;
	const auto stat = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat);
	out->rows = ReadRows(item, shardClass, info.quality == items::Quality::Unique ? info.qualityRecordId : -1);
	out->plan = odds::MakePlan(out->rows, stat(item, StatCorrupted, 0) != 0 || stat(item, StatCorruptor, 0) != 0,
	                           stat(item, pd2::cuberefuse::StatMirrored, 0) != 0);
	out->target = {.map = d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::ItemIsType)(item, ItemTypeMap) != 0,
	               .filled = HasSocketed(item)};
	if (out->plan.refusal == odds::Refusal::None && out->target.map && info.quantity > 1) {
		out->plan = {odds::Refusal::Stacked};  // one shard, one map: a new map would take the whole stack
	}
}

// The padlock keeps the charm rows put; a tall item can reach into them
constexpr auto BottomRow(const items::ItemInfo& info) noexcept -> int32_t { return info.y + static_cast<int32_t>(info.height > 0 ? info.height : 1) - 1; }

struct Find {
	uint32_t id;
	items::ItemInfo info {};
};

auto FindInInventory(D2RL::PlayerHandle player, uint32_t id, items::ItemInfo* out) noexcept -> bool {
	Find find {id};
	const inv::ItemFilter filter {.structSize = inv::ItemFilterSize, .containerMask = items::ContainerBit(C::Inventory)};
	const auto visit = [](const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept {
		auto* want = static_cast<Find*>(user);
		if (item->runtimeId != want->id || item->container != C::Inventory) {
			return inv::IterationAction::Continue;
		}
		want->info = *item;
		return inv::IterationAction::Stop;
	};
	if (id == 0 || g_inventory->forEachInventoryItem(g_context, player, &filter, visit, &find) != inv::Result::Success || find.info.runtimeId != id) {
		return false;
	}
	*out = find.info;
	return true;
}

auto CursorEmpty(D2RL::PlayerHandle player) noexcept -> bool {
	D2RL::ItemHandle held {};
	return g_inventory->getCursorItem(g_context, player, &held) == inv::Result::NotFound;
}

// ---- the host's side, game thread ----

struct ReadJob {
	const items::ItemInfo* info;
	int32_t shardClass;
	Judged judged;
};

struct ApplyJob {
	const uint8_t* rollRow;
	const uint8_t* outcome;
	int32_t roll;
	uint32_t playerId;
	bool applied, shown;
};

void Put(Unit* item, const uint8_t* mod, int32_t min, int32_t max) noexcept {
	int32_t property[4] = {At<int32_t>(mod, 0), At<int16_t>(mod, 4), min, max};
	d2r::Engine<void (*)(Unit*, int32_t*) noexcept>(d2r::sig::ApplyCubeMod)(item, property);
}

// The roll and then the outcome's mods, as the Cube's two rows leave them, and the item sent to its player again
void Apply(const D2RL::PluginContext*, D2RL::Native::Unit* native, void* user) noexcept {
	using namespace d2r::rva;
	auto* job = static_cast<ApplyJob*>(user);
	auto* item = reinterpret_cast<Unit*>(native);
	Put(item, job->rollRow + CubeOutMods, job->roll, job->roll);
	for (int m = 0; m < 5; ++m) {
		const uint8_t* mod = job->outcome + CubeOutMods + m * CubeModSize;
		if (At<int32_t>(mod, 0) == -1) {
			break;
		}
		Put(item, mod, At<int16_t>(mod, 6), At<int16_t>(mod, 8));
	}
	job->applied = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(item, StatCorrupted, 0) != 0;
	Game* game = At<Game*>(item, UnitGame);
	Unit* player = game != nullptr ? d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, 0, job->playerId) : nullptr;
	if (player == nullptr) {
		return;
	}
	d2r::Engine<void (*)(Game*, Unit*, Unit*, uint32_t, uint32_t, int32_t, uint8_t, uint8_t, uint32_t) noexcept>(d2r::sig::SendItem)(
		game, player, item, 1, 0, At<int32_t>(item, UnitMode), d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemPage)(item),
		d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemStorePage)(item), d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::UnitPackedXY)(item));
	job->shown = true;
}

// One shard, and with `spec` the target too for the new item. All of it or none.
auto Spend(D2RL::PlayerHandle player, const items::ItemInfo& shard, const items::ItemInfo* target, const items::ItemCreateSpec* spec) noexcept
	-> items::Result {
	const items::TransactionInput inputs[] {
		{.item = shard.handle, .quantity = 1, .socketedItemPolicy = items::SocketedItemPolicy::RejectIfNotEmpty},
		{.item = target != nullptr ? target->handle : D2RL::InvalidItemHandle,
		 .quantity = target != nullptr ? static_cast<uint32_t>(target->quantity) : 0,
		 .socketedItemPolicy = items::SocketedItemPolicy::DestroyContents}};
	D2RL::ItemHandle made = D2RL::InvalidItemHandle;
	const items::Transaction transaction {.structSize = items::TransactionSize, .player = player, .inputCount = target != nullptr ? 2u : 1u,
	                                      .outputCount = spec != nullptr ? 1u : 0u, .inputs = inputs, .outputs = spec,
	                                      .outputItems = spec != nullptr ? &made : nullptr, .outputCapacity = spec != nullptr ? 1u : 0u};
	items::TransactionResult result {.structSize = items::TransactionResultSize};
	return g_items->executeTransaction(g_context, &transaction, &result);
}

// Stat 70 off the native item, or -1 (#1628: the SDK can misread a stack's count)
auto NativeCount(D2RL::ItemHandle item) noexcept -> int32_t {
	int32_t count = -1;
	const auto read = [](const D2RL::PluginContext*, D2RL::Native::Unit* native, void* user) noexcept {
		*static_cast<int32_t*>(user) = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(
			reinterpret_cast<Unit*>(native), d2r::rva::StatQuantity, 0);
	};
	return g_items->editNativeItem(g_context, item, read, &count) == items::Result::Success ? count : -1;
}

struct CodeJob {
	int32_t classId;
	uint32_t code;
};
void ReadCode(const D2RL::PluginContext*, D2RL::Native::Unit* native, void* user) noexcept {
	auto* job = static_cast<CodeJob*>(user);
	const uint32_t dataFlag = d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::UnitDataFlag)(reinterpret_cast<Unit*>(native));
	const uint8_t* rec = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ItemRecord)(dataFlag, job->classId);
	job->code = rec != nullptr ? At<uint32_t>(rec, d2r::rva::ItCode) : 0;
}

// The outcome that makes a new item: the target (with what is in its sockets) and one shard for it, in the target's cell
auto Replace(D2RL::PlayerHandle player, const items::ItemInfo& shard, const items::ItemInfo& target, const uint8_t* row) noexcept -> items::Result {
	using namespace d2r::rva;
	CodeJob code {.classId = At<int32_t>(row, CubeOut + 2), .code = target.code};
	if (row[CubeOutType] != 0xff && (g_items->editNativeItem(g_context, target.handle, ReadCode, &code) != items::Result::Success || code.code == 0)) {
		return items::Result::NotFound;
	}
	items::PropertySpec props[5];
	uint32_t count = 0;
	for (; count < 5; ++count) {
		const uint8_t* mod = row + CubeOutMods + count * CubeModSize;
		if (At<int32_t>(mod, 0) == -1) {
			break;
		}
		props[count] = {static_cast<uint32_t>(At<int32_t>(mod, 0)), At<int16_t>(mod, 4), At<int16_t>(mod, 6), At<int16_t>(mod, 8)};
	}
	// A unique by name: left to the game, a row it already made this session would be refused (unique maps have one row each)
	const bool unique = row[CubeOutQuality] == 7;
	const auto named = unique ? g_uniques.find(code.code) : g_uniques.end();
	const bool forced = named != g_uniques.end() && named->second.only;
	const uint32_t level = target.itemLevel > 0 ? target.itemLevel : 1;
	items::ItemCreateSpec spec {.structSize = items::ItemCreateSpecSize,
	                            .flags = unique ? items::ItemCreateFlagBit(items::ItemCreateFlag::AllowDuplicateUnique) : 0,
	                            .code = code.code,
	                            .quality = static_cast<items::Quality>(row[CubeOutQuality]),
	                            .qualityRecordId = forced ? named->second.row : items::RandomQualityRecord,
	                            .itemLevel = forced && named->second.level > level ? named->second.level : level,
	                            .seedMode = items::SeedMode::Random,
	                            .quantity = items::DefaultValue,
	                            .durability = items::DefaultValue,
	                            .stateFlags = items::ItemStateIdentified,
	                            .propertyCount = count,
	                            .properties = props,
	                            .destination = {.structSize = items::ItemDestinationSize, .container = C::Inventory, .placement = items::Placement::Exact,
	                                            .x = static_cast<uint32_t>(target.x), .y = static_cast<uint32_t>(target.y)}};
	items::Result status = Spend(player, shard, &target, &spec);
	if (status == items::Result::Conflict || status == items::Result::NoSpace) {
		spec.destination.placement = items::Placement::Automatic;
		spec.destination.x = spec.destination.y = 0;
		status = Spend(player, shard, &target, &spec);
	}
	return status;
}

auto Roll(int low, int high) -> int {
	static std::mt19937 engine {std::random_device {}()};  // game thread only
	return std::uniform_int_distribution<int>(low, high)(engine);
}

auto Run(D2RL::PlayerHandle player, const Request& request, bool guest) -> const char* {
	items::ItemInfo shard {}, target {};
	if (!Valid(request) || !IsShard(request.shardCode) || !FindInInventory(player, request.shardId, &shard) || shard.code != request.shardCode) {
		return "the shard is not in the inventory";
	}
	if (!FindInInventory(player, request.targetId, &target) || target.code != request.targetCode || target.x != request.x || target.y != request.y) {
		return "the item moved or changed";
	}
	if (!CursorEmpty(player)) {
		return "an item is on the cursor";
	}
	// The padlock guards its owner's own clicks: a guest's game checks it (JudgeClient). The host cannot: lock sync is off on D2RLoader 1.4.2.
	if (!guest && BottomRow(target) >= d2r::CharmFirstRow && inventory_lock::IsLocked()) {
		return "inventory lock";
	}
	// a debit from a wrong count could take the whole stack
	if (shard.quantity < 1 || NativeCount(shard.handle) != shard.quantity ||
	    ((target.traits & items::ItemTraitStackable) != 0 && NativeCount(target.handle) != target.quantity)) {
		return "a stack's count does not read back";
	}
	ReadJob read {.info = &target, .shardClass = static_cast<int32_t>(shard.classId)};
	const auto judge = [](const D2RL::PluginContext*, D2RL::Native::Unit* native, void* user) noexcept {
		auto* job = static_cast<ReadJob*>(user);
		Judge(reinterpret_cast<Unit*>(native), *job->info, job->shardClass, &job->judged);
	};
	if (g_items->editNativeItem(g_context, target.handle, judge, &read) != items::Result::Success) {
		return "the item could not be read";
	}
	const auto& [rows, plan, kind] = read.judged;
	if (plan.refusal != odds::Refusal::None) {
		return odds::RefusalText(plan.refusal).data();
	}
	D2RL::Units::PlayerInfo owner {.structSize = D2RL::Units::PlayerInfoSize};
	if (g_units->getPlayerInfo(g_context, target.owner, &owner) != D2RL::Units::Result::Success) {
		return "the item's player could not be read";
	}
	const int roll = Roll(plan.roll->rollMin, plan.roll->rollMax);
	const odds::Row* outcome = odds::Pick(rows, roll);  // never null: MakePlan refuses a gap
	if (outcome == nullptr) {
		return "no outcome";
	}
	const auto* row = static_cast<const uint8_t*>(outcome->record);
	if (odds::Replaces(outcome->kind)) {
		if (const auto status = Replace(player, shard, target, row); status != items::Result::Success) {
			plog::Warn("shard: the new item was refused (%u); nothing was used", static_cast<uint32_t>(status));
			return "the new item was refused";
		}
		++g_replaced;
	} else {
		if (const auto status = Spend(player, shard, nullptr, nullptr); status != items::Result::Success) {
			plog::Warn("shard: the shard could not be taken (%u); nothing was changed", static_cast<uint32_t>(status));
			return "the shard could not be taken";
		}
		ApplyJob apply {.rollRow = static_cast<const uint8_t*>(plan.roll->record), .outcome = row, .roll = roll, .playerId = owner.unitId};
		const auto status = g_items->editNativeItem(g_context, target.handle, Apply, &apply);
		if (status != items::Result::Success || !apply.applied) {
			plog::Error("shard: a shard was used but item %u did not read back corrupted (%u)", target.runtimeId, static_cast<uint32_t>(status));
		} else if (!apply.shown) {
			plog::Warn("shard: item %u is corrupted but was not sent to its player; it shows after a rejoin", target.runtimeId);
		}
	}
	++g_done;
	if (g_trace) {
		plog::Info("shard: %s item %u: roll %d of %d-%d, value %d, %s", guest ? "guest's" : "own", target.runtimeId, roll, plan.roll->rollMin,
		           plan.roll->rollMax, outcome->value, odds::Replaces(outcome->kind) ? "replaced" : "changed");
	}
	return nullptr;
}

// ---- the player's side, UI thread ----

struct Arm {
	uint32_t id = 0, code = 0;  // id 0: not armed
	int32_t classId = 0;
	uintptr_t session = 0, ticket = 0;
	bool leftDown = false;
	ULONGLONG released = 0;
};
Arm g_arm {};
uintptr_t g_nextTicket = 0;

auto PanelsAllow() noexcept -> bool {
	for (const int id : Trading) {
		if (g_ui.panel(id) != 0) {
			return false;
		}
	}
	return g_ui.panel(PanelInventory) != 0;
}

// While armed: Esc, a shut inventory, a trade, another game or a left click that reached no item puts the shard away
void Watch(const D2RL::PluginContext* context, void* token) noexcept {
	if (!Armed() || g_arm.ticket != reinterpret_cast<uintptr_t>(token)) {
		return;
	}
	const bool down = g_ui.key(VK_LBUTTON) != 0;
	if (g_arm.leftDown && !down) {
		g_arm.released = GetTickCount64();
	}
	g_arm.leftDown = down;
	if (!PanelsAllow() || g_ui.key(VK_ESCAPE) != 0 || (g_arm.released != 0 && GetTickCount64() - g_arm.released > ClickMs) ||
	    g_threads->runOnUiThread(context, Watch, token) != D2RL::Threads::Result::Success) {
		g_arm = {};
	}
}

auto ClientUnit(uint32_t id) noexcept -> Unit* {
	return d2r::Engine<Unit* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ClientFindUnit)(id, 4);
}

auto JudgeClient(const items::ItemInfo& info, Judged* out) -> bool {
	Unit* unit = ClientUnit(info.runtimeId);
	if (unit == nullptr) {
		return false;
	}
	Judge(unit, info, g_arm.classId, out);
	if (out->plan.refusal == odds::Refusal::None && BottomRow(info) >= d2r::CharmFirstRow && inventory_lock::IsLocked()) {
		out->plan = {odds::Refusal::Locked};
	}
	return true;
}

void __cdecl Tooltip(const D2RL::PluginContext* context, D2RL::SharedEvents::ItemTooltipEvent* event, void*) noexcept {
	if (event == nullptr || event->structSize < D2RL::SharedEvents::ItemTooltipEventRequiredSize || event->text == nullptr || !Armed()) {
		return;
	}
	items::ItemInfo info {.structSize = items::ItemInfoSize};
	if (g_items->getItemInfo(context, event->item, &info) != items::Result::Success || info.container != C::Inventory) {
		return;
	}
	std::string text;
	if (info.runtimeId == g_arm.id) {
		text = odds::Coloured(odds::Gold, "Now click an item to corrupt it");
	} else {
		Judged judged;
		if (!JudgeClient(info, &judged)) {
			return;
		}
		text = odds::TargetText(judged.plan, judged.rows, judged.target);
	}
	if (text.size() < event->capacity) {
		std::memcpy(event->text, text.c_str(), text.size() + 1);
		event->length = static_cast<uint32_t>(text.size());
	}
}

// One local click at a time, copied by the game thread
Request g_local {};
D2RL::PlayerHandle g_localPlayer = D2RL::InvalidPlayerHandle;
std::atomic<uintptr_t> g_localBusy {0};  // the session of the waiting click: leaving a game drops its job

void RunLocal(const D2RL::PluginContext*, void* session) noexcept {
	const Request request = g_local;
	const D2RL::PlayerHandle player = g_localPlayer;
	g_localBusy = 0;
	if (reinterpret_cast<uintptr_t>(session) == Session()) {
		Execute(player, request, false);
	}
}

void Counters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "right-click corruption: %u done, %u of them replaced the item, %u refused by the host", g_done.load(), g_replaced.load(),
	              g_refused.load());
}

auto TraceCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	const std::string_view args = command->args != nullptr ? command->args : "";
	if (args != "on" && args != "off") {
		command->plugin->WriteConsoleMessage("shard-trace: usage `shard-trace on|off`");
		return D2RL::ConsoleCommandResult::Failed;
	}
	g_trace = args == "on";
	command->plugin->WriteConsoleMessage(args == "on" ? "shard-trace: on" : "shard-trace: off");
	return D2RL::ConsoleCommandResult::Handled;
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	const auto ui = Ui();
	const D2RL::SharedEventService* events = nullptr;
	if (ui.key == nullptr || ui.panel == nullptr) {
		std::snprintf(report, size, "FAILED (the hotkeys part is off, or its right click or panel signature was not found)");
		return;
	}
	if (context->QueryService(&g_items) != D2RL::ServiceQueryResult::Success || !D2RL::HasItemServiceField(g_items, D2RL::ItemServiceRequiredSize) ||
	    context->QueryService(&g_inventory) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasInventoryServiceField(g_inventory, D2RL::InventoryServiceRequiredSize) ||
	    context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success || !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRequiredSize) ||
	    context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceGetPlayerInfoFieldEnd) ||
	    context->QueryService(&events) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceRequiredSize)) {
		std::snprintf(report, size, "FAILED (an item, inventory, thread, unit or shared event service is missing)");
		return;
	}
	std::string properties;
	if (propids::ReadExcel(context, "properties.txt", &properties)) {
		const auto ids = propids::Parse(properties);
		const auto sock = ids.find("sock");
		g_sockProp = sock != ids.end() ? sock->second : -1;
	}
	if (g_sockProp < 0) {
		std::snprintf(report, size, "FAILED (properties.txt not read, or no sock property)");
		return;
	}
	if (std::string uniques; propids::ReadExcel(context, "uniqueitems.txt", &uniques)) {
		namespace lines = pd2::corruption_lines;
		const lines::Table table = lines::ParseTable(uniques);
		const int name = table.Column("index"), code = table.Column("code"), level = table.Column("lvl");
		uint32_t row = 0;
		for (const auto& r : table.rows) {
			const std::string_view c = lines::Table::Cell(r, code);
			if (lines::Table::Cell(r, name) == "Expansion") {
				continue;  // not a row to the game
			}
			if (!c.empty() && c.size() <= 4) {
				char text[5] = "    ";
				std::memcpy(text, c.data(), c.size());
				const UniqueRow found {row, static_cast<uint32_t>(lines::Number(lines::Table::Cell(r, level))), true};
				if (const auto [at, added] = g_uniques.try_emplace(items::MakeItemCode(text[0], text[1], text[2], text[3]), found); !added) {
					at->second.only = false;
				}
			}
			++row;
		}
	}
	if (!InstallChannel(context, g_threads)) {
		std::snprintf(report, size, "FAILED (no network channel or game listener)");
		return;
	}
	const D2RL::SharedEvents::ItemTooltipListener listener {.structSize = D2RL::SharedEvents::ItemTooltipListenerSize,
	                                                        .region = D2RL::SharedEvents::ItemTooltipRegion::Attributes,
	                                                        .position = D2RL::SharedEvents::ItemTooltipPosition::Bottom,
	                                                        .callback = Tooltip};
	D2RL::SharedEvents::ListenerHandle handle = D2RL::SharedEvents::InvalidHandle;
	if (events->registerItemTooltipListener(context, &listener, &handle) != D2RL::SharedEvents::Result::Success) {
		std::snprintf(report, size, "FAILED (no tooltip listener, and no corruption without its odds)");
		return;
	}
	if (!context->RegisterConsoleCommand("shard-trace", TraceCommand, "`shard-trace on|off` (dev) logs each shard corruption's roll and each refusal.")) {
		plog::Warn("shard-trace: the console command is not registered");
	}
	g_ui = ui;  // last: RightClick arms nothing without it
	std::snprintf(report, size, "right-click a Worldstone Shard, then click an inventory item to corrupt it (guests too)");
}

}  // namespace

void Execute(D2RL::PlayerHandle player, const Request& request, bool guest) noexcept {
	if (g_ui.key == nullptr) {
		return;
	}
	if (const char* why = Run(player, request, guest)) {
		++g_refused;
		if (g_trace) {
			plog::Info("shard: %s click refused: %s", guest ? "guest's" : "own", why);
		}
	} else if (!guest) {
		g_threads->runOnUiThread(g_context, [](const D2RL::PluginContext*, void*) noexcept { g_ui.sound(SoundUse); }, nullptr);
	}
}

auto Armed() noexcept -> bool { return g_arm.id != 0 && g_arm.session == Session(); }

void PutAway() noexcept { g_arm = {}; }

auto RightClick(uint32_t unitId) noexcept -> bool {
	const uint32_t was = Armed() ? g_arm.id : 0;
	g_arm = {};
	if (g_ui.key == nullptr) {
		return false;
	}
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	items::ItemInfo info {};
	if (g_inventory->getLocalPlayer(g_context, &player) != inv::Result::Success || !FindInInventory(player, unitId, &info) || !IsShard(info.code)) {
		return false;
	}
	if (was == unitId) {
		return true;  // put away
	}
	if (!PanelsAllow() || !CursorEmpty(player) || CurrentRole() == Role::None) {
		return false;
	}
	g_arm = {.id = unitId, .code = info.code, .classId = static_cast<int32_t>(info.classId), .session = Session(), .ticket = ++g_nextTicket,
	         .leftDown = g_ui.key(VK_LBUTTON) != 0};
	if (g_threads->runOnUiThread(g_context, Watch, reinterpret_cast<void*>(g_arm.ticket)) != D2RL::Threads::Result::Success) {
		g_arm = {};
		return false;
	}
	g_ui.sound(SoundReady);
	return true;
}

auto LeftClick(const items::ItemInfo& item, uint32_t modifiers) noexcept -> bool {
	if (!Armed()) {
		return false;
	}
	Judged judged;
	const bool ours = modifiers == 0 && item.container == C::Inventory;
	const bool go = ours && item.runtimeId != g_arm.id && JudgeClient(item, &judged) && judged.plan.refusal == odds::Refusal::None;
	const Request request {g_arm.id, g_arm.code, item.runtimeId, item.code, item.x, item.y};
	g_arm = {};
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (!go || g_inventory->getLocalPlayer(g_context, &player) != inv::Result::Success || !CursorEmpty(player)) {
		return ours;  // a refused item stays where it is, not on the cursor
	}
	if (CurrentRole() == Role::Guest) {
		if (SendToHost(request)) {
			g_ui.sound(SoundUse);  // the host has no sound of its own for a guest
		}
	} else if (CurrentRole() == Role::Host && g_localBusy.exchange(Session()) != Session()) {
		g_local = request;
		g_localPlayer = player;
		if (g_threads->runOnGameThread(g_context, RunLocal, reinterpret_cast<void*>(Session())) != D2RL::Threads::Result::Success) {
			g_localBusy = 0;
		}
	}
	return true;
}

}  // namespace hotkeys::shard

namespace {

sigscan::Entry* const Uses[] = {&d2r::sig::ItemIsType, &d2r::sig::ItemQuality, &d2r::sig::ItemIsEthereal, &d2r::sig::ItemHasSockets,
                                &d2r::sig::ItemRecord, &d2r::sig::ClientFindUnit, &d2r::sig::UnitInventory, &d2r::sig::InventoryFirstItem};
parts::PartReg g_part(32, "shardcorrupt", hotkeys::shard::Install, Uses);  // after hotkeys (30): it reads what that found
parts::CountersReg g_counters(35, hotkeys::shard::Counters);

}  // namespace
