// pd2rX: right-click a Worldstone Shard (or a Tainted one), then click an inventory item to corrupt it.
//
// The cubemain rows stay the only source: this walks the rows the Cube would (cube_input_match.h, shard_odds.h) for the
// shard and the item, shows their odds on the item's tooltip while the shard is armed, and on the click the host rolls,
// takes one shard and applies the row. The Cube's executor is not used: every item in the Cube is an input of its match,
// so it would need an empty Cube.
//
// The same clicks use the five map orbs on a map (BRODIABLO/Diablo#1493, map_orb.h): no odds, the row makes a new map of
// its quality for one orb and one map. Shift keeps an orb armed. Fortification and the Catalyst Shard (#1494) work the same
// way, but their row adds its mods to the map as it is.
//
// So do the Puzzlebox, the Puzzlepiece and Larzuk's Malus on any item (#1495, larzuk_sockets.h): the row gives the roll, the
// SDK the item's limit and the sockets.
//
// And the seven craft infusions on a magic or rare item (#1496, craft_infusion.h): the row makes a new crafted item on its
// base, at the item level the row sets.
//
// And the Demonic Cube on a unique or set item (#1497, demonic_reroll.h): core-rules makes the reroll, the same one as in the
// Cube, through the service it publishes.
//
// A player's game knows little of an unidentified item, so the tooltip asks the host for the rest (hidden_facts.h).
#include "shard_corrupt.h"
#include "shard_channel.h"

#include "bonus_text.h"
#include "corruption_lines.h"
#include "craft_infusion.h"
#include "cube_input_match.h"
#include "cube_recipes.h"
#include "cube_refusals.h"
#include "demonic_reroll.h"
#include "ethereal_corruption.h"
#include "rare_bonus.h"
#include "hidden_facts.h"
#include "../inventory_lock.h"
#include "larzuk_sockets.h"
#include "log.h"
#include "map_orb.h"
#include "map_stack.h"
#include "part_registry.h"
#include "pd2_engine.h"
#include "property_ids.h"
#include "shard_odds.h"

