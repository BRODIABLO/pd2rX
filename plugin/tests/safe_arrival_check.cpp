// No damage after a loading screen until the player acts (BRODIABLO/Diablo#2057): when it starts, what ends it, what it
// stops, what it logs, and that core-rules' own crushing blow, open wounds and debuffs do not get around it.
#include "../core-rules/skill/safe_arrival.cpp"

#include "kill_owner.h"

#include <array>
#include <map>
#include <string>
#include <vector>

namespace {

namespace cmd = D2RL::ClientCommands;
using combat::Origin;
using life::UnitType;

constexpr uint32_t OpenWounds = 62, Decrepify = 60;
static_assert(arrival::Harmful(Origin::Native, OpenWounds, true));    // core-rules' open wounds on a monster's hit
static_assert(arrival::Harmful(Origin::Plugin, Decrepify, true));     // target_debuff.cpp
static_assert(!arrival::Harmful(Origin::Native, Decrepify, false));   // his own, a shrine's or the map's state
static_assert(!arrival::Harmful(Origin::Native, arrival::DisableTeleport, true));
static_assert(arrival::Harmful(Origin::Poison, 2, false) && arrival::Harmful(Origin::Chill, 11, false));
static_assert(arrival::ActOf(cmd::WalkXYOpcode) == arrival::Act::Walk && arrival::ActOf(cmd::MoveInDirectionOpcode) == arrival::Act::Walk);
static_assert(arrival::ActOf(cmd::LeftSkillXYOpcode) == arrival::Act::Other && arrival::ActOf(cmd::AttackSkillIdOpcode) == arrival::Act::Other);
static_assert(arrival::ActOf(cmd::UseItemOpcode) == arrival::Act::Other && arrival::ActOf(cmd::OperateObjectOpcode) == arrival::Act::Other);
static_assert(arrival::ActOf(cmd::SetSkillOpcode) == arrival::Act::Other && arrival::ActOf(cmd::LootCorpseOpcode) == arrival::Act::None);

constexpr uint64_t Host = 1, Guest = 2, Monster = 10, Summon = 11, Merc = 12, SummonMissile = 13, Skeleton = 14, Iron = 15,
                   GuestSummon = 16, Minion = 17;
constexpr uint32_t Gold = 20, Potion = 21, Absorbed = 22;  // items picked up; the last went into a stack and is no item any more
int g_failures = 0;
std::map<uint64_t, units::UnitInfo> g_world;
// What the game keeps of a unit. A summon's player is named in its AI data only (0x4350e0 -> 0x4a5800), and the loader
// fills UnitInfo::owner from the unit's own owner fields, which a missile has and a summon does not.
struct Native {
	std::array<uint8_t, 0x200> unit {}, data {}, ai {};
};
std::map<uint64_t, Native> g_native;
std::array<uint8_t, 16> g_nativeGame {};
D2RL::ItemService g_itemService {};
bool g_configOn = true;
D2RL::CombatService g_combatService {};
D2RL::UnitService g_unitService {};
D2RL::LifecycleService g_lifecycleService {};
D2RL::NetworkService g_networkService {};
D2RL::ThreadService g_threadService {};
D2RL::WorldService g_worldService {};
combat::HitListener g_hit {};
combat::CrushingBlowListener g_blow {};
combat::LifeTickListener g_tick {};
combat::TimedStateListener g_state {};
net::ClientCommandObserverRegistration g_command {};
D2RL::Threads::HostFrameCallbackRegistration g_frame {};
world::LevelEntryListenerRegistration g_entry {};
life::HostPlayerListener g_player {};
D2RL::Config::ConfigChangedListener g_config {};
D2RL::InputService g_inputService {};
std::vector<D2RL::Input::InputListenerRegistration> g_presses;
D2RL::ConsoleCommandCallback g_traceCommand = nullptr;
uint64_t g_here = D2RL::InvalidUnitHandle;  // the player at this PC; none = every player is a guest, whose input is not known
int g_lines = 0;  // log lines of an arrival or of its end

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

void Log(const D2RL::PluginContext*, const char* line) noexcept {
	const std::string text = line;
	g_lines += text.find("safe arrival: unit") != text.npos || text.find("safe arrival: over") != text.npos ? 1 : 0;
}

auto Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::ServiceId::Combat      ? static_cast<const void*>(&g_combatService)
	           : id == D2RL::UnitService::Id      ? &g_unitService
	           : id == D2RL::LifecycleService::Id ? &g_lifecycleService
	           : id == D2RL::NetworkService::Id   ? &g_networkService
	           : id == D2RL::ThreadService::Id    ? &g_threadService
	           : id == D2RL::InputService::Id     ? &g_inputService
	           : id == D2RL::ItemService::Id      ? &g_itemService
	           : id == D2RL::WorldService::Id     ? static_cast<const void*>(&g_worldService)
	                                              : nullptr;
	return *service != nullptr ? D2RL::ServiceQueryResult::Success : D2RL::ServiceQueryResult::UnknownService;
}

