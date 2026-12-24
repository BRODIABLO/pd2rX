// The host's side of a TCP/IP guest (lan_identity.cpp) on a simulated game image and SDK. The relay starts on any D2RCore
// build that has every function it uses, and stays off naming the first one that is missing or ambiguous (Diablo #1412).
// The walk and run wrapper lets the native handler move the player (PD2R #3566), and admission still needs a relay grant.
#define NOMINMAX
#include <winsock2.h>  // before the windows.h below
#include <iphlpapi.h>

#include "../core-rules/lan_identity.cpp"

#include <cstdio>
#include <string>

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "advapi32.lib")

namespace {

using namespace pd2::lan;

int failures = 0;
void check(const char* label, bool ok) {
	std::printf("%s %s\n", ok ? "ok  " : "FAIL", label);
	failures += !ok;
}

bool g_chat = true, g_channelUp = true;
int g_bindings = 0;

constexpr uint16_t GameId = 1;
constexpr uint32_t GuestClient = 1, GuestUnit = 7;
constexpr net::PeerHandle Peer = 21;
constexpr D2RL::PlayerHandle Player = 31;
constexpr Ticket Token {1};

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

alignas(8) uint8_t g_gameBytes[0x400], g_clients[2][0x700], g_units[2][0x400];
template <class T> void Put(void* base, size_t at, T value) { std::memcpy(static_cast<uint8_t*>(base) + at, &value, sizeof(value)); }
auto TestGame() -> Game* { return reinterpret_cast<Game*>(g_gameBytes); }
auto TestUnit(int k) -> Unit* { return reinterpret_cast<Unit*>(g_units[k]); }
void Resolved(sigscan::Entry& entry, const void* function) {
	entry.state = sigscan::State::Ok;
	entry.address = reinterpret_cast<uint64_t>(function);
}
auto GameKeyOf(uint16_t id) noexcept -> uint64_t { return id == GameId ? 99 : 0; }
auto GameOf(uint64_t key) noexcept -> Game* { return key == 99 ? TestGame() : nullptr; }
auto UnitOf(void* client, int32_t) noexcept -> Unit* { return TestUnit(client == g_clients[1]); }

void Setup() {
	Resolved(d2r::sig::GameKey, reinterpret_cast<const void*>(GameKeyOf));
	Resolved(d2r::sig::GameById, reinterpret_cast<const void*>(GameOf));
	Resolved(d2r::sig::ClientUnit, reinterpret_cast<const void*>(UnitOf));
	Put(g_gameBytes, d2r::rva::GameIdField, GameId);
	Put(g_gameBytes, d2r::rva::GameClients, static_cast<void*>(g_clients[0]));
	Put(g_clients[0], d2r::rva::ClientNext, static_cast<void*>(g_clients[1]));
	Put(g_clients[1], 0, GuestClient);
	Put(g_units[1], d2r::rva::UnitIdField, GuestUnit);
	g_network = &g_testNetwork;
	g_threads = &g_testThreads;
	g_requested = g_required = true;
}

int g_calls = 0;
bool g_unlocked = false;
// One move through the wrapper as the SDK runs it: PassThrough without callNext would drop the move.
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
		++g_calls;
		std::thread([] {
			std::unique_lock lock(g_lock, std::try_to_lock);
			g_unlocked = lock.owns_lock();
		}).join();
		return 4;
	};
	g_calls = 0;
	g_unlocked = false;
	return OnNative(nullptr, &request, nullptr) == net::ClientCommandOutcome::PassThrough && g_calls == 1 && g_unlocked;
}

void Movement() {
	for (const uint32_t opcode : {0x01u, 0x03u}) {
		check("no game: the native move runs once", Move(GuestClient, Player, opcode));
		g_game = TestGame();
		auto& entry = g_admissions[0];
		entry = {};
		entry.grant.token = Token;
		entry.client = GuestClient;
		entry.consumed = true;
		entry.unit = TestUnit(1);
		entry.unitId = GuestUnit;
		check("the host's own move runs once", Move(0, 30, opcode));
		constexpr char bind[] = "time-bind 0123456789abcdef";
		RequestChat(nullptr, 1, Peer, bind, sizeof(bind));
		g_requests[0].player = Player + 1;
		const int before = g_bindings;
		check("another player's move runs once", Move(GuestClient, Player, opcode));
		check("and binds nobody", g_bindings == before && entry.peer == net::InvalidPeerHandle);
		g_requests[0].player = Player;
		check("the guest's binding move runs once", Move(GuestClient, Player, opcode));
		check("and binds the guest", g_bindings == before + 1 && entry.peer == Peer);
		GameLeft();
	}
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

}  // namespace

// The parts of core-rules this file calls.
auto LanChatHostAvailable() noexcept -> bool { return g_chat; }
auto SocketChatAvailable() noexcept -> bool { return g_channelUp; }
void NotifyGuestTimeBinding(void*, bool) noexcept { ++g_bindings; }
void QueueBoundHostChat(const D2RL::PluginContext*, uint32_t, uint32_t, const pd2::lan::Ticket&,
                        const pd2::persistence::HomeIdentity&, const char*, uint32_t) noexcept {}

int main() {
	Functions();
	Services();
	Setup();
	Movement();
	Grants();
	std::printf("%d failure(s)\n", failures);
	return failures != 0;
}
