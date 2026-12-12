// Rack Randomizer (BRODIABLO/Diablo#856, decided in #834): offline weapon racks and armor stands roll their base with a
// private random seed instead of the room seed.
//
// Ported from MadMike's d2rl-rack-randomizer (https://github.com/MadMike616/d2rl-rack-randomizer, base
// 4d7058bdca3e09441ee5f7987ff2f864ba9b02b4, v1.0.0, with the D2RLoader 1.4.0 and 1.4.1 native profiles of the Diablo
// workspace's plugin-dev/rack-randomizer v1.0.0+v140.1 patch), under its MIT license:
//
// MIT License
//
// Copyright (c) 2026 MadMike
//
// Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
// documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
// rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
// persons to whom the Software is furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all copies or substantial portions of the
// Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
// WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
// COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
// OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
//
// How it works: D2RCore's SelectArmorDropRow and SelectWeaponDropRow exports are the rack and armor stand base pickers.
// D2R's drop function calls a thunk whose `jmp [rip+disp]` reads a slot in its image (the picker slot); this rule points
// that slot at its own function. When the call comes from the drop function (the thunk's other callers pass through by
// return address) in an offline game (game +0x101 is 3), the stock picker runs with a fresh BCrypt seed; the caller keeps
// its own seed pointer for the item's creation.
//
// Addresses: every game function is found by a unique byte signature (plugin_common's sigscan), never a fixed RVA, and
// the rest is derived from the found code: the drop function's signature ends with its call to the thunk (the return
// address and the thunk), the thunk's `jmp [rip+disp]` names the picker slot, and the Core selector's
// `mov r10, [rip+disp]` names the criteria slot. The rule installs only when the mode reader, the RNG, the criteria
// filter, both drop functions and both Core selectors then hash to the bytes audited for D2RLoader 1.4.x (FNV-1a), the
// thunks are `jmp [rip+disp]`, each picker slot holds its Core selector and the criteria slot holds the filter; both
// slots are committed in one MutationService transaction. Anything else leaves racks to D2R untouched.
//
// Why a hook: no PluginSDK service exposes the rack and armor stand base pick, so the rule redirects D2R's picker slots
// through MutationService.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "registry.h"

#include "log.h"
#include "sig.h"

#include <windows.h>
#include <bcrypt.h>
#include <intrin.h>
#pragma comment(lib, "bcrypt.lib")

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string_view>

