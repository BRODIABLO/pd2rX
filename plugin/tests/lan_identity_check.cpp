// The host's side of a TCP/IP guest (lan_identity.cpp) on a simulated game image and SDK. The relay starts on any D2RCore
// build that has every function it uses, and stays off naming the first one that is missing or ambiguous (Diablo #1412).
// The walk and run wrapper lets the native handler move the player (PD2R #3566), admission still needs a relay grant, and
// a presentation offered before its guest is bound is accepted when the guest first moves (PD2R #3540).
#define NOMINMAX
#include <winsock2.h>  // before the windows.h below
#include <iphlpapi.h>

#include "presentation_trust.h"
#undef PD2R_PRESENTATION_TEST_TRUST
#undef PD2R_PRESENTATION_TEST_KEYS
#define PD2R_PRESENTATION_TEST_TRUST 1
#define PD2R_PRESENTATION_TEST_KEYS {"lan-test-1", "GX9rI-FshTLGq8g4-s1ep4m-DHaykgM0A5v6iz02jWE"}  // seed: 32 bytes of 42
// One translation unit: every part of the test sees the same pinned key.
#include "../core-rules/cosmetics/presentation_link.cpp"
#include "../core-rules/lan_identity.cpp"

#include <cstdio>
#include <future>
#include <string>
#include <thread>
#include <utility>

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "advapi32.lib")

namespace {

using namespace pd2::lan;
namespace link = pd2::presentation::link;

int failures = 0;
void check(const char* label, bool ok) {
	std::printf("%s %s\n", ok ? "ok  " : "FAIL", label);
	failures += !ok;
}

bool g_chat = true, g_channelUp = true;
int g_bindings = 0;

constexpr uint16_t GameId = 2;  // another live game comes first (#4167)
constexpr uint32_t GuestClient = 1, GuestUnit = 7, HostUnit = 6;
constexpr net::PeerHandle Peer = 21;
constexpr D2RL::PlayerHandle Player = 31;
constexpr Ticket Token {1};

alignas(8) uint8_t g_gameBytes[0x400], g_firstGame[0x400], g_clients[2][0x700], g_units[2][0x400];
pd2::presentation::HostSession g_testSession;
std::vector<std::string> g_hostChat;  // what the host runs or says for a bound guest, in order
bool g_dispatching = false;
std::vector<D2RL::Threads::Callback> g_queued;
void* g_queuedData[8] {};

// The next game tick: whatever was scheduled on the game thread runs outside any command.
void Tick() {
	const auto queued = std::exchange(g_queued, {});
	for (size_t k = 0; k < queued.size(); ++k) queued[k](nullptr, std::exchange(g_queuedData[k], nullptr));
}

template <class T> void Put(void* base, size_t at, T value) { std::memcpy(static_cast<uint8_t*>(base) + at, &value, sizeof(value)); }
auto TestGame() -> Game* { return reinterpret_cast<Game*>(g_gameBytes); }
auto TestUnit(int k) -> Unit* { return reinterpret_cast<Unit*>(g_units[k]); }

// A PE image with one executable section that holds the two functions the relay hooks.
struct Image {
	IMAGE_DOS_HEADER dos;
	IMAGE_NT_HEADERS64 nt;
	IMAGE_SECTION_HEADER section;
	alignas(16) uint8_t code[0x400];
	RUNTIME_FUNCTION functions[2];  // the scan accepts a step back only onto a listed function start
};
Image g_image {};
constexpr size_t EndpointAt = 0x40, AllocateAt = 0x100, SecondAt = 0x200;

void Place(size_t at, const NativeFunction& function) {
	uint8_t bytes[sigscan::MaxPattern];
	bool fixed[sigscan::MaxPattern];
	const int size = sigscan::Parse(function.pattern, bytes, fixed);
	for (int i = 0; i < size; ++i) g_image.code[at - function.offset + i] = fixed[i] ? bytes[i] : 0;
}

void Reset() {
	g_image = {};
	g_image.dos.e_magic = IMAGE_DOS_SIGNATURE;
	g_image.dos.e_lfanew = offsetof(Image, nt);
	g_image.nt.Signature = IMAGE_NT_SIGNATURE;
	g_image.nt.FileHeader.NumberOfSections = 1;
	g_image.nt.FileHeader.TimeDateStamp = image_gate::GameStamp;
	g_image.nt.FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
	g_image.nt.OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
	g_image.nt.OptionalHeader.SizeOfImage = sizeof(Image);
	g_image.section.VirtualAddress = offsetof(Image, code);
	g_image.section.Misc.VirtualSize = g_image.section.SizeOfRawData = sizeof(g_image.code);
	g_image.section.Characteristics = IMAGE_SCN_CNT_CODE | IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ;
	g_image.nt.OptionalHeader.NumberOfRvaAndSizes = IMAGE_NUMBEROF_DIRECTORY_ENTRIES;
	g_image.nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION] = {offsetof(Image, functions), sizeof(g_image.functions)};
	g_image.functions[0] = {offsetof(Image, code) + EndpointAt, offsetof(Image, code) + AllocateAt, 0};
	g_image.functions[1] = {offsetof(Image, code) + AllocateAt, offsetof(Image, code) + SecondAt, 0};
	Place(EndpointAt, EndpointFunction);
	Place(AllocateAt, AllocateFunction);
	for (auto* entry : {&d2r::sig::ClientUnit, &d2r::sig::GameKey, &d2r::sig::GameById}) entry->state = sigscan::State::Ok;
	g_chat = g_channelUp = true;
}

