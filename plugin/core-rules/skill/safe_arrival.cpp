// Safe after a loading screen (BRODIABLO/Diablo#2057): a player who joins or arrives through a loading screen takes no
// damage and no curse, poison, cold or slow until he acts, 60 seconds at most. His summons are safe until each hits
// something; so is his mercenary with one player in the game (the SDK names no owner for a mercenary).
// The rules are safe_arrival.h. From Skorbis' QoL Bundle (MIT; notice: pd2rx/docs/safe-arrival.md), safe_loading.cpp.
// PluginSDK 0.6.0 listeners only; a summon's player is read from the game (kill_owner.h). The host decides for every player.
//
// Core-rules' own damage goes through the same listeners (the list: pd2rx/docs/safe-arrival.md): its hits
// through the loader's deal (HitEvent), its crushing blow through CrushingBlowEvent, its open wounds and debuffs through
// the state function the loader reports (TimedStateEvent), and what ticks already through LifeTickEvent.
#include "common.h"
#include "registry.h"
#include "safe_arrival.h"
#include "safe_arrival_input.h"

#include "beacon.h"
#include "kill_owner.h"
#include "log.h"
#include "part_registry.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/plugin_files.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>
#include <D2RLPlugin/world.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace {

namespace arrival = pd2rx::arrival;
namespace combat = D2RL::Combat;
namespace life = D2RL::Lifecycle;
namespace net = D2RL::Network;
namespace units = D2RL::Units;
namespace world = D2RL::World;

constexpr const char* DefaultConfig =
	"# pd2rX core rules. A change works at once.\n"
	"\n"
	"[safe_loading]\n"
	"# After a loading screen nothing hurts you until you act, 60 seconds at most. The host's setting counts for every player.\n"
	"enabled = true\n";
constexpr const char* ConfigKey = "safe_loading.enabled";

const D2RL::UnitService* g_units = nullptr;
const D2RL::ItemService* g_items = nullptr;  // null: a guest's pickup never ends his protection
std::atomic<bool> g_enabled {true}, g_failed {false};
std::atomic<bool> g_trace {false};  // `safe-arrival-trace on`, a test aid, off at start
// Host game thread only
arrival::Guards g_guards;
uint64_t g_game = 0;
arrival::PlayerInput g_input;
std::atomic<uint32_t> g_started {0}, g_acted {0}, g_hits {0}, g_blows {0}, g_ticks {0}, g_states {0};

auto On() noexcept -> bool {
	return g_enabled.load(std::memory_order_relaxed) && !g_failed.load(std::memory_order_relaxed);
}

// Off by default: no log line per arrival or act (AGENTS.md)
template <typename... Args>
void Trace(const char* format, Args... args) noexcept {
	if (g_trace.load(std::memory_order_relaxed)) {
		plog::Info(format, args...);
	}
}

auto Info(const D2RL::PluginContext* context, D2RL::UnitHandle unit, units::UnitInfo& info) noexcept -> bool {
	info = {};
	info.structSize = units::UnitInfoSize;
	return unit != D2RL::InvalidUnitHandle && g_units->getUnitInfo(context, unit, &info) == units::Result::Success;
}

auto HandleOf(const D2RL::PluginContext* context, const life::UnitIdentity& who) noexcept -> D2RL::UnitHandle {
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	return g_units->handleFromIdentity(context, &who, &unit) == units::Result::Success ? unit : D2RL::InvalidUnitHandle;
}

auto Mercenary(const D2RL::PluginContext* context, D2RL::UnitHandle unit) noexcept -> bool {
	units::MonsterInfo monster {};
	monster.structSize = units::MonsterInfoSize;
	return g_units->getMonsterInfo(context, unit, &monster) == units::Result::Success && monster.hirelingAct != 0;
}

