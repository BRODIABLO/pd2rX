// core-events: map Gheed's one stock stays through D2R's restock (BRODIABLO/Diablo#1856). The store record's fields and the
// rule, without engine types, so tests/gheed_restock_check.cpp builds them on the host.
//
// D2R's restock check (0x503290 in build 93847) runs when a player leaves a town, over every store record of the game. For
// each NPC of that act it empties the store at once when no player is left in the town, and otherwise, 4 minutes after the
// fill, marks it to be emptied and filled again at the next opening. It leaves a record whose filled byte is 0 alone.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace pd2::gheed {

constexpr int GameStores = 0x3838, GameStoreCount = 0x3840;  // in the game: the records, then how many
constexpr size_t StoreRecordSize = 0x78;                     // its first u16 is the NPC's class
constexpr int StoreFilled = 0x34, StoreRestock = 0x35, StoreStamp = 0x38;

// The event's state (PD2 game +0x2628): PD2 sets 2 once the stock is built. 3 is ours: D2R's plain stock replaced it (the
// player paid for D2RLoader's Refresh Stock), so D2R restocks the store as any other again
constexpr int32_t StockBuilt = 2, StockReplaced = 3;

inline auto FindStore(uint8_t* records, size_t count, uint16_t npcClass) noexcept -> uint8_t* {
	for (size_t i = 0; records != nullptr && i < count; ++i) {
		uint8_t* record = records + i * StoreRecordSize;
		uint16_t owner = 0;
		std::memcpy(&owner, record, sizeof(owner));
		if (owner == npcClass) {
			return record;
		}
	}
	return nullptr;
}

// Runs D2R's restock check with `record` (null: none) passed off as an empty store, which the check leaves alone
template <typename Check>
auto KeepThroughRestock(uint8_t* record, Check&& check) noexcept -> void {
	if (record == nullptr) {
		check();
		return;
	}
	const uint8_t filled = record[StoreFilled];
	record[StoreFilled] = 0;
	check();
	record[StoreFilled] = filled;
}

}  // namespace pd2::gheed
