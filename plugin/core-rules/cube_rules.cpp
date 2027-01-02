// PD2's corruption in one press (ProjectDiablo.dll 0x366f40; docs/research/items/ir6-cube-rules.md). A corruption takes two
// rows: a roll row gives the item a hidden `corruptor` value and hands the Worldstone Shard back, then an outcome row
// (op 16 on that value) applies the corruption and takes the shard. PD2 runs the cube again right after a roll row,
// so both fire in one press. D2R runs one row per press; this hook on the executor runs the search and the executor
// once more after a roll row, under PD2's gate (0x364960): the cube holds a Worldstone Shard (`wss ` or `cwss`) and
// none of them is corrupted.
//
// PD2 tags the roll rows with its `ladder` column (2), which the merge cuts. They are the rows whose output carries a
// `corruptnum` mod with a range (1-1000 or 1-3000): exactly PD2's 24 tagged rows, checked against PD2's cubemain.
//
// PD2's Demonic Cube reroll (op 31, 0x3669b0) remakes a unique or set item from its own row and takes one Demonic Cube
// off the stack. On an op-31 row this hook does that through the PluginSDK instead of D2R's executor (RerollItem,
// item/reroll.h, which needs no cube press): the new item is made on the old one's base, row, item level, sockets,
// ethereal and identified state, quantity and durability, gets the stats PD2 keeps (plugin/common/cube_reroll.h,
// BRODIABLO/Diablo#1492) and the socketed items, and only then does one item transaction take one Demonic Cube and the
// old item. Any step that fails puts the socketed items back and destroys the new item. D2R's own
// once-per-game rule is skipped (AllowDuplicateUnique), as PD2's 0x103841d0 does. The executor is the hook point only
// because the SDK has no cube event. The SDK refuses item changes inside it (Busy) and names the local player only on
// the UI thread, so we keep that handle at LocalPlayerReady and resolve guest handles on the next game update.
//
// The merge ships the op-31 rows switched off, so D2R never runs them itself; a table edit listener switches them on as
// the tables load, and only when its hook and the SDK services are in.
//
// pd2rX (BRODIABLO/Diablo#1360): op 32 is a splash ladder upgrade, `param` the tier it gives. The hook never runs D2R's
// own row. At the tier below and the tier's level (plugin/common/splash_ladder.h) a game-thread job writes the tier and
// takes the row's inputs in one item transaction with no output; otherwise nothing runs. The rows ship switched off
// and are switched on as the op-31 rows are, so without this plugin they never run.
#include "cube_rules.h"
#include "part_registry.h"
#include "cube_stacks.h"
#include "cube_leftover.h"
#include "cube_recipes.h"
#include "cube_reroll.h"
#include "demonic_reroll.h"
#include "rare_bonus.h"
#include "item/reroll.h"
#include "splash_cube/row_switch.h"
#include "splash_cube/splash_cube.h"
#include "splash_ladder.h"

#include "pd2_engine.h"
#include "socket_rules.h"
#include "log.h"
#include "property_ids.h"

#include <D2RLPlugin/game_rules.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/plugin_communication.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/threads.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

constexpr uint32_t StatSockets = 194;    // item_numsockets
constexpr int32_t StatCorrupted = 413;   // merged itemstatcost corrupted (PD2's 360)
constexpr uint32_t CodeShard = 0x20737377, CodeCubeShard = 0x73737763;  // 'wss ', 'cwss'
constexpr uint8_t OpReroll = 31;
constexpr uint32_t CodeDemonicCube = D2RL::Items::MakeItemCode("imrn");
constexpr uint32_t DataFlags = 4;  // 0x300a90 holds four data-table banks
constexpr int OutputMods = 5;

struct SearchResult {
	int32_t row;
	uint8_t found;
};

// The search's out: one {item, int32, int32} entry per output, the executor's last argument
struct MatchOut {
	uint64_t words[6];
};

using ExecutorFn = uint64_t (*)(Game* game, Unit* player, const uint8_t* record, MatchOut* out) noexcept;
using SearchFn = void (*)(SearchResult* result, Game* game, Unit* player, MatchOut* out) noexcept;

ExecutorFn g_executorOriginal = nullptr;
std::atomic<uint32_t> g_rollRows {0};
std::atomic<uint32_t> g_onePress {0};
std::atomic<uint32_t> g_rareBonuses {0};
std::atomic<uint32_t> g_rareMarks {0};  // shard rares that got no bonus
std::atomic<uint32_t> g_rerolls {0};
const D2RL::PluginContext* g_context = nullptr;
const D2RL::DataTableService* g_tables = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
const D2RL::GameRuleService* g_rules = nullptr;
bool g_rerollReady = false;  // the hook and every service the reroll needs are in
const D2RL::StatService* g_stats = nullptr;
bool g_upgradeReady = false;  // the splash upgrades have the session and stat services
std::atomic<uint32_t> g_upgrades {0};
std::atomic<uint32_t> g_upgradeRefusals {0};

// Calls `visit(item)` for each item in the player's cube until it returns false. Native, because it runs inside the
// executor on the pressing player's unit, and the SDK names only the local player, on the UI thread.
template <class Visit>
auto ForCubeItems(Unit* player, Visit visit) noexcept -> void {
	using namespace d2r::rva;
	void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(player, __FILE__, __LINE__);
	if (inventory == nullptr) {
		return;
	}
	const auto next = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::InventoryNextItem);
	for (Unit* item = d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::InventoryFirstItem)(inventory); item != nullptr;
	     item = next(item)) {
		if (d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemPage)(item) == CubePageCube && !visit(item)) {
			return;
		}
	}
}

auto IsRollRow(const uint8_t* record) noexcept -> bool {
	using namespace d2r::rva;
	for (int m = 0; m < OutputMods; ++m) {
		const uint8_t* mod = record + CubeOutMods + m * CubeModSize;
		const int32_t prop = At<int32_t>(mod, 0);
		if (prop == -1) {
			return false;
		}
		static const int32_t propCorruptNum = propids::Resolve("corruptnum");  // by code (#1371); -1 never matches here
		if (prop == propCorruptNum && At<int16_t>(mod, 6) != At<int16_t>(mod, 8)) {
			return true;
		}
	}
	return false;
}

// PD2's 0x364960: a Worldstone Shard is in the cube and none in it is corrupted.
auto ShardReady(Unit* player) noexcept -> bool {
	bool shard = false, corrupted = false;
	ForCubeItems(player, [&](Unit* item) noexcept {
		const uint32_t code = d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::ItemCode)(item);
		if (code == CodeShard || code == CodeCubeShard) {
			shard = true;
			corrupted = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(item, StatCorrupted, 0) != 0;
		}
		return !corrupted;
	});
	return shard && !corrupted;
}

namespace items = D2RL::Items;

struct CubeScan {
	items::ItemInfo target {};
	items::ItemInfo cubes {};
	pd2::reroll::Inputs inputs {};
};

auto ScanCube(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	auto* scan = static_cast<CubeScan*>(user);
	scan->inputs.Add(item->code == CodeDemonicCube, item->runtimeId, item->quantity);
	if (item->code == CodeDemonicCube) {
		scan->cubes = *item;
	} else if (item->quality == items::Quality::Set || item->quality == items::Quality::Unique) {
		scan->target = *item;
	}
	return D2RL::Inventory::IterationAction::Continue;
}

// The SDK refuses a quantity on an item that does not stack (InvalidArgument), and ItemInfo gives such an item
// quantity 1, the same as a stack of one.
auto Stacks(const items::ItemInfo& item) noexcept -> bool {
	uint32_t maximum = 0;
	return g_rules->getTotalMaxStack(g_context, item.handle, &maximum) == D2RL::GameRules::Result::Success && maximum > 1;
}

// The old item as a new roll of the same row: everything PD2's 0x3669b0 carries over (top of file).
auto RerollSpec(const items::ItemInfo& old) noexcept -> items::ItemCreateSpec {
	// The flag is for Unique rows only; set items have no once-per-game rule.
	return {.structSize = items::ItemCreateSpecSize,
	        .flags = old.quality == items::Quality::Unique ? items::ItemCreateFlagBit(items::ItemCreateFlag::AllowDuplicateUnique) : 0,
	        .code = old.code,
	        .quality = old.quality,
	        .qualityRecordId = static_cast<uint32_t>(old.qualityRecordId),
	        .itemLevel = old.itemLevel,
	        .seedMode = items::SeedMode::Random,
	        .quantity = Stacks(old) ? static_cast<uint32_t>(old.quantity) : items::DefaultValue,
	        .durability = items::DefaultValue,  // WriteBase writes it: the SDK refuses one above the fresh maximum
	        .socketCount = old.socketCount,
	        .stateFlags = old.stateFlags & items::AllItemStates,
	        .destination = {.structSize = items::ItemDestinationSize,
	                        .container = old.container,
	                        .placement = items::Placement::Automatic}};
}