// UnitInfo::owner is empty for a summon (D2RLoader/D2RLoader#272): the loader reads the unit's own owner fields, which only a
// missile has. The game names a summon's player in its AI data.
void __cdecl SummonPlayer(const D2RL::PluginContext* context, D2RL::Native::Game* game, D2RL::Native::Unit* unit, void* user) noexcept {
	const life::UnitIdentity summon {life::UnitType::Monster, d2r::At<uint32_t>(unit, d2r::rva::UnitIdField), 0, 0};
	const d2r::Unit* player = pd2::lan::PlayerOwner(reinterpret_cast<d2r::Game*>(game), summon);
	if (player != nullptr) {
		(void)g_units->handleFromNative(context, reinterpret_cast<const D2RL::Native::Unit*>(player), static_cast<D2RL::UnitHandle*>(user));
	}
}

auto __cdecl KeepPlayer(const D2RL::PluginContext*, const units::PlayerInfo* info, void* user) noexcept -> units::Visit {
	if ((info->flags & units::PlayerHasUnit) != 0) {
		*static_cast<D2RL::UnitHandle*>(user) = info->unit;
	}
	return units::Visit::Continue;
}

// The player himself, or whose mercenary or summon the unit is; invalid when nobody's or not known
auto PlayerBehind(const D2RL::PluginContext* context, D2RL::UnitHandle unit) noexcept -> D2RL::UnitHandle {
	units::UnitInfo info {};
	if (!Info(context, unit, info)) {
		return D2RL::InvalidUnitHandle;
	}
	if (info.identity.type == life::UnitType::Player) {
		return unit;
	}
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	if (info.identity.type != life::UnitType::Monster) {
		return player;
	}
	if (Mercenary(context, unit)) {
		uint32_t count = 0;
		const bool read = g_units->forEachPlayer(context, KeepPlayer, &player, &count) == units::Result::Success;
		return read && count == 1 ? player : D2RL::InvalidUnitHandle;
	}
	(void)g_units->withNativeUnit(context, unit, SummonPlayer, &player);
	return player;
}

// Reads where the player is; starts the protection when he has just arrived
void Place(D2RL::UnitHandle player, const units::UnitInfo& info) noexcept {
	if (g_guards.At(player, info.levelId, info.x, info.y, GetTickCount64())) {
		++g_started;
		Trace("safe arrival: unit %u is safe in area %u until he acts", info.identity.id, info.levelId);
	}
}

// Nothing may hurt `unit` now
auto Safe(const D2RL::PluginContext* context, D2RL::UnitHandle unit) noexcept -> bool {
	if (g_guards.Empty() || !On()) {
		return false;
	}
	const D2RL::UnitHandle player = PlayerBehind(context, unit);
	units::UnitInfo info {};
	if (g_guards.Pending(player) && Info(context, player, info)) {
		Place(player, info);  // he arrived within this frame
	}
	return g_guards.Safe(unit, player);
}

// --- start and end -------------------------------------------------------------------------------------------------------

void NewGame(uint64_t game) noexcept {
	if (game != g_game) {
		g_guards.Clear();
		g_game = game;
	}
}

void __cdecl OnPlayer(const D2RL::PluginContext* context, const life::HostPlayerEvent* event, void*) noexcept {
	if (event == nullptr) {
		return;
	}
	NewGame(event->generation);
	if (event->kind == life::HostEventKind::PlayerLeaving) {
		g_guards.Leave(event->unit);
	} else if (On() && event->unit != D2RL::InvalidUnitHandle) {
		units::UnitInfo info {};
		const uint32_t level = Info(context, event->unit, info) ? info.levelId : 0;
		g_guards.Start(event->unit, level, GetTickCount64());
		++g_started;
		Trace("safe arrival: unit %u joined area %u and is safe until he acts", info.identity.id, level);
	}
}

auto __cdecl OnEntry(const D2RL::PluginContext*, const world::LevelEntryEvent* event, world::LevelEntryDecision* decision, void*) noexcept
	-> world::Result {
	if (event != nullptr && decision != nullptr && decision->action == world::LevelEntryAction::Native && On()) {
		g_guards.Leaving(event->player, event->fromLevel, event->toLevel);
	}
	return world::Result::Success;
}