#include <D2RLPlugin/game_rules.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/plugin_communication.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <map>
#include <mutex>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace hotkeys::shard {
namespace {

namespace items = D2RL::Items;
namespace inv = D2RL::Inventory;
namespace odds = pd2rx::shard;
namespace orb = pd2rx::orb;
namespace sockets = pd2rx::sockets;
namespace craft = pd2rx::craft;
namespace ethereal = pd2rx::ethereal;
namespace bonus = pd2rx::bonus;
namespace hidden = pd2rx::hidden;
namespace reroll = pd2rx::reroll;
using d2r::At;
using d2r::Game;
using d2r::Unit;
using C = items::ItemContainer;

constexpr uint32_t Worldstone = items::MakeItemCode("wss"), Tainted = items::MakeItemCode("cwss");
constexpr int32_t StatCorrupted = 413, StatCorruptor = 414;  // as corruption_marks.cpp
constexpr int32_t StatSockets = 194;
constexpr uint16_t InputUnique = 0x40;                       // a row input that names a unique: its row + 1 at +8 (0x529fb9)
constexpr uint16_t InputNoSockets = 4, InputSockets = 8;     // `nos` and `sock`, as cube_input_match.h
constexpr int CubeOut = 0x5e;                                // output A: int32 class id at +2 (a named item's)
constexpr int CubeOutLevel = 0x68, CubeOutPlayerPercent = 0x69, CubeOutItemPercent = 0x6a;  // uint8 lvl, plvl, ilvl (0x526b94)
constexpr int ModChance = 10;                                // uint8 in a CubeOutMods entry (0x52797d)
constexpr int SoundReady = 12, SoundUse = 13;                // sounds.txt cursor_identify_ready, cursor_identify_item
constexpr int PanelInventory = 1, Trading[] = {0xb, 0xd, 0x16};
constexpr ULONGLONG ClickMs = 150;  // a left click that reaches no item cancels after this

const D2RL::PluginContext* g_context = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::StatService* g_stats = nullptr;
const D2RL::GameRuleService* g_rules = nullptr;
const D2RL::LocalizationService* g_strings = nullptr;
GridUi g_ui {};
int32_t g_sockProp = -1;        // properties.txt sock
int32_t g_forceEventProp = -1;  // properties.txt map-force-event-l
struct UniqueRow {
	uint32_t row, level;
	bool only;  // the code has one row
};
std::map<uint32_t, UniqueRow> g_uniques;  // item code -> its uniqueitems row
bonus::Table g_bonuses;                   // read at load, never changed after
std::atomic<uint32_t> g_done {0}, g_replaced {0}, g_refused {0}, g_orbs {0}, g_socketed {0}, g_crafted {0}, g_rerolled {0};
std::atomic<bool> g_trace {false};  // `shard-trace on`, a test aid, off at start

constexpr auto IsShard(uint32_t code) noexcept -> bool { return code == Worldstone || code == Tainted; }
// What a right click arms
constexpr auto IsMaterial(uint32_t code) noexcept -> bool {
	return IsShard(code) || orb::IsMapItem(code) || sockets::IsMaterial(code) || craft::IsInfusion(code) || code == reroll::DemonicCube;
}

// core-rules' reroll, leased on first use: core-rules may load after core-ui. Null: it is missing or off.
D2RL::PluginCommunication::ServiceLease<reroll::RerollServiceV1> g_rerollLease;
std::mutex g_rerollGuard;

auto RerollService() noexcept -> const reroll::RerollServiceV1* {
	std::lock_guard lock(g_rerollGuard);
	if (!g_rerollLease) {
		const D2RL::PluginCommunicationService* communication = nullptr;
		if (g_context->QueryService(&communication) != D2RL::ServiceQueryResult::Success ||
		    !D2RL::HasPluginCommunicationServiceField(communication, D2RL::PluginCommunicationServiceRequiredSize)) {
			return nullptr;
		}
		D2RL::PluginCommunication::Acquire(g_context, communication, reroll::ServiceProvider, reroll::ServiceName, reroll::ServiceVersion,
		                                   sizeof(reroll::RerollServiceV1), &g_rerollLease);
	}
	return g_rerollLease.Get();
}

// ---- the rows, on either side ----

// `item`'s rows with a shard of class `shardClass`, in file order. `uniqueRow`: uniqueitems row, -1 when not unique.
// `hasSockets` is the caller's: a client's unidentified item does not tell.
auto ReadRows(const pd2::cuberecipes::Table& recipes, Unit* item, int32_t shardClass, int32_t uniqueRow, bool hasSockets) -> std::vector<odds::Row> {
	using namespace d2r::rva;
	std::vector<odds::Row> rows;
	for (int32_t i = 0; i < recipes.Count(); ++i) {
		const uint8_t* r = recipes.Row(i);
		if (r == nullptr || r[CubeEnabled] == 0 || r[CubeNumInputs] != 2 || At<int32_t>(r + CubeInputs + CubeInputSize, 2) != shardClass) {
			continue;
		}
		const int op = r[CubeOp];
		if (op != odds::OpRefuse && ((op != odds::OpOutcome && op != odds::OpRoll) || At<int32_t>(r, CubeParam) != StatCorruptor)) {
			continue;
		}
		const uint8_t* in = r + CubeInputs;
		const auto flags = At<uint16_t>(in, 0);
		if (!pd2::CubeInputMatches(in, item, false) || (flags & (hasSockets ? InputNoSockets : InputSockets)) != 0 ||
		    ((flags & InputUnique) != 0 && uniqueRow != At<uint16_t>(in, 8) - 1)) {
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

// The orb's or material's rows whose first input takes `item`'s type, whatever quality they ask for (map_orb.h picks by
// quality). An orb's rows make a new item of the same type (output 0xff); a material's change the item (0xfe) or refuse it.
auto ReadOrbRows(const pd2::cuberecipes::Table& recipes, Unit* item, Unit* orbUnit, bool bonus) -> std::vector<orb::Row> {
	using namespace d2r::rva;
	std::vector<orb::Row> rows;
	for (int32_t i = 0; i < recipes.Count(); ++i) {
		const uint8_t* r = recipes.Row(i);
		const bool refuses = bonus && r != nullptr && r[CubeOp] == odds::OpRefuse;
		if (r == nullptr || r[CubeEnabled] == 0 || r[CubeNumInputs] != 2 ||
		    (!refuses && (r[CubeOutType] != (bonus ? 0xfe : 0xff) || (bonus && r[CubeOp] != 0))) ||
		    // an orb's code is also an item type, so its recipes name the type: ask the Cube's matcher, not the class id
		    !pd2::CubeInputMatches(r + CubeInputs + CubeInputSize, orbUnit)) {
			continue;
		}
		uint8_t in[CubeInputSize];
		std::memcpy(in, r + CubeInputs, sizeof(in));
		const int quality = in[6];
		in[6] = 0;
		if (pd2::CubeInputMatches(in, item)) {
			rows.push_back({.in = quality, .out = r[CubeOutQuality], .record = r, .refuses = refuses});
		}
	}
	return rows;
}

// The first row that takes the item and the material, as the Cube picks it, whether or not the item has sockets already. Only
// a row that adds sockets and nothing else is known.
auto ReadSocketRow(const pd2::cuberecipes::Table& recipes, Unit* item, Unit* material) -> sockets::Row {
	using namespace d2r::rva;
	for (int32_t i = 0; i < recipes.Count(); ++i) {
		const uint8_t* r = recipes.Row(i);
		if (r == nullptr || r[CubeEnabled] == 0 || r[CubeNumInputs] != 2 || !pd2::CubeInputMatches(r + CubeInputs + CubeInputSize, material) ||
		    !pd2::CubeInputMatches(r + CubeInputs, item, false)) {
			continue;
		}
		const uint8_t* mod = r + CubeOutMods;
		const bool known = r[CubeOutType] == 0xfe && r[CubeOp] == 0 && At<int32_t>(mod, 0) == g_sockProp && At<int32_t>(mod + CubeModSize, 0) == -1;
		return known ? sockets::Row {.least = At<int16_t>(mod, 6), .most = At<int16_t>(mod, 8), .record = r} : sockets::Row {};
	}
	return {};
}

// The infusion's rows whose first input takes `item`, whatever quality they ask for (craft_infusion.h picks by quality)
auto ReadCraftRows(const pd2::cuberecipes::Table& recipes, Unit* item, Unit* infusion) -> std::vector<craft::Row> {
	using namespace d2r::rva;
	std::vector<craft::Row> rows;
	for (int32_t i = 0; i < recipes.Count(); ++i) {
		const uint8_t* r = recipes.Row(i);
		if (r == nullptr || r[CubeEnabled] == 0 || r[CubeNumInputs] != 2 || r[CubeOp] != 0 || r[CubeOutType] != 0xff ||
		    !pd2::CubeInputMatches(r + CubeInputs + CubeInputSize, infusion)) {
			continue;
		}
		uint8_t in[CubeInputSize];
		std::memcpy(in, r + CubeInputs, sizeof(in));
		in[6] = 0;
		if (!pd2::CubeInputMatches(in, item)) {
			continue;
		}
		craft::Row& row = rows.emplace_back(craft::Row {.in = r[CubeInputs + 6], .out = r[CubeOutQuality], .level = r[CubeOutLevel],
		                                                .playerPercent = r[CubeOutPlayerPercent], .itemPercent = r[CubeOutItemPercent], .record = r});
		for (; row.count < craft::MaxMods; ++row.count) {
			const uint8_t* mod = r + CubeOutMods + row.count * CubeModSize;
			if (At<int32_t>(mod, 0) == -1) {
				break;
			}
			row.mods[row.count] = {.property = At<int32_t>(mod, 0), .param = At<int16_t>(mod, 4), .min = At<int16_t>(mod, 6), .max = At<int16_t>(mod, 8),
			                       .chance = mod[ModChance]};
		}
	}
	return rows;
}

// Whether a Demonic Cube row takes the item. core-rules switches these rows on, so without its reroll there is none.
auto HasRerollRow(Unit* item, Unit* cubes) noexcept -> bool {
	using namespace d2r::rva;
	const uint32_t dataFlag = d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::UnitDataFlag)(item);
	const auto recipes = pd2::cuberecipes::Get(dataFlag);
	for (int32_t i = 0; i < recipes->Count(); ++i) {
		const uint8_t* r = recipes->Row(i);
		if (r != nullptr && r[CubeOp] == reroll::OpReroll && r[CubeEnabled] != 0 && r[CubeNumInputs] == 2 &&
		    pd2::CubeInputMatches(r + CubeInputs + CubeInputSize, cubes) && pd2::CubeInputMatches(r + CubeInputs, item)) {
			return true;
		}
	}
	return false;
}

// The game's socket limit for the item, or -1
auto SocketLimit(D2RL::ItemHandle item) noexcept -> int {
	uint32_t limit = 0;
	return g_rules->getMaxSockets(g_context, item, &limit) == D2RL::GameRules::Result::Success ? static_cast<int>(limit) : -1;
}

// Whether a map has a stat that a new map split off its stack would lose: anything but the quantity, the Area Level and the
// forced event. True too when the stats cannot be read, so the stack is refused.
auto HasOtherStats(const items::ItemInfo& map) noexcept -> bool {
	D2RL::UnitHandle unit {};
	bool other = false;
	const auto visit = [](const D2RL::PluginContext*, const D2RL::Stats::StatEntry* entry, void* user) noexcept {
		const auto id = static_cast<int32_t>(entry->statId);
		if (id == d2r::rva::StatQuantity || id == d2r::rva::StatMapLevel || id == d2r::rva::StatMapForceEvent) {
			return D2RL::Units::Visit::Continue;
		}
		*static_cast<bool*>(user) = true;
		return D2RL::Units::Visit::Stop;
	};
	return g_units->handleFromItem(g_context, map.handle, &unit) != D2RL::Units::Result::Success ||
	       g_stats->forEachStat(g_context, unit, D2RL::Stats::ValueKind::Effective, visit, &other, nullptr) != D2RL::Stats::Result::Success || other;
}

// Read natively: ItemInfo.socketedItemCount can be 0 for filled sockets (a cube reroll's, a reloaded runeword's; cube_rules.cpp)
auto HasSocketed(Unit* item) noexcept -> bool {
	void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(item, __FILE__, __LINE__);
	return inventory != nullptr && d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::InventoryFirstItem)(inventory) != nullptr;
}

struct Judged {
	pd2::cuberecipes::TablePtr recipes;  // the rows' record pointers live in it
	std::vector<odds::Row> rows;
	odds::Plan plan;
	odds::Target target;
	// an orb's judgement, in place of the three above
	bool orb = false;
	std::vector<orb::Row> orbRows;
	orb::Facts facts;
	orb::Plan orbPlan;
	// a Larzuk material's
	bool socket = false;
	sockets::Facts socketFacts;
	sockets::Row socketRow;
	sockets::Plan socketPlan;
	// a craft infusion's
	bool craft = false;
	std::vector<craft::Row> craftRows;
	craft::Facts craftFacts;
	craft::Plan craftPlan;
	// a Demonic Cube's
	bool reroll = false;
	reroll::Facts rerollFacts;
	reroll::Refusal rerollRefusal = reroll::Refusal::Never;
	sockets::Count count = sockets::Count::Known;  // the target's: a client refuses a click on any other, as the host does
	auto Refused() const noexcept -> bool {
		return reroll ? rerollRefusal != reroll::Refusal::None
		       : craft  ? craftPlan.refusal != craft::Refusal::None
		       : socket ? socketPlan.refusal != sockets::Refusal::None : orb ? orbPlan.refusal != orb::Refusal::None : plan.refusal != odds::Refusal::None;
	}
};

// What a judgement needs from the SDK, read before it: some of it cannot be asked inside a native edit
struct Asked {
	bool otherStats = false;  // a map material on a stack: HasOtherStats
	int socketLimit = 0;      // a Larzuk material: SocketLimit
	int playerLevel = 0;      // an infusion: PlayerLevel
	bool socketless = false;  // a shard: SocketLimit is 0 (boots, gloves, belts); a failed read keeps "Adds sockets"
	bool room = false;        // a Demonic Cube: Room
	uint32_t told = 0;        // hidden::Fact and level, from the host: what this game does not know of the item
};
// The level of the item's player, or -1
auto PlayerLevel(const items::ItemInfo& item) noexcept -> int {
	D2RL::Units::PlayerInfo owner {.structSize = D2RL::Units::PlayerInfoSize};
	return g_units->getPlayerInfo(g_context, item.owner, &owner) == D2RL::Units::Result::Success && owner.level > 0 ? static_cast<int>(owner.level) : -1;
}

// A free inventory place the size of `item`: for a map split off a stack, or a new item beside the old one
auto Room(const items::ItemInfo& item) noexcept -> bool {
	D2RL::UnitHandle unit {};
	const items::ItemPlace place {.structSize = items::ItemPlaceSize, .owner = item.owner, .container = C::Inventory,
	                              .placement = items::Placement::Automatic};
	items::ItemPlace found {.structSize = items::ItemPlaceSize};
	return g_units->handleFromItem(g_context, item.handle, &unit) == D2RL::Units::Result::Success &&
	       g_inventory->findPlacement(g_context, unit, &place, &found) == inv::Result::Success;
}

auto Ask(uint32_t materialCode, const items::ItemInfo& target) noexcept -> Asked {
	return {.otherStats = orb::IsBonus(materialCode) && target.quantity > 1 && HasOtherStats(target),
	        .socketLimit = sockets::IsMaterial(materialCode) ? SocketLimit(target.handle) : 0,
	        .playerLevel = craft::IsInfusion(materialCode) ? PlayerLevel(target) : 0,
	        .socketless = IsShard(materialCode) && SocketLimit(target.handle) == 0,
	        .room = materialCode == reroll::DemonicCube && Room(target)};
}

// What the item is here: all of it on the host, nothing of an unidentified item on a client
auto FactsOf(Unit* item) noexcept -> uint32_t {
	const auto stat = [item](int32_t id, int32_t layer = 0) noexcept {
		return d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(item, id, layer);
	};
	namespace refuse = pd2::cuberefuse;
	return (d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::ItemHasSockets)(item) != 0 ? hidden::Sockets : 0u) |
	       (stat(refuse::StatMirrored) != 0 ? hidden::Mirrored : 0u) |
	       (stat(StatCorrupted) != 0 || stat(StatCorruptor) != 0 ? hidden::Corrupted : 0u) |
	       (stat(refuse::StatFortified) != 0 ? hidden::Fortified : 0u) |
	       (stat(refuse::StatForceEvent, refuse::ForceEventLayer) > 0 ? hidden::Event : 0u) | (HasSocketed(item) ? hidden::Filled : 0u);
}

void Judge(Unit* item, const items::ItemInfo& info, uint32_t materialCode, int32_t shardClass, Unit* material, const Asked& asked,
           Judged* out) {
	using namespace d2r::rva;
	const uint32_t facts = FactsOf(item) | asked.told;
	const auto is = [facts](hidden::Fact fact) noexcept { return (facts & fact) != 0; };
	out->recipes = pd2::cuberecipes::Get(d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::UnitDataFlag)(item));
	if (materialCode == reroll::DemonicCube) {
		out->reroll = true;
		out->rerollFacts = {.quality = static_cast<int>(info.quality),
		                    .row = material != nullptr && HasRerollRow(item, material),
		                    .mirrored = is(hidden::Mirrored),
		                    .corrupted = is(hidden::Corrupted),
		                    .armor = d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::ItemIsType)(item, reroll::TypeArmor) != 0,
		                    .sockets = is(hidden::Sockets),
		                    .filled = is(hidden::Filled),
		                    .room = asked.room};
		out->rerollRefusal = reroll::Judge(out->rerollFacts);
		return;
	}
	if (craft::IsInfusion(materialCode)) {
		out->craft = true;
		out->craftRows = material != nullptr ? ReadCraftRows(*out->recipes, item, material) : std::vector<craft::Row> {};
		out->craftFacts = {.material = materialCode,
		                   .quality = static_cast<int>(info.quality),
		                   .mirrored = is(hidden::Mirrored),
		                   .circlet = d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::ItemIsType)(item, pd2::cuberefuse::TypeCirclet) != 0,
		                   .filled = is(hidden::Filled),
		                   .itemLevel = hidden::LevelIn(asked.told) > 0 ? hidden::LevelIn(asked.told) : static_cast<int>(info.itemLevel),
		                   .playerLevel = asked.playerLevel};
		out->craftPlan = craft::MakePlan(out->craftRows, out->craftFacts, g_bonuses);
		return;
	}
	if (sockets::IsMaterial(materialCode)) {
		out->socket = true;
		out->socketRow = material != nullptr ? ReadSocketRow(*out->recipes, item, material) : sockets::Row {};
		out->socketFacts = {.material = materialCode,
		                    .quality = static_cast<int>(info.quality),
		                    .mirrored = is(hidden::Mirrored),
		                    .hasSockets = is(hidden::Sockets),
		                    .throwingPotion = d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::ItemIsType)(item, pd2::cuberefuse::TypeThrowingPotion) != 0,
		                    .limit = asked.socketLimit,
		                    .width = static_cast<int>(info.width),
		                    .height = static_cast<int>(info.height)};
		out->socketPlan = sockets::MakePlan(out->socketRow, out->socketFacts);
		return;
	}
	if (orb::IsMapItem(materialCode)) {
		out->orb = true;
		out->orbRows = material != nullptr ? ReadOrbRows(*out->recipes, item, material, orb::IsBonus(materialCode)) : std::vector<orb::Row> {};
		out->facts = {.orbCode = materialCode,
		              .code = info.code,
		              .quality = static_cast<int>(info.quality),
		              .mirrored = is(hidden::Mirrored),
		              .corrupted = is(hidden::Corrupted),
		              .fortified = is(hidden::Fortified),
		              .stacked = info.quantity > 1,
		              .forcedEvent = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(
		                  item, pd2::cuberefuse::StatForceEvent, pd2::cuberefuse::ForceEventLayer)};
		if (out->facts.forcedEvent <= 0 && is(hidden::Event)) {
			out->facts.forcedEvent = 1;  // which event does not matter to the refusal
		}
		out->facts.otherStats = asked.otherStats;
		out->orbPlan = orb::MakePlan(out->orbRows, out->facts);
		return;
	}
	out->rows = ReadRows(*out->recipes, item, shardClass, info.quality == items::Quality::Unique ? info.qualityRecordId : -1, is(hidden::Sockets));
	out->plan = odds::MakePlan(out->rows, is(hidden::Corrupted), is(hidden::Mirrored), info.quality == items::Quality::Unique);
	out->target = {.map = d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::ItemIsType)(item, ItemTypeMap) != 0,
	               .filled = HasSocketed(item),
	               .socketless = asked.socketless};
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
	uint32_t materialCode;
	int32_t shardClass;
	Unit* material = nullptr;  // an orb's or Larzuk material's unit, read on the same game-thread call
	Asked asked;
	Judged judged;
};

