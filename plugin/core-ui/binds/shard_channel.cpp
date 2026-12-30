#include "shard_channel.h"

#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/network.h>

#include <windows.h>

#include <array>
#include <atomic>
#include <cstring>
#include <mutex>
#include <utility>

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

// Jobs run in ticket order. Per guest: one waiting click, and one waiting question on each side of it, so three at most. A
// ticket no job owns runs nothing.
struct Waiting {
	net::PeerHandle peer;
	uintptr_t ticket, session;
	Request request;
	bool asks;
	uint32_t serial;
};
std::array<Waiting, 24> g_waiting {};  // seven guests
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
		Waiting *open = nullptr, *last = nullptr;  // last: this guest's newest job
		for (auto& w : g_waiting) {
			if (w.ticket == 0) {
				open = open == nullptr ? &w : open;
			} else if (w.peer == peer) {
				if (!asks && !w.asks) {
					return;  // its last click has not run yet
				}
				last = last == nullptr || w.ticket > last->ticket ? &w : last;
			}
		}
		// The mouse is on another item by now. Behind a click the question needs its own job, or it is answered before the
		// click changes the item.
		if (asks && last != nullptr && last->asks) {
			last->serial = message.serial;
			last->request = message.request;
			return;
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

// One question of the host's own at a time, the newest: the game thread answers it as it would a guest's. The job names its
// question, so a job queued before a click never answers one asked after it.
Question g_own {};
D2RL::PlayerHandle g_ownPlayer = D2RL::InvalidPlayerHandle;
uintptr_t g_ownSession = 0;

void AnswerSelf(const D2RL::PluginContext*, void* serial) noexcept {
	Question question;
	D2RL::PlayerHandle player;
	{
		std::lock_guard lock(g_guard);
		if (g_own.serial != reinterpret_cast<uintptr_t>(serial) || g_ownSession != g_session) {
			return;
		}
		question = std::exchange(g_own, {});
		player = g_ownPlayer;
	}
	if (Reply reply {.serial = question.serial}; question.serial != 0 && ReadFacts(player, question.request, &reply.facts)) {
		Learn(reply);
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

void AskSelf(D2RL::PlayerHandle player, const Question& question) noexcept {
	{
		std::lock_guard lock(g_guard);
		g_own = question;
		g_ownPlayer = player;
		g_ownSession = g_session;
	}
	g_threads->runOnGameThread(g_context, AnswerSelf, reinterpret_cast<void*>(static_cast<uintptr_t>(question.serial)));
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