// The old item's socketed items move to the new one, as PD2's 0x3669b0 moves them. Native: the SDK's socket policies
// only refuse or destroy them, and has no move for them. The item pointers come from editNativeItem.
constexpr int MaxSocketed = 6;
// The widest `sock` range in the tables has 3 values, so 32 misses in a row come about once in 400,000 presses.
// SocketsToMake asks only for a count the row can roll; the old item's own count is written once the item is made.
constexpr int MaxSocketRolls = 32;

struct Socketed {
	Unit* items[MaxSocketed] {};
	int count = 0;
	bool ok = false;
};

// Takes them out (inventory and stat list); takes none when there are more than MaxSocketed.
void TakeSocketed(const D2RL::PluginContext*, D2RL::Native::Unit* native, void* user) noexcept {
	using namespace d2r::rva;
	auto& taken = *static_cast<Socketed*>(user);
	auto* item = reinterpret_cast<Unit*>(native);
	if (void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(item, __FILE__, __LINE__)) {
		const auto next = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::InventoryNextItem);
		for (Unit* s = d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::InventoryFirstItem)(inventory); s != nullptr; s = next(s)) {
			if (taken.count == MaxSocketed) {
				return;
			}
			taken.items[taken.count++] = s;
		}
	}
	for (int i = 0; i < taken.count; ++i) {
		d2r::Engine<void (*)(Unit*, Unit*) noexcept>(d2r::sig::StatListUnlink)(nullptr, taken.items[i]);
		d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::InventoryRemove)(taken.items[i]);
	}
	taken.ok = true;
}

// Counts them natively: ItemInfo.socketedItemCount reads 0 for the ones PutSocketed places (#2770) and for a reloaded
// runeword (toolkit knowledge/runeword-stat-list.md), so a second press would destroy them with the old item.
void CountSocketed(const D2RL::PluginContext*, D2RL::Native::Unit* native, void* user) noexcept {
	using namespace d2r::rva;
	auto& count = *static_cast<int*>(user);
	if (void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(reinterpret_cast<Unit*>(native), __FILE__, __LINE__)) {
		const auto next = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::InventoryNextItem);
		for (Unit* s = d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::InventoryFirstItem)(inventory); s != nullptr; s = next(s)) {
			++count;
		}
	}
}

struct Recipient {
	Game* game;
	Unit* player;
};

void Send(Recipient to, Unit* item, uint32_t itemFlags, uint32_t commandFlags) noexcept {
	using namespace d2r::rva;
	d2r::Engine<void (*)(Game*, Unit*, Unit*, uint32_t, uint32_t, int32_t, uint8_t, uint8_t, uint32_t) noexcept>(d2r::sig::SendItem)(
		to.game, to.player, item, itemFlags, commandFlags, At<int32_t>(item, UnitMode),
		d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemPage)(item), d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemStorePage)(item),
		d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::UnitPackedXY)(item));
}

// D2RLoader does not publish changes made through editNativeItem
void SendAgain(const D2RL::PluginContext*, D2RL::Native::Unit* native, void* user) noexcept {
	Send(*static_cast<Recipient*>(user), reinterpret_cast<Unit*>(native), 1, 0);
}

struct PutBack {
	const Socketed* taken;
	Recipient to;  // the client saw them leave (the new item); a put-back into the old item tells it nothing
	int placed = 0;
	Socketed rest;  // the ones the parent refused, in order
};

// Into the parent's sockets in their old order, as 0x46eb00 places them, with its SocketFillerMods step (pd2_engine.h):
// the take-out's InventoryRemove leaves a gem or rune without its magic list (#2689; freed on loader 1.4), so its gems.txt
// mods are applied again (#2312). A jewel keeps its own list; the same call only links it. Through #450's hook, so the
// filler is marked compact and the next save and load apply its mods once.
void PutSocketed(const D2RL::PluginContext*, D2RL::Native::Unit* native, void* user) noexcept {
	using namespace d2r::rva;
	auto& put = *static_cast<PutBack*>(user);
	auto* parent = reinterpret_cast<Unit*>(native);
	const auto inventoryOf = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory);
	if (inventoryOf(parent, __FILE__, __LINE__) == nullptr) {
		d2r::Engine<void (*)(Unit*) noexcept>(d2r::sig::CreateInventory)(parent);
	}
	void* inventory = inventoryOf(parent, __FILE__, __LINE__);
	for (int i = 0; i < put.taken->count; ++i) {
		Unit* s = put.taken->items[i];
		if (inventory == nullptr || d2r::Engine<int32_t (*)(void*, Unit*, int32_t) noexcept>(d2r::sig::PlaceInSocket)(inventory, s, 1) == 0) {
			put.rest.items[put.rest.count++] = s;
			continue;
		}
		d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetObjectMode)(s, ItemModeSocketed);
		d2r::Engine<void (*)(Unit*, uint8_t) noexcept>(d2r::sig::SetItemStorePage)(s, 0);
		d2r::Engine<void (*)(Unit*, uint8_t) noexcept>(d2r::sig::SetItemPage)(s, 0xff);
		d2r::Engine<void (*)(uint8_t, Unit*, Unit*, int32_t) noexcept>(d2r::sig::SocketFillerMods)(
			d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::UnitDataFlag)(parent), s, parent, 0);
		++put.placed;
		MarkSocketedCompact(s);  // the hook may be off (bytes differ); gems socketed before #450 still need the flag
		if (put.to.player != nullptr) {
			Send(put.to, s, 0, 2);
		}
	}
	if (put.to.player != nullptr) {
		Send(put.to, parent, 1, 0);
	}
}

// Returns the ones the parent did not take: all of them when the SDK refuses the edit.
auto Put(D2RL::ItemHandle parent, const Socketed& taken, Recipient to) noexcept -> Socketed {
	PutBack put {.taken = &taken, .to = to};
	if (taken.count > 0 && g_items->editNativeItem(g_context, parent, PutSocketed, &put) != items::Result::Success) {
		return taken;
	}
	return put.rest;
}

// Tried again while the SDK refuses a socket count the row's own `sock` range missed: a row with a range rolls it, and
// the SDK refuses an exact count that roll missed (Unsupported, #2769; editItem cannot change it either). A refused try
// makes nothing, so each one rolls anew.
auto Create(D2RL::PlayerHandle player, const items::ItemCreateSpec& spec, D2RL::ItemHandle& made) noexcept -> items::Result {
	items::Result status;
	int tries = 0;
	do {
		status = g_items->createItem(g_context, player, &spec, &made);
	} while (status == items::Result::Unsupported && spec.socketCount > 0 && ++tries < MaxSocketRolls);
	if (status == items::Result::Unsupported && tries == MaxSocketRolls) {
		plog::Info("reroll: refused, the row did not roll %u sockets in %d tries", spec.socketCount, MaxSocketRolls);
	}
	return status;
}

// The ground holds the new item of a full Cube and inventory until it is paid. Not for an item with filled sockets (the
// client is sent those as they move), nor for one in the stash, which pickUpGroundItem cannot fill. Never the cursor: the
// game asserted at Save and Exit after items were made there (Inventory.cpp:485, BRODIABLO/Diablo#657).
auto GroundHelps(const items::ItemInfo& old, int socketed) noexcept -> bool {
	return socketed == 0 && (old.container == items::ItemContainer::Cube || old.container == items::ItemContainer::Inventory) &&
	       D2RL::HasItemServiceField(g_items, D2RL::ItemServiceGroundPickupFieldEnd);
}

// In the old item's container, else in the inventory, else at the player's feet when `ground`
auto Stage(D2RL::PlayerHandle player, items::ItemCreateSpec& spec, bool ground, D2RL::ItemHandle& made) noexcept -> items::Result {
	items::Result status = Create(player, spec, made);
	for (const auto next : {items::ItemContainer::Inventory, items::ItemContainer::Ground}) {
		if (status == items::Result::Success || status == items::Result::Unsupported ||
		    (next == items::ItemContainer::Ground && !ground)) {
			break;
		}
		if (spec.destination.container != next) {
			spec.destination.container = next;
			status = Create(player, spec, made);
		}
	}
	return status;
}

