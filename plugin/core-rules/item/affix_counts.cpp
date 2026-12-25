// PD2's affix counts on magic and rare items (BRODIABLO/Diablo#1484; #189, #243, #1829, #1882).
//
// Magic: ProjectDiablo.dll 0x103855d0 replaces both affix picks of 1.13c D2Game's magic roll (+0x103c0). It sets the
// pick's "force" argument, which skips the roll for no affix, always for a map (its type 105, checked first) and else
// from item level 90 for a charm, 85 for a ring, amulet or jewel and 65 for the rest. So these items get a prefix and a
// suffix. A cube recipe that asks for no prefix still gets none, as in PD2.
// Rare: ProjectDiablo.dll 0x10384080 replaces the count in +0x15240: a jewel 4, the rest a minimum of 3, 4 from item
// level 45, 5 from 65 and 6 from 85, plus rand % (7 - minimum).
// Crafted: no rule. PD2's patch table leaves the count in +0x14bf0 alone (its bytes +0x14c60..+0x14cb8), and D2R's
// 0x58a120 rolls the same max(rand % 5, 1/2/3/4 from item level 1/31/51/71).
//
// No SDK service sets a count and D2RLoader 1.4.2 keeps D2R's own generators, so the SDK's site hooks change one
// register in each: the force argument of both picks in the magic maker (0x442c60) and the count in the rare maker
// (0x58bba0), after D2R rolled its own. The three places are the ones RuffnecKk's Progressive Affixes (MIT) patched;
// pd2rX shipped that plugin until this file replaced it.
// A copy of that plugin left in the mod folder loads after core-rules, finds map_items.cpp's hook on the magic maker's
// first bytes and refuses to start, so it changes nothing.
#include "registry.h"

#include "log.h"
#include "part_registry.h"
#include "pd2_engine.h"
#include "sig.h"

#include <D2RLPlugin/mutations.h>

#include <atomic>
#include <cstdint>
#include <cstdio>

namespace affixcounts {

namespace mut = D2RL::Mutations;
using d2r::Unit;

constexpr int32_t TypeRing = 10, TypeAmulet = 12, TypeCharm = 13, TypeJewel = 58;  // itemtypes rows, PD2's too
constexpr int32_t TypeMap = 111;  // itemtypes row "map" (PD2's 105), every map tier
constexpr int RequestItemLevel = 0x18;

constexpr auto MagicForceLevel(bool charm, bool jewelry) noexcept -> int32_t {
	return charm ? 90 : jewelry ? 85 : 65;
}

constexpr auto RareMinimum(int32_t itemLevel) noexcept -> int32_t {
	return itemLevel >= 85 ? 6 : itemLevel >= 65 ? 5 : itemLevel >= 45 ? 4 : 3;
}

struct Site {
	const char* name;
	const char* pattern;
	int offset;  // from the match to the site
	uint8_t bytes[7];
	uint32_t size;
	mut::SiteHookCallback callback;
};

std::atomic<uint32_t> g_magicForced {0};
std::atomic<uint32_t> g_rares[7];  // by count

auto IsType(Unit* item, int32_t type) noexcept -> bool {
	return d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::ItemIsType)(item, type) != 0;
}

auto ItemLevel(uint64_t request) noexcept -> int32_t {
	return d2r::At<int32_t>(reinterpret_cast<const uint8_t*>(request), RequestItemLevel);
}

// Both picks: rdi = Unit** (the item), rsi = the item request.
auto MagicForced(const mut::SiteContext* site) noexcept -> bool {
	Unit* item = *reinterpret_cast<Unit**>(site->rdi);
	if (IsType(item, TypeMap)) {
		return true;
	}
	const bool charm = IsType(item, TypeCharm);
	const bool jewelry = !charm && (IsType(item, TypeRing) || IsType(item, TypeAmulet) || IsType(item, TypeJewel));
	return ItemLevel(site->rsi) >= MagicForceLevel(charm, jewelry);
}

void __cdecl ForcePrefix(mut::SiteContext* site, void*) noexcept {
	if (MagicForced(site)) {
		site->r8 = 1;  // the pick's force argument
	}
}

void __cdecl ForceSuffix(mut::SiteContext* site, void*) noexcept {
	if (MagicForced(site)) {
		site->rbp = 1;  // copied to the pick's force argument just after
		++g_magicForced;
	}
}

// rdi = the item, r13 = the item request, rbx = the item's seed, r12 = D2R's count, not used yet.
void __cdecl RareCount(mut::SiteContext* site, void*) noexcept {
	int32_t count = 4;
	if (!IsType(reinterpret_cast<Unit*>(site->rdi), TypeJewel)) {
		const int32_t minimum = RareMinimum(ItemLevel(site->r13));
		count = minimum + static_cast<int32_t>(d2r::RandomBelow(reinterpret_cast<uint32_t*>(site->rbx), 7 - minimum));
	}
	site->r12 = static_cast<uint64_t>(count);
	++g_rares[count];
}

