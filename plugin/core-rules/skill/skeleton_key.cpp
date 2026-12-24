// Skeleton Key Unlimited (#2030): PD2 sends 1.13c D2Game's key use (+0xd4140: the first type-41 key in the inventory
// loses one quantity, or is removed at 1) from the chest operate (+0x6f09d) and the locked-door operate (+0x6aa53) to
// ProjectDiablo.dll 0x10382c90 (PD2.gpr 0x10382c20). It walks the player's inventory list and returns 1 for an item
// whose items.txt code is `rkey` on page 0 (inventory) or 3 (cube), using nothing; otherwise it runs 1.13c's key use.
// D2R's key use is 0x4712a0 (game, player) -> 1 when a key was used, called by the chest operate 0x58e2f0 and the door
// operate 0x58e090 only. D2RLoader 1.4.2 points both calls at its own key use (D2RCore +0xe54900), which never runs the
// old body, so a hook or an SDK function wrap at 0x4712a0 is never reached (BRODIABLO/Diablo#1413). No SDK service
// answers "may this lock open". The SDK's site hook runs the rkey test right before each call instead: with a Skeleton
// Key the code resumes after the call with 1, as if a key was used; without one the loader's key use runs as before.
#include "common.h"
#include "registry.h"

#include "log.h"
#include "pd2_engine.h"
#include "sig.h"

#include <D2RLPlugin/item.h>
#include <D2RLPlugin/mutations.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

namespace mut = D2RL::Mutations;
using d2r::At;
using d2r::Unit;

// Both sites load the call's two arguments from the operate's argument block: mov rdx,[args+0x10] (player) /
// mov rcx,[args] (game). The call's 5 bytes follow; the loader rewrites them, so they are outside the site.
constexpr uint32_t SiteSize = 7;
constexpr uint64_t AfterCall = SiteSize + 5;  // `test eax,eax`
constexpr int ArgsPlayer = 0x10;

struct Lock {
	const char* name;
	const char* pattern;
	int offset;  // from the match to the site
	uint8_t site[SiteSize];
	uint64_t mut::SiteContext::* args;  // the register that holds the argument block at the site
};

constexpr Lock Locks[] = {
	// 0x58e36d: after the test for an Assassin (class 6), who needs no key
	{"chest", "83 f8 06 74 ?? 48 8b 4d ?? 48 8b 51 10 48 8b 09 e8 ?? ?? ?? ?? 85 c0 75 ?? 48 8b 45 ?? ba 17 00 00 00", 9,
     {0x48, 0x8b, 0x51, 0x10, 0x48, 0x8b, 0x09}, &mut::SiteContext::rcx},
	// 0x58e0dc: object mode 6, a locked door
	{"door", "83 f8 06 0f 85 ?? ?? ?? ?? 48 8b 56 10 48 8b 0e e8 ?? ?? ?? ?? 85 c0 0f 85 ?? ?? ?? ?? 48 8b 4e 10 8d 50 17", 9,
     {0x48, 0x8b, 0x56, 0x10, 0x48, 0x8b, 0x0e}, &mut::SiteContext::rsi},
};
constexpr int LockCount = static_cast<int>(sizeof(Locks) / sizeof(Locks[0]));
const uint32_t SkeletonKey = D2RL::Items::MakeItemCode("rkey");

enum Found : int { None, Inventory, Cube, FoundCount };
std::atomic<bool> g_logged[LockCount][FoundCount];  // each outcome is logged once a session

auto FindSkeletonKey(Unit* player) noexcept -> Found {
	void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(player, __FILE__, __LINE__);
	if (inventory == nullptr) {
		return None;
	}
	const auto next = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::InventoryNextItem);
	const auto page = d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemPage);
	const auto code = d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::ItemCode);
	for (Unit* item = d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::InventoryFirstItem)(inventory); item != nullptr;
	     item = next(item)) {
		const uint8_t where = page(item);
		if ((where == 0 || where == d2r::rva::CubePageCube) && code(item) == SkeletonKey) {
			return where == 0 ? Inventory : Cube;
		}
	}
	return None;
}

