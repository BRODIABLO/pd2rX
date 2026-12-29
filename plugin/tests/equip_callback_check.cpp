// core-rules' stat callback (BRODIABLO/Diablo#1828): both sides run through the SDK's function wrap on the game's own functions, so
// a unit keeps the callback address D2RCore accepts; each stat still goes where PD2's rule sends it; a refused wrap turns off
// only its own rules. A finished pickup lists the worn items' 0-charge skills again, once each, and selects again the one it took
// off a hand, unless the player chose another skill, Attack too, the item came off or the player left. Only what that pickup
// took off is remembered: not an earlier clear, nor another plugin's (BRODIABLO/Diablo#1942).
#include "../core-rules/item/equip.cpp"

#include <D2RLPlugin/client_commands.h>
#include <D2RLPlugin/network.h>

#include <utility>
#include <vector>

// Defined in the item files this check does not build
namespace itemrules {
const D2RL::PluginContext* g_context = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
std::vector<uint32_t> g_refreshed;
auto RefreshOpBase(Unit*, uint32_t stat) noexcept -> void { g_refreshed.push_back(stat); }
// A test unit's first dword is its charges, max << 8 as in the stat
auto StatOf(Unit* unit, int32_t, int32_t) noexcept -> int32_t { return unit != nullptr ? At<int32_t>(unit, 0) : 1; }
auto DataTables(uint32_t) noexcept -> const uint8_t* {
	static const uint8_t tables[16] {};
	return tables;
}
auto LayerShift(uint32_t) noexcept -> uint32_t { return 6; }
auto LayerMask(uint32_t) noexcept -> uint32_t { return 63; }
}  // namespace itemrules

using namespace itemrules;

namespace {

namespace mut = D2RL::Mutations;
int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

struct Call {
	uint64_t statLayer;
	int32_t oldValue, newValue;
};
std::vector<Call> g_calls;
auto Next(Game*, Unit*, Unit*, uint64_t statLayer, int32_t oldValue, int32_t newValue) noexcept -> uint64_t {
	g_calls.push_back({statLayer, oldValue, newValue});
	return 7;
}

std::vector<mut::FunctionWrapRequest> g_requests;
int g_commits = 0, g_refuseCommit = 0, g_cancelled = 0, g_reverted = 0;
bool g_noNext = false;
D2RL::MutationService g_mutations {};

auto Query(const D2RL::PluginContext*, D2RL::ServiceId, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = &g_mutations;
	return D2RL::ServiceQueryResult::Success;
}

const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize, .queryService = Query};
const D2RL::PluginContext Context {.contextSize = D2RL::PluginContextSize, .api = &Api};

void Service() {
	g_mutations.serviceSize = D2RL::MutationServiceSize;
	g_mutations.serviceVersion = D2RL::MutationService::AbiVersion;
	g_mutations.beginTransaction = [](const D2RL::PluginContext*, mut::TransactionHandle*) noexcept { return mut::Result::Success; };
	g_mutations.stageFunctionWrap = [](const D2RL::PluginContext*, mut::TransactionHandle, const mut::FunctionWrapRequest* request,
	                                   mut::OperationHandle*) noexcept {
		g_requests.push_back(*request);
		return mut::Result::Success;
	};
	g_mutations.commit = [](const D2RL::PluginContext*, mut::TransactionHandle, mut::CommitResult*) noexcept {
		return ++g_commits == g_refuseCommit ? mut::Result::CommitFailed : mut::Result::Success;
	};
	g_mutations.cancelTransaction = [](const D2RL::PluginContext*, mut::TransactionHandle) noexcept {
		++g_cancelled;
		return mut::Result::Success;
	};
	g_mutations.revertTransaction = [](const D2RL::PluginContext*, mut::TransactionHandle) noexcept {
		++g_reverted;
		return mut::Result::Success;
	};
	g_mutations.getFunctionWrapNext = [](const D2RL::PluginContext*, mut::TransactionHandle, mut::OperationHandle, void** next) noexcept {
		*next = g_noNext ? nullptr : reinterpret_cast<void*>(&Next);
		return mut::Result::Success;
	};
}

