#include "shard_channel.h"

#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/network.h>

#include <windows.h>

#include <array>
#include <atomic>
#include <cstring>
#include <mutex>

namespace hotkeys::shard {
namespace {

namespace net = D2RL::Network;
namespace life = D2RL::Lifecycle;
constexpr uint16_t Corrupt = 1, Ask = 2, Told = 3;  // Told: host -> guest
constexpr uint64_t Version = 0x5044325258534801ULL;
constexpr ULONGLONG RetryMs = 500, GiveUpMs = 60'000;

const D2RL::NetworkService* g_network = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
const D2RL::PluginContext* g_context = nullptr;
net::ChannelHandle g_channel {};
std::atomic<uintptr_t> g_session {0};
std::atomic<bool> g_inGame {false}, g_guest {false};
ULONGLONG g_since = 0, g_lastTry = 0;  // UI thread

// One waiting click and one waiting question per guest; a ticket no job owns runs nothing
struct Waiting {
	net::PeerHandle peer;
	uintptr_t ticket, session;
	Request request;
	bool asks;
	uint32_t serial;
};
std::array<Waiting, 16> g_waiting {};
std::mutex g_guard;
uintptr_t g_nextTicket = 0;

void Dispatch(const D2RL::PluginContext* context, void* token) noexcept {
	Waiting job {};
	{
		std::lock_guard lock(g_guard);
		for (auto& w : g_waiting) {
			if (w.ticket != 0 && w.ticket == reinterpret_cast<uintptr_t>(token)) {
				job = w;
				w = {};
				break;
			}
		}
	}
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (job.ticket != 0 && job.session == g_session && g_network->getPeerPlayer(context, g_channel, job.peer, &player) == net::Result::Success &&
	    player != D2RL::InvalidPlayerHandle) {
		if (!job.asks) {
			Execute(player, job.request, true);
		} else if (Reply reply {.serial = job.serial}; ReadFacts(player, job.request, &reply.facts)) {
			g_network->sendToClient(context, g_channel, job.peer, Told, &reply, sizeof(reply));  // a lost one is asked again
		}
	}
}

void Receive(const D2RL::PluginContext* context, net::ChannelHandle channel, net::PeerHandle peer, uint16_t id, const void* data,
             uint32_t size, void*) noexcept {
	if (!g_inGame || g_guest || channel != g_channel || peer == net::InvalidPeerHandle || data == nullptr) {
		return;
	}
	Question message {};
	const bool asks = id == Ask;
	if (asks && size == sizeof(Question)) {
		std::memcpy(&message, data, size);
	} else if (id == Corrupt && size == sizeof(Request)) {
		std::memcpy(&message.request, data, size);
	} else {
		return;
	}
	if (!Valid(message.request)) {
		return;
	}
	uintptr_t ticket = 0;
	{
		std::lock_guard lock(g_guard);
		Waiting* open = nullptr;
		for (auto& w : g_waiting) {
			if (w.ticket != 0 && w.peer == peer && w.asks == asks) {
				if (asks) {  // the mouse is on another item by now
					w.serial = message.serial;
					w.request = message.request;
				}
				return;  // its last click has not run yet
			}
			if (w.ticket == 0 && open == nullptr) {
				open = &w;
			}
		}
		if (open == nullptr) {
			return;
		}
		*open = {peer, ticket = ++g_nextTicket, g_session, message.request, asks, message.serial};
	}
	if (g_threads->runOnGameThread(context, Dispatch, reinterpret_cast<void*>(ticket)) != D2RL::Threads::Result::Success) {
		std::lock_guard lock(g_guard);
		for (auto& w : g_waiting) {
			if (w.ticket == ticket) {
				w = {};
			}
		}
	}
}

// The host's reply, on the guest
void Hear(const D2RL::PluginContext*, net::ChannelHandle channel, uint16_t id, const void* data, uint32_t size, void*) noexcept {
	if (!g_inGame || !g_guest || channel != g_channel || id != Told || data == nullptr || size != sizeof(Reply)) {
		return;
	}
	Reply reply;
	std::memcpy(&reply, data, size);
	Learn(reply);
}

auto State() noexcept -> net::ConnectionState {
	net::ChannelInfo info {.structSize = net::ChannelInfoSize};
	return g_network != nullptr && g_network->getChannelInfo(g_context, g_channel, &info) == net::Result::Success ? info.connectionState
	                                                                                                              : net::ConnectionState::Disconnected;
}

// UI thread: a guest asks the host for the channel until it answers. A host without the feature never does, and the
// right click then stays D2R's.
void Connect(const D2RL::PluginContext* context, void* token) noexcept {
	const ULONGLONG now = GetTickCount64();
	if (!g_guest || g_session != reinterpret_cast<uintptr_t>(token) || now - g_since > GiveUpMs || State() == net::ConnectionState::Connected) {
		return;
	}
	if (now - g_lastTry >= RetryMs) {
		g_lastTry = now;
		g_network->connectToHost(context, g_channel);
	}
	g_threads->runOnUiThread(context, Connect, token);
}

void OnGame(const D2RL::PluginContext* context, const life::GameplayEvent* event, void*) noexcept {
	g_inGame = false;
	g_guest = false;
	const uintptr_t session = ++g_session;
	{
		std::lock_guard lock(g_guard);
		g_waiting = {};
	}
	if (event->kind != life::GameplayEventKind::LocalPlayerReady) {
		return;
	}
	// Only Unavailable means a joined client (as binds/transfer.cpp)
	g_guest = g_threads->runOnGameThread(context, [](const D2RL::PluginContext*, void*) noexcept {}, nullptr) == D2RL::Threads::Result::Unavailable;
	g_inGame = true;
	if (g_guest) {
		g_since = GetTickCount64();
		g_lastTry = 0;
		g_threads->runOnUiThread(context, Connect, reinterpret_cast<void*>(session));
	}
}

}  // namespace

auto CurrentRole() noexcept -> Role {
	if (!g_inGame) {
		return Role::None;
	}
	return !g_guest ? Role::Host : State() == net::ConnectionState::Connected ? Role::Guest : Role::None;
}

auto Session() noexcept -> uintptr_t { return g_session; }

auto SendToHost(const Request& request) noexcept -> bool {
	return Valid(request) && CurrentRole() == Role::Guest &&
	       g_network->sendToHost(g_context, g_channel, Corrupt, &request, sizeof(request)) == net::Result::Success;
}

auto AskHost(const Question& question) noexcept -> bool {
	return Valid(question.request) && CurrentRole() == Role::Guest &&
	       g_network->sendToHost(g_context, g_channel, Ask, &question, sizeof(question)) == net::Result::Success;
}

auto InstallChannel(const D2RL::PluginContext* context, const D2RL::ThreadService* threads) noexcept -> bool {
	g_context = context;
	g_threads = threads;
	const D2RL::LifecycleService* lifecycle = nullptr;
	const net::ChannelRegistration registration {.structSize = net::ChannelRegistrationSize, .localChannelId = 5, .compatibilityToken = Version,
	                                             .hostMessage = Receive, .clientMessage = Hear};
	if (context->QueryService(&g_network) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasNetworkServiceField(g_network, D2RL::NetworkServiceRequiredSize) ||
	    context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize) ||
	    g_network->registerChannel(context, &registration, &g_channel) != net::Result::Success) {
		return false;
	}
	for (const auto kind : {life::GameplayEventKind::GameLeft, life::GameplayEventKind::LocalPlayerReady}) {
		const life::GameplayEventListener listener {.structSize = life::GameplayEventListenerSize, .kind = kind, .callback = OnGame};
		life::ListenerHandle handle {};
		if (lifecycle->registerGameplayEventListener(context, &listener, &handle) != life::Result::Success) {
			return false;
		}
	}
	return true;
}

}  // namespace hotkeys::shard