namespace rr = pd2::reroll;

struct BaseAccess {
	rr::BaseStats values {};
	rr::BaseStats has {};  // what the item has now, for a write
	bool ok = false;
};

void ReadBase(const D2RL::PluginContext* context, D2RL::Native::Unit* native, void* user) noexcept {
	auto& out = *static_cast<BaseAccess*>(user);
	const auto read = [&](uint32_t stat, int32_t& value) noexcept {
		return g_stats->readUnitStat(context, native, stat, 0, D2RL::Stats::ValueKind::Base, &value) == D2RL::Stats::Result::Success;
	};
	out.ok = read(rr::StatDefense, out.values.defense) && read(rr::StatMaxDurability, out.values.maxDurability) &&
	         read(rr::StatDurability, out.values.durability);
}

// The maximum before the current value, which the game holds to it. Absolute: the fresh roll is replaced. A value the item
// already has is not written, so a ring gets no durability entry.
void WriteBase(const D2RL::PluginContext* context, D2RL::Native::Unit* native, void* user) noexcept {
	auto& in = *static_cast<BaseAccess*>(user);
	const auto write = [&](uint32_t stat, int32_t value, int32_t has) noexcept {
		return value == has || g_stats->setUnitStat(context, native, stat, 0, value) == D2RL::Stats::Result::Success;
	};
	in.ok = write(rr::StatDefense, in.values.defense, in.has.defense) &&
	        write(rr::StatMaxDurability, in.values.maxDurability, in.has.maxDurability) &&
	        write(rr::StatDurability, in.values.durability, in.has.durability);
}

auto BaseOf(D2RL::ItemHandle item, rr::BaseStats& out) noexcept -> bool {
	BaseAccess access;
	if (g_items->editNativeItem(g_context, item, ReadBase, &access) != items::Result::Success || !access.ok) {
		return false;
	}
	out = access.values;
	return true;
}

// The item's own magic lists, without its socketed items (ItemDetails), so a Zod or a jewel is never counted as the item's
auto OwnOf(D2RL::ItemHandle item, rr::OwnStats& out) noexcept -> bool {
	constexpr uint32_t MaxStats = 256;
	items::ItemStatValue stats[MaxStats];
	items::ItemDetails details {.structSize = items::ItemDetailsSize};
	if (g_items->getItemDetails(g_context, item, &details, stats, MaxStats) != items::Result::Success) {
		return false;
	}
	out = {};
	for (uint32_t i = 0; i < details.statCount; ++i) {
		out.Add(stats[i].statId, stats[i].value);
	}
	return true;
}

auto CountBonuses(D2RL::ItemHandle item, uint32_t& out) noexcept -> bool {
	constexpr uint32_t MaxStats = 256;
	items::ItemStatValue stats[MaxStats];
	items::ItemDetails details {.structSize = items::ItemDetailsSize};
	if (g_items->getItemDetails(g_context, item, &details, stats, MaxStats) != items::Result::Success) {
		return false;
	}
	out = details.statCount;
	return true;
}

auto IdentityOf(const items::ItemInfo& item) noexcept -> rr::Identity {
	return {static_cast<uint32_t>(item.quality), static_cast<uint32_t>(item.qualityRecordId), item.code, item.socketCount};
}

// The kept stats that belong on the saved magic list, as properties of the new item. False when a code is missing.
auto KeptProperties(const rr::OwnStats& missing, items::PropertySpec (&out)[3], uint32_t& count) noexcept -> bool {
	static const int32_t requirements = propids::Resolve("ease"), indestructible = propids::Resolve("indestruct"),
	                     shiny = propids::Resolve("shiny-appearance");
	count = 0;
	const auto add = [&](int32_t property, int32_t value) noexcept {
		if (value == 0) {
			return true;
		}
		if (property >= 0) {
			out[count++] = items::MakeExactProperty(static_cast<uint32_t>(property), value);
		}
		return property >= 0;
	};
	return add(requirements, missing.requirements) && add(indestructible, missing.indestructible) && add(shiny, missing.shiny);
}

// The old item's own uniqueitems or setitems record, and a unique row that makes a blank on its base
struct RowFacts {
	uint32_t code = 0;  // the row's own base
	rr::SocketRange sockets {};
	bool bonuses = false;  // it gives any beside sockets
	int32_t blank = -1;
};

// The same offsets in both tables (0x3d3670 reads them): the base code, a unique's flags, then the properties, 16 bytes each
constexpr uint32_t RowCode = 0x28, RowFlags = 0x2c, RowMods = 0x98, RowModSize = 16;
constexpr int UniqueMods = 12, SetMods = 9;

auto ReadRow(Game* game, const items::ItemInfo& old, RowFacts& out) noexcept -> bool {
	namespace dt = D2RL::DataTables;
	static const int32_t socketProperty = propids::Resolve("sock");
	const auto bank = static_cast<dt::Bank>(d2r::DataFlag(game));
	const bool set = old.quality == items::Quality::Set;
	const uint32_t mods = set ? SetMods : UniqueMods;
	dt::TableView own {.structSize = dt::TableViewSize}, uniques {.structSize = dt::TableViewSize};
	if (old.qualityRecordId < 0 ||
	    g_tables->getTable(g_context, bank, set ? dt::TableId::SetItems : dt::TableId::UniqueItems, &own) != dt::Result::Success ||
	    g_tables->getTable(g_context, bank, dt::TableId::UniqueItems, &uniques) != dt::Result::Success ||
	    static_cast<uint32_t>(old.qualityRecordId) >= own.rowCount || own.rowSize < RowMods + mods * RowModSize ||
	    uniques.rowSize < RowMods) {
		return false;
	}
	const auto* row = static_cast<const uint8_t*>(own.rows) + static_cast<size_t>(old.qualityRecordId) * own.rowSize;
	out.code = At<uint32_t>(row, RowCode);
	for (uint32_t i = 0; i < mods; ++i) {
		const uint8_t* mod = row + RowMods + i * RowModSize;
		const int32_t property = At<int16_t>(mod, 0);
		if (property < 0) {
			continue;
		}
		if (property == socketProperty) {
			const int32_t fixed = At<int32_t>(mod, 4);
			out.sockets = fixed > 0 ? rr::SocketRange {fixed, fixed} : rr::SocketRange {At<int32_t>(mod, 8), At<int32_t>(mod, 12)};
		} else {
			out.bonuses = true;
		}
	}
	const auto* unique = static_cast<const uint8_t*>(uniques.rows);
	for (uint32_t i = 0; i < uniques.rowCount && out.blank < 0; ++i, unique += uniques.rowSize) {
		if (rr::MakesBlank(At<uint8_t>(unique, RowFlags), At<uint32_t>(unique, RowCode), old.code)) {
			out.blank = static_cast<int32_t>(i);
		}
	}
	return true;
}

struct RowFill {
	const items::ItemInfo* old;
	bool putOn;
	bool ok = false;
};

// What the SDK cannot make: the item's own row on another base, one set item of several on a base, more sockets than the row
// rolls (PluginSDK 0.6.0, BRODIABLO/Diablo#1890). The bonuses go on with the call both of D2R's makers end in (the unique one
// 0x443910, the set one 0x58c2f0), so they roll as on a drop.
void FillRow(const D2RL::PluginContext* context, D2RL::Native::Unit* native, void* user) noexcept {
	auto& fill = *static_cast<RowFill*>(user);
	auto* item = reinterpret_cast<Unit*>(native);
	const items::ItemInfo& old = *fill.old;
	if (fill.putOn) {
		const bool set = old.quality == items::Quality::Set;
		d2r::Engine<void (*)(Unit*, uint32_t) noexcept>(d2r::sig::SetItemQuality)(item, static_cast<uint32_t>(old.quality));
		d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetItemRow)(item, old.qualityRecordId);
		// Every random bonus moves the item's seed, and the SDK's handle then no longer names this item (StaleHandle, seen in
		// game: the item could be neither read nor destroyed). The seed goes back once the bonuses are on.
		uint32_t* seed = d2r::Engine<uint32_t* (*)(Unit*) noexcept>(d2r::sig::ItemSeed)(item);
		if (seed == nullptr) {
			return;
		}
		const uint32_t before[2] {seed[0], seed[1]};
		d2r::Engine<void (*)(int32_t, void*, Unit*, void*, int32_t, int32_t) noexcept>(d2r::sig::PutRowBonuses)(set ? 4 : 3, nullptr, item, nullptr, 0, 0);
		seed[0] = before[0];
		seed[1] = before[1];
		d2r::Engine<void (*)(Unit*, uint32_t, int32_t) noexcept>(d2r::sig::SetItemFlag)(
			item, items::ItemFlagIdentified, (old.stateFlags & items::ItemStateIdentified) != 0 ? 1 : 0);
	}
	// Its result is not the proof: it may not report success for a count the item already has. SameItem reads the sockets back.
	if (old.socketCount > 0) {
		(void)g_stats->setUnitStat(context, native, StatSockets, 0, static_cast<int32_t>(old.socketCount));
	}
	fill.ok = true;
}

