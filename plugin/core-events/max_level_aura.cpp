// PD2's max-level aura (#1838): a level 99 player wears state `maxlevelset` (overlay maxlevel_aura). PD2 sets it in the
// level-up function (ProjectDiablo.dll 0x1036f8c0) and re-applies it through the marker function 0x10380a10, which also runs on
// load. Here the state is derived from the level, with no save field: it is put back on the events that can lose it.
//
// Gameplay events describe the local player only (#2137). Follow the authoritative roster on each game update,
// including while the host stands still. ThreadService discards queued game work on session change and returns
// Unavailable on guests. No SDK service sets a bare state, so use SetStateBit then SetStateGfxFlag.
#include "max_level_aura.h"

#include "cosmetic_aura.h"
#include "host_game.h"

#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/threads.h>

#include <atomic>
#include <cstdio>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

const D2RL::ThreadService* g_threads = nullptr;
std::atomic<uintptr_t> g_ticket {0};

void Apply(Game* game) noexcept {
	using namespace d2r::rva;
	if (game == nullptr) {
		return;
	}
	for (auto* client = At<uint8_t*>(game, GameClients); client != nullptr; client = At<uint8_t*>(client, ClientNext)) {
		Unit* player = At<int32_t>(client, ClientState) == ClientInGame
			? d2r::Engine<Unit* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit)(client, 0) : nullptr;
		// Dead players wait for respawn. Choice -1 keeps a boss marker that character_time set from the character's own selection.
		if (player != nullptr && d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitDead)(player) == 0) {
			pd2::aura::Apply(game, player);
		}
	}
}

void Queue(const D2RL::PluginContext* context, void* ticket) noexcept;

void Update(const D2RL::PluginContext* context, void* ticket) noexcept {
	if (reinterpret_cast<uintptr_t>(ticket) != g_ticket.load()) return;
	Apply(d2r::FindHostGame().game);
	Queue(context, ticket);
}

void Queue(const D2RL::PluginContext* context, void* ticket) noexcept {
	if (reinterpret_cast<uintptr_t>(ticket) != g_ticket.load()) return;
	if (g_threads->runOnGameThread(context, Update, ticket) == D2RL::Threads::Result::Busy) {
		// A full game queue should not stop guest checks for the rest of the session.
		g_threads->runOnUiThread(context, Queue, ticket);
	}
}

// Replace any pending chain (including a UI retry) so repeated ready events cannot multiply the work.
void OnEvent(const D2RL::PluginContext* context, const D2RL::Lifecycle::GameplayEvent* event, void*) noexcept {
	const auto ticket = ++g_ticket;
	if (event->kind != D2RL::Lifecycle::GameplayEventKind::GameLeft) {
		Queue(context, reinterpret_cast<void*>(ticket));
	}
}

}  // namespace

auto InstallMaxLevelAura(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize) ||
	    context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRequiredSize) ||
	    !g_threads->runOnGameThread || !g_threads->runOnUiThread) {
		g_threads = nullptr;
		std::snprintf(report, reportSize, "off: no lifecycle or thread service");
		return 0;
	}
	using Kind = D2RL::Lifecycle::GameplayEventKind;
	int listening = 0;
	for (const Kind kind : {Kind::LocalPlayerReady, Kind::GameLeft, Kind::PlayerLevelChanged, Kind::PlayerResurrected,
	                        Kind::ActChanged, Kind::LevelChanged}) {
		const D2RL::Lifecycle::GameplayEventListener listener {
			.structSize = D2RL::Lifecycle::GameplayEventListenerSize, .kind = kind, .callback = OnEvent};
		D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
		listening += lifecycle->registerGameplayEventListener(context, &listener, &handle) == D2RL::Lifecycle::Result::Success ? 1 : 0;
	}
	std::snprintf(report, reportSize, "%d/6 listeners: state %d on a level %d player", listening, pd2::aura::MaxLevelState, 99);
	return listening > 0 ? 1 : 0;
}
