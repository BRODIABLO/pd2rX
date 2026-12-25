// Revive Overhaul (BRODIABLO/Diablo#849, decided in #834): pd2rX's port of the standalone RuffnecKk plugin onto PD2R's
// own Revive code. The rule is skill/revive_overhaul.cpp; this header holds its pure rules (host-checked by
// plugin/tests/revive_overhaul_check.cpp) and the two calls PD2R's Revive do (SrvDoRevive, skill/summon_think.cpp)
// makes around D2R's revive so an Aura Enchanted elite keeps its aura.
// Permanence is not code (BRODIABLO/Diablo#1114): a revive never expires because Revive's duration formula (calc2 in
// skills.txt) is 0, so D2R arms no removal timer for it; skilldesc.txt drops the tooltip's Duration line.
#pragma once

#include "revive_persist.h"

#include <cstddef>
#include <cstdint>

namespace pd2rx::revive {

// --- Follow: D2R's minion step before each think (0x4a3a20), for a monster in state 96 (revive) ---
// The step tests the distance to the owner: within 1 it forces a scatter away from the owner; past 20 it catches up
// (velocity bonus 40, then a walk to within 19). A revive never scatters; with no target it catches up past 8, with
// bonus 80, to within 4 (the standalone's values, after Ogodei's Revive AI improvements).
inline constexpr int32_t ScatterMaxDistance = 1;
inline constexpr int32_t NativeCatchUpDistance = 20;
inline constexpr int32_t CatchUpDistance = 8;
inline constexpr uint8_t FollowDistance = 4;
inline constexpr uint8_t VelocityBonus = 80;

struct Policy {
	bool noScatter = false;  // a revive, target or not
	bool follow = false;     // a revive with no target: the tighter follow
};

constexpr auto SelectPolicy(bool revive, bool hasTarget) noexcept -> Policy {
	return {revive, revive && !hasTarget};
}

// The distance the step compares: 2 skips the scatter (and stays under the catch-up), 21 forces the catch-up
constexpr auto LeashDistance(int32_t distance, Policy policy) noexcept -> int32_t {
	if (distance < 0) {
		return distance;
	}
	if (policy.noScatter && distance <= ScatterMaxDistance) {
		return ScatterMaxDistance + 1;
	}
	if (policy.follow && distance > CatchUpDistance && distance <= NativeCatchUpDistance) {
		return NativeCatchUpDistance + 1;
	}
	return distance;
}

constexpr auto WalkDistance(uint8_t distance, Policy policy) noexcept -> uint8_t {
	return policy.follow ? FollowDistance : distance;
}

constexpr auto CatchUpBonus(uint8_t bonus, Policy policy) noexcept -> uint8_t {
	return policy.follow ? VelocityBonus : bonus;
}

// --- Elite revives ---
// monster type flags (monster data +0x1a, what D2R's 0x38e870 tests): superunique 2, champion 4, unique 8 (a unique
// zombie logs type 0x109; sheet_to_hit.cpp reads 0x02 superunique and 0x08 unique)
inline constexpr uint16_t EliteMask = 0x000e;
inline constexpr uint16_t SuperUniqueFlag = 0x0002;

// D2R's switch-AI test (0x34c730) takes four check switches after the unit: state 143, unique (type flags 2|8), boss
// (monstats flags +0x3c, boss and prime evil) and switchai (monstats flags +0x3e). The fifth argument gates only the
// switchai test. For a Revive target, an elite drops the unique check, and a superunique also drops the switchai check
// (BRODIABLO/Diablo#1116: Lord De Seis, doomknight3, has no switchai). The boss check always stays, so act bosses and the
// boss-flagged superuniques (Griswold, Radament, The Summoner, Nihlathak) are still refused.
struct SwitchAiChecks {
	bool unique = true;
	bool switchAi = true;
};

constexpr auto ReviveSwitchAiChecks(bool elite, bool superUnique) noexcept -> SwitchAiChecks {
	return {!elite, !(elite && superUnique)};
}
// monstats2 flag bytes (+4, +5): corpsesel is 0x80 of the first (flags bit 7); in the second, isatt is 0x01 (bit 8)
// and revive 0x02 (bit 9, what curses.cpp's StateRefused tests)
inline constexpr uint8_t CorpseSelBit = 0x80, ReviveBit = 0x02;

constexpr auto MonStats2AllowsRevive(uint8_t flags4, uint8_t flags5) noexcept -> bool {
	return (flags4 & CorpseSelBit) != 0 && (flags5 & ReviveBit) != 0;
}

// Revive's compiled skills row (id 95): D2R's route (selectproc 3, srvst 21, srvdo 58, cltst 24, cltdo 0) and the route
// that lets the client submit a Revive on an elite corpse (selectproc 2, srvst 0, srvdo 58, cltst 39, cltdo 36).
struct Route {
	uint8_t selectProc = 0;
	int16_t srvSt = 0, srvDo = 0, cltSt = 0, cltDo = 0;
};
inline constexpr Route NativeRoute {3, 21, 58, 24, 0};
inline constexpr Route EliteRoute {2, 0, 58, 39, 36};

constexpr auto SameRoute(Route a, Route b) noexcept -> bool {
	return a.selectProc == b.selectProc && a.srvSt == b.srvSt && a.srvDo == b.srvDo && a.cltSt == b.cltSt && a.cltDo == b.cltDo;
}

// --- A TCP/IP guest's record (BRODIABLO/Diablo#1336) ---
// The record is the guest's own claim. The host raises it only when every line is a revive the skill could have made: the
// rules of the server validator and of D2R's switch-AI test, read from the class's rows, as the corpse is long gone.
inline constexpr uint32_t MonBoss = 0x40, MonPrimeEvil = 0x80, MonSwitchAi = 0x10000;  // monstats flags (+0x3c, +0x3e)
inline constexpr int MonStats2Modes = 0xf0;                                            // the modes a class has
inline constexpr uint8_t ModeWalkBit = 0x04;  // the switch-AI test refuses a class that cannot walk
// What an Aura Enchanted elite can run: boss_aura.cpp's AuraList, then the loader's own (the SDK's AuraSkillIds)
inline constexpr int32_t EliteAuras[] = {541, 542, 543, 365, 545, 546, 547, 548, 98, 368, 108, 123, 122, 369, 113, 115, 428};

struct RaiseFacts {
	bool known = false;  // the class has a monstats and a monstats2 row
	uint32_t monFlags = 0;
	uint8_t stats2Flags4 = 0, stats2Flags5 = 0, modes = 0;
	int32_t superUniqueClass = -1;  // of the line's superunique row, -1 with no such row
	uint32_t umodRows = 0, levelRows = 0;  // rows of monumod and monlvl
};

// Null, or why Revive could not have made this one
constexpr auto WhyNotRaisable(const persist::Kept& kept, const RaiseFacts& facts) noexcept -> const char* {
	if (!facts.known) {
		return "there is no such monster";
	}
	const bool superUnique = (kept.elite.typeFlags & SuperUniqueFlag) != 0;
	if (!MonStats2AllowsRevive(facts.stats2Flags4, facts.stats2Flags5) || (facts.modes & ModeWalkBit) == 0 ||
	    (facts.monFlags & (MonBoss | MonPrimeEvil)) != 0 || ((facts.monFlags & MonSwitchAi) == 0 && !superUnique)) {
		return "Revive cannot raise this monster";
	}
	if (superUnique && facts.superUniqueClass != kept.classId) {
		return "this superunique is another monster";
	}
	if (kept.level < 1 || static_cast<uint32_t>(kept.level) >= facts.levelRows) {
		return "no monster has this level";
	}
	for (size_t i = 0; i < persist::UModCount(kept.elite); ++i) {
		if (kept.elite.umods[i] >= facts.umodRows) {
			return "there is no such elite modifier";
		}
	}
	if (kept.elite.auraSkill != 0) {
		bool listed = false;
		for (const int32_t aura : EliteAuras) {
			listed = listed || aura == kept.elite.auraSkill;
		}
		// The loader's levels for it are a fraction of the monster's; Conviction 20 is the one fixed level
		if (!listed || (kept.elite.auraLevel > 20 && kept.elite.auraLevel > kept.level / 2)) {
			return "no elite monster has this aura";
		}
	}
	return nullptr;
}

// --- Auras ---
inline constexpr uint8_t AuraEnchantedUMod = 30;
inline constexpr size_t MaxUMods = 9;

// The monster's umod list (0-terminated, at most 9) has Aura Enchanted
inline auto HasAuraEnchanted(const uint8_t* umods) noexcept -> bool {
	if (umods == nullptr) {
		return false;
	}
	for (size_t i = 0; i < MaxUMods && umods[i] != 0; ++i) {
		if (umods[i] == AuraEnchantedUMod) {
			return true;
		}
	}
	return false;
}

struct AuraSnapshot {
	int32_t skill = 0;       // 0: nothing to restore
	int32_t ownerGuid = -1;  // the right skill's owner id, given back to the aura start
};

// What the restore does with the skill the revived monster now has on its right
enum class AuraAction : uint8_t { None, Restore, Conflict };

constexpr auto ChooseAuraAction(const AuraSnapshot& before, bool hasRightSkill, int32_t skill, int32_t ownerGuid) noexcept
	-> AuraAction {
	if (before.skill <= 0) {
		return AuraAction::None;
	}
	if (!hasRightSkill) {
		return AuraAction::Restore;
	}
	return skill == before.skill && ownerGuid == before.ownerGuid ? AuraAction::Restore : AuraAction::Conflict;
}

// Called by PD2R's SrvDoRevive (summon_think.cpp): before D2R's revive, with the corpse it targets; after a revive that
// succeeded, with the same unit. Both do nothing when the rule is off.
auto CaptureAura(void* target) noexcept -> AuraSnapshot;
void RestoreAura(void* target, const AuraSnapshot& snapshot) noexcept;

// --- Revives that come back (BRODIABLO/Diablo#1115, skill/revive_persist.cpp) ---
// The overhaul's minion step reports each revive it steps (game thread), with its owner; the record written at GameLeft
// holds the local player's revives seen there.
void TrackRevive(void* monster, void* owner) noexcept;
// The monster a join is raising as a revive on this thread, or null: PD2R's Revive do targets it and the server
// validator admits it, though it is alive.
auto RestoringRevive() noexcept -> void*;

// --- Elite revives that come back (BRODIABLO/Diablo#1116) ---
// Game thread. ReadElite fills `out` with an elite monster's type flags, name seed, superunique row, umods and, with
// Aura Enchanted, the aura it runs (its right skill and level); false (and `out` cleared) for a non-elite or when the
// part is off. MakeElite gives a freshly spawned monster that identity before Revive's do raises it: the fields are
// written, D2R's umod inits run for every umod but Aura Enchanted (whose init would pick an aura), and the kept aura is
// added and started as its right skill, so SrvDoRevive's CaptureAura / RestoreAura keep it through the revive. False when
// the part is off or the aura did not become the right skill.
auto ReadElite(void* monster, persist::Elite* out) noexcept -> bool;
auto MakeElite(void* monster, const persist::Elite& elite) noexcept -> bool;

// Game thread. WhyNotRaisable with the facts of this game's tables; also a reason when they cannot be read.
auto WhyNotRaisable(void* game, const persist::Kept& kept) noexcept -> const char*;

}  // namespace pd2rx::revive
