// core-rules: Corpsefire's death unlocks splash tier 1 (BRODIABLO/Diablo#1359): every player in the Den of Evil at T0
// goes to T1, whoever the killer was. A monster-death listener (SDK Lifecycle, server thread) reads the dead monster's
// superunique row; when it is Corpsefire, a ThreadService game-thread job writes each player's saved `splash_tier`
// through the SDK's StatService, which sends it to the client and saves it with the character. The write cannot run in
// the listener itself: the SDK keeps monster-death listeners observation-only, and setUnitStat answered Unavailable (3)
// there (run 20261222-1359-corpsefire-splash-t1-r2). plugin.cpp includes this once and registers the part.
#pragma once

#include "unlock_rule.h"

#include "host_game.h"
#include "log.h"
#include "parts.h"
#include "pd2_engine.h"
#include "sig.h"

#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/threads.h>

#include <atomic>
#include <cstdio>

namespace pd2rx::splash {

inline const D2RL::StatService* g_unlockStats = nullptr;
inline const D2RL::ThreadService* g_unlockThreads = nullptr;
inline std::atomic<uint32_t> g_corpsefireDeaths {0}, g_unlocks {0};

inline sigscan::Entry* const UnlockUses[] = {&d2r::sig::FindUnit, &d2r::sig::ClientUnit, &d2r::sig::UnitRoom,
                                             &d2r::sig::RoomLevelId, &d2r::sig::UnitStat,
                                             &d2r::sig::GameKey, &d2r::sig::GameById};  // the last two: FindHostGame

// The game-thread job: every player of the game Corpsefire died in, as it stands at this update.
inline void GrantCorpsefireTier(const D2RL::PluginContext* context, void* user) noexcept {
	using namespace d2r;
	const auto deathGame = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(user));
	const auto host = FindHostGame();
	if (!JobStillApplies(host.game != nullptr, host.id, deathGame)) {
		plog::Info("splash-unlock: game %u is gone before the tier job ran; no tier written", deathGame);
		return;
	}
	const auto stat = Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(sig::UnitStat);
	auto* client = At<void*>(host.game, rva::GameClients);
	for (unsigned i = 0; client != nullptr && i < 16; ++i, client = At<void*>(client, rva::ClientNext)) {
		auto* player = Engine<Unit* (*)(void*, int32_t) noexcept>(sig::ClientUnit)(client, 0);
		if (player == nullptr || At<int32_t>(player, rva::UnitType) != 0) {
			continue;
		}
		const auto unitId = At<uint32_t>(player, rva::UnitIdField);
		void* room = Engine<void* (*)(Unit*) noexcept>(sig::UnitRoom)(player);
		const int32_t levelId = room != nullptr ? Engine<int32_t (*)(void*) noexcept>(sig::RoomLevelId)(room) : -1;
		const int32_t tier = stat(player, TierStat, 0);
		const auto verdict = CorpsefireUnlock(levelId, tier, stat(player, 12, 0));  // 12: level
		if (verdict != Unlock::Grant) {
			plog::Info("splash-unlock: player %u in level %d keeps tier %d (%s)", unitId, levelId, tier,
			           verdict == Unlock::Outside ? "outside the Den of Evil" : "already unlocked");
			continue;
		}
		const auto result = g_unlockStats->setUnitStat(context, reinterpret_cast<D2RL::Native::Unit*>(player), TierStat, 0, 1);
		if (result != D2RL::Stats::Result::Success) {
			plog::Warn("splash-unlock: player %u: tier write refused (%d)", unitId, static_cast<int>(result));
			continue;
		}
		++g_unlocks;
		plog::Info("splash-unlock: player %u in level %d tier %d -> %d", unitId, levelId, tier, stat(player, TierStat, 0));
	}
}

inline void OnCorpsefireDeath(const D2RL::PluginContext* context, const D2RL::Lifecycle::MonsterDeathEvent* event,
                              void*) noexcept {
	using namespace d2r;
	if (event == nullptr || event->structSize < sizeof(*event) || event->gameId > 0xffff ||
	    event->monster.type != D2RL::Lifecycle::UnitType::Monster) {
		return;
	}
	const auto host = FindHostGame();
	if (host.game == nullptr || host.id != event->gameId) {
		return;
	}
	const auto* monster = Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(sig::FindUnit)(host.game, 1, event->monster.id);
	const auto* data = monster != nullptr ? At<const uint8_t*>(monster, rva::UnitData) : nullptr;
	constexpr int MonDataSuperUnique = 0x2a;  // u16 superunique row (boss_aura.cpp, revive_overhaul.cpp)
	if (data == nullptr || !IsCorpsefire(At<uint8_t>(data, rva::MonDataTypeFlags), At<uint16_t>(data, MonDataSuperUnique))) {
		return;
	}
	++g_corpsefireDeaths;
	plog::Info("splash-unlock: Corpsefire died in level %d, killer type %d class %u id %u", event->levelId,
	           static_cast<int>(event->killer.type), event->killer.classId, event->killer.id);
	const auto queued = g_unlockThreads->runOnGameThread(context, GrantCorpsefireTier,
	                                                     reinterpret_cast<void*>(static_cast<uintptr_t>(event->gameId)));
	if (queued != D2RL::Threads::Result::Success) {
		plog::Warn("splash-unlock: tier job refused (%d); no tier written", static_cast<int>(queued));
	}
}

inline void InstallCorpsefireUnlock(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (context->QueryService(&g_unlockStats) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasStatServiceField(g_unlockStats, D2RL::StatServiceRequiredSize) || g_unlockStats->setUnitStat == nullptr ||
	    context->QueryService(&g_unlockThreads) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(g_unlockThreads, D2RL::ThreadServiceRequiredSize) ||
	    g_unlockThreads->runOnGameThread == nullptr ||
	    context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize)) {
		std::snprintf(report, size, "off: no stat, thread or lifecycle service");
		return;
	}
	const D2RL::Lifecycle::MonsterDeathListener listener {
		.structSize = D2RL::Lifecycle::MonsterDeathListenerSize, .flags = 0, .callback = OnCorpsefireDeath, .userData = nullptr};
	D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
	if (lifecycle->registerMonsterDeathListener(context, &listener, &handle) != D2RL::Lifecycle::Result::Success) {
		std::snprintf(report, size, "off: monster-death listener refused");
		return;
	}
	std::snprintf(report, size, "Corpsefire's death unlocks splash tier 1 in the Den of Evil");
}

inline void CorpsefireUnlockState(const parts::Part&, char* out, size_t size) noexcept {
	std::snprintf(out, size, "Corpsefire deaths %u, tier 1 unlocks %u", g_corpsefireDeaths.load(), g_unlocks.load());
}

}  // namespace pd2rx::splash
