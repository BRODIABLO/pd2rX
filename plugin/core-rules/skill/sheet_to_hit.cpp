// The character sheet's chance to hit is PD2's (#2048), the same Pd2Chance the server roll uses (to_hit.cpp, #2010).
//
// PD2's client 0x10305340 (installed ProjectDiablo.dll, sha256 e7eec256...; PD2.gpr 0x10305330) takes the AR its sheet
// shows, the monster's monstats defense (x10/12 outside Normal, as 1.13c) and level, runs 0x10304f40 (its only caller,
// 0x10305429) on them with the player's stats, and returns PD2's chance 0x10304e70 unclamped; its sheet printer
// 0x102ab290 clamps it to 5-100. 0x10304f40 (PD2's copy of the target rules D2R's server applies in 0x4503c0):
// item_ignoretargetac (115) zeroes defense, item_fractionaltargetac (116) takes min(v, 100)% off it (v halved against a
// monstats boss), item_demon_tohit (123) and item_undead_tohit (124) add AR against monstats demons / undead. Two
// globals (0x105b1c6c / 0x105b1c48, set by PD2's monster hover 0x102f3c2a from MonsterData type flags 0x02 superunique
// / 0x08 unique of the last hovered monster) also block 115 and halve 116 (superunique) for those monsters.
// D2R 93847: the sheet's formatter 0x14e7fe0 (called from 0x14e83fa, 0x14e8476, 0x14e85d1, 0x14e866b) calls the
// chance 0x1514700 (its only caller, 0x14e8011). 0x1514700 adds charstats +0x38 (ToHitFactor, which the shown AR already
// holds) to AR, which PD2's 0x10305340 does not, reads neither target stat, and works out D2R's chance. D2RLoader 1.4.2
// put its own limits (hit_chance_min_percent, hit_chance_max_percent) over both functions' 5-95 clamps, where PD2R's byte
// patches were (BRODIABLO/Diablo#1435). Two site hooks take their place: one in 0x1514700, before the ToHitFactor add,
// where AR, defense, levels and the monster's row are all at hand, works out PD2's chance; one in the formatter, after
// the clamps, shows it. The game's own result only decides whether there is a chance to show, as before.
// Approximated: D2R's sheet keeps a monster class, not a unit, so the superunique / unique gates are never set (the
// chance is the one against a plain monster of that class).
// Multiplayer: the sheet is client-side; a joined client runs the same patch on its own unit, and Pd2Chance is the
// server roll's function, so a host and a joined client show the same chance for the same AR, defense and levels.
#include "common.h"

#include "log.h"
#include "site_hook.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace {

// PD2 0x10304f40's monstats flags (1.13c MonStatsTxt +0x0c; D2R's row holds the same dword at +0x3c, as its own tests
// 0x3aeff0 / 0x3af190 / 0x3af2c0 read it)
constexpr uint32_t FlagBoss = 0x40, FlagDemon = 0x2000, FlagUndead = 0x1800;
constexpr int RowFlags = 0x3c;

// 0x10304f40 on defense: 115 zeroes it (not a boss), else 116 takes min(v, 100)% off (v / 2 against a boss)
constexpr auto TargetDefense(int32_t def, int32_t ignore, int32_t fraction, uint32_t flags) noexcept -> int32_t {
	if (ignore != 0 && (flags & FlagBoss) == 0) {
		def = 0;
	}
	if (fraction > 0) {
		int32_t v = (flags & FlagBoss) != 0 ? fraction / 2 : fraction;
		v = v < 1 ? 0 : (v > 99 ? 100 : v);
		def -= static_cast<int32_t>(int64_t {def} * v / 100);
	}
	return def;
}

// 0x10304f40 on AR: 123 against a demon, 124 against an undead
constexpr auto TargetAr(int32_t ar, int32_t demon, int32_t undead, uint32_t flags) noexcept -> int32_t {
	if (demon != 0 && (flags & FlagDemon) != 0) {
		ar += demon;
	}
	if (undead != 0 && (flags & FlagUndead) != 0) {
		ar += undead;
	}
	return ar;
}

// Pinned values (tools/tests/test_sheet_to_hit.py mirrors these)
static_assert(TargetDefense(1000, 1, 0, 0) == 0);
static_assert(TargetDefense(1000, 1, 0, FlagBoss) == 1000);
static_assert(TargetDefense(1000, 0, 30, 0) == 700);
static_assert(TargetDefense(1000, 0, 30, FlagBoss) == 850);
static_assert(TargetDefense(1000, 0, 150, 0) == 0);
static_assert(TargetDefense(1000, 0, 1, FlagBoss) == 1000);
static_assert(TargetDefense(999, 0, 33, 0) == 670);
static_assert(TargetAr(500, 100, 0, FlagDemon) == 600);
static_assert(TargetAr(500, 100, 50, 0x0800) == 550);
static_assert(TargetAr(500, 100, 50, 0x1000) == 550);
static_assert(TargetAr(500, 100, 50, FlagBoss) == 500);