// The new item with every kept stat on it, beside the untouched old one; InvalidItemHandle when that fails.
auto MakeKept(Recipient to, D2RL::PlayerHandle player, const items::ItemInfo& old, bool ground) noexcept -> D2RL::ItemHandle {
	rr::BaseStats oldBase, base;
	rr::OwnStats oldOwn, own;
	items::ItemInfo fresh {.structSize = items::ItemInfoSize};
	if (!BaseOf(old.handle, oldBase) || !OwnOf(old.handle, oldOwn)) {
		plog::Info("reroll: refused, could not read the old item's stats");
		return D2RL::InvalidItemHandle;
	}
	RowFacts row;
	if (!ReadRow(to.game, old, row)) {
		plog::Info("reroll: refused, could not read the item's own row");
		return D2RL::InvalidItemHandle;
	}
	const bool putOn = rr::NeedsRowPutOn(old.quality == items::Quality::Set, row.code, old.code);
	if (putOn && (row.blank < 0 || d2r::sig::SetItemQuality.state != sigscan::State::Ok ||
	              d2r::sig::SetItemRow.state != sigscan::State::Ok || d2r::sig::PutRowBonuses.state != sigscan::State::Ok)) {
		plog::Warn("reroll: refused, the game's own row functions were not found");
		return D2RL::InvalidItemHandle;
	}
	items::ItemCreateSpec spec = RerollSpec(old);
	spec.socketCount = static_cast<uint32_t>(rr::SocketsToMake(static_cast<int32_t>(old.socketCount), putOn ? rr::SocketRange {} : row.sockets));
	if (putOn) {  // unidentified until it is the player's item, so no blank is ever counted as found
		spec.quality = items::Quality::Unique;
		spec.qualityRecordId = static_cast<uint32_t>(row.blank);
		spec.flags = items::ItemCreateFlagBit(items::ItemCreateFlag::AllowDuplicateUnique);
		spec.stateFlags &= ~items::ItemStateIdentified;
	}
	D2RL::ItemHandle made = D2RL::InvalidItemHandle;
	const auto drop = [&](const char* why) noexcept {
		const items::Result gone = g_items->destroyItem(g_context, player, made, items::SocketedItemPolicy::RejectIfNotEmpty);
		plog::Warn("reroll: refused, %s; the old item is unchanged", why);
		if (gone != items::Result::Success) {
			plog::Warn("reroll: the unfinished new item could not be removed (%u)", static_cast<uint32_t>(gone));
		}
		return D2RL::InvalidItemHandle;
	};
	const auto stage = [&]() noexcept {
		const items::Result status = Stage(player, spec, ground, made);
		if (status != items::Result::Success) {
			plog::Info("reroll: refused (%u), %s", static_cast<uint32_t>(status),
			           status == items::Result::Unsupported ? "the game cannot make this item" : "no room for the new item?");
			return false;
		}
		RowFill fill {.old = &old, .putOn = putOn};
		if (g_items->editNativeItem(g_context, made, FillRow, &fill) != items::Result::Success || !fill.ok) {
			drop("could not put the row's bonuses on the new item");
			return false;
		}
		return true;
	};
	if (!stage()) {
		return D2RL::InvalidItemHandle;
	}
	if (!OwnOf(made, own)) {
		return drop("could not read the new item's stats");
	}
	// Properties are set only as an item is made. The first one shows what the row gives by itself; the second adds the rest.
	const rr::OwnStats missing = rr::Missing(oldOwn, own);
	items::PropertySpec properties[3];
	uint32_t count = 0;
	if (!KeptProperties(missing, properties, count)) {
		return drop("properties.txt has no row for a kept stat");
	}
	if (count > 0) {
		if (g_items->destroyItem(g_context, player, made, items::SocketedItemPolicy::RejectIfNotEmpty) != items::Result::Success) {
			return drop("could not make the item again");
		}
		spec.propertyCount = count;
		spec.properties = properties;
		if (!stage()) {
			return D2RL::InvalidItemHandle;
		}
	}
	const rr::OwnStats wantOwn {own.requirements + missing.requirements, own.indestructible + missing.indestructible,
	                            own.shiny + missing.shiny};
	if (!OwnOf(made, own) || own != wantOwn || !BaseOf(made, base) ||
	    g_items->getItemInfo(g_context, made, &fresh) != items::Result::Success) {
		return drop("the new item did not take the kept stats");
	}
	// The last look before anything is paid: an item without its bonuses is never swapped in (BRODIABLO/Diablo#1890)
	uint32_t bonuses = 0;
	if (!CountBonuses(made, bonuses) || !rr::SameItem(IdentityOf(old), IdentityOf(fresh), row.bonuses, bonuses, count)) {
		plog::Warn("reroll: made quality %u row %d base %08x sockets %u bonuses %u, wanted quality %u row %d base %08x sockets %u",
		           static_cast<uint32_t>(fresh.quality), fresh.qualityRecordId, fresh.code, fresh.socketCount, bonuses,
		           static_cast<uint32_t>(old.quality), old.qualityRecordId, old.code, old.socketCount);
		return drop("the new item is not the same item with its bonuses");
	}
	BaseAccess write {.values = rr::KeptBase(oldBase, base, fresh.maximumDurability), .has = base};
	if (g_items->editNativeItem(g_context, made, WriteBase, &write) != items::Result::Success || !write.ok ||
	    !BaseOf(made, base) || base != write.values) {
		return drop("the new item did not take the kept base stats");
	}
	if (fresh.container != items::ItemContainer::Ground) {  // from the ground it is sent once it is in place
		g_items->editNativeItem(g_context, made, SendAgain, &to);
	}
	plog::Info("reroll: kept defense %d, durability %d of %d, requirements %d%%, indestructible %d, shiny %d", base.defense,
	           base.durability, base.maxDurability, own.requirements, own.indestructible, own.shiny);
	return made;
}

// Socketed items go back into the old item in their old order, and the new item goes. The client saw them move, so it is
// told again.
void Undo(Recipient to, D2RL::PlayerHandle player, D2RL::ItemHandle old, D2RL::ItemHandle made, const Socketed& taken) noexcept {
	Socketed again;
	if (taken.count > 0) {
		g_items->editNativeItem(g_context, made, TakeSocketed, &again);
		if (const Socketed lost = Put(old, taken, to); lost.count > 0) {
			plog::Warn("reroll: the old item did not take back %d of %d socketed items", lost.count, taken.count);
		}
	}
	g_items->destroyItem(g_context, player, made, items::SocketedItemPolicy::RejectIfNotEmpty);
}

// From the ground into the old item's place. Same game-thread job as its creation, so nobody else can pick it up first.
auto PickUp(Recipient to, D2RL::PlayerHandle player, D2RL::ItemHandle item, const items::ItemInfo& old) noexcept -> items::Result {
	const items::GroundPickupRequest request {.structSize = items::GroundPickupRequestSize,
	                                          .player = player,
	                                          .item = item,
	                                          .placement = items::GroundPickupPlacement::Place,
	                                          .maxDistance = items::MaxGroundPickupDistance,
	                                          .place = {.structSize = items::ItemPlaceSize,
	                                                    .owner = old.owner,
	                                                    .container = old.container,
	                                                    .placement = items::Placement::Exact,
	                                                    .x = static_cast<uint32_t>(old.x),
	                                                    .y = static_cast<uint32_t>(old.y)}};
	items::GroundPickupResult picked {.structSize = items::GroundPickupResultSize};
	const items::Result status = g_items->pickUpGroundItem(g_context, &request, &picked);
	if (status == items::Result::Success) {
		g_items->editNativeItem(g_context, picked.item != D2RL::InvalidItemHandle ? picked.item : item, SendAgain, &to);
	}
	return status;
}

