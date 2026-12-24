#include "../item_rules.h"
#include "../lan_progress.h"
#include "registry.h"

#include "log.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>

namespace {
bool g_monsters = false;
bool g_deaths = false;
const D2RL::UnitService* g_units = nullptr;

// PlrMode.txt rows.
constexpr uint32_t ModeDeath = 0;
constexpr uint32_t ModeDead = 17;

using Dead = std::array<D2RL::UnitHandle, 16>;
Dead g_dead {};  // the players that were dead in the last frame (game thread only)

struct Scan {
	Dead now {};
	size_t count = 0;
};

void __cdecl Record(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* unit, void*) noexcept {
	pd2::lan::RecordPlayerDeath(reinterpret_cast<d2r::Game*>(game), reinterpret_cast<d2r::Unit*>(unit));
}

auto __cdecl OnPlayer(const D2RL::PluginContext* context, const D2RL::Units::PlayerInfo* player, void* data) noexcept
    -> D2RL::Units::Visit {
	auto& scan = *static_cast<Scan*>(data);
	D2RL::Units::UnitInfo unit {.structSize = D2RL::Units::UnitInfoSize};
	if ((player->flags & D2RL::Units::PlayerHasUnit) == 0 || scan.count == scan.now.size() ||
	    g_units->getUnitInfo(context, player->unit, &unit) != D2RL::Units::Result::Success ||
	    (unit.mode != ModeDeath && unit.mode != ModeDead)) {
		return D2RL::Units::Visit::Continue;
	}
	if (std::find(g_dead.begin(), g_dead.end(), player->unit) == g_dead.end()) {
		// A failed call leaves the player out of the list, so the next frame tries again.
		if (g_units->withNativeUnit(context, player->unit, Record, nullptr) != D2RL::Units::Result::Success) {
			return D2RL::Units::Visit::Continue;
		}
		static int logged = 0;
		if (logged < 8) {
			++logged;
			plog::Info("combat statistics: death of player %u counted%s", unit.identity.id,
			           (player->flags & D2RL::Units::PlayerHardcore) != 0 ? " (hardcore)" : "");
		}
	}
	scan.now[scan.count++] = player->unit;
	return D2RL::Units::Visit::Continue;
}

// Host, game thread, once per frame: counts each player that enters the death mode. The SDK's death events do not fit:
// a shape-shifted player raises one for the hit that ends the shape and one for the real death, and a death by a
// direct call of the game's kill function raises none (BRODIABLO/Diablo#1573).
void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Threads::HostFrameEvent*, void*) noexcept {
	Scan scan;
	if (g_units->forEachPlayer(context, OnPlayer, &scan, nullptr) == D2RL::Units::Result::Success) {
		g_dead = scan.now;
	}
}

auto RegisterPlayerDeaths(const D2RL::PluginContext* context) noexcept -> bool {
	const D2RL::ThreadService* threads = nullptr;
	if (context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativeUnitFieldEnd) ||
	    context->QueryService(&threads) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(threads, D2RL::ThreadServiceRegisterHostFrameCallbackFieldEnd)) {
		return false;
	}
	const D2RL::Threads::HostFrameCallbackRegistration frame {
	    .structSize = D2RL::Threads::HostFrameCallbackRegistrationSize, .everyFrames = 1, .callback = OnFrame};
	D2RL::Threads::CallbackHandle handle = D2RL::Threads::InvalidCallbackHandle;
	return threads->registerHostFrameCallback(context, &frame, &handle) == D2RL::Threads::Result::Success;
}

auto InstallCombatStatistics(const D2RL::PluginContext* context, char* report, size_t size) noexcept -> bool {
	using namespace d2r::sig;
	const auto ok = sigscan::State::Ok;
	if (FindUnit.state == ok && GameKey.state == ok && GameById.state == ok) {
		if (MissileOwner.state == ok && GameCounter.state == ok && UnitStat.state == ok)
			g_monsters = pd2::lan::RegisterMonsterKills(context);
		g_deaths = RegisterPlayerDeaths(context);
	}
	plog::Info("combat statistics: monster kills %s, player deaths %s", g_monsters ? "on" : "off", g_deaths ? "on" : "off");
	std::snprintf(report, size, "monster kills %s, player deaths %s", g_monsters ? "on" : "off", g_deaths ? "on" : "off");
	return g_monsters && g_deaths;
}
}  // namespace

namespace pd2::lan {
auto MonsterKillsAvailable() noexcept -> bool { return g_monsters; }
auto PlayerDeathsAvailable() noexcept -> bool { return g_deaths; }
}

PD2R_RULE(InstallCombatStatistics, 500)