// 0x151489a: mov rcx,r12 / call the unit type test (the site) / test eax,eax / jne past the ToHitFactor add / mov r8d,0xa1.
// r14d AR as passed in, ebx the monster's defense (x10/12 outside Normal), edi its level, rsi its monstats row, r12 the
// player.
constexpr const char* InputsPattern = "49 8b cc e8 ?? ?? ?? ?? 85 c0 0f 85 94 00 00 00 41 b8 a1 00 00 00";
constexpr int LocClass = -0x31;  // 0x1514700's monster class, from rbp
// 0x14e80ba: xor edx,edx / lea rcx,[rsp+0x40] / mov r8d,0x100 (the site, 11 bytes) / call memset ... mov r9d,esi (the
// chance to print)
constexpr const char* ShownPattern =
    "33 d2 48 8d 4c 24 40 41 b8 00 01 00 00 e8 ?? ?? ?? ?? 0f b7 4b 36 e8 ?? ?? ?? ?? 48 8b c8 e8 ?? ?? ?? ?? 48 8b d8 "
    "48 c7 44 24 30 0c 00 00 00 48 8d 05 ?? ?? ?? ?? 48 8d 4c 24 28 48 89 44 24 28 e8 ?? ?? ?? ?? 44 8b ce";
constexpr int ShownAt = 2;

constexpr int32_t StatLevel = 12, StatIgnoreAc = 115, StatFractionalAc = 116, StatDemonHit = 123, StatUndeadHit = 124;

// What the last line's chance was made of, so the trace logs a line only when it changes
struct Shown {
	int32_t monster, def, ar, dlvl, alvl, chance;
	auto operator==(const Shown&) const noexcept -> bool = default;
};
thread_local Shown t_line {};
thread_local Shown t_traced {};

void __cdecl WorkOutChance(D2RL::Mutations::SiteContext* site, void*) noexcept {
	auto* player = reinterpret_cast<d2r::Unit*>(site->r12);
	const auto* row = reinterpret_cast<const uint8_t*>(site->rsi);
	const uint32_t flags = row != nullptr ? d2r::At<uint32_t>(row, RowFlags) : 0;
	const auto stat = [player](int32_t id) { return player != nullptr ? d2r::api.unitStat(player, id, 0) : 0; };
	Shown line {.monster = d2r::At<int32_t>(reinterpret_cast<const void*>(site->rbp), LocClass)};
	line.def = TargetDefense(static_cast<int32_t>(site->rbx), stat(StatIgnoreAc), stat(StatFractionalAc), flags);
	line.ar = TargetAr(static_cast<int32_t>(site->r14), stat(StatDemonHit), stat(StatUndeadHit), flags);
	line.dlvl = static_cast<int32_t>(site->rdi);
	line.alvl = stat(StatLevel);
	line.chance = Pd2Chance(line.def, line.ar, line.dlvl, line.alvl);
	t_line = line;
}

void __cdecl ShowChance(D2RL::Mutations::SiteContext* site, void*) noexcept {
	if (t_line.chance == 0) {
		return;  // the chance was not worked out for this line
	}
	const auto loader = static_cast<int32_t>(site->rsi);
	site->rsi = static_cast<uint32_t>(t_line.chance);
	if (g_toHitTrace.load(std::memory_order_relaxed) && t_line != t_traced) {
		t_traced = t_line;
		plog::Info("to-hit trace: sheet, on monster class %d: AR %d, defense %d, levels %d on %d: pd2 %d, loader %d, shows %d",
		           t_line.monster, t_line.ar, t_line.def, t_line.alvl, t_line.dlvl, t_line.chance, loader,
		           static_cast<int32_t>(site->rsi));
	}
	t_line.chance = 0;
}

constexpr sitehook::Site SheetSites[] = {
	{"sheet chance", InputsPattern, 0, 8, WorkOutChance},
	{"sheet text", ShownPattern, ShownAt, 11, ShowChance},
};

}  // namespace

auto InstallSheetToHit(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	char why[96] = "no unit stat function";
	const bool on = d2r::api.unitStat != nullptr && sitehook::Install(context, SheetSites, std::size(SheetSites), why, sizeof(why));
	if (!on) {
		plog::Error("sheet-to-hit: pd2 chance FAILED (%s): the character sheet shows D2R's chance to hit", why);
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; sheet-to-hit: pd2 chance %s", on ? "on" : "FAILED");
	}
	return on;
}

#include "registry.h"
PD2R_RULE(InstallSheetToHit, 280)
