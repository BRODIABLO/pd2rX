// core-events: map Gheed has no Refresh Stock (BRODIABLO/Diablo#1956). The store record's fields, the refresh command and the
// refusal, without engine types, so tests/gheed_restock_check.cpp builds them on the host.
#pragma once

#include <D2RLPlugin/client_commands.h>
#include <D2RLPlugin/network.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>

namespace pd2::gheed {

constexpr int StoreFilled = 0x34, StoreStamp = 0x38;  // of a store record: u8 it holds a stock, u64 when it was filled

// The event's state (PD2 game +0x2628): PD2 sets 2 once the stock is built
constexpr int32_t StockBuilt = 2;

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
