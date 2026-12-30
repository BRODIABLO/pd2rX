// core-events: map Gheed's one stock stays through D2R's restock (BRODIABLO/Diablo#1856) and D2RLoader's Refresh Stock
// (BRODIABLO/Diablo#1956). The store record's fields, the refresh command and the rules, without engine types, so tests/gheed_restock_check.cpp builds them on the host.
//
// D2R's restock check (0x503290 in build 93847) runs when a player leaves a town, over every store record of the game. For
// each NPC of that act it empties the store at once when no player is left in the town, and otherwise, 4 minutes after the
// fill, marks it to be emptied and filled again at the next opening. It leaves a record whose filled byte is 0 alone.
#pragma once

#include <D2RLPlugin/client_commands.h>
#include <D2RLPlugin/network.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>

namespace pd2::gheed {

constexpr int GameStores = 0x3838, GameStoreCount = 0x3840;  // in the game: the records, then how many
constexpr size_t StoreRecordSize = 0x78;                     // its first u16 is the NPC's class
constexpr int StoreFilled = 0x34, StoreRestock = 0x35, StoreStamp = 0x38;

// The event's state (PD2 game +0x2628): PD2 sets 2 once the stock is built. 3 is ours: D2R's plain stock replaced it (the
// player paid for D2RLoader's Refresh Stock at town Gheed), so D2R restocks the store as any other again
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

// D2RLoader's Refresh Stock is client command 0x38 of 9 bytes: the opcode, the u32 request 0xD2520001 and the vendor's
// unit id (read in the 1.4.2 Core's handler). Opcode 0x38 also subscribes to a vendor and asks for the monster HUD
constexpr uint32_t RefreshRequest = 0xD2520001;
constexpr uint32_t RefreshSize = 9;

// The vendor's unit id when the command is Refresh Stock
inline auto RefreshVendor(const uint8_t* bytes, uint32_t size) noexcept -> std::optional<uint32_t> {
	uint32_t request = 0, vendor = 0;
	if (bytes == nullptr || size != RefreshSize || bytes[0] != D2RL::ClientCommands::SubscribeToVendorOpcode) {
		return std::nullopt;
	}
	std::memcpy(&request, bytes + 1, sizeof(request));
	std::memcpy(&vendor, bytes + 5, sizeof(vendor));
	return request == RefreshRequest ? std::optional<uint32_t> {vendor} : std::nullopt;
}

// The host's wrapper of opcode 0x38: refuses Refresh Stock when `isMapGheed(vendor id)`, and runs every other command
template <typename IsMapGheed>
auto FilterRefresh(const D2RL::Network::ClientCommandRequest* request, IsMapGheed&& isMapGheed) noexcept
    -> D2RL::Network::ClientCommandOutcome {
	using D2RL::Network::ClientCommandOutcome;
	if (request == nullptr || request->structSize < D2RL::Network::ClientCommandRequestRequiredSize || request->callNext == nullptr) {
		return ClientCommandOutcome::PassThrough;
	}
	if (const auto vendor = RefreshVendor(request->bytes, request->size); vendor && isMapGheed(*vendor)) {
		return ClientCommandOutcome::Rejected;
	}
	// without callNext the loader takes PassThrough as Done and the command is lost
	(void)request->callNext(request);
	return ClientCommandOutcome::PassThrough;
}

}  // namespace pd2::gheed