auto Missing() -> std::string {
	char why[128] = "";
	return HasNativeFunctions(reinterpret_cast<uint64_t>(&g_image), why, sizeof(why)) ? "" : why;
}

// No test names a D2RCore build: this process has none loaded, which is as unknown as a loader can be.
void Functions() {
	Reset();
	check("a loader with every needed function is accepted", Missing().empty());
	const std::pair<sigscan::Entry*, const char*> entries[] = {
	    {&d2r::sig::ClientUnit, "ClientUnit"}, {&d2r::sig::GameKey, "GameKey"}, {&d2r::sig::GameById, "GameById"}};
	for (const auto& [entry, name] : entries) {
		for (const auto state : {sigscan::State::NotFound, sigscan::State::Ambiguous, sigscan::State::BytesChanged}) {
			Reset();
			entry->state = state;
			check((std::string("refused and named: ") + name + " " + sigscan::StateText(state)).c_str(),
			      Missing() == std::string(name) + ": " + sigscan::StateText(state));
		}
	}
	const std::pair<const NativeFunction*, size_t> hooks[] = {{&EndpointFunction, EndpointAt}, {&AllocateFunction, AllocateAt}};
	for (const auto& [function, at] : hooks) {
		Reset();
		g_image.code[at - function->offset] ^= 0xff;
		check((std::string("refused and named when absent: ") + function->name).c_str(), Missing() == std::string(function->name) + ": not found");
		Reset();
		Place(SecondAt, *function);
		check((std::string("refused and named when ambiguous: ") + function->name).c_str(),
		      Missing() == std::string(function->name) + ": several matches");
	}
	Reset();
	g_image.functions[1].BeginAddress += 4;
	check("a match that is not a function is refused and named", Missing() == "LAN client allocation: no usable address");
	Reset();
}

D2RL::NetworkService g_testNetwork {};
D2RL::ThreadService g_testThreads {};
bool g_threadService = true;

auto Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	const bool threads = id == D2RL::ServiceId::Thread;
	if (threads && !g_threadService) return D2RL::ServiceQueryResult::Unavailable;
	*service = threads ? static_cast<const void*>(&g_testThreads) : &g_testNetwork;
	return D2RL::ServiceQueryResult::Success;
}

void Services() {
	const D2RL::PluginApi api {.apiSize = D2RL::PluginApiSize, .queryService = Query};
	const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize, .api = &api};
	const auto missing = [&] {
		char why[128] = "";
		return HasServices(&context, why, sizeof(why)) ? std::string() : std::string(why);
	};
	check("no SHA-256 is named first", missing() == "Windows SHA-256: unavailable");
	BCryptOpenAlgorithmProvider(&g_sha, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
	g_chat = false;
	check("no host chat dispatch is named", missing() == "host chat dispatch: unavailable");
	g_chat = true;
	g_channelUp = false;
	check("no guest message channel is named", missing() == "guest message channel: unavailable");
	g_channelUp = true;
	const std::string network = "SDK network service: unavailable";
	g_testNetwork.serviceVersion = D2RL::NetworkService::AbiVersion;
	g_testNetwork.serviceSize = D2RL::NetworkServiceRequiredSize;
	check("a loader whose network service has no command wrappers is named", missing() == network);
	g_testNetwork.serviceSize = D2RL::NetworkServiceSize;
	check("an empty peer lookup is named", missing() == network);
	g_testNetwork.getPeerPlayer = [](const D2RL::PluginContext*, net::ChannelHandle, net::PeerHandle, D2RL::PlayerHandle*) noexcept {
		return net::Result::NotFound;
	};
	g_testNetwork.wrapClientCommand = [](const D2RL::PluginContext*, const net::ClientCommandWrapperRegistration*,
	                                     net::ClientCommandWrapperHandle*) noexcept { return net::Result::Success; };
	g_testNetwork.sendToClient = [](const D2RL::PluginContext*, net::ChannelHandle, net::PeerHandle, uint16_t, const void*,
	                                uint32_t) noexcept { return net::Result::Success; };
	g_testThreads.serviceVersion = D2RL::ThreadService::AbiVersion;
	g_testThreads.serviceSize = static_cast<uint32_t>(sizeof(g_testThreads));
	g_testThreads.runOnGameThread = [](const D2RL::PluginContext*, D2RL::Threads::Callback, void*) noexcept {
		return D2RL::Threads::Result::Success;
	};
	g_threadService = false;
	check("no thread service is named", missing() == "SDK thread service: unavailable");
	g_threadService = true;
	check("every service present is accepted", missing().empty());
}