auto MakeApi() -> D2RL::PluginApi {
	D2RL::PluginApi api {.apiSize = sizeof(D2RL::PluginApi), .logInfo = Log, .logWarn = Log, .logError = Log, .queryService = Query};
	api.ensureConfig = [](const D2RL::PluginContext*, const char*) noexcept { return true; };
	api.readConfigValue = [](const D2RL::PluginContext*, const char* key, D2RL::Config::ValueType, D2RL::Config::Value* value) noexcept {
		value->boolean = g_configOn ? 1 : 0;
		return std::strcmp(key, "safe_loading.enabled") == 0 ? D2RL::Config::Result::Success : D2RL::Config::Result::NotFound;
	};
	api.registerConfigChangedListener = [](const D2RL::PluginContext*, const D2RL::Config::ConfigChangedListener* listener,
	                                       D2RL::Config::ListenerHandle*) noexcept {
		g_config = *listener;
		return D2RL::Config::Result::Success;
	};
	api.registerConsoleCommand = [](const D2RL::PluginContext*, const D2RL::ConsoleCommandRegistration* command) noexcept {
		if (std::strcmp(command->name, "safe-arrival-trace") == 0) {
			g_traceCommand = command->callback;
		}
		return true;
	};
	return api;
}
const D2RL::PluginApi Api = MakeApi();
const D2RL::PluginContext Context {.contextSize = D2RL::PluginContextSize, .api = &Api};

template <typename Service>
void Ready(Service& service, uint32_t size) {
	service.serviceSize = size;
	service.serviceVersion = Service::AbiVersion;
}

void Add(uint64_t unit, UnitType type, uint64_t owner, uint32_t level, uint32_t x) {
	units::UnitInfo info {};
	info.structSize = units::UnitInfoSize;
	info.identity = {type, static_cast<uint32_t>(unit), 0, 0};
	info.owner = owner;
	info.levelId = level;
	info.x = info.y = x;
	info.mode = 1;
	g_world[unit] = info;
}

template <typename T>
void Put(std::array<uint8_t, 0x200>& at, int offset, T value) {
	std::memcpy(at.data() + offset, &value, sizeof(value));
}

// A monster with an AI owner as the game links it: UnitInfo::owner stays empty
void AddPet(uint64_t unit, uint64_t owner, uint32_t classId = 289) {
	Add(unit, UnitType::Monster, D2RL::InvalidUnitHandle, 5, 5000);
	g_world[unit].identity.classId = classId;
	Native& native = g_native[unit];
	Put(native.unit, d2r::rva::UnitData, native.data.data());
	Put(native.data, 0x30, native.ai.data());
	Put(native.ai, 0x60, g_nativeGame.data());
	Put(native.ai, 0x68, static_cast<uint32_t>(owner));
	Put(native.ai, 0x6c, static_cast<int32_t>(g_world[owner].identity.type));
}

auto NativeOf(uint64_t unit) -> d2r::Unit* {
	const auto it = g_world.find(unit);
	if (it == g_world.end()) {
		return nullptr;
	}
	Native& native = g_native[unit];
	Put(native.unit, d2r::rva::UnitType, static_cast<int32_t>(it->second.identity.type));
	Put(native.unit, d2r::rva::UnitIdField, it->second.identity.id);
	return reinterpret_cast<d2r::Unit*>(native.unit.data());
}

auto FindNative(d2r::Game*, int32_t type, uint32_t id) noexcept -> d2r::Unit* {
	d2r::Unit* unit = NativeOf(id);
	return unit != nullptr && d2r::At<int32_t>(unit, d2r::rva::UnitType) == type ? unit : nullptr;
}

auto NativeMissileOwner(d2r::Game*, d2r::Unit* unit) noexcept -> d2r::Unit* {
	return NativeOf(g_world[d2r::At<uint32_t>(unit, d2r::rva::UnitIdField)].owner);
}

void Frames(uint32_t count = 1) {
	D2RL::Threads::HostFrameEvent event {.structSize = sizeof(event), .generation = 1, .framesSinceLast = count};
	g_frame.callback(&Context, &event, g_frame.userData);
}

void Move(uint64_t unit, uint32_t level, uint32_t x) {
	g_world[unit].levelId = level;
	g_world[unit].x = g_world[unit].y = x;
	Frames();
}

void Join(uint64_t unit) {
	life::HostPlayerEvent event {.structSize = sizeof(event), .kind = life::HostEventKind::PlayerJoined, .generation = 1, .unit = unit};
	g_player.callback(&Context, &event, g_player.userData);
	Frames();
}