struct ApplyJob {
	const uint8_t* rollRow;  // null: no roll
	const uint8_t* outcome;  // null: only the roll
	int32_t roll;
	uint32_t playerId;
	int32_t checkStat = StatCorrupted, checkLayer = 0;  // set by the mods when they are on the item
	bool applied, shown;
	uint32_t mods = ~0u;  // which of the outcome's mods, bit 0 the first
};

void Put(Unit* item, const uint8_t* mod, int32_t min, int32_t max) noexcept {
	int32_t property[4] = {At<int32_t>(mod, 0), At<int16_t>(mod, 4), min, max};
	d2r::Engine<void (*)(Unit*, int32_t*) noexcept>(d2r::sig::ApplyCubeMod)(item, property);
}

// The item sent to its player again
auto Resend(Unit* item, uint32_t playerId) noexcept -> bool {
	using namespace d2r::rva;
	Game* game = At<Game*>(item, UnitGame);
	Unit* player = game != nullptr ? d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, 0, playerId) : nullptr;
	if (player == nullptr) {
		return false;
	}
	d2r::Engine<void (*)(Game*, Unit*, Unit*, uint32_t, uint32_t, int32_t, uint8_t, uint8_t, uint32_t) noexcept>(d2r::sig::SendItem)(
		game, player, item, 1, 0, At<int32_t>(item, UnitMode), d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemPage)(item),
		d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemStorePage)(item), d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::UnitPackedXY)(item));
	return true;
}

