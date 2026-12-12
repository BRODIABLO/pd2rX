// Shadow Inspect (BRODIABLO/Diablo#858): what a Shadow wears as the host read it, and the bytes the joiner channel carries.
// Pure data and decoding: no SDK or game access, so plugin/tests/shadow_inspect_check.cpp decodes the same bytes the plugin sends.
#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

namespace shadow_inspect {

// D2R body locations. 0 is an item the Shadow carries without wearing it.
enum class BodyLocation : uint8_t {
	None = 0,
	Head = 1,
	Neck = 2,
	Torso = 3,
	RightHand = 4,
	LeftHand = 5,
	RightRing = 6,
	LeftRing = 7,
	Belt = 8,
	Feet = 9,
	Gloves = 10,
	SwapRightHand = 11,
	SwapLeftHand = 12,
};

struct Stat {
	uint16_t statId = 0;
	uint16_t layer = 0;
	int32_t value = 0;
	bool base = false;  // from the item's own base list (rolled defense, durability), not an affix list
};

struct ItemSnapshot {
	BodyLocation location = BodyLocation::None;
	uint32_t code = 0;
	uint8_t quality = 0;  // native 1-8
	uint32_t qualityRecordId = UINT32_MAX;
	uint32_t itemLevel = 0;
	uint8_t sockets = 0;
	bool ethereal = false;
	bool runeword = false;
	std::vector<Stat> stats;  // may repeat a (statId, layer) pair
	bool statsComplete = true;  // false when the reader hit its stat cap and dropped the rest
};

// The stat block the paper doll shows under the slots, as the host computed it for display (see WireStats).
struct UnitStats {
	int32_t life = 0, maxLife = 0;  // whole points
	int32_t defense = 0;
	int32_t fire = 0, cold = 0, lightning = 0, poison = 0;  // as the mercenary panel displays them
};

struct Snapshot {
	UnitStats stats;
	std::vector<ItemSnapshot> items;
};


// Body locations in reading order: right hand, left hand, helm, body armor, gloves, boots, belt, amulet, rings.
inline constexpr uint8_t SlotOrder[] = {4, 5, 1, 3, 10, 9, 8, 2, 6, 7};
inline constexpr uint8_t MaxSlots = sizeof(SlotOrder);

enum class ReadStatus : uint8_t { Ok = 0, NoGame = 1, NoUnit = 2, NotShadow = 3 };

#pragma pack(push, 1)
struct WireHeader {
	uint8_t version;
	ReadStatus status;
	uint8_t itemCount;
	uint8_t reserved;
	int32_t monsterClass;
	int32_t level;
	uint32_t unitId;
};
// Followed by statCount affix stats (the magic and runeword lists, which the preview tooltip takes), then
// baseStatCount stats of the item's own base list (rolled defense, durability, which the preview does not take).
struct WireItem {
	uint8_t bodyLoc;
	uint8_t quality;     // native 1-8
	uint8_t stateFlags;  // WireState*
	uint8_t statCount;
	uint32_t code;
	uint32_t qualityRecordId;
	uint32_t itemLevel;
	uint32_t sockets;
	uint8_t baseStatCount;
	uint8_t itemFlags;  // WireStatsCut, WireRuneword
};
struct WireStat {
	uint16_t statId;
	uint16_t layer;
	int32_t value;
};
// Follows the header of an Ok reading, before the items: the Shadow's stats as the host computed them for display. The
// joiner reads them here, never from its own client copy of the Shadow (incomplete: a client never receives its items).
struct WireStats {
	int32_t life;     // current life, whole points (stat 6 >> 8)
	int32_t maxLife;  // UnitMaxLife >> 8; the mercenary panel shows "life / max"
	int32_t defense;  // the engine's defense total, the mercenary panel's ArmorClass
	int32_t fire, cold, lightning, poison;  // DisplayedResist of each
};
#pragma pack(pop)
static_assert(sizeof(WireHeader) == 16 && sizeof(WireItem) == 22 && sizeof(WireStat) == 8 && sizeof(WireStats) == 28);

// A resistance as the native mercenary panel displays it (image 0x69a774a9, RVA 0x14f4671-0x14f46b5): the stat plus
// difficultylevels.txt's ResistPenalty, at least -100, at most 75 plus the max-resist stat and never above 95.
constexpr auto DisplayedResist(int32_t resist, int32_t maxBonus, int32_t penalty) noexcept -> int32_t {
	const int32_t cap = maxBonus + 75 < 95 ? maxBonus + 75 : 95;
	const int32_t value = resist + penalty > -100 ? resist + penalty : -100;
	return value < cap ? value : cap;
}
static_assert(DisplayedResist(40, 0, 0) == 40 && DisplayedResist(40, 0, -100) == -60 && DisplayedResist(200, 0, -100) == 75);
static_assert(DisplayedResist(200, 10, -100) == 85 && DisplayedResist(200, 40, 0) == 95 && DisplayedResist(-150, 0, -100) == -100);

// Version 2 added the base list and the item flags; version 3 the size, seeds, affix ids and rare name, which only the
// copy check read; version 4 (Core UI 0.6.0) drops them with the copies; version 5 adds WireStats.
inline constexpr uint8_t WireVersion = 5;
// stateFlags bits, equal to the SDK's ItemState* bits (checked in shadow_inspect.h)
inline constexpr uint8_t WireStateIdentified = 1, WireStateEthereal = 2;
// itemFlags bits
inline constexpr uint8_t WireStatsCut = 1;  // the reader dropped stats past its cap: the stats prove nothing
inline constexpr uint8_t WireRuneword = 2;

inline constexpr uint32_t MaxStatsPerItem = 64;  // affix stats
inline constexpr uint32_t MaxBaseStatsPerItem = 32;
inline constexpr uint32_t MaxBlob =
    sizeof(WireHeader) + sizeof(WireStats) + MaxSlots * (sizeof(WireItem) + (MaxStatsPerItem + MaxBaseStatsPerItem) * sizeof(WireStat));
static_assert(MaxBlob <= UINT16_MAX);

// One stat into an item's totals: the same (id, layer) adds up, a new one takes the next free entry while there is one.
constexpr auto AddStat(WireStat* stats, uint32_t& count, uint32_t capacity, uint16_t statId, uint16_t layer,
                       int32_t value) noexcept -> bool {
	for (uint32_t i = 0; i < count; ++i) {
		if (stats[i].statId == statId && stats[i].layer == layer) {
			stats[i].value += value;
			return true;
		}
	}
	if (count >= capacity) {
		return false;
	}
	stats[count++] = {statId, layer, value};
	return true;
}
namespace add_stat_test {
constexpr auto Sum() noexcept -> int32_t {
	WireStat stats[2]{};
	uint32_t count = 0;
	AddStat(stats, count, 2, 7, 0, 10);
	AddStat(stats, count, 2, 7, 0, 5);
	AddStat(stats, count, 2, 9, 1, 3);
	const bool full = !AddStat(stats, count, 2, 11, 0, 1);
	return full && count == 2 ? stats[0].value * 100 + stats[1].value : -1;
}
static_assert(Sum() == 1503);
}  // namespace add_stat_test

// D2RCore's 16-byte stat entry keys a stat as stat << 32 | layer (Core's ReadWideUnitStat builds the same key). False
// when either half does not fit the 16 bits the reading carries, so the caller counts the list as cut.
constexpr auto SplitWideKey(uint64_t key, uint16_t& statId, uint16_t& layer) noexcept -> bool {
	const uint64_t stat = key >> 32, low = key & 0xffff'ffffULL;
	if (stat > UINT16_MAX || low > UINT16_MAX) {
		return false;
	}
	statId = static_cast<uint16_t>(stat);
	layer = static_cast<uint16_t>(low);
	return true;
}
namespace wide_key_test {
constexpr auto Split(uint64_t key) noexcept -> int64_t {
	uint16_t statId = 0, layer = 0;
	return SplitWideKey(key, statId, layer) ? statId * 100000LL + layer : -1;
}
static_assert(Split(31ULL << 32) == 3100000);                 // defense, layer 0
static_assert(Split((188ULL << 32) | 49) == 18800049);        // skill tab, layer 49
static_assert(Split((0x1'0000ULL << 32) | 1) == -1 && Split((7ULL << 32) | 0x1'0000) == -1);
}  // namespace wide_key_test

// Decodes a reading into its header, its stats and one ItemSnapshot per item, affix stats first, then base stats marked
// as base. False, with the snapshot emptied, when the reading is cut short, in another version, or claims more stats
// than the reader writes. A reading whose status is not Ok decodes with no stats and no items.
inline auto DecodeReading(const uint8_t* blob, uint32_t size, WireHeader& header, Snapshot& snapshot) -> bool {
	snapshot.items.clear();
	snapshot.stats = {};
	if (blob == nullptr || size < sizeof(WireHeader)) {
		return false;
	}
	std::memcpy(&header, blob, sizeof(header));
	if (header.version != WireVersion || header.itemCount > MaxSlots) {
		return false;
	}
	if (header.status != ReadStatus::Ok) {
		return true;
	}
	uint32_t at = sizeof(WireHeader);
	WireStats unit;
	if (size - at < sizeof(unit)) {
		return false;
	}
	std::memcpy(&unit, blob + at, sizeof(unit));
	at += sizeof(unit);
	for (uint8_t i = 0; i < header.itemCount; ++i) {
		WireItem wire;
		if (size - at < sizeof(wire)) {
			snapshot.items.clear();
			return false;
		}
		std::memcpy(&wire, blob + at, sizeof(wire));
		at += sizeof(wire);
		const uint32_t stats = static_cast<uint32_t>(wire.statCount) + wire.baseStatCount;
		if (wire.statCount > MaxStatsPerItem || wire.baseStatCount > MaxBaseStatsPerItem ||
		    size - at < stats * sizeof(WireStat)) {
			snapshot.items.clear();
			return false;
		}
		ItemSnapshot item;
		item.location = static_cast<BodyLocation>(wire.bodyLoc);
		item.code = wire.code;
		item.quality = wire.quality;
		item.qualityRecordId = wire.qualityRecordId;
		item.itemLevel = wire.itemLevel;
		item.sockets = static_cast<uint8_t>(wire.sockets > UINT8_MAX ? UINT8_MAX : wire.sockets);
		item.ethereal = (wire.stateFlags & WireStateEthereal) != 0;
		item.runeword = (wire.itemFlags & WireRuneword) != 0;
		item.statsComplete = (wire.itemFlags & WireStatsCut) == 0;
		item.stats.reserve(stats);
		for (uint32_t s = 0; s < stats; ++s) {
			WireStat stat;
			std::memcpy(&stat, blob + at, sizeof(stat));
			at += sizeof(stat);
			item.stats.push_back({stat.statId, stat.layer, stat.value, s >= wire.statCount});
		}
		snapshot.items.push_back(std::move(item));
	}
	snapshot.stats = {unit.life, unit.maxLife, unit.defense, unit.fire, unit.cold, unit.lightning, unit.poison};
	return true;
}

}  // namespace shadow_inspect
