// PD2's Tier 4 entrance bosses and blockers (preset rewrite 0x1038bfc0, death handlers 0x10377890,
// 0x103778f0 and 0x10377a30). These ride the native map preset hook and SDK monster death listener.
#include "native_dungeon.h"

#include "native_area.h"
#include "native_unique.h"
#include "open_gate.h"
#include "part_registry.h"
#include "require_entries.h"

#include <atomic>
#include <cstdio>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;
using namespace d2r::rva;

constexpr int32_t BlockerX = 616, BlockerY = 617, BlockerXWarp = 618, BlockerYWarp = 619;
constexpr int32_t UnitObject = 2;
constexpr int32_t Closed = 0, Opening = 1, Open = 2;
constexpr int32_t MaxBarriers = 7, SubtilesPerTile = 5;
constexpr int32_t BossDead = -1, ExitSlot = MaxBarriers + 1;
// 'ND' + level + slot. Slot 0 is the boss id + 1 (or BossDead), then one slot per blocker and the exit.
constexpr uint32_t DungeonKey = 0x4e440000;

struct Dungeon {
	int32_t level, boss, count, exit;
};
constexpr Dungeon Dungeons[] = {
	{189, 760, 7, 0},    // Plains of Torment (PD2 164): willowispboss (743)
	{194, 1121, 2, 0},   // Sanctuary of Sin (PD2 171): RadamentBoss (1104)
	{206, 1122, 1, 207}, // Steppes of Daken-Shar (PD2 186): SharpToothBoss (1105)
};

// D2R drops the negative objpreset indices used for PD2's blockers. Recover the marker from the
// loaded DS1 variant, in lvlprest File1–File3 order.
struct Anchor {
	int32_t level, variant, x, y, blocker;
};
constexpr Anchor Anchors[] = {
	{189, 0, 214, 304, BlockerY},    // realmoftorment1
	{189, 1, 304, 208, BlockerX},    // realmoftorment2
	{189, 2, 696, 289, BlockerX},    // realmoftorment3
	{194, 0, 398, 275, BlockerY},    // sanctuaryofsin
	{194, 1, 443, 250, BlockerY},    // sanctuaryofsinv2
	{194, 2, 413, 245, BlockerY},    // sanctuaryofsinv3
	{206, 0, 39, 234, BlockerXWarp}, // dakenshar
};
// D2R's preset level builder chooses FileN and saves its zero-based index in the level's preset data.
constexpr int LevelPresetData = 0x18, PresetDataVariant = 0x08;

bool g_on = false;
std::atomic<uint32_t> g_bosses {0}, g_barriers {0}, g_unlocks {0}, g_opened {0};

auto DungeonOf(int32_t level) noexcept -> const Dungeon* {
	for (const Dungeon& dungeon : Dungeons) {
		if (dungeon.level == level) {
			return &dungeon;
		}
	}
	return nullptr;
}

auto DungeonAt(void* room) noexcept -> const Dungeon* {
	return DungeonOf(d2r::Engine<int32_t (*)(void*) noexcept>(d2r::sig::RoomLevelId)(room));
}

auto Counter(Game* game, const Dungeon& dungeon, int32_t slot) noexcept -> int32_t* {
	uint32_t key = DungeonKey | (static_cast<uint32_t>(dungeon.level) << 8) | static_cast<uint32_t>(slot);
	return d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::sig::GameCounter)(
		reinterpret_cast<uint8_t*>(game) + GameCounters, &key);
}

auto StoredId(Unit* unit) noexcept -> int32_t {
	return static_cast<int32_t>(At<uint32_t>(unit, UnitIdField) + 1);
}

auto FindObject(Game* game, int32_t stored) noexcept -> Unit* {
	if (stored == 0) {
		return nullptr;
	}
	return d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(
		game, UnitObject, static_cast<uint32_t>(stored - 1));
}

auto IsBlocker(Unit* unit) noexcept -> bool {
	const int32_t id = At<int32_t>(unit, UnitClassId);
	return id >= BlockerX && id <= BlockerYWarp;
}

// The opened Steppes gate's HD stand-in has no clickable surface. Use the native map portal at its
// threshold to expose the same destination only once the boss dies.
void OpenExit(Game* game, void* room, const Dungeon& dungeon, int32_t x, int32_t y) noexcept {
	if (dungeon.exit == 0) {
		return;
	}
	const int32_t* stored = Counter(game, dungeon, ExitSlot);
	Unit* existing = stored != nullptr ? FindObject(game, *stored) : nullptr;
	if (existing != nullptr && At<int32_t>(existing, UnitClassId) == native_unique::RedPortal) {
		return;
	}
	Unit* exit = OpenPortalAt(game, room, native_unique::RedPortal, x + 2, y + 2, dungeon.exit);
	if (exit != nullptr) {
		if (int32_t* id = Counter(game, dungeon, ExitSlot)) {
			*id = StoredId(exit);
		}
	}
}