void Resolved(sigscan::Entry& entry, const void* function) {
	entry.state = sigscan::State::Ok;
	entry.address = reinterpret_cast<uint64_t>(function);
}
auto GameKeyOf(uint16_t id) noexcept -> uint64_t { return id == GameId ? 99 : id == 1 ? 98 : 0; }
auto GameOf(uint64_t key) noexcept -> Game* {
	return key == 99 ? TestGame() : key == 98 ? reinterpret_cast<Game*>(g_firstGame) : nullptr;
}
auto UnitOf(void* client, int32_t) noexcept -> Unit* { return TestUnit(client == g_clients[1]); }

// One move command through the registered wrapper, as the SDK runs it. The SDK treats PassThrough without callNext as
// Done, so the native handler, and with it the move, would never run.
struct Dispatch {
	int calls = 0;
	bool unlocked = false;
} g_dispatch;

auto Move(uint32_t client, D2RL::PlayerHandle player, uint32_t opcode) -> bool {
	const uint8_t bytes[] = {static_cast<uint8_t>(opcode), 1, 0, 2, 0};
	net::ClientCommandRequest request {};
	request.structSize = net::ClientCommandRequestSize;
	request.opcode = opcode;
	request.clientId = client;
	request.size = sizeof(bytes);
	request.player = player;
	request.bytes = bytes;
	request.callNext = [](const net::ClientCommandRequest*) noexcept -> int64_t {
		++g_dispatch.calls;
		g_dispatch.unlocked = std::async(std::launch::async, [] {
			std::unique_lock lock(g_lock, std::try_to_lock);
			return lock.owns_lock();
		}).get();
		return 4;  // the native handler asks for a retry: only PassThrough keeps it
	};
	g_dispatch = {};
	g_dispatching = true;
	const auto outcome = OnNative(nullptr, &request, nullptr);
	g_dispatching = false;
	return g_dispatch.calls == 1 && g_dispatch.unlocked && outcome == net::ClientCommandOutcome::PassThrough;
}

void Setup() {
	Resolved(d2r::sig::GameKey, reinterpret_cast<const void*>(GameKeyOf));
	Resolved(d2r::sig::GameById, reinterpret_cast<const void*>(GameOf));
	Resolved(d2r::sig::ClientUnit, reinterpret_cast<const void*>(UnitOf));
	Put(g_gameBytes, d2r::rva::GameIdField, GameId);
	Put(g_firstGame, d2r::rva::GameIdField, uint16_t {1});
	Put(g_gameBytes, d2r::rva::GameClients, static_cast<void*>(g_clients[0]));
	Put(g_clients[0], d2r::rva::ClientNext, static_cast<void*>(g_clients[1]));
	Put(g_clients[1], 0, GuestClient);
	std::memcpy(g_clients[1] + d2r::rva::ClientName, "Alpha", 6);
	Put(g_units[1], d2r::rva::UnitIdField, GuestUnit);
	std::memcpy(g_clients[0] + d2r::rva::ClientName, "Hosty", 6);
	Put(g_units[0], d2r::rva::UnitIdField, HostUnit);

	g_testNetwork.getPeerPlayer = [](const D2RL::PluginContext*, net::ChannelHandle, net::PeerHandle peer,
	                           D2RL::PlayerHandle* player) noexcept {
		if (g_dispatching) return net::Result::Busy;  // as the loader answers inside a client command
		*player = Player;
		return peer == Peer ? net::Result::Success : net::Result::NotFound;
	};
	g_testNetwork.sendToClient = [](const D2RL::PluginContext*, net::ChannelHandle, net::PeerHandle, uint16_t, const void*,
	                          uint32_t) noexcept { return net::Result::Success; };
	g_network = &g_testNetwork;
	g_testThreads.runOnGameThread = [](const D2RL::PluginContext*, D2RL::Threads::Callback callback, void* data) noexcept {
		g_queuedData[g_queued.size()] = data;
		g_queued.push_back(callback);
		return D2RL::Threads::Result::Success;
	};
	g_threads = &g_testThreads;
	g_requested = g_required = true;
}

