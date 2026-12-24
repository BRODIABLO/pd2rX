// Prevent Merc Death in Town (BRODIABLO/Diablo#854, decided in #834): poison and other lingering damage keep ticking on a
// hireling that walked into town, and could take its last life with no monster near. The loader's life tick event
// (CombatService, BRODIABLO/Diablo#1418) names the life that D2R's regeneration is about to remove; for a hireling in a
// town room the amount is lowered so that one life point stays. Every other tick, anywhere else, is D2R's.
// BRODIABLO/Diablo#745: only the amount changes, the tick is never skipped. An earlier version that skipped D2R's
// regeneration routine made the next act change send the client an SCMD_WARP_XY move to a tile with no room.
#include "common.h"
#include "registry.h"

#include "part_registry.h"

#include "log.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/units.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace {

constexpr int32_t OneLife = 256;  // life is stored in 256ths of a life point
constexpr uint32_t MaxTickLogs = 16;

// monstats ids of the hirelings (hireling.txt Class): Rogue, Desert Mercenary, Eastern Sorceror, the two Barbarians, and
// the Ascendant rows Tyrael hires (the Light Ascendant is the second).
constexpr bool IsHirelingClass(uint32_t classId) noexcept {
	return classId == 271 || classId == 338 || classId == 359 || classId == 560 || classId == 561 || classId == 1073 || classId == 1322;
}

// The most a tick may remove and still leave one life point; a life already below one point keeps what it has.
constexpr int32_t TownAmount(int32_t life, int32_t amount) noexcept {
	return std::min(amount, std::max(life - OneLife, 0));
}
static_assert(TownAmount(1000, 410) == 410 && TownAmount(666, 410) == 410 && TownAmount(665, 410) == 409);
static_assert(TownAmount(OneLife, 410) == 0 && TownAmount(10, 410) == 0 && TownAmount(1000, INT32_MAX) == 744);

const D2RL::UnitService* g_units = nullptr;
std::atomic<uint32_t> g_townClamped {0};
std::atomic<uint32_t> g_lethalOutside {0};

void LifeTick(const D2RL::PluginContext* context, D2RL::Combat::LifeTickEvent* event, void*) noexcept {
	if (event == nullptr || event->life <= 0 || event->amount <= 0) {
		return;
	}
	const int32_t amount = event->amount;
	const int32_t allowed = TownAmount(event->life, amount);
	if (allowed == amount) {
		return;
	}
	D2RL::Units::UnitInfo info {.structSize = D2RL::Units::UnitInfoSize};
	if (g_units->getUnitInfo(context, event->unit, &info) != D2RL::Units::Result::Success ||
	    info.identity.type != D2RL::Lifecycle::UnitType::Monster || !IsHirelingClass(info.identity.classId)) {
		return;
	}
	if ((info.flags & D2RL::Units::UnitInTown) == 0) {
		if (amount >= event->life && ++g_lethalOutside <= MaxTickLogs) {
			plog::Info("merc town: lethal tick outside town left alone classId=%u level=%u hp=%d amount=%d state=%u", info.identity.classId,
			           info.levelId, event->life, amount, event->stateId);
		}
		return;
	}
	event->amount = allowed;
	const uint32_t total = ++g_townClamped;
	if (total <= MaxTickLogs) {
		plog::Info("merc town: town tick lowered classId=%u level=%u hp=%d amount=%d allowed=%d state=%u total=%u", info.identity.classId,
		           info.levelId, event->life, amount, allowed, event->stateId, total);
	}
}

// Null when the listener is in, else why not
auto Listen(const D2RL::PluginContext* context) noexcept -> const char* {
	namespace combat = D2RL::Combat;
	if (context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceGetUnitInfoFieldEnd)) {
		return "no unit service";
	}
	const D2RL::CombatService* service = nullptr;
	if (context->QueryService(&service) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasCombatServiceField(service, D2RL::CombatServiceRegisterLifeTickListenerFieldEnd)) {
		return "no life tick service";
	}
	// Last in the chain: it limits the amount that the other listeners leave
	const combat::LifeTickListener listener {.structSize = combat::LifeTickListenerSize, .priority = INT32_MIN, .callback = LifeTick};
	combat::ListenerHandle handle = combat::InvalidHandle;
	return service->registerLifeTickListener(context, &listener, &handle) == combat::Result::Success ? nullptr : "life tick listener refused";
}

void MercTownCounters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "merc town ticks lowered %u, lethal ticks outside town %u", g_townClamped.load(), g_lethalOutside.load());
}

parts::CountersReg g_counters(150, MercTownCounters);

}  // namespace

auto InstallMercTown(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const char* why = Listen(context);
	const bool on = why == nullptr;
	plog::Info("merc town: protection %s%s%s", on ? "on (life tick listener)" : "FAILED (", on ? "" : why, on ? "" : ")");
	std::snprintf(report, reportSize, "merc town protection%s%s%s", on ? "" : " FAILED (", on ? "" : why, on ? "" : ")");
	return on;
}

PD2R_RULE(InstallMercTown, 10010)
