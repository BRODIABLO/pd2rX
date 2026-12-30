// Map Gheed's one stock stays through D2R's restock check, and every other store is still restocked (BRODIABLO/Diablo#1856).
// D2RLoader's Refresh Stock is refused for him and no other command is touched (BRODIABLO/Diablo#1956).
#include "gheed_restock.h"

#include <cstdio>
#include <initializer_list>

namespace {

using namespace pd2::gheed;

constexpr uint16_t Gheed = 147, Akara = 148;
constexpr uint64_t RestockAfter = 0x3a980;
constexpr uint64_t Filled = 1000;

int g_failures = 0;

void Check(bool ok, const char* what) {
	if (!ok) {
		std::printf("FAIL: %s\n", what);
		++g_failures;
	}
}

struct Stores {
	alignas(8) uint8_t records[2 * StoreRecordSize] {};
	Stores() {
		Set(0, Akara);
		Set(1, Gheed);
	}
	void Set(size_t i, uint16_t npcClass) {
		uint8_t* record = records + i * StoreRecordSize;
		std::memcpy(record, &npcClass, sizeof(npcClass));
		record[StoreFilled] = 1;
		std::memcpy(record + StoreStamp, &Filled, sizeof(Filled));
	}
	uint8_t* Of(uint16_t npcClass) { return FindStore(records, 2, npcClass); }
	// D2R 0x503290, for records of the act whose NPC exists and is not trading
	void Restock(bool lastPlayer, uint64_t now) {
		for (size_t i = 0; i < 2; ++i) {
			uint8_t* record = records + i * StoreRecordSize;
			uint64_t stamp = 0;
			std::memcpy(&stamp, record + StoreStamp, sizeof(stamp));
			if (record[StoreFilled] == 0) {
				continue;
			}
			if (lastPlayer) {
				record[StoreFilled] = 0;
				std::memset(record + StoreStamp, 0, sizeof(stamp));
			} else if (now > stamp + RestockAfter) {
				record[StoreRestock] = 1;
				std::memcpy(record + StoreStamp, &now, sizeof(now));
			}
		}
	}
};

auto Untouched(const uint8_t* record) -> bool {
	return record[StoreFilled] == 1 && record[StoreRestock] == 0 && std::memcmp(record + StoreStamp, &Filled, sizeof(Filled)) == 0;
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
	Stores s;
	Check(s.Of(Akara) == s.records && s.Of(Gheed) == s.records + StoreRecordSize, "a record is found by its NPC's class");
	Check(s.Of(1) == nullptr && FindStore(nullptr, 2, Gheed) == nullptr, "no record, none found");

	for (const bool last : {true, false}) {
		constexpr uint64_t Late = Filled + RestockAfter + 1;
		Stores kept;
		KeepThroughRestock(kept.Of(Gheed), [&] { kept.Restock(last, Late); });
		Check(Untouched(kept.Of(Gheed)), last ? "his stock stays when the last player leaves" : "his stock stays past the timer");
		Check(!Untouched(kept.Of(Akara)), "another vendor is still restocked");
		Stores plain;
		KeepThroughRestock(nullptr, [&] { plain.Restock(last, Late); });
		Check(!Untouched(plain.Of(Gheed)), "town Gheed is still restocked with no map stock");
	}

	Stores empty;
	empty.Of(Gheed)[StoreFilled] = 0;
	KeepThroughRestock(empty.Of(Gheed), [&] { empty.Restock(true, 0); });
	Check(empty.Of(Gheed)[StoreFilled] == 0, "an empty store is not marked filled");

	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
