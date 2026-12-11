// Legacy tile cache cap (#778): D2CMP keeps each loaded DT1 file whole in an LRU cache that D2R sizes at 10 MiB
// (`mov edx, 0xA00000` before the cache init, D2R 3.4 rva 0xe4ed0). Poisoned Well's rivbank.dt1 is 28.9 MB, so the
// legacy toggle there fails `dwSize < ptCache->dwMaxAllocated` (LRUCache.cpp:109) and hangs. The cap only bounds what
// the cache may hold (the init allocates no memory from it), so 64 MiB fits the level's nine DT1s (44.4 MB) at once.
// No SDK service sizes D2CMP caches: the immediate is patched through MutationService. The init runs once at startup,
// after plugins install (Slot5 check: the live cap still read 0 at install).
#include "part_registry.h"

#include <D2RLPlugin/mutations.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

constexpr uint32_t NewCap = 0x4000000;

// test ebx, ebx; je; mov edx, 0xA00000 (the DT1 file cache); mov ecx, 0x600000 (the tile block cache); call init
constexpr const char* CapPattern = "85 DB 74 0F BA 00 00 A0 00 B9 00 00 60 00 E8";
constexpr int CapAt = 4;

auto PatchCap(const D2RL::PluginContext* context, uint64_t rva) noexcept -> bool {
	constexpr uint8_t Expected[] = {0xBA, 0x00, 0x00, 0xA0, 0x00};
	uint8_t bytes[sizeof(Expected)] = {0xBA};
	std::memcpy(bytes + 1, &NewCap, sizeof(NewCap));
	const D2RL::MutationService* mutations = nullptr;
	if (context->QueryService(&mutations) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasMutationServiceField(mutations, D2RL::MutationServiceRequiredSize)) {
		return false;
	}
	D2RL::Mutations::TransactionHandle transaction = 0;
	if (mutations->beginTransaction(context, &transaction) != D2RL::Mutations::Result::Success) {
		return false;
	}
	const D2RL::Mutations::BytePatchRequest request {.structSize = D2RL::Mutations::BytePatchRequestSize,
	                                                 .rva = rva,
	                                                 .expected = Expected,
	                                                 .expectedSize = sizeof(Expected),
	                                                 .bytes = bytes,
	                                                 .size = sizeof(bytes)};
	D2RL::Mutations::OperationHandle operation = 0;
	D2RL::Mutations::CommitResult result {.structSize = D2RL::Mutations::CommitResultSize};
	if (mutations->stageBytePatch(context, transaction, &request, &operation) != D2RL::Mutations::Result::Success ||
	    mutations->commit(context, transaction, &result) != D2RL::Mutations::Result::Success ||
	    result.result != D2RL::Mutations::Result::Success) {
		mutations->cancelTransaction(context, transaction);
		return false;
	}
	return true;
}

void InstallLegacyTileCache(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	uint64_t rva = 0;
	const char* state = sigscan::ScanUnique(context->exeBase, CapPattern, CapAt, &rva) != 1 ? "off (no unique signature)"
	                    : PatchCap(context, rva)                                          ? "on, 10 MiB -> 64 MiB"
	                                                                                      : "off (patch refused)";
	std::snprintf(report, size, "legacy tile cache: %s", state);
}

parts::PartReg r4(4, "tilecache", InstallLegacyTileCache);

}  // namespace