void Wraps() {
	Service();
	StatCallbackFn next = nullptr;
	Check(WrapStatCallback<StatCallbackFn>(&Context, "stat callback", 0x46fdd0, EquipStatCallback, &next) && next == &Next,
	      "the wrap returns the next layer");
	Check(g_requests.size() == 1 && g_requests[0].structSize == mut::FunctionWrapRequestSize && g_requests[0].functionRva == 0x46fdd0 &&
	          g_requests[0].expectedRevision == 1 && g_requests[0].flags == 0 && g_requests[0].priority == 0 &&
	          g_requests[0].wrapper == reinterpret_cast<void*>(&EquipStatCallback),
	      "it names the game's own function and the reviewed revision");
	next = nullptr;
	g_refuseCommit = g_commits + 1;
	Check(!WrapStatCallback<StatCallbackFn>(&Context, "stat callback", 0x46fdd0, EquipStatCallback, &next) && next == nullptr &&
	          g_cancelled == 1 && g_reverted == 0,
	      "a refused wrap is cancelled");
	g_noNext = true;
	Check(!WrapStatCallback<StatCallbackFn>(&Context, "stat callback", 0x46fdd0, EquipStatCallback, &next) && next == nullptr &&
	          g_reverted == 1,
	      "a wrap with no next layer is taken out again");
	g_noNext = false;
	g_mutations.serviceSize = D2RL::MutationServiceStageRelayFieldEnd;
	Check(!WrapStatCallback<StatCallbackFn>(&Context, "stat callback", 0x46fdd0, EquipStatCallback, &next),
	      "a loader without the service is refused");
	Service();
}

auto Key(uint32_t stat, uint32_t layer) -> uint64_t { return static_cast<uint64_t>(stat) << 32 | layer; }

void Rules() {
	alignas(16) uint8_t unitBytes[0x400] {};
	Unit* unit = reinterpret_cast<Unit*>(unitBytes);
	g_statCallbackNext = &Next;
	g_calls.clear();
	Check(EquipStatCallback(nullptr, unit, nullptr, Key(39, 5), 1, 2) == 7 && g_calls.size() == 1 && g_calls[0].statLayer == Key(39, 5) &&
	          g_calls[0].oldValue == 1 && g_calls[0].newValue == 2 && g_refreshed.empty(),
	      "another stat passes unchanged");
	g_calls.clear();
	EquipStatCallback(nullptr, unit, nullptr, Key(375, 624), 0, 11);
	Check(g_calls.size() == 2 && g_calls[0].statLayer == Key(97, 624) && g_calls[1].statLayer == Key(151, 624) && g_calls[1].newValue == 11,
	      "a skill while equipped goes on the skill list, then starts as an item aura");
	g_calls.clear();
	EquipStatCallback(nullptr, unit, nullptr, Key(72, 0), 0, 1);
	EquipStatCallback(nullptr, unit, nullptr, Key(6, 0), 0, 1);
	Check(g_calls.empty() && g_refreshed == std::vector<uint32_t> {368, 369}, "durability and life only recount the op bases");
	EquipStatCallback(nullptr, unit, nullptr, Key(7, 0), 0, 1);
	Check(g_calls.size() == 1 && g_refreshed.size() == 3 && g_refreshed[2] == 369, "maximum life also runs the next layer");
	g_clientStatCallbackNext = reinterpret_cast<ClientStatCallbackFn>(&Next);
	g_calls.clear();
	Check(ClientStatCallback(nullptr, unit, nullptr, Key(204, 1), 1, 0) == 7 && g_calls.size() == 1 && g_calls[0].statLayer == Key(204, 1),
	      "the client side passes a charged skill it does not keep");
}

