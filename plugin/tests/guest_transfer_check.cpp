// Exercise the real channel callbacks with delayed game-thread work and recycled peers.
#include "../core-ui/binds/transfer.cpp"
#include <cstdio>
#include <utility>

namespace hotkeys::binds {
namespace {
void* queued;
uint64_t welcome;
unsigned executed, identified, emptied, upgraded;
D2RL::PlayerHandle expected = 21;
bool stale, busy, reassigned;
int failures;
void Check(bool ok, const char* label) {
	if (!ok) {
		std::printf("FAIL %s\n", label);
		++failures;
	}
}
}

void Execute(D2RL::PlayerHandle player, const Request& r) noexcept {
	Check(player == expected && r.id == 7, "resolved guest and clicked unit");
	++executed;
}

void ExecuteIdentify(D2RL::PlayerHandle player, const Request& r) noexcept {
	Check(player == 21 && r.id == 7 && r.from == C::PersonalStash, "resolved guest and identify target");
	++identified;
}

void ExecuteEmpty(D2RL::PlayerHandle player, const Request& r) noexcept {
	Check(player == 21 && r.id == 7 && r.code == Box && r.from == C::PersonalStash, "resolved guest and its Cube");
	++emptied;
}

void ExecuteUpgrade(D2RL::PlayerHandle player, const Request& r) noexcept {
	Check(player == 21 && r.id == 615, "resolved guest and its rune");
	++upgraded;
}

// A server without a local player gets no LocalPlayerReady (#4174)
void Hosted() {
	static bool twins = false;
	D2RL::NetworkService mock {};
	mock.getPeerPlayer = [](const D2RL::PluginContext*, net::ChannelHandle, net::PeerHandle peer, D2RL::PlayerHandle* player) noexcept {
		*player = twins ? 41 : peer + 10;
		return net::Result::Success;
	};
	mock.sendToClient = [](const D2RL::PluginContext*, net::ChannelHandle, net::PeerHandle, uint16_t id, const void* data, uint32_t) noexcept {
		if (id == Welcome) std::memcpy(&welcome, data, sizeof(welcome));
		return net::Result::Success;
	};
	network = &mock;
	D2RL::ThreadService queue {};
	queue.runOnGameThread = [](const D2RL::PluginContext*, D2RL::Threads::Callback, void* token) noexcept {
		queued = token;
		return D2RL::Threads::Result::Success;
	};
	threads = &queue;
	const auto hello = [](net::PeerHandle peer) {
		welcome = 0;
		Receive(nullptr, channel, peer, Welcome, &Version, sizeof(Version), nullptr);
		return welcome;
	};
	bool all = true;
	for (net::PeerHandle peer = 31; peer < 31 + 20; ++peer) all = all && hello(peer);
	Check(all, "twenty guests of several games get an epoch without a local player");
	expected = 42;
	Request r {hello(32), 1, 7, 42, C::Inventory, 2, 3, 8};
	const auto send = [&] {
		Receive(nullptr, channel, 32, Transfer, &r, sizeof(r), nullptr);
		++r.serial;
	};
	send();
	Dispatch(nullptr, std::exchange(queued, nullptr));
	Check(executed == 1, "the sender's move runs");
	twins = true;
	send();
	Dispatch(nullptr, std::exchange(queued, nullptr));
	twins = false;
	Check(executed == 1, "a player handle that names two guests moves nothing");
	send();
	queued = nullptr;  // the loader drops the work and tells nobody
	send();
	Check(!queued, "a waiting move is not queued twice");
	for (auto& p : peers) p.queued -= 10'001;
	send();
	Dispatch(nullptr, std::exchange(queued, nullptr));
	Check(executed == 2, "a dropped move does not block the next ones for good");
	const auto epoch = hello(32);
	life::GameplayEvent event {.kind = life::GameplayEventKind::LocalPlayerReady};
	Reset(nullptr, &event, nullptr);
	Check(hello(32) == epoch, "the first game's guest keeps its epoch when the host's player gets ready after it");
	event.kind = life::GameplayEventKind::GameLeft;
	Reset(nullptr, &event, nullptr);
	Check(!hello(32), "later games: no answer before the host's player is ready");
	expected = 21;
	executed = 0;
	queued = nullptr;
	nextEpoch = 0;
}

int Test() {
	D2RL::NetworkService mock {};
	mock.getPeerPlayer = [](const D2RL::PluginContext*, net::ChannelHandle, net::PeerHandle peer, D2RL::PlayerHandle* player) noexcept {
		*player = peer + (reassigned ? 11 : 10);
		return stale ? net::Result::StaleHandle : net::Result::Success;
	};
	mock.sendToClient = [](const D2RL::PluginContext*, net::ChannelHandle, net::PeerHandle, uint16_t id,
	                       const void* data, uint32_t size) noexcept {
		Check(id == Welcome && size == sizeof(welcome), "connection epoch");
		std::memcpy(&welcome, data, size);
		return net::Result::Success;
	};
	network = &mock;
	D2RL::ThreadService queue {};
	queue.runOnGameThread = [](const D2RL::PluginContext*, D2RL::Threads::Callback callback, void* token) noexcept {
		Check(callback == Dispatch, "game callback");
		queued = token;
		return busy ? D2RL::Threads::Result::Busy : D2RL::Threads::Result::Success;
	};
	threads = &queue;
	active = true;
	const auto hello = [] { Receive(nullptr, channel, 11, Welcome, &Version, sizeof(Version), nullptr); };
	hello();
	Request r {welcome, 1, 7, 42, C::Inventory, 2, 3, 8};
	items::ItemInfo item {.code = 42, .runtimeId = 7, .container = C::Inventory, .x = 2, .y = 3, .quantity = 8};
	Check(Matches(r, item), "backpack source");
	++item.x;
	Check(!Matches(r, item), "moved source");
	--item.x;
	--item.quantity;
	Check(!Matches(r, item), "changed stack");
	auto send = [&] { Receive(nullptr, channel, 11, Transfer, &r, sizeof(r), nullptr); };
	Receive(nullptr, channel, 12, Transfer, &r, sizeof(r), nullptr);
	Receive(nullptr, channel, 11, Transfer, &r, sizeof(r) - 1, nullptr);
	r.from = C::SharedStash;
	send();
	r.from = C::PersonalStash;
	send();
	r.from = C::Inventory;
	r.code = Box;
	send();
	Check(!queued, "wrong peer, malformed, stored and self moves rejected");
	r.code = 42;
	send();
	Dispatch(nullptr, queued);
	hello();
	Check(welcome == r.session, "hello retry keeps epoch");
	send();
	Dispatch(nullptr, queued);
	Check(executed == 1, "replay rejected");
	r.from = C::Cube;
	++r.serial;
	send();
	const auto old = queued;
	net::ConnectionEvent event {.peer = 11, .state = net::ConnectionState::Disconnected};
	Connection(nullptr, &event, nullptr);
	hello();
	++r.serial;
	send();
	Check(queued == old && welcome != r.session, "old session rejected");
	r.session = welcome;
	send();
	Dispatch(nullptr, old);
	Check(executed == 1, "discarded callback cannot steal work");
	Dispatch(nullptr, queued);
	Check(executed == 2, "Cube return");
	stale = true;
	++r.serial;
	send();
	Dispatch(nullptr, queued);
	stale = false;
	busy = true;
	++r.serial;
	send();
	busy = false;
	send();
	Dispatch(nullptr, queued);
	Check(executed == 2, "stale peer and queue failure");
	++r.serial;
	send();
	Dispatch(nullptr, queued);
	Check(executed == 3, "queue recovers");
	// An identify request takes a stash item, and never runs as a move.
	const auto identify = [&] { Receive(nullptr, channel, 11, Identify, &r, sizeof(r), nullptr); };
	r.from = C::Belt;
	++r.serial;
	queued = nullptr;
	identify();
	Check(!queued, "identify target outside the grids rejected");
	r.from = C::PersonalStash;
	identify();
	Dispatch(nullptr, queued);
	identify();
	Dispatch(nullptr, queued);
	Check(identified == 1 && executed == 3, "identify runs once");
	// #2055: emptying names the Cube itself, in the backpack or personal stash, and runs once.
	const auto empty = [&] { Receive(nullptr, channel, 11, EmptyCube, &r, sizeof(r), nullptr); };
	++r.serial;
	queued = nullptr;
	empty();
	r.code = Box;
	r.from = C::SharedStash;
	empty();
	Check(!queued, "only a Cube in the backpack or personal stash is emptied");
	r.from = C::PersonalStash;
	empty();
	Dispatch(nullptr, queued);
	empty();
	Dispatch(nullptr, queued);
	Check(emptied == 1 && identified == 1 && executed == 3, "emptying runs once, and as nothing else");
	// An upgrade names an item class in a stash tab, and runs once.
	const auto upgrade = [&] { Receive(nullptr, channel, 11, StashUpgrade, &r, sizeof(r), nullptr); };
	++r.serial;
	queued = nullptr;
	upgrade();
	r.code = 0;
	r.id = 615;
	upgrade();
	Check(!queued, "an upgrade names no item and no other place");
	r.from = C::AdvancedStash;
	upgrade();
	Dispatch(nullptr, queued);
	upgrade();
	Dispatch(nullptr, queued);
	Check(upgraded == 1 && emptied == 1 && executed == 3, "an upgrade runs once, and as nothing else");
	r.id = 7;
	r.code = 42;
	r.from = C::Inventory;
	++r.serial;
	send();
	Dispatch(nullptr, queued);
	Check(identified == 1 && executed == 4, "the next move is a move");
	reassigned = true;
	++r.serial;
	send();
	Dispatch(nullptr, queued);
	Check(executed == 4, "changed player on same connection");
	// #3728: twenty guests join and leave without a Disconnected event; guest 11 stays.
	static net::PeerHandle here;
	mock.sendToClient = [](const D2RL::PluginContext*, net::ChannelHandle, net::PeerHandle peer, uint16_t id,
	                       const void* data, uint32_t) noexcept {
		if (peer != 11 && peer != here) return net::Result::StaleHandle;
		if (id == Welcome) std::memcpy(&welcome, data, sizeof(welcome));
		return net::Result::Success;
	};
	const auto stays = r.session;
	bool all = true;
	for (net::PeerHandle peer = 100; peer < 120; ++peer) {
		here = peer;
		welcome = 0;
		Receive(nullptr, channel, peer, Welcome, &Version, sizeof(Version), nullptr);
		all = all && welcome;
	}
	Check(all, "each new guest gets a connection epoch");
	hello();
	Check(welcome == stays, "the guest that stays keeps its epoch");
	guest = true;
	mock.sendToHost = [](const D2RL::PluginContext*, net::ChannelHandle, uint16_t id, const void* data, uint32_t size) noexcept {
		Request wire {};
		if (size == sizeof(wire)) std::memcpy(&wire, data, size);
		Check((id == Transfer || (id == Identify && wire.from == C::SharedStash) || (id == EmptyCube && wire.code == Box)) && wire.session == welcome && wire.id == 7 && wire.serial, "guest intent");
		return net::Result::Success;
	};
	Check(!Send(item), "no transfer before handshake");
	Accept(nullptr, channel, Welcome, &welcome, sizeof(welcome), nullptr);
	Check(Send(item), "send after handshake");
	item.container = C::SharedStash;
	Check(!Send(item) && SendIdentify(item), "a stash item can be identified, not moved");
	item.container = C::Inventory;
	Check(!SendEmpty(item), "only a Cube is asked to be emptied");
	item.code = Box;
	Check(SendEmpty(item) && !Send(item), "a Cube is emptied, never moved into itself");
	item.code = 42;
	const auto oldConnection = CurrentGuest();
	++generation;
	Check(!Send(item, oldConnection), "reused epoch cannot resume an earlier withdrawal");
	const life::GameplayEvent left {.kind = life::GameplayEventKind::GameLeft};
	Reset(nullptr, &left, nullptr);
	Check(!Send(item) && !SendIdentify(item), "no transfer after exit");
	return failures;
}
}

int main() {
	hotkeys::binds::Hosted();
	return hotkeys::binds::Test();
}