// The new item takes the old one's place, which the payment freed. Refused: it stays where it was made, for the player.
void MoveTo(Recipient to, D2RL::PlayerHandle player, D2RL::ItemHandle item, const items::ItemInfo& old) noexcept {
	const items::ExistingItemOperation move {.structSize = items::ExistingItemOperationSize,
	                                         .kind = items::ExistingItemOperationKind::Move,
	                                         .item = item,
	                                         .move = {.destination = {.structSize = items::ItemDestinationSize,
	                                                                  .container = old.container,
	                                                                  .placement = items::Placement::Exact,
	                                                                  .x = static_cast<uint32_t>(old.x),
	                                                                  .y = static_cast<uint32_t>(old.y)}}};
	const items::ExistingItemTransaction into {.structSize = items::ExistingItemTransactionSize,
	                                           .player = player,
	                                           .operationCount = 1,
	                                           .operations = &move};
	items::ExistingItemTransactionResult moved {.structSize = items::ExistingItemTransactionResultSize};
	items::ItemInfo at {.structSize = items::ItemInfoSize};
	const bool ground = g_items->getItemInfo(g_context, item, &at) == items::Result::Success && at.container == items::ItemContainer::Ground;
	const items::Result status = ground ? PickUp(to, player, item, old) : g_items->executeExistingItemTransaction(g_context, &into, &moved);
	if (status != items::Result::Success) {
		plog::Warn("reroll: paid, but the new item stays %s (%u)", ground ? "on the ground" : "where it was made", static_cast<uint32_t>(status));
	}
}

}  // namespace

// Nothing is paid and the old item stays whole until the new one is complete (item/reroll.h).
auto RerollItem(Game* game, Unit* presser, D2RL::PlayerHandle player, D2RL::ItemHandle item, D2RL::ItemHandle cubes) noexcept -> bool {
	const Recipient to {game, presser};
	items::ItemInfo old {.structSize = items::ItemInfoSize}, stack {.structSize = items::ItemInfoSize};
	int socketed = 0;
	if (!g_rerollReady || g_items->getItemInfo(g_context, item, &old) != items::Result::Success ||
	    g_items->getItemInfo(g_context, cubes, &stack) != items::Result::Success || stack.code != CodeDemonicCube ||
	    (old.quality != items::Quality::Set && old.quality != items::Quality::Unique)) {
		return false;
	}
	if (g_items->editNativeItem(g_context, item, CountSocketed, &socketed) != items::Result::Success) {
		plog::Info("reroll: refused, could not read the socketed items");
		return false;
	}
	if (socketed > MaxSocketed) {
		plog::Info("reroll: refused, %d socketed items (more than %d)", socketed, MaxSocketed);
		return false;
	}
	const D2RL::ItemHandle made = MakeKept(to, player, old, GroundHelps(old, socketed));
	if (made == D2RL::InvalidItemHandle) {
		return false;
	}
	Socketed taken;
	if (socketed > 0) {
		if (g_items->editNativeItem(g_context, item, TakeSocketed, &taken) != items::Result::Success || !taken.ok) {
			plog::Warn("reroll: refused, could not take out the socketed items; the old item is unchanged");
			Undo(to, player, item, made, {});
			return false;
		}
		if (const Socketed rest = Put(made, taken, to); rest.count > 0) {
			plog::Warn("reroll: refused, the new item did not take %d of %d socketed items; the old item keeps them", rest.count, taken.count);
			Undo(to, player, item, made, taken);
			return false;
		}
	}
	const items::TransactionInput inputs[] {
		// The whole stack (ItemInfo gives 1 for an item that does not stack): a quantity below it only debits the old one.
		{.item = item, .quantity = static_cast<uint32_t>(old.quantity), .socketedItemPolicy = items::SocketedItemPolicy::RejectIfNotEmpty},
		{.item = cubes, .quantity = 1, .socketedItemPolicy = items::SocketedItemPolicy::RejectIfNotEmpty}};
	const items::Transaction pay {.structSize = items::TransactionSize, .player = player, .inputCount = 2, .inputs = inputs};
	items::TransactionResult paid {.structSize = items::TransactionResultSize};
	if (const items::Result status = g_items->executeTransaction(g_context, &pay, &paid); status != items::Result::Success) {
		plog::Warn("reroll: refused (%u), the old item and the Demonic Cube could not be taken", static_cast<uint32_t>(status));
		Undo(to, player, item, made, taken);
		return false;
	}
	MoveTo(to, player, made, old);
	++g_rerolls;
	plog::Info("reroll: done, %d socketed items moved", taken.count);
	return true;
}

namespace {

namespace cl = pd2::cubeleftover;

struct Press {
	uint32_t gameId, playerId;
	const uint8_t* record;
	cl::Owner owner;
	pd2::reroll::Inputs inputs;
};

Press g_press {};  // executor and job on the same game thread, never retain native units
cl::Gate g_gate;
std::atomic<D2RL::PlayerHandle> g_local {D2RL::InvalidPlayerHandle};

void OnSession(const D2RL::PluginContext* context, const D2RL::Lifecycle::GameplayEvent* event, void*) noexcept {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	const bool ready = event && event->kind == D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady &&
	                   g_inventory->getLocalPlayer(context, &player) == D2RL::Inventory::Result::Success;
	g_local = ready ? player : D2RL::InvalidPlayerHandle;
	g_gate.Reset();
}

auto NativeInputs(Unit* player) noexcept -> pd2::reroll::Inputs {
	using namespace d2r::rva;
	pd2::reroll::Inputs inputs {};
	ForCubeItems(player, [&](Unit* item) noexcept {
		const bool cube = d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::ItemCode)(item) == CodeDemonicCube;
		const int32_t qty = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(item, StatQuantity, 0);
		inputs.Add(cube, At<uint32_t>(item, UnitIdField), cube || qty > 0 ? qty : 1);
		return inputs.count <= 2;
	});
	return inputs;
}

auto StillMatches(Game* game, Unit* player, const uint8_t* record, MatchOut& out) noexcept -> bool {
	SearchResult result {};
	d2r::Engine<SearchFn>(d2r::sig::CubeRecipeSearch)(&result, game, player, &out);
	return result.found != 0 &&
	       pd2::cuberecipes::Live(g_context, g_tables, d2r::DataFlag(game), result.row) == record;
}

void ApplyReroll(const Press& press, uint32_t ticket) noexcept {
	Game* game = nullptr;
	Unit* unit = CubePresser(press.gameId, press.playerId, game);
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (press.owner == cl::Owner::Local) {
		player = g_local.load();
	} else if (!RemotePlayerHandle(g_context, press.playerId, &player)) {
		return;
	}
	MatchOut out {};
	if (!cl::JobRuns(game != nullptr, unit != nullptr, player != D2RL::InvalidPlayerHandle) ||
	    !press.inputs.Matches(NativeInputs(unit)) || !StillMatches(game, unit, press.record, out)) {
		return;
	}
	CubeScan scan;
	const D2RL::Inventory::ItemFilter filter {.structSize = D2RL::Inventory::ItemFilterSize,
	                                          .containerMask = items::ContainerBit(items::ItemContainer::Cube)};
	if (const auto listed = g_inventory->forEachInventoryItem(g_context, player, &filter, ScanCube, &scan);
	    listed != D2RL::Inventory::Result::Success) {
		plog::Info("reroll: could not read the cube (%u)", static_cast<uint32_t>(listed));
		return;
	}
	const items::ItemInfo& old = scan.target;
	// A client-reported id alone cannot authorize a debit. Both SDK handles must
	// belong to the exact two items in the server presser's cube, even after a reconnect.
	if (!press.inputs.Matches(scan.inputs) || old.handle == D2RL::InvalidItemHandle ||
	    scan.cubes.handle == D2RL::InvalidItemHandle || !g_gate.Live(ticket)) {
		return;
	}
	RerollItem(game, unit, player, old.handle, scan.cubes.handle);
}

void RerollNow(const D2RL::PluginContext*, void* user) noexcept {
	const auto ticket = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(user));
	if (g_gate.Live(ticket)) {
		ApplyReroll(g_press, ticket);
		g_gate.Finish(ticket);
	}
}