// One player with a staff at 0 charges, a helm at 2, a shield at 0 whose stats it does not get, and a staff on the other weapon set
struct TestUnit {
	alignas(16) uint8_t bytes[0x400] {};
	Unit* unit = reinterpret_cast<Unit*>(bytes);
};
TestUnit g_player, g_staff, g_helm, g_shield, g_swapped;
void Put(TestUnit& unit, size_t offset, int32_t value) { std::memcpy(unit.bytes + offset, &value, sizeof(value)); }
struct Added {
	Unit* unit;
	uint32_t item;
	int32_t skill, level, charges, remove;
};
std::vector<Added> g_added;
int g_visits = 0;
D2RL::ItemInteractions::ItemChangeListener g_listener {};
D2RL::UnitService g_unitService {};
D2RL::ItemInteractionService g_itemService {};
bool g_refuseListener = false;

template <typename Fn>
void Fake(sigscan::Entry& entry, Fn* fn) {
	entry.address = reinterpret_cast<decltype(entry.address)>(fn);
	entry.state = sigscan::State::Ok;
}

auto QueryPickups(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::UnitService::Id ? static_cast<const void*>(&g_unitService) : &g_itemService;
	return D2RL::ServiceQueryResult::Success;
}
const D2RL::PluginApi PickupApi {.apiSize = D2RL::PluginApiSize, .queryService = QueryPickups};
const D2RL::PluginContext PickupContext {.contextSize = D2RL::PluginContextSize, .api = &PickupApi};

void Pickups() {
	namespace II = D2RL::ItemInteractions;
	g_unitService.serviceSize = D2RL::UnitServiceSize;
	g_unitService.serviceVersion = D2RL::UnitService::AbiVersion;
	g_unitService.withNativeUnit = [](const D2RL::PluginContext* context, D2RL::UnitHandle, D2RL::Units::NativeUnitCallback callback,
	                                  void* data) noexcept {
		++g_visits;
		callback(context, nullptr, reinterpret_cast<D2RL::Native::Unit*>(g_player.unit), data);
		return D2RL::Units::Result::Success;
	};
	g_itemService.serviceSize = D2RL::ItemInteractionServiceSize;
	g_itemService.serviceVersion = D2RL::ItemInteractionService::AbiVersion;
	g_itemService.registerItemChangeListener = [](const D2RL::PluginContext*, const II::ItemChangeListener* listener,
	                                              II::ListenerHandle*) noexcept {
		g_listener = *listener;
		return g_refuseListener ? II::Result::Unavailable : II::Result::Success;
	};
	Fake(d2r::sig::UnitInventory, +[](Unit*, const char*, int32_t) noexcept -> void* { return &g_player; });
	Fake(d2r::sig::InventoryBodyItem, +[](void*, int32_t loc) noexcept -> Unit* {
		return loc == 1 ? g_helm.unit : loc == 4 ? g_staff.unit : loc == 5 ? g_shield.unit : loc == 11 ? g_swapped.unit : nullptr;
	});
	Fake(d2r::sig::UnitStatEntries, +[](Unit*, uint32_t stat, pd2::mapstack::Entry* out, int32_t) noexcept -> int32_t {
		out[0] = {429 << 6 | 1, static_cast<int32_t>(stat), 0, 0};
		return stat == StatChargedSkill ? 1 : 0;
	});
	Fake(d2r::sig::UnitDataFlag, +[](Unit*) noexcept -> uint8_t { return 1; });
	g_statOwner = [](Unit* item, void*) noexcept -> Unit* { return item == g_shield.unit ? nullptr : g_player.unit; };
	const auto add = +[](Unit* unit, uint32_t item, int32_t skill, int32_t level, int32_t charges, int32_t remove) noexcept -> void* {
		g_added.push_back({unit, item, skill, level, charges, remove});
		return nullptr;
	};
	Put(g_staff, 0, 3 << 8);
	Put(g_helm, 0, 3 << 8 | 2);
	Put(g_staff, d2r::rva::UnitIdField, 77);

	Check(ListenForPickups(&PickupContext) && g_listener.kindMask == (1U << 2 | 1U << 5 | 1U << 6) &&
	          g_listener.sideMask == 1U << static_cast<uint32_t>(II::ItemSide::Host),
	      "the listener takes finished pickups, and items put on or taken off, on the server only");
	II::ItemChangeEvent event {.structSize = II::ItemChangeEventSize, .kind = II::ItemChangeKind::PickedUp, .player = 5};
	g_itemSkill = nullptr;
	g_listener.callback(&PickupContext, &event, nullptr);
	Check(g_visits == 0 && g_added.empty(), "with the 0-charge rule off a pickup does nothing");
	g_itemSkill = add;
	g_listener.callback(&PickupContext, &event, nullptr);
	Check(g_visits == 1 && g_added.size() == 1 && g_added[0].unit == g_player.unit && g_added[0].item == 77 && g_added[0].skill == 429 &&
	          g_added[0].level == 1 && g_added[0].charges == 0 && g_added[0].remove == 0,
	      "a pickup lists the worn staff's 0-charge skill once; charged, inactive and swapped items stay as they are");
	event.player = 0;
	g_listener.callback(&PickupContext, &event, nullptr);
	Check(g_visits == 1 && g_added.size() == 1, "a change without a player does nothing");
	g_refuseListener = true;
	Check(!ListenForPickups(&PickupContext), "a refused listener is reported");
	g_itemSkill = nullptr;
}

