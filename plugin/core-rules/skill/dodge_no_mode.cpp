// dodge_no_mode
#include "common.h"
#include "registry.h"

#include "sig_hook.h"

#include <cstdio>
#include <cstring>

using namespace pd2r::skills;

namespace {

// --- Dodge and Avoid without a mode (#2581) ---------------------------------------------------------------------------
// PD2 gives Dodge and Avoid anim NU (skills.txt), so a dodge or avoid plays no animation. D2R's hit handler (0x44a9b0)
// starts the dodge or avoid skill's mode through its start-mode function (0x42d020, (game, unit, unit skill, mode, ...));
// with a NU skill that mode never ends and the Amazon stands frozen. A native hook is needed: no PluginSDK service
// reaches this start. The hit handler is the normal caller with these passive skills (the player use-skill path 0x4f8de0
// can pass one too; refusing a NU start there is harmless). For a Dodge or Avoid skill whose anim is NU, the start
// answers 1 ("not started"): the handler then goes on as when it starts no mode (too soon
// after a get-hit), so the hit's dodge/avoid result stands (the hit is negated) and the unit stays free.
// Evade starts no mode in D2R, so it needs nothing here. Found by signature: the prologue and the null-game assert,
// its call masked.
constexpr int32_t SkillDodge = 13, SkillAvoid = 18;
constexpr int32_t UnitSkillMode = 0x10;  // the unit skill's anim mode, which the start uses (D2R 0x33f770 reads it)
constexpr int32_t ModeNeutral = 1;        // plrmode.txt NU

constexpr uint8_t StartModeEntry[] = {0x4c, 0x8b, 0xdc, 0x4d, 0x89, 0x43, 0x18, 0x53, 0x55, 0x56,
                                      0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x48, 0x83, 0xec, 0x40};

constexpr const char* StartModePattern =
    "4C 8B DC 4D 89 43 18 53 55 56 57 41 54 41 55 41 56 48 83 EC 40 45 8B F1 49 8B C0 48 8B DA 48 8B F9 48 85 C9 "
    "75 ?? 41 88 4B 08 49 8D 4B 08 E8 ?? ?? ?? ?? 84 C0 74 01 CC";

// Only the four register arguments are read; the four stack slots (5th to 8th) pass through whole.
using StartModeFn = int64_t (*)(Game* game, Unit* unit, void* unitSkill, uint32_t mode, int64_t a5, int64_t a6,
                                int64_t a7, int64_t a8) noexcept;

StartModeFn g_startModeOriginal = nullptr;

auto StartModeSkipsNeutralDodge(Game* game, Unit* unit, void* unitSkill, uint32_t mode, int64_t a5, int64_t a6,
                                int64_t a7, int64_t a8) noexcept -> int64_t {
	if (game != nullptr && unitSkill != nullptr) {
		const int32_t id = UnitSkillIdOf(unitSkill);
		if (id == SkillDodge || id == SkillAvoid) {
			if (At<int32_t>(unitSkill, UnitSkillMode) == ModeNeutral) {
				static std::atomic<bool> seen[2] {};
				LogFirst(seen[id == SkillAvoid ? 1 : 0], "dodge/avoid without a mode: a %s plays no animation", id == SkillAvoid ? "avoid" : "dodge");
				return 1;
			}
		}
	}
	return g_startModeOriginal(game, unit, unitSkill, mode, a5, a6, a7, a8);
}

}  // namespace

auto InstallDodgeNoMode(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const bool hooked = sigscan::HookBySignature(context, "StartMode", StartModePattern, 0, StartModeEntry,
	                                             sizeof(StartModeEntry), &StartModeSkipsNeutralDodge,
	                                             &g_startModeOriginal);
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; dodge/avoid without a mode%s",
		              hooked ? "" : " FAILED (signature)");
	}
	return hooked;
}

PD2R_RULE(InstallDodgeNoMode, 480)
