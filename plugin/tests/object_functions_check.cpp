// pd2rX (BRODIABLO/Diablo#1433): object_functions.cpp against doubles of the loader's services. The rows are the mod's own
// (function_rows.inc).
#include "../core-rules/sdk_functions/object_functions.cpp"

#include <cstdio>
#include <string>

namespace {

namespace of = object_functions;
namespace gf = D2RL::GameFunctions;
namespace world = D2RL::World;

constexpr D2RL::UnitHandle Object = 11, Player = 22;
uint8_t g_object[0x400] {}, g_player[0x400] {}, g_game[0x400] {};
bool g_fault = false;
int g_ranLines = 0;
bool g_unitsGone = false, g_refuseRegister = false;
const char* g_refusedRow = nullptr;
std::string g_order;
std::vector<std::string> g_boundRows;
gf::ObjectOperateCallback g_callback = nullptr;
void* g_userData = nullptr;
world::ObjectOperateListenerRegistration g_listener {};
int g_errors = 0;

void Log(const D2RL::PluginContext*, const char* line) noexcept { g_ranLines += std::strstr(line, " ran for class ") != nullptr ? 1 : 0; }
void Error(const D2RL::PluginContext*, const char*) noexcept { ++g_errors; }

auto __cdecl RegisterObject(const D2RL::PluginContext*, const gf::ObjectFunctionRegistration* r, gf::FunctionHandle* handle) noexcept -> gf::Result {
	if (g_refuseRegister) {
		return gf::Result::LimitReached;
	}
	g_callback = r->operateCallback;
	g_userData = r->userData;
	*handle = 7;
	return gf::Result::Success;
}
auto __cdecl BindRow(const D2RL::PluginContext*, const gf::BindFunctionRequest* r, gf::RowBindingHandle* handle) noexcept -> gf::Result {
	if (g_refusedRow != nullptr && std::strcmp(g_refusedRow, r->rowName) == 0) {
		return gf::Result::AlreadyBound;
	}
	g_boundRows.emplace_back(r->rowName);
	*handle = g_boundRows.size();
	return gf::Result::Success;
}
auto __cdecl Previous(const D2RL::PluginContext*, D2RL::GameFunctions::InvocationToken, gf::CallResult* result) noexcept -> gf::Result {
	g_order += "stock ";
	*result = 1;
	return gf::Result::Success;
}
auto __cdecl NativeUnit(const D2RL::PluginContext* context, D2RL::UnitHandle unit, D2RL::Units::NativeUnitCallback callback,
                        void* user) noexcept -> D2RL::Units::Result {
	if (g_unitsGone) {
		return D2RL::Units::Result::NotFound;
	}
	callback(context, reinterpret_cast<D2RL::Native::Game*>(g_game),
	         reinterpret_cast<D2RL::Native::Unit*>(unit == Object ? g_object : g_player), user);
	return g_fault && unit == Player ? D2RL::Units::Result::CallbackFault : D2RL::Units::Result::Success;
}
auto __cdecl Info(const D2RL::PluginContext*, D2RL::UnitHandle, world::ObjectInfo* info) noexcept -> world::Result {
	info->classId = static_cast<uint32_t>(d2r::At<int32_t>(g_object, d2r::rva::UnitClassId));
	return world::Result::Success;
}
auto __cdecl Listen(const D2RL::PluginContext*, const world::ObjectOperateListenerRegistration* r, world::ListenerHandle*) noexcept -> world::Result {
	g_listener = *r;
	return world::Result::Success;
}

const D2RL::GameFunctionService g_functionsService {.serviceSize = sizeof(D2RL::GameFunctionService), .serviceVersion = D2RL::GameFunctionService::AbiVersion,
                                                    .registerObjectFunction = RegisterObject,
                                                    .bindFunctionToRow = BindRow,
                                                    .callPreviousFunction = Previous};
const D2RL::UnitService g_unitService {.serviceSize = sizeof(D2RL::UnitService), .serviceVersion = D2RL::UnitService::AbiVersion, .withNativeUnit = NativeUnit};
const D2RL::WorldService g_worldService {.serviceSize = sizeof(D2RL::WorldService), .serviceVersion = D2RL::WorldService::AbiVersion,
                                         .getObjectInfo = Info,
                                         .registerObjectOperateListener = Listen};

auto __cdecl Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::GameFunctionService::Id ? static_cast<const void*>(&g_functionsService)
	           : id == D2RL::UnitService::Id       ? static_cast<const void*>(&g_unitService)
	           : id == D2RL::WorldService::Id      ? static_cast<const void*>(&g_worldService)
	                                               : nullptr;
	return *service != nullptr ? D2RL::ServiceQueryResult::Success : D2RL::ServiceQueryResult::Unavailable;
}