void Admit() {
	g_game = TestGame();
	g_gameId = GameId;
	auto& entry = g_admissions[0];
	entry = {};
	entry.grant.token = Token;
	entry.client = GuestClient;
	entry.consumed = true;
	entry.unit = TestUnit(1);
	entry.unitId = GuestUnit;
}

void Movement() {
	for (const uint32_t opcode : {0x01u, 0x03u}) {
		check("no game: the native move runs", Move(GuestClient, Player, opcode));
		Admit();
		check("the host's own native move runs", Move(0, 30, opcode));
		check("a guest's native move runs with nothing to bind", Move(GuestClient, Player, opcode));
		constexpr char bind[] = "time-bind 0123456789abcdef";
		RequestChat(nullptr, 1, Peer, bind, sizeof(bind));
		Tick();
		const int before = g_bindings;
		g_requests[0].player = Player + 1;
		check("another player's native move runs", Move(GuestClient, Player, opcode));
		check("and binds nobody", g_bindings == before && g_admissions[0].peer == net::InvalidPeerHandle);
		g_requests[0].player = Player;
		check("the move that binds the guest also runs", Move(GuestClient, Player, opcode));
		check("the guest was bound", g_bindings == before + 1 && g_admissions[0].peer == Peer);
		GameLeft();
	}
}

auto Encode(const uint8_t* data, size_t size) -> std::string {
	static constexpr char Alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
	std::string out;
	uint32_t acc = 0;
	int bits = 0;
	for (size_t i = 0; i < size; ++i) {
		acc = (acc << 8) | data[i];
		for (bits += 8; bits >= 6; bits -= 6) out += Alphabet[(acc >> (bits - 6)) & 63];
	}
	if (bits) out += Alphabet[(acc << (6 - bits)) & 63];
	return out;
}

constexpr char GameToken[] = "game-token-00000001";

auto Signed(int64_t issued, const std::string& name = "Alpha", const std::string& join = "join-token-00000001") -> std::string {
	uint8_t secret[64], pub[32], seed[32], sig[64];
	std::memset(seed, 42, sizeof(seed));
	crypto_ed25519_key_pair(secret, pub, seed);
	const std::string body = "{\"badge\":\"member_2\",\"binding\":{\"game\":\"" + std::string(GameToken) +
	                         "\",\"player\":\"" + join + "\"},\"character\":\"" + name + "\",\"expires_at\":" +
	                         std::to_string(issued + 600) + ",\"issued_at\":" + std::to_string(issued) +
	                         ",\"looks\":[\"angelic_wings\"],\"title\":\"genesis_founder\",\"version\":1}";
	const std::string text = "pd2r-presentation-v1 test lan-test-1\n" + body;
	crypto_ed25519_sign(sig, secret, reinterpret_cast<const uint8_t*>(text.data()), text.size());
	return body.substr(0, body.size() - 1) + ",\"proof\":\"lan-test-1." + Encode(sig, sizeof(sig)) + "\"}";
}

auto WingsShown() -> bool {
	bool genesis = false, angelic = false, wings = false;
	GuestAura(TestGame(), TestUnit(1), GuestClient, genesis, angelic, wings);
	return wings && !genesis && !angelic;
}

// The guest's companion answers before the guest has moved: the offer must outlive the wait and be taken on that move.
void FirstPresentation() {
	const int64_t now = std::time(nullptr);
	Admit();
	g_testSession.Begin(g_epoch);
	OpenPresentation(g_epoch, GameToken, now + 3600);
	const auto text = Signed(now - 1);
	OfferPresentation(nullptr, 1, Peer, text.data(), static_cast<uint32_t>(text.size()));
	Tick();
	SetGuestAura(Token, 1, -1, pd2::persistence::BackChoice::Wings);
	check("an unbound peer's presentation waits", g_testSession.Waiting(Peer) && !WingsShown());
	constexpr char bind[] = "time-bind 0123456789abcdef";
	RequestChat(nullptr, 1, Peer, bind, sizeof(bind));
	Tick();
	Move(GuestClient, Player, 0x03);
	Tick();
	pd2::presentation::Relay relay {};
	check("the guest's first move accepts the waiting presentation",
	      !g_testSession.Waiting(Peer) && g_testSession.Records(&relay, 1, now) == 1 && relay.unitId == GuestUnit && relay.Text() == text);
	check("accepting it shows the look chosen earlier, with no new choice", WingsShown());
	GameLeft();
}

