// Rack Randomizer (BRODIABLO/Diablo#856, decided in #834): offline weapon racks and armor stands roll their base with a
// private random seed instead of the room seed.
//
// Ported from MadMike's d2rl-rack-randomizer (https://github.com/MadMike616/d2rl-rack-randomizer, base
// 4d7058bdca3e09441ee5f7987ff2f864ba9b02b4, v1.0.0, with the D2RLoader 1.4.0 native profile of the Diablo workspace's
// plugin-dev/rack-randomizer v1.0.0+v140.1 patch), under its MIT license:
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
// How it works: D2RCore's SelectArmorDropRow and SelectWeaponDropRow exports are the rack and armor stand base pickers;
// D2R reaches them through a slot in its image (the picker slot), which this rule points at its own function. When the
// call comes from the audited drop function (the thunk's other callers pass through by return address) in an offline
// game (game +0x101 is 3), the stock picker runs with a fresh BCrypt seed; the caller keeps its own seed pointer for the
// item's creation. The rule installs only when the game mode reader, the RNG, the criteria filter, both drop functions,
// both thunks, both picker slots and both Core selectors are the bytes audited for D2RLoader 1.4.x (FNV-1a hashes), and
// both slots are committed in one MutationService transaction; anything else leaves racks to D2R untouched.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "registry.h"

#include "log.h"

#include <windows.h>
#include <bcrypt.h>
#include <intrin.h>
#pragma comment(lib, "bcrypt.lib")

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>

namespace {

using Seed = uint64_t;
using Picker = int(__fastcall*)(const void* game, Seed* rng, int itemLevel, int type, int ignoreRarity);

struct RackProfile {
	const char* selectorExport;
	uintptr_t dropRva;
	size_t dropSize;
	uint64_t dropHash;
	uintptr_t returnRva;  // the drop function's call to the thunk
	uintptr_t thunkRva;
	std::array<uint8_t, 6> thunkBytes;
	uintptr_t slotRva;  // the picker slot in D2R's image
	uintptr_t criteriaSlotRva;  // in D2RCore
	uint64_t selectorHash;
};

struct NativeProfile {
	const char* name;
	RackProfile armor;
	RackProfile weapon;
	uint64_t criteriaHash;  // the candidate filter both selectors forward the seed through (at CriteriaRva)
};

// D2RLoader 1.4.0 (witnesses from its mapped capture, BRODIABLO/Diablo#293): both Core selectors read one shared criteria slot.
constexpr NativeProfile Loader140 {"1.4.0",
                                   {"SelectArmorDropRow", 0x43F4F0, 499, 0x0192743399E15B93, 0x43F584, 0x3E2C004,
                                    {0xFF, 0x25, 0x0E, 0xF3, 0xFF, 0xFF}, 0x3E2B318, 0x8BAD40, 0x3BB0318CFC1B99E6},
                                   {"SelectWeaponDropRow", 0x4414C0, 533, 0x4BE743AF79BFE588, 0x441566, 0x3E2C00A,
                                    {0xFF, 0x25, 0x10, 0xF3, 0xFF, 0xFF}, 0x3E2B320, 0x8BAD40, 0xC45BEEE9ACF8B66B},
                                   0x5FAB47781EF730F3};
// D2RLoader 1.4.1 (read from a live slot, BRODIABLO/Diablo#856): the game code is 1.4.0's with one call displacement into a
// loader relay changed in each drop function and in the filter (2 bytes each); the Core selectors differ only in their five
// relocated operands; the thunks, picker slots and the criteria slot moved with the loader's relay and Core's data.
constexpr NativeProfile Loader141 {"1.4.1",
                                   {"SelectArmorDropRow", 0x43F4F0, 499, 0x509EFF96EA20B2B8, 0x43F584, 0x3E2C328,
                                    {0xFF, 0x25, 0x3A, 0xF2, 0xFF, 0xFF}, 0x3E2B568, 0x8D8510, 0xFF8BAE7D5FE5AEA4},
                                   {"SelectWeaponDropRow", 0x4414C0, 533, 0xE8A4FE49408568EF, 0x441566, 0x3E2C32E,
                                    {0xFF, 0x25, 0x3C, 0xF2, 0xFF, 0xFF}, 0x3E2B570, 0x8D8510, 0x07B55D45167E705B},
                                   0xB274DE40ECB0C944};
constexpr uint64_t CriteriaRva = 0x4445E0;
constexpr size_t CriteriaSize = 0x95;

constexpr uintptr_t GameModeOffset = 0x101;  // the server's player-count code reads this byte as the game mode
constexpr uint8_t OfflineGameMode = 3;
constexpr uintptr_t ModeReaderRva = 0x425202;
constexpr std::array<uint8_t, 24> ModeReader {0x0F, 0xB6, 0x8B, 0x01, 0x01, 0x00, 0x00, 0x8B, 0x54, 0x24, 0x30, 0x83,
                                              0xE9, 0x01, 0x74, 0x0A, 0x83, 0xE9, 0x01, 0x74, 0x05, 0x83, 0xF9, 0x01};

uintptr_t g_exeBase = 0;
Picker g_originalArmor = nullptr;
Picker g_originalWeapon = nullptr;
std::atomic_bool g_reportedArmor {false};
std::atomic_bool g_reportedWeapon {false};
const NativeProfile* g_profile = nullptr;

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

Picker ValidateRack(HMODULE core, const RackProfile& rack) noexcept {
	const auto picker = reinterpret_cast<uintptr_t>(GetProcAddress(core, rack.selectorExport));
	uintptr_t installed = 0;
	if (picker == 0 || !Matches(g_exeBase + rack.thunkRva, rack.thunkBytes) ||
	    !MatchesBody(g_exeBase + rack.dropRva, rack.dropSize, rack.dropHash) ||
	    !ReadBytes(g_exeBase + rack.slotRva, &installed, sizeof(installed)) || installed != picker ||
	    !MatchesBody(picker, 519, rack.selectorHash)) {
		return nullptr;
	}
	return reinterpret_cast<Picker>(picker);
}

bool ValidateCriteriaSlot(HMODULE core, const RackProfile& rack) noexcept {
	uintptr_t installed = 0;
	return ReadBytes(reinterpret_cast<uintptr_t>(core) + rack.criteriaSlotRva, &installed, sizeof(installed)) &&
	       installed == g_exeBase + CriteriaRva;
}

int SelectBase(Picker original, const RackProfile& rack, std::atomic_bool& reported, const void* caller, const void* game,
               Seed* roomSeed, int level, int type, int ignoreRarity) noexcept {
	uint8_t mode = 0;
	Seed freshSeed = 0;
	if (reinterpret_cast<uintptr_t>(caller) == g_exeBase + rack.returnRva && game != nullptr && roomSeed != nullptr &&
	    ReadBytes(reinterpret_cast<uintptr_t>(game) + GameModeOffset, &mode, sizeof(mode)) && mode == OfflineGameMode &&
	    BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&freshSeed), sizeof(freshSeed), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0 &&
	    freshSeed != 0) {
		// The caller retains its original seed pointer for subsequent item creation.
		const int selected = original(game, &freshSeed, level, type, ignoreRarity);
		if (selected >= 0 && !reported.exchange(true, std::memory_order_relaxed)) {
			plog::Info(&rack == &g_profile->armor ? "rack randomizer: an armor stand selected a base using a private RNG"
			                           : "rack randomizer: a weapon rack selected a base using a private RNG");
		}
		return selected;
	}
	return original(game, roomSeed, level, type, ignoreRarity);
}