// PD2's corruption bonus on the rare a shard just made (BRODIABLO/Diablo#2086, rare_bonus.h)
struct RareJob {
	const uint8_t* made;  // the row, with its mark
	uint32_t playerId;
	int32_t value = -1;
	bool shown = false;
};
void GiveRareBonus(const D2RL::PluginContext*, D2RL::Native::Unit* native, void* user) noexcept {
	auto* job = static_cast<RareJob*>(user);
	auto* item = reinterpret_cast<Unit*>(native);
	job->value = pd2rx::rarebonus::Give(d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::UnitDataFlag)(item), item, job->made);
	job->shown = Resend(item, job->playerId);
}

// The roll and then the outcome's mods, as the Cube's two rows leave them, and the item sent to its player again
void Apply(const D2RL::PluginContext*, D2RL::Native::Unit* native, void* user) noexcept {
	using namespace d2r::rva;
	auto* job = static_cast<ApplyJob*>(user);
	auto* item = reinterpret_cast<Unit*>(native);
	if (job->rollRow != nullptr) {
		Put(item, job->rollRow + CubeOutMods, job->roll, job->roll);
	}
	for (int m = 0; job->outcome != nullptr && m < 5; ++m) {
		const uint8_t* mod = job->outcome + CubeOutMods + m * CubeModSize;
		if (At<int32_t>(mod, 0) == -1) {
			break;
		}
		if ((job->mods & 1u << m) != 0) {
			Put(item, mod, At<int16_t>(mod, 6), At<int16_t>(mod, 8));
		}
	}
	job->applied = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(item, job->checkStat, job->checkLayer) != 0;
	job->shown = Resend(item, job->playerId);
}

// One shard or orb, and with `spec` `take` units of the target too for the new item. All of it or none. `output`: the new item.
auto Spend(D2RL::PlayerHandle player, const items::ItemInfo& shard, const items::ItemInfo* target, const items::ItemCreateSpec* spec,
           uint32_t take = 0, D2RL::ItemHandle* output = nullptr) noexcept -> items::Result {
	const items::TransactionInput inputs[] {
		{.item = shard.handle, .quantity = 1, .socketedItemPolicy = items::SocketedItemPolicy::RejectIfNotEmpty},
		{.item = target != nullptr ? target->handle : D2RL::InvalidItemHandle,
		 .quantity = take,
		 .socketedItemPolicy = items::SocketedItemPolicy::DestroyContents}};
	D2RL::ItemHandle made = D2RL::InvalidItemHandle;
	const items::Transaction transaction {.structSize = items::TransactionSize, .player = player, .inputCount = target != nullptr ? 2u : 1u,
	                                      .outputCount = spec != nullptr ? 1u : 0u, .inputs = inputs, .outputs = spec,
	                                      .outputItems = spec != nullptr ? &made : nullptr, .outputCapacity = spec != nullptr ? 1u : 0u};
	items::TransactionResult result {.structSize = items::TransactionResultSize};
	const auto status = g_items->executeTransaction(g_context, &transaction, &result);
	if (output != nullptr) {
		*output = made;
	}
	return status;
}

// A stat off the native item, or -1
template <int32_t Stat>
auto NativeStat(D2RL::ItemHandle item) noexcept -> int32_t {
	int32_t value = -1;
	const auto read = [](const D2RL::PluginContext*, D2RL::Native::Unit* native, void* user) noexcept {
		*static_cast<int32_t*>(user) = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(reinterpret_cast<Unit*>(native), Stat, 0);
	};
	return g_items->editNativeItem(g_context, item, read, &value) == items::Result::Success ? value : -1;
}

// #1628: the SDK can misread a stack's count. `unit`: a client's own item, whose stat the tooltip reads; the host has none.
auto CountOf(const items::ItemInfo& item, Unit* unit = nullptr) noexcept -> sockets::Count {
	const bool stackable = (item.traits & items::ItemTraitStackable) != 0;
	const int32_t native = !stackable        ? 0
	                       : unit != nullptr ? d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(unit, d2r::rva::StatQuantity, 0)
	                                         : NativeStat<d2r::rva::StatQuantity>(item.handle);
	return sockets::ReadCount(stackable, item.quantity, native);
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

// The outcome that makes a new item: the target (with what is in its sockets) and one shard for it, in the target's cell.
// An orb (`oneMap`) takes one map: what is left of a stack stays, and the new map takes the first free cell.
auto Replace(D2RL::PlayerHandle player, const items::ItemInfo& shard, const items::ItemInfo& target, const uint8_t* row,
             bool oneMap = false, D2RL::ItemHandle* made = nullptr) noexcept -> items::Result {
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
	                            .quantity = oneMap ? 1 : items::DefaultValue,
	                            .durability = items::DefaultValue,
	                            .stateFlags = items::ItemStateIdentified | (ethereal::RowMakesEthereal(row) ? items::ItemStateEthereal : 0u),
	                            .propertyCount = count,
	                            .properties = props,
	                            .destination = {.structSize = items::ItemDestinationSize, .container = C::Inventory, .placement = items::Placement::Exact,
	                                            .x = static_cast<uint32_t>(target.x), .y = static_cast<uint32_t>(target.y)}};
	const uint32_t take = oneMap ? 1u : static_cast<uint32_t>(target.quantity);
	if (oneMap && target.quantity > 1) {
		spec.destination.placement = items::Placement::Automatic;
		spec.destination.x = spec.destination.y = 0;
		return Spend(player, shard, &target, &spec, take);
	}
	items::Result status = Spend(player, shard, &target, &spec, take, made);
	if (status == items::Result::Conflict || status == items::Result::NoSpace) {
		spec.destination.placement = items::Placement::Automatic;
		spec.destination.x = spec.destination.y = 0;
		status = Spend(player, shard, &target, &spec, take, made);
	}
	return status;
}

auto Roll(int low, int high) -> int {
	static std::mt19937 engine {std::random_device {}()};  // game thread only
	return std::uniform_int_distribution<int>(low, high)(engine);
}