// The same player and staff through the SDK's selection notices; unit handles 5 and 77
D2RL::CombatService g_combatService {};
D2RL::SkillService g_skillService {};
D2RL::LifecycleService g_lifecycleService {};
D2RL::ThreadService g_threadService {};
D2RL::NetworkService g_networkService {};
D2RL::Network::ClientCommandObserverRegistration g_commands {};
D2RL::Combat::Result g_selectResult = D2RL::Combat::Result::Success;
int g_errors = 0;
D2RL::Combat::ActiveSkillListener g_selection {};
D2RL::Lifecycle::HostPlayerListener g_leaving {};
D2RL::Skills::ActiveSkill g_hands[2] {};
D2RL::Threads::Callback g_queued = nullptr;
void* g_queuedData = nullptr;
struct Selected {
	D2RL::UnitHandle player, item;
	uint32_t hand, skill;
};
std::vector<Selected> g_selected;

auto QuerySelections(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::CombatService::Id  ? static_cast<const void*>(&g_combatService)
	           : id == D2RL::SkillService::Id ? static_cast<const void*>(&g_skillService)
	           : id == D2RL::NetworkService::Id ? static_cast<const void*>(&g_networkService)
	                                          : &g_lifecycleService;
	return D2RL::ServiceQueryResult::Success;
}
const D2RL::PluginApi SelectionApi {.apiSize = D2RL::PluginApiSize,
                                    .logError = [](const D2RL::PluginContext*, const char*) noexcept { ++g_errors; },
                                    .queryService = QuerySelections};
const D2RL::PluginContext SelectionContext {.contextSize = D2RL::PluginContextSize, .api = &SelectionApi};

