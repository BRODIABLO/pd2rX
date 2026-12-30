// Native PD2 maps, B2 (#2361): the open map's monster and player stats (docs/research/pd2-native-maps/phase0-runtime.md,
// sections 2 and 3). Recovered from old core-maps map_stats.cpp (d50c5ecd^, #280/#382): when a map opens, each of its
// stats goes by the route table (native_stats.h) into this game's monster or player list (or the area entries B3
// applies), kept in D2R's per-game counters, never per process. A hostile monster spawning in a native map level gets
// the monster list, and a player standing in one the player list, as a stat list of state `map` (244); a player outside
// the map levels loses it.
//
// Monsters ride core-events' spawn core hook (map_open.cpp's OnSpawnCore calls MonsterSpawned): MonsterSpawned
// 0x494a60 is Cartographer's, and in pd2rX as it is, PluginSDK 0.6.0's monster spawned notice did not come for ordinary
// monsters at their first spawn (BRODIABLO/Diablo#1576). Why is not known: core-events' own RoomPopulate hook
// (map_events.cpp) may be what hides it (BRODIABLO/Diablo#1610). Players need no hook: the SDK's host frame
// callback watches their levels, and a timed state carries their list. A request holds 16 stats; setTimedStateStat adds
// the others to the same list.
#include "require_entries.h"
#include "native_stats.h"

#include "native_area.h"
#include "native_map.h"
#include "native_map_panel.h"
#include "part_registry.h"

#include "log.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <iterator>
#include <utility>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;
using native_stats::Held;
using native_stats::ListStat;
using native_stats::MaxEntries;
using native_stats::Route;
using native_stats::Step;

namespace combat = D2RL::Combat;
namespace stats = D2RL::Stats;
namespace threads = D2RL::Threads;
namespace units = D2RL::Units;

// Phys-as-extra (port 485-489, PD2 432-436): elemental damage of v% of the monster's physical damage. A length of 0
// (the stat's layer) takes the default.
struct Extra {
	int16_t stat;
	int16_t min, max, length, defaultLength;
};
constexpr Extra Extras[] = {
	{485, 50, 51, 0, 0},     // lightning
	{486, 54, 55, 56, 25},   // cold
	{487, 48, 49, 0, 0},     // fire
	{488, 57, 58, 59, 125},  // poison
	{489, 52, 53, 0, 0},     // magic
};

constexpr int32_t MaxHpPercent = 76;      // item_maxhp_percent: on a monster, PD2 scales its maxhp instead
constexpr int32_t MaxHpScaledMark = 485;  // PD2 marks that in the list with stat 432 (port 485) = 1

// The lists' counter keys, 'N' 'M' <list> <entry> (native_map.h's NM prefix): the lower-case list letter holds
// stat << 16 | layer, the upper-case one the value; entry 0xff of the lower-case one the count. 'm' monsters, 'p' players,
// 'r' the area entries (slot << 16, value) B3's ApplyMapArea reads. No clash with NMLV/NMTR/NMOW.
constexpr auto Key(char list, int entry) noexcept -> uint32_t {
	return 0x4e4d0000u | static_cast<uint32_t>(static_cast<uint8_t>(list)) << 8 | static_cast<uint32_t>(entry & 0xff);
}
constexpr auto Upper(char list) noexcept -> char {
	return static_cast<char>(list - 'a' + 'A');
}

std::atomic<bool> g_on {false};  // the part installed
// Status counters (the game check's proof, read on the status command only)
std::atomic<uint32_t> g_routed {0}, g_monsters {0}, g_playersOn {0}, g_playersOff {0};
std::atomic<int32_t> g_lastLevel {0}, g_lastCounts[3] {};  // the last routed map: its level and m/p/r entry counts

const D2RL::CombatService* g_combat = nullptr;
const D2RL::StatService* g_stats = nullptr;
const D2RL::UnitService* g_units = nullptr;
std::atomic<uint32_t> g_refused {0};  // an SDK call that did not do its part
uint64_t g_partList = 0;              // the last list that kept only a part of its stats (host game thread only)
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

auto Count(Game* game, char list) noexcept -> int32_t {
	const int32_t* count = Counter(game, Key(list, 0xff));
	return count != nullptr ? *count : 0;
}