auto Same(const ObjectOperate* args) noexcept -> bool {
	return args->object == reinterpret_cast<d2r::Unit*>(g_object) && args->player == reinterpret_cast<d2r::Unit*>(g_player) &&
	       args->game == reinterpret_cast<d2r::Game*>(g_game) && args->playerHandle == Player;
}
auto Operate(ObjectOperate* args) noexcept -> int32_t {
	g_order += Same(args) ? "ours " : "wrong-units ";
	return 1;
}
void After(ObjectOperate* args, int32_t result) noexcept { g_order += Same(args) && result == 1 ? "after " : "wrong-after "; }

auto Call() -> gf::CallResult {
	const gf::ObjectOperateCall call {.structSize = gf::ObjectOperateCallSize, .object = Object, .actor = Player};
	g_order.clear();
	return g_callback(nullptr, &call, g_userData);
}

auto Choose(int32_t classId, world::OperationDecision before) -> world::OperationDecision {
	*reinterpret_cast<int32_t*>(g_object + d2r::rva::UnitClassId) = classId;
	const world::ObjectOperateEvent event {.structSize = world::ObjectOperateEventSize, .operateFunction = 4, .object = Object, .player = Player};
	world::OperationEdit edit {.structSize = world::OperationEditSize, .action = before};
	g_order.clear();
	(void)g_listener.callback(nullptr, &event, &edit, g_listener.userData);
	return edit.action;
}

}  // namespace

int main() {
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	const D2RL::PluginApi api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Error, .queryService = Query};
	const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize, .api = &api};
	plog::Init(&context, "object functions check");
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	using world::OperationDecision;

	check("the Temple's chest keeps the chest OperateFn that Auto Interact reads", of::TxtOperateFn(623) == 4);
	check("the Cold Plains waypoint is a waypoint row, row 0 has no function", of::TxtOperateFn(119) == 23 && of::TxtOperateFn(0) == 0);

	check("the map portals bind", of::Replace(&context, "mapPortal", 60, Operate));
	check("every row that names 60 is bound", g_boundRows.size() == 8 && g_boundRows.front() == "xactportal_red" && g_boundRows.back() == "Trophy Case");
	check("a bound function runs instead of stock", Call() == 1 && g_order == "ours ");
	g_unitsGone = true;
	check("without native units it operates nothing", Call() == 0 && g_order.empty());
	g_unitsGone = false;

	g_ranLines = 0;
	(void)Call();
	(void)Call();
	check("a repeated use writes no second line", g_ranLines == 0);
	g_fault = true;
	g_errors = 0;
	(void)Call();
	(void)Call();
	check("a fault is reported once, not as a run", g_errors == 1 && g_ranLines == 0);
	g_fault = false;

	g_boundRows.clear();
	check("the waypoints bind", of::Wrap(&context, "sharedWaypoints", 23, Operate, After) && g_boundRows.size() > 15);
	check("a wrap runs before, stock, after", Call() == 1 && g_order == "ours stock after ");
	g_unitsGone = true;
	check("a wrap without native units still runs stock", Call() == 1 && g_order == "stock ");
	g_unitsGone = false;

	check("the chest registers", of::Intercept(&context, "templeChest", 623, Operate));
	check("its row is handled", Choose(623, OperationDecision::Native) == OperationDecision::Handled && g_order == "ours ");
	check("another chest stays stock", Choose(5, OperationDecision::Native) == OperationDecision::Native && g_order.empty());
	check("another plugin's refusal stands", Choose(623, OperationDecision::Deny) == OperationDecision::Deny && g_order.empty());

	g_unitsGone = true;
	check("a chest without native units goes to stock", Choose(623, OperationDecision::Native) == OperationDecision::Native && g_order.empty());
	g_unitsGone = false;
	g_fault = true;
	check("a chest that faulted part way is refused, not opened twice", Choose(623, OperationDecision::Native) == OperationDecision::Deny);
	g_fault = false;

	g_refusedRow = "WaypointOutsideAct1";
	check("a wrap with one refused row still serves the others", of::Wrap(&context, "sharedWaypoints", 23, Operate, After));
	g_refusedRow = "ZharTomeObject";
	g_errors = 0;
	check("a refused row is reported and the others bind", !of::Replace(&context, "zharSeal", 64, Operate) && g_errors == 1);
	g_refuseRegister = true;
	g_errors = 0;
	check("a refused registration is reported", !of::Replace(&context, "eventAltar", 35, Operate) && g_errors == 1);

	std::printf(fail == 0 ? "all passed\n" : "%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
