// A running player keeps their defense, as in PD2 (#2074).
//
// 1.13c's melee roll D2Game +0xde5a0 sets the hit flag without a to-hit roll when the defender is a player in mode 3
// (run) (+0xde5ea: `cmp [esi+0x10],3` / `mov ebx,1`, then `test bl,1` skips the roll +0xdde90). PD2's roll 0x103048b0
// (installed ProjectDiablo.dll, sha256 e7eec256...; 31 of the 34 call sites) drops that check and always calls its
// to-hit roll 0x10305140, which reads defense with no mode check. The 3 sites PD2 leaves (+0x4f872 in srvst 16, which
// no PD2 skill uses; +0x77788 and +0xa1185, whose functions nothing in D2Game calls or points to) never run. 1.13c has
// the rule nowhere else: the missile roll (+0x5ef71), D2Common's defense (#10672) and PD2's client to-hit display
// 0x10305340 have no run check.
// D2R 93847: MeleeRoll 0x44b720 keeps it at 0x44b7d7 (defender type 0, UnitMode 0x34ab60 == 3 -> ebx = 1, which skips
// the to-hit roll 0x44ba60). Its missile roll and defense 0x347b10 have none. D2R's client character sheet 0x14e5f34
// blanks Defense while the player runs (UnitMode == 3 writes CharacterSheetBlankValue, else 0x347b10); 1.13c's D2Client
// sheet reads #10672 with no mode check, so PD2 always shows it. D2RCore and Cartographer carry neither copy.
// Out of scope: the running block-chance rule (0x44b930, UnitMode `cmp eax,2`).
// D2RLoader 1.4.2 replaced MeleeRoll's test with a call to its own (BRODIABLO/Diablo#1435): with running_defense_percent 0,
// its default, a runner is still always hit; 100 is PD2's rule. A plugin cannot set that rule, and a player who edited
// d2rloader.toml never receives a setting pd2rX adds (#1470), so a site hook steps over the mode test instead. The sheet
// branch is unchanged there: `jne` -> `jmp`.
#include "common.h"

#include "log.h"
#include "sig.h"
#include "site_hook.h"

#include <cstdio>
#include <cstring>
#include <iterator>

namespace {

// 0x44b7d7, a player defender only: mov rcx,rdi / call UnitMode (the site) / call the loader's test, which sets ebx, the
// hit flag / nop / nop / mov rcx,rsi / call. ebx is 0 at the site.
constexpr const char* RunCheck = "48 8b cf e8 ?? ?? ?? ?? ff 15 ?? ?? ?? ?? 90 90 48 8b ce e8";
constexpr int AfterRunCheck = 0x10;  // mov rcx,rsi, where a monster defender goes on

void __cdecl StepOverRunCheck(D2RL::Mutations::SiteContext* site, void*) noexcept {
	site->resumeRva = site->rva + AfterRunCheck;
}

constexpr sitehook::Site RunSites[] = {{"melee run check", RunCheck, 0, 8, StepOverRunCheck}};

// character sheet: mov rcx,rsi / call UnitMode / cmp eax,3 / jne (to the defense read) / lea rax,[CharacterSheetBlankValue]
constexpr const char* SheetCheck = "48 8b ce e8 ?? ?? ?? ?? 83 f8 03 75 78 48 8d 05";
constexpr int SheetJumpAt = 11;

auto Patch(const D2RL::PluginContext* context, const char* pattern, int at, uint8_t jump) noexcept -> bool {
	uint64_t rva = 0;
	const uint8_t stock[] = {0x75, jump};  // jne: a running player shows no Defense
	const uint8_t pd2[] = {0xeb, jump};    // jmp: as for any other mode
	return sigscan::ScanUnique(context->exeBase, pattern, at, &rva) == 1 &&
	       context->PatchBytes(rva, stock, sizeof(stock), pd2, sizeof(pd2));
}

}  // namespace

auto InstallRunningDefense(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	char why[96] = "";
	const bool roll = sitehook::Install(context, RunSites, std::size(RunSites), why, sizeof(why));
	if (!roll) {
		plog::Error("running-defense: FAILED (%s): melee attacks always hit a running player", why);
	}
	const bool sheet = Patch(context, SheetCheck, SheetJumpAt, 0x78);
	const char* r = roll ? "on" : "FAILED";
	const char* c = sheet ? "on" : "FAILED";
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used,
		              "; running-defense: to-hit roll on runners %s, sheet defense while running %s", r, c);
	}
	return roll && sheet;
}

#include "registry.h"
PD2R_RULE(InstallRunningDefense, 200)