auto LevelOf(Unit* unit) noexcept -> int32_t {
	using namespace d2r::rva;
	void* room = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(unit);
	return room != nullptr ? d2r::Engine<int32_t (*)(void*) noexcept>(d2r::sig::RoomLevelId)(room) : -1;
}

auto Push(Game* game, char list, int32_t stat, int32_t layer, int32_t value) noexcept -> void {
	// Each Counter call may insert, so no pointer is kept across another call.
	const int32_t n = Count(game, list);
	int32_t* packed = n < MaxEntries ? Counter(game, Key(list, n)) : nullptr;
	if (packed != nullptr) {
		*packed = stat << 16 | (layer & 0xffff);
	}
	int32_t* stored = packed != nullptr ? Counter(game, Key(Upper(list), n)) : nullptr;
	int32_t* count = stored != nullptr ? Counter(game, Key(list, 0xff)) : nullptr;
	if (count == nullptr) {
		plog::Warn("native map stats: list '%c' full, stat %d dropped", list, stat);
		return;
	}
	*stored = value;
	*count = n + 1;
}

// PD2's 0x1038aa00 phys-as-extra: (int)(v / 100.f * damage), from the monster's mindamage and maxdamage.
auto SetExtra(uint32_t dataFlag, void* list, Unit* monster, const Extra& e, int32_t layer, int32_t value) noexcept -> void {
	using namespace d2r::rva;
	const auto stat = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat);
	const auto set = d2r::Engine<void (*)(uint32_t, void*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetListStat);
	const float share = static_cast<float>(value) / 100.0f;
	const auto min = static_cast<int32_t>(share * static_cast<float>(stat(monster, StatMinDamage, 0)));
	const auto max = static_cast<int32_t>(share * static_cast<float>(stat(monster, StatMaxDamage, 0)));
	set(dataFlag, list, e.min, min != 0 ? min : 1, 0);  // the min goes through PD2's 0 -> 1 rule, the max does not
	set(dataFlag, list, e.max, max, 0);
	if (e.length != 0) {
		set(dataFlag, list, e.length, layer != 0 ? layer : e.defaultLength, 0);
	}
}

// PD2's 0x1038aa00: the unit's state-`map` stat list from a routed list, unless it has one. `clearResists` needs the list
// even when the map routes no stat.
auto Apply(Game* game, Unit* unit, char which, bool clearResists = false) noexcept -> bool {
	using namespace d2r::rva;
	const int32_t count = Count(game, which);
	if ((count <= 0 && !clearResists) || d2r::Engine<void* (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitStateList)(unit, native_map::MapState) != nullptr) {
		return false;
	}
	const int32_t type = At<int32_t>(unit, UnitType);
	const int32_t id = d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitId)(unit, __FILE__, __LINE__);
	void* list = d2r::Engine<void* (*)(int32_t, int32_t, int32_t, int32_t) noexcept>(d2r::sig::NewStatList)(0, 0, type, id);
	if (list == nullptr) {
		return false;
	}
	d2r::Engine<void (*)(void*, int32_t) noexcept>(d2r::sig::SetListState)(list, native_map::MapState);
	const uint32_t dataFlag = d2r::DataFlag(game);
	const auto set = d2r::Engine<void (*)(uint32_t, void*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetListStat);
	for (int32_t i = 0; i < count && i < MaxEntries; ++i) {
		const int32_t* packed = Counter(game, Key(which, i));
		const int32_t* stored = Counter(game, Key(Upper(which), i));
		if (packed == nullptr || stored == nullptr) {
			continue;
		}
		const int32_t stat = static_cast<int32_t>(static_cast<uint32_t>(*packed) >> 16);
		const int32_t layer = *packed & 0xffff;
		const int32_t value = *stored;
		const Extra* extra = nullptr;
		for (const Extra& e : Extras) {
			extra = e.stat == stat ? &e : extra;
		}
		if (extra != nullptr) {
			SetExtra(dataFlag, list, unit, *extra, layer, value);
		} else if (stat == MaxHpPercent && type == UnitMonster) {
			// Unsigned as in PD2, so a negative value would cap maxhp; no PD2 map rolls one.
			// shortcut: life stays as it was (PD2 raises only maxhp); upgrade if play shows monsters spawning hurt
			const auto maxhp = static_cast<uint32_t>(
				d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(unit, StatMaxLife, 0));
			uint64_t scaled = maxhp + static_cast<uint64_t>(maxhp / 100) * static_cast<uint32_t>(value);
			scaled = scaled > 0x7fffffffu ? 0x7fffffffu : scaled;
			d2r::Engine<void (*)(Unit*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetUnitStat)(unit, StatMaxLife,
			                                                                             static_cast<int32_t>(scaled), 0);
			set(dataFlag, list, MaxHpScaledMark, 1, 0);
		} else if (type == UnitMonster && native_area::ReadAtDeath(stat)) {
			d2r::Engine<void (*)(Unit*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetUnitStat)(unit, stat, value != 0 ? value : 1, layer);
		} else {
			set(dataFlag, list, stat, value != 0 ? value : 1, layer);
		}
	}
	if (clearResists) {
		for (const int32_t stat : native_stats::ClearedResists) {
			// The list is not attached yet, so this is the monster's own resist; the entry replaces a map's
			const int32_t offset = native_stats::ResistOffset(
				d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(unit, stat, 0));
			if (offset != 0) {
				set(dataFlag, list, stat, offset, 0);
			}
		}
	}
	d2r::Engine<void (*)(Unit*, void*, int32_t) noexcept>(d2r::sig::AttachStatList)(unit, list, 1);
	d2r::Engine<void (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::SetStateBit)(unit, native_map::MapState, 1);  // AttachStatList does not (#630)
	d2r::Engine<void (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::SetStateGfxFlag)(unit, native_map::MapState, 1);
	return true;
}