int __fastcall SelectArmor(const void* game, Seed* rng, int level, int type, int ignoreRarity) noexcept {
	return SelectBase(g_originalArmor, g_profile->armor, g_reportedArmor, _ReturnAddress(), game, rng, level, type, ignoreRarity);
}

int __fastcall SelectWeapon(const void* game, Seed* rng, int level, int type, int ignoreRarity) noexcept {
	return SelectBase(g_originalWeapon, g_profile->weapon, g_reportedWeapon, _ReturnAddress(), game, rng, level, type, ignoreRarity);
}

D2RL::Mutations::Result StagePicker(const D2RL::PluginContext* context, const D2RL::MutationService& mutations,
                                    D2RL::Mutations::TransactionHandle transaction, const RackProfile& rack, Picker original,
                                    Picker replacement) noexcept {
	const D2RL::Mutations::BytePatchRequest request {.structSize = D2RL::Mutations::BytePatchRequestSize,
	                                                 .rva = rack.slotRva,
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
	if (why == nullptr && (core == nullptr || !Matches(g_exeBase + ModeReaderRva, ModeReader) ||
	                       !MatchesBody(g_exeBase + 0x2EFBF0, 16, 0x9146A8FFCA39B92A) ||
	                       !MatchesBody(g_exeBase + 0x153B00, 0x60, 0x81D7ABFA72A1C3D3))) {
		why = "native mode or RNG contract differs";
	}
	Picker armor = nullptr;
	Picker weapon = nullptr;
	const NativeProfile* admitted = nullptr;
	if (why == nullptr) {
		// Both selectors must forward the seed through the audited candidate filter.
		for (const NativeProfile* profile : {&Loader140, &Loader141}) {
			if (!MatchesBody(g_exeBase + CriteriaRva, CriteriaSize, profile->criteriaHash) ||
			    !ValidateCriteriaSlot(core, profile->armor) || !ValidateCriteriaSlot(core, profile->weapon)) {
				continue;
			}
			armor = ValidateRack(core, profile->armor);
			weapon = ValidateRack(core, profile->weapon);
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
		g_profile = admitted;
		if (mutations->beginTransaction(context, &transaction) != Result::Success) {
			why = "transaction";
		} else if (StagePicker(context, *mutations, transaction, admitted->armor, armor, SelectArmor) != Result::Success ||
		           StagePicker(context, *mutations, transaction, admitted->weapon, weapon, SelectWeapon) != Result::Success) {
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
	plog::Info("rack randomizer: armed for offline weapon racks and armor stands (%s image)", g_profile->name);
	std::snprintf(report, reportSize, "rack randomizer, armor and weapon picker slots (%s)", g_profile->name);
	return true;
}

PD2R_RULE(InstallRackRandomizer, 580)