auto __cdecl PlacePlayer(const D2RL::PluginContext* context, const units::PlayerInfo* player, void*) noexcept -> units::Visit {
	units::UnitInfo info {};
	if ((player->flags & units::PlayerHasUnit) != 0 && Info(context, player->unit, info)) {
		Place(player->unit, info);
	}
	return units::Visit::Continue;
}

// The player acted: his protection is over
void Acted(const D2RL::PluginContext* context, D2RL::UnitHandle player, uint32_t opcode) noexcept {
	++g_acted;
	if (g_trace.load(std::memory_order_relaxed)) {
		units::UnitInfo info {};
		(void)Info(context, player, info);
		plog::Info("safe arrival: over, command %u, unit %u", opcode, info.identity.id);
	}
}

void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Threads::HostFrameEvent* event, void*) noexcept {
	if (event == nullptr) {
		return;
	}
	NewGame(event->generation);
	if (!On()) {
		g_guards.Clear();
		return;
	}
	// The time first: a protection that starts below has all of its 60 seconds
	if (!g_guards.Empty()) {
		if (g_input.On()) {
			g_input.Look(context, GetTickCount64());
		}
		g_guards.Frame(static_cast<int32_t>(event->framesSinceLast), [&](uint64_t player) noexcept {
			units::UnitInfo info {};
			return Info(context, player, info) ? info.mode : 0u;
		}, [&](uint64_t player, uint32_t opcode) noexcept { Acted(context, player, opcode); });
	}
	(void)g_units->forEachPlayer(context, PlacePlayer, nullptr, nullptr);
}

// A pickup known to be of something other than gold. Only gold is picked up by a command nobody gave, so this was a click.
// The command has run: gold, and an item that went into a stack, are gone and read as not known.
auto NotGold(const D2RL::PluginContext* context, const net::ClientCommandEvent& event) noexcept -> bool {
	uint32_t id = 0;
	if (g_items == nullptr || !pd2rx::beacon::PickupItemId(event.bytes, event.size, &id)) {
		return false;
	}
	const auto identity = units::Identity(life::UnitType::Item, id);
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	D2RL::Items::ItemInfo item {.structSize = D2RL::Items::ItemInfoSize};
	return g_units->handleFromIdentity(context, &identity, &unit) == units::Result::Success &&
	       g_items->getItemInfoForUnit(context, unit, &item) == D2RL::Items::Result::Success && item.code != 0 &&
	       item.code != D2RL::Items::MakeItemCode("gld");
}

void __cdecl OnCommand(const D2RL::PluginContext* context, const net::ClientCommandEvent* event, void*) noexcept {
	if (g_guards.Empty() || event == nullptr ||
	    !net::HasClientCommandEventField(event, offsetof(net::ClientCommandEvent, player) + sizeof(D2RL::PlayerHandle))) {
		return;
	}
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle, here = D2RL::InvalidUnitHandle;
	if (g_units->handleFromPlayer(context, event->player, &player) != units::Result::Success) {
		return;
	}
	// A walk, a pickup or an object needs a press just now or one still held, another act any press since the arrival
	const bool walk = arrival::ActOf(event->opcode) == arrival::Act::Walk;
	const bool pickup = arrival::Pickup(event->opcode);
	const bool local = (walk ? g_input.On() : g_input.SeesAll()) && g_units->getLocalPlayer(context, &here) == units::Result::Success && here == player;
	uint64_t at = 0;
	for (const arrival::Guard& guard : g_guards.All()) {
		at = guard.player == player ? guard.at : at;
	}
	const uint64_t now = GetTickCount64();
	bool pressed = false;
	if (!local) {
		pressed = pickup && NotGold(context, *event);
	} else if (walk || pickup || event->opcode == D2RL::ClientCommands::OperateObjectOpcode) {
		pressed = g_input.JustPressed(at, now);
	} else {
		pressed = g_input.Touched(at);
	}
	if (g_guards.Command(player, event->opcode, local, pressed)) {
		Acted(context, player, event->opcode);
	}
}

