// Soul Shards from Hell monsters, T1-T4 native maps, the unique maps (T5) and the pinnacle encounters (BRODIABLO/Diablo#914, #915,
// #1295 and #916, parent #300's P1 odds; design and proof
// in pd2rx/docs/soul-drops.md).
//
// The trigger is key_drops' monster-death listener (the SDK's), on the server thread after D2R's own drop and every other
// death step. The shard is a separate native TC call, so the existing loot, its picks and the six-item cap stay as they
// were: `Soul Gate <category>` is Picks 1, NoDrop 16 and one payload entry, and the payload rows (pd2rx/tools/soul_drops.py
// "tables") carry the odds. TcDrop scales the gate's NoDrop with the player count as for any monster drop, which is the
// native scaling #300 asks to keep. The call passes the dying monster and its resolved player killer, an item array of one
// and a budget of one, so a hit is one S01 ("sfg") and never more.
//
// One category per kill (common/soul_shard_drop.h Classify and ClassifyMap). Hell campaign levels and the native map levels of
// tier 1-5 only; Desecrated is D2R's Terror Zone. A native map's final boss takes the completion roll instead of its own
// category, once per map level and game: its progress is a game counter, 'NS' + the level. The Outer Void has no fixed boss:
// the death that takes its third step (native_unique::OuterVoidDoneBy) completes it. The pinnacle bosses (mini-Uber, Uber
// Tristram, Diablo Clone, Rathma, Lucion) take their own category by class and encounter level; Tristram and Rathma roll once, on the
// last required boss, through the same Advance step ('SPTR', 'SPRA').
#include "soul_shard.h"

#include "log.h"
#include "maps/native_map.h"
#include "maps/native_unique.h"
#include "placements.h"
#include "quantity_drops.h"
#include "soul_shard_drop.h"
#include "part_registry.h"

#include <atomic>
#include <cstdio>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;
namespace soul = pd2rx::soul;

constexpr int32_t StatLevel = 12;
constexpr uint32_t ShardCode = 0x20676673;  // 'sfg ' as ItemCode returns it (misc.txt Soul Shard)
constexpr uint32_t ProgressKey = 0x4e530000;  // 'NS' + level << 8: a native map level's completion progress (soul::Advance)
constexpr uint32_t TristramKey = 0x53505452;  // 'SPTR': which Uber Tristram primes have died, one bit each (soul::Advance)
constexpr uint32_t RathmaKey = 0x53505241;    // 'SPRA': which of Rathma's two final clones have died

std::atomic<uint32_t> g_judged[soul::CategoryCount][2] {};  // eligible kills by category and Desecrated
std::atomic<uint32_t> g_shards[soul::CategoryCount][2] {};
std::atomic<uint32_t> g_missingGate {0}, g_otherItem {0};
std::atomic<int32_t> g_lastClass {-1}, g_lastFlags {-1}, g_lastCategory {0}, g_lastDesecrated {0}, g_lastPlayers {0};
std::atomic<int32_t> g_lastTier {0}, g_lastLevel {0};
std::atomic<uint32_t> g_encounters {0};  // map encounters completed

auto Ready() noexcept -> bool {
	using sigscan::State;
	return d2r::sig::DataTables.state == State::Ok && d2r::sig::TcIndexByName.state == State::Ok &&
	       d2r::sig::TcRecord.state == State::Ok && d2r::sig::TcDrop.state == State::Ok &&
	       d2r::sig::UnitStat.state == State::Ok && d2r::sig::InTerrorZone.state == State::Ok &&
	       d2r::sig::ItemCode.state == State::Ok && d2r::sig::GameCounter.state == State::Ok;
}

// The map level's completion progress for this game, or nullptr when the counter cannot be made
auto ProgressOf(Game* game, uint32_t key) noexcept -> int32_t* {
	return d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::sig::GameCounter)(
		reinterpret_cast<uint8_t*>(game) + d2r::rva::GameCounters, &key);
}
auto Progress(Game* game, int32_t level) noexcept -> int32_t* {
	return ProgressOf(game, ProgressKey | (static_cast<uint32_t>(level & 0xff) << 8));
}