// --- The same reroll without a cube press, for core-ui's right click (BRODIABLO/Diablo#1497, demonic_reroll.h) ---

struct InventoryFind {
	uint32_t itemId, cubesId;
	D2RL::ItemHandle item = D2RL::InvalidItemHandle, cubes = D2RL::InvalidItemHandle;
};

auto RerollInInventory(uint32_t playerId, uint32_t itemId, uint32_t cubesId) noexcept -> bool {
	if (!g_rerollReady || !CubeJobLookups() || itemId == cubesId) {
		return false;
	}
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (playerId == CubeLocalPlayerId()) {
		player = g_local.load();
	} else if (!RemotePlayerHandle(g_context, playerId, &player)) {
		player = D2RL::InvalidPlayerHandle;
	}
	if (player == D2RL::InvalidPlayerHandle) {
		plog::Info("reroll: refused, no handle for player %u", playerId);
		return false;
	}
	InventoryFind find {itemId, cubesId};
	const D2RL::Inventory::ItemFilter filter {.structSize = D2RL::Inventory::ItemFilterSize,
	                                          .containerMask = items::ContainerBit(items::ItemContainer::Inventory)};
	const auto visit = [](const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept {
		auto* want = static_cast<InventoryFind*>(user);
		if (item->container == items::ItemContainer::Inventory) {
			if (item->runtimeId == want->itemId) {
				want->item = item->handle;
			} else if (item->runtimeId == want->cubesId) {
				want->cubes = item->handle;
			}
		}
		return D2RL::Inventory::IterationAction::Continue;
	};
	if (g_inventory->forEachInventoryItem(g_context, player, &filter, visit, &find) != D2RL::Inventory::Result::Success ||
	    find.item == D2RL::InvalidItemHandle || find.cubes == D2RL::InvalidItemHandle) {
		plog::Info("reroll: refused, the item or the Demonic Cube is not in player %u's inventory", playerId);
		return false;
	}
	Game* game = nullptr;
	const auto gameOf = [](const D2RL::PluginContext*, D2RL::Native::Unit* native, void* user) noexcept {
		*static_cast<Game**>(user) = At<Game*>(reinterpret_cast<Unit*>(native), d2r::rva::UnitGame);
	};
	if (g_items->editNativeItem(g_context, find.item, gameOf, &game) != items::Result::Success || game == nullptr) {
		return false;
	}
	Unit* unit = d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, 0, playerId);
	return unit != nullptr && RerollItem(game, unit, player, find.item, find.cubes);
}

constexpr pd2rx::reroll::RerollServiceV1 RerollService {.serviceSize = sizeof(pd2rx::reroll::RerollServiceV1),
                                                        .serviceVersion = pd2rx::reroll::ServiceVersion,
                                                        .reroll = RerollInInventory};

auto PublishReroll(const D2RL::PluginContext* context) noexcept -> bool {
	const D2RL::PluginCommunicationService* comms = nullptr;
	const D2RL::PluginCommunication::PublishServiceRequest publish {.structSize = D2RL::PluginCommunication::PublishServiceRequestSize,
	                                                                .name = pd2rx::reroll::ServiceName,
	                                                                .serviceVersion = RerollService.serviceVersion,
	                                                                .tableSize = RerollService.serviceSize,
	                                                                .table = &RerollService};
	return context->QueryService(&comms) == D2RL::ServiceQueryResult::Success &&
	       D2RL::HasPluginCommunicationServiceField(comms, D2RL::PluginCommunicationServiceRequiredSize) &&
	       comms->publishService(context, &publish) == D2RL::PluginCommunication::Result::Success;
}

// The native executor never consumes op 31. Only the deferred host job can pay.
auto Reroll(Game* game, Unit* player, const uint8_t* record) noexcept -> uint64_t {
	if (!g_rerollReady || !CubeJobLookups()) {
		return 0;
	}
	const uint32_t id = At<uint32_t>(player, d2r::rva::UnitIdField);
	const auto owner = cl::OwnerOf(id, CubeLocalPlayerId(), RemotePlayerNamed(id));
	const auto inputs = NativeInputs(player);
	uint32_t ticket = 0;
	if (owner == cl::Owner::Unknown || (owner == cl::Owner::Local && g_local == D2RL::InvalidPlayerHandle) ||
	    !inputs.Valid() || !g_gate.Begin(ticket)) {
		return 0;
	}
	g_press = {At<uint16_t>(game, d2r::rva::GameIdField), id, record, owner, inputs};
	if (g_threads->runOnGameThread(g_context, RerollNow, reinterpret_cast<void*>(static_cast<uintptr_t>(ticket))) !=
	    D2RL::Threads::Result::Success) {
		g_gate.Finish(ticket);
	}
	return 0;
}

// --- Splash ladder upgrades (BRODIABLO/Diablo#1360) ------------------------------------------------------------------

namespace ladder = pd2rx::splash;
namespace sc = pd2rx::splashcube;

constexpr int32_t StatCharacterLevel = 12;

using InputMatchFn = uint64_t (*)(Game* game, void* inventory, const uint8_t* row, int32_t input, MatchOut* out,
                                  int32_t* used) noexcept;

struct Standing {
	int32_t tier, level;
};

auto StandingOf(Unit* player) noexcept -> Standing {
	const auto stat = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat);
	return {stat(player, ladder::TierStat, 0), stat(player, StatCharacterLevel, 0)};
}

// The ladder's gate for this press; a refusal is counted and logged
auto UpgradeAllowed(Standing at, int32_t target) noexcept -> bool {
	const ladder::Upgrade gate = ladder::CanUpgrade(at.tier, at.level, target);
	if (gate == ladder::Upgrade::Allowed) {
		return true;
	}
	++g_upgradeRefusals;
	plog::Info("splash-cube: T%d refused, %s (tier %d, level %d); nothing consumed", target,
	           gate == ladder::Upgrade::WrongTier     ? "wrong tier"
	           : gate == ladder::Upgrade::LevelTooLow ? "level too low"
	                                                  : "no such tier",
	           at.tier, at.level);
	return false;
}

// What the row takes, input by input: the matcher flags the cube items an input matches (cube_stacks' hook flags all
// of them), numbered in the cube's order, and a stack keeps what the input does not need.
auto PlanDebits(Game* game, Unit* player, const uint8_t* record, sc::Debits& debits) noexcept -> bool {
	using namespace d2r::rva;
	void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(player, __FILE__, __LINE__);
	if (inventory == nullptr) {
		return false;
	}
	sc::Stack cube[CubeMatchUsedSlots] {};
	int count = 0;
	ForCubeItems(player, [&](Unit* item) noexcept {
		cube[count] = {At<uint32_t>(item, UnitIdField),
		               d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(item, StatQuantity, 0)};
		return ++count < CubeMatchUsedSlots;
	});
	MatchOut out {};
	int32_t used[CubeMatchUsedSlots] {};
	for (int input = 0; input < 7; ++input) {
		const uint8_t* slot = record + CubeInputs + input * CubeInputSize;
		if ((At<uint16_t>(slot, 0) & 3) == 0) {
			continue;
		}
		int32_t before[CubeMatchUsedSlots];
		std::memcpy(before, used, sizeof(before));
		if (d2r::Engine<InputMatchFn>(d2r::sig::CubeInputMatch)(game, inventory, record, input, &out, used) == 0) {
			return false;
		}
		sc::Stack matched[CubeMatchUsedSlots] {};
		int matches = 0;
		for (int k = 0; k < count; ++k) {
			if (used[k] != 0 && before[k] == 0) {
				matched[matches++] = cube[k];
			}
		}
		const int32_t need = slot[CubeInputQty] != 0 ? slot[CubeInputQty] : 1;
		if (!sc::Take(matched, matches, need, debits)) {
			return false;
		}
	}
	return debits.count > 0;
}

struct DebitScan {
	const sc::Debits* debits;
	items::TransactionInput inputs[sc::MaxDebits] {};
	int found = 0;
};

auto ScanDebits(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	auto* scan = static_cast<DebitScan*>(user);
	for (int i = 0; i < scan->debits->count; ++i) {
		const sc::Debit& debit = scan->debits->item[i];
		if (debit.unitId == item->runtimeId && scan->inputs[i].item == D2RL::InvalidItemHandle) {
			scan->inputs[i] = {.item = item->handle,
			                   .quantity = debit.quantity,
			                   .socketedItemPolicy = items::SocketedItemPolicy::RejectIfNotEmpty};
			++scan->found;
		}
	}
	return D2RL::Inventory::IterationAction::Continue;
}