using Reason = D2RL::Combat::ActiveSkillReason;
constexpr D2RL::Skills::ActiveSkill Blink {.skillId = 429, .ownerItem = 77}, Attack {.skillId = 0}, Learned {.skillId = 54};
void Select(uint32_t hand, D2RL::Skills::ActiveSkill after, Reason reason, uint32_t flags = 0) {
	const D2RL::Combat::ActiveSkillEvent event {.structSize = D2RL::Combat::ActiveSkillEventSize,
	                                            .flags = flags,
	                                            .unit = 5,
	                                            .hand = static_cast<D2RL::Combat::SkillHand>(hand),
	                                            .reason = reason,
	                                            .before = g_hands[hand],
	                                            .after = after};
	g_selection.callback(&SelectionContext, &event, nullptr);
	if (flags == 0) {
		g_hands[hand] = after;
	}
}
void Change(D2RL::ItemInteractions::ItemChangeKind kind, D2RL::UnitHandle item) {
	const D2RL::ItemInteractions::ItemChangeEvent event {
		.structSize = D2RL::ItemInteractions::ItemChangeEventSize, .kind = kind, .item = item, .player = 5};
	g_listener.callback(&PickupContext, &event, nullptr);
}
// The client's select command for Attack, once the host handled it. On a hand that already holds Attack no notice comes with it.
void PickAttack(D2RL::Network::ClientCommandFlags flags = D2RL::Network::ClientCommandFlags::Handled, D2RL::PlayerHandle player = 50) {
	const uint8_t bytes[9] {D2RL::ClientCommands::SetSkillOpcode};
	const D2RL::Network::ClientCommandEvent event {.structSize = sizeof(D2RL::Network::ClientCommandEvent),
	                                               .opcode = bytes[0],
	                                               .size = sizeof(bytes),
	                                               .bytes = bytes,
	                                               .flags = flags,
	                                               .player = player};
	if (g_commands.callback != nullptr) {
		g_commands.callback(&SelectionContext, &event, nullptr);
	}
}
// The game's next update
void Update() {
	if (const auto queued = std::exchange(g_queued, nullptr); queued != nullptr) {
		queued(&SelectionContext, g_queuedData);
	}
}
void Reset() {
	for (HeldSkills& held : g_held) {
		held = {};
	}
	g_selected.clear();
	g_queued = nullptr;
	g_hands[0] = g_hands[1] = Attack;
}

