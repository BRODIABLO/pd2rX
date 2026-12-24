// Runs right-click corruption's real channel callbacks: who may ask, delayed and repeated requests, and a changed game.
#include "../core-ui/binds/shard_channel.cpp"

#include <cstdio>
#include <vector>

namespace hotkeys::shard {
namespace {
int g_fail = 0, g_executed = 0, g_connects = 0, g_sent = 0;
bool g_stale = false, g_queueFull = false, g_joined = false;
net::ConnectionState g_state = net::ConnectionState::Disconnected;
std::vector<void*> g_game, g_uiJobs;
D2RL::PlayerHandle g_lastPlayer {};
void Check(bool ok, const char* name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	g_fail += ok ? 0 : 1;
}
}  // namespace

void Execute(D2RL::PlayerHandle player, const Request& request, bool guest) noexcept {
	Check(guest && request.targetId == 9, "the guest's own request runs");
	g_lastPlayer = player;
	++g_executed;
}

int Test() {
	D2RL::NetworkService network {};
	network.getPeerPlayer = [](const D2RL::PluginContext*, net::ChannelHandle, net::PeerHandle peer, D2RL::PlayerHandle* player) noexcept {
		*player = peer + 100;
		return g_stale ? net::Result::NotConnected : net::Result::Success;
	};
	network.getChannelInfo = [](const D2RL::PluginContext*, net::ChannelHandle, net::ChannelInfo* info) noexcept {
		info->connectionState = g_state;
		return net::Result::Success;
	};
	network.connectToHost = [](const D2RL::PluginContext*, net::ChannelHandle) noexcept {
		++g_connects;
		return net::Result::Success;
	};
	network.sendToHost = [](const D2RL::PluginContext*, net::ChannelHandle, uint16_t id, const void*, uint32_t size) noexcept {
		g_sent += id == Corrupt && size == sizeof(Request) ? 1 : 0;
		return net::Result::Success;
	};
	D2RL::ThreadService threads {};
	threads.runOnGameThread = [](const D2RL::PluginContext*, D2RL::Threads::Callback callback, void* token) noexcept {
		if (g_joined) return D2RL::Threads::Result::Unavailable;
		if (g_queueFull) return D2RL::Threads::Result::Busy;
		if (callback == Dispatch) g_game.push_back(token);
		return D2RL::Threads::Result::Success;
	};
	threads.runOnUiThread = [](const D2RL::PluginContext*, D2RL::Threads::Callback, void* token) noexcept {
		g_uiJobs.push_back(token);
		return D2RL::Threads::Result::Success;
	};
	g_network = &network;
	g_threads = &threads;
	const life::GameplayEvent ready {.kind = life::GameplayEventKind::LocalPlayerReady}, left {.kind = life::GameplayEventKind::GameLeft};
	const Request request {7, 42, 9, 43, 1, 2};
	const auto receive = [&](net::PeerHandle peer, const Request& r, uint32_t size = sizeof(Request), uint16_t id = Corrupt) {
		Receive(nullptr, g_channel, peer, id, &r, size, nullptr);
	};
	const auto run = [&] {
		const auto jobs = g_game;
		g_game.clear();
		for (void* token : jobs) Dispatch(nullptr, token);
	};

	receive(1, request);
	Check(g_game.empty() && CurrentRole() == Role::None, "nothing runs outside a game");
	OnGame(nullptr, &ready, nullptr);
	Check(CurrentRole() == Role::Host && !SendToHost(request), "the host does not send to itself");
	receive(1, request, sizeof(Request) - 1);
	receive(1, request, sizeof(Request), 9);
	receive(net::InvalidPeerHandle, request);
	Request same = request;
	same.targetId = same.shardId;
	receive(1, same);
	Check(g_game.empty(), "malformed requests, and a shard on itself, are dropped");

	receive(1, request);
	receive(1, request);
	receive(2, request);
	Check(g_game.size() == 2, "one waiting request per guest");
	const auto old = g_game;
	run();
	Check(g_executed == 2 && g_lastPlayer == 102, "each guest's request runs as that guest");
	Dispatch(nullptr, old[0]);
	Check(g_executed == 2, "a used ticket runs nothing");

	receive(1, request);
	g_stale = true;
	run();
	g_stale = false;
	Check(g_executed == 2, "a guest who left runs nothing");
	g_queueFull = true;
	receive(1, request);
	g_queueFull = false;
	receive(1, request);
	Check(g_game.size() == 1, "a full queue does not block the next click");
	OnGame(nullptr, &left, nullptr);
	OnGame(nullptr, &ready, nullptr);
	run();
	Check(g_executed == 2, "a request does not cross into another game");

	const uintptr_t before = Session();
	g_joined = true;
	OnGame(nullptr, &ready, nullptr);
	Check(Session() != before && g_uiJobs.size() == 1 && CurrentRole() == Role::None && !SendToHost(request), "a guest waits for the channel");
	Connect(nullptr, g_uiJobs.back());
	Check(g_connects == 1 && g_uiJobs.size() == 2, "a guest asks the host and keeps waiting");
	Connect(nullptr, g_uiJobs.back());
	Check(g_connects == 1, "a guest does not ask again at once");
	g_state = net::ConnectionState::Connected;
	const size_t queued = g_uiJobs.size();
	Connect(nullptr, g_uiJobs.back());
	Check(g_uiJobs.size() == queued && CurrentRole() == Role::Guest && SendToHost(request) && g_sent == 1, "a connected guest sends");
	receive(1, request);
	Check(g_game.empty(), "a guest runs no one's request");
	OnGame(nullptr, &left, nullptr);
	Check(CurrentRole() == Role::None && !SendToHost(request), "nothing is sent after the game");
	return g_fail;
}
}  // namespace hotkeys::shard

int main() { return hotkeys::shard::Test() == 0 ? 0 : 1; }