// The infusion's row: one infusion and the item, with what is in its sockets, for a new crafted item in its cell. Creation
// rolls the random bonuses and gives the row's own; the mods the SDK takes no numbers for (craft::SdkTakes) are added after.
auto UseInfusion(D2RL::PlayerHandle player, const items::ItemInfo& infusion, const items::ItemInfo& target, const Judged& judged, bool guest) -> const char* {
	const craft::Plan& plan = judged.craftPlan;
	if (plan.refusal != craft::Refusal::None) {
		return craft::RefusalText(plan.refusal).data();
	}
	D2RL::Units::PlayerInfo owner {.structSize = D2RL::Units::PlayerInfoSize};
	if (g_units->getPlayerInfo(g_context, target.owner, &owner) != D2RL::Units::Result::Success) {
		return "the item's player could not be read";
	}
	items::PropertySpec props[craft::MaxMods];
	uint32_t count = 0, states = items::ItemStateIdentified;
	ApplyJob rest {.rollRow = nullptr, .outcome = static_cast<const uint8_t*>(plan.row->record), .roll = 0, .playerId = owner.unitId, .mods = 0};
	for (int m = 0; m < plan.row->count; ++m) {
		const bonus::Mod& mod = plan.row->mods[m];
		if (!bonus::Always(mod) && Roll(0, 99) > mod.chance) {  // the Cube's own test (0x5279a8)
			continue;
		}
		if (craft::IsEthereal(mod, g_bonuses)) {
			states |= items::ItemStateEthereal;
		} else if (craft::SdkTakes(mod)) {
			props[count++] = {static_cast<uint32_t>(mod.property), mod.param, mod.min, mod.max};
		} else {
			rest.mods |= 1u << m;
			rest.checkStat = bonus::WordingOf(g_bonuses, mod.property)->stat;
			rest.checkLayer = bonus::SkillLayer(mod);
		}
	}
	const items::ItemCreateSpec spec {.structSize = items::ItemCreateSpecSize,
	                                  .code = target.code,
	                                  .quality = items::Quality::Crafted,
	                                  .qualityRecordId = items::RandomQualityRecord,
	                                  .itemLevel = static_cast<uint32_t>(plan.level),
	                                  .seedMode = items::SeedMode::Random,
	                                  .quantity = items::DefaultValue,
	                                  .durability = items::DefaultValue,
	                                  .stateFlags = states,
	                                  .propertyCount = count,
	                                  .properties = props,
	                                  .destination = {.structSize = items::ItemDestinationSize, .container = C::Inventory, .placement = items::Placement::Exact,
	                                                  .x = static_cast<uint32_t>(target.x), .y = static_cast<uint32_t>(target.y)}};
	D2RL::ItemHandle made = D2RL::InvalidItemHandle;
	if (const auto status = Spend(player, infusion, &target, &spec, static_cast<uint32_t>(target.quantity), &made); status != items::Result::Success) {
		plog::Warn("shard: the crafted item was refused (%u); nothing was used", static_cast<uint32_t>(status));
		return "the crafted item was refused";
	}
	if (rest.mods != 0) {
		const auto status = g_items->editNativeItem(g_context, made, Apply, &rest);
		if (status != items::Result::Success || !rest.applied) {
			plog::Error("shard: the crafted item misses a bonus of its recipe (%u)", static_cast<uint32_t>(status));
		} else if (!rest.shown) {
			plog::Warn("shard: the crafted item was not sent to its player again; all its bonuses show after a rejoin");
		}
	}
	++g_crafted;
	if (g_trace) {
		items::ItemInfo info {.structSize = items::ItemInfoSize};
		const bool read = g_items->getItemInfo(g_context, made, &info) == items::Result::Success;
		plog::Info("shard: %s item %u crafted: new item %u, quality %d, item level %u (planned %d from player %d, item %d), cell %d,%d, ethereal %d, read %d",
		           guest ? "guest's" : "own", target.runtimeId, info.runtimeId, static_cast<int>(info.quality), info.itemLevel, plan.level,
		           judged.craftFacts.playerLevel, judged.craftFacts.itemLevel, info.x, info.y, (info.stateFlags & items::ItemStateEthereal) != 0 ? 1 : 0, read ? 1 : 0);
	}
	return nullptr;
}

// The mods of `row`'s first output, as creation properties
auto RowProperties(const uint8_t* row, items::PropertySpec (&props)[6]) noexcept -> uint32_t {
	using namespace d2r::rva;
	uint32_t count = 0;
	for (; count < 5; ++count) {
		const uint8_t* mod = row + CubeOutMods + count * CubeModSize;
		if (At<int32_t>(mod, 0) == -1) {
			break;
		}
		props[count] = {static_cast<uint32_t>(At<int32_t>(mod, 0)), At<int16_t>(mod, 4), At<int16_t>(mod, 6), At<int16_t>(mod, 8)};
	}
	return count;
}

// A material's row on one map. A single map takes the mods in its cell; off a stack (normal maps, whose other stats are the
// Area Level creation gives again and the forced event) a new map with them takes the first free cell.
auto UseBonus(D2RL::PlayerHandle player, const items::ItemInfo& material, const items::ItemInfo& target, const Judged& judged) -> const char* {
	const auto* row = static_cast<const uint8_t*>(judged.orbPlan.row->record);
	if (target.quantity > 1) {
		items::PropertySpec props[6];
		uint32_t count = RowProperties(row, props);
		if (judged.facts.forcedEvent > 0) {
			if (g_forceEventProp < 0) {
				return "no map-force-event-l property";
			}
			props[count++] = items::MakeExactProperty(static_cast<uint32_t>(g_forceEventProp), judged.facts.forcedEvent, pd2::cuberefuse::ForceEventLayer);
		}
		const items::ItemCreateSpec spec {.structSize = items::ItemCreateSpecSize,
		                                  .code = target.code,
		                                  .quality = items::Quality::Normal,
		                                  .qualityRecordId = items::RandomQualityRecord,
		                                  .itemLevel = target.itemLevel > 0 ? static_cast<uint32_t>(target.itemLevel) : 1u,
		                                  .seedMode = items::SeedMode::Random,
		                                  .quantity = 1,
		                                  .durability = items::DefaultValue,
		                                  .stateFlags = items::ItemStateIdentified,
		                                  .propertyCount = count,
		                                  .properties = props,
		                                  .destination = {.structSize = items::ItemDestinationSize, .container = C::Inventory,
		                                                  .placement = items::Placement::Automatic}};
		if (const auto status = Spend(player, material, &target, &spec, 1); status != items::Result::Success) {
			plog::Warn("shard: the new map was refused (%u); nothing was used", static_cast<uint32_t>(status));
			return "the new map was refused";
		}
		return nullptr;
	}
	D2RL::Units::PlayerInfo owner {.structSize = D2RL::Units::PlayerInfoSize};
	if (g_units->getPlayerInfo(g_context, target.owner, &owner) != D2RL::Units::Result::Success) {
		return "the item's player could not be read";
	}
	if (const auto status = Spend(player, material, nullptr, nullptr); status != items::Result::Success) {
		plog::Warn("shard: the material could not be taken (%u); nothing was changed", static_cast<uint32_t>(status));
		return "the material could not be taken";
	}
	const bool fort = judged.facts.orbCode == orb::Fortification;
	ApplyJob apply {.rollRow = nullptr, .outcome = row, .roll = 0, .playerId = owner.unitId,
	                .checkStat = fort ? pd2::cuberefuse::StatFortified : pd2::cuberefuse::StatForceEvent,
	                .checkLayer = fort ? 0 : pd2::cuberefuse::ForceEventLayer};
	const auto status = g_items->editNativeItem(g_context, target.handle, Apply, &apply);
	if (status != items::Result::Success || !apply.applied) {
		plog::Error("shard: a material was used but map %u did not read back changed (%u)", target.runtimeId, static_cast<uint32_t>(status));
	} else if (!apply.shown) {
		plog::Warn("shard: map %u is changed but was not sent to its player; it shows after a rejoin", target.runtimeId);
	}
	return nullptr;
}