// --- what is stopped -----------------------------------------------------------------------------------------------------

void __cdecl OnHit(const D2RL::PluginContext* context, combat::HitEvent* event, void*) noexcept {
	if (g_guards.Empty() || event == nullptr || event->action != combat::HitAction::Native) {
		return;
	}
	if (Safe(context, event->hit.target)) {
		event->action = combat::HitAction::Cancel;
		++g_hits;
		return;
	}
	// A summon or the mercenary hit something: that one is not safe any more
	units::UnitInfo info {};
	D2RL::UnitHandle unit = event->hit.attacker;
	const bool known = Info(context, unit, info);
	if (known && arrival::ThornsDealt::By(static_cast<uint32_t>(info.identity.type), info.identity.id)) {
		return;  // it only returns damage
	}
	if (known && info.identity.type == life::UnitType::Missile) {
		unit = info.owner != D2RL::InvalidUnitHandle ? info.owner : event->hit.source;
	}
	g_guards.Fought(unit, PlayerBehind(context, unit));
}

void __cdecl OnBlow(const D2RL::PluginContext* context, combat::CrushingBlowEvent* event, void*) noexcept {
	if (!g_guards.Empty() && event != nullptr && event->damage > 0 && Safe(context, HandleOf(context, event->target))) {
		event->damage = 0;
		++g_blows;
	}
}

// The amount goes, the tick stays: a skipped regeneration broke the next act change once (merc_town.cpp, BRODIABLO/Diablo#745)
void __cdecl OnTick(const D2RL::PluginContext* context, combat::LifeTickEvent* event, void*) noexcept {
	if (!g_guards.Empty() && event != nullptr && event->amount > 0 && Safe(context, event->unit)) {
		event->amount = 0;
		++g_ticks;
	}
}

void __cdecl OnState(const D2RL::PluginContext* context, combat::TimedStateEvent* event, void*) noexcept {
	if (g_guards.Empty() || event == nullptr || event->action == combat::StateAction::Reject ||
	    !combat::HasTimedStateEventField(event, combat::TimedStateEventRootOwnerFieldEnd)) {
		return;
	}
	const bool enemy = event->sourceRootOwner.type == life::UnitType::Monster &&
	                   (event->target.type != life::UnitType::Monster || event->sourceRootOwner.id != event->target.id);
	if (arrival::Harmful(event->origin, event->stateId, enemy) && Safe(context, HandleOf(context, event->target))) {
		event->action = combat::StateAction::Reject;
		++g_states;
	}
}

// --- the trace -----------------------------------------------------------------------------------------------------------

auto TraceCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	const std::string_view args = command->args != nullptr ? std::string_view(command->args, command->argsLength) : "";
	if (args != "on" && args != "off") {
		command->plugin->WriteConsoleMessage("safe-arrival-trace: usage `safe-arrival-trace on|off`");
		return D2RL::ConsoleCommandResult::Failed;
	}
	g_trace.store(args == "on", std::memory_order_relaxed);
	command->plugin->WriteConsoleMessage(args == "on" ? "safe-arrival-trace: on" : "safe-arrival-trace: off");
	return D2RL::ConsoleCommandResult::Handled;
}

// --- the switch and the install ------------------------------------------------------------------------------------------

void ReadSwitch(const D2RL::PluginContext* context) noexcept {
	D2RL::Config::Value value {};
	value.structSize = D2RL::Config::ValueSize;
	// A missing or wrong value keeps the default, on
	const auto read = context->api->readConfigValue(context, ConfigKey, D2RL::Config::ValueType::Bool, &value);
	g_enabled = read != D2RL::Config::Result::Success || value.boolean != 0;
	plog::Info("safe arrival: %s by [safe_loading] enabled", On() ? "on" : "off");
}

