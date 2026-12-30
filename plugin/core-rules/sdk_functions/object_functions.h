// pd2rX (BRODIABLO/Diablo#1433): objects.txt OperateFn functions on D2RLoader 1.4.2 (object_functions.cpp). Built into
// core-rules and core-events, each with its own copy of the state. Call these while the plugin loads.
#pragma once

#include "d2r.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/units.h>

#include <cstdint>

// One operate: the object and the player who uses it, valid until the function returns.
struct ObjectOperate {
	d2r::Game* game;
	d2r::Unit* object;
	d2r::Unit* player;
	int32_t classId;  // the object's objects.txt row
	D2RL::UnitHandle playerHandle;  // `player` for the SDK's services
};

namespace object_functions {

using OperateFn = int32_t (*)(ObjectOperate*) noexcept;  // 1 when the object was operated, as D2R's
using AfterFn = void (*)(ObjectOperate*, int32_t result) noexcept;

// The OperateFn that the mod's objects.txt gives a row, 0 for none. A bound row's compiled cell holds the loader's number
// instead, so code that asks "is this a waypoint" asks here.
auto TxtOperateFn(int32_t row) noexcept -> int32_t;

// `operate` runs for every objects.txt row whose OperateFn is `number`. False, with the reason in the log, when it was not
// registered or a row was not bound.
auto Replace(const D2RL::PluginContext* context, const char* name, int32_t number, OperateFn operate) noexcept -> bool;

// The same rows keep their stock function: `before` runs, then stock, then `after` with stock's result. False only when no
// row was bound; the log names each row that was not.
auto Wrap(const D2RL::PluginContext* context, const char* name, int32_t number, OperateFn before, AfterFn after) noexcept -> bool;

// `operate` runs instead of the stock function for the one row `classId`, whose compiled OperateFn stays as it is.
auto Intercept(const D2RL::PluginContext* context, const char* name, int32_t classId, OperateFn operate) noexcept -> bool;

}  // namespace object_functions
