// A monster that casts a server function 49 summon stopped the game on Targets.cpp:84,
// `nListNo < TARGET_LISTNO_MAX_REGULAR` (BRODIABLO/Diablo#1532).
//
// Function 49 (0x5710c0) is the Amazon's Decoy and the Assassin's shadows. Its last step (0x5713e3) puts the summon in the
// caster's target list: 0x58d950(game, summon, 0, list), with the list read from the caster (unit +0x130). Only a player,
// or a unit a player owns, is in one of the lists 0 to 7. A monster is in none (11), so D2R asserts. Three of the mod's
// monster skills use the function: SummonVoidling (563, Void Beast), SummonVoidlingUniqueMap (656) and
// SummonViperUniqueMap (658).
//
// D2R adds nothing to a list after the assertion, and 1.13c returned at the same test without one (1.10f:
// D2GAME_UpdateSummonAI_6FC401F0, `nNodeIndex >= 8`). So the call is skipped for such a caster: the summon is the same as
// before, without the stop. A player's summon still goes through D2R's function.
//
// Why a call site and not an SDK service (PluginSDK 0.6.0, D2RLoader 1.4.2): no service reaches the target lists, and the
// step runs inside function 49, after the summon exists. The redirect goes through MutationService.
#include "monster_summon_list.h"

#include "common.h"
#include "registry.h"

#include "../item_rules.h"

#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>

namespace {

using d2r::Game;
using d2r::Unit;

// mov rcx,rsi / call 0x34b8b0 (the caster's list) / mov r9d,eax / xor r8d,r8d / mov rdx,rdi / mov rcx,rbx / call 0x58d950 /
// mov eax,1 / jmp
constexpr const char* JoinPattern =
    "48 8b ce e8 ?? ?? ?? ?? 44 8b c8 45 33 c0 48 8b d7 48 8b cb e8 ?? ?? ?? ?? b8 01 00 00 00 e9";
constexpr uint32_t JoinCallAt = 20;

using JoinFn = void (*)(Game*, Unit*, int32_t, int32_t) noexcept;
JoinFn g_join = nullptr;
std::array<std::atomic<int32_t>, 8> g_seen {};  // the summons' classes logged this session

// One line a session for each summon that D2R would have stopped on
void LogOnce(const Unit* summon, int32_t list) noexcept {
	const int32_t classId = d2r::At<int32_t>(summon, 4);
	for (auto& seen : g_seen) {
		int32_t free = 0;
		if (seen.compare_exchange_strong(free, classId)) {
			plog::Info("monster-summon-list: first summon of class %d (unit %d) by a monster in target list %d, kept out of the players' lists",
			           classId, d2r::At<int32_t>(summon, 8), list);
			return;
		}
		if (free == classId) {
			return;
		}
	}
}

void Join(Game* game, Unit* summon, int32_t flag, int32_t list) noexcept {
	if (summon == nullptr || pd2r::monster_summon_list::JoinsList(list)) {
		g_join(game, summon, flag, list);
		return;
	}
	LogOnce(summon, list);
}

}  // namespace

auto InstallMonsterSummonList(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const bool on = RedirectCall(context, JoinPattern, JoinCallAt, reinterpret_cast<uint64_t>(&Join),
	                             reinterpret_cast<uint64_t*>(&g_join));
	const char* state = on ? "on" : "FAILED (call site not found or not writable)";
	plog::Info("monster-summon-list: %s", state);
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; monster-summon-list %s", state);
	}
	return on;
}

PD2R_RULE(InstallMonsterSummonList, 10100)