// The orb's row: one orb and one map for a new map of the row's quality
auto UseOrb(D2RL::PlayerHandle player, const items::ItemInfo& material, const items::ItemInfo& target, const Judged& judged, bool guest) -> const char* {
	if (judged.orbPlan.refusal != orb::Refusal::None) {
		return orb::RefusalText(judged.orbPlan.refusal).data();
	}
	if (target.quantity > 1 && !Room(target)) {
		return orb::RefusalText(orb::Refusal::NoRoom).data();
	}
	const bool bonus = orb::IsBonus(judged.facts.orbCode);
	if (bonus) {
		if (const char* why = UseBonus(player, material, target, judged)) {
			return why;
		}
	} else if (const auto status = Replace(player, material, target, static_cast<const uint8_t*>(judged.orbPlan.row->record), true);
	           status != items::Result::Success) {
		plog::Warn("shard: the new map was refused (%u); nothing was used", static_cast<uint32_t>(status));
		return "the new map was refused";
	}
	++g_orbs;
	if (g_trace) {
		plog::Info("shard: %s map %u: %s, quality %d, stack of %d", guest ? "guest's" : "own", target.runtimeId,
		           !bonus ? "new map" : judged.facts.orbCode == orb::Fortification ? "fortified" : "random event added", judged.facts.quality,
		           static_cast<int32_t>(target.quantity));
	}
	return nullptr;
}

// The row's roll, cut to what the item can hold, as empty sockets for one material. The row's own `sock` mod adds them, as in
// the Cube: the SDK's editItem adds them as Larzuk's quest does, which stops at 1 on a set or unique, 2 on a rare, 3 on a
// crafted and 4 on a magic item (0x375560 in the mapped D2RLoader 1.4.2 image), and then keeps what it added.
auto UseSockets(D2RL::PlayerHandle player, const items::ItemInfo& material, const items::ItemInfo& target, const Judged& judged, bool guest) -> const char* {
	if (judged.socketPlan.refusal != sockets::Refusal::None) {
		return sockets::RefusalText(judged.socketPlan.refusal).data();
	}
	const int count = sockets::Added(Roll(judged.socketRow.least, judged.socketRow.most), judged.socketFacts);
	D2RL::Units::PlayerInfo owner {.structSize = D2RL::Units::PlayerInfoSize};
	if (g_units->getPlayerInfo(g_context, target.owner, &owner) != D2RL::Units::Result::Success) {
		return "the item's player could not be read";
	}
	items::Result edited = items::Result::Success, taken = items::Result::Success;
	ApplyJob apply {.rollRow = static_cast<const uint8_t*>(judged.socketRow.record), .outcome = nullptr, .playerId = owner.unitId, .checkStat = StatSockets};
	const auto add = [&](int total) noexcept {
		apply.roll = total;
		edited = g_items->editNativeItem(g_context, target.handle, Apply, &apply);
	};
	const auto held = [&]() noexcept { return NativeStat<StatSockets>(target.handle); };
	const auto clear = [&]() noexcept {
		const items::ItemEdit none {.structSize = items::ItemEditSize, .fields = items::EditFieldBit(items::EditField::Sockets), .socketCount = 0};
		edited = g_items->editItem(g_context, player, target.handle, &none);
		return edited == items::Result::Success;
	};
	const auto take = [&]() noexcept { return (taken = Spend(player, material, nullptr, nullptr)) == items::Result::Success; };
	switch (sockets::Commit(count, add, held, clear, take)) {
	case sockets::Outcome::NotAdded:
		plog::Warn("shard: %d sockets were refused (%u); nothing was used", count, static_cast<uint32_t>(edited));
		return "the sockets were refused";
	case sockets::Outcome::Unknown:
		plog::Error("shard: item %u may keep up to %d new sockets: it does not read back and the undo failed (%u); the material was not used",
		            target.runtimeId, count, static_cast<uint32_t>(edited));
		return "the item does not read back";
	case sockets::Outcome::NotTaken:
		plog::Warn("shard: the material could not be taken (%u); nothing was changed", static_cast<uint32_t>(taken));
		return "the material could not be taken";
	case sockets::Outcome::Free:
		plog::Error("shard: item %u keeps %d sockets but the material could not be taken (%u, %u)", target.runtimeId, held(), static_cast<uint32_t>(taken),
		            static_cast<uint32_t>(edited));
		break;
	case sockets::Outcome::Done:
		if (!apply.shown) {
			plog::Warn("shard: item %u has its sockets but was not sent to its player; they show after a rejoin", target.runtimeId);
		}
		break;
	}
	++g_socketed;
	if (g_trace) {
		plog::Info("shard: %s item %u: %d sockets of %d-%d, quality %d", guest ? "guest's" : "own", target.runtimeId, held(), judged.socketPlan.least,
		           judged.socketPlan.most, judged.socketFacts.quality);
	}
	return nullptr;
}

// One Demonic Cube and the item for a new roll of it, in its cell. core-rules pays only once the new item is complete.
auto UseReroll(const items::ItemInfo& cubes, const items::ItemInfo& target, const Judged& judged, bool guest) -> const char* {
	if (judged.rerollRefusal != reroll::Refusal::None) {
		return reroll::RefusalText(judged.rerollRefusal).data();
	}
	D2RL::Units::PlayerInfo owner {.structSize = D2RL::Units::PlayerInfoSize};
	if (g_units->getPlayerInfo(g_context, target.owner, &owner) != D2RL::Units::Result::Success) {
		return "the item's player could not be read";
	}
	const reroll::RerollServiceV1* service = RerollService();
	if (service == nullptr || !service->reroll(owner.unitId, target.runtimeId, cubes.runtimeId)) {
		return service == nullptr ? "core-rules has no reroll" : "core-rules refused the reroll";
	}
	++g_rerolled;
	if (g_trace) {
		plog::Info("shard: %s item %u rerolled: quality %d, cell %d,%d", guest ? "guest's" : "own", target.runtimeId,
		           judged.rerollFacts.quality, target.x, target.y);
	}
	return nullptr;
}

auto Run(D2RL::PlayerHandle player, const Request& request, bool guest) -> const char* {
	items::ItemInfo shard {}, target {};
	if (!Valid(request) || !IsMaterial(request.shardCode) || !FindInInventory(player, request.shardId, &shard) || shard.code != request.shardCode) {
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
	if (CountOf(shard) != sockets::Count::Known || CountOf(target) != sockets::Count::Known) {
		return "a stack's count does not read back";
	}
	ReadJob read {.info = &target, .materialCode = shard.code, .shardClass = static_cast<int32_t>(shard.classId),
	              .asked = Ask(shard.code, target)};
	if (read.asked.socketLimit < 0) {
		return "the item's socket limit could not be read";
	}
	if (read.asked.playerLevel < 0) {
		return "the player's level could not be read";
	}
	const auto judge = [](const D2RL::PluginContext*, D2RL::Native::Unit* native, void* user) noexcept {
		auto* job = static_cast<ReadJob*>(user);
		Judge(reinterpret_cast<Unit*>(native), *job->info, job->materialCode, job->shardClass, job->material, job->asked, &job->judged);
	};
	const auto unit = [](const D2RL::PluginContext*, D2RL::Native::Unit* native, void* user) noexcept {
		*static_cast<Unit**>(user) = reinterpret_cast<Unit*>(native);
	};
	if ((!IsShard(shard.code) && g_items->editNativeItem(g_context, shard.handle, unit, &read.material) != items::Result::Success) ||
	    g_items->editNativeItem(g_context, target.handle, judge, &read) != items::Result::Success) {
		return "the item could not be read";
	}
	if (read.judged.reroll) {
		return UseReroll(shard, target, read.judged, guest);
	}
	if (read.judged.craft) {
		return UseInfusion(player, shard, target, read.judged, guest);
	}
	if (read.judged.socket) {
		return UseSockets(player, shard, target, read.judged, guest);
	}
	if (read.judged.orb) {
		return UseOrb(player, shard, target, read.judged, guest);
	}
	const odds::Plan& plan = read.judged.plan;
	const std::vector<odds::Row>& rows = read.judged.rows;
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
		const bool rare = pd2rx::rarebonus::MakesShardRare(row);
		const auto plain = pd2rx::rarebonus::WithoutMark(row);
		D2RL::ItemHandle made = D2RL::InvalidItemHandle;
		if (const auto status = Replace(player, shard, target, rare ? plain.bytes.data() : row, false, &made); status != items::Result::Success) {
			plog::Warn("shard: the new item was refused (%u); nothing was used", static_cast<uint32_t>(status));
			return "the new item was refused";
		}
		++g_replaced;
		if (rare) {
			RareJob bonus {.made = row, .playerId = owner.unitId};
			const auto status = g_items->editNativeItem(g_context, made, GiveRareBonus, &bonus);
			if (status != items::Result::Success || bonus.value < 0) {
				plog::Error("shard: a shard was used but the new rare got no corruption (%u)", static_cast<uint32_t>(status));
			} else if (bonus.value == 0) {
				plog::Error("shard: the new rare got only the mark, no bonus row matched");
			} else if (!bonus.shown) {
				plog::Warn("shard: the new rare's bonus was not sent to its player; it shows after a rejoin");
			}
			if (g_trace) {
				plog::Info("shard: the new rare got the bonus of row value %d", bonus.value);
			}
		}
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
	bool used = false;  // the left button still down reached an item: its release cancels nothing
	bool uncounted = false;  // the material's own count does not read back: the host takes no click of it
};
Arm g_arm {};
uintptr_t g_nextTicket = 0;
hidden::Answers g_answers;  // for the armed material
std::mutex g_answersGuard;  // a reply can come on the game thread

auto PanelsAllow() noexcept -> bool {
	for (const int id : Trading) {
		if (g_ui.panel(id) != 0) {
			return false;
		}
	}
	return g_ui.panel(PanelInventory) != 0;
}

auto ClientUnit(uint32_t id) noexcept -> Unit* {
	return d2r::Engine<Unit* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ClientFindUnit)(id, 4);
}

