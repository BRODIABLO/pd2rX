// Native PD2 maps, B2 (#2361): the open map's monster and player stats (docs/research/pd2-native-maps/phase0-runtime.md,
// sections 2 and 3). Recovered from old core-maps map_stats.cpp (d50c5ecd^, #280/#382): when a map opens, each of its
// stats goes by the route table (native_stats.h) into this game's monster or player list (or the area entries B3
// applies, kept in D2R's per-game counters). A hostile monster spawning in a native map level gets
// the monster list, and a player standing in one the player list, as a stat list of state `map` (244); a player outside
// the map levels loses it.
//
// The PluginSDK does the rest (BRODIABLO/Diablo#1576), no hook: its monster spawned notice gives a new monster its list,
// its host frame callback watches the players' levels, and its timed states carry the lists. A request holds 16 stats;
// setTimedStateStat adds the others to the same list.
#include "require_entries.h"
#include "native_stats.h"

#include "native_area.h"
#include "native_map.h"
#include "native_map_panel.h"
#include "part_registry.h"

#include "log.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/encounters.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <utility>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;
using native_stats::Route;

using native_stats::ListStat;
using native_stats::MaxEntries;

namespace combat = D2RL::Combat;
namespace encounters = D2RL::Encounters;
namespace stats = D2RL::Stats;
namespace tables = D2RL::DataTables;
namespace threads = D2RL::Threads;
namespace units = D2RL::Units;

// The area entries' counter keys, 'N' 'M' <list> <entry> (native_map.h's NM prefix): list 'r' holds slot << 16, 'R' the
// value; entry 0xff of 'r' the count. B3's ApplyMapArea reads them. No clash with NMLV/NMTR/NMOW.
constexpr auto Key(char list, int entry) noexcept -> uint32_t {
	return 0x4e4d0000u | static_cast<uint32_t>(static_cast<uint8_t>(list)) << 8 | static_cast<uint32_t>(entry & 0xff);
}

// The open map's lists for one host game, named by its session generation (one map per game, one host game per process).
// Host game thread only.
struct MapLists {
	uint64_t generation;
	ListStat monster[MaxEntries], player[MaxEntries];
	int monsters, players;
};
MapLists g_lists {};

const D2RL::PluginContext* g_context = nullptr;
const D2RL::CombatService* g_combat = nullptr;
const D2RL::StatService* g_stats = nullptr;
const D2RL::DataTableService* g_tables = nullptr;
const D2RL::UnitService* g_units = nullptr;

std::atomic<bool> g_on {false};  // the part installed
// Status counters (the game check's proof, read on the status command only)
std::atomic<uint32_t> g_routed {0}, g_monsters {0}, g_playersOn {0}, g_playersOff {0};
std::atomic<int32_t> g_lastLevel {0}, g_lastCounts[3] {};  // the last routed map: its level and m/p/r entry counts

std::atomic<uint32_t> g_refused {0};  // an SDK call that did not do its part
constexpr uint32_t LogLimit = 8;      // a line costs a disk flush on the game thread

void Refused(const char* what, int32_t stat, int result) noexcept {
	if (g_refused.fetch_add(1) < LogLimit) {
		plog::Warn("native map stats: %s refused (stat %d, result %d)", what, stat, result);
	}
}

auto Counter(Game* game, uint32_t key) noexcept -> int32_t* {
	return d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::sig::GameCounter)(
		reinterpret_cast<uint8_t*>(game) + d2r::rva::GameCounters, &key);
}

auto Count(Game* game) noexcept -> int32_t {
	const int32_t* count = Counter(game, Key('r', 0xff));
	return count != nullptr ? *count : 0;
}

