// Host: at a guest's join (sdk_functions/guest_record.h, which ties the message to the player its connection plays) it moves
// the guest to its home act's town and opens an entry in memory. Kills and deaths count into the entry (lan_progress.cpp), and
// guest_record sends the entry's report back at most once a second and a last time while the player leaves.
//
// Guest: the first report binds the session to this machine's own character (character.h). Reports go to the profile's
// writer as totals of one session; /set-home is saved here once the host has said that the act is reached.
//
// The home act comes after the first placement: no message of a plugin reaches the host before it (docs/research/
// multiplayer/lan-character-identity-2802.md). So the guest appears in its save's town first and is then moved.
#include "guest_progress.h"

#include "../character_time.h"
#include "../chat_commands.h"
#include "../cosmetics/portal.h"
#include "../lan_identity.h"
#include "../sdk_functions/guest_record.h"
#include "../socket_rules.h"
#include "character.h"
#include "cosmetic_aura.h"
#include "host_game.h"
#include "log.h"
#include "progress.h"
#include "set_home.h"

#include <D2RLPlugin/chat_commands.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>
#include <D2RLPlugin/world.h>

#include <windows.h>
#include <bcrypt.h>

#include <atomic>
#include <cstdio>
#include <mutex>
#include <new>
#include <utility>