struct UpgradePress {
	uint32_t gameId, playerId;
	const uint8_t* record;
	cl::Owner owner;
};

UpgradePress g_upgrade {};  // under g_gate, as g_press

// The tier is written first and written back when the transaction is refused, so a press pays only for a tier it got.
void ApplyUpgrade(const UpgradePress& press) noexcept {
	Game* game = nullptr;
	Unit* unit = CubePresser(press.gameId, press.playerId, game);
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (press.owner == cl::Owner::Local) {
		player = g_local.load();
	} else if (!RemotePlayerHandle(g_context, press.playerId, &player)) {
		player = D2RL::InvalidPlayerHandle;
	}
	MatchOut out {};
	sc::Debits debits;
	if (!cl::JobRuns(game != nullptr, unit != nullptr, player != D2RL::InvalidPlayerHandle) ||
	    !StillMatches(game, unit, press.record, out) || !PlanDebits(game, unit, press.record, debits)) {
		plog::Info("splash-cube: player %u's upgrade did not run, the cube changed or the player left; nothing consumed",
		           press.playerId);
		return;
	}
	const int32_t target = At<int32_t>(press.record, d2r::rva::CubeParam);
	const Standing at = StandingOf(unit);
	if (!UpgradeAllowed(at, target)) {
		return;
	}
	DebitScan scan {.debits = &debits};
	const D2RL::Inventory::ItemFilter filter {.structSize = D2RL::Inventory::ItemFilterSize,
	                                          .containerMask = items::ContainerBit(items::ItemContainer::Cube)};
	if (g_inventory->forEachInventoryItem(g_context, player, &filter, ScanDebits, &scan) != D2RL::Inventory::Result::Success ||
	    scan.found != debits.count) {
		plog::Info("splash-cube: could not read the cube (%d of %d items); nothing consumed", scan.found, debits.count);
		return;
	}
	const auto set = g_stats->setUnitStat(g_context, reinterpret_cast<D2RL::Native::Unit*>(unit), ladder::TierStat, 0, target);
	if (set != D2RL::Stats::Result::Success) {
		plog::Warn("splash-cube: could not write the tier (%u); nothing consumed", static_cast<uint32_t>(set));
		return;
	}
	const items::Transaction transaction {.structSize = items::TransactionSize,
	                                      .player = player,
	                                      .inputCount = static_cast<uint32_t>(debits.count),
	                                      .inputs = scan.inputs};
	items::TransactionResult result {.structSize = items::TransactionResultSize};
	const items::Result status = g_items->executeTransaction(g_context, &transaction, &result);
	if (status != items::Result::Success) {
		g_stats->setUnitStat(g_context, reinterpret_cast<D2RL::Native::Unit*>(unit), ladder::TierStat, 0, at.tier);
		plog::Warn("splash-cube: T%d refused by the item transaction (%u); nothing consumed", target,
		           static_cast<uint32_t>(status));
		return;
	}
	++g_upgrades;
	plog::Info("splash-cube: upgraded tier %d -> %d (level %d), took %u units from %d items", at.tier,
	           StandingOf(unit).tier, at.level, debits.units, debits.count);
}

void UpgradeNow(const D2RL::PluginContext*, void* user) noexcept {
	const auto ticket = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(user));
	if (g_gate.Live(ticket)) {
		ApplyUpgrade(g_upgrade);
		g_gate.Finish(ticket);
	}
}

// The native executor never runs an op-32 row. The SDK refuses item changes inside it, so the job pays.
auto Upgrade(Game* game, Unit* player, const uint8_t* record) noexcept -> uint64_t {
	if (!g_upgradeReady || !g_rerollReady || !CubeJobLookups() ||
	    !UpgradeAllowed(StandingOf(player), At<int32_t>(record, d2r::rva::CubeParam))) {
		return 0;
	}
	const uint32_t id = At<uint32_t>(player, d2r::rva::UnitIdField);
	const auto owner = cl::OwnerOf(id, CubeLocalPlayerId(), RemotePlayerNamed(id));
	uint32_t ticket = 0;
	if (owner == cl::Owner::Unknown || (owner == cl::Owner::Local && g_local == D2RL::InvalidPlayerHandle) ||
	    !g_gate.Begin(ticket)) {
		return 0;
	}
	g_upgrade = {At<uint16_t>(game, d2r::rva::GameIdField), id, record, owner};
	if (g_threads->runOnGameThread(g_context, UpgradeNow, reinterpret_cast<void*>(static_cast<uintptr_t>(ticket))) !=
	    D2RL::Threads::Result::Success) {
		g_gate.Finish(ticket);
	}
	return 0;
}

// PD2's quiver tiers (#1438): D2R's misc table has no normcode/ubercode/ultracode columns, so the cube's bas/exc/eli tests and
// "useitem,mod,exc|eli" see no tier for a quiver. The items record holds them for every item (normcode +0x84, ubercode +0x88,
// ultracode +0x8c, as weapons and armor); misc rows leave them 0, so this writes PD2's links after each table load.
// Native, after the load: PluginSDK 0.6.0's writeColumn covers no items column (getColumnInfo: Unsupported,
// BRODIABLO/Diablo#1594).
constexpr int ItUberCode = 0x88, ItUltraCode = 0x8c;
constexpr const char* QuiverTiers[2][3] = {{"aqv", "aqv2", "aqv3"}, {"cqv", "cqv2", "cqv3"}};

void LinkQuiverTiers() noexcept {
	using namespace d2r::rva;
	int linked = 0;
	for (uint32_t flag = 0; flag < DataFlags; ++flag) {
		D2RL::DataTables::TableView view {.structSize = D2RL::DataTables::TableViewSize};
		if (d2r::Engine<void* (*)(uint32_t) noexcept>(d2r::sig::DataTables)(flag) == nullptr ||
		    g_tables->getTable(g_context, static_cast<D2RL::DataTables::Bank>(flag), D2RL::DataTables::TableId::Items, &view) !=
		        D2RL::DataTables::Result::Success) {
			continue;
		}
		for (uint32_t i = 0; i < view.rowCount; ++i) {
			auto* row = const_cast<uint8_t*>(d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ItemRecord)(flag, static_cast<int32_t>(i)));
			if (row == nullptr) {
				continue;
			}
			for (const auto& tier : QuiverTiers) {
				for (const char* code : tier) {
					if (At<uint32_t>(row, ItCode) == items::MakeItemCode(code[0], code[1], code[2], code[3] != 0 ? code[3] : ' ')) {
						*reinterpret_cast<uint32_t*>(row + ItNormCode) = items::MakeItemCode(tier[0][0], tier[0][1], tier[0][2]);
						*reinterpret_cast<uint32_t*>(row + ItUberCode) = items::MakeItemCode(tier[1][0], tier[1][1], tier[1][2], tier[1][3]);
						*reinterpret_cast<uint32_t*>(row + ItUltraCode) = items::MakeItemCode(tier[2][0], tier[2][1], tier[2][2], tier[2][3]);
						++linked;
					}
				}
			}
		}
	}
	if (linked < 10) {
		plog::Warn("quiver tiers: only %d of 10 records linked", linked);
	} else {
		plog::Info("quiver tiers: %d records linked", linked);
	}
}

// Switches the op-31 and op-32 rows on as the tables load (top of file)
void __cdecl EnableCubeRows(const D2RL::PluginContext* context, const D2RL::DataTables::TableEditEvent*, void*) noexcept {
	plog::Info("reroll: %d demonic cube rows switched on", pd2rx::rowswitch::SwitchOn(context, g_tables, OpReroll));
	plog::Info("splash-cube: %d upgrade rows switched on",
	           g_upgradeReady ? pd2rx::rowswitch::SwitchOn(context, g_tables, pd2rx::splashcube::Op) : 0);
}

void __cdecl OnTablesLoaded(const D2RL::PluginContext*, const D2RL::Lifecycle::DataTablesLoadedEvent*, void*) noexcept {
	LinkQuiverTiers();
}

template <class Service>
auto Query(const D2RL::PluginContext* context, const Service*& service, bool (*has)(const Service*, uint32_t),
           uint32_t required) noexcept -> bool {
	if (context->QueryService(&service) != D2RL::ServiceQueryResult::Success || !has(service, required)) {
		service = nullptr;
	}
	return service != nullptr;
}