void PushArea(Game* game, int32_t slot, int32_t value) noexcept {
	// Each Counter call may insert, so no pointer is kept across another call.
	const int32_t n = Count(game);
	int32_t* packed = n < MaxEntries ? Counter(game, Key('r', n)) : nullptr;
	if (packed != nullptr) {
		*packed = slot << 16;
	}
	int32_t* stored = packed != nullptr ? Counter(game, Key('R', n)) : nullptr;
	if (stored != nullptr) {
		*stored = value;
	}
	int32_t* count = stored != nullptr ? Counter(game, Key('r', 0xff)) : nullptr;
	if (count == nullptr) {
		plog::Warn("native map stats: area list full, slot %d dropped", slot);
		return;
	}
	*count = n + 1;
}

void Push(ListStat (&list)[MaxEntries], int& count, int32_t stat, int32_t layer, int32_t value) noexcept {
	if (count == MaxEntries) {
		plog::Warn("native map stats: list full, stat %d dropped", stat);
		return;
	}
	list[count++] = {stat, layer, value};
}

auto Generation(const D2RL::PluginContext* context) noexcept -> uint64_t {
	units::SessionInfo session {.structSize = units::SessionInfoSize};
	return g_units->getSessionInfo(context, &session) == units::Result::Success ? session.generation : 0;
}

auto HasMapState(const D2RL::PluginContext* context, D2RL::UnitHandle unit) noexcept -> bool {
	bool active = false;
	return g_stats->hasState(context, unit, native_map::MapState, &active) == stats::Result::Success && active;
}

// PD2's 0x1038aa00: the unit's state-`map` stat list, without an end. The caller checked that it has none.
auto Give(const D2RL::PluginContext* context, D2RL::UnitHandle unit, const native_stats::StatList& list) noexcept -> bool {
	combat::TimedStateRequest request {.structSize = combat::TimedStateRequestSize, .unit = unit, .stateId = native_map::MapState};
	request.statCount = static_cast<uint32_t>(std::min<int>(list.count, combat::MaxTimedStateStats));
	for (uint32_t i = 0; i < request.statCount; ++i) {
		const ListStat& s = list.stats[i];
		request.stats[i] = {static_cast<uint32_t>(s.id), static_cast<uint32_t>(s.layer), s.value, 0};
	}
	combat::TimedStateResult result {.structSize = combat::TimedStateResultSize};
	const auto applied = g_combat->applyTimedState(context, &request, &result);
	if (applied != combat::Result::Success || result.listId == 0) {
		Refused("the list", 0, static_cast<int>(applied));
		return false;
	}
	for (int i = combat::MaxTimedStateStats; i < list.count; ++i) {
		const ListStat& s = list.stats[i];
		const auto set = g_combat->setTimedStateStat(context, unit, result.listId, static_cast<uint32_t>(s.id),
		                                             static_cast<uint32_t>(s.layer), s.value);
		if (set != combat::Result::Success) {
			Refused("a stat past the 16th", s.id, static_cast<int>(set));
		}
	}
	return true;
}

auto Take(const D2RL::PluginContext* context, D2RL::UnitHandle unit) noexcept -> bool {
	stats::StatListInfo info {.structSize = stats::StatListInfoSize};
	const auto found = g_stats->getStateInfo(context, unit, native_map::MapState, &info);
	const auto ended = found == stats::Result::Success ? g_combat->endTimedState(context, unit, info.listId) : combat::Result::NotFound;
	if (ended != combat::Result::Success) {
		Refused("the list's end", 0, static_cast<int>(ended));
		return false;
	}
	return true;
}

// PD2's level-change hook 0x1038b000, checked every frame: a living player in a native map level has the player list,
// elsewhere not.
void PlayerFrame(const D2RL::PluginContext* context, D2RL::UnitHandle player, uint64_t generation) noexcept {
	units::UnitInfo info {.structSize = units::UnitInfoSize};
	if (g_units->getUnitInfo(context, player, &info) != units::Result::Success || (info.flags & units::UnitDeadOrDying) != 0) {
		return;
	}
	const bool has = HasMapState(context, player);
	if (!native_map::IsNativeMapLevel(static_cast<int32_t>(info.levelId))) {
		g_playersOff += has && Take(context, player) ? 1 : 0;
	} else if (!has && g_lists.generation == generation && g_lists.players > 0) {
		static native_stats::StatList list;  // 2 KB, host game thread only
		native_stats::BuildList(g_lists.player, g_lists.players, nullptr, list);
		g_playersOn += Give(context, player, list) ? 1 : 0;
	}
}