using SpawnFn = Unit* (*)(int32_t, int32_t, int32_t, int32_t, Game*, void*, uint16_t, int32_t, int32_t, uint64_t) noexcept;

void SpawnBoss(Game* game, void* room, const Dungeon& dungeon, int32_t x, int32_t y) noexcept {
	const int32_t* state = Counter(game, dungeon, 0);
	if (state == nullptr || *state == BossDead) {
		return;
	}
	if (*state > 0) {
		const Unit* existing = d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(
			game, UnitMonster, static_cast<uint32_t>(*state - 1));
		if (existing != nullptr && At<int32_t>(existing, UnitClassId) == dungeon.boss) {
			return;
		}
	}
	// Use the same monster spawner and flags as PresetSpawn so the boss gets its MonStats party.
	// PD2's dungeon branches return directly after storing the boss, before the slot 5 extra preset roll.
	constexpr int32_t Neutral = 1;
	constexpr uint16_t PresetMonster = 0x10;
	constexpr uint32_t PresetUnitFlags = 0x3000000;
	Unit* boss = d2r::Engine<Unit* (*)(Game*, void*, int32_t, int32_t, int32_t, int32_t, uint16_t) noexcept>(
		d2r::sig::SpawnMonsterAt)(game, room, dungeon.boss, x, y, Neutral, PresetMonster);
	if (boss != nullptr) {
		d2r::Engine<void (*)(Unit*, uint32_t, int32_t) noexcept>(d2r::sig::SetUnitFlags)(boss, PresetUnitFlags, 1);
		if (int32_t* spawned = Counter(game, dungeon, 0)) {
			*spawned = StoredId(boss);
		}
		++g_bosses;
	}
}

void SpawnBarriers(Game* game, void* room, const Dungeon& dungeon, const Anchor& anchor, int32_t x, int32_t y) noexcept {
	const int32_t roomX = At<int32_t>(room, RoomX), roomY = At<int32_t>(room, RoomY);
	for (int32_t i = 0; i < dungeon.count; ++i) {
		int32_t bx = x, by = y;
		if (dungeon.count == MaxBarriers) {
			const int32_t offset = 4 * i - 12;
			bx += anchor.blocker == BlockerY ? offset : 0;
			by += anchor.blocker == BlockerX ? offset : 0;
		} else if (dungeon.count == 2) {
			bx += 10 * i - 5;
			++by;
		}
		if (bx < roomX || by < roomY || bx >= roomX + At<int32_t>(room, RoomWidth) ||
		    by >= roomY + At<int32_t>(room, RoomHeight)) {
			continue;
		}
		const int32_t* prior = Counter(game, dungeon, i + 1);
		Unit* existing = prior != nullptr ? FindObject(game, *prior) : nullptr;
		const int32_t* state = Counter(game, dungeon, 0);
		const int32_t mode = state != nullptr && *state == BossDead ? Open : Closed;
		if (mode == Open) {
			OpenExit(game, room, dungeon, bx, by);
		}
		if (prior == nullptr || (existing != nullptr && IsBlocker(existing))) {
			continue;
		}
		Unit* blocker = d2r::Engine<SpawnFn>(d2r::sig::SpawnUnit)(UnitObject, anchor.blocker, bx, by, game, room, 1, mode, 0, 0);
		if (blocker != nullptr) {
			if (int32_t* spawned = Counter(game, dungeon, i + 1)) {
				*spawned = StoredId(blocker);
			}
			++g_barriers;
		}
	}
}

void OpenBarrier(Game* game, Unit* barrier) noexcept {
	const int32_t row = At<int32_t>(barrier, UnitClassId);
	const auto* record = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ObjectRecord)(
		d2r::DataFlag(game), row);
	const auto mode = d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetObjectMode);
	if (record == nullptr) {
		mode(barrier, Open);
		return;
	}
	mode(barrier, Opening);
	const int32_t frame = At<int32_t>(game, GameFrame) + 1 + static_cast<int32_t>(At<uint32_t>(record, ObjOpenFrames) >> 8);
	d2r::Engine<void (*)(Game*, Unit*, int32_t, int32_t, int32_t, int32_t, int32_t) noexcept>(d2r::sig::AddUnitEvent)(
		game, barrier, UnitEventOpen, frame, 0, 0, 0);
}

void Install(const D2RL::PluginContext*, char* out, size_t size) noexcept {
	g_on = true;
	std::snprintf(out, size, "native dungeon bosses and barriers on");
}