void Enter(uint64_t unit, uint32_t to, uint32_t x) {
	const world::LevelEntryEvent event {
		.structSize = sizeof(event), .source = world::LevelEntrySource::Waypoint, .player = unit, .fromLevel = g_world[unit].levelId, .toLevel = to};
	world::LevelEntryDecision decision {.structSize = sizeof(decision), .action = world::LevelEntryAction::Native};
	g_entry.callback(&Context, &event, &decision, g_entry.userData);
	Move(unit, to, x);
}

// `item`: what a pickup (0x16) names
void Send(uint64_t unit, uint8_t opcode, uint32_t item = Potion) {
	uint8_t bytes[17] {opcode};
	std::memcpy(bytes + 1, &item, sizeof(item));
	net::ClientCommandEvent event {};
	event.structSize = sizeof(event);
	event.opcode = opcode;
	event.size = sizeof(bytes);
	event.bytes = bytes;
	event.player = unit;
	g_command.callback(&Context, &event, g_command.userData);
}

// The player at this PC presses something. `onWindow`: one of the game's windows takes it, as a click in the inventory.
void Press(D2RL::Input::InputDevice device, uint32_t code, bool onWindow = false) {
	namespace in = D2RL::Input;
	Sleep(20);  // later than the arrival on the clock the rule reads
	for (const in::InputEventKind kind : {in::InputEventKind::Down, in::InputEventKind::Up}) {
		for (const in::InputListenerRegistration& listener : g_presses) {
			const uint32_t bit = device == in::InputDevice::Mouse ? static_cast<uint32_t>(in::InputDeviceMask::Mouse)
			                     : device == in::InputDevice::Controller ? static_cast<uint32_t>(in::InputDeviceMask::Controller)
			                                                            : static_cast<uint32_t>(in::InputDeviceMask::Keyboard);
			if ((listener.devices & bit) == 0 || (onWindow && listener.stage == in::InputStage::Unhandled)) {
				continue;
			}
			in::InputEvent event {};
			event.structSize = in::InputEventSize;
			event.device = device;
			event.kind = kind;
			event.code = code;
			Check(listener.callback(&Context, &event, listener.userData) == in::InputEventResult::Native, "a press is only read");
		}
	}
}

void TraceArgs(const char* args) {
	D2RL::ConsoleCommandContext command {};
	command.contextSize = D2RL::ConsoleCommandContextSize;
	command.args = args;
	command.argsLength = static_cast<uint32_t>(std::strlen(args));
	command.plugin = &Context;
	if (g_traceCommand != nullptr) {
		(void)g_traceCommand(nullptr, &command, nullptr);
	}
}

auto Hits(uint64_t target, uint64_t attacker = Monster) -> bool {
	combat::HitEvent event {};
	event.structSize = combat::HitEventSize;
	event.hit.attacker = event.hit.source = attacker;
	event.hit.target = target;
	event.total = 2560;
	g_hit.callback(&Context, &event, g_hit.userData);
	return event.action == combat::HitAction::Native;
}

auto Blow(uint64_t target) -> int32_t {
	combat::CrushingBlowEvent event {};
	event.structSize = combat::CrushingBlowEventSize;
	event.target = g_world[target].identity;
	event.damage = 999;
	g_blow.callback(&Context, &event, g_blow.userData);
	return event.damage;
}

auto Tick(uint64_t target) -> int32_t {
	combat::LifeTickEvent event {};
	event.structSize = combat::LifeTickEventSize;
	event.unit = target;
	event.amount = 300;
	g_tick.callback(&Context, &event, g_tick.userData);
	Check(event.action == combat::LifeTickAction::Native, "a tick is never skipped, only its amount goes");
	return event.amount;
}

auto State(uint64_t target, Origin origin, uint32_t state, uint64_t source) -> bool {
	combat::TimedStateEvent event {};
	event.structSize = combat::TimedStateEventSize;
	event.origin = origin;
	event.stateId = state;
	event.source = event.sourceRootOwner = g_world[source].identity;
	event.target = g_world[target].identity;
	g_state.callback(&Context, &event, g_state.userData);
	return event.action != combat::StateAction::Reject;
}

void Fresh(bool two = false) {
	g_guards.Clear();
	g_world.clear();
	g_native.clear();
	g_here = D2RL::InvalidUnitHandle;
	Add(Host, UnitType::Player, 0, 1, 1000);
	if (two) {
		Add(Guest, UnitType::Player, 0, 1, 1000);
	}
	Add(Monster, UnitType::Monster, 0, 5, 5000);
	AddPet(Summon, Host);
	AddPet(Skeleton, Host, 363);
	AddPet(Iron, Host, 291);
	AddPet(Minion, Monster, 20);
	if (two) {
		AddPet(GuestSummon, Guest);
	}
	Add(Merc, UnitType::Monster, 0, 5, 5000);
	Add(SummonMissile, UnitType::Missile, Summon, 5, 5000);
	Frames();
}