void HostFrame(const D2RL::PluginContext* context, const threads::HostFrameEvent* event, void*) noexcept {
	struct Players {
		D2RL::UnitHandle unit[8];
		int count;
	} players {};
	const auto collect = [](const D2RL::PluginContext*, const units::PlayerInfo* info, void* user) noexcept {
		auto& found = *static_cast<Players*>(user);
		if ((info->flags & units::PlayerHasUnit) != 0 && found.count < static_cast<int>(std::size(found.unit))) {
			found.unit[found.count++] = info->unit;
		}
		return units::Visit::Continue;
	};
	if (event == nullptr || g_units->forEachPlayer(context, collect, &players, nullptr) != units::Result::Success) {
		return;
	}
	for (int i = 0; i < players.count; ++i) {
		PlayerFrame(context, players.unit[i], event->generation);
	}
}

// monstats `Align` in the monster's tables, 0 for hostile; -1 when it cannot be read
auto Alignment(const D2RL::PluginContext* context, D2RL::UnitHandle monster, uint32_t classId) noexcept -> int64_t {
	tables::Bank bank {};
	tables::RowView row {.structSize = tables::RowViewSize};
	tables::ColumnInfo column {.structSize = tables::ColumnInfoSize};
	if (g_tables->getUnitBank(context, monster, &bank) != tables::Result::Success ||
	    g_tables->getRow(context, bank, tables::TableId::MonStats, classId, &row) != tables::Result::Success ||
	    g_tables->getColumnInfo(context, tables::TableId::MonStats, "Align", &column) != tables::Result::Success) {
		return -1;
	}
	tables::ColumnValue value {.structSize = tables::ColumnValueSize, .type = column.type};
	return g_tables->readColumn(context, &row, &column, &value) == tables::Result::Success ? value.integer : -1;
}

auto Read(const D2RL::PluginContext* context, D2RL::UnitHandle unit, uint32_t stat, stats::ValueKind kind) noexcept -> int32_t {
	int32_t value = 0;
	return g_stats->readStat(context, unit, stat, 0, kind, &value) == stats::Result::Success ? value : 0;
}

// PD2's monster spawn hook 0x1038af90: a hostile monster spawning in a map area gets the monster list. PD2 gives a
// monster with a monstats Align an empty list under the state.
// shortcut: an aligned monster gets no list and no state; upgrade if something reads the map state on minions
void MonsterSpawned(const D2RL::PluginContext* context, const encounters::MonsterSpawnedEvent* event, void*) noexcept {
	using namespace d2r::rva;
	if (event == nullptr || !native_map::IsNativeMapLevel(event->levelId) || g_lists.monsters == 0 ||
	    g_lists.generation != Generation(context) || HasMapState(context, event->monster) ||
	    Alignment(context, event->monster, event->classId) != 0) {
		return;
	}
	using Kind = stats::ValueKind;
	native_stats::Fighter monster {Read(context, event->monster, StatMinDamage, Kind::Effective),
	                               Read(context, event->monster, StatMaxDamage, Kind::Effective),
	                               Read(context, event->monster, StatMaxLife, Kind::Effective),
	                               Read(context, event->monster, StatMaxLife, Kind::Base)};
	const int32_t before = monster.baseMaxLife;
	static native_stats::StatList list;  // 2 KB, host game thread only
	native_stats::BuildList(g_lists.monster, g_lists.monsters, &monster, list);
	if (monster.baseMaxLife != before) {
		const auto set = g_stats->setStat(context, event->monster, StatMaxLife, 0, monster.baseMaxLife);
		if (set != stats::Result::Success) {
			Refused("a monster's max life", StatMaxLife, static_cast<int>(set));
		}
	}
	g_monsters += Give(context, event->monster, list) ? 1 : 0;
}

