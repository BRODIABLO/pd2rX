// core-rules, core-events: which row of the Runes table a finished runeword is.
//
// D2RLoader 1.4.2 says that a Runeword is complete, but not which one: getItemDetails gives runewordRecordId -1 and
// prefixIds[0] is 0. D2R's own ResolveRuneword(item) returns the row's record; DataTableService gives the table that holds it.
#pragma once

#include "pd2_engine.h"
#include "sig.h"

#include <D2RLPlugin/data_tables.h>

#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace pd2::runeword {

inline constexpr uint32_t Stride = 0xe8;  // of a compiled Runes row

constexpr auto RowAt(uintptr_t first, uint64_t count, uintptr_t record) noexcept -> int32_t {
	if (!first || record < first || !count || count > 65536) return -1;
	const auto offset = record - first;
	return offset % Stride == 0 && offset / Stride < count ? static_cast<int32_t>(offset / Stride) : -1;
}

// True when ResolveRuneword is the function read for this: its start, its null test and its row step. Read it once, at load
inline auto Qualified() noexcept -> bool {
	struct Witness {
		uint32_t offset;
		std::initializer_list<uint8_t> bytes;
	};
	const Witness witnesses[] {
		{0, {0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7c, 0x24, 0x20,
		     0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8b, 0xec, 0x48, 0x83, 0xec, 0x60}},
		{0x243, {0x48, 0x8b, 0x40, 0x08, 0x45, 0x33, 0xff, 0x48, 0x85, 0xc0, 0x74, 0x91}},
		{0x275, {0x4c, 0x69, 0x75, 0xc8, 0xe8, 0x00, 0x00, 0x00, 0x4d, 0x03, 0x75, 0x00}},
	};
	const auto& entry = d2r::sig::ResolveRuneword;
	if (entry.state != sigscan::State::Ok) return false;
	for (const auto& witness : witnesses) {
		if (std::memcmp(reinterpret_cast<const void*>(entry.address + witness.offset), witness.bytes.begin(), witness.bytes.size()) != 0) {
			return false;
		}
	}
	return true;
}

// The row of a finished runeword in `runes` (the Runes table of the item's bank), or -1. Needs Qualified()
inline auto RowOf(const D2RL::DataTables::TableView& runes, d2r::Unit* item) noexcept -> int32_t {
	if (runes.rowSize != Stride || item == nullptr) return -1;
	const void* record = d2r::Engine<const void* (*)(d2r::Unit*) noexcept>(d2r::sig::ResolveRuneword)(item);
	return RowAt(reinterpret_cast<uintptr_t>(runes.rows), runes.rowCount, reinterpret_cast<uintptr_t>(record));
}

}  // namespace pd2::runeword