void WireServices() {
	Ready(g_combatService, D2RL::CombatServiceSize);
	Ready(g_unitService, D2RL::UnitServiceSize);
	Ready(g_lifecycleService, D2RL::LifecycleServiceSize);
	Ready(g_networkService, D2RL::NetworkServiceSize);
	Ready(g_threadService, D2RL::ThreadServiceSize);
	Ready(g_worldService, D2RL::WorldServiceSize);
	g_combatService.registerHitListener = [](const D2RL::PluginContext*, const combat::HitListener* l, combat::ListenerHandle*) noexcept {
		g_hit = *l;
		return combat::Result::Success;
	};
	g_combatService.registerCrushingBlowListener = [](const D2RL::PluginContext*, const combat::CrushingBlowListener* l, combat::ListenerHandle*) noexcept {
		g_blow = *l;
		return combat::Result::Success;
	};
	g_combatService.registerLifeTickListener = [](const D2RL::PluginContext*, const combat::LifeTickListener* l, combat::ListenerHandle*) noexcept {
		g_tick = *l;
		return combat::Result::Success;
	};
	g_combatService.registerTimedStateListener = [](const D2RL::PluginContext*, const combat::TimedStateListener* l, combat::ListenerHandle*) noexcept {
		g_state = *l;
		return combat::Result::Success;
	};
	g_networkService.observeClientCommands = [](const D2RL::PluginContext*, const net::ClientCommandObserverRegistration* r, net::ClientCommandObserverHandle*) noexcept {
		g_command = *r;
		return net::Result::Success;
	};
	g_threadService.registerHostFrameCallback = [](const D2RL::PluginContext*, const D2RL::Threads::HostFrameCallbackRegistration* r, D2RL::Threads::CallbackHandle*) noexcept {
		g_frame = *r;
		return D2RL::Threads::Result::Success;
	};
	g_worldService.registerLevelEntryListener = [](const D2RL::PluginContext*, const world::LevelEntryListenerRegistration* r, world::ListenerHandle*) noexcept {
		g_entry = *r;
		return world::Result::Success;
	};
	g_lifecycleService.registerHostPlayerListener = [](const D2RL::PluginContext*, const life::HostPlayerListener* l, life::ListenerHandle*) noexcept {
		g_player = *l;
		return life::Result::Success;
	};
	g_unitService.getUnitInfo = [](const D2RL::PluginContext*, D2RL::UnitHandle unit, units::UnitInfo* info) noexcept {
		const auto it = g_world.find(unit);
		if (it == g_world.end()) {
			return units::Result::NotFound;
		}
		*info = it->second;
		return units::Result::Success;
	};
	g_unitService.getMonsterInfo = [](const D2RL::PluginContext*, D2RL::UnitHandle unit, units::MonsterInfo* info) noexcept {
		info->hirelingAct = unit == Merc ? 2 : 0;
		return units::Result::Success;
	};
	g_unitService.handleFromIdentity = [](const D2RL::PluginContext*, const life::UnitIdentity* who, D2RL::UnitHandle* unit) noexcept {
		*unit = who->id;
		return units::Result::Success;
	};
	d2r::sig::FindUnit.address = reinterpret_cast<uint64_t>(&FindNative);
	d2r::sig::MissileOwner.address = reinterpret_cast<uint64_t>(&NativeMissileOwner);
	d2r::sig::FindUnit.state = d2r::sig::MissileOwner.state = sigscan::State::Ok;
	g_unitService.withNativeUnit = [](const D2RL::PluginContext* context, D2RL::UnitHandle unit, units::NativeUnitCallback visit, void* user) noexcept {
		d2r::Unit* native = NativeOf(unit);
		if (native == nullptr) {
			return units::Result::NotFound;
		}
		visit(context, reinterpret_cast<D2RL::Native::Game*>(g_nativeGame.data()), reinterpret_cast<D2RL::Native::Unit*>(native), user);
		return units::Result::Success;
	};
	g_unitService.handleFromNative = [](const D2RL::PluginContext*, const D2RL::Native::Unit* native, D2RL::UnitHandle* unit) noexcept {
		*unit = d2r::At<uint32_t>(native, d2r::rva::UnitIdField);
		return units::Result::Success;
	};
	g_unitService.handleFromPlayer = [](const D2RL::PluginContext*, D2RL::PlayerHandle player, D2RL::UnitHandle* unit) noexcept {
		*unit = player;
		return units::Result::Success;
	};
	Ready(g_itemService, D2RL::ItemServiceSize);
	g_itemService.getItemInfoForUnit = [](const D2RL::PluginContext*, D2RL::UnitHandle unit, D2RL::Items::ItemInfo* info) noexcept {
		info->code = D2RL::Items::MakeItemCode(unit == Gold ? "gld" : "hp1");
		return unit == Absorbed ? D2RL::Items::Result::NotFound : D2RL::Items::Result::Success;
	};
	Ready(g_inputService, D2RL::InputServiceSize);
	g_inputService.registerInputListener = [](const D2RL::PluginContext*, const D2RL::Input::InputListenerRegistration* r, D2RL::Input::ListenerHandle*) noexcept {
		g_presses.push_back(*r);
		return D2RL::Input::Result::Success;
	};
	g_inputService.getInputState = [](const D2RL::PluginContext*, D2RL::Input::InputState*) noexcept { return D2RL::Input::Result::Success; };
	g_inputService.getControllerState = [](const D2RL::PluginContext*, D2RL::Input::ControllerView, D2RL::Input::ControllerState*) noexcept {
		return D2RL::Input::Result::Success;
	};
	g_unitService.getLocalPlayer = [](const D2RL::PluginContext*, D2RL::UnitHandle* unit) noexcept {
		*unit = g_here;
		return g_here != D2RL::InvalidUnitHandle ? units::Result::Success : units::Result::NotFound;
	};
	g_unitService.forEachPlayer = [](const D2RL::PluginContext* context, units::PlayerCallback visit, void* user, uint32_t* count) noexcept {
		uint32_t n = 0;
		for (const uint64_t unit : {Host, Guest}) {
			if (g_world.contains(unit)) {
				units::PlayerInfo info {.structSize = units::PlayerInfoSize, .flags = units::PlayerHasUnit, .unit = unit};
				(void)visit(context, &info, user);
				++n;
			}
		}
		if (count != nullptr) {
			*count = n;
		}
		return units::Result::Success;
	};
}

