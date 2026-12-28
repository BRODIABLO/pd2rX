// Map Gheed's one stock stays through D2R's restock check, and every other store is still restocked (BRODIABLO/Diablo#1856).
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

}  // namespace

int main() {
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