// While armed: Esc, a shut inventory, a trade, another game or a left click that reached no item puts the shard away
void Watch(const D2RL::PluginContext* context, void* token) noexcept {
	if (!Armed() || g_arm.ticket != reinterpret_cast<uintptr_t>(token)) {
		return;
	}
	const bool down = g_ui.key(VK_LBUTTON) != 0;
	if (g_arm.leftDown && !down) {
		g_arm.released = g_arm.used ? 0 : GetTickCount64();
		g_arm.used = false;
	}
	g_arm.leftDown = down;
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	items::ItemInfo material {};  // the stack ran out: put away
	if (g_inventory->getLocalPlayer(context, &player) != inv::Result::Success || !FindInInventory(player, g_arm.id, &material) || !PanelsAllow() || g_ui.key(VK_ESCAPE) != 0 || (g_arm.released != 0 && GetTickCount64() - g_arm.released > ClickMs) ||
	    g_threads->runOnUiThread(context, Watch, token) != D2RL::Threads::Result::Success) {
		g_arm = {};
		return;
	}
	g_arm.uncounted = CountOf(material, ClientUnit(g_arm.id)) != sockets::Count::Known;
}

// What the host says of an item this game does not fully know, for the armed material. Called each time the tooltip is drawn.
auto Hidden(const items::ItemInfo& info, Unit* unit) -> hidden::View {
	if ((info.stateFlags & items::ItemStateIdentified) != 0 && !(craft::IsInfusion(g_arm.code) && hidden::LevelMissing(info.itemLevel))) {
		return {hidden::State::Known};
	}
	hidden::View view;
	{
		std::lock_guard lock(g_answersGuard);
		view = g_answers.Look({info.runtimeId, info.code, info.x, info.y}, GetTickCount64());
	}
	if (view.ask == 0) {
		return view;
	}
	const Question question {view.ask, {g_arm.id, g_arm.code, info.runtimeId, info.code, info.x, info.y}};
	if (g_trace) {
		plog::Info("shard: question %u, %s item %u: this game sees facts %#x, level %u", question.serial,
		           (info.stateFlags & items::ItemStateIdentified) != 0 ? "identified" : "unidentified", info.runtimeId, FactsOf(unit), info.itemLevel);
	}
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (CurrentRole() == Role::Guest) {
		AskHost(question);
	} else if (CurrentRole() == Role::Host && g_inventory->getLocalPlayer(g_context, &player) == inv::Result::Success) {
		AskSelf(player, question);
	}
	return view;
}

// `known`, when asked for: whether the host has told its part of an unidentified item. Without it only a refusal is sure.
auto JudgeClient(const items::ItemInfo& info, Judged* out, hidden::State* known = nullptr) -> bool {
	Unit* unit = ClientUnit(info.runtimeId);
	if (unit == nullptr) {
		return false;
	}
	Asked asked = Ask(g_arm.code, info);
	if (asked.socketLimit < 0 || asked.playerLevel < 0) {
		return false;
	}
	const hidden::View view = Hidden(info, unit);
	asked.told = view.facts;
	if (known != nullptr) {
		// An identified item only lacks its level: without an answer the line is left out
		*known = view.state == hidden::State::Unanswered && (info.stateFlags & items::ItemStateIdentified) != 0 ? hidden::State::Known : view.state;
	}
	Judge(unit, info, g_arm.code, g_arm.classId, ClientUnit(g_arm.id), asked, out);
	out->count = g_arm.uncounted ? sockets::Count::Unknown : CountOf(info, unit);
	if (out->Refused()) {
		return true;
	}
	if (out->craft && hidden::LevelMissing(info.itemLevel) && hidden::LevelIn(asked.told) == 0) {
		out->craftPlan.level = 0;
	}
	if (BottomRow(info) >= d2r::CharmFirstRow && inventory_lock::IsLocked()) {
		out->plan = {odds::Refusal::Locked};
		out->orbPlan = {orb::Refusal::Locked};
		out->socketPlan = {sockets::Refusal::Locked};
		out->craftPlan = {craft::Refusal::Locked};
		out->rerollRefusal = reroll::Refusal::Locked;
	} else if (out->orb && out->facts.stacked && !Room(info)) {
		out->orbPlan = {orb::Refusal::NoRoom};
	}
	return true;
}

// The game's string, kept once found: a tooltip is drawn every frame. UI thread.
auto GameText(const std::string& key) -> std::string {
	static std::map<std::string, std::string> known;
	if (const auto at = known.find(key); at != known.end()) {
		return at->second;
	}
	char text[256] {};
	const std::string full = "d2r:" + key;
	if (g_strings->getStringByKey(g_context, full.c_str(), text, sizeof(text), nullptr) != D2RL::Localization::Result::Success) {
		text[0] = '\0';
	}
	return known.emplace(key, text).first->second;
}