void StartRules() {
	Fresh();
	Check(Hits(Host), "without a loading screen a hit hurts");
	Join(Host);
	Check(!Hits(Host), "joining a game protects");
	Fresh();
	Enter(Host, 5, 5000);
	Check(!Hits(Host), "a waypoint, portal or stairs protects");
	Fresh();
	Move(Host, 5, 5000);
	Check(!Hits(Host), "another area far away within one frame protects (an NPC's ride, a boss script)");
	Fresh();
	Move(Host, 2, 1003);
	Check(Hits(Host), "walking over an area border does not protect");
	Fresh();
	Move(Host, 2, 1030);
	Check(Hits(Host), "a Teleport over a border does not protect");
	Move(Host, 2, 1300);
	Check(Hits(Host), "a jump inside one area does not protect");
}

void EndRules() {
	for (const uint8_t opcode : {cmd::LeftSkillXYOpcode, cmd::RightSkillXYOpcode, cmd::AttackSkillIdOpcode, cmd::UseItemOpcode,
	                             cmd::OperateItemOpcode, cmd::SetSkillOpcode, cmd::OperateObjectOpcode, cmd::RunXYOpcode}) {
		Fresh();
		Join(Host);
		Frames(arrival::GuestWalk + 1);
		Check(!Hits(Host) && (g_command.opcodes.words[opcode / 64] >> (opcode % 64) & 1) != 0, "safe before the act, and the act is observed");
		Send(Host, opcode);
		Check(Hits(Host), ("the next hit hurts after command " + std::to_string(opcode)).c_str());
	}
	Fresh();
	Join(Host);
	Frames(20);
	Send(Host, cmd::WalkXYOpcode);
	Check(!Hits(Host), "the game's own walk within a second of the arrival does not end it");
	Fresh();
	Join(Host);
	Send(Host, cmd::LeftSkillXYOpcode);
	Frames(arrival::Settle + 1);
	Check(!Hits(Host), "a command from before the arrival that came to nothing does not end it");
	Fresh();
	Join(Host);
	Send(Host, cmd::LeftSkillXYOpcode);
	g_world[Host].mode = 10;
	Frames(arrival::Settle + 1);
	Check(Hits(Host), "a cast in the first frames ends it");
	Fresh();
	Enter(Host, 5, 5000);
	Frames(arrival::Longest - 1);
	Check(!Hits(Host), "safe just before 60 seconds");
	Frames();
	Check(Hits(Host), "over after 60 seconds");

	// The player at this PC: the game's own walks never count, his do at once
	arrival::Guards guards;
	guards.Start(Host, 1, 0);
	guards.Frame(500, [](uint64_t) { return 1u; }, [](uint64_t, uint32_t) {});
	Check(!guards.Command(Host, cmd::RunXYOpcode, true, false) && guards.Safe(Host, Host), "a walk he did not press does not end it");
	Check(guards.Command(Host, cmd::RunXYOpcode, true, true) && !guards.Safe(Host, Host), "his own walk ends it");
}