void __cdecl OnConfig(const D2RL::PluginContext* context, const D2RL::Config::ConfigChangedEvent*, void*) noexcept {
	ReadSwitch(context);
}

void InstallSwitch(const D2RL::PluginContext* context) noexcept {
	const D2RL::PluginApi* api = context->api;
	if (api->apiSize < D2RL::PluginApiRegisterConfigChangedListenerFieldEnd || api->readConfigValue == nullptr ||
	    api->registerConfigChangedListener == nullptr) {
		plog::Warn("safe arrival: no config service, always on");
		return;
	}
	if (!context->EnsureConfig(DefaultConfig)) {
		plog::Warn("safe arrival: no settings file");
	}
	D2RL::Config::ConfigChangedListener listener {};
	listener.structSize = D2RL::Config::ConfigChangedListenerSize;
	listener.callback = OnConfig;
	D2RL::Config::ListenerHandle handle = D2RL::Config::InvalidHandle;
	if (api->registerConfigChangedListener(context, &listener, &handle) != D2RL::Config::Result::Success) {
		plog::Warn("safe arrival: a changed setting needs a restart");
	}
	ReadSwitch(context);
}

// Null when every listener is in, else why not. A listener that is in without the others does nothing: the rule is off.
auto Listen(const D2RL::PluginContext* context) noexcept -> const char* {
	using Query = D2RL::ServiceQueryResult;
	const D2RL::CombatService* fight = nullptr;
	const D2RL::LifecycleService* lifecycle = nullptr;
	const D2RL::NetworkService* network = nullptr;
	const D2RL::ThreadService* threads = nullptr;
	const D2RL::WorldService* worlds = nullptr;
	if (context->QueryService(&g_units) != Query::Success || !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativeUnitFieldEnd)) {
		return "no unit service";
	}
	if (context->QueryService(&fight) != Query::Success || !D2RL::HasCombatServiceField(fight, D2RL::CombatServiceRegisterHitListenerFieldEnd) ||
	    !D2RL::HasCombatServiceField(fight, D2RL::CombatServiceRegisterLifeTickListenerFieldEnd)) {
		return "no combat service";
	}
	if (context->QueryService(&lifecycle) != Query::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRegisterHostPlayerListenerFieldEnd) ||
	    context->QueryService(&network) != Query::Success ||
	    !D2RL::HasNetworkServiceField(network, D2RL::NetworkServiceUnobserveClientCommandsFieldEnd) ||
	    context->QueryService(&threads) != Query::Success ||
	    !D2RL::HasThreadServiceField(threads, D2RL::ThreadServiceRegisterHostFrameCallbackFieldEnd) ||
	    context->QueryService(&worlds) != Query::Success ||
	    !D2RL::HasWorldServiceField(worlds, D2RL::WorldServiceUnregisterListenerFieldEnd)) {
		return "no lifecycle, network, thread or world service";
	}

	if (context->QueryService(&g_items) != Query::Success || !D2RL::HasItemServiceField(g_items, D2RL::ItemServiceUnitReadsFieldEnd)) {
		g_items = nullptr;
		plog::Warn("safe arrival: no item service, a guest's pickup does not end their protection");
	}

	// What is stopped. Last but one in the crushing blow chain: core-rules' own listener writes PD2's amount over an
	// earlier zero (item/crushing_blow.cpp), and the damage meter's stays last.
	combat::ListenerHandle handle = combat::InvalidHandle;
	const combat::HitListener hit {.structSize = combat::HitListenerSize, .callback = OnHit};
	const combat::CrushingBlowListener blow {
		.structSize = combat::CrushingBlowListenerSize, .priority = INT32_MIN + 1, .callback = OnBlow};
	const combat::LifeTickListener tick {.structSize = combat::LifeTickListenerSize, .priority = INT32_MIN + 1, .callback = OnTick};
	const combat::TimedStateListener state {.structSize = combat::TimedStateListenerSize,
	                                        .flags = combat::ListenerIncludeCold,
	                                        .stateId = combat::AnyState,
	                                        .callback = OnState};
	if (fight->registerHitListener(context, &hit, &handle) != combat::Result::Success ||
	    fight->registerCrushingBlowListener(context, &blow, &handle) != combat::Result::Success ||
	    fight->registerLifeTickListener(context, &tick, &handle) != combat::Result::Success ||
	    fight->registerTimedStateListener(context, &state, &handle) != combat::Result::Success) {
		return "a combat listener refused";
	}

	// The end before the start, so a partial install protects nobody
	net::ClientCommandObserverRegistration command {};
	command.structSize = net::ClientCommandObserverRegistrationSize;
	for (uint32_t opcode = D2RL::ClientCommands::FirstGameOpcode; opcode <= D2RL::ClientCommands::LastGameOpcode; ++opcode) {
		if (arrival::ActOf(opcode) != arrival::Act::None) {
			command.opcodes.words[opcode / 64] |= uint64_t {1} << (opcode % 64);
		}
	}
	command.callback = OnCommand;
	net::ClientCommandObserverHandle commands = 0;
	if (network->observeClientCommands(context, &command, &commands) != net::Result::Success) {
		return "client command observer refused";
	}
	D2RL::Threads::HostFrameCallbackRegistration frame {};
	frame.structSize = D2RL::Threads::HostFrameCallbackRegistrationSize;
	frame.everyFrames = 1;
	frame.callback = OnFrame;
	D2RL::Threads::CallbackHandle frames = 0;
	world::LevelEntryListenerRegistration entry {};
	entry.structSize = world::LevelEntryListenerRegistrationSize;
	entry.priority = INT32_MIN;  // after a listener that stops the move
	entry.callback = OnEntry;
	world::ListenerHandle entries = 0;
	life::HostPlayerListener player {};
	player.structSize = life::HostPlayerListenerSize;
	player.events = life::HostEventBit(life::HostEventKind::PlayerJoined) | life::HostEventBit(life::HostEventKind::PlayerLeaving);
	player.callback = OnPlayer;
	life::ListenerHandle players = 0;
	if (threads->registerHostFrameCallback(context, &frame, &frames) != D2RL::Threads::Result::Success ||
	    worlds->registerLevelEntryListener(context, &entry, &entries) != world::Result::Success ||
	    lifecycle->registerHostPlayerListener(context, &player, &players) != life::Result::Success) {
		return "a frame, area or player listener refused";
	}
	return nullptr;
}