void LogOnce(int lock, Found found) noexcept {
	if (g_logged[lock][found].exchange(true, std::memory_order_relaxed)) {
		return;
	}
	if (found == None) {
		plog::Info("skeleton-key: locked %s without a Skeleton Key: the game's own key use runs", Locks[lock].name);
	} else {
		plog::Info("skeleton-key: locked %s opened with the Skeleton Key in the %s, no key used", Locks[lock].name,
		           found == Inventory ? "inventory" : "cube");
	}
}

void __cdecl BeforeKeyUse(mut::SiteContext* site, void* userData) noexcept {
	const auto lock = static_cast<int>(reinterpret_cast<intptr_t>(userData));
	const auto* args = reinterpret_cast<const uint8_t*>(site->*Locks[lock].args);
	auto* player = args != nullptr ? At<Unit*>(args, ArgsPlayer) : nullptr;
	if (player == nullptr || At<int32_t>(player, d2r::rva::UnitType) != 0) {
		return;
	}
	const Found found = FindSkeletonKey(player);
	if (found != None) {
		site->rax = 1;
		site->resumeRva = site->rva + AfterCall;
	}
	LogOnce(lock, found);
}

// One transaction per lock, so a chest site that moved leaves doors working and the reverse.
auto HookLock(const D2RL::PluginContext* context, const D2RL::MutationService* mutations, int lock) noexcept -> bool {
	const Lock& at = Locks[lock];
	uint64_t rva = 0;
	const int matches = sigscan::ScanUnique(context->exeBase, at.pattern, at.offset, &rva);
	if (matches != 1) {
		plog::Error("skeleton-key: %s off, its key use call has %d matches", at.name, matches);
		return false;
	}
	const mut::SiteHookRequest request {.structSize = mut::SiteHookRequestSize,
	                                    .rva = rva,
	                                    .expectedBytes = at.site,
	                                    .expectedSize = SiteSize,
	                                    .callback = BeforeKeyUse,
	                                    .userData = reinterpret_cast<void*>(static_cast<intptr_t>(lock))};
	mut::TransactionHandle transaction = 0;
	mut::OperationHandle operation = 0;
	mut::Result result = mutations->beginTransaction(context, &transaction);
	if (result != mut::Result::Success) {
		plog::Error("skeleton-key: %s off, transaction result %u", at.name, static_cast<unsigned>(result));
		return false;
	}
	result = mutations->stageSiteHook(context, transaction, &request, &operation);
	mut::CommitResult commit {.structSize = mut::CommitResultSize};
	if (result == mut::Result::Success) {
		result = mutations->commit(context, transaction, &commit);
	}
	if (result != mut::Result::Success) {
		mutations->cancelTransaction(context, transaction);
		plog::Error("skeleton-key: %s off, site hook at 0x%llx result %u, reason %u", at.name, static_cast<unsigned long long>(rva),
		            static_cast<unsigned>(result), static_cast<unsigned>(commit.failureReason));
		return false;
	}
	plog::Info("skeleton-key: %s site hook at 0x%llx", at.name, static_cast<unsigned long long>(rva));
	return true;
}

}  // namespace

auto InstallSkeletonKey(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	using sigscan::State;
	bool hooked[LockCount] = {};
	const D2RL::MutationService* mutations = nullptr;
	if (d2r::sig::UnitInventory.state != State::Ok || d2r::sig::InventoryFirstItem.state != State::Ok ||
	    d2r::sig::InventoryNextItem.state != State::Ok || d2r::sig::ItemPage.state != State::Ok ||
	    d2r::sig::ItemCode.state != State::Ok) {
		plog::Error("skeleton-key: off, an inventory function was not found");
	} else if (context->QueryService(&mutations) != D2RL::ServiceQueryResult::Success ||
	           !D2RL::HasMutationServiceField(mutations, D2RL::MutationServiceStageSiteHookFieldEnd)) {
		plog::Error("skeleton-key: off, this loader has no site hook service");
	} else {
		for (int lock = 0; lock < LockCount; ++lock) {
			hooked[lock] = HookLock(context, mutations, lock);
		}
	}
	const bool on = hooked[0] && hooked[1];
	const char* state = on ? "on" : hooked[0] ? "chests on, doors FAILED" : hooked[1] ? "chests FAILED, doors on" : "FAILED";
	plog::Info("skeleton-key: pd2 unlimited %s", state);
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; skeleton-key: pd2 unlimited %s", state);
	}
	return on;
}

PD2R_RULE(InstallSkeletonKey, 100)
