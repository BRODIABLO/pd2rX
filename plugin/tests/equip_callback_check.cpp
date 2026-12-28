// core-rules' stat callback (BRODIABLO/Diablo#1828): both sides run through the SDK's function wrap on the game's own functions, so
// a unit keeps the callback address D2RCore accepts; each stat still goes where PD2's rule sends it; a refused wrap turns off
// only its own rules. A finished pickup lists the worn items' 0-charge skills again, once each.
#include "../core-rules/item/equip.cpp"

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

	Check(ListenForPickups(&PickupContext) && g_listener.kindMask == 1U << static_cast<uint32_t>(II::ItemChangeKind::PickedUp) &&
	          g_listener.sideMask == 1U << static_cast<uint32_t>(II::ItemSide::Host),
	      "the listener takes finished pickups on the server only");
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

}  // namespace

int main() {
	Wraps();
	Rules();
	Pickups();
	return g_failures == 0 ? 0 : 1;
}