// The open map's player list, read from the game's counters
struct Routed {
	ListStat stats[MaxEntries];
	int count;
};
void ReadPlayerList(const D2RL::PluginContext*, D2RL::Native::Game* native, D2RL::Native::Unit*, void* user) noexcept {
	auto* game = reinterpret_cast<Game*>(native);
	auto& routed = *static_cast<Routed*>(user);
	const int32_t count = std::min<int32_t>(Count(game, 'p'), MaxEntries);
	for (int32_t i = 0; i < count; ++i) {
		// Each Counter call may insert, so the packed entry is read before the value is fetched.
		const int32_t* packed = Counter(game, Key('p', i));
		const int32_t entry = packed != nullptr ? *packed : 0;
		const int32_t* value = packed != nullptr ? Counter(game, Key('P', i)) : nullptr;
		if (value != nullptr) {
			routed.stats[routed.count++] = {static_cast<int32_t>(static_cast<uint32_t>(entry) >> 16), entry & 0xffff, *value};
		}
	}
}

auto Take(const D2RL::PluginContext* context, D2RL::UnitHandle player, uint64_t listId) noexcept -> bool {
	const auto ended = g_combat->endTimedState(context, player, listId);
	if (ended != combat::Result::Success) {
		Refused("the list's end", 0, static_cast<int>(ended));
	}
	return ended == combat::Result::Success;
}

// PD2's 0x1038aa00 for a player: the state-`map` stat list, without an end. The caller checked that the player has none.
// False when the player did not get the whole list; the next frame tries again.
auto Give(const D2RL::PluginContext* context, D2RL::UnitHandle player) noexcept -> bool {
	Routed routed {};
	if (g_units->withNativeUnit(context, player, ReadPlayerList, &routed) != units::Result::Success || routed.count == 0) {
		return false;
	}
	native_stats::StatList list {};
	native_stats::BuildPlayerList(routed.stats, routed.count, list);
	combat::TimedStateRequest request {.structSize = combat::TimedStateRequestSize, .unit = player, .stateId = native_map::MapState};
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
	const auto set = [&](const ListStat& s) noexcept {
		const auto done = g_combat->setTimedStateStat(context, player, result.listId, static_cast<uint32_t>(s.id),
		                                              static_cast<uint32_t>(s.layer), s.value);
		if (done != combat::Result::Success) {
			Refused("a stat past the 16th", s.id, static_cast<int>(done));
		}
		return done == combat::Result::Success;
	};
	const auto end = [&]() noexcept { g_partList = Take(context, player, result.listId) ? g_partList : result.listId; };
	return native_stats::AddRest(list, combat::MaxTimedStateStats, set, end);
}