constexpr Site MagicSites[] = {
	// 0x442caa: mov [rsp+0x20],ebx / mov r9d,ebx, between `setg r8b` (force) and the prefix pick
	{"magic prefix", "48 8b 09 85 c0 45 8b c7 89 44 24 28 41 0f 9f c0 89 5c 24 20 44 8b cb 8b d3 e8", 16,
     {0x89, 0x5c, 0x24, 0x20, 0x44, 0x8b, 0xcb}, 7, ForcePrefix},
	// 0x442ce2: mov r9d,ebx / mov rcx,[rdi]; ebp becomes the suffix pick's r8d
	{"magic suffix", "44 8b cb 48 8b 0f 85 c0 89 44 24 28 8b d3 0f 4f eb 44 89 7c 24 20 44 8b c5 e8", 0,
     {0x44, 0x8b, 0xcb, 0x48, 0x8b, 0x0f}, 6, ForceSuffix},
};
constexpr Site RareSites[] = {
	// 0x58bcae: xor ebx,ebx / test r12d,r12d, where D2R's jewel and common paths meet
	{"rare count", "33 db 45 85 e4 0f 8e ?? ?? ?? ?? 48 8b 84 24 98 00 00 00 49 81 c5 b4 00 00 00", 0,
     {0x33, 0xdb, 0x45, 0x85, 0xe4}, 5, RareCount},
};

// Hooks every site or none.
template <size_t N>
auto HookSites(const D2RL::PluginContext* context, const D2RL::MutationService* mutations, const Site (&sites)[N]) noexcept
    -> bool {
	mut::TransactionHandle transaction = mut::InvalidTransactionHandle;
	mut::Result result = mutations->beginTransaction(context, &transaction);
	if (result != mut::Result::Success) {
		plog::Error("affix counts: %s off, transaction result %u", sites[0].name, static_cast<unsigned>(result));
		return false;
	}
	for (const Site& site : sites) {
		uint64_t rva = 0;
		const int matches = sigscan::ScanUnique(context->exeBase, site.pattern, site.offset, &rva);
		if (matches != 1) {
			mutations->cancelTransaction(context, transaction);
			plog::Error("affix counts: %s off, its place has %d matches", site.name, matches);
			return false;
		}
		const mut::SiteHookRequest request {.structSize = mut::SiteHookRequestSize,
		                                    .rva = rva,
		                                    .expectedBytes = site.bytes,
		                                    .expectedSize = site.size,
		                                    .callback = site.callback};
		mut::OperationHandle operation = mut::InvalidOperationHandle;
		result = mutations->stageSiteHook(context, transaction, &request, &operation);
		if (result != mut::Result::Success) {
			mutations->cancelTransaction(context, transaction);
			plog::Error("affix counts: %s off, site hook at 0x%llx result %u", site.name, static_cast<unsigned long long>(rva),
			            static_cast<unsigned>(result));
			return false;
		}
	}
	mut::CommitResult commit {.structSize = mut::CommitResultSize};
	result = mutations->commit(context, transaction, &commit);
	if (result != mut::Result::Success) {
		mutations->cancelTransaction(context, transaction);
		plog::Error("affix counts: %s off, commit result %u, reason %u", sites[0].name, static_cast<unsigned>(result),
		            static_cast<unsigned>(commit.failureReason));
		return false;
	}
	return true;
}

auto Counters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "affix counts: magic items forced to two affixes %u, rares with 3/4/5/6 affixes %u/%u/%u/%u",
	              g_magicForced.load(), g_rares[3].load(), g_rares[4].load(), g_rares[5].load(), g_rares[6].load());
}

auto Install(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept -> void {
	const D2RL::MutationService* mutations = nullptr;
	const char* off = nullptr;
	if (d2r::sig::ItemIsType.state != sigscan::State::Ok) {
		off = "the item type check was not found";
	} else if (context->QueryService(&mutations) != D2RL::ServiceQueryResult::Success ||
	           !D2RL::HasMutationServiceField(mutations, D2RL::MutationServiceStageSiteHookFieldEnd)) {
		off = "this loader has no site hook service";
	}
	if (off != nullptr) {
		plog::Error("affix counts: off, %s: magic and rare items keep D2R's counts", off);
	}
	const bool magic = off == nullptr && HookSites(context, mutations, MagicSites);
	const bool rare = off == nullptr && HookSites(context, mutations, RareSites);
	plog::Info("affix counts: magic %s, rare %s", magic ? "on" : "off", rare ? "on" : "off");
	rule(magic, "magic affix count", " FAILED");
	rule(rare, "rare affix count", " FAILED");
}

namespace {
const parts::CountersReg g_counters(22, Counters);
}

}  // namespace affixcounts

static void InstallAffixCounts(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	affixcounts::Install(context, rule);
}
PD2R_ITEM_RULE(InstallAffixCounts, 10030)
