// pd2rX (BRODIABLO/Diablo#1433): runs PD2's object functions on D2RLoader 1.4.2.
//
// From 1.4.2 the game reads the loader's own copy of the object operate table, so a pointer written into D2R's table never
// runs. A function goes to its objects in one of two ways:
// - Replace and Wrap register it with the SDK's GameFunction service and bind it to every row of the mod's objects.txt that
//   names its number (function_rows.py lists them at build time, so a table sync needs no edit here). The loader then
//   writes its own number into those rows' compiled OperateFn. D2R and the loader compare that cell with no number we bind
//   (23, 35, 60, 64); our own code asks TxtOperateFn.
// - Intercept answers the World service's operate decision for one row and leaves the compiled cell alone. The Temple's
//   chest needs this: Auto Pickup's Auto Interact knows a chest by a compiled OperateFn of 4.
// Order on one object: the decision (Intercept) comes first, then the bound function, then stock. No row has two.
// The compiled cell is one byte and each bound row takes a loader number per table bank, so rows are not bound needlessly.
#include "object_functions.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/game_functions.h>
#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/units.h>
#include <D2RLPlugin/world.h>

#include "log.h"

#include <cstring>
#include <iterator>
#include <vector>

namespace object_functions {
namespace {

namespace gf = D2RL::GameFunctions;
namespace dt = D2RL::DataTables;
namespace world = D2RL::World;

struct Row {
	int32_t id, number;
	const char* key;
};
constexpr Row Rows[] = {
#define FUNCTION_ROW(column, number, key)
#define OBJECT_ROW(id, number, key) {id, number, key},
#include "function_rows.inc"
#undef OBJECT_ROW
#undef FUNCTION_ROW
};

struct Binding {
	const char* key;
	gf::RowBindingHandle handle;
};

struct Function {
	const char* name = nullptr;
	int32_t classId = -1;  // Intercept's row
	OperateFn operate = nullptr;
	AfterFn after = nullptr;  // set: a wrap, and `operate` runs before stock
	std::vector<Binding> bindings {};
};

constexpr int MaxFunctions = 8;
Function g_functions[MaxFunctions];  // the callbacks' userData: never moved
int g_count = 0;
const D2RL::GameFunctionService* g_service = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::WorldService* g_world = nullptr;

struct Visit {
	D2RL::UnitHandle player;
	ObjectOperate args {};
	OperateFn operate;
	AfterFn after;
	int32_t result;
	bool ran = false;
};

void __cdecl WithPlayer(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* player, void* user) noexcept {
	auto& visit = *static_cast<Visit*>(user);
	visit.args.game = reinterpret_cast<d2r::Game*>(game);
	visit.args.player = reinterpret_cast<d2r::Unit*>(player);
	visit.ran = true;
	if (visit.after != nullptr) {
		visit.after(&visit.args, visit.result);
	} else {
		visit.result = visit.operate(&visit.args);
	}
}

void __cdecl WithObject(const D2RL::PluginContext* context, D2RL::Native::Game*, D2RL::Native::Unit* object, void* user) noexcept {
	auto& visit = *static_cast<Visit*>(user);
	visit.args.object = reinterpret_cast<d2r::Unit*>(object);
	visit.args.classId = d2r::At<int32_t>(visit.args.object, d2r::rva::UnitClassId);
	(void)g_units->withNativeUnit(context, visit.player, WithPlayer, user);
}

// Runs one of the function's steps with the native units; false when the service has them no more
auto Run(const D2RL::PluginContext* context, D2RL::UnitHandle object, Visit& visit) noexcept -> bool {
	const auto found = g_units->withNativeUnit(context, object, WithObject, &visit);
	return found == D2RL::Units::Result::Success && visit.ran;
}

// The class for the log, also when the step did not run
auto ClassOf(const D2RL::PluginContext* context, D2RL::UnitHandle object) noexcept -> int32_t {
	world::ObjectInfo info {.structSize = world::ObjectInfoSize};
	return g_world->getObjectInfo(context, object, &info) == world::Result::Success ? static_cast<int32_t>(info.classId) : -1;
}

auto __cdecl RunBound(const D2RL::PluginContext* context, const gf::ObjectOperateCall* call, void* userData) noexcept -> gf::CallResult {
	const auto& function = *static_cast<const Function*>(userData);
	const int32_t classId = ClassOf(context, call->object);
	Visit visit {.player = call->actor, .operate = function.operate, .after = nullptr, .result = 0};
	const bool ran = Run(context, call->object, visit);
	if (!ran) {
		plog::Error("objects: %s did not run for class %d: no native units", function.name, classId);
	}
	if (function.after == nullptr) {
		if (ran) {
			plog::Info("objects: %s ran for class %d, result %d", function.name, classId, visit.result);
		}
		return static_cast<gf::CallResult>(visit.result);
	}
	gf::CallResult stock = 0;
	const gf::Result previous = g_service->callPreviousFunction(context, call->call, &stock);
	if (previous != gf::Result::Success) {
		plog::Error("objects: %s could not run stock for class %d (%u)", function.name, classId, static_cast<uint32_t>(previous));
		return 0;
	}
	if (ran) {
		Visit after {.player = call->actor, .operate = nullptr, .after = function.after, .result = static_cast<int32_t>(stock)};
		if (!Run(context, call->object, after)) {
			plog::Error("objects: %s did not finish for class %d: no native units", function.name, classId);
		}
		plog::Info("objects: %s ran for class %d, stock result %d", function.name, classId, static_cast<int32_t>(stock));
	}
	return stock;
}

auto __cdecl Decide(const D2RL::PluginContext* context, const world::ObjectOperateEvent* event, world::OperationEdit* decision,
                    void* userData) noexcept -> world::Result {
	const auto& function = *static_cast<const Function*>(userData);
	if (decision->action != world::OperationDecision::Native || ClassOf(context, event->object) != function.classId) {
		return world::Result::Success;
	}
	Visit visit {.player = event->player, .operate = function.operate, .after = nullptr, .result = 0};
	if (!Run(context, event->object, visit)) {
		plog::Error("objects: %s did not run for class %d: no native units; stock runs", function.name, function.classId);
		return world::Result::Success;
	}
	decision->action = visit.result != 0 ? world::OperationDecision::Handled : world::OperationDecision::Deny;
	plog::Info("objects: %s ran for class %d, result %d", function.name, function.classId, visit.result);
	return world::Result::Success;
}

// Each table load: which rows took their function
void __cdecl OnTablesLoaded(const D2RL::PluginContext* context, const D2RL::Lifecycle::DataTablesLoadedEvent*, void*) noexcept {
	for (int f = 0; f < g_count; ++f) {
		const Function& function = g_functions[f];
		if (function.bindings.empty()) {
			continue;
		}
		int active[2] = {};
		constexpr dt::Bank Banks[2] = {dt::Bank::Lod, dt::Bank::Rotw};  // Classic shares LoD's rows
		for (int b = 0; b < 2; ++b) {
			for (const Binding& binding : function.bindings) {
				gf::RowBindingInfo info {.structSize = gf::RowBindingInfoSize};
				const gf::Result read = g_service->getRowBindingInfo(context, binding.handle, Banks[b], &info);
				if (read == gf::Result::Success && info.state == gf::RowBindingState::Active) {
					++active[b];
				} else {
					plog::Error("objects: %s is not on '%s', bank %u (result %u, state %u)", function.name, binding.key,
					            static_cast<uint32_t>(Banks[b]), static_cast<uint32_t>(read), static_cast<uint32_t>(info.state));
				}
			}
		}
		const int rows = static_cast<int>(function.bindings.size());
		plog::Info("objects: %s is on %d/%d rows (LoD), %d/%d (RotW)", function.name, active[0], rows, active[1], rows);
	}
}

auto Services(const D2RL::PluginContext* context) noexcept -> bool {
	if (g_service != nullptr) {
		return true;
	}
	const D2RL::GameFunctionService* service = nullptr;
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (context->QueryService(&service) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasGameFunctionServiceField(service, D2RL::GameFunctionServiceGetRowBindingInfoFieldEnd) ||
	    context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativeUnitFieldEnd) ||
	    context->QueryService(&g_world) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasWorldServiceField(g_world, D2RL::WorldServiceRegisterObjectOperateListenerFieldEnd)) {
		return false;
	}
	g_service = service;
	const D2RL::Lifecycle::DataTablesLoadedListener listener {.structSize = D2RL::Lifecycle::DataTablesLoadedListenerSize,
	                                                          .callback = OnTablesLoaded};
	D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
	if (context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize) ||
	    lifecycle->registerDataTablesLoadedListener(context, &listener, &handle) != D2RL::Lifecycle::Result::Success) {
		plog::Warn("objects: no table listener; the log will not name the rows that took their function");
	}
	return true;
}

