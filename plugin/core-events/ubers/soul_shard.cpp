// Soul Shards from Hell monsters (BRODIABLO/Diablo#914, parent #300's P1 odds; design and proof in pd2rx/docs/soul-drops.md).
//
// The trigger is key_drops' monster-death listener (the SDK's), on the server thread after D2R's own drop and every other
// death step. The shard is a separate native TC call, so the existing loot, its picks and the six-item cap stay as they
// were: `Soul Gate <category>` is Picks 1, NoDrop 16 and one payload entry, and the payload rows (pd2rx/tools/soul_drops.py
// "tables") carry the odds. TcDrop scales the gate's NoDrop with the player count as for any monster drop, which is the
// native scaling #300 asks to keep. The call passes the dying monster and its resolved player killer, an item array of one
// and a budget of one, so a hit is one S01 ("sfg") and never more.
//
// One category per kill (common/soul_shard_drop.h Classify). Hell campaign levels only; Desecrated is D2R's Terror Zone.
#include "soul_shard.h"

#include "log.h"
#include "maps/native_map.h"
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

std::atomic<uint32_t> g_judged[soul::CategoryCount][2] {};  // eligible kills by category and Desecrated
std::atomic<uint32_t> g_shards[soul::CategoryCount][2] {};
std::atomic<uint32_t> g_missingGate {0}, g_otherItem {0};
std::atomic<int32_t> g_lastClass {-1}, g_lastFlags {-1}, g_lastCategory {0}, g_lastDesecrated {0}, g_lastPlayers {0};

auto Ready() noexcept -> bool {
	using sigscan::State;
	return d2r::sig::DataTables.state == State::Ok && d2r::sig::TcIndexByName.state == State::Ok &&
	       d2r::sig::TcRecord.state == State::Ok && d2r::sig::TcDrop.state == State::Ok &&
	       d2r::sig::UnitStat.state == State::Ok && d2r::sig::InTerrorZone.state == State::Ok &&
	       d2r::sig::ItemCode.state == State::Ok;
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
	const bool campaign = soul::CampaignLevel(native_map::IsNativeMapLevel(level), placements::IsUberLevel(level),
	                                         placements::BindingAt(level) != nullptr);
	if (!campaign) {
		return;
	}
	const auto* data = At<const uint8_t*>(death.monster, UnitData);
	if (data == nullptr) {
		return;
	}
	const uint8_t flags = data[MonDataTypeFlags];
	const int32_t monClass = At<int32_t>(death.monster, UnitClassId);
	const soul::Category category = soul::Classify(death.event->difficulty, campaign, monClass, flags);
	if (category == soul::Category::None) {
		return;
	}
	// An allied or no-treasure unit, or one with no player owner, drops nothing
	Unit* killer = KillerPlayer(death);
	if (killer == nullptr) {
		return;
	}
	const bool desecrated = d2r::Engine<bool (*)(Game*, int32_t) noexcept>(d2r::sig::InTerrorZone)(death.game, level);
	const int slot = desecrated ? 1 : 0;
	const int index = static_cast<int>(category);
	g_judged[index][slot].fetch_add(1, std::memory_order_relaxed);
	g_lastClass.store(monClass, std::memory_order_relaxed);
	g_lastFlags.store(flags, std::memory_order_relaxed);
	g_lastCategory.store(index, std::memory_order_relaxed);
	g_lastDesecrated.store(slot, std::memory_order_relaxed);
	g_lastPlayers.store(death.players, std::memory_order_relaxed);
	const char* name = soul::GateName(category, desecrated);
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
			g_shards[index][slot].fetch_add(1, std::memory_order_relaxed);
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
		std::snprintf(out + n, size - n, " shards/kills; no gate %u, other items %u; last: class %d, type flags 0x%02x, %s%s, %d player(s)",
		              g_missingGate.load(), g_otherItem.load(), g_lastClass.load(), static_cast<unsigned>(g_lastFlags.load()),
		              soul::CategoryName(static_cast<soul::Category>(g_lastCategory.load())), g_lastDesecrated.load() ? " desecrated" : "",
		              g_lastPlayers.load());
	}
}

namespace {
parts::CountersReg c58(58, SoulShardCounters);
}  // namespace
