// PD2's to-hit chance (#2010): ProjectDiablo.dll 0x10304e70 (installed; PD2.gpr 0x10304e60), called by PD2's to-hit
// roll 0x10305140 (over 1.13c D2Game +0xdde90) as chance(defense, AR, defender level, attacker level), and by its
// client display 0x10305340. D2R's roll (93847 0x44ba60) computes the chance inline: 100 x AR / (AR + def) x 2 x alvl /
// (alvl + dlvl) clamped to 5-95 (0x44bd31-0x44bd64). Its only callers are MeleeRoll (0x44b840; core-rules' splash and
// Blade Sentinel reach it through g_toHitRoll) and missile collision (0x463c5f), both direct calls.
// D2RLoader 1.4.2 cut the 5-95 clamp out of that block and calls its own code at its end (0x44bd65), which applies the
// loader's hit_chance_min_percent and hit_chance_max_percent and sends the SDK's HitRollEvent (BRODIABLO/Diablo#1435).
// That event has no attack rating, defense or levels (#1428) and is not sent for a roll outside a hit, so it cannot carry
// PD2's math. Two site hooks do: the first answers PD2's chance and skips D2R's math; the loader's code then runs on it as
// before; the second takes the loader's own limits off again, since PD2 goes up to 100. A chance that a HitRollEvent
// listener changed stays as the listener left it.
#include "common.h"
#include "registry.h"

#include "log.h"
#include "site_hook.h"

#include <D2RLPlugin/console.h>
#include <D2RLPlugin/game_rules.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string_view>