// The next free entry, or null with the reason logged
auto Claim(const D2RL::PluginContext* context, const char* name) noexcept -> Function* {
	if (!Services(context)) {
		plog::Error("objects: %s not registered: the loader lacks the GameFunction, Unit or World service", name);
		return nullptr;
	}
	if (g_count == MaxFunctions) {
		plog::Error("objects: %s not registered: more than %d functions", name, MaxFunctions);
		return nullptr;
	}
	Function& function = g_functions[g_count++];
	function = {.name = name};
	return &function;
}

auto Bind(const D2RL::PluginContext* context, const char* name, int32_t number, OperateFn operate, AfterFn after) noexcept -> bool {
	Function* function = Claim(context, name);
	if (function == nullptr) {
		return false;
	}
	function->operate = operate;
	function->after = after;
	gf::ObjectFunctionRegistration registration {.structSize = gf::ObjectFunctionRegistrationSize,
	                                             .kind = gf::FunctionKind::ObjectOperate,
	                                             .name = name,
	                                             .userData = function};
	registration.operateCallback = RunBound;
	gf::FunctionHandle handle = gf::InvalidFunctionHandle;
	const gf::Result registered = g_service->registerObjectFunction(context, &registration, &handle);
	if (registered != gf::Result::Success) {
		plog::Error("objects: %s not registered (%u)", name, static_cast<uint32_t>(registered));
		return false;
	}
	int rows = 0;
	for (const Row& row : Rows) {
		if (row.number != number) {
			continue;
		}
		++rows;
		const gf::BindFunctionRequest request {.structSize = gf::BindFunctionRequestSize,
		                                       .function = handle,
		                                       .rowName = row.key,
		                                       .rowId = gf::NoRow,
		                                       .cell = gf::RowCell::OperateFn};
		gf::RowBindingHandle binding = gf::InvalidRowBindingHandle;
		const gf::Result bound = g_service->bindFunctionToRow(context, &request, &binding);
		if (bound == gf::Result::Success) {
			function->bindings.push_back({row.key, binding});
		} else {
			plog::Error("objects: %s not bound to '%s' (%u)", name, row.key, static_cast<uint32_t>(bound));
		}
	}
	plog::Info("objects: %s registered, %d/%d rows bound", name, static_cast<int>(function->bindings.size()), rows);
	return rows > 0 && static_cast<int>(function->bindings.size()) == rows;
}

}  // namespace