namespace {

using Seed = uint64_t;
using Picker = int(__fastcall*)(const void* game, Seed* rng, int itemLevel, int type, int ignoreRarity);

// Signatures read from the D2RLoader 1.4.0 capture (BRODIABLO/Diablo#856), each unique in its executable sections. Every
// call displacement and the stack cookie's rip operand is a wildcard: D2RLoader 1.4.1 changed one call displacement in
// each drop function and in the filter. A drop function's signature starts at its entry and ends with its call to the
// thunk, so the match plus the signature's length is the return address the rule recognizes.
constexpr const char* ArmorDropPattern =
	"40 55 53 56 57 41 55 41 56 41 57 48 8D 6C 24 B0 48 81 EC 50 01 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 30 "
	"48 8B 85 B8 00 00 00 48 8B F1 48 8B CA 48 89 44 24 58 41 8B F9 4D 8B F8 4C 8B F2 E8 ?? ?? ?? ?? 44 0F B6 86 04 01 "
	"00 00 45 33 C9 80 BE 06 01 00 00 01 8B D0 48 8B CE 41 0F 95 C1 E8 ?? ?? ?? ?? 8B D8 83 F8 01 7E 02 FF CB 49 8B CE "
	"E8 ?? ?? ?? ?? 8B 8D B0 00 00 00 44 8B CF 89 4C 24 20 44 8B C3 48 8B CE 48 8B D0 4C 8B E8 E8 ?? ?? ?? ??";
constexpr const char* WeaponDropPattern =
	"40 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 A8 48 81 EC 58 01 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 "
	"40 48 8B 85 C8 00 00 00 48 8B F1 48 8B CA 48 89 44 24 60 45 8B E9 4C 89 44 24 58 48 8B DA 48 89 54 24 50 E8 ?? ?? "
	"?? ?? 44 0F B6 86 04 01 00 00 45 33 C9 80 BE 06 01 00 00 01 8B D0 48 8B CE 41 0F 95 C1 E8 ?? ?? ?? ?? 44 8B F0 83 "
	"F8 01 7E 03 41 FF CE 48 8B CB E8 ?? ?? ?? ?? 44 8B BD C0 00 00 00 4C 8B E0 33 DB 0F 1F 00 45 8B CD 44 89 7C 24 20 "
	"45 8B C6 49 8B D4 48 8B CE E8 ?? ?? ?? ??";
// The candidate filter both selectors forward the seed through (the whole function).
constexpr const char* CriteriaPattern =
	"48 89 5C 24 08 57 48 83 EC 20 48 8B FA 45 85 C9 BA 01 00 00 00 49 8B D8 41 0F 4F D1 41 80 B8 43 01 00 00 00 76 62 "
	"41 80 B8 3A 01 00 00 00 75 58 41 0F B6 80 0D 01 00 00 3B C2 7F 4C 83 7C 24 58 00 75 21 E8 ?? ?? ?? ?? 0F B6 93 0C "
	"01 00 00 0F B6 C0 2B D0 85 D2 7E 0C 48 8B CF E8 ?? ?? ?? ?? 85 C0 75 24 8B 54 24 50 83 FA FF 74 0B 0F BF 8B 2E 01 "
	"00 00 3B CA 75 10 B8 01 00 00 00 48 8B 5C 24 30 48 83 C4 20 5F C3 48 8B 5C 24 30 33 C0 48 83 C4 20 5F C3";
// The server's player-count code reading game +0x101 as the game mode.
constexpr const char* ModeReaderPattern = "0F B6 8B 01 01 00 00 8B 54 24 30 83 E9 01 74 0A 83 E9 01 74 05 83 F9 01";
// The seed LCG (multiplier 0x6AC690C5) and the game's seed getter.
constexpr const char* RngPattern =
	"44 8B CA 48 8B D1 45 85 C9 7F 03 33 C0 C3 8B 01 8B 49 04 4C 69 C0 C5 90 C6 6A 4C 03 C1 41 8D 49 FF 44 89 02 41 85 "
	"C9 74 15 49 8B C8 41 8B C0 48";
constexpr const char* SeedGetterPattern = "48 85 C9 74 08 48 8D 81 A0 00 00 00 C3 33 C0 C3";

constexpr size_t PatternBytes(const char* pattern) noexcept {
	return (std::string_view(pattern).size() + 1) / 3;
}

struct RackAudit {
	const char* selectorExport;
	size_t dropSize;
	uint64_t dropHash;
	uint64_t selectorHash;
};

struct NativeProfile {
	const char* name;
	RackAudit armor;
	RackAudit weapon;
	uint64_t criteriaHash;
};

// D2RLoader 1.4.0 (hashes from its mapped capture, BRODIABLO/Diablo#293).
constexpr NativeProfile Loader140 {"1.4.0",
                                   {"SelectArmorDropRow", 499, 0x0192743399E15B93, 0x3BB0318CFC1B99E6},
                                   {"SelectWeaponDropRow", 533, 0x4BE743AF79BFE588, 0xC45BEEE9ACF8B66B},
                                   0x5FAB47781EF730F3};
// D2RLoader 1.4.1 (read from a live slot, BRODIABLO/Diablo#856): the game code is 1.4.0's with one call displacement into a
// loader relay changed in each drop function and in the filter (2 bytes each); the Core selectors differ only in their five
// relocated operands.
constexpr NativeProfile Loader141 {"1.4.1",
                                   {"SelectArmorDropRow", 499, 0x509EFF96EA20B2B8, 0xFF8BAE7D5FE5AEA4},
                                   {"SelectWeaponDropRow", 533, 0xE8A4FE49408568EF, 0x07B55D45167E705B},
                                   0xB274DE40ECB0C944};
constexpr size_t CriteriaSize = 0x95;
constexpr size_t SelectorSize = 519;
constexpr size_t RngSize = 0x60;
constexpr uint64_t RngHash = 0x81D7ABFA72A1C3D3;
// Inside a hashed Core selector: `mov r10, [rip+disp32]`, the load of the filter from the criteria slot.
constexpr size_t CriteriaLoadAt = 0x160;
constexpr std::array<uint8_t, 3> CriteriaLoad {0x4C, 0x8B, 0x15};
constexpr std::array<uint8_t, 2> ThunkJump {0xFF, 0x25};  // jmp [rip+disp32]

constexpr uintptr_t GameModeOffset = 0x101;  // the byte the mode reader reads
constexpr uint8_t OfflineGameMode = 3;

// One rack kind on the running image: found by its drop function's signature, the rest derived from code.
struct RackSite {
	const char* kind;  // as the roll line names it
	const char* pattern;
	uint64_t dropRva = 0;
	uint64_t returnRva = 0;  // after the drop function's call to the thunk
	uint64_t thunkRva = 0;
	uint64_t slotRva = 0;  // the picker slot the thunk jumps through
};

uintptr_t g_exeBase = 0;
RackSite g_armor {"an armor stand", ArmorDropPattern};
RackSite g_weapon {"a weapon rack", WeaponDropPattern};
Picker g_originalArmor = nullptr;
Picker g_originalWeapon = nullptr;
std::atomic_bool g_reportedArmor {false};
std::atomic_bool g_reportedWeapon {false};

bool ReadBytes(uintptr_t address, void* output, size_t size) noexcept {
	SIZE_T copied = 0;
	return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), output, size, &copied) && copied == size;
}

