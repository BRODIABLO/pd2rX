// A D2R rule that knows only D2R's own skill ids stops the game on the mod's auras (BRODIABLO/Diablo#970). The end overlay of
// a monster Hydra, the other half of that ticket, is PD2R's hydra_end.cpp (#3702).
//
// SkilPal.cpp:675, `nParamIndex >= 0 && nParamIndex < 8` (server). 0x560f60 scales an area aura's damage by the
// distance to its target. It picks the Param column with the percentage from the skill id: 102, 114, 118, 365, 368
// and 369 use Param6, 119 uses Param7. Every other id asserts. The mod's damaging auras are other ids: Mon Holy Shock
// 543 and Mon Holy Fire 545, which boss_aura.cpp gives to Aura Enchanted bosses, and Mon Holy Freeze 544, Mon Holy
// Freeze Wide 570, Holy Fire Fire Golem 600, Holy Freeze Korlic 601 and Holy Fire Sanctuaryboss 603. Its only two
// calls (0x56139e fire, lightning and magic, 0x5615f4 cold) now come here, and such an aura keeps its damage as it is.
// That is PD2's damage (1.13c has no range scaling), and what the rows ask for: their Param6 is 0 or empty.
//
// Why call sites and not an SDK service (PluginSDK 0.6.0, D2RLoader 1.4.2):
// CombatService's aura tick listener comes before the pulse and can only skip the whole pulse, and startAura runs the
// same code. The damage build, hit and mitigation listeners come after 0x560f60 has asserted. No event covers the
// scaling, and the SDK's function report names no alternative for its callers 0x561280 and 0x561480. The redirects go through
// MutationService.
#include "monster_aura.h"

#include "common.h"
#include "registry.h"

#include "../item_rules.h"

#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>

namespace {

using d2r::Unit;

// mov r9d,[rbx+4] / lea rax,[rsp+50 or 60] / mov [rsp+28],rax / mov r8,rdi / mov eax,[rbx+8] / mov rdx,r14 / mov rcx,rsi /
// mov [rsp+20],eax / call 0x560f60
constexpr const char* AreaRangePattern =
    "44 8b 4b 04 48 8d 44 24 50 48 89 44 24 28 4c 8b c7 8b 43 08 49 8b d6 48 8b ce 89 44 24 20 e8";
constexpr const char* ColdRangePattern =
    "44 8b 4b 04 48 8d 44 24 60 48 89 44 24 28 4c 8b c7 8b 43 08 49 8b d6 48 8b ce 89 44 24 20 e8";
constexpr uint32_t RangeCallAt = 30;

using RangeFn = void (*)(void*, const Unit*, const Unit*, int32_t, int32_t, void*) noexcept;
RangeFn g_areaRange = nullptr, g_coldRange = nullptr;
std::array<std::atomic<int32_t>, 16> g_seen {};  // the skills logged this session

// One line a session for each aura that D2R would have stopped on
void LogOnce(const Unit* caster, int32_t skillId, int32_t level) noexcept {
	for (auto& seen : g_seen) {
		int32_t free = 0;
		if (seen.compare_exchange_strong(free, skillId)) {
			plog::Info("monster-aura: first hit of aura skill %d level %d by unit type %d class %d, damage not scaled by range",
			           skillId, level, d2r::At<int32_t>(caster, 0), d2r::At<int32_t>(caster, 4));
			return;
		}
		if (free == skillId) {
			return;
		}
	}
}

void Range(RangeFn stock, void* game, const Unit* caster, const Unit* target, int32_t skillId, int32_t level,
           void* damage) noexcept {
	if (caster == nullptr || pd2r::monster_aura::ScalesByRange(skillId)) {
		stock(game, caster, target, skillId, level, damage);
		return;
	}
	LogOnce(caster, skillId, level);
}

void AreaRange(void* game, const Unit* caster, const Unit* target, int32_t skillId, int32_t level, void* damage) noexcept {
	Range(g_areaRange, game, caster, target, skillId, level, damage);
}

void ColdRange(void* game, const Unit* caster, const Unit* target, int32_t skillId, int32_t level, void* damage) noexcept {
	Range(g_coldRange, game, caster, target, skillId, level, damage);
}

}  // namespace

// The two parts are independent: one that cannot install leaves the others on.
auto InstallMonsterAura(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	const bool area = RedirectCall(context, AreaRangePattern, RangeCallAt, reinterpret_cast<uint64_t>(&AreaRange),
	                               reinterpret_cast<uint64_t*>(&g_areaRange));
	const bool cold = RedirectCall(context, ColdRangePattern, RangeCallAt, reinterpret_cast<uint64_t>(&ColdRange),
	                               reinterpret_cast<uint64_t*>(&g_coldRange));
	constexpr const char* Failed = "FAILED (call site not found or not writable)";
	char line[256];
	std::snprintf(line, sizeof(line), "monster-aura: fire and lightning auras %s, cold auras %s",
	              area ? "on" : Failed, cold ? "on" : Failed);
	plog::Info("%s", line);
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; %s", line);
	}
	return static_cast<int>(area) + static_cast<int>(cold);
}

PD2R_RULE_N(InstallMonsterAura, 10140, 2)