// Null when the services and both callbacks are in, else why not
auto Listen(const D2RL::PluginContext* context) noexcept -> const char* {
	constexpr auto Ok = D2RL::ServiceQueryResult::Success;
	const D2RL::EncounterService* spawns = nullptr;
	const D2RL::ThreadService* frames = nullptr;
	if (context->QueryService(&g_combat) != Ok || !D2RL::HasCombatServiceField(g_combat, D2RL::CombatServiceSetTimedStateStatFieldEnd)) {
		return "no timed state service";
	}
	if (context->QueryService(&g_stats) != Ok || !D2RL::HasStatServiceField(g_stats, D2RL::StatServiceGetStateInfoFieldEnd)) {
		return "no state list service";
	}
	if (context->QueryService(&g_tables) != Ok || !D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceReadColumnFieldEnd)) {
		return "no table column service";
	}
	if (context->QueryService(&g_units) != Ok || !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceGetSessionInfoFieldEnd)) {
		return "no unit service";
	}
	if (context->QueryService(&spawns) != Ok ||
	    !D2RL::HasEncounterServiceField(spawns, D2RL::EncounterServiceRegisterMonsterSpawnedListenerFieldEnd)) {
		return "no monster spawned service";
	}
	if (context->QueryService(&frames) != Ok || !D2RL::HasThreadServiceField(frames, D2RL::ThreadServiceRegisterHostFrameCallbackFieldEnd)) {
		return "no host frame service";
	}
	const encounters::MonsterSpawnedListenerRegistration spawned {
		.structSize = encounters::MonsterSpawnedListenerRegistrationSize, .callback = MonsterSpawned};
	encounters::ListenerHandle listener = encounters::InvalidListenerHandle;
	if (spawns->registerMonsterSpawnedListener(context, &spawned, &listener) != encounters::Result::Success) {
		return "monster spawned listener refused";
	}
	const threads::HostFrameCallbackRegistration frame {
		.structSize = threads::HostFrameCallbackRegistrationSize, .everyFrames = 1, .callback = HostFrame};
	threads::CallbackHandle handle = threads::InvalidCallbackHandle;
	return frames->registerHostFrameCallback(context, &frame, &handle) == threads::Result::Success ? nullptr : "host frame callback refused";
}

void InstallNativeStatsPart(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	const char* why = d2r::sig::GameCounter.state == sigscan::State::Ok ? Listen(context) : "GameCounter is unresolved";
	g_context = context;
	g_on = why == nullptr;
	std::snprintf(report, size, "map stats%s%s%s", g_on ? " on (monster spawned listener, host frame callback)" : " FAILED (",
	              g_on ? "" : why, g_on ? "" : ")");
}

void NativeStatsCounters(char* out, size_t size) noexcept {
	std::snprintf(out, size,
	              "native map stats routed %u (last level %d: %d monster, %d player, %d area entries), monster lists %u, "
	              "player lists on %u, off %u, refused calls %u",
	              g_routed.load(), g_lastLevel.load(), g_lastCounts[0].load(), g_lastCounts[1].load(), g_lastCounts[2].load(),
	              g_monsters.load(), g_playersOn.load(), g_playersOff.load(), g_refused.load());
}

sigscan::Entry* const Uses[] = {&d2r::sig::GameCounter};
// Order 7: after nativeopen (6), whose red portal routes the stats
parts::PartReg r7(7, "nativestats", InstallNativeStatsPart, Uses);
parts::CountersReg c7(7, NativeStatsCounters);

}  // namespace