template <size_t N>
bool Matches(uintptr_t address, const std::array<uint8_t, N>& expected) noexcept {
	std::array<uint8_t, N> actual {};
	return ReadBytes(address, actual.data(), N) && actual == expected;
}

bool MatchesBody(uintptr_t address, size_t size, uint64_t expected) noexcept {
	std::array<uint8_t, 533> code {};
	if (size > code.size() || !ReadBytes(address, code.data(), size)) {
		return false;
	}
	uint64_t hash = 0xCBF29CE484222325;
	for (size_t i = 0; i < size; ++i) {
		hash ^= code[i];
		hash *= 0x100000001B3;
	}
	return hash == expected;
}

// The address a rip-relative operand names: `disp32` ends `instructionSize` bytes after `instruction`.
bool RipTarget(uintptr_t instruction, size_t instructionSize, uintptr_t* target) noexcept {
	int32_t displacement = 0;
	if (!ReadBytes(instruction + instructionSize - sizeof(displacement), &displacement, sizeof(displacement))) {
		return false;
	}
	*target = instruction + instructionSize + static_cast<intptr_t>(displacement);
	return true;
}

uint32_t ImageSize(uintptr_t base) noexcept {
	LONG headers = 0;
	uint32_t size = 0;
	return ReadBytes(base + offsetof(IMAGE_DOS_HEADER, e_lfanew), &headers, sizeof(headers)) &&
	               ReadBytes(base + headers + offsetof(IMAGE_NT_HEADERS64, OptionalHeader.SizeOfImage), &size, sizeof(size))
	           ? size
	           : 0;
}

bool ScanOne(const char* name, const char* pattern, uint64_t* rva) noexcept {
	const int found = sigscan::ScanUnique(g_exeBase, pattern, 0, rva);
	if (found != 1) {
		plog::Warn("rack randomizer: %s signature: %d matches", name, found);
		return false;
	}
	return true;
}

// The drop function by signature; its last call is to the thunk, whose `jmp [rip+disp32]` reads the picker slot.
bool ResolveRack(RackSite& site) noexcept {
	const uint64_t imageSize = ImageSize(g_exeBase);
	uintptr_t thunk = 0;
	uintptr_t slot = 0;
	if (!ScanOne(site.kind, site.pattern, &site.dropRva)) {
		return false;
	}
	site.returnRva = site.dropRva + PatternBytes(site.pattern);
	if (!RipTarget(g_exeBase + site.returnRva - 5, 5, &thunk) || thunk < g_exeBase || thunk - g_exeBase >= imageSize ||
	    !Matches(thunk, ThunkJump) || !RipTarget(thunk, 6, &slot) || slot < g_exeBase ||
	    slot - g_exeBase + sizeof(Picker) > imageSize) {
		plog::Warn("rack randomizer: %s thunk is not a jmp through a slot in the image", site.kind);
		return false;
	}
	site.thunkRva = thunk - g_exeBase;
	site.slotRva = slot - g_exeBase;
	return true;
}