// An act in the first 10 frames ends it too (Settle)
void EarlyActs() {
	using D2RL::Input::InputDevice;
	const auto arrive = [](uint64_t here) {
		Fresh();
		g_here = here;
		Join(Host);
	};
	// At this PC
	arrive(Host);
	Press(InputDevice::Keyboard, 0x70);
	Send(Host, cmd::SetSkillOpcode);
	Check(Hits(Host), "early: his skill change ends it at once");
	arrive(Host);
	Press(InputDevice::Mouse, 2, true);
	Send(Host, cmd::UseItemOpcode);
	Check(Hits(Host), "early: an item used in the inventory ends it at once");
	arrive(Host);
	Press(InputDevice::Mouse, 2);
	Send(Host, cmd::RightSkillXYOpcode);
	Check(Hits(Host), "early: his cast ends it at once");
	arrive(Host);
	Press(InputDevice::Controller, 1);
	Send(Host, cmd::LeftSkillXYOpcode);
	Check(Hits(Host), "early: his attack by the pad ends it at once");
	arrive(Host);
	Send(Host, cmd::SetSkillOpcode);
	Send(Host, cmd::OperateObjectOpcode);
	Send(Host, cmd::WalkXYOpcode);
	g_world[Host].mode = 2;
	Frames(arrival::Settle + 5);
	g_world[Host].mode = 1;
	Frames(5);
	Check(!Hits(Host), "early: commands and the game's own walk without a press do not end it");

	// A guest
	for (const uint8_t opcode : {cmd::SetSkillOpcode, cmd::UseItemOpcode, cmd::OperateItemOpcode}) {
		arrive(D2RL::InvalidUnitHandle);
		Send(Host, opcode);
		Check(Hits(Host), ("early: a guest's skill change or item ends it at once, command " + std::to_string(opcode)).c_str());
	}
	arrive(D2RL::InvalidUnitHandle);
	Send(Host, cmd::LeftSkillXYOpcode);
	const uint32_t acted = g_acted;
	g_world[Host].mode = 10;
	Frames(3);
	g_world[Host].mode = 1;
	Frames(arrival::Settle);
	Check(Hits(Host) && g_acted == acted + 1, "early: a guest's fast cast that is over within 10 frames ends it, and is counted");
	arrive(D2RL::InvalidUnitHandle);
	Send(Host, cmd::LeftPathSkillIdOpcode);
	g_world[Host].mode = 3;
	for (int i = 0; i < 15; ++i) {
		Frames();
	}
	Check(!Hits(Host), "early: a guest on the way to his target is still safe");
	g_world[Host].mode = 7;
	Frames();
	Check(Hits(Host), "early: a guest's attack after the way to the target ends it");
	arrive(D2RL::InvalidUnitHandle);
	Send(Host, cmd::OperateObjectOpcode);
	Send(Host, cmd::WalkXYOpcode);
	g_world[Host].mode = 2;
	for (int i = 0; i < 15; ++i) {
		Frames();
	}
	g_world[Host].mode = 1;
	Frames();
	g_world[Host].mode = 10;
	Frames();
	Check(!Hits(Host), "early: a guest's second click on a portal and the game's own walk do not end it");
}

