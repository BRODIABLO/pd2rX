// The waypoint layout Shared Waypoints shares on (BRODIABLO/Diablo#853): the vanilla 39 slots, checked in the compiled
// ActInfo, Levels and LevelDefs tables of the active bank before every merge, as the Suite's public plugin does
// (waypoint_profile.hpp, verifyWaypointLayout). Any difference turns sharing off for that interaction and leaves the
// game's own waypoint alone. No engine types: the host check builds it.
#pragma once

#include "policy.h"

#include <D2RLPlugin/data_tables.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace pd2::waypoints {

// levels.txt Id of each waypoint slot.
inline constexpr std::array<int, SlotCount> LevelForSlot {
	1, 3, 4, 5, 6, 27, 29, 32, 35,           // Act I
	40, 48, 42, 57, 43, 44, 52, 74, 46,      // Act II
	75, 76, 77, 78, 79, 80, 81, 83, 101,     // Act III
	103, 106, 107,                           // Act IV
	109, 111, 112, 113, 115, 123, 117, 118, 129,  // Act V
};

// levels.txt QuestFlag and QuestFlagEx of each slot's level, as pd2rX's files/data ships them. The Durance of Hate 2
// (slot 26) is PD2R's 21 where vanilla has 18; the slot is quest-gated either way (policy.h).
inline constexpr std::array<uint32_t, SlotCount> QuestFlags {
	0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 11, 11, 13,
	0, 0, 0, 0, 0, 0, 0, 0, 21,
	0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 39,
};

// ActInfo waypoint1..9 of each act, as slots (-1: empty).
using Menu = std::array<std::array<int, 9>, 5>;
inline constexpr Menu ActMenu {{
	{0, 1, 2, 3, 4, 5, 6, 7, 8},
	{9, 10, 11, 12, 13, 14, 15, 16, 17},
	{18, 19, 20, 21, 22, 23, 24, 25, 26},
	{27, 28, 29, -1, -1, -1, -1, -1, -1},
	{30, 31, 32, 33, 34, 35, 36, 37, 38},
}};

// Compiled row layouts on the pinned image (the Suite's native witnesses: ActInfo 0x8c rows with waypoint1 at +0x68,
// Levels 0x18c rows with the act at +0x0d and the waypoint slot at +0xec, LevelDefs 0x9c rows with QuestFlag at +0 and
// QuestFlagEx at +4).
inline constexpr uint32_t ActInfoRowSize = 0x8c, ActInfoWaypoints = 0x68;
inline constexpr uint32_t LevelsRowSize = 0x18c, LevelsAct = 0x0d, LevelsWaypoint = 0xec;
inline constexpr uint32_t LevelDefsRowSize = 0x9c, LevelDefsQuestFlag = 0, LevelDefsQuestFlagEx = 4;
inline constexpr uint8_t NoWaypoint = 255;

template <typename T>
inline auto ReadField(const std::byte* row, size_t offset) noexcept -> T {
	T value {};
	std::memcpy(&value, row + offset, sizeof(value));
	return value;
}

constexpr auto SlotAct(unsigned slot) noexcept -> uint8_t {
	return static_cast<uint8_t>(slot < 27 ? slot / 9 : slot < 30 ? 3 : 4);
}

// True when the three tables (one revision of one bank) hold exactly the layout above: every slot's level, act and
// quest flags, every act menu entry, and no other level owning a waypoint slot.
inline auto VerifyLayout(const D2RL::DataTables::TableView& menu, const D2RL::DataTables::TableView& levels,
                         const D2RL::DataTables::TableView& levelDefs) noexcept -> bool {
	if (menu.rows == nullptr || levels.rows == nullptr || levelDefs.rows == nullptr || menu.rowSize != ActInfoRowSize ||
	    menu.rowCount != ActMenu.size() || levels.rowSize != LevelsRowSize || levelDefs.rowSize != LevelDefsRowSize ||
	    levelDefs.rowCount != levels.rowCount || menu.revision == 0 || menu.revision != levels.revision ||
	    levels.revision != levelDefs.revision) {
		return false;
	}
	const auto* menuRows = static_cast<const std::byte*>(menu.rows);
	const auto* levelRows = static_cast<const std::byte*>(levels.rows);
	const auto* questRows = static_cast<const std::byte*>(levelDefs.rows);
	for (unsigned slot = 0; slot < SlotCount; ++slot) {
		const auto level = static_cast<uint32_t>(LevelForSlot[slot]);
		if (level == 0 || level >= levels.rowCount) {
			return false;
		}
		const std::byte* levelRow = levelRows + static_cast<size_t>(level) * LevelsRowSize;
		const std::byte* questRow = questRows + static_cast<size_t>(level) * LevelDefsRowSize;
		if (ReadField<uint8_t>(levelRow, LevelsAct) != SlotAct(slot) || ReadField<uint8_t>(levelRow, LevelsWaypoint) != slot ||
		    ReadField<uint32_t>(questRow, LevelDefsQuestFlag) != QuestFlags[slot] ||
		    ReadField<uint32_t>(questRow, LevelDefsQuestFlagEx) != QuestFlags[slot]) {
			return false;
		}
	}
	for (size_t act = 0; act < ActMenu.size(); ++act) {
		const std::byte* row = menuRows + act * ActInfoRowSize;
		for (size_t entry = 0; entry < ActMenu[act].size(); ++entry) {
			const int slot = ActMenu[act][entry];
			if (ReadField<int32_t>(row, ActInfoWaypoints + entry * 4) != (slot < 0 ? -1 : LevelForSlot[slot])) {
				return false;
			}
		}
	}
	// Row 0 is the native sentinel; every other level owns no slot or the one listed above.
	for (uint32_t level = 1; level < levels.rowCount; ++level) {
		const auto slot = ReadField<uint8_t>(levelRows + static_cast<size_t>(level) * LevelsRowSize, LevelsWaypoint);
		if (slot != NoWaypoint && (slot >= SlotCount || static_cast<uint32_t>(LevelForSlot[slot]) != level)) {
			return false;
		}
	}
	return true;
}

// The native slot -> (word, bit) table the game's waypoint setter reads (4 bytes per slot: uint16 word, uint16 bit):
// slot s is bit s % 16 of word s / 16 + 1, so the record's 64-bit mask at +2 holds slot s at bit s.
inline auto VerifyMaskTable(const uint8_t* table) noexcept -> bool {
	for (unsigned slot = 0; slot < SlotCount; ++slot) {
		uint16_t word = 0, bit = 0;
		std::memcpy(&word, table + slot * 4, sizeof(word));
		std::memcpy(&bit, table + slot * 4 + 2, sizeof(bit));
		if (word != slot / 16 + 1 || bit != (1u << (slot % 16))) {
			return false;
		}
	}
	return true;
}

}  // namespace pd2::waypoints
