// D2RLoader's Refresh Stock is refused for him and no other command is touched (BRODIABLO/Diablo#1956).
#include "gheed_restock.h"

#include <cstdio>
#include <initializer_list>

namespace {

using namespace pd2::gheed;

int g_failures = 0;

void Check(bool ok, const char* what) {
	if (!ok) {
		std::printf("FAIL: %s\n", what);
		++g_failures;
	}
}

namespace net = D2RL::Network;

constexpr uint32_t MapGheedId = 0x01020304, AkaraId = 9;

int g_passed = 0;  // how often the layer below ran

// The wrapper's outcome for a command of `size` bytes: `opcode`, `request`, `vendor`
auto Send(uint8_t opcode, uint32_t request, uint32_t vendor, uint32_t size) -> net::ClientCommandOutcome {
	uint8_t bytes[RefreshSize] {opcode};
	std::memcpy(bytes + 1, &request, sizeof(request));
	std::memcpy(bytes + 5, &vendor, sizeof(vendor));
	net::ClientCommandRequest command {};
	command.structSize = net::ClientCommandRequestRequiredSize;
	command.opcode = opcode;
	command.size = size;
	command.bytes = bytes;
	command.callNext = [](const net::ClientCommandRequest*) noexcept -> int64_t { return ++g_passed; };
	return FilterRefresh(&command, [](uint32_t id) noexcept { return id == MapGheedId; });
}

void CheckRefresh() {
	Check(Send(0x38, RefreshRequest, MapGheedId, 9) == net::ClientCommandOutcome::Rejected && g_passed == 0,
	      "Refresh Stock at map Gheed is refused before the handler");
	struct Other {
		uint8_t opcode;
		uint32_t request, vendor, size;
		const char* what;
	};
	for (const Other& o : {Other {0x38, RefreshRequest, AkaraId, 9, "another vendor's Refresh Stock runs"},
	                       Other {0x38, 0xD2520002, MapGheedId, 9, "the monster HUD request runs"},
	                       Other {0x38, 1, MapGheedId, 9, "a vendor subscription runs"},
	                       Other {0x39, RefreshRequest, MapGheedId, 9, "another opcode runs"},
	                       Other {0x38, RefreshRequest, MapGheedId, 8, "a short command runs"}}) {
		const int before = g_passed;
		Check(Send(o.opcode, o.request, o.vendor, o.size) == net::ClientCommandOutcome::PassThrough && g_passed == before + 1, o.what);
	}
	Check(FilterRefresh(nullptr, [](uint32_t) noexcept { return true; }) == net::ClientCommandOutcome::PassThrough,
	      "no request, nothing refused");
}

}  // namespace

int main() {
	CheckRefresh();
	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