void Counters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "native dungeons: %u bosses, %u barriers, %u unlocks, %u barriers opened",
	              g_bosses.load(), g_barriers.load(), g_unlocks.load(), g_opened.load());
}

sigscan::Entry* const Uses[] = {
	&d2r::sig::AddUnitEvent, &d2r::sig::FindUnit, &d2r::sig::GameCounter, &d2r::sig::ObjectRecord,
	&d2r::sig::RoomAtXY, &d2r::sig::RoomLevelId, &d2r::sig::RoomPortalMark, &d2r::sig::SetObjectMode,
	&d2r::sig::SetPortalLevel, &d2r::sig::SetUnitFlags, &d2r::sig::SpawnMonsterAt, &d2r::sig::SpawnUnit,
	&d2r::sig::UnitCoords, &d2r::sig::UnitDead, &d2r::sig::UnitRoom,
};
parts::PartReg installDungeon(19, "nativedungeon", Install, Uses);
parts::CountersReg dungeonCounters(19, Counters);

}  // namespace

namespace native_dungeon {

auto Preset(Game* game, void* room, const uint8_t* preset) noexcept -> bool {
	if (!g_on || At<int32_t>(preset, PresetType) != UnitMonster || At<int32_t>(preset, PresetId) != native_area::PlaceholderA) {
		return false;
	}
	const Dungeon* dungeon = DungeonAt(room);
	if (dungeon == nullptr) {
		return false;
	}
	const int32_t x = At<int32_t>(room, RoomX) + At<int32_t>(preset, PresetX);
	const int32_t y = At<int32_t>(room, RoomY) + At<int32_t>(preset, PresetY);
	SpawnBoss(game, room, *dungeon, x, y);
	return true;
}

void PopulateRoom(Game* game, void* room, int32_t levelId) noexcept {
	const Dungeon* dungeon = g_on ? DungeonOf(levelId) : nullptr;
	if (dungeon == nullptr) {
		return;
	}
	void* drlg = At<void*>(room, RoomDrlg);
	void* level = drlg != nullptr ? At<void*>(drlg, DrlgRoomLevel) : nullptr;
	const void* presetData = level != nullptr ? At<void*>(level, LevelPresetData) : nullptr;
	if (presetData == nullptr) {
		return;
	}
	const int32_t variant = At<int32_t>(presetData, PresetDataVariant);
	for (const Anchor& anchor : Anchors) {
		if (anchor.level == levelId && anchor.variant == variant) {
			const int32_t x = SubtilesPerTile * At<int32_t>(level, LevelTileX) + anchor.x;
			const int32_t y = SubtilesPerTile * At<int32_t>(level, LevelTileY) + anchor.y;
			SpawnBarriers(game, room, *dungeon, anchor, x, y);
			return;
		}
	}
}

void BossDeath(Game* game, Unit* monster) noexcept {
	if (!g_on) {
		return;
	}
	const int32_t id = At<int32_t>(monster, UnitClassId);
	for (const Dungeon& dungeon : Dungeons) {
		if (dungeon.boss != id) {
			continue;
		}
		int32_t* state = Counter(game, dungeon, 0);
		if (state == nullptr || *state != StoredId(monster)) {
			return;  // only the boss from this dungeon's preset unlocks it
		}
		*state = BossDead;
		++g_unlocks;
		for (int32_t i = 1; i <= dungeon.count; ++i) {
			const int32_t* stored = Counter(game, dungeon, i);
			Unit* barrier = stored != nullptr ? FindObject(game, *stored) : nullptr;
			if (barrier != nullptr && IsBlocker(barrier) && At<int32_t>(barrier, UnitMode) == Closed) {
				OpenBarrier(game, barrier);
				++g_opened;
				if (dungeon.exit != 0) {
					void* room = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(barrier);
					int32_t xy[2] = {};
					d2r::Engine<void (*)(Unit*, int32_t*) noexcept>(d2r::sig::UnitCoords)(barrier, xy);
					OpenExit(game, room, dungeon, xy[0], xy[1]);
				}
			}
		}
		return;
	}
}

auto KeepsRoom(Unit* unit, void* room) noexcept -> bool {
	if (!g_on) {
		return false;
	}
	const int32_t id = At<int32_t>(unit, UnitClassId);
	if (At<int32_t>(unit, UnitType) == UnitObject) {
		return IsBlocker(unit) && At<int32_t>(unit, UnitMode) < Open;
	}
	if (At<int32_t>(unit, UnitType) != UnitMonster ||
	    (id != Dungeons[0].boss && id != Dungeons[1].boss && id != Dungeons[2].boss)) {
		return false;
	}
	const Dungeon* dungeon = DungeonAt(room);
	return dungeon != nullptr && id == dungeon->boss &&
	       d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitDead)(unit) == 0;
}

}  // namespace native_dungeon
