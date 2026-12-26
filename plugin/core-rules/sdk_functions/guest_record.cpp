// The transport of guest_record.h, on core-rules' private channel 3 (1 is socket_rules.cpp, 2 stack_split_network.cpp).
//
// Guest (client update callback, twice a second): in a game this process joined, it connects the channel and sends each
// feature's record until the host has answered it, for at most GiveUpMs. Host (host frame callback, five times a second):
// it names the sender from its connection (getPeerPlayer), asks the feature once per player, answers, and then once a
// second sends the feature's current record if the guest does not have those bytes.
//
// Hostile messages: a message is used only with a known kind and the exact size its header names, one waits per
// connection and kind, no message names a player, and a player unit has one verdict per kind for as long as it is in the
// game, so a record sent again, on the same connection or on a new one, is answered and never used twice.
#include "guest_record.h"

#include "log.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>

namespace pd2rx::guest_record {
namespace {

namespace net = D2RL::Network;
namespace life = D2RL::Lifecycle;
namespace th = D2RL::Threads;

constexpr uint16_t ChannelId = 3;
constexpr uint64_t Token = 0x5044325831333336ULL;  // PD2X1336
constexpr uint16_t Join = 1, Verdict = 2, Update = 3;
constexpr uint32_t GuestEveryMs = 500, GiveUpMs = 60'000, RetryEveryMs = 2'000;
constexpr uint32_t HostEveryFrames = 5, CurrentEveryFrames = 25;
constexpr uint32_t NoPlayer = life::InvalidUnitId;
constexpr uint32_t MaxLines = 32;

struct Header {
	uint16_t kind;
	uint16_t version;
	uint32_t size;  // of the bytes after the header
};
static_assert(sizeof(Header) == 8 && sizeof(Header) + MaxSize == net::MaxPayloadSize);

struct Message {
	Header header;
	uint8_t bytes[MaxSize];
};
struct VerdictMessage {
	Header header;  // size: Answer, then the reason without its zero
	uint8_t answer;
	char why[WhySize];
};

const D2RL::PluginContext* g_context = nullptr;
const D2RL::NetworkService* g_network = nullptr;
const D2RL::UnitService* g_units = nullptr;
net::ChannelHandle g_channel = net::InvalidChannelHandle;
std::array<Feature, 4> g_features {};
size_t g_count = 0;  // written while the plugin loads only
std::atomic<uint32_t> g_lines {0};
std::atomic<bool> g_malformedTold {false};

auto Line() noexcept -> bool {
	return g_lines.fetch_add(1, std::memory_order_relaxed) < MaxLines;
}

auto Find(uint16_t kind) noexcept -> size_t {
	size_t i = 0;
	while (i < g_count && static_cast<uint16_t>(g_features[i].kind) != kind) {
		++i;
	}
	return i;
}

// The header of a well-formed message of ours; false for any other bytes
auto Read(const void* data, uint32_t size, Header* header, size_t* feature) noexcept -> bool {
	if (data != nullptr && size >= sizeof(Header) && size <= net::MaxPayloadSize) {
		std::memcpy(header, data, sizeof(Header));
		*feature = Find(header->kind);
		if (*feature < g_count && header->size == size - sizeof(Header)) {
			return true;
		}
	}
	if (!g_malformedTold.exchange(true)) {
		plog::Warn("guest record: a malformed message (%u bytes) was dropped; later ones write no line", size);
	}
	return false;
}

auto Bytes(const void* data) noexcept -> const uint8_t* {
	return static_cast<const uint8_t*>(data) + sizeof(Header);
}

// --- Host ---

enum class State : uint8_t { Free, Waiting, Answered };

struct Link {
	std::atomic<State> state {State::Free};
	std::atomic<bool> tell {false};  // the verdict is to be sent
	Answer answer = Answer::NotYet;
	bool sent = false;    // a current record went out on this link
	bool resend = false;  // the guest may lack the current record, whatever `data` says
	size_t feature = 0;
	net::PeerHandle peer = net::InvalidPeerHandle;
	uint32_t player = NoPlayer;
	char why[WhySize] {};
	uint16_t version = 0;
	uint32_t size = 0;
	uint8_t data[MaxSize] {};  // waiting: the guest's record; answered: the record the guest has
};

// The message callback fills a free link, then makes it Waiting; from there on only the game thread changes it, `tell`
// apart. The lock keeps two message callbacks, and a link being freed, apart. No feature callback or send runs under it.
std::mutex g_lock;
std::array<Link, 32> g_links {};  // 7 guests with 4 features, and room for reconnects
uint32_t g_used = 0;             // links not free, under the lock
std::atomic<bool> g_any {false};
uint64_t g_generation = 0;       // game thread
uint32_t g_frames = 0;           // game thread
Message g_out {};                // game thread

void Free(Link& link) noexcept {
	const std::lock_guard lock(g_lock);
	if (link.state != State::Free) {
		link.state = State::Free;
		g_any.store(--g_used != 0, std::memory_order_release);
	}
}

void OnHostMessage(const D2RL::PluginContext*, net::ChannelHandle channel, net::PeerHandle peer, uint16_t id, const void* data,
                   uint32_t size, void*) noexcept {
	Header header {};
	size_t feature = 0;
	if (channel != g_channel || peer == net::InvalidPeerHandle || id != Join || !Read(data, size, &header, &feature)) {
		return;
	}
	const std::lock_guard lock(g_lock);
	Link* open = nullptr;
	for (auto& link : g_links) {
		if (link.state == State::Free) {
			open = open == nullptr ? &link : open;
		} else if (link.peer == peer && link.feature == feature) {
			link.tell = true;  // answered: say it again; waiting: its first record is the one that counts
			return;
		}
	}
	if (open == nullptr) {
		return;  // the guest asks again
	}
	open->answer = Answer::NotYet;
	open->tell = true;
	open->sent = false;
	open->resend = false;
	open->feature = feature;
	open->peer = peer;
	open->player = NoPlayer;
	open->why[0] = '\0';
	open->version = header.version;
	open->size = header.size;
	std::memcpy(open->data, Bytes(data), header.size);
	open->state = State::Waiting;
	++g_used;
	g_any.store(true, std::memory_order_release);
}

auto PlayerOf(net::PeerHandle peer) noexcept -> uint32_t {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::UnitHandle unit {};
	D2RL::Units::UnitInfo info {.structSize = D2RL::Units::UnitInfoSize};
	if (g_network->getPeerPlayer(g_context, g_channel, peer, &player) != net::Result::Success || player == D2RL::InvalidPlayerHandle ||
	    g_units->handleFromPlayer(g_context, player, &unit) != D2RL::Units::Result::Success ||
	    g_units->getUnitInfo(g_context, unit, &info) != D2RL::Units::Result::Success) {
		return NoPlayer;
	}
	return info.identity.id;
}

// The first record of a player: the feature's verdict. Anything else about that player and kind goes to its first link.
void Decide(Link& link) noexcept {
	const Feature& feature = g_features[link.feature];
	const uint32_t player = PlayerOf(link.peer);
	if (player == NoPlayer) {
		Free(link);  // not in the game yet, or gone: the guest sends it again
		return;
	}
	for (auto& known : g_links) {
		if (&known != &link && known.state == State::Answered && known.feature == link.feature && known.player == player) {
			{
				const std::lock_guard lock(g_lock);
				known.peer = link.peer;  // the same player on a new connection
				known.tell = true;
			}
			known.resend = known.resend || known.sent || known.answer == Answer::Taken;
			Free(link);
			return;
		}
	}
	char why[WhySize] {};
	Answer answer = Answer::Refused;
	if (link.version != feature.version) {
		std::snprintf(why, sizeof(why), "record version %u, this host reads %u", link.version, feature.version);
	} else {
		answer = feature.joined(player, link.data, link.size, why);
	}
	if (answer == Answer::NotYet) {
		Free(link);
		return;
	}
	if (Line()) {
		if (answer == Answer::Taken) {
			plog::Info("guest record: %s record of player %u taken (%u bytes)", feature.name, player, link.size);
		} else {
			plog::Warn("guest record: %s record of player %u refused: %s; nothing changed", feature.name, player, why);
		}
	}
	// A refused record stays on the guest's machine until the player's own changes in this game
	uint32_t size = link.size;
	if (answer == Answer::Refused && !(feature.current(player, link.data, MaxSize, &size) && size <= MaxSize)) {
		size = 0;
	}
	link.size = size;
	link.player = player;
	link.answer = answer;
	std::memcpy(link.why, why, sizeof(why));
	link.state = State::Answered;
}

void Tell(Link& link) noexcept {
	VerdictMessage message {};
	const Feature& feature = g_features[link.feature];
	const size_t length = strnlen(link.why, WhySize - 1);
	message.header = {static_cast<uint16_t>(feature.kind), feature.version, static_cast<uint32_t>(1 + length)};
	message.answer = static_cast<uint8_t>(link.answer);
	std::memcpy(message.why, link.why, length);
	link.tell = g_network->sendToClient(g_context, g_channel, link.peer, Verdict, &message,
	                                    static_cast<uint32_t>(sizeof(Header) + 1 + length)) != net::Result::Success;
}

// Sends the record as it is now, unless the guest has those bytes
void SendCurrent(Link& link) noexcept {
	const Feature& feature = g_features[link.feature];
	uint32_t size = 0;
	if (link.tell || !feature.current(link.player, g_out.bytes, MaxSize, &size) || size > MaxSize ||
	    (!link.resend && size == link.size && std::memcmp(g_out.bytes, link.data, size) == 0)) {
		return;
	}
	g_out.header = {static_cast<uint16_t>(feature.kind), feature.version, size};
	if (g_network->sendToClient(g_context, g_channel, link.peer, Update, &g_out, static_cast<uint32_t>(sizeof(Header) + size)) ==
	    net::Result::Success) {
		std::memcpy(link.data, g_out.bytes, size);
		link.size = size;
		link.resend = false;
		link.sent = true;
	}  // else the next second tries again
}

void OnHostFrame(const D2RL::PluginContext*, const th::HostFrameEvent* event, void*) noexcept {
	if (!g_any.load(std::memory_order_acquire)) {
		return;
	}
	if (event->generation != g_generation) {
		g_generation = event->generation;
		for (auto& link : g_links) {
			if (link.state == State::Answered) {
				Free(link);
			}
		}
	}
	g_frames += event->framesSinceLast;
	const bool current = g_frames >= CurrentEveryFrames;
	g_frames = current ? 0 : g_frames;
	for (auto& link : g_links) {
		if (link.state == State::Waiting) {
			Decide(link);
		}
		if (link.state == State::Answered && link.tell) {
			Tell(link);
		}
		if (current && link.state == State::Answered) {
			SendCurrent(link);
		}
	}
}

// Before the game saves and removes the player: one last record, then nothing more is known of it
void OnPlayerLeaving(const D2RL::PluginContext*, const life::HostPlayerEvent* event, void*) noexcept {
	D2RL::Units::UnitInfo info {.structSize = D2RL::Units::UnitInfoSize};
	if (!g_any.load(std::memory_order_acquire) || (event->flags & life::HostPlayerLocal) != 0 ||
	    g_units->getUnitInfo(g_context, event->unit, &info) != D2RL::Units::Result::Success) {
		return;
	}
	for (auto& link : g_links) {
		if (link.state == State::Answered && link.player == info.identity.id) {
			SendCurrent(link);
			g_features[link.feature].left(link.player);
			Free(link);
		}
	}
}

// --- Guest ---

// Written by the UI thread; the message callback reads them on the thread the loader calls it from
std::mutex g_guestLock;
struct Guest {
	uint64_t generation = 0;
	bool on = false;
	uint32_t waited = 0;
	std::array<bool, 4> answered {};
	char character[D2RL::Units::MaxPlayerNameBytes] {};
};
Guest g_guest;
Message g_mine {};  // UI thread

// The host's records that this machine could not keep yet (a file in use, a full disk): the host counts a record it sent as
// kept, so the guest itself tries again until one is kept or a newer one replaces it.
struct Unkept {
	bool on = false;
	char character[D2RL::Units::MaxPlayerNameBytes] {};
	uint32_t size = 0;
	uint8_t bytes[MaxSize] {};
};
std::mutex g_storeLock;  // stores run one at a time, in the order the records came
std::array<Unkept, 4> g_unkept {};
std::atomic<bool> g_anyUnkept {false};
uint32_t g_sinceRetry = 0;  // UI thread

void Store(size_t index, const char (&character)[D2RL::Units::MaxPlayerNameBytes], const uint8_t* bytes, uint32_t size) noexcept {
	const Feature& feature = g_features[index];
	const std::lock_guard lock(g_storeLock);
	Unkept& unkept = g_unkept[index];
	unkept.on = !feature.store(character, bytes, size);
	if (unkept.on) {
		std::memcpy(unkept.character, character, sizeof(character));
		std::memcpy(unkept.bytes, bytes, size);
		unkept.size = size;
		g_anyUnkept = true;
		if (Line()) {
			plog::Warn("guest record: the host's %s record (%u bytes) was not kept; trying again", feature.name, size);
		}
	}
}

// Also in the menu: the last record comes as the character leaves
void RetryStores(uint32_t elapsedMs) noexcept {
	g_sinceRetry += elapsedMs;
	if (!g_anyUnkept || g_sinceRetry < RetryEveryMs) {
		return;
	}
	g_sinceRetry = 0;
	const std::lock_guard lock(g_storeLock);
	bool any = false;
	for (size_t i = 0; i < g_count; ++i) {
		Unkept& unkept = g_unkept[i];
		unkept.on = unkept.on && !g_features[i].store(unkept.character, unkept.bytes, unkept.size);
		any = any || unkept.on;
	}
	g_anyUnkept = any;
}

void Ready(uint64_t generation) noexcept {
	D2RL::Units::SessionInfo session {.structSize = D2RL::Units::SessionInfoSize};
	D2RL::Units::PlayerInfo player {.structSize = D2RL::Units::PlayerInfoSize};
	D2RL::UnitHandle unit {};
	if (g_units->getSessionInfo(g_context, &session) != D2RL::Units::Result::Success) {
		return;  // asked again
	}
	const bool guest = session.role == D2RL::Units::SessionRole::MultiplayerClient;
	if (guest && (g_units->getLocalPlayer(g_context, &unit) != D2RL::Units::Result::Success ||
	              g_units->getPlayerInfo(g_context, unit, &player) != D2RL::Units::Result::Success || player.name[0] == '\0')) {
		return;
	}
	const std::lock_guard lock(g_guestLock);
	g_guest = {.generation = generation, .on = guest};
	std::memcpy(g_guest.character, player.name, sizeof(player.name));
	g_guest.character[sizeof(player.name) - 1] = '\0';
}

void OnClientUpdate(const D2RL::PluginContext*, const th::ClientUpdateEvent* event, void*) noexcept {
	RetryStores(event->elapsedMs);
	if ((event->flags & th::ClientUpdateLocalPlayerReady) == 0) {
		return;
	}
	if (event->generation != g_guest.generation) {
		Ready(event->generation);
	}
	if (!g_guest.on || g_guest.generation != event->generation) {
		return;
	}
	std::array<bool, 4> answered {};
	uint32_t waited = 0;
	{
		const std::lock_guard lock(g_guestLock);
		answered = g_guest.answered;
		if (g_guest.waited >= GiveUpMs || std::all_of(answered.begin(), answered.begin() + g_count, [](bool is) { return is; })) {
			return;
		}
		waited = g_guest.waited += event->elapsedMs;
	}
	if (waited >= GiveUpMs) {
		plog::Warn("guest record: a record got no answer from the host or could not be read; it stays as it is");
		for (size_t i = 0; i < g_count; ++i) {
			if (!answered[i] && g_features[i].unanswered != nullptr) {
				g_features[i].unanswered(nullptr);
			}
		}
		return;
	}
	net::ChannelInfo info {.structSize = net::ChannelInfoSize};
	if (g_network->getChannelInfo(g_context, g_channel, &info) != net::Result::Success) {
		return;
	}
	if (info.connectionState != net::ConnectionState::Connected) {
		if (info.connectionState != net::ConnectionState::Connecting) {
			(void)g_network->connectToHost(g_context, g_channel);
		}
		return;
	}
	for (size_t i = 0; i < g_count; ++i) {
		if (!answered[i]) {
			const Feature& feature = g_features[i];
			const uint32_t loaded = feature.load(g_guest.character, g_mine.bytes, MaxSize);
			if (loaded == NotNow) {
				continue;
			}
			const uint32_t size = std::min(loaded, MaxSize);
			g_mine.header = {static_cast<uint16_t>(feature.kind), feature.version, size};
			(void)g_network->sendToHost(g_context, g_channel, Join, &g_mine, static_cast<uint32_t>(sizeof(Header) + size));
		}
	}
}

void OnVerdict(const Feature& feature, size_t index, const uint8_t* bytes, uint32_t size) noexcept {
	if (size < 1 || size > WhySize || bytes[0] > static_cast<uint8_t>(Answer::Refused)) {
		return;
	}
	{
		const std::lock_guard lock(g_guestLock);
		if (g_guest.answered[index]) {
			return;
		}
		g_guest.answered[index] = true;
	}
	if (bytes[0] == static_cast<uint8_t>(Answer::Taken)) {
		if (Line()) {
			plog::Info("guest record: the host took this character's %s record", feature.name);
		}
		return;
	}
	char why[WhySize] {};
	for (uint32_t i = 1; i < size; ++i) {
		why[i - 1] = bytes[i] >= 0x20 && bytes[i] < 0x7f ? static_cast<char>(bytes[i]) : '?';
	}
	if (Line()) {
		plog::Warn("guest record: the host refused this character's %s record: %s; the record stays", feature.name, why);
	}
	if (feature.unanswered != nullptr) {
		feature.unanswered(why);
	}
}

void OnClientMessage(const D2RL::PluginContext*, net::ChannelHandle channel, uint16_t id, const void* data, uint32_t size,
                     void*) noexcept {
	Header header {};
	size_t index = 0;
	if (channel != g_channel || (id != Verdict && id != Update) || !Read(data, size, &header, &index)) {
		return;
	}
	const Feature& feature = g_features[index];
	char character[sizeof(g_guest.character)];
	bool answered = false;
	{
		const std::lock_guard lock(g_guestLock);
		if (!g_guest.on) {
			return;
		}
		answered = g_guest.answered[index];
		std::memcpy(character, g_guest.character, sizeof(character));
	}
	if (id == Verdict) {
		OnVerdict(feature, index, Bytes(data), header.size);
	} else if (answered && header.version == feature.version) {
		Store(index, character, Bytes(data), header.size);
	}
}

// A connection that closes in the middle of a game is opened again; the host then sends the current records
void OnConnection(const D2RL::PluginContext*, const net::ConnectionEvent* event, void*) noexcept {
	if (event->channel == g_channel && event->state == net::ConnectionState::Disconnected) {
		const std::lock_guard lock(g_guestLock);
		g_guest.answered = {};
		g_guest.waited = 0;
	}
}

template <class Service>
auto Query(const Service** service, bool (*has)(const Service*, uint32_t), uint32_t end) noexcept -> bool {
	return g_context->QueryService(service) == D2RL::ServiceQueryResult::Success && has(*service, end);
}

auto Start() noexcept -> const char* {
	const D2RL::ThreadService* threads = nullptr;
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (!Query(&g_network, D2RL::HasNetworkServiceField, D2RL::NetworkServiceRequiredSize)) {
		return "network service";
	}
	if (!Query(&g_units, D2RL::HasUnitServiceField, D2RL::UnitServiceGetSessionInfoFieldEnd)) {
		return "unit service";
	}
	if (!Query(&threads, D2RL::HasThreadServiceField, D2RL::ThreadServiceRegisterClientUpdateCallbackFieldEnd)) {
		return "thread service";
	}
	if (!Query(&lifecycle, D2RL::HasLifecycleServiceField, D2RL::LifecycleServiceRegisterHostPlayerListenerFieldEnd)) {
		return "lifecycle service";
	}
	const net::ChannelRegistration channel {.structSize = net::ChannelRegistrationSize, .localChannelId = ChannelId,
	                                        .compatibilityToken = Token, .hostMessage = OnHostMessage,
	                                        .clientMessage = OnClientMessage, .connectionState = OnConnection};
	const th::HostFrameCallbackRegistration frame {
		.structSize = th::HostFrameCallbackRegistrationSize, .everyFrames = HostEveryFrames, .callback = OnHostFrame};
	const th::ClientUpdateCallbackRegistration update {
		.structSize = th::ClientUpdateCallbackRegistrationSize, .minIntervalMs = GuestEveryMs, .callback = OnClientUpdate};
	const life::HostPlayerListener leaving {.structSize = life::HostPlayerListenerSize,
	                                        .events = life::HostEventBit(life::HostEventKind::PlayerLeaving), .callback = OnPlayerLeaving};
	th::CallbackHandle callback = th::InvalidCallbackHandle;
	life::ListenerHandle listener = life::InvalidHandle;
	// The channel is last: without it no message comes and the callbacks do nothing
	if (threads->registerHostFrameCallback(g_context, &frame, &callback) != th::Result::Success ||
	    lifecycle->registerHostPlayerListener(g_context, &leaving, &listener) != life::Result::Success ||
	    g_network->registerChannel(g_context, &channel, &g_channel) != net::Result::Success) {
		return "host callbacks or channel";
	}
	return threads->registerClientUpdateCallback(g_context, &update, &callback) == th::Result::Success ? nullptr : "client callback";
}

}  // namespace

auto Register(const D2RL::PluginContext* context, const Feature& feature) noexcept -> const char* {
	if (feature.name == nullptr || feature.load == nullptr || feature.store == nullptr || feature.joined == nullptr ||
	    feature.current == nullptr || feature.left == nullptr) {
		return "incomplete feature";
	}
	if (g_count == g_features.size() || Find(static_cast<uint16_t>(feature.kind)) < g_count) {
		return "no room, or this kind is already registered";
	}
	static const char* const why = [context] {
		g_context = context;
		return Start();
	}();
	if (why != nullptr) {
		return why;
	}
	g_features[g_count++] = feature;
	return nullptr;
}

}  // namespace pd2rx::guest_record