// The list itself, as PD2R's player tick tested it: the state's bit can be on without a list.
auto HeldList(const D2RL::PluginContext* context, D2RL::UnitHandle player, uint64_t* listId) noexcept -> Held {
	stats::StatListInfo info {.structSize = stats::StatListInfoSize};
	const auto found = g_stats->getStateInfo(context, player, native_map::MapState, &info);
	if (found != stats::Result::Success) {
		return found == stats::Result::NotFound ? Held::None : Held::Unknown;
	}
	*listId = info.listId;
	return info.listId == g_partList ? Held::Part : Held::Whole;
}

// PD2's level-change hook 0x1038b000, checked every frame: a living player in a native map level has the player list,
// elsewhere not.
void PlayerFrame(const D2RL::PluginContext* context, D2RL::UnitHandle player) noexcept {
	units::UnitInfo info {.structSize = units::UnitInfoSize};
	if (g_units->getUnitInfo(context, player, &info) != units::Result::Success || (info.flags & units::UnitDeadOrDying) != 0) {
		return;
	}
	uint64_t listId = 0;
	const Held held = HeldList(context, player, &listId);
	switch (native_stats::NextStep(native_map::IsNativeMapLevel(static_cast<int32_t>(info.levelId)), held)) {
	case Step::Give:
		g_playersOn += Give(context, player) ? 1 : 0;
		break;
	case Step::Take:
		// a part list was never counted on
		g_playersOff += Take(context, player, listId) && held == Held::Whole ? 1 : 0;
		break;
	case Step::Nothing:
		break;
	}
}

void HostFrame(const D2RL::PluginContext* context, const threads::HostFrameEvent*, void*) noexcept {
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
	if (g_units->forEachPlayer(context, collect, &players, nullptr) != units::Result::Success) {
		return;
	}
	for (int i = 0; i < players.count; ++i) {
		PlayerFrame(context, players.unit[i]);
	}
}

// Null when the services and the callback are in, else why not
auto WatchPlayers(const D2RL::PluginContext* context) noexcept -> const char* {
	constexpr auto Ok = D2RL::ServiceQueryResult::Success;
	const D2RL::ThreadService* frames = nullptr;
	if (context->QueryService(&g_combat) != Ok || !D2RL::HasCombatServiceField(g_combat, D2RL::CombatServiceSetTimedStateStatFieldEnd)) {
		return "no timed state service";
	}
	if (context->QueryService(&g_stats) != Ok || !D2RL::HasStatServiceField(g_stats, D2RL::StatServiceGetStateInfoFieldEnd)) {
		return "no state list service";
	}
	if (context->QueryService(&g_units) != Ok || !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativeUnitFieldEnd)) {
		return "no unit service";
	}
	if (context->QueryService(&frames) != Ok || !D2RL::HasThreadServiceField(frames, D2RL::ThreadServiceRegisterHostFrameCallbackFieldEnd)) {
		return "no host frame service";
	}
	const threads::HostFrameCallbackRegistration frame {
		.structSize = threads::HostFrameCallbackRegistrationSize, .everyFrames = 1, .callback = HostFrame};
	threads::CallbackHandle handle = threads::InvalidCallbackHandle;
	return frames->registerHostFrameCallback(context, &frame, &handle) == threads::Result::Success ? nullptr : "host frame callback refused";
}

void InstallNativeStatsPart(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	if (d2r::sig::GameCounter.state != sigscan::State::Ok) {
		std::snprintf(report, size, "FAILED (a signature is unresolved), no map stats");
		return;
	}
	const char* why = WatchPlayers(context);
	g_on = true;  // monsters ride map_open.cpp's spawn core hook, whichever way the players went
	std::snprintf(report, size, "monster map stats on the spawn core, player map stats%s%s%s",
	              why == nullptr ? " on the host frame callback" : " FAILED (", why == nullptr ? "" : why, why == nullptr ? "" : ")");
}