void __cdecl Tooltip(const D2RL::PluginContext* context, D2RL::SharedEvents::ItemTooltipEvent* event, void*) noexcept {
	if (event == nullptr || event->structSize < D2RL::SharedEvents::ItemTooltipEventRequiredSize || event->text == nullptr) {
		return;
	}
	items::ItemInfo info {.structSize = items::ItemInfoSize};
	if (g_items->getItemInfo(context, event->item, &info) != items::Result::Success) {
		return;
	}
	std::string text;
	if (!Armed()) {
		if (IsShard(info.code) || !IsMaterial(info.code)) {
			return;
		}
		text = orb::IsMapItem(info.code)          ? orb::Description()
		       : craft::IsInfusion(info.code)     ? craft::Description()
		       : info.code == reroll::DemonicCube ? reroll::Description()
		                                          : sockets::Description(info.code);
	} else if (info.container != C::Inventory) {
		return;
	} else if (info.runtimeId == g_arm.id) {
		text = orb::IsMapItem(info.code)          ? orb::ArmedText()
		       : craft::IsInfusion(info.code)     ? craft::ArmedText()
		       : info.code == reroll::DemonicCube ? reroll::ArmedText()
		       : sockets::IsMaterial(info.code)   ? sockets::ArmedText(info.code, static_cast<int>(info.quantity))
		                                          : odds::Coloured(odds::Gold, "Now click an item to corrupt it");
	} else {
		Judged judged;
		hidden::State known {};
		if (!JudgeClient(info, &judged, &known) || (known == hidden::State::Waiting && !judged.Refused())) {
			return;
		}
		text = known == hidden::State::Unanswered && !judged.Refused() ? hidden::UnansweredText()
		       : judged.reroll ? reroll::TargetText(judged.rerollRefusal, judged.rerollFacts)
		       : judged.craft  ? craft::TargetText(judged.craftPlan, judged.craftFacts.filled, g_bonuses, GameText)
		       : judged.socket ? sockets::TargetText(judged.socketPlan, g_arm.code)
		       : judged.orb  ? orb::TargetText(judged.orbPlan, judged.facts)
		                     : odds::TargetText(judged.plan, judged.rows, judged.target);
		text = sockets::CountedText(judged.count, judged.Refused(), std::move(text));
	}
	if (!text.empty() && text.size() < event->capacity) {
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
	std::snprintf(out, size, "right-click corruption: %u done, %u of them replaced the item, %u map orbs and materials used, %u items given sockets, %u crafted, %u rerolled, %u refused by the host",
	              g_done.load(), g_replaced.load(), g_orbs.load(), g_socketed.load(), g_crafted.load(), g_rerolled.load(), g_refused.load());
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
	    context->QueryService(&g_stats) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasStatServiceField(g_stats, D2RL::StatServiceForEachStatFieldEnd) ||
	    context->QueryService(&g_rules) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasGameRuleServiceField(g_rules, D2RL::GameRuleServiceRequiredSize) ||
	    context->QueryService(&g_strings) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLocalizationServiceField(g_strings, D2RL::LocalizationServiceRequiredSize) ||
	    context->QueryService(&events) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceRequiredSize)) {
		std::snprintf(report, size, "FAILED (an item, inventory, thread, unit, stat, game rule, localization or shared event service is missing)");
		return;
	}
	std::string properties;
	if (propids::ReadExcel(context, "properties.txt", &properties)) {
		const auto ids = propids::Parse(properties);
		const auto sock = ids.find("sock");
		g_sockProp = sock != ids.end() ? sock->second : -1;
		const auto event = ids.find("map-force-event-l");
		g_forceEventProp = event != ids.end() ? event->second : -1;
	}
	if (g_sockProp < 0) {
		std::snprintf(report, size, "FAILED (properties.txt not read, or no sock property)");
		return;
	}
	if (std::string stats, skills, skillDesc; propids::ReadExcel(context, "itemstatcost.txt", &stats) && propids::ReadExcel(context, "skills.txt", &skills) &&
	                                          propids::ReadExcel(context, "skilldesc.txt", &skillDesc)) {
		g_bonuses = bonus::Parse(properties, stats, skills, skillDesc);
	} else {
		plog::Warn("shard: the infusions' bonuses have no wording (a table was not read)");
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
	if (!context->RegisterConsoleCommand("shard-trace", TraceCommand, "`shard-trace on|off` (dev) logs each shard corruption's roll, each map orb, material, socket, infusion and Demonic Cube use and each refusal.")) {
		plog::Warn("shard-trace: the console command is not registered");
	}
	g_ui = ui;  // last: RightClick arms nothing without it
	std::snprintf(report, size, "right-click a Worldstone Shard, a map orb, a map material, a Larzuk item, a craft infusion or a Demonic Cube, then click an inventory item (guests too)");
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

auto ReadFacts(D2RL::PlayerHandle player, const Request& request, uint32_t* facts) noexcept -> bool {
	items::ItemInfo material {}, target {};
	if (g_ui.key == nullptr || !Valid(request) || !IsMaterial(request.shardCode) || !FindInInventory(player, request.shardId, &material) ||
	    material.code != request.shardCode || !FindInInventory(player, request.targetId, &target) || target.code != request.targetCode ||
	    target.x != request.x || target.y != request.y) {
		return false;
	}
	const auto read = [](const D2RL::PluginContext*, D2RL::Native::Unit* native, void* user) noexcept {
		*static_cast<uint32_t*>(user) = FactsOf(reinterpret_cast<Unit*>(native));
	};
	if (g_items->editNativeItem(g_context, target.handle, read, facts) != items::Result::Success) {
		return false;
	}
	*facts = hidden::WithLevel(*facts, target.itemLevel) & hidden::Needed(material.code);
	return true;
}

void Learn(const Reply& reply) noexcept {
	bool taken = false;
	{
		std::lock_guard lock(g_answersGuard);
		taken = g_answers.Learn(reply.serial, reply.facts);
	}
	if (taken && g_trace) {
		plog::Info("shard: question %u: the host says facts %#x", reply.serial, reply.facts);
	}
}

auto Armed() noexcept -> bool { return g_arm.id != 0 && g_arm.session == Session(); }

auto ArmedCode() noexcept -> uint32_t { return Armed() ? g_arm.code : 0; }

auto Tracing() noexcept -> bool { return g_trace; }

void PutAway() noexcept { g_arm = {}; }

auto RightClick(uint32_t unitId) noexcept -> bool {
	const uint32_t was = Armed() ? g_arm.id : 0;
	g_arm = {};
	if (g_ui.key == nullptr) {
		return false;
	}
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	items::ItemInfo info {};
	if (g_inventory->getLocalPlayer(g_context, &player) != inv::Result::Success || !FindInInventory(player, unitId, &info) || !IsMaterial(info.code)) {
		return false;
	}
	if (was == unitId) {
		return true;  // put away
	}
	if (!PanelsAllow() || !CursorEmpty(player) || CurrentRole() == Role::None || (info.code == reroll::DemonicCube && RerollService() == nullptr)) {
		return false;
	}
	g_arm = {.id = unitId, .code = info.code, .classId = static_cast<int32_t>(info.classId), .session = Session(), .ticket = ++g_nextTicket,
	         .leftDown = g_ui.key(VK_LBUTTON) != 0};
	if (g_threads->runOnUiThread(g_context, Watch, reinterpret_cast<void*>(g_arm.ticket)) != D2RL::Threads::Result::Success) {
		g_arm = {};
		return false;
	}
	{
		std::lock_guard lock(g_answersGuard);
		g_answers.Clear();
	}
	g_ui.sound(SoundReady);
	return true;
}

auto LeftClick(const items::ItemInfo& item, uint32_t modifiers) noexcept -> bool {
	if (!Armed()) {
		return false;
	}
	Judged judged;
	// Shift keeps anything but a shard armed, after a refused item too
	const bool keep = !IsShard(g_arm.code) && modifiers == D2RL::ItemInteractions::ModifierBit(D2RL::ItemInteractions::Modifier::Shift);
	const bool ours = (modifiers == 0 || keep) && item.container == C::Inventory;
	const bool go = ours && item.runtimeId != g_arm.id && JudgeClient(item, &judged) && !judged.Refused() &&
	                judged.count == sockets::Count::Known;
	const Request request {g_arm.id, g_arm.code, item.runtimeId, item.code, item.x, item.y};
	if (ours && keep) {
		g_arm.released = 0;
		g_arm.used = g_arm.leftDown || g_ui.key(VK_LBUTTON) != 0;
	} else {
		g_arm = {};
	}
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (!go || g_inventory->getLocalPlayer(g_context, &player) != inv::Result::Success || !CursorEmpty(player)) {
		return ours;  // a refused item stays where it is, not on the cursor
	}
	{
		std::lock_guard lock(g_answersGuard);
		g_answers.Forget(item.runtimeId);  // the click can change it: ask again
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