// The host's own player: named by its game client, checked and relayed as a guest's.
void HostPresentation() {
	const int64_t now = std::time(nullptr);
	char name[16];
	HostName(name);
	check("no game: no host name", !name[0]);
	pd2::persistence::HomeIdentity identity {};
	AfterSave(TestGame(), g_clients[0], TestUnit(0), Empty, identity);
	HostName(name);
	check("the host's client names its player", std::string_view(name) == "Hosty");
	OpenPresentation(g_epoch, GameToken, now + 3600);
	PresentHost(Signed(now - 1, "Alpha", "join-token-00000002"));
	pd2::presentation::Relay relay {};
	check("another character's text is refused", g_testSession.Records(&relay, 1, now) == 0);
	const auto text = Signed(now - 1, "Hosty", "join-token-00000003");
	PresentHost(text);
	check("the host's own is held for every peer", g_testSession.Records(&relay, 1, now) == 1 && relay.unitId == HostUnit && relay.Text() == text);
	GameLeft();
	HostName(name);
	check("the next game starts without it", !name[0] && g_testSession.Records(&relay, 1, now) == 0);
}

// A guest repeats its binding request until it moves; its own command keeps the peer's one waiting slot.
void RepeatedBinding() {
	constexpr char bind[] = "time-bind 0123456789abcdef", home[] = "set-home 3";
	const auto waiting = [] { return std::string_view(g_requests[0].text); };
	Admit();
	RequestChat(nullptr, 1, Peer, bind, sizeof(bind));
	const auto serial = g_requests[0].serial;
	RequestChat(nullptr, 1, Peer, bind, sizeof(bind));
	check("a repeat renews the wait", waiting() == bind && g_requests[0].serial != serial);
	RequestChat(nullptr, 1, Peer, home, sizeof(home));
	RequestChat(nullptr, 1, Peer, bind, sizeof(bind));
	check("a repeat leaves a waiting command alone", waiting() == home && g_requests[1].peer == net::InvalidPeerHandle);
	GameLeft();
	Tick();
}

void Grants() {
	Digest digest {5}, other {6};
	Ticket ticket {};
	pd2::persistence::HomeIdentity identity {};
	const auto grant = [&] {
		GameLeft();
		g_game = TestGame();
		auto& entry = g_admissions[0];
		entry.grant.token = Token;
		entry.grant.digest = digest;
		entry.client = GuestClient;
		entry.deadline = GetTickCount64() + Lifetime;
	};
	grant();
	check("a guest with its grant and save is admitted", BeforeSave(TestGame(), g_clients[1], &digest, ticket) && ticket == Token &&
	      AfterSave(TestGame(), g_clients[1], TestUnit(1), ticket, identity));
	check("the grant works once", !BeforeSave(TestGame(), g_clients[1], &digest, ticket));
	grant();
	check("a different save is refused", !BeforeSave(TestGame(), g_clients[1], &other, ticket));
	grant();
	check("an unreadable save is refused", !BeforeSave(TestGame(), g_clients[1], nullptr, ticket));
	grant();
	g_admissions[0] = {};
	check("a guest without a grant is refused", !BeforeSave(TestGame(), g_clients[1], &digest, ticket));
	grant();
	g_required = false;
	check("a configured host whose relay is off refuses guests", !BeforeSave(TestGame(), g_clients[1], &digest, ticket));
	g_required = true;
	GameLeft();
}