void NativeStatsCounters(char* out, size_t size) noexcept {
	std::snprintf(out, size,
	              "native map stats routed %u (last level %d: %d monster, %d player, %d area entries), monster lists %u, "
	              "player lists on %u, off %u, refused calls %u",
	              g_routed.load(), g_lastLevel.load(), g_lastCounts[0].load(), g_lastCounts[1].load(),
	              g_lastCounts[2].load(), g_monsters.load(), g_playersOn.load(), g_playersOff.load(), g_refused.load());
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
	for (const char which : {'m', 'p', 'r'}) {
		if (int32_t* count = Counter(game, Key(which, 0xff)); count != nullptr) {
			*count = 0;
		}
	}
	const uint8_t* list = d2r::Engine<const uint8_t* (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitFlagList)(item, 0, 0x40);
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
		int32_t value = 0;
		if (!OneRoll(entries, count, i, value)) {
			continue;
		}
		const Out o = RouteOf(entries[i].stat, entries[i].layer, value);
		if (o.route == Route::Monster || o.route == Route::PhysAsExtra) {
			Push(game, 'm', o.stat, o.layer, o.value);
		} else if (o.route == Route::Player) {
			Push(game, 'p', o.stat, o.layer, o.value);
		} else if (o.route == Route::Area) {
			Push(game, 'r', o.stat, 0, o.value);
		}
	}
	// PD2's 0x1038b4d0 on the entry level: fortify, drop bonus and treacherous also give the monsters stats, after the
	// routed ones (B3, #2363). The other levels and Horazon's map get only the region (ApplyMapArea).
	native_stats::AreaValue area[MaxEntries];
	const int areaCount = native_stats::AreaEntries(game, area, MaxEntries);
	for (int i = 0; i < areaCount; ++i) {
		const int32_t v = area[i].value;
		if (area[i].slot == native_area::Fortify) {
			for (const auto& [stat, value] : {std::pair {MaxHpPercent, 100}, {25, 40}, {329, 40}, {331, 40}, {330, 40},
			                                  {332, 40}, {357, 20}, {native_area::SkirmishStat, v}}) {
				Push(game, 'm', stat, 0, value);  // max life %, damage %, the masteries, map_glob_skirmish_mode
			}
		} else if (area[i].slot == native_area::DropBonus) {
			Push(game, 'm', native_area::DropBonusStat, 0, v);
		} else if (area[i].slot == native_area::Treacherous) {
			Push(game, 'm', MaxHpPercent, 0, 100);
			Push(game, 'm', 402, 0, v);  // treacherous
		}
	}
	native_map::ApplyMapArea(game, level);
	native_map_panel::Open(game, level, item, display, displayed);
	g_lastLevel = level;
	g_lastCounts[0] = Count(game, 'm'), g_lastCounts[1] = Count(game, 'p'), g_lastCounts[2] = Count(game, 'r');
	plog::Info("native map stats: level %d routes %llu stats: %d monster, %d player, %d area (%u maps)", level,
	           static_cast<unsigned long long>(count), g_lastCounts[0].load(), g_lastCounts[1].load(),
	           g_lastCounts[2].load(), ++g_routed);
}

// PD2's monster spawn hook 0x1038af90: a hostile monster spawning in a map area gets the monster list. PD2 gives a
// monster with a monstats Align an empty list under the state.
// shortcut: an aligned monster gets no list and no state; upgrade if something reads the map state on minions
void MonsterSpawned(Game* game, Unit* monster) noexcept {
	using namespace d2r::rva;
	const int32_t level = LevelOf(monster);
	if (!g_on || !native_map::IsNativeMapLevel(level)) {
		return;
	}
	const auto* record = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::MonStatsRecord)(
		d2r::DataFlag(game), At<int32_t>(monster, UnitClassId));
	if (record != nullptr && At<uint8_t>(record, MonAlign) == 0) {
		AreaValue area[MaxEntries];
		const int n = AreaEntries(game, area, MaxEntries);
		const bool clear = std::any_of(area, area + n, [level](const AreaValue& a) noexcept {
			return a.slot == native_area::NoResists && a.value == level;
		});
		g_monsters += Apply(game, monster, 'm', clear) ? 1 : 0;
	}
}

void ClearResists(Game* game, int32_t level) noexcept {
	if (g_on && game != nullptr) {
		Push(game, 'r', native_area::NoResists, 0, level);
	}
}

auto AreaEntries(Game* game, AreaValue* out, int max) noexcept -> int {
	int n = 0;
	for (int32_t i = 0; game != nullptr && i < Count(game, 'r') && n < max; ++i) {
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