void Selections() {
	using Kind = D2RL::ItemInteractions::ItemChangeKind;
	g_combatService.serviceSize = D2RL::CombatServiceSize;
	g_combatService.serviceVersion = D2RL::CombatService::AbiVersion;
	g_combatService.registerActiveSkillListener = [](const D2RL::PluginContext*, const D2RL::Combat::ActiveSkillListener* listener,
	                                                 D2RL::Combat::ListenerHandle*) noexcept {
		g_selection = *listener;
		return D2RL::Combat::Result::Success;
	};
	g_combatService.setActiveSkill = [](const D2RL::PluginContext*, D2RL::UnitHandle player, D2RL::Combat::SkillHand hand, uint32_t skill,
	                                    D2RL::UnitHandle item) noexcept {
		g_selected.push_back({player, item, static_cast<uint32_t>(hand), skill});
		if (g_selectResult != D2RL::Combat::Result::Success) {
			return g_selectResult;
		}
		Select(static_cast<uint32_t>(hand), {.skillId = skill, .ownerItem = item}, Reason::Plugin);
		return D2RL::Combat::Result::Success;
	};
	g_skillService.serviceSize = D2RL::SkillServiceSize;
	g_skillService.serviceVersion = D2RL::SkillService::AbiVersion;
	g_skillService.getActiveSkills = [](const D2RL::PluginContext*, D2RL::UnitHandle, D2RL::Skills::ActiveSkills* skills) noexcept {
		skills->left = g_hands[0];
		skills->right = g_hands[1];
		return D2RL::Units::Result::Success;
	};
	g_lifecycleService.serviceSize = D2RL::LifecycleServiceSize;
	g_lifecycleService.serviceVersion = D2RL::LifecycleService::AbiVersion;
	g_lifecycleService.registerHostPlayerListener = [](const D2RL::PluginContext*, const D2RL::Lifecycle::HostPlayerListener* listener,
	                                                   D2RL::Lifecycle::ListenerHandle*) noexcept {
		g_leaving = *listener;
		return D2RL::Lifecycle::Result::Success;
	};
	g_threadService.runOnGameThread = [](const D2RL::PluginContext*, D2RL::Threads::Callback callback, void* data) noexcept {
		g_queued = callback;
		g_queuedData = data;
		return D2RL::Threads::Result::Success;
	};
	g_networkService.serviceSize = D2RL::NetworkServiceSize;
	g_networkService.serviceVersion = D2RL::NetworkService::AbiVersion;
	g_networkService.observeClientCommands = [](const D2RL::PluginContext*, const D2RL::Network::ClientCommandObserverRegistration* observer,
	                                            D2RL::Network::ClientCommandObserverHandle*) noexcept {
		g_commands = *observer;
		return D2RL::Network::Result::Success;
	};
	g_unitService.handleFromPlayer = [](const D2RL::PluginContext*, D2RL::PlayerHandle player, D2RL::UnitHandle* unit) noexcept {
		*unit = player / 10;
		return D2RL::Units::Result::Success;
	};
	plog::Init(&SelectionContext, "check");
	g_threads = &g_threadService;
	g_itemSkill = [](Unit*, uint32_t, int32_t, int32_t, int32_t, int32_t) noexcept -> void* { return nullptr; };
	Check(ListenForSelections(&SelectionContext) && g_selection.callback != nullptr &&
	          g_leaving.events == D2RL::Lifecycle::HostEventBit(D2RL::Lifecycle::HostEventKind::PlayerLeaving),
	      "the selection and leave listeners are registered");

	for (uint32_t hand = 0; hand < 2; ++hand) {
		Reset();
		g_hands[hand] = Blink;  // selected before the listener saw anything, as on entering a game
		Select(hand, Attack, Reason::ItemRemoved);
		Change(Kind::PickedUp, 90);
		const bool waited = g_selected.empty();
		Update();
		Check(waited && g_selected.size() == 1 && g_selected[0].player == 5 && g_selected[0].hand == hand && g_selected[0].skill == 429 &&
		          g_selected[0].item == 77 && g_hands[1 - hand].skillId == 0,
		      hand == 0 ? "a pickup that emptied the left hand selects the skill again there, once it is over"
		                : "a pickup that emptied the right hand selects the skill again there, once it is over");
		Select(hand, Attack, Reason::ItemRemoved);
		Change(Kind::PickedUp, 91);
		Update();
		Check(g_selected.size() == 2, "a second pickup does the same");
	}

	for (const bool seen : {true, false}) {
		Reset();
		if (seen) {
			Select(1, Blink, Reason::Command);
		}
		g_hands[1] = Blink;
		Change(Kind::PickedUp, 90);
		Select(1, Attack, Reason::ItemRemoved);
		Update();
		Check(g_selected.size() == 1 && g_hands[1].skillId == 429, "so does one whose clear is reported after the pickup, as D2RLoader 1.4.2 does");
	}

	Reset();
	Select(1, Blink, Reason::Command);
	Change(Kind::PickedUp, 90);
	Update();
	Check(g_selected.empty(), "a pickup that left the skill in hand selects nothing");

	const auto stays = [](D2RL::Skills::ActiveSkill chosen, bool afterPickup) {
		Reset();
		Select(1, Blink, Reason::Command);
		if (afterPickup) {
			Select(1, Attack, Reason::ItemRemoved);
			Change(Kind::PickedUp, 90);
			Select(1, chosen, Reason::Command);
		} else {
			Select(1, chosen, Reason::Command);
			Change(Kind::PickedUp, 90);
		}
		Update();
		return g_selected.empty() && g_hands[1].skillId == chosen.skillId;
	};
	Check(stays(Learned, false) && stays(Attack, false), "a skill the player chose before the pickup stays, Attack too");
	Check(stays(Learned, true), "a skill the player chose before the next update stays");

	Reset();
	Select(1, Blink, Reason::Command);
	Select(1, Attack, Reason::ItemRemoved);
	Update();
	Change(Kind::PickedUp, 90);
	Update();
	Check(g_selected.empty(), "a hand the game emptied before the pickup, the item still worn, keeps Attack");

	for (const bool clearFirst : {true, false}) {
		Reset();
		Select(1, Blink, Reason::Command);
		if (clearFirst) {
			Select(1, Attack, Reason::ItemRemoved);
		}
		Change(Kind::PickedUp, 90);
		if (!clearFirst) {
			Select(1, Attack, Reason::ItemRemoved);
		}
		PickAttack();
		Update();
		Check(g_selected.empty(), "Attack picked between the pickup and the next update stays, though the hand does not change");
	}
	const auto returns = [](auto between) {
		Reset();
		Select(1, Blink, Reason::Command);
		Change(Kind::PickedUp, 90);
		Select(1, Attack, Reason::ItemRemoved);
		between();
		Update();
		return g_selected.size() == 1 && g_hands[1].skillId == 429;
	};
	Check(returns([] { PickAttack(D2RL::Network::ClientCommandFlags::Ignored); }), "a select command the host ignored is no choice");
	Check(returns([] { PickAttack(D2RL::Network::ClientCommandFlags::Handled, 60); }), "nor is another player's");

	for (const Reason reason : {Reason::Plugin, Reason::Other}) {
		Reset();
		Select(1, Blink, Reason::Command);
		Select(1, Attack, reason);
		Change(Kind::PickedUp, 90);
		Update();
		const bool before = g_selected.empty();
		Reset();
		Select(1, Blink, Reason::Command);
		Change(Kind::PickedUp, 90);
		Select(1, Attack, reason);
		Update();
		Check(before && g_selected.empty(), reason == Reason::Plugin ? "a hand another plugin emptied stays empty" : "so does one emptied for an unnamed reason");
	}

	for (const D2RL::Combat::Result result : {D2RL::Combat::Result::NotFound, D2RL::Combat::Result::Refused}) {
		g_errors = 0;
		g_selectResult = result;
		(void)returns([] {});
		g_selectResult = D2RL::Combat::Result::Success;
		const bool expected = result == D2RL::Combat::Result::NotFound;
		Check(g_selected.size() == 1 && g_errors == (expected ? 0 : 1),
		      expected ? "a skill that is gone (NotFound) logs no error" : "any other refusal logs one");
	}

	Reset();
	g_hands[1] = Blink;
	Select(1, Attack, Reason::ItemRemoved);
	Change(Kind::Unequipped, 77);
	Change(Kind::PickedUp, 90);
	Update();
	Check(g_selected.empty(), "the item taken off drops the memory");
	Reset();
	Change(Kind::Unequipped, 77);
	g_hands[1] = Blink;
	Select(1, Attack, Reason::ItemRemoved);
	Change(Kind::Equipped, 77);
	Change(Kind::PickedUp, 90);
	Update();
	Check(g_selected.empty(), "so does putting it on again, when the hand was emptied after the item came off");

	Reset();
	g_hands[1] = Blink;
	Select(1, Attack, Reason::ItemRemoved);
	const D2RL::Lifecycle::HostPlayerEvent left {.kind = D2RL::Lifecycle::HostEventKind::PlayerLeaving, .unit = 5};
	g_leaving.callback(&SelectionContext, &left, nullptr);
	Change(Kind::PickedUp, 90);
	Update();
	Check(g_selected.empty() && HeldBy(5) == nullptr, "a player who leaves drops the memory");

	Reset();
	g_hands[1] = Blink;
	Select(1, Attack, Reason::ItemRemoved, D2RL::Combat::SkillEventClient);
	Check(HeldBy(5) == nullptr, "the client's notices are not used");

	constexpr auto onlySelect = D2RL::ClientCommands::MakeOpcodeMask(D2RL::ClientCommands::SetSkillOpcode);
	Check(std::memcmp(&g_commands.opcodes, &onlySelect, sizeof(onlySelect)) == 0, "only the select command is watched");
	g_networkService.serviceSize = D2RL::NetworkServiceObserveClientCommandsFieldEnd - 1;
	Check(!ListenForSelections(&SelectionContext), "a loader without the command observer is reported");
	g_networkService.serviceSize = D2RL::NetworkServiceSize;
	g_combatService.serviceSize = D2RL::CombatServiceRegisterActiveSkillListenerFieldEnd;
	Check(!ListenForSelections(&SelectionContext), "a loader without setActiveSkill is reported");
	plog::Init(nullptr, nullptr);
	g_itemSkill = nullptr;
	g_threads = nullptr;
}

}  // namespace

int main() {
	Wraps();
	Rules();
	Pickups();
	Selections();
	return g_failures == 0 ? 0 : 1;
}