namespace native_stats {

void RouteMapStats(Game* game, Unit* item, int32_t level) noexcept {
	if (!g_on || game == nullptr || item == nullptr) {
		return;
	}
	// A new map replaces the last one's lists. Units that already have a list keep it until they lose it.
	if (int32_t* areas = Counter(game, Key('r', 0xff)); areas != nullptr) {
		*areas = 0;
	}
	g_lists.generation = Generation(g_context);
	g_lists.monsters = g_lists.players = 0;
	if (g_lists.generation == 0) {
		plog::Error("native map stats: no host session, the map gives monsters and players no stats");
	}
	const auto toMonsters = [](int32_t stat, int32_t layer, int32_t value) noexcept {
		Push(g_lists.monster, g_lists.monsters, stat, layer, value);
	};
	const uint8_t* list = d2r::Engine<const uint8_t* (*)(Unit*, int32_t, int32_t) noexcept>(d2r::rva::UnitFlagList)(item, 0, 0x40);
	struct Entry {
		int32_t layer, stat, value, extra;
	};
	const auto* entries = list != nullptr ? At<const Entry*>(list, d2r::rva::ListEntries) : nullptr;
	const uint64_t count = entries != nullptr ? At<uint64_t>(list, d2r::rva::ListCount) : 0;
	native_map_panel::Stat display[native_map_panel::MaxStats];
	size_t displayed = 0;
	for (uint64_t i = 0; i < count; ++i) {
		if (displayed < native_map_panel::MaxStats) {
			display[displayed++] = {entries[i].stat, entries[i].layer, entries[i].value};
		}
		const Out o = RouteOf(entries[i].stat, entries[i].layer, entries[i].value);
		if (o.route == Route::Monster || o.route == Route::PhysAsExtra) {
			toMonsters(o.stat, o.layer, o.value);
		} else if (o.route == Route::Player) {
			Push(g_lists.player, g_lists.players, o.stat, o.layer, o.value);
		} else if (o.route == Route::Area) {
			PushArea(game, o.stat, o.value);
		}
	}
	// PD2's 0x1038b4d0 on the entry level: fortify, drop bonus and treacherous also give the monsters stats, after the
	// routed ones (B3, #2363). The other levels and Horazon's map get only the region (ApplyMapArea).
	native_stats::AreaValue area[MaxEntries];
	const int areaCount = native_stats::AreaEntries(game, area, MaxEntries);
	for (int i = 0; i < areaCount; ++i) {
		const int32_t v = area[i].value;
		if (area[i].slot == native_area::Fortify) {
			for (const auto& [stat, value] : {std::pair {native_stats::MaxHpPercent, 100}, {25, 40}, {329, 40}, {331, 40}, {330, 40},
			                                  {332, 40}, {357, 20}, {native_area::SkirmishStat, v}}) {
				toMonsters(stat, 0, value);  // max life %, damage %, the masteries, map_glob_skirmish_mode
			}
		} else if (area[i].slot == native_area::DropBonus) {
			toMonsters(native_area::DropBonusStat, 0, v);
		} else if (area[i].slot == native_area::Treacherous) {
			toMonsters(native_stats::MaxHpPercent, 0, 100);
			toMonsters(402, 0, v);  // treacherous
		}
	}
	native_map::ApplyMapArea(game, level);
	native_map_panel::Open(game, level, item, display, displayed);
	g_lastLevel = level;
	g_lastCounts[0] = g_lists.monsters, g_lastCounts[1] = g_lists.players, g_lastCounts[2] = Count(game);
	plog::Info("native map stats: level %d routes %llu stats: %d monster, %d player, %d area (%u maps)", level,
	           static_cast<unsigned long long>(count), g_lastCounts[0].load(), g_lastCounts[1].load(),
	           g_lastCounts[2].load(), ++g_routed);
}

auto AreaEntries(Game* game, AreaValue* out, int max) noexcept -> int {
	int n = 0;
	for (int32_t i = 0; game != nullptr && i < Count(game) && n < max; ++i) {
		// Each Counter call may insert, so the packed entry is read before the value is fetched.
		const int32_t* packed = Counter(game, Key('r', i));
		const int32_t slot = packed != nullptr ? static_cast<int32_t>(static_cast<uint32_t>(*packed) >> 16) : -1;
		const int32_t* value = slot >= 0 ? Counter(game, Key('R', i)) : nullptr;
		if (value != nullptr) {
			out[n++] = {slot, *value};
		}
	}
	return n;
}

}  // namespace native_stats