namespace pd2::guest_progress {
namespace {

namespace record = pd2rx::guest_record;
namespace net = D2RL::Network;
namespace units = D2RL::Units;
using d2r::Game;
using d2r::Unit;

constexpr uint32_t Towns[] = {1, 40, 75, 103, 109};
constexpr uint32_t MaxPlaceTries = 20;    // about ten seconds: the guest asks twice a second
constexpr uint32_t NamesBeforeTold = 4;   // two seconds
constexpr uint64_t HomeAnswerMs = 10'000;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::NetworkService* g_network = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::WorldService* g_world = nullptr;
const D2RL::ChatCommandService* g_chat = nullptr;
const char* g_off = nullptr;  // written while the plugin loads only

// --- Host ---

Guests g_guests;             // game thread
uint32_t g_placing = 0xffffffffu, g_placeTries = 0;  // game thread

struct Message {
	uint64_t channel;
	uint64_t peer;
	uint32_t size;  // 0: free
	char text[64];
};
std::mutex g_messageLock;
std::array<Message, 32> g_messages {};
constexpr size_t MaxPerPeer = 4;

auto HandleOf(uint32_t unit, D2RL::UnitHandle* handle, units::UnitInfo* info) noexcept -> bool {
	const D2RL::Lifecycle::UnitIdentity identity {.type = D2RL::Lifecycle::UnitType::Player, .id = unit,
	                                              .classId = D2RL::Lifecycle::InvalidUnitId};
	*info = {.structSize = units::UnitInfoSize};
	return g_units->handleFromIdentity(g_context, &identity, handle) == units::Result::Success &&
	       g_units->getUnitInfo(g_context, *handle, info) == units::Result::Success;
}

auto NativePlayer(Game* game, uint32_t unit) noexcept -> Unit* {
	const auto getUnit = d2r::Engine<Unit* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit);
	auto* client = d2r::At<void*>(game, d2r::rva::GameClients);
	for (unsigned i = 0; client != nullptr && i < 16; ++i, client = d2r::At<void*>(client, d2r::rva::ClientNext)) {
		auto* player = getUnit(client, 0);
		if (player != nullptr && d2r::At<uint32_t>(player, 0) == 0 && d2r::At<uint32_t>(player, d2r::rva::UnitIdField) == unit)
			return d2r::At<uint32_t>(client, 0) != 0 ? player : nullptr;  // never the host's own player
	}
	return nullptr;
}

enum class Placed { Yes, No, Later };

// Moves a guest that has just appeared in a town to its home act's town. The act is the guest's word, so the character's
// quests decide here, as for a home saved on this machine.
auto Place(Game* game, Unit* player, uint32_t unit, int act, const char** why) noexcept -> Placed {
	D2RL::UnitHandle handle {};
	units::UnitInfo info {};
	*why = "no home act";
	if (act == 0) return Placed::No;
	*why = "the act is not reached";
	if (ValidateHomeCommand(game, player, act) != nullptr) return Placed::No;
	*why = "the player is no longer in a town";
	if (!HandleOf(unit, &handle, &info) || (info.flags & units::UnitInTown) == 0) return Placed::No;
	*why = "already in that town";
	if (info.act == static_cast<uint32_t>(act - 1)) return Placed::Yes;
	*why = "moved to its town";
	const auto result = g_world->movePlayerToLevel(g_context, handle, Towns[act - 1], nullptr);
	if (result == D2RL::World::Result::Success) return Placed::Yes;
	*why = "the game refused the move";
	return result == D2RL::World::Result::Busy ? Placed::Later : Placed::No;
}

auto Joined(uint32_t unit, const void* data, uint32_t size, char (&why)[record::WhySize]) noexcept -> record::Answer {
	// The relay keeps a verified guest's progress: this record is taken and never answered with a report
	if (lan::ProgressAvailable()) return record::Answer::Taken;
	const auto claim = ParseClaim(data, size);
	if (!claim) {
		std::snprintf(why, sizeof(why), "not a progress record");
		return record::Answer::Refused;
	}
	const auto host = d2r::FindHostGame();
	auto* player = host.game != nullptr ? NativePlayer(host.game, unit) : nullptr;
	if (player == nullptr) return record::Answer::NotYet;
	const char* placed = nullptr;
	if (g_placing != unit) g_placing = unit, g_placeTries = 0;
	if (Place(host.game, player, unit, claim->home, &placed) == Placed::Later && ++g_placeTries < MaxPlaceTries)
		return record::Answer::NotYet;
	g_placing = 0xffffffffu;
	ProgressSession session {};
	if (BCryptGenRandom(nullptr, session.data(), static_cast<ULONG>(session.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0 ||
	    g_guests.Join(host.key, unit, session, GetTickCount64()) == nullptr) {
		std::snprintf(why, sizeof(why), "no room for another guest");
		return record::Answer::Refused;
	}
	plog::Info("guest progress: player %u joined, home act %u: %s", unit, claim->home, placed);
	return record::Answer::Taken;
}

auto Current(uint32_t unit, void* out, uint32_t capacity, uint32_t* size) noexcept -> bool {
	auto* entry = g_guests.Find(d2r::FindHostGame().key, unit);
	if (entry == nullptr || capacity < sizeof(Report)) return false;
	Guests::Time(*entry, GetTickCount64());
	std::memcpy(out, &entry->report, sizeof(Report));
	*size = sizeof(Report);
	return true;
}

void Left(uint32_t unit) noexcept { g_guests.Forget(unit); }

// The player a connection plays now, never one a message names
auto PlayerOf(uint64_t channel, uint64_t peer, uint32_t* unit) noexcept -> bool {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::UnitHandle handle {};
	units::UnitInfo info {.structSize = units::UnitInfoSize};
	if (g_network->getPeerPlayer(g_context, channel, peer, &player) != net::Result::Success || player == D2RL::InvalidPlayerHandle ||
	    g_units->handleFromPlayer(g_context, player, &handle) != units::Result::Success ||
	    g_units->getUnitInfo(g_context, handle, &info) != units::Result::Success) return false;
	*unit = info.identity.id;
	return true;
}

void RunMessages(const D2RL::PluginContext*, void*) noexcept {
	std::array<Message, 32> messages;
	{
		const std::lock_guard lock(g_messageLock);
		messages = g_messages;
		for (auto& message : g_messages) message.size = 0;
	}
	const auto host = d2r::FindHostGame();
	if (host.game == nullptr) return;
	for (const auto& message : messages) {
		uint32_t unit = 0;
		if (message.size == 0 || !PlayerOf(message.channel, message.peer, &unit)) continue;  // it left meanwhile
		auto* entry = g_guests.Find(host.key, unit);
		auto* player = entry != nullptr ? NativePlayer(host.game, unit) : nullptr;
		if (player == nullptr) continue;
		constexpr char Home[] = "set-home ";
		if (_strnicmp(message.text, Home, sizeof(Home) - 1) == 0) {
			const int act = sethome::ParseAct(message.text + sizeof(Home) - 1);
			if (act != sethome::Invalid) g_guests.AnswerHome(*entry, act, ValidateHomeCommand(host.game, player, act) == nullptr);
		} else {
			ParseLook(message.text, message.size, persistence::ChallengeFactsOn(), entry->look);
		}
	}
}

// --- Guest ---

struct Mine {
	Character character {};
	ProgressSession session {};
	uint32_t asked = 0;  // of the last report
	HomeAsk home;
	uint64_t homeUntil = 0;
	bool bound = false;
	bool over = false;  // its game ended; only the session of a current join binds again
	bool failureTold = false;
	uint32_t unnamed = 0;  // tries to name the character that failed
	char why[128] {};
};
std::mutex g_mineLock;
Mine g_mine;
JoinName<Character> g_joinName;  // under g_mineLock
int g_heldHome = NoAct;          // under g_mineLock; a new session's reset of g_mine keeps it

struct Line {
	char text[256];
};

// The caller holds g_mineLock.
auto AskLocked(int act) noexcept -> const char* {
	char text[16];
	const int size = std::snprintf(text, sizeof(text), "set-home %d", act) + 1;
	g_mine.home.Ask(act, g_mine.asked);
	g_mine.homeUntil = GetTickCount64() + HomeAnswerMs;
	if (QueueChatCommandToHost(g_context, text, static_cast<uint32_t>(size))) return nullptr;
	g_mine.home = {};
	return "Could not save the home town: the host did not get the request.";
}

void ShowLine(const D2RL::PluginContext* context, void* data) noexcept {
	auto* line = static_cast<Line*>(data);
	if (g_chat->postLocalLine(context, line->text) != D2RL::ChatCommands::Result::Success)
		plog::Info("guest progress: not shown in chat: %s", line->text);
	delete line;
}

void Tell(const char* text) noexcept {
	if (g_chat == nullptr || g_threads == nullptr) return;
	auto* line = new (std::nothrow) Line {};
	if (line == nullptr) return;
	std::snprintf(line->text, sizeof(line->text), "%s", text);
	if (g_threads->runOnUiThread(g_context, ShowLine, line) != D2RL::Threads::Result::Success) delete line;
}

// Says once per game why nothing is saved. The caller holds no lock.
void NotKept(const char* reason) noexcept {
	char text[sizeof(Mine::why)];
	{
		const std::lock_guard lock(g_mineLock);
		if (g_mine.why[0] != '\0' || g_mine.bound) return;
		std::snprintf(g_mine.why, sizeof(g_mine.why), "Progress is not saved in this game: %s.", reason);
		std::memcpy(text, g_mine.why, sizeof(text));
	}
	plog::Warn("guest progress: %s", text);
	Tell(text);
}

auto Load(const char* name, void* out, uint32_t capacity) noexcept -> uint32_t {
	Character character {};
	bool named = false;
	{
		const std::lock_guard lock(g_mineLock);
		if (const auto* known = g_joinName.ThisGame(name)) character = *known, named = true;
	}
	if (!named) {
		const char* why = NameCharacter(name, character);
		bool tell = false;
		{
			const std::lock_guard lock(g_mineLock);
			if (why == nullptr) g_joinName.Keep(name, character);
			else tell = ++g_mine.unnamed == NamesBeforeTold;
		}
		if (tell) NotKept(why);
		if (why != nullptr) return record::NotNow;
	}
	const Claim claim {.home = static_cast<uint8_t>(persistence::ReadHome(character.identity))};
	if (capacity < sizeof(claim)) return 0;
	std::memcpy(out, &claim, sizeof(claim));
	return sizeof(claim);
}

auto Store(const char* name, const void* data, uint32_t size) noexcept -> bool {
	const auto report = ParseReport(data, size);
	if (!report) return true;  // never valid later: nothing changes
	persistence::GuestTotals totals {};
	bool granted = false, refused = false;
	{
		const std::lock_guard lock(g_mineLock);
		if (report->session != g_mine.session) {
			const auto first = g_joinName.FirstReport(name);
			if (first.character == nullptr) return false;  // another character has joined since
			g_mine = {.character = *first.character, .session = report->session, .over = first.over};
		}
		g_mine.asked = report->asked;
		if (g_mine.home.Settles(*report)) (report->granted ? granted : refused) = true;
		totals.identity = g_mine.character.identity;
		totals.mode = g_mine.character.mode;
	}
	if (refused) Tell(sethome::NoAccess);
	if (granted) {
		persistence::HomeWrite write {};
		write.identity = totals.identity;
		write.act = report->act;
		if (!persistence::QueueHomeWrite(write)) HomeWritten(report->act, false);
	}
	totals.session = report->session;
	for (size_t i = 0; i < report->counts.size(); ++i) totals.counts[i] = report->counts[i];
	totals.playedSeconds = report->seconds;
	return persistence::QueueGuestTotals(totals);
}

void Unanswered(const char* why) noexcept {
	if (playtime::ReadReplicaCharacter().identity.key[0]) return;  // the relay of an older host verified it
	char reason[96];
	std::snprintf(reason, sizeof(reason), "%s", why != nullptr ? why : "the host did not answer, it may run an older pd2rX");
	NotKept(reason);
}

// Off only: says why once in each game this machine joins as a guest. The host hears nothing from it.
void TellOff(const D2RL::PluginContext*, const D2RL::Threads::ClientUpdateEvent* event, void*) noexcept {
	static uint64_t told = 0;  // the generation
	if ((event->flags & D2RL::Threads::ClientUpdateLocalPlayerReady) == 0 || event->generation == told) return;
	units::SessionInfo session {.structSize = units::SessionInfoSize};
	if (g_units->getSessionInfo(g_context, &session) != units::Result::Success) return;  // asked again
	told = event->generation;
	if (session.role == units::SessionRole::MultiplayerClient) Tell(g_off);
}

}  // namespace

void Start(const D2RL::PluginContext* context, bool profileOpen) noexcept {
	using D2RL::ServiceQueryResult;
	g_context = context;
	const auto has = [context](const auto** service, auto test, uint32_t end) {
		if (context->QueryService(service) == ServiceQueryResult::Success && test(*service, end)) return true;
		*service = nullptr;
		return false;
	};
	// First, whatever else fails: telling the player why needs these
	const bool chat = has(&g_chat, D2RL::HasChatCommandServiceField, D2RL::ChatCommandServicePostLocalLineFieldEnd);
	const bool threads = has(&g_threads, D2RL::HasThreadServiceField, D2RL::ThreadServiceRequiredSize);
	const bool units = has(&g_units, D2RL::HasUnitServiceField, D2RL::UnitServiceGetSessionInfoFieldEnd);
	const char* why = nullptr;
	if (!profileOpen) why = "no profile";
	else if (!chat) why = "chat service";
	else if (!threads) why = "thread service";
	else if (!units) why = "unit service";
	else if (!has(&g_network, D2RL::HasNetworkServiceField, D2RL::NetworkServiceRequiredSize)) why = "network service";
	else if (!has(&g_world, D2RL::HasWorldServiceField, D2RL::WorldServiceMovePlayerToLevelFieldEnd)) why = "world service";
	else why = record::Register(context, {.kind = record::Kind::Progress, .version = Version, .name = "progress", .load = Load,
	                                      .store = Store, .joined = Joined, .current = Current, .left = Left,
	                                      .unanswered = Unanswered});
	if (why == nullptr) return;
	g_network = nullptr;
	g_off = OffReason(profileOpen, false);
	plog::Warn("guest progress: off (%s)", why);
	const D2RL::Threads::ClientUpdateCallbackRegistration update {
	    .structSize = D2RL::Threads::ClientUpdateCallbackRegistrationSize, .minIntervalMs = 500, .callback = TellOff};
	D2RL::Threads::CallbackHandle handle = D2RL::Threads::InvalidCallbackHandle;
	if (!chat || !units ||
	    !has(&g_threads, D2RL::HasThreadServiceField, D2RL::ThreadServiceRegisterClientUpdateCallbackFieldEnd) ||
	    g_threads->registerClientUpdateCallback(context, &update, &handle) != D2RL::Threads::Result::Success) {
		plog::Warn("guest progress: a guest cannot be told why in chat");
	}
}

auto TakeMessage(const D2RL::PluginContext* context, uint64_t channel, uint64_t peer, const char* text, uint32_t size) noexcept -> bool {
	if (lan::ProgressAvailable()) return false;
	if (g_network == nullptr || peer == net::InvalidPeerHandle || text == nullptr || size == 0 || size > sizeof(Message::text) ||
	    text[size - 1] != '\0') return true;
	{
		const std::lock_guard lock(g_messageLock);
		Message* free = nullptr;
		size_t waiting = 0;
		for (auto& message : g_messages) {
			if (message.size == 0) free = free == nullptr ? &message : free;
			else waiting += message.peer == peer;
		}
		if (free == nullptr || waiting >= MaxPerPeer) return true;
		free->channel = channel;
		free->peer = peer;
		free->size = size;
		std::memcpy(free->text, text, size);
	}
	(void)g_threads->runOnGameThread(context, RunMessages, nullptr);  // when it fails, the next message runs this one
	return true;
}

auto Count(Game* game, uint32_t unit, persistence::LanCounter counter, uint32_t amount) noexcept -> bool {
	const auto host = d2r::FindHostGame();
	return host.game == game && g_guests.Count(host.key, unit, counter, amount);
}

auto Keeps(Game* game, uint32_t unit) noexcept -> bool {
	const auto host = d2r::FindHostGame();
	return host.game == game && g_guests.Find(host.key, unit) != nullptr;
}

void ApplyLook(Game* game, Unit* player, uint32_t unit) noexcept {
	const auto host = d2r::FindHostGame();
	const auto* entry = host.game == game ? g_guests.Find(host.key, unit) : nullptr;
	if (entry == nullptr) return;
	if (entry->look.aura >= 0) aura::Apply(game, player, entry->look.aura, false, false, false);
	portal::Apply(game, player, entry->look.portal);
}

auto Bound() noexcept -> bool {
	const std::lock_guard lock(g_mineLock);
	return g_mine.bound;
}

auto WhyNot() noexcept -> const char* {
	if (g_off != nullptr) return g_off;
	static thread_local char text[sizeof(Mine::why)];
	const std::lock_guard lock(g_mineLock);
	std::memcpy(text, g_mine.why, sizeof(text));
	return text[0] != '\0' ? text : nullptr;
}

auto SetHome(int act, const char*& line) noexcept -> HomeRoute {
	// Read first: a key that BindOwnCharacter set comes with a session of this game, seen under the lock
	const bool verified = playtime::ReadReplicaCharacter().identity.key[0] != '\0';
	const std::lock_guard lock(g_mineLock);
	line = nullptr;
	const bool reported = !g_mine.over && g_mine.session != ProgressSession {};
	if (verified && !reported) return HomeRoute::Relay;
	static thread_local char why[sizeof(Mine::why)];
	std::memcpy(why, g_mine.why, sizeof(why));
	if (!g_mine.bound && g_off != nullptr) line = g_off;
	else if (!g_mine.bound && why[0] != '\0') line = why;
	else if (act == sethome::Invalid) line = sethome::BadArgument;
	else if (g_mine.bound) line = AskLocked(act);
	else {
		g_heldHome = act;
		return HomeRoute::Held;
	}
	return HomeRoute::Done;
}

void HomeWritten(int act, bool committed) noexcept {
	char text[96];
	if (!committed) std::snprintf(text, sizeof(text), "Could not save the home town: this machine's profile was not written.");
	else if (act == 0) std::snprintf(text, sizeof(text), "%s", sethome::Cleared);
	else std::snprintf(text, sizeof(text), "Set Act %d as home town.", act);
	plog::Info("guest progress: home act %d %s", act, committed ? "saved in this machine's profile" : "NOT saved");
	Tell(text);
}

void CosmeticNotSaved() noexcept {
	Tell("Could not save the cosmetic choice: this machine's profile was not written.");
}

void ProgressNotSaved() noexcept {
	{
		const std::lock_guard lock(g_mineLock);
		if (g_mine.failureTold) return;
		g_mine.failureTold = true;
	}
	Tell("Could not save your kill statistics and time played: this machine's profile was not written.");
}

void Tick() noexcept {
	Character character {};
	bool bind = false, late = false;
	{
		const std::lock_guard lock(g_mineLock);
		if (g_mine.home.act != NoAct && GetTickCount64() > g_mine.homeUntil) {
			g_mine.home = {};
			late = true;
		}
		bind = !g_mine.bound && !g_mine.over && g_mine.session != ProgressSession {};
		character = g_mine.character;
	}
	if (late) Tell("Could not save the home town: the host did not answer.");
	if (!bind || !playtime::BindOwnCharacter(character.identity, character.mode, character.created)) return;
	const char* line = nullptr;
	{
		const std::lock_guard lock(g_mineLock);
		g_mine.bound = true;
		g_mine.why[0] = '\0';
		// Sent under the lock, so a /set-home typed now comes after the held one
		if (const int held = std::exchange(g_heldHome, NoAct); held != NoAct) line = AskLocked(held);
	}
	if (line) Tell(line);
	const auto key = character.identity.View();
	const auto aura = persistence::ReadAura(key);
	const auto portal = persistence::ReadPortal(key);
	const auto totals = persistence::ReadCombatTotals(key);
	plog::Info("guest progress: this character's own records are in use: home act %d, backlight %d, portal %d, monster kills %lld",
	           persistence::ReadHome(character.identity), aura ? aura->selected : -1, portal ? portal->selected : -1,
	           totals ? static_cast<long long>((*totals)[1]) : -1);
}

// The session and its character stay: the last report can come just after the game
void GameLeft() noexcept {
	const std::lock_guard lock(g_mineLock);
	g_mine.bound = false;
	g_mine.over = true;
	g_mine.home = {};
	g_mine.why[0] = '\0';
	g_mine.unnamed = 0;
	g_joinName.GameLeft();
	g_heldHome = NoAct;
}

}  // namespace pd2::guest_progress
