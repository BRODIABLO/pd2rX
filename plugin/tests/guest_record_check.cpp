// Runs guest_record.cpp (BRODIABLO/Diablo#1336) against fake SDK services: one process plays the guest and the host.
#include "../core-rules/sdk_functions/guest_record.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace gr = pd2rx::guest_record;
namespace net = D2RL::Network;
namespace life = D2RL::Lifecycle;
namespace th = D2RL::Threads;
namespace units = D2RL::Units;
using Context = const D2RL::PluginContext*;
#define CHECK(x, why) do { if (!(x)) { std::fprintf(stderr, "FAILED %s (line %d): %s\n", why, __LINE__, #x); std::exit(1); } } while (false)

namespace {

constexpr uint64_t Channel = 91, PeerA = 7, PeerB = 8;
constexpr uint16_t Join = 1, Verdict = 2, Update = 3;

net::ChannelRegistration g_reg {};
th::HostFrameCallback g_frame = nullptr;
th::ClientUpdateCallback g_update = nullptr;
life::HostPlayerCallback g_leaving = nullptr;
D2RL::NetworkService g_net {sizeof(g_net), 1};
D2RL::LifecycleService g_life {sizeof(g_life), 1};
D2RL::ThreadService g_threads {sizeof(g_threads), 1};
D2RL::UnitService g_units {sizeof(g_units), 1};
D2RL::PluginApi g_api {.apiSize = sizeof(g_api)};
D2RL::PluginContext g_ctx {.contextSize = sizeof(g_ctx), .api = &g_api};

// The world: which unit each peer plays, how the guest's connection stands, what each side did
uint32_t g_unitA = 100, g_unitB = 200;
bool g_connected = false, g_deliver = true, g_limited = false;
auto g_role = units::SessionRole::MultiplayerClient;
int g_connects = 0, g_joins = 0, g_verdicts = 0, g_updates = 0, g_left = 0;
std::vector<uint8_t> g_lastJoin;
std::string g_unanswered;  // what `unanswered` was told; "-" for no answer
std::string g_file, g_storedFor;  // the guest's record, and the character it was stored for
bool g_full = false;               // the guest cannot write its file
bool g_locked = false;             // nor read it
std::string g_now;                // the host's current record
bool g_nothing = false;           // `current` has nothing to say
gr::Answer g_answer = gr::Answer::Taken;
struct Asked { uint32_t player; std::string record; };
std::vector<Asked> g_asked;
uint64_t g_generation = 1;

const gr::Feature Revives {
	.kind = gr::Kind::Revives, .version = 2, .name = "revive",
	.load = [](const char* character, void* out, uint32_t capacity) noexcept -> uint32_t {
		CHECK(std::strcmp(character, "Guesty") == 0 && capacity == gr::MaxSize, "the guest's own character is loaded");
		if (g_locked) return gr::NotNow;
		std::memcpy(out, g_file.data(), g_file.size());
		return static_cast<uint32_t>(g_file.size());
	},
	.store = [](const char* character, const void* data, uint32_t size) noexcept {
		if (g_full) return false;
		g_storedFor = character;
		g_file.assign(static_cast<const char*>(data), size);
		return true;
	},
	.joined = [](uint32_t player, const void* data, uint32_t size, char (&why)[gr::WhySize]) noexcept {
		g_asked.push_back({player, std::string(static_cast<const char*>(data), size)});
		std::snprintf(why, sizeof(why), "%s", g_answer == gr::Answer::Refused ? "no such monster" : "");
		return g_answer;
	},
	.current = [](uint32_t, void* out, uint32_t, uint32_t* size) noexcept {
		std::memcpy(out, g_now.data(), g_now.size());
		*size = static_cast<uint32_t>(g_now.size());
		return !g_nothing;
	},
	.left = [](uint32_t) noexcept { ++g_left; },
	.unanswered = [](const char* why) noexcept { g_unanswered += why != nullptr ? why : "-"; },
};

void HostFrames(int count) {
	for (int i = 0; i < count; ++i) {
		const th::HostFrameEvent event {.structSize = sizeof(event), .generation = g_generation, .framesSinceLast = 5};
		g_frame(&g_ctx, &event, nullptr);
	}
}

void GuestUpdate(uint64_t session, uint32_t flags = th::ClientUpdateInGame | th::ClientUpdateLocalPlayerReady) {
	const th::ClientUpdateEvent event {.structSize = sizeof(event), .flags = flags, .generation = session, .elapsedMs = 500};
	g_update(&g_ctx, &event, nullptr);
}

void Leave(uint32_t unit, uint32_t flags = 0) {
	const life::HostPlayerEvent event {
		.structSize = sizeof(event), .flags = flags, .kind = life::HostEventKind::PlayerLeaving, .unit = unit};
	g_leaving(&g_ctx, &event, nullptr);
}

auto Wire(uint16_t kind, uint16_t version, uint32_t size, const std::string& bytes) -> std::vector<uint8_t> {
	std::vector<uint8_t> out(8 + bytes.size());
	std::memcpy(out.data(), &kind, 2);
	std::memcpy(out.data() + 2, &version, 2);
	std::memcpy(out.data() + 4, &size, 4);
	std::memcpy(out.data() + 8, bytes.data(), bytes.size());
	return out;
}

void ToHost(uint64_t peer, const std::vector<uint8_t>& wire, uint16_t id = Join, uint64_t channel = Channel) {
	g_reg.hostMessage(&g_ctx, channel, peer, id, wire.data(), static_cast<uint32_t>(wire.size()), nullptr);
}

void SetUp() {
	g_api.logInfo = [](Context, const char*) noexcept {};
	g_api.logWarn = g_api.logInfo;
	g_api.queryService = [](Context, D2RL::ServiceId id, uint32_t, const void** out) noexcept {
		*out = id == g_net.Id ? static_cast<const void*>(&g_net) : id == g_life.Id ? static_cast<const void*>(&g_life)
		     : id == g_threads.Id ? static_cast<const void*>(&g_threads) : id == g_units.Id ? static_cast<const void*>(&g_units) : nullptr;
		return *out != nullptr ? D2RL::ServiceQueryResult::Success : D2RL::ServiceQueryResult::Unavailable;
	};
	g_threads.registerHostFrameCallback = [](Context, const th::HostFrameCallbackRegistration* r, th::CallbackHandle*) noexcept {
		g_frame = r->callback;
		return r->everyFrames == 5 ? th::Result::Success : th::Result::InvalidArgument;
	};
	g_threads.registerClientUpdateCallback = [](Context, const th::ClientUpdateCallbackRegistration* r, th::CallbackHandle*) noexcept {
		g_update = r->callback;
		return th::Result::Success;
	};
	g_life.registerHostPlayerListener = [](Context, const life::HostPlayerListener* l, life::ListenerHandle*) noexcept {
		g_leaving = l->callback;
		return life::Result::Success;
	};
	g_net.registerChannel = [](Context, const net::ChannelRegistration* r, net::ChannelHandle* handle) noexcept {
		g_reg = *r;
		*handle = Channel;
		return net::Result::Success;
	};
	g_net.getChannelInfo = [](Context, uint64_t, net::ChannelInfo* info) noexcept {
		info->connectionState = g_connected ? net::ConnectionState::Connected : net::ConnectionState::Disconnected;
		return net::Result::Success;
	};
	g_net.connectToHost = [](Context, uint64_t) noexcept {
		++g_connects;
		g_connected = true;
		return net::Result::Success;
	};
	g_net.sendToHost = [](Context, uint64_t ch, uint16_t id, const void* data, uint32_t size) noexcept {
		++g_joins;
		g_lastJoin.assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
		if (g_deliver) ToHost(PeerA, g_lastJoin, id, ch);
		return net::Result::Success;
	};
	g_net.sendToClient = [](Context c, uint64_t ch, uint64_t peer, uint16_t id, const void* data, uint32_t size) noexcept {
		if (g_limited) return net::Result::RateLimited;
		++(id == Verdict ? g_verdicts : g_updates);
		if (peer == PeerA && g_deliver) g_reg.clientMessage(c, ch, id, data, size, nullptr);
		return net::Result::Success;
	};
	// A player handle is the unit ID, a unit handle too
	g_net.getPeerPlayer = [](Context, uint64_t, uint64_t peer, D2RL::PlayerHandle* player) noexcept {
		*player = peer == PeerA ? g_unitA : peer == PeerB ? g_unitB : 0;
		return *player != 0 ? net::Result::Success : net::Result::NotConnected;
	};
	g_units.handleFromPlayer = [](Context, D2RL::PlayerHandle player, D2RL::UnitHandle* unit) noexcept {
		*unit = player;
		return units::Result::Success;
	};
	g_units.getUnitInfo = [](Context, D2RL::UnitHandle unit, units::UnitInfo* info) noexcept {
		info->identity.id = static_cast<uint32_t>(unit);
		return units::Result::Success;
	};
	g_units.getSessionInfo = [](Context, units::SessionInfo* info) noexcept {
		info->role = g_role;
		return units::Result::Success;
	};
	g_units.getLocalPlayer = [](Context, D2RL::UnitHandle* unit) noexcept {
		*unit = 1;
		return units::Result::Success;
	};
	g_units.getPlayerInfo = [](Context, D2RL::UnitHandle, units::PlayerInfo* info) noexcept {
		std::snprintf(info->name, sizeof(info->name), "Guesty");
		return units::Result::Success;
	};
	CHECK(gr::Register(&g_ctx, Revives) == nullptr && g_reg.localChannelId == 3, "a feature registers");
	CHECK(gr::Register(&g_ctx, Revives) != nullptr, "one feature per kind");
	gr::Feature hollow = Revives;
	hollow.kind = gr::Kind::Waypoints;
	hollow.left = nullptr;
	CHECK(gr::Register(&g_ctx, hollow) != nullptr, "every callback is needed");
}

// The guest sends until it is answered; the host's changes come back at most once a second
void RoundTrip() {
	g_file = "three";
	g_now = "three";
	GuestUpdate(1, th::ClientUpdateInGame);
	CHECK(g_connects == 0, "nothing before the player is ready");
	GuestUpdate(1);
	GuestUpdate(1);
	CHECK(g_connects == 1 && g_joins == 1 && g_asked.empty(), "the message callback asks no feature");
	HostFrames(1);
	CHECK(g_asked.size() == 1 && g_asked[0].player == 100 && g_asked[0].record == "three" && g_verdicts == 1, "the record arrives once");
	GuestUpdate(1);
	CHECK(g_joins == 1, "an answered guest sends no more");
	HostFrames(19);
	CHECK(g_updates == 0, "an unchanged record is not sent back");
	g_now = "four";
	HostFrames(5);
	CHECK(g_updates == 1 && g_file == "four" && g_storedFor == "Guesty", "a change reaches the guest's machine");
	g_now = "five";
	HostFrames(4);
	CHECK(g_updates == 1, "at most one a second");
	g_limited = true;
	HostFrames(1);
	g_limited = false;
	CHECK(g_file == "four", "the loader's rate limit held it back");
	HostFrames(5);
	CHECK(g_file == "five", "and it is sent again");
	g_nothing = true;
	g_now = "six";
	HostFrames(10);
	CHECK(g_file == "five", "a feature with nothing to say sends nothing");
	g_nothing = false;
	g_now.clear();
	HostFrames(5);
	CHECK(g_file.empty() && g_updates == 3, "an empty record travels too");
}

// The same player never gets a second verdict, on its connection or on a new one
void Repeats() {
	const auto asked = g_asked.size();
	const auto verdicts = g_verdicts;
	ToHost(PeerA, Wire(1, 2, 3, "bad"));
	ToHost(PeerA, Wire(1, 2, 3, "bad"));
	HostFrames(1);
	CHECK(g_asked.size() == asked && g_verdicts == verdicts + 1, "a repeated record is answered, not used");
	g_unitB = 100;  // the same player behind a new connection
	g_now = "now";
	ToHost(PeerB, Wire(1, 2, 3, "bad"));
	HostFrames(6);
	CHECK(g_asked.size() == asked && g_verdicts == verdicts + 2, "a new connection of the player is no new join");
	g_unitB = 200;
	ToHost(PeerB, Wire(1, 2, 5, "other"));  // the connection is player 100's for the host: one verdict
	HostFrames(1);
	CHECK(g_asked.size() == asked, "a connection keeps its player");
	Leave(100, life::HostPlayerLocal);
	CHECK(g_left == 0, "the host's own player is no guest");
	Leave(100);
	CHECK(g_left == 1, "the feature forgets a player that left");
	ToHost(PeerA, Wire(1, 2, 3, "new"));
	g_unitA = 101;
	HostFrames(1);
	CHECK(g_asked.size() == asked + 1 && g_asked.back().player == 101, "a new join is a new verdict");
}

void Malformed() {
	Leave(101);
	const auto asked = g_asked.size();
	const auto drop = [&](const std::vector<uint8_t>& wire, const char* why, uint16_t id = Join, uint64_t peer = PeerA,
	                      uint64_t channel = Channel) {
		ToHost(peer, wire, id, channel);
		HostFrames(2);
		CHECK(g_asked.size() == asked, why);
	};
	drop({}, "an empty message");
	drop({1, 0, 2, 0, 0, 0, 0}, "a message shorter than its header");
	drop(Wire(1, 2, 4, "abc"), "a size larger than the bytes");
	drop(Wire(1, 2, 2, "abc"), "a size smaller than the bytes");
	drop(Wire(1, 2, 0xfffffff8u, "abc"), "a size that wraps");
	drop(Wire(9, 2, 3, "abc"), "an unknown kind");
	drop(Wire(1, 2, gr::MaxSize + 1, std::string(gr::MaxSize + 1, 'x')), "an oversized record");
	drop(Wire(1, 2, 3, "abc"), "a host message sent to the host", Update);
	drop(Wire(1, 2, 3, "abc"), "no connection", Join, 0);
	drop(Wire(1, 2, 3, "abc"), "another channel", Join, PeerA, Channel + 1);
	drop(Wire(1, 2, 3, "abc"), "a connection without a player", Join, 77);
	g_reg.hostMessage(&g_ctx, Channel, PeerA, Join, nullptr, 12, nullptr);
	HostFrames(2);
	CHECK(g_asked.size() == asked, "no data");
	const auto verdicts = g_verdicts;
	drop(Wire(1, 3, 3, "abc"), "another record version");
	CHECK(g_verdicts == verdicts + 1, "another record version is refused with a reason");
	Leave(101);
	ToHost(PeerA, Wire(1, 2, gr::MaxSize, std::string(gr::MaxSize, 'x')));
	HostFrames(1);
	CHECK(g_asked.size() == asked + 1 && g_asked.back().record.size() == gr::MaxSize, "the largest record is taken whole");
	Leave(101);
}

// The guest takes nothing that is not well formed, answered and of its own version
void HostileHost() {
	g_file = "mine";
	const auto send = [](const std::vector<uint8_t>& wire, uint16_t id = Update) {
		g_reg.clientMessage(&g_ctx, Channel, id, wire.data(), static_cast<uint32_t>(wire.size()), nullptr);
	};
	send(Wire(1, 2, 9, "abc"));
	send(Wire(1, 3, 3, "abc"));
	send(Wire(2, 2, 3, "abc"));
	send(Wire(1, 2, 3, "abc"), Join);
	CHECK(g_file == "mine", "a malformed or foreign update is not stored");
	const net::ConnectionEvent end {.structSize = sizeof(end), .channel = Channel, .state = net::ConnectionState::Disconnected};
	g_reg.connectionState(&g_ctx, &end, nullptr);
	send(Wire(1, 2, 3, "abc"));
	CHECK(g_file == "mine", "an update before the verdict is not stored");
	send(Wire(1, 2, 0, ""), Verdict);
	send(Wire(1, 2, 1, "\x02"), Verdict);
	send(Wire(1, 2, 200, std::string(200, '\0')), Verdict);
	send(Wire(1, 2, 3, "abc"));
	CHECK(g_file == "mine", "a malformed verdict is none");
}

void Refused() {
	g_answer = gr::Answer::NotYet;
	g_now.clear();
	g_unitA = 102;
	const auto asked = g_asked.size();
	const auto verdicts = g_verdicts;
	const auto left = g_left;
	GuestUpdate(2);
	HostFrames(1);
	GuestUpdate(2);
	HostFrames(1);
	CHECK(g_asked.size() == asked + 2 && g_verdicts == verdicts, "a player who cannot take it yet is asked again");
	g_answer = gr::Answer::Refused;
	GuestUpdate(2);
	HostFrames(10);
	CHECK(g_asked.size() == asked + 3 && g_verdicts == verdicts + 1 && g_file == "mine", "a refused record stays on the guest's machine");
	CHECK(g_unanswered == "no such monster", "the feature is told why, once");
	GuestUpdate(2);
	CHECK(g_asked.size() == asked + 3, "a refusal is an answer");
	g_now = "own";
	Leave(102);
	CHECK(g_file == "own" && g_left == left + 1, "the last record goes out while the player leaves");
	g_answer = gr::Answer::Taken;
}

// The host counts a record it sent as kept: the guest tries a failed write again, in the menu too
void FailedWrite() {
	g_unitA = 104;
	g_file = "old";
	g_now = "old";
	GuestUpdate(20);
	HostFrames(1);
	g_full = true;
	g_now = "one";
	HostFrames(5);
	g_now = "two";
	Leave(104);
	for (int i = 0; i < 8; ++i) GuestUpdate(0, 0);
	CHECK(g_file == "old", "the write fails");
	g_full = false;
	for (int i = 0; i < 4; ++i) GuestUpdate(0, 0);
	CHECK(g_file == "two", "the newest record is kept once the file can be written");
	g_file = "later";
	for (int i = 0; i < 8; ++i) GuestUpdate(0, 0);
	CHECK(g_file == "later", "and only once");
}

// A file in use is not an empty one: the host hears nothing of it, and nothing of the host's replaces it
void LockedFile() {
	g_unitA = 105;
	g_file = "pets";
	g_now = "none";
	g_locked = true;
	const auto asked = g_asked.size();
	const auto joins = g_joins;
	for (int i = 0; i < 4; ++i) GuestUpdate(30);
	HostFrames(10);
	CHECK(g_joins == joins && g_asked.size() == asked && g_file == "pets", "a record that cannot be read is not sent as none");
	g_locked = false;
	GuestUpdate(30);
	HostFrames(1);
	CHECK(g_asked.size() == asked + 1 && g_asked.back().record == "pets", "and is sent once it can");
	Leave(105);
}

void NotAGuest() {
	const auto joins = g_joins, connects = g_connects;
	for (const auto role : {units::SessionRole::SinglePlayer, units::SessionRole::MultiplayerHost}) {
		g_role = role;
		g_connected = false;
		GuestUpdate(3 + static_cast<uint64_t>(role));
		GuestUpdate(3 + static_cast<uint64_t>(role));
	}
	CHECK(g_joins == joins && g_connects == connects, "single player and the host send nothing");
	const auto wire = Wire(1, 2, 3, "abc");
	g_file = "mine";
	g_reg.clientMessage(&g_ctx, Channel, Update, wire.data(), static_cast<uint32_t>(wire.size()), nullptr);
	CHECK(g_file == "mine", "and store nothing");
	g_role = units::SessionRole::MultiplayerClient;
	g_deliver = false;
	for (int i = 0; i < 300; ++i) GuestUpdate(9);
	CHECK(g_joins < joins + 125, "a silent host is asked for a minute only");
	CHECK(g_unanswered == "no such monster-", "and the feature is told once that no answer came");
}

// A new game keeps no verdict of the last one
void NewGame() {
	g_unitA = 103;
	ToHost(PeerA, Wire(1, 2, 1, "a"));
	HostFrames(1);
	const auto asked = g_asked.size();
	++g_generation;
	ToHost(PeerB, Wire(1, 2, 1, "a"));
	HostFrames(1);
	ToHost(PeerA, Wire(1, 2, 1, "a"));
	HostFrames(1);
	CHECK(g_asked.size() == asked + 2, "a new game keeps no verdict of the last one");
}

}  // namespace

int main() {
	SetUp();
	RoundTrip();
	Repeats();
	Malformed();
	HostileHost();
	Refused();
	FailedWrite();
	LockedFile();
	NotAGuest();
	NewGame();
	std::puts("guest_record_check passed");
}