// A death of a pinnacle encounter's boss (#916): the category itself, except that Uber Tristram and Rathma roll once, on the
// last of their required bosses to die (either order; a repeat or a copy rolls nothing, the consumed bit is set before the roll)
auto PinnacleCompletion(Game* game, soul::Category category, int32_t monClass) noexcept -> soul::Category {
	if (category != soul::Category::UberTristram && category != soul::Category::Rathma) {
		return category;
	}
	const bool tristram = category == soul::Category::UberTristram;
	int32_t* progress = ProgressOf(game, tristram ? TristramKey : RathmaKey);
	const int bit = tristram ? soul::TristramBit(monClass) : soul::RathmaBit(monClass);
	return progress != nullptr && soul::Advance(*progress, bit, tristram ? soul::TristramRequired : soul::RathmaRequired)
	           ? category
	           : soul::Category::None;
}

// A death in a T1-T5 native map level: the completion roll when it is the last required boss to die, else its own category
auto MapCategory(Game* game, int32_t level, int32_t tier, int32_t monClass, uint8_t flags) noexcept -> soul::Category {
	const bool voidDone = level == soul::OuterVoidLevel && native_unique::OuterVoidDoneBy(game, monClass);
	const int bit = voidDone ? 0 : soul::RequiredBit(level, monClass);
	if (bit >= 0) {
		int32_t* progress = Progress(game, level);
		if (progress != nullptr && soul::Advance(*progress, bit, voidDone ? 1 : soul::RequiredMask(level))) {
			return soul::Category::MapCompletion;
		}
	}
	return soul::ClassifyMap(tier, monClass, flags);
}

auto Gate(Game* game, const char* name) noexcept -> const uint8_t* {
	using namespace d2r::rva;
	const auto dataFlag = static_cast<uint8_t>(d2r::DataFlag(game));
	const uint8_t* tables = d2r::Engine<const uint8_t* (*)(uint8_t) noexcept>(d2r::sig::DataTables)(dataFlag);
	const int32_t index = tables == nullptr ? 0
	                                        : d2r::Engine<int32_t (*)(void*, const char*, int32_t) noexcept>(d2r::sig::TcIndexByName)(
												  At<void*>(tables, TablesTcNames), name, 0);
	return index > 0 ? d2r::Engine<const uint8_t* (*)(uint8_t, uint16_t, int32_t) noexcept>(d2r::sig::TcRecord)(
						   dataFlag, static_cast<uint16_t>(index), 0)
	                 : nullptr;
}

}  // namespace

