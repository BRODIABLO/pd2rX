// The channel that carries a held Whirlwind's turns from the host to the other players' clients (BRODIABLO/Diablo#1430).
// Each client says hello, so a client without this rule is sent nothing and keeps the game's view.
#include "whirlwind_watch.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/network.h>

#include <cstring>
#include <mutex>

namespace pd2r::whirlwind_watch {
namespace {

namespace net = D2RL::Network;

constexpr uint16_t ChannelId = 4;
constexpr uint64_t Token = 0x5744573031343330ULL;
constexpr uint16_t HelloMessage = 1, TurnMessage = 2;
constexpr uint64_t RetryMs = 1000;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::NetworkService* g_network = nullptr;
net::ChannelHandle g_channel = net::InvalidChannelHandle;
std::mutex g_lock;  // a local message may come on the game thread
Peers g_peers;
Inbox g_inbox;
uint64_t g_next = 0;     // when the client connects or says hello again (UI thread)
bool g_steers = false;   // UI thread
bool g_refused = false;  // this game's host has no such channel (UI thread)

void __cdecl OnHostMessage(const D2RL::PluginContext*, net::ChannelHandle, net::PeerHandle peer, uint16_t message, const void*, uint32_t,
                           void*) noexcept {
	if (message == HelloMessage) {
		const std::lock_guard lock(g_lock);
		g_peers.Join(peer);
	}
}

void __cdecl OnClientMessage(const D2RL::PluginContext*, net::ChannelHandle, uint16_t message, const void* data, uint32_t size,
                             void*) noexcept {
	Turn turn;
	if (message == TurnMessage && data != nullptr && size == sizeof(turn)) {
		std::memcpy(&turn, data, sizeof(turn));
		const std::lock_guard lock(g_lock);
		g_inbox.Put(turn);
	}
}

}  // namespace

auto Install(const D2RL::PluginContext* context, const D2RL::NetworkService* network) noexcept -> bool {
	const net::ChannelRegistration channel {.structSize = net::ChannelRegistrationSize,
	                                        .localChannelId = ChannelId,
	                                        .compatibilityToken = Token,
	                                        .hostMessage = OnHostMessage,
	                                        .clientMessage = OnClientMessage};
	if (network->registerChannel(context, &channel, &g_channel) != net::Result::Success) {
		return false;
	}
	g_context = context;
	g_network = network;
	return true;
}

void Connect(bool inGame, uint64_t now) noexcept {
	if (g_network == nullptr) {
		return;
	}
	if (!inGame) {
		g_refused = g_steers = false;
		g_next = 0;
		return;
	}
	if (g_refused || now < g_next) {
		return;
	}
	g_next = now + RetryMs;
	net::ChannelInfo info {.structSize = net::ChannelInfoSize};
	if (g_network->getChannelInfo(g_context, g_channel, &info) != net::Result::Success) {
		return;
	}
	g_steers = info.connectionState == net::ConnectionState::Connected;
	if (g_steers) {
		if (g_network->sendToHost(g_context, g_channel, HelloMessage, nullptr, 0) == net::Result::Success) {
			g_next = now + HelloMs;
		}
	} else if (info.connectionState == net::ConnectionState::Rejected && info.rejectionReason != net::RejectionReason::HostUnavailable) {
		g_refused = true;
	} else if (info.connectionState != net::ConnectionState::Connecting) {
		g_network->connectToHost(g_context, g_channel);
	}
}

auto HostSteers() noexcept -> bool { return g_steers; }

void Send(const Turn& turn) noexcept {
	if (g_network == nullptr) {
		return;
	}
	Peers peers;
	{
		const std::lock_guard lock(g_lock);
		peers = g_peers;
	}
	for (const uint64_t peer : peers.peers) {
		if (peer == 0) {
			continue;
		}
		const auto result = g_network->sendToClient(g_context, g_channel, peer, TurnMessage, &turn, sizeof(turn));
		if (result != net::Result::Success && result != net::Result::RateLimited && result != net::Result::Busy) {
			const std::lock_guard lock(g_lock);
			g_peers.Leave(peer);
		}
	}
}

auto Take(Turn& turn) noexcept -> bool {
	const std::lock_guard lock(g_lock);
	return g_inbox.Take(turn);
}

}  // namespace pd2r::whirlwind_watch