// A pickup or an object command that came by itself ends nothing: D2RLoader sends a pickup for gold near the player
void Automatic() {
	using D2RL::Input::InputDevice;
	const auto arrive = [](uint64_t here, int32_t frames) {
		Fresh();
		g_here = here;
		Join(Host);
		Frames(frames);
	};
	constexpr int32_t Late = arrival::GuestWalk + 1;
	constexpr uint32_t Tab = 0x09, Key = 0x45;
	// At this PC
	for (const uint8_t opcode : {cmd::OperateItemOpcode, cmd::OperateObjectOpcode}) {
		const std::string which = ", command " + std::to_string(opcode);
		for (const int32_t frames : {1, Late}) {
			arrive(Host, frames);
			Send(Host, opcode, Gold);
			Frames(2);
			Check(!Hits(Host), ("automatic: without a press it does not end it, frame " + std::to_string(frames) + which).c_str());
		}
		arrive(Host, Late);
		Press(InputDevice::Mouse, 0);
		Sleep(600);
		Send(Host, opcode, Gold);
		Check(!Hits(Host), ("automatic: a click long before is not for it" + which).c_str());
		Press(InputDevice::Keyboard, Tab);
		Send(Host, opcode, Gold);
		Check(!Hits(Host), ("automatic: Tab is not for it" + which).c_str());
		Press(InputDevice::Mouse, 0);
		Send(Host, opcode, Gold);
		Check(Hits(Host), ("automatic: his click ends it at once" + which).c_str());
		arrive(Host, Late);
		Press(InputDevice::Mouse, 0, true);
		Send(Host, opcode, Gold);
		Check(Hits(Host), ("automatic: a click one of the game's windows takes (an item's name) ends it" + which).c_str());
		arrive(Host, Late);
		Press(InputDevice::Controller, 1);
		Send(Host, opcode, Gold);
		Check(Hits(Host), ("automatic: a pad button ends it" + which).c_str());
		arrive(Host, Late);
		Press(InputDevice::Keyboard, Key);
		Send(Host, opcode, Gold);
		Check(Hits(Host), ("automatic: a key ends it" + which).c_str());
	}
	// The walk to an item or a chest out of reach
	arrive(Host, Late);
	Send(Host, cmd::RunIdOpcode);
	Check(!Hits(Host), "automatic: a walk to a target without a press does not end it");
	Press(InputDevice::Mouse, 0, true);
	Sleep(600);
	Send(Host, cmd::RunIdOpcode);
	Check(!Hits(Host), "automatic: a click long before is not for the walk to a target");
	Press(InputDevice::Mouse, 0, true);
	Send(Host, cmd::RunIdOpcode);
	Check(Hits(Host), "automatic: the walk to an item whose name he clicked ends it");
	arrive(Host, Late);
	Press(InputDevice::Controller, 1);
	Send(Host, cmd::RunIdOpcode);
	Check(Hits(Host), "automatic: the walk to a target by a pad button ends it");
	// A guest: his press is not known, what he picked up is
	for (const int32_t frames : {1, Late}) {
		const std::string when = ", frame " + std::to_string(frames);
		arrive(D2RL::InvalidUnitHandle, frames);
		Send(Host, cmd::OperateItemOpcode, Gold);
		g_world[Host].mode = 18;
		Frames(2);
		Check(!Hits(Host), ("automatic: gold does not end a guest's" + when).c_str());
		Send(Host, cmd::OperateItemOpcode, Absorbed);
		Check(!Hits(Host), ("automatic: nor does an item that cannot be read any more" + when).c_str());
		Send(Host, cmd::OperateItemOpcode, Potion);
		Check(Hits(Host), ("automatic: any other item is a guest's click and ends it" + when).c_str());
	}
	arrive(D2RL::InvalidUnitHandle, Late);
	Send(Host, cmd::OperateObjectOpcode);
	Check(Hits(Host), "automatic: a guest's object command ends it, nothing sends one by itself");
}

// No log line per arrival or end in normal play (AGENTS.md); `safe-arrival-trace on|off` while the game runs
void TraceSwitch() {
	const auto play = [] {
		Fresh();
		Join(Host);
		Enter(Host, 5, 5000);
		Frames(arrival::GuestWalk + 1);
		Send(Host, cmd::LeftSkillXYOpcode);
	};
	g_lines = 0;
	const uint32_t started = g_started, acted = g_acted;
	play();
	Check(g_lines == 0, "no log line of an arrival or its end in normal play");
	Check(g_started == started + 2 && g_acted == acted + 1, "the counters count all the same");
	TraceArgs("on");
	play();
	Check(g_lines == 3, "safe-arrival-trace on: a line for the join, the arrival and the end");
	TraceArgs("what");
	TraceArgs("off");
	play();
	Check(g_lines == 3, "safe-arrival-trace off: none again");
}

void WhatIsStopped() {
	Fresh();
	Enter(Host, 5, 5000);
	Check(Blow(Host) == 0 && g_blow.priority < 0 && g_blow.priority > INT32_MIN,
	      "no crushing blow, set after core-rules' amount and before the meter");
	Check(Tick(Host) == 0, "poison from before the loading screen does no damage");
	Check(!State(Host, Origin::Native, OpenWounds, Monster), "no open wounds from core-rules");
	Check(!State(Host, Origin::Native, Decrepify, Monster) && !State(Host, Origin::Plugin, Decrepify, Monster), "no curse");
	Check(!State(Host, Origin::Poison, 2, Monster) && !State(Host, Origin::Chill, 11, Monster), "no poison, no cold");
	Check((g_state.flags & combat::ListenerIncludeCold) != 0, "the cold of a hit is listened to");
	Check(State(Host, Origin::Native, Decrepify, Host), "his own state stays");
	Check(State(Host, Origin::Native, arrival::DisableTeleport, Monster), "Rathma's prison keeps its lock");
	Check(Hits(Monster, Host) && Blow(Monster) == 999 && Tick(Monster) == 300 && State(Monster, Origin::Poison, 2, Host),
	      "a monster is not protected");
	Send(Host, cmd::LeftSkillXYOpcode);
	Frames(arrival::Settle + 1);
	Send(Host, cmd::LeftSkillXYOpcode);
	Check(Blow(Host) == 999 && Tick(Host) == 300 && State(Host, Origin::Native, Decrepify, Monster), "all of it is back after the act");
}