void SafeArrivalCounters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "safe arrivals %u, ended by an act %u, stopped: hits %u, crushing blows %u, life ticks %u, states %u",
	              g_started.load(), g_acted.load(), g_hits.load(), g_blows.load(), g_ticks.load(), g_states.load());
}

parts::CountersReg g_counters(151, SafeArrivalCounters);

}  // namespace

auto InstallSafeArrival(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	InstallSwitch(context);
	const char* why = Listen(context);
	if (why != nullptr) {
		g_failed = true;
	} else if (!g_input.Install(context)) {
		plog::Warn("safe arrival: the player's own input is not fully known, their first commands are judged like a guest's");
	}
	if (!context->RegisterConsoleCommand("safe-arrival-trace", TraceCommand,
	                                     "`safe-arrival-trace on|off` (dev) logs each protected arrival and each act that ends the protection.")) {
		plog::Warn("safe-arrival-trace: the console command is not registered");
	}
	plog::Info("safe arrival: no damage after a loading screen %s%s%s", why == nullptr ? "on (SDK listeners)" : "FAILED (",
	           why == nullptr ? "" : why, why == nullptr ? "" : ")");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; safe arrival%s%s%s", why == nullptr ? "" : " FAILED (",
		              why == nullptr ? "" : why, why == nullptr ? "" : ")");
	}
	return why == nullptr;
}

PD2R_RULE(InstallSafeArrival, 10200)