auto SoulShardDrop(const DeathContext& death) noexcept -> void {
	using namespace d2r::rva;
	if (death.event == nullptr || death.event->difficulty != soul::Hell || !Ready()) {
		return;
	}
	const int32_t level = death.event->levelId;
	const int32_t monClass = At<int32_t>(death.monster, UnitClassId);
	const placements::Binding* binding = placements::BindingAt(level);
	const soul::Category pinnacle = soul::ClassifyPinnacle(death.event->difficulty, binding != nullptr ? binding->encounter : nullptr, monClass);
	const bool nativeMap = native_map::IsNativeMapLevel(level);
	const int32_t tier = nativeMap ? native_map::NativeMapTier(level) : 0;
	const bool campaign = soul::CampaignLevel(nativeMap, placements::IsUberLevel(level), binding != nullptr);
	if (pinnacle == soul::Category::None && !campaign && (tier < soul::FirstTier || tier > soul::LastTier)) {
		return;  // the event level and every other uber or encounter level or monster have no shard here
	}
	const auto* data = At<const uint8_t*>(death.monster, UnitData);
	if (data == nullptr) {
		return;
	}
	const uint8_t flags = data[MonDataTypeFlags];
	// A required boss's completion step runs even when no player is credited, so the encounter's one roll is not left unconsumed
	const soul::Category pinnacleRoll = PinnacleCompletion(death.game, pinnacle, monClass);
	if (pinnacle != soul::Category::None && pinnacleRoll == soul::Category::None) {
		return;
	}
	// An allied or no-treasure unit, or one with no player owner, drops nothing
	Unit* killer = KillerPlayer(death);
	if (killer == nullptr) {
		return;
	}
	const soul::Category category = pinnacle != soul::Category::None ? pinnacleRoll
	                                : campaign                        ? soul::Classify(death.event->difficulty, campaign, monClass, flags)
	                                                                  : MapCategory(death.game, level, tier, monClass, flags);
	if (category == soul::Category::None) {
		return;
	}
	if (category == soul::Category::MapCompletion) {
		g_encounters.fetch_add(1, std::memory_order_relaxed);
	}
	g_lastTier.store(tier, std::memory_order_relaxed);
	g_lastLevel.store(level, std::memory_order_relaxed);
	const bool desecrated = campaign && d2r::Engine<bool (*)(Game*, int32_t) noexcept>(d2r::sig::InTerrorZone)(death.game, level);
	const int slot = desecrated ? 1 : 0;
	const int index = static_cast<int>(category);
	g_judged[index][slot].fetch_add(1, std::memory_order_relaxed);
	g_lastClass.store(monClass, std::memory_order_relaxed);
	g_lastFlags.store(flags, std::memory_order_relaxed);
	g_lastCategory.store(index, std::memory_order_relaxed);
	g_lastDesecrated.store(slot, std::memory_order_relaxed);
	g_lastPlayers.store(death.players, std::memory_order_relaxed);
	const char* name = soul::GateName(category, desecrated, tier);
	const uint8_t* gate = Gate(death.game, name);
	if (gate == nullptr) {
		if (g_missingGate.fetch_add(1, std::memory_order_relaxed) == 0) {
			plog::Warn("soul shards: no TC \"%s\"", name);  // once: a data defect, not an event
		}
		return;
	}
	const int32_t ilvl = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(death.monster, StatLevel, 0);
	Unit* items[6] = {};
	int32_t count = 0;
	d2r::Engine<void (*)(Game*, Unit*, Unit*, const uint8_t*, int32_t, int32_t, int32_t, Unit**, int32_t*, int32_t) noexcept>(
		d2r::sig::TcDrop)(death.game, death.monster, killer, gate, 0, ilvl, 0, items, &count, 1);
	for (int32_t i = 0; i < count && i < 6; ++i) {
		if (items[i] != nullptr && d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::ItemCode)(items[i]) == ShardCode) {
			g_shards[index][slot].fetch_add(1, std::memory_order_relaxed);  // no per-drop log (AGENTS.md): the status counters prove it
		} else {
			g_otherItem.fetch_add(1, std::memory_order_relaxed);
		}
	}
}

auto SoulShardCounters(char* out, size_t size) noexcept -> void {
	int n = std::snprintf(out, size, "soul shards:");
	for (int c = 1; c < soul::CategoryCount && n > 0 && static_cast<size_t>(n) < size; ++c) {
		n += std::snprintf(out + n, size - n, " %s %u/%u (desecrated %u/%u);", soul::CategoryName(static_cast<soul::Category>(c)),
		                   g_shards[c][0].load(), g_judged[c][0].load(), g_shards[c][1].load(), g_judged[c][1].load());
	}
	if (n > 0 && static_cast<size_t>(n) < size) {
		std::snprintf(out + n, size - n, " shards/kills; no gate %u, other items %u; map encounters completed %u; last: class %d, type flags 0x%02x, %s%s, level %d tier %d, %d player(s)",
		              g_missingGate.load(), g_otherItem.load(), g_encounters.load(), g_lastClass.load(), static_cast<unsigned>(g_lastFlags.load()),
		              soul::CategoryName(static_cast<soul::Category>(g_lastCategory.load())), g_lastDesecrated.load() ? " desecrated" : "",
		              g_lastLevel.load(), g_lastTier.load(), g_lastPlayers.load());
	}
}

namespace {
parts::CountersReg c58(58, SoulShardCounters);
}  // namespace