namespace {

// Pinned values of Pd2Chance (skill/common.h; tools/tests/test_to_hit.py mirrors these): def, AR, dlvl, alvl -> chance
static_assert(Pd2Chance(1000, 1000, 50, 50) == 55);   // D2R: 50
static_assert(Pd2Chance(1000, 3000, 50, 50) == 83);   // D2R: 75
static_assert(Pd2Chance(500, 5000, 50, 50) == 99);    // D2R: 90
static_assert(Pd2Chance(100, 10000, 85, 85) == 100);  // D2R: 95
static_assert(Pd2Chance(500, 5000, 99, 90) == 95);    // D2R: 85
static_assert(Pd2Chance(1000, 10, 80, 10) == 5);      // D2R: 5
static_assert(Pd2Chance(0, 0, 50, 50) == 100);        // no AR and no defense: PD2 skips the 90/111 step
static_assert(Pd2Chance(100, 100, 0, 0) == 5);

// `loader` is the loader's answer to `pd2`: that chance inside its two limits, or what an event listener made of it. The
// limits come off, a listener's own chance stays.
constexpr auto WithoutLoaderLimits(int32_t pd2, int32_t loader, int32_t low, int32_t high) noexcept -> int32_t {
	return loader == std::min(std::max(pd2, low), high) ? pd2 : loader;
}
static_assert(WithoutLoaderLimits(100, 95, 5, 95) == 100 && WithoutLoaderLimits(60, 60, 5, 95) == 60);
static_assert(WithoutLoaderLimits(100, 40, 5, 95) == 40 && WithoutLoaderLimits(5, 20, 20, 95) == 5);

// D2R 1.4.2 0x44bd31: lea ecx,[rax+rbx] / test ecx,ecx (the first site, 5 bytes), the 100 x ratio, the level factor. In:
// eax AR, ebx defense (both moved to >= 0), [rsp+0x38] defender level, r13d attacker level, rsi attacker, r14 defender.
// Then the loader's call (+0x34): eax the chance, out edi the chance to roll with and rax the attacker's seed. The second
// site (+0x3c) is the roll's mov ecx,[rax] / imul rbx,rcx,0x6ac690c5.
constexpr const char* RollPattern =
    "8d 0c 18 85 c9 74 08 6b c0 64 99 f7 f9 8b d0 8b 4c 24 38 ?? ?? ?? ?? ?? 41 03 cd 41 0f af d5 8d 04 12 99 f7 f9 "
    "?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ff 15 ?? ?? ?? ?? 90 90 8b 08 48 69 d9 c5 90 c6 6a";
constexpr int LoaderCallAt = 0x34, RollAt = 0x3c;
constexpr int StackDefenderLevel = 0x38;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::GameRuleService* g_rules = nullptr;

// The loader's limit on a chance to hit; its own default when it cannot be read
auto Limit(D2RL::GameRules::Rule rule, int32_t stock) noexcept -> int32_t {
	int32_t value = stock;
	const bool read = g_rules != nullptr && g_rules->getGameRule(g_context, rule, &value) == D2RL::GameRules::Result::Success;
	return read ? value : stock;
}

// The rolls between the two sites, newest last: a listener of the loader's event may start another roll on this thread.
// The stack pointer names a roll, and a nested one's is lower. So a record at or below the roll at hand's was left by a roll
// that never reached the second site, and goes. A roll deeper than the list holds is not recorded and keeps the loader's
// limits; the rolls around it keep their records.
struct Roll {
	uint64_t rsp;
	int32_t def, ar, dlvl, alvl, chance;
};
class PendingRolls {
public:
	void Push(const Roll& roll) noexcept {
		while (count_ > 0 && rolls_[count_ - 1].rsp <= roll.rsp) {
			--count_;
		}
		if (count_ < Size) {
			rolls_[count_++] = roll;
		}
	}
	// The record of the roll at `rsp`, taken off the list; false when it has none
	auto Take(uint64_t rsp, Roll* roll) noexcept -> bool {
		while (count_ > 0 && rolls_[count_ - 1].rsp < rsp) {
			--count_;
		}
		if (count_ == 0 || rolls_[count_ - 1].rsp != rsp) {
			return false;
		}
		*roll = rolls_[--count_];
		return true;
	}

private:
	static constexpr size_t Size = 8;
	Roll rolls_[Size] = {};
	size_t count_ = 0;
};
thread_local PendingRolls t_rolls;

void __cdecl RollChance(D2RL::Mutations::SiteContext* site, void*) noexcept {
	Roll roll {.rsp = site->rsp};
	roll.def = static_cast<int32_t>(site->rbx);
	roll.ar = static_cast<int32_t>(site->rax);
	roll.dlvl = d2r::At<int32_t>(reinterpret_cast<const void*>(site->rsp), StackDefenderLevel);
	roll.alvl = static_cast<int32_t>(site->r13);
	roll.chance = Pd2Chance(roll.def, roll.ar, roll.dlvl, roll.alvl);
	t_rolls.Push(roll);
	site->rax = static_cast<uint32_t>(roll.chance);
	site->resumeRva = site->rva + LoaderCallAt;
}

void TraceRoll(const D2RL::Mutations::SiteContext* site, const Roll& roll, int32_t loader) noexcept {
	const auto* attacker = reinterpret_cast<const d2r::Unit*>(site->rsi);
	const auto* defender = reinterpret_cast<const d2r::Unit*>(site->r14);
	using namespace d2r::rva;
	plog::Info("to-hit trace: roll, unit type %d class %d on type %d class %d id %u mode %d: AR %d, defense %d, levels %d on %d: "
	           "pd2 %d, loader %d, rolled with %d",
	           d2r::At<int32_t>(attacker, UnitType), d2r::At<int32_t>(attacker, UnitClassId), d2r::At<int32_t>(defender, UnitType),
	           d2r::At<int32_t>(defender, UnitClassId), d2r::At<uint32_t>(defender, UnitIdField), d2r::At<int32_t>(defender, UnitMode),
	           roll.ar, roll.def, roll.alvl, roll.dlvl, roll.chance, loader, static_cast<int32_t>(site->rdi));
}

void __cdecl RollWithChance(D2RL::Mutations::SiteContext* site, void*) noexcept {
	Roll roll {};
	if (!t_rolls.Take(site->rsp, &roll)) {
		return;
	}
	const auto loader = static_cast<int32_t>(site->rdi);
	const int32_t low = Limit(D2RL::GameRules::Rule::HitChanceMinPercent, 5);
	const int32_t high = Limit(D2RL::GameRules::Rule::HitChanceMaxPercent, 95);
	site->rdi = static_cast<uint32_t>(WithoutLoaderLimits(roll.chance, loader, low, high));
	if (g_toHitTrace.load(std::memory_order_relaxed)) {
		TraceRoll(site, roll, loader);
	}
}

constexpr sitehook::Site RollSites[] = {
	{"to-hit chance", RollPattern, 0, 5, RollChance},
	{"to-hit roll", RollPattern, RollAt, 9, RollWithChance},
};

auto TraceCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	const std::string_view args = command->args != nullptr ? std::string_view(command->args, command->argsLength) : "";
	if (args != "on" && args != "off") {
		command->plugin->WriteConsoleMessage("to-hit-trace: usage `to-hit-trace on|off`");
		return D2RL::ConsoleCommandResult::Failed;
	}
	g_toHitTrace.store(args == "on", std::memory_order_relaxed);
	command->plugin->WriteConsoleMessage(args == "on" ? "to-hit-trace: on" : "to-hit-trace: off");
	return D2RL::ConsoleCommandResult::Handled;
}

}  // namespace

std::atomic<bool> g_toHitTrace {false};

auto InstallToHit(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	g_context = context;
	if (context->QueryService(&g_rules) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasGameRuleServiceField(g_rules, D2RL::GameRuleServiceGetGameRuleFieldEnd)) {
		g_rules = nullptr;
	}
	char why[96] = "";
	const bool on = sitehook::Install(context, RollSites, std::size(RollSites), why, sizeof(why));
	if (on) {
		plog::Info("to-hit: pd2 chance on");
	} else {
		plog::Error("to-hit: pd2 chance FAILED (%s): every attack keeps D2R's chance to hit", why);
	}
	if (!context->RegisterConsoleCommand("to-hit-trace", TraceCommand,
	                                     "`to-hit-trace on|off` (dev) logs each to-hit roll and each new chance to hit on the character sheet.")) {
		plog::Warn("to-hit-trace: the console command is not registered");
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; to-hit%s", on ? "" : " FAILED");
	}
	return on;
}

PD2R_RULE(InstallToHit, 20)