auto TxtOperateFn(int32_t row) noexcept -> int32_t {
	for (const Row& r : Rows) {
		if (r.id == row) {
			return r.number;
		}
	}
	return 0;
}

auto Replace(const D2RL::PluginContext* context, const char* name, int32_t number, OperateFn operate) noexcept -> bool {
	return Bind(context, name, number, operate, nullptr);
}

auto Wrap(const D2RL::PluginContext* context, const char* name, int32_t number, OperateFn before, AfterFn after) noexcept -> bool {
	return Bind(context, name, number, before, after);
}

auto Intercept(const D2RL::PluginContext* context, const char* name, int32_t classId, OperateFn operate) noexcept -> bool {
	Function* function = Claim(context, name);
	if (function == nullptr) {
		return false;
	}
	function->classId = classId;
	function->operate = operate;
	const world::ObjectOperateListenerRegistration registration {.structSize = world::ObjectOperateListenerRegistrationSize,
	                                                             .callback = Decide,
	                                                             .userData = function};
	world::ListenerHandle handle {};
	const world::Result registered = g_world->registerObjectOperateListener(context, &registration, &handle);
	if (registered != world::Result::Success) {
		plog::Error("objects: %s not registered (%u)", name, static_cast<uint32_t>(registered));
		return false;
	}
	plog::Info("objects: %s registered for class %d", name, classId);
	return true;
}

}  // namespace object_functions