// The resolved rack against one audited profile: its drop function, its picker slot holding its Core selector, the
// selector's bytes, and the selector's criteria slot holding the filter.
Picker AdmitRack(HMODULE core, const RackAudit& audit, const RackSite& site, uint64_t criteriaRva) noexcept {
	const auto picker = reinterpret_cast<uintptr_t>(GetProcAddress(core, audit.selectorExport));
	uintptr_t installed = 0;
	uintptr_t criteriaSlot = 0;
	uintptr_t filter = 0;
	if (picker == 0 || !MatchesBody(g_exeBase + site.dropRva, audit.dropSize, audit.dropHash) ||
	    site.returnRva - site.dropRva > audit.dropSize || !ReadBytes(g_exeBase + site.slotRva, &installed, sizeof(installed)) ||
	    installed != picker || !MatchesBody(picker, SelectorSize, audit.selectorHash) ||
	    !Matches(picker + CriteriaLoadAt, CriteriaLoad) || !RipTarget(picker + CriteriaLoadAt, 7, &criteriaSlot) ||
	    !ReadBytes(criteriaSlot, &filter, sizeof(filter)) || filter != g_exeBase + criteriaRva) {
		return nullptr;
	}
	return reinterpret_cast<Picker>(picker);
}

int SelectBase(Picker original, const RackSite& site, std::atomic_bool& reported, const void* caller, const void* game,
               Seed* roomSeed, int level, int type, int ignoreRarity) noexcept {
	uint8_t mode = 0;
	Seed freshSeed = 0;
	if (reinterpret_cast<uintptr_t>(caller) == g_exeBase + site.returnRva && game != nullptr && roomSeed != nullptr &&
	    ReadBytes(reinterpret_cast<uintptr_t>(game) + GameModeOffset, &mode, sizeof(mode)) && mode == OfflineGameMode &&
	    BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&freshSeed), sizeof(freshSeed), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0 &&
	    freshSeed != 0) {
		// The caller retains its original seed pointer for subsequent item creation.
		const int selected = original(game, &freshSeed, level, type, ignoreRarity);
		if (selected >= 0 && !reported.exchange(true, std::memory_order_relaxed)) {
			plog::Info("rack randomizer: %s selected a base using a private RNG", site.kind);
		}
		return selected;
	}
	return original(game, roomSeed, level, type, ignoreRarity);
}

int __fastcall SelectArmor(const void* game, Seed* rng, int level, int type, int ignoreRarity) noexcept {
	return SelectBase(g_originalArmor, g_armor, g_reportedArmor, _ReturnAddress(), game, rng, level, type, ignoreRarity);
}

int __fastcall SelectWeapon(const void* game, Seed* rng, int level, int type, int ignoreRarity) noexcept {
	return SelectBase(g_originalWeapon, g_weapon, g_reportedWeapon, _ReturnAddress(), game, rng, level, type, ignoreRarity);
}

D2RL::Mutations::Result StagePicker(const D2RL::PluginContext* context, const D2RL::MutationService& mutations,
                                    D2RL::Mutations::TransactionHandle transaction, const RackSite& site, Picker original,
                                    Picker replacement) noexcept {
	const D2RL::Mutations::BytePatchRequest request {.structSize = D2RL::Mutations::BytePatchRequestSize,
	                                                 .rva = site.slotRva,
	                                                 .expected = &original,
	                                                 .expectedSize = sizeof(original),
	                                                 .bytes = &replacement,
	                                                 .size = sizeof(replacement)};
	D2RL::Mutations::OperationHandle operation = 0;
	return mutations.stageBytePatch(context, transaction, &request, &operation);
}

}  // namespace