void HelpersAndGuests() {
	Fresh();
	Enter(Host, 5, 5000);
	Check(g_world[Summon].owner == D2RL::InvalidUnitHandle, "the loader names no owner for a summon");
	Check(!Hits(Summon), "a golem is safe");
	Check(!Hits(Skeleton), "a skeleton is safe");
	Check(!Hits(Iron), "an Iron Golem is safe");
	Check(!Hits(Merc), "with one player, the mercenary is safe");
	Check(Blow(Summon) == 0 && Tick(Summon) == 0 && !State(Summon, Origin::Native, Decrepify, Monster),
	      "a golem takes no crushing blow, no poison and no curse");
	Check(Hits(Minion), "a monster's own minion is not protected");
	{
		const arrival::ThornsDealt dealt(static_cast<uint32_t>(UnitType::Monster), Iron);
		Check(Hits(Monster, Iron), "an Iron Golem's thorns land");
		Check(!Hits(Iron), "and the missile they answer is still stopped");
		Check(Hits(Monster, Minion) && !Hits(Iron), "another unit's hit in between changes nothing for it");
	}
	Check(!Hits(Iron), "an Iron Golem is still safe after its thorns");
	{
		const arrival::ThornsDealt dealt(static_cast<uint32_t>(UnitType::Monster), Skeleton);
		Check(Hits(Monster, Merc) && Hits(Merc), "a hit of its own during another unit's thorns ends the mercenary's protection");
	}
	Enter(Host, 6, 9000);
	Check(Hits(Monster, Iron) && Hits(Iron), "an Iron Golem's own hit ends its protection");
	Enter(Host, 5, 5000);
	Check(Hits(Monster, SummonMissile) && Hits(Summon), "a summon whose missile hit something is not safe any more");
	Check(!Hits(Skeleton) && !Hits(Iron) && !Hits(Merc) && !Hits(Host), "the others stay safe");
	Check(Hits(Monster, Skeleton) && Hits(Skeleton) && !Hits(Iron), "a skeleton that hit something is not safe any more, the golem beside it is");
	Enter(Host, 6, 9000);
	Check(!Hits(Summon) && !Hits(Skeleton), "the next arrival protects them again");
	Frames(arrival::GuestWalk + 1);
	Send(Host, cmd::LeftSkillXYOpcode);
	Check(Hits(Iron), "the player's act ends it for a summon too");

	Fresh(true);
	Enter(Host, 5, 5000);
	Check(!Hits(Host) && Hits(Guest), "the host's arrival does not protect the guest");
	Check(!Hits(Summon) && !Hits(Iron), "with two players the host's summons are safe with him");
	Check(Hits(GuestSummon), "the guest's summon is not");
	Enter(Guest, 5, 5000);
	Check(!Hits(Guest) && Hits(Merc), "with two players the mercenary's owner is not known");
	Frames(arrival::GuestWalk + 1);
	Send(Host, cmd::LeftSkillXYOpcode);
	Check(Hits(Host) && !Hits(Guest), "the host's act does not end the guest's protection");
	Check(Hits(Summon) && !Hits(GuestSummon), "nor that of the guest's summon");
	Send(Guest, cmd::RunXYOpcode);
	Check(Hits(Guest), "the guest's own walk does");
}

void Switch() {
	Fresh();
	Join(Host);
	g_configOn = false;
	g_config.callback(&Context, nullptr, g_config.userData);
	Check(Hits(Host) && Tick(Host) == 300, "the switch turns it off at once");
	Enter(Host, 5, 5000);
	Check(Hits(Host), "and no arrival protects");
	g_configOn = true;
	g_config.callback(&Context, nullptr, g_config.userData);
	Enter(Host, 1, 1000);
	Check(!Hits(Host), "on again, the next arrival protects");
}

}  // namespace

int main() {
	std::setvbuf(stdout, nullptr, _IONBF, 0);  // a crash keeps the lines before it
	plog::Init(&Context, "core-rules");
	WireServices();
	char report[256] {};
	Check(InstallSafeArrival(&Context, report, sizeof(report)), "installs");
	StartRules();
	EndRules();
	EarlyActs();
	Automatic();
	TraceSwitch();
	WhatIsStopped();
	HelpersAndGuests();
	Switch();
	std::printf("%d failures\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