// A command that waits for the guest's move says so through the host, as the guest cannot show its own line (#3433).
void WaitingCommand() {
	using Chat = std::vector<std::string>;
	constexpr char bind[] = "time-bind 0123456789abcdef", noexp[] = "noexp", aura[] = "chat-display 5 021";
	const auto waiting = [] { return g_requests[0].peer == Peer ? std::string_view(g_requests[0].text) : std::string_view {}; };
	Tick();
	Admit();
	g_hostChat.clear();
	RequestChat(nullptr, 1, Peer, noexp, sizeof(noexp));
	Tick();
	check("an unbound guest's command waits unanswered: its peer names no client yet", g_hostChat.empty() && waiting() == noexp);
	Move(GuestClient, Player, 0x03);
	check("its move runs the command", g_hostChat == Chat {noexp} && waiting().empty());

	g_hostChat.clear();
	RequestChat(nullptr, 1, Peer, noexp, sizeof(noexp));
	Tick();
	check("a bound guest is told to move", g_hostChat == Chat {"chat-display 0"});
	check("and its command still waits for that move", waiting() == noexp);
	Move(GuestClient, Player, 0x03);
	check("the move then runs it, once", g_hostChat == Chat {"chat-display 0", noexp} && waiting().empty());

	g_hostChat.clear();
	RequestChat(nullptr, 1, Peer, aura, sizeof(aura));
	Tick();
	check("a bound guest's own reply is shown at once, without a move", g_hostChat == Chat {aura} && waiting().empty());

	g_hostChat.clear();
	RequestChat(nullptr, 1, Peer, bind, sizeof(bind));
	Tick();
	check("a repeated binding request stays silent", g_hostChat.empty());
	GameLeft();
	Tick();
}

// A guest's client sends displays by itself (its cosmetic choice, twice more after a change), and /played is one too: none
// of them may cost it a command that waits for its move.
void DisplayWhileWaiting() {
	using Chat = std::vector<std::string>;
	constexpr char noexp[] = "noexp", home[] = "set-home 3", played[] = "time-display 0 30", look[] = "aura-display 4";
	constexpr char bind[] = "time-bind 1";
	const auto held = [] {
		Chat texts;
		for (const auto& request : g_requests) if (request.peer != net::InvalidPeerHandle) texts.emplace_back(request.text);
		return texts;
	};
	const auto send = [](const auto& text) {
		RequestChat(nullptr, 1, Peer, text, sizeof(text));
		Tick();
	};
	Admit();
	send(noexp);
	send(look);
	check("an unbound guest's display does not replace its command", held() == Chat {noexp});
	g_hostChat.clear();
	Move(GuestClient, Player, 0x03);
	check("so its first move still runs the command", g_hostChat == Chat {noexp} && held().empty());

	send(noexp);
	g_hostChat.clear();
	send(look);
	send(played);
	check("a bound guest's displays show at once", g_hostChat == Chat {look, played});
	check("and leave its command waiting", held() == Chat {noexp});
	g_hostChat.clear();
	Move(GuestClient, Player, 0x03);
	check("until the move runs it", g_hostChat == Chat {noexp} && held().empty());

	send(noexp);
	send(home);
	check("a newer command still replaces an older one", held() == Chat {home});
	GameLeft();
	Tick();

	Admit();
	send(look);
	check("an unbound guest's display alone still waits for its move", held() == Chat {look});
	GameLeft();
	Tick();

	Admit();
	send(bind);
	send(look);
	check("a display takes the place of a binding request, which the guest repeats", held() == Chat {look});
	send(bind);
	check("and the repeated request leaves it waiting", held() == Chat {look});
	g_hostChat.clear();
	Move(GuestClient, Player, 0x03);
	check("so the guest's first move shows it", g_hostChat == Chat {look} && held().empty());
	GameLeft();
	Tick();
}

}  // namespace

// The parts of core-rules this file calls.
namespace pd2::presentation::link {
void Start() noexcept {}
void Stop() noexcept {}
auto Session() noexcept -> HostSession& { return g_testSession; }
void OpenGame(uint64_t) noexcept {}
void CloseGame(const char*) noexcept {}
}  // namespace pd2::presentation::link
auto LanChatHostAvailable() noexcept -> bool { return g_chat; }
auto SocketChatAvailable() noexcept -> bool { return g_channelUp; }
void NotifyGuestTimeBinding(void*, bool) noexcept { ++g_bindings; }
void QueueBoundHostChat(const D2RL::PluginContext*, uint32_t, uint32_t, const pd2::lan::Ticket&,
                        const pd2::persistence::HomeIdentity&, const char* text, uint32_t size) noexcept {
	g_hostChat.emplace_back(text, size - 1);
}

int main() {
	Functions();
	Services();
	Setup();
	Movement();
	FirstPresentation();
	HostPresentation();
	RepeatedBinding();
	Grants();
	WaitingCommand();
	DisplayWhileWaiting();
	std::printf("%d failure(s)\n", failures);
	return failures != 0;
}