auto InstallRackRandomizer(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	using Result = D2RL::Mutations::Result;
	const char* why = nullptr;
	const D2RL::MutationService* mutations = nullptr;
	D2RL::Mutations::TransactionHandle transaction = 0;
	if (context->exeBase == 0 || context->QueryService(&mutations) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasMutationServiceField(mutations, D2RL::MutationServiceRequiredSize) || mutations->beginTransaction == nullptr ||
	    mutations->stageBytePatch == nullptr || mutations->commit == nullptr || mutations->cancelTransaction == nullptr) {
		why = "no mutation service";
	}
	g_exeBase = context->exeBase;
	const HMODULE core = GetModuleHandleW(L"D2RCore.dll");
	uint64_t modeReader = 0;
	uint64_t rng = 0;
	uint64_t seedGetter = 0;
	uint64_t criteria = 0;
	if (why == nullptr &&
	    (core == nullptr || !ScanOne("mode reader", ModeReaderPattern, &modeReader) || !ScanOne("RNG", RngPattern, &rng) ||
	     !MatchesBody(g_exeBase + rng, RngSize, RngHash) || !ScanOne("seed getter", SeedGetterPattern, &seedGetter))) {
		why = "native mode or RNG contract differs";
	}
	if (why == nullptr && (!ScanOne("candidate filter", CriteriaPattern, &criteria) || !ResolveRack(g_armor) ||
	                       !ResolveRack(g_weapon))) {
		why = "a drop function, thunk or picker slot was not found by signature";
	}
	Picker armor = nullptr;
	Picker weapon = nullptr;
	const NativeProfile* admitted = nullptr;
	if (why == nullptr) {
		// Both selectors must forward the seed through the audited candidate filter.
		for (const NativeProfile* profile : {&Loader140, &Loader141}) {
			if (!MatchesBody(g_exeBase + criteria, CriteriaSize, profile->criteriaHash)) {
				continue;
			}
			armor = AdmitRack(core, profile->armor, g_armor, criteria);
			weapon = AdmitRack(core, profile->weapon, g_weapon, criteria);
			if (armor != nullptr && weapon != nullptr) {
				admitted = profile;
				break;
			}
		}
		if (admitted == nullptr) {
			why = "candidate filter, criteria slot or pickers differ from the audited 1.4.x images";
		}
	}
	if (why == nullptr) {
		g_originalArmor = armor;
		g_originalWeapon = weapon;
		if (mutations->beginTransaction(context, &transaction) != Result::Success) {
			why = "transaction";
		} else if (StagePicker(context, *mutations, transaction, g_armor, armor, SelectArmor) != Result::Success ||
		           StagePicker(context, *mutations, transaction, g_weapon, weapon, SelectWeapon) != Result::Success) {
			mutations->cancelTransaction(context, transaction);
			why = "staging the picker slots";
		} else {
			D2RL::Mutations::CommitResult result {.structSize = D2RL::Mutations::CommitResultSize};
			if (mutations->commit(context, transaction, &result) != Result::Success || result.result != Result::Success) {
				why = "committing the picker slots";
			}
		}
	}
	if (why != nullptr) {
		plog::Warn("rack randomizer: off (%s)", why);
		std::snprintf(report, reportSize, "rack randomizer FAILED (%s)", why);
		return false;
	}
	plog::Info("rack randomizer: armed for offline weapon racks and armor stands (%s image; by signature: armor drop 0x%llX "
	           "thunk 0x%llX slot 0x%llX, weapon drop 0x%llX thunk 0x%llX slot 0x%llX, filter 0x%llX)",
	           admitted->name, static_cast<unsigned long long>(g_armor.dropRva), static_cast<unsigned long long>(g_armor.thunkRva),
	           static_cast<unsigned long long>(g_armor.slotRva), static_cast<unsigned long long>(g_weapon.dropRva),
	           static_cast<unsigned long long>(g_weapon.thunkRva), static_cast<unsigned long long>(g_weapon.slotRva),
	           static_cast<unsigned long long>(criteria));
	std::snprintf(report, reportSize, "rack randomizer, armor and weapon picker slots (%s)", admitted->name);
	return true;
}

PD2R_RULE(InstallRackRandomizer, 10030)