// Runs an outcome row. A "destroyed (rare)" row's rare also gets PD2's corruption bonus (BRODIABLO/Diablo#2086, rare_bonus.h):
// it is made without the row's mark, found as the one rare that was not in the cube before, and given the bonus.
auto RunOutcome(Game* game, Unit* player, const uint8_t* outcome, MatchOut* out) noexcept -> void {
	namespace bonus = pd2rx::rarebonus;
	if (!bonus::MakesShardRare(outcome)) {
		g_executorOriginal(game, player, outcome, out);
		return;
	}
	std::array<uint32_t, 256> before;  // more than the cube has cells
	size_t count = 0;
	ForCubeItems(player, [&](Unit* item) noexcept {
		before[count++] = At<uint32_t>(item, d2r::rva::UnitIdField);
		return count < before.size();
	});
	const bonus::Record plain = bonus::WithoutMark(outcome);
	g_executorOriginal(game, player, plain.bytes.data(), out);
	Unit* rare = nullptr;
	ForCubeItems(player, [&](Unit* item) noexcept {
		const uint32_t *first = before.data(), *end = first + count;
		if (std::find(first, end, At<uint32_t>(item, d2r::rva::UnitIdField)) == end &&
		    d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::ItemQuality)(item) == bonus::QualityRare) {
			rare = item;
		}
		return rare == nullptr;
	});
	if (rare == nullptr) {
		plog::Error("corruption: the new rare is not in the cube; it has no corruption");
		return;
	}
	if (const int32_t value = bonus::Give(d2r::DataFlag(game), rare, outcome); value > 0) {
		++g_rareBonuses;
	} else {
		++g_rareMarks;
		plog::Error("corruption: the new rare got no bonus, %s (%d recipe rows read)", value == 0 ? "only the mark" : "it was corrupted already",
		            pd2::cuberecipes::Get(d2r::DataFlag(game))->Count());
	}
	// The executor sent the rare before it had the bonus, and nothing after it sends it again
	Send({game, player}, rare, 1, 0);
}

// The executor hook's body past the reroll; cube_stacks' job runs it too (RunCubeRecipe)
auto Transmute(Game* game, Unit* player, const uint8_t* record, MatchOut* out) noexcept -> uint64_t {
	if (!KeepCubeLeftovers(game, player, record)) {
		return 0;
	}
	const uint64_t made = g_executorOriginal(game, player, record, out);
	if (game == nullptr || player == nullptr || record == nullptr || !IsRollRow(record)) {
		return made;
	}
	++g_rollRows;
	if (!ShardReady(player)) {
		return made;
	}
	// Through core-events' hook, so op 30 blocks still apply to the second search
	SearchResult result {};
	MatchOut again {};
	d2r::Engine<SearchFn>(d2r::sig::CubeRecipeSearch)(&result, game, player, &again);
	if (result.found == 0) {
		return made;
	}
	const uint8_t* outcome =
		pd2::cuberecipes::Live(g_context, g_tables, d2r::DataFlag(game), result.row);
	if (outcome == nullptr) {
		return made;
	}
	if (!KeepCubeLeftovers(game, player, outcome)) {
		return made;
	}
	++g_onePress;
	RunOutcome(game, player, outcome, &again);
	return made;
}

auto CubeExecute(Game* game, Unit* player, const uint8_t* record, MatchOut* out) noexcept -> uint64_t {
	if (game != nullptr && player != nullptr && record != nullptr && record[d2r::rva::CubeOp] == OpReroll) {
		return Reroll(game, player, record);
	}
	if (game != nullptr && player != nullptr && record != nullptr && record[d2r::rva::CubeOp] == pd2rx::splashcube::Op) {
		return Upgrade(game, player, record);
	}
	return Transmute(game, player, record, out);
}

}  // namespace

auto RunCubeRecipe(Game* game, Unit* player, const uint8_t* record) noexcept -> bool {
	if (g_executorOriginal == nullptr) {
		return false;
	}
	// Through core-events' hook, as D2R's own press runs it
	MatchOut out {};
	if (!StillMatches(game, player, record, out)) {
		return false;
	}
	Transmute(game, player, record, &out);
	MakeCubeLeftovers();  // after the second corruption step: a wss leftover made sooner breaks its outcome row's match
	return true;
}

auto InstallCubeRules(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	using namespace d2r::rva;
	g_context = context;
	const bool recipes = pd2::cuberecipes::Bind(context);  // the rows a shard rare's bonus comes from (rare_bonus.h)
	const D2RL::LifecycleService* lifecycle = nullptr;
	const bool services = Query(context, g_items, D2RL::HasItemServiceField, D2RL::ItemServiceRequiredSize) &
	                      Query(context, g_threads, D2RL::HasThreadServiceField, D2RL::ThreadServiceRequiredSize) &
	                      Query(context, g_inventory, D2RL::HasInventoryServiceField, D2RL::InventoryServiceRequiredSize) &
	                      Query(context, g_tables, D2RL::HasDataTableServiceField, pd2rx::rowswitch::TableEditServiceEnd) &
	                      Query(context, g_rules, D2RL::HasGameRuleServiceField, D2RL::GameRuleServiceRequiredSize) &
	                      Query(context, lifecycle, D2RL::HasLifecycleServiceField, D2RL::LifecycleServiceRequiredSize);
	const bool hook = context->InstallInlineHook(d2r::sig::CubeExecutor.rva, CubeExecutorEntry, sizeof(CubeExecutorEntry),
	                                             CubeExecute, &g_executorOriginal);
	const D2RL::Lifecycle::DataTablesLoadedListener listener {.structSize = D2RL::Lifecycle::DataTablesLoadedListenerSize,
	                                                          .callback = OnTablesLoaded};
	const D2RL::DataTables::TableEditListener editor {.structSize = D2RL::DataTables::TableEditListenerSize,
	                                                  .callback = EnableCubeRows};
	D2RL::DataTables::TableEditListenerHandle editing = 0;
	D2RL::Lifecycle::ListenerHandle listening = D2RL::Lifecycle::InvalidHandle;
	bool session = hook && services;
	for (const auto kind : {D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady, D2RL::Lifecycle::GameplayEventKind::GameLeft}) {
		const D2RL::Lifecycle::GameplayEventListener event {
			.structSize = D2RL::Lifecycle::GameplayEventListenerSize, .kind = kind, .callback = OnSession};
		D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
		session = session && lifecycle->registerGameplayEventListener(context, &event, &handle) == D2RL::Lifecycle::Result::Success;
	}
	// Set before the table listener, which switches the rows on
	const bool stats = Query(context, g_stats, D2RL::HasStatServiceField, D2RL::StatServiceRequiredSize);
	g_upgradeReady = stats && session;
	// The table edit listener last: it switches the rows on
	g_rerollReady = session && stats &&
	                lifecycle->registerDataTablesLoadedListener(context, &listener, &listening) == D2RL::Lifecycle::Result::Success &&
	                g_tables->registerTableEditListener(context, &editor, &editing) == D2RL::DataTables::Result::Success;
	const bool published = g_rerollReady && PublishReroll(context);
	std::snprintf(report, reportSize, "corruption in one press, demonic cube reroll, splash upgrades%s%s%s%s%s",
	              hook ? "" : " FAILED (bytes differ)",
	              g_rerollReady ? "" : " (reroll off: its rows stay off; a service or the table listener is missing)",
	              g_upgradeReady && g_rerollReady ? "" : " (splash upgrades off)",
	              published || !g_rerollReady ? "" : " (no right-click reroll: its service was not published)",
	              recipes ? "" : " (shard rares get no bonus: the recipe rows are not read)");
	return hook ? 1 : 0;
}

auto CubeRuleCount() noexcept -> int {
	return 1;
}

auto CubeRuleCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "corruption roll rows %u, one-press outcomes %u, rare bonuses %u, mark only %u, recipe rows %d, rerolls %u, splash upgrades %u, refused %u",
	              g_rollRows.load(), g_onePress.load(), g_rareBonuses.load(), g_rareMarks.load(), pd2::cuberecipes::Get(pd2::cuberecipes::LastBank)->Count(), g_rerolls.load(), g_upgrades.load(), g_upgradeRefusals.load());
}

namespace {

parts::PartReg g_part(60, "cube", parts::Counted<InstallCubeRules, CubeRuleCount>);
parts::CountersReg g_counters(40, CubeRuleCounters);

}  // namespace
